// std/assets — finding external files (models, textures, sounds, data) without caring where the
// program is started from.
//
// A relative name is looked for, in this order:
//   1. as given (relative to the current directory)
//   2. in the directories added with assets_dir(...)
//   3. in the directory of the program source (cxi run) and in the directory of the executable
//   4. in the same places inside an "assets" sub-folder
//   5. in the directories listed in the CXI_ASSETS environment variable (separated with ':')

#include "runtime/cxi_internal.h"

#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <vector>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <climits>
#include <unistd.h>

namespace {

std::vector<std::string>& extraDirs() { static std::vector<std::string> v; return v; }

bool exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }

std::string exeDir() {
    char buf[PATH_MAX];
    std::string path;
#ifdef __APPLE__
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0) path = buf;
#else
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) { buf[n] = '\0'; path = buf; }
#endif
    size_t s = path.find_last_of('/');
    return s == std::string::npos ? "." : path.substr(0, s);
}

}  // namespace

std::string cxi_asset_resolve(const std::string& name) {
    if (name.empty() || name[0] == '/' || name[0] == '~') {
        if (!name.empty() && name[0] == '~') { const char* h = std::getenv("HOME"); if (h) return std::string(h) + name.substr(1); }
        return name;
    }
    if (exists(name)) return name;
    std::vector<std::string> bases = extraDirs();
    if (const char* sd = std::getenv("CXI_SCRIPT_DIR")) bases.push_back(sd);
    bases.push_back(exeDir());
    if (const char* env = std::getenv("CXI_ASSETS")) {
        std::string e = env, cur;
        for (char c : e + ":") { if (c == ':') { if (!cur.empty()) bases.push_back(cur); cur.clear(); } else cur += c; }
    }
    for (const std::string& b : bases) {
        if (exists(b + "/" + name)) return b + "/" + name;
        if (exists(b + "/assets/" + name)) return b + "/assets/" + name;
    }
    if (exists("assets/" + name)) return "assets/" + name;
    return name;   // not found: the caller reports the error with the name the user wrote
}

typedef int32_t cxbool;

extern "C" {

// Adds a folder that is searched for assets.
void cxi_assets_assets_dir(CxiStr* dir) { extraDirs().push_back(cxi_path_of(dir)); }
// Full path of an asset (the name unchanged when it cannot be found).
CxiStr* cxi_assets_asset(CxiStr* name) { return cxi_str_of(cxi_asset_resolve(cxi_path_of(name))); }
cxbool cxi_assets_asset_exists(CxiStr* name) { return exists(cxi_asset_resolve(cxi_path_of(name))) ? 1 : 0; }

}
