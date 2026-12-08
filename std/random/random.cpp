#include "runtime/cxi_internal.h"

#include <chrono>
#include <climits>
#include <random>

extern "C" {

static std::mt19937_64& rng() {
    static std::mt19937_64 engine(static_cast<uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    return engine;
}

void cxi_random_seed(int64_t seed) { rng().seed(static_cast<uint64_t>(seed)); }

int64_t cxi_random_int(int64_t lo, int64_t hi) {
    if (hi < lo) return lo;
    return static_cast<int64_t>(rng()() % static_cast<uint64_t>(hi - lo + 1)) + lo;
}

double cxi_random_float() {
    return static_cast<double>(rng()()) / static_cast<double>(UINT64_MAX);
}

double cxi_random_float_range(double lo, double hi) {
    return lo + (hi - lo) * cxi_random_float();
}

} // extern "C"
