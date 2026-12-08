// std/math — noise (Perlin, simplex, value, cellular), number lists, numeric calculus.

#include "std/common/cxi_util.h"

#include <cmath>
#include <numeric>

namespace {

uint8_t g_perm[512];
bool g_permReady = false;
int64_t g_seed = 0;

void buildPerm(int64_t seed) {
    uint8_t p[256];
    for (int i = 0; i < 256; ++i) p[i] = static_cast<uint8_t>(i);
    uint64_t s = static_cast<uint64_t>(seed) * 6364136223846793005ULL + 1442695040888963407ULL;
    for (int i = 255; i > 0; --i) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        int j = static_cast<int>((s >> 33) % static_cast<uint64_t>(i + 1));
        std::swap(p[i], p[j]);
    }
    for (int i = 0; i < 512; ++i) g_perm[i] = p[i & 255];
    g_permReady = true;
    g_seed = seed;
}

inline void ensurePerm() { if (!g_permReady) buildPerm(0); }
inline double fade(double t) { return t * t * t * (t * (t * 6 - 15) + 10); }
inline double lerpd(double a, double b, double t) { return a + (b - a) * t; }
inline double grad3(int h, double x, double y, double z) {
    h &= 15;
    double u = h < 8 ? x : y, v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
    return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
}

double perlin3(double x, double y, double z) {
    ensurePerm();
    int X = static_cast<int>(std::floor(x)) & 255, Y = static_cast<int>(std::floor(y)) & 255, Z = static_cast<int>(std::floor(z)) & 255;
    x -= std::floor(x); y -= std::floor(y); z -= std::floor(z);
    double u = fade(x), v = fade(y), w = fade(z);
    const uint8_t* p = g_perm;
    int A = p[X] + Y, AA = p[A] + Z, AB = p[A + 1] + Z, B = p[X + 1] + Y, BA = p[B] + Z, BB = p[B + 1] + Z;
    return lerpd(lerpd(lerpd(grad3(p[AA], x, y, z), grad3(p[BA], x - 1, y, z), u), lerpd(grad3(p[AB], x, y - 1, z), grad3(p[BB], x - 1, y - 1, z), u), v),
                 lerpd(lerpd(grad3(p[AA + 1], x, y, z - 1), grad3(p[BA + 1], x - 1, y, z - 1), u), lerpd(grad3(p[AB + 1], x, y - 1, z - 1), grad3(p[BB + 1], x - 1, y - 1, z - 1), u), v), w);
}

double hashf(int64_t x, int64_t y, int64_t z) {
    uint64_t h = static_cast<uint64_t>(x) * 0x9E3779B97F4A7C15ULL ^ (static_cast<uint64_t>(y) + 0x7F4A7C15ULL) * 0xC2B2AE3D27D4EB4FULL ^ (static_cast<uint64_t>(z) + 0x1B873593ULL) * 0x165667B19E3779F9ULL ^ static_cast<uint64_t>(g_seed) * 0x27D4EB2F165667C5ULL;
    h ^= h >> 33; h *= 0xFF51AFD7ED558CCDULL; h ^= h >> 33; h *= 0xC4CEB9FE1A85EC53ULL; h ^= h >> 33;
    return static_cast<double>(h >> 11) / 9007199254740992.0;   // 0..1
}

double valueNoise2(double x, double y) {
    int64_t xi = static_cast<int64_t>(std::floor(x)), yi = static_cast<int64_t>(std::floor(y));
    double fx = fade(x - std::floor(x)), fy = fade(y - std::floor(y));
    double a = hashf(xi, yi, 0), b = hashf(xi + 1, yi, 0), c = hashf(xi, yi + 1, 0), d = hashf(xi + 1, yi + 1, 0);
    return lerpd(lerpd(a, b, fx), lerpd(c, d, fx), fy) * 2 - 1;
}

