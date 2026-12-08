// std/game2d — a small 2D game engine: sprites, simple physics, tilemaps, camera, particles, ray casts.
//
//   #add gui; #add game2d;
//   window("Game", 800, 500);  canvas(0, 0, 800, 500);
//   game_start(800, 500);  game_gravity(0.0, 900.0);
//   let hero  = sprite_box(100.0, 100.0, 32.0, 48.0, 0xFFC93C);  sprite_dynamic(hero, true);
//   let floor = sprite_box(400.0, 470.0, 800.0, 40.0, 0x44AA55);  sprite_static(floor, true);
//   on_frame(frame);  gui_run();
//   fn frame(f64 dt) { game_step(dt); game_draw(); }
//
// Bodies: static (never moves), dynamic (gravity + collisions, pushed by others), kinematic (the default: moves by its own
// velocity, is not pushed). Shapes: box and circle (boxes are axis aligned, "angle" is only visual).
// Everything uses world coordinates with y pointing down, in pixels and seconds; the camera shows part of the world.

#include "std/common/cxi_util.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

extern "C" {
void cxi_gui_fill_color(int64_t c);
void cxi_gui_fill_rect(double x, double y, double w, double h);
void cxi_gui_fill_circle(double x, double y, double r);
void cxi_gui_fill_polygon(CxF64List pts);
void cxi_gui_draw_text_centered(CxiStr* t, double x, double y);
void cxi_gui_draw_image_ex(CxiStr* path, double cx, double cy, double w, double h, double angle, double alpha);
void cxi_gui_draw_image_part(CxiStr* path, double sx, double sy, double sw, double sh, double dx, double dy, double dw, double dh);
void cxi_gui_line_width(double v);
void cxi_gui_stroke_color(int64_t c);
void cxi_gui_rect(double x, double y, double w, double h);
void cxi_gui_circle(double x, double y, double r);
int64_t cxi_gui_canvas_width();
int64_t cxi_gui_canvas_height();
}

