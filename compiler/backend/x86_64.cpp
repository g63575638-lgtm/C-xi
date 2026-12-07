#include "compiler/backend/x86_64.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace cxi {

namespace {

const char* reg64[] = {"rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11"};
const char* argRegs[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
const char* reg32[] = {"eax", "ecx", "edx", "esi", "edi", "r8d", "r9d", "r10d", "r11d"};
const char* reg16[] = {"ax", "cx", "dx", "si", "di", "r8w", "r9w", "r10w", "r11w"};
const char* reg8[] = {"al", "cl", "dl", "sil", "dil", "r8b", "r9b", "r10b", "r11b"};

int regIndex(const std::string& reg) {
    std::string r = reg;
    if (!r.empty() && r[0] == '%') r = r.substr(1);
    for (int i = 0; i < 9; ++i)
        if (r == reg64[i]) return i;
    return 0;
}

std::string reg32Of(const std::string& reg) { return reg32[regIndex(reg)]; }
std::string reg16Of(const std::string& reg) { return reg16[regIndex(reg)]; }
std::string reg8Of(const std::string& reg) { return reg8[regIndex(reg)]; }

int64_t alignTo(int64_t v, int64_t a) {
    return (v + a - 1) / a * a;
}

} // namespace

bool X86Backend::compile(IRModule& module, const std::string& outputPath,
                         std::string& error) {
    module_ = &module;
    out_.str("");
    out_.clear();
    labelCounter_ = 0;
    strCounter_ = 0;
    floatCounter_ = 0;
    strings_.clear();
    floats_.clear();

    // Collect string literals so the rodata section is stable.
    for (auto& fn : module.functions) {
        for (auto& block : fn->blocks) {
            for (auto& inst : block->insts) {
                auto scan = [&](const IRValue& v) {
                    if (v.k == IRValue::K::ConstStr) stringLabel(v.s);
                    if (v.k == IRValue::K::ConstFloat) floatLabel(v.f);
                };
                scan(inst.a);
                scan(inst.b);
                for (auto& arg : inst.args) scan(arg);
            }
        }
    }

    out_ << "\t.text\n";
    for (auto& fn : module.functions) emitFunction(*fn);

    // Entry point wrapper.
    IRFunction* mainFn = nullptr;
    for (auto& fn : module.functions) {
        if (fn->name == "main") { mainFn = fn.get(); break; }
    }
    out_ << "\t.globl main\n";
    out_ << "main:\n";
    out_ << "\tpush %rbp\n";
    out_ << "\tmov %rsp, %rbp\n";
    out_ << "\tmovl %edi, g_cxi_argc(%rip)\n";
    out_ << "\tmovq %rsi, g_cxi_argv(%rip)\n";
    IRFunction* initFn = nullptr;
    for (auto& fn : module.functions) {
        if (fn->name == "__init_globals") { initFn = fn.get(); break; }
    }
    if (initFn) out_ << "\tcall " << initFn->mangled << "\n";
    if (mainFn) {
        out_ << "\tcall " << mainFn->mangled << "\n";
        if (mainFn->ret && mainFn->ret->isVoid()) out_ << "\txor %eax, %eax\n";
    } else {
        out_ << "\txor %eax, %eax\n";
    }
    out_ << "\tleave\n";
    out_ << "\tret\n";

    // Read-only data.
    if (!strings_.empty() || !floats_.empty()) {
        out_ << "\t.section .rodata\n";
        out_ << "\t.p2align 3\n";
        for (auto& [value, label] : strings_) {
            out_ << label << ":\n";
            out_ << "\t.quad " << value.size() << "\n";
            if (!value.empty()) {
                out_ << "\t.byte ";
                for (size_t i = 0; i < value.size(); ++i) {
                    if (i) out_ << ", ";
                    out_ << static_cast<int>(static_cast<unsigned char>(value[i]));
                }
                out_ << "\n";
            }
            out_ << "\t.byte 0\n";
        }
        for (auto& [bits, label] : floats_) {
            out_ << label << ":\n";
            out_ << "\t.quad " << bits << "\n";
        }
    }
    if (!module.globals.empty()) {
        out_ << "\t.bss\n\t.p2align 3\n";
        for (auto& g : module.globals) {
            out_ << g.name << ":\n\t.zero " << g.size << "\n";
        }
    }
    out_ << "\t.section .note.GNU-stack,\"\",@progbits\n";

    std::ofstream file(outputPath, std::ios::binary);
    if (!file) {
        error = "cannot write assembly file: " + outputPath;
        return false;
    }
    file << (darwin_ ? toDarwin(out_.str()) : out_.str());
    return true;
}

std::string X86Backend::tempRef(int temp) const {
    return "-" + std::to_string(8 * (static_cast<int64_t>(temp) + 1)) + "(%rbp)";
}

std::string X86Backend::allocaRef(const Inst* inst) const {
    auto it = layout_.allocaOffsets.find(inst);
    if (it == layout_.allocaOffsets.end()) return "-8(%rbp)";
    return std::to_string(it->second) + "(%rbp)";
}

std::string X86Backend::label(const std::string& hint) {
    return ".L" + hint + std::to_string(labelCounter_++);
}

std::string X86Backend::stringLabel(const std::string& value) {
    auto it = strings_.find(value);
    if (it != strings_.end()) return it->second;
    std::string l = ".LSTR" + std::to_string(strCounter_++);
    strings_[value] = l;
    return l;
}

std::string X86Backend::floatLabel(double value) {
    uint64_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    auto it = floats_.find(bits);
    if (it != floats_.end()) return it->second;
    std::string l = ".LC" + std::to_string(floatCounter_++);
    floats_[bits] = l;
    return l;
}

int64_t X86Backend::valueSize(Type* t) {
    if (!t) return 8;
    return std::max<int64_t>(1, t->storageSize());
}

bool X86Backend::isFloatType(Type* t) { return t && t->isFloat(); }

// ---------------------------------------------------------------------------
// Operand loading
// ---------------------------------------------------------------------------

void X86Backend::loadInt(const std::string& reg, const IRValue& v) {
    switch (v.k) {
        case IRValue::K::Temp:
            out_ << "\tmovq " << tempRef(v.temp) << ", " << reg << "\n";
            break;
        case IRValue::K::ConstInt:
            if (v.i == 0) out_ << "\txor " << reg << ", " << reg << "\n";
            else out_ << "\tmovabs $" << v.i << ", " << reg << "\n";
            break;
        case IRValue::K::ConstStr:
            out_ << "\tlea " << stringLabel(v.s) << "(%rip), " << reg << "\n";
            break;
        case IRValue::K::Null:
            out_ << "\txor " << reg << ", " << reg << "\n";
            break;
        default:
            break;
    }
}

void X86Backend::loadFloat(const std::string& xmm, const IRValue& v) {
    switch (v.k) {
        case IRValue::K::Temp:
            out_ << "\tmovsd " << tempRef(v.temp) << ", " << xmm << "\n";
            break;
        case IRValue::K::ConstFloat:
            out_ << "\tmovsd " << floatLabel(v.f) << "(%rip), " << xmm << "\n";
            break;
        default:
            break;
    }
}

void X86Backend::loadTyped(const std::string& reg, const IRValue& v, Type* type) {
    if (!type) {
        loadInt(reg, v);
        return;
    }
    if (type->isFloat()) {
        loadFloat("%xmm0", v);
        return;
    }
    if (v.k == IRValue::K::Temp) {
        int bits = type->isBool() ? 8 : (type->isInteger() ? type->bits : 64);
        bool sign = type->isSignedInt() || type->isChar();
        if (bits <= 8) {
            out_ << (sign ? "\tmovsbq " : "\tmovzbq ") << tempRef(v.temp) << ", " << reg
                << "\n";
        } else if (bits == 16) {
            out_ << (sign ? "\tmovswq " : "\tmovzwq ") << tempRef(v.temp) << ", " << reg
                << "\n";
        } else if (bits == 32) {
            if (sign) out_ << "\tmovslq " << tempRef(v.temp) << ", " << reg << "\n";
            else out_ << "\tmovl " << tempRef(v.temp) << ", " << reg32Of(reg) << "\n";
        } else {
            out_ << "\tmovq " << tempRef(v.temp) << ", " << reg << "\n";
        }
        return;
    }
    loadInt(reg, v);
}

void X86Backend::storeTyped(const std::string& addrReg, const std::string& valueReg,
                            Type* type) {
    int64_t size = valueSize(type);
    if (type && type->isFloat()) {
        out_ << "\tmovsd " << addrReg << ", " << valueReg << "\n";
        return;
    }
    if (size == 1) out_ << "\tmovb %" << reg8Of(valueReg) << ", " << addrReg << "\n";
    else if (size == 2) out_ << "\tmovw %" << reg16Of(valueReg) << ", " << addrReg << "\n";
    else if (size == 4) out_ << "\tmovl %" << reg32Of(valueReg) << ", " << addrReg << "\n";
    else out_ << "\tmovq " << valueReg << ", " << addrReg << "\n";
}

// ---------------------------------------------------------------------------
// Functions
// ---------------------------------------------------------------------------

void X86Backend::emitFunction(IRFunction& fn) {
    fn_ = &fn;
    layout_ = FunctionLayout();

    // Frame layout: temp slots first, then alloca storage.
    int64_t base = 8 * static_cast<int64_t>(fn.numTemps);
    for (auto& block : fn.blocks) {
        for (auto& inst : block->insts) {
            if (inst.op == Op::Alloca) {
                int64_t size = alignTo(std::max<int64_t>(8, inst.imm), 8);
                base += size;
                layout_.allocaOffsets[&inst] = -base;
            }
        }
    }
    layout_.frameSize = alignTo(base, 16);

    // Parameter storage offsets: the alloca that carries each parameter (a parameter that is
    // never used may have lost its alloca to dead-code elimination).
    std::vector<bool> paramHasSlot(fn.paramTemps.size(), false);
    layout_.paramOffsets.assign(fn.paramTemps.size(), 0);
    for (auto& inst : fn.entry->insts) {
        if (inst.op != Op::Alloca) break;
        for (size_t pi = 0; pi < fn.paramTemps.size(); ++pi) {
            if (inst.dst == fn.paramTemps[pi]) {
                auto it = layout_.allocaOffsets.find(&inst);
                if (it != layout_.allocaOffsets.end()) {
                    layout_.paramOffsets[pi] = it->second;
                    paramHasSlot[pi] = true;
                }
            }
        }
    }

    out_ << "\n";
    out_ << ".globl " << fn.mangled << "\n";
    out_ << fn.mangled << ":\n";
    out_ << "\tpush %rbp\n";
    out_ << "\tmov %rsp, %rbp\n";
    out_ << "\tsub $" << layout_.frameSize << ", %rsp\n";

    // Spill incoming arguments into their alloca storage.
    int intArg = 0;
    int floatArg = 0;
    int stackArg = 0;
    for (size_t i = 0; i < fn.params.size(); ++i) {
        Type* t = fn.params[i];
        // An unused parameter may have lost its alloca to dead-code elimination:
        // consume the argument register but do not spill it.
        bool hasSlot = i < paramHasSlot.size() && paramHasSlot[i];
        int64_t off = hasSlot ? layout_.paramOffsets[i] : 0;
        if (t && t->isFloat()) {
            if (floatArg < 8) {
                if (hasSlot) out_ << "\tmovsd %xmm" << floatArg << ", " << off << "(%rbp)\n";
                ++floatArg;
            } else {
                if (hasSlot) {
                    out_ << "\tmovsd " << (16 + 8 * stackArg) << "(%rbp), %xmm0\n";
                    out_ << "\tmovsd %xmm0, " << off << "(%rbp)\n";
                }
                ++stackArg;
            }
        } else {
            if (intArg < 6) {
                if (hasSlot) out_ << "\tmovq %" << argRegs[intArg] << ", " << off << "(%rbp)\n";
                ++intArg;
            } else {
                if (hasSlot) {
                    out_ << "\tmovq " << (16 + 8 * stackArg) << "(%rbp), %rax\n";
                    out_ << "\tmovq %rax, " << off << "(%rbp)\n";
                }
                ++stackArg;
            }
        }
    }

    // Materialize alloca addresses.
    for (auto& block : fn.blocks) {
        for (auto& inst : block->insts) {
            if (inst.op == Op::Alloca && inst.dst >= 0) {
                out_ << "\tlea " << allocaRef(&inst) << ", %rax\n";
                out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
            }
        }
    }

    // Assign block labels.
    blockLabels_.clear();
    for (size_t i = 0; i < fn.blocks.size(); ++i)
        blockLabels_[fn.blocks[i].get()] = ".LB" + std::to_string(i) + "_" + fn.mangled;

    for (size_t i = 0; i < fn.blocks.size(); ++i) {
        out_ << blockLabels_[fn.blocks[i].get()] << ":\n";
        for (auto& inst : fn.blocks[i]->insts) emitInst(inst);
    }

    out_ << "\tleave\n";
    out_ << "\tret\n";
}

void X86Backend::emitPrologue() {}

void X86Backend::emitBlock(Block& block) { (void)block; }

// ---------------------------------------------------------------------------
// Instructions
// ---------------------------------------------------------------------------

void X86Backend::emitInst(Inst& inst) {
    switch (inst.op) {
        case Op::Alloca:
            // Address materialization happens in the prologue.
            break;
        case Op::Load: emitLoad(inst); break;
        case Op::Store: emitStore(inst); break;
        case Op::Bin: emitBin(inst); break;
        case Op::Un: emitUn(inst); break;
        case Op::Cast: emitCast(inst); break;
        case Op::Call: emitCall(inst); break;
        case Op::Ret:
        case Op::Br:
        case Op::CondBr: emitTerminator(inst); break;
        case Op::GetField: emitGetField(inst); break;
        case Op::StackAddr: {
            if (inst.dst >= 0 && !inst.a.isNone()) {
                out_ << "\tlea " << tempRef(inst.a.temp) << ", %rax\n";
                out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
            }
            break;
        }
        case Op::MemCpy: emitMemcpy(inst); break;
        case Op::Const:
            if (inst.dst >= 0) {
                if (inst.a.type && inst.a.type->isFloat()) {
                    loadFloat("%xmm0", inst.a);
                    out_ << "\tmovsd %xmm0, " << tempRef(inst.dst) << "\n";
                } else {
                    loadInt("%rax", inst.a);
                    out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
                }
            }
            break;
        case Op::Copy:
            if (inst.dst >= 0) {
                if (inst.a.type && inst.a.type->isFloat()) {
                    loadFloat("%xmm0", inst.a);
                    out_ << "\tmovsd %xmm0, " << tempRef(inst.dst) << "\n";
                } else {
                    loadTyped("%rax", inst.a, inst.a.type);
                    out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
                }
            }
            break;
        case Op::FuncAddr:
            if (inst.dst >= 0) {
                out_ << "\tlea " << inst.symbol << "(%rip), %rax\n";
                out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
            }
            break;
        case Op::Null:
            if (inst.dst >= 0) {
                out_ << "\txor %eax, %eax\n";
                out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
            }
            break;
    }
}

void X86Backend::emitLoad(Inst& inst) {
    if (inst.dst < 0) return;
    loadTyped("%rax", inst.a, inst.a.type);
    if (inst.type && inst.type->isFloat()) {
        out_ << "\tmovsd (%rax), %xmm0\n";
        out_ << "\tmovsd %xmm0, " << tempRef(inst.dst) << "\n";
        return;
    }
    int64_t size = valueSize(inst.type);
    bool sign = inst.type && (inst.type->isSignedInt() || inst.type->isChar());
    if (size == 1) {
        out_ << (sign ? "\tmovsbq (%rax), %rax\n" : "\tmovzbq (%rax), %rax\n");
    } else if (size == 2) {
        out_ << (sign ? "\tmovswq (%rax), %rax\n" : "\tmovzwq (%rax), %rax\n");
    } else if (size == 4) {
        if (sign) out_ << "\tmovslq (%rax), %rax\n";
        else out_ << "\tmovl (%rax), %eax\n";
    } else {
        out_ << "\tmovq (%rax), %rax\n";
    }
    out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
}

void X86Backend::emitStore(Inst& inst) {
    loadTyped("%rax", inst.a, inst.a.type);
    if (inst.type && inst.type->isFloat()) {
        loadFloat("%xmm0", inst.b);
        out_ << "\tmovsd %xmm0, (%rax)\n";
        return;
    }
    loadTyped("%rcx", inst.b, inst.b.type);
    storeTyped("(%rax)", "%rcx", inst.b.type);
}

void X86Backend::emitBin(Inst& inst) {
    if (inst.dst < 0) return;
    // Float operations are recognised by the operator: a comparison has type bool, not f64.
    bool isFloat = false;
    switch (inst.bop) {
        case BinOp::FAdd: case BinOp::FSub: case BinOp::FMul: case BinOp::FDiv:
        case BinOp::FEq: case BinOp::FNe: case BinOp::FLt: case BinOp::FLe: case BinOp::FGt: case BinOp::FGe:
            isFloat = true; break;
        default: break;
    }

    if (isFloat) {
        loadFloat("%xmm0", inst.a);
        loadFloat("%xmm1", inst.b);
        switch (inst.bop) {
            case BinOp::FAdd: out_ << "\taddsd %xmm1, %xmm0\n"; break;
            case BinOp::FSub: out_ << "\tsubsd %xmm1, %xmm0\n"; break;
            case BinOp::FMul: out_ << "\tmulsd %xmm1, %xmm0\n"; break;
            case BinOp::FDiv: out_ << "\tdivsd %xmm1, %xmm0\n"; break;
            case BinOp::FEq:
                out_ << "\tucomisd %xmm1, %xmm0\n";
                out_ << "\tsete %al\n";
                out_ << "\tsetnp %cl\n";
                out_ << "\tand %cl, %al\n";
                out_ << "\tmovzbl %al, %eax\n";
                goto storeIntResult;
            case BinOp::FNe:
                out_ << "\tucomisd %xmm1, %xmm0\n";
                out_ << "\tsetne %al\n";
                out_ << "\tsetp %cl\n";
                out_ << "\tor %cl, %al\n";
                out_ << "\tmovzbl %al, %eax\n";
                goto storeIntResult;
            case BinOp::FLt:
                out_ << "\tucomisd %xmm1, %xmm0\n";
                out_ << "\tsetb %al\n";
                out_ << "\tsetnp %cl\n";
                out_ << "\tand %cl, %al\n";
                out_ << "\tmovzbl %al, %eax\n";
                goto storeIntResult;
            case BinOp::FLe:
                out_ << "\tucomisd %xmm1, %xmm0\n";
                out_ << "\tsetbe %al\n";
                out_ << "\tsetnp %cl\n";
                out_ << "\tand %cl, %al\n";
                out_ << "\tmovzbl %al, %eax\n";
                goto storeIntResult;
            case BinOp::FGt:
                out_ << "\tucomisd %xmm1, %xmm0\n";
                out_ << "\tseta %al\n";
                out_ << "\tsetnp %cl\n";
                out_ << "\tand %cl, %al\n";
                out_ << "\tmovzbl %al, %eax\n";
                goto storeIntResult;
            case BinOp::FGe:
                out_ << "\tucomisd %xmm1, %xmm0\n";
                out_ << "\tsetae %al\n";
                out_ << "\tsetnp %cl\n";
                out_ << "\tand %cl, %al\n";
                out_ << "\tmovzbl %al, %eax\n";
                goto storeIntResult;
            default:
                break;
        }
        out_ << "\tmovsd %xmm0, " << tempRef(inst.dst) << "\n";
        return;
    }

    loadTyped("%rax", inst.a, inst.a.type);
    loadTyped("%rcx", inst.b, inst.b.type);

    switch (inst.bop) {
        case BinOp::Add: out_ << "\tadd %rcx, %rax\n"; break;
        case BinOp::Sub: out_ << "\tsub %rcx, %rax\n"; break;
        case BinOp::Mul: out_ << "\timul %rcx, %rax\n"; break;
        case BinOp::SDiv:
        case BinOp::SRem:
        case BinOp::UDiv:
        case BinOp::URem: {
            std::string ok = label("div_ok");
            out_ << "\ttest %rcx, %rcx\n";
            out_ << "\tjne " << ok << "\n";
            out_ << "\tcall cxi_raise_divzero@PLT\n";
            out_ << ok << ":\n";
            bool isSigned = inst.bop == BinOp::SDiv || inst.bop == BinOp::SRem;
            if (isSigned) out_ << "\tcqo\n";
            else out_ << "\txor %edx, %edx\n";
            out_ << (isSigned ? "\tidiv %rcx\n" : "\tdiv %rcx\n");
            if (inst.bop == BinOp::SRem || inst.bop == BinOp::URem)
                out_ << "\tmov %rdx, %rax\n";
            break;
        }
        case BinOp::And: out_ << "\tand %rcx, %rax\n"; break;
        case BinOp::Or: out_ << "\tor %rcx, %rax\n"; break;
        case BinOp::Xor: out_ << "\txor %rcx, %rax\n"; break;
        case BinOp::Shl: out_ << "\tshl %cl, %rax\n"; break;
        case BinOp::Shr: out_ << "\tshr %cl, %rax\n"; break;
        case BinOp::Eq:
        case BinOp::Ne:
        case BinOp::Lt:
        case BinOp::Le:
        case BinOp::Gt:
        case BinOp::Ge: {
            out_ << "\tcmp %rcx, %rax\n";
            const char* cc = "e";
            switch (inst.bop) {
                case BinOp::Eq: cc = "e"; break;
                case BinOp::Ne: cc = "ne"; break;
                case BinOp::Lt: cc = "l"; break;
                case BinOp::Le: cc = "le"; break;
                case BinOp::Gt: cc = "g"; break;
                case BinOp::Ge: cc = "ge"; break;
                default: break;
            }
            out_ << "\tset" << cc << " %al\n";
            out_ << "\tmovzbl %al, %eax\n";
            break;
        }
        default:
            break;
    }

storeIntResult:
    out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
}

void X86Backend::emitUn(Inst& inst) {
    if (inst.dst < 0) return;
    if (inst.uop == UnOp::FNeg) {
        loadFloat("%xmm0", inst.a);
        out_ << "\tmovsd " << floatLabel(-0.0) << "(%rip), %xmm1\n";
        out_ << "\txorpd %xmm1, %xmm0\n";
        out_ << "\tmovsd %xmm0, " << tempRef(inst.dst) << "\n";
        return;
    }
    loadTyped("%rax", inst.a, inst.a.type);
    if (inst.uop == UnOp::Neg) out_ << "\tneg %rax\n";
    else if (inst.uop == UnOp::Not) out_ << "\txor $1, %rax\n";
    out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
}

void X86Backend::emitCast(Inst& inst) {
    if (inst.dst < 0) return;
    Type* from = inst.a.type;
    Type* to = inst.type;

    if (to && to->isFloat()) {
        if (from && from->isFloat()) {
            loadFloat("%xmm0", inst.a);
            if (inst.cast == CastKind::FpFp) {
                out_ << "\tcvtsd2ss %xmm0, %xmm0\n";
                out_ << "\tcvtss2sd %xmm0, %xmm0\n";
            }
        } else {
            loadTyped("%rax", inst.a, from);
            out_ << "\tcvtsi2sd %rax, %xmm0\n";
        }
        out_ << "\tmovsd %xmm0, " << tempRef(inst.dst) << "\n";
        return;
    }

    if (from && from->isFloat()) {
        loadFloat("%xmm0", inst.a);
        out_ << "\tcvttsd2siq %xmm0, %rax\n";
        out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
        return;
    }

    loadTyped("%rax", inst.a, from);
    if (inst.cast == CastKind::Trunc && to && to->isInteger()) {
        if (to->bits == 8) {
            out_ << (to->isSigned ? "\tmovsbq %al, %rax\n" : "\tmovzbq %al, %rax\n");
        } else if (to->bits == 16) {
            out_ << (to->isSigned ? "\tmovswq %ax, %rax\n" : "\tmovzwq %ax, %rax\n");
        } else if (to->bits == 32) {
            out_ << (to->isSigned ? "\tmovslq %eax, %rax\n" : "\tmovl %eax, %eax\n");
        }
    }
    out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
}

void X86Backend::emitCall(Inst& inst) {
    int intArg = 0;
    int floatArg = 0;
    int stackArg = 0;
    std::vector<bool> onStack(inst.args.size(), false);
    for (size_t i = 0; i < inst.args.size(); ++i) {
        Type* t = inst.args[i].type;
        if (t && t->isFloat()) {
            if (floatArg < 8) ++floatArg;
            else { onStack[i] = true; ++stackArg; }
        } else {
            if (intArg < 6) ++intArg;
            else { onStack[i] = true; ++stackArg; }
        }
    }

    // System V requires a 16-byte aligned stack at the call instruction.
    bool pad = (stackArg % 2) != 0;
    if (pad) out_ << "\tsub $8, %rsp\n";

    // Push stack arguments in reverse order.
    for (size_t i = inst.args.size(); i-- > 0;) {
        if (!onStack[i]) continue;
        Type* t = inst.args[i].type;
        if (t && t->isFloat()) {
            loadFloat("%xmm0", inst.args[i]);
            out_ << "\tsub $8, %rsp\n";
            out_ << "\tmovsd %xmm0, (%rsp)\n";
        } else {
            loadTyped("%rax", inst.args[i], t);
            out_ << "\tpush %rax\n";
        }
    }

    intArg = 0;
    floatArg = 0;
    for (size_t i = 0; i < inst.args.size(); ++i) {
        if (onStack[i]) continue;
        Type* t = inst.args[i].type;
        if (t && t->isFloat()) {
            loadFloat("%xmm" + std::to_string(floatArg), inst.args[i]);
            ++floatArg;
        } else {
            loadTyped(std::string("%") + argRegs[intArg], inst.args[i], t);
            ++intArg;
        }
    }

    if (inst.symbol.empty()) {
        // Indirect call through a function value.
        loadInt("%r11", inst.a);
        out_ << "\tcall *%r11\n";
    } else {
        out_ << "\tcall " << inst.symbol << "@PLT\n";
    }
    int cleanup = 8 * stackArg + (pad ? 8 : 0);
    if (cleanup > 0) out_ << "\tadd $" << cleanup << ", %rsp\n";

    if (inst.dst >= 0) {
        if (inst.type && inst.type->isFloat())
            out_ << "\tmovsd %xmm0, " << tempRef(inst.dst) << "\n";
        else
            out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
    }
}

void X86Backend::emitGetField(Inst& inst) {
    if (inst.dst < 0) return;
    loadTyped("%rax", inst.a, inst.a.type);
    if (inst.imm != 0) out_ << "\tadd $" << inst.imm << ", %rax\n";
    out_ << "\tmovq %rax, " << tempRef(inst.dst) << "\n";
}

void X86Backend::emitMemcpy(Inst& inst) {
    loadTyped("%rdi", inst.a, inst.a.type);
    loadTyped("%rsi", inst.b, inst.b.type);
    out_ << "\tmov $" << inst.imm << ", %rdx\n";
    out_ << "\tcall cxi_memcpy@PLT\n";
}

void X86Backend::emitTerminator(Inst& inst) {
    switch (inst.op) {
        case Op::Ret:
            if (!inst.a.isNone()) {
                if (inst.a.type && inst.a.type->isFloat()) loadFloat("%xmm0", inst.a);
                else loadTyped("%rax", inst.a, inst.a.type);
            }
            out_ << "\tleave\n";
            out_ << "\tret\n";
            break;
        case Op::Br:
            out_ << "\tjmp " << blockLabels_[inst.trueBlock] << "\n";
            break;
        case Op::CondBr:
            loadTyped("%rax", inst.a, inst.a.type);
            out_ << "\ttest %rax, %rax\n";
            out_ << "\tjne " << blockLabels_[inst.trueBlock] << "\n";
            out_ << "\tjmp " << blockLabels_[inst.falseBlock] << "\n";
            break;
        default:
            break;
    }
}

} // namespace cxi

