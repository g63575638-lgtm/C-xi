#include "runtime/cxi_internal.h"
#include <chrono>
#include <ctime>

extern "C" {

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------

int64_t cxi_time_now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

double cxi_time_now_s() {
    using namespace std::chrono;
    return duration_cast<duration<double>>(system_clock::now().time_since_epoch()).count();
}

static std::string formatTime(const char* fmt) {
    time_t now = time(nullptr);
    struct tm local;
    localtime_r(&now, &local);
    char buf[128];
    strftime(buf, sizeof(buf), fmt, &local);
    return std::string(buf);
}

CxiStr* cxi_time_date() { return cxi_str_new(formatTime("%Y-%m-%d").c_str(), 10); }

CxiStr* cxi_time_time() { return cxi_str_new(formatTime("%H:%M:%S").c_str(), 8); }

CxiStr* cxi_time_format(int64_t ms) {
    time_t t = static_cast<time_t>(ms / 1000);
    struct tm local;
    localtime_r(&t, &local);
    char buf[128];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &local);
    return cxi_str_new(buf, static_cast<int64_t>(strlen(buf)));
}

} // extern "C"
