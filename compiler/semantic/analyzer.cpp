#include "compiler/semantic/analyzer.h"
#include "compiler/ffi/ffi.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

namespace cxi {

// ===========================================================================
// Setup
// ===========================================================================

Analyzer::Analyzer(SourceManager& sources, DiagnosticEngine& diags, TypeContext& types)
    : sources_(sources), diags_(diags), ctx_(types) {
    global_ = newScope(nullptr);
    curScope_ = global_;
}

void Analyzer::error(const std::string& code, const std::string& msg, SourceLoc loc,
                     const std::string& help) {
    diags_.error(code, msg, loc, help);
}

void Analyzer::warn(const std::string& code, const std::string& msg, SourceLoc loc,
                    const std::string& help) {
    diags_.warn(code, msg, loc, help);
}

Scope* Analyzer::newScope(Scope* parent) {
    auto s = std::make_unique<Scope>();
    s->parent = parent;
    Scope* raw = s.get();
    scopeArena_.push_back(std::move(s));
    return raw;
}

// ===========================================================================
// IR helpers
// ===========================================================================

void Analyzer::emit(Inst inst) {
    if (curBlock_->terminated) {
        curBlock_ = curIR_->newBlock("dead");
    }
    curBlock_->insts.push_back(std::move(inst));
}

void Analyzer::emitTerm(Inst inst) {
    if (curBlock_->terminated) {
        curBlock_ = curIR_->newBlock("dead");
    }
    curBlock_->insts.push_back(std::move(inst));
    curBlock_->terminated = true;
}

void Analyzer::emitBr(Block* target) {
    Inst i(Op::Br);
    i.trueBlock = target;
    emitTerm(i);
}

void Analyzer::emitCondBr(IRValue cond, Block* t, Block* f) {
    Inst i(Op::CondBr);
    i.a = cond;
    i.trueBlock = t;
    i.falseBlock = f;
    emitTerm(i);
}

void Analyzer::emitRet(IRValue v) {
    Inst i(Op::Ret);
    i.a = v;
    emitTerm(i);
}

IRValue Analyzer::emitBin(BinOp op, Type* type, IRValue a, IRValue b, SourceLoc loc) {
    Inst i(Op::Bin);
    i.bop = op;
    i.type = type;
    i.a = a;
    i.b = b;
    i.dst = newTemp();
    i.loc = loc;
    emit(i);
    return IRValue::tmp(i.dst, type);
}

IRValue Analyzer::emitCallRuntime(const std::string& symbol, Type* ret,
                                  std::vector<IRValue> args, SourceLoc loc) {
    Inst c(Op::Call);
    c.symbol = symbol;
    c.type = ret;
    c.args = std::move(args);
    c.loc = loc;
    if (!ret->isVoid()) c.dst = newTemp();
    emit(c);
    if (ret->isVoid()) return IRValue::none();
    return IRValue::tmp(c.dst, ret);
}

static bool fitsInt(int64_t v, Type* t) {
    if (!t || !t->isInteger()) return false;
    if (t->bits >= 64) return true;
    if (t->isSigned) {
        int64_t lo = -(int64_t(1) << (t->bits - 1));
        int64_t hi = (int64_t(1) << (t->bits - 1)) - 1;
        return v >= lo && v <= hi;
    }
    int64_t hi = (int64_t(1) << t->bits) - 1;
    return v >= 0 && v <= hi;
}

IRValue Analyzer::convertTo(const Value& v, Type* to, SourceLoc loc, bool force) {
    if (!v.type || !to) return v.ir;
    if (v.type == to) return v.ir;
    if (v.ir.k == IRValue::K::ConstInt && to->isInteger() && fitsInt(v.ir.i, to))
        return IRValue::cint(v.ir.i, to);
    if (v.ir.k == IRValue::K::ConstFloat && to->isFloat())
        return IRValue::cfloat(v.ir.f, to);
    if (!force && ctx_.conversionScore(v.type, to) < 0) {
        error("E0020", "cannot convert " + v.type->toString() + " to " + to->toString(),
              loc, "use an explicit cast: value as " + to->toString());
        return v.ir;
    }
    Inst c(Op::Cast);
    c.a = v.ir;
    c.type = to;
    c.dst = newTemp();
    c.loc = loc;

    Type* from = v.type;
    if (from->isInteger() || from->isChar() || from->isEnum() || from->isBool()) {
        if (to->isInteger()) {
            if (from->isBool()) c.cast = CastKind::Zext;
            else if (to->bits < from->bits) c.cast = CastKind::Trunc;
            else if (from->isSignedInt() && !to->isSignedInt()) c.cast = CastKind::Sext;
            else if (!from->isSignedInt() && to->isSignedInt()) c.cast = CastKind::Zext;
            else if (to->bits > from->bits) c.cast = from->isSignedInt() ? CastKind::Sext : CastKind::Zext;
            else c.cast = CastKind::Bitcast;
        } else if (to->isFloat()) {
            c.cast = (from->isUnsignedInt() && !from->isChar()) ? CastKind::UiToFp
                                                               : CastKind::SiToFp;
        }
    } else if (from->isFloat()) {
        if (to->isInteger()) c.cast = to->isSignedInt() ? CastKind::FpToSi : CastKind::FpToUi;
        else c.cast = CastKind::FpFp;
    } else if (from->isNull()) {
        c.cast = CastKind::Bitcast;
    }
    emit(c);
    return IRValue::tmp(c.dst, to);
}

Value Analyzer::defaultValue(Type* t, SourceLoc) {
    if (!t) return {IRValue::none(), ctx_.voidT};
    if (t->isBool()) return {IRValue::cint(0, t), t};
    if (t->isInteger() || t->isChar()) return {IRValue::cint(0, t), t};
    if (t->isFloat()) return {IRValue::cfloat(0.0, t), t};
    if (t->isStr()) return {IRValue::cstr("", t), t};
    if (t->isAggregate() || t->isEnum() || t->isNull() || t->isFunc()) return {IRValue::nullValue(t), t};
    return {IRValue::none(), t};
}

// ===========================================================================
// Type resolution
// ===========================================================================

Type* Analyzer::resolveTypeName(const std::string& name, SourceLoc loc) {
    auto it = aliases_.find(name);
    if (it != aliases_.end()) return it->second;
    if (Type* b = ctx_.builtinNamed(name)) return b;
    auto rit = recordDefs_.find(name);
    if (rit != recordDefs_.end()) return ctx_.recordOf(rit->second);
    auto eit = enumDefs_.find(name);
    if (eit != enumDefs_.end()) return ctx_.enumOf(eit->second);
    error("E0013", "unknown type '" + name + "'", loc);
    return nullptr;
}

Type* Analyzer::resolveType(TypeRef* ref) {
    if (!ref) return nullptr;
    const std::string& n = ref->name;

    if (ref->isFunc) {
        std::vector<Type*> params;
        for (auto& a : ref->args) {
            Type* p = resolveType(a.get());
            if (!p) return nullptr;
            params.push_back(p);
        }
        Type* ret = ctx_.voidT;
        if (ref->funcRet) {
            ret = resolveType(ref->funcRet.get());
            if (!ret) return nullptr;
        }
        return ctx_.funcOf(ret, std::move(params));
    }

    if (n == "map") {
        if (ref->args.size() != 2) {
            error("E0014", "type 'map' expects two type arguments: map<K, V>", ref->loc);
            return nullptr;
        }
        Type* k = resolveType(ref->args[0].get());
        Type* v = resolveType(ref->args[1].get());
        if (!k || !v) return nullptr;
        if (!(k->isInteger() || k->isStr() || k->isChar() || k->isBool() || k->isEnum())) {
            error("E0014", "map keys must be integers, str, char, bool or enum values", ref->loc);
            return nullptr;
        }
        return ctx_.mapOf(k, v);
    }
    if (n == "set") {
        if (ref->args.size() != 1) {
            error("E0014", "type 'set' expects one type argument: set<T>", ref->loc);
            return nullptr;
        }
        Type* k = resolveType(ref->args[0].get());
        if (!k) return nullptr;
        if (!(k->isInteger() || k->isStr() || k->isChar() || k->isBool() || k->isEnum())) {
            error("E0014", "set elements must be integers, str, char, bool or enum values", ref->loc);
            return nullptr;
        }
        return ctx_.setOf(k);
    }
    if (n == "list" || n == "array" || n == "pair" ||
        n == "tuple" || n == "optional" || n == "variant" || n == "unique" ||
        n == "shared" || n == "buffer" || n == "stack" || n == "queue" || n == "deque") {
        if (ref->args.size() != 1) {
            error("E0014", "type '" + n + "' expects exactly one type argument", ref->loc);
            return nullptr;
        }
        Type* elem = resolveType(ref->args[0].get());
        if (!elem) return nullptr;
        if (n == "list" || n == "stack" || n == "queue" || n == "deque") return ctx_.listOf(elem);
        if (n == "array") {
            if (!ref->arraySize) {
                error("E0015", "array<T, N> requires a length", ref->loc);
                return nullptr;
            }
            ConstValue cv;
            if (!evalConst(ref->arraySize.get(), cv) || cv.k != ConstValue::K::Int) {
                error("E0016", "array length must be a constant integer", ref->loc);
                return nullptr;
            }
            if (cv.i < 0) {
                error("E0017", "array length must be non-negative", ref->loc);
                return nullptr;
            }
            return ctx_.arrayOf(elem, cv.i);
        }
        error("E0018", "type '" + n + "' is not implemented yet (planned feature)", ref->loc);
        return nullptr;
    }
    return resolveTypeName(n, ref->loc);
}

void Analyzer::defineAlias(UsingStmt* u) {
    if (!u->target) return;
    Type* t = resolveType(u->target.get());
    if (!t) return;
    auto it = aliases_.find(u->name);
    if (it != aliases_.end()) {
        if (it->second == t) return;  // idempotent re-alias
        error("E0019", "type alias '" + u->name + "' is already defined", u->loc);
        return;
    }
    if (ctx_.builtinNamed(u->name) && ctx_.builtinNamed(u->name) != t) {
        error("E0019", "cannot redefine builtin type '" + u->name + "'", u->loc);
        return;
    }
    aliases_[u->name] = t;
}

void Analyzer::defineRecord(RecordDeclStmt* rec) {
    auto it = recordDefs_.find(rec->name);
    if (it == recordDefs_.end()) {
        error("E0019", "record '" + rec->name + "' is not registered", rec->loc);
        return;
    }
    RecordDef* def = it->second;
    if (!def->fields.empty()) {
        error("E0019", "record '" + rec->name + "' is already defined", rec->loc);
        return;
    }
    int64_t offset = 0;
    int64_t maxAlign = 8;
    for (auto& f : rec->fields) {
        Type* t = resolveType(f.type.get());
        if (!t) continue;
        if (def->findField(f.name)) {
            error("E0019", "duplicate field '" + f.name + "' in record '" + rec->name + "'",
                  f.loc);
            continue;
        }
        int64_t align = t->alignment();
        offset = (offset + align - 1) / align * align;
        def->fields.push_back({f.name, t, offset});
        offset += std::max<int64_t>(1, t->storageSize());
        maxAlign = std::max<int64_t>(maxAlign, align);
    }
    def->size = (offset + maxAlign - 1) / maxAlign * maxAlign;
    if (def->size == 0) def->size = 8;
}

void Analyzer::defineEnum(EnumDeclStmt* en) {
    auto it = enumDefs_.find(en->name);
    if (it == enumDefs_.end()) {
        error("E0019", "enum '" + en->name + "' is not registered", en->loc);
        return;
    }
    EnumDef* def = it->second;
    if (!def->members.empty()) {
        error("E0019", "enum '" + en->name + "' is already defined", en->loc);
        return;
    }
    int64_t next = 0;
    for (auto& m : en->members) {
        if (m.value) {
            ConstValue cv;
            if (!evalConst(m.value.get(), cv) || cv.k != ConstValue::K::Int) {
                error("E0016", "enum member value must be a constant integer", m.loc);
                continue;
            }
            next = cv.i;
        }
        if (def->find(m.name)) {
            error("E0019", "duplicate enum member '" + m.name + "'", m.loc);
            continue;
        }
        def->members.push_back({m.name, next});
        ++next;
    }
}

// ===========================================================================
// Symbols
// ===========================================================================

Symbol* Analyzer::declareVar(const std::string& name, Type* type, bool isConst,
                             SourceLoc loc) {
    if (curScope_->findLocal(name)) {
        error("E0022", "variable '" + name + "' is already declared in this scope", loc);
        return nullptr;
    }
    int t = newTemp();
    Inst a(Op::Alloca);
    a.dst = t;
    a.type = type;
    a.imm = 8;
    a.loc = loc;
    emit(a);

    auto* sym = new Symbol();
    sym->kind = Symbol::Kind::Var;
    sym->name = name;
    sym->type = type;
    sym->isConst = isConst;
    sym->temp = t;
    curScope_->symbols[name] = sym;
    return sym;
}

Symbol* Analyzer::addOverload(const std::string& name, FnSig* sig) {
    Symbol* sym = global_->findLocal(name);
    if (!sym) {
        sym = new Symbol();
        sym->kind = Symbol::Kind::Func;
        sym->name = name;
        global_->symbols[name] = sym;
    } else if (sym->kind != Symbol::Kind::Func) {
        error("E0023", "'" + name + "' is already declared as a value", sig->loc);
        return nullptr;
    }
    for (size_t oi = 0; oi < sym->overloads.size(); ++oi) {
        FnSig* other = sym->overloads[oi];
        if (other->params.size() != sig->params.size()) continue;
        bool same = true;
        for (size_t i = 0; i < sig->params.size(); ++i)
            if (other->params[i] != sig->params[i]) { same = false; break; }
        if (same && other->isBuiltin && !sig->isBuiltin) {
            // A function written by the user replaces the library function of the same signature.
            sym->overloads[oi] = sig;
            return sym;
        }
        if (same && sig->isBuiltin) return sym;   // already provided (another module, or the user's own function wins)
        if (same) {
            std::string where;
            if (other->loc.valid()) where = "it is already defined in " + other->loc.file->path + ":" + std::to_string(other->loc.line);
            error("E0023", "duplicate definition of function '" + name + "' with the same signature",
                  sig->loc, where);
            return nullptr;
        }
    }
    sym->overloads.push_back(sig);
    return sym;
}

FnSig* Analyzer::resolveCall(const std::string& name, const std::vector<Value>& args,
                             SourceLoc loc) {
    Symbol* sym = curScope_->find(name);
    if (!sym) {
        error("E0012", "undefined function '" + name + "'", loc,
              "declare it with 'fn " + name + "(...)' or add the module that provides it");
        return nullptr;
    }
    if (sym->kind != Symbol::Kind::Func) {
        error("E0024", "'" + name + "' is not a function", loc);
        return nullptr;
    }

    FnSig* best = nullptr;
    int bestScore = 0;
    bool ambiguous = false;
    for (FnSig* sig : sym->overloads) {
        if (sig->isBuiltin && sig->bkind != BuiltinKind::Direct) continue;
        size_t required = sig->params.size();
        size_t minArgs = required;
        while (minArgs > 0 && minArgs - 1 < sig->defaults.size() &&
               sig->defaults[minArgs - 1] != nullptr)
            --minArgs;
        if (args.size() > required || args.size() < minArgs) continue;

        int score = 0;
        bool ok = true;
        for (size_t i = 0; i < args.size(); ++i) {
            int s = ctx_.conversionScore(args[i].type, sig->params[i]);
            if (s < 0 && args[i].ir.k == IRValue::K::ConstInt &&
                fitsInt(args[i].ir.i, sig->params[i]))
                s = 0;
            if (s < 0) { ok = false; break; }
            score += s;
        }
        if (!ok) continue;
        if (!best || score < bestScore) {
            best = sig;
            bestScore = score;
            ambiguous = false;
        } else if (score == bestScore) {
            ambiguous = true;
        }
    }
    if (!best) {
        error("E0025", "no matching overload for function '" + name + "'", loc,
              "check the number and types of arguments");
        return nullptr;
    }
    if (ambiguous) {
        error("E0026", "ambiguous call to function '" + name + "'", loc);
        return nullptr;
    }
    return best;
}

// ===========================================================================
// Declarations
// ===========================================================================

void Analyzer::declareFunction(FnDeclStmt* fn) {
    auto* sig = new FnSig();
    sig->name = fn->name;
    sig->loc = fn->loc;
    static int counter = 0;
    sig->mangled = "cxi_" + fn->name + "_" + std::to_string(counter++);
    bool ok = true;
    for (auto& p : fn->params) {
        Type* t = resolveType(p.type.get());
        if (!t) { ok = false; t = ctx_.intTy(64, true); }
        sig->params.push_back(t);
        sig->paramNames.push_back(p.name);
        sig->defaults.push_back(p.defaultExpr.get());
    }
    if (fn->hasRetType) {
        sig->ret = resolveType(fn->retType.get());
        if (!sig->ret) sig->ret = ctx_.voidT;
    } else {
        sig->ret = ctx_.voidT;
        sig->retKnown = false;
    }
    sig->body = fn->body.get();
    if (!ok) return;
    addOverload(fn->name, sig);
    functions_.push_back(sig);
}

void Analyzer::collectModule(LoadedModule& mod) {
    for (auto& item : mod.program->items) {
        switch (item->kind) {
            case Stmt::Kind::Directive: {
                auto* d = static_cast<DirectiveStmt*>(item.get());
                if (d->name == "add") {
                    if (d->values.empty()) {
                        error("E0027", "#add requires a module name", d->loc);
                    }
                    for (const std::string& v : d->values) {
                        if (ModuleManager::isBuiltinModule(v)) registerBuiltinModule(v);
                    }
                    // User modules are resolved and loaded by the ModuleManager.
                } else if (d->name == "link" || d->name == "addasset" || d->name == "entry") {
                    // Handled by the linker / the module manager / the driver.
                } else if (d->name == "connect" || d->name == "addc" || d->name == "addcpp") {
                    registerFfi(d);  // .cxi paths were already loaded by the ModuleManager
                } else if (d->name == "optimize") {
                    if (d->value == "speed" || d->value == "size" || d->value == "debug") {
                        sawOptimizeDirective_ = true;
                        optimizeLevel_ = d->value == "debug" ? 0 : 2;
                    } else {
                        error("E0028", "unknown optimization mode '" + d->value + "'", d->loc,
                              "use speed, size or debug");
                    }
                } else if (d->name == "target") {
                    if (d->value != "native") {
                        error("E0083", "target '" + d->value +
                                           "' is not implemented yet (planned feature)",
                              d->loc, "the 0.1 backend targets native x86-64 only");
                    }
                } else if (d->name == "memory") {
                    if (d->value == "manual") {
                        warn("W0002", "#memory manual is not implemented yet; "
                                      "automatic memory management is used",
                             d->loc);
                    }
                } else {
                    error("E0029", "unknown compiler directive '#" + d->name + "'", d->loc);
                }
                break;
            }
            case Stmt::Kind::Using:
                defineAlias(static_cast<UsingStmt*>(item.get()));
                break;
            case Stmt::Kind::RecordDecl:
                defineRecord(static_cast<RecordDeclStmt*>(item.get()));
                break;
            case Stmt::Kind::EnumDecl:
                defineEnum(static_cast<EnumDeclStmt*>(item.get()));
                break;
            case Stmt::Kind::FnDecl:
                declareFunction(static_cast<FnDeclStmt*>(item.get()));
                break;
            case Stmt::Kind::VarDecl: {
                auto* v = static_cast<VarDeclStmt*>(item.get());
                if (!v->isConst) {
                    globalDecls_.push_back(v);
                    break;
                }
                if (!v->init) {
                    error("E0030", "top-level constants need a value", v->loc);
                    break;
                }
                ConstValue cv;
                if (!evalConst(v->init.get(), cv)) {
                    error("E0030",
                          "top-level 'const' values must be compile-time constants",
                          v->loc, "use a literal, an enum constant or constant arithmetic; "
                                  "for a runtime value use 'let' (a mutable global)");
                    break;
                }
                if (v->type) {
                    Type* t = resolveType(v->type.get());
                    if (t && t->isFloat() && cv.k == ConstValue::K::Int) {
                        cv = ConstValue::makeFloat(static_cast<double>(cv.i));
                    }
                }
                if (globalConsts_.count(v->name)) {
                    error("E0022", "constant '" + v->name + "' is already defined", v->loc);
                    break;
                }
                globalConsts_[v->name] = cv;
                break;
            }
            default:
                error("E0031", "this statement is not allowed at module scope", item->loc);
                break;
        }
    }
}

IRValue Analyzer::varAddr(Symbol* sym) {
    if (!sym->isGlobal) return IRValue::tmp(sym->temp, ctx_.intTy(64, true));
    Inst a(Op::FuncAddr);
    a.dst = newTemp();
    a.symbol = sym->globalSym;
    emit(a);
    return IRValue::tmp(a.dst, ctx_.intTy(64, true));
}

void Analyzer::analyzeGlobals() {
    if (globalDecls_.empty()) return;
    auto* sig = new FnSig();
    sig->name = "__init_globals";
    sig->mangled = "cxi___init_globals";
    sig->ret = ctx_.voidT;
    sig->retKnown = true;
    sig->analyzed = true;
    auto fn = std::make_unique<IRFunction>();
    fn->name = "__init_globals";
    fn->mangled = sig->mangled;
    fn->ret = ctx_.voidT;
    IRFunction* raw = fn.get();
    module_->functions.push_back(std::move(fn));
    sig->ir = raw;
    curFn_ = sig;
    curIR_ = raw;
    unwind_.clear();
    loops_.clear();
    Block* entry = raw->newBlock("entry");
    raw->entry = entry;
    curBlock_ = entry;
    curScope_ = newScope(global_);

    for (VarDeclStmt* d : globalDecls_) {
        if (Symbol* ex = global_->findLocal(d->name)) {
            // A global variable may reuse the name of a library function (the library one is hidden).
            bool allBuiltin = ex->kind == Symbol::Kind::Func;
            if (allBuiltin) for (FnSig* o : ex->overloads) if (!o->isBuiltin) allBuiltin = false;
            if (allBuiltin) global_->symbols.erase(d->name);
        }
        if (global_->findLocal(d->name) || globalConsts_.count(d->name)) {
            error("E0022", "global '" + d->name + "' is already defined", d->loc);
            continue;
        }
        Type* declared = d->type ? resolveType(d->type.get()) : nullptr;
        Value init{IRValue::none(), nullptr};
        if (d->init) init = emitExpr(d->init.get(), declared);
        Type* varType = declared ? declared : init.type;
        if (!varType) {
            error("E0035", "cannot infer the type of global '" + d->name + "'", d->loc,
                  "add a type annotation: let " + d->name + ": T = ...");
            continue;
        }
        auto* sym = new Symbol();
        sym->kind = Symbol::Kind::Var;
        sym->name = d->name;
        sym->type = varType;
        sym->isGlobal = true;
        sym->globalSym = "cxi_gv_" + d->name;
        module_->globals.push_back({sym->globalSym, 8});
        Value val = d->init ? Value{convertTo(init, varType, d->loc), varType} : defaultValue(varType, d->loc);
        Inst st(Op::Store);
        st.a = varAddr(sym);
        st.b = val.ir;
        st.type = varType;
        st.loc = d->loc;
        emit(st);
        global_->symbols[d->name] = sym;
    }
    emitRet(IRValue::none());
    curFn_ = nullptr;
    curIR_ = nullptr;
    curBlock_ = nullptr;
    curScope_ = global_;
}

void Analyzer::analyzeFunction(FnSig* sig) {
    if (sig->analyzed) return;
    sig->analyzed = true;
    if (sig->isBuiltin) return;

    if (!sig->retKnown) {
        Type* inferred = inferReturnType(sig);
        if (inferred) {
            sig->ret = inferred;
        } else {
            sig->ret = ctx_.voidT;
            error("E0032", "cannot infer the return type of '" + sig->name + "'", sig->loc,
                  "annotate it, for example: fn " + sig->name + "(...) -> i32");
        }
        sig->retKnown = true;
    }

    auto fn = std::make_unique<IRFunction>();
    fn->name = sig->name;
    fn->mangled = sig->mangled;
    fn->ret = sig->ret;
    fn->params = sig->params;
    IRFunction* raw = fn.get();
    module_->functions.push_back(std::move(fn));
    sig->ir = raw;

    curFn_ = sig;
    curIR_ = raw;
    unwind_.clear();
    loops_.clear();

    Block* entry = raw->newBlock("entry");
    raw->entry = entry;
    curBlock_ = entry;

    Scope* fnScope = newScope(global_);
    curScope_ = fnScope;

    for (size_t i = 0; i < sig->params.size(); ++i) {
        int t = newTemp();
        Inst a(Op::Alloca);
        a.dst = t;
        a.type = sig->params[i];
        a.imm = 8;
        a.loc = sig->loc;
        emit(a);
        raw->paramTemps.push_back(t);
        auto* sym = new Symbol();
        sym->kind = Symbol::Kind::Var;
        sym->name = sig->paramNames[i];
        sym->type = sig->params[i];
        sym->temp = t;
        fnScope->symbols[sig->paramNames[i]] = sym;
    }

    analyzeBlock(sig->body, fnScope);

    if (!curBlock_->terminated) {
        if (sig->ret->isVoid()) {
            emitRet(IRValue::none());
        } else {
            error("E0033", "function '" + sig->name + "' does not return a value on every path",
                  sig->loc);
        }
    }
    curFn_ = nullptr;
    curIR_ = nullptr;
    curBlock_ = nullptr;
    curScope_ = global_;
}

// ===========================================================================
// Statements
// ===========================================================================

void Analyzer::analyzeBlock(BlockStmt* block, Scope* parent) {
    Scope* scope = newScope(parent);
    Scope* saved = curScope_;
    curScope_ = scope;
    size_t base = unwind_.size();
    for (auto& st : block->stmts) analyzeStmt(st.get());
    if (!curBlock_->terminated) emitUnwind(base);
    unwind_.resize(base);
    curScope_ = saved;
}

void Analyzer::analyzeStmt(Stmt* stmt) {
    if (!stmt) return;
    switch (stmt->kind) {
        case Stmt::Kind::Expr: analyzeExprStmt(static_cast<ExprStmt*>(stmt)); break;
        case Stmt::Kind::VarDecl: analyzeVarDecl(static_cast<VarDeclStmt*>(stmt)); break;
        case Stmt::Kind::Assign: analyzeAssign(static_cast<AssignStmt*>(stmt)); break;
        case Stmt::Kind::Mutation: analyzeMutation(static_cast<MutationStmt*>(stmt)); break;
        case Stmt::Kind::Block: analyzeBlock(static_cast<BlockStmt*>(stmt), curScope_); break;
        case Stmt::Kind::If: analyzeIf(static_cast<IfStmt*>(stmt)); break;
        case Stmt::Kind::While: analyzeWhile(static_cast<WhileStmt*>(stmt)); break;
        case Stmt::Kind::For: analyzeFor(static_cast<ForStmt*>(stmt)); break;
        case Stmt::Kind::Each: analyzeEach(static_cast<EachStmt*>(stmt)); break;
        case Stmt::Kind::Repeat: analyzeRepeat(static_cast<RepeatStmt*>(stmt)); break;
        case Stmt::Kind::Return: analyzeReturn(static_cast<ReturnStmt*>(stmt)); break;
        case Stmt::Kind::Stop: {
            if (emittingDefer_) {
                error("E0082", "stop is not allowed inside a defer block", stmt->loc);
                break;
            }
            if (loops_.empty()) {
                error("E0034", "'stop' is only allowed inside a loop", stmt->loc);
                break;
            }
            LoopCtx& loop = loops_.back();
            emitUnwind(loop.unwindBase);
            emitBr(loop.breakTarget);
            break;
        }
        case Stmt::Kind::Skip: {
            if (emittingDefer_) {
                error("E0082", "skip is not allowed inside a defer block", stmt->loc);
                break;
            }
            if (loops_.empty()) {
                error("E0034", "'skip' is only allowed inside a loop", stmt->loc);
                break;
            }
            LoopCtx& loop = loops_.back();
            emitUnwind(loop.unwindBase);
            emitBr(loop.continueTarget);
            break;
        }
        case Stmt::Kind::Defer: {
            auto* d = static_cast<DeferStmt*>(stmt);
            if (emittingDefer_) {
                error("E0081", "nested defer blocks are not supported", stmt->loc);
                break;
            }
            unwind_.push_back({UnwindAction::K::Defer, d->body.get(), curScope_});
            break;
        }
        case Stmt::Kind::Match: analyzeMatch(static_cast<MatchStmt*>(stmt)); break;
        case Stmt::Kind::Guard: analyzeGuard(static_cast<GuardStmt*>(stmt)); break;
        case Stmt::Kind::Attempt: analyzeAttempt(static_cast<AttemptStmt*>(stmt)); break;
        case Stmt::Kind::Directive: {
            auto* d = static_cast<DirectiveStmt*>(stmt);
            if (d->name == "add") {
                error("E0027", "#add is only allowed at module scope", d->loc);
            }
            break;
        }
        case Stmt::Kind::FnDecl:
        case Stmt::Kind::RecordDecl:
        case Stmt::Kind::EnumDecl:
        case Stmt::Kind::Using:
            error("E0031", "declarations are only allowed at module scope", stmt->loc);
            break;
        case Stmt::Kind::Empty:
            break;
    }
}

void Analyzer::analyzeVarDecl(VarDeclStmt* d) {
    Type* declared = d->type ? resolveType(d->type.get()) : nullptr;
    Value init{IRValue::none(), nullptr};
    if (d->init) init = emitExpr(d->init.get(), declared);
    Type* varType = declared ? declared : init.type;
    if (!varType) {
        error("E0035", "cannot infer the type of '" + d->name + "'", d->loc,
              "add a type annotation: let " + d->name + ": T = ...");
        return;
    }
    if (d->init) init = Value{convertTo(init, varType, d->loc), varType};
    Symbol* sym = declareVar(d->name, varType, d->isConst, d->loc);
    if (!sym) return;
    if (d->init) {
        Inst st(Op::Store);
        st.a = varAddr(sym);
        st.b = init.ir;
        st.type = varType;
        st.loc = d->loc;
        emit(st);
    } else {
        Value def = defaultValue(varType, d->loc);
        Inst st(Op::Store);
        st.a = varAddr(sym);
        st.b = def.ir;
        st.type = varType;
        st.loc = d->loc;
        emit(st);
    }
}

void Analyzer::analyzeAssign(AssignStmt* a) {
    Value val{IRValue::none(), nullptr};
    if (a->target->kind == Expr::Kind::Ident) {
        auto* ident = static_cast<IdentExpr*>(a->target.get());
        Symbol* sym = curScope_->find(ident->name);
        if (!sym || sym->kind != Symbol::Kind::Var) {
            error("E0012", "undefined variable '" + ident->name + "'", ident->loc);
            return;
        }
        if (sym->isConst) {
            error("E0036", "cannot assign to constant '" + ident->name + "'", a->loc);
            return;
        }
        Value rhs = emitExpr(a->value.get(), sym->type);
        rhs = Value{convertTo(rhs, sym->type, a->loc), sym->type};
        if (a->compound) {
            Inst ld(Op::Load);
            ld.dst = newTemp();
            ld.a = varAddr(sym);
            ld.type = sym->type;
            ld.loc = a->loc;
            emit(ld);
            Value cur{IRValue::tmp(ld.dst, sym->type), sym->type};
            rhs = Value{emitCompound(a->op, cur, rhs, a->loc), sym->type};
        }
        Inst st(Op::Store);
        st.a = varAddr(sym);
        st.b = rhs.ir;
        st.type = sym->type;
        st.loc = a->loc;
        emit(st);
        return;
    }

    if (a->target->kind == Expr::Kind::Field) {
        auto* field = static_cast<FieldExpr*>(a->target.get());
        Value base = emitExpr(field->base.get(), nullptr);
        if (!base.type || !base.type->isRecord()) {
            error("E0037", "field assignment requires a record value", field->loc);
            return;
        }
        const RecordFieldDef* fd = base.type->record->findField(field->field);
        if (!fd) {
            error("E0038", "record '" + base.type->record->name + "' has no field '" +
                               field->field + "'", field->loc);
            return;
        }
        Inst gf(Op::GetField);
        gf.dst = newTemp();
        gf.a = base.ir;
        gf.imm = fd->offset;
        gf.type = fd->type;
        gf.loc = a->loc;
        emit(gf);
        IRValue addr = IRValue::tmp(gf.dst, ctx_.intTy(64, true));

        Value rhs = emitExpr(a->value.get(), fd->type);
        rhs = Value{convertTo(rhs, fd->type, a->loc), fd->type};
        if (a->compound) {
            Inst ld(Op::Load);
            ld.dst = newTemp();
            ld.a = addr;
            ld.type = fd->type;
            ld.loc = a->loc;
            emit(ld);
            Value cur{IRValue::tmp(ld.dst, fd->type), fd->type};
            rhs = Value{emitCompound(a->op, cur, rhs, a->loc), fd->type};
        }
        Inst st(Op::Store);
        st.a = addr;
        st.b = rhs.ir;
        st.type = fd->type;
        st.loc = a->loc;
        emit(st);
        return;
    }

    if (a->target->kind == Expr::Kind::Index) {
        auto* idx = static_cast<IndexExpr*>(a->target.get());
        Value base = emitExpr(idx->base.get(), nullptr);
        if (base.type && base.type->isMap()) {
            Value key = emitExpr(idx->index.get(), base.type->key);
            IRValue ptr = emitMapSlot(base, key, idx->loc);
            Type* vt = base.type->elem;
            Value rhs = emitExpr(a->value.get(), vt);
            rhs = Value{convertTo(rhs, vt, a->loc), vt};
            if (a->compound) {
                IRValue curv = loadFrom(ptr, vt, a->loc);
                Value cur{curv, vt};
                rhs = Value{emitCompound(a->op, cur, rhs, a->loc), vt};
            }
            Inst st(Op::Store);
            st.a = ptr;
            st.b = rhs.ir;
            st.type = vt;
            st.loc = a->loc;
            emit(st);
            return;
        }
        if (!base.type || !base.type->isIndexable()) {
            error("E0039", "index assignment requires a list or array", idx->loc);
            return;
        }
        if (base.type->isStr()) {
            error("E0040", "strings are immutable; use replace() or concatenation", idx->loc);
            return;
        }
        Type* elem = base.type->elem;
        Value iv = emitExpr(idx->index.get(), ctx_.intTy(64, true));
        iv = Value{convertTo(iv, ctx_.intTy(64, true), idx->loc), ctx_.intTy(64, true)};
        IRValue ptr = emitCallRuntime("cxi_list_ptr", ctx_.intTy(64, true),
                                      {base.ir, iv.ir}, idx->loc);
        Value rhs = emitExpr(a->value.get(), elem);
        rhs = Value{convertTo(rhs, elem, a->loc), elem};
        if (a->compound) {
            Inst ld(Op::Load);
            ld.dst = newTemp();
            ld.a = ptr;
            ld.type = elem;
            ld.loc = a->loc;
            emit(ld);
            Value cur{IRValue::tmp(ld.dst, elem), elem};
            rhs = Value{emitCompound(a->op, cur, rhs, a->loc), elem};
        }
        Inst st(Op::Store);
        st.a = ptr;
        st.b = rhs.ir;
        st.type = elem;
        st.loc = a->loc;
        emit(st);
        return;
    }

    error("E0041", "invalid assignment target", a->loc);
}

IRValue Analyzer::emitCompound(Tok op, const Value& cur, const Value& rhs, SourceLoc loc) {
    Type* t = cur.type;
    if (op == Tok::Plus && t->isStr()) {
        return emitCallRuntime("cxi_str_concat", ctx_.strT, {cur.ir, rhs.ir}, loc);
    }
    Type* common = ctx_.commonNumeric(t, rhs.type);
    if (!common) {
        error("E0042", "invalid operands for compound assignment", loc);
        return cur.ir;
    }
    if (common->isInteger() && t->isInteger()) common = t;
    else if (common->isFloat() && t->isFloat()) common = t;
    IRValue l = convertTo(cur, common, loc);
    IRValue r = convertTo(rhs, common, loc);
    BinOp bop = BinOp::Add;
    switch (op) {
        case Tok::Plus: bop = common->isFloat() ? BinOp::FAdd : BinOp::Add; break;
        case Tok::Minus: bop = common->isFloat() ? BinOp::FSub : BinOp::Sub; break;
        case Tok::Star: bop = common->isFloat() ? BinOp::FMul : BinOp::Mul; break;
        case Tok::Slash:
            bop = common->isFloat() ? BinOp::FDiv
                                    : (common->isUnsignedInt() ? BinOp::UDiv : BinOp::SDiv);
            break;
        case Tok::Percent:
            bop = common->isFloat() ? BinOp::FDiv
                                    : (common->isUnsignedInt() ? BinOp::URem : BinOp::SRem);
            break;
        default: break;
    }
    if (op == Tok::Percent && common->isFloat()) {
        return emitCallRuntime("cxi_fmod", ctx_.floatTy(64), {l, r}, loc);
    }
    return emitBin(bop, common, l, r, loc);
}

void Analyzer::analyzeMutation(MutationStmt* m) {
    Symbol* sym = curScope_->find(m->name);
    if (!sym || sym->kind != Symbol::Kind::Var) {
        error("E0012", "undefined variable '" + m->name + "'", m->loc);
        return;
    }
    if (sym->isConst) {
        error("E0036", "cannot modify constant '" + m->name + "'", m->loc);
        return;
    }
    if (!sym->type->isNumeric()) {
        error("E0043", "mutation operations require a numeric variable", m->loc);
        return;
    }
    Inst ld(Op::Load);
    ld.dst = newTemp();
    ld.a = varAddr(sym);
    ld.type = sym->type;
    ld.loc = m->loc;
    emit(ld);
    Value cur{IRValue::tmp(ld.dst, sym->type), sym->type};

    Value rhs{IRValue::cint(1, ctx_.intTy(64, true)), ctx_.intTy(64, true)};
    if (m->operand) rhs = emitExpr(m->operand.get(), sym->type);
    Type* common = ctx_.commonNumeric(sym->type, rhs.type);
    if (!common) {
        error("E0042", "invalid operand for mutation", m->loc);
        return;
    }
    if (common->isInteger() && sym->type->isInteger()) common = sym->type;
    else if (common->isFloat() && sym->type->isFloat()) common = sym->type;
    IRValue l = convertTo(cur, common, m->loc);
    IRValue r = convertTo(rhs, common, m->loc);
    BinOp bop = BinOp::Add;
    switch (m->op) {
        case Tok::Plus: bop = common->isFloat() ? BinOp::FAdd : BinOp::Add; break;
        case Tok::Minus: bop = common->isFloat() ? BinOp::FSub : BinOp::Sub; break;
        case Tok::Star: bop = common->isFloat() ? BinOp::FMul : BinOp::Mul; break;
        case Tok::Slash:
            bop = common->isFloat() ? BinOp::FDiv
                                    : (common->isUnsignedInt() ? BinOp::UDiv : BinOp::SDiv);
            break;
        case Tok::Percent:
            bop = common->isFloat() ? BinOp::FDiv
                                    : (common->isUnsignedInt() ? BinOp::URem : BinOp::SRem);
            break;
        default: break;
    }
    IRValue result;
    if (m->op == Tok::Percent && common->isFloat()) {
        result = emitCallRuntime("cxi_fmod", ctx_.floatTy(64), {l, r}, m->loc);
    } else {
        result = emitBin(bop, common, l, r, m->loc);
    }
    Value rv{result, common};
    IRValue converted = convertTo(rv, sym->type, m->loc);

    Inst st(Op::Store);
    st.a = varAddr(sym);
    st.b = converted;
    st.type = sym->type;
    st.loc = m->loc;
    emit(st);
}

void Analyzer::analyzeIf(IfStmt* s) {
    Value cond = emitExpr(s->cond.get(), ctx_.boolT);
    if (cond.type && !cond.type->isBool()) {
        error("E0044", "if condition must be bool, got " + cond.type->toString(), s->loc);
    }
    Block* thenB = curIR_->newBlock("if_then");
    Block* endB = curIR_->newBlock("if_end");
    Block* elseB = s->elseBranch ? curIR_->newBlock("if_else") : endB;
    emitCondBr(cond.ir, thenB, elseB);

    setBlock(thenB);
    if (s->thenBranch) analyzeStmt(s->thenBranch.get());
    bool thenTerm = curBlock_->terminated;
    if (!thenTerm) emitBr(endB);

    bool elseTerm = false;
    if (s->elseBranch) {
        setBlock(elseB);
        analyzeStmt(s->elseBranch.get());
        elseTerm = curBlock_->terminated;
        if (!elseTerm) emitBr(endB);
    }
    setBlock(endB);
    if (thenTerm && s->elseBranch && elseTerm) {
        // Both branches exit: the merge block is unreachable.
        emitRet(IRValue::none());
    }
}

void Analyzer::analyzeWhile(WhileStmt* s) {
    Block* condB = curIR_->newBlock("while_cond");
    Block* bodyB = curIR_->newBlock("while_body");
    Block* endB = curIR_->newBlock("while_end");
    emitBr(condB);

    setBlock(condB);
    Value cond = emitExpr(s->cond.get(), ctx_.boolT);
    if (cond.type && !cond.type->isBool()) {
        error("E0044", "while condition must be bool, got " + cond.type->toString(), s->loc);
    }
    emitCondBr(cond.ir, bodyB, endB);

    setBlock(bodyB);
    loops_.push_back({endB, condB, unwind_.size()});
    analyzeStmt(s->body.get());
    loops_.pop_back();
    if (!curBlock_->terminated) emitBr(condB);
    setBlock(endB);
}

void Analyzer::analyzeFor(ForStmt* s) {
    Scope* loopScope = newScope(curScope_);
    Scope* saved = curScope_;
    curScope_ = loopScope;

    if (s->init) analyzeStmt(s->init.get());

    Block* condB = curIR_->newBlock("for_cond");
    Block* bodyB = curIR_->newBlock("for_body");
    Block* stepB = curIR_->newBlock("for_step");
    Block* endB = curIR_->newBlock("for_end");
    emitBr(condB);

    setBlock(condB);
    if (s->cond) {
        Value cond = emitExpr(s->cond.get(), ctx_.boolT);
        if (cond.type && !cond.type->isBool()) {
            error("E0044", "for condition must be bool, got " + cond.type->toString(), s->loc);
        }
        emitCondBr(cond.ir, bodyB, endB);
    } else {
        emitBr(bodyB);
    }

    setBlock(bodyB);
    loops_.push_back({endB, stepB, unwind_.size()});
    analyzeStmt(s->body.get());
    loops_.pop_back();
    if (!curBlock_->terminated) emitBr(stepB);

    setBlock(stepB);
    if (s->step) {
        analyzeStmt(s->step.get());
    } else if (!s->loopVar.empty()) {
        Symbol* sym = loopScope->find(s->loopVar);
        if (sym && sym->kind == Symbol::Kind::Var && sym->type->isInteger()) {
            Inst ld(Op::Load);
            ld.dst = newTemp();
            ld.a = varAddr(sym);
            ld.type = sym->type;
            emit(ld);
            IRValue one = IRValue::cint(1, sym->type);
            IRValue inc = emitBin(BinOp::Add, sym->type,
                                  IRValue::tmp(ld.dst, sym->type), one, s->loc);
            IRValue conv = inc;
            Inst st(Op::Store);
            st.a = varAddr(sym);
            st.b = conv;
            st.type = sym->type;
            emit(st);
        }
    }
    if (!curBlock_->terminated) emitBr(condB);
    setBlock(endB);
    curScope_ = saved;
}

void Analyzer::analyzeEach(EachStmt* s) {
    Value coll = emitExpr(s->iterable.get(), nullptr);
    if (coll.type && (coll.type->isMap() || coll.type->isSet())) {
        // Iterate over a snapshot of the keys.
        Type* keyT = coll.type->isMap() ? coll.type->key : coll.type->elem;
        IRValue keys = emitCallRuntime("cxi_map_keys", ctx_.intTy(64, true),
                                       {coll.ir, IRValue::cint(std::max<int64_t>(1, keyT->storageSize()),
                                                               ctx_.intTy(64, true))},
                                       s->loc);
        coll = Value{keys, ctx_.listOf(keyT)};
    }
    if (!coll.type || !coll.type->isIndexable()) {
        error("E0045", "each requires a list, array, map, set or string", s->loc);
        return;
    }
    Type* elemType = coll.type->isStr() ? ctx_.charT : coll.type->elem;
    if (!elemType) {
        error("E0045", "cannot iterate this value", s->loc);
        return;
    }

    Scope* scope = newScope(curScope_);
    Scope* saved = curScope_;
    curScope_ = scope;
    Symbol* item = declareVar(s->var, elemType, false, s->loc);

    int idx = newTemp();
    Inst ia(Op::Alloca);
    ia.dst = idx;
    ia.type = ctx_.intTy(64, true);
    ia.imm = 8;
    ia.loc = s->loc;
    emit(ia);
    Inst zero(Op::Store);
    zero.a = IRValue::tmp(idx, ctx_.intTy(64, true));
    zero.b = IRValue::cint(0, ctx_.intTy(64, true));
    zero.type = ctx_.intTy(64, true);
    zero.loc = s->loc;
    emit(zero);

    Block* condB = curIR_->newBlock("each_cond");
    Block* bodyB = curIR_->newBlock("each_body");
    Block* stepB = curIR_->newBlock("each_step");
    Block* endB = curIR_->newBlock("each_end");
    emitBr(condB);

    setBlock(condB);
    IRValue len;
    if (coll.type->isStr()) {
        len = emitCallRuntime("cxi_str_length", ctx_.intTy(64, true), {coll.ir}, s->loc);
    } else {
        len = emitCallRuntime("cxi_list_len", ctx_.intTy(64, true), {coll.ir}, s->loc);
    }
    Inst ld(Op::Load);
    ld.dst = newTemp();
    ld.a = IRValue::tmp(idx, ctx_.intTy(64, true));
    ld.type = ctx_.intTy(64, true);
    ld.loc = s->loc;
    emit(ld);
    IRValue cmp = emitBin(BinOp::Lt, ctx_.boolT,
                          IRValue::tmp(ld.dst, ctx_.intTy(64, true)), len, s->loc);
    emitCondBr(cmp, bodyB, endB);

    setBlock(bodyB);
    loops_.push_back({endB, stepB, unwind_.size()});
    if (coll.type->isStr()) {
        IRValue ch = emitCallRuntime("cxi_str_char_at", ctx_.charT,
                                     {coll.ir, IRValue::tmp(ld.dst, ctx_.intTy(64, true))},
                                     s->loc);
        if (item) {
            Inst st(Op::Store);
            st.a = IRValue::tmp(item->temp, ctx_.intTy(64, true));
            st.b = ch;
            st.type = ctx_.charT;
            st.loc = s->loc;
            emit(st);
        }
    } else {
        IRValue ptr = emitCallRuntime("cxi_list_ptr", ctx_.intTy(64, true),
                                      {coll.ir, IRValue::tmp(ld.dst, ctx_.intTy(64, true))},
                                      s->loc);
        if (item) {
            Inst el(Op::Load);
            el.dst = newTemp();
            el.a = ptr;
            el.type = elemType;
            el.loc = s->loc;
            emit(el);
            Inst st(Op::Store);
            st.a = IRValue::tmp(item->temp, ctx_.intTy(64, true));
            st.b = IRValue::tmp(el.dst, elemType);
            st.type = elemType;
            st.loc = s->loc;
            emit(st);
        }
    }
    analyzeStmt(s->body.get());
    loops_.pop_back();
    if (!curBlock_->terminated) emitBr(stepB);

    setBlock(stepB);
    Inst ld2(Op::Load);
    ld2.dst = newTemp();
    ld2.a = IRValue::tmp(idx, ctx_.intTy(64, true));
    ld2.type = ctx_.intTy(64, true);
    emit(ld2);
    IRValue inc;
    if (coll.type->isStr()) {
        IRValue clen = emitCallRuntime("cxi_str_char_len", ctx_.intTy(64, true),
                                       {coll.ir, IRValue::tmp(ld2.dst, ctx_.intTy(64, true))},
                                       s->loc);
        inc = emitBin(BinOp::Add, ctx_.intTy(64, true),
                      IRValue::tmp(ld2.dst, ctx_.intTy(64, true)), clen, s->loc);
    } else {
        inc = emitBin(BinOp::Add, ctx_.intTy(64, true),
                      IRValue::tmp(ld2.dst, ctx_.intTy(64, true)),
                      IRValue::cint(1, ctx_.intTy(64, true)), s->loc);
    }
    Inst st(Op::Store);
    st.a = IRValue::tmp(idx, ctx_.intTy(64, true));
    st.b = inc;
    st.type = ctx_.intTy(64, true);
    emit(st);
    if (!curBlock_->terminated) emitBr(condB);
    setBlock(endB);
    curScope_ = saved;
}

void Analyzer::analyzeRepeat(RepeatStmt* s) {
    Value count = emitExpr(s->count.get(), ctx_.intTy(64, true));
    count = Value{convertTo(count, ctx_.intTy(64, true), s->loc), ctx_.intTy(64, true)};

    int idx = newTemp();
    Inst ia(Op::Alloca);
    ia.dst = idx;
    ia.type = ctx_.intTy(64, true);
    ia.imm = 8;
    ia.loc = s->loc;
    emit(ia);
    Inst zero(Op::Store);
    zero.a = IRValue::tmp(idx, ctx_.intTy(64, true));
    zero.b = IRValue::cint(0, ctx_.intTy(64, true));
    zero.type = ctx_.intTy(64, true);
    emit(zero);

    Block* condB = curIR_->newBlock("repeat_cond");
    Block* bodyB = curIR_->newBlock("repeat_body");
    Block* stepB = curIR_->newBlock("repeat_step");
    Block* endB = curIR_->newBlock("repeat_end");
    emitBr(condB);

    setBlock(condB);
    Inst ld(Op::Load);
    ld.dst = newTemp();
    ld.a = IRValue::tmp(idx, ctx_.intTy(64, true));
    ld.type = ctx_.intTy(64, true);
    emit(ld);
    IRValue cmp = emitBin(BinOp::Lt, ctx_.boolT,
                          IRValue::tmp(ld.dst, ctx_.intTy(64, true)), count.ir, s->loc);
    emitCondBr(cmp, bodyB, endB);

    setBlock(bodyB);
    loops_.push_back({endB, stepB, unwind_.size()});
    analyzeStmt(s->body.get());
    loops_.pop_back();
    if (!curBlock_->terminated) emitBr(stepB);

    setBlock(stepB);
    Inst ld2(Op::Load);
    ld2.dst = newTemp();
    ld2.a = IRValue::tmp(idx, ctx_.intTy(64, true));
    ld2.type = ctx_.intTy(64, true);
    emit(ld2);
    IRValue inc = emitBin(BinOp::Add, ctx_.intTy(64, true),
                          IRValue::tmp(ld2.dst, ctx_.intTy(64, true)),
                          IRValue::cint(1, ctx_.intTy(64, true)), s->loc);
    Inst st(Op::Store);
    st.a = IRValue::tmp(idx, ctx_.intTy(64, true));
    st.b = inc;
    st.type = ctx_.intTy(64, true);
    emit(st);
    if (!curBlock_->terminated) emitBr(condB);
    setBlock(endB);
}

void Analyzer::analyzeReturn(ReturnStmt* s) {
    if (emittingDefer_) {
        error("E0082", "return is not allowed inside a defer block", s->loc);
        return;
    }
    IRValue value = IRValue::none();
    if (s->value) {
        if (curFn_->ret->isVoid()) {
            error("E0046", "void function cannot return a value", s->loc);
        }
        Value v = emitExpr(s->value.get(), curFn_->ret);
        v = Value{convertTo(v, curFn_->ret, s->loc), curFn_->ret};
        value = v.ir;
    } else if (!curFn_->ret->isVoid()) {
        error("E0047", "function '" + curFn_->name + "' must return a " +
                           curFn_->ret->toString(), s->loc);
    }
    emitUnwind(0);
    emitRet(value);
}

void Analyzer::analyzeMatch(MatchStmt* s) {
    Value subj = emitExpr(s->subject.get(), nullptr);
    if (!subj.type) return;

    Block* endB = curIR_->newBlock("match_end");
    bool wildcardSeen = false;

    for (auto& arm : s->arms) {
        if (wildcardSeen) {
            warn("W0001", "unreachable match arm after wildcard", arm.body->loc);
            break;
        }
        if (arm.patterns.empty()) {
            wildcardSeen = true;
            Block* bodyB = curIR_->newBlock("match_body");
            emitBr(bodyB);
            setBlock(bodyB);
            analyzeStmt(arm.body.get());
            if (!curBlock_->terminated) emitBr(endB);
            break;
        }

        Block* bodyB = curIR_->newBlock("match_body");
        Block* nextB = curIR_->newBlock("match_next");

        Value cond{IRValue::none(), ctx_.boolT};
        bool first = true;
        for (auto& pat : arm.patterns) {
            ConstValue cv;
            if (!evalConst(pat.get(), cv)) {
                error("E0048", "match patterns must be constant expressions", pat->loc);
                continue;
            }
            Value cmp = emitPatternMatch(subj, cv, pat->loc);
            if (!cmp.type) continue;
            if (first) {
                cond = cmp;
                first = false;
            } else {
                cond = Value{emitBin(BinOp::Or, ctx_.boolT, cond.ir, cmp.ir, pat->loc),
                             ctx_.boolT};
            }
        }
        if (first) {
            emitBr(nextB);
        } else {
            emitCondBr(cond.ir, bodyB, nextB);
        }

        setBlock(bodyB);
        analyzeStmt(arm.body.get());
        if (!curBlock_->terminated) emitBr(endB);
        setBlock(nextB);
    }

    if (!wildcardSeen && !curBlock_->terminated) emitBr(endB);
    setBlock(endB);
    if (wildcardSeen && curBlock_->terminated) {
        // A wildcard arm that exits makes the merge block unreachable.
        emitRet(IRValue::none());
    }
}

Value Analyzer::emitPatternMatch(const Value& subj, const ConstValue& cv, SourceLoc loc) {
    if (cv.k == ConstValue::K::Str) {
        IRValue lit = IRValue::cstr(cv.s, ctx_.strT);
        IRValue r = emitCallRuntime("cxi_str_eq", ctx_.boolT, {subj.ir, lit}, loc);
        return {r, ctx_.boolT};
    }
    if (cv.k == ConstValue::K::Int || cv.k == ConstValue::K::Bool) {
        int64_t v = cv.k == ConstValue::K::Bool ? (cv.b ? 1 : 0) : cv.i;
        Type* t = subj.type;
        IRValue s = subj.ir;
        IRValue c = IRValue::cint(v, ctx_.intTy(64, true));
        if (t->isFloat()) {
            return {emitBin(BinOp::FEq, ctx_.boolT, s, IRValue::cfloat(static_cast<double>(v), ctx_.floatTy(64)), loc), ctx_.boolT};
        }
        if (t->isStr()) return {IRValue::none(), nullptr};
        s = convertTo(Value{s, t}, ctx_.intTy(64, true), loc);
        return {emitBin(BinOp::Eq, ctx_.boolT, s, c, loc), ctx_.boolT};
    }
    if (cv.k == ConstValue::K::Float) {
        if (!subj.type->isFloat()) return {IRValue::none(), nullptr};
        return {emitBin(BinOp::FEq, ctx_.boolT, subj.ir,
                        IRValue::cfloat(cv.f, ctx_.floatTy(64)), loc), ctx_.boolT};
    }
    return {IRValue::none(), nullptr};
}

void Analyzer::analyzeGuard(GuardStmt* s) {
    Value cond = emitExpr(s->cond.get(), ctx_.boolT);
    if (cond.type && !cond.type->isBool()) {
        error("E0044", "guard condition must be bool, got " + cond.type->toString(), s->loc);
    }
    Block* bodyB = curIR_->newBlock("guard_body");
    Block* endB = curIR_->newBlock("guard_end");
    emitCondBr(cond.ir, endB, bodyB);
    setBlock(bodyB);
    analyzeStmt(s->body.get());
    if (!curBlock_->terminated) {
        error("E0049", "guard body must exit the enclosing scope (return, stop or skip)",
              s->loc);
        emitBr(endB);
    }
    setBlock(endB);
}

void Analyzer::analyzeAttempt(AttemptStmt* s) {
    size_t base = unwind_.size();
    int buf = newTemp();
    Inst ia(Op::Alloca);
    ia.dst = buf;
    ia.type = ctx_.intTy(64, true);
    ia.imm = 256;  // jmp_buf storage
    ia.loc = s->loc;
    emit(ia);
    IRValue bufPtr = IRValue::tmp(buf, ctx_.intTy(64, true));

    emitCallRuntime("cxi_try_push", ctx_.voidT, {bufPtr}, s->loc);
    IRValue jumped = emitCallRuntime("setjmp", ctx_.intTy(32, true), {bufPtr}, s->loc);

    Block* bodyB = curIR_->newBlock("attempt_body");
    Block* catchB = curIR_->newBlock("attempt_catch");
    Block* endB = curIR_->newBlock("attempt_end");
    emitCondBr(jumped, catchB, bodyB);

    setBlock(bodyB);
    size_t tryIdx = unwind_.size();
    unwind_.push_back({UnwindAction::K::TryPop, nullptr, nullptr});
    analyzeBlock(static_cast<BlockStmt*>(s->body.get()), curScope_);
    if (unwind_.size() > tryIdx && unwind_[tryIdx].kind == UnwindAction::K::TryPop) {
        unwind_.erase(unwind_.begin() + static_cast<long>(tryIdx));
    }
    if (!curBlock_->terminated) {
        emitTryPop(s->loc);
        emitBr(endB);
    }

    setBlock(catchB);
    unwind_.resize(base);
    Scope* handlerScope = newScope(curScope_);
    Scope* saved = curScope_;
    curScope_ = handlerScope;
    if (!s->catchVar.empty()) {
        IRValue err = emitCallRuntime("cxi_last_error", ctx_.strT, {}, s->loc);
        Symbol* sym = declareVar(s->catchVar, ctx_.strT, true, s->loc);
        if (sym) {
            Inst st(Op::Store);
            st.a = varAddr(sym);
            st.b = err;
            st.type = ctx_.strT;
            st.loc = s->loc;
            emit(st);
        }
    }
    analyzeBlock(static_cast<BlockStmt*>(s->handler.get()), handlerScope);
    curScope_ = saved;
    if (!curBlock_->terminated) emitBr(endB);
    setBlock(endB);
}

void Analyzer::analyzeExprStmt(ExprStmt* s) {
    if (isOutputExpr(s->expr.get())) {
        emitExpr(s->expr.get(), nullptr);
        emitCallRuntime("cxi_print_nl", ctx_.voidT, {}, s->loc);
        return;
    }
    if (s->expr->kind == Expr::Kind::Call) {
        emitExpr(s->expr.get(), nullptr);
        return;
    }
    error("E0050", "expression statement has no effect", s->loc,
          "use 'let', an assignment, a function call or 'show << value'");
}

bool Analyzer::isOutputExpr(Expr* e) {
    if (!e) return false;
    if (e->kind == Expr::Kind::Sink) return true;
    if (e->kind == Expr::Kind::Binary) {
        auto* b = static_cast<BinaryExpr*>(e);
        if (b->op != Tok::Shl) return false;
        if (b->lhs->kind == Expr::Kind::Sink) return true;
        return isOutputExpr(b->lhs.get());
    }
    return false;
}

void Analyzer::emitUnwind(size_t base) {
    bool saved = emittingDefer_;
    emittingDefer_ = true;
    for (size_t i = unwind_.size(); i-- > base;) {
        if (unwind_[i].kind == UnwindAction::K::Defer) {
            Scope* savedScope = curScope_;
            Scope* scope = newScope(unwind_[i].scope);
            curScope_ = scope;
            analyzeStmt(unwind_[i].stmt);
            curScope_ = savedScope;
        } else {
            emitTryPop(SourceLoc{});
        }
    }
    emittingDefer_ = saved;
    unwind_.resize(base);
}

void Analyzer::emitTryPop(SourceLoc loc) {
    emitCallRuntime("cxi_try_pop", ctx_.voidT, {}, loc);
}

// ===========================================================================
// Expressions
// ===========================================================================

Value Analyzer::emitExpr(Expr* e, Type* expected) {
    if (!e) return {IRValue::none(), nullptr};
    switch (e->kind) {
        case Expr::Kind::IntLit: {
            auto* n = static_cast<IntLitExpr*>(e);
            Type* t = ctx_.intTy(64, true);
            if (expected && expected->isInteger()) {
                int64_t lo = 0, hi = 0;
                if (expected->isSigned) {
                    lo = -(int64_t(1) << (expected->bits - 1));
                    hi = (int64_t(1) << (expected->bits - 1)) - 1;
                } else {
                    hi = expected->bits == 64 ? INT64_MAX : (int64_t(1) << expected->bits) - 1;
                }
                if (n->value < lo || n->value > hi) {
                    error("E0051", "integer literal is out of range for " + expected->toString(),
                          n->loc);
                } else {
                    t = expected;
                }
            }
            return {IRValue::cint(n->value, t), t};
        }
        case Expr::Kind::FloatLit: {
            auto* n = static_cast<FloatLitExpr*>(e);
            Type* t = (expected && expected->isFloat()) ? expected : ctx_.floatTy(64);
            return {IRValue::cfloat(n->value, t), t};
        }
        case Expr::Kind::BoolLit: {
            auto* n = static_cast<BoolLitExpr*>(e);
            return {IRValue::cint(n->value ? 1 : 0, ctx_.boolT), ctx_.boolT};
        }
        case Expr::Kind::CharLit: {
            auto* n = static_cast<CharLitExpr*>(e);
            return {IRValue::cint(static_cast<int64_t>(n->value), ctx_.charT), ctx_.charT};
        }
        case Expr::Kind::StrLit: {
            auto* n = static_cast<StrLitExpr*>(e);
            return {IRValue::cstr(n->value, ctx_.strT), ctx_.strT};
        }
        case Expr::Kind::ArrayLit:
            return emitArrayLiteral(static_cast<ArrayLitExpr*>(e), expected);
        case Expr::Kind::RecordLit:
            return emitRecordLiteral(static_cast<RecordLitExpr*>(e));
        case Expr::Kind::Ident: {
            auto* id = static_cast<IdentExpr*>(e);
            Symbol* fs = curScope_->find(id->name);
            if (fs && fs->kind == Symbol::Kind::Func) return emitFuncRef(id, expected);
            return emitIdent(id);
        }
        case Expr::Kind::Field:
            return emitField(static_cast<FieldExpr*>(e));
        case Expr::Kind::Index:
            return emitIndex(static_cast<IndexExpr*>(e));
        case Expr::Kind::Call: {
            Type* savedHint = hintType_;
            hintType_ = expected;
            Value v = emitCall(static_cast<CallExpr*>(e));
            hintType_ = savedHint;
            return v;
        }
        case Expr::Kind::Unary:
            return emitUnary(static_cast<UnaryExpr*>(e));
        case Expr::Kind::Binary:
            return emitBinary(static_cast<BinaryExpr*>(e));
        case Expr::Kind::Cast:
            return emitCastExpr(static_cast<CastExpr*>(e));
        case Expr::Kind::Sink:
            return {IRValue::none(), ctx_.sinkT};
        case Expr::Kind::Paren:
            return emitExpr(static_cast<ParenExpr*>(e)->inner.get(), expected);
    }
    return {IRValue::none(), nullptr};
}

Value Analyzer::emitIdent(IdentExpr* e) {
    Symbol* sym = curScope_->find(e->name);
    if (sym) {
        if (sym->kind == Symbol::Kind::Var) {
            Inst ld(Op::Load);
            ld.dst = newTemp();
            ld.a = varAddr(sym);
            ld.type = sym->type;
            ld.loc = e->loc;
            emit(ld);
            return {IRValue::tmp(ld.dst, sym->type), sym->type};
        }
        if (sym->kind == Symbol::Kind::EnumConst) {
            return {IRValue::cint(sym->intValue, sym->type), sym->type};
        }
        if (sym->kind == Symbol::Kind::Value) {
            if (sym->type->isFloat())
                return {IRValue::cfloat(sym->floatValue, sym->type), sym->type};
            if (sym->type->isStr())
                return {IRValue::cstr(sym->strValue, sym->type), sym->type};
            if (sym->type->isBool())
                return {IRValue::cint(sym->boolValue ? 1 : 0, sym->type), sym->type};
            return {IRValue::cint(sym->intValue, sym->type), sym->type};
        }
        error("E0052", "function '" + e->name + "' cannot be used as a value", e->loc);
        return {IRValue::none(), nullptr};
    }
    auto it = globalConsts_.find(e->name);
    if (it != globalConsts_.end()) {
        const ConstValue& cv = it->second;
        switch (cv.k) {
            case ConstValue::K::Int:
                return {IRValue::cint(cv.i, ctx_.intTy(64, true)), ctx_.intTy(64, true)};
            case ConstValue::K::Float:
                return {IRValue::cfloat(cv.f, ctx_.floatTy(64)), ctx_.floatTy(64)};
            case ConstValue::K::Str:
                return {IRValue::cstr(cv.s, ctx_.strT), ctx_.strT};
            case ConstValue::K::Bool:
                return {IRValue::cint(cv.b ? 1 : 0, ctx_.boolT), ctx_.boolT};
            case ConstValue::K::Null:
                return {IRValue::nullValue(ctx_.nullT), ctx_.nullT};
        }
    }
    error("E0012", "undefined variable '" + e->name + "'", e->loc,
          "declare it before use with 'let " + e->name + " = ...'");
    return {IRValue::none(), nullptr};
}

Value Analyzer::emitField(FieldExpr* e) {
    if (e->base->kind == Expr::Kind::Ident) {
        auto* base = static_cast<IdentExpr*>(e->base.get());
        auto it = enumDefs_.find(base->name);
        if (it != enumDefs_.end()) {
            const EnumDef::Member* m = it->second->find(e->field);
            if (!m) {
                error("E0053", "enum '" + base->name + "' has no member '" + e->field + "'",
                      e->loc);
                return {IRValue::none(), nullptr};
            }
            Type* et = ctx_.enumOf(it->second);
            return {IRValue::cint(m->value, et), et};
        }
    }

    Value base = emitExpr(e->base.get(), nullptr);
    if (!base.type) return {IRValue::none(), nullptr};

    if (base.type->isRecord()) {
        const RecordFieldDef* fd = base.type->record->findField(e->field);
        if (!fd) {
            error("E0038", "record '" + base.type->record->name + "' has no field '" +
                               e->field + "'", e->loc);
            return {IRValue::none(), nullptr};
        }
        Inst gf(Op::GetField);
        gf.dst = newTemp();
        gf.a = base.ir;
        gf.imm = fd->offset;
        gf.type = fd->type;
        gf.loc = e->loc;
        emit(gf);
        Inst ld(Op::Load);
        ld.dst = newTemp();
        ld.a = IRValue::tmp(gf.dst, ctx_.intTy(64, true));
        ld.type = fd->type;
        ld.loc = e->loc;
        emit(ld);
        return {IRValue::tmp(ld.dst, fd->type), fd->type};
    }

    if (e->field == "length" &&
        (base.type->isStr() || base.type->isList() || base.type->isArray())) {
        if (base.type->isStr()) {
            IRValue len = emitCallRuntime("cxi_str_length", ctx_.intTy(64, true),
                                          {base.ir}, e->loc);
            return {len, ctx_.intTy(64, true)};
        }
        IRValue len = emitCallRuntime("cxi_list_len", ctx_.intTy(64, true), {base.ir}, e->loc);
        return {len, ctx_.intTy(64, true)};
    }

    error("E0054", "type " + base.type->toString() + " has no field '" + e->field + "'",
          e->loc);
    return {IRValue::none(), nullptr};
}

Value Analyzer::emitIndex(IndexExpr* e) {
    Value base = emitExpr(e->base.get(), nullptr);
    if (!base.type) return {IRValue::none(), nullptr};
    if (base.type->isMap()) {
        Value key = emitExpr(e->index.get(), base.type->key);
        return emitMapIndexRead(base, key, e->loc);
    }
    Value idx = emitExpr(e->index.get(), ctx_.intTy(64, true));
    idx = Value{convertTo(idx, ctx_.intTy(64, true), e->loc), ctx_.intTy(64, true)};

    if (base.type->isStr()) {
        IRValue ch = emitCallRuntime("cxi_str_char_at", ctx_.charT, {base.ir, idx.ir}, e->loc);
        return {ch, ctx_.charT};
    }
    if (base.type->isList() || base.type->isArray()) {
        Type* elem = base.type->elem;
        IRValue ptr = emitCallRuntime("cxi_list_ptr", ctx_.intTy(64, true),
                                      {base.ir, idx.ir}, e->loc);
        Inst ld(Op::Load);
        ld.dst = newTemp();
        ld.a = ptr;
        ld.type = elem;
        ld.loc = e->loc;
        emit(ld);
        return {IRValue::tmp(ld.dst, elem), elem};
    }
    error("E0055", "type " + base.type->toString() + " cannot be indexed", e->loc);
    return {IRValue::none(), nullptr};
}

Value Analyzer::emitCall(CallExpr* e) {
    // format() is expanded at compile time and needs its literal argument.
    if (e->callee == "format") {
        Symbol* fsym = curScope_->find("format");
        if (fsym && fsym->kind == Symbol::Kind::Func && !fsym->overloads.empty() &&
            fsym->overloads[0]->isBuiltin) {
            return emitFormatAst(e);
        }
    }

    // Calling a variable that holds a function value.
    {
        Symbol* var = curScope_->find(e->callee);
        if (var && var->kind == Symbol::Kind::Var && var->type && var->type->isFunc())
            return emitIndirectCall(e, var);
    }

    // Evaluate arguments first (needed for overload resolution).
    std::vector<Value> args;
    args.reserve(e->args.size());
    Symbol* calleeSym = curScope_->find(e->callee);
    for (size_t ai = 0; ai < e->args.size(); ++ai) {
        Expr* a = e->args[ai].get();
        Type* hint = nullptr;
        // A bare function name passed as an argument: take the expected callback type
        // from the callee's parameter list.
        if (a->kind == Expr::Kind::Ident && calleeSym && calleeSym->kind == Symbol::Kind::Func) {
            for (FnSig* cand : calleeSym->overloads) {
                if (cand->params.size() > ai && cand->params[ai] && cand->params[ai]->isFunc() &&
                    cand->params.size() >= e->args.size()) {
                    hint = cand->params[ai];
                    break;
                }
            }
        }
        args.push_back(emitExpr(a, hint));
    }

    Symbol* sym = curScope_->find(e->callee);
    bool builtin = sym && sym->kind == Symbol::Kind::Func && !sym->overloads.empty() &&
                   sym->overloads[0]->isBuiltin;
    if (builtin) {
        Value out;
        if (tryPolymorphicBuiltin(e->callee, args, out, e->loc)) return out;
    }

    FnSig* sig = resolveCall(e->callee, args, e->loc);
    if (!sig) return {IRValue::none(), nullptr};

    if (sig->isBuiltin) {
        std::vector<IRValue> argv;
        for (size_t i = 0; i < args.size(); ++i) {
            if (i < sig->params.size())
                argv.push_back(convertTo(args[i], sig->params[i], e->loc));
            else
                argv.push_back(args[i].ir);
        }
        return Value{emitCallRuntime(sig->symbol, sig->ret, argv, e->loc), sig->ret};
    }

    std::vector<IRValue> argv;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i < sig->params.size())
            argv.push_back(convertTo(args[i], sig->params[i], e->loc));
        else
            argv.push_back(args[i].ir);
    }
    for (size_t i = args.size(); i < sig->params.size(); ++i) {
        Expr* def = sig->defaults[i];
        if (!def) {
            error("E0025", "missing argument " + std::to_string(i + 1) + " for function '" +
                               sig->name + "'", e->loc);
            break;
        }
        Value dv = emitExpr(def, sig->params[i]);
        argv.push_back(convertTo(dv, sig->params[i], e->loc));
    }
    return Value{emitCallRuntime(sig->mangled, sig->ret, argv, e->loc), sig->ret};
}