double simplex2(double xin, double yin) {
    ensurePerm();
    static const double F2 = 0.5 * (std::sqrt(3.0) - 1.0), G2 = (3.0 - std::sqrt(3.0)) / 6.0;
    static const int grad[12][2] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}, {1, 0}, {-1, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0, 1}, {0, -1}};
    double s = (xin + yin) * F2;
    int i = static_cast<int>(std::floor(xin + s)), j = static_cast<int>(std::floor(yin + s));
    double t = (i + j) * G2, x0 = xin - (i - t), y0 = yin - (j - t);
    int i1 = x0 > y0 ? 1 : 0, j1 = x0 > y0 ? 0 : 1;
    double x1 = x0 - i1 + G2, y1 = y0 - j1 + G2, x2 = x0 - 1 + 2 * G2, y2 = y0 - 1 + 2 * G2;
    int ii = i & 255, jj = j & 255;
    auto corner = [&](double x, double y, int gi) {
        double tt = 0.5 - x * x - y * y;
        if (tt < 0) return 0.0;
        tt *= tt;
        return tt * tt * (grad[gi % 12][0] * x + grad[gi % 12][1] * y);
    };
    double n0 = corner(x0, y0, g_perm[ii + g_perm[jj]]);
    double n1 = corner(x1, y1, g_perm[ii + i1 + g_perm[jj + j1]]);
    double n2 = corner(x2, y2, g_perm[ii + 1 + g_perm[jj + 1]]);
    return 70.0 * (n0 + n1 + n2);
}

double worley2(double x, double y) {
    int64_t xi = static_cast<int64_t>(std::floor(x)), yi = static_cast<int64_t>(std::floor(y));
    double best = 1e9;
    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
        int64_t cx = xi + dx, cy = yi + dy;
        double px = cx + hashf(cx, cy, 1), py = cy + hashf(cx, cy, 2);
        double d = (px - x) * (px - x) + (py - y) * (py - y);
        if (d < best) best = d;
    }
    return std::min(1.0, std::sqrt(best));
}

}  // namespace

// Exposed to other runtime modules (3d terrain, textures).
double cxi_noise_perlin2(double x, double y) { return perlin3(x, y, 0.37); }
double cxi_noise_fbm2(double x, double y, int octaves, double lac, double gain) {
    double sum = 0, amp = 1, freq = 1, norm = 0;
    for (int i = 0; i < octaves; ++i) { sum += amp * perlin3(x * freq, y * freq, 0.37 + i * 1.7); norm += amp; amp *= gain; freq *= lac; }
    return norm > 0 ? sum / norm : 0;
}

