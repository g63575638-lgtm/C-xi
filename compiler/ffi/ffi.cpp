#include "compiler/ffi/ffi.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <optional>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

#include "compiler/linker/linker.h"

namespace cxi {

#ifdef __APPLE__
static const char* kArch = "-arch x86_64 ";  // generated code is x86-64 (Rosetta 2 on Apple Silicon)
#else
static const char* kArch = "";
#endif

namespace {

// ===========================================================================
// Small utilities
// ===========================================================================

bool isFile(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

std::string dirName(const std::string& p) {
    size_t s = p.find_last_of('/');
    return s == std::string::npos ? "." : p.substr(0, s);
}

std::string baseName(const std::string& p) {
    size_t s = p.find_last_of('/');
    return s == std::string::npos ? p : p.substr(s + 1);
}

std::string stemName(const std::string& p) {
    std::string b = baseName(p);
    size_t d = b.rfind('.');
    return d == std::string::npos ? b : b.substr(0, d);
}

std::string extName(const std::string& p) {
    std::string b = baseName(p);
    size_t d = b.rfind('.');
    return d == std::string::npos ? "" : b.substr(d);
}

std::string realPath(const std::string& p) {
    if (char* rp = realpath(p.c_str(), nullptr)) {
        std::string r = rp;
        free(rp);
        return r;
    }
    return p;
}

std::string shellQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out.push_back(c);
    }
    out += "'";
    return out;
}

// Runs a command, capturing stdout. stderr goes to `errOut` when given.
int runCapture(const std::string& cmd, std::string& out, std::string* errOut = nullptr) {
    std::string errFile;
    std::string full = cmd;
    if (errOut) {
        char tmpl[] = "/tmp/cxi-ffi-err-XXXXXX";
        int fd = mkstemp(tmpl);
        if (fd >= 0) {
            close(fd);
            errFile = tmpl;
            full += " 2>" + shellQuote(errFile);
        }
    }
    FILE* p = popen(full.c_str(), "r");
    if (!p) return -1;
    char buf[65536];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof(buf), p)) > 0) out.append(buf, n);
    int rc = pclose(p);
    if (errOut && !errFile.empty()) {
        std::ifstream in(errFile);
        std::stringstream ss;
        ss << in.rdbuf();
        *errOut = ss.str();
        std::remove(errFile.c_str());
    }
    return rc;
}

void mkdirs(const std::string& dir) {
    std::string cmd = "mkdir -p " + shellQuote(dir);
    if (std::system(cmd.c_str()) != 0) {}
}

// ===========================================================================
// Tokens
// ===========================================================================

struct Tk {
    enum K { Id, Num, Str, Chr, Punct } k = Punct;
    std::string s;
    int file = 0;
};

struct Macro {
    std::vector<Tk> body;
    int file = 0;
    bool functionLike = false;
};

const std::set<std::string>& dropWords() {
    static const std::set<std::string> w = {
        "__extension__", "__restrict", "__restrict__", "restrict", "__inline", "__inline__",
        "_Noreturn", "__const", "__volatile__", "noexcept", "override", "final", "register",
        "_Thread_local", "__THROW", "__wur", "__nonnull", "__attribute_malloc__",
    };
    return w;
}

// ===========================================================================
// Scanner state
// ===========================================================================

struct ScanResult {
    std::vector<std::string> files;
    std::vector<bool> fileSystem;                   // flagged as system header
    std::vector<Tk> toks;
    std::map<std::string, Macro> macros;
};

std::vector<Tk> tokenizeText(const std::string& text, int file) {
    std::vector<Tk> out;
    size_t i = 0, n = text.size();
    while (i < n) {
        char c = text[i];
        if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
        Tk t;
        t.file = file;
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_' || c == '$') {
            size_t s = i;
            while (i < n && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_' || text[i] == '$')) ++i;
            t.k = Tk::Id;
            t.s = text.substr(s, i - s);
        } else if (std::isdigit(static_cast<unsigned char>(c)) ||
                   (c == '.' && i + 1 < n && std::isdigit(static_cast<unsigned char>(text[i + 1])))) {
            size_t s = i;
            while (i < n && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '.' ||
                             ((text[i] == '+' || text[i] == '-') && i > s &&
                              (text[i - 1] == 'e' || text[i - 1] == 'E' || text[i - 1] == 'p' || text[i - 1] == 'P') &&
                              !(text.size() > s + 1 && (text[s + 1] == 'x' || text[s + 1] == 'X') && (text[i-1]=='e'||text[i-1]=='E')))))
                ++i;
            t.k = Tk::Num;
            t.s = text.substr(s, i - s);
        } else if (c == '"' || c == '\'') {
            char q = c;
            size_t s = i++;
            while (i < n && text[i] != q) {
                if (text[i] == '\\' && i + 1 < n) ++i;
                ++i;
            }
            ++i;
            t.k = q == '"' ? Tk::Str : Tk::Chr;
            t.s = text.substr(s, std::min(i, n) - s);
        } else {
            t.k = Tk::Punct;
            if (c == ':' && i + 1 < n && text[i + 1] == ':') { t.s = "::"; i += 2; }
            else if (c == '-' && i + 1 < n && text[i + 1] == '>') { t.s = "->"; i += 2; }
            else if (c == '<' && i + 1 < n && text[i + 1] == '<') { t.s = "<<"; i += 2; }
            else if (c == '>' && i + 1 < n && text[i + 1] == '>' && false) { t.s = ">>"; i += 2; }
            else if (c == '.' && i + 2 < n && text[i + 1] == '.' && text[i + 2] == '.') { t.s = "..."; i += 3; }
            else if (c == '&' && i + 1 < n && text[i + 1] == '&') { t.s = "&&"; i += 2; }
            else if (c == '[' && i + 1 < n && text[i + 1] == '[') { t.s = "[["; i += 2; }
            else if (c == ']' && i + 1 < n && text[i + 1] == ']') { t.s = "]]"; i += 2; }
            else { t.s = std::string(1, c); ++i; }
        }
        out.push_back(std::move(t));
    }
    return out;
}

// Splits preprocessed output (with linemarkers and -dD defines) into tokens.
void scanPreprocessed(const std::string& text, ScanResult& r) {
    std::map<std::string, int> fileIds;
    int cur = 0;
    r.files.push_back("<unknown>");
    r.fileSystem.push_back(false);
    std::string chunk;
    auto flush = [&]() {
        if (chunk.empty()) return;
        auto toks = tokenizeText(chunk, cur);
        // Drop attribute-like noise while appending.
        for (size_t i = 0; i < toks.size(); ++i) {
            const Tk& t = toks[i];
            if (t.k == Tk::Id && (t.s == "__attribute__" || t.s == "__asm__" || t.s == "asm" ||
                                  t.s == "__declspec" || t.s == "__asm" || t.s == "alignas" ||
                                  t.s == "_Alignas" || t.s == "throw" || t.s == "__typeof__")) {
                if (t.s == "__typeof__") { r.toks.push_back(t); continue; }
                size_t j = i + 1;
                if (j < toks.size() && toks[j].s == "(") {
                    int depth = 0;
                    for (; j < toks.size(); ++j) {
                        if (toks[j].s == "(") ++depth;
                        else if (toks[j].s == ")") { if (--depth == 0) break; }
                    }
                    i = j;
                    continue;
                }
            }
            if (t.k == Tk::Id && t.s == "noexcept") {
                size_t j = i + 1;
                if (j < toks.size() && toks[j].s == "(") {
                    int depth = 0;
                    for (; j < toks.size(); ++j) {
                        if (toks[j].s == "(") ++depth;
                        else if (toks[j].s == ")") { if (--depth == 0) break; }
                    }
                    i = j;
                }
                continue;
            }
            if (t.k == Tk::Punct && t.s == "[[") {
                size_t j = i + 1;
                while (j < toks.size() && toks[j].s != "]]") ++j;
                i = j;
                continue;
            }
            if (t.k == Tk::Id && dropWords().count(t.s)) continue;
            r.toks.push_back(t);
        }
        chunk.clear();
    };

    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line[0] == '#') {
            if (line.compare(0, 2, "# ") == 0 && line.size() > 2 && std::isdigit(static_cast<unsigned char>(line[2]))) {
                flush();
                size_t q1 = line.find('"');
                size_t q2 = line.rfind('"');
                if (q1 != std::string::npos && q2 > q1) {
                    std::string name = line.substr(q1 + 1, q2 - q1 - 1);
                    bool sys = line.find(" 3", q2) != std::string::npos;
                    auto it = fileIds.find(name);
                    if (it == fileIds.end()) {
                        int id = static_cast<int>(r.files.size());
                        r.files.push_back(name);
                        r.fileSystem.push_back(sys);
                        fileIds[name] = id;
                        cur = id;
                    } else {
                        cur = it->second;
                    }
                }
                continue;
            }
            if (line.compare(0, 8, "#define ") == 0) {
                // #define NAME body   (object-like) / NAME(args) body (function-like)
                size_t p = 8;
                size_t s = p;
                while (p < line.size() && (std::isalnum(static_cast<unsigned char>(line[p])) || line[p] == '_')) ++p;
                std::string name = line.substr(s, p - s);
                Macro m;
                m.file = cur;
                if (p < line.size() && line[p] == '(') m.functionLike = true;
                else m.body = tokenizeText(line.substr(p), cur);
                if (!name.empty()) r.macros[name] = std::move(m);
                continue;
            }
            continue;  // #pragma, #undef, ...
        }
        chunk += line;
        chunk.push_back('\n');
    }
    flush();
}

