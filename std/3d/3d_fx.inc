// Effects of the 3D engine: skybox, noise, particles, post-processing and user shaders.
// Included into 3d.cpp (inside its anonymous namespace), after the rasteriser and before renderScene.

// ---- noise ------------------------------------------------------------------------------------------------------
struct PermTable {
    uint8_t p[512];
    int seed = -1;
    void build(int sd) {
        seed = sd;
        uint32_t st = static_cast<uint32_t>(sd) * 2654435761u + 12345u;
        uint8_t a[256];
        for (int i = 0; i < 256; ++i) a[i] = static_cast<uint8_t>(i);
        for (int i = 255; i > 0; --i) { st = st * 1664525u + 1013904223u; int j = static_cast<int>((st >> 8) % static_cast<uint32_t>(i + 1)); std::swap(a[i], a[j]); }
        for (int i = 0; i < 512; ++i) p[i] = a[i & 255];
    }
};
PermTable g_perm;
inline double fade(double t) { return t * t * t * (t * (t * 6 - 15) + 10); }
inline double gradDot(int h, double x, double y, double z) {
    h &= 15;
    double u = h < 8 ? x : y, v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
    return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
}
// Classic Perlin noise in [-1, 1].
double perlin3(double x, double y, double z, int seed) {
    if (g_perm.seed != seed) g_perm.build(seed);
    const uint8_t* p = g_perm.p;
    int X = static_cast<int>(std::floor(x)) & 255, Y = static_cast<int>(std::floor(y)) & 255, Z = static_cast<int>(std::floor(z)) & 255;
    x -= std::floor(x); y -= std::floor(y); z -= std::floor(z);
    double u = fade(x), v = fade(y), w = fade(z);
    int A = p[X] + Y, AA = p[A] + Z, AB = p[A + 1] + Z, B = p[X + 1] + Y, BA = p[B] + Z, BB = p[B + 1] + Z;
    auto lerp = [](double t, double a, double b) { return a + t * (b - a); };
    return lerp(w, lerp(v, lerp(u, gradDot(p[AA], x, y, z), gradDot(p[BA], x - 1, y, z)), lerp(u, gradDot(p[AB], x, y - 1, z), gradDot(p[BB], x - 1, y - 1, z))),
                lerp(v, lerp(u, gradDot(p[AA + 1], x, y, z - 1), gradDot(p[BA + 1], x - 1, y, z - 1)), lerp(u, gradDot(p[AB + 1], x, y - 1, z - 1), gradDot(p[BB + 1], x - 1, y - 1, z - 1))));
}
// Fractal noise (several octaves), roughly in [-1, 1].
double fbm3(double x, double y, double z, int octaves, int seed) {
    double sum = 0, amp = 1, norm = 0, f = 1;
    for (int i = 0; i < octaves; ++i) { sum += perlin3(x * f, y * f, z * f, seed) * amp; norm += amp; amp *= 0.5; f *= 2; }
    return norm > 0 ? sum / norm : 0;
}
inline double smooth01(double a, double b, double x) { double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3 - 2 * t); }
inline double mixd(double a, double b, double t) { return a + (b - a) * t; }
Col3 mixCol3(Col3 a, Col3 b, double t) { return {mixd(a.r, b.r, t), mixd(a.g, b.g, t), mixd(a.b, b.b, t)}; }

// ---- shader context: lets user shaders ask for the camera, the time and the picture drawn so far ------------------------
struct ShaderCtx {
    Scene* s = nullptr;
    V3 right, up, fwd, eye;
    double tanH = 1, aspect = 1;
    bool ortho = false;
    const std::vector<uint32_t>* snap = nullptr;
    int w = 0, h = 0;
} g_ctx;

void beginShaderContext(Scene& s, const M4& view) {
    g_ctx.s = &s;
    g_ctx.right = V3(view.at(0, 0), view.at(0, 1), view.at(0, 2));
    g_ctx.up = V3(view.at(1, 0), view.at(1, 1), view.at(1, 2));
    g_ctx.fwd = V3(-view.at(2, 0), -view.at(2, 1), -view.at(2, 2));
    g_ctx.eye = s.eye;
    g_ctx.tanH = std::tan(s.fov * M_PI / 360.0);
    g_ctx.aspect = static_cast<double>(s.w) / s.h;
    g_ctx.ortho = s.orthographic;
    g_ctx.snap = nullptr;
    g_ctx.w = s.w; g_ctx.h = s.h;
}
V3 rayDir(double u, double v) {
    if (g_ctx.ortho) return g_ctx.fwd;
    double cx = (2 * u - 1) * g_ctx.aspect * g_ctx.tanH, cy = (1 - 2 * v) * g_ctx.tanH;
    return norm(g_ctx.right * cx + g_ctx.up * cy + g_ctx.fwd);
}

