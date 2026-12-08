#include "compiler/optimizer/optimizer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <string>

namespace cxi {

bool Optimizer::isConstant(const IRValue& v) {
    return v.k == IRValue::K::ConstInt || v.k == IRValue::K::ConstFloat ||
           v.k == IRValue::K::ConstStr || v.k == IRValue::K::Null;
}

bool Optimizer::isPure(Op op) {
    switch (op) {
        case Op::Alloca:
        case Op::Load:
        case Op::Bin:
        case Op::Un:
        case Op::Cast:
        case Op::GetField:
        case Op::StackAddr:
        case Op::Null:
        case Op::Const:
        case Op::Copy:
        case Op::FuncAddr:
            return true;
        default:
            return false;
    }
}

void Optimizer::run(IRModule& module, int level) {
    if (level <= 0) return;
    if (level >= 2) {
        inlinePass(module);
        removeUnusedFunctions(module);
    }
    for (auto& fn : module.functions) optimizeFunction(*fn);
    if (level >= 2) {
        for (auto& fn : module.functions) optimizeFunction(*fn);
    }
}

void Optimizer::optimizeFunction(IRFunction& fn) {
    foldConstants(fn);
    localValueNumbering(fn);
    deadCodeElimination(fn);
    simplifyBranches(fn);
    removeUnreachableBlocks(fn);
    deadCodeElimination(fn);
}

// ---------------------------------------------------------------------------
// Constant folding
// ---------------------------------------------------------------------------

void Optimizer::foldConstants(IRFunction& fn) {
    for (auto& block : fn.blocks) {
        for (auto& inst : block->insts) {
            if (inst.op == Op::Bin && isConstant(inst.a) && isConstant(inst.b)) {
                bool numericInt = inst.a.k == IRValue::K::ConstInt &&
                                  inst.b.k == IRValue::K::ConstInt;
                bool numericFloat = (inst.a.k == IRValue::K::ConstFloat ||
                                     inst.a.k == IRValue::K::ConstInt) &&
                                    (inst.b.k == IRValue::K::ConstFloat ||
                                     inst.b.k == IRValue::K::ConstInt);
                if (numericInt) {
                    int64_t a = inst.a.i, b = inst.b.i;
                    uint64_t ua = static_cast<uint64_t>(a), ub = static_cast<uint64_t>(b);
                    int64_t r = 0;
                    bool ok = true;
                    switch (inst.bop) {
                        case BinOp::Add: r = static_cast<int64_t>(ua + ub); break;
                        case BinOp::Sub: r = static_cast<int64_t>(ua - ub); break;
                        case BinOp::Mul: r = static_cast<int64_t>(ua * ub); break;
                        case BinOp::SDiv: if (b == 0) ok = false; else r = a / b; break;
                        case BinOp::SRem: if (b == 0) ok = false; else r = a % b; break;
                        case BinOp::UDiv: if (b == 0) ok = false; else r = static_cast<int64_t>(ua / ub); break;
                        case BinOp::URem: if (b == 0) ok = false; else r = static_cast<int64_t>(ua % ub); break;
                        case BinOp::And: r = a & b; break;
                        case BinOp::Or: r = a | b; break;
                        case BinOp::Xor: r = a ^ b; break;
                        case BinOp::Shl: r = static_cast<int64_t>(ua << (ub & 63)); break;
                        case BinOp::Shr: r = static_cast<int64_t>(ua >> (ub & 63)); break;
                        case BinOp::Eq: r = (a == b); break;
                        case BinOp::Ne: r = (a != b); break;
                        case BinOp::Lt: r = (a < b); break;
                        case BinOp::Le: r = (a <= b); break;
                        case BinOp::Gt: r = (a > b); break;
                        case BinOp::Ge: r = (a >= b); break;
                        default: ok = false; break;
                    }
                    if (ok) {
                        inst.op = Op::Const;
                        inst.a = IRValue::cint(r, inst.type);
                        inst.b = IRValue::none();
                    }
                } else if (numericFloat) {
                    double a = inst.a.k == IRValue::K::ConstFloat ? inst.a.f
                                                                  : static_cast<double>(inst.a.i);
                    double b = inst.b.k == IRValue::K::ConstFloat ? inst.b.f
                                                                  : static_cast<double>(inst.b.i);
                    double r = 0;
                    bool ok = true;
                    switch (inst.bop) {
                        case BinOp::FAdd: r = a + b; break;
                        case BinOp::FSub: r = a - b; break;
                        case BinOp::FMul: r = a * b; break;
                        case BinOp::FDiv: r = a / b; break;
                        case BinOp::FEq: r = (a == b) ? 1 : 0; break;
                        case BinOp::FNe: r = (a != b) ? 1 : 0; break;
                        case BinOp::FLt: r = (a < b) ? 1 : 0; break;
                        case BinOp::FLe: r = (a <= b) ? 1 : 0; break;
                        case BinOp::FGt: r = (a > b) ? 1 : 0; break;
                        case BinOp::FGe: r = (a >= b) ? 1 : 0; break;
                        default: ok = false; break;
                    }
                    if (ok) {
                        if (inst.bop == BinOp::FAdd || inst.bop == BinOp::FSub ||
                            inst.bop == BinOp::FMul || inst.bop == BinOp::FDiv) {
                            inst.op = Op::Const;
                            inst.a = IRValue::cfloat(r, inst.type);
                            inst.b = IRValue::none();
                        } else {
                            inst.op = Op::Const;
                            inst.a = IRValue::cint(static_cast<int64_t>(r), inst.type);
                            inst.b = IRValue::none();
                        }
                    }
                }
            } else if (inst.op == Op::Un && isConstant(inst.a) &&
                       inst.a.k == IRValue::K::ConstInt) {
                int64_t v = inst.a.i;
                if (inst.uop == UnOp::Neg) {
                    inst.op = Op::Const;
                    inst.a = IRValue::cint(-v, inst.type);
                } else if (inst.uop == UnOp::Not) {
                    inst.op = Op::Const;
                    inst.a = IRValue::cint(v ? 0 : 1, inst.type);
                }
            } else if (inst.op == Op::Cast && isConstant(inst.a) &&
                       inst.a.k == IRValue::K::ConstInt && inst.type &&
                       inst.type->isInteger()) {
                int64_t v = inst.a.i;
                int64_t r = v;
                if (inst.cast == CastKind::Trunc) {
                    if (inst.type->bits == 8)
                        r = inst.type->isSigned ? static_cast<int64_t>(static_cast<int8_t>(v))
                                                : static_cast<int64_t>(static_cast<uint8_t>(v));
                    else if (inst.type->bits == 16)
                        r = inst.type->isSigned
                                ? static_cast<int64_t>(static_cast<int16_t>(v))
                                : static_cast<int64_t>(static_cast<uint16_t>(v));
                    else if (inst.type->bits == 32)
                        r = inst.type->isSigned
                                ? static_cast<int64_t>(static_cast<int32_t>(v))
                                : static_cast<int64_t>(static_cast<uint32_t>(v));
                }
                inst.op = Op::Const;
                inst.a = IRValue::cint(r, inst.type);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Local value numbering
// ---------------------------------------------------------------------------

namespace {

std::string valueKey(const IRValue& v) {
    switch (v.k) {
        case IRValue::K::None: return "n";
        case IRValue::K::Temp: return "t" + std::to_string(v.temp);
        case IRValue::K::ConstInt: return "i" + std::to_string(v.i);
        case IRValue::K::ConstFloat: {
            uint64_t bits;
            std::memcpy(&bits, &v.f, sizeof(bits));
            return "f" + std::to_string(bits);
        }
        case IRValue::K::ConstStr: return "s" + v.s;
        case IRValue::K::Null: return "z";
    }
    return "?";
}

} // namespace

void Optimizer::localValueNumbering(IRFunction& fn) {
    for (auto& block : fn.blocks) {
        std::map<std::string, int> seen;
        for (auto& inst : block->insts) {
            if (inst.op != Op::Bin && inst.op != Op::Un && inst.op != Op::Cast &&
                inst.op != Op::GetField)
                continue;
            if (inst.op == Op::Cast && inst.cast == CastKind::Bitcast) continue;
            std::string key;
            if (inst.op == Op::Bin)
                key = "b" + std::string(binOpName(inst.bop)) + "|" +
                      (inst.type ? inst.type->toString() : "?") + "|" + valueKey(inst.a) +
                      "|" + valueKey(inst.b);
            else if (inst.op == Op::Un)
                key = "u" + std::string(unOpName(inst.uop)) + "|" +
                      (inst.type ? inst.type->toString() : "?") + "|" + valueKey(inst.a);
            else if (inst.op == Op::Cast)
                key = "c" + std::string(castName(inst.cast)) + "|" +
                      (inst.type ? inst.type->toString() : "?") + "|" + valueKey(inst.a);
            else
                key = "g|" + valueKey(inst.a) + "|" + std::to_string(inst.imm);
            auto it = seen.find(key);
            if (it != seen.end()) {
                inst.op = Op::Copy;
                inst.a = IRValue::tmp(it->second, inst.type);
                inst.b = IRValue::none();
            } else if (inst.dst >= 0) {
                seen[key] = inst.dst;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Dead code elimination
// ---------------------------------------------------------------------------

void Optimizer::deadCodeElimination(IRFunction& fn) {
    bool changed = true;
    while (changed) {
        changed = false;
        std::set<int> used;
        auto mark = [&](const IRValue& v) {
            if (v.k == IRValue::K::Temp) used.insert(v.temp);
        };
        for (auto& block : fn.blocks) {
            for (auto& inst : block->insts) {
                mark(inst.a);
                mark(inst.b);
                for (auto& arg : inst.args) mark(arg);
                if (inst.op == Op::Br || inst.op == Op::CondBr) {
                    // no temps beyond the condition
                }
            }
        }
        for (auto& block : fn.blocks) {
            std::vector<Inst> kept;
            kept.reserve(block->insts.size());
            for (auto& inst : block->insts) {
                if (isPure(inst.op) && inst.dst >= 0 && !used.count(inst.dst)) {
                    changed = true;
                    continue;
                }
                kept.push_back(inst);
            }
            block->insts = std::move(kept);
        }
    }
}

// ---------------------------------------------------------------------------
// Branches and unreachable blocks
// ---------------------------------------------------------------------------

void Optimizer::simplifyBranches(IRFunction& fn) {
    for (auto& block : fn.blocks) {
        for (auto& inst : block->insts) {
            if (inst.op == Op::CondBr && inst.a.k == IRValue::K::ConstInt) {
                Block* target = inst.a.i ? inst.trueBlock : inst.falseBlock;
                inst.op = Op::Br;
                inst.trueBlock = target;
                inst.falseBlock = nullptr;
                inst.a = IRValue::none();
            }
        }
    }
}

void Optimizer::removeUnreachableBlocks(IRFunction& fn) {
    if (fn.blocks.empty()) return;
    std::set<Block*> reachable;
    std::vector<Block*> work{fn.entry};
    while (!work.empty()) {
        Block* b = work.back();
        work.pop_back();
        if (!b || reachable.count(b)) continue;
        reachable.insert(b);
        for (auto& inst : b->insts) {
            if (inst.op == Op::Br && inst.trueBlock) work.push_back(inst.trueBlock);
            if (inst.op == Op::CondBr) {
                if (inst.trueBlock) work.push_back(inst.trueBlock);
                if (inst.falseBlock) work.push_back(inst.falseBlock);
            }
        }
    }
    std::vector<std::unique_ptr<Block>> kept;
    for (auto& b : fn.blocks) {
        if (reachable.count(b.get())) kept.push_back(std::move(b));
    }
    fn.blocks = std::move(kept);
    fn.entry = fn.blocks.empty() ? nullptr : fn.blocks[0].get();
}

// ---------------------------------------------------------------------------
// Function-level dead code elimination
// ---------------------------------------------------------------------------

void Optimizer::removeUnusedFunctions(IRModule& module) {
    std::set<std::string> called;
    for (auto& fn : module.functions) {
        for (auto& block : fn->blocks) {
            for (auto& inst : block->insts) {
                if (inst.op == Op::Call || inst.op == Op::FuncAddr) called.insert(inst.symbol);
            }
        }
    }
    std::vector<std::unique_ptr<IRFunction>> kept;
    for (auto& fn : module.functions) {
        if (fn->name == "main" || called.count(fn->mangled)) kept.push_back(std::move(fn));
    }
    module.functions = std::move(kept);
}

// ---------------------------------------------------------------------------
// Inlining of small single-block functions
// ---------------------------------------------------------------------------

void Optimizer::inlinePass(IRModule& module) {
    std::map<std::string, IRFunction*> fns;
    for (auto& f : module.functions) fns[f->mangled] = f.get();

    for (auto& f : module.functions) {
        IRFunction* caller = f.get();
        for (auto& block : caller->blocks) {
            for (size_t i = 0; i < block->insts.size(); ++i) {
                Inst callCopy = block->insts[i];
                if (callCopy.op != Op::Call) continue;
                auto it = fns.find(callCopy.symbol);
                if (it == fns.end()) continue;
                IRFunction* callee = it->second;
                if (callee == caller) continue;
                if (callee->blocks.size() != 1) continue;
                Block& cb = *callee->blocks[0];
                if (cb.insts.size() < 2 || cb.insts.size() > 24) continue;
                if (cb.insts.back().op != Op::Ret) continue;
                if (callCopy.args.size() != callee->params.size()) continue;
                bool hasCall = false;
                for (auto& ci : cb.insts)
                    if (ci.op == Op::Call || ci.op == Op::FuncAddr) { hasCall = true; break; }
                if (hasCall) continue;

                std::vector<int> paramAllocas;
                for (auto& ci : cb.insts) {
                    if (ci.op != Op::Alloca) break;
                    if (paramAllocas.size() < callee->params.size())
                        paramAllocas.push_back(ci.dst);
                }
                if (paramAllocas.size() != callee->params.size()) continue;
                bool bad = false;
                for (auto& ci : cb.insts) {
                    if (ci.op == Op::Store && ci.a.k == IRValue::K::Temp) {
                        for (int p : paramAllocas)
                            if (ci.a.temp == p) bad = true;
                    }
                }
                if (bad) continue;

                std::map<int, int> tempMap;
                for (auto& ci : cb.insts) {
                    if (ci.op == Op::Load && ci.a.k == IRValue::K::Temp) {
                        for (size_t p = 0; p < paramAllocas.size(); ++p) {
                            if (ci.a.temp == paramAllocas[p]) {
                                if (callCopy.args[p].k == IRValue::K::Temp) {
                                    tempMap[ci.dst] = callCopy.args[p].temp;
                                } else {
                                    int nt = caller->newTemp();
                                    Inst c(Op::Const);
                                    c.dst = nt;
                                    c.a = callCopy.args[p];
                                    c.type = callCopy.args[p].type;
                                    block->insts.insert(block->insts.begin() + i, c);
                                    ++i;
                                    tempMap[ci.dst] = nt;
                                }
                            }
                        }
                    }
                }

                auto mapTemp = [&](int t) {
                    auto found = tempMap.find(t);
                    if (found != tempMap.end()) return found->second;
                    int nt = caller->newTemp();
                    tempMap[t] = nt;
                    return nt;
                };

                std::vector<Inst> cloned;
                for (size_t j = 0; j + 1 < cb.insts.size(); ++j) {
                    Inst ci = cb.insts[j];
                    if (ci.op == Op::Alloca) continue;
                    if (ci.op == Op::Load && ci.a.k == IRValue::K::Temp) {
                        bool isParamLoad = false;
                        for (int p : paramAllocas)
                            if (ci.a.temp == p) isParamLoad = true;
                        if (isParamLoad) continue;
                    }
                    if (ci.dst >= 0) ci.dst = mapTemp(ci.dst);
                    auto rewrite = [&](IRValue& v) {
                        if (v.k == IRValue::K::Temp) v.temp = mapTemp(v.temp);
                    };
                    rewrite(ci.a);
                    rewrite(ci.b);
                    for (auto& arg : ci.args) rewrite(arg);
                    cloned.push_back(ci);
                }

                IRValue retVal = cb.insts.back().a;
                if (retVal.k == IRValue::K::Temp) retVal.temp = mapTemp(retVal.temp);

                size_t pos = i;
                block->insts.erase(block->insts.begin() + static_cast<long>(pos));
                for (auto& c : cloned) {
                    block->insts.insert(block->insts.begin() + static_cast<long>(pos), c);
                    ++pos;
                }
                if (callCopy.dst >= 0) {
                    Inst copy(Op::Copy);
                    copy.dst = callCopy.dst;
                    copy.a = retVal;
                    copy.type = callCopy.type;
                    block->insts.insert(block->insts.begin() + static_cast<long>(pos), copy);
                    ++pos;
                }
                i = pos > 0 ? pos - 1 : 0;
            }
        }
    }
}

} // namespace cxi