Value Analyzer::emitFuncRef(IdentExpr* e, Type* expected) {
    Symbol* sym = curScope_->find(e->name);
    FnSig* chosen = nullptr;
    int count = 0;
    for (FnSig* sig : sym->overloads) {
        if (sig->isBuiltin && sig->bkind != BuiltinKind::Direct) continue;
        if (!sig->retKnown) {
            Type* t = inferReturnType(sig);
            if (t) { sig->ret = t; sig->retKnown = true; }
        }
        if (expected && expected->isFunc()) {
            if (sig->params == expected->params && sig->ret == expected->ret) {
                chosen = sig;
                count = 1;
                break;
            }
            // Lenient match: handler that ignores trailing arguments.
            Type* ft = ctx_.funcOf(sig->ret, sig->params);
            if (!chosen && ctx_.conversionScore(ft, expected) >= 0) chosen = sig;
            ++count;
        } else {
            chosen = sig;
            ++count;
        }
    }
    if (!chosen) {
        error("E0052", "function '" + e->name + "' cannot be used as a value here", e->loc,
              "this built-in is generic and cannot be used as a value; wrap it in your own fn");
        return {IRValue::none(), nullptr};
    }
    if (!(expected && expected->isFunc()) && count > 1) {
        error("E0052", "function '" + e->name + "' is overloaded; its reference is ambiguous", e->loc,
              "give it an explicit type: let f: fn(i64) -> i64 = " + e->name + ";");
        return {IRValue::none(), nullptr};
    }
    Type* ft = ctx_.funcOf(chosen->ret, chosen->params);
    Inst fa(Op::FuncAddr);
    fa.dst = newTemp();
    fa.symbol = chosen->mangled;
    fa.type = ft;
    fa.loc = e->loc;
    emit(fa);
    return {IRValue::tmp(fa.dst, ft), ft};
}