// ===========================================================================
// Constant expression evaluation (enum values, macros)
// ===========================================================================

struct ConstVal {
    bool isFloat = false;
    bool isStr = false;
    int64_t i = 0;
    double f = 0;
    std::string s;
};

class ConstEval {
public:
    ConstEval(const std::map<std::string, Macro>& macros, const std::map<std::string, ConstVal>& names)
        : macros_(macros), names_(names) {}

    std::optional<ConstVal> eval(const std::vector<Tk>& toks) {
        toks_ = &toks;
        pos_ = 0;
        fail_ = false;
        depth_ = 0;
        ConstVal v = ternary();
        if (fail_ || pos_ != toks.size()) return std::nullopt;
        return v;
    }

private:
    const std::map<std::string, Macro>& macros_;
    const std::map<std::string, ConstVal>& names_;
    const std::vector<Tk>* toks_ = nullptr;
    size_t pos_ = 0;
    bool fail_ = false;
    int depth_ = 0;

    bool peekIs(const char* s) const {
        return pos_ < toks_->size() && (*toks_)[pos_].s == s;
    }
    static ConstVal mk(int64_t v) { ConstVal c; c.i = v; return c; }

    ConstVal ternary() {
        ConstVal c = binary(0);
        if (peekIs("?")) {
            ++pos_;
            ConstVal a = ternary();
            if (!peekIs(":")) { fail_ = true; return c; }
            ++pos_;
            ConstVal b = ternary();
            return c.i ? a : b;
        }
        return c;
    }

    static int prec(const std::string& op) {
        if (op == "||") return 1;
        if (op == "&&") return 2;
        if (op == "|") return 3;
        if (op == "^") return 4;
        if (op == "&") return 5;
        if (op == "==" || op == "!=") return 6;
        if (op == "<" || op == ">" || op == "<=" || op == ">=") return 7;
        if (op == "<<" || op == ">>") return 8;
        if (op == "+" || op == "-") return 9;
        if (op == "*" || op == "/" || op == "%") return 10;
        return -1;
    }

    // The tokenizer splits "||", "==", ">=", ... into single chars; rejoin here.
    std::string readOp() {
        if (pos_ >= toks_->size()) return "";
        const Tk& t = (*toks_)[pos_];
        if (t.k != Tk::Punct) return "";
        std::string op = t.s;
        auto next = [&](size_t k) -> std::string {
            return pos_ + k < toks_->size() && (*toks_)[pos_ + k].k == Tk::Punct ? (*toks_)[pos_ + k].s : "";
        };
        if ((op == "|" && next(1) == "|") || (op == "=" && next(1) == "=") ||
            (op == "!" && next(1) == "=") || (op == "<" && next(1) == "=") ||
            (op == ">" && next(1) == "=") || (op == ">" && next(1) == ">"))
            return op + next(1);
        if (op == "&&") return op;
        return op;
    }

    ConstVal binary(int minPrec) {
        ConstVal lhs = unary();
        while (!fail_) {
            std::string op = readOp();
            int p = prec(op);
            if (p < 0 || p < minPrec) break;
            size_t adv = op.size() == 2 && op != "&&" && op != "<<" ? 2 : 1;
            if (op == "&&" || op == "<<") adv = 1;
            if (op == "||" || op == "==" || op == "!=" || op == "<=" || op == ">=" || op == ">>") adv = 2;
            pos_ += adv;
            ConstVal rhs = binary(p + 1);
            lhs = apply(op, lhs, rhs);
        }
        return lhs;
    }

    ConstVal apply(const std::string& op, const ConstVal& a, const ConstVal& b) {
        if (a.isStr || b.isStr) { fail_ = true; return a; }
        if (a.isFloat || b.isFloat) {
            double x = a.isFloat ? a.f : static_cast<double>(a.i);
            double y = b.isFloat ? b.f : static_cast<double>(b.i);
            ConstVal r;
            if (op == "+") { r.isFloat = true; r.f = x + y; }
            else if (op == "-") { r.isFloat = true; r.f = x - y; }
            else if (op == "*") { r.isFloat = true; r.f = x * y; }
            else if (op == "/") { r.isFloat = true; r.f = y != 0 ? x / y : 0; }
            else fail_ = true;
            return r;
        }
        int64_t x = a.i, y = b.i;
        if (op == "+") return mk(x + y);
        if (op == "-") return mk(x - y);
        if (op == "*") return mk(x * y);
        if (op == "/") { if (!y) { fail_ = true; return a; } return mk(x / y); }
        if (op == "%") { if (!y) { fail_ = true; return a; } return mk(x % y); }
        if (op == "<<") return mk(static_cast<int64_t>(static_cast<uint64_t>(x) << (y & 63)));
        if (op == ">>") return mk(x >> (y & 63));
        if (op == "&") return mk(x & y);
        if (op == "|") return mk(x | y);
        if (op == "^") return mk(x ^ y);
        if (op == "&&") return mk(x && y);
        if (op == "||") return mk(x || y);
        if (op == "==") return mk(x == y);
        if (op == "!=") return mk(x != y);
        if (op == "<") return mk(x < y);
        if (op == ">") return mk(x > y);
        if (op == "<=") return mk(x <= y);
        if (op == ">=") return mk(x >= y);
        fail_ = true;
        return a;
    }

