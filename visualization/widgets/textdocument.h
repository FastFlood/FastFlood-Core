#ifndef TEXTDOCUMENT_H
#define TEXTDOCUMENT_H

#pragma once
#include <vector>
#include <string>
#include <sstream>
#include <algorithm>
#include <cstddef>
#include <stack>
#include <mutex>
#include "iostream"

class TextDocument {
private:
    std::mutex m_Lock;
    std::function<void(size_t)> m_CallBackLineCountChanged;
    std::function<void(size_t, size_t, int,size_t, size_t)> m_CallBackLineChanged;

public:
    // A document position: 0‑based line and column.
    typedef struct Position {
        std::size_t line;
        std::size_t column;
        Position(std::size_t l = 0, std::size_t c = 0) : line(l), column(c) {}

        inline size_t & x(){return line;}
        inline size_t & y(){return column;}

        inline const size_t & x() const {return line;}
        inline const size_t & y() const {return column;}

    } Position;

    // A record of one text change (for undo history).
    // To undo an edit, the inserted text is replaced by the removed text.
    struct TextDocumentChange {
        Position start;           // Where the change began.
        std::string removedText;  // The text that was replaced/removed.
        std::string insertedText; // The text that was inserted.
    };

    // Default constructor.
    inline TextDocument() : m_ignoreHistory(false) {}

    // Construct from a full text string (which may contain newlines).
    inline TextDocument(const std::string &text) : m_ignoreHistory(false) {
        setText(text);
    }
    inline void SetCallBackLineCountChange(std::function<void(size_t)> f)
    {
        m_CallBackLineCountChanged = f;
    }
    inline void SetCallBackLineChanged(std::function<void(size_t, size_t, int,size_t, size_t)> f)
    {
        m_CallBackLineChanged = f;
    }
    // Returns the full document as one string (lines separated by '\n').
    inline std::string getText() const {
        std::string result;
        for (std::size_t i = 0; i < m_lines.size(); ++i) {
            result += m_lines[i];
            if (i < m_lines.size() - 1)
                result += "\n";
        }
        return result;
    }

    // Replace the entire document with the given text.
    // (Text is split at newlines; if the text ends with '\n', an extra empty line is added.)
    inline void setText(const std::string &text) {
        m_lines.clear();
        std::istringstream iss(text);
        std::string line;
        while (std::getline(iss, line))
            m_lines.push_back(line);
        if (!text.empty() && text.back() == '\n')
            m_lines.push_back("");

        if(m_lines.size() == 0)
        {
            m_lines.push_back("");
        }
        while (!m_history.empty()) m_history.pop();
    }

    // Returns the number of lines.
    inline std::size_t getLineCount() const { return m_lines.size(); }

    // ─── LINE-ORIENTED OPERATIONS (which now record history via replaceRange) ─────────────

    // Replace the contents of line 'index' with the given text.
    // (This is implemented by replacing exactly the text on that line.)
    inline std::string getLine(std::size_t index) const {
        if(index < m_lines.size())
        {
            return m_lines[index];
        }
        return "";
    }

    inline std::string getLineSafe(std::size_t index) const {
        if(index < m_lines.size())
        {
            return m_lines[index];
        }
        return "";
    }
    inline void setLine(std::size_t index, const std::string &line) {
        if (index < m_lines.size()) {
            TextDocumentChange change;
            change.start = Position(index, 0);
            change.removedText = m_lines[index];
            change.insertedText = line;
            m_history.push(change);
            replaceRange(Position(index, 0), Position(index, m_lines[index].size()), line);
        }
    }