Value Analyzer::emitIndirectCall(CallExpr* e, Symbol* var) {
    Type* ft = var->type;
    if (e->args.size() != ft->params.size()) {
        error("E0025", "function value '" + e->callee + "' expects " +
                           std::to_string(ft->params.size()) + " argument(s), got " +
                           std::to_string(e->args.size()), e->loc);
        return {IRValue::none(), nullptr};
    }
    std::vector<IRValue> argv;
    for (size_t i = 0; i < e->args.size(); ++i) {
        Value a = emitExpr(e->args[i].get(), ft->params[i]);
        argv.push_back(convertTo(a, ft->params[i], e->loc));
    }
    Inst ld(Op::Load);
    ld.dst = newTemp();
    ld.a = varAddr(var);
    ld.type = ft;
    ld.loc = e->loc;
    emit(ld);
    Inst c(Op::Call);
    c.a = IRValue::tmp(ld.dst, ft);
    c.type = ft->ret;
    c.args = std::move(argv);
    c.loc = e->loc;
    if (!ft->ret->isVoid()) c.dst = newTemp();
    emit(c);
    if (ft->ret->isVoid()) return {IRValue::none(), ctx_.voidT};
    return {IRValue::tmp(c.dst, ft->ret), ft->ret};
}

Value Analyzer::emitUnary(UnaryExpr* e) {
    Value v = emitExpr(e->operand.get(), nullptr);
    if (!v.type) return {IRValue::none(), nullptr};
    switch (e->op) {
        case Tok::Minus: {
            if (!v.type->isNumeric()) {
                error("E0056", "unary '-' requires a numeric operand", e->loc);
                return {IRValue::none(), nullptr};
            }
            Type* t = v.type->isFloat() ? v.type : ctx_.intTy(64, true);
            IRValue x = convertTo(v, t, e->loc);
            Inst i(Op::Un);
            i.uop = t->isFloat() ? UnOp::FNeg : UnOp::Neg;
            i.a = x;
            i.dst = newTemp();
            i.type = t;
            i.loc = e->loc;
            emit(i);
            return {IRValue::tmp(i.dst, t), t};
        }
        case Tok::Not: {
            if (!v.type->isBool()) {
                error("E0057", "unary '!' requires a bool operand", e->loc);
                return {IRValue::none(), nullptr};
            }
            Inst i(Op::Un);
            i.uop = UnOp::Not;
            i.a = v.ir;
            i.dst = newTemp();
            i.type = ctx_.boolT;
            i.loc = e->loc;
            emit(i);
            return {IRValue::tmp(i.dst, ctx_.boolT), ctx_.boolT};
        }
        case Tok::Tilde: {
            if (!v.type->isInteger()) {
                error("E0058", "unary '~' requires an integer operand", e->loc);
                return {IRValue::none(), nullptr};
            }
            Type* t = ctx_.intTy(64, true);
            IRValue x = convertTo(v, t, e->loc);
            IRValue all = IRValue::cint(-1, t);
            return {emitBin(BinOp::Xor, t, x, all, e->loc), t};
        }
        case Tok::Plus:
            return v;
        default:
            error("E0059", "unsupported unary operator", e->loc);
            return {IRValue::none(), nullptr};
    }
}