// ---- sky ------------------------------------------------------------------------------------------------------------------
Col3 sampleFace(int64_t id, double u, double v) {
    auto it = g_tex.find(id);
    if (it == g_tex.end()) return {0, 0, 0};
    Texel t = sampleTex(*it->second, std::clamp(u, 0.001, 0.999), std::clamp(v, 0.001, 0.999));
    return {t.r, t.g, t.b};
}

Col3 skyColor(Scene& s, V3 d) {
    const Sky& k = s.sky;
    if (k.mode == 1) {
        double ax = std::fabs(d.x), ay = std::fabs(d.y), az = std::fabs(d.z), sc, tc, ma;
        int f;
        if (ax >= ay && ax >= az) { ma = ax; if (d.x > 0) { f = 0; sc = -d.z; tc = d.y; } else { f = 1; sc = d.z; tc = d.y; } }
        else if (ay >= az) { ma = ay; if (d.y > 0) { f = 2; sc = d.x; tc = -d.z; } else { f = 3; sc = d.x; tc = d.z; } }
        else { ma = az; if (d.z < 0) { f = 4; sc = -d.x; tc = d.y; } else { f = 5; sc = d.x; tc = d.y; } }
        Col3 c = sampleFace(k.faces[f], (sc / ma + 1) / 2, (tc / ma + 1) / 2);
        return {c.r * k.brightness, c.g * k.brightness, c.b * k.brightness};
    }
    if (k.mode == 2) {
        double u = 0.5 + std::atan2(d.x, -d.z) / (2 * M_PI), v = 0.5 + std::asin(std::clamp(d.y, -1.0, 1.0)) / M_PI;
        Col3 c = sampleFace(k.pano, u, v);
        return {c.r * k.brightness, c.g * k.brightness, c.b * k.brightness};
    }
    // procedural: gradient, sun and clouds
    Col3 top = unpack(k.top), hor = unpack(k.horizon), gnd = unpack(k.ground), sun = unpack(k.sunCol);
    Col3 c = d.y >= 0 ? mixCol3(hor, top, std::pow(d.y, 0.55)) : mixCol3(hor, gnd, std::pow(-d.y, 0.4));
    V3 sd = norm(s.lightDir * -1);
    double cs = dot(d, sd);
    if (cs > 0) {
        double disc = smooth01(std::cos(k.sunSize * M_PI / 180), std::cos(k.sunSize * 0.8 * M_PI / 180), cs) * 4.0;
        double glow = std::pow(cs, 90) * 0.7 + std::pow(cs, 7) * 0.18;
        c = {c.r + sun.r * (disc + glow), c.g + sun.g * (disc + glow), c.b + sun.b * (disc + glow)};
    }
    if (k.clouds > 0 && d.y > 0.015) {
        double inv = 1.0 / (d.y + 0.12);
        double px = d.x * inv * 2.2 + s.time * k.cloudSpeed, pz = d.z * inv * 2.2;
        double n = fbm3(px, pz, 0.7, 5, static_cast<int>(k.seed)) * 0.5 + 0.5;
        double cl = smooth01(1.0 - k.clouds, 1.0 - k.clouds + 0.28, n) * std::clamp(d.y * 5, 0.0, 1.0);
        double shade = 0.78 + 0.22 * std::clamp(dot(V3(0, 1, 0), sd), 0.0, 1.0) + 0.15 * (1 - n);
        Col3 cc = {std::min(1.0, 0.96 * shade + sun.r * 0.08 * std::max(cs, 0.0)), std::min(1.0, 0.97 * shade + sun.g * 0.08 * std::max(cs, 0.0)), std::min(1.0, 1.0 * shade)};
        c = mixCol3(c, cc, cl);
    }
    return {c.r * k.brightness, c.g * k.brightness, c.b * k.brightness};
}

