#include "compiler/parser/parser.h"

#include <cassert>

namespace cxi {

Parser::Parser(std::vector<Token> tokens, DiagnosticEngine& diags, std::string path)
    : toks_(std::move(tokens)), diags_(diags), path_(std::move(path)) {}

const Token& Parser::peek(int ahead) const {
    static const Token endToken;
    size_t i = pos_ + static_cast<size_t>(ahead);
    if (i >= toks_.size()) return endToken;
    return toks_[i];
}

const Token& Parser::advance() {
    const Token& t = peek();
    if (pos_ < toks_.size()) ++pos_;
    return t;
}

bool Parser::match(Tok t) {
    if (check(t)) {
        advance();
        return true;
    }
    return false;
}

bool Parser::expect(Tok t, const std::string& msg) {
    if (match(t)) return true;
    errorAt(peek(), msg);
    return false;
}

void Parser::pushBack(Token t) {
    toks_.insert(toks_.begin() + static_cast<long>(pos_), std::move(t));
}

void Parser::errorAt(const Token& tok, const std::string& msg) {
    diags_.error("E0002", msg, tok.loc);
}

void Parser::synchronize() {
    while (!check(Tok::End)) {
        if (check(Tok::Semi)) {
            advance();
            return;
        }
        switch (peek().type) {
            case Tok::KwFn:
            case Tok::KwRecord:
            case Tok::KwEnum:
            case Tok::KwUsing:
                return;
            case Tok::RBrace:
                advance();
                return;
            default:
                advance();
                break;
        }
    }
}

// ---------------------------------------------------------------------------
// Program / declarations
// ---------------------------------------------------------------------------

std::unique_ptr<Program> Parser::parseProgram() {
    auto program = std::make_unique<Program>();
    program->path = path_;
    while (!check(Tok::End)) {
        size_t before = pos_;
        auto item = parseTopLevel();
        if (item) program->items.push_back(std::move(item));
        else synchronize();
        if (pos_ == before) advance();  // always make progress
    }
    return program;
}

std::unique_ptr<Stmt> Parser::parseTopLevel() {
    switch (peek().type) {
        case Tok::KwFn: return parseFnDecl();
        case Tok::Ident:
            if (looksLikeFunctionDecl()) return parseFnDecl();
            break;
        case Tok::KwRecord: return parseRecordDecl();
        case Tok::KwEnum: return parseEnumDecl();
        case Tok::KwUsing: return parseUsing();
        case Tok::KwLet:
        case Tok::KwConst: return parseVarDecl(peek().type == Tok::KwConst);
        case Tok::Hash: return parseDirective();
        case Tok::KwInterface:
            errorAt(peek(), "'interface' is not implemented yet (planned feature)");
            advance();
            return nullptr;
        case Tok::KwGeneric:
            errorAt(peek(), "'generic' is not implemented yet (planned feature)");
            advance();
            return nullptr;
        default:
            errorAt(peek(), "expected a top-level declaration (fn, record, enum, using, let, const, #directive)");
            return nullptr;
    }
    return nullptr;
}

std::unique_ptr<Stmt> Parser::parseDirective() {
    auto dir = std::make_unique<DirectiveStmt>();
    dir->loc = peek().loc;
    advance(); // '#'
    if (!check(Tok::Ident)) {
        errorAt(peek(), "expected directive name after '#'");
        return dir;
    }
    Token nameTok = advance();
    dir->name = nameTok.text;

    // Path-like directives take raw text up to ';' so that unquoted paths such as
    //   #connect (lib/utils.cxi);      #addc <math.h>;      #addcpp "mylib.hpp";
    // work without extra quoting.
    bool pathLike = dir->name == "add" || dir->name == "connect" || dir->name == "addc" ||
                    dir->name == "addcpp" || dir->name == "link" || dir->name == "addasset" ||
                    dir->name == "entry";
    if (pathLike) {
        SourceFile* file = nameTok.loc.file;
        size_t from = static_cast<size_t>(nameTok.loc.offset) + nameTok.text.size();
        size_t i = pos_;
        while (i < toks_.size() && toks_[i].type != Tok::Semi && toks_[i].type != Tok::End) ++i;
        if (file && i < toks_.size() && toks_[i].type == Tok::Semi && from <= file->content.size()) {
            size_t to = static_cast<size_t>(toks_[i].loc.offset);
            std::string raw = to >= from ? file->content.substr(from, to - from) : std::string();
            pos_ = i;
            {   // "#connect (a.cxi, b.cxi);" - one pair of parentheses around the whole list
                size_t a = raw.find_first_not_of(" \t\r\n"), b = raw.find_last_not_of(" \t\r\n");
                if (a != std::string::npos && raw[a] == '(' && raw[b] == ')') {
                    int depth = 0; bool wraps = true; bool q = false;
                    for (size_t k = a; k <= b; ++k) {
                        if (raw[k] == '"') q = !q;
                        if (q) continue;
                        if (raw[k] == '(') ++depth;
                        else if (raw[k] == ')') { --depth; if (depth == 0 && k != b) { wraps = false; break; } }
                    }
                    if (wraps) raw = raw.substr(a + 1, b - a - 1);
                }
            }
            // Split on top-level commas (outside quotes).
            std::vector<std::string> parts;
            std::string cur;
            bool inQ = false;
            for (char c : raw) {
                if (c == '"') inQ = !inQ;
                if (c == ',' && !inQ) { parts.push_back(cur); cur.clear(); }
                else cur.push_back(c);
            }
            parts.push_back(cur);
            auto trim = [](std::string v) {
                size_t a = v.find_first_not_of(" \t\r\n");
                if (a == std::string::npos) return std::string();
                size_t b = v.find_last_not_of(" \t\r\n");
                return v.substr(a, b - a + 1);
            };
            for (std::string part : parts) {
                part = trim(part);
                bool sys = false;
                for (int round = 0; round < 3; ++round) {
                    if (part.size() >= 2 && part.front() == '(' && part.back() == ')') {
                        part = trim(part.substr(1, part.size() - 2));
                    } else if (part.size() >= 2 && part.front() == '"' && part.back() == '"') {
                        part = part.substr(1, part.size() - 2);
                    } else if (part.size() >= 2 && part.front() == '<' && part.back() == '>') {
                        part = trim(part.substr(1, part.size() - 2));
                        sys = true;
                    }
                }
                if (part.empty()) continue;
                if (sys) dir->systemInclude = true;
                dir->values.push_back(part);
            }
            if (!dir->values.empty()) dir->value = dir->values[0];
            expect(Tok::Semi, "expected ';' after directive");
            return dir;
        }
    }

    if (check(Tok::StrLit)) {
        dir->value = advance().text;
    } else if (check(Tok::Ident) || check(Tok::KwNative)) {
        dir->value = advance().text;
    }
    if (!dir->value.empty()) dir->values.push_back(dir->value);
    expect(Tok::Semi, "expected ';' after directive");
    return dir;
}

bool Parser::looksLikeFunctionDecl() {
    if (!check(Tok::Ident) || !checkNext(Tok::LParen)) return false;
    int depth = 0;
    size_t i = pos_ + 1;
    for (; i < toks_.size(); ++i) {
        Tok t = toks_[i].type;
        if (t == Tok::LParen) ++depth;
        else if (t == Tok::RParen) {
            --depth;
            if (depth == 0) break;
        } else if (t == Tok::LBrace || t == Tok::Semi || t == Tok::End) {
            return false;
        }
    }
    if (i + 1 >= toks_.size()) return false;
    Tok next = toks_[i + 1].type;
    return next == Tok::LBrace || next == Tok::Arrow;
}

std::unique_ptr<Stmt> Parser::parseFnDecl() {
    auto fn = std::make_unique<FnDeclStmt>();
    fn->loc = peek().loc;
    match(Tok::KwFn);  // 'fn' is optional at module scope
    if (!check(Tok::Ident)) {
        errorAt(peek(), "expected function name after 'fn'");
        return fn;
    }
    fn->name = advance().text;
    if (!expect(Tok::LParen, "expected '(' after function name")) return fn;

    while (!check(Tok::RParen) && !check(Tok::End)) {
        Param p;
        p.loc = peek().loc;
        p.type = parseType();
        if (!check(Tok::Ident)) {
            errorAt(peek(), "expected parameter name");
            break;
        }
        p.name = advance().text;
        if (match(Tok::Assign)) p.defaultExpr = parseExpr();
        fn->params.push_back(std::move(p));
        if (!match(Tok::Comma)) break;
    }
    expect(Tok::RParen, "expected ')' after parameters");

    if (match(Tok::Arrow)) {
        fn->hasRetType = true;
        fn->retType = parseType();
    }

    fn->body = parseFunctionBody();
    return fn;
}

std::unique_ptr<BlockStmt> Parser::parseFunctionBody() {
    if (!check(Tok::LBrace)) {
        errorAt(peek(), "expected '{' to start function body");
        return std::make_unique<BlockStmt>();
    }
    return parseBlock();
}

std::unique_ptr<Stmt> Parser::parseRecordDecl() {
    auto rec = std::make_unique<RecordDeclStmt>();
    rec->loc = peek().loc;
    advance(); // record
    if (!check(Tok::Ident)) {
        errorAt(peek(), "expected record name");
        return rec;
    }
    rec->name = advance().text;
    if (!expect(Tok::LBrace, "expected '{' after record name")) return rec;

    while (!check(Tok::RBrace) && !check(Tok::End)) {
        RecordField f;
        f.loc = peek().loc;
        f.type = parseType();
        if (!check(Tok::Ident)) {
            errorAt(peek(), "expected field name");
            break;
        }
        f.name = advance().text;
        expect(Tok::Semi, "expected ';' after record field");
        rec->fields.push_back(std::move(f));
    }
    expect(Tok::RBrace, "expected '}' after record fields");
    return rec;
}

std::unique_ptr<Stmt> Parser::parseEnumDecl() {
    auto en = std::make_unique<EnumDeclStmt>();
    en->loc = peek().loc;
    advance(); // enum
    if (!check(Tok::Ident)) {
        errorAt(peek(), "expected enum name");
        return en;
    }
    en->name = advance().text;
    if (!expect(Tok::LBrace, "expected '{' after enum name")) return en;

    while (!check(Tok::RBrace) && !check(Tok::End)) {
        EnumMember m;
        m.loc = peek().loc;
        if (!check(Tok::Ident)) {
            errorAt(peek(), "expected enum member name");
            break;
        }
        m.name = advance().text;
        if (match(Tok::Assign)) m.value = parseExpr();
        en->members.push_back(std::move(m));
        if (!match(Tok::Comma)) break;
    }
    expect(Tok::RBrace, "expected '}' after enum members");
    return en;
}

std::unique_ptr<Stmt> Parser::parseUsing() {
    auto u = std::make_unique<UsingStmt>();
    u->loc = peek().loc;
    advance(); // using
    if (!check(Tok::Ident)) {
        errorAt(peek(), "expected type alias name after 'using'");
        return u;
    }
    u->name = advance().text;
    if (!expect(Tok::Assign, "expected '=' in type alias")) return u;
    u->target = parseType();
    expect(Tok::Semi, "expected ';' after type alias");
    return u;
}

std::unique_ptr<Stmt> Parser::parseVarDecl(bool isConst) {
    auto decl = std::make_unique<VarDeclStmt>();
    decl->isConst = isConst;
    decl->loc = peek().loc;
    advance(); // let / const
    if (!check(Tok::Ident)) {
        errorAt(peek(), "expected variable name");
        return decl;
    }
    decl->name = advance().text;
    if (match(Tok::Colon)) decl->type = parseType();
    if (match(Tok::Assign)) {
        decl->init = parseExpr();
    } else if (isConst || decl->type) {
        errorAt(peek(), isConst ? "const declaration requires an initializer"
                                : "variable declaration with a type requires an initializer");
    }
    expect(Tok::Semi, "expected ';' after variable declaration");
    return decl;
}

// ---------------------------------------------------------------------------
// Statements
// ---------------------------------------------------------------------------

std::unique_ptr<Stmt> Parser::parseStmt() {
    switch (peek().type) {
        case Tok::LBrace: return parseBlock();
        case Tok::KwLet: return parseVarDecl(false);
        case Tok::KwConst: return parseVarDecl(true);
        case Tok::KwIf: return parseIf();
        case Tok::KwWhile: return parseWhile();
        case Tok::KwFor: return parseFor();
        case Tok::KwEach: return parseEach();
        case Tok::KwRepeat: return parseRepeat();
        case Tok::KwReturn: return parseReturn();
        case Tok::KwStop: {
            auto s = std::make_unique<StopStmt>();
            s->loc = peek().loc;
            advance();
            expect(Tok::Semi, "expected ';' after 'stop'");
            return s;
        }
        case Tok::KwSkip: {
            auto s = std::make_unique<SkipStmt>();
            s->loc = peek().loc;
            advance();
            expect(Tok::Semi, "expected ';' after 'skip'");
            return s;
        }
        case Tok::KwMatch: return parseMatch();
        case Tok::KwGuard: return parseGuard();
        case Tok::KwAttempt: return parseAttempt();
        case Tok::KwDefer: return parseDefer();
        case Tok::KwScope: {
            auto s = std::make_unique<BlockStmt>();
            s->loc = peek().loc;
            advance();
            auto body = parseBlockOrStatement();
            if (body) s->stmts.push_back(std::move(body));
            return s;
        }
        case Tok::KwFn:
        case Tok::KwRecord:
        case Tok::KwEnum:
        case Tok::KwUsing:
            errorAt(peek(), "declarations are only allowed at module scope");
            advance();
            synchronize();
            return std::make_unique<EmptyStmt>();
        case Tok::KwAsync:
        case Tok::KwAwait:
            errorAt(peek(), "async/await is not implemented yet (planned feature)");
            advance();
            return std::make_unique<EmptyStmt>();
        case Tok::KwThread:
            errorAt(peek(), "'thread' is not implemented yet (planned feature)");
            advance();
            return std::make_unique<EmptyStmt>();
        case Tok::KwInterface:
        case Tok::KwGeneric:
            errorAt(peek(), "this declaration is not implemented yet (planned feature)");
            advance();
            return std::make_unique<EmptyStmt>();
        case Tok::KwLambda:
            errorAt(peek(), "lambda expressions are not implemented yet (planned feature)");
            advance();
            return std::make_unique<EmptyStmt>();
        case Tok::Hash: {
            auto d = parseDirective();
            return d;
        }
        case Tok::Semi:
            advance();
            return std::make_unique<EmptyStmt>();
        default:
            return parseExprStatement();
    }
}

std::unique_ptr<BlockStmt> Parser::parseBlock() {
    auto block = std::make_unique<BlockStmt>();
    block->loc = peek().loc;
    expect(Tok::LBrace, "expected '{'");
    while (!check(Tok::RBrace) && !check(Tok::End)) {
        auto s = parseStmt();
        if (s) block->stmts.push_back(std::move(s));
        else synchronize();
    }
    expect(Tok::RBrace, "expected '}'");
    return block;
}

std::unique_ptr<Stmt> Parser::parseBlockOrStatement() {
    if (check(Tok::LBrace)) return parseBlock();
    return parseStmt();
}

std::unique_ptr<Stmt> Parser::parseIf() {
    auto s = std::make_unique<IfStmt>();
    s->loc = peek().loc;
    advance(); // if
    expect(Tok::LParen, "expected '(' after 'if'");
    s->cond = parseExpr();
    expect(Tok::RParen, "expected ')' after if condition");
    s->thenBranch = parseBlockOrStatement();
    if (match(Tok::KwElse)) {
        if (check(Tok::KwIf)) s->elseBranch = parseIf();
        else s->elseBranch = parseBlockOrStatement();
    }
    return s;
}

std::unique_ptr<Stmt> Parser::parseWhile() {
    auto s = std::make_unique<WhileStmt>();
    s->loc = peek().loc;
    advance();
    expect(Tok::LParen, "expected '(' after 'while'");
    s->cond = parseExpr();
    expect(Tok::RParen, "expected ')' after while condition");
    s->body = parseBlockOrStatement();
    return s;
}

namespace {

bool isMutationOp(Tok t) {
    return t == Tok::Plus || t == Tok::Minus || t == Tok::Star || t == Tok::Slash ||
           t == Tok::Percent;
}

} // namespace

std::unique_ptr<Stmt> Parser::parseFor() {
    auto s = std::make_unique<ForStmt>();
    s->loc = peek().loc;
    advance(); // for
    expect(Tok::LParen, "expected '(' after 'for'");

    // init
    if (!check(Tok::Comma) && !check(Tok::RParen)) {
        if (check(Tok::KwLet)) {
            advance();
            auto decl = std::make_unique<VarDeclStmt>();
            decl->loc = peek().loc;
            if (check(Tok::Ident)) decl->name = advance().text;
            if (match(Tok::Colon)) decl->type = parseType();
            if (match(Tok::Assign)) decl->init = parseExpr();
            s->loopVar = decl->name;
            s->init = std::move(decl);
        } else if (check(Tok::Ident) && checkNext(Tok::Ident)) {
            auto decl = std::make_unique<VarDeclStmt>();
            decl->loc = peek().loc;
            decl->type = parseType();
            decl->name = advance().text;
            if (match(Tok::Assign)) decl->init = parseExpr();
            s->loopVar = decl->name;
            s->init = std::move(decl);
        } else if (check(Tok::Ident) && checkNext(Tok::Assign)) {
            auto a = std::make_unique<AssignStmt>();
            a->loc = peek().loc;
            a->target = std::make_unique<IdentExpr>();
            static_cast<IdentExpr*>(a->target.get())->name = advance().text;
            advance(); // =
            a->value = parseExpr();
            s->init = std::move(a);
        } else if (check(Tok::Ident) && isMutationOp(peek(1).type)) {
            auto m = std::make_unique<MutationStmt>();
            m->loc = peek().loc;
            m->name = advance().text;
            m->op = advance().type;
            if (!check(Tok::Comma) && !check(Tok::RParen)) m->operand = parseExpr();
            s->init = std::move(m);
        } else {
            errorAt(peek(), "invalid for-loop initializer");
        }
    }

    expect(Tok::Comma, "expected ',' after for-loop initializer");
    if (!check(Tok::Comma) && !check(Tok::RParen)) s->cond = parseExpr();

    // The step is optional: for (init, cond) increments the loop variable.
    if (match(Tok::Comma) && !check(Tok::RParen)) {
        if (check(Tok::Ident) && isMutationOp(peek(1).type)) {
            auto m = std::make_unique<MutationStmt>();
            m->loc = peek().loc;
            m->name = advance().text;
            m->op = advance().type;
            if (!check(Tok::RParen)) m->operand = parseExpr();
            s->step = std::move(m);
        } else if (check(Tok::Ident) && checkNext(Tok::Assign)) {
            auto a = std::make_unique<AssignStmt>();
            a->loc = peek().loc;
            a->target = std::make_unique<IdentExpr>();
            static_cast<IdentExpr*>(a->target.get())->name = advance().text;
            advance();
            a->value = parseExpr();
            s->step = std::move(a);
        } else {
            errorAt(peek(), "invalid for-loop step");
        }
    }
    expect(Tok::RParen, "expected ')' after for-loop header");
    s->body = parseBlockOrStatement();
    return s;
}

std::unique_ptr<Stmt> Parser::parseEach() {
    auto s = std::make_unique<EachStmt>();
    s->loc = peek().loc;
    advance();
    expect(Tok::LParen, "expected '(' after 'each'");
    if (!check(Tok::Ident)) {
        errorAt(peek(), "expected loop variable name in 'each'");
        return s;
    }
    s->var = advance().text;
    expect(Tok::KwIn, "expected 'in' in each loop");
    s->iterable = parseExpr();
    expect(Tok::RParen, "expected ')' after each clause");
    s->body = parseBlockOrStatement();
    return s;
}

std::unique_ptr<Stmt> Parser::parseRepeat() {
    auto s = std::make_unique<RepeatStmt>();
    s->loc = peek().loc;
    advance();
    expect(Tok::LParen, "expected '(' after 'repeat'");
    s->count = parseExpr();
    expect(Tok::RParen, "expected ')' after repeat count");
    s->body = parseBlockOrStatement();
    return s;
}

std::unique_ptr<Stmt> Parser::parseReturn() {
    auto s = std::make_unique<ReturnStmt>();
    s->loc = peek().loc;
    advance();
    if (!check(Tok::Semi)) s->value = parseExpr();
    expect(Tok::Semi, "expected ';' after return statement");
    return s;
}

std::unique_ptr<Stmt> Parser::parseMatch() {
    auto s = std::make_unique<MatchStmt>();
    s->loc = peek().loc;
    advance();
    expect(Tok::LParen, "expected '(' after 'match'");
    s->subject = parseExpr();
    expect(Tok::RParen, "expected ')' after match subject");
    expect(Tok::LBrace, "expected '{' after match clause");

    while (!check(Tok::RBrace) && !check(Tok::End)) {
        MatchArm arm;
        if (check(Tok::Ident) && peek().text == "_" && checkNext(Tok::Arrow)) {
            advance(); // wildcard
        } else {
            while (true) {
                arm.patterns.push_back(parseExpr());
                if (!match(Tok::Pipe)) break;
            }
        }
        if (!expect(Tok::Arrow, "expected '=>' after match pattern")) break;
        arm.body = parseBlockOrStatement();
        s->arms.push_back(std::move(arm));
        if (!check(Tok::RBrace) && !check(Tok::End)) {
            // arms are separated by nothing in particular; allow optional commas
            match(Tok::Comma);
        }
    }
    expect(Tok::RBrace, "expected '}' after match arms");
    return s;
}

std::unique_ptr<Stmt> Parser::parseGuard() {
    auto s = std::make_unique<GuardStmt>();
    s->loc = peek().loc;
    advance();
    expect(Tok::LParen, "expected '(' after 'guard'");
    s->cond = parseExpr();
    expect(Tok::RParen, "expected ')' after guard condition");
    if (!expect(Tok::KwElse, "expected 'else' after guard condition")) return s;
    s->body = parseBlockOrStatement();
    return s;
}

std::unique_ptr<Stmt> Parser::parseAttempt() {
    auto s = std::make_unique<AttemptStmt>();
    s->loc = peek().loc;
    advance();
    s->body = parseBlock();
    if (!expect(Tok::KwCatch, "expected 'catch' after attempt block")) return s;
    if (match(Tok::LParen)) {
        if (check(Tok::Ident)) s->catchVar = advance().text;
        expect(Tok::RParen, "expected ')' after catch variable");
    }
    s->handler = parseBlock();
    return s;
}

std::unique_ptr<Stmt> Parser::parseDefer() {
    auto s = std::make_unique<DeferStmt>();
    s->loc = peek().loc;
    advance();
    if (check(Tok::LBrace)) {
        s->body = parseBlock();
    } else {
        s->body = parseStmt();
    }
    return s;
}

std::unique_ptr<Stmt> Parser::parseExprStatement() {
    // Mutation statement: identifier immediately followed by + - * / %
    if (check(Tok::Ident) && isMutationOp(peek(1).type)) {
        auto m = std::make_unique<MutationStmt>();
        m->loc = peek().loc;
        m->name = advance().text;
        m->op = advance().type;
        if (!check(Tok::Semi)) m->operand = parseExpr();
        expect(Tok::Semi, "expected ';' after mutation statement");
        return m;
    }

    auto expr = parseExpr();
    if (check(Tok::Assign)) {
        auto a = std::make_unique<AssignStmt>();
        a->loc = peek().loc;
        advance();
        a->target = std::move(expr);
        a->value = parseExpr();
        expect(Tok::Semi, "expected ';' after assignment");
        return a;
    }
    if (check(Tok::PlusAssign) || check(Tok::MinusAssign) || check(Tok::StarAssign) ||
        check(Tok::SlashAssign) || check(Tok::PercentAssign)) {
        auto a = std::make_unique<AssignStmt>();
        a->compound = true;
        a->loc = peek().loc;
        switch (peek().type) {
            case Tok::PlusAssign: a->op = Tok::Plus; break;
            case Tok::MinusAssign: a->op = Tok::Minus; break;
            case Tok::StarAssign: a->op = Tok::Star; break;
            case Tok::SlashAssign: a->op = Tok::Slash; break;
            default: a->op = Tok::Percent; break;
        }
        advance();
        a->target = std::move(expr);
        a->value = parseExpr();
        expect(Tok::Semi, "expected ';' after assignment");
        return a;
    }
    expect(Tok::Semi, "expected ';' after expression statement");
    auto s = std::make_unique<ExprStmt>();
    s->loc = expr->loc;
    s->expr = std::move(expr);
    return s;
}

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------

std::unique_ptr<Expr> Parser::parseExpr() { return parseShl(); }

std::unique_ptr<Expr> Parser::parseShl() {
    auto lhs = parseOr();
    while (check(Tok::Shl) || check(Tok::Shr)) {
        Token op = advance();
        auto rhs = parseOr();
        auto b = std::make_unique<BinaryExpr>();
        b->loc = op.loc;
        b->op = op.type;
        b->lhs = std::move(lhs);
        b->rhs = std::move(rhs);
        lhs = std::move(b);
    }
    return lhs;
}

std::unique_ptr<Expr> Parser::parseOr() {
    auto lhs = parseAnd();
    while (check(Tok::OrOr)) {
        Token op = advance();
        auto rhs = parseAnd();
        auto b = std::make_unique<BinaryExpr>();
        b->loc = op.loc;
        b->op = op.type;
        b->lhs = std::move(lhs);
        b->rhs = std::move(rhs);
        lhs = std::move(b);
    }
    return lhs;
}

std::unique_ptr<Expr> Parser::parseAnd() {
    auto lhs = parseBitOr();
    while (check(Tok::AndAnd)) {
        Token op = advance();
        auto rhs = parseBitOr();
        auto b = std::make_unique<BinaryExpr>();
        b->loc = op.loc;
        b->op = op.type;
        b->lhs = std::move(lhs);
        b->rhs = std::move(rhs);
        lhs = std::move(b);
    }
    return lhs;
}

std::unique_ptr<Expr> Parser::parseBitOr() {
    auto lhs = parseBitXor();
    while (check(Tok::Pipe)) {
        Token op = advance();
        auto rhs = parseBitXor();
        auto b = std::make_unique<BinaryExpr>();
        b->loc = op.loc;
        b->op = op.type;
        b->lhs = std::move(lhs);
        b->rhs = std::move(rhs);
        lhs = std::move(b);
    }
    return lhs;
}

std::unique_ptr<Expr> Parser::parseBitXor() {
    auto lhs = parseBitAnd();
    while (check(Tok::Caret)) {
        Token op = advance();
        auto rhs = parseBitAnd();
        auto b = std::make_unique<BinaryExpr>();
        b->loc = op.loc;
        b->op = op.type;
        b->lhs = std::move(lhs);
        b->rhs = std::move(rhs);
        lhs = std::move(b);
    }
    return lhs;
}

std::unique_ptr<Expr> Parser::parseBitAnd() {
    auto lhs = parseEquality();
    while (check(Tok::Amp)) {
        Token op = advance();
        auto rhs = parseEquality();
        auto b = std::make_unique<BinaryExpr>();
        b->loc = op.loc;
        b->op = op.type;
        b->lhs = std::move(lhs);
        b->rhs = std::move(rhs);
        lhs = std::move(b);
    }
    return lhs;
}

std::unique_ptr<Expr> Parser::parseEquality() {
    auto lhs = parseRelational();
    while (check(Tok::EqEq) || check(Tok::NotEq)) {
        Token op = advance();
        auto rhs = parseRelational();
        auto b = std::make_unique<BinaryExpr>();
        b->loc = op.loc;
        b->op = op.type;
        b->lhs = std::move(lhs);
        b->rhs = std::move(rhs);
        lhs = std::move(b);
    }
    return lhs;
}

std::unique_ptr<Expr> Parser::parseRelational() {
    auto lhs = parseAdditive();
    while (check(Tok::Lt) || check(Tok::Le) || check(Tok::Gt) || check(Tok::Ge)) {
        Token op = advance();
        auto rhs = parseAdditive();
        auto b = std::make_unique<BinaryExpr>();
        b->loc = op.loc;
        b->op = op.type;
        b->lhs = std::move(lhs);
        b->rhs = std::move(rhs);
        lhs = std::move(b);
    }
    return lhs;
}

std::unique_ptr<Expr> Parser::parseAdditive() {
    auto lhs = parseMultiplicative();
    while (check(Tok::Plus) || check(Tok::Minus)) {
        Token op = advance();
        auto rhs = parseMultiplicative();
        auto b = std::make_unique<BinaryExpr>();
        b->loc = op.loc;
        b->op = op.type;
        b->lhs = std::move(lhs);
        b->rhs = std::move(rhs);
        lhs = std::move(b);
    }
    return lhs;
}

std::unique_ptr<Expr> Parser::parseMultiplicative() {
    auto lhs = parseUnary();
    while (check(Tok::Star) || check(Tok::Slash) || check(Tok::Percent)) {
        Token op = advance();
        auto rhs = parseUnary();
        auto b = std::make_unique<BinaryExpr>();
        b->loc = op.loc;
        b->op = op.type;
        b->lhs = std::move(lhs);
        b->rhs = std::move(rhs);
        lhs = std::move(b);
    }
    return lhs;
}

std::unique_ptr<Expr> Parser::parseUnary() {
    if (check(Tok::Not) || check(Tok::Minus) || check(Tok::Plus) || check(Tok::Tilde)) {
        Token op = advance();
        auto operand = parseUnary();
        auto u = std::make_unique<UnaryExpr>();
        u->loc = op.loc;
        u->op = op.type;
        u->operand = std::move(operand);
        return u;
    }
    return parsePostfix();
}

std::unique_ptr<Expr> Parser::parsePostfix() {
    auto expr = parsePrimary();
    while (true) {
        if (check(Tok::LParen)) {
            if (expr->kind != Expr::Kind::Ident) {
                errorAt(peek(), "only named functions can be called");
                break;
            }
            auto* ident = static_cast<IdentExpr*>(expr.get());
            Token nameTok;
            nameTok.loc = expr->loc;
            nameTok.text = ident->name;
            expr = parseCall(nameTok);
        } else if (check(Tok::Dot)) {
            advance();
            if (!check(Tok::Ident)) {
                errorAt(peek(), "expected field name after '.'");
                break;
            }
            Token field = advance();
            if (check(Tok::LParen)) {
                errorAt(peek(),
                        "method calls are not supported yet; use module function "
                        "syntax instead (for example: upper(s), not s.upper())");
                break;
            }
            auto f = std::make_unique<FieldExpr>();
            f->loc = field.loc;
            f->base = std::move(expr);
            f->field = field.text;
            expr = std::move(f);
        } else if (check(Tok::LBracket)) {
            advance();
            auto idx = parseExpr();
            expect(Tok::RBracket, "expected ']' after index expression");
            auto e = std::make_unique<IndexExpr>();
            e->loc = idx->loc;
            e->base = std::move(expr);
            e->index = std::move(idx);
            expr = std::move(e);
        } else if (check(Tok::KwAs)) {
            advance();
            auto c = std::make_unique<CastExpr>();
            c->loc = peek().loc;
            c->operand = std::move(expr);
            c->target = parseType();
            expr = std::move(c);
        } else {
            break;
        }
    }
    return expr;
}

std::unique_ptr<Expr> Parser::parsePrimary() {
    switch (peek().type) {
        case Tok::IntLit: {
            auto e = std::make_unique<IntLitExpr>();
            e->loc = peek().loc;
            e->value = advance().intVal;
            return e;
        }
        case Tok::FloatLit: {
            auto e = std::make_unique<FloatLitExpr>();
            e->loc = peek().loc;
            e->value = advance().floatVal;
            return e;
        }
        case Tok::StrLit: {
            auto e = std::make_unique<StrLitExpr>();
            e->loc = peek().loc;
            e->value = advance().text;
            return e;
        }
        case Tok::CharLit: {
            auto e = std::make_unique<CharLitExpr>();
            e->loc = peek().loc;
            e->value = advance().charVal;
            return e;
        }
        case Tok::KwTrue:
        case Tok::KwFalse: {
            auto e = std::make_unique<BoolLitExpr>();
            e->loc = peek().loc;
            e->value = advance().type == Tok::KwTrue;
            return e;
        }
        case Tok::KwShow: {
            auto e = std::make_unique<SinkExpr>();
            e->loc = peek().loc;
            advance();
            return e;
        }
        case Tok::Ident: {
            Token name = advance();
            if (check(Tok::LBrace)) return parseRecordLiteral(name);
            auto e = std::make_unique<IdentExpr>();
            e->loc = name.loc;
            e->name = name.text;
            return e;
        }
        case Tok::LParen: {
            advance();
            auto inner = parseExpr();
            expect(Tok::RParen, "expected ')' after expression");
            auto p = std::make_unique<ParenExpr>();
            p->loc = inner->loc;
            p->inner = std::move(inner);
            return p;
        }
        case Tok::LBracket:
            return parseArrayLiteral();
        case Tok::KwLambda:
            errorAt(peek(), "lambda expressions are not implemented yet (planned feature)");
            advance();
            return std::make_unique<IntLitExpr>();
        case Tok::KwAsync:
        case Tok::KwAwait:
            errorAt(peek(), "async/await is not implemented yet (planned feature)");
            advance();
            return std::make_unique<IntLitExpr>();
        default:
            errorAt(peek(), "expected an expression");
            advance();
            return std::make_unique<IntLitExpr>();
    }
}

std::unique_ptr<Expr> Parser::parseRecordLiteral(const Token& nameTok) {
    auto e = std::make_unique<RecordLitExpr>();
    e->loc = nameTok.loc;
    e->typeName = nameTok.text;
    advance(); // '{'
    while (!check(Tok::RBrace) && !check(Tok::End)) {
        if (!check(Tok::Ident)) {
            errorAt(peek(), "expected field name in record literal");
            break;
        }
        std::string field = advance().text;
        if (!expect(Tok::Colon, "expected ':' after field name")) break;
        auto value = parseExpr();
        e->fields.emplace_back(field, std::move(value));
        if (!match(Tok::Comma)) break;
    }
    expect(Tok::RBrace, "expected '}' after record literal");
    return e;
}

std::unique_ptr<Expr> Parser::parseArrayLiteral() {
    auto e = std::make_unique<ArrayLitExpr>();
    e->loc = peek().loc;
    advance(); // '['
    while (!check(Tok::RBracket) && !check(Tok::End)) {
        e->items.push_back(parseExpr());
        if (!match(Tok::Comma)) break;
    }
    expect(Tok::RBracket, "expected ']' after array literal");
    return e;
}

std::unique_ptr<Expr> Parser::parseCall(const Token& nameTok) {
    auto e = std::make_unique<CallExpr>();
    e->loc = nameTok.loc;
    e->callee = nameTok.text;
    advance(); // '('
    while (!check(Tok::RParen) && !check(Tok::End)) {
        e->args.push_back(parseExpr());
        if (!match(Tok::Comma)) break;
    }
    expect(Tok::RParen, "expected ')' after call arguments");
    return e;
}

// ---------------------------------------------------------------------------
// Types
// ---------------------------------------------------------------------------

bool Parser::consumeGt() {
    if (match(Tok::Gt)) return true;
    if (check(Tok::Shr)) {
        advance();
        Token gt;
        gt.type = Tok::Gt;
        gt.loc = peek().loc;
        pushBack(std::move(gt));
        return true;
    }
    return false;
}

std::unique_ptr<TypeRef> Parser::parseType() {
    auto t = std::make_unique<TypeRef>();
    t->loc = peek().loc;
    if (check(Tok::KwFn)) {
        // Function type: fn(A, B) -> R   (the result defaults to void)
        advance();
        t->isFunc = true;
        t->name = "fn";
        if (expect(Tok::LParen, "expected '(' in function type")) {
            while (!check(Tok::RParen) && !check(Tok::End)) {
                t->args.push_back(parseType());
                if (!match(Tok::Comma)) break;
            }
            expect(Tok::RParen, "expected ')' in function type");
        }
        if (match(Tok::Arrow)) t->funcRet = parseType();
        return t;
    }
    if (!check(Tok::Ident)) {
        errorAt(peek(), "expected a type name");
        return t;
    }
    t->name = advance().text;

    if (match(Tok::Lt)) {
        if (t->name == "array") {
            // array<T, N>
            if (!check(Tok::Comma)) t->args.push_back(parseType());
            if (match(Tok::Comma)) {
                if (!check(Tok::Gt)) t->arraySize = parseAdditive();
            }
            consumeGt();
        } else {
            while (!check(Tok::Gt) && !check(Tok::Shr) && !check(Tok::End)) {
                t->args.push_back(parseType());
                if (!match(Tok::Comma)) break;
            }
            consumeGt();
        }
    }
    return t;
}

} // namespace cxi
