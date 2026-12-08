#pragma once

#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "compiler/backend/backend.h"
#include "compiler/ir/ir.h"

namespace cxi {

// Native x86-64 System V backend. Emits AT&T assembly that is assembled by the
// system assembler and linked against the C Xi runtime.
class X86Backend : public Backend {
public:
    std::string name() const override { return "x86-64"; }
    std::string targetTriple() const override { return "x86_64-unknown-linux-gnu"; }
    bool compile(IRModule& module, const std::string& outputPath, std::string& error) override;
    // Emit Mach-O flavoured assembly (macOS, x86-64 / Rosetta) instead of ELF.
    void setDarwin(bool on) { darwin_ = on; }

private:
    struct FunctionLayout {
        int64_t frameSize = 0;
        std::vector<int64_t> tempSlots;
        std::map<const Inst*, int64_t> allocaOffsets;
        std::vector<int64_t> paramOffsets;
    };

    bool darwin_ = false;
    std::string toDarwin(const std::string& elfAsm) const;
    std::ostringstream out_;
    IRModule* module_ = nullptr;
    IRFunction* fn_ = nullptr;
    FunctionLayout layout_;
    int labelCounter_ = 0;
    int strCounter_ = 0;
    int floatCounter_ = 0;
    std::map<std::string, std::string> strings_;
    std::map<uint64_t, std::string> floats_;
    std::map<Block*, std::string> blockLabels_;

    void emitFunction(IRFunction& fn);
    void emitPrologue();
    void emitBlock(Block& block);
    void emitInst(Inst& inst);
    void emitAlloca(Inst& inst);
    void emitLoad(Inst& inst);
    void emitStore(Inst& inst);
    void emitBin(Inst& inst);
    void emitUn(Inst& inst);
    void emitCast(Inst& inst);
    void emitCall(Inst& inst);
    void emitGetField(Inst& inst);
    void emitMemcpy(Inst& inst);
    void emitTerminator(Inst& inst);

    std::string tempRef(int temp) const;
    std::string allocaRef(const Inst* inst) const;
    std::string label(const std::string& hint);
    std::string stringLabel(const std::string& value);
    std::string floatLabel(double value);

    void loadInt(const std::string& reg, const IRValue& v);
    void loadFloat(const std::string& xmm, const IRValue& v);
    void loadTyped(const std::string& reg, const IRValue& v, Type* type);
    void storeTyped(const std::string& addrReg, const std::string& valueReg, Type* type);

    static int64_t valueSize(Type* t);
    static bool isFloatType(Type* t);
};

} // namespace cxi