Value Analyzer::emitBinary(BinaryExpr* e) {
    Value lhs = emitExpr(e->lhs.get(), nullptr);
    if (!lhs.type) return {IRValue::none(), nullptr};

    if (e->op == Tok::Shl && lhs.type->isSink()) {
        Value rhs = emitExpr(e->rhs.get(), nullptr);
        if (rhs.type) emitPrint(rhs, e->loc);
        return {IRValue::none(), ctx_.sinkT};
    }

    if (e->op == Tok::AndAnd || e->op == Tok::OrOr) {
        if (!lhs.type->isBool()) {
            error("E0060", "logical operators require bool operands", e->loc);
            return {IRValue::none(), nullptr};
        }
        int result = newTemp();
        Inst ia(Op::Alloca);
        ia.dst = result;
        ia.type = ctx_.boolT;
        ia.imm = 8;
        ia.loc = e->loc;
        emit(ia);
        Inst init(Op::Store);
        init.a = IRValue::tmp(result, ctx_.intTy(64, true));
        init.b = lhs.ir;
        init.type = ctx_.boolT;
        emit(init);

        Block* rhsB = curIR_->newBlock("logic_rhs");
        Block* endB = curIR_->newBlock("logic_end");
        if (e->op == Tok::AndAnd) emitCondBr(lhs.ir, rhsB, endB);
        else emitCondBr(lhs.ir, endB, rhsB);

        setBlock(rhsB);
        Value rhs = emitExpr(e->rhs.get(), ctx_.boolT);
        if (rhs.type && !rhs.type->isBool()) {
            error("E0060", "logical operators require bool operands", e->loc);
        }
        Inst st(Op::Store);
        st.a = IRValue::tmp(result, ctx_.intTy(64, true));
        st.b = rhs.ir;
        st.type = ctx_.boolT;
        emit(st);
        emitBr(endB);

        setBlock(endB);
        Inst ld(Op::Load);
        ld.dst = newTemp();
        ld.a = IRValue::tmp(result, ctx_.intTy(64, true));
        ld.type = ctx_.boolT;
        emit(ld);
        return {IRValue::tmp(ld.dst, ctx_.boolT), ctx_.boolT};
    }

    Value rhs = emitExpr(e->rhs.get(), nullptr);
    if (!rhs.type) return {IRValue::none(), nullptr};

    switch (e->op) {
        case Tok::Plus:
            if (lhs.type->isStr() && rhs.type->isStr()) {
                return {emitCallRuntime("cxi_str_concat", ctx_.strT, {lhs.ir, rhs.ir}, e->loc),
                        ctx_.strT};
            }
            break;
        case Tok::Minus:
        case Tok::Star:
        case Tok::Slash:
        case Tok::Percent:
            break;
        case Tok::EqEq:
        case Tok::NotEq:
            if (lhs.type->isStr() && rhs.type->isStr()) {
                IRValue eq = emitCallRuntime("cxi_str_eq", ctx_.boolT, {lhs.ir, rhs.ir}, e->loc);
                if (e->op == Tok::NotEq) {
                    Inst i(Op::Un);
                    i.uop = UnOp::Not;
                    i.a = eq;
                    i.dst = newTemp();
                    i.type = ctx_.boolT;
                    emit(i);
                    return {IRValue::tmp(i.dst, ctx_.boolT), ctx_.boolT};
                }
                return {eq, ctx_.boolT};
            }
            break;
        case Tok::Lt:
        case Tok::Le:
        case Tok::Gt:
        case Tok::Ge:
            if (lhs.type->isStr() && rhs.type->isStr()) {
                IRValue cmp = emitCallRuntime("cxi_str_cmp", ctx_.intTy(32, true),
                                              {lhs.ir, rhs.ir}, e->loc);
                BinOp bop = BinOp::Lt;
                switch (e->op) {
                    case Tok::Lt: bop = BinOp::Lt; break;
                    case Tok::Le: bop = BinOp::Le; break;
                    case Tok::Gt: bop = BinOp::Gt; break;
                    default: bop = BinOp::Ge; break;
                }
                IRValue zero = IRValue::cint(0, ctx_.intTy(64, true));
                IRValue c64 = convertTo(Value{cmp, ctx_.intTy(32, true)}, ctx_.intTy(64, true), e->loc);
                return {emitBin(bop, ctx_.boolT, c64, zero, e->loc), ctx_.boolT};
            }
            break;
        case Tok::Amp:
        case Tok::Pipe:
        case Tok::Caret:
        case Tok::Shl:
        case Tok::Shr:
            if (!lhs.type->isInteger() || !rhs.type->isInteger()) {
                error("E0061", "bitwise operators require integer operands", e->loc);
                return {IRValue::none(), nullptr};
            }
            break;
        default:
            break;
    }

    // Numeric operations
    bool isComparison = e->op == Tok::EqEq || e->op == Tok::NotEq || e->op == Tok::Lt ||
                        e->op == Tok::Le || e->op == Tok::Gt || e->op == Tok::Ge;
    Type* common = ctx_.commonNumeric(lhs.type, rhs.type);
    if (!common) {
        if (isComparison && lhs.type == rhs.type) {
            if (lhs.type->isBool() || lhs.type->isEnum()) {
                IRValue l = convertTo(lhs, ctx_.intTy(64, true), e->loc);
                IRValue r = convertTo(rhs, ctx_.intTy(64, true), e->loc);
                return {emitBin(e->op == Tok::EqEq ? BinOp::Eq : BinOp::Ne, ctx_.boolT, l, r, e->loc),
                        ctx_.boolT};
            }
        }
        error("E0042", "invalid operands: " + lhs.type->toString() + " " +
                           tokenSpelling(e->op) + " " + rhs.type->toString(), e->loc);
        return {IRValue::none(), nullptr};
    }

    IRValue l = convertTo(lhs, common, e->loc);
    IRValue r = convertTo(rhs, common, e->loc);

    if (isComparison) {
        BinOp bop;
        if (common->isFloat()) {
            switch (e->op) {
                case Tok::EqEq: bop = BinOp::FEq; break;
                case Tok::NotEq: bop = BinOp::FNe; break;
                case Tok::Lt: bop = BinOp::FLt; break;
                case Tok::Le: bop = BinOp::FLe; break;
                case Tok::Gt: bop = BinOp::FGt; break;
                default: bop = BinOp::FGe; break;
            }
        } else {
            switch (e->op) {
                case Tok::EqEq: bop = BinOp::Eq; break;
                case Tok::NotEq: bop = BinOp::Ne; break;
                case Tok::Lt: bop = BinOp::Lt; break;
                case Tok::Le: bop = BinOp::Le; break;
                case Tok::Gt: bop = BinOp::Gt; break;
                default: bop = BinOp::Ge; break;
            }
        }
        return {emitBin(bop, ctx_.boolT, l, r, e->loc), ctx_.boolT};
    }

    if (e->op == Tok::Amp || e->op == Tok::Pipe || e->op == Tok::Caret ||
        e->op == Tok::Shl || e->op == Tok::Shr) {
        BinOp bop = e->op == Tok::Amp   ? BinOp::And
                    : e->op == Tok::Pipe ? BinOp::Or
                    : e->op == Tok::Caret ? BinOp::Xor
                    : e->op == Tok::Shl  ? BinOp::Shl
                                         : BinOp::Shr;
        return {emitBin(bop, common, l, r, e->loc), common};
    }

    BinOp bop = BinOp::Add;
    switch (e->op) {
        case Tok::Plus: bop = common->isFloat() ? BinOp::FAdd : BinOp::Add; break;
        case Tok::Minus: bop = common->isFloat() ? BinOp::FSub : BinOp::Sub; break;
        case Tok::Star: bop = common->isFloat() ? BinOp::FMul : BinOp::Mul; break;
        case Tok::Slash: bop = common->isFloat() ? BinOp::FDiv : BinOp::SDiv; break;
        case Tok::Percent: bop = common->isFloat() ? BinOp::FDiv : BinOp::SRem; break;
        default: break;
    }
    if (e->op == Tok::Percent && common->isFloat()) {
        return {emitCallRuntime("cxi_fmod", ctx_.floatTy(64), {l, r}, e->loc),
                ctx_.floatTy(64)};
    }
    return {emitBin(bop, common, l, r, e->loc), common};
}