namespace {

enum Body { KINEMATIC = 0, STATIC = 1, DYNAMIC = 2 };

struct Sprite {
    bool alive = true, circle = false, solid = true, sensor = false, visible = true, onGround = false, onWall = false, onCeiling = false;
    int body = KINEMATIC, layer = 0;
    double x = 0, y = 0, w = 10, h = 10;           // centre, full size (a circle: w = diameter)
    double vx = 0, vy = 0, angle = 0, spin = 0;
    double mass = 1, bounce = 0, friction = 0.2, gravityScale = 1, drag = 0, alpha = 1;
    int64_t color = 0xFFFFFF, outline = -1;
    std::string tag, image, label;
    int sheetW = 0, sheetH = 0, sheetCols = 0, frame = 0, animFirst = 0, animLast = 0;
    double animFps = 0, animT = 0, lifeLeft = -1;
};

struct Particle { double x, y, vx, vy, life, max, size; int64_t color; double grav; bool shrink; };
struct Event { int64_t a, b; double nx, ny; };

struct World {
    std::vector<Sprite> sprites;     // id = index + 1
    std::vector<Event> events;
    std::set<std::pair<int64_t, int64_t>> eventKeys;
    std::vector<Particle> particles;
    double gx = 0, gy = 0, ww = 800, wh = 500, time = 0, timeScale = 1;
    bool bounds = false, paused = false, debug = false, clamp = false;
    int64_t bg = 0x101820;
    bool clearBg = true;
    // camera
    double camX = 400, camY = 250, zoom = 1, followId = 0, followSmooth = 0.15, shake = 0, shakeT = 0, shakeX = 0, shakeY = 0;
    bool camAuto = true;   // until cam_pos / cam_follow is used the view starts at the world's top-left corner
    // tiles
    int cols = 0, rows = 0;
    double tile = 32;
    std::vector<uint8_t> tiles;
    int64_t tileColor[256];
    bool tileSolid[256];
    double rayX = 0, rayY = 0;
    uint32_t rng = 2463534242u;
    World() { for (int i = 0; i < 256; ++i) { tileColor[i] = 0x5A6B7C; tileSolid[i] = i != 0; } }
} W;

double frand() { W.rng ^= W.rng << 13; W.rng ^= W.rng >> 17; W.rng ^= W.rng << 5; return static_cast<double>(W.rng & 0xFFFFFF) / 16777216.0; }

Sprite* S(int64_t id) {
    if (id < 1 || id > static_cast<int64_t>(W.sprites.size())) return nullptr;
    Sprite& s = W.sprites[static_cast<size_t>(id - 1)];
    return s.alive ? &s : nullptr;
}
#define NEED(id) Sprite* s = S(id); if (!s) { cxi_raise_cstr(("invalid sprite id " + std::to_string(id)).c_str()); return; }
#define NEEDR(id, ret) Sprite* s = S(id); if (!s) { cxi_raise_cstr(("invalid sprite id " + std::to_string(id)).c_str()); return ret; }

int64_t add(Sprite s) { W.sprites.push_back(s); return static_cast<int64_t>(W.sprites.size()); }

double invMass(const Sprite& s) { return s.body == DYNAMIC ? 1.0 / std::max(s.mass, 0.0001) : 0.0; }

int tileAt(int cx, int cy) {
    if (cx < 0 || cy < 0 || cx >= W.cols || cy >= W.rows) return 0;
    return W.tiles[static_cast<size_t>(cy * W.cols + cx)];
}
bool solidTile(int cx, int cy) { return W.tileSolid[tileAt(cx, cy)]; }

// ---- collision of two sprites: returns false when apart; n points from a to b ----------------------------------
bool manifold(const Sprite& a, const Sprite& b, double& nx, double& ny, double& pen) {
    if (!a.circle && !b.circle) {
        double dx = b.x - a.x, dy = b.y - a.y;
        double px = (a.w + b.w) / 2 - std::fabs(dx), py = (a.h + b.h) / 2 - std::fabs(dy);
        if (px <= 0 || py <= 0) return false;
        if (px < py) { nx = dx < 0 ? -1 : 1; ny = 0; pen = px; } else { nx = 0; ny = dy < 0 ? -1 : 1; pen = py; }
        return true;
    }
    if (a.circle && b.circle) {
        double dx = b.x - a.x, dy = b.y - a.y, d = std::sqrt(dx * dx + dy * dy), r = (a.w + b.w) / 2;
        if (d >= r) return false;
        if (d > 1e-9) { nx = dx / d; ny = dy / d; } else { nx = 0; ny = 1; }
        pen = r - d;
        return true;
    }
    const Sprite& c = a.circle ? a : b;
    const Sprite& r = a.circle ? b : a;
    double cx = std::clamp(c.x, r.x - r.w / 2, r.x + r.w / 2), cy = std::clamp(c.y, r.y - r.h / 2, r.y + r.h / 2);
    double dx = cx - c.x, dy = cy - c.y, d = std::sqrt(dx * dx + dy * dy), rad = c.w / 2;
    double mx, my;   // normal from circle to box
    if (d > 1e-9) {
        if (d >= rad) return false;
        mx = dx / d; my = dy / d; pen = rad - d;
    } else {   // centre inside the box: push out along the shortest way
        double l = c.x - (r.x - r.w / 2), rt = (r.x + r.w / 2) - c.x, t = c.y - (r.y - r.h / 2), bt = (r.y + r.h / 2) - c.y;
        double m = std::min(std::min(l, rt), std::min(t, bt));
        if (m == l) { mx = 1; my = 0; } else if (m == rt) { mx = -1; my = 0; } else if (m == t) { mx = 0; my = 1; } else { mx = 0; my = -1; }
        pen = m + rad;
    }
    if (a.circle) { nx = mx; ny = my; } else { nx = -mx; ny = -my; }
    return true;
}

void resolvePair(int64_t ia, int64_t ib, bool record) {
    Sprite& a = W.sprites[static_cast<size_t>(ia - 1)];
    Sprite& b = W.sprites[static_cast<size_t>(ib - 1)];
    double nx, ny, pen;
    if (!manifold(a, b, nx, ny, pen)) return;
    if (record && W.eventKeys.insert({ia, ib}).second) W.events.push_back({ia, ib, nx, ny});
    if (a.sensor || b.sensor) return;
    double wa = invMass(a), wb = invMass(b), sum = wa + wb;
    if (sum <= 0) return;
    double corr = std::max(pen - 0.01, 0.0) / sum * 0.85;
    a.x -= nx * corr * wa; a.y -= ny * corr * wa;
    b.x += nx * corr * wb; b.y += ny * corr * wb;
    double rvx = b.vx - a.vx, rvy = b.vy - a.vy, vn = rvx * nx + rvy * ny;
    if (vn < 0) {
        double e = std::max(a.bounce, b.bounce);
        if (-vn < 40) e = 0;   // resting contact must not jitter
        double j = -(1 + e) * vn / sum;
        a.vx -= j * wa * nx; a.vy -= j * wa * ny;
        b.vx += j * wb * nx; b.vy += j * wb * ny;
        rvx = b.vx - a.vx; rvy = b.vy - a.vy;
        double tx = rvx - (rvx * nx + rvy * ny) * nx, ty = rvy - (rvx * nx + rvy * ny) * ny, tl = std::sqrt(tx * tx + ty * ty);
        if (tl > 1e-9) {
            tx /= tl; ty /= tl;
            double jt = -(rvx * tx + rvy * ty) / sum, mu = std::sqrt(a.friction * b.friction);
            jt = std::clamp(jt, -j * mu, j * mu);
            a.vx -= jt * wa * tx; a.vy -= jt * wa * ty;
            b.vx += jt * wb * tx; b.vy += jt * wb * ty;
        }
    }
    if (ny > 0.6) { if (a.body == DYNAMIC) a.onGround = true; if (b.body == DYNAMIC) b.onCeiling = true; }
    else if (ny < -0.6) { if (b.body == DYNAMIC) b.onGround = true; if (a.body == DYNAMIC) a.onCeiling = true; }
    else { if (a.body == DYNAMIC) a.onWall = true; if (b.body == DYNAMIC) b.onWall = true; }
}

// ---- movement against the tile map -----------------------------------------------------------------------------
void moveAxisTiles(Sprite& s, bool xAxis, double d) {
    if (xAxis) s.x += d; else s.y += d;
    if (W.cols == 0) return;
    double hw = s.w / 2, hh = (s.circle ? s.w : s.h) / 2, T = W.tile;
    int x0 = static_cast<int>(std::floor((s.x - hw) / T)), x1 = static_cast<int>(std::floor((s.x + hw - 1e-6) / T));
    int y0 = static_cast<int>(std::floor((s.y - hh) / T)), y1 = static_cast<int>(std::floor((s.y + hh - 1e-6) / T));
    for (int cy = y0; cy <= y1; ++cy)
        for (int cx = x0; cx <= x1; ++cx) {
            if (!solidTile(cx, cy)) continue;
            double tl = cx * T, tr = tl + T, tt = cy * T, tb = tt + T;
            if (xAxis) {
                if (d > 0 || (d == 0 && s.x < (tl + tr) / 2)) s.x = tl - hw; else s.x = tr + hw;
                if (s.vx * (d >= 0 ? 1 : -1) > 0) s.vx = -s.vx * s.bounce;
                s.onWall = true;
            } else {
                if (d > 0 || (d == 0 && s.y < (tt + tb) / 2)) { s.y = tt - hh; s.onGround = true; } else { s.y = tb + hh; s.onCeiling = true; }
                s.vy = (s.vy * (d >= 0 ? 1 : -1) > 0) ? -s.vy * (std::fabs(s.vy) > 60 ? s.bounce : 0) : s.vy;
            }
            x0 = static_cast<int>(std::floor((s.x - hw) / T)); x1 = static_cast<int>(std::floor((s.x + hw - 1e-6) / T));
            y0 = static_cast<int>(std::floor((s.y - hh) / T)); y1 = static_cast<int>(std::floor((s.y + hh - 1e-6) / T));
        }
}

// The world rectangle and the tile map act like static bodies; they are applied after every solver sweep.
void constrain(size_t n) {
    if (W.bounds) {
    for (size_t i = 0; i < n; ++i) {
        Sprite& s = W.sprites[i];
        if (!s.alive || s.body != DYNAMIC) continue;
        double hw = s.w / 2, hh = (s.circle ? s.w : s.h) / 2;
        if (s.x < hw) { s.x = hw; if (s.vx < 0) s.vx = -s.vx * s.bounce; s.onWall = true; }
        if (s.x > W.ww - hw) { s.x = W.ww - hw; if (s.vx > 0) s.vx = -s.vx * s.bounce; s.onWall = true; }
        if (s.y < hh) { s.y = hh; if (s.vy < 0) s.vy = -s.vy * s.bounce; s.onCeiling = true; }
        if (s.y > W.wh - hh) { s.y = W.wh - hh; if (s.vy > 0) s.vy = std::fabs(s.vy) > 60 ? -s.vy * s.bounce : 0; s.onGround = true; }
    }
}
    if (W.cols > 0)
        for (size_t i = 0; i < n; ++i) {
            Sprite& s = W.sprites[i];
            if (s.alive && s.body == DYNAMIC) { moveAxisTiles(s, true, 0); moveAxisTiles(s, false, 0); }
        }
}

void substep(double dt) {
    size_t n = W.sprites.size();
    for (size_t i = 0; i < n; ++i) {
        Sprite& s = W.sprites[i];
        if (!s.alive) continue;
        s.angle += s.spin * dt;
        if (s.body == STATIC) { s.vx = s.vy = 0; continue; }
        if (s.body == DYNAMIC) {
            s.vx += W.gx * s.gravityScale * dt; s.vy += W.gy * s.gravityScale * dt;
            if (s.drag > 0) { double k = std::max(0.0, 1.0 - s.drag * dt); s.vx *= k; s.vy *= k; }
            moveAxisTiles(s, true, s.vx * dt);
            moveAxisTiles(s, false, s.vy * dt);
        } else {
            s.x += s.vx * dt; s.y += s.vy * dt;
        }
    }
    // Pair list: bodies lower on the screen are solved first, so the weight of a stack is passed down in a few sweeps.
    std::vector<std::pair<size_t, size_t>> pairs;
    for (size_t i = 0; i < n; ++i) {
        Sprite& a = W.sprites[i];
        if (!a.alive || !a.solid || a.body == STATIC) continue;
        for (size_t j = 0; j < n; ++j) {
            if (j == i) continue;
            Sprite& b = W.sprites[j];
            if (!b.alive || !b.solid) continue;
            if (b.body != STATIC && j < i) continue;      // each pair once (unless the other is static)
            if (a.body == KINEMATIC && b.body != DYNAMIC) continue;   // two bodies that cannot be pushed
            double ah = a.circle ? a.w : a.h, bh = b.circle ? b.w : b.h;
            if (std::fabs(a.x - b.x) > (a.w + b.w) / 2 + 1 || std::fabs(a.y - b.y) > (ah + bh) / 2 + 1) continue;
            pairs.push_back({i, j});
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const std::pair<size_t, size_t>& p, const std::pair<size_t, size_t>& q) {
        return std::max(W.sprites[p.first].y, W.sprites[p.second].y) > std::max(W.sprites[q.first].y, W.sprites[q.second].y);
    });
    for (int iter = 0; iter < 8; ++iter)
    {
        for (auto& pr : pairs) resolvePair(static_cast<int64_t>(pr.first + 1), static_cast<int64_t>(pr.second + 1), iter == 0);
        constrain(n);
    }
    // Bodies that rest on something would otherwise tremble a little from the gravity added in every step.
    double gmag = std::hypot(W.gx, W.gy), rest = 3.0 * gmag * dt;
    for (size_t i = 0; i < n; ++i) {
        Sprite& s = W.sprites[i];
        if (s.alive && s.body == DYNAMIC && s.onGround && gmag > 0 && std::hypot(s.vx, s.vy) < rest) { s.vx = 0; s.vy = 0; }
    }
    constrain(n);
}

// ---- drawing ---------------------------------------------------------------------------------------------------
struct View { double ox, oy, z; };
View view() {
    double cw = static_cast<double>(cxi_gui_canvas_width()), ch = static_cast<double>(cxi_gui_canvas_height());
    double cx = W.camX, cy = W.camY;
    if (W.camAuto) { cx = cw / W.zoom / 2; cy = ch / W.zoom / 2; }
    if (W.clamp && W.ww > cw / W.zoom) cx = std::clamp(cx, cw / W.zoom / 2, W.ww - cw / W.zoom / 2);
    if (W.clamp && W.wh > ch / W.zoom) cy = std::clamp(cy, ch / W.zoom / 2, W.wh - ch / W.zoom / 2);
    cx += W.shakeX; cy += W.shakeY;
    return {cw / 2 - cx * W.zoom, ch / 2 - cy * W.zoom, W.zoom};
}

int64_t withAlpha(int64_t color, double opacity) {   // the gui colour: top byte = opacity, 0 means fully opaque
    int64_t a = opacity >= 0.999 ? 0 : std::max<int64_t>(1, std::llround(std::clamp(opacity, 0.0, 1.0) * 255.0));
    return (color & 0xFFFFFF) | (a << 24);
}

void drawSprite(const Sprite& s, const View& v) {
    double x = s.x * v.z + v.ox, y = s.y * v.z + v.oy, w = s.w * v.z, h = (s.circle ? s.w : s.h) * v.z;
    if (!s.image.empty()) {
        CxiStr* path = cxi_str_of(s.image);
        if (s.sheetW > 0 && s.sheetH > 0 && s.sheetCols > 0 && s.angle == 0) {
            int col = s.frame % s.sheetCols, row = s.frame / s.sheetCols;
            cxi_gui_draw_image_part(path, col * s.sheetW, row * s.sheetH, s.sheetW, s.sheetH, x - w / 2, y - h / 2, w, h);
        } else {
            cxi_gui_draw_image_ex(path, x, y, w, h, s.angle, s.alpha);
        }
    } else {
        cxi_gui_fill_color(withAlpha(s.color, s.alpha));
        if (s.circle) cxi_gui_fill_circle(x, y, w / 2);
        else if (s.angle == 0) cxi_gui_fill_rect(x - w / 2, y - h / 2, w, h);
        else {
            double c = std::cos(s.angle * M_PI / 180), sn = std::sin(s.angle * M_PI / 180), hw = w / 2, hh = h / 2;
            std::vector<double> p = {x + (-hw) * c - (-hh) * sn, y + (-hw) * sn + (-hh) * c, x + hw * c - (-hh) * sn, y + hw * sn + (-hh) * c,
                                     x + hw * c - hh * sn, y + hw * sn + hh * c, x + (-hw) * c - hh * sn, y + (-hw) * sn + hh * c};
            cxi_gui_fill_polygon(cxu::listOfFloats(p));
        }
        if (s.outline >= 0) {
            cxi_gui_stroke_color(s.outline); cxi_gui_line_width(2);
            if (s.circle) cxi_gui_circle(x, y, w / 2); else cxi_gui_rect(x - w / 2, y - h / 2, w, h);
        }
    }
    if (!s.label.empty()) { cxi_gui_fill_color(0xFFFFFF); cxi_gui_draw_text_centered(cxi_str_of(s.label), x, y); }
    if (W.debug) {
        cxi_gui_stroke_color(s.sensor ? 0x00FFFF : (s.body == STATIC ? 0xFF4040 : 0x40FF40)); cxi_gui_line_width(1);
        if (s.circle) cxi_gui_circle(x, y, w / 2); else cxi_gui_rect(x - w / 2, y - h / 2, w, h);
    }
}

}  // namespace

