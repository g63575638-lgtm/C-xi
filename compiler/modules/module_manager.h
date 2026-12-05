#pragma once

#include <memory>
#include <string>
#include <vector>

#include "compiler/ast/ast.h"
#include "compiler/diagnostics/diagnostics.h"
#include "compiler/support/source.h"

namespace cxi {

struct LoadedModule {
    std::string name;
    std::string path;
    std::unique_ptr<Program> program;
};

// Resolves `#add "name";` directives, loads .cxi modules transitively and
// detects missing modules and dependency cycles.
class ModuleManager {
public:
    ModuleManager(SourceManager& sources, DiagnosticEngine& diags)
        : sources_(sources), diags_(diags) {}

    // Returns false when a module could not be loaded.
    bool load(const std::string& entryPath, std::vector<LoadedModule>& out);

    static bool isBuiltinModule(const std::string& name);

private:
    bool loadModule(const std::string& name, const std::string& path,
                    std::vector<LoadedModule>& out);

    SourceManager& sources_;
    DiagnosticEngine& diags_;
    std::vector<std::string> stack_;
    std::vector<std::string> loadedPaths_;
};

} // namespace cxi
