@prefix cxi_fm_
@include <fstream>
@include <sstream>
@include <sys/stat.h>
@include <sys/statvfs.h>
@include <unistd.h>
@include <sys/time.h>
@include <ctime>
@include <algorithm>
@include <dirent.h>
@include <climits>
@include <cstring>
@code
using cxu::S;
static CxiStr* R(const std::string& s) { return cxi_str_of(s); }
static std::string P(CxiStr* s) { return cxi_asset_resolve(cxi_path_of(s)); }
static bool isDirP(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
static int64_t dirBytes(const std::string& p) {
    int64_t total = 0;
    if (DIR* d = opendir(p.c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name; if (n == "." || n == "..") continue;
            std::string f = p + "/" + n; struct stat st;
            if (lstat(f.c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode)) total += dirBytes(f); else total += st.st_size;
        }
        closedir(d);
    }
    return total;
}
@end
read_bytes(str path) -> il { std::ifstream in(P(path), std::ios::binary); std::vector<int64_t> v; if (!in) { cxi_raise_cstr(("cannot open file: " + S(path)).c_str()); return cxu::listOfInts(v); } char c; while (in.get(c)) v.push_back((unsigned char)c); return cxu::listOfInts(v); }
write_bytes(str path, il bytes) { std::ofstream out(S(path), std::ios::binary); if (!out) { cxi_raise_cstr(("cannot write file: " + S(path)).c_str()); return; } for (int64_t b : cxu::intsOf(bytes)) out.put((char)b); }
read_or(str path, str fallback) -> str { std::ifstream in(P(path), std::ios::binary); if (!in) return fallback; std::stringstream ss; ss << in.rdbuf(); return R(ss.str()); }
write_atomic(str path, str text) { std::string p = S(path), tmp = p + ".tmp"; { std::ofstream out(tmp, std::ios::binary); if (!out) { cxi_raise_cstr(("cannot write file: " + p).c_str()); return; } std::string t = S(text); out.write(t.data(), (std::streamsize)t.size()); } std::rename(tmp.c_str(), p.c_str()); }
touch(str path) { std::string p = S(path); std::ofstream out(p, std::ios::app); (void)out; utimes(p.c_str(), nullptr); }
head(str path, i64 n) -> sl { std::ifstream in(P(path)); std::vector<std::string> v; std::string l; while ((int64_t)v.size() < n && std::getline(in, l)) v.push_back(l); return cxi_strlist_of(v); }
tail(str path, i64 n) -> sl { std::ifstream in(P(path)); std::vector<std::string> v; std::string l; while (std::getline(in, l)) v.push_back(l); if (n < 0) n = 0; if ((int64_t)v.size() > n) v.erase(v.begin(), v.end() - n); return cxi_strlist_of(v); }
is_symlink(str path) -> bool { struct stat st; return lstat(S(path).c_str(), &st) == 0 && S_ISLNK(st.st_mode); }
is_readable(str path) -> bool = access(P(path).c_str(), R_OK) == 0
is_writable(str path) -> bool = access(S(path).c_str(), W_OK) == 0
is_executable(str path) -> bool = access(P(path).c_str(), X_OK) == 0
make_executable(str path) { chmod(S(path).c_str(), 0755); }
file_mode(str path) -> i64 { struct stat st; return stat(S(path).c_str(), &st) == 0 ? (int64_t)(st.st_mode & 0777) : -1; }
set_file_mode(str path, i64 mode) { chmod(S(path).c_str(), (mode_t)mode); }
change_ext(str path, str ext) -> str { std::string p = S(path), e = S(ext); size_t slash = p.find_last_of('/'), dot = p.find_last_of('.'); if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) p = p.substr(0, dot); if (!e.empty() && e[0] != '.') e = "." + e; return R(p + e); }
normalize_path(str path) -> str { std::string p = S(path); bool abs = !p.empty() && p[0] == '/'; std::vector<std::string> parts; std::stringstream ss(p); std::string seg; while (std::getline(ss, seg, '/')) { if (seg.empty() || seg == ".") continue; if (seg == "..") { if (!parts.empty() && parts.back() != "..") parts.pop_back(); else if (!abs) parts.push_back(seg); } else parts.push_back(seg); } std::string r = abs ? "/" : ""; for (size_t i = 0; i < parts.size(); ++i) { if (i) r += "/"; r += parts[i]; } return R(r.empty() ? "." : r); }
relative_path(str path, str base) -> str { std::string p = S(path), b = S(base); if (!b.empty() && b.back() != '/') b += "/"; if (p.compare(0, b.size(), b) == 0) return R(p.substr(b.size())); return R(p); }
is_absolute(str path) -> bool { std::string p = S(path); return !p.empty() && (p[0] == '/' || p[0] == '~'); }
same_file(str a, str b) -> bool { struct stat x, y; return stat(S(a).c_str(), &x) == 0 && stat(S(b).c_str(), &y) == 0 && x.st_ino == y.st_ino && x.st_dev == y.st_dev; }
file_age(str path) -> f64 { struct stat st; if (stat(S(path).c_str(), &st) != 0) return -1; return difftime(time(nullptr), st.st_mtime); }
dir_size(str path) -> i64 = dirBytes(S(path))
count_files(str path) -> i64 { int64_t n = 0; if (DIR* d = opendir(S(path).c_str())) { while (dirent* e = readdir(d)) { std::string nm = e->d_name; if (nm != "." && nm != "..") ++n; } closedir(d); } return n; }
disk_free(str path) -> i64 { struct statvfs v; return statvfs(S(path).c_str(), &v) == 0 ? (int64_t)v.f_bavail * (int64_t)v.f_frsize : -1; }
disk_total(str path) -> i64 { struct statvfs v; return statvfs(S(path).c_str(), &v) == 0 ? (int64_t)v.f_blocks * (int64_t)v.f_frsize : -1; }
chdir_to(str path) -> bool = chdir(S(path).c_str()) == 0
list_dirs(str path) -> sl { std::vector<std::string> v; if (DIR* d = opendir(S(path).c_str())) { while (dirent* e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != ".." && isDirP(S(path) + "/" + n)) v.push_back(n); } closedir(d); } std::sort(v.begin(), v.end()); return cxi_strlist_of(v); }
list_files(str path) -> sl { std::vector<std::string> v; if (DIR* d = opendir(S(path).c_str())) { while (dirent* e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != ".." && !isDirP(S(path) + "/" + n)) v.push_back(n); } closedir(d); } std::sort(v.begin(), v.end()); return cxi_strlist_of(v); }
find_files(str path, str ext) -> sl { std::vector<std::string> v; std::string e = S(ext); std::vector<std::string> stack{S(path)}; while (!stack.empty()) { std::string cur = stack.back(); stack.pop_back(); if (DIR* d = opendir(cur.c_str())) { while (dirent* en = readdir(d)) { std::string n = en->d_name; if (n == "." || n == "..") continue; std::string f = cur + "/" + n; if (isDirP(f)) stack.push_back(f); else if (e.empty() || (f.size() >= e.size() && f.compare(f.size() - e.size(), e.size(), e) == 0)) v.push_back(f); } closedir(d); } } std::sort(v.begin(), v.end()); return cxi_strlist_of(v); }
file_hash(str path) -> i64 { std::ifstream in(P(path), std::ios::binary); if (!in) return 0; uint64_t h = 1469598103934665603ULL; char buf[4096]; while (in.read(buf, sizeof buf) || in.gcount()) { for (std::streamsize i = 0; i < in.gcount(); ++i) { h ^= (unsigned char)buf[i]; h *= 1099511628211ULL; } } return (int64_t)h; }
replace_in_file(str path, str from, str to) -> i64 { std::string p = S(path); std::ifstream in(p, std::ios::binary); if (!in) return -1; std::stringstream ss; ss << in.rdbuf(); std::string t = ss.str(), a = S(from), b = S(to); int64_t n = 0; size_t pos = 0; if (a.empty()) return 0; while ((pos = t.find(a, pos)) != std::string::npos) { t.replace(pos, a.size(), b); pos += b.size(); ++n; } std::ofstream out(p, std::ios::binary); out << t; return n; }