extern "C" {

// ---- world -------------------------------------------------------------------------------------------------------
// Starts (or restarts) a game whose world is w x h pixels; the camera shows the whole of it at first.
void cxi_g2_game_start(double w, double h) { W = World(); W.ww = w; W.wh = h; }
void cxi_g2_game_reset() { double w = W.ww, h = W.wh; W = World(); W.ww = w; W.wh = h; }
void cxi_g2_game_world(double w, double h) { W.ww = w; W.wh = h; }
double cxi_g2_game_world_width() { return W.ww; }
double cxi_g2_game_world_height() { return W.wh; }
void cxi_g2_game_gravity(double gx, double gy) { W.gx = gx; W.gy = gy; }
// With bounds on, dynamic sprites cannot leave the world rectangle.
void cxi_g2_game_bounds(cxbool on) { W.bounds = on != 0; }
void cxi_g2_game_pause(cxbool on) { W.paused = on != 0; }
cxbool cxi_g2_game_paused() { return W.paused ? 1 : 0; }
// Slow motion / fast forward: 0.5 = half speed.
void cxi_g2_game_time_scale(double k) { W.timeScale = std::max(0.0, k); }
double cxi_g2_game_time() { return W.time; }
void cxi_g2_game_background(int64_t color) { W.bg = color; W.clearBg = true; }
// Do not clear the canvas in game_draw (draw your own background first).
void cxi_g2_game_no_background() { W.clearBg = false; }
void cxi_g2_game_debug(cxbool on) { W.debug = on != 0; }
void cxi_g2_game_seed(int64_t s) { W.rng = static_cast<uint32_t>(s) * 2654435761u + 1u; }
// Advances the simulation by dt seconds (use the dt of on_frame).
void cxi_g2_game_step(double dt) {
    if (W.paused) return;
    dt = std::clamp(dt, 0.0, 0.05) * W.timeScale;
    if (dt <= 0) return;
    W.events.clear();
    W.eventKeys.clear();
    for (Sprite& s : W.sprites) { s.onGround = s.onWall = s.onCeiling = false; }
    int n = std::clamp(static_cast<int>(std::ceil(dt / (1.0 / 120.0))), 1, 8);
    for (int i = 0; i < n; ++i) substep(dt / n);
    W.time += dt;
    for (Sprite& s : W.sprites) {
        if (!s.alive) continue;
        if (s.animFps > 0 && s.animLast >= s.animFirst) {
            s.animT += dt * s.animFps;
            int len = s.animLast - s.animFirst + 1;
            s.frame = s.animFirst + static_cast<int>(std::fmod(s.animT, static_cast<double>(len)));
        }
        if (s.lifeLeft >= 0) { s.lifeLeft -= dt; if (s.lifeLeft <= 0) s.alive = false; }
    }
    for (size_t i = 0; i < W.particles.size();) {
        Particle& p = W.particles[i];
        p.life -= dt;
        if (p.life <= 0) { W.particles[i] = W.particles.back(); W.particles.pop_back(); continue; }
        p.vy += p.grav * dt; p.x += p.vx * dt; p.y += p.vy * dt;
        ++i;
    }
    // camera
    if (W.followId > 0) {
        Sprite* f = S(static_cast<int64_t>(W.followId));
        if (f) { double k = W.followSmooth <= 0 ? 1.0 : 1.0 - std::pow(1.0 - std::clamp(W.followSmooth, 0.0, 1.0), dt * 60.0); W.camX += (f->x - W.camX) * k; W.camY += (f->y - W.camY) * k; }
    }
    if (W.shakeT > 0) {
        W.shakeT -= dt;
        double a = W.shakeT > 0 ? W.shake * std::min(1.0, W.shakeT * 4) : 0;
        W.shakeX = (frand() * 2 - 1) * a; W.shakeY = (frand() * 2 - 1) * a;
    } else { W.shakeX = W.shakeY = 0; }
}
// Draws the background, tilemap, sprites and particles on the current canvas.
void cxi_g2_game_draw() {
    View v = view();
    double cw = static_cast<double>(cxi_gui_canvas_width()), ch = static_cast<double>(cxi_gui_canvas_height());
    if (W.clearBg) { cxi_gui_fill_color(W.bg); cxi_gui_fill_rect(0, 0, cw, ch); }
    if (W.cols > 0) {
        int x0 = std::max(0, static_cast<int>(std::floor(((0 - v.ox) / v.z) / W.tile))), x1 = std::min(W.cols - 1, static_cast<int>(std::floor(((cw - v.ox) / v.z) / W.tile)));
        int y0 = std::max(0, static_cast<int>(std::floor(((0 - v.oy) / v.z) / W.tile))), y1 = std::min(W.rows - 1, static_cast<int>(std::floor(((ch - v.oy) / v.z) / W.tile)));
        for (int cy = y0; cy <= y1; ++cy)
            for (int cx = x0; cx <= x1; ++cx) {
                int t = tileAt(cx, cy);
                if (!t) continue;
                cxi_gui_fill_color(W.tileColor[t]);
                cxi_gui_fill_rect(cx * W.tile * v.z + v.ox, cy * W.tile * v.z + v.oy, W.tile * v.z + 1, W.tile * v.z + 1);
            }
    }
    std::vector<size_t> order;
    for (size_t i = 0; i < W.sprites.size(); ++i) if (W.sprites[i].alive && W.sprites[i].visible) order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [](size_t a, size_t b) { return W.sprites[a].layer < W.sprites[b].layer; });
    for (size_t i : order) drawSprite(W.sprites[i], v);
    for (const Particle& p : W.particles) {
        double k = p.life / p.max, sz = p.size * (p.shrink ? k : 1.0) * v.z;
        cxi_gui_fill_color(withAlpha(p.color, std::min(1.0, k * 1.5)));
        cxi_gui_fill_circle(p.x * v.z + v.ox, p.y * v.z + v.oy, std::max(sz, 0.5));
    }
}

