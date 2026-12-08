#include "compiler/ir/ir.h"

#include <sstream>

namespace cxi {

Block* IRFunction::newBlock(const std::string& hint) {
    auto b = std::make_unique<Block>();
    b->label = hint + std::to_string(blocks.size());
    Block* raw = b.get();
    blocks.push_back(std::move(b));
    return raw;
}

int IRFunction::newTemp(int64_t size) {
    int t = numTemps++;
    if (static_cast<size_t>(t) >= tempSizes.size()) tempSizes.resize(t + 1, 0);
    tempSizes[t] = size;
    return t;
}

const char* binOpName(BinOp op) {
    switch (op) {
        case BinOp::Add: return "add";
        case BinOp::Sub: return "sub";
        case BinOp::Mul: return "mul";
        case BinOp::SDiv: return "sdiv";
        case BinOp::UDiv: return "udiv";
        case BinOp::SRem: return "srem";
        case BinOp::URem: return "urem";
        case BinOp::FAdd: return "fadd";
        case BinOp::FSub: return "fsub";
        case BinOp::FMul: return "fmul";
        case BinOp::FDiv: return "fdiv";
        case BinOp::And: return "and";
        case BinOp::Or: return "or";
        case BinOp::Xor: return "xor";
        case BinOp::Shl: return "shl";
        case BinOp::Shr: return "shr";
        case BinOp::Eq: return "eq";
        case BinOp::Ne: return "ne";
        case BinOp::Lt: return "lt";
        case BinOp::Le: return "le";
        case BinOp::Gt: return "gt";
        case BinOp::Ge: return "ge";
        case BinOp::FEq: return "feq";
        case BinOp::FNe: return "fne";
        case BinOp::FLt: return "flt";
        case BinOp::FLe: return "fle";
        case BinOp::FGt: return "fgt";
        case BinOp::FGe: return "fge";
    }
    return "?";
}

const char* unOpName(UnOp op) {
    switch (op) {
        case UnOp::Neg: return "neg";
        case UnOp::FNeg: return "fneg";
        case UnOp::Not: return "not";
        case UnOp::FNot: return "fnot";
    }
    return "?";
}

const char* castName(CastKind k) {
    switch (k) {
        case CastKind::Sext: return "sext";
        case CastKind::Zext: return "zext";
        case CastKind::Trunc: return "trunc";
        case CastKind::SiToFp: return "sitofp";
        case CastKind::UiToFp: return "uitofp";
        case CastKind::FpToSi: return "fptosi";
        case CastKind::FpToUi: return "fptoui";
        case CastKind::FpFp: return "fpfp";
        case CastKind::ToBool: return "tobool";
        case CastKind::Bitcast: return "bitcast";
    }
    return "?";
}

std::string valueToString(const IRValue& v) {
    switch (v.k) {
        case IRValue::K::None: return "<none>";
        case IRValue::K::Temp: return "%t" + std::to_string(v.temp);
        case IRValue::K::ConstInt: return std::to_string(v.i);
        case IRValue::K::ConstFloat: {
            std::ostringstream os;
            os << v.f;
            return os.str();
        }
        case IRValue::K::ConstStr: return "\"" + v.s + "\"";
        case IRValue::K::Null: return "null";
    }
    return "?";
}

namespace {

void printInst(std::ostringstream& os, const Inst& in) {
    auto dst = [&](const std::string& s) {
        if (in.dst >= 0) os << "%" << in.dst << " = ";
        os << s;
    };
    switch (in.op) {
        case Op::Alloca:
            dst("alloca " + std::string(in.type ? in.type->toString().c_str() : "?") +
                ", " + std::to_string(in.imm));
            break;
        case Op::Load:
            dst("load " + valueToString(in.a));
            break;
        case Op::Store:
            os << "store " << valueToString(in.b) << " -> " << valueToString(in.a);
            break;
        case Op::Bin:
            dst(std::string(binOpName(in.bop)) + " " + valueToString(in.a) + ", " +
                valueToString(in.b));
            break;
        case Op::Un:
            dst(std::string(unOpName(in.uop)) + " " + valueToString(in.a));
            break;
        case Op::Cast:
            dst(std::string(castName(in.cast)) + " " + valueToString(in.a) + " to " +
                (in.type ? in.type->toString() : "?"));
            break;
        case Op::Call: {
            std::string args;
            for (size_t i = 0; i < in.args.size(); ++i) {
                if (i) args += ", ";
                args += valueToString(in.args[i]);
            }
            if (in.symbol.empty()) dst("call *" + valueToString(in.a) + "(" + args + ")");
            else dst("call " + in.symbol + "(" + args + ")");
            break;
        }
        case Op::Ret:
            if (in.a.isNone()) os << "ret";
            else os << "ret " << valueToString(in.a);
            break;
        case Op::Br:
            os << "br " << (in.trueBlock ? in.trueBlock->label : "?");
            break;
        case Op::CondBr:
            os << "condbr " << valueToString(in.a) << ", "
               << (in.trueBlock ? in.trueBlock->label : "?") << ", "
               << (in.falseBlock ? in.falseBlock->label : "?");
            break;
        case Op::GetField:
            dst("getfield " + valueToString(in.a) + ", " + std::to_string(in.imm));
            break;
        case Op::StackAddr:
            dst("stackaddr " + valueToString(in.a));
            break;
        case Op::MemCpy:
            os << "memcpy " << valueToString(in.a) << ", " << valueToString(in.b)
               << ", " << std::to_string(in.imm);
            break;
        case Op::Null:
            dst("null");
            break;
        case Op::Const:
            dst("const " + valueToString(in.a));
            break;
        case Op::Copy:
            dst("copy " + valueToString(in.a));
            break;
        case Op::FuncAddr:
            dst("funcaddr " + in.symbol);
            break;
    }
}

} // namespace

std::string printFunction(const IRFunction& fn) {
    std::ostringstream os;
    os << "fn " << fn.mangled << "(";
    for (size_t i = 0; i < fn.params.size(); ++i) {
        if (i) os << ", ";
        os << "%" << i << ": " << (fn.params[i] ? fn.params[i]->toString() : "?");
    }
    os << ")";
    if (fn.ret && !fn.ret->isVoid()) os << " -> " << fn.ret->toString();
    os << " {\n";
    for (const auto& b : fn.blocks) {
        os << b->label << ":\n";
        for (const auto& in : b->insts) {
            os << "  ";
            printInst(os, in);
            os << "\n";
        }
        if (!b->terminated) os << "  <no terminator>\n";
    }
    os << "}\n";
    return os.str();
}

std::string printModule(const IRModule& mod) {
    std::ostringstream os;
    for (const auto& f : mod.functions) os << printFunction(*f) << "\n";
    return os.str();
}

} // namespace cxi