namespace cxi {

// Converts the ELF-flavoured assembly into Mach-O flavoured assembly: leading underscores on global
// symbols, no @PLT, Mach-O section names, no ELF-only directives. The calling convention (System V
// AMD64) is the same on macOS, so the instructions stay unchanged.
std::string X86Backend::toDarwin(const std::string& in) const {
    // 1. Collect global symbols: everything called directly, taken by address, or defined as global.
    std::set<std::string> globals = {"main", "g_cxi_argc", "g_cxi_argv"};
    std::istringstream scan(in);
    std::string line;
    static const std::regex callRe(R"(^\s*call\s+([A-Za-z_][A-Za-z0-9_.$]*)(@PLT)?\s*$)");
    static const std::regex leaRe(R"(^\s*lea\s+([A-Za-z_][A-Za-z0-9_.$]*)\(%rip\))");
    static const std::regex globlRe(R"(^\s*\.globl\s+([A-Za-z_][A-Za-z0-9_.$]*))");
    static const std::regex labelRe(R"(^([A-Za-z_][A-Za-z0-9_$]*):)");
    std::smatch m;
    while (std::getline(scan, line)) {
        if (std::regex_search(line, m, callRe)) globals.insert(m[1]);
        else if (std::regex_search(line, m, leaRe)) { if (m[1].str().compare(0, 2, ".L") != 0) globals.insert(m[1]); }
        else if (std::regex_search(line, m, globlRe)) globals.insert(m[1]);
        else if (std::regex_search(line, m, labelRe)) { if (line.compare(0, 2, ".L") != 0) globals.insert(m[1]); }
    }
    // 2. Rewrite.
    static const std::regex identRe(R"((^|[^A-Za-z0-9_.$%@])([A-Za-z_][A-Za-z0-9_$]*))");
    std::istringstream src(in);
    std::ostringstream out;
    bool inBss = false;
    while (std::getline(src, line)) {
        if (line.find(".note.GNU-stack") != std::string::npos) continue;
        if (line == "\t.section .rodata") { out << "\t.section __TEXT,__const\n"; inBss = false; continue; }
        if (line == "\t.bss") { out << "\t.data\n"; inBss = true; continue; }
        if (line.find("@PLT") != std::string::npos) {
            size_t at = line.find("@PLT");
            line.erase(at, 4);
        }
        if (!line.empty() && line[0] != '\t' && line.compare(0, 6, ".globl") != 0) {
            // A label line: "name:".
        }
        // Prefix global identifiers (operands and labels, but not mnemonics: those follow a tab).
        std::string res;
        size_t pos = 0;
        std::string rest = line;
        std::string head;
        // Keep the leading mnemonic / directive untouched.
        if (!rest.empty() && (rest[0] == '\t' || rest.compare(0, 6, ".globl") == 0)) {
            size_t i = rest.find_first_of(" \t", rest[0] == '\t' ? 1 : 0);
            if (i == std::string::npos) { out << rest << "\n"; continue; }
            head = rest.substr(0, i);
            rest = rest.substr(i);
        }
        (void)pos; (void)inBss;
        std::string outLine;
        auto begin = std::sregex_iterator(rest.begin(), rest.end(), identRe);
        size_t last = 0;
        for (auto it = begin; it != std::sregex_iterator(); ++it) {
            const std::smatch& mm = *it;
            std::string id = mm[2];
            size_t idPos = static_cast<size_t>(mm.position(2));
            outLine += rest.substr(last, idPos - last);
            outLine += globals.count(id) ? "_" + id : id;
            last = idPos + id.size();
        }
        outLine += rest.substr(last);
        // ".L..." local labels become "L..." (the Mach-O private-label prefix).
        static const std::regex localRe(R"(\.L([A-Za-z0-9_]))");
        outLine = std::regex_replace(outLine, localRe, "L$1");
        out << head << outLine << "\n";
    }
    return out.str();
}

} // namespace cxi