// ---- camera ------------------------------------------------------------------------------------------------------
void cxi_g2_cam_pos(double x, double y) { W.camX = x; W.camY = y; W.followId = 0; W.camAuto = false; }
double cxi_g2_cam_x() { return W.camAuto ? static_cast<double>(cxi_gui_canvas_width()) / W.zoom / 2 : W.camX; }
double cxi_g2_cam_y() { return W.camAuto ? static_cast<double>(cxi_gui_canvas_height()) / W.zoom / 2 : W.camY; }
void cxi_g2_cam_zoom(double z) { W.zoom = std::clamp(z, 0.05, 50.0); }
double cxi_g2_cam_get_zoom() { return W.zoom; }
// The camera follows a sprite; smooth 0 = rigid, 0.1 = soft.
void cxi_g2_cam_follow(int64_t id, double smooth) {
    if (W.camAuto) { W.camX = cxi_g2_cam_x(); W.camY = cxi_g2_cam_y(); W.camAuto = false; }
    W.followId = static_cast<double>(id); W.followSmooth = smooth;
}
void cxi_g2_cam_stop_follow() { W.followId = 0; }
// Keep the view inside the world rectangle.
void cxi_g2_cam_clamp(cxbool on) { W.clamp = on != 0; }
void cxi_g2_cam_shake(double amount, double seconds) { W.shake = amount; W.shakeT = seconds; }
double cxi_g2_screen_to_world_x(double sx) { View v = view(); return (sx - v.ox) / v.z; }
double cxi_g2_screen_to_world_y(double sy) { View v = view(); return (sy - v.oy) / v.z; }
double cxi_g2_world_to_screen_x(double x) { View v = view(); return x * v.z + v.ox; }
double cxi_g2_world_to_screen_y(double y) { View v = view(); return y * v.z + v.oy; }