extern "C" {

void cxi_mm_noise_seed(int64_t seed) { buildPerm(seed); }
double cxi_mm_noise1(double x) { return perlin3(x, 0.31, 0.77); }
double cxi_mm_noise2(double x, double y) { return perlin3(x, y, 0.37); }
double cxi_mm_noise3(double x, double y, double z) { return perlin3(x, y, z); }
double cxi_mm_perlin(double x, double y) { return perlin3(x, y, 0.37); }
double cxi_mm_fbm2(double x, double y, int64_t octaves, double lacunarity, double gain) { return cxi_noise_fbm2(x, y, static_cast<int>(std::clamp<int64_t>(octaves, 1, 16)), lacunarity, gain); }
double cxi_mm_fbm3(double x, double y, double z, int64_t octaves, double lacunarity, double gain) {
    double sum = 0, amp = 1, freq = 1, norm = 0;
    for (int64_t i = 0; i < std::clamp<int64_t>(octaves, 1, 16); ++i) { sum += amp * perlin3(x * freq, y * freq, z * freq); norm += amp; amp *= gain; freq *= lacunarity; }
    return norm > 0 ? sum / norm : 0;
}
double cxi_mm_ridged2(double x, double y, int64_t octaves, double lacunarity, double gain) {
    double sum = 0, amp = 1, freq = 1, norm = 0;
    for (int64_t i = 0; i < std::clamp<int64_t>(octaves, 1, 16); ++i) { double n = 1.0 - std::fabs(perlin3(x * freq, y * freq, 0.37 + i)); sum += amp * n * n; norm += amp; amp *= gain; freq *= lacunarity; }
    return norm > 0 ? (sum / norm) * 2 - 1 : 0;
}
double cxi_mm_turbulence2(double x, double y, int64_t octaves) {
    double sum = 0, amp = 1, freq = 1, norm = 0;
    for (int64_t i = 0; i < std::clamp<int64_t>(octaves, 1, 16); ++i) { sum += amp * std::fabs(perlin3(x * freq, y * freq, 0.37 + i)); norm += amp; amp *= 0.5; freq *= 2; }
    return norm > 0 ? sum / norm : 0;
}
double cxi_mm_value_noise(double x, double y) { return valueNoise2(x, y); }
double cxi_mm_simplex(double x, double y) { return simplex2(x, y); }
double cxi_mm_cellular(double x, double y) { return worley2(x, y); }
double cxi_mm_hash2(int64_t x, int64_t y) { return hashf(x, y, 0); }
double cxi_mm_hash3(int64_t x, int64_t y, int64_t z) { return hashf(x, y, z); }

// ---- lists of numbers ------------------------------------------------------------------------------------
double cxi_mm_product(CxF64List l) { double p = 1; for (double d : cxu::floatsOf(l)) p *= d; return p; }
CxF64List cxi_mm_cumsum(CxF64List l) { auto v = cxu::floatsOf(l); double s = 0; for (double& d : v) { s += d; d = s; } return cxu::listOfFloats(v); }
CxF64List cxi_mm_diff(CxF64List l) { auto v = cxu::floatsOf(l); std::vector<double> r; for (size_t i = 1; i < v.size(); ++i) r.push_back(v[i] - v[i - 1]); return cxu::listOfFloats(r); }
double cxi_mm_dot(CxF64List a, CxF64List b) { auto x = cxu::floatsOf(a), y = cxu::floatsOf(b); double s = 0; for (size_t i = 0; i < std::min(x.size(), y.size()); ++i) s += x[i] * y[i]; return s; }
double cxi_mm_norm(CxF64List a) { double s = 0; for (double d : cxu::floatsOf(a)) s += d * d; return std::sqrt(s); }
CxF64List cxi_mm_normalize(CxF64List a) { auto v = cxu::floatsOf(a); double s = 0; for (double d : v) s += d * d; s = std::sqrt(s); if (s > 0) for (double& d : v) d /= s; return cxu::listOfFloats(v); }
CxF64List cxi_mm_linspace(double a, double b, int64_t n) { std::vector<double> v; for (int64_t i = 0; i < n; ++i) v.push_back(n == 1 ? a : a + (b - a) * static_cast<double>(i) / static_cast<double>(n - 1)); return cxu::listOfFloats(v); }
CxF64List cxi_mm_arange(double a, double b, double step) { std::vector<double> v; if (step == 0) return cxu::listOfFloats(v); for (double x = a; step > 0 ? x < b : x > b; x += step) { v.push_back(x); if (v.size() > 50000000) break; } return cxu::listOfFloats(v); }
CxIntList cxi_mm_histogram(CxF64List l, int64_t bins) {
    auto v = cxu::floatsOf(l); std::vector<int64_t> h(static_cast<size_t>(std::max<int64_t>(1, bins)), 0);
    if (v.empty()) return cxu::listOfInts(h);
    double lo = *std::min_element(v.begin(), v.end()), hi = *std::max_element(v.begin(), v.end());
    for (double d : v) { size_t k = hi > lo ? static_cast<size_t>((d - lo) / (hi - lo) * static_cast<double>(h.size())) : 0; if (k >= h.size()) k = h.size() - 1; ++h[k]; }
    return cxu::listOfInts(h);
}
double cxi_mm_covariance(CxF64List a, CxF64List b) {
    auto x = cxu::floatsOf(a), y = cxu::floatsOf(b); size_t n = std::min(x.size(), y.size()); if (n < 2) return 0;
    double mx = 0, my = 0; for (size_t i = 0; i < n; ++i) { mx += x[i]; my += y[i]; } mx /= static_cast<double>(n); my /= static_cast<double>(n);
    double s = 0; for (size_t i = 0; i < n; ++i) s += (x[i] - mx) * (y[i] - my); return s / static_cast<double>(n - 1);
}
double cxi_mm_correlation(CxF64List a, CxF64List b) {
    auto x = cxu::floatsOf(a), y = cxu::floatsOf(b); size_t n = std::min(x.size(), y.size()); if (n < 2) return 0;
    double mx = 0, my = 0; for (size_t i = 0; i < n; ++i) { mx += x[i]; my += y[i]; } mx /= static_cast<double>(n); my /= static_cast<double>(n);
    double sxy = 0, sxx = 0, syy = 0; for (size_t i = 0; i < n; ++i) { sxy += (x[i] - mx) * (y[i] - my); sxx += (x[i] - mx) * (x[i] - mx); syy += (y[i] - my) * (y[i] - my); }
    return (sxx > 0 && syy > 0) ? sxy / std::sqrt(sxx * syy) : 0;
}
double cxi_mm_linreg_slope(CxF64List a, CxF64List b) {
    auto x = cxu::floatsOf(a), y = cxu::floatsOf(b); size_t n = std::min(x.size(), y.size()); if (n < 2) return 0;
    double mx = 0, my = 0; for (size_t i = 0; i < n; ++i) { mx += x[i]; my += y[i]; } mx /= static_cast<double>(n); my /= static_cast<double>(n);
    double sxy = 0, sxx = 0; for (size_t i = 0; i < n; ++i) { sxy += (x[i] - mx) * (y[i] - my); sxx += (x[i] - mx) * (x[i] - mx); }
    return sxx > 0 ? sxy / sxx : 0;
}
double cxi_mm_linreg_intercept(CxF64List a, CxF64List b) {
    auto x = cxu::floatsOf(a), y = cxu::floatsOf(b); size_t n = std::min(x.size(), y.size()); if (n < 2) return 0;
    double mx = 0, my = 0; for (size_t i = 0; i < n; ++i) { mx += x[i]; my += y[i]; } mx /= static_cast<double>(n); my /= static_cast<double>(n);
    double sxy = 0, sxx = 0; for (size_t i = 0; i < n; ++i) { sxy += (x[i] - mx) * (y[i] - my); sxx += (x[i] - mx) * (x[i] - mx); }
    return my - (sxx > 0 ? sxy / sxx : 0) * mx;
}
CxF64List cxi_mm_moving_average(CxF64List l, int64_t w) {
    auto v = cxu::floatsOf(l); std::vector<double> r; if (w < 1) w = 1;
    for (size_t i = 0; i < v.size(); ++i) { size_t a = i + 1 >= static_cast<size_t>(w) ? i + 1 - static_cast<size_t>(w) : 0; double s = 0; for (size_t k = a; k <= i; ++k) s += v[k]; r.push_back(s / static_cast<double>(i - a + 1)); }
    return cxu::listOfFloats(r);
}
double cxi_mm_interp(double x, CxF64List xs, CxF64List ys) {
    auto a = cxu::floatsOf(xs), b = cxu::floatsOf(ys); size_t n = std::min(a.size(), b.size()); if (n == 0) return 0; if (n == 1 || x <= a[0]) return b[0]; if (x >= a[n - 1]) return b[n - 1];
    for (size_t i = 1; i < n; ++i) if (x <= a[i]) { double t = (x - a[i - 1]) / (a[i] - a[i - 1]); return b[i - 1] + (b[i] - b[i - 1]) * t; }
    return b[n - 1];
}
double cxi_mm_poly_eval(CxF64List coeffs, double x) { auto c = cxu::floatsOf(coeffs); double r = 0; for (double d : c) r = r * x + d; return r; }
double cxi_mm_range_of(CxF64List l) { auto v = cxu::floatsOf(l); if (v.empty()) return 0; return *std::max_element(v.begin(), v.end()) - *std::min_element(v.begin(), v.end()); }
double cxi_mm_zscore(double x, CxF64List l) { auto v = cxu::floatsOf(l); if (v.size() < 2) return 0; double m = 0; for (double d : v) m += d; m /= static_cast<double>(v.size()); double s = 0; for (double d : v) s += (d - m) * (d - m); s = std::sqrt(s / static_cast<double>(v.size() - 1)); return s > 0 ? (x - m) / s : 0; }
int64_t cxi_mm_argmax(CxF64List l) { auto v = cxu::floatsOf(l); if (v.empty()) return -1; return std::max_element(v.begin(), v.end()) - v.begin(); }
int64_t cxi_mm_argmin(CxF64List l) { auto v = cxu::floatsOf(l); if (v.empty()) return -1; return std::min_element(v.begin(), v.end()) - v.begin(); }
double cxi_mm_polygon_area(CxF64List xs, CxF64List ys) { auto x = cxu::floatsOf(xs), y = cxu::floatsOf(ys); size_t n = std::min(x.size(), y.size()); double s = 0; for (size_t i = 0; i < n; ++i) { size_t j = (i + 1) % n; s += x[i] * y[j] - x[j] * y[i]; } return std::fabs(s) / 2; }
int64_t cxi_mm_mode_of(CxIntList l) { auto v = cxu::intsOf(l); if (v.empty()) return 0; std::map<int64_t, int> c; int64_t best = v[0]; int bc = 0; for (int64_t d : v) { int k = ++c[d]; if (k > bc || (k == bc && d < best)) { bc = k; best = d; } } return best; }
int64_t cxi_mm_gcd_list(CxIntList l) { int64_t g = 0; for (int64_t d : cxu::intsOf(l)) { int64_t a = g < 0 ? -g : g, b = d < 0 ? -d : d; while (b) { int64_t t = a % b; a = b; b = t; } g = a; } return g; }
int64_t cxi_mm_lcm_list(CxIntList l) { int64_t r = 1; for (int64_t d : cxu::intsOf(l)) { if (d == 0) return 0; int64_t a = r < 0 ? -r : r, b = d < 0 ? -d : d; int64_t x = a, y = b; while (y) { int64_t t = x % y; x = y; y = t; } r = a / x * b; } return r; }
CxIntList cxi_mm_prime_factors(int64_t n) { std::vector<int64_t> f; if (n < 2) return cxu::listOfInts(f); for (int64_t p = 2; p * p <= n; ++p) while (n % p == 0) { f.push_back(p); n /= p; } if (n > 1) f.push_back(n); return cxu::listOfInts(f); }
CxIntList cxi_mm_divisors(int64_t n) { std::vector<int64_t> d; if (n < 1) return cxu::listOfInts(d); for (int64_t i = 1; i * i <= n; ++i) if (n % i == 0) { d.push_back(i); if (i != n / i) d.push_back(n / i); } std::sort(d.begin(), d.end()); return cxu::listOfInts(d); }
CxIntList cxi_mm_primes_upto(int64_t n) { std::vector<int64_t> r; if (n < 2) return cxu::listOfInts(r); std::vector<char> sv(static_cast<size_t>(n) + 1, 1); for (int64_t i = 2; i <= n; ++i) if (sv[static_cast<size_t>(i)]) { r.push_back(i); for (int64_t j = i * i; j <= n; j += i) sv[static_cast<size_t>(j)] = 0; } return cxu::listOfInts(r); }
CxIntList cxi_mm_digits(int64_t n) { std::vector<int64_t> d; if (n < 0) n = -n; if (n == 0) d.push_back(0); while (n) { d.push_back(n % 10); n /= 10; } std::reverse(d.begin(), d.end()); return cxu::listOfInts(d); }
int64_t cxi_mm_from_digits(CxIntList l) { int64_t r = 0; for (int64_t d : cxu::intsOf(l)) r = r * 10 + d; return r; }

// ---- calculus with callbacks: integrate(f, a, b, steps), derivative(f, x), find_root, minimize -------------
double cxi_mm_integrate(CxFnFR f, double a, double b, int64_t n) {
    if (!f) return 0; if (n < 2) n = 2; if (n % 2) ++n;
    double h = (b - a) / static_cast<double>(n), s = f(a) + f(b);
    for (int64_t i = 1; i < n; ++i) s += f(a + static_cast<double>(i) * h) * (i % 2 ? 4 : 2);
    return s * h / 3;
}
double cxi_mm_derivative(CxFnFR f, double x) { if (!f) return 0; double h = 1e-5 * std::max(1.0, std::fabs(x)); return (f(x + h) - f(x - h)) / (2 * h); }
double cxi_mm_find_root(CxFnFR f, double a, double b) {
    if (!f) return 0; double fa = f(a), fb = f(b);
    if (fa == 0) return a; if (fb == 0) return b;
    if ((fa < 0) == (fb < 0)) { cxi_raise_cstr("find_root: f(a) and f(b) must have opposite signs"); return 0; }
    for (int i = 0; i < 200; ++i) { double m = (a + b) / 2, fm = f(m); if (fm == 0 || std::fabs(b - a) < 1e-13) return m; if ((fm < 0) == (fa < 0)) { a = m; fa = fm; } else b = m; }
    return (a + b) / 2;
}
double cxi_mm_minimize(CxFnFR f, double a, double b) {
    if (!f) return 0; const double g = (std::sqrt(5.0) - 1) / 2; double c = b - g * (b - a), d = a + g * (b - a);
    for (int i = 0; i < 200 && std::fabs(b - a) > 1e-12; ++i) { if (f(c) < f(d)) b = d; else a = c; c = b - g * (b - a); d = a + g * (b - a); }
    return (a + b) / 2;
}
double cxi_mm_sum_f(CxFnFR f, int64_t a, int64_t b) { if (!f) return 0; double s = 0; for (int64_t i = a; i <= b; ++i) s += f(static_cast<double>(i)); return s; }

}
