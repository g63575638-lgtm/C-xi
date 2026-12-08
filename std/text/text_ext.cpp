// std/text — extended string helpers (Unicode-aware where it matters).

#include "runtime/cxi_internal.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cmath>
#include <functional>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// UTF-8 helpers
// ---------------------------------------------------------------------------

static std::vector<uint32_t> decode(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = c;
        size_t n = 1;
        if (c >= 0xF0) { cp = c & 0x07; n = 4; }
        else if (c >= 0xE0) { cp = c & 0x0F; n = 3; }
        else if (c >= 0xC0) { cp = c & 0x1F; n = 2; }
        for (size_t k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        out.push_back(cp);
        i += n;
    }
    return out;
}

static void put(std::string& out, uint32_t cp) {
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    else if (cp < 0x10000) { out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    else { out.push_back(static_cast<char>(0xF0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
}

static std::string encode(const std::vector<uint32_t>& v) {
    std::string s;
    for (uint32_t c : v) put(s, c);
    return s;
}

static uint32_t toUp(uint32_t c) {
    if (c < 0x80) return static_cast<uint32_t>(toupper(static_cast<int>(c)));
    if ((c >= 0xE0 && c <= 0xFE && c != 0xF7)) return c - 32;             // Latin-1
    if (c >= 0x430 && c <= 0x44F) return c - 32;                            // Cyrillic а-я
    if (c >= 0x450 && c <= 0x45F) return c - 80;                            // ѐ-џ
    if (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2) return c - 32;              // Greek
    if (c >= 0x100 && c <= 0x17F && (c & 1) && c != 0x131 && c != 0x138) return c - 1; // Latin Ext-A (approx.)
    return c;
}

static uint32_t toLow(uint32_t c) {
    if (c < 0x80) return static_cast<uint32_t>(tolower(static_cast<int>(c)));
    if ((c >= 0xC0 && c <= 0xDE && c != 0xD7)) return c + 32;
    if (c >= 0x410 && c <= 0x42F) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    if (c >= 0x391 && c <= 0x3A9) return c + 32;
    if (c >= 0x100 && c <= 0x17F && !(c & 1) && c != 0x130 && c != 0x138) return c + 1;
    return c;
}

static bool isLetterCp(uint32_t c) {
    if (c < 0x80) return isalpha(static_cast<int>(c)) != 0;
    return (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7) || (c >= 0x370 && c <= 0x3FF) ||
           (c >= 0x400 && c <= 0x4FF);
}

static bool isSpaceCp(uint32_t c) { return c == ' ' || (c >= 9 && c <= 13) || c == 0xA0 || c == 0x3000; }

static std::string S(CxiStr* s) { return cxi_path_of(s); }

extern "C" {

CxiStr* cxi_utf8_case(CxiStr* s, int32_t upper) {
    auto cps = decode(S(s));
    for (auto& c : cps) c = (upper & 0xFF) ? toUp(c) : toLow(c);
    return cxi_str_of(encode(cps));
}

int64_t cxi_text_count_chars(CxiStr* s) { return static_cast<int64_t>(decode(S(s)).size()); }

CxiStr* cxi_text_substr(CxiStr* s, int64_t from, int64_t count) {
    auto cps = decode(S(s));
    int64_t n = static_cast<int64_t>(cps.size());
    if (from < 0) from = std::max<int64_t>(0, n + from);
    if (from > n) from = n;
    if (count < 0 || from + count > n) count = n - from;
    return cxi_str_of(encode(std::vector<uint32_t>(cps.begin() + from, cps.begin() + from + count)));
}

CxiStr* cxi_text_reverse(CxiStr* s) {
    auto cps = decode(S(s));
    std::reverse(cps.begin(), cps.end());
    return cxi_str_of(encode(cps));
}

CxiStr* cxi_text_repeat(CxiStr* s, int64_t n) {
    std::string r, t = S(s);
    for (int64_t i = 0; i < n; ++i) r += t;
    return cxi_str_of(r);
}

static CxiStr* padImpl(CxiStr* s, int64_t w, CxiStr* fill, int mode) {
    std::string t = S(s), f = fill && fill->len ? S(fill) : " ";
    int64_t len = static_cast<int64_t>(decode(t).size());
    if (w <= len) return s;
    int64_t total = w - len, left = mode == 0 ? 0 : mode == 1 ? total : total / 2, right = total - left;
    auto mk = [&](int64_t n) { std::string r; for (int64_t i = 0; i < n; ++i) r += f; return r; };
    return cxi_str_of(mk(left) + t + mk(right));
}
CxiStr* cxi_text_pad_right(CxiStr* s, int64_t w, CxiStr* f) { return padImpl(s, w, f, 0); }
CxiStr* cxi_text_pad_left(CxiStr* s, int64_t w, CxiStr* f) { return padImpl(s, w, f, 1); }
CxiStr* cxi_text_center(CxiStr* s, int64_t w, CxiStr* f) { return padImpl(s, w, f, 2); }

int64_t cxi_text_count(CxiStr* s, CxiStr* sub) {
    std::string t = S(s), n = S(sub);
    if (n.empty()) return 0;
    int64_t c = 0;
    for (size_t p = t.find(n); p != std::string::npos; p = t.find(n, p + n.size())) ++c;
    return c;
}

CxiStr* cxi_text_capitalize(CxiStr* s) {
    auto cps = decode(S(s));
    for (size_t i = 0; i < cps.size(); ++i) cps[i] = i == 0 ? toUp(cps[i]) : toLow(cps[i]);
    return cxi_str_of(encode(cps));
}

CxiStr* cxi_text_title(CxiStr* s) {
    auto cps = decode(S(s));
    bool start = true;
    for (auto& c : cps) {
        if (isLetterCp(c)) { c = start ? toUp(c) : toLow(c); start = false; }
        else start = true;
    }
    return cxi_str_of(encode(cps));
}

CxiStr* cxi_text_swapcase(CxiStr* s) {
    auto cps = decode(S(s));
    for (auto& c : cps) { uint32_t u = toUp(c); c = u != c ? u : toLow(c); }
    return cxi_str_of(encode(cps));
}

CxiStr* cxi_text_trim_left(CxiStr* s) {
    auto cps = decode(S(s));
    size_t i = 0;
    while (i < cps.size() && isSpaceCp(cps[i])) ++i;
    return cxi_str_of(encode(std::vector<uint32_t>(cps.begin() + i, cps.end())));
}

CxiStr* cxi_text_trim_right(CxiStr* s) {
    auto cps = decode(S(s));
    while (!cps.empty() && isSpaceCp(cps.back())) cps.pop_back();
    return cxi_str_of(encode(cps));
}

CxiStr* cxi_text_strip_chars(CxiStr* s, CxiStr* chars) {
    auto cps = decode(S(s)), set = decode(S(chars));
    size_t a = 0, b = cps.size();
    auto in = [&](uint32_t c) { return std::find(set.begin(), set.end(), c) != set.end(); };
    while (a < b && in(cps[a])) ++a;
    while (b > a && in(cps[b - 1])) --b;
    return cxi_str_of(encode(std::vector<uint32_t>(cps.begin() + a, cps.begin() + b)));
}

void* cxi_text_lines(CxiStr* s) {
    std::vector<std::string> v;
    std::string t = S(s), cur;
    for (char c : t) {
        if (c == '\n') { if (!cur.empty() && cur.back() == '\r') cur.pop_back(); v.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    if (!cur.empty()) v.push_back(cur);
    return cxi_strlist_of(v);
}

void* cxi_text_words(CxiStr* s) {
    std::vector<std::string> v;
    auto cps = decode(S(s));
    std::vector<uint32_t> cur;
    for (uint32_t c : cps) {
        if (isSpaceCp(c)) { if (!cur.empty()) { v.push_back(encode(cur)); cur.clear(); } }
        else cur.push_back(c);
    }
    if (!cur.empty()) v.push_back(encode(cur));
    return cxi_strlist_of(v);
}

void* cxi_text_chars(CxiStr* s) {
    std::vector<std::string> v;
    for (uint32_t c : decode(S(s))) { std::string t; put(t, c); v.push_back(t); }
    return cxi_strlist_of(v);
}

int32_t cxi_text_is_digit(int32_t c) { return c >= '0' && c <= '9'; }
int32_t cxi_text_is_alpha(int32_t c) { return isLetterCp(static_cast<uint32_t>(c)); }
int32_t cxi_text_is_alnum(int32_t c) { return isLetterCp(static_cast<uint32_t>(c)) || (c >= '0' && c <= '9'); }
int32_t cxi_text_is_space(int32_t c) { return isSpaceCp(static_cast<uint32_t>(c)); }
int32_t cxi_text_is_upper(int32_t c) { return isLetterCp(static_cast<uint32_t>(c)) && toLow(static_cast<uint32_t>(c)) != static_cast<uint32_t>(c); }
int32_t cxi_text_is_lower(int32_t c) { return isLetterCp(static_cast<uint32_t>(c)) && toUp(static_cast<uint32_t>(c)) != static_cast<uint32_t>(c); }
int32_t cxi_text_is_punct(int32_t c) { return c < 0x80 && ispunct(c); }
int32_t cxi_text_upper_char(int32_t c) { return static_cast<int32_t>(toUp(static_cast<uint32_t>(c))); }
int32_t cxi_text_lower_char(int32_t c) { return static_cast<int32_t>(toLow(static_cast<uint32_t>(c))); }

int32_t cxi_text_all_digits(CxiStr* s) {
    std::string t = S(s);
    if (t.empty()) return 0;
    for (char c : t) if (!isdigit(static_cast<unsigned char>(c))) return 0;
    return 1;
}

int32_t cxi_text_is_palindrome(CxiStr* s) {
    std::vector<uint32_t> v;
    for (uint32_t c : decode(S(s))) if (isLetterCp(c) || (c >= '0' && c <= '9')) v.push_back(toLow(c));
    for (size_t i = 0; i < v.size() / 2; ++i) if (v[i] != v[v.size() - 1 - i]) return 0;
    return 1;
}

CxiStr* cxi_text_format_f(double v, int64_t digits) {
    char buf[64];
    snprintf(buf, sizeof buf, "%.*f", static_cast<int>(digits), v);
    return cxi_cstr_of(buf);
}

CxiStr* cxi_text_thousands(int64_t v) {
    std::string d = std::to_string(v < 0 ? -v : v), r;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i && (d.size() - i) % 3 == 0) r.push_back(' ');
        r.push_back(d[i]);
    }
    return cxi_str_of(v < 0 ? "-" + r : r);
}

int64_t cxi_text_levenshtein(CxiStr* a, CxiStr* b) {
    auto x = decode(S(a)), y = decode(S(b));
    std::vector<int64_t> prev(y.size() + 1), cur(y.size() + 1);
    for (size_t j = 0; j <= y.size(); ++j) prev[j] = static_cast<int64_t>(j);
    for (size_t i = 1; i <= x.size(); ++i) {
        cur[0] = static_cast<int64_t>(i);
        for (size_t j = 1; j <= y.size(); ++j)
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (x[i - 1] == y[j - 1] ? 0 : 1)});
        std::swap(prev, cur);
    }
    return prev[y.size()];
}

CxiStr* cxi_text_slugify(CxiStr* s) {
    static const char* cyr[] = {"a","b","v","g","d","e","zh","z","i","y","k","l","m","n","o","p","r","s","t","u","f","h","c","ch","sh","sch","","y","","e","yu","ya"};
    std::string r;
    bool dash = false;
    for (uint32_t c : decode(S(s))) {
        std::string piece;
        c = toLow(c);
        if (c < 0x80 && isalnum(static_cast<int>(c))) piece = std::string(1, static_cast<char>(c));
        else if (c >= 0x430 && c <= 0x44F) piece = cyr[c - 0x430];
        else if (c == 0x451) piece = "e";
        if (piece.empty()) { dash = !r.empty(); continue; }
        if (dash) { r.push_back('-'); dash = false; }
        r += piece;
    }
    return cxi_str_of(r);
}

CxiStr* cxi_text_hex_encode(CxiStr* s) {
    std::string r, t = S(s);
    char b[3];
    for (unsigned char c : t) { snprintf(b, sizeof b, "%02x", c); r += b; }
    return cxi_str_of(r);
}

CxiStr* cxi_text_hex_decode(CxiStr* s) {
    std::string r, t = S(s);
    for (size_t i = 0; i + 1 < t.size(); i += 2) r.push_back(static_cast<char>(strtol(t.substr(i, 2).c_str(), nullptr, 16)));
    return cxi_str_of(r);
}

CxiStr* cxi_text_base64_encode(CxiStr* s) {
    static const char* tb = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string in = S(s), r;
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        uint32_t n = (static_cast<unsigned char>(in[i]) << 16) | (static_cast<unsigned char>(in[i + 1]) << 8) | static_cast<unsigned char>(in[i + 2]);
        r += tb[(n >> 18) & 63]; r += tb[(n >> 12) & 63]; r += tb[(n >> 6) & 63]; r += tb[n & 63];
    }
    if (i + 1 == in.size()) {
        uint32_t n = static_cast<unsigned char>(in[i]) << 16;
        r += tb[(n >> 18) & 63]; r += tb[(n >> 12) & 63]; r += "==";
    } else if (i + 2 == in.size()) {
        uint32_t n = (static_cast<unsigned char>(in[i]) << 16) | (static_cast<unsigned char>(in[i + 1]) << 8);
        r += tb[(n >> 18) & 63]; r += tb[(n >> 12) & 63]; r += tb[(n >> 6) & 63]; r += '=';
    }
    return cxi_str_of(r);
}

CxiStr* cxi_text_base64_decode(CxiStr* s) {
    std::string in = S(s), r;
    uint32_t acc = 0; int bits = 0;
    for (char c : in) {
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+') v = 62;
        else if (c == '/') v = 63;
        else continue;
        acc = (acc << 6) | static_cast<uint32_t>(v); bits += 6;
        if (bits >= 8) { bits -= 8; r.push_back(static_cast<char>((acc >> bits) & 0xFF)); }
    }
    return cxi_str_of(r);
}

CxiStr* cxi_text_url_encode(CxiStr* s) {
    std::string r, t = S(s);
    char b[4];
    for (unsigned char c : t) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') r.push_back(static_cast<char>(c));
        else { snprintf(b, sizeof b, "%%%02X", c); r += b; }
    }
    return cxi_str_of(r);
}

CxiStr* cxi_text_url_decode(CxiStr* s) {
    std::string r, t = S(s);
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '%' && i + 2 < t.size()) { r.push_back(static_cast<char>(strtol(t.substr(i + 1, 2).c_str(), nullptr, 16))); i += 2; }
        else if (t[i] == '+') r.push_back(' ');
        else r.push_back(t[i]);
    }
    return cxi_str_of(r);
}

