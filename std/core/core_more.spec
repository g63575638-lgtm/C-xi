@prefix cxi_cm_
@include <cstring>
@include <iostream>
@include <unistd.h>
@include <sstream>
@code
using cxu::S;
static CxiStr* R(const std::string& s) { return cxi_str_of(s); }
@end
# ---- conversions (overloads of to_int / to_float / to_bool) --------------------------------------------------
to_int__f64(f64 v) -> i64 = (int64_t)v
to_int__bool(bool v) -> i64 = v ? 1 : 0
to_int__char(char v) -> i64 = (int64_t)v
to_float__i64(i64 v) -> f64 = (double)v
to_float__bool(bool v) -> f64 = v ? 1.0 : 0.0
to_bool__i64(i64 v) -> bool = v != 0
to_bool__f64(f64 v) -> bool = v != 0.0
to_char(i64 code) -> char = (cxchar)code
round_int(f64 v) -> i64 = (int64_t)std::llround(v)
floor_int(f64 v) -> i64 = (int64_t)std::floor(v)
ceil_int(f64 v) -> i64 = (int64_t)std::ceil(v)
to_fixed(f64 v, i64 digits) -> str { char b[96]; snprintf(b, sizeof b, "%.*f", (int)digits, v); return R(b); }
bool_str(bool v) -> str = R(v ? "true" : "false")
yes_no(bool v) -> str = R(v ? "yes" : "no")
# ---- assertions and panics --------------------------------------------------------------------------------------
assert_eq__i64(i64 a, i64 b) { if (a != b) { cxi_raise_cstr(("assert_eq failed: left = " + std::to_string(a) + ", right = " + std::to_string(b)).c_str()); } }
assert_eq__f64(f64 a, f64 b) { if (a != b) { char m[160]; snprintf(m, sizeof m, "assert_eq failed: left = %g, right = %g", a, b); cxi_raise_cstr(m); } }
assert_eq__str(str a, str b) { if (S(a) != S(b)) { cxi_raise_cstr(("assert_eq failed: left = \"" + S(a) + "\", right = \"" + S(b) + "\"").c_str()); } }
assert_eq__bool(bool a, bool b) { if ((a != 0) != (b != 0)) { cxi_raise_cstr(a ? "assert_eq failed: left = true, right = false" : "assert_eq failed: left = false, right = true"); } }
assert_near(f64 a, f64 b, f64 eps) { if (std::fabs(a - b) > eps) { char m[200]; snprintf(m, sizeof m, "assert_near failed: %g and %g differ by more than %g", a, b, eps); cxi_raise_cstr(m); } }
assert_ne__i64(i64 a, i64 b) { if (a == b) { cxi_raise_cstr(("assert_ne failed: both are " + std::to_string(a)).c_str()); } }
assert_ne__str(str a, str b) { if (S(a) == S(b)) { cxi_raise_cstr(("assert_ne failed: both are \"" + S(a) + "\"").c_str()); } }
panic(str msg) { cxi_raise_cstr(S(msg).c_str()); }
todo() { cxi_raise_cstr("not implemented yet (todo)"); }
unreachable() { cxi_raise_cstr("entered unreachable code"); }
# ---- input -----------------------------------------------------------------------------------------------------------
stdin_lines() -> sl { std::vector<std::string> v; std::string l; while (std::getline(std::cin, l)) v.push_back(l); return cxi_strlist_of(v); }
read_line_or(str fallback) -> str { std::string l; if (!std::getline(std::cin, l)) return fallback; return R(l); }
read_ints() -> il { std::vector<int64_t> v; std::string tok; while (std::cin >> tok) { char* e = nullptr; long long x = strtoll(tok.c_str(), &e, 10); if (e && *e == 0) v.push_back((int64_t)x); } return cxu::listOfInts(v); }
read_floats() -> fl { std::vector<double> v; std::string tok; while (std::cin >> tok) { char* e = nullptr; double x = strtod(tok.c_str(), &e); if (e && *e == 0) v.push_back(x); } return cxu::listOfFloats(v); }
input_has_data() -> bool { return std::cin.peek() != EOF; }
# ---- misc ---------------------------------------------------------------------------------------------------------------
hash_i64(i64 x) -> i64 { uint64_t h = (uint64_t)x; h ^= h >> 33; h *= 0xFF51AFD7ED558CCDULL; h ^= h >> 33; h *= 0xC4CEB9FE1A85EC53ULL; h ^= h >> 33; return (int64_t)h; }
hash_combine(i64 a, i64 b) -> i64 { uint64_t h = (uint64_t)a; h ^= (uint64_t)b + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2); return (int64_t)h; }
int_max() -> i64 = INT64_MAX
int_min() -> i64 = INT64_MIN
float_max() -> f64 = 1.7976931348623157e308
float_epsilon() -> f64 = 2.220446049250313e-16
nan() -> f64 = std::nan("")
inf() -> f64 = INFINITY
is_finite(f64 v) -> bool = std::isfinite(v)
safe_div(f64 a, f64 b, f64 fallback) -> f64 = b == 0 ? fallback : a / b
sign_str(f64 v) -> str = R(v > 0 ? "+" : (v < 0 ? "-" : "0"))