Value Analyzer::emitCastExpr(CastExpr* e) {
    Type* target = resolveType(e->target.get());
    if (!target) return {IRValue::none(), nullptr};
    Value v = emitExpr(e->operand.get(), target);
    v = Value{convertTo(v, target, e->loc, true), target};
    return v;
}

Value Analyzer::emitRecordLiteral(RecordLitExpr* e) {
    auto it = recordDefs_.find(e->typeName);
    if (it == recordDefs_.end()) {
        error("E0013", "unknown record type '" + e->typeName + "'", e->loc);
        return {IRValue::none(), nullptr};
    }
    RecordDef* def = it->second;
    Type* recType = ctx_.recordOf(def);

    std::vector<bool> seen(def->fields.size(), false);
    for (auto& [name, valueExpr] : e->fields) {
        bool found = false;
        for (size_t i = 0; i < def->fields.size(); ++i) {
            if (def->fields[i].name == name) {
                seen[i] = true;
                found = true;
                break;
            }
        }
        if (!found) {
            error("E0038", "record '" + def->name + "' has no field '" + name + "'", e->loc);
        }
    }
    for (size_t i = 0; i < def->fields.size(); ++i) {
        if (!seen[i]) {
            error("E0062", "missing field '" + def->fields[i].name + "' in record '" +
                               def->name + "'", e->loc);
        }
    }

    IRValue ptr = emitCallRuntime("cxi_alloc", ctx_.intTy(64, true),
                                  {IRValue::cint(std::max<int64_t>(8, def->size),
                                                 ctx_.intTy(64, true))},
                                  e->loc);
    for (auto& [name, valueExpr] : e->fields) {
        const RecordFieldDef* fd = def->findField(name);
        if (!fd) continue;
        Value v = emitExpr(valueExpr.get(), fd->type);
        v = Value{convertTo(v, fd->type, e->loc), fd->type};
        Inst gf(Op::GetField);
        gf.dst = newTemp();
        gf.a = ptr;
        gf.imm = fd->offset;
        gf.type = fd->type;
        gf.loc = e->loc;
        emit(gf);
        Inst st(Op::Store);
        st.a = IRValue::tmp(gf.dst, ctx_.intTy(64, true));
        st.b = v.ir;
        st.type = fd->type;
        st.loc = e->loc;
        emit(st);
    }
    return {ptr, recType};
}