// Called after the opaque objects: only the pixels that nothing covers get the sky.
void paintSky(Scene& s, int W, int H, int ss) {
    if (s.skyShader) {
        int bs = std::max(1, s.shaderScale) * ss;
        for (int y0 = 0; y0 < H; y0 += bs)
            for (int x0 = 0; x0 < W; x0 += bs) {
                int cy = std::min(H - 1, y0 + bs / 2), cx = std::min(W - 1, x0 + bs / 2);
                if (s.depth[static_cast<size_t>(cy) * static_cast<size_t>(W) + static_cast<size_t>(cx)] < 1.999f) continue;   // hidden behind geometry
                int64_t c = s.skyShader((x0 + bs * 0.5) / W, (y0 + bs * 0.5) / H);
                if (c < 0) continue;
                uint32_t px = packRGB(((c >> 16) & 255) / 255.0, ((c >> 8) & 255) / 255.0, (c & 255) / 255.0);
                for (int y = y0; y < std::min(H, y0 + bs); ++y)
                    for (int x = x0; x < std::min(W, x0 + bs); ++x) {
                        size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
                        if (s.depth[i] >= 1.999f) s.color[i] = px;
                    }
            }
        return;
    }
    if (s.sky.mode == 0) return;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
            if (s.depth[i] < 1.999f) continue;   // covered by geometry: no need to compute the sky there
            Col3 c = skyColor(s, rayDir((x + 0.5) / W, (y + 0.5) / H));
            s.color[i] = packRGB(c.r, c.g, c.b);
        }
}

// ---- particles -----------------------------------------------------------------------------------------------------------------
double frand3(Scene& s) { s.rng ^= s.rng << 13; s.rng ^= s.rng >> 17; s.rng ^= s.rng << 5; return static_cast<double>(s.rng & 0xFFFFFF) / 16777216.0; }

V3 randomCone(Scene& s, V3 dir, double spreadDeg) {
    dir = norm(dir);
    V3 a = std::fabs(dir.y) < 0.99 ? V3(0, 1, 0) : V3(1, 0, 0);
    V3 t = norm(cross(dir, a)), b = cross(dir, t);
    double ang = spreadDeg * M_PI / 180 * std::sqrt(frand3(s)), rot = frand3(s) * 2 * M_PI;
    return norm(dir * std::cos(ang) + (t * std::cos(rot) + b * std::sin(rot)) * std::sin(ang));
}

void spawnParticle(Scene& s, V3 pos, V3 dir, double spread, double speed, double life, double size, int64_t c1, int64_t c2) {
    if (s.particles.size() >= 30000) return;
    Particle3 p;
    p.p = pos;
    p.v = (spread >= 180 ? randomCone(s, dir, 180) : randomCone(s, dir, spread)) * (speed * (0.55 + 0.45 * frand3(s)));
    p.life = p.max = life * (0.65 + 0.35 * frand3(s));
    p.size = size * (0.7 + 0.6 * frand3(s));
    p.grav = s.partGrav; p.c1 = c1; p.c2 = c2;
    s.particles.push_back(p);
}

void stepParticles(Scene& s, double dt) {
    for (auto& kv : s.emitters) {
        Emitter& e = kv.second;
        if (e.follow) { auto it = s.objects.find(e.follow); if (it != s.objects.end()) e.pos = it->second->pos; }
        if (!e.on) continue;
        e.acc += e.rate * dt;
        while (e.acc >= 1) { e.acc -= 1; spawnParticle(s, e.pos, e.dir, e.spread, e.speed, e.life, e.size, e.c1, e.c2); s.particles.back().grav = e.grav; }
    }
    for (size_t i = 0; i < s.particles.size();) {
        Particle3& p = s.particles[i];
        p.life -= dt;
        if (p.life <= 0) { p = s.particles.back(); s.particles.pop_back(); continue; }
        p.v.y += p.grav * dt;
        p.p = p.p + p.v * dt;
        ++i;
    }
}