// ---- creating and removing sprites ---------------------------------------------------------------------------------
int64_t cxi_g2_sprite_box(double x, double y, double w, double h, int64_t color) { Sprite s; s.x = x; s.y = y; s.w = w; s.h = h; s.color = color; return add(s); }
int64_t cxi_g2_sprite_circle(double x, double y, double r, int64_t color) { Sprite s; s.circle = true; s.x = x; s.y = y; s.w = 2 * r; s.h = 2 * r; s.color = color; return add(s); }
// A sprite drawn from an image file (png/jpg/...; found among the #addasset files too).
int64_t cxi_g2_sprite_image(CxiStr* path, double x, double y, double w, double h) { Sprite s; s.x = x; s.y = y; s.w = w; s.h = h; s.image = cxu::S(path); return add(s); }
void cxi_g2_sprite_destroy(int64_t id) { Sprite* s = S(id); if (s) s->alive = false; }
cxbool cxi_g2_sprite_alive(int64_t id) { return S(id) ? 1 : 0; }
void cxi_g2_sprites_clear() { W.sprites.clear(); W.events.clear(); W.eventKeys.clear(); }
int64_t cxi_g2_sprite_count() { int64_t n = 0; for (auto& s : W.sprites) if (s.alive) ++n; return n; }
int64_t cxi_g2_sprite_clone(int64_t id) { NEEDR(id, 0); Sprite c = *s; return add(c); }
// The sprite disappears by itself after this many seconds.
void cxi_g2_sprite_lifetime(int64_t id, double seconds) { NEED(id); s->lifeLeft = seconds; }

