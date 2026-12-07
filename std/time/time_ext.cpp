// std/time — calendar fields, formatting, stopwatch.

#include "runtime/cxi_internal.h"

#include <chrono>
#include <ctime>

static struct tm local(int64_t ms) {
    time_t t = static_cast<time_t>(ms / 1000);
    struct tm r;
    localtime_r(&t, &r);
    return r;
}
static int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

extern "C" {

int64_t cxi_time_year() { return local(nowMs()).tm_year + 1900; }
int64_t cxi_time_month() { return local(nowMs()).tm_mon + 1; }
int64_t cxi_time_day() { return local(nowMs()).tm_mday; }
int64_t cxi_time_hour() { return local(nowMs()).tm_hour; }
int64_t cxi_time_minute() { return local(nowMs()).tm_min; }
int64_t cxi_time_second() { return local(nowMs()).tm_sec; }
int64_t cxi_time_weekday() { return local(nowMs()).tm_wday; }
int64_t cxi_time_yearday() { return local(nowMs()).tm_yday + 1; }

CxiStr* cxi_time_weekday_name(int64_t w) {
    static const char* n[] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
    return cxi_cstr_of(n[((w % 7) + 7) % 7]);
}

CxiStr* cxi_time_month_name(int64_t m) {
    static const char* n[] = {"January","February","March","April","May","June","July","August","September","October","November","December"};
    return cxi_cstr_of(n[(((m - 1) % 12) + 12) % 12]);
}

CxiStr* cxi_time_strftime(int64_t ms, CxiStr* fmt) {
    struct tm t = local(ms);
    char buf[512];
    size_t n = strftime(buf, sizeof buf, cxi_path_of(fmt).c_str(), &t);
    return cxi_str_new(buf, static_cast<int64_t>(n));
}

CxiStr* cxi_time_now_fmt(CxiStr* fmt) { return cxi_time_strftime(nowMs(), fmt); }

int64_t cxi_time_make(int64_t y, int64_t mo, int64_t d, int64_t h, int64_t mi, int64_t s) {
    struct tm t = {};
    t.tm_year = static_cast<int>(y - 1900); t.tm_mon = static_cast<int>(mo - 1); t.tm_mday = static_cast<int>(d);
    t.tm_hour = static_cast<int>(h); t.tm_min = static_cast<int>(mi); t.tm_sec = static_cast<int>(s);
    t.tm_isdst = -1;
    return static_cast<int64_t>(mktime(&t)) * 1000;
}

int32_t cxi_time_is_leap(int64_t y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int64_t cxi_time_days_in_month(int64_t y, int64_t m) {
    static const int d[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (m < 1 || m > 12) return 0;
    return m == 2 && cxi_time_is_leap(y) ? 29 : d[m - 1];
}

CxiStr* cxi_time_duration(int64_t ms) {
    int64_t s = ms / 1000, d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60;
    std::string r;
    if (d) r += std::to_string(d) + "d ";
    if (d || h) r += std::to_string(h) + "h ";
    if (d || h || m) r += std::to_string(m) + "m ";
    r += std::to_string(s % 60) + "s";
    return cxi_str_of(r);
}

// Stopwatch: clock() returns a monotonic timestamp in milliseconds.
double cxi_time_clock() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

} // extern "C"
