#pragma once

#include <string>
#include <vector>

#include "compiler/support/source.h"

namespace cxi {

enum class Severity { Error, Warning, Note };

struct Diagnostic {
    Severity severity;
    std::string code;     // E0001, W0001, ...
    std::string message;
    SourceLoc loc;
    std::string help;     // optional "= help: ..." line
};

// Collects diagnostics and renders them in the familiar compiler format:
//
//   error[E0012]: Undefined variable 'score'
//    --> main.cxi:8:12
//     |
//   8 | show << score;
//     |         ^^^^^
class DiagnosticEngine {
public:
    void error(const std::string& code, const std::string& message, SourceLoc loc,
               const std::string& help = "");
    void warn(const std::string& code, const std::string& message, SourceLoc loc,
              const std::string& help = "");
    void note(const std::string& message, SourceLoc loc);

    bool hasErrors() const { return errorCount_ > 0; }
    int errorCount() const { return errorCount_; }
    int warningCount() const { return warningCount_; }
    const std::vector<Diagnostic>& items() const { return items_; }

    void setColor(bool enabled) { color_ = enabled; }
    void dump(SourceManager& sources, std::ostream& out) const;

private:
    std::vector<Diagnostic> items_;
    int errorCount_ = 0;
    int warningCount_ = 0;
    bool color_ = true;
};

} // namespace cxi