    // Insert a new line at the given index.
    // (When inserted in the middle, the new line is added before the current line at that index;
    // when appended (index == getLineCount()), a new line is added at the end.)
    inline void insertLine(std::size_t index, const std::string &line) {
        if (index <= m_lines.size()) {
            TextDocumentChange change;
            Position pos;
            // When inserting in the middle, the insertion point is the beginning of the line at 'index'.
            // When appending, the insertion point is at the end of the document.
            if (index < m_lines.size())
                pos = Position(index, 0);
            else
                pos = indexToPosition(getText().size());
            change.start = pos;
            change.removedText = "";
            // To insert a new line without merging with the existing one,
            // we supply a newline in the inserted text.
            // (For an insertion in the middle, we insert "line\n" so that the new line appears at position index,
            // and the existing line is pushed down.)
            if (index < m_lines.size()) {
                change.insertedText = line + "\n";
                m_history.push(change);
                insertText(pos, line + "\n");
            } else {
                // Inserting at the end. If the document isn’t empty, a newline is needed.
                if (!m_lines.empty()) {
                    change.insertedText = "\n" + line;
                    m_history.push(change);
                    insertText(pos, "\n" + line);
                } else {
                    change.insertedText = line;
                    m_history.push(change);
                    insertText(pos, line);
                }
            }
        }
    }

    inline std::mutex & getLock()
    {
        return m_Lock;
    }

    const std::vector<std::string> & lines() const {
        return m_lines;
    }
    // Remove the entire line at the given index.
    // (For a single‑line document this clears the line; for multi‑line documents the line is removed.)
    inline void removeLine(std::size_t index) {
        if (index < m_lines.size()) {
            TextDocumentChange change;
            if (m_lines.size() == 1) {
                change.start = Position(0, 0);
                change.removedText = m_lines[0];
                change.insertedText = "";
                m_history.push(change);
                replaceRange(Position(0, 0), Position(0, m_lines[0].size()), "");
                m_lines.erase(m_lines.begin());
            } else {
                if (index == 0) {
                    // For the first line, remove its text plus the newline that follows.
                    change.start = Position(0, 0);
                    change.removedText = m_lines[0] + "\n";
                    change.insertedText = "";
                    m_history.push(change);
                    // Removing from the beginning of line 0 to the beginning of line 1
                    // causes the new first line to be what originally was line 1.
                    replaceRange(Position(0, 0), Position(1, 0), "");
                    m_lines.erase(m_lines.begin());
                } else {
                    // For a middle (or last) line, we simulate removal by replacing its content with an empty string.
                    // (Note that because replaceRange merges the surrounding text, we then explicitly erase the now‑redundant line.)
                    change.start = Position(index, 0);
                    // For lines after the first, we record the removed text as a newline plus the line’s content.
                    change.removedText = "\n" + m_lines[index];
                    change.insertedText = "";
                    m_history.push(change);
                    replaceRange(Position(index, 0), Position(index, m_lines[index].size()), "");
                    m_lines.erase(m_lines.begin() + index);
                }
            }
        }
    }

    // ─── TEXT-ORIENTED OPERATIONS ─────────────

    // Convert a (line,column) document position into an absolute character index
    // in the string returned by getText() (newlines count as one character).
    inline std::size_t positionToIndex(const Position &pos) const {
        std::size_t index = 0;
        for (std::size_t i = 0; i < pos.line && i < m_lines.size(); ++i)
            index += m_lines[i].size() + 1; // +1 for the newline.
        index += pos.column;
        return index;
    }

    // Convert an absolute character index into a (line,column) position.
    inline Position indexToPosition(std::size_t index) const {
        std::size_t line = 0;
        std::size_t remaining = index;
        for (; line < m_lines.size(); ++line) {
            std::size_t lineLength = m_lines[line].size();
            if (remaining <= lineLength)
                return Position(line, remaining);
            remaining -= (lineLength + 1);
        }
        return m_lines.empty() ? Position(0, 0) : Position(m_lines.size() - 1, m_lines.back().size());
    }

    inline void SwapToEarlierPositionFirst(Position &start, Position &end) const
    {
        if(!(start.line < end.line || (start.line == end.line && start.column < end.column)))
        {
            Position temp = end;
            end = start;
            start =temp;
        }
    }

