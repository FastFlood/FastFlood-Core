#ifndef SYNTAXHIGHLIGHTER_H
#define SYNTAXHIGHLIGHTER_H

#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include <nanogui/widget.h>
#include <string>
#include <vector>
#include <regex>
#include <unordered_map>
#include <memory>
#include <utility>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <sstream>
#include <limits>
#include <algorithm>

#include "textdocument.h"  // Assumed to define TextDocument::Position

namespace nanogui {

// A rule for syntax highlighting. In addition to the regex and styling info,
// each rule is flagged as either line-specific or not. For non–line–specific rules,
// the dependentStartChars field lists characters (for example, a quotation mark)
// that may cause earlier lines to be re-highlighted.
struct HighlightRule {
    std::string RegexExpr;   // ECMAScript regex pattern.
    Color TextColor;         // Text color for the match.
    Color BackgroundColor;   // Background color for the match.
    bool bold = false;       // Bold flag.
    bool italic = false;     // Italic flag.
    bool multiLine = false;  // Whether the pattern can span multiple lines.

    // New fields:
    bool lineSpecific = true;             // If true, rule applies only to the current line.
    std::string dependentStartChars = ""; // For non-line–specific rules, characters that may force checking of previous lines.
};

// A highlighted segment in the document.
struct HighlightStyle {
    TextDocument::Position start;  // Start position (line and column).
    TextDocument::Position end;    // End position (line and column).
    Color TextColor;               // Highlight text color.
    Color BackgroundColor;         // Highlight background color.
    bool bold = false;             // Bold flag.
    bool italic = false;           // Italic flag.
};

// A pending task representing a range of lines needing highlighting.
struct HighlightTask {
    size_t start;
    size_t end;
};

// The SyntaxHighlighter class encapsulates asynchronous highlighting.
// It maintains an internal copy of the document text and spawns a worker thread
// that processes queued changes.
class SyntaxHighlighter {
public:
    // Constructor takes no parameters.
    SyntaxHighlighter();
    virtual ~SyntaxHighlighter();

    // Adds a new highlighting rule.
    void AddHighlightRule(const HighlightRule& rule);

    // Returns true if the given line currently has any highlight styles.
    bool GetLineHasHighlights(size_t line) const;

    // Notify the highlighter that the document’s line count has changed.
    // (This implementation simply clears all highlights.)
    void SetLineCount(size_t newLineCount);

    // Notify that a specific line has changed.
    // This method removes any highlight overlapping the changed line and returns
    // the affected range as {startLine, endLine}.
    std::pair<size_t, size_t> SetLineChanged(size_t line);

    // Remove all highlight styles for lines in the range [start, end].
    void RemoveForLines(size_t start, size_t end);

    void ShiftLines(size_t begin, size_t end, int shift);

    // Asynchronously recalculate highlighting for the range [start, end].
    // The provided 'lines' is a reference to the updated text for that range.
    // A deep copy of the provided lines is stored internally for thread processing.
    void AddHighlightForLines(size_t start, size_t end, const std::vector<std::string>& lines);

    // Return the list of highlight styles for a given line.
    // If that line is currently queued for re-highlighting, returns an empty vector.
    const std::vector<HighlightStyle>& GetHighlightsForLine(size_t line) const;

    void ShiftForLines(size_t start, size_t end, int shift);
private:
    // Map from line number to a vector of highlight styles.
    mutable std::unordered_map<size_t, std::vector<HighlightStyle>> m_Highlights;

    // Set of highlighting rules.
    std::vector<HighlightRule> m_Rules;

    // Holds a complete copy of the current document text.
    std::vector<std::string> m_DocumentLines;

    // Queue of pending highlight tasks.
    mutable std::vector<HighlightTask> m_TaskQueue;

    // Threading synchronization.
    mutable std::thread m_HighlightThread;
    mutable std::mutex m_HighlightMutex;
    mutable std::condition_variable m_CondVar;
    mutable std::atomic<bool> m_Shutdown;

    // Converts a character offset (in the combined text) to a document position.
    TextDocument::Position offsetToPosition(const std::vector<size_t>& lineStartOffsets, size_t offset) const;

