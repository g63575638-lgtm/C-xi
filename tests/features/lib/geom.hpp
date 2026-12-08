#pragma once
#include <string>
#include <vector>
namespace geom {
    double area_circle(double r);
    int clamp_int(int v, int lo, int hi);
    std::string greet(const std::string& name);
    double sum(const std::vector<double>& v);
    inline long fib(long n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
    inline bool is_even(int n) { return n % 2 == 0; }
}
#define GEOM_VERSION 7
#define GEOM_NAME "geom"