Value Analyzer::emitArrayLiteral(ArrayLitExpr* e, Type* expected) {
    Type* elem = nullptr;
    bool isArray = false;
    int64_t fixedLen = -1;

    if (expected) {
        if (expected->isList()) elem = expected->elem;
        else if (expected->isArray()) {
            isArray = true;
            elem = expected->elem;
            fixedLen = expected->length;
            if (static_cast<int64_t>(e->items.size()) != fixedLen) {
                error("E0063", "array literal has " + std::to_string(e->items.size()) +
                                   " elements but " + expected->toString() + " expects " +
                                   std::to_string(fixedLen),
                      e->loc);
            }
        }
    }

    std::vector<Value> vals;
    vals.reserve(e->items.size());
    if (elem) {
        for (auto& item : e->items) vals.push_back(emitExpr(item.get(), elem));
    } else {
        for (auto& item : e->items) vals.push_back(emitExpr(item.get(), nullptr));
        for (auto& v : vals) {
            if (!v.type) return {IRValue::none(), nullptr};
            if (!elem) {
                elem = v.type;
            } else {
                Type* c = ctx_.commonNumeric(elem, v.type);
                if (c) elem = c;
                else if (elem != v.type) {
                    error("E0064", "array literal elements must have the same type", e->loc);
                    return {IRValue::none(), nullptr};
                }
            }
        }
    }

    if (!elem) {
        error("E0035", "cannot infer the element type of an empty list literal", e->loc,
              "annotate it: let xs: list<i32> = [];");
        return {IRValue::none(), nullptr};
    }

    Type* resultType = isArray ? ctx_.arrayOf(elem, fixedLen) : ctx_.listOf(elem);
    IRValue list = emitCallRuntime("cxi_list_new", ctx_.intTy(64, true),
                                   {IRValue::cint(std::max<int64_t>(1, elem->storageSize()),
                                                  ctx_.intTy(64, true))},
                                   e->loc);
    for (auto& v : vals) {
        Value cv = Value{convertTo(v, elem, e->loc), elem};
        int slot = newTemp();
        Inst ia(Op::Alloca);
        ia.dst = slot;
        ia.type = elem;
        ia.imm = 8;
        ia.loc = e->loc;
        emit(ia);
        Inst st(Op::Store);
        st.a = IRValue::tmp(slot, ctx_.intTy(64, true));
        st.b = cv.ir;
        st.type = elem;
        st.loc = e->loc;
        emit(st);
        emitCallRuntime("cxi_list_push", ctx_.voidT,
                        {list, IRValue::tmp(slot, ctx_.intTy(64, true))}, e->loc);
    }
    return {list, resultType};
}

// ===========================================================================
// Printing / conversion
// ===========================================================================

