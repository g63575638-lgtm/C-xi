// ---------------------------------------------------------------------------
// Part 3: backgrounds, layout, input handling and the main loop
// ---------------------------------------------------------------------------

static std::map<std::string, int64_t> g_roots;
static bool g_layoutDirty = true;
static void raiseWidgetInternal(Widget* w) { Widget* p = W(w->parent); if (p) { p->kids.erase(std::remove(p->kids.begin(), p->kids.end(), w->id), p->kids.end()); p->kids.push_back(w->id); } }

static Widget* newWidget(Kind k, double x, double y, double w, double h);

static int64_t screenRoot(const std::string& name) {
    auto it = g_roots.find(name);
    if (it != g_roots.end()) return it->second;
    Widget* r = new Widget();
    r->id = G.nextId++;
    r->kind = K_Panel;
    r->screen = name;
    r->w = G.W; r->h = G.H;
    r->num["transparent"] = 1;
    r->num["shadow_on"] = 0;
    r->num["border_w"] = 0;
    G.widgets[r->id] = r;
    g_roots[name] = r->id;
    G.screenOrder.push_back(name);
    return r->id;
}

static void autosize(Widget* w) {
    if (w->num.count("fixed_w") && w->num.count("fixed_h")) return;
    if (w->kind != K_Label && w->kind != K_Link && w->kind != K_Check && w->kind != K_Radio && w->kind != K_Switch) return;
    FontSpec f = fontOf(w);
    auto lines = wrapLines(w->text, f, wnum(w, "wrap", 0) > 0.5 ? w->w : 0);
    double tw = 0;
    for (auto& l : lines) tw = std::max(tw, textWidth(l, f));
    double extra = w->kind == K_Check || w->kind == K_Radio ? 28 : w->kind == K_Switch ? 54 : 0;
    if (!w->num.count("fixed_w") && !(wnum(w, "wrap", 0) > 0.5)) w->w = std::ceil(tw + extra + 2);
    if (!w->num.count("fixed_h")) w->h = std::ceil(lineHeight(f) * static_cast<double>(lines.size()) + 4);
}

static Widget* newWidget(Kind k, double x, double y, double w, double h) {
    Widget* wd = new Widget();
    wd->id = G.nextId++;
    wd->kind = k;
    wd->x = x; wd->y = y; wd->w = w; wd->h = h;
    wd->screen = G.buildScreen;
    G.widgets[wd->id] = wd;
    int64_t root = screenRoot(G.buildScreen);
    wd->parent = root;
    W(root)->kids.push_back(wd->id);
    if (w > 0) wd->num["fixed_w"] = 1;
    if (h > 0) wd->num["fixed_h"] = 1;
    g_layoutDirty = true;
    dirty();
    return wd;
}

static void reparent(Widget* c, int64_t newParent) {
    Widget* old = W(c->parent);
    if (old) old->kids.erase(std::remove(old->kids.begin(), old->kids.end(), c->id), old->kids.end());
    c->parent = newParent;
    Widget* np = W(newParent);
    if (np) { np->kids.push_back(c->id); c->screen = np->screen; }
    g_layoutDirty = true;
    dirty();
}

static void destroyWidget(int64_t id) {
    Widget* w = W(id);
    if (!w) return;
    std::vector<int64_t> kids = w->kids;
    for (int64_t k : kids) destroyWidget(k);
    Widget* p = W(w->parent);
    if (p) p->kids.erase(std::remove(p->kids.begin(), p->kids.end(), id), p->kids.end());
    if (G.focus == id) G.focus = 0;
    if (G.hot == id) G.hot = 0;
    if (G.pressed == id) G.pressed = 0;
    if (G.openDropdown == id) G.openDropdown = 0;
    if (w->cr) cairo_destroy(w->cr);
    if (w->surf) cairo_surface_destroy(w->surf);
    G.anims.erase(std::remove_if(G.anims.begin(), G.anims.end(), [&](const Anim& a) { return a.w == id; }), G.anims.end());
    G.widgets.erase(id);
    delete w;
    g_layoutDirty = true;
    dirty();
}

// ----- layout -----------------------------------------------------------------------

