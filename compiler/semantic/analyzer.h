#pragma once

#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "compiler/ast/ast.h"
#include "compiler/diagnostics/diagnostics.h"
#include "compiler/ir/ir.h"
#include "compiler/modules/module_manager.h"
#include "compiler/support/source.h"
#include "compiler/symbols/symbol_table.h"
#include "compiler/types/type.h"

namespace cxi {

struct FfiBindings;

struct Value {
    IRValue ir;
    Type* type = nullptr;
};

struct ConstValue {
    enum class K { Int, Float, Str, Bool, Null };
    K k = K::Null;
    int64_t i = 0;
    double f = 0.0;
    std::string s;
    bool b = false;

    static ConstValue makeInt(int64_t v) { ConstValue c; c.k = K::Int; c.i = v; return c; }
    static ConstValue makeFloat(double v) { ConstValue c; c.k = K::Float; c.f = v; return c; }
    static ConstValue makeStr(std::string v) { ConstValue c; c.k = K::Str; c.s = std::move(v); return c; }
    static ConstValue makeBool(bool v) { ConstValue c; c.k = K::Bool; c.b = v; return c; }
};

class Analyzer {
public:
    Analyzer(SourceManager& sources, DiagnosticEngine& diags, TypeContext& types);

    // Analyzes all modules and fills `out` with IR.
    bool analyze(std::vector<LoadedModule>& modules, IRModule& out);

    int optimizeLevel() const { return optimizeLevel_; }
    bool sawOptimizeDirective() const { return sawOptimizeDirective_; }
    const std::set<std::string>& usedBuiltinModules() const { return builtinModules_; }

private:
    struct UnwindAction {
        enum class K { Defer, TryPop };
        K kind;
        Stmt* stmt = nullptr;
        Scope* scope = nullptr;
    };

    struct LoopCtx {
        Block* breakTarget = nullptr;
        Block* continueTarget = nullptr;
        size_t unwindBase = 0;
    };

    SourceManager& sources_;
    DiagnosticEngine& diags_;
    TypeContext& ctx_;

    IRModule* module_ = nullptr;
    std::vector<VarDeclStmt*> globalDecls_;
    IRValue varAddr(Symbol* sym);
    void analyzeGlobals();
    Scope* global_ = nullptr;
    Scope* curScope_ = nullptr;
    std::vector<std::unique_ptr<Scope>> scopeArena_;

    std::unordered_map<std::string, Type*> aliases_;
    std::unordered_map<std::string, RecordDef*> recordDefs_;
    std::unordered_map<std::string, EnumDef*> enumDefs_;
    std::unordered_map<std::string, ConstValue> globalConsts_;
    std::set<std::string> builtinModules_;
    std::vector<FnSig*> functions_;
    int optimizeLevel_ = 1;
    bool sawOptimizeDirective_ = false;

    // Current function state
    FnSig* curFn_ = nullptr;
    IRFunction* curIR_ = nullptr;
    Block* curBlock_ = nullptr;
    std::vector<UnwindAction> unwind_;
    std::vector<LoopCtx> loops_;
    bool emittingDefer_ = false;

    // Errors -----------------------------------------------------------------
    void error(const std::string& code, const std::string& msg, SourceLoc loc,
               const std::string& help = "");
    void warn(const std::string& code, const std::string& msg, SourceLoc loc,
              const std::string& help = "");

    // Types ------------------------------------------------------------------
    Type* resolveType(TypeRef* ref);
    Type* resolveTypeName(const std::string& name, SourceLoc loc);
    void defineRecord(RecordDeclStmt* rec);
    void defineEnum(EnumDeclStmt* en);
    void defineAlias(UsingStmt* u);

    // Symbols ----------------------------------------------------------------
    Scope* newScope(Scope* parent);
    Symbol* declareVar(const std::string& name, Type* type, bool isConst, SourceLoc loc);
    Symbol* addOverload(const std::string& name, FnSig* sig);
    FnSig* resolveCall(const std::string& name, const std::vector<Value>& args,
                       SourceLoc loc);

    // Declarations -----------------------------------------------------------
    void collectModule(LoadedModule& mod);
    void declareFunction(FnDeclStmt* fn);
    void analyzeFunction(FnSig* sig);

    // Statements -------------------------------------------------------------
    void analyzeBlock(BlockStmt* block, Scope* parent);
    void analyzeStmt(Stmt* stmt);
    void analyzeVarDecl(VarDeclStmt* d);
    void analyzeAssign(AssignStmt* a);
    void analyzeMutation(MutationStmt* m);
    void analyzeIf(IfStmt* s);
    void analyzeWhile(WhileStmt* s);
    void analyzeFor(ForStmt* s);
    void analyzeEach(EachStmt* s);
    void analyzeRepeat(RepeatStmt* s);
    void analyzeReturn(ReturnStmt* s);
    void analyzeMatch(MatchStmt* s);
    void analyzeGuard(GuardStmt* s);
    void analyzeAttempt(AttemptStmt* s);
    void analyzeExprStmt(ExprStmt* s);

