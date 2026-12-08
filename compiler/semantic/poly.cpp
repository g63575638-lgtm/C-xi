// Type-directed builtins: list helpers, map/set operations, higher-order
// functions and printing of composite values.
//
// Higher-order helpers and composite `str()` are "instantiated" from C Xi
// source text on demand (see Analyzer::instantiate) - a small, safe form of
// generics that needs no changes to the rest of the compiler.

#include "compiler/semantic/analyzer.h"

#include <functional>
#include <sstream>

#include "compiler/lexer/lexer.h"
#include "compiler/parser/parser.h"

namespace cxi {

// ---------------------------------------------------------------------------
// Instantiation of generated C Xi functions
// ---------------------------------------------------------------------------

std::string Analyzer::typeId(Type* t) {
    std::string s = t ? t->toString() : "null";
    std::string out;
    for (char c : s) out.push_back(std::isalnum(static_cast<unsigned char>(c)) ? c : '_');
    size_t h = std::hash<std::string>{}(s);
    return out + "_" + std::to_string(h % 100000);
}

FnSig* Analyzer::instantiate(const std::string& name, const std::string& text, SourceLoc loc) {
    auto it = instances_.find(name);
    if (it != instances_.end()) return it->second;

    // Generated code relies on the core helpers being registered.
    registerBuiltinModule("core");
    registerBuiltinModule("array");
    registerBuiltinModule("text");
    if (builtinModules_.count("collections") == 0) registerBuiltinModule("collections");

    SourceFile* file = sources_.loadVirtual("<generated " + name + ">", text);
    DiagnosticEngine local;
    Lexer lexer(file, local);
    auto tokens = lexer.tokenize();
    Parser parser(std::move(tokens), local, file->path);
    auto program = parser.parseProgram();
    if (!program || local.hasErrors() || program->items.empty() ||
        program->items[0]->kind != Stmt::Kind::FnDecl) {
        error("E0109", "internal: failed to instantiate '" + name + "'", loc,
              local.items().empty() ? text : local.items()[0].message + "\n" + text);
        return nullptr;
    }
    auto* decl = static_cast<FnDeclStmt*>(program->items[0].get());
    size_t before = functions_.size();
    declareFunction(decl);
    FnSig* sig = functions_.size() > before ? functions_.back() : nullptr;
    generated_.push_back(std::move(program));
    instances_[name] = sig;
    return sig;
}

Value Analyzer::emitCallSig(FnSig* sig, const std::vector<IRValue>& args, SourceLoc loc) {
    if (!sig) return {IRValue::none(), nullptr};
    if (!sig->retKnown) {
        Type* t = inferReturnType(sig);
        if (t) { sig->ret = t; sig->retKnown = true; }
    }
    IRValue r = emitCallRuntime(sig->mangled, sig->ret, args, loc);
    return {r, sig->ret};
}

// ---------------------------------------------------------------------------
// Small IR helpers
// ---------------------------------------------------------------------------

int Analyzer::elemKind(Type* t) {
    if (!t) return 3;
    if (t->isInteger() || t->isChar() || t->isBool() || t->isEnum()) return 0;
    if (t->isFloat()) return 1;
    if (t->isStr()) return 2;
    return 3;
}

IRValue Analyzer::slotFor(const Value& v, Type* type, SourceLoc loc) {
    Value cv{convertTo(v, type, loc), type};
    int slot = newTemp();
    Inst ia(Op::Alloca);
    ia.dst = slot;
    ia.type = type;
    ia.imm = 8;
    ia.loc = loc;
    emit(ia);
    Inst st(Op::Store);
    st.a = IRValue::tmp(slot, ctx_.intTy(64, true));
    st.b = cv.ir;
    st.type = type;
    st.loc = loc;
    emit(st);
    return IRValue::tmp(slot, ctx_.intTy(64, true));
}

IRValue Analyzer::loadFrom(IRValue ptr, Type* type, SourceLoc loc) {
    Inst ld(Op::Load);
    ld.dst = newTemp();
    ld.a = ptr;
    ld.type = type;
    ld.loc = loc;
    emit(ld);
    return IRValue::tmp(ld.dst, type);
}

IRValue Analyzer::mapKeyArg(const Value& key, Type* keyType, SourceLoc loc) {
    if (keyType->isStr()) return convertTo(key, keyType, loc);
    Value k{convertTo(key, keyType, loc), keyType};
    return convertTo(k, ctx_.intTy(64, true), loc, true);
}

Value Analyzer::emitMapNew(Type* mapType, SourceLoc loc) {
    Type* keyT = mapType->isMap() ? mapType->key : mapType->elem;
    int64_t valSize = mapType->isMap() ? std::max<int64_t>(1, mapType->elem->storageSize()) : 0;
    IRValue m = emitCallRuntime("cxi_map_new", ctx_.intTy(64, true),
                                {IRValue::cint(keyT->isStr() ? 1 : 0, ctx_.intTy(64, true)),
                                 IRValue::cint(valSize, ctx_.intTy(64, true))},
                                loc);
    m.type = mapType;
    return {m, mapType};
}

Value Analyzer::emitMapIndexRead(const Value& m, const Value& key, SourceLoc loc) {
    Type* keyT = m.type->key;
    IRValue k = mapKeyArg(key, keyT, loc);
    IRValue ptr = emitCallRuntime("cxi_map_ref", ctx_.intTy(64, true), {m.ir, k}, loc);
    IRValue v = loadFrom(ptr, m.type->elem, loc);
    return {v, m.type->elem};
}

IRValue Analyzer::emitMapSlot(const Value& m, const Value& key, SourceLoc loc) {
    IRValue k = mapKeyArg(key, m.type->key, loc);
    return emitCallRuntime("cxi_map_slot", ctx_.intTy(64, true), {m.ir, k}, loc);
}

// ---------------------------------------------------------------------------
// str() of composite values, generated as C Xi source
// ---------------------------------------------------------------------------

Value Analyzer::emitStrOfComposite(const Value& v, SourceLoc loc) {
    Type* t = v.type;
    std::string name = "__str_" + typeId(t);
    std::string ts = t->toString();
    std::ostringstream src;

    auto elemExpr = [&](Type* et, const std::string& var) {
        if (et->isStr()) return "\"\\\"\" + " + var + " + \"\\\"\"";
        if (et->isChar()) return "\"'\" + str(" + var + ") + \"'\"";
        return "str(" + var + ")";
    };

    if (t->isList() || t->isArray()) {
        src << "fn " << name << "(" << ts << " xs) -> str {\n"
            << "  let out = \"[\";\n  let first = true;\n"
            << "  each (x in xs) {\n"
            << "    if (!first) { out = out + \", \"; }\n    first = false;\n"
            << "    out = out + " << elemExpr(t->elem, "x") << ";\n  }\n"
            << "  return out + \"]\";\n}\n";
    } else if (t->isSet()) {
        src << "fn " << name << "(" << ts << " xs) -> str {\n"
            << "  let out = \"{\";\n  let first = true;\n"
            << "  each (x in xs) {\n"
            << "    if (!first) { out = out + \", \"; }\n    first = false;\n"
            << "    out = out + " << elemExpr(t->elem, "x") << ";\n  }\n"
            << "  return out + \"}\";\n}\n";
    } else if (t->isMap()) {
        src << "fn " << name << "(" << ts << " m) -> str {\n"
            << "  let out = \"{\";\n  let first = true;\n"
            << "  each (k in m) {\n"
            << "    if (!first) { out = out + \", \"; }\n    first = false;\n"
            << "    let v = m[k];\n"
            << "    out = out + " << elemExpr(t->key, "k") << " + \": \" + "
            << elemExpr(t->elem, "v") << ";\n  }\n"
            << "  return out + \"}\";\n}\n";
    } else if (t->isRecord()) {
        src << "fn " << name << "(" << ts << " r) -> str {\n"
            << "  let out = \"" << t->record->name << "{\";\n";
        bool first = true;
        for (const auto& f : t->record->fields) {
            src << "  out = out + \"" << (first ? "" : ", ") << f.name << ": \" + "
                << elemExpr(f.type, "r." + f.name) << ";\n";
            first = false;
        }
        src << "  return out + \"}\";\n}\n";
    } else {
        error("E0066", "cannot convert " + t->toString() + " to str", loc);
        return {IRValue::none(), nullptr};
    }

    FnSig* sig = instantiate(name, src.str(), loc);
    if (!sig) return {IRValue::none(), nullptr};
    Value r = emitCallSig(sig, {v.ir}, loc);
    return r;
}

// ---------------------------------------------------------------------------
// Collection builtins
// ---------------------------------------------------------------------------

bool Analyzer::tryPolyCollections(const std::string& name, const std::vector<Value>& args,
                                  Value& out, SourceLoc loc) {
    Type* i64T = ctx_.intTy(64, true);
    Type* f64T = ctx_.floatTy(64);
    auto isL = [&](size_t i) { return args.size() > i && args[i].type && args[i].type->isList(); };
    auto isM = [&](size_t i) { return args.size() > i && args[i].type && args[i].type->isMap(); };
    auto isS = [&](size_t i) { return args.size() > i && args[i].type && args[i].type->isSet(); };
    auto isLA = [&](size_t i) {
        return args.size() > i && args[i].type && (args[i].type->isList() || args[i].type->isArray());
    };
    auto bad = [&](const std::string& msg) {
        error("E0110", msg, loc);
        out = {IRValue::none(), nullptr};
        return true;
    };
    auto need = [&](size_t n) {
        if (args.size() != n) {
            error("E0067", name + "() expects " + std::to_string(n) + " argument(s)", loc);
            out = {IRValue::none(), nullptr};
            return false;
        }
        return true;
    };
    auto sizeArg = [&](Type* t) {
        return IRValue::cint(std::max<int64_t>(1, t->storageSize()), i64T);
    };
    auto intArg = [&](const Value& v) { return convertTo(v, i64T, loc); };

    // --- constructors ---------------------------------------------------------
    if (name == "map" || name == "set" || name == "stack" || name == "queue" || name == "deque") {
        if (!args.empty()) return false;
        Type* h = hintType_;
        if (name == "map" && h && h->isMap()) { out = emitMapNew(h, loc); return true; }
        if (name == "set" && h && h->isSet()) { out = emitMapNew(h, loc); return true; }
        if (name != "map" && name != "set" && h && h->isList()) {
            IRValue l = emitCallRuntime("cxi_list_new", i64T, {sizeArg(h->elem)}, loc);
            out = {l, h};
            return true;
        }
        return bad("cannot infer the type of " + name + "(); write it as: let x: " +
                   std::string(name == "map" ? "map<str, i64>" : name == "set" ? "set<i64>"
                                                                                : "list<i64>") +
                   " = " + name + "();");
    }

    // --- map / set --------------------------------------------------------------
    if (isM(0) || isS(0)) {
        Type* t = args[0].type;
        bool isMap = t->isMap();
        Type* keyT = isMap ? t->key : t->elem;
        auto keyOf = [&](size_t i) { return mapKeyArg(args[i], keyT, loc); };

        if (name == "put" && isMap) {
            if (!need(3)) return true;
            IRValue slot = slotFor(args[2], t->elem, loc);
            emitCallRuntime("cxi_map_put", ctx_.voidT, {args[0].ir, keyOf(1), slot}, loc);
            out = {IRValue::none(), ctx_.voidT};
            return true;
        }
        if (name == "add" && !isMap) {
            if (!need(2)) return true;
            emitCallRuntime("cxi_map_put", ctx_.voidT,
                            {args[0].ir, keyOf(1), IRValue::cint(0, i64T)}, loc);
            out = {IRValue::none(), ctx_.voidT};
            return true;
        }
        if (name == "get" && isMap) {
            if (!need(2)) return true;
            out = emitMapIndexRead(args[0], args[1], loc);
            return true;
        }
        if (name == "get_or" && isMap) {
            if (!need(3)) return true;
            IRValue ptr = emitCallRuntime("cxi_map_find", i64T, {args[0].ir, keyOf(1)}, loc);
            // Select between the stored value and the default without branching in IR:
            // copy the default into a slot, then let the runtime pick.
            IRValue defSlot = slotFor(args[2], t->elem, loc);
            IRValue chosen = emitCallRuntime("cxi_map_pick", i64T, {ptr, defSlot}, loc);
            out = {loadFrom(chosen, t->elem, loc), t->elem};
            return true;
        }
        if (name == "has" || name == "contains") {
            if (!need(2)) return true;
            IRValue r = emitCallRuntime("cxi_map_has", ctx_.boolT, {args[0].ir, keyOf(1)}, loc);
            out = {r, ctx_.boolT};
            return true;
        }
        if (name == "erase" || name == "remove") {
            if (!need(2)) return true;
            IRValue r = emitCallRuntime("cxi_map_erase", ctx_.boolT, {args[0].ir, keyOf(1)}, loc);
            out = {r, ctx_.boolT};
            return true;
        }
        if (name == "keys") {
            if (!need(1)) return true;
            IRValue r = emitCallRuntime("cxi_map_keys", i64T, {args[0].ir, sizeArg(keyT)}, loc);
            out = {r, ctx_.listOf(keyT)};
            return true;
        }
        if (name == "values" && isMap) {
            if (!need(1)) return true;
            IRValue r = emitCallRuntime("cxi_map_values", i64T, {args[0].ir}, loc);
            out = {r, ctx_.listOf(t->elem)};
            return true;
        }
        if (name == "clear") {
            if (!need(1)) return true;
            emitCallRuntime("cxi_map_clear", ctx_.voidT, {args[0].ir}, loc);
            out = {IRValue::none(), ctx_.voidT};
            return true;
        }
        if ((name == "set_union" || name == "set_intersect" || name == "set_diff") && !isMap) {
            if (!need(2)) return true;
            if (args[1].type != t) return bad(name + "() needs two sets of the same type");
            std::string sym = name == "set_union" ? "cxi_set_union"
                              : name == "set_intersect" ? "cxi_set_intersect" : "cxi_set_diff";
            IRValue r = emitCallRuntime(sym, i64T,
                                        {args[0].ir, args[1].ir, sizeArg(keyT)}, loc);
            out = {r, t};
            return true;
        }
        if (name == "copy") {
            if (!need(1)) return true;
            IRValue r = emitCallRuntime("cxi_map_copy", i64T, {args[0].ir}, loc);
            out = {r, t};
            return true;
        }
        return false;
    }

    // --- lists -------------------------------------------------------------------
    if (name == "contains" || name == "index_of" || name == "count_of") {
        if (!isLA(0)) return false;
        if (!need(2)) return true;
        Type* et = args[0].type->elem;
        IRValue slot = slotFor(args[1], et, loc);
        std::string sym = name == "count_of" ? "cxi_list_count" : "cxi_list_find";
        IRValue r = emitCallRuntime(sym, i64T,
                                    {args[0].ir, slot, IRValue::cint(elemKind(et), i64T),
                                     sizeArg(et)}, loc);
        if (name == "contains") {
            IRValue b = emitBin(BinOp::Ge, ctx_.boolT, r, IRValue::cint(0, i64T), loc);
            out = {b, ctx_.boolT};
        } else {
            out = {r, i64T};
        }
        return true;
    }
    if ((name == "first" || name == "last") && isLA(0)) {
        if (!need(1)) return true;
        Type* et = args[0].type->elem;
        IRValue idx = IRValue::cint(0, i64T);
        if (name == "last") {
            IRValue len = emitCallRuntime("cxi_list_len", i64T, {args[0].ir}, loc);
            idx = emitBin(BinOp::Sub, i64T, len, IRValue::cint(1, i64T), loc);
        }
        IRValue ptr = emitCallRuntime("cxi_list_ptr", i64T, {args[0].ir, idx}, loc);
        out = {loadFrom(ptr, et, loc), et};
        return true;
    }
    if ((name == "slice" || name == "take" || name == "drop") && isLA(0)) {
        Type* lt = ctx_.listOf(args[0].type->elem);
        IRValue a, b;
        if (name == "slice") {
            if (!need(3)) return true;
            a = intArg(args[1]);
            b = intArg(args[2]);
        } else if (name == "take") {
            if (!need(2)) return true;
            a = IRValue::cint(0, i64T);
            b = intArg(args[1]);
        } else {
            if (!need(2)) return true;
            a = intArg(args[1]);
            b = IRValue::cint(INT64_MAX, i64T);
        }
        IRValue r = emitCallRuntime("cxi_list_slice", i64T, {args[0].ir, a, b}, loc);
        out = {r, lt};
        return true;
    }
    if (name == "concat" && isLA(0)) {
        if (!need(2)) return true;
        if (!isLA(1) || args[1].type->elem != args[0].type->elem)
            return bad("concat() needs two lists with the same element type");
        IRValue r = emitCallRuntime("cxi_list_concat", i64T, {args[0].ir, args[1].ir}, loc);
        out = {r, ctx_.listOf(args[0].type->elem)};
        return true;
    }
    if (name == "copy" && isLA(0)) {
        if (!need(1)) return true;
        IRValue r = emitCallRuntime("cxi_list_copy", i64T, {args[0].ir}, loc);
        out = {r, ctx_.listOf(args[0].type->elem)};
        return true;
    }
    if (name == "fill" && isLA(0)) {
        if (!need(2)) return true;
        Type* et = args[0].type->elem;
        IRValue slot = slotFor(args[1], et, loc);
        emitCallRuntime("cxi_list_fill", ctx_.voidT, {args[0].ir, slot}, loc);
        out = {IRValue::none(), ctx_.voidT};
        return true;
    }
    if (name == "swap" && isLA(0)) {
        if (!need(3)) return true;
        emitCallRuntime("cxi_list_swap", ctx_.voidT,
                        {args[0].ir, intArg(args[1]), intArg(args[2])}, loc);
        out = {IRValue::none(), ctx_.voidT};
        return true;
    }
    if (name == "rotate" && isLA(0)) {
        if (!need(2)) return true;
        emitCallRuntime("cxi_list_rotate", ctx_.voidT, {args[0].ir, intArg(args[1])}, loc);
        out = {IRValue::none(), ctx_.voidT};
        return true;
    }
    if (name == "unique" && isLA(0)) {
        if (!need(1)) return true;
        Type* et = args[0].type->elem;
        IRValue r = emitCallRuntime("cxi_list_unique", i64T,
                                    {args[0].ir, IRValue::cint(elemKind(et), i64T), sizeArg(et)},
                                    loc);
        out = {r, ctx_.listOf(et)};
        return true;
    }
    if ((name == "sorted" || name == "reversed") && isLA(0)) {
        if (!need(1)) return true;
        Type* et = args[0].type->elem;
        IRValue r = emitCallRuntime("cxi_list_copy", i64T, {args[0].ir}, loc);
        Value copy{r, ctx_.listOf(et)};
        if (name == "sorted") emitListSort({copy}, loc);
        else emitListReverse({copy}, loc);
        out = copy;
        return true;
    }
    if ((name == "sum" || name == "average" || name == "min_of" || name == "max_of") && isLA(0)) {
        if (!need(1)) return true;
        Type* et = args[0].type->elem;
        if (!(et->isInteger() || et->isFloat()))
            return bad(name + "() needs a list of numbers");
        bool isF = et->isFloat();
        std::string op = name == "sum" ? "sum" : name == "average" ? "avg" : name == "min_of" ? "min" : "max";
        std::string sym = std::string("cxi_list_") + op + (isF ? "_f" : "_i");
        Type* rt = (name == "average") ? f64T : (isF ? f64T : i64T);
        if (name == "average") sym = "cxi_list_avg";
        std::vector<IRValue> a{args[0].ir, sizeArg(et)};
        if (name == "average") a.push_back(IRValue::cint(isF ? 1 : 0, i64T));
        IRValue r = emitCallRuntime(sym, rt, a, loc);
        out = {r, rt};
        return true;
    }

    // --- higher-order functions (instantiated from C Xi source) --------------------
    static const char* hof[] = {"apply", "filter", "reduce", "any", "all", "count_if",
                                "find_if", "for_each", "sort_by", nullptr};
    bool isHof = false;
    for (int i = 0; hof[i]; ++i) if (name == hof[i]) isHof = true;
    if (isHof) {
        if (!isL(0)) return false;
        Type* lt = args[0].type;
        Type* et = lt->elem;
        std::string L = lt->toString();
        std::string E = et->toString();
        auto fnArg = [&](size_t i) -> Type* {
            return (args.size() > i && args[i].type && args[i].type->isFunc()) ? args[i].type
                                                                                : nullptr;
        };
        std::ostringstream src;
        std::string inst;
        std::vector<IRValue> callArgs{args[0].ir};
        Type* ret = nullptr;

        if (name == "apply") {
            if (!need(2)) return true;
            Type* ft = fnArg(1);
            if (!ft || ft->params.size() != 1 || ft->ret->isVoid() ||
                ctx_.conversionScore(et, ft->params[0]) < 0)
                return bad("apply(list, f) needs f: fn(" + E + ") -> U");
            std::string U = ft->ret->toString();
            inst = "__apply_" + typeId(lt) + "_" + typeId(ft);
            src << "fn " << inst << "(" << L << " xs, " << ft->toString() << " f) -> list<" << U
                << "> {\n  let out: list<" << U << "> = [];\n  each (x in xs) { push(out, f(x)); }\n"
                << "  return out;\n}\n";
            callArgs.push_back(args[1].ir);
            ret = ctx_.listOf(ft->ret);
        } else if (name == "filter" || name == "any" || name == "all" || name == "count_if" ||
                   name == "find_if") {
            if (!need(2)) return true;
            Type* ft = fnArg(1);
            if (!ft || ft->params.size() != 1 || !ft->ret->isBool() ||
                ctx_.conversionScore(et, ft->params[0]) < 0)
                return bad(name + "(list, pred) needs pred: fn(" + E + ") -> bool");
            inst = "__" + name + "_" + typeId(lt) + "_" + typeId(ft);
            std::string P = ft->toString();
            if (name == "filter") {
                src << "fn " << inst << "(" << L << " xs, " << P << " f) -> " << L << " {\n"
                    << "  let out: " << L << " = [];\n  each (x in xs) { if (f(x)) { push(out, x); } }\n"
                    << "  return out;\n}\n";
                ret = lt;
            } else if (name == "any") {
                src << "fn " << inst << "(" << L << " xs, " << P << " f) -> bool {\n"
                    << "  each (x in xs) { if (f(x)) { return true; } }\n  return false;\n}\n";
                ret = ctx_.boolT;
            } else if (name == "all") {
                src << "fn " << inst << "(" << L << " xs, " << P << " f) -> bool {\n"
                    << "  each (x in xs) { if (!f(x)) { return false; } }\n  return true;\n}\n";
                ret = ctx_.boolT;
            } else if (name == "count_if") {
                src << "fn " << inst << "(" << L << " xs, " << P << " f) -> i64 {\n"
                    << "  let n = 0;\n  each (x in xs) { if (f(x)) { n = n + 1; } }\n  return n;\n}\n";
                ret = i64T;
            } else {
                src << "fn " << inst << "(" << L << " xs, " << P << " f) -> i64 {\n"
                    << "  for (i64 i = 0, i < length(xs)) { if (f(xs[i])) { return i; } }\n"
                    << "  return -1;\n}\n";
                ret = i64T;
            }
            callArgs.push_back(args[1].ir);
        } else if (name == "for_each") {
            if (!need(2)) return true;
            Type* ft = fnArg(1);
            if (!ft || ft->params.size() != 1 || ctx_.conversionScore(et, ft->params[0]) < 0)
                return bad("for_each(list, f) needs f: fn(" + E + ")");
            inst = "__for_each_" + typeId(lt) + "_" + typeId(ft);
            src << "fn " << inst << "(" << L << " xs, " << ft->toString() << " f) {\n"
                << "  each (x in xs) { f(x); }\n}\n";
            callArgs.push_back(args[1].ir);
            ret = ctx_.voidT;
        } else if (name == "reduce") {
            if (!need(3)) return true;
            Type* ft = fnArg(1);
            if (!ft || ft->params.size() != 2 || ft->ret->isVoid() ||
                ctx_.conversionScore(et, ft->params[1]) < 0 || ft->params[0] != ft->ret)
                return bad("reduce(list, f, init) needs f: fn(A, " + E + ") -> A");
            std::string A = ft->ret->toString();
            inst = "__reduce_" + typeId(lt) + "_" + typeId(ft);
            src << "fn " << inst << "(" << L << " xs, " << ft->toString() << " f, " << A
                << " init) -> " << A << " {\n  let acc = init;\n  each (x in xs) { acc = f(acc, x); }\n"
                << "  return acc;\n}\n";
            callArgs.push_back(args[1].ir);
            callArgs.push_back(convertTo(args[2], ft->ret, loc));
            ret = ft->ret;
        } else {  // sort_by
            if (!need(2)) return true;
            Type* ft = fnArg(1);
            if (!ft || ft->params.size() != 2 || !ft->ret->isBool() ||
                ctx_.conversionScore(et, ft->params[0]) < 0 || ft->params[0] != ft->params[1])
                return bad("sort_by(list, less) needs less: fn(" + E + ", " + E + ") -> bool");
            inst = "__sort_by_" + typeId(lt) + "_" + typeId(ft);
            // Stable merge sort (top-down on index ranges using a scratch list).
            src << "fn " << inst << "(" << L << " xs, " << ft->toString() << " less) {\n"
                << "  let n = length(xs);\n"
                << "  if (n < 2) { return; }\n"
                << "  let tmp = copy(xs);\n"
                << "  let width = 1;\n"
                << "  while (width < n) {\n"
                << "    let lo = 0;\n"
                << "    while (lo < n) {\n"
                << "      let mid = lo + width;\n"
                << "      if (mid > n) { mid = n; }\n"
                << "      let hi = lo + 2 * width;\n"
                << "      if (hi > n) { hi = n; }\n"
                << "      let i = lo; let j = mid; let k = lo;\n"
                << "      while (i < mid && j < hi) {\n"
                << "        if (less(xs[j], xs[i])) { tmp[k] = xs[j]; j = j + 1; }\n"
                << "        else { tmp[k] = xs[i]; i = i + 1; }\n"
                << "        k = k + 1;\n"
                << "      }\n"
                << "      while (i < mid) { tmp[k] = xs[i]; i = i + 1; k = k + 1; }\n"
                << "      while (j < hi) { tmp[k] = xs[j]; j = j + 1; k = k + 1; }\n"
                << "      lo = lo + 2 * width;\n"
                << "    }\n"
                << "    for (i64 q = 0, q < n) { xs[q] = tmp[q]; }\n"
                << "    width = width * 2;\n"
                << "  }\n}\n";
            callArgs.push_back(args[1].ir);
            ret = ctx_.voidT;
        }
        FnSig* sig = instantiate(inst, src.str(), loc);
        if (!sig) { out = {IRValue::none(), nullptr}; return true; }
        IRValue r = emitCallRuntime(sig->mangled, sig->ret, callArgs, loc);
        out = {r, sig->ret};
        if (ret && ret->isVoid()) out = {IRValue::none(), ctx_.voidT};
        return true;
    }

    return false;
}

} // namespace cxi
