#include "syntaxhighlighter.h"

#if FF_HAS_VISUAL

#include <regex>
#include <sstream>
#include <algorithm>
#include <iterator>
#include <limits>

namespace nanogui {

// -----------------------------------------------------------------------------
// Constructor: initialize internal state and spawn the worker thread.
SyntaxHighlighter::SyntaxHighlighter()
    : m_Shutdown(false)
{
    // m_DocumentLines starts empty.
    m_HighlightThread = std::thread(&SyntaxHighlighter::highlightThreadFunc, this);
}

// -----------------------------------------------------------------------------
// Destructor: signal shutdown and join the worker thread.
SyntaxHighlighter::~SyntaxHighlighter() {
    {
        std::lock_guard<std::mutex> lock(m_HighlightMutex);
        m_Shutdown = true;
    }
    m_CondVar.notify_one();
    if (m_HighlightThread.joinable())
        m_HighlightThread.join();
}

// -----------------------------------------------------------------------------
// Helper: convert a character offset in combined text to a document position.
TextDocument::Position SyntaxHighlighter::offsetToPosition(const std::vector<size_t>& lineStartOffsets, size_t offset) const {
    TextDocument::Position pos;
    auto it = std::upper_bound(lineStartOffsets.begin(), lineStartOffsets.end(), offset);
    size_t line = (it == lineStartOffsets.begin()) ? 0 : std::distance(lineStartOffsets.begin(), it) - 1;
    pos.line = static_cast<int>(line);
    pos.column = static_cast<int>(offset - lineStartOffsets[line]);
    return pos;
}

// -----------------------------------------------------------------------------
// Add a new highlighting rule.
void SyntaxHighlighter::AddHighlightRule(const HighlightRule& rule) {
    std::lock_guard<std::mutex> lock(m_HighlightMutex);
    m_Rules.push_back(rule);
}

// -----------------------------------------------------------------------------
// Return true if the specified line has any highlights.
bool SyntaxHighlighter::GetLineHasHighlights(size_t line) const {
    std::lock_guard<std::mutex> lock(m_HighlightMutex);
    auto it = m_Highlights.find(line);
    return (it != m_Highlights.end() && !it->second.empty());
}

// -----------------------------------------------------------------------------
// Set a new line count for the document. Clears all highlights.
void SyntaxHighlighter::SetLineCount(size_t newLineCount) {
    FF::cout << "set line count " << newLineCount << std::endl;
    std::lock_guard<std::mutex> lock(m_HighlightMutex);
    m_DocumentLines.resize(newLineCount);

    // Remove all highlights that are completely beyond the new line count.
    // First, remove any map entries whose key (the starting line) is not within the new range.
    for (auto it = m_Highlights.begin(); it != m_Highlights.end(); ) {
        if (it->first >= newLineCount) {
            it = m_Highlights.erase(it);
        } else {
            // For remaining entries, remove individual HighlightStyle objects where
            // both the starting and ending line numbers are outside the new line count.
            auto& styles = it->second;
            styles.erase(std::remove_if(styles.begin(), styles.end(),
                [newLineCount](const HighlightStyle& hs) {
                    return hs.start.line >= newLineCount && hs.end.line >= newLineCount;
                }), styles.end());
            ++it;
        }
    }
}

// -----------------------------------------------------------------------------
// Notify that a specific line has changed. Remove any overlapping highlights,
// and return the full affected range.
std::pair<size_t, size_t> SyntaxHighlighter::SetLineChanged(size_t line) {
    size_t affectedStart = line;
    size_t affectedEnd = line;
    {
        //we need this lock out of scope before we call removeForLines
        std::lock_guard<std::mutex> lock(m_HighlightMutex);

        for (const auto& kv : m_Highlights) {
            for (const HighlightStyle& style : kv.second) {
                if (style.start.line <= static_cast<int>(line) && style.end.line >= static_cast<int>(line)) {
                    affectedStart = std::min(affectedStart, static_cast<size_t>(style.start.line));
                    affectedEnd = std::max(affectedEnd, static_cast<size_t>(style.end.line));
                }
            }
        }
    }
    RemoveForLines(affectedStart, affectedEnd);
    return { affectedStart, affectedEnd };
}

// -----------------------------------------------------------------------------
// shift by some nr of lines all highlight styles for lines in the range [start, end].
void SyntaxHighlighter::ShiftForLines(size_t start, size_t end, int shift) {
    //FF::cout << "shift highlight: " << start << " " << end << " " << shift << std::endl;
    std::lock_guard<std::mutex> lock(m_HighlightMutex);

    // Take out the existing highlights in the specified range.
    std::unordered_map<size_t, std::vector<HighlightStyle>> takeout;

    // Iterate over m_Highlights and remove those in the [start, end] range.
    for (auto it = m_Highlights.begin(); it != m_Highlights.end(); ) {
        if (it->first >= start && it->first <= end) {
            // Compute the new line number.
            size_t newLine = it->first + shift;
            // Move the vector of HighlightStyles to the temporary map.
            takeout[newLine] = std::move(it->second);
            // Erase the element from m_Highlights and update the iterator.
            it = m_Highlights.erase(it);
        } else {
            ++it;
        }
    }

    // Place the shifted highlights back into m_Highlights.
    for (auto& [line, styles] : takeout) {
        m_Highlights[line] = std::move(styles);
    }
}

// -----------------------------------------------------------------------------
// Remove all highlight styles for lines in the range [start, end].
void SyntaxHighlighter::RemoveForLines(size_t start, size_t end) {
    //FF::cout << "remove highlight: " << start << " " << end << std::endl;
    std::lock_guard<std::mutex> lock(m_HighlightMutex);
    for (size_t i = start; i <= end; ++i) {
        m_Highlights.erase(i);
    }
}

// -----------------------------------------------------------------------------
// Asynchronously add highlighting for lines [start, end].
// 'lines' is a reference to the updated text for that range. Since the caller’s
// vector may change after the call, we perform a deep copy into m_DocumentLines.
void SyntaxHighlighter::AddHighlightForLines(size_t start, size_t end, const std::vector<std::string>& lines) {
    {
        //FF::cout << "rehighlight: " << start << " " << end << std::endl;
        std::lock_guard<std::mutex> lock(m_HighlightMutex);
        // Resize internal document storage if necessary.
        if (m_DocumentLines.size() < end + 1)
            m_DocumentLines.resize(end + 1);
        // Deep copy the provided lines into m_DocumentLines.
        for (size_t i = start; i <= end && i < m_DocumentLines.size(); ++i) {
            m_DocumentLines[i] = lines[i];
        }
        // Clear existing highlights for these lines.
        for (size_t i = start; i <= end; ++i) {
            m_Highlights.erase(i);
        }
        // Queue the task.
        HighlightTask task;
        task.start = start;
        task.end = end;
        m_TaskQueue.push_back(task);
    }
    m_CondVar.notify_one();
}

// -----------------------------------------------------------------------------
// Return the list of highlight styles for a given line.
// If that line is currently queued for re-highlighting, return an empty vector.
const std::vector<HighlightStyle>& SyntaxHighlighter::GetHighlightsForLine(size_t line) const {
    static const std::vector<HighlightStyle> empty;
    std::lock_guard<std::mutex> lock(m_HighlightMutex);
    /*for (const auto& task : m_TaskQueue) {
        if (line >= task.start && line <= task.end)
            return empty;
    }*/
    auto it = m_Highlights.find(line);
    return (it != m_Highlights.end()) ? it->second : empty;
}

// -----------------------------------------------------------------------------
// The worker thread function: waits for tasks, aggregates them, and processes highlighting.
void SyntaxHighlighter::highlightThreadFunc() {
    while (true) {
        HighlightTask currentTask;
        {
            std::unique_lock<std::mutex> lock(m_HighlightMutex);
            m_CondVar.wait(lock, [this] { return !m_TaskQueue.empty() || m_Shutdown; });
            if (m_Shutdown)
                break;
            // Aggregate all queued tasks into one range.
            size_t aggregatedStart = std::numeric_limits<size_t>::max();
            size_t aggregatedEnd = 0;
            for (const auto &task : m_TaskQueue) {
                aggregatedStart = std::min(aggregatedStart, task.start);
                aggregatedEnd = std::max(aggregatedEnd, task.end);
            }
            m_TaskQueue.clear();
            // For rules that are not line–specific, check dependent characters.
            for (const auto &rule : m_Rules) {
                if (!rule.lineSpecific && !rule.dependentStartChars.empty() && aggregatedStart > 0) {
                    aggregatedStart = aggregatedStart - 1;
                    break;
                }
            }
            // Validate aggregated range.
            if (m_DocumentLines.empty() || aggregatedStart >= m_DocumentLines.size()) {
                continue;
            }
            if (aggregatedEnd >= m_DocumentLines.size()) {
                aggregatedEnd = m_DocumentLines.size() - 1;
            }
            currentTask.start = aggregatedStart;
            currentTask.end = aggregatedEnd;
        }

        // Create a deep copy of the affected document lines.
        std::vector<std::string> localLines;
        {
            std::lock_guard<std::mutex> lock(m_HighlightMutex);
            for (size_t i = currentTask.start; i <= currentTask.end && i < m_DocumentLines.size(); ++i) {
                localLines.push_back(m_DocumentLines[i]);
            }
        }

        // Combine the lines into a single string.
        std::ostringstream oss;
        std::vector<size_t> lineStartOffsets;
        size_t offset = 0;
        for (const auto &line : localLines) {
            lineStartOffsets.push_back(offset);
            oss << line << "\n";
            offset += line.size() + 1;
        }
        std::string combinedText = oss.str();

        // Temporary storage for new highlights.
        std::unordered_map<size_t, std::vector<HighlightStyle>> newHighlights;
        for (const auto &rule : m_Rules) {
            try {
                std::regex reg(rule.RegexExpr, std::regex_constants::ECMAScript);
                auto begin = std::sregex_iterator(combinedText.begin(), combinedText.end(), reg);
                auto end_it = std::sregex_iterator();
                for (auto it = begin; it != end_it; ++it) {
                    std::smatch match = *it;
                    size_t matchStart = match.position();
                    size_t matchLength = match.length();
                    size_t matchEnd = matchStart + matchLength;
                    TextDocument::Position posStart = offsetToPosition(lineStartOffsets, matchStart);
                    TextDocument::Position posEnd = offsetToPosition(lineStartOffsets, matchEnd);
                    HighlightStyle style;
                    style.start = posStart;
                    style.end = posEnd;
                    style.TextColor = rule.TextColor;
                    style.BackgroundColor = rule.BackgroundColor;
                    style.bold = rule.bold;
                    style.italic = rule.italic;
                    // For each line spanned by the match, update newHighlights.
                    for (int l = style.start.line; l <= style.end.line; ++l) {
                        size_t globalLine = currentTask.start + l;
                        // Ensure globalLine is within the aggregated range.
                        if (globalLine < currentTask.start || globalLine > currentTask.end)
                            continue;
                        newHighlights[globalLine].push_back(style);
                    }
                }
            } catch (const std::regex_error& e) {
                // If regex fails, ignore this rule.
                continue;
            }
        }

        // Update the internal highlights for the affected range.
        {
            std::lock_guard<std::mutex> lock(m_HighlightMutex);
            for (size_t i = currentTask.start; i <= currentTask.end && i < m_DocumentLines.size(); ++i) {
                auto it = newHighlights.find(i);
                if (it != newHighlights.end())
                    m_Highlights[i] = it->second;
                else
                    m_Highlights.erase(i);
            }
        }
    }
}


ASSyntaxHighligher::~ASSyntaxHighligher()
{

}

} // namespace nanogui

#endif // FF_HAS_VISUAL
