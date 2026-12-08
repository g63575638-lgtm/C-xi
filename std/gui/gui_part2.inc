// ---------------------------------------------------------------------------
// Part 2: widget model and drawing
// ---------------------------------------------------------------------------

enum Kind { K_Label, K_Button, K_Check, K_Radio, K_Switch, K_Slider, K_Progress, K_TextBox, K_TextArea,
            K_Dropdown, K_List, K_Image, K_Link, K_Panel, K_Sep, K_Canvas, K_Spin, K_Tabs };

struct Widget {
    int64_t id = 0;
    Kind kind = K_Label;
    int64_t parent = 0;
    std::vector<int64_t> kids;
    std::string screen;
    double x = 0, y = 0, w = 100, h = 30;
    int anchor = 0;               // bit 1 left, 2 right, 4 top, 8 bottom
    double mRight = 0, mBottom = 0, aw = 0, ah = 0;
    bool visible = true, enabled = true;
    double opacity = 1;
    std::string text, placeholder, tooltip, url, group, image;
    std::vector<std::string> items;
    int sel = -1;
    double value = 0, vmin = 0, vmax = 1, step = 0;
    bool checked = false, password = false, readonly = false, scrollable = false, clip = false, multiline = false;
    size_t caret = 0, selAnchor = 0;
    double scrollX = 0, scrollY = 0, contentH = 0;
    std::map<std::string, double> num;
    std::map<std::string, int64_t> col;
    std::map<std::string, std::string> str;
    std::map<std::string, void*> cb;
    std::string layout;
    double gap = 8, pad = 0;
    int cols = 2;
    bool hover = false, down = false, open = false;
    double hoverAnim = 0, pressAnim = 0, knob = 0;
    cairo_surface_t* surf = nullptr;
    cairo_t* cr = nullptr;
    int cw = 0, ch = 0;
    int64_t tabOwner = 0;
    int tabIndex = -1;
    bool modal = false;
    std::string gotoScreen;
};

struct Anim { int64_t w; std::string prop; double from, to; double t0, dur; std::string ease; void* done; };
struct Timer { int64_t id; double due; double every; void* fn; bool dead; };
struct Toast { std::string text; double until; };

struct State {
    bool headless = false, open = false, quit = false, dirty = true, hasCallbacks = false;
#ifndef CXI_GUI_COCOA
    Display* dpy = nullptr;
    ::Window win = 0;
    Atom wmDelete = 0;
    XIM xim = nullptr;
    XIC xic = nullptr;
#endif
    cairo_surface_t* xsurf = nullptr;   // X11: window surface; Cocoa: image the frame is drawn into before it is shown
    cairo_surface_t* offsurf = nullptr;  // headless target
    int W = 640, H = 480;
    std::string title = "C Xi";
    bool resizable = true;
    std::map<int64_t, Widget*> widgets;
    int64_t nextId = 1;
    std::vector<std::string> screenOrder;
    std::string curScreen = "main", buildScreen = "main";
    std::vector<std::string> history;
    std::map<std::string, void*> screenShow;
    int64_t focus = 0, hot = 0, pressed = 0;
    int64_t openDropdown = 0;
    int modalDepth = 0;
    double mouseX = 0, mouseY = 0;
    bool mouseDown = false, mouseRight = false;
    double wheel = 0;
    int64_t lastKey = 0, lastChar = 0;
    std::set<int64_t> keysDown;
    std::map<std::string, void*> winCb;
    std::vector<Anim> anims;
    std::vector<Timer> timers;
    int64_t nextTimer = 1;
    std::vector<Toast> toasts;
    int64_t bgImageKey = 0;
    std::string bgImage;
    std::string bgPattern;
    double hoverSince = 0;
    int64_t tipFor = 0;
    double t0 = 0, lastFrame = 0, frameDt = 0, fps = 0;
    int64_t frames = 0;
    int64_t curCanvas = 0;
    std::string clipboard;
    std::map<std::string, cairo_surface_t*> images;
    Theme* dummy = nullptr;
    bool fullscreen = false;
    int cursorShape = 0;
    double mdx = 0, mdy = 0;           // mouse movement accumulated since mouse_dx()/mouse_dy() was read
    bool mouseLock = false;            // mouse_lock(true): pointer hidden and kept in the window centre
    int64_t dragW = 0; double dragOffX = 0, dragOffY = 0, dragStartX = 0, dragStartY = 0; bool dragMoved = false;
};

static State G;

static double nowSec() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

static Widget* W(int64_t id) {
    auto it = G.widgets.find(id);
    return it == G.widgets.end() ? nullptr : it->second;
}

static Widget* needW(int64_t id) {
    Widget* w = W(id);
    if (!w) cxi_raise_cstr(("invalid widget id " + std::to_string(id)).c_str());
    return w;
}

static void dirty() { G.dirty = true; }

static std::string S(CxiStr* s) { return cxi_path_of(s); }

// ----- style resolution -----------------------------------------------------

static int64_t wcol(const Widget* w, const char* k, int64_t def) { auto it = w->col.find(k); return it == w->col.end() ? def : it->second; }
static double wnum(const Widget* w, const char* k, double def) { auto it = w->num.find(k); return it == w->num.end() ? def : it->second; }
static bool hasCol(const Widget* w, const char* k) { return w->col.count(k) > 0; }

