#include "compiler/linker/linker.h"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include "compiler/support/platform.h"

namespace cxi {

static bool fileExists(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return f.good();
}

std::string Linker::executableDir() {
    return platform::executableDir();
}

bool Linker::findRuntime(const std::string& explicitPath, std::string& out,
                         std::string& error) {
    std::vector<std::string> tried;

    if (!explicitPath.empty()) {
        if (fileExists(explicitPath)) {
            out = explicitPath;
            return true;
        }
        error = "runtime library not found at --runtime path: " + explicitPath;
        return false;
    }

    if (const char* env = std::getenv("CXI_RUNTIME")) {
        if (fileExists(env)) {
            out = env;
            return true;
        }
        tried.push_back(std::string("CXI_RUNTIME=") + env);
    }

    // Path baked in at compiler build time (points into the build tree).
#ifdef CXI_DEFAULT_RUNTIME_PATH
    {
        const char* baked = CXI_DEFAULT_RUNTIME_PATH;
        if (fileExists(baked)) {
            out = baked;
            return true;
        }
        tried.push_back(baked);
    }
#endif

    // Locations relative to the compiler executable.
    std::string dir = platform::executableDir();
    const char* relative[] = {
        "/libcxi_runtime.a",
        "/cxi_runtime.o",
        "/runtime/libcxi_runtime.a",
        "/../lib/cxi/libcxi_runtime.a",
        "/../lib/cxi/cxi_runtime.o",
    };
    for (const char* c : relative) {
        std::string p = dir + c;
        if (fileExists(p)) {
            out = p;
            return true;
        }
        tried.push_back(p);
    }

    // Common installation prefixes and the current directory (last resort).
    const char* absolute[] = {
        "/usr/local/lib/cxi/libcxi_runtime.a",
        "/opt/homebrew/lib/cxi/libcxi_runtime.a",
    };
    for (const char* p : absolute) {
        if (fileExists(p)) {
            out = p;
            return true;
        }
        tried.push_back(p);
    }
    if (fileExists("./libcxi_runtime.a")) {
        out = "./libcxi_runtime.a";
        return true;
    }
    tried.push_back("./libcxi_runtime.a");

    std::ostringstream msg;
    msg << "libcxi_runtime.a not found. Searched:";
    for (const std::string& p : tried) msg << "\n  " << p;
    msg << "\nRebuild C Xi (cmake --build build), set CXI_RUNTIME=<path to "
           "libcxi_runtime.a> or pass --runtime <path>. "
        << "(compiler executable: " << dir << ")";
    error = msg.str();
    return false;
}

static std::string quote(const std::string& p) {
    std::string out = "\"";
    for (char c : p) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    out.push_back('"');
    return out;
}

// Pick a C++ toolchain for assembling and linking: explicit overrides first,
// then common system compilers.
static std::string pickCppCompiler() {
    for (const char* var : {"CXI_CXX", "CXX"}) {
        if (const char* v = std::getenv(var)) {
            if (*v) return v;
        }
    }
    for (const char* c : {"c++", "g++", "clang++"}) {
        std::string cmd = std::string("command -v ") + c + " >/dev/null 2>&1";
        if (std::system(cmd.c_str()) == 0) return c;
    }
    return "c++";
}

// Generated code is always x86-64. When the compiler itself runs on Apple
// Silicon the system toolchain defaults to arm64, so request the x86-64
// slice explicitly; those programs then run through Rosetta 2.
static void appendArchFlags(std::ostringstream& cmd) {
#if defined(__APPLE__) && defined(__aarch64__)
    cmd << " -arch x86_64";
#else
    (void)cmd;
#endif
}

bool Linker::assembleAndLink(const std::string& asmPath, const std::string& runtimeObj,
                             const std::string& outputPath, std::string& error) {
    if (!fileExists(asmPath)) {
        error = "assembly file not found: " + asmPath;
        return false;
    }
    if (!fileExists(runtimeObj)) {
        error = "C Xi runtime library not found: " + runtimeObj +
                " (set CXI_RUNTIME or use --runtime <path>)";
        return false;
    }
    std::ostringstream cmd;
    cmd << quote(pickCppCompiler()) << " " << quote(asmPath) << " "
        << quote(runtimeObj) << " -o " << quote(outputPath) << " -lm";
    appendArchFlags(cmd);
    int rc = std::system(cmd.str().c_str());
    if (rc != 0) {
        if (WIFEXITED(rc) && WEXITSTATUS(rc) == 127) {
            error = "C++ toolchain not found (set CXI_CXX to a working C++ compiler)";
        } else {
            error = "linker failed (exit code " + std::to_string(rc) + ")";
        }
        return false;
    }
    return true;
}

} // namespace cxi
