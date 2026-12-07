#pragma once

#include <memory>
#include <string>
#include <vector>

#include "compiler/lexer/token.h"
#include "compiler/support/source.h"

namespace cxi {

struct Expr;
struct Stmt;
struct TypeRef;

// ---------------------------------------------------------------------------
// Type references (syntax level). Resolved into types::Type by the analyzer.
// ---------------------------------------------------------------------------
struct TypeRef {
    SourceLoc loc;
    std::string name;
    std::vector<std::unique_ptr<TypeRef>> args;
    std::unique_ptr<Expr> arraySize;  // array<T, N>
    bool isFunc = false;              // fn(A, B) -> R : args = params, funcRet = R
    std::unique_ptr<TypeRef> funcRet;

    TypeRef() = default;
    ~TypeRef();
};

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------
struct Expr {
    enum class Kind {
        IntLit, FloatLit, BoolLit, CharLit, StrLit,
        ArrayLit, RecordLit, Ident, Field, Index, Call,
        Unary, Binary, Cast, Sink, Paren,
    };
    Kind kind;
    SourceLoc loc;

    explicit Expr(Kind k) : kind(k) {}
    virtual ~Expr() = default;
};

struct IntLitExpr : Expr {
    int64_t value = 0;
    IntLitExpr() : Expr(Kind::IntLit) {}
};

struct FloatLitExpr : Expr {
    double value = 0.0;
    FloatLitExpr() : Expr(Kind::FloatLit) {}
};

struct BoolLitExpr : Expr {
    bool value = false;
    BoolLitExpr() : Expr(Kind::BoolLit) {}
};

struct CharLitExpr : Expr {
    uint32_t value = 0;
    CharLitExpr() : Expr(Kind::CharLit) {}
};

struct StrLitExpr : Expr {
    std::string value;
    StrLitExpr() : Expr(Kind::StrLit) {}
};

struct ArrayLitExpr : Expr {
    std::vector<std::unique_ptr<Expr>> items;
    ArrayLitExpr() : Expr(Kind::ArrayLit) {}
};

struct RecordLitExpr : Expr {
    std::string typeName;
    std::vector<std::pair<std::string, std::unique_ptr<Expr>>> fields;
    RecordLitExpr() : Expr(Kind::RecordLit) {}
};

struct IdentExpr : Expr {
    std::string name;
    IdentExpr() : Expr(Kind::Ident) {}
};

struct FieldExpr : Expr {
    std::unique_ptr<Expr> base;
    std::string field;
    FieldExpr() : Expr(Kind::Field) {}
};

struct IndexExpr : Expr {
    std::unique_ptr<Expr> base;
    std::unique_ptr<Expr> index;
    IndexExpr() : Expr(Kind::Index) {}
};

struct CallExpr : Expr {
    std::string callee;
    std::vector<std::unique_ptr<Expr>> args;
    CallExpr() : Expr(Kind::Call) {}
};

struct UnaryExpr : Expr {
    Tok op = Tok::Plus;
    std::unique_ptr<Expr> operand;
    UnaryExpr() : Expr(Kind::Unary) {}
};

struct BinaryExpr : Expr {
    Tok op = Tok::Plus;
    std::unique_ptr<Expr> lhs;
    std::unique_ptr<Expr> rhs;
    BinaryExpr() : Expr(Kind::Binary) {}
};

struct CastExpr : Expr {
    std::unique_ptr<Expr> operand;
    std::unique_ptr<TypeRef> target;
    CastExpr() : Expr(Kind::Cast) {}
};

struct SinkExpr : Expr {
    SinkExpr() : Expr(Kind::Sink) {}
};

struct ParenExpr : Expr {
    std::unique_ptr<Expr> inner;
    ParenExpr() : Expr(Kind::Paren) {}
};

// ---------------------------------------------------------------------------
// Statements
// ---------------------------------------------------------------------------
struct Stmt {
    enum class Kind {
        Expr, VarDecl, Assign, Mutation, Block, If, While, For, Each, Repeat,
        Return, Stop, Skip, Defer, Match, Guard, Attempt, FnDecl, RecordDecl,
        EnumDecl, Using, Directive, Empty,
    };
    Kind kind;
    SourceLoc loc;

