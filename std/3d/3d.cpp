// std/3d — a software 3D engine: meshes, textures, camera, lights, shadows, physics-lite, picking.
//
// Everything is handle based (i64 ids). A scene renders into an ARGB32 buffer that can be shown in a
// GUI canvas (scene_attach does it every frame, in the background), saved as an image, or inspected
// pixel by pixel. No GPU or OpenGL is needed, so it runs everywhere the compiler runs.

#include "runtime/cxi_internal.h"
#include "std/gui/gui_internal.h"
#include "std/image/image.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace {

struct V3 {
    double x = 0, y = 0, z = 0;
    V3() {}
    V3(double a, double b, double c) : x(a), y(b), z(c) {}
    V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(double s) const { return {x * s, y * s, z * s}; }
};
double dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double len(const V3& a) { return std::sqrt(dot(a, a)); }
V3 norm(const V3& a) { double l = len(a); return l > 1e-12 ? a * (1 / l) : V3(0, 1, 0); }

struct M4 {
    double m[16];  // row-major
    M4() { for (int i = 0; i < 16; ++i) m[i] = (i % 5 == 0) ? 1 : 0; }
    double& at(int r, int c) { return m[r * 4 + c]; }
    double at(int r, int c) const { return m[r * 4 + c]; }
    M4 operator*(const M4& o) const {
        M4 r;
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) {
            double s = 0;
            for (int k = 0; k < 4; ++k) s += at(i, k) * o.at(k, j);
            r.at(i, j) = s;
        }
        return r;
    }
};

struct V4 { double x, y, z, w; };
V4 mul(const M4& m, const V3& p, double w = 1) {
    return {m.at(0, 0) * p.x + m.at(0, 1) * p.y + m.at(0, 2) * p.z + m.at(0, 3) * w,
            m.at(1, 0) * p.x + m.at(1, 1) * p.y + m.at(1, 2) * p.z + m.at(1, 3) * w,
            m.at(2, 0) * p.x + m.at(2, 1) * p.y + m.at(2, 2) * p.z + m.at(2, 3) * w,
            m.at(3, 0) * p.x + m.at(3, 1) * p.y + m.at(3, 2) * p.z + m.at(3, 3) * w};
}
V3 mulPoint(const M4& m, const V3& p) { V4 r = mul(m, p); return {r.x, r.y, r.z}; }

M4 translate(double x, double y, double z) { M4 r; r.at(0, 3) = x; r.at(1, 3) = y; r.at(2, 3) = z; return r; }
M4 scaleM(double x, double y, double z) { M4 r; r.at(0, 0) = x; r.at(1, 1) = y; r.at(2, 2) = z; return r; }
M4 rotX(double a) { M4 r; r.at(1, 1) = std::cos(a); r.at(1, 2) = -std::sin(a); r.at(2, 1) = std::sin(a); r.at(2, 2) = std::cos(a); return r; }
M4 rotY(double a) { M4 r; r.at(0, 0) = std::cos(a); r.at(0, 2) = std::sin(a); r.at(2, 0) = -std::sin(a); r.at(2, 2) = std::cos(a); return r; }
M4 rotZ(double a) { M4 r; r.at(0, 0) = std::cos(a); r.at(0, 1) = -std::sin(a); r.at(1, 0) = std::sin(a); r.at(1, 1) = std::cos(a); return r; }

M4 lookAt(V3 eye, V3 target, V3 up) {
    V3 f = norm(target - eye), s = norm(cross(f, up)), u = cross(s, f);
    M4 r;
    r.at(0, 0) = s.x; r.at(0, 1) = s.y; r.at(0, 2) = s.z; r.at(0, 3) = -dot(s, eye);
    r.at(1, 0) = u.x; r.at(1, 1) = u.y; r.at(1, 2) = u.z; r.at(1, 3) = -dot(u, eye);
    r.at(2, 0) = -f.x; r.at(2, 1) = -f.y; r.at(2, 2) = -f.z; r.at(2, 3) = dot(f, eye);
    return r;
}

M4 perspective(double fovDeg, double aspect, double n, double f) {
    double t = 1.0 / std::tan(fovDeg * M_PI / 360.0);
    M4 r;
    for (int i = 0; i < 16; ++i) r.m[i] = 0;
    r.at(0, 0) = t / aspect; r.at(1, 1) = t;
    r.at(2, 2) = (f + n) / (n - f); r.at(2, 3) = 2 * f * n / (n - f);
    r.at(3, 2) = -1;
    return r;
}

M4 ortho(double h, double aspect, double n, double f) {
    M4 r;
    for (int i = 0; i < 16; ++i) r.m[i] = 0;
    double w = h * aspect;
    r.at(0, 0) = 1 / w; r.at(1, 1) = 1 / h; r.at(2, 2) = -2 / (f - n); r.at(2, 3) = -(f + n) / (f - n); r.at(3, 3) = 1;
    return r;
}

struct Col3 { double r, g, b; };
Col3 unpack(int64_t c) { return {((c >> 16) & 0xFF) / 255.0, ((c >> 8) & 0xFF) / 255.0, (c & 0xFF) / 255.0}; }
inline uint32_t packRGB(double r, double g, double b) {
    auto c = [](double v) { return static_cast<uint32_t>(std::clamp(v, 0.0, 1.0) * 255.0 + 0.5); };
    return 0xFF000000u | (c(r) << 16) | (c(g) << 8) | c(b);
}

// ---- textures ----------------------------------------------------------------------------------------------

struct Texture {
    int w = 0, h = 0;
    std::vector<uint32_t> px;   // ARGB
    bool smooth = true;
};
std::map<int64_t, std::unique_ptr<Texture>> g_tex;
int64_t g_nextTex = 1;

Texture* tex(int64_t id) {
    auto it = g_tex.find(id);
    if (it == g_tex.end()) { cxi_raise_cstr(("invalid texture id " + std::to_string(id)).c_str()); return nullptr; }
    return it->second.get();
}

int64_t addTexture(int w, int h, std::vector<uint32_t>&& px) {
    auto t = std::make_unique<Texture>();
    t->w = w; t->h = h; t->px = std::move(px);
    int64_t id = g_nextTex++;
    g_tex[id] = std::move(t);
    return id;
}

// Samples with wrap-around; returns ARGB as doubles 0..1.
struct Texel { double r, g, b, a; };
Texel sampleTex(const Texture& t, double u, double v) {
    u -= std::floor(u); v -= std::floor(v);
    double fx = u * t.w - 0.5, fy = (1 - v) * t.h - 0.5;
    auto fetch = [&](int x, int y) {
        x = ((x % t.w) + t.w) % t.w; y = ((y % t.h) + t.h) % t.h;
        uint32_t p = t.px[static_cast<size_t>(y) * static_cast<size_t>(t.w) + static_cast<size_t>(x)];
        return Texel{((p >> 16) & 255) / 255.0, ((p >> 8) & 255) / 255.0, (p & 255) / 255.0, (p >> 24) / 255.0};
    };
    if (!t.smooth) return fetch(static_cast<int>(std::floor(fx + 0.5)), static_cast<int>(std::floor(fy + 0.5)));
    int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
    double ax = fx - x0, ay = fy - y0;
    Texel a = fetch(x0, y0), b = fetch(x0 + 1, y0), c = fetch(x0, y0 + 1), d = fetch(x0 + 1, y0 + 1);
    auto mix = [&](double p, double q, double r, double s) { return (p * (1 - ax) + q * ax) * (1 - ay) + (r * (1 - ax) + s * ax) * ay; };
    return {mix(a.r, b.r, c.r, d.r), mix(a.g, b.g, c.g, d.g), mix(a.b, b.b, c.b, d.b), mix(a.a, b.a, c.a, d.a)};
}

// ---- scene data ----------------------------------------------------------------------------------------------

struct Vertex { V3 p, n; double u = 0, v = 0; V3 col{1, 1, 1}; };

struct Material { Col3 color{0.8, 0.8, 0.8}; int64_t texture = 0; double opacity = 1; };

struct Mesh {
    std::vector<Vertex> verts;
    std::vector<int> tris;            // triples of indices
    std::vector<int> triMat;          // material per triangle (may be empty)
    std::vector<Material> mats;
    bool hasCol = false;              // per-vertex colours are used (terrain, painted meshes)
    V3 bmin, bmax;
    bool boundsOk = false;
    void bounds() {
        if (boundsOk) return;
        if (verts.empty()) { bmin = bmax = V3(); boundsOk = true; return; }
        bmin = bmax = verts[0].p;
        for (auto& v : verts) {
            bmin = {std::min(bmin.x, v.p.x), std::min(bmin.y, v.p.y), std::min(bmin.z, v.p.z)};
            bmax = {std::max(bmax.x, v.p.x), std::max(bmax.y, v.p.y), std::max(bmax.z, v.p.z)};
        }
        boundsOk = true;
    }
};

typedef int64_t (*FnShade)(double, double, double, double, double);   // material shader: u, v, world x, y, z -> 0xRRGGBB (-1 = discard)
typedef int64_t (*FnPost)(int64_t, double, double, double);                // post shader: colour, u, v, depth -> colour
typedef int64_t (*FnScreen)(double, double);                               // screen / sky shader: u, v -> colour (-1 = keep)

struct Particle3 { V3 p, v; double life, max, size, grav; int64_t c1, c2; };
struct Emitter { int64_t id = 0; V3 pos, dir{0, 1, 0}; double rate = 20, speed = 3, life = 1.5, size = 0.15, spread = 30, acc = 0, grav = -2; int64_t c1 = 0xFFFFFF, c2 = -1, follow = 0; bool on = true; };
struct PostFx {
    bool bloom = false, vignette = false, grade = false, pixelate = false, scan = false, chroma = false, blur = false, rays = false, grain = false, outline = false, tonemap = false, tint = false;
    double bloomThr = 0.7, bloomStr = 0.6, vigStr = 0.4, contrast = 1, sat = 1, bright = 0, scanStr = 0.25, chromaAmt = 2, raysStr = 0.7, raysDecay = 0.96, grainStr = 0.05, outlineStr = 1, exposure = 1, tintAmt = 0.3;
    int pixSize = 4, blurR = 2, outlineW = 1;
    int64_t outlineCol = 0x000000, tintCol = 0xFFAA66;
    bool any() const { return bloom || vignette || grade || pixelate || scan || chroma || blur || rays || grain || outline || tonemap || tint; }
};
struct Sky {
    int mode = 0;                     // 0 gradient, 1 cube map, 2 panorama, 3 procedural
    int64_t faces[6] = {0, 0, 0, 0, 0, 0}, pano = 0;
    int64_t top = 0x2D6FD6, horizon = 0xBFE0FF, ground = 0x5A5F66, sunCol = 0xFFF2D0;
    double sunSize = 3.0, clouds = 0, cloudSpeed = 0.02, brightness = 1;
    uint32_t seed = 1;
};

struct Tween { bool active = false; V3 from, to; double t = 0, dur = 1; int ease = 1; };

struct Object {
    int64_t id = 0, scene = 0, parent = 0;
    std::shared_ptr<Mesh> mesh;
    V3 pos, rot, scale{1, 1, 1};     // rot in degrees
    V3 vel, spin;                    // units/s and degrees/s
    int64_t color = 0xCCCCCC;
    bool visible = true, wire = false, flat = false, doubleSided = false, lit = true, checker = false, useMats = true;
    bool billboard = false, shadow = false, dynamic = false, solid = false, grounded = false;
    double shininess = 32, specular = 0.35, opacity = 1.0, checkScale = 1, bounce = 0.0, friction = 0.0;
    int64_t check1 = 0xFFFFFF, check2 = 0x303030, texture = 0;
    double uScale = 1, vScale = 1;
    FnShade shader = nullptr;
    int64_t emissive = 0; double emissiveK = 0;
    std::string name;
    Tween tpos, trot, tscale;
};