void drawParticles(Scene& s, const M4& vp, int W, int H) {
    if (s.particles.empty()) return;
    double fy = vp.at(1, 1) * 0.5 * H;   // pixels per world unit at distance 1 (perspective)
    for (const Particle3& p : s.particles) {
        V4 c = mul(vp, p.p);
        if (c.w <= s.nearP) continue;
        double nx = c.x / c.w, ny = c.y / c.w, nz = c.z / c.w;
        if (nz < -1 || nz > 1) continue;
        double sx = (nx * 0.5 + 0.5) * W, sy = (1 - (ny * 0.5 + 0.5)) * H;
        double rad = s.orthographic ? p.size * H / (2 * s.orthoH) : p.size * fy / c.w;
        if (rad < 0.6) rad = 0.6;
        double k = p.life / p.max;
        Col3 a = unpack(p.c1), b = p.c2 >= 0 ? unpack(p.c2) : a;
        Col3 col = mixCol3(a, b, 1 - k);
        double alpha = std::min(1.0, k * 2.0);
        int x0 = std::max(0, static_cast<int>(sx - rad)), x1 = std::min(W - 1, static_cast<int>(sx + rad));
        int y0 = std::max(0, static_cast<int>(sy - rad)), y1 = std::min(H - 1, static_cast<int>(sy + rad));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                double dx = (x + 0.5 - sx) / rad, dy = (y + 0.5 - sy) / rad, d2 = dx * dx + dy * dy;
                if (d2 >= 1) continue;
                size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
                if (nz >= s.depth[i]) continue;
                double f = (1 - d2) * (1 - d2) * alpha;
                uint32_t dst = s.color[i];
                double dr = ((dst >> 16) & 0xFF) / 255.0, dg = ((dst >> 8) & 0xFF) / 255.0, db = (dst & 0xFF) / 255.0;
                if (s.partAdditive) s.color[i] = packRGB(dr + col.r * f, dg + col.g * f, db + col.b * f);
                else s.color[i] = packRGB(dr + (col.r - dr) * f, dg + (col.g - dg) * f, db + (col.b - db) * f);
            }
    }
}