// ---- properties ------------------------------------------------------------------------------------------------------
double cxi_g2_sprite_x(int64_t id) { NEEDR(id, 0); return s->x; }
double cxi_g2_sprite_y(int64_t id) { NEEDR(id, 0); return s->y; }
double cxi_g2_sprite_width(int64_t id) { NEEDR(id, 0); return s->w; }
double cxi_g2_sprite_height(int64_t id) { NEEDR(id, 0); return s->circle ? s->w : s->h; }
double cxi_g2_sprite_vx(int64_t id) { NEEDR(id, 0); return s->vx; }
double cxi_g2_sprite_vy(int64_t id) { NEEDR(id, 0); return s->vy; }
double cxi_g2_sprite_speed(int64_t id) { NEEDR(id, 0); return std::sqrt(s->vx * s->vx + s->vy * s->vy); }
double cxi_g2_sprite_angle(int64_t id) { NEEDR(id, 0); return s->angle; }
void cxi_g2_sprite_set_pos(int64_t id, double x, double y) { NEED(id); s->x = x; s->y = y; }
void cxi_g2_sprite_set_x(int64_t id, double x) { NEED(id); s->x = x; }
void cxi_g2_sprite_set_y(int64_t id, double y) { NEED(id); s->y = y; }
void cxi_g2_sprite_set_size(int64_t id, double w, double h) { NEED(id); s->w = w; s->h = s->circle ? w : h; }
void cxi_g2_sprite_set_vel(int64_t id, double vx, double vy) { NEED(id); s->vx = vx; s->vy = vy; }
void cxi_g2_sprite_set_vx(int64_t id, double vx) { NEED(id); s->vx = vx; }
void cxi_g2_sprite_set_vy(int64_t id, double vy) { NEED(id); s->vy = vy; }
void cxi_g2_sprite_set_angle(int64_t id, double deg) { NEED(id); s->angle = deg; }
// Rotation speed in degrees per second (visual only).
void cxi_g2_sprite_set_spin(int64_t id, double degPerSec) { NEED(id); s->spin = degPerSec; }
void cxi_g2_sprite_set_color(int64_t id, int64_t color) { NEED(id); s->color = color; }
void cxi_g2_sprite_set_outline(int64_t id, int64_t color) { NEED(id); s->outline = color; }
void cxi_g2_sprite_set_alpha(int64_t id, double a) { NEED(id); s->alpha = std::clamp(a, 0.0, 1.0); }
void cxi_g2_sprite_set_layer(int64_t id, int64_t layer) { NEED(id); s->layer = static_cast<int>(layer); }
void cxi_g2_sprite_set_label(int64_t id, CxiStr* text) { NEED(id); s->label = cxu::S(text); }
void cxi_g2_sprite_set_tag(int64_t id, CxiStr* tag) { NEED(id); s->tag = cxu::S(tag); }
CxiStr* cxi_g2_sprite_tag(int64_t id) { NEEDR(id, cxi_str_of("")); return cxi_str_of(s->tag); }
void cxi_g2_sprite_show(int64_t id, cxbool on) { NEED(id); s->visible = on != 0; }
void cxi_g2_sprite_move(int64_t id, double dx, double dy) { NEED(id); s->x += dx; s->y += dy; }

// ---- physics properties -----------------------------------------------------------------------------------------------
// Dynamic: falls, collides and is pushed. false makes it kinematic (moved only by its own velocity).
void cxi_g2_sprite_dynamic(int64_t id, cxbool on) { NEED(id); s->body = on ? DYNAMIC : KINEMATIC; }
// Static: never moves, other sprites collide with it (floors, walls, platforms).
void cxi_g2_sprite_static(int64_t id, cxbool on) { NEED(id); s->body = on ? STATIC : KINEMATIC; }
void cxi_g2_sprite_mass(int64_t id, double m) { NEED(id); s->mass = std::max(m, 0.0001); }
// 0 = no bounce, 1 = perfectly elastic.
void cxi_g2_sprite_bounce(int64_t id, double e) { NEED(id); s->bounce = std::clamp(e, 0.0, 1.5); }
void cxi_g2_sprite_friction(int64_t id, double f) { NEED(id); s->friction = std::max(f, 0.0); }
// How strongly gravity acts on this sprite (0 = floats, -1 = falls up).
void cxi_g2_sprite_gravity_scale(int64_t id, double k) { NEED(id); s->gravityScale = k; }
// Air resistance: the share of speed lost per second.
void cxi_g2_sprite_drag(int64_t id, double d) { NEED(id); s->drag = std::max(d, 0.0); }
// solid false: other bodies pass through, but touching is still reported.
void cxi_g2_sprite_solid(int64_t id, cxbool on) { NEED(id); s->solid = on != 0; }
// A sensor reports touching (collision events) without pushing: coins, triggers, zones.
void cxi_g2_sprite_sensor(int64_t id, cxbool on) { NEED(id); s->sensor = on != 0; }
void cxi_g2_sprite_impulse(int64_t id, double ix, double iy) { NEED(id); double w = invMass(*s); s->vx += ix * w; s->vy += iy * w; }
// Pushes with a force for this frame (call it every frame).
void cxi_g2_sprite_force(int64_t id, double fx, double fy, double dt) { NEED(id); double w = invMass(*s); s->vx += fx * w * dt; s->vy += fy * w * dt; }
// Jump: sets the upward speed only when the sprite stands on something. Returns true if it jumped.
cxbool cxi_g2_sprite_jump(int64_t id, double speed) { NEEDR(id, 0); if (!s->onGround) return 0; s->vy = -std::fabs(speed); s->onGround = false; return 1; }
cxbool cxi_g2_sprite_on_ground(int64_t id) { NEEDR(id, 0); return s->onGround ? 1 : 0; }
cxbool cxi_g2_sprite_on_wall(int64_t id) { NEEDR(id, 0); return s->onWall ? 1 : 0; }
cxbool cxi_g2_sprite_on_ceiling(int64_t id) { NEEDR(id, 0); return s->onCeiling ? 1 : 0; }

// ---- animation ----------------------------------------------------------------------------------------------------------
// An image holding many frames: each frame is fw x fh pixels, columns frames per row.
void cxi_g2_sprite_sheet(int64_t id, CxiStr* path, int64_t fw, int64_t fh, int64_t columns) { NEED(id); s->image = cxu::S(path); s->sheetW = static_cast<int>(fw); s->sheetH = static_cast<int>(fh); s->sheetCols = static_cast<int>(columns); }
void cxi_g2_sprite_frame(int64_t id, int64_t frame) { NEED(id); s->frame = static_cast<int>(frame); s->animFps = 0; }
// Plays frames first..last in a loop at fps frames per second.
void cxi_g2_sprite_animate(int64_t id, int64_t first, int64_t last, double fps) { NEED(id); if (s->animFirst != first || s->animLast != last) s->animT = 0; s->animFirst = static_cast<int>(first); s->animLast = static_cast<int>(last); s->animFps = fps; }

