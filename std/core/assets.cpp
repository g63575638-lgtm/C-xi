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
#include <fstream>
#include <map>
#include <algorithm>
#include <cstdint>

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

struct Embedded { const unsigned char* data; int64_t size; std::string extracted; };
std::map<std::string, Embedded>& embedded() { static std::map<std::string, Embedded> m; return m; }

std::string cacheRoot() {
    const char* t = std::getenv("TMPDIR");
    std::string base = (t && *t) ? t : "/tmp";
    while (base.size() > 1 && base.back() == '/') base.pop_back();
    return base + "/cxi-assets-" + std::to_string(static_cast<long long>(getuid()));
}

void mkdirs(const std::string& path) {
    for (size_t i = 1; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
}

// Writes an embedded asset to the cache directory (once) and returns its path.
std::string extract(const std::string& name, Embedded& e) {
    if (!e.extracted.empty() && exists(e.extracted)) return e.extracted;
    uint64_t h = 1469598103934665603ULL;
    for (int64_t i = 0; i < e.size; i += 97) { h ^= e.data[i]; h *= 1099511628211ULL; }
    h ^= static_cast<uint64_t>(e.size);
    char tag[32];
    snprintf(tag, sizeof tag, "%016llx", static_cast<unsigned long long>(h));
    std::string dir = cacheRoot() + "/" + tag;
    std::string path = dir + "/" + name;
    size_t slash = path.find_last_of('/');
    mkdirs(path.substr(0, slash));
    struct stat st;
    if (stat(path.c_str(), &st) != 0 || st.st_size != e.size) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(e.data), static_cast<std::streamsize>(e.size));
    }
    e.extracted = path;
    return path;
}

}  // namespace

// Called at start-up by the object file that the compiler generates for #addasset.
extern "C" void cxi_assets_register(const char* name, const unsigned char* data, int64_t size) {
    embedded()[name] = Embedded{data, size, ""};
}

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
    // Not on disk: a file embedded with #addasset is written to a cache directory and used from there.
    auto it = embedded().find(name);
    if (it == embedded().end() && name.compare(0, 2, "./") == 0) it = embedded().find(name.substr(2));
    if (it == embedded().end()) it = embedded().find("assets/" + name);
    if (it != embedded().end()) return extract(it->first, it->second);
    return name;   // not found: the caller reports the error with the name the user wrote
}

typedef int32_t cxbool;
typedef void* CxStrList;
typedef void* CxIntList;

extern "C" {

// Adds a folder that is searched for assets.
void cxi_assets_assets_dir(CxiStr* dir) { extraDirs().push_back(cxi_path_of(dir)); }
// Full path of an asset (the name unchanged when it cannot be found).
CxiStr* cxi_assets_asset(CxiStr* name) { return cxi_str_of(cxi_asset_resolve(cxi_path_of(name))); }
cxbool cxi_assets_asset_exists(CxiStr* name) { return exists(cxi_asset_resolve(cxi_path_of(name))) ? 1 : 0; }

// Is the asset built into the program (#addasset)?
cxbool cxi_assets_asset_embedded(CxiStr* name) {
    std::string n = cxi_path_of(name);
    return (embedded().count(n) || embedded().count("assets/" + n)) ? 1 : 0;
}

// The whole file as text (html, js, json, obj, ...). Raises an error when the asset cannot be found.
CxiStr* cxi_assets_asset_text(CxiStr* name) {
    std::string n = cxi_path_of(name);
    auto it = embedded().find(n);
    if (it == embedded().end()) it = embedded().find("assets/" + n);
    if (it != embedded().end() && !exists(n)) return cxi_str_new(reinterpret_cast<const char*>(it->second.data), it->second.size);
    std::string path = cxi_asset_resolve(n);
    std::ifstream in(path, std::ios::binary);
    if (!in) { cxi_raise_cstr(("asset not found: " + n).c_str()); return cxi_str_of(""); }
    std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return cxi_str_of(s);
}

// The size of an asset in bytes (-1 when it cannot be found).
int64_t cxi_assets_asset_size(CxiStr* name) {
    std::string path = cxi_asset_resolve(cxi_path_of(name));
    struct stat st;
    if (stat(path.c_str(), &st) == 0) return st.st_size;
    return -1;
}

// The bytes of an asset as a list of numbers 0..255.
CxIntList cxi_assets_asset_bytes(CxiStr* name) {
    std::string path = cxi_asset_resolve(cxi_path_of(name));
    std::ifstream in(path, std::ios::binary);
    void* list = cxi_list_new(8);
    if (!in) { cxi_raise_cstr(("asset not found: " + cxi_path_of(name)).c_str()); return list; }
    char c;
    while (in.get(c)) { int64_t v = static_cast<unsigned char>(c); cxi_list_push(list, &v); }
    return list;
}

// Names of all assets built into the program (#addasset), sorted.
CxStrList cxi_assets_asset_list() {
    std::vector<std::string> v;
    for (auto& kv : embedded()) v.push_back(kv.first);
    std::sort(v.begin(), v.end());
    return cxi_strlist_of(v);
}

// Writes an asset to a folder (keeping its relative name) and returns the path of the new file.
CxiStr* cxi_assets_asset_extract(CxiStr* name, CxiStr* dir) {
    std::string n = cxi_path_of(name), d = cxi_path_of(dir);
    std::string src = cxi_asset_resolve(n);
    std::ifstream in(src, std::ios::binary);
    if (!in) { cxi_raise_cstr(("asset not found: " + n).c_str()); return cxi_str_of(""); }
    std::string dst = d + "/" + n;
    mkdirs(dst.substr(0, dst.find_last_of('/')));
    std::ofstream out(dst, std::ios::binary | std::ios::trunc);
    out << in.rdbuf();
    return cxi_str_of(dst);
}

// Opens an asset with the program the system uses for that kind of file (a .html in the browser, ...).
void cxi_assets_asset_open(CxiStr* name) {
    std::string path = cxi_asset_resolve(cxi_path_of(name));
#ifdef __APPLE__
    std::string cmd = "open '" + path + "' >/dev/null 2>&1 &";
#else
    std::string cmd = "xdg-open '" + path + "' >/dev/null 2>&1 &";
#endif
    int r = std::system(cmd.c_str());
    (void)r;
}

}
