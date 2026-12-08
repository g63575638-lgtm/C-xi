#pragma once

#include <string>

#include "compiler/ir/ir.h"

namespace cxi {

// A code generation target. The compiler frontend produces an IRModule and a
// backend turns it into native assembly or object code.
class Backend {
public:
    virtual ~Backend() = default;
    virtual std::string name() const = 0;
    virtual std::string targetTriple() const = 0;
    virtual bool compile(IRModule& module, const std::string& outputPath,
                         std::string& error) = 0;
};

} // namespace cxi
