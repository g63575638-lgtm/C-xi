#include "compiler/modules/module_manager.h"

#include <algorithm>
#include <fstream>

#include "compiler/lexer/lexer.h"
#include "compiler/parser/parser.h"

namespace cxi {

bool ModuleManager::isBuiltinModule(const std::string& name) {
    static const char* builtins[] = {
        "core", "math", "text", "array", "collections", "file",
        "system", "time", "random", "thread", "network", "json",
    };
    for (const char* b : builtins)
        if (name == b) return true;
    return false;
}

bool ModuleManager::load(const std::string& entryPath,
                         std::vector<LoadedModule>& out) {
    std::string name = entryPath;
    size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos) name = name.substr(slash + 1);
    size_t dot = name.rfind('.');
    if (dot != std::string::npos) name = name.substr(0, dot);

    return loadModule(name, entryPath, out);
}

bool ModuleManager::loadModule(const std::string& name, const std::string& path,
                               std::vector<LoadedModule>& out) {
    if (std::find(loadedPaths_.begin(), loadedPaths_.end(), path) != loadedPaths_.end())
        return true;
    if (std::find(stack_.begin(), stack_.end(), path) != stack_.end()) {
        diags_.error("E0102", "circular module dependency: '" + name + "' is already being imported",
                     SourceLoc{});
        return false;
    }

    SourceFile* file = sources_.load(path);
    if (!file) {
        diags_.error("E0101", "cannot open module '" + name + "' (file not found: " + path + ")",
                     SourceLoc{});
        return false;
    }

    Lexer lexer(file, diags_);
    auto tokens = lexer.tokenize();
    Parser parser(std::move(tokens), diags_, path);
    auto program = parser.parseProgram();
    if (!program) return false;

    stack_.push_back(path);
    std::string baseDir = path;
    size_t slash = baseDir.find_last_of("/\\");
    baseDir = slash == std::string::npos ? "." : baseDir.substr(0, slash);

    // Resolve imports of this module before publishing it.
    for (const auto& item : program->items) {
        if (item->kind != Stmt::Kind::Directive) continue;
        auto* directive = static_cast<DirectiveStmt*>(item.get());
        if (directive->name != "add" || directive->value.empty()) continue;
        if (isBuiltinModule(directive->value)) continue;
        std::string depPath = baseDir + "/" + directive->value + ".cxi";
        if (!loadModule(directive->value, depPath, out)) {
            stack_.pop_back();
            return false;
        }
    }
    stack_.pop_back();
    loadedPaths_.push_back(path);
    out.push_back({name, path, std::move(program)});
    return true;
}

} // namespace cxi