    ConstVal unary() {
        if (pos_ >= toks_->size()) { fail_ = true; return ConstVal(); }
        const Tk& t = (*toks_)[pos_];
        if (t.k == Tk::Punct) {
            if (t.s == "-") { ++pos_; ConstVal v = unary(); if (v.isFloat) v.f = -v.f; else v.i = -v.i; return v; }
            if (t.s == "+") { ++pos_; return unary(); }
            if (t.s == "~") { ++pos_; ConstVal v = unary(); v.i = ~v.i; return v; }
            if (t.s == "!") { ++pos_; ConstVal v = unary(); v.i = !v.i; return v; }
            if (t.s == "(") {
                ++pos_;
                // Cast like (unsigned long)5 or (int)x: skip type words.
                size_t save = pos_;
                bool allWords = true;
                while (pos_ < toks_->size() && (*toks_)[pos_].s != ")") {
                    const Tk& w = (*toks_)[pos_];
                    static const std::set<std::string> tw = {"unsigned", "signed", "long", "int", "short", "char", "double", "float", "const"};
                    if (!(w.k == Tk::Id && tw.count(w.s))) { allWords = false; break; }
                    ++pos_;
                }
                if (allWords && pos_ > save && pos_ < toks_->size()) {
                    ++pos_;  // ')'
                    return unary();
                }
                pos_ = save;
                ConstVal v = ternary();
                if (!peekIs(")")) { fail_ = true; return v; }
                ++pos_;
                return v;
            }
            fail_ = true;
            return ConstVal();
        }
        ++pos_;
        if (t.k == Tk::Num) return parseNumber(t.s);
        if (t.k == Tk::Chr) {
            ConstVal v;
            if (t.s.size() >= 3) {
                if (t.s[1] == '\\' && t.s.size() >= 4) {
                    switch (t.s[2]) {
                        case 'n': v.i = '\n'; break;
                        case 't': v.i = '\t'; break;
                        case 'r': v.i = '\r'; break;
                        case '0': v.i = 0; break;
                        default: v.i = t.s[2];
                    }
                } else v.i = static_cast<unsigned char>(t.s[1]);
            }
            return v;
        }
        if (t.k == Tk::Str) {
            ConstVal v;
            v.isStr = true;
            std::string body = t.s.substr(1, t.s.size() >= 2 ? t.s.size() - 2 : 0);
            std::string un;
            for (size_t i = 0; i < body.size(); ++i) {
                if (body[i] == '\\' && i + 1 < body.size()) {
                    ++i;
                    switch (body[i]) {
                        case 'n': un.push_back('\n'); break;
                        case 't': un.push_back('\t'); break;
                        case '"': un.push_back('"'); break;
                        case '\\': un.push_back('\\'); break;
                        default: un.push_back(body[i]);
                    }
                } else un.push_back(body[i]);
            }
            v.s = un;
            // Adjacent string literals concatenate.
            while (pos_ < toks_->size() && (*toks_)[pos_].k == Tk::Str) {
                ConstVal more = unary();
                v.s += more.s;
            }
            return v;
        }
        if (t.k == Tk::Id) {
            auto n = names_.find(t.s);
            if (n != names_.end()) return n->second;
            auto m = macros_.find(t.s);
            if (m != macros_.end() && !m->second.functionLike && depth_ < 16) {
                ++depth_;
                ConstEval sub(macros_, names_);
                sub.depth_ = depth_;
                auto r = sub.eval(m->second.body);
                --depth_;
                if (r) return *r;
            }
        }
        fail_ = true;
        return ConstVal();
    }

    ConstVal parseNumber(const std::string& s) {
        ConstVal v;
        std::string t = s;
        bool hex = t.size() > 1 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X');
        bool bin = t.size() > 1 && t[0] == '0' && (t[1] == 'b' || t[1] == 'B');
        bool isF = !hex && (t.find('.') != std::string::npos || t.find('e') != std::string::npos ||
                            t.find('E') != std::string::npos);
        // Strip suffixes.
        while (!t.empty() && (std::tolower(static_cast<unsigned char>(t.back())) == 'u' ||
                              std::tolower(static_cast<unsigned char>(t.back())) == 'l' ||
                              (isF && std::tolower(static_cast<unsigned char>(t.back())) == 'f')))
            t.pop_back();
        if (isF) { v.isFloat = true; v.f = std::strtod(t.c_str(), nullptr); }
        else if (bin) v.i = static_cast<int64_t>(std::strtoull(t.c_str() + 2, nullptr, 2));
        else v.i = static_cast<int64_t>(std::strtoull(t.c_str(), nullptr, 0));
        return v;
    }
};

// ===========================================================================
// Type classification
// ===========================================================================

struct FType {
    enum K { Unsupported, Void, Bool, Int, Float, Str, Handle, Vec } k = Unsupported;
    int bits = 64;
    bool sign = true;
    std::string cast;          // C/C++ type text used in casts (without reference)
    bool refHandle = false;    // `T&` where T is a class: pass pointer, deref in the shim
    bool stdString = false;    // std::string / string_view (vs const char*)
    bool stringView = false;
    bool constChar = true;     // const char* (vs char*)
    int elem = 0;              // Vec: 0 int, 1 float, 2 str
    std::string elemCast;      // Vec element C++ type
    std::string why;           // reason when unsupported

    std::string cxi(bool isReturn) const {
        switch (k) {
            case Void: return "void";
            case Bool: return "bool";
            case Int: return "i64";
            case Float: return "f64";
            case Str: return "str";
            case Handle: return "i64";
            case Vec: return elem == 0 ? "list<i64>" : elem == 1 ? "list<f64>" : "list<str>";
            default: return isReturn ? "void" : "i64";
        }
    }
};

struct Scanner {
    ScanResult res;
    std::map<std::string, std::vector<Tk>> typedefs;
    std::map<std::string, ConstVal> consts;     // enumerators + macro constants
    std::map<std::string, int> constFile;
    std::set<std::string> enumTypes;
    std::set<std::string> fnPtrTypedefs;

    const std::set<std::string>& qualifiers() {
        static const std::set<std::string> q = {"const", "volatile", "struct", "class", "union", "enum",
                                                "typename", "static", "inline", "extern", "constexpr",
                                                "virtual", "explicit", "friend", "mutable"};
        return q;
    }

    static std::string joinToks(const std::vector<Tk>& v) {
        std::string s;
        for (size_t i = 0; i < v.size(); ++i) {
            if (i) {
                const std::string& a = v[i - 1].s;
                const std::string& b = v[i].s;
                bool glue = (a == "::" || b == "::" || b == "*" || b == "&" || b == "<" || a == "<" ||
                             b == ">" || b == "," || a == "&&" || b == "&&");
                if (!glue) s += " ";
            }
            s += v[i].s;
        }
        return s;
    }