static void layoutContainer(Widget* c) {
    if (c->layout.empty()) return;
    std::vector<Widget*> ks;
    for (int64_t k : c->kids) { Widget* w = W(k); if (w && w->visible && !w->modal) ks.push_back(w); }
    if (ks.empty()) return;
    double pad = c->pad, gap = c->gap;
    int cross = static_cast<int>(wnum(c, "layout_align", 0));  // 0 start, 1 center, 2 end
    bool stretch = wnum(c, "layout_stretch", 0) > 0.5;
    if (c->layout == "column") {
        double y = pad + (c->kind == K_Panel && !c->text.empty() ? 26 : 0);
        for (Widget* w : ks) {
            if (stretch) w->w = c->w - 2 * pad;
            w->y = y;
            w->x = cross == 0 ? pad : cross == 1 ? (c->w - w->w) / 2 : c->w - pad - w->w;
            y += w->h + gap;
        }
        c->contentH = y - gap + pad;
    } else if (c->layout == "row") {
        double x = pad;
        for (Widget* w : ks) {
            if (stretch) w->h = c->h - 2 * pad;
            w->x = x;
            w->y = cross == 0 ? pad : cross == 1 ? (c->h - w->h) / 2 : c->h - pad - w->h;
            x += w->w + gap;
        }
    } else if (c->layout == "grid") {
        int cols = std::max(1, c->cols);
        std::vector<double> cw(static_cast<size_t>(cols), 0), rh;
        for (size_t i = 0; i < ks.size(); ++i) {
            size_t col = i % static_cast<size_t>(cols), row = i / static_cast<size_t>(cols);
            if (rh.size() <= row) rh.push_back(0);
            cw[col] = std::max(cw[col], ks[i]->w);
            rh[row] = std::max(rh[row], ks[i]->h);
        }
        if (stretch) { double avail = (c->w - 2 * pad - gap * (cols - 1)) / cols; for (auto& v : cw) v = avail; }
        std::vector<double> cx(static_cast<size_t>(cols), pad);
        for (size_t i = 1; i < cx.size(); ++i) cx[i] = cx[i - 1] + cw[i - 1] + gap;
        std::vector<double> ry(rh.size(), pad);
        for (size_t i = 1; i < ry.size(); ++i) ry[i] = ry[i - 1] + rh[i - 1] + gap;
        for (size_t i = 0; i < ks.size(); ++i) {
            size_t col = i % static_cast<size_t>(cols), row = i / static_cast<size_t>(cols);
            if (stretch) ks[i]->w = cw[col];
            ks[i]->x = cx[col]; ks[i]->y = ry[row];
        }
        c->contentH = (ry.empty() ? 0 : ry.back() + rh.back()) + pad;
    } else if (c->layout == "flow") {
        double x = pad, y = pad, rowH = 0;
        for (Widget* w : ks) {
            if (x + w->w > c->w - pad && x > pad) { x = pad; y += rowH + gap; rowH = 0; }
            w->x = x; w->y = y;
            x += w->w + gap;
            rowH = std::max(rowH, w->h);
        }
        c->contentH = y + rowH + pad;
    } else if (c->layout == "center") {
        for (Widget* w : ks) { w->x = (c->w - w->w) / 2; w->y = (c->h - w->h) / 2; }
    } else if (c->layout == "stack") {
        for (Widget* w : ks) { w->x = pad; w->y = pad; w->w = c->w - 2 * pad; w->h = c->h - 2 * pad; }
    }
}

static void applyAnchors(Widget* c, double oldW, double oldH) {
    for (int64_t k : c->kids) {
        Widget* w = W(k);
        if (!w || !w->anchor) continue;
        bool l = w->anchor & 1, r = w->anchor & 2, t = w->anchor & 4, b = w->anchor & 8;
        if (r && !l) w->x = c->w - w->w - w->mRight;
        else if (r && l) w->w = std::max(1.0, c->w - w->x - w->mRight);
        if (b && !t) w->y = c->h - w->h - w->mBottom;
        else if (b && t) w->h = std::max(1.0, c->h - w->y - w->mBottom);
        (void)oldW; (void)oldH;
        if (w->kind == K_Canvas && (static_cast<int>(w->w) != w->cw || static_cast<int>(w->h) != w->ch)) {
            // Canvas keeps its surface; recreated lazily on next use.
        }
        applyAnchors(w, w->w, w->h);
    }
}

