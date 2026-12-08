#include "geom.hpp"
namespace geom {
double area_circle(double r) { return 3.141592653589793 * r * r; }
int clamp_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
std::string greet(const std::string& name) { return "Hello, " + name + "!"; }
double sum(const std::vector<double>& v) { double s = 0; for (double x : v) s += x; return s; }
}