    // Expressions ------------------------------------------------------------
    Value emitExpr(Expr* e, Type* expected);
    Value emitIdent(IdentExpr* e);
    Value emitField(FieldExpr* e);
    Value emitIndex(IndexExpr* e);
    Value emitCall(CallExpr* e);
    Value emitFuncRef(IdentExpr* e, Type* expected);
    Value emitIndirectCall(CallExpr* e, Symbol* var);
    Value emitUnary(UnaryExpr* e);
    Value emitBinary(BinaryExpr* e);
    Value emitCastExpr(CastExpr* e);
    Value emitRecordLiteral(RecordLitExpr* e);
    Value emitArrayLiteral(ArrayLitExpr* e, Type* expected);

    // IR helpers -------------------------------------------------------------
    int newTemp(int64_t size = 0) { return curIR_->newTemp(size); }
    void emit(Inst inst);
    void emitTerm(Inst inst);
    void setBlock(Block* b) { curBlock_ = b; }
    void emitBr(Block* target);
    void emitCondBr(IRValue cond, Block* t, Block* f);
    void emitRet(IRValue v);
    IRValue emitBin(BinOp op, Type* type, IRValue a, IRValue b, SourceLoc loc);
    IRValue emitCallRuntime(const std::string& symbol, Type* ret, std::vector<IRValue> args,
                            SourceLoc loc);
    IRValue convertTo(const Value& v, Type* to, SourceLoc loc, bool force = false);
    IRValue emitCompound(Tok op, const Value& cur, const Value& rhs, SourceLoc loc);
    Value emitPatternMatch(const Value& subj, const ConstValue& cv, SourceLoc loc);
    Value emitFormatAst(CallExpr* e);
    Value defaultValue(Type* t, SourceLoc loc);
    void emitPrint(const Value& v, SourceLoc loc);
    IRValue emitStrOf(const Value& v, SourceLoc loc);
    bool isOutputExpr(Expr* e);
    void emitUnwind(size_t base);
    void emitTryPop(SourceLoc loc);

    // Foreign (C / C++) libraries --------------------------------------------
    void registerFfi(DirectiveStmt* d);

public:
    void setFfiBindings(const FfiBindings* b) { ffi_ = b; }
private:
    const FfiBindings* ffi_ = nullptr;

    // Builtins ---------------------------------------------------------------
    void registerBuiltinModule(const std::string& name);
    bool registerLegacyModule(const std::string& name);
    void registerTable(const std::string& name, bool& found);
    bool addSigLine(const std::string& module, const std::string& line);
    Type* parseSigType(const std::string& text, size_t& pos);
    void addConstSymbol(const std::string& name, Type* type, const std::string& value);

    // Generics-lite: functions instantiated from C Xi source text on demand.
    FnSig* instantiate(const std::string& name, const std::string& text, SourceLoc loc);
    std::string typeId(Type* t);
    std::unordered_map<std::string, FnSig*> instances_;
    std::vector<std::unique_ptr<Program>> generated_;
    Value emitCallSig(FnSig* sig, const std::vector<IRValue>& args, SourceLoc loc);
    Type* hintType_ = nullptr;

    // Collections ------------------------------------------------------------
    bool tryPolyCollections(const std::string& name, const std::vector<Value>& args,
                            Value& out, SourceLoc loc);
    int elemKind(Type* t);
    IRValue slotFor(const Value& v, Type* type, SourceLoc loc);
    IRValue loadFrom(IRValue ptr, Type* type, SourceLoc loc);
    IRValue mapKeyArg(const Value& key, Type* keyType, SourceLoc loc);
    Value emitMapNew(Type* mapType, SourceLoc loc);
    Value emitMapIndexRead(const Value& m, const Value& key, SourceLoc loc);
    IRValue emitMapSlot(const Value& m, const Value& key, SourceLoc loc);
    Value emitStrOfComposite(const Value& v, SourceLoc loc);
    void addBuiltin(const char* name, Type* ret, std::vector<Type*> params,
                    BuiltinKind kind, const char* symbol);
    void addBuiltinConst(const char* name, double value);
    bool tryPolymorphicBuiltin(const std::string& name, const std::vector<Value>& args,
                               Value& out, SourceLoc loc);
    Value emitListPush(const std::vector<Value>& args, SourceLoc loc);
    Value emitListPop(const std::vector<Value>& args, SourceLoc loc);
    Value emitListInsert(const std::vector<Value>& args, SourceLoc loc);
    Value emitListRemove(const std::vector<Value>& args, SourceLoc loc);
    Value emitListClear(const std::vector<Value>& args, SourceLoc loc);
    Value emitListReverse(const std::vector<Value>& args, SourceLoc loc);
    Value emitListSort(const std::vector<Value>& args, SourceLoc loc);
    Value emitLength(const std::vector<Value>& args, SourceLoc loc);
    Value emitShuffle(const std::vector<Value>& args, SourceLoc loc);
    Value emitChoice(const std::vector<Value>& args, SourceLoc loc);

    // Constants --------------------------------------------------------------
    bool evalConst(Expr* e, ConstValue& out);
    Type* inferReturnType(FnSig* sig);
    Type* inferExprType(Expr* e, FnSig* owner);
};

} // namespace cxi