static void layoutAll() {
    if (!g_layoutDirty) return;
    g_layoutDirty = false;
    for (auto& kv : G.widgets) {
        Widget* w = kv.second;
        if (w->layout.empty()) continue;
        layoutContainer(w);
    }
}

// ----- backgrounds --------------------------------------------------------------------

static uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16; return x; }
static double rnd(uint32_t seed, int k) { return (hash32(seed * 2654435761u + static_cast<uint32_t>(k) * 97u) & 0xFFFF) / 65535.0; }

static void drawBackground(cairo_t* cr, int W, int H) {
    const Theme& T = g_theme;
    double t = nowSec() - G.t0;
    std::string kind = G.bgPattern.empty() ? T.bgKind : G.bgPattern;
    cairo_rectangle(cr, 0, 0, W, H);
    if (kind == "solid") { setCol(cr, T.bg1); cairo_fill(cr); }
    else {
        cairo_pattern_t* p = cairo_pattern_create_linear(0, 0, 0, H);
        Col a = colOf(T.bg1), b = colOf(T.bg2);
        cairo_pattern_add_color_stop_rgba(p, 0, a.r, a.g, a.b, 1);
        cairo_pattern_add_color_stop_rgba(p, 1, b.r, b.g, b.b, 1);
        cairo_set_source(cr, p); cairo_fill(cr); cairo_pattern_destroy(p);
    }
    if (kind == "aero") {
        cairo_pattern_t* sun = cairo_pattern_create_radial(W * 0.2, -H * 0.1, 0, W * 0.2, -H * 0.1, std::max(W, H) * 0.9);
        cairo_pattern_add_color_stop_rgba(sun, 0, 1, 1, 1, 0.85);
        cairo_pattern_add_color_stop_rgba(sun, 1, 1, 1, 1, 0);
        cairo_rectangle(cr, 0, 0, W, H); cairo_set_source(cr, sun); cairo_fill(cr); cairo_pattern_destroy(sun);
        for (int i = 0; i < 14; ++i) {
            double r = 14 + rnd(1, i) * 60;
            double bx = rnd(2, i) * W + std::sin(t * 0.25 + i) * 12, by = std::fmod(rnd(3, i) * H - t * (5 + rnd(4, i) * 9) + H * 2, H + r * 2) - r;
            cairo_pattern_t* bp = cairo_pattern_create_radial(bx - r * 0.3, by - r * 0.35, r * 0.05, bx, by, r);
            cairo_pattern_add_color_stop_rgba(bp, 0, 1, 1, 1, 0.8);
            cairo_pattern_add_color_stop_rgba(bp, 0.55, 0.75, 0.95, 1, 0.18);
            cairo_pattern_add_color_stop_rgba(bp, 1, 0.6, 0.9, 1, 0.45);
            cairo_new_sub_path(cr); cairo_arc(cr, bx, by, r, 0, 2 * M_PI); cairo_set_source(cr, bp); cairo_fill(cr); cairo_pattern_destroy(bp);
            cairo_new_sub_path(cr); cairo_arc(cr, bx, by, r - 0.5, 0, 2 * M_PI); cairo_set_line_width(cr, 1); cairo_set_source_rgba(cr, 1, 1, 1, 0.55); cairo_stroke(cr);
        }
        cairo_move_to(cr, 0, H); cairo_line_to(cr, 0, H * 0.86);
        cairo_curve_to(cr, W * 0.25, H * 0.78, W * 0.55, H * 0.95, W, H * 0.82);
        cairo_line_to(cr, W, H); cairo_close_path(cr);
        cairo_pattern_t* gp = cairo_pattern_create_linear(0, H * 0.8, 0, H);
        cairo_pattern_add_color_stop_rgba(gp, 0, 0.55, 0.85, 0.25, 0.95);
        cairo_pattern_add_color_stop_rgba(gp, 1, 0.15, 0.5, 0.15, 1);
        cairo_set_source(cr, gp); cairo_fill(cr); cairo_pattern_destroy(gp);
    } else if (kind == "dots") {
        for (int y = 12; y < H; y += 24) for (int x = 12 + ((y / 24) % 2) * 12; x < W; x += 24) { cairo_new_sub_path(cr); cairo_arc(cr, x, y, 2, 0, 2 * M_PI); setCol(cr, T.dim, 0.25); cairo_fill(cr); }
    } else if (kind == "grid") {
        cairo_set_line_width(cr, 1);
        for (int x = 0; x < W; x += 32) { cairo_move_to(cr, x + .5, 0); cairo_line_to(cr, x + .5, H); }
        for (int y = 0; y < H; y += 32) { cairo_move_to(cr, 0, y + .5); cairo_line_to(cr, W, y + .5); }
        setCol(cr, T.accent, 0.10); cairo_stroke(cr);
    } else if (kind == "stripes") {
        for (int x = -H; x < W; x += 36) { cairo_move_to(cr, x, H); cairo_line_to(cr, x + H, 0); cairo_line_to(cr, x + H + 14, 0); cairo_line_to(cr, x + 14, H); cairo_close_path(cr); setCol(cr, T.accent, 0.08); cairo_fill(cr); }
    } else if (kind == "stars") {
        for (int i = 0; i < 120; ++i) { double tw = 0.5 + 0.5 * std::sin(t * (0.5 + rnd(7, i)) + i); cairo_new_sub_path(cr); cairo_arc(cr, rnd(5, i) * W, rnd(6, i) * H, 0.6 + rnd(8, i) * 1.2, 0, 2 * M_PI); cairo_set_source_rgba(cr, 1, 1, 1, 0.3 + 0.6 * tw); cairo_fill(cr); }
    } else if (kind == "maximal") {
        static const int64_t pal[] = {0xFF4DA6, 0x00C2FF, 0x4DFFB8, 0xFF3D00, 0x7B2DFF, 0xFFFFFF};
        for (int i = 0; i < 26; ++i) {
            double x = rnd(11, i) * W, y = rnd(12, i) * H, s = 18 + rnd(13, i) * 70;
            int64_t c = pal[hash32(static_cast<uint32_t>(i)) % 6];
            int shape = static_cast<int>(hash32(static_cast<uint32_t>(i) + 99) % 4);
            cairo_save(cr);
            cairo_translate(cr, x, y); cairo_rotate(cr, rnd(14, i) * 6.28 + t * 0.1 * (i % 2 ? 1 : -1));
            if (shape == 0) { cairo_new_sub_path(cr); cairo_arc(cr, 0, 0, s / 2, 0, 2 * M_PI); }
            else if (shape == 1) cairo_rectangle(cr, -s / 2, -s / 2, s, s);
            else if (shape == 2) { cairo_move_to(cr, 0, -s / 2); cairo_line_to(cr, s / 2, s / 2); cairo_line_to(cr, -s / 2, s / 2); cairo_close_path(cr); }
            else { cairo_set_line_width(cr, 5); for (int k = 0; k < 4; ++k) { cairo_move_to(cr, -s / 2 + k * s / 3, -s / 2); cairo_line_to(cr, -s / 2 + k * s / 3, s / 2); } setCol(cr, c); cairo_stroke(cr); cairo_restore(cr); continue; }
            setCol(cr, c, 0.85); cairo_fill_preserve(cr); cairo_set_line_width(cr, 3); setCol(cr, 0x1A1A1A); cairo_stroke(cr);
            cairo_restore(cr);
        }
    }
    if (!G.bgImage.empty()) {
        cairo_surface_t* s = loadImage(G.bgImage);
        if (s) {
            double iw = cairo_image_surface_get_width(s), ih = cairo_image_surface_get_height(s), sc = std::max(W / iw, H / ih);
            cairo_save(cr);
            cairo_translate(cr, (W - iw * sc) / 2, (H - ih * sc) / 2); cairo_scale(cr, sc, sc);
            cairo_set_source_surface(cr, s, 0, 0); cairo_paint(cr); cairo_restore(cr);
        }
    }
}

