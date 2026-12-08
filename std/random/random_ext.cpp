// std/random — extra random generators.

#include "runtime/cxi_internal.h"

#include <cmath>
#include <random>

extern "C" {

int32_t cxi_random_bool() { return cxi_random_int(0, 1) ? 1 : 0; }

int32_t cxi_random_chance(double p) { return cxi_random_float() < p ? 1 : 0; }

double cxi_random_normal(double mean, double sd) {
    double u1 = cxi_random_float(), u2 = cxi_random_float();
    if (u1 < 1e-12) u1 = 1e-12;
    return mean + sd * std::sqrt(-2.0 * std::log(u1)) * std::cos(2 * 3.14159265358979323846 * u2);
}

CxiStr* cxi_random_str(int64_t n) {
    static const char* abc = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    std::string s;
    for (int64_t i = 0; i < n; ++i) s.push_back(abc[cxi_random_int(0, 61)]);
    return cxi_str_of(s);
}

int64_t cxi_random_color() { return cxi_random_int(0, 0xFFFFFF); }

CxiStr* cxi_random_uuid() {
    char b[40];
    snprintf(b, sizeof b, "%08x-%04x-4%03x-%04x-%08x%04x",
             (unsigned)cxi_random_int(0, 0xFFFFFFFFLL), (unsigned)cxi_random_int(0, 0xFFFF),
             (unsigned)cxi_random_int(0, 0xFFF), (unsigned)(0x8000 | cxi_random_int(0, 0x3FFF)),
             (unsigned)cxi_random_int(0, 0xFFFFFFFFLL), (unsigned)cxi_random_int(0, 0xFFFF));
    return cxi_cstr_of(b);
}

CxiStr* cxi_random_word() {
    static const char* syl[] = {"ka", "to", "mi", "re", "su", "no", "la", "vi", "ze", "po", "an", "el"};
    std::string w;
    int64_t n = cxi_random_int(2, 4);
    for (int64_t i = 0; i < n; ++i) w += syl[cxi_random_int(0, 11)];
    return cxi_str_of(w);
}

int64_t cxi_dice(int64_t sides) { return sides < 1 ? 0 : cxi_random_int(1, sides); }

} // extern "C"