    // Returns the text in the range [start, end).
    inline std::string getRange(const Position &startin, const Position &endin) const {
        Position start = startin;
        Position end = endin;
        SwapToEarlierPositionFirst(start,end);
        if (start.line > end.line || start.line >= m_lines.size() || end.line >= m_lines.size())
            return "";
        if (start.line == end.line) {
            if (start.column > m_lines[start.line].size() || end.column > m_lines[start.line].size())
                return "";
            return m_lines[start.line].substr(start.column, end.column - start.column);
        }
        std::string result;
        // First line: from start.column to end of line.
        if (start.column < m_lines[start.line].size())
            result += m_lines[start.line].substr(start.column);
        result += "\n";
        // Middle lines.
        for (std::size_t i = start.line + 1; i < end.line; ++i)
            result += m_lines[i] + "\n";
        // Last line: from beginning to end.column.
        if (end.column <= m_lines[end.line].size())
            result += m_lines[end.line].substr(0, end.column);
        return result;
    }

    // Replace the text in the range [start, end) with newText.
    // This is the central editing function. (All editing operations funnel through here.)
    // If m_ignoreHistory is false, a change record is pushed onto the history stack.
    inline void replaceRange(const Position &start, const Position &end, const std::string &newText) {


        int lineedit_count = 1;
        Position pos_org = start;

        size_t linecountold = this->m_lines.size();

        // If this is a user action (not an undo/redo), clear the redo stack.
        if (!m_ignoreHistory) {
            while (!m_future.empty())
                m_future.pop();
        }
        if(m_lines.size() == 0)
        {
            m_lines.push_back("");
        }

        FF::cout << start.x() << " " << start.y() << " " << end.x() << " " << end.y()  <<  " nt:" << newText <<std::endl;
        if (start.line >= m_lines.size() || end.line >= m_lines.size())
            return;
        // Make local copies and order the range.
        Position orderedStart = start;
        Position orderedEnd = end;
        _orderPositions(orderedStart, orderedEnd);

        // Record the change if this is a user action.
        if (!m_ignoreHistory) {
            TextDocumentChange change;
            change.start = orderedStart;
            change.removedText = _internalGetRange(orderedStart, orderedEnd);
            FF::cout << "remove text: " << change.removedText << std::endl;
            change.insertedText = newText;
            m_history.push(change);
            // Clear the redo (future) stack.
            while (!m_future.empty()) {
                m_future.pop();
            }
        }

        // Remove the text in the specified range.
        int line_remove_start = orderedStart.line;
        int line_remove_end = orderedEnd.line;

        _internalRemoveRange(orderedStart, orderedEnd);
        // Now insert the new text character-by-character.
        Position newPos = orderedStart;
        int line_add_start = newPos.line;
        _internalInsertText(newPos, newText);
        int line_add_end = newPos.line;


        if(this->m_lines.size() != linecountold)
        {
            if(m_CallBackLineCountChanged)
            {
                m_CallBackLineCountChanged(this->m_lines.size());
            }
        }

        if(m_CallBackLineChanged)
        {
            m_CallBackLineChanged(line_remove_start,std::max(line_remove_end,line_add_end),(line_add_end-line_add_start)-(line_remove_end-line_remove_start),line_remove_start,line_add_end);
        }

    }

    // Insert text at the given position (i.e. a zero‑length replacement).
    inline void insertText(const Position &pos, const std::string &text) {
        replaceRange(pos, pos, text);
    }

    // Delete the text in the range [start, end).
    inline void deleteRange(const Position &start, const Position &end) {
        replaceRange(start, end, "");
    }



    inline size_t getLineSize(size_t line)
    {
        if(line < m_lines.size())
        {
            return m_lines[line].size();
        }
        return 0;
    }