// ----- overlay: dropdown popup, modal dimming, tooltips, toasts ----------------------------

static double dropdownItemH(const Widget* w) { return std::max(26.0, lineHeight(fontOf(w)) + 8); }

static void drawDropdownPopup(cairo_t* cr) {
    Widget* w = W(G.openDropdown);
    if (!w || !w->open) return;
    double x, y; absPos(w, x, y);
    double ih = dropdownItemH(w), h = ih * static_cast<double>(w->items.size()) + 4;
    double py = y + w->h + 2;
    if (py + h > G.H) py = std::max(0.0, y - h - 2);
    FontSpec f = fontOf(w);
    drawShadow(cr, x, py, w->w, h, 6, 12, 0, 4, packCol(0, 0, 0, 0.35));
    pathRound(cr, x, py, w->w, h, 6);
    setCol(cr, mixCol(g_theme.inputBg, g_theme.panel1, 0.0)); cairo_fill_preserve(cr);
    cairo_set_line_width(cr, 1); setCol(cr, g_theme.inputBorder); cairo_stroke(cr);
    for (size_t i = 0; i < w->items.size(); ++i) {
        double iy = py + 2 + ih * static_cast<double>(i);
        bool hot = G.mouseX >= x && G.mouseX < x + w->w && G.mouseY >= iy && G.mouseY < iy + ih;
        bool sel = static_cast<int>(i) == w->sel;
        if (hot || sel) { pathRound(cr, x + 2, iy, w->w - 4, ih, 4); setCol(cr, g_theme.accent, hot ? 1.0 : 0.35); cairo_fill(cr); }
        drawLines(cr, {w->items[i]}, f, x + 10, iy, w->w - 20, ih, 0, 1, hot ? g_theme.accentText : g_theme.text, 1, false);
    }
}

