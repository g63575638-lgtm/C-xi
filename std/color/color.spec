@prefix cxi_color_
@include <cstring>
@include <map>
@code
using cxu::S;
static CxiStr* R(const std::string& s) { return cxi_str_of(s); }
// Colors are i64 values 0xAARRGGBB where the alpha byte 0 means "opaque" (same layout as the gui module).
struct Rgba { double r, g, b, a; };
static double cl01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
static Rgba unpackC(int64_t c) { int a = (int)((c >> 24) & 255); return {((c >> 16) & 255) / 255.0, ((c >> 8) & 255) / 255.0, (c & 255) / 255.0, a == 0 ? 1.0 : a / 255.0}; }
static int64_t packC(double r, double g, double b, double a) {
    auto q = [](double v) { return (int64_t)std::llround(cl01(v) * 255.0); };
    int64_t al = a >= 0.999 ? 0 : std::max<int64_t>(1, q(a));
    return (al << 24) | (q(r) << 16) | (q(g) << 8) | q(b);
}
static void rgb2hsv(double r, double g, double b, double& h, double& s, double& v) {
    double mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn; v = mx; s = mx <= 0 ? 0 : d / mx;
    if (d <= 0) h = 0; else if (mx == r) h = std::fmod((g - b) / d, 6.0); else if (mx == g) h = (b - r) / d + 2; else h = (r - g) / d + 4;
    h *= 60; if (h < 0) h += 360;
}
static void hsv2rgb(double h, double s, double v, double& r, double& g, double& b) {
    h = std::fmod(h, 360.0); if (h < 0) h += 360; double c = v * s, x = c * (1 - std::fabs(std::fmod(h / 60, 2.0) - 1)), m = v - c;
    double rr = 0, gg = 0, bb = 0; int k = (int)(h / 60);
    switch (k) { case 0: rr = c; gg = x; break; case 1: rr = x; gg = c; break; case 2: gg = c; bb = x; break; case 3: gg = x; bb = c; break; case 4: rr = x; bb = c; break; default: rr = c; bb = x; }
    r = rr + m; g = gg + m; b = bb + m;
}
static void hsl2rgb(double h, double s, double l, double& r, double& g, double& b) {
    double c = (1 - std::fabs(2 * l - 1)) * s; double v = l + c / 2, sv = v <= 0 ? 0 : 2 * (1 - l / v); hsv2rgb(h, sv, v, r, g, b);
}
static double lin(double c) { return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
static double lumi(const Rgba& c) { return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b); }
static const std::map<std::string, int64_t>& names() {
    static const std::map<std::string, int64_t> m = {
        {"black", 0x000000}, {"white", 0xFFFFFF}, {"red", 0xFF0000}, {"green", 0x008000}, {"lime", 0x00FF00}, {"blue", 0x0000FF}, {"yellow", 0xFFFF00}, {"cyan", 0x00FFFF}, {"aqua", 0x00FFFF},
        {"magenta", 0xFF00FF}, {"fuchsia", 0xFF00FF}, {"gray", 0x808080}, {"grey", 0x808080}, {"silver", 0xC0C0C0}, {"maroon", 0x800000}, {"olive", 0x808000}, {"navy", 0x000080},
        {"purple", 0x800080}, {"teal", 0x008080}, {"orange", 0xFFA500}, {"pink", 0xFFC0CB}, {"brown", 0xA52A2A}, {"gold", 0xFFD700}, {"coral", 0xFF7F50}, {"salmon", 0xFA8072},
        {"crimson", 0xDC143C}, {"indigo", 0x4B0082}, {"violet", 0xEE82EE}, {"turquoise", 0x40E0D0}, {"skyblue", 0x87CEEB}, {"khaki", 0xF0E68C}, {"beige", 0xF5F5DC}, {"ivory", 0xFFFFF0},
        {"lavender", 0xE6E6FA}, {"mint", 0x98FF98}, {"tomato", 0xFF6347}, {"chocolate", 0xD2691E}, {"tan", 0xD2B48C}, {"plum", 0xDDA0DD}, {"orchid", 0xDA70D6}, {"slategray", 0x708090},
        {"darkgray", 0xA9A9A9}, {"lightgray", 0xD3D3D3}, {"darkblue", 0x00008B}, {"darkgreen", 0x006400}, {"darkred", 0x8B0000}, {"lightblue", 0xADD8E6}, {"lightgreen", 0x90EE90},
        {"hotpink", 0xFF69B4}, {"deepskyblue", 0x00BFFF}, {"royalblue", 0x4169E1}, {"forestgreen", 0x228B22}, {"firebrick", 0xB22222}, {"steelblue", 0x4682B4}, {"transparent", 0x01000000}};
    return m;
}
static int64_t ramp(const double (*stops)[3], int n, double t) {
    t = cl01(t) * (n - 1); int i = (int)t; if (i >= n - 1) i = n - 2; double f = t - i;
    return packC(stops[i][0] + (stops[i + 1][0] - stops[i][0]) * f, stops[i][1] + (stops[i + 1][1] - stops[i][1]) * f, stops[i][2] + (stops[i + 1][2] - stops[i][2]) * f, 1.0);
}
@end
rgb(i64 r, i64 g, i64 b) -> i64 = packC(r / 255.0, g / 255.0, b / 255.0, 1.0)
rgba(i64 r, i64 g, i64 b, i64 a) -> i64 = packC(r / 255.0, g / 255.0, b / 255.0, a / 255.0)
rgbf(f64 r, f64 g, f64 b) -> i64 = packC(r, g, b, 1.0)
hsv(f64 h, f64 s, f64 v) -> i64 { double r, g, b; hsv2rgb(h, cl01(s), cl01(v), r, g, b); return packC(r, g, b, 1.0); }
hsl(f64 h, f64 s, f64 l) -> i64 { double r, g, b; hsl2rgb(h, cl01(s), cl01(l), r, g, b); return packC(r, g, b, 1.0); }
color_r(i64 c) -> i64 = (c >> 16) & 255
color_g(i64 c) -> i64 = (c >> 8) & 255
color_b(i64 c) -> i64 = c & 255
color_a(i64 c) -> i64 { int a = (int)((c >> 24) & 255); return a == 0 ? 255 : a; }
with_alpha(i64 c, i64 a) -> i64 { Rgba k = unpackC(c); return packC(k.r, k.g, k.b, a / 255.0); }
color_hue(i64 c) -> f64 { Rgba k = unpackC(c); double h, s, v; rgb2hsv(k.r, k.g, k.b, h, s, v); return h; }
color_saturation(i64 c) -> f64 { Rgba k = unpackC(c); double h, s, v; rgb2hsv(k.r, k.g, k.b, h, s, v); return s; }
color_value(i64 c) -> f64 { Rgba k = unpackC(c); double h, s, v; rgb2hsv(k.r, k.g, k.b, h, s, v); return v; }
color_mix(i64 a, i64 b, f64 t) -> i64 { Rgba x = unpackC(a), y = unpackC(b); t = cl01(t); return packC(x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, x.a + (y.a - x.a) * t); }
lighten(i64 c, f64 amount) -> i64 { Rgba k = unpackC(c); return packC(k.r + (1 - k.r) * amount, k.g + (1 - k.g) * amount, k.b + (1 - k.b) * amount, k.a); }
darken(i64 c, f64 amount) -> i64 { Rgba k = unpackC(c); return packC(k.r * (1 - amount), k.g * (1 - amount), k.b * (1 - amount), k.a); }
saturate_color(i64 c, f64 amount) -> i64 { Rgba k = unpackC(c); double h, s, v, r, g, b; rgb2hsv(k.r, k.g, k.b, h, s, v); hsv2rgb(h, cl01(s + amount), v, r, g, b); return packC(r, g, b, k.a); }
desaturate(i64 c, f64 amount) -> i64 { Rgba k = unpackC(c); double h, s, v, r, g, b; rgb2hsv(k.r, k.g, k.b, h, s, v); hsv2rgb(h, cl01(s - amount), v, r, g, b); return packC(r, g, b, k.a); }
shift_hue(i64 c, f64 degrees) -> i64 { Rgba k = unpackC(c); double h, s, v, r, g, b; rgb2hsv(k.r, k.g, k.b, h, s, v); hsv2rgb(h + degrees, s, v, r, g, b); return packC(r, g, b, k.a); }
complement(i64 c) -> i64 { Rgba k = unpackC(c); double h, s, v, r, g, b; rgb2hsv(k.r, k.g, k.b, h, s, v); hsv2rgb(h + 180, s, v, r, g, b); return packC(r, g, b, k.a); }
invert_color(i64 c) -> i64 { Rgba k = unpackC(c); return packC(1 - k.r, 1 - k.g, 1 - k.b, k.a); }
grayscale(i64 c) -> i64 { Rgba k = unpackC(c); double y = 0.299 * k.r + 0.587 * k.g + 0.114 * k.b; return packC(y, y, y, k.a); }
brightness(i64 c, f64 factor) -> i64 { Rgba k = unpackC(c); return packC(k.r * factor, k.g * factor, k.b * factor, k.a); }
contrast_color(i64 c, f64 factor) -> i64 { Rgba k = unpackC(c); return packC((k.r - 0.5) * factor + 0.5, (k.g - 0.5) * factor + 0.5, (k.b - 0.5) * factor + 0.5, k.a); }
luminance(i64 c) -> f64 = lumi(unpackC(c))
contrast_ratio(i64 a, i64 b) -> f64 { double x = lumi(unpackC(a)), y = lumi(unpackC(b)); if (x < y) std::swap(x, y); return (x + 0.05) / (y + 0.05); }
text_color_for(i64 bg) -> i64 = lumi(unpackC(bg)) > 0.4 ? 0x111111 : 0xFFFFFF
color_distance(i64 a, i64 b) -> f64 { Rgba x = unpackC(a), y = unpackC(b); return std::sqrt((x.r - y.r) * (x.r - y.r) + (x.g - y.g) * (x.g - y.g) + (x.b - y.b) * (x.b - y.b)); }
color_hex(str s) -> i64 { std::string t = S(s); if (!t.empty() && t[0] == '#') t = t.substr(1); if (t.size() == 3) { std::string u; for (char c : t) { u += c; u += c; } t = u; } if (t.size() != 6 && t.size() != 8) return -1; char* e = nullptr; unsigned long long v = strtoull(t.c_str(), &e, 16); if (!e || *e) return -1; if (t.size() == 6) return (int64_t)v; int64_t al = (int64_t)(v & 255), rgb = (int64_t)(v >> 8); return ((al == 255 ? 0 : std::max<int64_t>(1, al)) << 24) | rgb; }
color_to_hex(i64 c) -> str { char b[16]; int a = (int)((c >> 24) & 255); if (a == 0) snprintf(b, sizeof b, "#%02x%02x%02x", (int)((c >> 16) & 255), (int)((c >> 8) & 255), (int)(c & 255)); else snprintf(b, sizeof b, "#%02x%02x%02x%02x", (int)((c >> 16) & 255), (int)((c >> 8) & 255), (int)(c & 255), a); return R(b); }
color_name(str name) -> i64 { std::string n = S(name); for (char& c : n) c = (char)tolower((unsigned char)c); auto it = names().find(n); if (it != names().end()) return it->second; if (!n.empty() && n[0] == '#') { std::string h = n; return cxi_color_color_hex(cxi_str_of(h)); } return -1; }
rainbow(i64 i, i64 n) -> i64 { double r, g, b; hsv2rgb(360.0 * (double)i / (double)(n < 1 ? 1 : n), 0.85, 1.0, r, g, b); return packC(r, g, b, 1.0); }
heatmap(f64 t) -> i64 { static const double s[5][3] = {{0, 0, 0.5}, {0, 0.7, 1}, {0.2, 1, 0.2}, {1, 0.9, 0}, {1, 0, 0}}; return ramp(s, 5, t); }
viridis(f64 t) -> i64 { static const double s[6][3] = {{0.267, 0.005, 0.329}, {0.254, 0.265, 0.530}, {0.164, 0.471, 0.558}, {0.134, 0.658, 0.518}, {0.477, 0.821, 0.318}, {0.993, 0.906, 0.144}}; return ramp(s, 6, t); }
plasma(f64 t) -> i64 { static const double s[6][3] = {{0.050, 0.030, 0.528}, {0.417, 0.001, 0.658}, {0.692, 0.165, 0.564}, {0.881, 0.393, 0.383}, {0.988, 0.652, 0.211}, {0.940, 0.975, 0.131}}; return ramp(s, 6, t); }
fire(f64 t) -> i64 { static const double s[5][3] = {{0, 0, 0}, {0.5, 0, 0}, {1, 0.35, 0}, {1, 0.85, 0.1}, {1, 1, 0.9}}; return ramp(s, 5, t); }
ice(f64 t) -> i64 { static const double s[4][3] = {{0.02, 0.05, 0.2}, {0.1, 0.4, 0.8}, {0.5, 0.85, 1}, {1, 1, 1}}; return ramp(s, 4, t); }
sunset(f64 t) -> i64 { static const double s[5][3] = {{0.1, 0.05, 0.3}, {0.5, 0.1, 0.5}, {0.95, 0.3, 0.3}, {1, 0.65, 0.2}, {1, 0.95, 0.6}}; return ramp(s, 5, t); }
terrain_color(f64 t) -> i64 { static const double s[6][3] = {{0.05, 0.15, 0.5}, {0.9, 0.85, 0.55}, {0.25, 0.6, 0.2}, {0.15, 0.4, 0.15}, {0.5, 0.45, 0.4}, {1, 1, 1}}; return ramp(s, 6, t); }
