#pragma once

#include <map>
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

// A request to bind a C or C++ library (#addc / #addcpp) or to pass extra
// linker input (#link). Resolved by the FFI builder.
struct FfiRequest {
    enum class Kind { C, Cpp, Link };
    Kind kind = Kind::C;
    std::string value;        // header / source path or library name
    bool systemInclude = false;
    std::string baseDir;      // directory of the file that contains the directive
    SourceLoc loc;
    std::string key;          // unique key: "<file>:<offset>"
};

// A file embedded into the program with #addasset.
struct AssetRequest {
    std::string name;      // the name used in the program: asset("models/tree.obj")
    std::string path;      // the file on disk (as found at compile time)
    SourceLoc loc;
};

// Resolves `#add "name";` and `#connect (path);` directives, loads .cxi files
// transitively and detects missing modules and dependency cycles.
class ModuleManager {
public:
    ModuleManager(SourceManager& sources, DiagnosticEngine& diags)
        : sources_(sources), diags_(diags) {}

    // Returns false when a module could not be loaded.
    bool load(const std::string& entryPath, std::vector<LoadedModule>& out);

    static bool isBuiltinModule(const std::string& name);
    static std::vector<std::string> builtinModuleNames();

    const std::vector<FfiRequest>& ffiRequests() const { return ffi_; }
    const std::vector<AssetRequest>& assetRequests() const { return assets_; }

    // Extra #connect / #addasset entries that do not come from a source file (the project file).
    void addProjectConnect(const std::string& value, const std::string& baseDir) { projConnect_.push_back({value, baseDir}); }
    void addProjectAsset(const std::string& value, const std::string& baseDir) { projAssets_.push_back({value, baseDir}); }

    // Directories searched for libraries written in C Xi (#add "name").
    static std::vector<std::string> libraryDirs();

private:
    bool loadModule(const std::string& name, const std::string& path,
                    std::vector<LoadedModule>& out, bool isEntry = false);
    void addAssets(const std::vector<std::string>& values, const std::string& baseDir, SourceLoc loc);
    bool connectPath(const DirectiveStmt* directive, const std::string& baseDir,
                     std::vector<LoadedModule>& out);

    SourceManager& sources_;
    DiagnosticEngine& diags_;
    std::vector<std::string> stack_;
    std::vector<std::string> loadedPaths_;
    std::vector<FfiRequest> ffi_;
    std::vector<AssetRequest> assets_;
    std::vector<std::pair<std::string, std::string>> projConnect_, projAssets_;
};

} // namespace cxi