static std::string tooltipText(int64_t id) { Widget* w = W(id); return w ? w->tooltip : ""; }

static void drawOverlays(cairo_t* cr) {
    drawDropdownPopup(cr);
    double now = nowSec();
    if (G.tipFor && now - G.hoverSince > 0.55) {
        std::string tip = tooltipText(G.tipFor);
        if (!tip.empty()) {
            FontSpec f; f.family = g_theme.font; f.size = std::max(12.0, g_theme.fontSize - 2);
            auto lines = wrapLines(tip, f, 280);
            double tw = 0; for (auto& l : lines) tw = std::max(tw, textWidth(l, f));
            double th = lineHeight(f) * static_cast<double>(lines.size()) + 10;
            double x = std::min(G.mouseX + 14, G.W - tw - 20), y = std::min(G.mouseY + 18, G.H - th - 4);
            pathRound(cr, x, y, tw + 16, th, 6); setCol(cr, 0x111827, 0.92); cairo_fill(cr);
            drawLines(cr, lines, f, x + 8, y + 5, tw, th - 10, 0, 0, 0xFFFFFF, 1, false);
        }
    }
    int ti = 0;
    for (auto& t : G.toasts) {
        FontSpec f; f.family = g_theme.font; f.size = g_theme.fontSize;
        double tw = textWidth(t.text, f) + 36, th = 38;
        double left = t.until - now, a = std::clamp(left * 4, 0.0, 1.0);
        double x = (G.W - tw) / 2, y = G.H - 70 - ti * 48 + (1 - a) * 12;
        drawShadow(cr, x, y, tw, th, th / 2, 12, 0, 4, packCol(0, 0, 0, 0.4 * a));
        pathRound(cr, x, y, tw, th, th / 2); setCol(cr, 0x111827, 0.92 * a); cairo_fill(cr);
        drawLines(cr, {t.text}, f, x, y, tw, th, 1, 1, 0xFFFFFF, a, false);
        ++ti;
    }
}

static void drawScreen(cairo_t* cr, const std::string& screen, bool modalOnly) {
    int64_t rid = screenRoot(screen);
    Widget* root = W(rid);
    if (!root) return;
    for (int64_t k : root->kids) {
        Widget* c = W(k);
        if (!c || !c->visible || c->modal != modalOnly) continue;
        double x, y; absPos(c, x, y);
        drawWidget(cr, c, x, y);
    }
}

static void callAllCanvasDraw();

