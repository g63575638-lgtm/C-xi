// ---------------------------------------------------------------------------
// Part 1: colors, themes, fonts, geometry helpers
// ---------------------------------------------------------------------------

struct Col { double r = 0, g = 0, b = 0, a = 1; };

static Col colOf(int64_t c) {
    Col k;
    k.b = static_cast<double>(c & 0xFF) / 255.0;
    k.g = static_cast<double>((c >> 8) & 0xFF) / 255.0;
    k.r = static_cast<double>((c >> 16) & 0xFF) / 255.0;
    int a = static_cast<int>((c >> 24) & 0xFF);
    k.a = a == 0 ? 1.0 : a / 255.0;
    return k;
}

static int64_t packCol(double r, double g, double b, double a = 1.0) {
    auto cl = [](double v) { return static_cast<int64_t>(std::lround(std::clamp(v, 0.0, 1.0) * 255.0)); };
    int64_t al = a >= 0.999 ? 0 : std::max<int64_t>(1, cl(a));
    return (al << 24) | (cl(r) << 16) | (cl(g) << 8) | cl(b);
}

static int64_t mixCol(int64_t x, int64_t y, double t) {
    Col a = colOf(x), b = colOf(y);
    return packCol(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}

static int64_t withAlpha(int64_t c, double alpha) {
    Col k = colOf(c);
    return packCol(k.r, k.g, k.b, k.a * alpha);
}

static void setCol(cairo_t* cr, int64_t c, double mul = 1.0) {
    Col k = colOf(c);
    cairo_set_source_rgba(cr, k.r, k.g, k.b, k.a * mul);
}

struct Theme {
    std::string name = "light";
    std::string bgKind = "solid";  // solid | gradient | aero | dots | grid | stripes | maximal | stars
    int64_t bg1 = 0xF3F4F6, bg2 = 0xE5E7EB;
    int64_t text = 0x1F2937, dim = 0x6B7280, accent = 0x3B82F6, accentText = 0xFFFFFF;
    int64_t panel1 = 0xFFFFFF, panel2 = 0xFFFFFF, panelBorder = 0xD1D5DB;
    int64_t btn1 = 0xFFFFFF, btn2 = 0xF3F4F6, btnText = 0x111827, btnBorder = 0xD1D5DB;
    int64_t inputBg = 0xFFFFFF, inputBorder = 0xD1D5DB, track = 0xE5E7EB;
    double radius = 8, borderW = 1, shadowBlur = 8, shadowDx = 0, shadowDy = 2;
    int64_t shadowCol = 0x40000000 | 0x000000;
    double gloss = 0, glow = 0;
    bool bevel = false, textShadow = false;
    std::string font = "sans-serif";
    double fontSize = 15;
    bool bold = false;
};

static Theme g_theme;

static void applyTheme(const std::string& n) {
    Theme t;
    t.name = n;
    t.shadowCol = packCol(0, 0, 0, 0.25);
    if (n == "light") {
    } else if (n == "dark") {
        t.bg1 = 0x111827; t.bg2 = 0x1F2937; t.text = 0xF3F4F6; t.dim = 0x9CA3AF; t.accent = 0x60A5FA; t.accentText = 0x0B1220;
        t.panel1 = t.panel2 = 0x1F2937; t.panelBorder = 0x374151; t.btn1 = 0x374151; t.btn2 = 0x2B3544; t.btnText = 0xF9FAFB;
        t.btnBorder = 0x4B5563; t.inputBg = 0x0F172A; t.inputBorder = 0x475569; t.track = 0x374151; t.shadowCol = packCol(0, 0, 0, 0.5);
    } else if (n == "minimal") {
        t.bg1 = t.bg2 = 0xFFFFFF; t.text = 0x111111; t.dim = 0x888888; t.accent = 0x111111; t.accentText = 0xFFFFFF;
        t.panel1 = t.panel2 = 0xFFFFFF; t.panelBorder = 0xDDDDDD; t.btn1 = t.btn2 = 0xFFFFFF; t.btnText = 0x111111; t.btnBorder = 0x111111;
        t.inputBg = 0xFFFFFF; t.inputBorder = 0xBBBBBB; t.track = 0xEEEEEE; t.radius = 0; t.shadowBlur = 0; t.shadowDy = 0;
        t.font = "Helvetica"; t.fontSize = 14;
    } else if (n == "aero" || n == "frutiger") {
        t.name = "aero"; t.bgKind = "aero"; t.bg1 = 0x7FD3FF; t.bg2 = 0xE6F7FF; t.text = 0x0B3A5B; t.dim = 0x3E7CA8;
        t.accent = 0x2DA3F5; t.accentText = 0xFFFFFF; t.panel1 = packCol(1, 1, 1, 0.55); t.panel2 = packCol(0.85, 0.95, 1, 0.35);
        t.panelBorder = packCol(1, 1, 1, 0.9); t.btn1 = 0xBFE9FF; t.btn2 = 0x4FB5F0; t.btnText = 0x063049; t.btnBorder = 0x2B8CC4;
        t.inputBg = packCol(1, 1, 1, 0.9); t.inputBorder = 0x7FB8DC; t.track = packCol(0.2, 0.55, 0.8, 0.25);
        t.radius = 14; t.shadowBlur = 14; t.shadowDy = 4; t.shadowCol = packCol(0.0, 0.25, 0.4, 0.35); t.gloss = 0.55; t.textShadow = true;
        t.font = "Segoe UI, Open Sans, sans-serif"; t.fontSize = 15;
    } else if (n == "glass") {
        t.bgKind = "gradient"; t.bg1 = 0x0F172A; t.bg2 = 0x3B0764; t.text = 0xFFFFFF; t.dim = 0xC4B5FD; t.accent = 0xA78BFA; t.accentText = 0x1E1B4B;
        t.panel1 = packCol(1, 1, 1, 0.14); t.panel2 = packCol(1, 1, 1, 0.06); t.panelBorder = packCol(1, 1, 1, 0.35);
        t.btn1 = packCol(1, 1, 1, 0.28); t.btn2 = packCol(1, 1, 1, 0.1); t.btnText = 0xFFFFFF; t.btnBorder = packCol(1, 1, 1, 0.45);
        t.inputBg = packCol(1, 1, 1, 0.12); t.inputBorder = packCol(1, 1, 1, 0.4); t.track = packCol(1, 1, 1, 0.18);
        t.radius = 16; t.shadowBlur = 20; t.shadowDy = 6; t.shadowCol = packCol(0, 0, 0, 0.4); t.gloss = 0.25;
    } else if (n == "maximal" || n == "maximalist") {
        t.name = "maximal"; t.bgKind = "maximal"; t.bg1 = 0xFFE14D; t.bg2 = 0xFF4DA6; t.text = 0x1A1A1A; t.dim = 0x5B2A86;
        t.accent = 0xFF3D00; t.accentText = 0xFFFFFF; t.panel1 = 0xFFFFFF; t.panel2 = 0xC8FF4D; t.panelBorder = 0x1A1A1A;
        t.btn1 = 0x4DFFB8; t.btn2 = 0x00C2FF; t.btnText = 0x1A1A1A; t.btnBorder = 0x1A1A1A; t.inputBg = 0xFFFDE0; t.inputBorder = 0x1A1A1A;
        t.track = 0xFFFFFF; t.radius = 18; t.borderW = 4; t.shadowBlur = 0; t.shadowDx = 6; t.shadowDy = 6; t.shadowCol = 0x1A1A1A;
        t.bold = true; t.fontSize = 17; t.font = "Impact, Arial Black, sans-serif";
    } else if (n == "retro") {
        t.bg1 = t.bg2 = 0x008080; t.text = 0x000000; t.dim = 0x404040; t.accent = 0x000080; t.accentText = 0xFFFFFF;
        t.panel1 = t.panel2 = 0xC0C0C0; t.panelBorder = 0x000000; t.btn1 = t.btn2 = 0xC0C0C0; t.btnText = 0x000000; t.btnBorder = 0x000000;
        t.inputBg = 0xFFFFFF; t.inputBorder = 0x000000; t.track = 0xC0C0C0; t.radius = 0; t.shadowBlur = 0; t.shadowDy = 0; t.bevel = true;
        t.font = "monospace"; t.fontSize = 14;
    } else if (n == "neon") {
        t.bgKind = "grid"; t.bg1 = 0x07070F; t.bg2 = 0x1A0B2E; t.text = 0xE0F7FF; t.dim = 0x8A7BD6; t.accent = 0x00F0FF; t.accentText = 0x001018;
        t.panel1 = packCol(0.05, 0.03, 0.12, 0.85); t.panel2 = t.panel1; t.panelBorder = 0xFF2BD6; t.btn1 = 0x15082B; t.btn2 = 0x0B0418;
        t.btnText = 0x00F0FF; t.btnBorder = 0x00F0FF; t.inputBg = 0x0B0418; t.inputBorder = 0xFF2BD6; t.track = 0x2A1450;
        t.radius = 6; t.borderW = 2; t.shadowBlur = 0; t.shadowDy = 0; t.glow = 1; t.font = "monospace"; t.fontSize = 15;
    } else if (n == "terminal") {
        t.bg1 = t.bg2 = 0x000000; t.text = 0x33FF66; t.dim = 0x1E9944; t.accent = 0x33FF66; t.accentText = 0x000000;
        t.panel1 = t.panel2 = 0x020A04; t.panelBorder = 0x33FF66; t.btn1 = t.btn2 = 0x000000; t.btnText = 0x33FF66; t.btnBorder = 0x33FF66;
        t.inputBg = 0x000000; t.inputBorder = 0x1E9944; t.track = 0x0B2A12; t.radius = 0; t.shadowBlur = 0; t.shadowDy = 0;
        t.font = "monospace"; t.fontSize = 15;
    } else if (n == "paper") {
        t.bg1 = 0xF4ECD8; t.bg2 = 0xEADFC4; t.text = 0x3B2F1E; t.dim = 0x8A7757; t.accent = 0xB45309; t.accentText = 0xFFFFFF;
        t.panel1 = 0xFBF6E9; t.panel2 = 0xFBF6E9; t.panelBorder = 0xC9B88F; t.btn1 = 0xFBF6E9; t.btn2 = 0xF0E6CB; t.btnText = 0x3B2F1E;
        t.btnBorder = 0xB8A47A; t.inputBg = 0xFFFBF0; t.inputBorder = 0xC9B88F; t.track = 0xE0D2AE; t.radius = 3;
        t.font = "Georgia, serif"; t.fontSize = 16;
    } else if (n == "pastel") {
        t.bgKind = "gradient"; t.bg1 = 0xFFE5F1; t.bg2 = 0xDDEBFF; t.text = 0x4A4063; t.dim = 0x9A8FB5; t.accent = 0xFF8FB8; t.accentText = 0xFFFFFF;
        t.panel1 = packCol(1, 1, 1, 0.75); t.panel2 = t.panel1; t.panelBorder = 0xFFD0E4; t.btn1 = 0xFFF2F8; t.btn2 = 0xFFD9EA;
        t.btnText = 0x4A4063; t.btnBorder = 0xFFB8D6; t.inputBg = 0xFFFFFF; t.inputBorder = 0xFFC8DE; t.track = 0xF2D9E8; t.radius = 18;
        t.shadowBlur = 12; t.shadowDy = 4; t.shadowCol = packCol(0.8, 0.4, 0.6, 0.25); t.fontSize = 15;
    } else if (n == "sunset") {
        t.bgKind = "gradient"; t.bg1 = 0xFF7E5F; t.bg2 = 0x3D1E6D; t.text = 0xFFFFFF; t.dim = 0xFFD9C7; t.accent = 0xFFC93C; t.accentText = 0x3D1E6D;
        t.panel1 = packCol(0.1, 0.02, 0.2, 0.35); t.panel2 = t.panel1; t.panelBorder = packCol(1, 1, 1, 0.3); t.btn1 = 0xFFB347;
        t.btn2 = 0xFF6B6B; t.btnText = 0xFFFFFF; t.btnBorder = packCol(1, 1, 1, 0.5); t.inputBg = packCol(1, 1, 1, 0.18);
        t.inputBorder = packCol(1, 1, 1, 0.5); t.track = packCol(1, 1, 1, 0.25); t.radius = 20; t.shadowBlur = 16; t.shadowDy = 6; t.gloss = 0.2;
    } else {
        cxi_raise_cstr(("unknown theme '" + n + "' (available: light, dark, minimal, aero, glass, maximal, retro, neon, terminal, paper, pastel, sunset)").c_str());
    }
    g_theme = t;
}

struct FontSpec {
    std::string family = "sans-serif";
    double size = 15;
    bool bold = false, italic = false;
};

static std::vector<std::string> splitFamilies(const std::string& f) {
    std::vector<std::string> r;
    std::string cur;
    for (char c : f) { if (c == ',') { r.push_back(cur); cur.clear(); } else cur.push_back(c); }
    r.push_back(cur);
    for (auto& s : r) {
        size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
        s = a == std::string::npos ? "" : s.substr(a, b - a + 1);
    }
    return r;
}

static std::string pickFamily(const std::string& spec) {
    static std::map<std::string, std::string> cache;
    auto it = cache.find(spec);
    if (it != cache.end()) return it->second;
    std::string chosen = "sans-serif";
#ifdef CXI_GUI_COCOA
    for (const std::string& fam : splitFamilies(spec)) {   // CoreText resolves the names itself (and falls back to a default font)
        if (!fam.empty()) { chosen = fam; break; }
    }
    cache[spec] = chosen;
    return chosen;
#endif
    for (const std::string& fam : splitFamilies(spec)) {
        if (fam.empty()) continue;
        if (fam == "sans-serif" || fam == "serif" || fam == "monospace") { chosen = fam; break; }
        std::string cmd = "fc-list \"" + fam + "\" family 2>/dev/null | head -1";
        FILE* p = popen(cmd.c_str(), "r");
        char buf[256] = {0};
        bool ok = p && fgets(buf, sizeof buf, p) && buf[0];
        if (p) pclose(p);
        if (ok) { chosen = fam; break; }
    }
    cache[spec] = chosen;
    return chosen;
}

static void applyFont(cairo_t* cr, const FontSpec& f) {
    cairo_select_font_face(cr, pickFamily(f.family).c_str(), f.italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                           f.bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, f.size);
}

static cairo_t* scratch() {
    static cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 8, 8);
    static cairo_t* c = cairo_create(s);
    return c;
}

