#include "compiler/core/driver.h"
#include "compiler/diagnostics/quips.h"
#include "compiler/assets/embed.h"

#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "compiler/backend/x86_64.h"
#include "compiler/ffi/ffi.h"
#include "compiler/diagnostics/diagnostics.h"
#include "compiler/ir/ir.h"
#include "compiler/linker/linker.h"
#include "compiler/modules/module_manager.h"
#include "compiler/optimizer/optimizer.h"
#include "compiler/semantic/analyzer.h"

namespace cxi {

namespace {

std::string stemOf(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    size_t dot = name.rfind('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

void ensureDirectory(const std::string& path) {
    std::string cmd = "mkdir -p \"" + path + "\"";
    std::system(cmd.c_str());
}

bool writeFile(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out << content;
    return true;
}

} // namespace

int Driver::run() {
    auto start = std::chrono::steady_clock::now();
    const char* reset = opts_.color ? "\033[0m" : "";
    const char* green = opts_.color ? "\033[1;32m" : "";

    SourceManager sources;
    DiagnosticEngine diags;
    diags.setColor(opts_.color);
    TypeContext types;

    if (!opts_.quiet) {
        const char* bold = opts_.color ? "\033[1m" : "";
        const char* cyan = opts_.color ? "\033[1;36m" : "";
        std::cout << cyan << "C Xi Compiler" << reset << " " << bold << "0.2.0" << reset
                  << "\n";
        std::cout << "   " << bold << "source" << reset << "  " << opts_.input << "\n";
    }

    // Front end -------------------------------------------------------------
    ModuleManager modules(sources, diags);
    for (const std::string& c : opts_.projectConnect) modules.addProjectConnect(c, opts_.projectDir);
    for (const std::string& a : opts_.projectAssets) modules.addProjectAsset(a, opts_.projectDir);
    std::vector<LoadedModule> mods;
    if (!modules.load(opts_.input, mods)) {
        diags.dump(sources, std::cerr);
        return 1;
    }
    if (diags.hasErrors()) {
        diags.dump(sources, std::cerr);
        return 1;
    }

    // Foreign libraries (#addc / #addcpp / #link).
    FfiBindings ffiBindings;
    if (!modules.ffiRequests().empty()) {
        FfiOptions fo;
        fo.compile = !opts_.checkOnly && opts_.emit.empty();
        fo.quiet = opts_.quiet;
        fo.buildDir = ".cxi-build/_ffi";
        FfiBuilder builder(diags, fo);
        if (!builder.build(modules.ffiRequests(), ffiBindings) || diags.hasErrors()) {
            diags.dump(sources, std::cerr);
            return 1;
        }
    }

    // Files added with #addasset are built into the program.
    if (!modules.assetRequests().empty() && !opts_.checkOnly && opts_.emit.empty()) {
        std::string obj, err;
        if (!buildAssetObject(modules.assetRequests(), ".cxi-build/_assets", obj, err)) {
            std::cerr << "error: " << err << "\n";
            return 1;
        }
        ffiBindings.objects.push_back(obj);
        if (!opts_.quiet) {
            int64_t total = 0;
            for (const AssetRequest& a : modules.assetRequests()) { struct stat st; if (stat(a.path.c_str(), &st) == 0) total += st.st_size; }
            std::cout << "   " << green << "assets" << reset << "  " << modules.assetRequests().size() << " file(s), " << (total / 1024) << " KB built in\n";
        }
    }

    IRModule ir;
    Analyzer analyzer(sources, diags, types);
    analyzer.setFfiBindings(&ffiBindings);
    bool ok = analyzer.analyze(mods, ir);
    if (!ok || diags.hasErrors()) {
        diags.dump(sources, std::cerr);
        return 1;
    }

    if (opts_.checkOnly) {
        auto end = std::chrono::steady_clock::now();
        double ms = std::chrono::duration<double, std::milli>(end - start).count();
        if (!opts_.quiet) {
            std::cout << "   " << green << "checked" << reset
                      << "  " << opts_.input << " (" << ms << " ms)\n";
            std::string q = successQuip();
            if (!q.empty()) std::cout << "   " << (opts_.color ? "\033[1;35m" : "") << "cxi says" << reset << " " << q << "\n";
        }
        clearRepeatedError();
        return 0;
    }

    // Optimizer -------------------------------------------------------------
    Optimizer optimizer;
    int level = analyzer.sawOptimizeDirective() ? analyzer.optimizeLevel() : opts_.optLevel;
    optimizer.run(ir, level);

    if (opts_.emit == "ir") {
        std::string text = printModule(ir);
        std::string outPath = opts_.output.empty() ? stemOf(opts_.input) + ".ir" : opts_.output;
        if (!writeFile(outPath, text)) {
            std::cerr << "error: cannot write " << outPath << "\n";
            return 1;
        }
        if (!opts_.quiet) std::cout << "   " << "ir" << "      " << outPath << "\n";
        return 0;
    }

    // Code generation -------------------------------------------------------
    std::string outputPath = opts_.output;
    if (outputPath.empty()) {
        if (opts_.run) {
            ensureDirectory(".cxi-build");
            outputPath = ".cxi-build/" + stemOf(opts_.input);
        } else {
            outputPath = stemOf(opts_.input);
        }
    }

    std::string asmPath;
    if (opts_.emit == "asm") {
        asmPath = opts_.output.empty() ? stemOf(opts_.input) + ".s" : opts_.output;
    } else {
        asmPath = outputPath + ".cxi.s";
    }

    X86Backend backend;
#ifdef __APPLE__
    backend.setDarwin(true);
#endif
    if (const char* t = std::getenv("CXI_TARGET")) backend.setDarwin(std::string(t) == "macos" || std::string(t) == "darwin");
    std::string error;
    if (!backend.compile(ir, asmPath, error)) {
        std::cerr << "error: " << error << "\n";
        return 1;
    }
    if (!opts_.quiet && opts_.emit == "asm")
        std::cout << "   " << green << "wrote" << reset
                  << "    " << asmPath << "\n";
    if (opts_.emit == "asm") return 0;

    // Link ------------------------------------------------------------------
    std::string runtimeObj;
    if (!Linker::findRuntime(opts_.runtimeObj, runtimeObj)) {
        std::cerr << "error: C Xi runtime object not found; set CXI_RUNTIME or use --runtime\n";
        return 1;
    }
    Linker linker;
    std::vector<std::string> flags = ffiBindings.linkFlags;
    {
        const auto& used = analyzer.usedBuiltinModules();
        if (used.count("gui") || used.count("3d") || used.count("game2d")) {
            for (const std::string& f : Linker::runtimeFlags(runtimeObj)) flags.push_back(f);
        }
    }
    if (!linker.assembleAndLink(asmPath, runtimeObj, outputPath, error, ffiBindings.objects, flags)) {
        std::cerr << "error: " << error << "\n";
        return 1;
    }
    if (!opts_.keepTemp) std::remove(asmPath.c_str());

    auto end = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(end - start).count();
    if (!opts_.quiet) {
        std::cout << "   " << green << "built" << reset << "     " << outputPath << " ("
                  << ms << " ms)\n";
        if (!opts_.run) {
            std::string q = successQuip();
            if (!q.empty()) std::cout << "   " << (opts_.color ? "\033[1;35m" : "") << "cxi says" << reset << " " << q << "\n";
        }
    }
    clearRepeatedError();

    if (!opts_.run) return 0;

    // Run -------------------------------------------------------------------
    {   // asset() also looks next to the source file
        std::string dir = opts_.input;
        size_t slash = dir.find_last_of('/');
        dir = slash == std::string::npos ? std::string(".") : dir.substr(0, slash);
        char real[4096];
        if (realpath(dir.c_str(), real)) setenv("CXI_SCRIPT_DIR", real, 1);
    }
    std::string cmd = "\"" + outputPath + "\"";
    for (const std::string& a : opts_.runArgs) {
        cmd += " ";
        cmd += "\"";
        for (char c : a) {
            if (c == '"' || c == '\\') cmd.push_back('\\');
            cmd.push_back(c);
        }
        cmd += "\"";
    }
    int rc = std::system(cmd.c_str());
    if (WIFEXITED(rc)) return WEXITSTATUS(rc);
    return 1;
}

} // namespace cxi
