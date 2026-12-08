#include "compiler/lexer/lexer.h"

#include <cctype>
#include <unordered_map>

namespace cxi {

namespace {

const std::unordered_map<std::string, Tok>& keywordMap() {
    static const std::unordered_map<std::string, Tok> map = {
        {"fn", Tok::KwFn},         {"let", Tok::KwLet},
        {"const", Tok::KwConst},   {"using", Tok::KwUsing},
        {"if", Tok::KwIf},         {"else", Tok::KwElse},
        {"while", Tok::KwWhile},   {"for", Tok::KwFor},
        {"each", Tok::KwEach},     {"repeat", Tok::KwRepeat},
        {"return", Tok::KwReturn}, {"stop", Tok::KwStop},
        {"skip", Tok::KwSkip},     {"match", Tok::KwMatch},
        {"guard", Tok::KwGuard},   {"attempt", Tok::KwAttempt},
        {"catch", Tok::KwCatch},   {"defer", Tok::KwDefer},
        {"record", Tok::KwRecord}, {"enum", Tok::KwEnum},
        {"interface", Tok::KwInterface}, {"generic", Tok::KwGeneric},
        {"scope", Tok::KwScope},   {"async", Tok::KwAsync},
        {"await", Tok::KwAwait},   {"thread", Tok::KwThread},
        {"lambda", Tok::KwLambda}, {"true", Tok::KwTrue},
        {"false", Tok::KwFalse},   {"show", Tok::KwShow},
        {"in", Tok::KwIn},         {"as", Tok::KwAs},
        {"native", Tok::KwNative},
    };
    return map;
}

bool isIdentStart(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}
bool isIdentChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

} // namespace

SourceLoc Lexer::loc(int length) const {
    SourceLoc l;
    l.file = file_;
    l.line = line_;
    l.col = col_;
    l.offset = static_cast<int>(pos_);
    l.length = length;
    return l;
}

SourceLoc Lexer::locFrom(size_t start, int startLine, int startCol) const {
    SourceLoc l;
    l.file = file_;
    l.line = startLine;
    l.col = startCol;
    l.offset = static_cast<int>(start);
    int len = static_cast<int>(pos_ - start);
    l.length = len > 0 ? len : 1;
    return l;
}

char Lexer::peek(size_t ahead) const {
    return pos_ + ahead < src_.size() ? src_[pos_ + ahead] : '\0';
}

char Lexer::advance() {
    char c = src_[pos_++];
    if (c == '\n') {
        ++line_;
        col_ = 1;
    } else if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {
        ++col_;
    }
    return c;
}

bool Lexer::match(char c) {
    if (peek() == c) {
        advance();
        return true;
    }
    return false;
}

void Lexer::errorAt(SourceLoc l, const std::string& msg) {
    diags_.error("E0001", msg, l);
}

void Lexer::skipWhitespaceAndComments() {
    while (pos_ < src_.size()) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (c == '/' && peek(1) == '/') {
            while (pos_ < src_.size() && peek() != '\n') advance();
        } else if (c == '/' && peek(1) == '*') {
            size_t start = pos_;
            int sl = line_, sc = col_;
            advance();
            advance();
            bool closed = false;
            while (pos_ < src_.size()) {
                if (peek() == '*' && peek(1) == '/') {
                    advance();
                    advance();
                    closed = true;
                    break;
                }
                advance();
            }
            if (!closed) {
                SourceLoc l = locFrom(start, sl, sc);
                errorAt(l, "unterminated block comment");
            }
        } else {
            break;
        }
    }
}

Token Lexer::make(Tok type, size_t start, int startLine, int startCol, int length) {
    Token t;
    t.type = type;
    t.loc = locFrom(start, startLine, startCol);
    if (length > 0) t.loc.length = length;
    t.text = src_.substr(start, pos_ - start);
    return t;
}