struct PointLight { int64_t id; V3 pos; int64_t color; double intensity; };
struct Line3 { V3 a, b; int64_t color; };

typedef void (*FnII)(int64_t, int64_t);

struct Scene {
    int64_t id = 0;
    int w = 400, h = 300, ss = 1;
    std::vector<uint32_t> color;
    std::vector<float> depth;
    std::vector<int32_t> idbuf;
    int64_t clear = 0x1B1F2A, ambient = 0x404050, fogColor = 0x1B1F2A, skyTop = 0, skyBottom = 0;
    bool hasSky = false, fog = false;
    double fogNear = 10, fogFar = 60;
    V3 eye{4, 3, 6}, target{0, 0, 0}, up{0, 1, 0};
    bool fps = false;
    double yaw = 0, pitch = 0;
    int64_t followObj = 0; V3 followOff{0, 3, 6}; double followSmooth = 0;
    double fov = 60, nearP = 0.1, farP = 200, orthoH = 5;
    bool orthographic = false, cull = true;
    V3 lightDir{-0.4, -1, -0.5};
    int64_t lightColor = 0xFFFFFF;
    double lightIntensity = 1.0;
    V3 gravity{0, 0, 0};
    bool floorOn = false;
    double floorY = 0;
    int64_t canvas = 0;               // attached GUI canvas (0 = none)
    bool paused = false;
    double speed = 1, time = 0;
    FnII onCollide = nullptr;
    std::set<std::pair<int64_t, int64_t>> touching;
    std::vector<PointLight> points;
    std::map<int64_t, std::unique_ptr<Object>> objects;
    std::vector<Line3> lines;
    bool rendered = false;
    // effects
    Sky sky;
    PostFx post;
    FnScreen skyShader = nullptr, screenShader = nullptr;
    FnPost postShader = nullptr;
    int shaderScale = 1;
    std::vector<Particle3> particles;
    std::map<int64_t, Emitter> emitters;
    double partGrav = -3;
    bool partAdditive = true;
    uint32_t rng = 0x9E3779B9u;
};

std::map<int64_t, std::unique_ptr<Scene>> g_scenes;
int64_t g_nextScene = 1;
int64_t g_nextHandle = 1;                        // object and light ids are unique across scenes
std::map<int64_t, int64_t> g_owner;              // object/light id -> scene id
std::map<int64_t, int64_t> g_emitterOwner;       // emitter id -> scene id

Scene* sc(int64_t id) {
    auto it = g_scenes.find(id);
    if (it == g_scenes.end()) { cxi_raise_cstr(("invalid scene id " + std::to_string(id)).c_str()); return nullptr; }
    return it->second.get();
}

Object* ob(int64_t oid) {
    auto ow = g_owner.find(oid);
    auto sit = ow == g_owner.end() ? g_scenes.end() : g_scenes.find(ow->second);
    if (sit == g_scenes.end()) { cxi_raise_cstr(("invalid object id " + std::to_string(oid)).c_str()); return nullptr; }
    auto it = sit->second->objects.find(oid);
    if (it == sit->second->objects.end()) { cxi_raise_cstr(("invalid object id " + std::to_string(oid)).c_str()); return nullptr; }
    return it->second.get();
}

int64_t addObject(Scene* s, std::shared_ptr<Mesh> m) {
    auto o = std::make_unique<Object>();
    o->id = g_nextHandle++;
    o->scene = s->id;
    o->mesh = std::move(m);
    int64_t id = o->id;
    g_owner[id] = s->id;
    s->objects[id] = std::move(o);
    return id;
}
int64_t addObject(Scene* s, Mesh&& m) { return addObject(s, std::make_shared<Mesh>(std::move(m))); }

// ---- mesh generators ------------------------------------------------------------------------------

Mesh makeCube(double s) {
    Mesh m;
    double h = s / 2;
    struct Face { V3 n, a, b; };
    const Face faces[6] = {{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}}, {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}, {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
                           {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}}, {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}};
    for (const Face& f : faces) {
        int base = static_cast<int>(m.verts.size());
        const double sx[4] = {-1, 1, 1, -1}, sy[4] = {-1, -1, 1, 1};
        for (int i = 0; i < 4; ++i) {
            Vertex v;
            v.p = (f.n * h) + (f.a * (sx[i] * h)) + (f.b * (sy[i] * h));
            v.n = f.n; v.u = (sx[i] + 1) / 2; v.v = (sy[i] + 1) / 2;
            m.verts.push_back(v);
        }
        int t[6] = {0, 1, 2, 0, 2, 3};
        for (int i : t) m.tris.push_back(base + i);
    }
    return m;
}

Mesh makeSphere(double r, int seg) {
    Mesh m;
    seg = std::max(4, seg);
    int rings = std::max(3, seg / 2);
    for (int i = 0; i <= rings; ++i) {
        double th = M_PI * i / rings;
        for (int j = 0; j <= seg; ++j) {
            double ph = 2 * M_PI * j / seg;
            V3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            Vertex v; v.p = n * r; v.n = n; v.u = static_cast<double>(j) / seg; v.v = 1.0 - static_cast<double>(i) / rings;
            m.verts.push_back(v);
        }
    }
    for (int i = 0; i < rings; ++i) for (int j = 0; j < seg; ++j) {
        int a = i * (seg + 1) + j, b = a + seg + 1;
        int t[6] = {a, a + 1, b, a + 1, b + 1, b};
        // winding: outward
        m.tris.insert(m.tris.end(), {a, a + 1, b, a + 1, b + 1, b});
        (void)t;
    }
    return m;
}

Mesh makePlane(double w, double d) {
    Mesh m;
    const double sx[4] = {-1, 1, 1, -1}, sz[4] = {1, 1, -1, -1};
    for (int i = 0; i < 4; ++i) { Vertex v; v.p = V3(sx[i] * w / 2, 0, sz[i] * d / 2); v.n = V3(0, 1, 0); v.u = (sx[i] + 1) / 2; v.v = (1 - sz[i]) / 2; m.verts.push_back(v); }
    m.tris = {0, 1, 2, 0, 2, 3};
    return m;
}

Mesh makeCylinder(double r, double h, int seg, double topR) {
    Mesh m;
    seg = std::max(3, seg);
    double slope = (r - topR) / h;
    for (int j = 0; j <= seg; ++j) {
        double a = 2 * M_PI * j / seg;
        V3 n = norm(V3(std::cos(a), slope, std::sin(a)));
        Vertex b; b.p = V3(std::cos(a) * r, -h / 2, std::sin(a) * r); b.n = n; b.u = static_cast<double>(j) / seg; b.v = 0;
        Vertex t; t.p = V3(std::cos(a) * topR, h / 2, std::sin(a) * topR); t.n = n; t.u = b.u; t.v = 1;
        m.verts.push_back(b); m.verts.push_back(t);
    }
    for (int j = 0; j < seg; ++j) {
        int b0 = j * 2, t0 = b0 + 1, b1 = b0 + 2, t1 = b0 + 3;
        m.tris.insert(m.tris.end(), {b0, t0, b1, b1, t0, t1});
    }
    for (int cap = 0; cap < 2; ++cap) {
        double y = cap ? h / 2 : -h / 2, rr = cap ? topR : r;
        if (rr <= 1e-9) continue;
        int c = static_cast<int>(m.verts.size());
        Vertex cv; cv.p = V3(0, y, 0); cv.n = V3(0, cap ? 1 : -1, 0); m.verts.push_back(cv);
        for (int j = 0; j <= seg; ++j) { double a = 2 * M_PI * j / seg; Vertex v; v.p = V3(std::cos(a) * rr, y, std::sin(a) * rr); v.n = cv.n; m.verts.push_back(v); }
        for (int j = 0; j < seg; ++j) { if (cap) m.tris.insert(m.tris.end(), {c, c + 2 + j, c + 1 + j}); else m.tris.insert(m.tris.end(), {c, c + 1 + j, c + 2 + j}); }
    }
    return m;
}

Mesh makeTorus(double R, double r, int seg) {
    Mesh m;
    seg = std::max(6, seg);
    int tube = std::max(4, seg / 2);
    for (int i = 0; i <= seg; ++i) {
        double a = 2 * M_PI * i / seg;
        for (int j = 0; j <= tube; ++j) {
            double b = 2 * M_PI * j / tube;
            V3 c(std::cos(a) * R, 0, std::sin(a) * R);
            V3 n(std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b));
            Vertex v; v.p = c + n * r; v.n = n; v.u = static_cast<double>(i) / seg; v.v = static_cast<double>(j) / tube;
            m.verts.push_back(v);
        }
    }
    for (int i = 0; i < seg; ++i) for (int j = 0; j < tube; ++j) {
        int a = i * (tube + 1) + j, b = a + tube + 1;
        m.tris.insert(m.tris.end(), {a, a + 1, b, a + 1, b + 1, b});
    }
    return m;
}

void addTri(Mesh& m, V3 a, V3 b, V3 c) {
    V3 n = norm(cross(b - a, c - a));
    int base = static_cast<int>(m.verts.size());
    Vertex v1, v2, v3; v1.p = a; v2.p = b; v3.p = c; v1.n = v2.n = v3.n = n;
    v1.u = 0; v1.v = 0; v2.u = 1; v2.v = 0; v3.u = 0.5; v3.v = 1;
    m.verts.push_back(v1); m.verts.push_back(v2); m.verts.push_back(v3);
    m.tris.insert(m.tris.end(), {base, base + 1, base + 2});
}

Mesh makePyramid(double s, double h) {
    Mesh m;
    double k = s / 2;
    V3 a(-k, 0, k), b(k, 0, k), c(k, 0, -k), d(-k, 0, -k), t(0, h, 0);
    addTri(m, a, b, t); addTri(m, b, c, t); addTri(m, c, d, t); addTri(m, d, a, t);
    addTri(m, a, d, c); addTri(m, a, c, b);
    return m;
}

void computeNormals(Mesh& m) {
    for (auto& v : m.verts) v.n = V3(0, 0, 0);
    for (size_t i = 0; i + 2 < m.tris.size(); i += 3) {
        V3 a = m.verts[m.tris[i]].p, b = m.verts[m.tris[i + 1]].p, c = m.verts[m.tris[i + 2]].p;
        V3 n = cross(b - a, c - a);
        for (int k = 0; k < 3; ++k) m.verts[m.tris[i + k]].n = m.verts[m.tris[i + k]].n + n;
    }
    for (auto& v : m.verts) v.n = norm(v.n);
}

Mesh makeQuad(double w, double h) {   // a vertical rectangle facing +z (sprites, signs, billboards)
    Mesh m;
    const double sx[4] = {-1, 1, 1, -1}, sy[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; ++i) { Vertex v; v.p = V3(sx[i] * w / 2, sy[i] * h / 2, 0); v.n = V3(0, 0, 1); v.u = (sx[i] + 1) / 2; v.v = (sy[i] + 1) / 2; m.verts.push_back(v); }
    m.tris = {0, 1, 2, 0, 2, 3};
    return m;
}

std::string dirOf(const std::string& p) { size_t s = p.find_last_of('/'); return s == std::string::npos ? "." : p.substr(0, s); }

int64_t loadTexturePath(const std::string& path, std::string& err) {
    cxi_image::Image im;
    if (!cxi_image::load(path, im, err)) return 0;
    return addTexture(im.w, im.h, std::move(im.px));
}

