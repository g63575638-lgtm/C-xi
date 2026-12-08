@prefix cxi_mm_
@include <cmath>
@code
static const double PI_ = 3.14159265358979323846;
static double clamp01_(double x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static double bounceOut_(double t) {
    const double n1 = 7.5625, d1 = 2.75;
    if (t < 1 / d1) return n1 * t * t;
    if (t < 2 / d1) { t -= 1.5 / d1; return n1 * t * t + 0.75; }
    if (t < 2.5 / d1) { t -= 2.25 / d1; return n1 * t * t + 0.9375; }
    t -= 2.625 / d1; return n1 * t * t + 0.984375;
}
@end
# ---- more elementary functions -------------------------------------------------------------------------
exp2(f64 x) -> f64 = std::exp2(x)
expm1(f64 x) -> f64 = std::expm1(x)
log1p(f64 x) -> f64 = std::log1p(x)
erf(f64 x) -> f64 = std::erf(x)
erfc(f64 x) -> f64 = std::erfc(x)
gamma(f64 x) -> f64 = std::tgamma(x)
lgamma(f64 x) -> f64 = std::lgamma(x)
hypot3(f64 x, f64 y, f64 z) -> f64 = std::sqrt(x * x + y * y + z * z)
copysign(f64 x, f64 s) -> f64 = std::copysign(x, s)
remainder(f64 x, f64 y) -> f64 = std::remainder(x, y)
fmin3(f64 a, f64 b, f64 c) -> f64 = std::min(a, std::min(b, c))
fmax3(f64 a, f64 b, f64 c) -> f64 = std::max(a, std::max(b, c))
min3(i64 a, i64 b, i64 c) -> i64 = std::min(a, std::min(b, c))
max3(i64 a, i64 b, i64 c) -> i64 = std::max(a, std::max(b, c))
sq(f64 x) -> f64 = x * x
sq_i(i64 x) -> i64 = x * x
inv_sqrt(f64 x) -> f64 = 1.0 / std::sqrt(x)
sec(f64 x) -> f64 = 1.0 / std::cos(x)
csc(f64 x) -> f64 = 1.0 / std::sin(x)
cot(f64 x) -> f64 = 1.0 / std::tan(x)
asinh(f64 x) -> f64 = std::asinh(x)
acosh(f64 x) -> f64 = std::acosh(x)
atanh(f64 x) -> f64 = std::atanh(x)
sind(f64 d) -> f64 = std::sin(d * PI_ / 180.0)
cosd(f64 d) -> f64 = std::cos(d * PI_ / 180.0)
tand(f64 d) -> f64 = std::tan(d * PI_ / 180.0)
atan2d(f64 y, f64 x) -> f64 = std::atan2(y, x) * 180.0 / PI_
ceil_div(i64 a, i64 b) -> i64 { if (b == 0) { cxi_raise_cstr("division by zero"); return 0; } int64_t q = a / b; if ((a % b != 0) && ((a < 0) == (b < 0))) ++q; return q; }
floor_div(i64 a, i64 b) -> i64 { if (b == 0) { cxi_raise_cstr("division by zero"); return 0; } int64_t q = a / b; if ((a % b != 0) && ((a < 0) != (b < 0))) --q; return q; }
mod_pos(i64 a, i64 b) -> i64 { if (b == 0) { cxi_raise_cstr("modulo by zero"); return 0; } int64_t r = a % b; if (r < 0) r += (b < 0 ? -b : b); return r; }
mod_posf(f64 a, f64 b) -> f64 { double r = std::fmod(a, b); if (r < 0) r += std::fabs(b); return r; }
abs_diff(i64 a, i64 b) -> i64 = a > b ? a - b : b - a
clamp01(f64 x) -> f64 = clamp01_(x)
saturate(f64 x) -> f64 = clamp01_(x)
step(f64 edge, f64 x) -> f64 = x < edge ? 0.0 : 1.0
smootherstep(f64 e0, f64 e1, f64 x) -> f64 { double t = clamp01_((x - e0) / (e1 - e0)); return t * t * t * (t * (t * 6 - 15) + 10); }
wrap(f64 x, f64 lo, f64 hi) -> f64 { double r = hi - lo; if (r <= 0) return lo; double v = std::fmod(x - lo, r); if (v < 0) v += r; return lo + v; }
wrap_i(i64 x, i64 lo, i64 hi) -> i64 { int64_t r = hi - lo; if (r <= 0) return lo; int64_t v = (x - lo) % r; if (v < 0) v += r; return lo + v; }
ping_pong(f64 t, f64 len) -> f64 { if (len <= 0) return 0; double v = std::fmod(t, len * 2); if (v < 0) v += len * 2; return len - std::fabs(v - len); }
lerp_clamped(f64 a, f64 b, f64 t) -> f64 = a + (b - a) * clamp01_(t)
lerp_angle(f64 a, f64 b, f64 t) -> f64 { double d = std::fmod(b - a, 360.0); if (d < -180) d += 360; else if (d > 180) d -= 360; return a + d * t; }
angle_diff(f64 a, f64 b) -> f64 { double d = std::fmod(b - a, 360.0); if (d < -180) d += 360; else if (d > 180) d -= 360; return d; }
normalize_angle(f64 a) -> f64 { double v = std::fmod(a, 360.0); if (v < 0) v += 360.0; return v; }
move_towards(f64 cur, f64 target, f64 maxd) -> f64 { double d = target - cur; if (std::fabs(d) <= maxd) return target; return cur + (d > 0 ? maxd : -maxd); }
damp(f64 a, f64 b, f64 lambda, f64 dt) -> f64 = a + (b - a) * (1.0 - std::exp(-lambda * dt))
exp_decay(f64 a, f64 b, f64 decay, f64 dt) -> f64 = b + (a - b) * std::exp(-decay * dt)
sign_nz(f64 x) -> f64 = x < 0 ? -1.0 : 1.0
round_half_even(f64 x) -> f64 = std::nearbyint(x)
snap(f64 x, f64 grid) -> f64 = grid == 0 ? x : std::round(x / grid) * grid
floor_to(f64 x, i64 digits) -> f64 { double p = std::pow(10.0, (double)digits); return std::floor(x * p) / p; }
ceil_to(f64 x, i64 digits) -> f64 { double p = std::pow(10.0, (double)digits); return std::ceil(x * p) / p; }
# ---- easing: t in 0..1 ----------------------------------------------------------------------------------
ease_in_quad(f64 t) -> f64 = t * t
ease_out_quad(f64 t) -> f64 = 1 - (1 - t) * (1 - t)
ease_in_out_quad(f64 t) -> f64 = t < 0.5 ? 2 * t * t : 1 - std::pow(-2 * t + 2, 2) / 2
ease_in_cubic(f64 t) -> f64 = t * t * t
ease_out_cubic(f64 t) -> f64 = 1 - std::pow(1 - t, 3)
ease_in_out_cubic(f64 t) -> f64 = t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2
ease_in_quart(f64 t) -> f64 = t * t * t * t
ease_out_quart(f64 t) -> f64 = 1 - std::pow(1 - t, 4)
ease_in_out_quart(f64 t) -> f64 = t < 0.5 ? 8 * t * t * t * t : 1 - std::pow(-2 * t + 2, 4) / 2
ease_in_quint(f64 t) -> f64 = t * t * t * t * t
ease_out_quint(f64 t) -> f64 = 1 - std::pow(1 - t, 5)
ease_in_sine(f64 t) -> f64 = 1 - std::cos(t * PI_ / 2)
ease_out_sine(f64 t) -> f64 = std::sin(t * PI_ / 2)
ease_in_out_sine(f64 t) -> f64 = -(std::cos(PI_ * t) - 1) / 2
ease_in_expo(f64 t) -> f64 = t <= 0 ? 0 : std::pow(2, 10 * t - 10)
ease_out_expo(f64 t) -> f64 = t >= 1 ? 1 : 1 - std::pow(2, -10 * t)
ease_in_out_expo(f64 t) -> f64 { if (t <= 0) return 0; if (t >= 1) return 1; return t < 0.5 ? std::pow(2, 20 * t - 10) / 2 : (2 - std::pow(2, -20 * t + 10)) / 2; }
ease_in_circ(f64 t) -> f64 = 1 - std::sqrt(1 - t * t)
ease_out_circ(f64 t) -> f64 = std::sqrt(1 - std::pow(t - 1, 2))
ease_in_back(f64 t) -> f64 { const double c1 = 1.70158, c3 = c1 + 1; return c3 * t * t * t - c1 * t * t; }
ease_out_back(f64 t) -> f64 { const double c1 = 1.70158, c3 = c1 + 1; return 1 + c3 * std::pow(t - 1, 3) + c1 * std::pow(t - 1, 2); }
ease_in_out_back(f64 t) -> f64 { const double c1 = 1.70158, c2 = c1 * 1.525; return t < 0.5 ? (std::pow(2 * t, 2) * ((c2 + 1) * 2 * t - c2)) / 2 : (std::pow(2 * t - 2, 2) * ((c2 + 1) * (t * 2 - 2) + c2) + 2) / 2; }
ease_in_elastic(f64 t) -> f64 { if (t <= 0) return 0; if (t >= 1) return 1; return -std::pow(2, 10 * t - 10) * std::sin((t * 10 - 10.75) * (2 * PI_ / 3)); }
ease_out_elastic(f64 t) -> f64 { if (t <= 0) return 0; if (t >= 1) return 1; return std::pow(2, -10 * t) * std::sin((t * 10 - 0.75) * (2 * PI_ / 3)) + 1; }
ease_out_bounce(f64 t) -> f64 = bounceOut_(t)
ease_in_bounce(f64 t) -> f64 = 1 - bounceOut_(1 - t)
ease_in_out_bounce(f64 t) -> f64 = t < 0.5 ? (1 - bounceOut_(1 - 2 * t)) / 2 : (1 + bounceOut_(2 * t - 1)) / 2
# ---- curves -----------------------------------------------------------------------------------------------
bezier2(f64 t, f64 p0, f64 p1, f64 p2) -> f64 { double u = 1 - t; return u * u * p0 + 2 * u * t * p1 + t * t * p2; }
bezier3(f64 t, f64 p0, f64 p1, f64 p2, f64 p3) -> f64 { double u = 1 - t; return u * u * u * p0 + 3 * u * u * t * p1 + 3 * u * t * t * p2 + t * t * t * p3; }
catmull_rom(f64 t, f64 p0, f64 p1, f64 p2, f64 p3) -> f64 = 0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (-p0 + 3 * p1 - 3 * p2 + p3) * t * t * t)
hermite(f64 t, f64 p0, f64 m0, f64 p1, f64 m1) -> f64 { double t2 = t * t, t3 = t2 * t; return (2 * t3 - 3 * t2 + 1) * p0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * p1 + (t3 - t2) * m1; }
# ---- 2D / 3D geometry -------------------------------------------------------------------------------------
dist2(f64 x1, f64 y1, f64 x2, f64 y2) -> f64 = std::hypot(x2 - x1, y2 - y1)
dist3(f64 x1, f64 y1, f64 z1, f64 x2, f64 y2, f64 z2) -> f64 = std::sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1) + (z2 - z1) * (z2 - z1))
dot2(f64 ax, f64 ay, f64 bx, f64 by) -> f64 = ax * bx + ay * by
dot3(f64 ax, f64 ay, f64 az, f64 bx, f64 by, f64 bz) -> f64 = ax * bx + ay * by + az * bz
cross2(f64 ax, f64 ay, f64 bx, f64 by) -> f64 = ax * by - ay * bx
len2(f64 x, f64 y) -> f64 = std::hypot(x, y)
len3(f64 x, f64 y, f64 z) -> f64 = std::sqrt(x * x + y * y + z * z)
angle_of(f64 x, f64 y) -> f64 = std::atan2(y, x) * 180.0 / PI_
polar_x(f64 r, f64 deg) -> f64 = r * std::cos(deg * PI_ / 180.0)
polar_y(f64 r, f64 deg) -> f64 = r * std::sin(deg * PI_ / 180.0)
rotate_x(f64 x, f64 y, f64 deg) -> f64 = x * std::cos(deg * PI_ / 180.0) - y * std::sin(deg * PI_ / 180.0)
rotate_y(f64 x, f64 y, f64 deg) -> f64 = x * std::sin(deg * PI_ / 180.0) + y * std::cos(deg * PI_ / 180.0)
point_in_rect(f64 px, f64 py, f64 x, f64 y, f64 w, f64 h) -> bool = px >= x && px <= x + w && py >= y && py <= y + h
point_in_circle(f64 px, f64 py, f64 cx, f64 cy, f64 r) -> bool = (px - cx) * (px - cx) + (py - cy) * (py - cy) <= r * r
rect_overlap(f64 x1, f64 y1, f64 w1, f64 h1, f64 x2, f64 y2, f64 w2, f64 h2) -> bool = x1 < x2 + w2 && x1 + w1 > x2 && y1 < y2 + h2 && y1 + h1 > y2
circle_overlap(f64 x1, f64 y1, f64 r1, f64 x2, f64 y2, f64 r2) -> bool = (x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1) <= (r1 + r2) * (r1 + r2)
circle_rect_overlap(f64 cx, f64 cy, f64 r, f64 x, f64 y, f64 w, f64 h) -> bool { double nx = std::max(x, std::min(cx, x + w)), ny = std::max(y, std::min(cy, y + h)); return (cx - nx) * (cx - nx) + (cy - ny) * (cy - ny) <= r * r; }
dist_point_line(f64 px, f64 py, f64 ax, f64 ay, f64 bx, f64 by) -> f64 { double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy; if (l2 == 0) return std::hypot(px - ax, py - ay); double t = clamp01_(((px - ax) * dx + (py - ay) * dy) / l2); return std::hypot(px - (ax + t * dx), py - (ay + t * dy)); }
triangle_area(f64 a, f64 b, f64 c) -> f64 { double s = (a + b + c) / 2; double v = s * (s - a) * (s - b) * (s - c); return v > 0 ? std::sqrt(v) : 0.0; }
circle_area(f64 r) -> f64 = PI_ * r * r
circle_perimeter(f64 r) -> f64 = 2 * PI_ * r
sphere_volume(f64 r) -> f64 = 4.0 / 3.0 * PI_ * r * r * r
sphere_area(f64 r) -> f64 = 4 * PI_ * r * r
cylinder_volume(f64 r, f64 h) -> f64 = PI_ * r * r * h
cone_volume(f64 r, f64 h) -> f64 = PI_ * r * r * h / 3
# ---- integers: bits and number theory ---------------------------------------------------------------------
ilog2(i64 n) -> i64 { if (n <= 0) { cxi_raise_cstr("ilog2 of a non-positive number"); return 0; } return 63 - __builtin_clzll((unsigned long long)n); }
ilog10(i64 n) -> i64 { if (n <= 0) { cxi_raise_cstr("ilog10 of a non-positive number"); return 0; } int64_t r = 0; while (n >= 10) { n /= 10; ++r; } return r; }
clz(i64 n) -> i64 = n == 0 ? 64 : __builtin_clzll((unsigned long long)n)
ctz(i64 n) -> i64 = n == 0 ? 64 : __builtin_ctzll((unsigned long long)n)
rotl(i64 n, i64 k) -> i64 { unsigned long long v = (unsigned long long)n; k &= 63; return (int64_t)((v << k) | (v >> ((64 - k) & 63))); }
rotr(i64 n, i64 k) -> i64 { unsigned long long v = (unsigned long long)n; k &= 63; return (int64_t)((v >> k) | (v << ((64 - k) & 63))); }
bit_set(i64 n, i64 k) -> i64 = (k < 0 || k > 63) ? n : (int64_t)((unsigned long long)n | (1ULL << k))
bit_clear(i64 n, i64 k) -> i64 = (k < 0 || k > 63) ? n : (int64_t)((unsigned long long)n & ~(1ULL << k))
bit_toggle(i64 n, i64 k) -> i64 = (k < 0 || k > 63) ? n : (int64_t)((unsigned long long)n ^ (1ULL << k))
bit_get(i64 n, i64 k) -> i64 = (k < 0 || k > 63) ? 0 : (int64_t)(((unsigned long long)n >> k) & 1ULL)
is_pow2(i64 n) -> bool = n > 0 && (n & (n - 1)) == 0
next_pow2(i64 n) -> i64 { if (n <= 1) return 1; return (int64_t)1 << (64 - __builtin_clzll((unsigned long long)(n - 1))); }
prev_pow2(i64 n) -> i64 { if (n < 1) return 0; return (int64_t)1 << (63 - __builtin_clzll((unsigned long long)n)); }
byte_swap(i64 n) -> i64 = (int64_t)__builtin_bswap64((unsigned long long)n)
reverse_bits(i64 n) -> i64 { unsigned long long v = (unsigned long long)n, r = 0; for (int i = 0; i < 64; ++i) { r = (r << 1) | (v & 1); v >>= 1; } return (int64_t)r; }
gray_code(i64 n) -> i64 = n ^ ((unsigned long long)n >> 1)
from_gray(i64 g) -> i64 { unsigned long long v = (unsigned long long)g, n = 0; for (; v; v >>= 1) n ^= v; return (int64_t)n; }
icbrt(i64 n) -> i64 { int64_t r = (int64_t)std::cbrt((double)n); while (r * r * r > n) --r; while ((r + 1) * (r + 1) * (r + 1) <= n) ++r; return r; }
is_square(i64 n) -> bool { if (n < 0) return false; int64_t r = (int64_t)std::sqrt((double)n); while (r * r > n) --r; while ((r + 1) * (r + 1) <= n) ++r; return r * r == n; }
digit_count(i64 n) -> i64 { if (n < 0) n = -n; int64_t c = 1; while (n >= 10) { n /= 10; ++c; } return c; }
reverse_digits(i64 n) -> i64 { bool neg = n < 0; if (neg) n = -n; int64_t r = 0; while (n) { r = r * 10 + n % 10; n /= 10; } return neg ? -r : r; }
is_palindrome_num(i64 n) -> bool { if (n < 0) return false; int64_t o = n, r = 0; while (n) { r = r * 10 + n % 10; n /= 10; } return o == r; }
digit_at(i64 n, i64 k) -> i64 { if (n < 0) n = -n; while (k-- > 0) n /= 10; return n % 10; }
triangular(i64 n) -> i64 = n * (n + 1) / 2
catalan(i64 n) -> i64 { if (n < 0 || n > 33) { cxi_raise_cstr("catalan: n must be in 0..33"); return 0; } int64_t c = 1; for (int64_t i = 0; i < n; ++i) c = c * 2 * (2 * i + 1) / (i + 2); return c; }
lucas(i64 n) -> i64 { if (n < 0 || n > 90) { cxi_raise_cstr("lucas: n must be in 0..90"); return 0; } int64_t a = 2, b = 1; for (int64_t i = 0; i < n; ++i) { int64_t t = a + b; a = b; b = t; } return a; }
perm(i64 n, i64 k) -> i64 { if (k < 0 || k > n) return 0; int64_t r = 1; for (int64_t i = 0; i < k; ++i) r *= (n - i); return r; }
collatz_steps(i64 n) -> i64 { if (n < 1) return 0; int64_t s = 0; while (n != 1) { n = (n % 2 == 0) ? n / 2 : 3 * n + 1; ++s; } return s; }
totient(i64 n) -> i64 { if (n < 1) return 0; int64_t r = n; for (int64_t p = 2; p * p <= n; ++p) if (n % p == 0) { while (n % p == 0) n /= p; r -= r / p; } if (n > 1) r -= r / n; return r; }
mul_mod(i64 a, i64 b, i64 m) -> i64 { if (m == 0) { cxi_raise_cstr("modulo by zero"); return 0; } return (int64_t)((__int128)a * b % m); }
mod_inverse(i64 a, i64 m) -> i64 { int64_t t = 0, nt = 1, r = m, nr = ((a % m) + m) % m; while (nr != 0) { int64_t q = r / nr; int64_t tmp = t - q * nt; t = nt; nt = tmp; tmp = r - q * nr; r = nr; nr = tmp; } if (r > 1) return -1; if (t < 0) t += m; return t; }
is_perfect(i64 n) -> bool { if (n < 2) return false; int64_t s = 1; for (int64_t i = 2; i * i <= n; ++i) if (n % i == 0) { s += i; if (i != n / i) s += n / i; } return s == n; }
prime_count(i64 n) -> i64 { if (n < 2) return 0; std::vector<char> sv((size_t)n + 1, 1); sv[0] = sv[1] = 0; int64_t c = 0; for (int64_t i = 2; i <= n; ++i) { if (sv[(size_t)i]) { ++c; for (int64_t j = i * i; j <= n; j += i) sv[(size_t)j] = 0; } } return c; }
nth_prime(i64 k) -> i64 { if (k < 1) return 0; int64_t c = 0, n = 1; while (c < k) { ++n; bool p = n > 1; for (int64_t d = 2; d * d <= n; ++d) if (n % d == 0) { p = false; break; } if (p) ++c; } return n; }
# ---- unit conversions -------------------------------------------------------------------------------------
c_to_f(f64 c) -> f64 = c * 9.0 / 5.0 + 32.0
f_to_c(f64 f) -> f64 = (f - 32.0) * 5.0 / 9.0
c_to_k(f64 c) -> f64 = c + 273.15
km_to_mi(f64 km) -> f64 = km * 0.621371192
mi_to_km(f64 mi) -> f64 = mi / 0.621371192
kg_to_lb(f64 kg) -> f64 = kg * 2.20462262
lb_to_kg(f64 lb) -> f64 = lb / 2.20462262
kmh_to_ms(f64 v) -> f64 = v / 3.6
ms_to_kmh(f64 v) -> f64 = v * 3.6
percent(f64 part, f64 whole) -> f64 = whole == 0 ? 0.0 : part * 100.0 / whole
percent_change(f64 from, f64 to) -> f64 = from == 0 ? 0.0 : (to - from) * 100.0 / std::fabs(from)
compound(f64 principal, f64 rate_percent, f64 years, f64 times_per_year) -> f64 = principal * std::pow(1.0 + rate_percent / 100.0 / times_per_year, times_per_year * years)
