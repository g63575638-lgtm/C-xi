#include "compiler/core/driver.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "compiler/backend/x86_64.h"
#include "compiler/diagnostics/diagnostics.h"
#include "compiler/ir/ir.h"
#include "compiler/linker/linker.h"
#include "compiler/modules/module_manager.h"
#include "compiler/optimizer/optimizer.h"
#include "compiler/semantic/analyzer.h"
#include "compiler/support/platform.h"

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

// Resolves the --target option into a backend flavor. Returns false for an
// unrecognized target name.
bool resolveTargetOs(const std::string& target, X86Backend::Os& os, std::string& pretty) {
    std::string t = target.empty() ? "native" : target;
    if (t == "native" || t == "host") {
        os = X86Backend::hostTargetOs();
    } else if (t == "macos" || t == "darwin" || t == "mac" || t == "macho" ||
               t == "macos-x86_64" || t == "x86_64-macos") {
        os = X86Backend::Os::Macos;
    } else if (t == "linux" || t == "elf" || t == "linux-x86_64" || t == "x86_64-linux") {
        os = X86Backend::Os::Linux;
    } else {
        return false;
    }
    pretty = os == X86Backend::Os::Macos ? "x86-64-macos (Mach-O)" : "x86-64-linux (ELF)";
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
        std::cout << cyan << "C Xi Compiler" << reset << " " << bold << "0.1.1" << reset
                  << "\n";
        std::cout << "   " << bold << "source" << reset << "  " << opts_.input << "\n";
    }

    X86Backend backend;
    X86Backend::Os targetOs;
    std::string targetPretty;
    if (!resolveTargetOs(opts_.target, targetOs, targetPretty)) {
        std::cerr << "error: unknown target '" << opts_.target
                  << "' (available: native, linux, macos)\n";
        return 1;
    }
    backend.setTargetOs(targetOs);
    if (!opts_.quiet)
        std::cout << "   " << "target" << "   " << targetPretty << "\n";

    // Front end -------------------------------------------------------------
    ModuleManager modules(sources, diags);
    std::vector<LoadedModule> mods;
    if (!modules.load(opts_.input, mods)) {
        diags.dump(sources, std::cerr);
        return 1;
    }
    if (diags.hasErrors()) {
        diags.dump(sources, std::cerr);
        return 1;
    }

    IRModule ir;
    Analyzer analyzer(sources, diags, types);
    bool ok = analyzer.analyze(mods, ir);
    if (!ok || diags.hasErrors()) {
        diags.dump(sources, std::cerr);
        return 1;
    }

    if (opts_.checkOnly) {
        auto end = std::chrono::steady_clock::now();
        double ms = std::chrono::duration<double, std::milli>(end - start).count();
        if (!opts_.quiet)
            std::cout << "   " << green << "checked" << reset
                      << "  " << opts_.input << " (" << ms << " ms)\n";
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
    std::string runtimeError;
    if (!Linker::findRuntime(opts_.runtimeObj, runtimeObj, runtimeError)) {
        std::cerr << "error: " << runtimeError << "\n";
        return 1;
    }
    Linker linker;
    if (!linker.assembleAndLink(asmPath, runtimeObj, outputPath, error)) {
        std::cerr << "error: " << error << "\n";
        return 1;
    }
    if (!opts_.keepTemp) std::remove(asmPath.c_str());

    if (!opts_.quiet && platform::isAppleSilicon() && !platform::isRosettaInstalled()) {
        std::cout
            << "   note: Rosetta 2 is not installed; x86-64 programs need it.\n"
            << "         install once with: softwareupdate --install-rosetta --agree-to-license\n";
    }

    auto end = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(end - start).count();
    if (!opts_.quiet) {
        std::cout << "   " << green << "built" << reset << "     " << outputPath << " ("
                  << ms << " ms)\n";
    }

    if (!opts_.run) return 0;

    // Run -------------------------------------------------------------------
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