void Lexer::lexNumber() {
    size_t start = pos_;
    int sl = line_, sc = col_;
    bool isFloat = false;
    int base = 10;

    if (peek() == '0' && (peek(1) == 'x' || peek(1) == 'X')) {
        advance();
        advance();
        base = 16;
    } else if (peek() == '0' && (peek(1) == 'b' || peek(1) == 'B')) {
        advance();
        advance();
        base = 2;
    }

    std::string digits;
    bool any = false;
    while (pos_ < src_.size()) {
        char c = peek();
        if (c == '_') {
            advance();
            continue;
        }
        bool ok = false;
        if (base == 10) ok = std::isdigit(static_cast<unsigned char>(c));
        else if (base == 16) ok = std::isxdigit(static_cast<unsigned char>(c));
        else ok = (c == '0' || c == '1');
        if (!ok) break;
        any = true;
        digits += c;
        advance();
    }

    if (base == 10 && pos_ < src_.size() && peek() == '.' &&
        std::isdigit(static_cast<unsigned char>(peek(1)))) {
        isFloat = true;
        digits += '.';
        advance();
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(peek()))) {
            digits += peek();
            advance();
        }
    }
    if (base == 10 && pos_ < src_.size() && (peek() == 'e' || peek() == 'E')) {
        size_t save = pos_;
        int saveLine = line_, saveCol = col_;
        advance();
        bool neg = false;
        if (peek() == '+' || peek() == '-') {
            neg = (peek() == '-');
            advance();
        }
        if (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(peek()))) {
            isFloat = true;
            digits += 'e';
            if (neg) digits += '-';
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(peek()))) {
                digits += peek();
                advance();
            }
        } else {
            pos_ = save;
            line_ = saveLine;
            col_ = saveCol;
        }
    }

    SourceLoc l = locFrom(start, sl, sc);
    if (!any) {
        errorAt(l, "invalid numeric literal");
        tokens_.push_back(make(Tok::IntLit, start, sl, sc, 1));
        return;
    }

    Token t = make(isFloat ? Tok::FloatLit : Tok::IntLit, start, sl, sc, 0);
    if (isFloat) {
        try {
            t.floatVal = std::stod(digits);
        } catch (...) {
            errorAt(l, "float literal is out of range");
            t.floatVal = 0.0;
        }
    } else {
        try {
            t.intVal = std::stoll(digits, nullptr, base);
        } catch (...) {
            errorAt(l, "integer literal is out of range for i64");
            t.intVal = 0;
        }
    }
    tokens_.push_back(t);
}

void Lexer::lexString() {
    size_t start = pos_;
    int sl = line_, sc = col_;
    advance(); // opening quote
    std::string value;
    bool closed = false;
    while (pos_ < src_.size()) {
        char c = advance();
        if (c == '"') {
            closed = true;
            break;
        }
        if (c == '\n') {
            break;
        }
        if (c != '\\') {
            value += c;
            continue;
        }
        if (pos_ >= src_.size()) break;
        char e = advance();
        switch (e) {
            case 'n': value += '\n'; break;
            case 't': value += '\t'; break;
            case 'r': value += '\r'; break;
            case '0': value += '\0'; break;
            case '\\': value += '\\'; break;
            case '"': value += '"'; break;
            case '\'': value += '\''; break;
            case 'x': {
                std::string hex;
                for (int i = 0; i < 2 && pos_ < src_.size() &&
                                std::isxdigit(static_cast<unsigned char>(peek())); ++i) {
                    hex += advance();
                }
                if (!hex.empty()) value += static_cast<char>(std::stoi(hex, nullptr, 16));
                break;
            }
            case 'u': {
                if (peek() == '{') {
                    advance();
                    std::string hex;
                    while (pos_ < src_.size() && peek() != '}' &&
                           std::isxdigit(static_cast<unsigned char>(peek()))) {
                        hex += advance();
                    }
                    if (peek() == '}') advance();
                    if (!hex.empty()) {
                        uint32_t cp = static_cast<uint32_t>(std::stoul(hex, nullptr, 16));
                        // Encode as UTF-8.
                        if (cp < 0x80) {
                            value += static_cast<char>(cp);
                        } else if (cp < 0x800) {
                            value += static_cast<char>(0xC0 | (cp >> 6));
                            value += static_cast<char>(0x80 | (cp & 0x3F));
                        } else if (cp < 0x10000) {
                            value += static_cast<char>(0xE0 | (cp >> 12));
                            value += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                            value += static_cast<char>(0x80 | (cp & 0x3F));
                        } else {
                            value += static_cast<char>(0xF0 | (cp >> 18));
                            value += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
                            value += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                            value += static_cast<char>(0x80 | (cp & 0x3F));
                        }
                    }
                }
                break;
            }
            default:
                value += e;
                break;
        }
    }
    SourceLoc l = locFrom(start, sl, sc);
    if (!closed) errorAt(l, "unterminated string literal");

    Token t = make(Tok::StrLit, start, sl, sc, 0);
    t.text = value;
    tokens_.push_back(t);
}

