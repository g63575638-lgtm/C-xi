#pragma once

#include <memory>
#include <vector>

#include "compiler/ast/ast.h"
#include "compiler/diagnostics/diagnostics.h"
#include "compiler/lexer/token.h"

namespace cxi {

class Parser {
public:
    Parser(std::vector<Token> tokens, DiagnosticEngine& diags, std::string path);

    std::unique_ptr<Program> parseProgram();

private:
    std::vector<Token> toks_;
    size_t pos_ = 0;
    DiagnosticEngine& diags_;
    std::string path_;
    std::vector<Token> pushed_;

    const Token& peek(int ahead = 0) const;
    const Token& advance();
    bool check(Tok t) const { return peek().type == t; }
    bool checkNext(Tok t) const { return peek(1).type == t; }
    bool match(Tok t);
    bool expect(Tok t, const std::string& msg);
    void errorAt(const Token& tok, const std::string& msg);
    void synchronize();

    void pushBack(Token t);

    // Declarations
    std::unique_ptr<Stmt> parseTopLevel();
    std::unique_ptr<Stmt> parseDirective();
    std::unique_ptr<Stmt> parseFnDecl();
    bool looksLikeFunctionDecl();
    std::unique_ptr<Stmt> parseRecordDecl();
    std::unique_ptr<Stmt> parseEnumDecl();
    std::unique_ptr<Stmt> parseUsing();
    std::unique_ptr<Stmt> parseVarDecl(bool isConst);

    // Statements
    std::unique_ptr<Stmt> parseStmt();
    std::unique_ptr<BlockStmt> parseBlock();
    std::unique_ptr<Stmt> parseIf();
    std::unique_ptr<Stmt> parseWhile();
    std::unique_ptr<Stmt> parseFor();
    std::unique_ptr<Stmt> parseEach();
    std::unique_ptr<Stmt> parseRepeat();
    std::unique_ptr<Stmt> parseReturn();
    std::unique_ptr<Stmt> parseMatch();
    std::unique_ptr<Stmt> parseGuard();
    std::unique_ptr<Stmt> parseAttempt();
    std::unique_ptr<Stmt> parseDefer();
    std::unique_ptr<Stmt> parseExprStatement();

    // Expressions
    std::unique_ptr<Expr> parseExpr();
    std::unique_ptr<Expr> parseShl();
    std::unique_ptr<Expr> parseOr();
    std::unique_ptr<Expr> parseAnd();
    std::unique_ptr<Expr> parseBitOr();
    std::unique_ptr<Expr> parseBitXor();
    std::unique_ptr<Expr> parseBitAnd();
    std::unique_ptr<Expr> parseEquality();
    std::unique_ptr<Expr> parseRelational();
    std::unique_ptr<Expr> parseAdditive();
    std::unique_ptr<Expr> parseMultiplicative();
    std::unique_ptr<Expr> parseUnary();
    std::unique_ptr<Expr> parsePostfix();
    std::unique_ptr<Expr> parsePrimary();
    std::unique_ptr<Expr> parseRecordLiteral(const Token& nameTok);
    std::unique_ptr<Expr> parseArrayLiteral();
    std::unique_ptr<Expr> parseCall(const Token& nameTok);

    std::unique_ptr<TypeRef> parseType();
    bool consumeGt();
    std::unique_ptr<BlockStmt> parseFunctionBody();
    std::unique_ptr<Stmt> parseBlockOrStatement();
};

} // namespace cxi