// ---- post-processing -----------------------------------------------------------------------------------------------------------
void boxBlur(std::vector<float>& a, int w, int h, int r, int passes) {
    if (r < 1) return;
    std::vector<float> tmp(a.size());
    for (int ps = 0; ps < passes; ++ps) {
        for (int y = 0; y < h; ++y) {   // horizontal
            const float* in = &a[static_cast<size_t>(y) * static_cast<size_t>(w)];
            float* out = &tmp[static_cast<size_t>(y) * static_cast<size_t>(w)];
            double sum = 0;
            for (int x = -r; x <= r; ++x) sum += in[std::clamp(x, 0, w - 1)];
            for (int x = 0; x < w; ++x) {
                out[x] = static_cast<float>(sum / (2 * r + 1));
                sum += in[std::min(w - 1, x + r + 1)] - in[std::max(0, x - r)];
            }
        }
        for (int x = 0; x < w; ++x) {   // vertical
            double sum = 0;
            for (int y = -r; y <= r; ++y) sum += tmp[static_cast<size_t>(std::clamp(y, 0, h - 1)) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            for (int y = 0; y < h; ++y) {
                a[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = static_cast<float>(sum / (2 * r + 1));
                sum += tmp[static_cast<size_t>(std::min(h - 1, y + r + 1)) * static_cast<size_t>(w) + static_cast<size_t>(x)] - tmp[static_cast<size_t>(std::max(0, y - r)) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            }
        }
    }
}

double viewDepthOf(const Scene& s, float z) {
    if (z >= 1.999f) return s.farP;
    if (s.orthographic) return s.nearP + (z * 0.5 + 0.5) * (s.farP - s.nearP);
    double n = s.nearP, f = s.farP;
    return 2 * n * f / ((f + n) - static_cast<double>(z) * (f - n));
}

void postProcess(Scene& s, const M4& vp) {
    const PostFx& P = s.post;
    if (!P.any() && !s.postShader && !s.screenShader) return;
    const int w = s.w, h = s.h;
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (s.color.size() != n) return;
    if (P.any()) {
        std::vector<float> R(n), G(n), B(n);
        for (size_t i = 0; i < n; ++i) { uint32_t p = s.color[i]; R[i] = ((p >> 16) & 255) / 255.0f; G[i] = ((p >> 8) & 255) / 255.0f; B[i] = (p & 255) / 255.0f; }
        auto lum = [&](size_t i) { return 0.2126f * R[i] + 0.7152f * G[i] + 0.0722f * B[i]; };

        if (P.rays) {   // volumetric light: radial blur of the lit sky towards the sun
            V3 sunDir = norm(s.lightDir * -1);
            V4 sp = mul(vp, s.eye + sunDir * 1000.0);
            if (sp.w > 0.01) {
                double sx = (sp.x / sp.w * 0.5 + 0.5) * w, sy = (1 - (sp.y / sp.w * 0.5 + 0.5)) * h;
                std::vector<float> mask(n);
                double sigma = 0.07 * h;
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x) {
                        size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                        bool bg = s.depth[i] >= 1.999f;
                        double d2 = ((x - sx) * (x - sx) + (y - sy) * (y - sy)) / (sigma * sigma);
                        double v = bg ? std::pow(std::max(0.0f, lum(i) - 0.55f) * 2.2, 2.0) + std::exp(-d2) * 0.8 : 0.0;
                        mask[i] = static_cast<float>(v);
                    }
                Col3 sc = unpack(s.lightColor);
                std::vector<float> add(n, 0.f);
                const int N = 36;
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x) {
                        double dx = (sx - x) / N * 0.9, dy = (sy - y) / N * 0.9, px = x, py = y, acc = 0, wgt = 1;
                        for (int k = 0; k < N; ++k) {
                            px += dx; py += dy;
                            int ix = static_cast<int>(px), iy = static_cast<int>(py);
                            if (ix < 0 || iy < 0 || ix >= w || iy >= h) break;
                            acc += mask[static_cast<size_t>(iy) * static_cast<size_t>(w) + static_cast<size_t>(ix)] * wgt;
                            wgt *= P.raysDecay;
                        }
                        add[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = static_cast<float>(acc / N * P.raysStr * 1.8);
                    }
                for (size_t i = 0; i < n; ++i) { R[i] += add[i] * static_cast<float>(sc.r); G[i] += add[i] * static_cast<float>(sc.g); B[i] += add[i] * static_cast<float>(sc.b); }
            }
        }
        if (P.bloom) {
            std::vector<float> br(n), bg(n), bb(n);
            for (size_t i = 0; i < n; ++i) {
                float l = lum(i), k = l > P.bloomThr ? (l - static_cast<float>(P.bloomThr)) / std::max(l, 0.001f) : 0.f;
                br[i] = R[i] * k; bg[i] = G[i] * k; bb[i] = B[i] * k;
            }
            int r = std::max(2, h / 55);
            boxBlur(br, w, h, r, 3); boxBlur(bg, w, h, r, 3); boxBlur(bb, w, h, r, 3);
            float st = static_cast<float>(P.bloomStr) * 2.2f;
            for (size_t i = 0; i < n; ++i) { R[i] += br[i] * st; G[i] += bg[i] * st; B[i] += bb[i] * st; }
        }
        if (P.blur) { boxBlur(R, w, h, P.blurR, 2); boxBlur(G, w, h, P.blurR, 2); boxBlur(B, w, h, P.blurR, 2); }
        if (P.chroma) {
            std::vector<float> R2 = R, B2 = B;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    double off = P.chromaAmt * (x - w / 2.0) / (w / 2.0);
                    int xr = std::clamp(static_cast<int>(x + off), 0, w - 1), xb = std::clamp(static_cast<int>(x - off), 0, w - 1);
                    size_t i = static_cast<size_t>(y) * static_cast<size_t>(w);
                    R[i + static_cast<size_t>(x)] = R2[i + static_cast<size_t>(xr)];
                    B[i + static_cast<size_t>(x)] = B2[i + static_cast<size_t>(xb)];
                }
        }
        if (P.tonemap) for (size_t i = 0; i < n; ++i) {
            float e = static_cast<float>(P.exposure);
            R[i] = 1 - std::exp(-R[i] * e); G[i] = 1 - std::exp(-G[i] * e); B[i] = 1 - std::exp(-B[i] * e);
        }
        if (P.grade) for (size_t i = 0; i < n; ++i) {
            float c = static_cast<float>(P.contrast), sa = static_cast<float>(P.sat), br = static_cast<float>(P.bright), l = lum(i);
            float r = l + (R[i] - l) * sa, g = l + (G[i] - l) * sa, b = l + (B[i] - l) * sa;
            R[i] = (r - 0.5f) * c + 0.5f + br; G[i] = (g - 0.5f) * c + 0.5f + br; B[i] = (b - 0.5f) * c + 0.5f + br;
        }
        if (P.tint) {
            Col3 t = unpack(P.tintCol);
            float a = static_cast<float>(P.tintAmt);
            for (size_t i = 0; i < n; ++i) { R[i] = R[i] * (1 - a) + R[i] * static_cast<float>(t.r) * a * 1.4f; G[i] = G[i] * (1 - a) + G[i] * static_cast<float>(t.g) * a * 1.4f; B[i] = B[i] * (1 - a) + B[i] * static_cast<float>(t.b) * a * 1.4f; }
        }
        if (P.vignette) for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                double dx = (x + 0.5) / w * 2 - 1, dy = (y + 0.5) / h * 2 - 1;
                float k = static_cast<float>(1.0 - P.vigStr * std::pow(std::min(1.0, (dx * dx + dy * dy) / 2.0), 1.2) * 1.6);
                size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                R[i] *= k; G[i] *= k; B[i] *= k;
            }
        if (P.scan) for (int y = 0; y < h; ++y) {
            float k = (y & 1) ? 1.0f - static_cast<float>(P.scanStr) : 1.0f;
            for (int x = 0; x < w; ++x) { size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x); R[i] *= k; G[i] *= k; B[i] *= k; }
        }
        if (P.grain) {
            uint32_t st = static_cast<uint32_t>(s.time * 1000) * 2654435761u + 7u;
            for (size_t i = 0; i < n; ++i) {
                st = st * 1664525u + 1013904223u;
                float g = (static_cast<float>((st >> 8) & 0xFFFF) / 65535.f - 0.5f) * static_cast<float>(P.grainStr) * 2;
                R[i] += g; G[i] += g; B[i] += g;
            }
        }
        if (P.outline) {
            Col3 oc = unpack(P.outlineCol);
            std::vector<uint8_t> edge(n, 0);
            int t = std::max(1, P.outlineW);
            for (int y = 0; y < h - t; ++y)
                for (int x = 0; x < w - t; ++x) {
                    size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x), r = i + static_cast<size_t>(t), d = i + static_cast<size_t>(t) * static_cast<size_t>(w);
                    bool e = s.idbuf[i] != s.idbuf[r] || s.idbuf[i] != s.idbuf[d];
                    if (!e) { double z0 = viewDepthOf(s, s.depth[i]), z1 = viewDepthOf(s, s.depth[r]), z2 = viewDepthOf(s, s.depth[d]); e = std::fabs(z0 - z1) > 0.12 * z0 || std::fabs(z0 - z2) > 0.12 * z0; }
                    if (e) edge[i] = 1;
                }
            float a = static_cast<float>(std::clamp(P.outlineStr, 0.0, 1.0));
            for (size_t i = 0; i < n; ++i) if (edge[i]) { R[i] += (static_cast<float>(oc.r) - R[i]) * a; G[i] += (static_cast<float>(oc.g) - G[i]) * a; B[i] += (static_cast<float>(oc.b) - B[i]) * a; }
        }
        for (size_t i = 0; i < n; ++i) s.color[i] = packRGB(R[i], G[i], B[i]);
        if (P.pixelate) {
            int bs = std::max(2, P.pixSize);
            std::vector<uint32_t> out(n);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    int cx = std::min(w - 1, (x / bs) * bs + bs / 2), cy = std::min(h - 1, (y / bs) * bs + bs / 2);
                    out[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = s.color[static_cast<size_t>(cy) * static_cast<size_t>(w) + static_cast<size_t>(cx)];
                }
            s.color.swap(out);
        }
    }
    if (s.postShader) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                int64_t in = s.color[i] & 0xFFFFFF;
                double d = s.depth[i] >= 1.999f ? 1.0 : s.depth[i] * 0.5 + 0.5;
                int64_t c = s.postShader(in, (x + 0.5) / w, (y + 0.5) / h, d);
                if (c >= 0) s.color[i] = 0xFF000000u | static_cast<uint32_t>(c & 0xFFFFFF);
            }
    }
    if (s.screenShader) {
        std::vector<uint32_t> snap = s.color;
        g_ctx.snap = &snap;
        int bs = std::max(1, s.shaderScale);
        for (int y0 = 0; y0 < h; y0 += bs)
            for (int x0 = 0; x0 < w; x0 += bs) {
                int64_t c = s.screenShader((x0 + bs * 0.5) / w, (y0 + bs * 0.5) / h);
                if (c < 0) continue;
                uint32_t px = 0xFF000000u | static_cast<uint32_t>(c & 0xFFFFFF);
                for (int y = y0; y < std::min(h, y0 + bs); ++y)
                    for (int x = x0; x < std::min(w, x0 + bs); ++x) s.color[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = px;
            }
        g_ctx.snap = nullptr;
    }
}

