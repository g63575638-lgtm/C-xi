#include "runtime/cxi_internal.h"
#include <unistd.h>
#include <string>

extern "C" {

// ---------------------------------------------------------------------------
// System
// ---------------------------------------------------------------------------

int g_cxi_argc = 0;
char** g_cxi_argv = nullptr;

CxiStr* cxi_sys_args() {
    CxiList* list = static_cast<CxiList*>(cxi_list_new(8));
    for (int i = 0; i < g_cxi_argc; ++i) {
        CxiStr* s = cxi_str_new(g_cxi_argv[i], static_cast<int64_t>(strlen(g_cxi_argv[i])));
        cxi_list_push(list, &s);
    }
    return reinterpret_cast<CxiStr*>(list);
}

CxiStr* cxi_sys_env(CxiStr* name) {
    const char* v = getenv(cxi_path_of(name).c_str());
    if (!v) return cxi_str_new("", 0);
    return cxi_str_new(v, static_cast<int64_t>(strlen(v)));
}

CxiStr* cxi_sys_cwd() {
    char buf[4096];
    if (!getcwd(buf, sizeof(buf))) return cxi_str_new("", 0);
    return cxi_str_new(buf, static_cast<int64_t>(strlen(buf)));
}

int64_t cxi_sys_cpu_count() {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? static_cast<int64_t>(n) : 1;
}

CxiStr* cxi_sys_os() {
#if defined(_WIN32)
    return cxi_str_new("windows", 7);
#elif defined(__APPLE__)
    return cxi_str_new("macos", 5);
#else
    return cxi_str_new("linux", 5);
#endif
}

int32_t cxi_sys_exec(CxiStr* cmd) {
    return ::system(cxi_path_of(cmd).c_str());
}

} // extern "C"
