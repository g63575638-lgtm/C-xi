// std/core — extended I/O, conversions and helpers.

#include "runtime/cxi_internal.h"

#include <chrono>
#include <cerrno>
#include <climits>
#include <cmath>
#include <string>

static std::string S(CxiStr* s) { return cxi_path_of(s); }

static void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

extern "C" {

void cxi_eprint(CxiStr* s) {
    if (s && s->len > 0) fwrite(cxi_sdata(s), 1, static_cast<size_t>(s->len), stderr);
}

void cxi_eprintln(CxiStr* s) {
    cxi_eprint(s);
    fputc('\n', stderr);
}

void cxi_flush() { fflush(stdout); }

CxiStr* cxi_read_all() {
    std::string all;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, stdin)) > 0) all.append(buf, n);
    return cxi_str_new(all.data(), static_cast<int64_t>(all.size()));
}

static bool parseInt(const std::string& t, int64_t base, int64_t& out) {
    std::string s = t;
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    if (a == std::string::npos) return false;
    s = s.substr(a, b - a + 1);
    std::string clean;
    for (char c : s) if (c != '_') clean.push_back(c);
    errno = 0;
    char* end = nullptr;
    long long v = strtoll(clean.c_str(), &end, static_cast<int>(base));
    if (errno != 0 || !end || *end != 0 || clean.empty()) return false;
    out = v;
    return true;
}

static bool parseFloat(const std::string& t, double& out) {
    std::string s = t;
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    if (a == std::string::npos) return false;
    s = s.substr(a, b - a + 1);
    for (char& c : s) if (c == ',') c = '.';
    errno = 0;
    char* end = nullptr;
    double v = strtod(s.c_str(), &end);
    if (errno != 0 || !end || *end != 0 || s.empty()) return false;
    out = v;
    return true;
}

int64_t cxi_to_int(CxiStr* s) {
    int64_t v;
    if (!parseInt(S(s), 10, v)) {
        cxi_raise_cstr(("cannot convert \"" + S(s) + "\" to an integer").c_str());
        return 0;
    }
    return v;
}

double cxi_to_float(CxiStr* s) {
    double v;
    if (!parseFloat(S(s), v)) {
        cxi_raise_cstr(("cannot convert \"" + S(s) + "\" to a number").c_str());
        return 0;
    }
    return v;
}

int32_t cxi_to_bool(CxiStr* s) {
    std::string t = S(s);
    for (char& c : t) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return (t == "true" || t == "1" || t == "yes" || t == "y" || t == "on" || t == "да") ? 1 : 0;
}

int32_t cxi_is_int(CxiStr* s) { int64_t v; return parseInt(S(s), 10, v) ? 1 : 0; }
int32_t cxi_is_float(CxiStr* s) { double v; return parseFloat(S(s), v) ? 1 : 0; }

int64_t cxi_to_int_or(CxiStr* s, int64_t def) {
    int64_t v;
    return parseInt(S(s), 10, v) ? v : def;
}

double cxi_to_float_or(CxiStr* s, double def) {
    double v;
    return parseFloat(S(s), v) ? v : def;
}

int64_t cxi_parse_int(CxiStr* s, int64_t base) {
    int64_t v;
    if (base < 2 || base > 36 || !parseInt(S(s), base, v)) {
        cxi_raise_cstr(("cannot parse \"" + S(s) + "\" as base-" + std::to_string(base) + " integer").c_str());
        return 0;
    }
    return v;
}

static CxiStr* radix(int64_t v, int base, bool prefix) {
    bool neg = v < 0;
    uint64_t u = neg ? static_cast<uint64_t>(-(v + 1)) + 1 : static_cast<uint64_t>(v);
    std::string r;
    if (u == 0) r = "0";
    while (u) { r.insert(r.begin(), "0123456789abcdef"[u % base]); u /= base; }
    if (prefix) r = (base == 16 ? "0x" : base == 2 ? "0b" : "0") + r;
    if (neg) r = "-" + r;
    return cxi_str_new(r.data(), static_cast<int64_t>(r.size()));
}
CxiStr* cxi_to_hex(int64_t v) { return radix(v, 16, false); }
CxiStr* cxi_to_bin(int64_t v) { return radix(v, 2, false); }
CxiStr* cxi_to_oct(int64_t v) { return radix(v, 8, false); }
CxiStr* cxi_to_base(int64_t v, int64_t base) {
    if (base < 2 || base > 16) { cxi_raise_cstr("to_base: base must be 2..16"); return cxi_str_new("", 0); }
    return radix(v, static_cast<int>(base), false);
}

int64_t cxi_code_of(int32_t cp) { return cp; }

int32_t cxi_char_of(int64_t cp) { return static_cast<int32_t>(cp); }

CxiStr* cxi_from_code(int64_t cp) {
    std::string s;
    appendUtf8(s, static_cast<uint32_t>(cp));
    return cxi_str_new(s.data(), static_cast<int64_t>(s.size()));
}

void cxi_abort() { abort(); }

CxiStr* cxi_version() { return cxi_str_new("C Xi 0.2.0", 10); }

double cxi_bench(void (*fn)()) {
    auto t0 = std::chrono::steady_clock::now();
    fn();
    auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

int32_t cxi_input_yes(CxiStr* prompt) {
    CxiStr* s = cxi_ask(prompt);
    std::string t = S(s);
    for (char& c : t) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return (t == "y" || t == "yes" || t == "д" || t == "да" || t == "1" || t == "true") ? 1 : 0;
}

int64_t cxi_input_int(CxiStr* prompt) {
    for (;;) {
        CxiStr* s = cxi_ask(prompt);
        int64_t v;
        if (parseInt(S(s), 10, v)) return v;
        if (feof(stdin)) return 0;
        fputs("Please enter an integer.\n", stdout);
    }
}

double cxi_input_float(CxiStr* prompt) {
    for (;;) {
        CxiStr* s = cxi_ask(prompt);
        double v;
        if (parseFloat(S(s), v)) return v;
        if (feof(stdin)) return 0;
        fputs("Please enter a number.\n", stdout);
    }
}

} // extern "C"