void loadMtl(const std::string& path, Mesh& m, std::map<std::string, int>& index) {
    std::ifstream in(path);
    if (!in) return;
    std::string line, dir = dirOf(path);
    Material* cur = nullptr;
    while (std::getline(in, line)) {
        std::istringstream is(line);
        std::string tag;
        is >> tag;
        if (tag == "newmtl") { std::string n; is >> n; index[n] = static_cast<int>(m.mats.size()); m.mats.push_back(Material()); cur = &m.mats.back(); }
        else if (!cur) continue;
        else if (tag == "Kd") { is >> cur->color.r >> cur->color.g >> cur->color.b; }
        else if (tag == "d") { is >> cur->opacity; }
        else if (tag == "Tr") { double t; is >> t; cur->opacity = 1 - t; }
        else if (tag == "map_Kd") {
            std::string f, tok;
            while (is >> tok) f = tok;   // the last token is the file name (options come before it)
            std::string err;
            std::string full = f.empty() || f[0] == '/' ? f : dir + "/" + f;
            int64_t t = loadTexturePath(full, err);
            if (!t) t = loadTexturePath(cxi_asset_resolve(f), err);
            if (t) { cur->texture = t; cur->color = {1, 1, 1}; }
        }
    }
}

bool loadObj(const std::string& path, Mesh& m) {
    std::ifstream in(path);
    if (!in) return false;
    std::vector<V3> ps, ns;
    std::vector<std::pair<double, double>> uvs;
    std::map<std::tuple<int, int, int>, int> cache;
    std::map<std::string, int> matIndex;
    std::string line;
    bool hasNormals = false;
    int curMat = -1;
    while (std::getline(in, line)) {
        std::istringstream is(line);
        std::string tag;
        is >> tag;
        if (tag == "v") { double x, y, z; is >> x >> y >> z; ps.push_back({x, y, z}); }
        else if (tag == "vn") { double x, y, z; is >> x >> y >> z; ns.push_back({x, y, z}); }
        else if (tag == "vt") { double u, v = 0; is >> u >> v; uvs.push_back({u, v}); }
        else if (tag == "mtllib") { std::string f; is >> f; loadMtl(dirOf(path) + "/" + f, m, matIndex); }
        else if (tag == "usemtl") { std::string n; is >> n; auto it = matIndex.find(n); curMat = it == matIndex.end() ? -1 : it->second; }
        else if (tag == "f") {
            std::vector<int> idx;
            std::string tok;
            while (is >> tok) {
                int vi = 0, ti = 0, ni = 0;
                size_t s1 = tok.find('/');
                vi = atoi(tok.substr(0, s1).c_str());
                if (s1 != std::string::npos) {
                    size_t s2 = tok.find('/', s1 + 1);
                    std::string t = tok.substr(s1 + 1, s2 == std::string::npos ? std::string::npos : s2 - s1 - 1);
                    if (!t.empty()) ti = atoi(t.c_str());
                    if (s2 != std::string::npos) ni = atoi(tok.substr(s2 + 1).c_str());
                }
                if (vi < 0) vi = static_cast<int>(ps.size()) + vi + 1;
                if (ti < 0) ti = static_cast<int>(uvs.size()) + ti + 1;
                if (ni < 0) ni = static_cast<int>(ns.size()) + ni + 1;
                auto key = std::make_tuple(vi, ti, ni);
                auto it = cache.find(key);
                if (it == cache.end()) {
                    Vertex v;
                    if (vi >= 1 && vi <= static_cast<int>(ps.size())) v.p = ps[static_cast<size_t>(vi - 1)];
                    if (ti >= 1 && ti <= static_cast<int>(uvs.size())) { v.u = uvs[static_cast<size_t>(ti - 1)].first; v.v = uvs[static_cast<size_t>(ti - 1)].second; }
                    if (ni >= 1 && ni <= static_cast<int>(ns.size())) { v.n = ns[static_cast<size_t>(ni - 1)]; hasNormals = true; }
                    it = cache.emplace(key, static_cast<int>(m.verts.size())).first;
                    m.verts.push_back(v);
                }
                idx.push_back(it->second);
            }
            for (size_t k = 1; k + 1 < idx.size(); ++k) { m.tris.insert(m.tris.end(), {idx[0], idx[k], idx[k + 1]}); m.triMat.push_back(curMat); }
        }
    }
    if (!hasNormals) computeNormals(m);
    if (m.mats.empty()) m.triMat.clear();
    return !m.verts.empty();
}

// ---- transforms ---------------------------------------------------------------------------------------------

M4 localMatrix(const Object& o) {
    return translate(o.pos.x, o.pos.y, o.pos.z) * rotZ(o.rot.z * M_PI / 180) * rotY(o.rot.y * M_PI / 180) * rotX(o.rot.x * M_PI / 180) * scaleM(o.scale.x, o.scale.y, o.scale.z);
}

V3 viewTarget(const Scene& s) {
    if (!s.fps) return s.target;
    double y = s.yaw * M_PI / 180, p = s.pitch * M_PI / 180;
    return s.eye + V3(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p));
}

M4 worldMatrix(const Scene& s, const Object& o, int depth = 0) {
    M4 local;
    if (o.billboard) {
        V3 f = norm(s.eye - o.pos);
        V3 r = norm(cross(V3(0, 1, 0), f)), u = cross(f, r);
        M4 b;
        b.at(0, 0) = r.x; b.at(1, 0) = r.y; b.at(2, 0) = r.z;
        b.at(0, 1) = u.x; b.at(1, 1) = u.y; b.at(2, 1) = u.z;
        b.at(0, 2) = f.x; b.at(1, 2) = f.y; b.at(2, 2) = f.z;
        local = translate(o.pos.x, o.pos.y, o.pos.z) * b * rotZ(o.rot.z * M_PI / 180) * scaleM(o.scale.x, o.scale.y, o.scale.z);
    } else local = localMatrix(o);
    if (o.parent && depth < 16) {
        auto it = s.objects.find(o.parent);
        if (it != s.objects.end()) return worldMatrix(s, *it->second, depth + 1) * local;
    }
    return local;
}

struct Box { V3 lo, hi; };

Box worldBox(const Scene& s, Object& o) {
    o.mesh->bounds();
    M4 m = worldMatrix(s, o);
    Box b{V3(1e30, 1e30, 1e30), V3(-1e30, -1e30, -1e30)};
    for (int i = 0; i < 8; ++i) {
        V3 c((i & 1) ? o.mesh->bmax.x : o.mesh->bmin.x, (i & 2) ? o.mesh->bmax.y : o.mesh->bmin.y, (i & 4) ? o.mesh->bmax.z : o.mesh->bmin.z);
        V3 w = mulPoint(m, c);
        b.lo = {std::min(b.lo.x, w.x), std::min(b.lo.y, w.y), std::min(b.lo.z, w.z)};
        b.hi = {std::max(b.hi.x, w.x), std::max(b.hi.y, w.y), std::max(b.hi.z, w.z)};
    }
    return b;
}

// ---- rendering ---------------------------------------------------------------------------------------------

struct RV { V4 clip; V3 world, n; double u = 0, v = 0; V3 col{1, 1, 1}; };

RV lerpRV(const RV& a, const RV& b, double t) {
    auto L = [&](double p, double q) { return p + (q - p) * t; };
    RV r;
    r.clip = {L(a.clip.x, b.clip.x), L(a.clip.y, b.clip.y), L(a.clip.z, b.clip.z), L(a.clip.w, b.clip.w)};
    r.world = {L(a.world.x, b.world.x), L(a.world.y, b.world.y), L(a.world.z, b.world.z)};
    r.n = {L(a.n.x, b.n.x), L(a.n.y, b.n.y), L(a.n.z, b.n.z)};
    r.u = L(a.u, b.u); r.v = L(a.v, b.v);
    r.col = {L(a.col.x, b.col.x), L(a.col.y, b.col.y), L(a.col.z, b.col.z)};
    return r;
}

struct Raster {
    Scene* s;
    int W, H;
    const Object* obj;
    V3 camPos;
    Col3 base;
    const Texture* tex = nullptr;
    double opacity = 1;
    Col3 amb;
    Col3 lc;
    V3 L;
};

void shadePixel(Raster& R, const RV& p, int x, int y, double zndc) {
    Scene& s = *R.s;
    size_t i = static_cast<size_t>(y) * static_cast<size_t>(R.W) + static_cast<size_t>(x);
    if (zndc >= s.depth[i]) return;
    const Object& o = *R.obj;
    Col3 base = R.base;
    double alpha = R.opacity;
    if (R.tex) {
        Texel t = sampleTex(*R.tex, p.u * o.uScale, p.v * o.vScale);
        if (t.a < 0.5) return;   // cut-out transparency (sprites, leaves, ...)
        base = {base.r * t.r, base.g * t.g, base.b * t.b};
    } else if (o.checker) {
        long cx = static_cast<long>(std::floor(p.u * o.checkScale)), cy = static_cast<long>(std::floor(p.v * o.checkScale));
        base = ((cx + cy) & 1) ? unpack(o.check2) : unpack(o.check1);
    }
    if (o.shader) {   // user material: replaces the base colour
        int64_t c = o.shader(p.u, p.v, p.world.x, p.world.y, p.world.z);
        if (c < 0) return;
        base = unpack(c);
    }
    base = {base.r * p.col.x, base.g * p.col.y, base.b * p.col.z};
    double r, g, b;
    if (!o.lit) { r = base.r; g = base.g; b = base.b; }
    else {
        V3 n = norm(p.n);
        V3 pos = p.world;
        V3 vdir = norm(R.camPos - pos);
        if (dot(n, vdir) < 0 && o.doubleSided) n = n * -1;
        double lr = R.amb.r, lg = R.amb.g, lb = R.amb.b, sr = 0, sg = 0, sb = 0;
        auto addLight = [&](V3 ldir, Col3 col, double inten) {
            double nd = std::max(0.0, dot(n, ldir));
            lr += col.r * inten * nd; lg += col.g * inten * nd; lb += col.b * inten * nd;
            if (nd > 0 && o.specular > 0) {
                V3 h = norm(ldir + vdir);
                double sp = std::pow(std::max(0.0, dot(n, h)), o.shininess) * o.specular * inten;
                sr += col.r * sp; sg += col.g * sp; sb += col.b * sp;
            }
        };
        addLight(R.L, R.lc, s.lightIntensity);
        for (const PointLight& pl : s.points) {
            V3 d = pl.pos - pos;
            double dist = len(d), att = 1.0 / (1.0 + 0.09 * dist + 0.032 * dist * dist);
            addLight(norm(d), unpack(pl.color), pl.intensity * att * 2.5);
        }
        r = base.r * lr + sr; g = base.g * lg + sg; b = base.b * lb + sb;
    }
    if (o.emissiveK > 0) { Col3 e = unpack(o.emissive); r += e.r * o.emissiveK; g += e.g * o.emissiveK; b += e.b * o.emissiveK; }
    if (s.fog) {
        double d = len(p.world - R.camPos), t = std::clamp((d - s.fogNear) / std::max(1e-6, s.fogFar - s.fogNear), 0.0, 1.0);
        Col3 f = unpack(s.fogColor);
        r = r + (f.r - r) * t; g = g + (f.g - g) * t; b = b + (f.b - b) * t;
    }
    if (alpha < 0.999) {
        uint32_t dst = s.color[i];
        double dr = ((dst >> 16) & 0xFF) / 255.0, dg = ((dst >> 8) & 0xFF) / 255.0, db = (dst & 0xFF) / 255.0;
        r = r * alpha + dr * (1 - alpha); g = g * alpha + dg * (1 - alpha); b = b * alpha + db * (1 - alpha);
        s.color[i] = packRGB(r, g, b);
        return;  // translucent surfaces do not write depth
    }
    s.depth[i] = static_cast<float>(zndc);
    s.color[i] = packRGB(r, g, b);
    s.idbuf[i] = static_cast<int32_t>(o.id);
}

