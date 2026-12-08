// Standard library manager: registers builtin modules and their functions.
//
// Each #add "module"; directive resolves here. Modules implemented by the
// runtime expose extern "C" symbols; polymorphic helpers (print, length,
// push, ...) are handled by the analyzer at call sites.

#include "compiler/semantic/analyzer.h"

#include <algorithm>

namespace cxi {

void Analyzer::addBuiltin(const char* name, Type* ret, std::vector<Type*> params,
                          BuiltinKind kind, const char* symbol) {
    if (Symbol* existing = global_->findLocal(name)) {
        for (FnSig* s : existing->overloads)
            if (s->isBuiltin && s->symbol == symbol) return;
    }
    auto* sig = new FnSig();
    sig->name = name;
    sig->ret = ret;
    sig->params = std::move(params);
    sig->isBuiltin = true;
    sig->bkind = kind;
    sig->symbol = symbol;
    sig->mangled = symbol;
    sig->loc = SourceLoc{};
    sig->retKnown = true;
    addOverload(name, sig);
}

void Analyzer::addBuiltinConst(const char* name, double value) {
    auto* sym = new Symbol();
    sym->kind = Symbol::Kind::Value;
    sym->name = name;
    sym->type = ctx_.floatTy(64);
    sym->isConst = true;
    sym->hasValue = true;
    sym->floatValue = value;
    global_->symbols[name] = sym;
}

bool Analyzer::registerLegacyModule(const std::string& name) {

    Type* i32T = ctx_.intTy(32, true);
    Type* i64T = ctx_.intTy(64, true);
    Type* f64T = ctx_.floatTy(64);
    Type* strT = ctx_.strT;
    Type* boolT = ctx_.boolT;
    Type* voidT = ctx_.voidT;
    Type* strListT = ctx_.listOf(strT);

    if (name == "core") {
        addBuiltin("ask", strT, {strT}, BuiltinKind::Direct, "cxi_ask");
        addBuiltin("ask", strT, {}, BuiltinKind::Direct, "cxi_ask_empty");
        addBuiltin("read", strT, {}, BuiltinKind::Direct, "cxi_read_line");
        addBuiltin("pause", voidT, {}, BuiltinKind::Direct, "cxi_pause");
        addBuiltin("clear", voidT, {}, BuiltinKind::ListClear, "");
        addBuiltin("exit", voidT, {i32T}, BuiltinKind::Direct, "cxi_exit");
        addBuiltin("assert", voidT, {boolT, strT}, BuiltinKind::Direct, "cxi_assert");
        addBuiltin("assert", voidT, {boolT}, BuiltinKind::Direct, "cxi_assert_nomsg");
        addBuiltin("log", voidT, {strT}, BuiltinKind::Direct, "cxi_log");
        addBuiltin("fail", voidT, {strT}, BuiltinKind::Direct, "cxi_fail");
        addBuiltin("print", voidT, {}, BuiltinKind::Print, "");
        addBuiltin("println", voidT, {}, BuiltinKind::Println, "");
        addBuiltin("str", strT, {}, BuiltinKind::StrOf, "");
        addBuiltin("to_str", strT, {}, BuiltinKind::StrOf, "");
        addBuiltin("to_string", strT, {}, BuiltinKind::StrOf, "");
        addBuiltin("typeof", strT, {}, BuiltinKind::StrOf, "");
        addBuiltin("format", strT, {}, BuiltinKind::Format, "");
        addBuiltin("length", i64T, {}, BuiltinKind::Length, "");
        addBuiltin("sleep", voidT, {i64T}, BuiltinKind::Direct, "cxi_sleep_ms");
        return true;
    }

    if (name == "math") {
        addBuiltin("abs", i64T, {i64T}, BuiltinKind::Direct, "cxi_abs_i64");
        addBuiltin("abs", f64T, {f64T}, BuiltinKind::Direct, "cxi_abs_f64");
        addBuiltin("sqrt", f64T, {f64T}, BuiltinKind::Direct, "cxi_sqrt");
        addBuiltin("pow", f64T, {f64T, f64T}, BuiltinKind::Direct, "cxi_pow");
        addBuiltin("root", f64T, {f64T, f64T}, BuiltinKind::Direct, "cxi_root");
        addBuiltin("sin", f64T, {f64T}, BuiltinKind::Direct, "cxi_sin");
        addBuiltin("cos", f64T, {f64T}, BuiltinKind::Direct, "cxi_cos");
        addBuiltin("tan", f64T, {f64T}, BuiltinKind::Direct, "cxi_tan");
        addBuiltin("floor", f64T, {f64T}, BuiltinKind::Direct, "cxi_floor");
        addBuiltin("ceil", f64T, {f64T}, BuiltinKind::Direct, "cxi_ceil");
        addBuiltin("round", f64T, {f64T}, BuiltinKind::Direct, "cxi_round");
        addBuiltin("min", i64T, {i64T, i64T}, BuiltinKind::Direct, "cxi_min_i64");
        addBuiltin("min", f64T, {f64T, f64T}, BuiltinKind::Direct, "cxi_min_f64");
        addBuiltin("max", i64T, {i64T, i64T}, BuiltinKind::Direct, "cxi_max_i64");
        addBuiltin("max", f64T, {f64T, f64T}, BuiltinKind::Direct, "cxi_max_f64");
        addBuiltin("clamp", i64T, {i64T, i64T, i64T}, BuiltinKind::Direct, "cxi_clamp_i64");
        addBuiltin("clamp", f64T, {f64T, f64T, f64T}, BuiltinKind::Direct, "cxi_clamp_f64");
        addBuiltin("random", i64T, {i64T, i64T}, BuiltinKind::Direct, "cxi_random_int");
        addBuiltin("random_float", f64T, {}, BuiltinKind::Direct, "cxi_random_float");
        addBuiltin("random_float", f64T, {f64T, f64T}, BuiltinKind::Direct,
                   "cxi_random_float_range");
        addBuiltin("hypot", f64T, {f64T, f64T}, BuiltinKind::Direct, "cxi_hypot");
        addBuiltin("log10", f64T, {f64T}, BuiltinKind::Direct, "cxi_log10");
        addBuiltin("log2", f64T, {f64T}, BuiltinKind::Direct, "cxi_log2");
        addBuiltin("exp", f64T, {f64T}, BuiltinKind::Direct, "cxi_exp");
        addBuiltin("mod", i64T, {i64T, i64T}, BuiltinKind::Direct, "cxi_mod_i64");
        addBuiltin("mod", f64T, {f64T, f64T}, BuiltinKind::Direct, "cxi_mod_f64");
        addBuiltin("sign", i64T, {i64T}, BuiltinKind::Direct, "cxi_sign_i64");
        addBuiltin("sign", f64T, {f64T}, BuiltinKind::Direct, "cxi_sign_f64");
        addBuiltin("lerp", f64T, {f64T, f64T, f64T}, BuiltinKind::Direct, "cxi_lerp");
        addBuiltin("is_nan", boolT, {f64T}, BuiltinKind::Direct, "cxi_is_nan");
        addBuiltin("is_inf", boolT, {f64T}, BuiltinKind::Direct, "cxi_is_inf");
        addBuiltinConst("pi", 3.14159265358979323846);
        addBuiltinConst("euler", 2.71828182845904523536);
        return true;
    }

    if (name == "text") {
        addBuiltin("upper", strT, {strT}, BuiltinKind::Direct, "cxi_str_upper");
        addBuiltin("lower", strT, {strT}, BuiltinKind::Direct, "cxi_str_lower");
        addBuiltin("trim", strT, {strT}, BuiltinKind::Direct, "cxi_str_trim");
        addBuiltin("contains", boolT, {strT, strT}, BuiltinKind::Direct, "cxi_str_contains");
        addBuiltin("starts", boolT, {strT, strT}, BuiltinKind::Direct, "cxi_str_starts");
        addBuiltin("ends", boolT, {strT, strT}, BuiltinKind::Direct, "cxi_str_ends");
        addBuiltin("replace", strT, {strT, strT, strT}, BuiltinKind::Direct, "cxi_str_replace");
        addBuiltin("split", strListT, {strT, strT}, BuiltinKind::Direct, "cxi_str_split");
        addBuiltin("join", strT, {strListT, strT}, BuiltinKind::Direct, "cxi_str_join");
        addBuiltin("find", i64T, {strT, strT}, BuiltinKind::Direct, "cxi_str_find");
        addBuiltin("slice", strT, {strT, i64T, i64T}, BuiltinKind::Direct, "cxi_str_slice");
        addBuiltin("insert", strT, {strT, i64T, strT}, BuiltinKind::Direct, "cxi_str_insert");
        addBuiltin("remove", strT, {strT, i64T, i64T}, BuiltinKind::Direct, "cxi_str_remove");
        addBuiltin("empty", boolT, {strT}, BuiltinKind::Direct, "cxi_str_empty");
        return true;
    }

    if (name == "array") {
        addBuiltin("push", voidT, {}, BuiltinKind::ListPush, "");
        addBuiltin("pop", voidT, {}, BuiltinKind::ListPop, "");
        addBuiltin("insert", voidT, {}, BuiltinKind::ListInsert, "");
        addBuiltin("remove", voidT, {}, BuiltinKind::ListRemove, "");
        addBuiltin("reverse", voidT, {}, BuiltinKind::ListReverse, "");
        addBuiltin("sort", voidT, {}, BuiltinKind::ListSort, "");
        addBuiltin("length", i64T, {}, BuiltinKind::Length, "");
        return true;
    }

    if (name == "file") {
        addBuiltin("read", strT, {strT}, BuiltinKind::Direct, "cxi_file_read");
        addBuiltin("write", voidT, {strT, strT}, BuiltinKind::Direct, "cxi_file_write");
        addBuiltin("append", voidT, {strT, strT}, BuiltinKind::Direct, "cxi_file_append");
        addBuiltin("exists", boolT, {strT}, BuiltinKind::Direct, "cxi_file_exists");
        addBuiltin("remove", voidT, {strT}, BuiltinKind::Direct, "cxi_file_remove");
        addBuiltin("rename", voidT, {strT, strT}, BuiltinKind::Direct, "cxi_file_rename");
        addBuiltin("size", i64T, {strT}, BuiltinKind::Direct, "cxi_file_size");
        addBuiltin("mkdir", voidT, {strT}, BuiltinKind::Direct, "cxi_file_mkdir");
        addBuiltin("list", strListT, {strT}, BuiltinKind::Direct, "cxi_file_list");
        addBuiltin("read_lines", strListT, {strT}, BuiltinKind::Direct, "cxi_file_read_lines");
        return true;
    }

    if (name == "time") {
        addBuiltin("now", i64T, {}, BuiltinKind::Direct, "cxi_time_now_ms");
        addBuiltin("now_s", f64T, {}, BuiltinKind::Direct, "cxi_time_now_s");
        addBuiltin("date", strT, {}, BuiltinKind::Direct, "cxi_time_date");
        addBuiltin("time", strT, {}, BuiltinKind::Direct, "cxi_time_time");
        addBuiltin("format", strT, {i64T}, BuiltinKind::Direct, "cxi_time_format");
        addBuiltin("sleep", voidT, {i64T}, BuiltinKind::Direct, "cxi_sleep_ms");
        return true;
    }

    if (name == "random") {
        addBuiltin("random", i64T, {i64T, i64T}, BuiltinKind::Direct, "cxi_random_int");
        addBuiltin("random_float", f64T, {}, BuiltinKind::Direct, "cxi_random_float");
        addBuiltin("random_float", f64T, {f64T, f64T}, BuiltinKind::Direct,
                   "cxi_random_float_range");
        addBuiltin("shuffle", voidT, {}, BuiltinKind::Shuffle, "");
        addBuiltin("choice", voidT, {}, BuiltinKind::Choice, "");
        return true;
    }

    if (name == "system") {
        addBuiltin("args", strListT, {}, BuiltinKind::Direct, "cxi_sys_args");
        addBuiltin("env", strT, {strT}, BuiltinKind::Direct, "cxi_sys_env");
        addBuiltin("cwd", strT, {}, BuiltinKind::Direct, "cxi_sys_cwd");
        addBuiltin("cpu_count", i64T, {}, BuiltinKind::Direct, "cxi_sys_cpu_count");
        addBuiltin("os", strT, {}, BuiltinKind::Direct, "cxi_sys_os");
        addBuiltin("exec", i32T, {strT}, BuiltinKind::Direct, "cxi_sys_exec");
        return true;
    }

    return false;
}

} // namespace cxi
