#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "compiler/ast/ast.h"
#include "compiler/types/type.h"

namespace cxi {

struct IRFunction;

enum class BuiltinKind {
    Direct,
    Print,
    Println,
    StrOf,
    Length,
    ListPush,
    ListPop,
    ListInsert,
    ListRemove,
    ListClear,
    ListReverse,
    ListSort,
    Format,
    Shuffle,
    Choice,
    Poly,   // type-directed builtin handled by the analyzer (list/map/set helpers)
};

struct FnSig {
    std::string name;
    std::string mangled;
    Type* ret = nullptr;
    bool retKnown = true;
    std::vector<Type*> params;
    std::vector<std::string> paramNames;
    std::vector<Expr*> defaults;
    BlockStmt* body = nullptr;
    bool isBuiltin = false;
    BuiltinKind bkind = BuiltinKind::Direct;
    std::string symbol;      // runtime symbol for builtins
    IRFunction* ir = nullptr;
    SourceLoc loc;
    bool analyzed = false;
    bool inferring = false;
};

struct Symbol {
    enum class Kind { Var, Func, EnumConst, Value };
    Kind kind = Kind::Var;
    std::string name;
    Type* type = nullptr;
    bool isConst = false;
    int temp = -1;              // alloca temp for variables
    bool isGlobal = false;      // mutable module-level variable (lives in .bss)
    std::string globalSym;
    bool hasValue = false;
    int64_t intValue = 0;
    double floatValue = 0.0;
    std::string strValue;
    bool boolValue = false;
    std::vector<FnSig*> overloads;
    EnumDef* enumDef = nullptr;
};

struct Scope {
    Scope* parent = nullptr;
    std::unordered_map<std::string, Symbol*> symbols;

    Symbol* findLocal(const std::string& name) {
        auto it = symbols.find(name);
        return it == symbols.end() ? nullptr : it->second;
    }
    Symbol* find(const std::string& name) {
        for (Scope* s = this; s; s = s->parent) {
            auto it = s->symbols.find(name);
            if (it != s->symbols.end()) return it->second;
        }
        return nullptr;
    }
};

} // namespace cxi