// ---- terrain -------------------------------------------------------------------------------------------------------------------------
struct Terrain {
    int cols = 0, rows = 0;            // vertices
    double sx = 1, sz = 1;             // size in world units
    std::vector<double> h;             // heights in world units
    int64_t cLow = 0x2F6FB0, cSand = 0xD8C48A, cGrass = 0x4F9A3E, cRock = 0x7A7468, cSnow = 0xF4F6FA;
    double water = 0.0, snowLine = 0.8, rockSlope = 0.62;   // snowLine = share of the highest point
};
std::map<int64_t, Terrain> g_terrain;

void terrainRebuild(Object& o, Terrain& t) {
    Mesh& m = *o.mesh;
    m.verts.resize(static_cast<size_t>(t.cols) * static_cast<size_t>(t.rows));
    double hmax = 1e-9, hmin = 1e9;
    for (double v : t.h) { hmax = std::max(hmax, v); hmin = std::min(hmin, v); }
    for (int j = 0; j < t.rows; ++j)
        for (int i = 0; i < t.cols; ++i) {
            Vertex& v = m.verts[static_cast<size_t>(j) * static_cast<size_t>(t.cols) + static_cast<size_t>(i)];
            v.p = V3((static_cast<double>(i) / (t.cols - 1) - 0.5) * t.sx, t.h[static_cast<size_t>(j) * static_cast<size_t>(t.cols) + static_cast<size_t>(i)], (static_cast<double>(j) / (t.rows - 1) - 0.5) * t.sz);
            v.u = static_cast<double>(i) / (t.cols - 1); v.v = 1.0 - static_cast<double>(j) / (t.rows - 1);
        }
    if (m.tris.empty())
        for (int j = 0; j + 1 < t.rows; ++j)
            for (int i = 0; i + 1 < t.cols; ++i) {
                int a = j * t.cols + i, b = a + 1, c = a + t.cols, d = c + 1;
                m.tris.insert(m.tris.end(), {a, c, b, b, c, d});
            }
    computeNormals(m);
    Col3 low = unpack(t.cLow), sand = unpack(t.cSand), grass = unpack(t.cGrass), rock = unpack(t.cRock), snow = unpack(t.cSnow);
    for (auto& v : m.verts) {
        double hh = v.p.y, rel = (hh - hmin) / std::max(hmax - hmin, 1e-9);
        Col3 c;
        if (hh < t.water) c = low;
        else if (hh < t.water + 0.04 * (hmax - hmin) + 0.15) c = sand;
        else c = mixCol3(grass, rock, smooth01(0.45, 0.75, rel) * 0.6);
        double slope = 1.0 - std::clamp(v.n.y, 0.0, 1.0);
        c = mixCol3(c, rock, smooth01(t.rockSlope * 0.35, t.rockSlope * 0.75, slope) * (hh < t.water ? 0.0 : 1.0));
        if (rel > t.snowLine) c = mixCol3(c, snow, smooth01(t.snowLine, std::min(1.0, t.snowLine + 0.1), rel) * (1.0 - smooth01(0.4, 0.7, slope)));
        double speck = 0.93 + 0.07 * perlin3(v.p.x * 1.7, v.p.z * 1.7, 0.3, 77);
        v.col = V3(c.r * speck, c.g * speck, c.b * speck);
    }
    m.hasCol = true;
    m.boundsOk = false;
}

double terrainHeightAt(const Object& o, const Terrain& t, double wx, double wz) {
    double lx = (wx - o.pos.x) / (o.scale.x == 0 ? 1 : o.scale.x), lz = (wz - o.pos.z) / (o.scale.z == 0 ? 1 : o.scale.z);
    double fx = (lx / t.sx + 0.5) * (t.cols - 1), fz = (lz / t.sz + 0.5) * (t.rows - 1);
    if (fx < 0 || fz < 0 || fx > t.cols - 1 || fz > t.rows - 1) return o.pos.y;
    int i = std::min(static_cast<int>(fx), t.cols - 2), j = std::min(static_cast<int>(fz), t.rows - 2);
    double ax = fx - i, az = fz - j;
    auto H = [&](int ii, int jj) { return t.h[static_cast<size_t>(jj) * static_cast<size_t>(t.cols) + static_cast<size_t>(ii)]; };
    double hh = (H(i, j) * (1 - ax) + H(i + 1, j) * ax) * (1 - az) + (H(i, j + 1) * (1 - ax) + H(i + 1, j + 1) * ax) * az;
    return o.pos.y + hh * o.scale.y;
}
