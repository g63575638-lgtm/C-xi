@prefix cxi_tm_
@include <map>
@include <set>
@include <sstream>
@include <cstring>
@code
using cxu::S;
static CxiStr* R(const std::string& s) { return cxi_str_of(s); }
static std::vector<std::string> splitAny(const std::string& s, const std::string& seps) {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (seps.find(c) != std::string::npos) { if (!cur.empty()) out.push_back(cur); cur.clear(); } else cur += c; }
    if (!cur.empty()) out.push_back(cur);
    return out;
}
// splits "HelloWorld_foo-bar baz" into lower-case words
static std::vector<std::string> wordsOf(const std::string& s) {
    std::vector<std::string> out; std::string cur;
    auto flush = [&]() { if (!cur.empty()) out.push_back(cur); cur.clear(); };
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (std::isalnum(c) || c >= 128) {
            if (std::isupper(c) && !cur.empty() && (std::islower(static_cast<unsigned char>(s[i - 1])) || std::isdigit(static_cast<unsigned char>(s[i - 1])))) flush();
            cur += static_cast<char>(std::tolower(c));
        } else flush();
    }
    flush();
    return out;
}
static std::string joinWords(const std::vector<std::string>& w, const std::string& sep, bool capFirst, bool capRest) {
    std::string r;
    for (size_t i = 0; i < w.size(); ++i) {
        std::string x = w[i];
        if (!x.empty() && ((i == 0 && capFirst) || (i > 0 && capRest))) x[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(x[0])));
        if (i) r += sep;
        r += x;
    }
    return r;
}
static size_t utf8len(const std::string& s) { size_t n = 0; for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n; return n; }
@end
# ---- searching and slicing ----------------------------------------------------------------------------------
find_from(str s, str sub, i64 pos) -> i64 { size_t p = S(s).find(S(sub), pos < 0 ? 0 : (size_t)pos); return p == std::string::npos ? -1 : (int64_t)p; }
rfind(str s, str sub) -> i64 { size_t p = S(s).rfind(S(sub)); return p == std::string::npos ? -1 : (int64_t)p; }
find_any(str s, str chars) -> i64 { size_t p = S(s).find_first_of(S(chars)); return p == std::string::npos ? -1 : (int64_t)p; }
count_char(str s, char c) -> i64 { int64_t n = 0; std::string t = S(s); std::string m = S(cxi_str_from_char(c)); size_t p = 0; while ((p = t.find(m, p)) != std::string::npos) { ++n; p += m.size(); } return n; }
left(str s, i64 n) -> str { std::string t = S(s); if (n < 0) n = 0; return R(t.substr(0, (size_t)n)); }
right(str s, i64 n) -> str { std::string t = S(s); if (n < 0) n = 0; if ((size_t)n >= t.size()) return R(t); return R(t.substr(t.size() - (size_t)n)); }
mid(str s, i64 start, i64 n) -> str { std::string t = S(s); if (start < 0 || (size_t)start >= t.size() || n <= 0) return R(""); return R(t.substr((size_t)start, (size_t)n)); }
char_at(str s, i64 i) -> str { std::string t = S(s); if (i < 0) i += (int64_t)t.size(); if (i < 0 || (size_t)i >= t.size()) { cxi_raise_cstr("string index out of range"); return R(""); } return R(std::string(1, t[(size_t)i])); }
before(str s, str sep) -> str { std::string t = S(s); size_t p = t.find(S(sep)); return R(p == std::string::npos ? t : t.substr(0, p)); }
after(str s, str sep) -> str { std::string t = S(s), m = S(sep); size_t p = t.find(m); return R(p == std::string::npos ? "" : t.substr(p + m.size())); }
before_last(str s, str sep) -> str { std::string t = S(s); size_t p = t.rfind(S(sep)); return R(p == std::string::npos ? t : t.substr(0, p)); }
after_last(str s, str sep) -> str { std::string t = S(s), m = S(sep); size_t p = t.rfind(m); return R(p == std::string::npos ? "" : t.substr(p + m.size())); }
between(str s, str a, str b) -> str { std::string t = S(s), x = S(a), y = S(b); size_t p = t.find(x); if (p == std::string::npos) return R(""); p += x.size(); size_t q = t.find(y, p); if (q == std::string::npos) return R(""); return R(t.substr(p, q - p)); }
replace_first(str s, str a, str b) -> str { std::string t = S(s), x = S(a); size_t p = x.empty() ? std::string::npos : t.find(x); if (p != std::string::npos) t.replace(p, x.size(), S(b)); return R(t); }
replace_last(str s, str a, str b) -> str { std::string t = S(s), x = S(a); size_t p = x.empty() ? std::string::npos : t.rfind(x); if (p != std::string::npos) t.replace(p, x.size(), S(b)); return R(t); }
remove_prefix(str s, str p) -> str { std::string t = S(s), x = S(p); if (t.compare(0, x.size(), x) == 0) t = t.substr(x.size()); return R(t); }
remove_suffix(str s, str p) -> str { std::string t = S(s), x = S(p); if (t.size() >= x.size() && t.compare(t.size() - x.size(), x.size(), x) == 0) t = t.substr(0, t.size() - x.size()); return R(t); }
ensure_prefix(str s, str p) -> str { std::string t = S(s), x = S(p); if (t.compare(0, x.size(), x) != 0) t = x + t; return R(t); }
ensure_suffix(str s, str p) -> str { std::string t = S(s), x = S(p); if (t.size() < x.size() || t.compare(t.size() - x.size(), x.size(), x) != 0) t += x; return R(t); }
trim_chars(str s, str chars) -> str { std::string t = S(s), c = S(chars); size_t a = t.find_first_not_of(c); if (a == std::string::npos) return R(""); size_t b = t.find_last_not_of(c); return R(t.substr(a, b - a + 1)); }
starts_any(str s, sl prefixes) -> bool { std::string t = S(s); for (auto& p : cxu::strsOf(prefixes)) if (t.compare(0, p.size(), p) == 0) return true; return false; }
ends_any(str s, sl suffixes) -> bool { std::string t = S(s); for (auto& p : cxu::strsOf(suffixes)) if (t.size() >= p.size() && t.compare(t.size() - p.size(), p.size(), p) == 0) return true; return false; }
contains_any(str s, sl parts) -> bool { std::string t = S(s); for (auto& p : cxu::strsOf(parts)) if (t.find(p) != std::string::npos) return true; return false; }
contains_all(str s, sl parts) -> bool { std::string t = S(s); for (auto& p : cxu::strsOf(parts)) if (t.find(p) == std::string::npos) return false; return true; }
common_prefix(str a, str b) -> str { std::string x = S(a), y = S(b); size_t i = 0; while (i < x.size() && i < y.size() && x[i] == y[i]) ++i; return R(x.substr(0, i)); }
common_suffix(str a, str b) -> str { std::string x = S(a), y = S(b); size_t i = 0; while (i < x.size() && i < y.size() && x[x.size() - 1 - i] == y[y.size() - 1 - i]) ++i; return R(x.substr(x.size() - i)); }
longest_common_prefix(sl l) -> str { auto v = cxu::strsOf(l); if (v.empty()) return R(""); std::string p = v[0]; for (auto& s : v) { size_t i = 0; while (i < p.size() && i < s.size() && p[i] == s[i]) ++i; p = p.substr(0, i); } return R(p); }
# ---- predicates ---------------------------------------------------------------------------------------------
is_blank(str s) -> bool { for (unsigned char c : S(s)) if (!std::isspace(c)) return false; return true; }
is_hex(str s) -> bool { std::string t = S(s); if (t.empty()) return false; for (unsigned char c : t) if (!std::isxdigit(c)) return false; return true; }
is_ident(str s) -> bool { std::string t = S(s); if (t.empty() || std::isdigit((unsigned char)t[0])) return false; for (unsigned char c : t) if (!(std::isalnum(c) || c == '_')) return false; return true; }
is_ascii(str s) -> bool { for (unsigned char c : S(s)) if (c >= 128) return false; return true; }
is_upper_str(str s) -> bool { bool any = false; for (unsigned char c : S(s)) { if (std::islower(c)) return false; if (std::isupper(c)) any = true; } return any; }
is_lower_str(str s) -> bool { bool any = false; for (unsigned char c : S(s)) { if (std::isupper(c)) return false; if (std::islower(c)) any = true; } return any; }
is_anagram(str a, str b) -> bool { std::string x = S(a), y = S(b); std::sort(x.begin(), x.end()); std::sort(y.begin(), y.end()); return x == y; }
is_email(str s) -> bool { std::string t = S(s); size_t at = t.find('@'); if (at == std::string::npos || at == 0 || at != t.rfind('@')) return false; size_t dot = t.find('.', at); return dot != std::string::npos && dot > at + 1 && dot + 1 < t.size() && t.find(' ') == std::string::npos; }
is_url(str s) -> bool { std::string t = S(s); return t.compare(0, 7, "http://") == 0 || t.compare(0, 8, "https://") == 0 || t.compare(0, 6, "ftp://") == 0; }
is_numeric_str(str s) -> bool { std::string t = S(s); if (t.empty()) return false; char* end = nullptr; std::strtod(t.c_str(), &end); return end && *end == 0; }
# ---- case styles --------------------------------------------------------------------------------------------
camel_case(str s) -> str = R(joinWords(wordsOf(S(s)), "", false, true))
pascal_case(str s) -> str = R(joinWords(wordsOf(S(s)), "", true, true))
snake_case(str s) -> str = R(joinWords(wordsOf(S(s)), "_", false, false))
kebab_case(str s) -> str = R(joinWords(wordsOf(S(s)), "-", false, false))
const_case(str s) -> str { std::string r = joinWords(wordsOf(S(s)), "_", false, false); for (char& c : r) c = (char)std::toupper((unsigned char)c); return R(r); }
sentence_case(str s) -> str { std::string t = S(s); bool start = true; for (char& c : t) { if (start && std::isalpha((unsigned char)c)) { c = (char)std::toupper((unsigned char)c); start = false; } else c = (char)std::tolower((unsigned char)c); if (c == '.' || c == '!' || c == '?') start = true; } return R(t); }
acronym(str s) -> str { std::string r; for (auto& w : splitAny(S(s), " \t\n-_")) r += (char)std::toupper((unsigned char)w[0]); return R(r); }
reverse_words(str s) -> str { auto w = splitAny(S(s), " \t\n"); std::reverse(w.begin(), w.end()); std::string r; for (size_t i = 0; i < w.size(); ++i) { if (i) r += " "; r += w[i]; } return R(r); }
word_count(str s) -> i64 = (int64_t)splitAny(S(s), " \t\r\n").size()
sort_chars(str s) -> str { std::string t = S(s); std::sort(t.begin(), t.end()); return R(t); }
dedupe_chars(str s) -> str { std::string t = S(s), r; std::set<char> seen; for (char c : t) if (seen.insert(c).second) r += c; return R(r); }
replace_char(str s, char a, char b) -> str { std::string t = S(s), x = S(cxi_str_from_char(a)), y = S(cxi_str_from_char(b)); size_t p = 0; while ((p = t.find(x, p)) != std::string::npos) { t.replace(p, x.size(), y); p += y.size(); } return R(t); }
remove_chars(str s, str chars) -> str { std::string t = S(s), c = S(chars), r; for (char x : t) if (c.find(x) == std::string::npos) r += x; return R(r); }
keep_chars(str s, str chars) -> str { std::string t = S(s), c = S(chars), r; for (char x : t) if (c.find(x) != std::string::npos) r += x; return R(r); }
# ---- formatting ---------------------------------------------------------------------------------------------
zfill(str s, i64 width) -> str { std::string t = S(s); bool neg = !t.empty() && t[0] == '-'; std::string d = neg ? t.substr(1) : t; while ((int64_t)d.size() + (neg ? 1 : 0) < width) d = "0" + d; return R((neg ? "-" : "") + d); }
int_width(i64 n, i64 width) -> str { std::string t = std::to_string(n); while ((int64_t)t.size() < width) t = " " + t; return R(t); }
ordinal(i64 n) -> str { int64_t a = n < 0 ? -n : n; int64_t m100 = a % 100, m10 = a % 10; const char* suf = (m100 >= 11 && m100 <= 13) ? "th" : m10 == 1 ? "st" : m10 == 2 ? "nd" : m10 == 3 ? "rd" : "th"; return R(std::to_string(n) + suf); }
plural(i64 n, str word) -> str { std::string w = S(word); std::string r; if (n == 1 || n == -1) r = w; else if (!w.empty() && (w.back() == 's' || w.back() == 'x' || w.back() == 'z' || (w.size() > 1 && (w.compare(w.size() - 2, 2, "ch") == 0 || w.compare(w.size() - 2, 2, "sh") == 0)))) r = w + "es"; else if (w.size() > 1 && w.back() == 'y' && !std::strchr("aeiou", w[w.size() - 2])) r = w.substr(0, w.size() - 1) + "ies"; else r = w + "s"; return R(std::to_string(n) + " " + r); }
human_size(i64 bytes) -> str { static const char* u[] = {"B", "KB", "MB", "GB", "TB", "PB"}; double v = (double)bytes; int i = 0; while (std::fabs(v) >= 1024 && i < 5) { v /= 1024; ++i; } char b[64]; if (i == 0) snprintf(b, sizeof b, "%lld B", (long long)bytes); else snprintf(b, sizeof b, "%.1f %s", v, u[i]); return R(b); }
format_money(f64 v, str symbol) -> str { char b[64]; snprintf(b, sizeof b, "%.2f", std::fabs(v)); std::string s = b, ip = s.substr(0, s.find('.')), fp = s.substr(s.find('.')); std::string out; int c = 0; for (size_t i = ip.size(); i-- > 0;) { out = ip[i] + out; if (++c % 3 == 0 && i > 0) out = "," + out; } return R((v < 0 ? "-" : "") + S(symbol) + out + fp); }
format_percent(f64 v, i64 digits) -> str { char b[64]; snprintf(b, sizeof b, "%.*f%%", (int)digits, v); return R(b); }
format_sci(f64 v, i64 digits) -> str { char b[64]; snprintf(b, sizeof b, "%.*e", (int)digits, v); return R(b); }
format_fixed(f64 v, i64 width, i64 digits) -> str { char b[96]; snprintf(b, sizeof b, "%*.*f", (int)width, (int)digits, v); return R(b); }
bar(f64 value, f64 maxv, i64 width) -> str { double f = maxv > 0 ? value / maxv : 0; f = f < 0 ? 0 : (f > 1 ? 1 : f); int64_t n = (int64_t)std::llround(f * (double)width); std::string r; for (int64_t i = 0; i < width; ++i) r += (i < n) ? "█" : "░"; return R(r); }
progress_bar(f64 fraction, i64 width) -> str { double f = fraction < 0 ? 0 : (fraction > 1 ? 1 : fraction); int64_t n = (int64_t)std::llround(f * (double)width); std::string r = "["; for (int64_t i = 0; i < width; ++i) r += (i < n) ? "#" : "-"; char b[16]; snprintf(b, sizeof b, "] %3d%%", (int)std::llround(f * 100)); return R(r + b); }
sparkline(fl values) -> str { auto v = cxu::floatsOf(values); if (v.empty()) return R(""); double lo = *std::min_element(v.begin(), v.end()), hi = *std::max_element(v.begin(), v.end()); static const char* g[] = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"}; std::string r; for (double d : v) { int k = hi > lo ? (int)((d - lo) / (hi - lo) * 7.999) : 3; r += g[k]; } return R(r); }
indent(str s, i64 n) -> str { std::string t = S(s), pad((size_t)(n < 0 ? 0 : n), ' '), r = pad; for (size_t i = 0; i < t.size(); ++i) { r += t[i]; if (t[i] == '\n' && i + 1 < t.size()) r += pad; } return R(r); }
dedent(str s) -> str { std::string t = S(s); std::vector<std::string> lines; std::stringstream ss(t); std::string ln; size_t m = 1000; while (std::getline(ss, ln)) { lines.push_back(ln); size_t k = ln.find_first_not_of(" \t"); if (k != std::string::npos) m = std::min(m, k); } std::string r; for (size_t i = 0; i < lines.size(); ++i) { if (i) r += "\n"; r += lines[i].size() >= m && m != 1000 ? lines[i].substr(m) : lines[i]; } return R(r); }
template_fill(str tmpl, sl keys, sl values) -> str { std::string t = S(tmpl); auto k = cxu::strsOf(keys), v = cxu::strsOf(values); for (size_t i = 0; i < k.size() && i < v.size(); ++i) { std::string m = "{" + k[i] + "}"; size_t p = 0; while ((p = t.find(m, p)) != std::string::npos) { t.replace(p, m.size(), v[i]); p += v[i].size(); } } return R(t); }
# ---- encodings and escapes ------------------------------------------------------------------------------------
escape(str s) -> str { std::string r; for (unsigned char c : S(s)) { switch (c) { case '\n': r += "\\n"; break; case '\t': r += "\\t"; break; case '\r': r += "\\r"; break; case '"': r += "\\\""; break; case '\\': r += "\\\\"; break; default: if (c < 32) { char b[8]; snprintf(b, sizeof b, "\\x%02x", c); r += b; } else r += (char)c; } } return R(r); }
unescape(str s) -> str { std::string t = S(s), r; for (size_t i = 0; i < t.size(); ++i) { if (t[i] == '\\' && i + 1 < t.size()) { char n = t[++i]; switch (n) { case 'n': r += '\n'; break; case 't': r += '\t'; break; case 'r': r += '\r'; break; case '0': r += '\0'; break; case 'x': if (i + 2 < t.size()) { r += (char)std::strtol(t.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; } break; default: r += n; } } else r += t[i]; } return R(r); }
html_escape(str s) -> str { std::string r; for (char c : S(s)) { switch (c) { case '&': r += "&amp;"; break; case '<': r += "&lt;"; break; case '>': r += "&gt;"; break; case '"': r += "&quot;"; break; case '\'': r += "&#39;"; break; default: r += c; } } return R(r); }
html_unescape(str s) -> str { std::string t = S(s); static const char* from[] = {"&lt;", "&gt;", "&quot;", "&#39;", "&amp;"}; static const char* to[] = {"<", ">", "\"", "'", "&"}; for (int k = 0; k < 5; ++k) { size_t p = 0; std::string f = from[k]; while ((p = t.find(f, p)) != std::string::npos) { t.replace(p, f.size(), to[k]); p += 1; } } return R(t); }
crc32(str s) -> i64 { uint32_t c = 0xFFFFFFFFu; for (unsigned char b : S(s)) { c ^= b; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); } return (int64_t)(c ^ 0xFFFFFFFFu); }
fnv1a(str s) -> i64 { uint64_t h = 1469598103934665603ULL; for (unsigned char b : S(s)) { h ^= b; h *= 1099511628211ULL; } return (int64_t)h; }
rot13(str s) -> str { std::string t = S(s); for (char& c : t) { if (c >= 'a' && c <= 'z') c = (char)('a' + (c - 'a' + 13) % 26); else if (c >= 'A' && c <= 'Z') c = (char)('A' + (c - 'A' + 13) % 26); } return R(t); }
to_binary_str(str s) -> str { std::string r; for (unsigned char c : S(s)) { for (int k = 7; k >= 0; --k) r += ((c >> k) & 1) ? '1' : '0'; r += ' '; } if (!r.empty()) r.pop_back(); return R(r); }
morse(str s) -> str { static const char* m[] = {".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--.."}; static const char* d[] = {"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----."}; std::string r; for (unsigned char c : S(s)) { if (std::isalpha(c)) r += std::string(m[std::tolower(c) - 'a']) + " "; else if (std::isdigit(c)) r += std::string(d[c - '0']) + " "; else if (c == ' ') r += "/ "; } if (!r.empty()) r.pop_back(); return R(r); }
# ---- similarity ---------------------------------------------------------------------------------------------
hamming(str a, str b) -> i64 { std::string x = S(a), y = S(b); if (x.size() != y.size()) { cxi_raise_cstr("hamming: strings must have the same length"); return 0; } int64_t d = 0; for (size_t i = 0; i < x.size(); ++i) d += x[i] != y[i]; return d; }
similarity(str a, str b) -> f64 { std::string x = S(a), y = S(b); if (x.empty() && y.empty()) return 1.0; std::vector<int> prev(y.size() + 1), cur(y.size() + 1); for (size_t j = 0; j <= y.size(); ++j) prev[j] = (int)j; for (size_t i = 1; i <= x.size(); ++i) { cur[0] = (int)i; for (size_t j = 1; j <= y.size(); ++j) cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (x[i - 1] != y[j - 1])}); prev = cur; } return 1.0 - (double)prev[y.size()] / (double)std::max(x.size(), y.size()); }
soundex(str s) -> str { std::string t = S(s), r; static const char* code = "01230120022455012623010202"; char last = 0; for (unsigned char c : t) { if (!std::isalpha(c)) continue; char u = (char)std::toupper(c); char k = code[u - 'A']; if (r.empty()) { r += u; last = k; } else { if (k != '0' && k != last) r += k; if (u != 'H' && u != 'W') last = k; } if (r.size() == 4) break; } while (!r.empty() && r.size() < 4) r += '0'; return R(r); }
utf8_length(str s) -> i64 = (int64_t)utf8len(S(s))
repeat_join(str s, i64 n, str sep) -> str { std::string r; for (int64_t i = 0; i < n; ++i) { if (i) r += S(sep); r += S(s); } return R(r); }