    // The worker thread function.
    void highlightThreadFunc();
};

// ASSyntaxHighligher pre-installs a set of C++ syntax highlighting rules.
class ASSyntaxHighligher : public SyntaxHighlighter {
public:
    ASSyntaxHighligher()
      : SyntaxHighlighter()
    {
        HighlightRule rule;

        // --- Keyword Rules ---
        rule.TextColor = Color(255,69,0,255); // dark blue/red–orange.
        rule.BackgroundColor = Color(0, 0, 0, 0); // transparent.
        rule.bold = true;
        rule.italic = false;
        rule.lineSpecific = true;
        rule.dependentStartChars = "";
        std::vector<std::string> keywordPatterns = {
            "\\b#if\\b",
            "\\b#else\\b",
            "\\b#endif\\b",
            "\\b#elif\\b",
            "\\b#include\\b",
            "\\b#ifdef\\b",
            "\\b#ifndef\\b",
            "\\b#define\\b",
            "\\b#pragma\\b",
            "\\bchar\\b", "\\bclass\\b", "\\bconst\\b",
            "\\bdouble\\b", "\\benum\\b", "\\bexplicit\\b",
            "\\bfriend\\b", "\\binline\\b", "\\bint\\b",
            "\\blong\\b", "\\bnamespace\\b", "\\boperator\\b",
            "\\bprivate\\b", "\\bprotected\\b", "\\bpublic\\b",
            "\\bshort\\b", "\\bsignals\\b", "\\bsigned\\b",
            "\\bslots\\b", "\\bstatic\\b", "\\bstruct\\b",
            "\\btemplate\\b", "\\btypedef\\b", "\\btypename\\b",
            "\\bunion\\b", "\\bunsigned\\b", "\\bvirtual\\b",
            "\\bvoid\\b", "\\bvolatile\\b", "\\bbool\\b",
            "\\bfloat\\b", "\\bMap\\b", "\\bTable\\b",
            "\\bShapes\\b", "\\bstring\\b", "\\barray\\b",
            "\\bUILayer\\b", "\\bPointCloud\\b", "\\bField\\b", "\\breturn\\b"
        };
        for (const auto &pattern : keywordPatterns) {
            rule.RegexExpr = pattern;
            AddHighlightRule(rule);
        }

        // --- Single-line Comment Rule ---
        rule.TextColor = Color(150,150,150,255);
        rule.BackgroundColor = Color(0,0,0,0);
        rule.bold = false;
        rule.italic = false;
        rule.lineSpecific = true;
        rule.dependentStartChars = "";
        rule.RegexExpr = "//[^\\n]*";
        AddHighlightRule(rule);

        // --- Multi-line Comment Rule ---
        rule.multiLine = true;
        rule.TextColor = Color(150,150,150,255);
        rule.RegexExpr = "/\\*.*?\\*/";
        rule.lineSpecific = false;
        rule.dependentStartChars = "";
        AddHighlightRule(rule);
        rule.multiLine = false;

        // --- Quotation Rule ---
        rule.TextColor = Color(30,191,15,255);
        rule.RegexExpr = "\".*?\"";
        rule.lineSpecific = false;
        rule.dependentStartChars = "\"";
        AddHighlightRule(rule);

        // --- Function Name Rule ---
        rule.TextColor = Color(255,172,28,255);
        rule.italic = false;
        rule.bold = true;
        rule.RegexExpr = "\\b[A-Za-z0-9_]+(?=\\()";
        rule.lineSpecific = true;
        rule.dependentStartChars = "";
        AddHighlightRule(rule);

        // --- if/else Rule ---
        rule.TextColor = Color(119,202,203,255);
        rule.bold = true;
        rule.italic = false;
        rule.RegexExpr = "\\b(if|else)\\b";
        rule.lineSpecific = true;
        rule.dependentStartChars = "";
        AddHighlightRule(rule);
    }

    virtual ~ASSyntaxHighligher();
};

} // namespace nanogui

#endif // FF_HAS_VISUAL
#endif // SYNTAXHIGHLIGHTER_H