    FType classify(std::vector<Tk> toks, int depth = 0) {
        FType t;
        if (depth > 12) { t.why = "type nesting too deep"; return t; }
        // Peel qualifiers and decorations.
        bool isConst = false;
        std::vector<Tk> core;
        int ptr = 0;
        bool ref = false;
        for (size_t i = 0; i < toks.size(); ++i) {
            const Tk& x = toks[i];
            if (x.k == Tk::Id && x.s == "const") { isConst = true; continue; }
            if (x.k == Tk::Id && qualifiers().count(x.s)) continue;
            if (x.k == Tk::Punct && x.s == "*") { ++ptr; continue; }
            if (x.k == Tk::Punct && (x.s == "&" || x.s == "&&")) { ref = true; continue; }
            core.push_back(x);
        }
        if (core.empty()) { t.why = "empty type"; return t; }
        // Pointers inside the original token list: keep text for casting.
        std::vector<Tk> castToks;
        for (const Tk& x : toks) {
            if (x.k == Tk::Punct && (x.s == "&" || x.s == "&&")) continue;
            if (x.k == Tk::Id && (x.s == "static" || x.s == "inline" || x.s == "extern" ||
                                  x.s == "constexpr" || x.s == "virtual" || x.s == "explicit"))
                continue;
            castToks.push_back(x);
        }
        std::string castText = joinToks(castToks);

        // Single identifier typedef?
        std::string name;
        for (const Tk& x : core) name += x.s;
        if (name.compare(0, 5, "std::") == 0) name = name.substr(5);

        if (core.size() >= 1 && (name == "string" || name == "basic_string<char>" ||
                                 name == "string_view" || name == "basic_string_view<char>")) {
            t.k = FType::Str;
            t.stdString = true;
            t.stringView = name.find("view") != std::string::npos;
            if (ptr > 0) { t.k = FType::Handle; t.cast = castText; }
            t.cast = castText;
            return t;
        }
        if (name.compare(0, 7, "vector<") == 0 && name.back() == '>') {
            // Element type
            std::vector<Tk> inner;
            int angle = 0;
            bool started = false;
            for (const Tk& x : core) {
                if (x.s == "<") { if (angle++ == 0) { started = true; continue; } }
                else if (x.s == ">") { if (--angle == 0) break; }
                if (started) inner.push_back(x);
            }
            std::vector<Tk> innerNoStd = inner;
            FType e = classify(innerNoStd, depth + 1);
            if (ptr == 0 && (e.k == FType::Int || e.k == FType::Float || e.k == FType::Str || e.k == FType::Bool)) {
                t.k = FType::Vec;
                t.elem = e.k == FType::Float ? 1 : e.k == FType::Str ? 2 : 0;
                t.elemCast = joinToks(inner);
                t.cast = castText;
                return t;
            }
            t.why = "unsupported vector element type";
            return t;
        }

        if (core.size() == 1 && core[0].k == Tk::Id) {
            auto it = typedefs.find(core[0].s);
            if (it == typedefs.end() && name != core[0].s) it = typedefs.find(name);
            if (it != typedefs.end() && !(fnPtrTypedefs.count(core[0].s))) {
                std::vector<Tk> expanded = it->second;
                for (int i = 0; i < ptr; ++i) { Tk s; s.k = Tk::Punct; s.s = "*"; expanded.push_back(s); }
                if (isConst) { Tk c; c.k = Tk::Id; c.s = "const"; expanded.insert(expanded.begin(), c); }
                if (ref) { Tk a; a.k = Tk::Punct; a.s = "&"; expanded.push_back(a); }
                FType r = classify(expanded, depth + 1);
                // Keep the user's spelling for casts so that enum / typedef names survive.
                if (r.k == FType::Int || r.k == FType::Bool || r.k == FType::Float) r.cast = castText;
                return r;
            }
            if (fnPtrTypedefs.count(core[0].s)) {
                t.k = FType::Handle;
                t.cast = castText;
                return t;
            }
        }

        // Builtin specifier combinations.
        int longs = 0, shorts = 0;
        bool uns = false, sgn = false, hasInt = false, hasChar = false, hasFloat = false,
             hasDouble = false, hasVoid = false, hasBool = false, other = false;
        for (const Tk& x : core) {
            if (x.s == "unsigned") uns = true;
            else if (x.s == "signed" || x.s == "__signed__") sgn = true;
            else if (x.s == "long") ++longs;
            else if (x.s == "short") ++shorts;
            else if (x.s == "int") hasInt = true;
            else if (x.s == "char") hasChar = true;
            else if (x.s == "float") hasFloat = true;
            else if (x.s == "double") hasDouble = true;
            else if (x.s == "void") hasVoid = true;
            else if (x.s == "bool" || x.s == "_Bool") hasBool = true;
            else other = true;
        }
        (void)sgn;
        if (!other) {
            if (hasVoid) {
                if (ptr == 0) { t.k = FType::Void; return t; }
                t.k = FType::Handle;
                t.cast = castText;
                return t;
            }
            if (hasChar && ptr == 1 && !uns && !sgn && !ref) {
                t.k = FType::Str;
                t.constChar = isConst;
                t.cast = castText;
                return t;
            }
            if (ptr > 0) { t.k = FType::Handle; t.cast = castText; return t; }
            if (ref && !isConst) { t.why = "non-const reference to a primitive"; return t; }
            t.cast = castText;
            if (hasBool) { t.k = FType::Bool; return t; }
            if (hasFloat || hasDouble) {
                if (longs > 0) { t.why = "long double"; return t; }
                t.k = FType::Float;
                t.bits = hasFloat ? 32 : 64;
                return t;
            }
            t.k = FType::Int;
            t.sign = !uns;
            if (hasChar) t.bits = 8;
            else if (shorts) t.bits = 16;
            else if (longs) t.bits = 64;
            else t.bits = 32;
            return t;
        }

        // Named type: enum / opaque class / unknown.
        std::string tname = core.back().s;
        if (enumTypes.count(tname) && ptr == 0) {
            t.k = FType::Int;
            t.cast = castText;
            return t;
        }
        if (ptr > 0) { t.k = FType::Handle; t.cast = castText; return t; }
        if (ref) {
            t.k = FType::Handle;
            t.refHandle = true;
            // type without reference
            t.cast = joinToks(core);
            return t;
        }
        t.why = "class/struct passed by value (" + joinToks(core) + ")";
        return t;
    }

    // ----- declaration parsing --------------------------------------------------

    struct Decl {
        std::string name;
        std::string ns;           // "a::b" or ""
        FType ret;
        std::vector<FType> params;
        std::vector<bool> hasDefault;
        std::string retWhy;
        int file = 0;
        bool isStatic = false;
        bool unsupportedParam = false;
        std::string why;
    };

    std::vector<Decl> decls;
    int skipped = 0;
    std::vector<std::string> skippedWhy;

    size_t matching(size_t i, const char* open, const char* close) {
        int depth = 0;
        for (size_t j = i; j < res.toks.size(); ++j) {
            const std::string& s = res.toks[j].s;
            if (res.toks[j].k != Tk::Punct) continue;
            if (s == open) ++depth;
            else if (s == close) { if (--depth == 0) return j; }
        }
        return res.toks.size();
    }

    // End (exclusive) of the declaration starting at i.
    size_t itemEnd(size_t i) {
        int paren = 0, bracket = 0;
        for (size_t j = i; j < res.toks.size(); ++j) {
            const Tk& t = res.toks[j];
            if (t.k != Tk::Punct) continue;
            if (t.s == "(") ++paren;
            else if (t.s == ")") --paren;
            else if (t.s == "[") ++bracket;
            else if (t.s == "]") --bracket;
            else if (paren == 0 && bracket == 0) {
                if (t.s == ";") return j + 1;
                if (t.s == "{") {
                    size_t m = matching(j, "{", "}");
                    size_t k = m + 1;
                    if (k < res.toks.size() && res.toks[k].s == ";") ++k;
                    return k;
                }
                if (t.s == "}") return j;  // end of enclosing block
            }
        }
        return res.toks.size();
    }

    void parseRange(size_t i, size_t end, const std::string& ns) {
        while (i < end) {
            const Tk& t = res.toks[i];
            size_t before = i;
            if (t.k == Tk::Punct && (t.s == ";" || t.s == "}")) { ++i; continue; }
            if (t.k == Tk::Id) {
                if (t.s == "extern" && i + 1 < end && res.toks[i + 1].k == Tk::Str) {
                    i += 2;
                    if (i < end && res.toks[i].s == "{") {
                        size_t m = matching(i, "{", "}");
                        parseRange(i + 1, std::min(m, end), ns);
                        i = m + 1;
                    }
                    continue;
                }
                if (t.s == "namespace") {
                    size_t j = i + 1;
                    std::string name;
                    while (j < end && res.toks[j].s != "{" && res.toks[j].s != ";" && res.toks[j].s != "=") {
                        if (res.toks[j].k == Tk::Id || res.toks[j].s == "::") name += res.toks[j].s;
                        ++j;
                    }
                    if (j < end && res.toks[j].s == "{") {
                        size_t m = matching(j, "{", "}");
                        std::string childNs = name.empty() ? ns : (ns.empty() ? name : ns + "::" + name);
                        // Do not descend into implementation namespaces of the standard library.
                        if (!(name.compare(0, 2, "__") == 0 || name == "detail" || name == "internal"))
                            parseRange(j + 1, std::min(m, end), childNs);
                        i = m + 1;
                    } else {
                        i = itemEnd(i);
                    }
                    continue;
                }
                if (t.s == "template") {
                    // Skip the template header and the declaration it introduces.
                    size_t j = i + 1;
                    if (j < end && res.toks[j].s == "<") {
                        int angle = 0;
                        for (; j < end; ++j) {
                            if (res.toks[j].s == "<") ++angle;
                            else if (res.toks[j].s == ">") { if (--angle == 0) { ++j; break; } }
                        }
                    }
                    i = itemEnd(j);
                    continue;
                }
                if (t.s == "typedef") { parseTypedef(i); i = itemEnd(i); continue; }
                if (t.s == "using") {
                    parseUsing(i);
                    i = itemEnd(i);
                    continue;
                }
                if (t.s == "enum") {
                    parseEnum(i, ns);
                    i = itemEnd(i);
                    continue;
                }
                if ((t.s == "struct" || t.s == "class" || t.s == "union") && i + 1 < end) {
                    // Definition or forward declaration: skipped (opaque).
                    size_t e = itemEnd(i);
                    // `struct X name(...)` function returning struct type is rare; only skip if
                    // this is a definition or forward declaration.
                    bool isDef = false;
                    for (size_t j = i; j < e && j < i + 6; ++j)
                        if (res.toks[j].s == "{" || res.toks[j].s == ";" || res.toks[j].s == ":") { isDef = true; break; }
                    if (isDef) { i = e; continue; }
                }
                if (t.s == "static_assert" || t.s == "_Static_assert") { i = itemEnd(i); continue; }
            }
            parseDeclaration(i, ns);
            i = std::max(itemEnd(i), before + 1);
        }
    }