void drawTriangle(Raster& R, const RV& a, const RV& b, const RV& c) {
    const int W = R.W, H = R.H;
    struct SV { double x, y, z, iw; };
    auto toScreen = [&](const RV& v) {
        double iw = 1.0 / v.clip.w;
        return SV{(v.clip.x * iw * 0.5 + 0.5) * W, (1 - (v.clip.y * iw * 0.5 + 0.5)) * H, v.clip.z * iw, iw};
    };
    SV A = toScreen(a), B = toScreen(b), C = toScreen(c);
    double area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
    if (std::fabs(area) < 1e-9) return;
    bool front = area < 0;  // counter-clockwise in NDC (y up) appears clockwise in screen space
    if (R.s->cull && !R.obj->doubleSided && !front) return;
    V3 faceN;
    if (R.obj->flat) {
        faceN = norm(cross(b.world - a.world, c.world - a.world));
        if (!front && R.obj->doubleSided) faceN = faceN * -1;
    }
    int minx = std::max(0, static_cast<int>(std::floor(std::min({A.x, B.x, C.x})))), maxx = std::min(W - 1, static_cast<int>(std::ceil(std::max({A.x, B.x, C.x}))));
    int miny = std::max(0, static_cast<int>(std::floor(std::min({A.y, B.y, C.y})))), maxy = std::min(H - 1, static_cast<int>(std::ceil(std::max({A.y, B.y, C.y}))));
    double invArea = 1.0 / area;
    for (int y = miny; y <= maxy; ++y) {
        for (int x = minx; x <= maxx; ++x) {
            double px = x + 0.5, py = y + 0.5;
            double w0 = ((B.x - px) * (C.y - py) - (B.y - py) * (C.x - px)) * invArea;
            double w1 = ((C.x - px) * (A.y - py) - (C.y - py) * (A.x - px)) * invArea;
            double w2 = 1 - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            double z = w0 * A.z + w1 * B.z + w2 * C.z;
            if (z < -1 || z > 1) continue;
            double iw = w0 * A.iw + w1 * B.iw + w2 * C.iw, k0 = w0 * A.iw / iw, k1 = w1 * B.iw / iw, k2 = w2 * C.iw / iw;
            RV p;
            p.world = a.world * k0 + b.world * k1 + c.world * k2;
            p.n = R.obj->flat ? faceN : (a.n * k0 + b.n * k1 + c.n * k2);
            p.u = a.u * k0 + b.u * k1 + c.u * k2;
            p.v = a.v * k0 + b.v * k1 + c.v * k2;
            p.col = a.col * k0 + b.col * k1 + c.col * k2;
            shadePixel(R, p, x, y, z);
        }
    }
}

void drawLine2D(Scene& s, int W, int H, double x0, double y0, double z0, double x1, double y1, double z1, uint32_t col, int32_t id) {
    double dx = x1 - x0, dy = y1 - y0;
    int steps = static_cast<int>(std::max(std::fabs(dx), std::fabs(dy)));
    if (steps < 1) steps = 1;
    if (steps > 20000) return;
    for (int i = 0; i <= steps; ++i) {
        double t = static_cast<double>(i) / steps;
        int x = static_cast<int>(x0 + dx * t), y = static_cast<int>(y0 + dy * t);
        if (x < 0 || y < 0 || x >= W || y >= H) continue;
        double z = z0 + (z1 - z0) * t - 1e-4;
        size_t idx = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
        if (z < s.depth[idx]) { s.depth[idx] = static_cast<float>(z); s.color[idx] = col; if (id) s.idbuf[idx] = id; }
    }
}

// Clips a line in clip space against the near plane and draws it.
void drawLine3D(Scene& s, const M4& vp, int W, int H, V3 a, V3 b, uint32_t col, int32_t id) {
    V4 ca = mul(vp, a), cb = mul(vp, b);
    double n = 1e-4;
    if (ca.w < n && cb.w < n) return;
    if (ca.w < n) { double t = (n - ca.w) / (cb.w - ca.w); ca = {ca.x + (cb.x - ca.x) * t, ca.y + (cb.y - ca.y) * t, ca.z + (cb.z - ca.z) * t, n}; }
    if (cb.w < n) { double t = (n - cb.w) / (ca.w - cb.w); cb = {cb.x + (ca.x - cb.x) * t, cb.y + (ca.y - cb.y) * t, cb.z + (ca.z - cb.z) * t, n}; }
    auto sx = [&](const V4& c) { return (c.x / c.w * 0.5 + 0.5) * W; };
    auto sy = [&](const V4& c) { return (1 - (c.y / c.w * 0.5 + 0.5)) * H; };
    drawLine2D(s, W, H, sx(ca), sy(ca), ca.z / ca.w, sx(cb), sy(cb), cb.z / cb.w, col, id);
}

M4 projectionOf(const Scene& s) {
    double aspect = static_cast<double>(s.w) / s.h;
    return s.orthographic ? ortho(s.orthoH, aspect, s.nearP, s.farP) : perspective(s.fov, aspect, s.nearP, s.farP);
}
M4 viewOf(const Scene& s) { return lookAt(s.eye, viewTarget(s), s.up); }

// Planar shadows: every shadow-casting object is flattened onto the floor along the light direction.
void drawShadows(Scene& s, const M4& vp, int W, int H) {
    V3 d = norm(s.lightDir);
    if (d.y > -0.05) return;
    double planeY = (s.floorOn ? s.floorY : 0.0) + 0.003;
    std::vector<uint8_t> mask(static_cast<size_t>(W) * static_cast<size_t>(H), 0);
    bool any = false;
    for (auto& kv : s.objects) {
        Object& o = *kv.second;
        if (!o.visible || !o.shadow || o.wire) continue;
        M4 model = worldMatrix(s, o);
        std::vector<V4> pv(o.mesh->verts.size());
        for (size_t i = 0; i < pv.size(); ++i) {
            V3 w = mulPoint(model, o.mesh->verts[i].p);
            double t = (planeY - w.y) / d.y;
            if (t < 0) t = 0;
            V3 q = w + d * t;
            pv[i] = mul(vp, q);
        }
        for (size_t i = 0; i + 2 < o.mesh->tris.size(); i += 3) {
            V4 c[3] = {pv[static_cast<size_t>(o.mesh->tris[i])], pv[static_cast<size_t>(o.mesh->tris[i + 1])], pv[static_cast<size_t>(o.mesh->tris[i + 2])]};
            if (c[0].w < 1e-3 || c[1].w < 1e-3 || c[2].w < 1e-3) continue;
            double sx[3], sy[3], sz[3];
            for (int k = 0; k < 3; ++k) { sx[k] = (c[k].x / c[k].w * 0.5 + 0.5) * W; sy[k] = (1 - (c[k].y / c[k].w * 0.5 + 0.5)) * H; sz[k] = c[k].z / c[k].w; }
            double area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sy[1] - sy[0]) * (sx[2] - sx[0]);
            if (std::fabs(area) < 1e-9) continue;
            int minx = std::max(0, static_cast<int>(std::floor(std::min({sx[0], sx[1], sx[2]})))), maxx = std::min(W - 1, static_cast<int>(std::ceil(std::max({sx[0], sx[1], sx[2]}))));
            int miny = std::max(0, static_cast<int>(std::floor(std::min({sy[0], sy[1], sy[2]})))), maxy = std::min(H - 1, static_cast<int>(std::ceil(std::max({sy[0], sy[1], sy[2]}))));
            for (int y = miny; y <= maxy; ++y) for (int x = minx; x <= maxx; ++x) {
                double px = x + 0.5, py = y + 0.5;
                double w0 = ((sx[1] - px) * (sy[2] - py) - (sy[1] - py) * (sx[2] - px)) / area;
                double w1 = ((sx[2] - px) * (sy[0] - py) - (sy[2] - py) * (sx[0] - px)) / area;
                double w2 = 1 - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                double z = w0 * sz[0] + w1 * sz[1] + w2 * sz[2];
                size_t idx = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
                if (z <= s.depth[idx] + 2e-4) { mask[idx] = 1; any = true; }
            }
        }
    }
    if (!any) return;
    for (size_t i = 0; i < mask.size(); ++i) if (mask[i] && s.idbuf[i] != 0) {
        uint32_t p = s.color[i];
        uint32_t r = ((p >> 16) & 255) * 55 / 100, g = ((p >> 8) & 255) * 55 / 100, b = (p & 255) * 55 / 100;
        s.color[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
}

#include "std/3d/3d_fx.inc"

void renderScene(Scene& s) {
    const int ss = std::max(1, s.ss);
    const int W = s.w * ss, H = s.h * ss;
    s.color.assign(static_cast<size_t>(W) * static_cast<size_t>(H), 0);
    s.depth.assign(static_cast<size_t>(W) * static_cast<size_t>(H), 2.0f);
    s.idbuf.assign(static_cast<size_t>(W) * static_cast<size_t>(H), 0);
    // Background: a vertical gradient (sky colors, or the clear color slightly darkened).
    Col3 c0 = unpack(s.hasSky ? s.skyTop : s.clear), c1 = unpack(s.hasSky ? s.skyBottom : s.clear);
    for (int y = 0; y < H; ++y) {
        double t = static_cast<double>(y) / H;
        uint32_t px;
        if (s.hasSky) px = packRGB(c0.r + (c1.r - c0.r) * t, c0.g + (c1.g - c0.g) * t, c0.b + (c1.b - c0.b) * t);
        else { double k = 1.0 - 0.18 * t; px = packRGB(c0.r * k, c0.g * k, c0.b * k); }
        for (int x = 0; x < W; ++x) s.color[static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)] = px;
    }
    M4 view = viewOf(s), proj = projectionOf(s);
    M4 vp = proj * view;
    V3 L = norm(s.lightDir * -1);
    beginShaderContext(s, view);

    std::vector<Object*> translucent;
    auto drawObject = [&](Object& o) {
        M4 model = worldMatrix(s, o);
        M4 mvp = vp * model;
        double a00 = model.at(0, 0), a01 = model.at(0, 1), a02 = model.at(0, 2), a10 = model.at(1, 0), a11 = model.at(1, 1), a12 = model.at(1, 2),
               a20 = model.at(2, 0), a21 = model.at(2, 1), a22 = model.at(2, 2);
        double c00 = a11 * a22 - a12 * a21, c01 = a12 * a20 - a10 * a22, c02 = a10 * a21 - a11 * a20;
        double c10 = a02 * a21 - a01 * a22, c11 = a00 * a22 - a02 * a20, c12 = a01 * a20 - a00 * a21;
        double c20 = a01 * a12 - a02 * a11, c21 = a02 * a10 - a00 * a12, c22 = a00 * a11 - a01 * a10;
        auto nm = [&](const V3& n) { return V3(c00 * n.x + c01 * n.y + c02 * n.z, c10 * n.x + c11 * n.y + c12 * n.z, c20 * n.x + c21 * n.y + c22 * n.z); };
        const Mesh& mesh = *o.mesh;
        std::vector<RV> rv(mesh.verts.size());
        for (size_t i = 0; i < rv.size(); ++i) {
            const Vertex& v = mesh.verts[i];
            rv[i].clip = mul(mvp, v.p);
            V4 wp = mul(model, v.p);
            rv[i].world = {wp.x, wp.y, wp.z};
            rv[i].n = norm(nm(v.n));
            rv[i].u = v.u; rv[i].v = v.v;
            rv[i].col = mesh.hasCol ? v.col : V3(1, 1, 1);
        }
        Raster R;
        R.s = &s; R.W = W; R.H = H; R.obj = &o; R.camPos = s.eye;
        R.base = unpack(o.color); R.amb = unpack(s.ambient); R.lc = unpack(s.lightColor); R.L = L;
        R.opacity = o.opacity;
        const Texture* objTex = nullptr;
        if (o.texture) { auto it = g_tex.find(o.texture); if (it != g_tex.end()) objTex = it->second.get(); }
        if (o.wire) {
            uint32_t col = packRGB(R.base.r, R.base.g, R.base.b);
            for (size_t i = 0; i + 2 < mesh.tris.size(); i += 3) {
                int ids[3] = {mesh.tris[i], mesh.tris[i + 1], mesh.tris[i + 2]};
                for (int k = 0; k < 3; ++k) {
                    V3 wa = mulPoint(model, mesh.verts[static_cast<size_t>(ids[k])].p), wb = mulPoint(model, mesh.verts[static_cast<size_t>(ids[(k + 1) % 3])].p);
                    drawLine3D(s, vp, W, H, wa, wb, col, static_cast<int32_t>(o.id));
                }
            }
            return;
        }
        const bool useMats = o.useMats && !mesh.mats.empty() && mesh.triMat.size() * 3 == mesh.tris.size();
        for (size_t i = 0; i + 2 < mesh.tris.size(); i += 3) {
            if (useMats) {
                int mi = mesh.triMat[i / 3];
                if (mi >= 0 && mi < static_cast<int>(mesh.mats.size())) {
                    const Material& m = mesh.mats[static_cast<size_t>(mi)];
                    R.base = m.color;
                    R.opacity = o.opacity * m.opacity;
                    const Texture* t = nullptr;
                    if (m.texture) { auto it = g_tex.find(m.texture); if (it != g_tex.end()) t = it->second.get(); }
                    R.tex = t ? t : objTex;
                }
            } else R.tex = objTex;
            RV tri[3] = {rv[static_cast<size_t>(mesh.tris[i])], rv[static_cast<size_t>(mesh.tris[i + 1])], rv[static_cast<size_t>(mesh.tris[i + 2])]};
            const double eps = s.nearP * 0.5;
            auto inside = [&](const RV& v) { return v.clip.w > eps && v.clip.z > -v.clip.w; };
            if (inside(tri[0]) && inside(tri[1]) && inside(tri[2])) {   // fast path: nothing to clip
                // triangles entirely outside the sides of the view are skipped
                const RV& a = tri[0]; const RV& b = tri[1]; const RV& c = tri[2];
                if ((a.clip.x > a.clip.w && b.clip.x > b.clip.w && c.clip.x > c.clip.w) || (a.clip.x < -a.clip.w && b.clip.x < -b.clip.w && c.clip.x < -c.clip.w) ||
                    (a.clip.y > a.clip.w && b.clip.y > b.clip.w && c.clip.y > c.clip.w) || (a.clip.y < -a.clip.w && b.clip.y < -b.clip.w && c.clip.y < -c.clip.w)) continue;
                drawTriangle(R, a, b, c);
                continue;
            }
            std::vector<RV> poly;
            for (int k = 0; k < 3; ++k) {
                const RV& cur = tri[k]; const RV& nxt = tri[(k + 1) % 3];
                bool ci = inside(cur), ni = inside(nxt);
                if (ci) poly.push_back(cur);
                if (ci != ni) {
                    double dc = cur.clip.z + cur.clip.w, dn = nxt.clip.z + nxt.clip.w;
                    if (!s.orthographic) { dc = cur.clip.w - eps; dn = nxt.clip.w - eps; }
                    double t = dc / (dc - dn);
                    poly.push_back(lerpRV(cur, nxt, t));
                }
            }
            for (size_t k = 1; k + 1 < poly.size(); ++k) drawTriangle(R, poly[0], poly[k], poly[k + 1]);
        }
    };
    // Opaque objects first, translucent ones afterwards (sorted far to near).
    for (auto& kv : s.objects) {
        Object& o = *kv.second;
        if (!o.visible) continue;
        bool trans = o.opacity < 0.999;
        if (!trans) for (auto& m : o.mesh->mats) if (m.opacity < 0.999) { trans = true; break; }
        if (trans) translucent.push_back(&o); else drawObject(o);
    }
    paintSky(s, W, H, ss);
    drawShadows(s, vp, W, H);
    std::sort(translucent.begin(), translucent.end(), [&](Object* a, Object* b) { return len(a->pos - s.eye) > len(b->pos - s.eye); });
    for (Object* o : translucent) drawObject(*o);
    // Free-standing 3D lines.
    for (const Line3& l : s.lines) { Col3 c = unpack(l.color); drawLine3D(s, vp, W, H, l.a, l.b, packRGB(c.r, c.g, c.b), 0); }
    drawParticles(s, vp, W, H);

    if (ss > 1) {  // box filter down to the output resolution
        std::vector<uint32_t> out(static_cast<size_t>(s.w) * static_cast<size_t>(s.h));
        std::vector<int32_t> ids(out.size());
        std::vector<float> dep(out.size());
        for (int y = 0; y < s.h; ++y) for (int x = 0; x < s.w; ++x) {
            double r = 0, g = 0, b = 0;
            for (int j = 0; j < ss; ++j) for (int i = 0; i < ss; ++i) {
                uint32_t p = s.color[static_cast<size_t>(y * ss + j) * static_cast<size_t>(W) + static_cast<size_t>(x * ss + i)];
                r += (p >> 16) & 0xFF; g += (p >> 8) & 0xFF; b += p & 0xFF;
            }
            double n = ss * ss;
            out[static_cast<size_t>(y) * static_cast<size_t>(s.w) + static_cast<size_t>(x)] = 0xFF000000u | (static_cast<uint32_t>(r / n) << 16) | (static_cast<uint32_t>(g / n) << 8) | static_cast<uint32_t>(b / n);
            size_t centre = static_cast<size_t>(y * ss + ss / 2) * static_cast<size_t>(W) + static_cast<size_t>(x * ss + ss / 2);
            ids[static_cast<size_t>(y) * static_cast<size_t>(s.w) + static_cast<size_t>(x)] = s.idbuf[centre];
            dep[static_cast<size_t>(y) * static_cast<size_t>(s.w) + static_cast<size_t>(x)] = s.depth[centre];
        }
        s.color.swap(out); s.idbuf.swap(ids); s.depth.swap(dep);
    }
    postProcess(s, vp);
    s.rendered = true;
}