void Analyzer::emitPrint(const Value& v, SourceLoc loc) {
    Type* t = v.type;
    if (!t) return;
    if (t->isStr()) {
        emitCallRuntime("cxi_print_str", ctx_.voidT, {v.ir}, loc);
    } else if (t->isBool()) {
        emitCallRuntime("cxi_print_bool", ctx_.voidT, {v.ir}, loc);
    } else if (t->isChar()) {
        emitCallRuntime("cxi_print_char", ctx_.voidT, {v.ir}, loc);
    } else if (t->isFloat()) {
        emitCallRuntime("cxi_print_f64", ctx_.voidT, {v.ir}, loc);
    } else if (t->isInteger() || t->isEnum()) {
        IRValue x = convertTo(v, ctx_.intTy(64, true), loc);
        emitCallRuntime("cxi_print_i64", ctx_.voidT, {x}, loc);
    } else if (t->isList() || t->isArray() || t->isMap() || t->isSet() || t->isRecord()) {
        Value s = emitStrOfComposite(v, loc);
        if (s.type) emitCallRuntime("cxi_print_str", ctx_.voidT, {s.ir}, loc);
    } else {
        error("E0065", "cannot print a value of type " + t->toString(), loc);
    }
}

IRValue Analyzer::emitStrOf(const Value& v, SourceLoc loc) {
    Type* t = v.type;
    if (!t) return IRValue::none();
    if (t->isStr()) return v.ir;
    if (t->isBool()) return emitCallRuntime("cxi_str_from_bool", ctx_.strT, {v.ir}, loc);
    if (t->isChar()) return emitCallRuntime("cxi_str_from_char", ctx_.strT, {v.ir}, loc);
    if (t->isFloat()) return emitCallRuntime("cxi_str_from_f64", ctx_.strT, {v.ir}, loc);
    if (t->isInteger() || t->isEnum()) {
        IRValue x = convertTo(v, ctx_.intTy(64, true), loc);
        return emitCallRuntime("cxi_str_from_i64", ctx_.strT, {x}, loc);
    }
    if (t->isList() || t->isArray() || t->isMap() || t->isSet() || t->isRecord()) {
        Value r = emitStrOfComposite(v, loc);
        return r.type ? r.ir : IRValue::none();
    }
    error("E0066", "cannot convert " + t->toString() + " to str", loc);
    return IRValue::none();
}

// ===========================================================================
// Polymorphic builtins
// ===========================================================================

bool Analyzer::tryPolymorphicBuiltin(const std::string& name, const std::vector<Value>& args,
                                     Value& out, SourceLoc loc) {
    if (name == "print" || name == "println") {
        if (args.empty() && name == "print") {
            error("E0067", "print() expects at least one argument", loc);
            return true;
        }
        for (size_t i = 0; i < args.size(); ++i) {
            if (i > 0) emitCallRuntime("cxi_print_space", ctx_.voidT, {}, loc);
            emitPrint(args[i], loc);
        }
        if (name == "println") emitCallRuntime("cxi_print_nl", ctx_.voidT, {}, loc);
        out = {IRValue::none(), ctx_.voidT};
        return true;
    }
    if (name == "str" || name == "to_str" || name == "to_string") {
        if (args.size() != 1) {
            error("E0067", name + "() expects exactly one argument", loc);
            return true;
        }
        out = {emitStrOf(args[0], loc), ctx_.strT};
        return true;
    }
    if (name == "typeof") {
        if (args.size() != 1 || !args[0].type) {
            error("E0067", "typeof() expects exactly one argument", loc);
            return true;
        }
        out = {IRValue::cstr(args[0].type->toString(), ctx_.strT), ctx_.strT};
        return true;
    }
    if (name == "length") {
        if (args.size() != 1) {
            error("E0067", "length() expects exactly one argument", loc);
            return true;
        }
        out = emitLength(args, loc);
        return true;
    }
    auto listAt = [&](size_t i) {
        return args.size() > i && args[i].type && args[i].type->isList();
    };
    if (name == "push" && listAt(0)) {
        out = emitListPush(args, loc);
        return true;
    }
    if (name == "pop" && listAt(0)) {
        out = emitListPop(args, loc);
        return true;
    }
    if (name == "insert" && listAt(0)) {
        out = emitListInsert(args, loc);
        return true;
    }
    if (name == "remove" && listAt(0)) {
        out = emitListRemove(args, loc);
        return true;
    }
    if (name == "clear") {
        if (args.empty()) {
            emitCallRuntime("cxi_clear", ctx_.voidT, {}, loc);
            out = {IRValue::none(), ctx_.voidT};
            return true;
        }
        if (listAt(0)) {
            out = emitListClear(args, loc);
            return true;
        }
        return tryPolyCollections(name, args, out, loc);
    }
    if (name == "reverse" && listAt(0)) {
        out = emitListReverse(args, loc);
        return true;
    }
    if (name == "sort" && listAt(0)) {
        out = emitListSort(args, loc);
        return true;
    }
    if (name == "shuffle" && listAt(0)) {
        out = emitShuffle(args, loc);
        return true;
    }
    if (name == "choice" && listAt(0)) {
        out = emitChoice(args, loc);
        return true;
    }
    return tryPolyCollections(name, args, out, loc);
}

Value Analyzer::emitLength(const std::vector<Value>& args, SourceLoc loc) {
    const Value& v = args[0];
    if (!v.type) return {IRValue::none(), nullptr};
    if (v.type->isStr()) {
        return {emitCallRuntime("cxi_str_length", ctx_.intTy(64, true), {v.ir}, loc),
                ctx_.intTy(64, true)};
    }
    if (v.type->isList() || v.type->isArray()) {
        return {emitCallRuntime("cxi_list_len", ctx_.intTy(64, true), {v.ir}, loc),
                ctx_.intTy(64, true)};
    }
    if (v.type->isMap() || v.type->isSet()) {
        return {emitCallRuntime("cxi_map_len", ctx_.intTy(64, true), {v.ir}, loc),
                ctx_.intTy(64, true)};
    }
    error("E0068", "length() expects a str, list, array, map or set, got " + v.type->toString(), loc);
    return {IRValue::none(), nullptr};
}

Value Analyzer::emitListPush(const std::vector<Value>& args, SourceLoc loc) {
    if (args.size() != 2 || !args[0].type || !args[0].type->isList()) {
        error("E0069", "push() expects a list and a value", loc);
        return {IRValue::none(), nullptr};
    }
    Type* elem = args[0].type->elem;
    Value v = args[1];
    v = Value{convertTo(v, elem, loc), elem};
    int slot = newTemp();
    Inst ia(Op::Alloca);
    ia.dst = slot;
    ia.type = elem;
    ia.imm = 8;
    ia.loc = loc;
    emit(ia);
    Inst st(Op::Store);
    st.a = IRValue::tmp(slot, ctx_.intTy(64, true));
    st.b = v.ir;
    st.type = elem;
    st.loc = loc;
    emit(st);
    emitCallRuntime("cxi_list_push", ctx_.voidT,
                    {args[0].ir, IRValue::tmp(slot, ctx_.intTy(64, true))}, loc);
    return {IRValue::none(), ctx_.voidT};
}

Value Analyzer::emitListPop(const std::vector<Value>& args, SourceLoc loc) {
    if (args.size() != 1 || !args[0].type || !args[0].type->isList()) {
        error("E0070", "pop() expects a list", loc);
        return {IRValue::none(), nullptr};
    }
    Type* elem = args[0].type->elem;
    int out = newTemp();
    Inst ia(Op::Alloca);
    ia.dst = out;
    ia.type = elem;
    ia.imm = 8;
    ia.loc = loc;
    emit(ia);
    emitCallRuntime("cxi_list_pop", ctx_.voidT,
                    {args[0].ir, IRValue::tmp(out, ctx_.intTy(64, true))}, loc);
    Inst ld(Op::Load);
    ld.dst = newTemp();
    ld.a = IRValue::tmp(out, ctx_.intTy(64, true));
    ld.type = elem;
    ld.loc = loc;
    emit(ld);
    return {IRValue::tmp(ld.dst, elem), elem};
}

Value Analyzer::emitListInsert(const std::vector<Value>& args, SourceLoc loc) {
    if (args.size() != 3 || !args[0].type || !args[0].type->isList()) {
        error("E0071", "insert() expects (list, index, value)", loc);
        return {IRValue::none(), nullptr};
    }
    Type* elem = args[0].type->elem;
    Value idx = args[1];
    idx = Value{convertTo(idx, ctx_.intTy(64, true), loc), ctx_.intTy(64, true)};
    Value v = args[2];
    v = Value{convertTo(v, elem, loc), elem};
    int slot = newTemp();
    Inst ia(Op::Alloca);
    ia.dst = slot;
    ia.type = elem;
    ia.imm = 8;
    ia.loc = loc;
    emit(ia);
    Inst st(Op::Store);
    st.a = IRValue::tmp(slot, ctx_.intTy(64, true));
    st.b = v.ir;
    st.type = elem;
    emit(st);
    emitCallRuntime("cxi_list_insert", ctx_.voidT,
                    {args[0].ir, idx.ir, IRValue::tmp(slot, ctx_.intTy(64, true))}, loc);
    return {IRValue::none(), ctx_.voidT};
}

Value Analyzer::emitListRemove(const std::vector<Value>& args, SourceLoc loc) {
    if (args.size() != 2 || !args[0].type || !args[0].type->isList()) {
        error("E0072", "remove() expects (list, index)", loc);
        return {IRValue::none(), nullptr};
    }
    Type* elem = args[0].type->elem;
    Value idx = args[1];
    idx = Value{convertTo(idx, ctx_.intTy(64, true), loc), ctx_.intTy(64, true)};
    int out = newTemp();
    Inst ia(Op::Alloca);
    ia.dst = out;
    ia.type = elem;
    ia.imm = 8;
    ia.loc = loc;
    emit(ia);
    emitCallRuntime("cxi_list_remove", ctx_.voidT,
                    {args[0].ir, idx.ir, IRValue::tmp(out, ctx_.intTy(64, true))}, loc);
    Inst ld(Op::Load);
    ld.dst = newTemp();
    ld.a = IRValue::tmp(out, ctx_.intTy(64, true));
    ld.type = elem;
    ld.loc = loc;
    emit(ld);
    return {IRValue::tmp(ld.dst, elem), elem};
}

Value Analyzer::emitListClear(const std::vector<Value>& args, SourceLoc loc) {
    if (args.size() != 1 || !args[0].type || !args[0].type->isList()) {
        error("E0073", "clear() expects a list", loc);
        return {IRValue::none(), nullptr};
    }
    emitCallRuntime("cxi_list_clear", ctx_.voidT, {args[0].ir}, loc);
    return {IRValue::none(), ctx_.voidT};
}

Value Analyzer::emitListReverse(const std::vector<Value>& args, SourceLoc loc) {
    if (args.size() != 1 || !args[0].type || !args[0].type->isList()) {
        error("E0074", "reverse() expects a list", loc);
        return {IRValue::none(), nullptr};
    }
    Type* elem = args[0].type->elem;
    emitCallRuntime("cxi_list_reverse", ctx_.voidT,
                    {args[0].ir,
                     IRValue::cint(std::max<int64_t>(1, elem->storageSize()),
                                   ctx_.intTy(64, true))},
                    loc);
    return {IRValue::none(), ctx_.voidT};
}

Value Analyzer::emitListSort(const std::vector<Value>& args, SourceLoc loc) {
    if (args.size() != 1 || !args[0].type || !args[0].type->isList()) {
        error("E0075", "sort() expects a list", loc);
        return {IRValue::none(), nullptr};
    }
    Type* elem = args[0].type->elem;
    int kind = -1;
    if (elem->isInteger()) kind = 0;
    else if (elem->isFloat()) kind = 1;
    else if (elem->isStr()) kind = 2;
    if (kind < 0) {
        error("E0076", "sort() supports list<int>, list<float> and list<str>", loc);
        return {IRValue::none(), nullptr};
    }
    emitCallRuntime("cxi_list_sort", ctx_.voidT,
                    {args[0].ir,
                     IRValue::cint(std::max<int64_t>(1, elem->storageSize()),
                                   ctx_.intTy(64, true)),
                     IRValue::cint(kind, ctx_.intTy(64, true))},
                    loc);
    return {IRValue::none(), ctx_.voidT};
}

Value Analyzer::emitShuffle(const std::vector<Value>& args, SourceLoc loc) {
    if (args.size() != 1 || !args[0].type || !args[0].type->isList()) {
        error("E0077", "shuffle() expects a list", loc);
        return {IRValue::none(), nullptr};
    }
    Type* elem = args[0].type->elem;
    emitCallRuntime("cxi_shuffle", ctx_.voidT,
                    {args[0].ir,
                     IRValue::cint(std::max<int64_t>(1, elem->storageSize()),
                                   ctx_.intTy(64, true))},
                    loc);
    return {IRValue::none(), ctx_.voidT};
}

Value Analyzer::emitChoice(const std::vector<Value>& args, SourceLoc loc) {
    if (args.size() != 1 || !args[0].type || !args[0].type->isList()) {
        error("E0078", "choice() expects a list", loc);
        return {IRValue::none(), nullptr};
    }
    Type* elem = args[0].type->elem;
    int out = newTemp();
    Inst ia(Op::Alloca);
    ia.dst = out;
    ia.type = elem;
    ia.imm = 8;
    ia.loc = loc;
    emit(ia);
    emitCallRuntime("cxi_list_choice", ctx_.voidT,
                    {args[0].ir, IRValue::tmp(out, ctx_.intTy(64, true)),
                     IRValue::cint(std::max<int64_t>(1, elem->storageSize()),
                                   ctx_.intTy(64, true))},
                    loc);
    Inst ld(Op::Load);
    ld.dst = newTemp();
    ld.a = IRValue::tmp(out, ctx_.intTy(64, true));
    ld.type = elem;
    ld.loc = loc;
    emit(ld);
    return {IRValue::tmp(ld.dst, elem), elem};
}

// ===========================================================================
// format()
// ===========================================================================

