@prefix cxi_tim_
@include <chrono>
@include <ctime>
@include <thread>
@include <cstring>
@code
using cxu::S;
static CxiStr* R(const std::string& s) { return cxi_str_of(s); }
static int64_t nowMsX() { using namespace std::chrono; return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count(); }
static int64_t civilDays(int64_t y, int64_t m, int64_t d) {   // days since 1970-01-01 (proleptic Gregorian)
    y -= m <= 2; int64_t era = (y >= 0 ? y : y - 399) / 400; int64_t yoe = y - era * 400;
    int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static void civilFromDays(int64_t z, int64_t& y, int64_t& m, int64_t& d) {
    z += 719468; int64_t era = (z >= 0 ? z : z - 146096) / 146097; int64_t doe = z - era * 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; y = yoe + era * 400;
    int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100); int64_t mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1; m = mp + (mp < 10 ? 3 : -9); y += m <= 2;
}
static int64_t g_watch = 0;
@end
unix_s() -> i64 = nowMsX() / 1000
unix_ms() -> i64 = nowMsX()
time_ns() -> i64 { using namespace std::chrono; return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count(); }
time_us() -> i64 { using namespace std::chrono; return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count(); }
clock_s() -> f64 { using namespace std::chrono; return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count() / 1e9; }
sleep_s(f64 seconds) { if (seconds > 0) std::this_thread::sleep_for(std::chrono::duration<double>(seconds)); }
sleep_us(i64 us) { if (us > 0) std::this_thread::sleep_for(std::chrono::microseconds(us)); }
stopwatch_start() { using namespace std::chrono; g_watch = duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count(); }
stopwatch_ms() -> f64 { using namespace std::chrono; return (duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count() - g_watch) / 1000.0; }
days_from_civil(i64 y, i64 m, i64 d) -> i64 = civilDays(y, m, d)
date_to_ms(i64 y, i64 m, i64 d) -> i64 = civilDays(y, m, d) * 86400000LL
year_of(i64 ms) -> i64 { int64_t y, m, d; int64_t days = ms / 86400000LL; if (ms % 86400000LL < 0) --days; civilFromDays(days, y, m, d); return y; }
month_of(i64 ms) -> i64 { int64_t y, m, d; int64_t days = ms / 86400000LL; if (ms % 86400000LL < 0) --days; civilFromDays(days, y, m, d); return m; }
day_of(i64 ms) -> i64 { int64_t y, m, d; int64_t days = ms / 86400000LL; if (ms % 86400000LL < 0) --days; civilFromDays(days, y, m, d); return d; }
weekday_of(i64 y, i64 m, i64 d) -> i64 { int64_t days = civilDays(y, m, d); int64_t w = (days + 4) % 7; return w < 0 ? w + 7 : w; }
add_days(i64 ms, i64 n) -> i64 = ms + n * 86400000LL
add_hours(i64 ms, i64 n) -> i64 = ms + n * 3600000LL
add_minutes(i64 ms, i64 n) -> i64 = ms + n * 60000LL
add_months(i64 ms, i64 n) -> i64 { int64_t days = ms / 86400000LL, rest = ms % 86400000LL; if (rest < 0) { rest += 86400000LL; --days; } int64_t y, m, d; civilFromDays(days, y, m, d); int64_t t = (y * 12 + (m - 1)) + n; y = t >= 0 ? t / 12 : -((-t + 11) / 12); m = t - y * 12 + 1; static const int dm[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}; int64_t md = dm[m - 1] + ((m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) ? 1 : 0); if (d > md) d = md; return civilDays(y, m, d) * 86400000LL + rest; }
diff_days(i64 a, i64 b) -> i64 = (b - a) / 86400000LL
diff_seconds(i64 a, i64 b) -> f64 = (b - a) / 1000.0
is_weekend(i64 ms) -> bool { int64_t days = ms / 86400000LL; if (ms % 86400000LL < 0) --days; int64_t w = (days + 4) % 7; if (w < 0) w += 7; return w == 0 || w == 6; }
week_of_year(i64 y, i64 m, i64 d) -> i64 { int64_t days = civilDays(y, m, d); int64_t yd1 = days - civilDays(y, 1, 1) + 1; int64_t wi = (((days + 3) % 7) + 7) % 7 + 1; int64_t w = (yd1 - wi + 10) / 7; auto has53 = [](int64_t yy) { int64_t j1 = (((civilDays(yy, 1, 1) + 3) % 7) + 7) % 7 + 1; bool leap = (yy % 4 == 0 && yy % 100 != 0) || yy % 400 == 0; return j1 == 4 || (leap && j1 == 3); }; if (w < 1) return has53(y - 1) ? 53 : 52; if (w == 53 && !has53(y)) return 1; return w; }
quarter_of(i64 month) -> i64 = (month - 1) / 3 + 1
iso8601(i64 ms) -> str { time_t t = (time_t)(ms / 1000); struct tm r; gmtime_r(&t, &r); char b[40]; strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &r); return R(b); }
parse_date(str s) -> i64 { std::string t = S(s); int y = 0, mo = 1, d = 1, h = 0, mi = 0, se = 0; int n = sscanf(t.c_str(), "%d-%d-%d%*[T ]%d:%d:%d", &y, &mo, &d, &h, &mi, &se); if (n < 3) return -1; return civilDays(y, mo, d) * 86400000LL + (int64_t)h * 3600000LL + (int64_t)mi * 60000LL + (int64_t)se * 1000LL; }
human_duration(i64 ms) -> str { bool neg = ms < 0; if (neg) ms = -ms; int64_t s = ms / 1000; int64_t d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60, sec = s % 60; std::string r; if (d) r += std::to_string(d) + "d "; if (h) r += std::to_string(h) + "h "; if (m) r += std::to_string(m) + "m "; if (sec || r.empty()) r += std::to_string(sec) + "s"; while (!r.empty() && r.back() == ' ') r.pop_back(); return R((neg ? "-" : "") + r); }
clock_str(f64 seconds) -> str { int64_t s = (int64_t)(seconds < 0 ? 0 : seconds); char b[32]; if (s >= 3600) snprintf(b, sizeof b, "%lld:%02lld:%02lld", (long long)(s / 3600), (long long)(s / 60 % 60), (long long)(s % 60)); else snprintf(b, sizeof b, "%lld:%02lld", (long long)(s / 60), (long long)(s % 60)); return R(b); }
utc_offset_minutes() -> i64 { time_t t = time(nullptr); struct tm r; localtime_r(&t, &r); return (int64_t)(r.tm_gmtoff / 60); }
time_ago(i64 ms_ago) -> str { int64_t s = ms_ago / 1000; if (s < 5) return R("just now"); if (s < 60) return R(std::to_string(s) + " seconds ago"); if (s < 3600) return R(std::to_string(s / 60) + " minutes ago"); if (s < 86400) return R(std::to_string(s / 3600) + " hours ago"); return R(std::to_string(s / 86400) + " days ago"); }
