// std/system — process, environment and desktop helpers.

#include "runtime/cxi_internal.h"

#include <array>
#include <cstdio>
#include <pwd.h>
#include <sys/wait.h>
#include <unistd.h>

static std::string S(CxiStr* s) { return cxi_path_of(s); }

extern "C" {

int64_t cxi_sys_pid() { return getpid(); }

CxiStr* cxi_sys_hostname() { char b[256]; if (gethostname(b, sizeof b) != 0) b[0] = 0; return cxi_cstr_of(b); }

CxiStr* cxi_sys_username() {
    struct passwd* pw = getpwuid(getuid());
    return cxi_cstr_of(pw ? pw->pw_name : getenv("USER"));
}

CxiStr* cxi_sys_home() { const char* h = getenv("HOME"); return cxi_cstr_of(h ? h : "/"); }

void cxi_sys_set_env(CxiStr* n, CxiStr* v) { setenv(S(n).c_str(), S(v).c_str(), 1); }

int32_t cxi_sys_has_env(CxiStr* n) { return getenv(S(n).c_str()) ? 1 : 0; }

CxiStr* cxi_sys_capture(CxiStr* cmd) {
    FILE* p = popen(S(cmd).c_str(), "r");
    if (!p) { cxi_raise_cstr("cannot run command"); return cxi_str_of(""); }
    std::string out;
    std::array<char, 4096> buf;
    size_t n;
    while ((n = fread(buf.data(), 1, buf.size(), p)) > 0) out.append(buf.data(), n);
    pclose(p);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return cxi_str_of(out);
}

int32_t cxi_sys_which(CxiStr* prog) {
    std::string cmd = "command -v '" + S(prog) + "' >/dev/null 2>&1";
    return ::system(cmd.c_str()) == 0 ? 1 : 0;
}

// Starts a command in the background (does not wait).
void cxi_sys_spawn(CxiStr* cmd) {
    std::string c = S(cmd) + " >/dev/null 2>&1 &";
    if (::system(c.c_str()) != 0) cxi_raise_cstr("cannot start process");
}

void cxi_sys_open(CxiStr* target) {
    std::string c = "xdg-open '" + S(target) + "' >/dev/null 2>&1 &";
    if (::system(c.c_str()) != 0) cxi_raise_cstr("cannot open (xdg-open is not available)");
}

void cxi_sys_notify(CxiStr* title, CxiStr* body) {
    std::string c = "notify-send '" + S(title) + "' '" + S(body) + "' >/dev/null 2>&1";
    if (::system(c.c_str()) != 0) fputc('\a', stdout);
}

CxiStr* cxi_sys_arch() { return cxi_cstr_of("x86_64"); }

int64_t cxi_sys_memory_mb() {
    long pages = sysconf(_SC_PHYS_PAGES), size = sysconf(_SC_PAGE_SIZE);
    return pages > 0 && size > 0 ? static_cast<int64_t>(pages) * size / (1024 * 1024) : 0;
}

int32_t cxi_sys_is_root() { return geteuid() == 0 ? 1 : 0; }

CxiStr* cxi_sys_clipboard_get() {
    FILE* p = popen("xclip -selection clipboard -o 2>/dev/null || wl-paste 2>/dev/null", "r");
    std::string out; char b[1024]; size_t n;
    if (p) { while ((n = fread(b, 1, sizeof b, p)) > 0) out.append(b, n); pclose(p); }
    return cxi_str_of(out);
}

void cxi_sys_clipboard_set(CxiStr* text) {
    FILE* p = popen("xclip -selection clipboard 2>/dev/null || wl-copy 2>/dev/null", "w");
    if (p) { std::string t = S(text); fwrite(t.data(), 1, t.size(), p); pclose(p); }
}

} // extern "C"