int64_t cxi_text_hash(CxiStr* s) {
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : S(s)) { h ^= c; h *= 1099511628211ULL; }
    return static_cast<int64_t>(h & 0x7FFFFFFFFFFFFFFFULL);
}

// ---- SHA-256 -----------------------------------------------------------------
static const uint32_t K256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};

static std::string sha256(const std::string& msg) {
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    std::string m = msg;
    uint64_t bitlen = static_cast<uint64_t>(msg.size()) * 8;
    m.push_back(static_cast<char>(0x80));
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; --i) m.push_back(static_cast<char>((bitlen >> (i * 8)) & 0xFF));
    auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (size_t off = 0; off < m.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (static_cast<unsigned char>(m[off + i * 4]) << 24) | (static_cast<unsigned char>(m[off + i * 4 + 1]) << 16) |
                   (static_cast<unsigned char>(m[off + i * 4 + 2]) << 8) | static_cast<unsigned char>(m[off + i * 4 + 3]);
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + S1 + ch + K256[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + mj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    char buf[9];
    std::string r;
    for (int i = 0; i < 8; ++i) { snprintf(buf, sizeof buf, "%08x", h[i]); r += buf; }
    return r;
}

CxiStr* cxi_text_sha256(CxiStr* s) { return cxi_str_of(sha256(S(s))); }

CxiStr* cxi_text_caesar(CxiStr* s, int64_t shift) {
    auto cps = decode(S(s));
    int64_t sh = ((shift % 26) + 26) % 26;
    for (auto& c : cps) {
        if (c >= 'a' && c <= 'z') c = 'a' + (c - 'a' + sh) % 26;
        else if (c >= 'A' && c <= 'Z') c = 'A' + (c - 'A' + sh) % 26;
    }
    return cxi_str_of(encode(cps));
}

CxiStr* cxi_text_roman(int64_t n) {
    if (n <= 0 || n >= 4000) { cxi_raise_cstr("roman: number must be 1..3999"); return cxi_str_of(""); }
    static const int vals[] = {1000,900,500,400,100,90,50,40,10,9,5,4,1};
    static const char* syms[] = {"M","CM","D","CD","C","XC","L","XL","X","IX","V","IV","I"};
    std::string r;
    for (int i = 0; i < 13; ++i) while (n >= vals[i]) { r += syms[i]; n -= vals[i]; }
    return cxi_str_of(r);
}

CxiStr* cxi_text_wrap(CxiStr* s, int64_t width) {
    std::istringstream is(S(s));
    std::string w, line, out;
    int64_t len = 0;
    while (is >> w) {
        int64_t wl = static_cast<int64_t>(decode(w).size());
        if (len > 0 && len + 1 + wl > width) { out += line + "\n"; line.clear(); len = 0; }
        if (len > 0) { line += " "; ++len; }
        line += w; len += wl;
    }
    out += line;
    return cxi_str_of(out);
}

CxiStr* cxi_text_truncate(CxiStr* s, int64_t n, CxiStr* ellipsis) {
    auto cps = decode(S(s));
    if (static_cast<int64_t>(cps.size()) <= n) return s;
    auto el = decode(S(ellipsis));
    int64_t keep = std::max<int64_t>(0, n - static_cast<int64_t>(el.size()));
    std::vector<uint32_t> r(cps.begin(), cps.begin() + keep);
    r.insert(r.end(), el.begin(), el.end());
    return cxi_str_of(encode(r));
}

// ---- regular expressions (ECMAScript syntax) -----------------------------------
int32_t cxi_text_re_match(CxiStr* s, CxiStr* pat) {
    try { return std::regex_search(S(s), std::regex(S(pat))) ? 1 : 0; }
    catch (const std::regex_error&) { cxi_raise_cstr("invalid regular expression"); return 0; }
}

CxiStr* cxi_text_re_find(CxiStr* s, CxiStr* pat) {
    try { std::smatch m; std::string t = S(s); if (std::regex_search(t, m, std::regex(S(pat)))) return cxi_str_of(m.str(0)); return cxi_str_of(""); }
    catch (const std::regex_error&) { cxi_raise_cstr("invalid regular expression"); return cxi_str_of(""); }
}

void* cxi_text_re_find_all(CxiStr* s, CxiStr* pat) {
    std::vector<std::string> v;
    try {
        std::string t = S(s);
        std::regex re(S(pat));
        for (auto it = std::sregex_iterator(t.begin(), t.end(), re); it != std::sregex_iterator(); ++it) v.push_back(it->str(0));
    } catch (const std::regex_error&) { cxi_raise_cstr("invalid regular expression"); }
    return cxi_strlist_of(v);
}

CxiStr* cxi_text_re_replace(CxiStr* s, CxiStr* pat, CxiStr* rep) {
    try { return cxi_str_of(std::regex_replace(S(s), std::regex(S(pat)), S(rep))); }
    catch (const std::regex_error&) { cxi_raise_cstr("invalid regular expression"); return s; }
}

void* cxi_text_re_split(CxiStr* s, CxiStr* pat) {
    std::vector<std::string> v;
    try {
        std::string t = S(s);
        std::regex re(S(pat));
        std::sregex_token_iterator it(t.begin(), t.end(), re, -1), end;
        for (; it != end; ++it) v.push_back(it->str());
    } catch (const std::regex_error&) { cxi_raise_cstr("invalid regular expression"); }
    return cxi_strlist_of(v);
}

} // extern "C"
