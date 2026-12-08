#pragma once

// Binding of C and C++ libraries (#addc / #addcpp).
//
// The compiler runs the system preprocessor on the requested header, scans the
// resulting declarations with a small C/C++ declaration parser, and generates
// an extern "C" shim for every function it can express with C Xi types. The
// shim is compiled with the system compiler and linked into the program, so
// the library's own names, overloads and default arguments keep working.

#include <map>
#include <string>
#include <vector>

#include "compiler/diagnostics/diagnostics.h"
#include "compiler/modules/module_manager.h"

namespace cxi {

struct FfiFunc {
    std::string name;                  // unqualified name
    std::vector<std::string> aliases;  // qualified names (ns::name, std::name)
    std::string shim;                  // C symbol of the generated wrapper
    std::string ret;                   // C Xi type text: i64, f64, bool, str, void, list<f64> ...
    std::vector<std::string> params;
};

struct FfiConst {
    std::string name;
    std::string type;   // i64, f64, str
    std::string value;
};

struct FfiLib {
    std::string key;
    std::string header;
    std::vector<FfiFunc> funcs;
    std::vector<FfiConst> consts;
    int skipped = 0;
};

struct FfiBindings {
    std::map<std::string, FfiLib> libs;     // by request key
    std::vector<std::string> objects;       // compiled shims / implementation objects
    std::vector<std::string> linkFlags;     // extra linker arguments
};

struct FfiOptions {
    std::string buildDir = ".cxi-build/ffi";
    bool compile = true;      // false for `cxi check`
    bool verbose = false;
    bool quiet = false;
};

class FfiBuilder {
public:
    FfiBuilder(DiagnosticEngine& diags, FfiOptions options) : diags_(diags), opts_(std::move(options)) {}

    // Processes all requests. Returns false after reporting an error.
    bool build(const std::vector<FfiRequest>& requests, FfiBindings& out);

private:
    DiagnosticEngine& diags_;
    FfiOptions opts_;
    int counter_ = 0;
};

} // namespace cxi