Value Analyzer::emitFormatAst(CallExpr* e) {
    if (e->args.empty() || e->args[0]->kind != Expr::Kind::StrLit) {
        error("E0079", "format() requires a string literal as its first argument", e->loc);
        return {IRValue::none(), nullptr};
    }
    std::string fmt = static_cast<StrLitExpr*>(e->args[0].get())->value;

    // Split the template into literal segments and placeholders.
    struct Segment {
        bool isArg;
        std::string text;
    };
    std::vector<Segment> segments;
    std::string cur;
    for (size_t i = 0; i < fmt.size(); ++i) {
        char c = fmt[i];
        if (c == '{') {
            if (i + 1 < fmt.size() && fmt[i + 1] == '{') {
                cur += '{';
                ++i;
                continue;
            }
            if (i + 1 < fmt.size() && fmt[i + 1] == '}') {
                if (!cur.empty()) { segments.push_back({false, cur}); cur.clear(); }
                segments.push_back({true, ""});
                ++i;
                continue;
            }
            cur += c;
        } else if (c == '}') {
            if (i + 1 < fmt.size() && fmt[i + 1] == '}') {
                cur += '}';
                ++i;
                continue;
            }
            cur += c;
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) segments.push_back({false, cur});

    size_t placeholders = 0;
    for (auto& s : segments)
        if (s.isArg) ++placeholders;
    if (placeholders != e->args.size() - 1) {
        error("E0080", "format() has " + std::to_string(placeholders) +
                           " placeholder(s) but " +
                           std::to_string(e->args.size() - 1) + " argument(s)",
              e->loc);
        return {IRValue::none(), nullptr};
    }

    IRValue result = IRValue::none();
    size_t argi = 1;
    for (auto& s : segments) {
        IRValue piece;
        if (s.isArg) {
            Value v = emitExpr(e->args[argi++].get(), nullptr);
            if (!v.type) return {IRValue::none(), nullptr};
            piece = emitStrOf(v, e->loc);
        } else {
            piece = IRValue::cstr(s.text, ctx_.strT);
        }
        if (result.isNone()) {
            result = piece;
        } else {
            result = emitCallRuntime("cxi_str_concat", ctx_.strT, {result, piece}, e->loc);
        }
    }
    if (result.isNone()) result = IRValue::cstr("", ctx_.strT);
    return {result, ctx_.strT};
}

// ===========================================================================
// Return type inference
// ===========================================================================

Type* Analyzer::inferExprType(Expr* e, FnSig* owner) {
    if (!e) return nullptr;
    switch (e->kind) {
        case Expr::Kind::IntLit: return ctx_.intTy(64, true);
        case Expr::Kind::FloatLit: return ctx_.floatTy(64);
        case Expr::Kind::BoolLit: return ctx_.boolT;
        case Expr::Kind::CharLit: return ctx_.charT;
        case Expr::Kind::StrLit: return ctx_.strT;
        case Expr::Kind::Paren:
            return inferExprType(static_cast<ParenExpr*>(e)->inner.get(), owner);
        case Expr::Kind::Ident: {
            auto* id = static_cast<IdentExpr*>(e);
            if (owner) {
                for (size_t i = 0; i < owner->paramNames.size(); ++i)
                    if (owner->paramNames[i] == id->name) return owner->params[i];
            }
            auto it = globalConsts_.find(id->name);
            if (it != globalConsts_.end()) {
                switch (it->second.k) {
                    case ConstValue::K::Int: return ctx_.intTy(64, true);
                    case ConstValue::K::Float: return ctx_.floatTy(64);
                    case ConstValue::K::Str: return ctx_.strT;
                    case ConstValue::K::Bool: return ctx_.boolT;
                    default: return nullptr;
                }
            }
            return nullptr;
        }
        case Expr::Kind::Field: {
            auto* f = static_cast<FieldExpr*>(e);
            if (f->base->kind == Expr::Kind::Ident) {
                auto it = enumDefs_.find(static_cast<IdentExpr*>(f->base.get())->name);
                if (it != enumDefs_.end()) return ctx_.enumOf(it->second);
            }
            Type* b = inferExprType(f->base.get(), owner);
            if (b && b->isRecord()) {
                const RecordFieldDef* fd = b->record->findField(f->field);
                if (fd) return fd->type;
            }
            return nullptr;
        }
        case Expr::Kind::Index: {
            auto* ix = static_cast<IndexExpr*>(e);
            Type* b = inferExprType(ix->base.get(), owner);
            if (!b) return nullptr;
            if (b->isStr()) return ctx_.charT;
            if (b->isList() || b->isArray()) return b->elem;
            return nullptr;
        }
        case Expr::Kind::Call: {
            auto* c = static_cast<CallExpr*>(e);
            Symbol* sym = global_->findLocal(c->callee);
            if (!sym || sym->kind != Symbol::Kind::Func) return nullptr;
            FnSig* match = nullptr;
            for (FnSig* sig : sym->overloads) {
                if (sig->params.size() != c->args.size()) continue;
                if (sig->isBuiltin && sig->bkind != BuiltinKind::Direct) return nullptr;
                match = sig;
                break;
            }
            if (!match) return nullptr;
            if (match == owner) return nullptr;
            if (!match->retKnown) {
                Type* t = inferReturnType(match);
                if (!t) return nullptr;
                match->ret = t;
                match->retKnown = true;
            }
            return match->ret;
        }
        case Expr::Kind::Unary: {
            auto* u = static_cast<UnaryExpr*>(e);
            Type* t = inferExprType(u->operand.get(), owner);
            if (!t) return nullptr;
            if (u->op == Tok::Not) return ctx_.boolT;
            return t;
        }
        case Expr::Kind::Binary: {
            auto* b = static_cast<BinaryExpr*>(e);
            Type* l = inferExprType(b->lhs.get(), owner);
            Type* r = inferExprType(b->rhs.get(), owner);
            if (!l || !r) return nullptr;
            switch (b->op) {
                case Tok::EqEq: case Tok::NotEq:
                case Tok::Lt: case Tok::Le:
                case Tok::Gt: case Tok::Ge:
                    return ctx_.boolT;
                case Tok::Plus:
                    if (l->isStr() && r->isStr()) return ctx_.strT;
                    break;
                default: break;
            }
            return ctx_.commonNumeric(l, r);
        }
        case Expr::Kind::Cast: {
            auto* c = static_cast<CastExpr*>(e);
            return resolveType(c->target.get());
        }
        case Expr::Kind::RecordLit: {
            auto it = recordDefs_.find(static_cast<RecordLitExpr*>(e)->typeName);
            if (it != recordDefs_.end()) return ctx_.recordOf(it->second);
            return nullptr;
        }
        case Expr::Kind::ArrayLit: {
            auto* a = static_cast<ArrayLitExpr*>(e);
            Type* elem = nullptr;
            for (auto& item : a->items) {
                Type* t = inferExprType(item.get(), owner);
                if (!t) return nullptr;
                elem = elem ? ctx_.commonNumeric(elem, t) : t;
                if (!elem) return nullptr;
            }
            return elem ? ctx_.listOf(elem) : nullptr;
        }
        case Expr::Kind::Sink:
            return ctx_.sinkT;
    }
    return nullptr;
}

Type* Analyzer::inferReturnType(FnSig* sig) {
    if (sig->retKnown) return sig->ret;
    if (sig->inferring) return nullptr;
    sig->inferring = true;
    Type* result = nullptr;
    bool failed = false;

    std::function<void(Stmt*)> walk = [&](Stmt* s) {
        if (!s || failed) return;
        if (s->kind == Stmt::Kind::Return) {
            auto* r = static_cast<ReturnStmt*>(s);
            if (!r->value) {
                if (!result) result = ctx_.voidT;
                return;
            }
            Type* t = inferExprType(r->value.get(), sig);
            if (!t) { failed = true; return; }
            if (result && result != t) {
                Type* c = ctx_.commonNumeric(result, t);
                if (c) result = c;
                else { failed = true; }
            } else if (!result) {
                result = t;
            }
            return;
        }
        if (s->kind == Stmt::Kind::Block) {
            for (auto& child : static_cast<BlockStmt*>(s)->stmts) walk(child.get());
            return;
        }
        if (s->kind == Stmt::Kind::If) {
            auto* i = static_cast<IfStmt*>(s);
            walk(i->thenBranch.get());
            if (i->elseBranch) walk(i->elseBranch.get());
            return;
        }
        if (s->kind == Stmt::Kind::While) {
            walk(static_cast<WhileStmt*>(s)->body.get());
            return;
        }
        if (s->kind == Stmt::Kind::For) {
            walk(static_cast<ForStmt*>(s)->body.get());
            return;
        }
        if (s->kind == Stmt::Kind::Each) {
            walk(static_cast<EachStmt*>(s)->body.get());
            return;
        }
        if (s->kind == Stmt::Kind::Repeat) {
            walk(static_cast<RepeatStmt*>(s)->body.get());
            return;
        }
        if (s->kind == Stmt::Kind::Match) {
            for (auto& arm : static_cast<MatchStmt*>(s)->arms) walk(arm.body.get());
            return;
        }
        if (s->kind == Stmt::Kind::Guard) {
            walk(static_cast<GuardStmt*>(s)->body.get());
            return;
        }
        if (s->kind == Stmt::Kind::Attempt) {
            auto* a = static_cast<AttemptStmt*>(s);
            walk(a->body.get());
            walk(a->handler.get());
            return;
        }
        if (s->kind == Stmt::Kind::Defer) {
            walk(static_cast<DeferStmt*>(s)->body.get());
            return;
        }
    };

    if (sig->body) walk(sig->body);
    sig->inferring = false;
    if (failed) return nullptr;
    if (!result) return ctx_.voidT;
    return result;
}

// ===========================================================================
// Constant evaluation
// ===========================================================================

bool Analyzer::evalConst(Expr* e, ConstValue& out) {
    if (!e) return false;
    switch (e->kind) {
        case Expr::Kind::IntLit:
            out = ConstValue::makeInt(static_cast<IntLitExpr*>(e)->value);
            return true;
        case Expr::Kind::FloatLit:
            out = ConstValue::makeFloat(static_cast<FloatLitExpr*>(e)->value);
            return true;
        case Expr::Kind::BoolLit:
            out = ConstValue::makeBool(static_cast<BoolLitExpr*>(e)->value);
            return true;
        case Expr::Kind::CharLit:
            out = ConstValue::makeInt(static_cast<int64_t>(static_cast<CharLitExpr*>(e)->value));
            return true;
        case Expr::Kind::StrLit:
            out = ConstValue::makeStr(static_cast<StrLitExpr*>(e)->value);
            return true;
        case Expr::Kind::Paren:
            return evalConst(static_cast<ParenExpr*>(e)->inner.get(), out);
        case Expr::Kind::Ident: {
            auto it = globalConsts_.find(static_cast<IdentExpr*>(e)->name);
            if (it == globalConsts_.end()) return false;
            out = it->second;
            return true;
        }
        case Expr::Kind::Field: {
            auto* f = static_cast<FieldExpr*>(e);
            if (f->base->kind == Expr::Kind::Ident) {
                auto it = enumDefs_.find(static_cast<IdentExpr*>(f->base.get())->name);
                if (it != enumDefs_.end()) {
                    const EnumDef::Member* m = it->second->find(f->field);
                    if (m) {
                        out = ConstValue::makeInt(m->value);
                        return true;
                    }
                }
            }
            return false;
        }
        case Expr::Kind::Unary: {
            auto* u = static_cast<UnaryExpr*>(e);
            ConstValue v;
            if (!evalConst(u->operand.get(), v)) return false;
            if (u->op == Tok::Minus) {
                if (v.k == ConstValue::K::Int) out = ConstValue::makeInt(-v.i);
                else if (v.k == ConstValue::K::Float) out = ConstValue::makeFloat(-v.f);
                else return false;
                return true;
            }
            if (u->op == Tok::Not) {
                if (v.k == ConstValue::K::Bool) { out = ConstValue::makeBool(!v.b); return true; }
                if (v.k == ConstValue::K::Int) { out = ConstValue::makeInt(~v.i); return true; }
            }
            return false;
        }
        case Expr::Kind::Binary: {
            auto* b = static_cast<BinaryExpr*>(e);
            ConstValue l, r;
            if (!evalConst(b->lhs.get(), l)) return false;
            if (!evalConst(b->rhs.get(), r)) return false;
            if (l.k == ConstValue::K::Str && r.k == ConstValue::K::Str) {
                if (b->op == Tok::Plus) { out = ConstValue::makeStr(l.s + r.s); return true; }
                if (b->op == Tok::EqEq) { out = ConstValue::makeBool(l.s == r.s); return true; }
                if (b->op == Tok::NotEq) { out = ConstValue::makeBool(l.s != r.s); return true; }
                return false;
            }
            if (l.k == ConstValue::K::Float || r.k == ConstValue::K::Float) {
                double a = l.k == ConstValue::K::Float ? l.f : static_cast<double>(l.i);
                double c = r.k == ConstValue::K::Float ? r.f : static_cast<double>(r.i);
                switch (b->op) {
                    case Tok::Plus: out = ConstValue::makeFloat(a + c); return true;
                    case Tok::Minus: out = ConstValue::makeFloat(a - c); return true;
                    case Tok::Star: out = ConstValue::makeFloat(a * c); return true;
                    case Tok::Slash:
                        if (c == 0) return false;
                        out = ConstValue::makeFloat(a / c);
                        return true;
                    default: return false;
                }
            }
            int64_t a = l.i, c = r.i;
            switch (b->op) {
                case Tok::Plus: out = ConstValue::makeInt(a + c); return true;
                case Tok::Minus: out = ConstValue::makeInt(a - c); return true;
                case Tok::Star: out = ConstValue::makeInt(a * c); return true;
                case Tok::Slash:
                    if (c == 0) return false;
                    out = ConstValue::makeInt(a / c);
                    return true;
                case Tok::Percent:
                    if (c == 0) return false;
                    out = ConstValue::makeInt(a % c);
                    return true;
                case Tok::EqEq: out = ConstValue::makeBool(a == c); return true;
                case Tok::NotEq: out = ConstValue::makeBool(a != c); return true;
                case Tok::Lt: out = ConstValue::makeBool(a < c); return true;
                case Tok::Le: out = ConstValue::makeBool(a <= c); return true;
                case Tok::Gt: out = ConstValue::makeBool(a > c); return true;
                case Tok::Ge: out = ConstValue::makeBool(a >= c); return true;
                default: return false;
            }
        }
        case Expr::Kind::Cast: {
            auto* c = static_cast<CastExpr*>(e);
            ConstValue v;
            if (!evalConst(c->operand.get(), v)) return false;
            Type* t = resolveType(c->target.get());
            if (!t) return false;
            if (t->isFloat()) {
                out = ConstValue::makeFloat(v.k == ConstValue::K::Float ? v.f
                                                                       : static_cast<double>(v.i));
                return true;
            }
            if (t->isInteger()) {
                out = ConstValue::makeInt(v.k == ConstValue::K::Float ? static_cast<int64_t>(v.f)
                                                                     : v.i);
                return true;
            }
            return false;
        }
        default:
            return false;
    }
}

// ===========================================================================
// Entry point
// ===========================================================================

bool Analyzer::analyze(std::vector<LoadedModule>& modules, IRModule& out) {
    module_ = &out;

    // Pre-register record and enum names so that forward references work.
    for (auto& mod : modules) {
        for (auto& item : mod.program->items) {
            if (item->kind == Stmt::Kind::RecordDecl) {
                auto* r = static_cast<RecordDeclStmt*>(item.get());
                if (recordDefs_.count(r->name)) {
                    error("E0019", "record '" + r->name + "' is already defined", r->loc);
                } else {
                    recordDefs_[r->name] = new RecordDef();
                    recordDefs_[r->name]->name = r->name;
                }
            } else if (item->kind == Stmt::Kind::EnumDecl) {
                auto* en = static_cast<EnumDeclStmt*>(item.get());
                if (enumDefs_.count(en->name)) {
                    error("E0019", "enum '" + en->name + "' is already defined", en->loc);
                } else {
                    enumDefs_[en->name] = new EnumDef();
                    enumDefs_[en->name]->name = en->name;
                }
            }
        }
    }

    for (auto& mod : modules) collectModule(mod);

    bool hasMain = false;
    for (FnSig* f : functions_) {
        if (f->name == "main" && f->params.empty()) hasMain = true;
    }
    if (!hasMain) {
        error("E0103", "no 'main' function found", SourceLoc{},
              "define an entry point: fn main() { ... }");
    }

    analyzeGlobals();

    for (size_t fi = 0; fi < functions_.size(); ++fi) analyzeFunction(functions_[fi]);

    return !diags_.hasErrors();
}

} // namespace cxi