    // Undo the last change by replacing the inserted text with the removed text.
    inline void undo() {
        if (m_history.empty())
            return;
        m_ignoreHistory = true;
        TextDocumentChange change = m_history.top();
        m_history.pop();
        // Save this undone change for redo.
        m_future.push(change);
        // Calculate the region corresponding to the inserted text.
        std::size_t startIndex = positionToIndex(change.start);
        std::size_t endIndex = startIndex + change.insertedText.size();
        Position newEnd = indexToPosition(endIndex);
        // Undo: replace the inserted text with the original removed text.
        replaceRange(change.start, newEnd, change.removedText);
        m_ignoreHistory = false;
    }

    // Redo the most recently undone change.
    inline void redo() {
        if (m_future.empty())
            return;
        m_ignoreHistory = true;
        TextDocumentChange change = m_future.top();
        m_future.pop();
        // Calculate the region corresponding to the removed text (present after an undo).
        std::size_t startIndex = positionToIndex(change.start);
        std::size_t endIndex = startIndex + change.removedText.size();
        Position newEnd = indexToPosition(endIndex);
        // Redo: re-apply the change by replacing the removed text with the inserted text.
        replaceRange(change.start, newEnd, change.insertedText);
        m_ignoreHistory = false;
        // Push the redone change back onto the undo stack.
        m_history.push(change);
    }


    std::vector<std::string> & GetLines(){return m_lines;}
private:



    // ─── PRIVATE SUPPORT FUNCTIONS (NO HISTORY RECORDING) ─────────────

    // _orderPositions: Ensure that 'start' comes before 'end' in document order.
    inline void _orderPositions(Position &start, Position &end) {
        if (start.line > end.line ||
            (start.line == end.line && start.column > end.column)) {
            std::swap(start, end);
        }
    }

    // _internalGetRange: Returns the text in the range [start, end) without affecting history.
    inline std::string _internalGetRange(const Position &start, const Position &end) const {

        // Check that both start.line and end.line are within range.
        if (start.line >= m_lines.size() || end.line >= m_lines.size()) {
            FF_ERROR("Invalid line access in _internalGetRange: start.line = " + std::to_string(start.line) +
                     " end.line = " + std::to_string(end.line) +
                     " m_lines.size() = " + std::to_string(m_lines.size()));
            return "";
        }
        // Check that start is not after end.
        if (start.line > end.line || (start.line == end.line && start.column > end.column)) {
            FF_ERROR("Invalid range in _internalGetRange: start is after end (start.line = " + std::to_string(start.line) +
                     " start.column = " + std::to_string(start.column) +
                     "; end.line = " + std::to_string(end.line) +
                     " end.column = " + std::to_string(end.column) + ")");
            return "";
        }
        // Check column bounds for the start and end lines.
        if (start.column > m_lines[start.line].size()) {
            FF_ERROR("start.column out of range in _internalGetRange: start.column = " + std::to_string(start.column) +
                     " line length = " + std::to_string(m_lines[start.line].size()));
            return "";
        }
        if (end.column > m_lines[end.line].size()) {
            FF_ERROR("end.column out of range in _internalGetRange: end.column = " + std::to_string(end.column) +
                     " line length = " + std::to_string(m_lines[end.line].size()));
            return "";
        }

        if (start.line == end.line) {
            // If both positions are on the same line, extract the substring.
            return m_lines[start.line].substr(start.column, end.column - start.column);
        }

        std::string result;
        // First line: from start.column to the end of the line.
        result += m_lines[start.line].substr(start.column) + "\n";

        // Middle lines: use entire lines.
        for (std::size_t i = start.line + 1; i < end.line; ++i) {
            result += m_lines[i] + "\n";
        }
        // Last line: from beginning of line to end.column.
        result += m_lines[end.line].substr(0, end.column);

        return result;

    }