// ---- simulation ---------------------------------------------------------------------------------------------

double easeT(double t, int type) {
    t = std::clamp(t, 0.0, 1.0);
    switch (type) {
        case 0: return t;                                              // linear
        case 1: return t * t * (3 - 2 * t);                            // smooth (in-out)
        case 2: return t * t;                                          // ease in
        case 3: return 1 - (1 - t) * (1 - t);                          // ease out
        case 4: { double u = t - 1; return 1 + 2.70158 * u * u * u + 1.70158 * u * u; }   // back out (overshoot)
        case 5: { if (t < 0.5) return 2 * t * t; return 1 - 2 * (1 - t) * (1 - t); }
        default: return t;
    }
}

bool stepTween(Tween& tw, V3& value, double dt) {
    if (!tw.active) return false;
    tw.t += dt;
    double k = tw.dur <= 1e-9 ? 1 : easeT(tw.t / tw.dur, tw.ease);
    value = tw.from + (tw.to - tw.from) * k;
    if (tw.t >= tw.dur) { value = tw.to; tw.active = false; }
    return true;
}

void startTween(Tween& tw, V3 from, V3 to, double secs, int ease) {
    tw.active = true; tw.from = from; tw.to = to; tw.t = 0; tw.dur = std::max(0.0, secs); tw.ease = ease;
}

bool overlap(const Box& a, const Box& b) {
    return a.lo.x < b.hi.x && a.hi.x > b.lo.x && a.lo.y < b.hi.y && a.hi.y > b.lo.y && a.lo.z < b.hi.z && a.hi.z > b.lo.z;
}

void stepScene(Scene& s, double dt) {
    if (dt <= 0) return;
    dt = std::min(dt, 0.1);
    s.time += dt;
    // Tweens, velocities, gravity.
    for (auto& kv : s.objects) {
        Object& o = *kv.second;
        stepTween(o.tpos, o.pos, dt);
        stepTween(o.trot, o.rot, dt);
        stepTween(o.tscale, o.scale, dt);
        if (o.dynamic) o.vel = o.vel + s.gravity * dt;
        o.pos = o.pos + o.vel * dt;
        o.rot = o.rot + o.spin * dt;
    }
    // Collisions: dynamic objects against the floor and against solid objects.
    std::map<int64_t, Box> boxes;
    auto boxOf = [&](Object& o) -> Box& {
        auto it = boxes.find(o.id);
        if (it == boxes.end()) it = boxes.emplace(o.id, worldBox(s, o)).first;
        return it->second;
    };
    for (auto& kv : s.objects) {
        Object& o = *kv.second;
        if (!o.dynamic) continue;
        o.grounded = false;
        Box b = worldBox(s, o);
        if (s.floorOn && b.lo.y < s.floorY) {
            double push = s.floorY - b.lo.y;
            o.pos.y += push; b.lo.y += push; b.hi.y += push;
            if (o.vel.y < 0) o.vel.y = std::fabs(o.vel.y) * o.bounce > 0.4 ? -o.vel.y * o.bounce : 0;
            o.grounded = true;
            double f = std::max(0.0, 1.0 - o.friction * dt);
            o.vel.x *= f; o.vel.z *= f;
        }
        for (auto& kv2 : s.objects) {
            Object& other = *kv2.second;
            if (&other == &o || !other.solid || other.parent == o.id || o.parent == other.id) continue;
            Box ob2 = boxOf(other);
            if (!overlap(b, ob2)) continue;
            double dx1 = ob2.hi.x - b.lo.x, dx2 = b.hi.x - ob2.lo.x, dy1 = ob2.hi.y - b.lo.y, dy2 = b.hi.y - ob2.lo.y, dz1 = ob2.hi.z - b.lo.z, dz2 = b.hi.z - ob2.lo.z;
            double px = dx1 < dx2 ? dx1 : -dx2, py = dy1 < dy2 ? dy1 : -dy2, pz = dz1 < dz2 ? dz1 : -dz2;
            double ax = std::fabs(px), ay = std::fabs(py), az = std::fabs(pz);
            V3 push;
            if (ay <= ax && ay <= az) {
                push.y = py;
                if ((py > 0 && o.vel.y < 0) || (py < 0 && o.vel.y > 0)) o.vel.y = std::fabs(o.vel.y) * o.bounce > 0.4 ? -o.vel.y * o.bounce : 0;
                if (py > 0) { o.grounded = true; double f = std::max(0.0, 1.0 - o.friction * dt); o.vel.x *= f; o.vel.z *= f; }
            } else if (ax <= az) {
                push.x = px;
                if ((px > 0 && o.vel.x < 0) || (px < 0 && o.vel.x > 0)) o.vel.x = std::fabs(o.vel.x) * o.bounce > 0.4 ? -o.vel.x * o.bounce : 0;
            } else {
                push.z = pz;
                if ((pz > 0 && o.vel.z < 0) || (pz < 0 && o.vel.z > 0)) o.vel.z = std::fabs(o.vel.z) * o.bounce > 0.4 ? -o.vel.z * o.bounce : 0;
            }
            o.pos = o.pos + push;
            b.lo = b.lo + push; b.hi = b.hi + push;
        }
    }
    // Touch events (begin of contact) between dynamic objects and any solid / dynamic object.
    if (s.onCollide) {
        std::set<std::pair<int64_t, int64_t>> now;
        std::vector<Object*> list;
        for (auto& kv : s.objects) if (kv.second->dynamic || kv.second->solid) list.push_back(kv.second.get());
        std::map<int64_t, Box> fresh;
        for (Object* o : list) fresh[o->id] = worldBox(s, *o);
        for (size_t i = 0; i < list.size(); ++i) for (size_t j = i + 1; j < list.size(); ++j) {
            if (!list[i]->dynamic && !list[j]->dynamic) continue;
            Box a = fresh[list[i]->id], b = fresh[list[j]->id];
            // A tiny margin makes "standing on" count as touching.
            a.lo = a.lo - V3(0.02, 0.02, 0.02); a.hi = a.hi + V3(0.02, 0.02, 0.02);
            if (overlap(a, b)) now.insert({std::min(list[i]->id, list[j]->id), std::max(list[i]->id, list[j]->id)});
        }
        for (auto& pr : now) if (!s.touching.count(pr)) s.onCollide(pr.first, pr.second);
        s.touching = now;
    }
    stepParticles(s, dt);
    // Camera that follows an object.
    if (s.followObj) {
        auto it = s.objects.find(s.followObj);
        if (it != s.objects.end()) {
            Object& t = *it->second;
            V3 wantEye = t.pos + s.followOff;
            double k = s.followSmooth <= 0 ? 1.0 : 1.0 - std::exp(-dt / std::max(1e-3, s.followSmooth));
            s.fps = false;
            s.eye = s.eye + (wantEye - s.eye) * k;
            s.target = s.target + (t.pos - s.target) * k;
        }
    }
}

