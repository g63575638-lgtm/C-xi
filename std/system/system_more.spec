@prefix cxi_sm_
@include <unistd.h>
@include <signal.h>
@include <sys/utsname.h>
@include <sys/resource.h>
@include <sys/time.h>
@include <cstring>
@include <thread>
@code
using cxu::S;
static CxiStr* R(const std::string& s) { return cxi_str_of(s); }
extern char** environ;
static double peakMem() {
    struct rusage r; getrusage(RUSAGE_SELF, &r);
#ifdef __APPLE__
    return r.ru_maxrss / 1048576.0;
#else
    return r.ru_maxrss / 1024.0;
#endif
}
static std::string runCapture(const std::string& cmd) {
    std::string out; FILE* f = popen(cmd.c_str(), "r"); if (!f) return out;
    char buf[512]; size_t n; while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n); pclose(f);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
}
@end
env_or(str name, str fallback) -> str { const char* v = getenv(S(name).c_str()); return v ? R(v) : fallback; }
env_all() -> sl { std::vector<std::string> v; for (char** e = environ; e && *e; ++e) v.push_back(*e); std::sort(v.begin(), v.end()); return cxi_strlist_of(v); }
unset_env(str name) { unsetenv(S(name).c_str()); }
env_int(str name, i64 fallback) -> i64 { const char* v = getenv(S(name).c_str()); if (!v) return fallback; char* e = nullptr; long long r = strtoll(v, &e, 10); return (e && *e == 0) ? (int64_t)r : fallback; }
env_bool(str name) -> bool { const char* v = getenv(S(name).c_str()); if (!v) return false; std::string s = v; for (char& c : s) c = (char)tolower((unsigned char)c); return s == "1" || s == "true" || s == "yes" || s == "on"; }
os_name() -> str { struct utsname u; if (uname(&u) != 0) return R("unknown"); return R(u.sysname); }
os_release() -> str { struct utsname u; if (uname(&u) != 0) return R("unknown"); return R(u.release); }
machine() -> str { struct utsname u; if (uname(&u) != 0) return R("unknown"); return R(u.machine); }
is_mac() -> bool { struct utsname u; return uname(&u) == 0 && std::string(u.sysname) == "Darwin"; }
is_linux() -> bool { struct utsname u; return uname(&u) == 0 && std::string(u.sysname) == "Linux"; }
cpu_threads() -> i64 = (int64_t)std::thread::hardware_concurrency()
parent_pid() -> i64 = (int64_t)getppid()
user_id() -> i64 = (int64_t)getuid()
cpu_time_ms() -> f64 { struct rusage r; getrusage(RUSAGE_SELF, &r); return r.ru_utime.tv_sec * 1000.0 + r.ru_utime.tv_usec / 1000.0 + r.ru_stime.tv_sec * 1000.0 + r.ru_stime.tv_usec / 1000.0; }
peak_memory_mb() -> f64 = peakMem()
run_capture(str cmd) -> str = R(runCapture(S(cmd)))
run_lines(str cmd) -> sl { std::vector<std::string> v; std::string out = runCapture(S(cmd)), cur; for (char c : out) { if (c == '\n') { v.push_back(cur); cur.clear(); } else cur += c; } if (!cur.empty()) v.push_back(cur); return cxi_strlist_of(v); }
run_ok(str cmd) -> bool = std::system(S(cmd).c_str()) == 0
kill_pid(i64 pid) -> bool = kill((pid_t)pid, SIGTERM) == 0
is_running(i64 pid) -> bool = kill((pid_t)pid, 0) == 0
beep() { fputs("\a", stdout); fflush(stdout); }
bell() { fputs("\a", stderr); fflush(stderr); }
tty_width() -> i64 { const char* c = getenv("COLUMNS"); if (c) return atoi(c); return 80; }
is_stdin_tty() -> bool = isatty(0) != 0
is_stdout_tty() -> bool = isatty(1) != 0
exit_with(i64 code, str message) { if (!S(message).empty()) fprintf(code == 0 ? stdout : stderr, "%s\n", S(message).c_str()); fflush(stdout); exit((int)code); }