    void parseTypedef(size_t i) {
        size_t e = itemEnd(i);
        // typedef <type tokens> NAME ;   | typedef ret (*NAME)(...) ;
        std::vector<Tk> body;
        for (size_t j = i + 1; j < e; ++j) body.push_back(res.toks[j]);
        if (!body.empty() && body.back().s == ";") body.pop_back();
        // Function pointer typedef?
        for (size_t j = 0; j + 2 < body.size(); ++j) {
            if (body[j].s == "(" && body[j + 1].s == "*" && j + 2 < body.size() && body[j + 2].k == Tk::Id) {
                fnPtrTypedefs.insert(body[j + 2].s);
                typedefs[body[j + 2].s] = {Tk{Tk::Id, "void", 0}, Tk{Tk::Punct, "*", 0}};
                return;
            }
        }
        // struct/enum with a body:  typedef struct [Tag] { ... } Name;
        size_t brace = std::string::npos;
        for (size_t j = 0; j < body.size(); ++j) if (body[j].s == "{") { brace = j; break; }
        if (brace != std::string::npos) {
            // Find matching closing brace inside body.
            int depth = 0;
            size_t close = brace;
            for (size_t j = brace; j < body.size(); ++j) {
                if (body[j].s == "{") ++depth;
                else if (body[j].s == "}") { if (--depth == 0) { close = j; break; } }
            }
            std::string name;
            for (size_t j = close + 1; j < body.size(); ++j)
                if (body[j].k == Tk::Id) name = body[j].s;
            bool isEnum = !body.empty() && body[0].s == "enum";
            if (isEnum) {
                std::vector<Tk> toks(res.toks.begin() + static_cast<long>(i + 1 + brace + 1),
                                     res.toks.begin() + static_cast<long>(i + 1 + close));
                parseEnumerators(toks, "");
                if (!name.empty()) {
                    enumTypes.insert(name);
                    typedefs[name] = {Tk{Tk::Id, "int", 0}};
                }
            } else if (!name.empty()) {
                // Opaque struct: the typedef name stands for the struct.
                typedefs[name] = {Tk{Tk::Id, "struct", 0}, Tk{Tk::Id, name + "_struct_", 0}};
                typedefs.erase(name);  // leave unknown => classified as opaque
            }
            return;
        }
        // Simple typedef: last identifier is the new name (before array/paren suffixes).
        size_t nameIdx = body.size();
        for (size_t j = body.size(); j-- > 0;) {
            if (body[j].k == Tk::Id) { nameIdx = j; break; }
        }
        if (nameIdx == body.size() || nameIdx == 0) return;
        std::vector<Tk> under(body.begin(), body.begin() + static_cast<long>(nameIdx));
        // Array typedef (name[...]) is not representable.
        if (nameIdx + 1 < body.size() && body[nameIdx + 1].s == "[") return;
        // typedef struct Foo Foo;  /  typedef enum Color Color;  => nothing to alias.
        {
            std::vector<Tk> stripped;
            for (const Tk& u : under)
                if (!(u.k == Tk::Id && (u.s == "struct" || u.s == "union" || u.s == "class" || u.s == "enum")))
                    stripped.push_back(u);
            if (stripped.size() == 1 && stripped[0].s == body[nameIdx].s) return;
        }
        typedefs[body[nameIdx].s] = under;
    }

    void parseUsing(size_t i) {
        size_t e = itemEnd(i);
        if (i + 3 < e && res.toks[i + 1].k == Tk::Id && res.toks[i + 2].s == "=") {
            std::vector<Tk> under;
            for (size_t j = i + 3; j < e && res.toks[j].s != ";"; ++j) under.push_back(res.toks[j]);
            typedefs[res.toks[i + 1].s] = under;
        }
    }

    void parseEnumerators(const std::vector<Tk>& toks, const std::string& enumName) {
        int64_t next = 0;
        size_t i = 0;
        while (i < toks.size()) {
            if (toks[i].k != Tk::Id) { ++i; continue; }
            std::string name = toks[i].s;
            ++i;
            std::vector<Tk> expr;
            if (i < toks.size() && toks[i].s == "=") {
                ++i;
                int depth = 0;
                while (i < toks.size() && !(depth == 0 && toks[i].s == ",")) {
                    if (toks[i].s == "(") ++depth;
                    else if (toks[i].s == ")") --depth;
                    expr.push_back(toks[i]);
                    ++i;
                }
                ConstEval ev(res.macros, consts);
                auto v = ev.eval(expr);
                if (v && !v->isFloat && !v->isStr) next = v->i;
            }
            ConstVal cv;
            cv.i = next;
            consts[name] = cv;
            constFile[name] = toks[std::min(i, toks.size() - 1)].file;
            if (!enumName.empty()) {
                consts[enumName + "::" + name] = cv;
                constFile[enumName + "::" + name] = constFile[name];
            }
            ++next;
            if (i < toks.size() && toks[i].s == ",") ++i;
        }
    }

    void parseEnum(size_t i, const std::string& ns) {
        (void)ns;
        size_t j = i + 1;
        if (j < res.toks.size() && (res.toks[j].s == "class" || res.toks[j].s == "struct")) ++j;
        std::string name;
        if (j < res.toks.size() && res.toks[j].k == Tk::Id && res.toks[j].s != "{") { name = res.toks[j].s; ++j; }
        while (j < res.toks.size() && res.toks[j].s != "{" && res.toks[j].s != ";") ++j;
        if (name.size()) enumTypes.insert(name);
        if (j < res.toks.size() && res.toks[j].s == "{") {
            size_t m = matching(j, "{", "}");
            std::vector<Tk> inner(res.toks.begin() + static_cast<long>(j + 1), res.toks.begin() + static_cast<long>(m));
            parseEnumerators(inner, name);
        }
    }