static FontSpec fontOf(const Widget* w) {
    FontSpec f;
    f.family = g_theme.font;
    f.size = g_theme.fontSize;
    f.bold = g_theme.bold;
    auto it = w->str.find("font");
    if (it != w->str.end()) f.family = it->second;
    f.size = wnum(w, "size", f.size);
    f.bold = wnum(w, "bold", f.bold ? 1 : 0) > 0.5;
    f.italic = wnum(w, "italic", 0) > 0.5;
    return f;
}

static void absPos(const Widget* w, double& ax, double& ay) {
    ax = w->x; ay = w->y;
    const Widget* p = w->parent ? W(w->parent) : nullptr;
    while (p) { ax += p->x; ay += p->y - p->scrollY; p = p->parent ? W(p->parent) : nullptr; }
}

static bool effVisible(const Widget* w) {
    while (w) { if (!w->visible) return false; w = w->parent ? W(w->parent) : nullptr; }
    return true;
}

static bool effEnabled(const Widget* w) {
    while (w) { if (!w->enabled) return false; w = w->parent ? W(w->parent) : nullptr; }
    return true;
}

static double effOpacity(const Widget* w) {
    double o = 1;
    while (w) { o *= w->opacity; w = w->parent ? W(w->parent) : nullptr; }
    return o;
}

static void fire(Widget* w, const char* ev);
static void callFn(void* fn, int64_t arg);

// ----- images -----------------------------------------------------------------

static cairo_surface_t* loadImage(const std::string& requested) {
    auto it = G.images.find(requested);
    if (it != G.images.end()) return it->second;
    std::string path = cxi_asset_resolve(requested);
    cairo_surface_t* s = cairo_image_surface_create_from_png(path.c_str());
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(s);
        s = nullptr;
        // JPEG, BMP, TGA, PPM and unusual PNGs go through the built-in decoder.
        cxi_image::Image im;
        std::string err;
        if (cxi_image::load(path, im, err)) {
            s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, im.w, im.h);
            uint32_t* d = reinterpret_cast<uint32_t*>(cairo_image_surface_get_data(s));
            int stride = cairo_image_surface_get_stride(s) / 4;
            for (int y = 0; y < im.h; ++y) for (int x = 0; x < im.w; ++x) {
                uint32_t p = im.px[static_cast<size_t>(y) * static_cast<size_t>(im.w) + static_cast<size_t>(x)];
                uint32_t a = p >> 24, r = ((p >> 16) & 255) * a / 255, g = ((p >> 8) & 255) * a / 255, b = (p & 255) * a / 255;
                d[static_cast<size_t>(y) * static_cast<size_t>(stride) + static_cast<size_t>(x)] = (a << 24) | (r << 16) | (g << 8) | b;
            }
            cairo_surface_mark_dirty(s);
        }
    }
    G.images[requested] = s;
    return s;
}

// ----- text helpers -------------------------------------------------------------

static void drawLines(cairo_t* cr, const std::vector<std::string>& lines, const FontSpec& f, double x, double y, double w, double h,
                      int align, int valign, int64_t color, double alpha, bool shadow) {
    applyFont(cr, f);
    cairo_font_extents_t fe;
    cairo_font_extents(cr, &fe);
    double lh = lineHeight(f);
    double total = lh * static_cast<double>(lines.size());
    double top = valign == 0 ? y : valign == 2 ? y + h - total : y + (h - total) / 2;
    for (size_t i = 0; i < lines.size(); ++i) {
        cairo_text_extents_t e;
        cairo_text_extents(cr, lines[i].c_str(), &e);
        double lx = align == 0 ? x : align == 2 ? x + w - e.x_advance : x + (w - e.x_advance) / 2;
        double ly = top + lh * static_cast<double>(i) + (lh - (fe.ascent + fe.descent)) / 2 + fe.ascent;
        if (shadow) {
            cairo_move_to(cr, lx, ly + 1);
            setCol(cr, 0xFFFFFF, 0.8 * alpha);
            cairo_show_text(cr, lines[i].c_str());
        }
        cairo_move_to(cr, lx, ly);
        setCol(cr, color, alpha);
        cairo_show_text(cr, lines[i].c_str());
    }
}

// ----- widget drawing -------------------------------------------------------------

static void fillGradient(cairo_t* cr, double x, double y, double w, double h, int64_t c1, int64_t c2, bool horizontal, double alpha) {
    cairo_pattern_t* p = horizontal ? cairo_pattern_create_linear(x, y, x + w, y) : cairo_pattern_create_linear(x, y, x, y + h);
    Col a = colOf(c1), b = colOf(c2);
    cairo_pattern_add_color_stop_rgba(p, 0, a.r, a.g, a.b, a.a * alpha);
    cairo_pattern_add_color_stop_rgba(p, 1, b.r, b.g, b.b, b.a * alpha);
    cairo_set_source(cr, p);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(p);
}

static void glossOverlay(cairo_t* cr, double x, double y, double w, double h, double r, double amount, double alpha) {
    if (amount <= 0.01) return;
    cairo_save(cr);
    pathRound(cr, x + 1, y + 1, w - 2, h * 0.52, std::max(0.0, r - 1));
    cairo_pattern_t* p = cairo_pattern_create_linear(x, y, x, y + h * 0.52);
    cairo_pattern_add_color_stop_rgba(p, 0, 1, 1, 1, 0.75 * amount * alpha);
    cairo_pattern_add_color_stop_rgba(p, 1, 1, 1, 1, 0.12 * amount * alpha);
    cairo_set_source(cr, p);
    cairo_fill(cr);
    cairo_pattern_destroy(p);
    cairo_restore(cr);
}