    explicit Stmt(Kind k) : kind(k) {}
    virtual ~Stmt() = default;
};

struct ExprStmt : Stmt {
    std::unique_ptr<Expr> expr;
    ExprStmt() : Stmt(Kind::Expr) {}
};

struct VarDeclStmt : Stmt {
    bool isConst = false;
    std::string name;
    std::unique_ptr<TypeRef> type;  // optional annotation
    std::unique_ptr<Expr> init;     // optional
    VarDeclStmt() : Stmt(Kind::VarDecl) {}
};

struct AssignStmt : Stmt {
    std::unique_ptr<Expr> target;
    std::unique_ptr<Expr> value;
    bool compound = false;
    Tok op = Tok::Assign;  // for compound assignment
    AssignStmt() : Stmt(Kind::Assign) {}
};

struct MutationStmt : Stmt {
    std::string name;
    Tok op = Tok::Plus;             // + - * / %
    std::unique_ptr<Expr> operand;  // may be null (i+)
    MutationStmt() : Stmt(Kind::Mutation) {}
};

struct BlockStmt : Stmt {
    std::vector<std::unique_ptr<Stmt>> stmts;
    BlockStmt() : Stmt(Kind::Block) {}
};

struct IfStmt : Stmt {
    std::unique_ptr<Expr> cond;
    std::unique_ptr<Stmt> thenBranch;
    std::unique_ptr<Stmt> elseBranch;  // optional
    IfStmt() : Stmt(Kind::If) {}
};

struct WhileStmt : Stmt {
    std::unique_ptr<Expr> cond;
    std::unique_ptr<Stmt> body;
    WhileStmt() : Stmt(Kind::While) {}
};

struct ForStmt : Stmt {
    std::unique_ptr<Stmt> init;   // VarDecl or Assign or null
    std::unique_ptr<Expr> cond;   // optional
    std::unique_ptr<Stmt> step;   // Mutation/Assign or null
    std::unique_ptr<Stmt> body;
    std::string loopVar;          // for default step
    ForStmt() : Stmt(Kind::For) {}
};

struct EachStmt : Stmt {
    std::string var;
    std::unique_ptr<Expr> iterable;
    std::unique_ptr<Stmt> body;
    EachStmt() : Stmt(Kind::Each) {}
};

struct RepeatStmt : Stmt {
    std::unique_ptr<Expr> count;
    std::unique_ptr<Stmt> body;
    RepeatStmt() : Stmt(Kind::Repeat) {}
};

struct ReturnStmt : Stmt {
    std::unique_ptr<Expr> value;  // optional
    ReturnStmt() : Stmt(Kind::Return) {}
};

struct StopStmt : Stmt {
    StopStmt() : Stmt(Kind::Stop) {}
};

struct SkipStmt : Stmt {
    SkipStmt() : Stmt(Kind::Skip) {}
};

struct DeferStmt : Stmt {
    std::unique_ptr<Stmt> body;  // block or simple statement
    DeferStmt() : Stmt(Kind::Defer) {}
};

struct MatchArm {
    std::vector<std::unique_ptr<Expr>> patterns;  // empty => wildcard
    std::unique_ptr<Stmt> body;
};

struct MatchStmt : Stmt {
    std::unique_ptr<Expr> subject;
    std::vector<MatchArm> arms;
    MatchStmt() : Stmt(Kind::Match) {}
};

struct GuardStmt : Stmt {
    std::unique_ptr<Expr> cond;
    std::unique_ptr<Stmt> body;  // executed when cond is false; must exit scope
    GuardStmt() : Stmt(Kind::Guard) {}
};

struct AttemptStmt : Stmt {
    std::unique_ptr<Stmt> body;
    std::string catchVar;  // optional
    std::unique_ptr<Stmt> handler;
    AttemptStmt() : Stmt(Kind::Attempt) {}
};

struct Param {
    SourceLoc loc;
    std::string name;
    std::unique_ptr<TypeRef> type;
    std::unique_ptr<Expr> defaultExpr;  // optional
};

struct FnDeclStmt : Stmt {
    std::string name;
    std::vector<Param> params;
    std::unique_ptr<TypeRef> retType;  // optional
    bool hasRetType = false;
    std::unique_ptr<BlockStmt> body;
    FnDeclStmt() : Stmt(Kind::FnDecl) {}
};

struct RecordField {
    std::string name;
    std::unique_ptr<TypeRef> type;
    SourceLoc loc;
};

struct RecordDeclStmt : Stmt {
    std::string name;
    std::vector<RecordField> fields;
    RecordDeclStmt() : Stmt(Kind::RecordDecl) {}
};

struct EnumMember {
    std::string name;
    std::unique_ptr<Expr> value;  // optional
    SourceLoc loc;
};

struct EnumDeclStmt : Stmt {
    std::string name;
    std::vector<EnumMember> members;
    EnumDeclStmt() : Stmt(Kind::EnumDecl) {}
};

struct UsingStmt : Stmt {
    std::string name;
    std::unique_ptr<TypeRef> target;
    UsingStmt() : Stmt(Kind::Using) {}
};

struct DirectiveStmt : Stmt {
    std::string name;   // add, connect, addc, addcpp, link, optimize, target, memory
    std::string value;                 // first value
    std::vector<std::string> values;   // all values (#connect a, b;)
    bool systemInclude = false;        // #addc <math.h>;
    DirectiveStmt() : Stmt(Kind::Directive) {}
};

struct EmptyStmt : Stmt {
    EmptyStmt() : Stmt(Kind::Empty) {}
};

struct Program {
    std::vector<std::unique_ptr<Stmt>> items;
    std::string path;
};

// Convenience downcasts.
template <typename T>
T* as(Expr* e) {
    return static_cast<T*>(e);
}
template <typename T>
const T* as(const Expr* e) {
    return static_cast<const T*>(e);
}
template <typename T>
T* as(Stmt* s) {
    return static_cast<T*>(s);
}
template <typename T>
const T* as(const Stmt* s) {
    return static_cast<const T*>(s);
}

} // namespace cxi