// GUI integration: scenes attached to a canvas update and render themselves on every frame.
void blit(Scene& s, int64_t canvas) {
    int cw = 0, ch = 0, stride = 0;
    uint32_t* px = cxi_gui_canvas_pixels(canvas, &cw, &ch, &stride);
    if (!px) return;
    int w = std::min(cw, s.w), h = std::min(ch, s.h);
    for (int y = 0; y < h; ++y) std::memcpy(px + static_cast<size_t>(y) * static_cast<size_t>(stride), s.color.data() + static_cast<size_t>(y) * static_cast<size_t>(s.w), static_cast<size_t>(w) * 4);
    cxi_gui_canvas_dirty(canvas);
}

void frameHook(double dt) {
    std::vector<int64_t> ids;
    for (auto& kv : g_scenes) if (kv.second->canvas) ids.push_back(kv.first);
    for (int64_t id : ids) {
        auto it = g_scenes.find(id);
        if (it == g_scenes.end()) continue;
        Scene& s = *it->second;
        if (!s.paused) stepScene(s, dt * s.speed);
        renderScene(s);
        blit(s, s.canvas);
    }
}

}  // namespace

typedef int32_t cxbool;
typedef int32_t cxchar;
typedef void* CxFn0;
typedef void* CxFnI;
typedef void* CxFnF;
typedef void* CxFnII;
typedef void* CxFnShade;
typedef void* CxFnPost;
typedef void* CxFnScreen;
typedef void* CxStrList;
typedef void* CxF64List;
typedef void* CxIntList;

#define SC(id) Scene* s = sc(id); if (!s) return
#define SCR(id, r) Scene* s = sc(id); if (!s) return r
#define OB(oid) Object* o = ob(oid); if (!o) return
static bool B(cxbool v) { return (v & 0xFF) != 0; }
static double nowSecs() { return 0; }

extern "C" {

// ----- scenes -------------------------------------------------------------------------------------------------------------

int64_t cxi_3d_scene(int64_t w, int64_t h) {
    auto s = std::make_unique<Scene>();
    s->id = g_nextScene++;
    s->w = static_cast<int>(std::clamp<int64_t>(w, 8, 4096)); s->h = static_cast<int>(std::clamp<int64_t>(h, 8, 4096));
    int64_t id = s->id;
    g_scenes[id] = std::move(s);
    return id;
}
void cxi_3d_scene_destroy(int64_t id) {
    auto it = g_scenes.find(id);
    if (it == g_scenes.end()) return;
    for (auto& kv : it->second->objects) g_owner.erase(kv.first);
    for (auto& p : it->second->points) g_owner.erase(p.id);
    g_scenes.erase(it);
}
void cxi_3d_scene_size(int64_t id, int64_t w, int64_t h) { SC(id); s->w = static_cast<int>(std::clamp<int64_t>(w, 8, 4096)); s->h = static_cast<int>(std::clamp<int64_t>(h, 8, 4096)); }
void cxi_3d_scene_background(int64_t id, int64_t c) { SC(id); s->clear = c; s->fogColor = c; s->hasSky = false; }
void cxi_3d_scene_sky(int64_t id, int64_t top, int64_t bottom) { SC(id); s->skyTop = top; s->skyBottom = bottom; s->hasSky = true; s->fogColor = bottom; }
void cxi_3d_scene_ambient(int64_t id, int64_t c) { SC(id); s->ambient = c; }
void cxi_3d_scene_quality(int64_t id, int64_t ss) { SC(id); s->ss = static_cast<int>(std::clamp<int64_t>(ss, 1, 4)); }
void cxi_3d_scene_fog(int64_t id, int64_t c, double nearD, double farD) { SC(id); s->fog = true; s->fogColor = c; s->fogNear = nearD; s->fogFar = farD; }
void cxi_3d_scene_fog_off(int64_t id) { SC(id); s->fog = false; }
void cxi_3d_scene_culling(int64_t id, cxbool b) { SC(id); s->cull = B(b); }
void cxi_3d_scene_gravity(int64_t id, double x, double y, double z) { SC(id); s->gravity = {x, y, z}; }
void cxi_3d_scene_floor(int64_t id, double y, cxbool on) { SC(id); s->floorY = y; s->floorOn = B(on); }
void cxi_3d_scene_speed(int64_t id, double k) { SC(id); s->speed = std::max(0.0, k); }
void cxi_3d_scene_pause(int64_t id, cxbool on) { SC(id); s->paused = B(on); }
double cxi_3d_scene_time(int64_t id) { SCR(id, 0); return s->time; }
void cxi_3d_scene_step(int64_t id, double dt) { SC(id); stepScene(*s, dt); }
void cxi_3d_scene_on_collide(int64_t id, CxFnII fn) { SC(id); s->onCollide = reinterpret_cast<FnII>(fn); }
// Shows the scene in a GUI canvas and keeps it running: every frame the scene is simulated (velocities,
// gravity, tweens, collisions) and drawn, with no code of your own.
void cxi_3d_scene_attach(int64_t id, int64_t canvas) { SC(id); s->canvas = canvas; cxi_gui_add_frame_hook(frameHook); }
void cxi_3d_scene_detach(int64_t id) { SC(id); s->canvas = 0; }

// ----- camera -------------------------------------------------------------------------------------------------------------------

void cxi_3d_camera(int64_t id, double ex, double ey, double ez, double tx, double ty, double tz) { SC(id); s->eye = {ex, ey, ez}; s->target = {tx, ty, tz}; s->fps = false; s->followObj = 0; }
void cxi_3d_camera_fov(int64_t id, double deg) { SC(id); s->fov = std::clamp(deg, 5.0, 170.0); }
void cxi_3d_camera_clip(int64_t id, double n, double f) { SC(id); s->nearP = std::max(1e-3, n); s->farP = std::max(s->nearP + 0.01, f); }
void cxi_3d_camera_orthographic(int64_t id, cxbool b, double height) { SC(id); s->orthographic = B(b); if (height > 0) s->orthoH = height; }
void cxi_3d_camera_orbit(int64_t id, double yawDeg, double pitchDeg, double dist, double tx, double ty, double tz) {
    SC(id);
    double y = yawDeg * M_PI / 180, p = std::clamp(pitchDeg, -89.0, 89.0) * M_PI / 180;
    s->target = {tx, ty, tz};
    s->eye = V3(tx + dist * std::cos(p) * std::sin(y), ty + dist * std::sin(p), tz + dist * std::cos(p) * std::cos(y));
    s->fps = false; s->followObj = 0;
}
void cxi_3d_camera_move(int64_t id, double dx, double dy, double dz) { SC(id); s->eye = s->eye + V3(dx, dy, dz); s->target = s->target + V3(dx, dy, dz); }
double cxi_3d_camera_x(int64_t id) { SCR(id, 0); return s->eye.x; }
double cxi_3d_camera_y(int64_t id) { SCR(id, 0); return s->eye.y; }
double cxi_3d_camera_z(int64_t id) { SCR(id, 0); return s->eye.z; }
// First-person camera: position plus yaw / pitch in degrees (yaw 0 looks along -z).
void cxi_3d_camera_fps(int64_t id, double x, double y, double z, double yaw, double pitch) { SC(id); s->eye = {x, y, z}; s->yaw = yaw; s->pitch = std::clamp(pitch, -89.0, 89.0); s->fps = true; s->followObj = 0; }
void cxi_3d_camera_look(int64_t id, double dyaw, double dpitch) {
    SC(id);
    if (!s->fps) {   // continue from the current view direction
        V3 d = norm(s->target - s->eye);
        s->yaw = std::atan2(d.x, -d.z) * 180 / M_PI; s->pitch = std::asin(std::clamp(d.y, -1.0, 1.0)) * 180 / M_PI; s->fps = true;
    }
    s->yaw += dyaw; s->pitch = std::clamp(s->pitch + dpitch, -89.0, 89.0);
}
// Moves the camera relative to where it looks: forward, right, up.
void cxi_3d_camera_walk(int64_t id, double forward, double right, double up) {
    SC(id);
    if (!s->fps) cxi_3d_camera_look(id, 0, 0);
    double y = s->yaw * M_PI / 180;
    V3 f(std::sin(y), 0, -std::cos(y)), r(std::cos(y), 0, std::sin(y));
    s->eye = s->eye + f * forward + r * right + V3(0, up, 0);
}
double cxi_3d_camera_yaw(int64_t id) { SCR(id, 0); return s->yaw; }
double cxi_3d_camera_pitch(int64_t id) { SCR(id, 0); return s->pitch; }
// Third-person camera: stays at (dx, dy, dz) from the object and looks at it. smooth = seconds of lag.
void cxi_3d_camera_follow(int64_t id, int64_t obj, double dx, double dy, double dz, double smooth) { SC(id); s->followObj = obj; s->followOff = {dx, dy, dz}; s->followSmooth = smooth; }
void cxi_3d_camera_follow_off(int64_t id) { SC(id); s->followObj = 0; }

// ----- lights --------------------------------------------------------------------------------------------------------------------------

void cxi_3d_light_direction(int64_t id, double dx, double dy, double dz, int64_t color, double intensity) { SC(id); s->lightDir = {dx, dy, dz}; s->lightColor = color; s->lightIntensity = intensity; }
int64_t cxi_3d_light_point(int64_t id, double x, double y, double z, int64_t color, double intensity) { SCR(id, 0); PointLight p{g_nextHandle++, {x, y, z}, color, intensity}; g_owner[p.id] = s->id; s->points.push_back(p); return p.id; }
void cxi_3d_light_move(int64_t light, double x, double y, double z) { auto ow = g_owner.find(light); if (ow == g_owner.end()) return; Scene* s = sc(ow->second); if (!s) return; for (auto& p : s->points) if (p.id == light) p.pos = {x, y, z}; }
void cxi_3d_light_color(int64_t light, int64_t color, double intensity) { auto ow = g_owner.find(light); if (ow == g_owner.end()) return; Scene* s = sc(ow->second); if (!s) return; for (auto& p : s->points) if (p.id == light) { p.color = color; p.intensity = intensity; } }
void cxi_3d_light_remove(int64_t light) { auto ow = g_owner.find(light); if (ow == g_owner.end()) return; Scene* s = sc(ow->second); if (!s) return; s->points.erase(std::remove_if(s->points.begin(), s->points.end(), [&](const PointLight& p) { return p.id == light; }), s->points.end()); g_owner.erase(light); }
void cxi_3d_lights_clear(int64_t id) { SC(id); for (auto& p : s->points) g_owner.erase(p.id); s->points.clear(); }

// ----- textures ----------------------------------------------------------------------------------------------------------------------------
// Texture files are found with asset(): PNG, JPEG (baseline), BMP, TGA and PPM are supported.

int64_t cxi_3d_texture_load(CxiStr* path) {
    std::string err;
    std::string p = cxi_asset_resolve(cxi_path_of(path));
    int64_t id = loadTexturePath(p, err);
    if (!id) { cxi_raise_cstr(("texture_load: " + err).c_str()); return 0; }
    return id;
}
int64_t cxi_3d_texture_new(int64_t w, int64_t h, int64_t color) {
    int ww = static_cast<int>(std::clamp<int64_t>(w, 1, 8192)), hh = static_cast<int64_t>(std::clamp<int64_t>(h, 1, 8192)) > 0 ? static_cast<int>(std::clamp<int64_t>(h, 1, 8192)) : 1;
    return addTexture(ww, hh, std::vector<uint32_t>(static_cast<size_t>(ww) * static_cast<size_t>(hh), 0xFF000000u | static_cast<uint32_t>(color & 0xFFFFFF)));
}
int64_t cxi_3d_texture_checker(int64_t c1, int64_t c2, int64_t size, int64_t cells) {
    int n = static_cast<int>(std::clamp<int64_t>(size, 2, 4096)), c = static_cast<int>(std::clamp<int64_t>(cells, 1, 512));
    std::vector<uint32_t> px(static_cast<size_t>(n) * static_cast<size_t>(n));
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) px[static_cast<size_t>(y) * static_cast<size_t>(n) + static_cast<size_t>(x)] = 0xFF000000u | static_cast<uint32_t>(((x * c / n + y * c / n) & 1) ? c2 & 0xFFFFFF : c1 & 0xFFFFFF);
    int64_t id = addTexture(n, n, std::move(px));
    g_tex[id]->smooth = false;
    return id;
}
void cxi_3d_texture_set_pixel(int64_t t, int64_t x, int64_t y, int64_t color) { Texture* tx = tex(t); if (!tx || x < 0 || y < 0 || x >= tx->w || y >= tx->h) return; tx->px[static_cast<size_t>(y) * static_cast<size_t>(tx->w) + static_cast<size_t>(x)] = 0xFF000000u | static_cast<uint32_t>(color & 0xFFFFFF); }
int64_t cxi_3d_texture_get_pixel(int64_t t, int64_t x, int64_t y) { Texture* tx = tex(t); if (!tx || x < 0 || y < 0 || x >= tx->w || y >= tx->h) return 0; return tx->px[static_cast<size_t>(y) * static_cast<size_t>(tx->w) + static_cast<size_t>(x)] & 0xFFFFFF; }
int64_t cxi_3d_texture_width(int64_t t) { Texture* tx = tex(t); return tx ? tx->w : 0; }
int64_t cxi_3d_texture_height(int64_t t) { Texture* tx = tex(t); return tx ? tx->h : 0; }
void cxi_3d_texture_smooth(int64_t t, cxbool on) { Texture* tx = tex(t); if (tx) tx->smooth = B(on); }   // false = crisp pixels
void cxi_3d_texture_destroy(int64_t t) { g_tex.erase(t); }

