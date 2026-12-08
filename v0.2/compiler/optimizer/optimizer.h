#pragma once

#include "compiler/ir/ir.h"

namespace cxi {

// IR optimizer: inlining, constant folding, local value numbering, dead code
// elimination, branch folding and unreachable block removal.
class Optimizer {
public:
    void run(IRModule& module, int level);

private:
    void inlinePass(IRModule& module);
    void optimizeFunction(IRFunction& fn);
    void foldConstants(IRFunction& fn);
    void localValueNumbering(IRFunction& fn);
    void deadCodeElimination(IRFunction& fn);
    void simplifyBranches(IRFunction& fn);
    void removeUnreachableBlocks(IRFunction& fn);
    void removeUnusedFunctions(IRModule& module);

    static bool isPure(Op op);
    static bool isConstant(const IRValue& v);
};

} // namespace cxi
