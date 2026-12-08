@prefix cxi_am_
@include <random>
@include <set>
@code
using cxu::S;
static CxiStr* R(const std::string& s) { return cxi_str_of(s); }
@end
join_ints(il l, str sep) -> str { std::string r, s = S(sep); bool first = true; for (int64_t v : cxu::intsOf(l)) { if (!first) r += s; first = false; r += std::to_string(v); } return R(r); }
join_floats(fl l, str sep) -> str { std::string r, s = S(sep); bool first = true; for (double v : cxu::floatsOf(l)) { if (!first) r += s; first = false; char b[64]; snprintf(b, sizeof b, "%g", v); r += b; } return R(r); }
split_ints(str s, str sep) -> il { std::vector<int64_t> v; std::string t = S(s), d = S(sep); size_t p = 0; while (p <= t.size()) { size_t q = d.empty() ? std::string::npos : t.find(d, p); std::string part = t.substr(p, q == std::string::npos ? std::string::npos : q - p); if (!part.empty()) { char* e = nullptr; long long x = strtoll(part.c_str(), &e, 10); if (e && (*e == 0 || *e == ' ')) v.push_back((int64_t)x); } if (q == std::string::npos) break; p = q + d.size(); } return cxu::listOfInts(v); }
split_floats(str s, str sep) -> fl { std::vector<double> v; std::string t = S(s), d = S(sep); size_t p = 0; while (p <= t.size()) { size_t q = d.empty() ? std::string::npos : t.find(d, p); std::string part = t.substr(p, q == std::string::npos ? std::string::npos : q - p); if (!part.empty()) { char* e = nullptr; double x = strtod(part.c_str(), &e); if (e && (*e == 0 || *e == ' ')) v.push_back(x); } if (q == std::string::npos) break; p = q + d.size(); } return cxu::listOfFloats(v); }
ints_of(sl l) -> il { std::vector<int64_t> v; for (auto& s : cxu::strsOf(l)) { char* e = nullptr; long long x = strtoll(s.c_str(), &e, 10); v.push_back(e && *e == 0 ? (int64_t)x : 0); } return cxu::listOfInts(v); }
floats_of(sl l) -> fl { std::vector<double> v; for (auto& s : cxu::strsOf(l)) { char* e = nullptr; double x = strtod(s.c_str(), &e); v.push_back(e && *e == 0 ? x : 0.0); } return cxu::listOfFloats(v); }
strs_of(il l) -> sl { std::vector<std::string> v; for (int64_t x : cxu::intsOf(l)) v.push_back(std::to_string(x)); return cxi_strlist_of(v); }
repeat_ints(i64 value, i64 n) -> il { std::vector<int64_t> v((size_t)(n < 0 ? 0 : n), value); return cxu::listOfInts(v); }
repeat_floats(f64 value, i64 n) -> fl { std::vector<double> v((size_t)(n < 0 ? 0 : n), value); return cxu::listOfFloats(v); }
repeat_strs(str value, i64 n) -> sl { std::vector<std::string> v((size_t)(n < 0 ? 0 : n), S(value)); return cxi_strlist_of(v); }
sorted_desc(il l) -> il { auto v = cxu::intsOf(l); std::sort(v.begin(), v.end(), std::greater<int64_t>()); return cxu::listOfInts(v); }
sorted_desc_f(fl l) -> fl { auto v = cxu::floatsOf(l); std::sort(v.begin(), v.end(), std::greater<double>()); return cxu::listOfFloats(v); }
sorted_strs(sl l) -> sl { auto v = cxu::strsOf(l); std::sort(v.begin(), v.end()); return cxi_strlist_of(v); }
sorted_strs_nocase(sl l) -> sl { auto v = cxu::strsOf(l); std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) { std::string x = a, y = b; for (char& c : x) c = (char)tolower((unsigned char)c); for (char& c : y) c = (char)tolower((unsigned char)c); return x < y; }); return cxi_strlist_of(v); }
unique_strs(sl l) -> sl { auto v = cxu::strsOf(l); std::vector<std::string> r; std::set<std::string> seen; for (auto& s : v) if (seen.insert(s).second) r.push_back(s); return cxi_strlist_of(r); }
shuffled(il l) -> il { auto v = cxu::intsOf(l); for (size_t i = v.size(); i > 1; --i) std::swap(v[i - 1], v[(size_t)cxi_random_int(0, (int64_t)i - 1)]); return cxu::listOfInts(v); }
shuffled_strs(sl l) -> sl { auto v = cxu::strsOf(l); for (size_t i = v.size(); i > 1; --i) std::swap(v[i - 1], v[(size_t)cxi_random_int(0, (int64_t)i - 1)]); return cxi_strlist_of(v); }
sample_ints(il l, i64 n) -> il { auto v = cxu::intsOf(l); for (size_t i = v.size(); i > 1; --i) std::swap(v[i - 1], v[(size_t)cxi_random_int(0, (int64_t)i - 1)]); if (n < 0) n = 0; if ((size_t)n < v.size()) v.resize((size_t)n); return cxu::listOfInts(v); }
pick_str(sl l) -> str { auto v = cxu::strsOf(l); if (v.empty()) { cxi_raise_cstr("pick_str: the list is empty"); return R(""); } return R(v[(size_t)cxi_random_int(0, (int64_t)v.size() - 1)]); }
pick_int(il l) -> i64 { auto v = cxu::intsOf(l); if (v.empty()) { cxi_raise_cstr("pick_int: the list is empty"); return 0; } return v[(size_t)cxi_random_int(0, (int64_t)v.size() - 1)]; }
pick_float(fl l) -> f64 { auto v = cxu::floatsOf(l); if (v.empty()) { cxi_raise_cstr("pick_float: the list is empty"); return 0; } return v[(size_t)cxi_random_int(0, (int64_t)v.size() - 1)]; }
chunk_ints(il l, i64 size) -> il { auto v = cxu::intsOf(l); std::vector<int64_t> sums; if (size < 1) size = 1; for (size_t i = 0; i < v.size(); i += (size_t)size) { int64_t s = 0; for (size_t k = i; k < std::min(v.size(), i + (size_t)size); ++k) s += v[k]; sums.push_back(s); } return cxu::listOfInts(sums); }
index_of_str(sl l, str x) -> i64 { auto v = cxu::strsOf(l); std::string t = S(x); for (size_t i = 0; i < v.size(); ++i) if (v[i] == t) return (int64_t)i; return -1; }
count_str(sl l, str x) -> i64 { auto v = cxu::strsOf(l); std::string t = S(x); int64_t n = 0; for (auto& s : v) n += s == t; return n; }
longest_str(sl l) -> str { auto v = cxu::strsOf(l); std::string best; for (auto& s : v) if (s.size() > best.size()) best = s; return R(best); }
shortest_str(sl l) -> str { auto v = cxu::strsOf(l); if (v.empty()) return R(""); std::string best = v[0]; for (auto& s : v) if (s.size() < best.size()) best = s; return R(best); }
join_lines(sl l) -> str { std::string r; for (auto& s : cxu::strsOf(l)) { r += s; r += "\n"; } return R(r); }
prefix_sums(il l) -> il { auto v = cxu::intsOf(l); int64_t s = 0; for (auto& x : v) { s += x; x = s; } return cxu::listOfInts(v); }
range_f(f64 a, f64 b, f64 step) -> fl { std::vector<double> v; if (step == 0) return cxu::listOfFloats(v); for (double x = a; step > 0 ? x < b : x > b; x += step) { v.push_back(x); if (v.size() > 50000000) break; } return cxu::listOfFloats(v); }
is_sorted_ints(il l) -> bool { auto v = cxu::intsOf(l); return std::is_sorted(v.begin(), v.end()); }
is_sorted_floats(fl l) -> bool { auto v = cxu::floatsOf(l); return std::is_sorted(v.begin(), v.end()); }
binary_search_ints(il l, i64 x) -> i64 { auto v = cxu::intsOf(l); auto it = std::lower_bound(v.begin(), v.end(), x); return (it != v.end() && *it == x) ? (int64_t)(it - v.begin()) : -1; }
lower_bound_ints(il l, i64 x) -> i64 { auto v = cxu::intsOf(l); return (int64_t)(std::lower_bound(v.begin(), v.end(), x) - v.begin()); }