    void parseDeclaration(size_t i, const std::string& ns) {
        size_t e = itemEnd(i);
        int paren = 0, angle = 0;
        size_t p = std::string::npos;
        for (size_t j = i; j < e; ++j) {
            const Tk& t = res.toks[j];
            if (t.k != Tk::Punct) continue;
            if (t.s == "=" && paren == 0) return;  // variable with initializer
            if (t.s == "<") ++angle;
            else if (t.s == ">") { if (angle > 0) --angle; }
            else if (t.s == "(" && paren == 0 && angle == 0) { p = j; break; }
            else if (t.s == "{" ) break;
            if (t.s == "(") ++paren;
            if (t.s == ")") --paren;
        }
        if (p == std::string::npos || p == i) return;
        const Tk& nameTok = res.toks[p - 1];
        if (nameTok.k != Tk::Id) return;
        if (p >= 2 && res.toks[p - 2].s == "::") return;       // Class::method definition
        if (p >= 2 && (res.toks[p - 2].s == "~" || res.toks[p - 2].s == "operator")) return;
        if (nameTok.s == "operator" || nameTok.s.compare(0, 8, "operator") == 0) return;
        if (nameTok.s.compare(0, 2, "__") == 0) return;
        if (!nameTok.s.empty() && nameTok.s[0] == '_') return;
        if (nameTok.s == "main") return;

        size_t q = matching(p, "(", ")");
        if (q >= res.toks.size()) return;

        // Specifiers (return type).
        std::vector<Tk> specs(res.toks.begin() + static_cast<long>(i), res.toks.begin() + static_cast<long>(p - 1));
        bool isStatic = false;
        std::vector<Tk> retToks;
        for (const Tk& s : specs) {
            if (s.k == Tk::Id && s.s == "static") { isStatic = true; continue; }
            retToks.push_back(s);
        }
        // Drop an `extern` / `inline` etc. — classify() strips them. A declaration without any
        // type tokens is a constructor/destructor or a macro leftover.
        bool hasType = false;
        for (const Tk& s : retToks) {
            if (!(s.k == Tk::Id && qualifiers().count(s.s))) hasType = true;
        }
        if (!hasType) return;

        // Trailing return type or pure-virtual / deleted functions are not supported.
        for (size_t j = q + 1; j < e; ++j) {
            if (res.toks[j].s == "{") break;  // function body: not part of the declarator
            if (res.toks[j].s == "->") return;
            if (res.toks[j].s == "=" && j + 1 < e && (res.toks[j + 1].s == "0" || res.toks[j + 1].s == "delete")) return;
        }

        Decl d;
        d.name = nameTok.s;
        d.ns = ns;
        d.file = nameTok.file;
        d.isStatic = isStatic;
        d.ret = classify(retToks);

        // Parameters.
        std::vector<std::vector<Tk>> parts;
        std::vector<Tk> cur;
        int pd = 0, ad = 0;
        for (size_t j = p + 1; j < q; ++j) {
            const Tk& t = res.toks[j];
            if (t.k == Tk::Punct) {
                if (t.s == "(" || t.s == "[") ++pd;
                else if (t.s == ")" || t.s == "]") --pd;
                else if (t.s == "<") ++ad;
                else if (t.s == ">") { if (ad > 0) --ad; }
                else if (t.s == "," && pd == 0 && ad == 0) { parts.push_back(cur); cur.clear(); continue; }
            }
            cur.push_back(t);
        }
        if (!cur.empty()) parts.push_back(cur);

        if (parts.size() == 1 && parts[0].size() == 1 && parts[0][0].s == "void") parts.clear();
        for (auto& part : parts) {
            bool def = false;
            std::vector<Tk> typeToks;
            int depth = 0;
            for (size_t j = 0; j < part.size(); ++j) {
                if (part[j].s == "(" || part[j].s == "<" || part[j].s == "[") ++depth;
                if (part[j].s == ")" || part[j].s == ">" || part[j].s == "]") --depth;
                if (part[j].s == "=" && depth == 0) { def = true; break; }
                typeToks.push_back(part[j]);
            }
            if (typeToks.size() == 1 && typeToks[0].s == "...") { d.unsupportedParam = true; d.why = "variadic"; break; }
            // Function-pointer parameter: ret (*name)(args)
            bool fnptr = false;
            for (size_t j = 0; j + 1 < typeToks.size(); ++j)
                if (typeToks[j].s == "(" && typeToks[j + 1].s == "*") fnptr = true;
            if (fnptr) { d.unsupportedParam = true; d.why = "function pointer parameter"; break; }
            // Removes the parameter name: a trailing identifier that is not a type word.
            auto stripName = [&]() {
                if (typeToks.size() >= 2 && typeToks.back().k == Tk::Id) {
                    const std::string& last = typeToks.back().s;
                    static const std::set<std::string> typeWords = {"int", "char", "long", "short", "float",
                                                                    "double", "unsigned", "signed", "bool",
                                                                    "void", "_Bool", "const"};
                    bool prevIsTypeEnd = true;
                    const Tk& prev = typeToks[typeToks.size() - 2];
                    if (prev.s == "::" || prev.s == "<" || prev.s == ",") prevIsTypeEnd = false;
                    // `unsigned x` / `long x` -> x is a name; `unsigned` alone is a type.
                    if (!typeWords.count(last) && prevIsTypeEnd) typeToks.pop_back();
                }
            };
            // Array parameter T name[] => pointer.
            bool isArray = false;
            for (size_t j = 0; j < typeToks.size(); ++j) {
                if (typeToks[j].s == "[") { typeToks.resize(j); isArray = true; break; }
            }
            stripName();
            if (isArray) {
                Tk star; star.k = Tk::Punct; star.s = "*";
                typeToks.push_back(star);
            }
            FType ft = classify(typeToks);
            d.params.push_back(ft);
            d.hasDefault.push_back(def);
            if (ft.k == FType::Unsupported || ft.k == FType::Void) {
                d.unsupportedParam = true;
                d.why = ft.why.empty() ? "unsupported parameter type" : ft.why;
            }
        }
        if (d.ret.k == FType::Unsupported) {
            d.unsupportedParam = true;
            d.why = d.ret.why.empty() ? "unsupported return type" : d.ret.why;
        }
        decls.push_back(std::move(d));
    }
};

// ===========================================================================
// Shim generation
// ===========================================================================

const char* kShimPrelude = R"(/* Generated by the C Xi compiler: bindings for a C/C++ library. Do not edit. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef struct CxiStr { int64_t len; char data[1]; } CxiStr;
typedef struct CxiList { int64_t len; int64_t cap; int64_t elemSize; char* data; } CxiList;
#ifdef __cplusplus
extern "C" {
#endif
CxiStr* cxi_str_new(const char* p, int64_t len);
void* cxi_list_new(int64_t elemSize);
void cxi_list_push(void* list, void* elem);
#ifdef __cplusplus
}
#endif
static const char* cxi__cs(CxiStr* s) { return s ? s->data : ""; }
static CxiStr* cxi__rs(const char* c) { return c ? cxi_str_new(c, (int64_t)strlen(c)) : cxi_str_new("", 0); }
#ifdef __cplusplus
#include <string>
#include <string_view>
#include <vector>
static std::string cxi__ss(CxiStr* s) { return s ? std::string(s->data, (size_t)s->len) : std::string(); }
static std::string_view cxi__sv(CxiStr* s) { return s ? std::string_view(s->data, (size_t)s->len) : std::string_view(); }
static CxiStr* cxi__rss(const std::string& s) { return cxi_str_new(s.data(), (int64_t)s.size()); }
static CxiStr* cxi__rsv(std::string_view s) { return cxi_str_new(s.data(), (int64_t)s.size()); }
template <class T> static std::vector<T> cxi__vnum(CxiList* l) {
    std::vector<T> v;
    if (!l) return v;
    for (int64_t i = 0; i < l->len; ++i) {
        if (l->elemSize == 8) {
            if (std::is_floating_point<T>::value) v.push_back((T)((double*)l->data)[i]);
            else v.push_back((T)((int64_t*)l->data)[i]);
        } else if (l->elemSize == 4) {
            if (std::is_floating_point<T>::value) v.push_back((T)((float*)l->data)[i]);
            else v.push_back((T)((int32_t*)l->data)[i]);
        } else v.push_back((T)l->data[i]);
    }
    return v;
}
static std::vector<std::string> cxi__vstr(CxiList* l) {
    std::vector<std::string> v;
    if (!l) return v;
    for (int64_t i = 0; i < l->len; ++i) v.push_back(cxi__ss(((CxiStr**)l->data)[i]));
    return v;
}
template <class V> static CxiList* cxi__rnum(const V& v, int isFloat) {
    CxiList* l = (CxiList*)cxi_list_new(8);
    for (auto& x : v) {
        if (isFloat) { double d = (double)x; cxi_list_push(l, &d); }
        else { int64_t n = (int64_t)x; cxi_list_push(l, &n); }
    }
    return l;
}
template <class V> static CxiList* cxi__rstr(const V& v) {
    CxiList* l = (CxiList*)cxi_list_new(8);
    for (auto& x : v) { CxiStr* s = cxi__rss(x); cxi_list_push(l, &s); }
    return l;
}
#endif
)";