    // _internalRemoveRange: Removes the text in the range [start, end) from m_lines.
    inline void _internalRemoveRange(const Position &start, const Position &end) {

        std::lock_guard<std::mutex> lock(m_Lock);
        // Check that both start.line and end.line are within range.
        if (start.line >= m_lines.size() || end.line >= m_lines.size()) {
            FF_ERROR("Invalid line index in _internalRemoveRange: start.line = " + std::to_string(start.line) +
                     " end.line = " + std::to_string(end.line) +
                     " m_lines.size() = " + std::to_string(m_lines.size()));
            return;
        }
        // Check that start is not after end.
        if (start.line > end.line || (start.line == end.line && start.column > end.column)) {
            FF_ERROR("Invalid range in _internalRemoveRange: start is after end (start.line = " + std::to_string(start.line) +
                     " start.column = " + std::to_string(start.column) +
                     "; end.line = " + std::to_string(end.line) +
                     " end.column = " + std::to_string(end.column) + ")");
            return;
        }

        if (start.line == end.line) {
            if (start.column > m_lines[start.line].size() || end.column > m_lines[start.line].size()) {
                FF_ERROR("Column indices out of range in _internalRemoveRange on one line: start.column = " + std::to_string(start.column) +
                         " end.column = " + std::to_string(end.column) +
                         " line length = " + std::to_string(m_lines[start.line].size()));
                return;
            }
            // Remove a substring from one line.
            m_lines[start.line].erase(start.column, end.column - start.column);
        } else {
            if (start.column > m_lines[start.line].size()) {
                FF_ERROR("start.column out of range in _internalRemoveRange: start.column = " + std::to_string(start.column) +
                         " line length = " + std::to_string(m_lines[start.line].size()));
                return;
            }
            if (end.column > m_lines[end.line].size()) {
                FF_ERROR("end.column out of range in _internalRemoveRange: end.column = " + std::to_string(end.column) +
                         " line length = " + std::to_string(m_lines[end.line].size()));
                return;
            }
            // Remove part of the first line.
            std::string prefix = m_lines[start.line].substr(0, start.column);
            // Remove part of the last line.
            std::string suffix = m_lines[end.line].substr(end.column);
            // Merge the two pieces.
            m_lines[start.line] = prefix + suffix;
            // Erase all lines in between (including the now-merged last line).
            m_lines.erase(m_lines.begin() + start.line + 1, m_lines.begin() + end.line + 1);
        }

    }

    // _internalInsertText: Inserts 'text' at the position 'pos' character-by-character.
    // Updates 'pos' as it goes. Handles newline characters specially.
    inline void _internalInsertText(Position &pos, const std::string &text) {

        std::lock_guard<std::mutex> lock(m_Lock);
        // Check that pos.line is within range.
        if (pos.line >= m_lines.size()) {
            FF_ERROR("Invalid line index in _internalInsertText: pos.line = " + std::to_string(pos.line) +
                     " m_lines.size() = " + std::to_string(m_lines.size()));
            return;
        }
        // If pos.column is out of bounds, adjust it to the end of the line.
        if (pos.column > m_lines[pos.line].size()) {
            FF_ERROR("Invalid column index in _internalInsertText: pos.column = " + std::to_string(pos.column) +
                     " line length = " + std::to_string(m_lines[pos.line].size()) +
                     "; adjusting pos.column to end of line");
            pos.column = m_lines[pos.line].size();
        }

        // Process each character in the input text.
        for (char ch : text) {
            if (ch != '\n') {
                // Insert the character into the current line.
                m_lines[pos.line].insert(pos.column, 1, ch);
                pos.column++;
            } else {
                // For a newline:
                // 1. Capture the remainder of the current line.
                std::string remainder = m_lines[pos.line].substr(pos.column);
                // 2. Truncate the current line at pos.column.
                m_lines[pos.line].resize(pos.column);
                // 3. Insert a new line after the current one with the remainder.
                m_lines.insert(m_lines.begin() + pos.line + 1, remainder);
                // 4. Move the insertion point to the beginning of the new line.
                pos.line++;
                pos.column = 0;
            }
        }


    }
    std::vector<std::string> m_lines;
    std::stack<TextDocumentChange> m_history;
    std::stack<TextDocumentChange> m_future;  // Stores undone changes for redo.
    bool m_ignoreHistory;  // When true, edits aren’t recorded (used during undo).


};


#endif // TEXTDOCUMENT_H