// ----- objects --------------------------------------------------------------------------------------------------------------------------------

int64_t cxi_3d_cube(int64_t id, double size) { SCR(id, 0); return addObject(s, makeCube(size)); }
int64_t cxi_3d_box(int64_t id, double w, double h, double d) { SCR(id, 0); int64_t o = addObject(s, makeCube(1)); s->objects[o]->scale = {w, h, d}; return o; }
int64_t cxi_3d_sphere(int64_t id, double r, int64_t seg) { SCR(id, 0); return addObject(s, makeSphere(r, static_cast<int>(seg))); }
int64_t cxi_3d_plane(int64_t id, double w, double d) { SCR(id, 0); int64_t o = addObject(s, makePlane(w, d)); s->objects[o]->doubleSided = true; return o; }
int64_t cxi_3d_quad(int64_t id, double w, double h) { SCR(id, 0); int64_t o = addObject(s, makeQuad(w, h)); s->objects[o]->doubleSided = true; return o; }
// A flat picture that always turns towards the camera (sprites, trees, particles).
int64_t cxi_3d_sprite(int64_t id, int64_t texture, double w, double h) {
    SCR(id, 0);
    int64_t o = addObject(s, makeQuad(w, h));
    Object* ob2 = s->objects[o].get();
    ob2->doubleSided = true; ob2->billboard = true; ob2->texture = texture; ob2->color = 0xFFFFFF; ob2->lit = false;
    return o;
}
int64_t cxi_3d_cylinder(int64_t id, double r, double h, int64_t seg) { SCR(id, 0); return addObject(s, makeCylinder(r, h, static_cast<int>(seg), r)); }
int64_t cxi_3d_cone(int64_t id, double r, double h, int64_t seg) { SCR(id, 0); return addObject(s, makeCylinder(r, h, static_cast<int>(seg), 0)); }
int64_t cxi_3d_torus(int64_t id, double bigR, double smallR, int64_t seg) { SCR(id, 0); return addObject(s, makeTorus(bigR, smallR, static_cast<int>(seg))); }
int64_t cxi_3d_pyramid(int64_t id, double size, double height) { SCR(id, 0); int64_t o = addObject(s, makePyramid(size, height)); s->objects[o]->flat = true; return o; }
// Loads a Wavefront .obj model (with its .mtl materials and textures when present).
int64_t cxi_3d_load_obj(int64_t id, CxiStr* path) {
    SCR(id, 0);
    Mesh m;
    std::string p = cxi_asset_resolve(cxi_path_of(path));
    if (!loadObj(p, m)) { cxi_raise_cstr(("cannot load OBJ file: " + cxi_path_of(path)).c_str()); return 0; }
    int64_t o = addObject(s, std::move(m));
    s->objects[o]->doubleSided = true;
    return o;
}
int64_t cxi_3d_mesh_new(int64_t id) { SCR(id, 0); return addObject(s, Mesh()); }
int64_t cxi_3d_mesh_vertex(int64_t oi, double x, double y, double z) { Object* o = ob(oi); if (!o) return -1; Vertex v; v.p = {x, y, z}; o->mesh->verts.push_back(v); o->mesh->boundsOk = false; return static_cast<int64_t>(o->mesh->verts.size()) - 1; }
void cxi_3d_mesh_uv(int64_t oi, int64_t vertex, double u, double v) { Object* o = ob(oi); if (!o || vertex < 0 || vertex >= static_cast<int64_t>(o->mesh->verts.size())) return; o->mesh->verts[static_cast<size_t>(vertex)].u = u; o->mesh->verts[static_cast<size_t>(vertex)].v = v; }
void cxi_3d_mesh_triangle(int64_t oi, int64_t a, int64_t b, int64_t c) {
    Object* o = ob(oi);
    if (!o) return;
    int64_t n = static_cast<int64_t>(o->mesh->verts.size());
    if (a < 0 || b < 0 || c < 0 || a >= n || b >= n || c >= n) { cxi_raise_cstr("mesh_triangle: vertex index out of range"); return; }
    o->mesh->tris.push_back(static_cast<int>(a)); o->mesh->tris.push_back(static_cast<int>(b)); o->mesh->tris.push_back(static_cast<int>(c));
}
void cxi_3d_mesh_finish(int64_t oi) { Object* o = ob(oi); if (o) { computeNormals(*o->mesh); o->doubleSided = true; o->mesh->boundsOk = false; } }
void cxi_3d_object_destroy(int64_t oi) { auto ow = g_owner.find(oi); if (ow == g_owner.end()) return; Scene* s = sc(ow->second); if (s) { s->objects.erase(oi); for (auto& kv : s->objects) if (kv.second->parent == oi) kv.second->parent = 0; if (s->followObj == oi) s->followObj = 0; } g_owner.erase(oi); }
// A copy that shares the mesh (cheap): bullets, coins, trees, tiles.
int64_t cxi_3d_object_clone(int64_t oi) {
    Object* o = ob(oi);
    if (!o) return 0;
    Scene* s = sc(o->scene);
    if (!s) return 0;
    int64_t id = addObject(s, o->mesh);
    Object* c = s->objects[id].get();
    int64_t newId = c->id;
    *c = *o;
    c->id = newId;
    c->tpos.active = c->trot.active = c->tscale.active = false;
    return id;
}
void cxi_3d_objects_clear(int64_t id) { SC(id); for (auto& kv : s->objects) g_owner.erase(kv.first); s->objects.clear(); s->followObj = 0; }
int64_t cxi_3d_object_count(int64_t id) { SCR(id, 0); return static_cast<int64_t>(s->objects.size()); }
int64_t cxi_3d_triangle_count(int64_t id) { SCR(id, 0); int64_t n = 0; for (auto& kv : s->objects) n += static_cast<int64_t>(kv.second->mesh->tris.size() / 3); return n; }
CxIntList cxi_3d_objects(int64_t id) { SCR(id, nullptr); CxiList* l = static_cast<CxiList*>(cxi_list_new(8)); for (auto& kv : s->objects) { int64_t v = kv.first; cxi_list_push(l, &v); } return l; }

void cxi_3d_object_position(int64_t oi, double x, double y, double z) { OB(oi); o->pos = {x, y, z}; o->tpos.active = false; }
void cxi_3d_object_rotation(int64_t oi, double x, double y, double z) { OB(oi); o->rot = {x, y, z}; o->trot.active = false; }
void cxi_3d_object_scale(int64_t oi, double x, double y, double z) { OB(oi); o->scale = {x, y, z}; o->tscale.active = false; }
void cxi_3d_object_scale_all(int64_t oi, double k) { OB(oi); o->scale = {k, k, k}; o->tscale.active = false; }
void cxi_3d_object_move(int64_t oi, double x, double y, double z) { OB(oi); o->pos = o->pos + V3(x, y, z); }
void cxi_3d_object_rotate(int64_t oi, double x, double y, double z) { OB(oi); o->rot = o->rot + V3(x, y, z); }
// Moves relative to where the object faces (its y rotation): forward is -z.
void cxi_3d_object_forward(int64_t oi, double dist) { OB(oi); double y = o->rot.y * M_PI / 180; o->pos = o->pos + V3(-std::sin(y), 0, -std::cos(y)) * dist; }
void cxi_3d_object_look_at(int64_t oi, double x, double y, double z) { OB(oi); V3 d = V3(x, y, z) - o->pos; o->rot.y = std::atan2(-d.x, -d.z) * 180 / M_PI; }
double cxi_3d_object_x(int64_t oi) { Object* o = ob(oi); return o ? o->pos.x : 0; }
double cxi_3d_object_y(int64_t oi) { Object* o = ob(oi); return o ? o->pos.y : 0; }
double cxi_3d_object_z(int64_t oi) { Object* o = ob(oi); return o ? o->pos.z : 0; }
double cxi_3d_object_rot_x(int64_t oi) { Object* o = ob(oi); return o ? o->rot.x : 0; }
double cxi_3d_object_rot_y(int64_t oi) { Object* o = ob(oi); return o ? o->rot.y : 0; }
double cxi_3d_object_rot_z(int64_t oi) { Object* o = ob(oi); return o ? o->rot.z : 0; }
void cxi_3d_object_color(int64_t oi, int64_t c) { OB(oi); o->color = c; o->checker = false; o->useMats = false; }
void cxi_3d_object_checker(int64_t oi, int64_t c1, int64_t c2, double scale) { OB(oi); o->checker = true; o->check1 = c1; o->check2 = c2; o->checkScale = scale; }
void cxi_3d_object_texture(int64_t oi, int64_t t) { OB(oi); if (t != 0 && !tex(t)) return; o->texture = t; if (t) { o->color = 0xFFFFFF; o->checker = false; } }
void cxi_3d_object_texture_repeat(int64_t oi, double u, double v) { OB(oi); o->uScale = u; o->vScale = v; }
void cxi_3d_object_visible(int64_t oi, cxbool b) { OB(oi); o->visible = B(b); }
void cxi_3d_object_wireframe(int64_t oi, cxbool b) { OB(oi); o->wire = B(b); }
void cxi_3d_object_flat(int64_t oi, cxbool b) { OB(oi); o->flat = B(b); }
void cxi_3d_object_unlit(int64_t oi, cxbool b) { OB(oi); o->lit = !B(b); }
void cxi_3d_object_double_sided(int64_t oi, cxbool b) { OB(oi); o->doubleSided = B(b); }
void cxi_3d_object_shininess(int64_t oi, double shininess, double specular) { OB(oi); o->shininess = std::max(1.0, shininess); o->specular = std::clamp(specular, 0.0, 2.0); }
void cxi_3d_object_opacity(int64_t oi, double a) { OB(oi); o->opacity = std::clamp(a, 0.0, 1.0); }
void cxi_3d_object_billboard(int64_t oi, cxbool b) { OB(oi); o->billboard = B(b); }
void cxi_3d_object_shadow(int64_t oi, cxbool b) { OB(oi); o->shadow = B(b); }
void cxi_3d_object_name(int64_t oi, CxiStr* name) { OB(oi); o->name = cxi_path_of(name); }
CxiStr* cxi_3d_object_name_of(int64_t oi) { Object* o = ob(oi); return cxi_str_of(o ? o->name : std::string()); }
int64_t cxi_3d_find(int64_t id, CxiStr* name) { SCR(id, 0); std::string n = cxi_path_of(name); for (auto& kv : s->objects) if (kv.second->name == n) return kv.first; return 0; }
// The object moves, turns and scales together with its parent.
void cxi_3d_object_parent(int64_t oi, int64_t parent) { OB(oi); if (parent != 0) { Object* p = ob(parent); if (!p) return; if (parent == oi) { cxi_raise_cstr("object_parent: an object cannot be its own parent"); return; } } o->parent = parent; }

