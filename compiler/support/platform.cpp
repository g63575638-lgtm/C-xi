#include "compiler/support/platform.h"

#include <cstdlib>
#include <unistd.h>
#include <sys/stat.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace cxi {
namespace platform {

std::string hostOs() {
#if defined(__APPLE__)
    return "macos";
#elif defined(__linux__)
    return "linux";
#else
    return "other";
#endif
}

bool isMacos() { return hostOs() == "macos"; }

bool isAppleSilicon() {
#if defined(__APPLE__) && defined(__aarch64__)
    return true;
#else
    return false;
#endif
}

bool isRosettaInstalled() {
#if defined(__APPLE__)
    // The Rosetta 2 runtime daemon is present only when Rosetta is installed.
    struct stat st;
    return stat("/usr/libexec/rosetta/oahd", &st) == 0;
#else
    return false;
#endif
}

static std::string fromShellEnv() {
    // Bash exports "_" pointing at the executed command; not guaranteed on
    // every shell, but a useful last-resort fallback.
    const char* sh = std::getenv("_");
    return (sh && *sh) ? std::string(sh) : std::string();
}

std::string executablePath() {
#if defined(__APPLE__)
    uint32_t size = 0;
    if (_NSGetExecutablePath(nullptr, &size) == 0 || size > 0) {
        std::string buf(size + 1, '\0');
        uint32_t cap = size;
        if (_NSGetExecutablePath(buf.data(), &cap) == 0) {
            return std::string(buf.c_str());
        }
    }
    return fromShellEnv();
#elif defined(__linux__)
    char buf[4096];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        return std::string(buf);
    }
    return fromShellEnv();
#else
    return fromShellEnv();
#endif
}

std::string executableDir() {
    std::string p = executablePath();
    if (p.empty()) return ".";
    if (p[0] != '/') {
        char cw[4096];
        if (getcwd(cw, sizeof(cw))) p = std::string(cw) + "/" + p;
    }
    size_t slash = p.find_last_of('/');
    return slash == std::string::npos ? "." : p.substr(0, slash);
}

} // namespace platform
} // namespace cxi