std::string cParamDecl(const FType& t, const std::string& name) {
    switch (t.k) {
        case FType::Float: return "double " + name;
        case FType::Str: return "CxiStr* " + name;
        case FType::Vec: return "CxiList* " + name;
        default: return "int64_t " + name;
    }
}

std::string argExpr(const FType& t, const std::string& v, bool cpp) {
    switch (t.k) {
        case FType::Bool: return "(" + v + " != 0)";
        case FType::Int: return "((" + t.cast + ")" + v + ")";
        case FType::Float: return "((" + t.cast + ")" + v + ")";
        case FType::Str:
            if (t.stdString) {
                if (t.stringView) return "cxi__sv(" + v + ")";
                return "cxi__ss(" + v + ")";
            }
            if (t.constChar) return "cxi__cs(" + v + ")";
            return "((char*)cxi__cs(" + v + "))";
        case FType::Handle:
            if (t.refHandle) return "(*(" + t.cast + "*)(intptr_t)" + v + ")";
            return "((" + t.cast + ")(intptr_t)" + v + ")";
        case FType::Vec:
            if (t.elem == 2) return "cxi__vstr(" + v + ")";
            return "cxi__vnum<" + t.elemCast + ">(" + v + ")";
        default: (void)cpp; return v;
    }
}

} // namespace

// ===========================================================================
// FfiBuilder
// ===========================================================================

namespace {

std::string cppHeaderToC(const std::string& name) {
    static const std::map<std::string, std::string> m = {
        {"cmath", "math.h"},     {"cstdlib", "stdlib.h"}, {"cstring", "string.h"},
        {"cctype", "ctype.h"},   {"cstdio", "stdio.h"},   {"ctime", "time.h"},
        {"cstdint", "stdint.h"}, {"climits", "limits.h"}, {"cfloat", "float.h"},
        {"cwchar", "wchar.h"},   {"cerrno", "errno.h"},   {"cassert", "assert.h"},
        {"csignal", "signal.h"}, {"cstddef", "stddef.h"}, {"cinttypes", "inttypes.h"},
    };
    auto it = m.find(name);
    return it == m.end() ? "" : it->second;
}

bool endsWith(const std::string& s, const std::string& suf) {
    return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}

} // namespace