static void drawFrame(cairo_t* cr, int W, int H) {
    drawBackground(cr, W, H);
    callAllCanvasDraw();
    drawScreen(cr, G.curScreen, false);
    if (G.modalDepth > 0) {
        cairo_rectangle(cr, 0, 0, W, H); cairo_set_source_rgba(cr, 0, 0, 0, 0.45); cairo_fill(cr);
        drawScreen(cr, "__modal", true);
    }
    drawOverlays(cr);
}

// ----- hit testing ------------------------------------------------------------------------

static bool focusable(const Widget* w) {
    switch (w->kind) {
        case K_Button: case K_Check: case K_Radio: case K_Switch: case K_Slider: case K_TextBox: case K_TextArea:
        case K_Dropdown: case K_List: case K_Spin: case K_Link: return true;
        default: return false;
    }
}

static int64_t hitTest(Widget* c, double mx, double my, bool modalOnly) {
    for (size_t i = c->kids.size(); i-- > 0;) {
        Widget* w = W(c->kids[i]);
        if (!w || !w->visible) continue;
        if (c->kind == K_Panel && c->parent == 0) { /* root */ }
        if (G.modalDepth > 0 && c->parent == 0 && w->modal != modalOnly) continue;
        double x, y; absPos(w, x, y);
        bool inside = mx >= x && mx < x + w->w && my >= y && my < y + w->h;
        if (w->kind == K_Panel || w->kind == K_Tabs) {
            bool clips = w->clip || w->scrollable || w->kind == K_Tabs;
            if (!inside && clips) continue;
            int64_t r = hitTest(w, mx, my, modalOnly);
            if (r) return r;
            if (inside && wnum(w, "transparent", 0) < 0.5) return w->id;
            if (inside && w->cb.size()) return w->id;
            if (inside && w->kind == K_Tabs) return w->id;
            continue;
        }
        if (inside) return w->id;
    }
    return 0;
}

static int64_t hitAt(double mx, double my) {
    if (G.openDropdown) {
        Widget* d = W(G.openDropdown);
        if (d && d->open) {
            double x, y; absPos(d, x, y);
            double ih = dropdownItemH(d), h = ih * static_cast<double>(d->items.size()) + 4;
            double py = y + d->h + 2;
            if (py + h > G.H) py = std::max(0.0, y - h - 2);
            if (mx >= x && mx < x + d->w && my >= py && my < py + h) return d->id;
        }
    }
    Widget* root = W(screenRoot(G.modalDepth > 0 ? "__modal" : G.curScreen));
    return root ? hitTest(root, mx, my, G.modalDepth > 0) : 0;
}

// ----- callbacks ----------------------------------------------------------------------------

typedef void (*PFnI)(int64_t);
typedef void (*PFnD)(double);
typedef void (*PFn0)();

static void callFn(void* fn, int64_t arg) { if (fn) reinterpret_cast<PFnI>(fn)(arg); }

static void fire(Widget* w, const char* ev) {
    auto it = w->cb.find(ev);
    if (it != w->cb.end() && it->second) callFn(it->second, w->id);
}

static void fireWin(const char* ev, int64_t arg) {
    auto it = G.winCb.find(ev);
    if (it != G.winCb.end() && it->second) callFn(it->second, arg);
}

static void showScreenInternal(const std::string& name, bool pushHistory);

static void callAllCanvasDraw() {
    std::vector<Widget*> cs;
    for (auto& kv : G.widgets) if (kv.second->kind == K_Canvas && kv.second->cb.count("draw") && effVisible(kv.second)) cs.push_back(kv.second);
    for (Widget* c : cs) fire(c, "draw");
}

// ----- screens ------------------------------------------------------------------------------

static void showScreenInternal(const std::string& name, bool pushHistory) {
    screenRoot(name);
    if (name == G.curScreen) return;
    if (pushHistory) G.history.push_back(G.curScreen);
    G.curScreen = name;
    G.focus = 0; G.openDropdown = 0; G.hot = 0;
    g_layoutDirty = true;
    auto it = G.screenShow.find(name);
    if (it != G.screenShow.end() && it->second) reinterpret_cast<PFn0>(it->second)();
    dirty();
}