// ---- relations between sprites -------------------------------------------------------------------------------------------
double cxi_g2_sprite_distance(int64_t a, int64_t b) { Sprite* p = S(a); Sprite* q = S(b); if (!p || !q) return -1; return std::hypot(p->x - q->x, p->y - q->y); }
cxbool cxi_g2_sprite_overlaps(int64_t a, int64_t b) { Sprite* p = S(a); Sprite* q = S(b); if (!p || !q) return 0; double nx, ny, pen; return manifold(*p, *q, nx, ny, pen) ? 1 : 0; }
// The sprite (the highest layer) under a world point, or 0.
int64_t cxi_g2_sprite_at(double x, double y) {
    int64_t best = 0; int bl = -1000000;
    for (size_t i = 0; i < W.sprites.size(); ++i) {
        Sprite& s = W.sprites[i];
        if (!s.alive || !s.visible) continue;
        bool in = s.circle ? std::hypot(x - s.x, y - s.y) <= s.w / 2 : (std::fabs(x - s.x) <= s.w / 2 && std::fabs(y - s.y) <= s.h / 2);
        if (in && s.layer >= bl) { bl = s.layer; best = static_cast<int64_t>(i + 1); }
    }
    return best;
}
// Aims the sprite's velocity at a point.
void cxi_g2_sprite_move_towards(int64_t id, double x, double y, double speed) { NEED(id); double dx = x - s->x, dy = y - s->y, d = std::hypot(dx, dy); if (d < 1e-6) { s->vx = s->vy = 0; return; } s->vx = dx / d * speed; s->vy = dy / d * speed; }
void cxi_g2_sprite_look_at(int64_t id, double x, double y) { NEED(id); s->angle = std::atan2(y - s->y, x - s->x) * 180 / M_PI; }
// The first sprite (id) that touched this one in the last game_step, or 0.
int64_t cxi_g2_sprite_touching_any(int64_t id) { for (auto& e : W.events) { if (e.a == id) return e.b; if (e.b == id) return e.a; } return 0; }
cxbool cxi_g2_sprite_touching(int64_t a, int64_t b) { for (auto& e : W.events) if ((e.a == a && e.b == b) || (e.a == b && e.b == a)) return 1; return 0; }
// The first touching sprite which has this tag, or 0. Typical use: coin = sprite_touching_tag(hero, "coin").
int64_t cxi_g2_sprite_touching_tag(int64_t id, CxiStr* tag) {
    std::string t = cxu::S(tag);
    for (auto& e : W.events) {
        int64_t o = e.a == id ? e.b : (e.b == id ? e.a : 0);
        if (o) { Sprite* s = S(o); if (s && s->tag == t) return o; }
    }
    return 0;
}
// ---- the list of touches of the last step ----------------------------------------------------------------------------------
int64_t cxi_g2_collision_count() { return static_cast<int64_t>(W.events.size()); }
int64_t cxi_g2_collision_a(int64_t i) { return i >= 0 && i < static_cast<int64_t>(W.events.size()) ? W.events[static_cast<size_t>(i)].a : 0; }
int64_t cxi_g2_collision_b(int64_t i) { return i >= 0 && i < static_cast<int64_t>(W.events.size()) ? W.events[static_cast<size_t>(i)].b : 0; }
double cxi_g2_collision_nx(int64_t i) { return i >= 0 && i < static_cast<int64_t>(W.events.size()) ? W.events[static_cast<size_t>(i)].nx : 0; }
double cxi_g2_collision_ny(int64_t i) { return i >= 0 && i < static_cast<int64_t>(W.events.size()) ? W.events[static_cast<size_t>(i)].ny : 0; }

// ---- tilemap ------------------------------------------------------------------------------------------------------------------
// A grid of cols x rows tiles, each tile_size pixels. Tile 0 is empty; every other tile is solid until tile_solid says otherwise.
void cxi_g2_tilemap(int64_t cols, int64_t rows, double tileSize) { W.cols = static_cast<int>(std::max<int64_t>(cols, 0)); W.rows = static_cast<int>(std::max<int64_t>(rows, 0)); W.tile = std::max(tileSize, 1.0); W.tiles.assign(static_cast<size_t>(W.cols * W.rows), 0); }
void cxi_g2_tile_set(int64_t cx, int64_t cy, int64_t t) { if (cx >= 0 && cy >= 0 && cx < W.cols && cy < W.rows) W.tiles[static_cast<size_t>(cy * W.cols + cx)] = static_cast<uint8_t>(std::clamp<int64_t>(t, 0, 255)); }
int64_t cxi_g2_tile_get(int64_t cx, int64_t cy) { return tileAt(static_cast<int>(cx), static_cast<int>(cy)); }
void cxi_g2_tile_color(int64_t t, int64_t color) { if (t >= 0 && t < 256) W.tileColor[t] = color; }
void cxi_g2_tile_solid(int64_t t, cxbool solid) { if (t > 0 && t < 256) W.tileSolid[t] = solid != 0; }
void cxi_g2_tile_fill(int64_t cx, int64_t cy, int64_t w, int64_t h, int64_t t) { for (int64_t y = cy; y < cy + h; ++y) for (int64_t x = cx; x < cx + w; ++x) cxi_g2_tile_set(x, y, t); }
int64_t cxi_g2_tile_at_world(double x, double y) { return tileAt(static_cast<int>(std::floor(x / W.tile)), static_cast<int>(std::floor(y / W.tile))); }
int64_t cxi_g2_tilemap_cols() { return W.cols; }
int64_t cxi_g2_tilemap_rows() { return W.rows; }
double cxi_g2_tile_size() { return W.tile; }
// Builds the map from text, one line per row: '.' or ' ' = empty, '1'..'9' = that tile, '#' = tile 1.
// Other letters stay empty and are returned by tilemap_marks so you can place the player, coins, enemies...
void cxi_g2_tilemap_load(CxiStr* text, double tileSize) {
    std::string t = cxu::S(text);
    std::vector<std::string> lines; std::string cur;
    for (char c : t) { if (c == '\n') { lines.push_back(cur); cur.clear(); } else if (c != '\r') cur.push_back(c); }
    if (!cur.empty()) lines.push_back(cur);
    size_t cols = 0; for (auto& l : lines) cols = std::max(cols, l.size());
    cxi_g2_tilemap(static_cast<int64_t>(cols), static_cast<int64_t>(lines.size()), tileSize);
    for (size_t y = 0; y < lines.size(); ++y)
        for (size_t x = 0; x < lines[y].size(); ++x) {
            char c = lines[y][x];
            if (c == '#') cxi_g2_tile_set(static_cast<int64_t>(x), static_cast<int64_t>(y), 1);
            else if (c >= '1' && c <= '9') cxi_g2_tile_set(static_cast<int64_t>(x), static_cast<int64_t>(y), c - '0');
        }
    W.ww = static_cast<double>(cols) * W.tile; W.wh = static_cast<double>(lines.size()) * W.tile;
}
// The centres (x, y, x, y, ...) of all places in the text map marked with this letter; call it with the same text as tilemap_load.
CxF64List cxi_g2_tilemap_marks(CxiStr* text, CxiStr* letter, double tileSize) {
    std::string t = cxu::S(text), l = cxu::S(letter);
    std::vector<double> out; double x = 0, y = 0;
    for (char c : t) {
        if (c == '\n') { ++y; x = 0; continue; }
        if (c == '\r') continue;
        if (!l.empty() && c == l[0]) { out.push_back((x + 0.5) * tileSize); out.push_back((y + 0.5) * tileSize); }
        ++x;
    }
    return cxu::listOfFloats(out);
}

