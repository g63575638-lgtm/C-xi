#include "compiler/diagnostics/diagnostics.h"
#include "compiler/diagnostics/quips.h"

#include <algorithm>
#include <iostream>

namespace cxi {

namespace {

const char* ansi(const char* code, bool enabled) { return enabled ? code : ""; }

std::string severityLabel(Severity s) {
    switch (s) {
        case Severity::Error: return "error";
        case Severity::Warning: return "warning";
        case Severity::Note: return "note";
    }
    return "note";
}

const char* severityColor(Severity s, bool enabled) {
    switch (s) {
        case Severity::Error: return ansi("\033[1;31m", enabled);
        case Severity::Warning: return ansi("\033[1;33m", enabled);
        case Severity::Note: return ansi("\033[1;36m", enabled);
    }
    return "";
}

} // namespace

void DiagnosticEngine::error(const std::string& code, const std::string& message,
                             SourceLoc loc, const std::string& help) {
    items_.push_back({Severity::Error, code, message, loc, help});
    ++errorCount_;
}

void DiagnosticEngine::warn(const std::string& code, const std::string& message,
                            SourceLoc loc, const std::string& help) {
    items_.push_back({Severity::Warning, code, message, loc, help});
    ++warningCount_;
}

void DiagnosticEngine::note(const std::string& message, SourceLoc loc) {
    items_.push_back({Severity::Note, "", message, loc, ""});
}

void DiagnosticEngine::dump(SourceManager& sources, std::ostream& out) const {
    (void)sources;
    const bool color = color_;
    const std::string reset = ansi("\033[0m", color);
    const std::string bold = ansi("\033[1m", color);
    const std::string dim = ansi("\033[2m", color);

    out << bold << "C Xi Compiler" << reset << "\n";
    if (items_.empty()) {
        out << dim << "no diagnostics" << reset << "\n";
        return;
    }

    int repeat = 1;
    int quipsLeft = 3;
    bool repeatKnown = false;
    for (const Diagnostic& d : items_) {
        out << "\n";
        out << severityColor(d.severity, color) << bold << severityLabel(d.severity);
        if (!d.code.empty()) out << "[" << d.code << "]";
        out << ": " << d.message << reset << "\n";

        if (!d.loc.valid()) {
            if (d.severity == Severity::Error && quipsLeft > 0 && quipsEnabled()) {
                if (!repeatKnown) { repeatKnown = true; repeat = noteRepeatedError(d.code + "|" + d.message); }
                std::string q = quipFor(d, quipsLeft == 3 ? repeat : 1);
                if (!q.empty()) {
                    out << "  " << ansi("\033[1;35m", color) << "= cxi says: " << reset << ansi("\033[3m", color) << q << reset << "\n";
                    --quipsLeft;
                }
            }
            continue;
        }

        // Locate the source line.
        std::string lineText;
        int lineNo = d.loc.line;
        if (d.loc.file && lineNo >= 1) {
            const std::string& src = d.loc.file->content;
            int cur = 1;
            size_t start = 0;
            while (start <= src.size() && cur < lineNo) {
                size_t nl = src.find('\n', start);
                if (nl == std::string::npos) { start = src.size() + 1; break; }
                start = nl + 1;
                ++cur;
            }
            if (start <= src.size()) {
                size_t end = src.find('\n', start);
                if (end == std::string::npos) end = src.size();
                lineText = src.substr(start, end - start);
            }
        }
        if (lineText.empty() && lineNo == 1 && d.loc.file) {
            size_t end = d.loc.file->content.find('\n');
            lineText = d.loc.file->content.substr(0, end == std::string::npos ? end : end);
        }

        std::string file = d.loc.file ? d.loc.file->name : "<unknown>";
        int width = 1;
        int tmp = lineNo;
        while (tmp >= 10) { tmp /= 10; ++width; }

        out << ansi("\033[1;36m", color) << " --> " << reset
            << file << ":" << lineNo << ":" << d.loc.col << "\n";
        out << dim << std::string(width + 2, ' ') << "|" << reset << "\n";
        out << dim << " " << lineNo << " | " << reset << lineText << "\n";

        int caretCount = std::max(1, d.loc.length);
        int maxCaret = std::max(1, static_cast<int>(lineText.size()) - d.loc.col + 1);
        caretCount = std::min(caretCount, maxCaret);
        if (d.loc.col <= static_cast<int>(lineText.size()) || lineText.empty())
            caretCount = std::max(1, std::min(caretCount, maxCaret));

        out << dim << std::string(width + 2, ' ') << "| " << reset;
        int pad = d.loc.col - 1;
        if (pad > 0) out << std::string(pad, ' ');
        out << severityColor(d.severity, color)
            << std::string(static_cast<size_t>(caretCount), '^') << reset << "\n";

        if (!d.help.empty()) {
            out << dim << std::string(width + 2, ' ') << "| " << reset
                << ansi("\033[1;36m", color) << "= help: " << reset << d.help << "\n";
        }
        if (d.severity == Severity::Error && quipsLeft > 0 && quipsEnabled()) {
            if (!repeatKnown) {
                repeatKnown = true;
                repeat = noteRepeatedError(d.code + "|" + file + "|" + std::to_string(lineNo));
            }
            std::string q = quipFor(d, quipsLeft == 3 ? repeat : 1);
            if (!q.empty()) {
                out << dim << std::string(width + 2, ' ') << "| " << reset
                    << ansi("\033[1;35m", color) << "= cxi says: " << reset << ansi("\033[3m", color) << q << reset << "\n";
                --quipsLeft;
            }
        }
    }
}

} // namespace cxi