// ----- motion and physics ------------------------------------------------------------------------------------------------------------------------
// velocity / spin act on every frame by themselves (scene_attach, or scene_step in your own loop).

void cxi_3d_object_velocity(int64_t oi, double x, double y, double z) { OB(oi); o->vel = {x, y, z}; }
void cxi_3d_object_spin(int64_t oi, double x, double y, double z) { OB(oi); o->spin = {x, y, z}; }
void cxi_3d_object_push(int64_t oi, double x, double y, double z) { OB(oi); o->vel = o->vel + V3(x, y, z); }
double cxi_3d_object_vx(int64_t oi) { Object* o = ob(oi); return o ? o->vel.x : 0; }
double cxi_3d_object_vy(int64_t oi) { Object* o = ob(oi); return o ? o->vel.y : 0; }
double cxi_3d_object_vz(int64_t oi) { Object* o = ob(oi); return o ? o->vel.z : 0; }
void cxi_3d_object_dynamic(int64_t oi, cxbool b) { OB(oi); o->dynamic = B(b); }       // affected by gravity, stopped by solid objects
void cxi_3d_object_solid(int64_t oi, cxbool b) { OB(oi); o->solid = B(b); }           // dynamic objects cannot pass through
void cxi_3d_object_bounce(int64_t oi, double k) { OB(oi); o->bounce = std::clamp(k, 0.0, 1.0); }
void cxi_3d_object_friction(int64_t oi, double k) { OB(oi); o->friction = std::max(0.0, k); }
cxbool cxi_3d_object_on_ground(int64_t oi) { Object* o = ob(oi); return o && o->grounded ? 1 : 0; }
// Smooth movement over `seconds` (ease: 0 linear, 1 smooth, 2 in, 3 out, 4 overshoot, 5 quick).
void cxi_3d_object_move_to(int64_t oi, double x, double y, double z, double seconds, int64_t ease) { OB(oi); startTween(o->tpos, o->pos, {x, y, z}, seconds, static_cast<int>(ease)); }
void cxi_3d_object_rotate_to(int64_t oi, double x, double y, double z, double seconds, int64_t ease) { OB(oi); startTween(o->trot, o->rot, {x, y, z}, seconds, static_cast<int>(ease)); }
void cxi_3d_object_scale_to(int64_t oi, double x, double y, double z, double seconds, int64_t ease) { OB(oi); startTween(o->tscale, o->scale, {x, y, z}, seconds, static_cast<int>(ease)); }
cxbool cxi_3d_object_moving(int64_t oi) { Object* o = ob(oi); return o && (o->tpos.active || o->trot.active || o->tscale.active) ? 1 : 0; }

// ----- queries -----------------------------------------------------------------------------------------------------------------------------------------------

cxbool cxi_3d_touching(int64_t a, int64_t b) {
    Object* x = ob(a); Object* y = ob(b);
    if (!x || !y) return 0;
    Scene* s = sc(x->scene);
    if (!s || x->scene != y->scene) return 0;
    return overlap(worldBox(*s, *x), worldBox(*s, *y)) ? 1 : 0;
}
double cxi_3d_distance(int64_t a, int64_t b) { Object* x = ob(a); Object* y = ob(b); if (!x || !y) return 0; return len(x->pos - y->pos); }
double cxi_3d_object_size_x(int64_t oi) { Object* o = ob(oi); Scene* s = o ? sc(o->scene) : nullptr; if (!s) return 0; Box b = worldBox(*s, *o); return b.hi.x - b.lo.x; }
double cxi_3d_object_size_y(int64_t oi) { Object* o = ob(oi); Scene* s = o ? sc(o->scene) : nullptr; if (!s) return 0; Box b = worldBox(*s, *o); return b.hi.y - b.lo.y; }
double cxi_3d_object_size_z(int64_t oi) { Object* o = ob(oi); Scene* s = o ? sc(o->scene) : nullptr; if (!s) return 0; Box b = worldBox(*s, *o); return b.hi.z - b.lo.z; }
// Casts a ray and returns the nearest object hit (its bounding box), or 0.
int64_t cxi_3d_raycast(int64_t id, double ox, double oy, double oz, double dx, double dy, double dz, double maxDist) {
    SCR(id, 0);
    V3 o(ox, oy, oz), d = norm(V3(dx, dy, dz));
    double best = maxDist > 0 ? maxDist : 1e30;
    int64_t hit = 0;
    for (auto& kv : s->objects) {
        if (!kv.second->visible) continue;
        Box b = worldBox(*s, *kv.second);
        double t0 = 0, t1 = best;
        const double lo[3] = {b.lo.x, b.lo.y, b.lo.z}, hi[3] = {b.hi.x, b.hi.y, b.hi.z}, oo[3] = {o.x, o.y, o.z}, dd[3] = {d.x, d.y, d.z};
        bool ok = true;
        for (int k = 0; k < 3 && ok; ++k) {
            if (std::fabs(dd[k]) < 1e-12) { if (oo[k] < lo[k] || oo[k] > hi[k]) ok = false; }
            else {
                double a = (lo[k] - oo[k]) / dd[k], c = (hi[k] - oo[k]) / dd[k];
                if (a > c) std::swap(a, c);
                t0 = std::max(t0, a); t1 = std::min(t1, c);
                if (t0 > t1) ok = false;
            }
        }
        if (ok && t0 < best) { best = t0; hit = kv.first; }
    }
    return hit;
}

// ----- immediate-mode helpers ----------------------------------------------------------------------------------------------------------------

void cxi_3d_line3d(int64_t id, double x1, double y1, double z1, double x2, double y2, double z2, int64_t color) { SC(id); s->lines.push_back({{x1, y1, z1}, {x2, y2, z2}, color}); }
void cxi_3d_lines_clear(int64_t id) { SC(id); s->lines.clear(); }
void cxi_3d_axes(int64_t id, double length) {
    SC(id);
    s->lines.push_back({{0, 0, 0}, {length, 0, 0}, 0xFF4040}); s->lines.push_back({{0, 0, 0}, {0, length, 0}, 0x40FF40}); s->lines.push_back({{0, 0, 0}, {0, 0, length}, 0x4080FF});
}
void cxi_3d_grid(int64_t id, double size, int64_t divisions, int64_t color) {
    SC(id);
    int64_t n = std::max<int64_t>(1, divisions);
    for (int64_t i = 0; i <= n; ++i) {
        double t = -size / 2 + size * static_cast<double>(i) / static_cast<double>(n);
        s->lines.push_back({{t, 0, -size / 2}, {t, 0, size / 2}, color});
        s->lines.push_back({{-size / 2, 0, t}, {size / 2, 0, t}, color});
    }
}

// ----- rendering ---------------------------------------------------------------------------------------------------------------------------------------------------

void cxi_3d_render(int64_t id) { SC(id); renderScene(*s); }

void cxi_3d_render_to_canvas(int64_t id, int64_t canvas) {
    SC(id);
    renderScene(*s);
    int cw = 0, ch = 0, stride = 0;
    if (!cxi_gui_canvas_pixels(canvas, &cw, &ch, &stride)) { cxi_raise_cstr("render_to_canvas: invalid canvas (is the GUI available?)"); return; }
    blit(*s, canvas);
}

cxbool cxi_3d_save_image(int64_t id, CxiStr* path) {
    SCR(id, 0);
    if (!s->rendered) renderScene(*s);
    std::string p = cxi_path_of(path);
    bool ppm = p.size() > 4 && (p.substr(p.size() - 4) == ".ppm");
    if (!ppm) return cxi_image::writePng(p, s->color.data(), s->w, s->h) ? 1 : 0;
    std::ofstream f(p, std::ios::binary);
    if (!f) return 0;
    f << "P6\n" << s->w << " " << s->h << "\n255\n";
    for (uint32_t c : s->color) { char rgb[3] = {static_cast<char>((c >> 16) & 0xFF), static_cast<char>((c >> 8) & 0xFF), static_cast<char>(c & 0xFF)}; f.write(rgb, 3); }
    return 1;
}

int64_t cxi_3d_pixel(int64_t id, int64_t x, int64_t y) { SCR(id, 0); if (!s->rendered) renderScene(*s); if (x < 0 || y < 0 || x >= s->w || y >= s->h) return 0; return s->color[static_cast<size_t>(y) * static_cast<size_t>(s->w) + static_cast<size_t>(x)] & 0xFFFFFF; }
// The object under a pixel (0 = nothing).
int64_t cxi_3d_pick(int64_t id, int64_t x, int64_t y) { SCR(id, 0); if (!s->rendered) renderScene(*s); if (x < 0 || y < 0 || x >= s->w || y >= s->h) return 0; return s->idbuf[static_cast<size_t>(y) * static_cast<size_t>(s->w) + static_cast<size_t>(x)]; }
int64_t cxi_3d_scene_width(int64_t id) { SCR(id, 0); return s->w; }
int64_t cxi_3d_scene_height(int64_t id) { SCR(id, 0); return s->h; }

// Projects a world point to scene pixels (returns -1e9 when behind the camera).
double cxi_3d_project_x(int64_t id, double x, double y, double z) {
    SCR(id, -1);
    V4 c = mul(projectionOf(*s) * viewOf(*s), {x, y, z});
    return c.w > 1e-9 ? (c.x / c.w * 0.5 + 0.5) * s->w : -1e9;
}
double cxi_3d_project_y(int64_t id, double x, double y, double z) {
    SCR(id, -1);
    V4 c = mul(projectionOf(*s) * viewOf(*s), {x, y, z});
    return c.w > 1e-9 ? (1 - (c.y / c.w * 0.5 + 0.5)) * s->h : -1e9;
}


#include "std/3d/3d_fx_api.inc"

}
