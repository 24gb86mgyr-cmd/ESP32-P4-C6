#pragma once
#include "LinkWire.h"
#include <string.h>

namespace NHUplink {
// Bounded terminal-output mirror, P4 -> ADV. Row 0 is reserved for a short
// module-focus status line; rows 1..4 mirror the tail of the existing terminal
// output. Only printable ASCII is ever exposed, each row is at most MirrorText
// bytes, and rows are published only when their text actually changes.
class Mirror {
    static constexpr unsigned Tail = NHLink::MirrorRows - 1;
    char rows_[NHLink::MirrorRows][NHLink::MirrorText + 1]{};
    uint8_t length_[NHLink::MirrorRows]{};
    bool dirty_[NHLink::MirrorRows]{};
    bool enabled_ = false;

    static char sanitized(char c) {
        const uint8_t v = uint8_t(c);
        return (v >= 32 && v <= 126) ? c : '?';
    }
    bool setRow(unsigned row, const char *text, size_t n) {
        if (row >= NHLink::MirrorRows) return false;
        if (n > NHLink::MirrorText) n = NHLink::MirrorText;
        char next[NHLink::MirrorText + 1]{};
        for (size_t i = 0; i < n; ++i) next[i] = sanitized(text[i]);
        // A row that ends in spaces is the same visual row.
        while (n && next[n - 1] == ' ') next[--n] = 0;
        if (n == length_[row] && !memcmp(next, rows_[row], n + 1)) return false;
        memcpy(rows_[row], next, n + 1);
        length_[row] = uint8_t(n);
        dirty_[row] = true;
        return true;
    }
public:
    void reset() {
        memset(rows_, 0, sizeof rows_);
        memset(length_, 0, sizeof length_);
        memset(dirty_, 0, sizeof dirty_);
        enabled_ = false;
    }
    // Consent is explicit, per session, and never inherited: authorizing
    // clears any previous content and marks every row for a fresh snapshot, so
    // a new session cannot be shown the previous session's output.
    void authorize(bool on) {
        if (!on) { reset(); return; }
        reset();
        enabled_ = true;
        for (unsigned i = 0; i < NHLink::MirrorRows; ++i) dirty_[i] = true;
    }
    bool authorized() const { return enabled_; }
    bool setStatus(const char *text, size_t n) {
        if (!enabled_) return false;
        return setRow(0, text, n);
    }
    // Feed the foreground copy of terminal output. Only the tail lines are
    // inspected, so the cost is bounded regardless of scrollback size.
    bool capture(const char *text, size_t length) {
        if (!enabled_) return false;
        if (!text) { text = ""; length = 0; }
        size_t end = length;
        while (end && (text[end - 1] == '\n' || text[end - 1] == '\r')) --end;
        const char *lines[Tail]{};
        size_t sizes[Tail]{};
        unsigned found = 0;
        size_t lineEnd = end;
        while (found < Tail && lineEnd > 0) {
            size_t lineStart = lineEnd;
            while (lineStart > 0 && text[lineStart - 1] != '\n') --lineStart;
            size_t n = lineEnd - lineStart;
            if (n && text[lineStart + n - 1] == '\r') --n;
            lines[Tail - 1 - found] = text + lineStart;
            sizes[Tail - 1 - found] = n;
            ++found;
            if (!lineStart) break;
            lineEnd = lineStart - 1;
            while (lineEnd > 0 && text[lineEnd - 1] == '\r') --lineEnd;
        }
        bool changed = false;
        for (unsigned j = 0; j < Tail; ++j) {
            const bool have = j < found;
            const char *line = have ? lines[Tail - found + j] : "";
            const size_t n = have ? sizes[Tail - found + j] : 0;
            if (setRow(j + 1, line, n)) changed = true;
        }
        return changed;
    }
    bool take(NHLink::Display &out) {
        if (!enabled_) return false;
        for (unsigned i = 0; i < NHLink::MirrorRows; ++i) {
            if (!dirty_[i]) continue;
            dirty_[i] = false;
            out = NHLink::Display{};
            out.op = NHLink::DisplayOp::Line;
            out.row = uint8_t(i);
            out.length = length_[i];
            memcpy(out.text, rows_[i], length_[i]);
            return true;
        }
        return false;
    }
    bool rowText(unsigned row, const char *&text, uint8_t &length) const {
        if (row >= NHLink::MirrorRows) return false;
        text = rows_[row];
        length = length_[row];
        return true;
    }
};
}