static double textWidth(const std::string& t, const FontSpec& f) {
    cairo_t* cr = scratch();
    applyFont(cr, f);
    cairo_text_extents_t e;
    cairo_text_extents(cr, t.c_str(), &e);
    return e.x_advance;
}

static double lineHeight(const FontSpec& f) { return f.size * 1.32; }

static std::vector<std::string> wrapLines(const std::string& t, const FontSpec& f, double width) {
    std::vector<std::string> out;
    std::string cur;
    auto flushPara = [&](const std::string& para) {
        if (width <= 0) { out.push_back(para); return; }
        std::string line;
        std::istringstream is(para);
        std::string w;
        bool any = false;
        while (is >> w) {
            std::string tryLine = line.empty() ? w : line + " " + w;
            if (!line.empty() && textWidth(tryLine, f) > width) { out.push_back(line); line = w; }
            else line = tryLine;
            any = true;
        }
        if (any || para.empty()) out.push_back(line);
    };
    for (char c : t) { if (c == '\n') { flushPara(cur); cur.clear(); } else cur.push_back(c); }
    flushPara(cur);
    return out;
}

static void pathRound(cairo_t* cr, double x, double y, double w, double h, double r) {
    r = std::max(0.0, std::min(r, std::min(w, h) / 2));
    cairo_new_sub_path(cr);
    if (r <= 0.01) { cairo_rectangle(cr, x, y, w, h); return; }
    const double d = M_PI / 180.0;
    cairo_arc(cr, x + w - r, y + r, r, -90 * d, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, 90 * d);
    cairo_arc(cr, x + r, y + h - r, r, 90 * d, 180 * d);
    cairo_arc(cr, x + r, y + r, r, 180 * d, 270 * d);
    cairo_close_path(cr);
}

static void drawShadow(cairo_t* cr, double x, double y, double w, double h, double r, double blur, double dx, double dy, int64_t col) {
    if (colOf(col).a <= 0.01) return;
    if (blur <= 0.5) {
        pathRound(cr, x + dx, y + dy, w, h, r);
        setCol(cr, col);
        cairo_fill(cr);
        return;
    }
    int steps = std::clamp(static_cast<int>(blur), 2, 14);
    for (int i = steps; i >= 1; --i) {
        double grow = blur * i / steps;
        double a = 1.0 / (steps * 1.8);
        pathRound(cr, x + dx - grow / 2, y + dy - grow / 2, w + grow, h + grow, r + grow / 2);
        setCol(cr, col, a * 2.2 / std::max(1.0, steps / 6.0) );
        cairo_fill(cr);
    }
}