static void bevelBox(cairo_t* cr, double x, double y, double w, double h, bool sunken, double alpha) {
    int64_t hi = 0xFFFFFF, lo = 0x808080, dk = 0x000000;
    cairo_set_line_width(cr, 1);
    auto seg = [&](double x1, double y1, double x2, double y2, int64_t c) {
        cairo_move_to(cr, x1, y1); cairo_line_to(cr, x2, y2); setCol(cr, c, alpha); cairo_stroke(cr);
    };
    int64_t tl = sunken ? lo : hi, br = sunken ? hi : dk, tl2 = sunken ? dk : 0xDFDFDF, br2 = sunken ? 0xDFDFDF : lo;
    seg(x + .5, y + h - .5, x + .5, y + .5, tl); seg(x + .5, y + .5, x + w - .5, y + .5, tl);
    seg(x + w - .5, y + .5, x + w - .5, y + h - .5, br); seg(x + w - .5, y + h - .5, x + .5, y + h - .5, br);
    seg(x + 1.5, y + h - 1.5, x + 1.5, y + 1.5, tl2); seg(x + 1.5, y + 1.5, x + w - 1.5, y + 1.5, tl2);
    seg(x + w - 1.5, y + 1.5, x + w - 1.5, y + h - 1.5, br2); seg(x + w - 1.5, y + h - 1.5, x + 1.5, y + h - 1.5, br2);
}

static void glowRing(cairo_t* cr, double x, double y, double w, double h, double r, int64_t c, double amount, double alpha) {
    if (amount <= 0.01) return;
    for (int i = 4; i >= 1; --i) {
        pathRound(cr, x - i, y - i, w + 2 * i, h + 2 * i, r + i);
        cairo_set_line_width(cr, 2);
        setCol(cr, c, 0.09 * amount * alpha * (5 - i));
        cairo_stroke(cr);
    }
}

static void drawBox(cairo_t* cr, Widget* w, double x, double y, double ww, double hh, int64_t c1, int64_t c2, int64_t border,
                    double radius, double borderW, bool shadow, bool sunken, double glossAmt, double alpha, bool horizontalGradient) {
    if (shadow) {
        double sb = wnum(w, "shadow_blur", g_theme.shadowBlur);
        double sdx = wnum(w, "shadow_dx", g_theme.shadowDx), sdy = wnum(w, "shadow_dy", g_theme.shadowDy);
        int64_t sc = wcol(w, "shadow", g_theme.shadowCol);
        double s = wnum(w, "shadow_on", 1);
        if (s > 0.5) drawShadow(cr, x, y, ww, hh, radius, sb, sdx, sdy, withAlpha(sc, alpha));
    }
    pathRound(cr, x, y, ww, hh, radius);
    if (c1 == c2) { setCol(cr, c1, alpha); cairo_fill_preserve(cr); }
    else fillGradient(cr, x, y, ww, hh, c1, c2, horizontalGradient, alpha);
    cairo_new_path(cr);
    glossOverlay(cr, x, y, ww, hh, radius, glossAmt, alpha);
    if (g_theme.bevel && radius < 1) { bevelBox(cr, x, y, ww, hh, sunken, alpha); return; }
    if (borderW > 0.01 && colOf(border).a > 0.01) {
        pathRound(cr, x + borderW / 2, y + borderW / 2, ww - borderW, hh - borderW, std::max(0.0, radius - borderW / 2));
        cairo_set_line_width(cr, borderW);
        setCol(cr, border, alpha);
        cairo_stroke(cr);
    }
}

// Selection / caret helpers for text input -------------------------------------------

static size_t cpPrev(const std::string& s, size_t i) {
    if (i == 0) return 0;
    --i;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
    return i;
}
static size_t cpNext(const std::string& s, size_t i) {
    if (i >= s.size()) return s.size();
    ++i;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
    return i;
}

static std::string shown(const Widget* w) {
    if (!w->password) return w->text;
    std::string r;
    for (size_t i = 0; i < w->text.size(); i = cpNext(w->text, i)) r += "\xE2\x80\xA2";
    return r;
}

static size_t shownIndex(const Widget* w, size_t textIdx) {
    if (!w->password) return textIdx;
    size_t n = 0;
    for (size_t i = 0; i < textIdx; i = cpNext(w->text, i)) n += 3;
    return n;
}

static void drawWidget(cairo_t* cr, Widget* w, double ax, double ay);

static void drawChildren(cairo_t* cr, Widget* w, double ax, double ay) {
    (void)ax; (void)ay;
    for (int64_t k : w->kids) {
        Widget* c = W(k);
        if (!c || !c->visible) continue;
        double cx, cy;
        absPos(c, cx, cy);
        drawWidget(cr, c, cx, cy);
    }
}

