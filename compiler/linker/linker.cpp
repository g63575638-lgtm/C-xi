#include "compiler/linker/linker.h"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <climits>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

namespace cxi {

std::string Linker::executableDir() {
    char buf[PATH_MAX];
    std::string path;
#ifdef __APPLE__
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0) {
        char real[PATH_MAX];
        path = realpath(buf, real) ? std::string(real) : std::string(buf);
    }
#else
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) { buf[n] = '\0'; path = buf; }
#endif
    if (path.empty()) return ".";
    size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "." : path.substr(0, slash);
}

static bool fileExists(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return f.good();
}

bool Linker::findRuntime(const std::string& explicitPath, std::string& out) {
    if (!explicitPath.empty() && fileExists(explicitPath)) {
        out = explicitPath;
        return true;
    }
    const char* env = std::getenv("CXI_RUNTIME");
    if (env && fileExists(env)) {
        out = env;
        return true;
    }
    std::string dir = executableDir();
    const char* candidates[] = {
        "/libcxi_runtime.a",
        "/cxi_runtime.o",
        "/runtime/libcxi_runtime.a",
        "/../lib/cxi/libcxi_runtime.a",
        "/../lib/cxi/cxi_runtime.o",
        "/../runtime/libcxi_runtime.a",
        "/../../runtime/libcxi_runtime.a",
    };
    for (const char* c : candidates) {
        std::string p = dir + c;
        if (fileExists(p)) {
            out = p;
            return true;
        }
    }
#ifdef CXI_BUILD_RUNTIME
    if (fileExists(CXI_BUILD_RUNTIME)) {  // the build directory this compiler was built in
        out = CXI_BUILD_RUNTIME;
        return true;
    }
#endif
    for (const char* fixed : {"/opt/homebrew/lib/cxi/libcxi_runtime.a", "/usr/local/lib/cxi/libcxi_runtime.a"}) {
        if (fileExists(fixed)) { out = fixed; return true; }
    }
    if (false) {
        out = "/usr/local/lib/cxi/libcxi_runtime.a";
        return true;
    }
    if (fileExists("./libcxi_runtime.a")) {
        out = "./libcxi_runtime.a";
        return true;
    }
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

std::vector<std::string> Linker::runtimeFlags(const std::string& runtimeObj) {
    std::vector<std::string> flags;
    size_t slash = runtimeObj.find_last_of('/');
    std::string dir = slash == std::string::npos ? "." : runtimeObj.substr(0, slash);
    std::ifstream in(dir + "/cxi_link_flags.txt");
    std::string tok;
    while (in >> tok) flags.push_back(tok);
    return flags;
}

bool Linker::assembleAndLink(const std::string& asmPath, const std::string& runtimeObj,
                             const std::string& outputPath, std::string& error,
                             const std::vector<std::string>& extraObjects,
                             const std::vector<std::string>& extraFlags, bool quiet) {
    if (!fileExists(asmPath)) {
        error = "assembly file not found: " + asmPath;
        return false;
    }
    if (!fileExists(runtimeObj)) {
        error = "C Xi runtime object not found: " + runtimeObj +
                " (set CXI_RUNTIME or use --runtime <path>)";
        return false;
    }
    std::string cmd = "g++ ";
#ifdef __APPLE__
    cmd += "-arch x86_64 ";  // the backend emits x86-64 code; Apple Silicon runs it through Rosetta 2
#endif
    if (const char* t = std::getenv("CXI_TARGET")) { if (std::string(t) == "macos") cmd += ""; }
    cmd += quote(asmPath);
    for (const std::string& o : extraObjects) cmd += " " + quote(o);
    cmd += " " + quote(runtimeObj) + " -o " + quote(outputPath);
    for (const std::string& f : extraFlags) cmd += " " + quote(f);
    cmd += " -lm -pthread -ldl";
    if (quiet) cmd += " 2>&1";
    int rc = std::system(cmd.c_str());
    if (rc != 0) {
        error = "linker failed (exit code " + std::to_string(rc) + ")";
        return false;
    }
    return true;
}

} // namespace cxi