void Lexer::lexChar() {
    size_t start = pos_;
    int sl = line_, sc = col_;
    advance(); // opening quote
    uint32_t cp = 0;
    int count = 0;
    bool closed = false;
    while (pos_ < src_.size()) {
        char c = peek();
        if (c == '\'') {
            advance();
            closed = true;
            break;
        }
        if (c == '\n') break;
        if (c == '\\') {
            advance();
            char e = advance();
            switch (e) {
                case 'n': cp = '\n'; break;
                case 't': cp = '\t'; break;
                case 'r': cp = '\r'; break;
                case '0': cp = 0; break;
                case '\\': cp = '\\'; break;
                case '\'': cp = '\''; break;
                case '"': cp = '"'; break;
                case 'u': {
                    if (peek() == '{') {
                        advance();
                        std::string hex;
                        while (pos_ < src_.size() && peek() != '}' &&
                               std::isxdigit(static_cast<unsigned char>(peek()))) {
                            hex += advance();
                        }
                        if (peek() == '}') advance();
                        if (!hex.empty()) cp = std::stoul(hex, nullptr, 16);
                    }
                    break;
                }
                default: cp = static_cast<unsigned char>(e); break;
            }
        } else {
            unsigned char b = static_cast<unsigned char>(advance());
            if (b < 0x80) {
                cp = b;
            } else if ((b & 0xE0) == 0xC0) {
                cp = b & 0x1F;
                if (pos_ < src_.size()) cp = (cp << 6) | (advance() & 0x3F);
            } else if ((b & 0xF0) == 0xE0) {
                cp = b & 0x0F;
                for (int i = 0; i < 2 && pos_ < src_.size(); ++i)
                    cp = (cp << 6) | (advance() & 0x3F);
            } else {
                cp = b & 0x07;
                for (int i = 0; i < 3 && pos_ < src_.size(); ++i)
                    cp = (cp << 6) | (advance() & 0x3F);
            }
        }
        ++count;
    }
    SourceLoc l = locFrom(start, sl, sc);
    if (!closed) errorAt(l, "unterminated character literal");
    if (count != 1) errorAt(l, "character literal must contain exactly one character");

    Token t = make(Tok::CharLit, start, sl, sc, 0);
    t.charVal = cp;
    tokens_.push_back(t);
}

void Lexer::lexIdentifier() {
    size_t start = pos_;
    int sl = line_, sc = col_;
    while (pos_ < src_.size() && isIdentChar(peek())) advance();
    // Qualified names: ns::name is lexed as one identifier (C++-style).
    while (peek() == ':' && peek(1) == ':' && isIdentStart(peek(2))) {
        advance();
        advance();
        while (pos_ < src_.size() && isIdentChar(peek())) advance();
    }
    std::string text = src_.substr(start, pos_ - start);
    auto it = keywordMap().find(text);
    Tok type = it == keywordMap().end() ? Tok::Ident : it->second;
    tokens_.push_back(make(type, start, sl, sc, 0));
}

