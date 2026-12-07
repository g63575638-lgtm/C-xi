#include "compiler/modules/module_manager.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sys/stat.h>
#include <dirent.h>

#include "compiler/lexer/lexer.h"
#include "compiler/linker/linker.h"
#include "compiler/parser/parser.h"

namespace cxi {

namespace {

bool fileExists(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool dirExists(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::string dirOf(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? "." : path.substr(0, slash);
}

std::string stemOf(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    size_t dot = name.rfind('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

std::string extOf(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    size_t dot = name.rfind('.');
    return dot == std::string::npos ? std::string() : name.substr(dot);
}

std::string joinPath(const std::string& base, const std::string& rel) {
    if (!rel.empty() && rel[0] == '/') return rel;
    if (rel.size() > 1 && rel[0] == '~' && rel[1] == '/') {
        const char* home = std::getenv("HOME");
        if (home) return std::string(home) + rel.substr(1);
    }
    if (base.empty() || base == ".") return rel;
    return base + "/" + rel;
}

std::vector<std::string> listCxiFiles(const std::string& dir) {
    std::vector<std::string> files;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n.size() > 4 && n.compare(n.size() - 4, 4, ".cxi") == 0)
                files.push_back(dir + "/" + n);
        }
        closedir(d);
    }
    std::sort(files.begin(), files.end());
    return files;
}

} // namespace

std::vector<std::string> ModuleManager::builtinModuleNames() {
    return {"core", "math", "text", "array", "collections", "file", "system", "time",
            "random", "term", "json", "network", "thread", "gui", "3d", "keyboards", "keyboard", "assets"};
}

bool ModuleManager::isBuiltinModule(const std::string& name) {
    for (const std::string& b : builtinModuleNames())
        if (name == b) return true;
    return false;
}

std::vector<std::string> ModuleManager::libraryDirs() {
    std::vector<std::string> dirs;
    if (const char* env = std::getenv("CXI_LIBS")) {
        std::string s = env;
        size_t start = 0;
        while (start <= s.size()) {
            size_t colon = s.find(':', start);
            std::string part = s.substr(start, colon == std::string::npos ? std::string::npos
                                                                         : colon - start);
            if (!part.empty()) dirs.push_back(part);
            if (colon == std::string::npos) break;
            start = colon + 1;
        }
    }
    std::string exe = Linker::executableDir();
    dirs.push_back(exe + "/libs");
    dirs.push_back(exe + "/../libs");
    dirs.push_back(exe + "/../share/cxi/libs");
    dirs.push_back("/usr/local/share/cxi/libs");
    dirs.push_back("/opt/homebrew/share/cxi/libs");
#ifdef CXI_SOURCE_LIBS
    dirs.push_back(CXI_SOURCE_LIBS);   // libs/ of the source tree this compiler was built from
#endif
    return dirs;
}

bool ModuleManager::load(const std::string& entryPath,
                         std::vector<LoadedModule>& out) {
    return loadModule(stemOf(entryPath), entryPath, out);
}

bool ModuleManager::connectPath(const DirectiveStmt* directive, const std::string& baseDir,
                                std::vector<LoadedModule>& out) {
    bool ok = true;
    for (const std::string& value : directive->values) {
        std::string base = joinPath(baseDir, value);
        std::string ext = extOf(base);

        // C / C++ sources and headers are bound through the FFI layer.
        if (ext == ".c" || ext == ".h" || ext == ".cpp" || ext == ".cc" || ext == ".cxx" ||
            ext == ".hpp" || ext == ".hh" || ext == ".hxx") {
            FfiRequest r;
            r.kind = (ext == ".c" || ext == ".h") ? FfiRequest::Kind::C : FfiRequest::Kind::Cpp;
            r.value = value;
            r.baseDir = baseDir;
            r.loc = directive->loc;
            r.key = directive->loc.file ? directive->loc.file->path + ":" +
                                              std::to_string(directive->loc.offset) + ":" + value
                                        : value;
            ffi_.push_back(r);
            continue;
        }

        std::vector<std::string> targets;
        if (dirExists(base)) {
            targets = listCxiFiles(base);
        } else if (fileExists(base)) {
            targets.push_back(base);
        } else if (fileExists(base + ".cxi")) {
            targets.push_back(base + ".cxi");
        } else {
            diags_.error("E0105", "#connect: file or directory '" + value + "' was not found",
                         directive->loc, "searched relative to " + baseDir);
            ok = false;
            continue;
        }
        if (targets.empty())
            diags_.warn("W0105", "#connect: directory '" + value + "' contains no .cxi files",
                        directive->loc);
        for (const std::string& t : targets)
            if (!loadModule(stemOf(t), t, out)) ok = false;
    }
    return ok;
}

bool ModuleManager::loadModule(const std::string& name, const std::string& path,
                               std::vector<LoadedModule>& out) {
    // Canonicalize so that a.cxi, ./a.cxi and ../dir/a.cxi are the same module.
    std::string canon = path;
    if (char* rp = realpath(path.c_str(), nullptr)) {
        canon = rp;
        free(rp);
    }
    if (std::find(loadedPaths_.begin(), loadedPaths_.end(), canon) != loadedPaths_.end())
        return true;
    if (std::find(stack_.begin(), stack_.end(), canon) != stack_.end()) {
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

    stack_.push_back(canon);
    std::string baseDir = dirOf(path);

    // Resolve imports of this module before publishing it.
    for (const auto& item : program->items) {
        if (item->kind != Stmt::Kind::Directive) continue;
        auto* directive = static_cast<DirectiveStmt*>(item.get());

        if (directive->name == "connect") {
            if (directive->values.empty()) {
                diags_.error("E0106", "#connect requires a path: #connect (path/to/file.cxi);",
                             directive->loc);
                continue;
            }
            if (!connectPath(directive, baseDir, out)) {
                stack_.pop_back();
                return false;
            }
            continue;
        }

        if (directive->name == "addc" || directive->name == "addcpp" ||
            directive->name == "link") {
            if (directive->values.empty()) {
                diags_.error("E0107", "#" + directive->name + " requires an argument",
                             directive->loc);
                continue;
            }
            for (const std::string& v : directive->values) {
                FfiRequest r;
                r.kind = directive->name == "addc" ? FfiRequest::Kind::C
                         : directive->name == "addcpp" ? FfiRequest::Kind::Cpp
                                                       : FfiRequest::Kind::Link;
                r.value = v;
                r.systemInclude = directive->systemInclude;
                r.baseDir = baseDir;
                r.loc = directive->loc;
                r.key = directive->loc.file ? directive->loc.file->path + ":" +
                                                  std::to_string(directive->loc.offset) + ":" + v
                                            : v;
                ffi_.push_back(r);
            }
            continue;
        }

        if (directive->name != "add") continue;
        for (const std::string& value : directive->values) {
            if (isBuiltinModule(value)) continue;

            // A library written in C Xi: next to the importing file, in ./libs,
            // or in one of the library directories.
            std::vector<std::string> candidates;
            candidates.push_back(joinPath(baseDir, value + ".cxi"));
            candidates.push_back(joinPath(baseDir, value));
            candidates.push_back(joinPath(baseDir, "libs/" + value + ".cxi"));
            for (const std::string& d : libraryDirs()) candidates.push_back(d + "/" + value + ".cxi");

            std::string found;
            for (const std::string& c : candidates) {
                if (fileExists(c)) { found = c; break; }
            }
            if (found.empty()) found = candidates[0];  // reported as E0101
            if (!loadModule(stemOf(value), found, out)) {
                stack_.pop_back();
                return false;
            }
        }
    }
    stack_.pop_back();
    loadedPaths_.push_back(canon);
    out.push_back({name, path, std::move(program)});
    return true;
}

} // namespace cxi
