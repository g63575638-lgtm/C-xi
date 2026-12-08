#pragma once

#include <vector>

#include "compiler/diagnostics/diagnostics.h"
#include "compiler/lexer/token.h"
#include "compiler/support/source.h"

namespace cxi {

class Lexer {
public:
    Lexer(SourceFile* file, DiagnosticEngine& diags)
        : file_(file), diags_(diags), src_(file ? file->content : "") {}

    std::vector<Token> tokenize();

private:
    SourceFile* file_;
    DiagnosticEngine& diags_;
    const std::string src_;
    size_t pos_ = 0;
    int line_ = 1;
    int col_ = 1;

    SourceLoc loc(int length = 1) const;
    SourceLoc locFrom(size_t start, int startLine, int startCol) const;

    char peek(size_t ahead = 0) const;
    char advance();
    bool match(char c);
    void skipWhitespaceAndComments();
    void lexNumber();
    void lexString();
    void lexChar();
    void lexIdentifier();
    void lexPunctuation();

    Token make(Tok type, size_t start, int startLine, int startCol, int length);
    void errorAt(SourceLoc loc, const std::string& msg);

    std::vector<Token> tokens_;
};

} // namespace cxi
