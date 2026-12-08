#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "compiler/support/source.h"
#include "compiler/types/type.h"

namespace cxi {

struct Block;
struct IRFunction;

enum class BinOp {
    Add, Sub, Mul, SDiv, UDiv, SRem, URem,
    FAdd, FSub, FMul, FDiv,
    And, Or, Xor, Shl, Shr,
    Eq, Ne, Lt, Le, Gt, Ge,
    FEq, FNe, FLt, FLe, FGt, FGe,
};

enum class UnOp { Neg, FNeg, Not, FNot };
enum class CastKind {
    Sext, Zext, Trunc, SiToFp, UiToFp, FpToSi, FpToUi, FpFp, ToBool, Bitcast,
};

enum class Op {
    Alloca, Load, Store, Bin, Un, Cast, Call, Ret, Br, CondBr,
    GetField, StackAddr, MemCpy, Null, Const, Copy, FuncAddr,
};

struct IRValue {
    enum class K { None, Temp, ConstInt, ConstFloat, ConstStr, Null };
    K k = K::None;
    int temp = -1;
    int64_t i = 0;
    double f = 0.0;
    std::string s;        // string literal bytes
    Type* type = nullptr;

    static IRValue none() { return IRValue(); }
    static IRValue tmp(int t, Type* ty) {
        IRValue v; v.k = K::Temp; v.temp = t; v.type = ty; return v;
    }
    static IRValue cint(int64_t v, Type* ty) {
        IRValue x; x.k = K::ConstInt; x.i = v; x.type = ty; return x;
    }
    static IRValue cfloat(double v, Type* ty) {
        IRValue x; x.k = K::ConstFloat; x.f = v; x.type = ty; return x;
    }
    static IRValue cstr(std::string v, Type* ty) {
        IRValue x; x.k = K::ConstStr; x.s = std::move(v); x.type = ty; return x;
    }
    static IRValue nullValue(Type* ty) {
        IRValue x; x.k = K::Null; x.type = ty; return x;
    }
    bool isNone() const { return k == K::None; }
    bool isConst() const {
        return k == K::ConstInt || k == K::ConstFloat || k == K::ConstStr ||
               k == K::Null;
    }
};

struct Inst {
    Op op = Op::Null;
    Type* type = nullptr;
    int dst = -1;
    IRValue a;
    IRValue b;
    std::vector<IRValue> args;  // call arguments
    BinOp bop = BinOp::Add;
    UnOp uop = UnOp::Neg;
    CastKind cast = CastKind::Bitcast;
    int64_t imm = 0;              // alloca size / element size
    std::string symbol;           // call target (empty + `a` set => indirect call); FuncAddr symbol
    Block* trueBlock = nullptr;   // cond br
    Block* falseBlock = nullptr;
    SourceLoc loc;

    Inst() = default;
    explicit Inst(Op o) : op(o) {}
};

struct Block {
    std::string label;
    std::vector<Inst> insts;
    bool terminated = false;
};

struct IRFunction {
    std::string name;
    std::string mangled;
    Type* ret = nullptr;
    std::vector<Type*> params;
    std::vector<std::unique_ptr<Block>> blocks;
    Block* entry = nullptr;
    int numTemps = 0;
    std::vector<int64_t> tempSizes;  // 0 => default 8 bytes
    std::vector<int> paramTemps;     // alloca temps holding parameters

    Block* newBlock(const std::string& hint);
    int newTemp(int64_t size = 0);
    int64_t tempSize(int t) const {
        if (t < 0 || t >= static_cast<int>(tempSizes.size())) return 8;
        return tempSizes[t] > 0 ? tempSizes[t] : 8;
    }
};

struct IRGlobal {
    std::string name;
    int64_t size = 8;
};

struct IRModule {
    std::vector<std::unique_ptr<IRFunction>> functions;
    std::vector<IRGlobal> globals;
};

const char* binOpName(BinOp op);
const char* unOpName(UnOp op);
const char* castName(CastKind k);
std::string valueToString(const IRValue& v);
std::string printFunction(const IRFunction& fn);
std::string printModule(const IRModule& mod);

} // namespace cxi
