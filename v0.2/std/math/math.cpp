#include "runtime/cxi_internal.h"

#include <cmath>

extern "C" {

// ---------------------------------------------------------------------------
// Math
// ---------------------------------------------------------------------------

int64_t cxi_abs_i64(int64_t v) { return v < 0 ? -v : v; }
double cxi_abs_f64(double v) { return fabs(v); }
double cxi_sqrt(double v) { return sqrt(v); }
double cxi_pow(double a, double b) { return pow(a, b); }
double cxi_root(double a, double b) { return pow(a, 1.0 / b); }
double cxi_sin(double v) { return sin(v); }
double cxi_cos(double v) { return cos(v); }
double cxi_tan(double v) { return tan(v); }
double cxi_floor(double v) { return floor(v); }
double cxi_ceil(double v) { return ceil(v); }
double cxi_round(double v) { return round(v); }
int64_t cxi_min_i64(int64_t a, int64_t b) { return a < b ? a : b; }
double cxi_min_f64(double a, double b) { return a < b ? a : b; }
int64_t cxi_max_i64(int64_t a, int64_t b) { return a > b ? a : b; }
double cxi_max_f64(double a, double b) { return a > b ? a : b; }
int64_t cxi_clamp_i64(int64_t v, int64_t lo, int64_t hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
double cxi_clamp_f64(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
double cxi_hypot(double a, double b) { return hypot(a, b); }
double cxi_log10(double v) { return log10(v); }
double cxi_log2(double v) { return log2(v); }
double cxi_exp(double v) { return exp(v); }
int64_t cxi_mod_i64(int64_t a, int64_t b) { return b == 0 ? 0 : a % b; }
double cxi_mod_f64(double a, double b) { return fmod(a, b); }
int64_t cxi_sign_i64(int64_t v) { return v < 0 ? -1 : (v > 0 ? 1 : 0); }
double cxi_sign_f64(double v) { return v < 0 ? -1.0 : (v > 0 ? 1.0 : 0.0); }
double cxi_lerp(double a, double b, double t) { return a + (b - a) * t; }
int32_t cxi_is_nan(double v) { return std::isnan(v) ? 1 : 0; }
int32_t cxi_is_inf(double v) { return std::isinf(v) ? 1 : 0; }
double cxi_fmod(double a, double b) { return fmod(a, b); }

} // extern "C"