bool FfiBuilder::build(const std::vector<FfiRequest>& requests, FfiBindings& out) {
    bool ok = true;
    std::set<std::string> seenObjects;

    std::set<std::string> linkedSources;  // sources given to #link: not compiled a second time as implementation
    for (const FfiRequest& r : requests) {
        if (r.kind != FfiRequest::Kind::Link) continue;
        const std::string& v = r.value;
        if (endsWith(v, ".c") || endsWith(v, ".cpp") || endsWith(v, ".cc") || endsWith(v, ".cxx"))
            linkedSources.insert(realPath((!v.empty() && v[0] == '/') ? v : r.baseDir + "/" + v));
    }
    for (const FfiRequest& req : requests) {
        // ------------------------------------------------------------------ link
        if (req.kind == FfiRequest::Kind::Link) {
            const std::string& v = req.value;
            if (v.compare(0, 4, "pkg:") == 0) {
                std::string flags, err;
                int rc = runCapture("pkg-config --cflags --libs " + shellQuote(v.substr(4)), flags, &err);
                if (rc != 0) {
                    diags_.error("E0112", "#link: pkg-config could not find '" + v.substr(4) + "'",
                                 req.loc, err);
                    ok = false;
                    continue;
                }
                std::istringstream is(flags);
                std::string f;
                while (is >> f) out.linkFlags.push_back(f);
            } else if (!v.empty() && v[0] == '-') {
                out.linkFlags.push_back(v);
            } else if (endsWith(v, ".c") || endsWith(v, ".cpp") || endsWith(v, ".cc") || endsWith(v, ".cxx")) {
                // A source file: compile it and link the object.
                std::string src = (!v.empty() && v[0] == '/') ? v : req.baseDir + "/" + v;
                bool isC = endsWith(v, ".c");
                std::string obj = opts_.buildDir + "/link" + std::to_string(counter_++) + "_" + baseName(v) + ".o";
                std::string c = std::string(isC ? "gcc" : "g++ -std=c++17") + " " + kArch + "-c -O2 -fPIC -w -I" +
                                shellQuote(req.baseDir) + " " + shellQuote(src) + " -o " + shellQuote(obj);
                std::string o, e;
                if (opts_.compile) {
                    if (runCapture(c, o, &e) != 0) {
                        diags_.error("E0113", "#link: failed to compile " + v, req.loc, e);
                        ok = false;
                        continue;
                    }
                    out.objects.push_back(obj);
                }
            } else if (endsWith(v, ".a") || endsWith(v, ".so") || endsWith(v, ".o") || endsWith(v, ".dylib")) {
                std::string path = (!v.empty() && v[0] == '/') ? v : req.baseDir + "/" + v;
                out.linkFlags.push_back(realPath(path));
            } else {
                out.linkFlags.push_back("-l" + v);
            }
            continue;
        }

        // ------------------------------------------------------- C / C++ library
        bool cpp = req.kind == FfiRequest::Kind::Cpp;
        std::string value = req.value;
        std::string includeText;       // text after #include
        std::string headerPath;        // resolved user header (empty for system)
        std::string headerDir;
        std::string implSource;        // implementation file to compile
        std::string sysName;           // system header name
        bool isSource = false;

        std::string ext = extName(value);
        bool sourceExt = ext == ".c" || ext == ".cpp" || ext == ".cc" || ext == ".cxx";

        std::string rel = (!value.empty() && value[0] == '/') ? value : req.baseDir + "/" + value;
        if (!req.systemInclude && isFile(rel)) {
            std::string abs = realPath(rel);
            headerDir = dirName(abs);
            if (sourceExt) {
                isSource = true;
                implSource = abs;
                // Prefer the matching header for declarations.
                const char* hexts[] = {".h", ".hpp", ".hh", ".hxx"};
                for (const char* he : hexts) {
                    std::string cand = headerDir + "/" + stemName(abs) + he;
                    if (isFile(cand)) { headerPath = cand; break; }
                }
                if (headerPath.empty()) headerPath = abs;
            } else {
                headerPath = abs;
                const char* sexts[] = {".c", ".cpp", ".cc", ".cxx"};
                for (const char* se : sexts) {
                    std::string cand = headerDir + "/" + stemName(abs) + se;
                    if (isFile(cand)) { implSource = cand; break; }
                }
            }
            includeText = "\"" + headerPath + "\"";
        } else {
            // System header.
            sysName = value;
            if (cpp) {
                std::string c = cppHeaderToC(value);
                if (!c.empty()) sysName = c;
            }
            includeText = "<" + sysName + ">";
        }

        std::string tag = "lib" + std::to_string(counter_++);
        mkdirs(opts_.buildDir);

        // 1. Preprocess.
        std::string scanPath = opts_.buildDir + "/" + tag + (cpp ? "_scan.cpp" : "_scan.c");
        {
            std::ofstream sf(scanPath);
            sf << "#include " << includeText << "\n";
        }
        std::string cc = cpp ? "g++" : "gcc";
        std::string cmd = cc + " " + kArch + "-E -dD -x " + (cpp ? "c++" : "c") + " ";
        if (!headerDir.empty()) cmd += "-I" + shellQuote(headerDir) + " ";
        cmd += shellQuote(scanPath);
        std::string pre, err;
        int rc = runCapture(cmd, pre, &err);
        if (rc != 0 || pre.empty()) {
            diags_.error("E0111", "#" + std::string(cpp ? "addcpp" : "addc") + ": cannot preprocess '" + value + "'",
                         req.loc, err.empty() ? "is the header path correct?" : err);
            ok = false;
            continue;
        }

        // 2. Scan.
        Scanner sc;
        scanPreprocessed(pre, sc.res);
        // Typedef map pass over everything, then declarations from allowed files.
        sc.parseRange(0, sc.res.toks.size(), "");

        auto allowedFile = [&](int f) {
            const std::string& path = sc.res.files[static_cast<size_t>(f)];
            if (headerPath.empty()) {
                // system header
                if (endsWith(path, "/" + sysName)) return true;
                if (path.find("/bits/") != std::string::npos) return true;
                std::string stem = stemName(sysName);
                if (baseName(path).compare(0, stem.size(), stem) == 0 && sc.res.fileSystem[static_cast<size_t>(f)]) return true;
                return false;
            }
            if (sc.res.fileSystem[static_cast<size_t>(f)]) return false;
            std::string rp = realPath(path);
            return rp.compare(0, headerDir.size(), headerDir) == 0;
        };

        FfiLib lib;
        lib.key = req.key;
        lib.header = value;
        std::set<std::string> seenSig;
        std::string shim;
        shim += kShimPrelude;
        if (cpp) shim += "#include " + includeText + "\n";
        else shim += "#include " + includeText + "\n";
        shim += "\n";
        if (cpp) shim += "extern \"C\" {\n";

        bool verbose = opts_.verbose || std::getenv("CXI_FFI_VERBOSE") != nullptr;
        int shimCount = 0;
        for (const auto& d : sc.decls) {
            if (!allowedFile(d.file)) continue;
            if (isSource && d.isStatic) continue;
            if (d.unsupportedParam) {
                ++lib.skipped;
                if (verbose) std::fprintf(stderr, "  [ffi] skipped %s: %s\n", d.name.c_str(), d.why.c_str());
                continue;
            }
            // Number of required parameters (before the first default).
            size_t minArgs = d.params.size();
            while (minArgs > 0 && d.hasDefault[minArgs - 1]) --minArgs;
            for (size_t arity = minArgs; arity <= d.params.size(); ++arity) {
                std::string sigKey = d.ns + "::" + d.name + "(";
                for (size_t k = 0; k < arity; ++k) sigKey += d.params[k].cxi(false) + ",";
                sigKey += ")";
                if (!seenSig.insert(sigKey).second) continue;

                std::string shimName = "cxi_ffi_" + tag + "_" + std::to_string(shimCount++);
                std::string qual = d.ns.empty() ? d.name : d.ns + "::" + d.name;
                // Signature.
                std::string retC;
                switch (d.ret.k) {
                    case FType::Void: retC = "void"; break;
                    case FType::Float: retC = "double"; break;
                    case FType::Str: retC = "CxiStr*"; break;
                    case FType::Vec: retC = "CxiList*"; break;
                    default: retC = "int64_t"; break;
                }
                std::string params, args;
                for (size_t k = 0; k < arity; ++k) {
                    if (k) { params += ", "; args += ", "; }
                    params += cParamDecl(d.params[k], "a" + std::to_string(k));
                    args += argExpr(d.params[k], "a" + std::to_string(k), cpp);
                }
                if (arity == 0) params = "void";
                std::string call = qual + "(" + args + ")";
                std::string body;
                switch (d.ret.k) {
                    case FType::Void: body = call + ";"; break;
                    case FType::Bool: body = "return (int64_t)((" + call + ") ? 1 : 0);"; break;
                    case FType::Int: body = "return (int64_t)(" + call + ");"; break;
                    case FType::Float: body = "return (double)(" + call + ");"; break;
                    case FType::Str:
                        if (d.ret.stdString) body = d.ret.stringView ? "return cxi__rsv(" + call + ");"
                                                                     : "return cxi__rss(" + call + ");";
                        else body = "return cxi__rs(" + call + ");";
                        break;
                    case FType::Handle:
                        if (d.ret.refHandle) body = "return (int64_t)(intptr_t)&(" + call + ");";
                        else body = "return (int64_t)(intptr_t)(" + call + ");";
                        break;
                    case FType::Vec:
                        if (d.ret.elem == 2) body = "return cxi__rstr(" + call + ");";
                        else body = "return cxi__rnum(" + call + ", " + std::to_string(d.ret.elem) + ");";
                        break;
                    default: body = call + ";"; break;
                }
                shim += retC + " " + shimName + "(" + params + ") { " + body + " }\n";

                FfiFunc f;
                f.name = d.name;
                f.shim = shimName;
                f.ret = d.ret.cxi(true);
                for (size_t k = 0; k < arity; ++k) f.params.push_back(d.params[k].cxi(false));
                if (!d.ns.empty()) f.aliases.push_back(qual);
                if (!sysName.empty() && cpp) f.aliases.push_back("std::" + d.name);
                lib.funcs.push_back(std::move(f));
            }
        }
        if (cpp) shim += "}\n";

        // Constants: enumerators and simple macros defined in allowed files.
        for (const auto& kv : sc.consts) {
            FfiConst c;
            c.name = kv.first;
            c.type = kv.second.isFloat ? "f64" : "i64";
            c.value = kv.second.isFloat ? std::to_string(kv.second.f) : std::to_string(kv.second.i);
            if (kv.first.empty() || kv.first[0] == '_') continue;
            auto cf = sc.constFile.find(kv.first);
            if (cf != sc.constFile.end() && !allowedFile(cf->second)) continue;
            lib.consts.push_back(c);
        }
        {
            std::map<std::string, ConstVal> none;
            for (const auto& kv : sc.res.macros) {
                const std::string& mname = kv.first;
                const Macro& m = kv.second;
                if (m.functionLike || m.body.empty() || mname.empty() || mname[0] == '_') continue;
                if (sc.consts.count(mname)) continue;
                if (!allowedFile(m.file)) continue;
                if (m.file == 0) continue;
                ConstEval ev(sc.res.macros, sc.consts);
                auto v = ev.eval(m.body);
                if (!v) continue;
                FfiConst c;
                c.name = mname;
                if (v->isStr) { c.type = "str"; c.value = v->s; }
                else if (v->isFloat) { c.type = "f64"; char b[64]; std::snprintf(b, sizeof b, "%.17g", v->f); c.value = b; }
                else { c.type = "i64"; c.value = std::to_string(v->i); }
                lib.consts.push_back(c);
            }
        }

        if (verbose || (!opts_.quiet && std::getenv("CXI_FFI_INFO"))) {
            std::fprintf(stderr, "  [ffi] %s: %zu function(s), %zu constant(s), %d skipped\n",
                         value.c_str(), lib.funcs.size(), lib.consts.size(), lib.skipped);
        }

        // 3. Compile shim and implementation.
        if (opts_.compile) {
            std::string shimPath = opts_.buildDir + "/" + tag + (cpp ? "_shim.cpp" : "_shim.c");
            {
                std::ofstream sf(shimPath);
                sf << shim;
            }
            auto compile = [&](const std::string& src, bool isCpp, const std::string& objName) -> bool {
                std::string obj = opts_.buildDir + "/" + objName;
                std::string c = std::string(isCpp ? "g++ -std=c++17" : "gcc") + " " + kArch + "-c -O2 -fPIC -w ";
                if (!headerDir.empty()) c += "-I" + shellQuote(headerDir) + " ";
                c += shellQuote(src) + " -o " + shellQuote(obj);
                std::string o, e;
                int r = runCapture(c, o, &e);
                if (r != 0) {
                    diags_.error("E0113", "failed to compile " + baseName(src) + " for '" + value + "'",
                                 req.loc, e);
                    return false;
                }
                if (seenObjects.insert(obj).second) out.objects.push_back(obj);
                return true;
            };
            if (!compile(shimPath, cpp, tag + "_shim.o")) { ok = false; continue; }
            if (!implSource.empty() && !linkedSources.count(realPath(implSource))) {
                bool implCpp = !endsWith(implSource, ".c");
                if (!compile(implSource, implCpp, tag + "_impl.o")) { ok = false; continue; }
                if (implCpp && !cpp) {}  // g++ link driver handles libstdc++
            }
        }
        out.libs[req.key] = std::move(lib);
    }
    return ok;
}

} // namespace cxi