static void drawWidget(cairo_t* cr, Widget* w, double x, double y) {
    double alpha = effOpacity(w);
    bool enabled = effEnabled(w);
    if (!enabled) alpha *= 0.5;
    if (alpha <= 0.003) return;
    const Theme& T = g_theme;
    FontSpec f = fontOf(w);
    double radius = wnum(w, "radius", T.radius);
    double bw = wnum(w, "border_w", T.borderW);
    double gloss = wnum(w, "gloss", T.gloss);
    double pad = wnum(w, "pad", 8);
    int align = static_cast<int>(wnum(w, "align", w->kind == K_Label || w->kind == K_Link ? 0 : 1));
    int valign = static_cast<int>(wnum(w, "valign", 1));
    bool horiz = wnum(w, "gradient_h", 0) > 0.5;
    double hv = w->hoverAnim, pv = w->pressAnim;

    switch (w->kind) {
        case K_Button: {
            int64_t c1 = wcol(w, "bg", T.btn1), c2 = hasCol(w, "bg") ? wcol(w, "bg2", c1) : wcol(w, "bg2", T.btn2);
            int64_t border = wcol(w, "border", T.btnBorder);
            int64_t fg = wcol(w, "fg", T.btnText);
            double lift = 0;
            if (hasCol(w, "hover")) { c1 = mixCol(c1, wcol(w, "hover", c1), hv); c2 = mixCol(c2, wcol(w, "hover", c2), hv); }
            else { c1 = mixCol(c1, 0xFFFFFF, 0.18 * hv); c2 = mixCol(c2, 0xFFFFFF, 0.12 * hv); }
            if (hasCol(w, "press")) { c1 = mixCol(c1, wcol(w, "press", c1), pv); c2 = mixCol(c2, wcol(w, "press", c2), pv); }
            else { c1 = mixCol(c1, 0x000000, 0.14 * pv); c2 = mixCol(c2, 0x000000, 0.14 * pv); }
            if (w->id == G.focus) border = mixCol(border, T.accent, 0.7);
            bool sunken = pv > 0.5;
            double off = sunken && !T.bevel ? 1 : 0;
            if (T.glow > 0.01) glowRing(cr, x, y, w->w, w->h, radius, border, T.glow * (0.5 + 0.8 * hv), alpha);
            drawBox(cr, w, x, y + off - lift, w->w, w->h, c1, c2, border, radius, bw, !sunken, sunken, gloss * (1 - 0.3 * pv), alpha, horiz);
            if (!w->image.empty()) {
                cairo_surface_t* s = loadImage(w->image);
                if (s) {
                    double iw = cairo_image_surface_get_width(s), ih = cairo_image_surface_get_height(s);
                    double sz = std::min(w->h - 2 * pad / 2, 40.0), sc = sz / std::max(iw, ih);
                    cairo_save(cr);
                    cairo_translate(cr, x + pad, y + (w->h - ih * sc) / 2 + off);
                    cairo_scale(cr, sc, sc);
                    cairo_set_source_surface(cr, s, 0, 0);
                    cairo_paint_with_alpha(cr, alpha);
                    cairo_restore(cr);
                }
            }
            bool ts = T.textShadow && !hasCol(w, "fg");
            drawLines(cr, wrapLines(w->text, f, w->w - 2 * pad), f, x + pad + (w->image.empty() ? 0 : 28), y + off, w->w - 2 * pad - (w->image.empty() ? 0 : 28), w->h, align, valign, fg, alpha, ts);
            break;
        }
        case K_Label: {
            int64_t fg = wcol(w, "fg", T.text);
            if (hasCol(w, "bg")) drawBox(cr, w, x, y, w->w, w->h, wcol(w, "bg", 0), wcol(w, "bg2", wcol(w, "bg", 0)), wcol(w, "border", 0), radius, wnum(w, "border_w", 0), false, false, 0, alpha, horiz);
            double wrapW = wnum(w, "wrap", 0) > 0.5 ? w->w : 0;
            auto lines = wrapLines(w->text, f, wrapW);
            if (wnum(w, "text_shadow", T.textShadow ? 1 : 0) > 0.5) {
                cairo_save(cr);
                drawLines(cr, lines, f, x + 1, y + 1, w->w, w->h, align, valign, wcol(w, "shadow", 0x40000000 | 0x000000), alpha * 0.6, false);
                cairo_restore(cr);
            }
            drawLines(cr, lines, f, x, y, w->w, w->h, align, valign, fg, alpha, false);
            if (wnum(w, "underline", 0) > 0.5) {
                double tw = textWidth(w->text, f);
                cairo_move_to(cr, x, y + w->h / 2 + f.size * 0.62);
                cairo_line_to(cr, x + tw, y + w->h / 2 + f.size * 0.62);
                cairo_set_line_width(cr, 1);
                setCol(cr, fg, alpha);
                cairo_stroke(cr);
            }
            break;
        }
        case K_Link: {
            int64_t fg = mixCol(wcol(w, "fg", T.accent), 0x000000, 0.25 * hv);
            auto lines = wrapLines(w->text, f, 0);
            drawLines(cr, lines, f, x, y, w->w, w->h, align, valign, fg, alpha, false);
            double tw = textWidth(w->text, f);
            double lx = align == 0 ? x : align == 2 ? x + w->w - tw : x + (w->w - tw) / 2;
            cairo_move_to(cr, lx, y + w->h / 2 + f.size * 0.62);
            cairo_line_to(cr, lx + tw, y + w->h / 2 + f.size * 0.62);
            cairo_set_line_width(cr, 1);
            setCol(cr, fg, alpha * (0.5 + 0.5 * hv));
            cairo_stroke(cr);
            break;
        }
        case K_Panel: {
            int64_t c1 = wcol(w, "bg", T.panel1), c2 = hasCol(w, "bg") ? wcol(w, "bg2", c1) : wcol(w, "bg2", T.panel2);
            int64_t border = wcol(w, "border", T.panelBorder);
            if (wnum(w, "transparent", 0) < 0.5) {
                drawBox(cr, w, x, y, w->w, w->h, c1, c2, border, radius, bw, wnum(w, "shadow_on", T.name == "aero" || T.name == "maximal" || T.name == "glass" || T.name == "light" ? 1 : 0) > 0.5, false, T.name == "aero" ? 0.35 : gloss * 0.5, alpha, horiz);
            }
            if (!w->text.empty()) {
                FontSpec tf = f; tf.bold = true;
                drawLines(cr, {w->text}, tf, x + 12, y + 6, w->w - 24, 22, 0, 1, wcol(w, "fg", T.text), alpha, false);
            }
            cairo_save(cr);
            if (w->clip || w->scrollable) { pathRound(cr, x, y, w->w, w->h, radius); cairo_clip(cr); }
            drawChildren(cr, w, x, y);
            cairo_restore(cr);
            if (w->scrollable && w->contentH > w->h) {
                double ratio = w->h / w->contentH, th = std::max(20.0, w->h * ratio);
                double ty = y + (w->h - th) * (w->scrollY / std::max(1.0, w->contentH - w->h));
                pathRound(cr, x + w->w - 6, ty, 4, th, 2);
                setCol(cr, T.dim, 0.5 * alpha);
                cairo_fill(cr);
            }
            return;
        }
        case K_Check:
        case K_Radio: {
            double s = std::min(w->h, 20.0), by = y + (w->h - s) / 2;
            int64_t c1 = wcol(w, "box", T.inputBg), border = mixCol(T.inputBorder, T.accent, hv);
            bool isR = w->kind == K_Radio;
            if (isR) {
                cairo_new_sub_path(cr); cairo_arc(cr, x + s / 2, by + s / 2, s / 2 - 0.5, 0, 2 * M_PI);
                setCol(cr, c1, alpha); cairo_fill_preserve(cr);
                cairo_set_line_width(cr, std::max(1.0, bw)); setCol(cr, border, alpha); cairo_stroke(cr);
                if (w->checked) { cairo_new_sub_path(cr); cairo_arc(cr, x + s / 2, by + s / 2, s / 4, 0, 2 * M_PI); setCol(cr, wcol(w, "accent", T.accent), alpha); cairo_fill(cr); }
            } else {
                drawBox(cr, w, x, by, s, s, w->checked ? wcol(w, "accent", T.accent) : c1, w->checked ? wcol(w, "accent", T.accent) : c1, border, std::min(radius, 5.0), std::max(1.0, bw), false, false, 0, alpha, false);
                if (w->checked) {
                    cairo_move_to(cr, x + s * 0.24, by + s * 0.54); cairo_line_to(cr, x + s * 0.43, by + s * 0.72); cairo_line_to(cr, x + s * 0.78, by + s * 0.30);
                    cairo_set_line_width(cr, 2.2); cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND); cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
                    setCol(cr, T.accentText, alpha); cairo_stroke(cr);
                }
            }
            if (w->id == G.focus) { pathRound(cr, x - 2, by - 2, s + 4, s + 4, isR ? s : 6); cairo_set_line_width(cr, 1); setCol(cr, T.accent, alpha * 0.8); cairo_stroke(cr); }
            drawLines(cr, {w->text}, f, x + s + 8, y, w->w - s - 8, w->h, 0, 1, wcol(w, "fg", T.text), alpha, false);
            break;
        }
        case K_Switch: {
            double tw = 44, th = 24, ty = y + (w->h - th) / 2;
            int64_t off = wcol(w, "off", T.track), on = wcol(w, "accent", T.accent);
            int64_t c = mixCol(off, on, w->knob);
            pathRound(cr, x, ty, tw, th, th / 2); setCol(cr, c, alpha); cairo_fill(cr);
            if (T.glow > 0.01 && w->checked) glowRing(cr, x, ty, tw, th, th / 2, on, T.glow, alpha);
            double kx = x + 3 + (tw - th) * w->knob;
            cairo_new_sub_path(cr); cairo_arc(cr, kx + th / 2 - 3, ty + th / 2, th / 2 - 3, 0, 2 * M_PI);
            setCol(cr, 0xFFFFFF, alpha); cairo_fill(cr);
            drawLines(cr, {w->text}, f, x + tw + 10, y, w->w - tw - 10, w->h, 0, 1, wcol(w, "fg", T.text), alpha, false);
            break;
        }
        case K_Slider: {
            double th = 6, cy = y + w->h / 2, frac = (w->value - w->vmin) / std::max(1e-12, w->vmax - w->vmin);
            frac = std::clamp(frac, 0.0, 1.0);
            pathRound(cr, x, cy - th / 2, w->w, th, th / 2); setCol(cr, wcol(w, "track", T.track), alpha); cairo_fill(cr);
            pathRound(cr, x, cy - th / 2, std::max(th, w->w * frac), th, th / 2); setCol(cr, wcol(w, "accent", T.accent), alpha); cairo_fill(cr);
            double kx = x + w->w * frac, kr = 9 + 1.5 * hv;
            if (T.glow > 0.01) glowRing(cr, kx - kr, cy - kr, kr * 2, kr * 2, kr, T.accent, T.glow, alpha);
            cairo_new_sub_path(cr); cairo_arc(cr, kx, cy + 1, kr, 0, 2 * M_PI); setCol(cr, 0x000000, alpha * 0.15); cairo_fill(cr);
            cairo_new_sub_path(cr); cairo_arc(cr, kx, cy, kr, 0, 2 * M_PI);
            fillGradient(cr, kx - kr, cy - kr, kr * 2, kr * 2, mixCol(T.btn1, 0xFFFFFF, 0.3), T.btn2, false, alpha);
            cairo_new_sub_path(cr); cairo_arc(cr, kx, cy, kr - 0.5, 0, 2 * M_PI); setCol(cr, T.btnBorder, alpha); cairo_set_line_width(cr, 1); cairo_stroke(cr);
            break;
        }
        case K_Progress: {
            double frac = std::clamp((w->value - w->vmin) / std::max(1e-12, w->vmax - w->vmin), 0.0, 1.0);
            double r = std::min(radius, w->h / 2);
            pathRound(cr, x, y, w->w, w->h, r); setCol(cr, wcol(w, "track", T.track), alpha); cairo_fill(cr);
            if (frac > 0.001) {
                double fw = std::max(w->h, w->w * frac);
                int64_t a = wcol(w, "accent", T.accent);
                drawBox(cr, w, x, y, fw, w->h, mixCol(a, 0xFFFFFF, 0.25), a, a, r, 0, false, false, gloss, alpha, false);
            }
            if (wnum(w, "label", 0) > 0.5) {
                char buf[32]; snprintf(buf, sizeof buf, "%d%%", static_cast<int>(std::lround(frac * 100)));
                FontSpec pf = f; pf.size = std::min(f.size, w->h * 0.8);
                drawLines(cr, {buf}, pf, x, y, w->w, w->h, 1, 1, wcol(w, "fg", T.text), alpha, false);
            }
            break;
        }
        case K_TextBox:
        case K_TextArea: {
            bool focused = w->id == G.focus;
            int64_t border = focused ? wcol(w, "accent", T.accent) : wcol(w, "border", T.inputBorder);
            if (T.glow > 0.01 && focused) glowRing(cr, x, y, w->w, w->h, radius, border, T.glow, alpha);
            drawBox(cr, w, x, y, w->w, w->h, wcol(w, "bg", T.inputBg), wcol(w, "bg", T.inputBg), border, radius, std::max(1.0, bw), false, true, 0, alpha, false);
            cairo_save(cr);
            pathRound(cr, x + 2, y + 2, w->w - 4, w->h - 4, std::max(0.0, radius - 2)); cairo_clip(cr);
            std::string txt = shown(w);
            double tx = x + pad;
            bool multi = w->kind == K_TextArea;
            applyFont(cr, f);
            double lh = lineHeight(f);
            cairo_font_extents_t fe; cairo_font_extents(cr, &fe);
            if (txt.empty() && !focused && !w->placeholder.empty()) {
                drawLines(cr, {w->placeholder}, f, tx, y + (multi ? pad / 2 : 0), w->w - 2 * pad, multi ? lh : w->h, 0, multi ? 0 : 1, T.dim, alpha * 0.8, false);
            }
            size_t cpos = shownIndex(w, w->caret), apos = shownIndex(w, w->selAnchor);
            if (!multi) {
                double cx = textWidth(txt.substr(0, cpos), f), ax2 = textWidth(txt.substr(0, apos), f);
                double visibleW = w->w - 2 * pad;
                if (cx - w->scrollX > visibleW) w->scrollX = cx - visibleW + 2;
                if (cx - w->scrollX < 0) w->scrollX = std::max(0.0, cx - 2);
                double baseY = y + (w->h - lh) / 2;
                if (focused && cpos != apos) {
                    double sx = std::min(cx, ax2) - w->scrollX, ex = std::max(cx, ax2) - w->scrollX;
                    cairo_rectangle(cr, tx + sx, baseY, ex - sx, lh); setCol(cr, T.accent, 0.35 * alpha); cairo_fill(cr);
                }
                cairo_move_to(cr, tx - w->scrollX, baseY + (lh - (fe.ascent + fe.descent)) / 2 + fe.ascent);
                setCol(cr, wcol(w, "fg", T.text), alpha); cairo_show_text(cr, txt.c_str());
                if (focused && std::fmod(nowSec() - G.t0, 1.0) < 0.55) {
                    cairo_rectangle(cr, tx + cx - w->scrollX, baseY + 1, 1.5, lh - 2); setCol(cr, wcol(w, "fg", T.text), alpha); cairo_fill(cr);
                }
            } else {
                // Multi-line: split into lines keeping byte offsets.
                std::vector<std::pair<size_t, size_t>> ls;
                size_t st = 0;
                for (size_t i = 0; i <= txt.size(); ++i) if (i == txt.size() || txt[i] == '\n') { ls.push_back({st, i}); st = i + 1; }
                size_t cl = 0;
                for (size_t i = 0; i < ls.size(); ++i) if (cpos >= ls[i].first && cpos <= ls[i].second) cl = i;
                double visibleH = w->h - pad;
                double cyTop = static_cast<double>(cl) * lh;
                if (cyTop - w->scrollY + lh > visibleH) w->scrollY = cyTop + lh - visibleH;
                if (cyTop - w->scrollY < 0) w->scrollY = cyTop;
                for (size_t i = 0; i < ls.size(); ++i) {
                    double ly = y + pad / 2 + static_cast<double>(i) * lh - w->scrollY;
                    if (ly + lh < y || ly > y + w->h) continue;
                    std::string line = txt.substr(ls[i].first, ls[i].second - ls[i].first);
                    if (focused && cpos != apos) {
                        size_t s0 = std::min(cpos, apos), e0 = std::max(cpos, apos);
                        size_t a = std::max(s0, ls[i].first), b = std::min(e0, ls[i].second);
                        if (a < b || (s0 < ls[i].first && e0 > ls[i].second)) {
                            double sx = textWidth(txt.substr(ls[i].first, a - ls[i].first), f);
                            double ex = textWidth(txt.substr(ls[i].first, std::max(a, b) - ls[i].first), f) + (e0 > ls[i].second ? 6 : 0);
                            cairo_rectangle(cr, tx + sx, ly, ex - sx, lh); setCol(cr, T.accent, 0.35 * alpha); cairo_fill(cr);
                        }
                    }
                    cairo_move_to(cr, tx, ly + (lh - (fe.ascent + fe.descent)) / 2 + fe.ascent);
                    setCol(cr, wcol(w, "fg", T.text), alpha); cairo_show_text(cr, line.c_str());
                    if (focused && i == cl && std::fmod(nowSec() - G.t0, 1.0) < 0.55) {
                        double cx = textWidth(txt.substr(ls[i].first, cpos - ls[i].first), f);
                        cairo_rectangle(cr, tx + cx, ly + 1, 1.5, lh - 2); setCol(cr, wcol(w, "fg", T.text), alpha); cairo_fill(cr);
                    }
                }
            }
            cairo_restore(cr);
            break;
        }
        case K_Dropdown: {
            int64_t c1 = wcol(w, "bg", T.btn1), c2 = wcol(w, "bg2", hasCol(w, "bg") ? c1 : T.btn2);
            c1 = mixCol(c1, 0xFFFFFF, 0.12 * hv); c2 = mixCol(c2, 0xFFFFFF, 0.08 * hv);
            drawBox(cr, w, x, y, w->w, w->h, c1, c2, w->open ? T.accent : wcol(w, "border", T.btnBorder), radius, bw, true, false, gloss, alpha, false);
            std::string label = w->sel >= 0 && w->sel < static_cast<int>(w->items.size()) ? w->items[static_cast<size_t>(w->sel)] : w->placeholder;
            drawLines(cr, {label}, f, x + pad, y, w->w - 2 * pad - 18, w->h, 0, 1, w->sel < 0 ? T.dim : wcol(w, "fg", T.btnText), alpha, false);
            double ax2 = x + w->w - 16, ay2 = y + w->h / 2;
            cairo_move_to(cr, ax2 - 4, ay2 - 2); cairo_line_to(cr, ax2 + 4, ay2 - 2); cairo_line_to(cr, ax2, ay2 + 3); cairo_close_path(cr);
            setCol(cr, wcol(w, "fg", T.btnText), alpha); cairo_fill(cr);
            break;
        }
        case K_List: {
            drawBox(cr, w, x, y, w->w, w->h, wcol(w, "bg", T.inputBg), wcol(w, "bg", T.inputBg), wcol(w, "border", T.inputBorder), radius, std::max(1.0, bw), false, true, 0, alpha, false);
            cairo_save(cr);
            pathRound(cr, x + 1, y + 1, w->w - 2, w->h - 2, std::max(0.0, radius - 1)); cairo_clip(cr);
            double ih = std::max(24.0, lineHeight(f) + 8);
            w->contentH = ih * static_cast<double>(w->items.size());
            for (size_t i = 0; i < w->items.size(); ++i) {
                double iy = y + static_cast<double>(i) * ih - w->scrollY;
                if (iy + ih < y || iy > y + w->h) continue;
                bool selected = static_cast<int>(i) == w->sel;
                bool hot = w->hover && G.mouseY >= iy && G.mouseY < iy + ih && G.mouseX >= x && G.mouseX < x + w->w;
                if (selected) { cairo_rectangle(cr, x + 1, iy, w->w - 2, ih); setCol(cr, wcol(w, "accent", T.accent), alpha); cairo_fill(cr); }
                else if (hot) { cairo_rectangle(cr, x + 1, iy, w->w - 2, ih); setCol(cr, T.accent, 0.12 * alpha); cairo_fill(cr); }
                drawLines(cr, {w->items[i]}, f, x + pad, iy, w->w - 2 * pad, ih, 0, 1, selected ? T.accentText : wcol(w, "fg", T.text), alpha, false);
            }
            cairo_restore(cr);
            if (w->contentH > w->h) {
                double ratio = w->h / w->contentH, th = std::max(18.0, w->h * ratio);
                double ty = y + (w->h - th) * (w->scrollY / std::max(1.0, w->contentH - w->h));
                pathRound(cr, x + w->w - 6, ty, 4, th, 2); setCol(cr, T.dim, 0.5 * alpha); cairo_fill(cr);
            }
            break;
        }
        case K_Image: {
            cairo_surface_t* s = w->image.empty() ? nullptr : loadImage(w->image);
            double rr = wnum(w, "round", 0) > 0.5 ? radius : 0;
            if (wnum(w, "shadow_on", 0) > 0.5) drawShadow(cr, x, y, w->w, w->h, rr, T.shadowBlur, T.shadowDx, T.shadowDy, withAlpha(T.shadowCol, alpha));
            cairo_save(cr);
            pathRound(cr, x, y, w->w, w->h, rr);
            cairo_clip(cr);
            if (s) {
                double iw = cairo_image_surface_get_width(s), ih = cairo_image_surface_get_height(s);
                std::string mode = w->str.count("fit") ? w->str["fit"] : "contain";
                double sx = w->w / iw, sy = w->h / ih, ox = 0, oy = 0;
                if (mode == "contain") { double sc = std::min(sx, sy); sx = sy = sc; }
                else if (mode == "cover") { double sc = std::max(sx, sy); sx = sy = sc; }
                else if (mode == "center") { sx = sy = 1; }
                ox = (w->w - iw * sx) / 2; oy = (w->h - ih * sy) / 2;
                cairo_translate(cr, x + ox, y + oy);
                cairo_scale(cr, sx, sy);
                cairo_set_source_surface(cr, s, 0, 0);
                cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
                cairo_paint_with_alpha(cr, alpha);
            } else {
                cairo_rectangle(cr, x, y, w->w, w->h); setCol(cr, T.track, alpha); cairo_fill(cr);
                drawLines(cr, {w->image.empty() ? "no image" : "image not found"}, f, x, y, w->w, w->h, 1, 1, T.dim, alpha, false);
            }
            cairo_restore(cr);
            if (bw > 0 && hasCol(w, "border")) {
                pathRound(cr, x + bw / 2, y + bw / 2, w->w - bw, w->h - bw, wnum(w, "round", 0) > 0.5 ? radius : 0);
                cairo_set_line_width(cr, bw); setCol(cr, wcol(w, "border", T.panelBorder), alpha); cairo_stroke(cr);
            }
            break;
        }
        case K_Sep: {
            cairo_move_to(cr, x, y + w->h / 2); cairo_line_to(cr, x + w->w, y + w->h / 2);
            cairo_set_line_width(cr, std::max(1.0, bw)); setCol(cr, wcol(w, "fg", T.panelBorder), alpha); cairo_stroke(cr);
            break;
        }
        case K_Canvas: {
            if (hasCol(w, "bg") && w->surf == nullptr) { cairo_rectangle(cr, x, y, w->w, w->h); setCol(cr, wcol(w, "bg", 0), alpha); cairo_fill(cr); }
            if (w->surf) {
                cairo_save(cr);
                cairo_rectangle(cr, x, y, w->w, w->h); cairo_clip(cr);
                cairo_set_source_surface(cr, w->surf, x, y);
                cairo_paint_with_alpha(cr, alpha);
                cairo_restore(cr);
            }
            if (bw > 0 && hasCol(w, "border")) {
                pathRound(cr, x + bw / 2, y + bw / 2, w->w - bw, w->h - bw, radius);
                cairo_set_line_width(cr, bw); setCol(cr, wcol(w, "border", 0), alpha); cairo_stroke(cr);
            }
            break;
        }
        case K_Spin: {
            drawBox(cr, w, x, y, w->w, w->h, wcol(w, "bg", T.inputBg), wcol(w, "bg", T.inputBg), T.inputBorder, radius, std::max(1.0, bw), false, true, 0, alpha, false);
            double bwid = std::min(32.0, w->w / 3);
            char buf[64];
            if (std::fabs(w->value - std::round(w->value)) < 1e-9) snprintf(buf, sizeof buf, "%lld", static_cast<long long>(std::llround(w->value)));
            else snprintf(buf, sizeof buf, "%.3g", w->value);
            drawLines(cr, {buf}, f, x + bwid, y, w->w - 2 * bwid, w->h, 1, 1, wcol(w, "fg", T.text), alpha, false);
            drawLines(cr, {"\xE2\x88\x92"}, f, x, y, bwid, w->h, 1, 1, T.accent, alpha, false);
            drawLines(cr, {"+"}, f, x + w->w - bwid, y, bwid, w->h, 1, 1, T.accent, alpha, false);
            break;
        }
        case K_Tabs: {
            double th = 34, tx = x;
            drawBox(cr, w, x, y + th - 1, w->w, w->h - th + 1, wcol(w, "bg", T.panel1), wcol(w, "bg2", wcol(w, "bg", T.panel2)), T.panelBorder, std::min(radius, 8.0), bw, false, false, 0, alpha, false);
            for (size_t i = 0; i < w->items.size(); ++i) {
                double tw = textWidth(w->items[i], f) + 28;
                bool sel = static_cast<int>(i) == w->sel;
                int64_t c1 = sel ? wcol(w, "accent", T.accent) : T.btn1, c2 = sel ? mixCol(wcol(w, "accent", T.accent), 0x000000, 0.12) : T.btn2;
                drawBox(cr, w, tx, y + (sel ? 0 : 4), tw, th - (sel ? 0 : 4), c1, c2, T.panelBorder, std::min(radius, 8.0), bw, false, false, sel ? gloss : 0, alpha, false);
                drawLines(cr, {w->items[i]}, f, tx, y + (sel ? 0 : 4), tw, th - (sel ? 0 : 4), 1, 1, sel ? T.accentText : T.btnText, alpha, false);
                tx += tw + 4;
            }
            cairo_save(cr);
            cairo_rectangle(cr, x, y + th, w->w, w->h - th); cairo_clip(cr);
            drawChildren(cr, w, x, y);
            cairo_restore(cr);
            return;
        }
    }
    drawChildren(cr, w, x, y);
}
