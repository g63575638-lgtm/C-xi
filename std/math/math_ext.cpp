// std/math — extended math: trigonometry, number theory, statistics, bit ops.

#include "runtime/cxi_internal.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

static std::vector<double> floats(void* l) {
    CxiList* list = static_cast<CxiList*>(l);
    std::vector<double> v;
    if (list) for (int64_t i = 0; i < list->len; ++i)
        v.push_back(*reinterpret_cast<double*>(list->data + i * list->elemSize));
    return v;
}

extern "C" {

double cxi_asin(double v) { return std::asin(v); }
double cxi_acos(double v) { return std::acos(v); }
double cxi_atan(double v) { return std::atan(v); }
double cxi_atan2(double y, double x) { return std::atan2(y, x); }
double cxi_sinh(double v) { return std::sinh(v); }
double cxi_cosh(double v) { return std::cosh(v); }
double cxi_tanh(double v) { return std::tanh(v); }
double cxi_cbrt(double v) { return std::cbrt(v); }
double cxi_trunc(double v) { return std::trunc(v); }
double cxi_fract(double v) { return v - std::floor(v); }
double cxi_ln(double v) { return std::log(v); }
double cxi_log_base(double v, double b) { return std::log(v) / std::log(b); }
double cxi_radians(double d) { return d * 3.14159265358979323846 / 180.0; }
double cxi_degrees(double r) { return r * 180.0 / 3.14159265358979323846; }

int64_t cxi_gcd(int64_t a, int64_t b) {
    a = a < 0 ? -a : a; b = b < 0 ? -b : b;
    while (b) { int64_t t = a % b; a = b; b = t; }
    return a;
}

int64_t cxi_lcm(int64_t a, int64_t b) {
    if (a == 0 || b == 0) return 0;
    int64_t g = cxi_gcd(a, b);
    int64_t r = (a / g) * b;
    return r < 0 ? -r : r;
}

int64_t cxi_factorial(int64_t n) {
    if (n < 0) { cxi_raise_cstr("factorial of a negative number"); return 0; }
    if (n > 20) { cxi_raise_cstr("factorial overflow (n > 20)"); return 0; }
    int64_t r = 1;
    for (int64_t i = 2; i <= n; ++i) r *= i;
    return r;
}

int64_t cxi_fib(int64_t n) {
    if (n < 0) { cxi_raise_cstr("fib of a negative number"); return 0; }
    if (n > 92) { cxi_raise_cstr("fib overflow (n > 92)"); return 0; }
    int64_t a = 0, b = 1;
    for (int64_t i = 0; i < n; ++i) { int64_t t = a + b; a = b; b = t; }
    return a;
}

int32_t cxi_is_prime(int64_t n) {
    if (n < 2) return 0;
    if (n < 4) return 1;
    if (n % 2 == 0 || n % 3 == 0) return 0;
    for (int64_t i = 5; i * i <= n; i += 6)
        if (n % i == 0 || n % (i + 2) == 0) return 0;
    return 1;
}

int64_t cxi_next_prime(int64_t n) {
    int64_t c = n + 1;
    if (c < 2) c = 2;
    while (!cxi_is_prime(c)) ++c;
    return c;
}

int64_t cxi_powi(int64_t b, int64_t e) {
    if (e < 0) { cxi_raise_cstr("powi: negative exponent"); return 0; }
    int64_t r = 1;
    while (e) { if (e & 1) r *= b; b *= b; e >>= 1; }
    return r;
}

int64_t cxi_powmod(int64_t b, int64_t e, int64_t m) {
    if (m <= 0 || e < 0) { cxi_raise_cstr("powmod: bad arguments"); return 0; }
    __int128 r = 1, x = ((b % m) + m) % m;
    while (e) { if (e & 1) r = r * x % m; x = x * x % m; e >>= 1; }
    return static_cast<int64_t>(r);
}

int64_t cxi_isqrt(int64_t n) {
    if (n < 0) { cxi_raise_cstr("isqrt of a negative number"); return 0; }
    int64_t r = static_cast<int64_t>(std::sqrt(static_cast<double>(n)));
    while (r * r > n) --r;
    while ((r + 1) * (r + 1) <= n) ++r;
    return r;
}

int64_t cxi_digit_sum(int64_t n) {
    n = n < 0 ? -n : n;
    int64_t s = 0;
    while (n) { s += n % 10; n /= 10; }
    return s;
}

int64_t cxi_binomial(int64_t n, int64_t k) {
    if (k < 0 || k > n) return 0;
    k = std::min(k, n - k);
    __int128 r = 1;
    for (int64_t i = 1; i <= k; ++i) r = r * (n - k + i) / i;
    return static_cast<int64_t>(r);
}

int64_t cxi_bit_and(int64_t a, int64_t b) { return a & b; }
int64_t cxi_bit_or(int64_t a, int64_t b) { return a | b; }
int64_t cxi_bit_xor(int64_t a, int64_t b) { return a ^ b; }
int64_t cxi_bit_not(int64_t a) { return ~a; }
int64_t cxi_bit_shl(int64_t a, int64_t n) { return n >= 64 || n < 0 ? 0 : static_cast<int64_t>(static_cast<uint64_t>(a) << n); }
int64_t cxi_bit_shr(int64_t a, int64_t n) { return n >= 64 || n < 0 ? 0 : static_cast<int64_t>(static_cast<uint64_t>(a) >> n); }
int64_t cxi_popcount(int64_t a) { return __builtin_popcountll(static_cast<uint64_t>(a)); }
int32_t cxi_bit_test(int64_t a, int64_t n) { return n >= 0 && n < 64 && ((a >> n) & 1); }

double cxi_smoothstep(double a, double b, double x) {
    double t = std::clamp((x - a) / (b - a), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}

double cxi_map_range(double v, double a1, double a2, double b1, double b2) {
    if (a1 == a2) return b1;
    return b1 + (v - a1) * (b2 - b1) / (a2 - a1);
}

double cxi_inv_lerp(double a, double b, double v) { return a == b ? 0 : (v - a) / (b - a); }

double cxi_approach(double cur, double target, double step) {
    if (cur < target) return std::min(cur + step, target);
    return std::max(cur - step, target);
}

int32_t cxi_approx_eq(double a, double b, double eps) { return std::fabs(a - b) <= eps; }

double cxi_round_to(double v, int64_t digits) {
    double p = std::pow(10.0, static_cast<double>(digits));
    return std::round(v * p) / p;
}

double cxi_stat_mean(void* l) {
    auto v = floats(l);
    if (v.empty()) return 0;
    return std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size());
}

double cxi_stat_median(void* l) {
    auto v = floats(l);
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    size_t n = v.size();
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

double cxi_stat_variance(void* l) {
    auto v = floats(l);
    if (v.empty()) return 0;
    double m = std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size());
    double s = 0;
    for (double x : v) s += (x - m) * (x - m);
    return s / static_cast<double>(v.size());
}

double cxi_stat_stddev(void* l) { return std::sqrt(cxi_stat_variance(l)); }

double cxi_stat_percentile(void* l, double p) {
    auto v = floats(l);
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    p = std::clamp(p, 0.0, 100.0) / 100.0 * static_cast<double>(v.size() - 1);
    size_t lo = static_cast<size_t>(std::floor(p)), hi = static_cast<size_t>(std::ceil(p));
    return v[lo] + (v[hi] - v[lo]) * (p - static_cast<double>(lo));
}

} // extern "C"