// ----- animations & timers ----------------------------------------------------------------------

static double ease(const std::string& e, double t) {
    t = std::clamp(t, 0.0, 1.0);
    if (e == "linear") return t;
    if (e == "ease_in") return t * t * t;
    if (e == "ease_out") return 1 - std::pow(1 - t, 3);
    if (e == "bounce") {
        double n1 = 7.5625, d1 = 2.75;
        if (t < 1 / d1) return n1 * t * t;
        if (t < 2 / d1) { t -= 1.5 / d1; return n1 * t * t + 0.75; }
        if (t < 2.5 / d1) { t -= 2.25 / d1; return n1 * t * t + 0.9375; }
        t -= 2.625 / d1; return n1 * t * t + 0.984375;
    }
    if (e == "elastic") { if (t == 0 || t == 1) return t; return std::pow(2, -10 * t) * std::sin((t * 10 - 0.75) * (2 * M_PI / 3)) + 1; }
    if (e == "back") { double c1 = 1.70158, c3 = c1 + 1; return 1 + c3 * std::pow(t - 1, 3) + c1 * std::pow(t - 1, 2); }
    return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2;  // ease_in_out
}

static double getProp(Widget* w, const std::string& p) {
    if (p == "x") return w->x; if (p == "y") return w->y; if (p == "w") return w->w; if (p == "h") return w->h;
    if (p == "opacity") return w->opacity; if (p == "value") return w->value; if (p == "scroll") return w->scrollY;
    return 0;
}
static void setProp(Widget* w, const std::string& p, double v) {
    if (p == "x") w->x = v; else if (p == "y") w->y = v; else if (p == "w") w->w = v; else if (p == "h") w->h = v;
    else if (p == "opacity") w->opacity = v; else if (p == "value") w->value = v; else if (p == "scroll") w->scrollY = v;
    g_layoutDirty = true;
}

static bool tickAnimations(double now) {
    bool active = false;
    std::vector<void*> done;
    for (size_t i = 0; i < G.anims.size();) {
        Anim& a = G.anims[i];
        Widget* w = W(a.w);
        if (!w) { G.anims.erase(G.anims.begin() + static_cast<long>(i)); continue; }
        double t = a.dur <= 0 ? 1 : (now - a.t0) / a.dur;
        setProp(w, a.prop, a.from + (a.to - a.from) * ease(a.ease, t));
        if (t >= 1) { setProp(w, a.prop, a.to); if (a.done) done.push_back(a.done); G.anims.erase(G.anims.begin() + static_cast<long>(i)); }
        else { active = true; ++i; }
    }
    for (void* d : done) reinterpret_cast<PFn0>(d)();
    return active || !done.empty();
}

static void tickTimers(double now) {
    std::vector<void*> due;
    for (auto& t : G.timers) {
        if (t.dead || now < t.due) continue;
        due.push_back(t.fn);
        if (t.every > 0) t.due = now + t.every; else t.dead = true;
    }
    G.timers.erase(std::remove_if(G.timers.begin(), G.timers.end(), [](const Timer& t) { return t.dead; }), G.timers.end());
    for (void* f : due) reinterpret_cast<PFn0>(f)();
}

static bool tickHover(double dt) {
    bool moving = false;
    for (auto& kv : G.widgets) {
        Widget* w = kv.second;
        double th = w->hover ? 1 : 0, tp = w->down ? 1 : 0;
        double k = std::min(1.0, dt * 14);
        double nh = w->hoverAnim + (th - w->hoverAnim) * k, np = w->pressAnim + (tp - w->pressAnim) * std::min(1.0, dt * 22);
        if (std::fabs(nh - th) < 0.01) nh = th;
        if (std::fabs(np - tp) < 0.01) np = tp;
        double tk = w->checked ? 1 : 0, nk = w->knob + (tk - w->knob) * std::min(1.0, dt * 14);
        if (std::fabs(nk - tk) < 0.01) nk = tk;
        if (nh != w->hoverAnim || np != w->pressAnim || nk != w->knob) moving = true;
        w->hoverAnim = nh; w->pressAnim = np; w->knob = nk;
    }
    return moving;
}