void Lexer::lexPunctuation() {
    size_t start = pos_;
    int sl = line_, sc = col_;
    char c = advance();

    Tok type = Tok::End;
    switch (c) {
        case '(': type = Tok::LParen; break;
        case ')': type = Tok::RParen; break;
        case '{': type = Tok::LBrace; break;
        case '}': type = Tok::RBrace; break;
        case '[': type = Tok::LBracket; break;
        case ']': type = Tok::RBracket; break;
        case ',': type = Tok::Comma; break;
        case ';': type = Tok::Semi; break;
        case ':': type = Tok::Colon; break;
        case '.': type = Tok::Dot; break;
        case '?': type = Tok::Question; break;
        case '~': type = Tok::Tilde; break;
        case '#': type = Tok::Hash; break;
        case '@': type = Tok::At; break;
        case '+': type = match('=') ? Tok::PlusAssign : Tok::Plus; break;
        case '-': type = match('=') ? Tok::MinusAssign : (match('>') ? Tok::Arrow : Tok::Minus); break;
        case '*': type = match('=') ? Tok::StarAssign : Tok::Star; break;
        case '/': type = match('=') ? Tok::SlashAssign : Tok::Slash; break;
        case '%': type = match('=') ? Tok::PercentAssign : Tok::Percent; break;
        case '=':
            if (match('>')) type = Tok::Arrow;
            else type = match('=') ? Tok::EqEq : Tok::Assign;
            break;
        case '!': type = match('=') ? Tok::NotEq : Tok::Not; break;
        case '<': type = match('=') ? Tok::Le : (match('<') ? Tok::Shl : Tok::Lt); break;
        case '>': type = match('=') ? Tok::Ge : (match('>') ? Tok::Shr : Tok::Gt); break;
        case '&': type = match('&') ? Tok::AndAnd : Tok::Amp; break;
        case '|': type = match('|') ? Tok::OrOr : Tok::Pipe; break;
        case '^': type = Tok::Caret; break;
        default:
            errorAt(locFrom(start, sl, sc),
                    std::string("unexpected character '") + c + "'");
            tokens_.push_back(make(Tok::End, start, sl, sc, 1));
            return;
    }
    tokens_.push_back(make(type, start, sl, sc, 0));
}

std::vector<Token> Lexer::tokenize() {
    tokens_.clear();
    while (true) {
        skipWhitespaceAndComments();
        if (pos_ >= src_.size()) break;
        char c = peek();
        if (std::isdigit(static_cast<unsigned char>(c))) {
            lexNumber();
        } else if (c == '"') {
            lexString();
        } else if (c == '\'') {
            lexChar();
        } else if (isIdentStart(c)) {
            lexIdentifier();
            // Path-like directives (#connect (lib/*.cxi);) carry raw text up to ';' that the parser reads from the
            // source: skip it here so that "/*" in a glob is not taken for a comment.
            size_t n = tokens_.size();
            if (n >= 2 && tokens_[n - 1].type == Tok::Ident && tokens_[n - 2].type == Tok::Hash) {
                const std::string& d = tokens_[n - 1].text;
                if (d == "add" || d == "connect" || d == "addc" || d == "addcpp" || d == "link" || d == "addasset" || d == "entry") {
                    bool inQ = false;
                    size_t p = pos_;
                    while (p < src_.size()) {
                        char ch = src_[p];
                        if (ch == '"') inQ = !inQ;
                        else if (!inQ && (ch == ';' || ch == '\n')) break;
                        ++p;
                    }
                    if (p < src_.size() && src_[p] == ';') while (pos_ < p) advance();
                }
            }
        } else {
            lexPunctuation();
        }
    }
    Token end;
    end.type = Tok::End;
    end.loc = loc(1);
    tokens_.push_back(end);
    return tokens_;
}

} // namespace cxi
