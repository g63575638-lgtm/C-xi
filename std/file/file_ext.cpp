// std/file — paths and directory helpers (std::filesystem based).

#include "runtime/cxi_internal.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

static std::string S(CxiStr* s) { return cxi_path_of(s); }

extern "C" {

void cxi_file_copy(CxiStr* from, CxiStr* to) {
    std::error_code ec;
    fs::copy(S(from), S(to), fs::copy_options::overwrite_existing | fs::copy_options::recursive, ec);
    if (ec) cxi_raise_cstr(("cannot copy: " + ec.message()).c_str());
}

void cxi_file_move(CxiStr* from, CxiStr* to) {
    std::error_code ec;
    fs::rename(S(from), S(to), ec);
    if (ec) {
        fs::copy(S(from), S(to), fs::copy_options::overwrite_existing | fs::copy_options::recursive, ec);
        if (ec) { cxi_raise_cstr(("cannot move: " + ec.message()).c_str()); return; }
        fs::remove_all(S(from), ec);
    }
}

int32_t cxi_file_is_dir(CxiStr* p) { std::error_code ec; return fs::is_directory(S(p), ec) ? 1 : 0; }
int32_t cxi_file_is_file(CxiStr* p) { std::error_code ec; return fs::is_regular_file(S(p), ec) ? 1 : 0; }

void cxi_file_mkdirs(CxiStr* p) {
    std::error_code ec;
    fs::create_directories(S(p), ec);
    if (ec) cxi_raise_cstr(("cannot create directories: " + ec.message()).c_str());
}

void cxi_file_rmtree(CxiStr* p) {
    std::error_code ec;
    fs::remove_all(S(p), ec);
    if (ec) cxi_raise_cstr(("cannot remove: " + ec.message()).c_str());
}

CxiStr* cxi_file_basename(CxiStr* p) { return cxi_str_of(fs::path(S(p)).filename().string()); }
CxiStr* cxi_file_dirname(CxiStr* p) { return cxi_str_of(fs::path(S(p)).parent_path().string()); }
CxiStr* cxi_file_extension(CxiStr* p) { return cxi_str_of(fs::path(S(p)).extension().string()); }
CxiStr* cxi_file_stem(CxiStr* p) { return cxi_str_of(fs::path(S(p)).stem().string()); }
CxiStr* cxi_file_join(CxiStr* a, CxiStr* b) { return cxi_str_of((fs::path(S(a)) / fs::path(S(b))).string()); }

CxiStr* cxi_file_absolute(CxiStr* p) {
    std::error_code ec;
    fs::path r = fs::weakly_canonical(S(p), ec);
    return cxi_str_of(ec ? fs::absolute(S(p)).string() : r.string());
}

void cxi_file_write_lines(CxiStr* path, void* lst) {
    CxiList* l = static_cast<CxiList*>(lst);
    std::ofstream out(S(path), std::ios::binary | std::ios::trunc);
    if (!out) { cxi_raise_cstr("cannot open file for writing"); return; }
    if (l) for (int64_t i = 0; i < l->len; ++i) {
        CxiStr* s = *reinterpret_cast<CxiStr**>(l->data + i * l->elemSize);
        out << S(s) << '\n';
    }
}

void* cxi_file_list_recursive(CxiStr* path) {
    std::vector<std::string> v;
    std::error_code ec;
    fs::path base = S(path);
    for (auto it = fs::recursive_directory_iterator(base, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        v.push_back(fs::relative(it->path(), base).string());
    std::sort(v.begin(), v.end());
    return cxi_strlist_of(v);
}

void* cxi_file_list_sorted(CxiStr* path) {
    std::vector<std::string> v;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(S(path), ec)) v.push_back(e.path().filename().string());
    if (ec) cxi_raise_cstr(("cannot open directory: " + ec.message()).c_str());
    std::sort(v.begin(), v.end());
    return cxi_strlist_of(v);
}

// Shell-style glob: "dir/*.txt" (only the last path component may contain wildcards).
static bool globMatch(const char* p, const char* s) {
    if (!*p) return !*s;
    if (*p == '*') { for (;; ++s) { if (globMatch(p + 1, s)) return true; if (!*s) return false; } }
    if (*p == '?') return *s && globMatch(p + 1, s + 1);
    return *p == *s && globMatch(p + 1, s + 1);
}

void* cxi_file_glob(CxiStr* pattern) {
    fs::path pat = S(pattern);
    fs::path dir = pat.parent_path().empty() ? fs::path(".") : pat.parent_path();
    std::string mask = pat.filename().string();
    std::vector<std::string> v;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(dir, ec))
        if (globMatch(mask.c_str(), e.path().filename().string().c_str()))
            v.push_back(pat.parent_path().empty() ? e.path().filename().string() : e.path().string());
    std::sort(v.begin(), v.end());
    return cxi_strlist_of(v);
}

CxiStr* cxi_file_temp_dir() { std::error_code ec; return cxi_str_of(fs::temp_directory_path(ec).string()); }

CxiStr* cxi_file_home_dir() { const char* h = getenv("HOME"); return cxi_cstr_of(h ? h : "/"); }

CxiStr* cxi_file_temp_name(CxiStr* prefix) {
    std::string t = (fs::temp_directory_path() / (S(prefix) + "XXXXXX")).string();
    int fd = mkstemp(t.data());
    if (fd >= 0) close(fd);
    return cxi_str_of(t);
}

int64_t cxi_file_mtime(CxiStr* p) {
    struct stat st;
    if (stat(S(p).c_str(), &st) != 0) return -1;
    return static_cast<int64_t>(st.st_mtime) * 1000;
}

int64_t cxi_file_line_count(CxiStr* p) {
    std::ifstream in(S(p), std::ios::binary);
    if (!in) { cxi_raise_cstr("cannot open file"); return 0; }
    int64_t n = 0; char c; bool any = false, last = false;
    while (in.get(c)) { any = true; last = c == '\n'; if (last) ++n; }
    return any && !last ? n + 1 : n;
}

} // extern "C"