// ---- ray casting --------------------------------------------------------------------------------------------------------------
// Casts a ray from (x1,y1) to (x2,y2). Returns the id of the first sprite hit, -1 when a tile is hit first, 0 when nothing.
// ray_x()/ray_y() then give the hit point. Sprites with a sensor flag are ignored.
int64_t cxi_g2_ray_cast(double x1, double y1, double x2, double y2) {
    double dx = x2 - x1, dy = y2 - y1, len = std::hypot(dx, dy);
    if (len < 1e-9) return 0;
    double best = len; int64_t hit = 0;
    for (size_t i = 0; i < W.sprites.size(); ++i) {
        Sprite& s = W.sprites[i];
        if (!s.alive || s.sensor || !s.solid) continue;
        double t = -1;
        if (s.circle) {
            double fx = x1 - s.x, fy = y1 - s.y, r = s.w / 2, a = dx * dx + dy * dy, b = 2 * (fx * dx + fy * dy), c = fx * fx + fy * fy - r * r, disc = b * b - 4 * a * c;
            if (disc >= 0) { double q = (-b - std::sqrt(disc)) / (2 * a); if (q >= 0 && q <= 1) t = q * len; else if (c < 0) t = 0; }
        } else {
            double tmin = 0, tmax = 1, lo[2] = {s.x - s.w / 2, s.y - s.h / 2}, hi[2] = {s.x + s.w / 2, s.y + s.h / 2}, o[2] = {x1, y1}, d[2] = {dx, dy};
            bool ok = true;
            for (int k = 0; k < 2 && ok; ++k) {
                if (std::fabs(d[k]) < 1e-12) { if (o[k] < lo[k] || o[k] > hi[k]) ok = false; }
                else { double a = (lo[k] - o[k]) / d[k], b = (hi[k] - o[k]) / d[k]; if (a > b) std::swap(a, b); tmin = std::max(tmin, a); tmax = std::min(tmax, b); if (tmin > tmax) ok = false; }
            }
            if (ok) t = tmin * len;
        }
        if (t >= 0 && t < best) { best = t; hit = static_cast<int64_t>(i + 1); }
    }
    if (W.cols > 0) {
        double step = W.tile / 4;
        for (double t = 0; t < best; t += step) {
            if (solidTile(static_cast<int>(std::floor((x1 + dx / len * t) / W.tile)), static_cast<int>(std::floor((y1 + dy / len * t) / W.tile)))) { best = t; hit = -1; break; }
        }
    }
    W.rayX = x1 + dx / len * best; W.rayY = y1 + dy / len * best;
    return hit;
}
double cxi_g2_ray_x() { return W.rayX; }
double cxi_g2_ray_y() { return W.rayY; }
// true when nothing solid is between the two points (for enemy vision, etc.).
cxbool cxi_g2_line_of_sight(double x1, double y1, double x2, double y2) { return cxi_g2_ray_cast(x1, y1, x2, y2) == 0 ? 1 : 0; }

// ---- particles ------------------------------------------------------------------------------------------------------------------
// A burst of count dots flying out of a point: speed in pixels/second, life in seconds, size = radius in pixels.
void cxi_g2_particles_burst(double x, double y, int64_t count, int64_t color, double speed, double life, double size) {
    for (int64_t i = 0; i < count && W.particles.size() < 20000; ++i) {
        double a = frand() * 2 * M_PI, sp = speed * (0.3 + 0.7 * frand()), lf = life * (0.6 + 0.4 * frand());
        W.particles.push_back({x, y, std::cos(a) * sp, std::sin(a) * sp, lf, lf, size * (0.6 + 0.8 * frand()), color, 0, true});
    }
}
// A cone of particles: angle in degrees (0 = right, 90 = down), spread = the opening in degrees.
void cxi_g2_particles_spray(double x, double y, int64_t count, int64_t color, double angle, double spread, double speed, double life, double size) {
    for (int64_t i = 0; i < count && W.particles.size() < 20000; ++i) {
        double a = (angle + (frand() - 0.5) * spread) * M_PI / 180, sp = speed * (0.5 + 0.5 * frand()), lf = life * (0.6 + 0.4 * frand());
        W.particles.push_back({x, y, std::cos(a) * sp, std::sin(a) * sp, lf, lf, size * (0.6 + 0.8 * frand()), color, 0, true});
    }
}
// Gravity for the particles which exist right now and for those created later (pixels/second^2).
void cxi_g2_particles_gravity(double g) { for (auto& p : W.particles) p.grav = g; }
void cxi_g2_particles_clear() { W.particles.clear(); }
int64_t cxi_g2_particles_count() { return static_cast<int64_t>(W.particles.size()); }

// ---- small helpers -----------------------------------------------------------------------------------------------------------------
// Random number in [a, b) from the game's own generator (see game_seed).
double cxi_g2_game_random(double a, double b) { return a + (b - a) * frand(); }

}
