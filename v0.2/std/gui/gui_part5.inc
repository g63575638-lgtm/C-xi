// ---------------------------------------------------------------------------
// Part 5: public API (extern "C"). Signatures are scanned by tools/gen_sigs.py,
// so keep each function on a single line starting at column 0:
//   <ret> cxi_gui_<name>(<params>) {
// Types: int64_t=i64 double=f64 cxbool=bool cxchar=char CxiStr*=str
//        CxFn0=fn() CxFnI=fn(i64) CxFnF=fn(f64) CxStrList=list<str> CxF64List=list<f64>
// ---------------------------------------------------------------------------

typedef int32_t cxbool;
typedef int32_t cxchar;
typedef void* CxFn0;
typedef void* CxFnI;
typedef void* CxFnF;
typedef void* CxStrList;
typedef void* CxF64List;

#define NEED(id) Widget* w = needW(id); if (!w) return
#define NEEDR(id, r) Widget* w = needW(id); if (!w) return r
static bool B(cxbool v) { return (v & 0xFF) != 0; }

static std::vector<std::string> strList(void* l) {
    std::vector<std::string> v;
    CxiList* list = static_cast<CxiList*>(l);
    if (list) for (int64_t i = 0; i < list->len; ++i) v.push_back(S(*reinterpret_cast<CxiStr**>(list->data + i * list->elemSize)));
    return v;
}

static std::vector<double> f64List(void* l) {
    std::vector<double> v;
    CxiList* list = static_cast<CxiList*>(l);
    if (list) for (int64_t i = 0; i < list->len; ++i) v.push_back(*reinterpret_cast<double*>(list->data + i * list->elemSize));
    return v;
}

static Widget* make(Kind k, double x, double y, double w, double h) {
    if (!G.open && G.widgets.empty()) ensureRoots();
    return newWidget(k, x, y, w, h);
}

extern "C" {

// ----- application / window -------------------------------------------------------------

int64_t cxi_gui_window(CxiStr* title, int64_t w, int64_t h) {
    G.title = S(title); G.W = static_cast<int>(std::max<int64_t>(80, w)); G.H = static_cast<int>(std::max<int64_t>(60, h));
    if (g_theme.name.empty()) applyTheme("light");
    ensureRoots();
#ifdef CXI_GUI_COCOA
    if (G.open && !G.headless) { cxi_pf_set_title(G.title.c_str()); cxi_pf_set_size(G.W, G.H); }
#else
    if (G.open && !G.headless) { XStoreName(G.dpy, G.win, G.title.c_str()); XResizeWindow(G.dpy, G.win, static_cast<unsigned>(G.W), static_cast<unsigned>(G.H)); }
#endif
    if (G.open && G.headless) { cairo_surface_destroy(G.offsurf); G.offsurf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, G.W, G.H); }
    resizeRoots(G.W, G.H);
    dirty();
    return 1;
}
#ifdef CXI_GUI_COCOA
void cxi_gui_window_title(CxiStr* t) { G.title = S(t); if (G.open && !G.headless) cxi_pf_set_title(G.title.c_str()); }
#else
void cxi_gui_window_title(CxiStr* t) { G.title = S(t); if (G.open && !G.headless) XStoreName(G.dpy, G.win, G.title.c_str()); }
#endif
void cxi_gui_window_size(int64_t w, int64_t h) { cxi_gui_window(cxi_str_of(G.title), w, h); }
int64_t cxi_gui_window_width() { return G.W; }
int64_t cxi_gui_window_height() { return G.H; }
void cxi_gui_window_resizable(cxbool b) { G.resizable = B(b); }
#ifdef CXI_GUI_COCOA
void cxi_gui_window_move(int64_t x, int64_t y) { if (G.open && !G.headless) cxi_pf_move(static_cast<int>(x), static_cast<int>(y)); }
void cxi_gui_window_fullscreen(cxbool b) {
    G.fullscreen = B(b);
    if (!G.open) openWindow();
    if (G.headless) return;
    cxi_pf_fullscreen(G.fullscreen ? 1 : 0);
}
#else
void cxi_gui_window_move(int64_t x, int64_t y) { if (G.open && !G.headless) XMoveWindow(G.dpy, G.win, static_cast<int>(x), static_cast<int>(y)); }
void cxi_gui_window_fullscreen(cxbool b) {
    G.fullscreen = B(b);
    if (!G.open) openWindow();
    if (G.headless) return;
    XEvent e = {};
    e.type = ClientMessage; e.xclient.window = G.win; e.xclient.message_type = XInternAtom(G.dpy, "_NET_WM_STATE", False); e.xclient.format = 32;
    e.xclient.data.l[0] = G.fullscreen ? 1 : 0; e.xclient.data.l[1] = static_cast<long>(XInternAtom(G.dpy, "_NET_WM_STATE_FULLSCREEN", False));
    XSendEvent(G.dpy, DefaultRootWindow(G.dpy), False, SubstructureNotifyMask | SubstructureRedirectMask, &e);
    XFlush(G.dpy);
}
#endif
void cxi_gui_gui_run() { runLoop(); closeWindow(); }
void cxi_gui_gui_quit() { G.quit = true; }
cxbool cxi_gui_gui_step() { return loopOnce(0.001) ? 1 : 0; }
cxbool cxi_gui_gui_available() { return 1; }
void cxi_gui_gui_headless(cxbool b) { if (!G.open) G.headless = B(b); }
cxbool cxi_gui_screenshot(CxiStr* path) { return saveScreenshot(S(path)) ? 1 : 0; }
int64_t cxi_gui_frame_count() { return G.frames; }
double cxi_gui_delta_time() { return G.frameDt; }
double cxi_gui_fps() { return G.frameDt > 0 ? 1.0 / G.frameDt : 0; }
double cxi_gui_gui_time() { return nowSec() - G.t0; }
void cxi_gui_redraw() { dirty(); }

// ----- themes and backgrounds ----------------------------------------------------------------

void cxi_gui_theme(CxiStr* name) { applyTheme(S(name)); G.bgPattern.clear(); dirty(); }
CxiStr* cxi_gui_theme_name() { return cxi_str_of(g_theme.name); }
void cxi_gui_theme_color(CxiStr* key, int64_t c) {
    std::string k = S(key); Theme& t = g_theme;
    if (k == "bg" || k == "bg1") t.bg1 = c; else if (k == "bg2") t.bg2 = c; else if (k == "text") t.text = c; else if (k == "dim") t.dim = c;
    else if (k == "accent") t.accent = c; else if (k == "accent_text") t.accentText = c; else if (k == "panel") t.panel1 = t.panel2 = c; else if (k == "panel2") t.panel2 = c;
    else if (k == "panel_border") t.panelBorder = c; else if (k == "button") t.btn1 = t.btn2 = c; else if (k == "button2") t.btn2 = c;
    else if (k == "button_text") t.btnText = c; else if (k == "button_border") t.btnBorder = c; else if (k == "input") t.inputBg = c;
    else if (k == "input_border") t.inputBorder = c; else if (k == "track") t.track = c; else if (k == "shadow") t.shadowCol = c;
    else cxi_raise_cstr(("unknown theme color '" + k + "'").c_str());
    dirty();
}
void cxi_gui_theme_number(CxiStr* key, double v) {
    std::string k = S(key); Theme& t = g_theme;
    if (k == "radius") t.radius = v; else if (k == "border") t.borderW = v; else if (k == "shadow_blur") t.shadowBlur = v; else if (k == "shadow_dx") t.shadowDx = v;
    else if (k == "shadow_dy") t.shadowDy = v; else if (k == "gloss") t.gloss = v; else if (k == "glow") t.glow = v; else if (k == "font_size") t.fontSize = v;
    else if (k == "bevel") t.bevel = v > 0.5; else if (k == "text_shadow") t.textShadow = v > 0.5; else if (k == "bold") t.bold = v > 0.5;
    else cxi_raise_cstr(("unknown theme number '" + k + "'").c_str());
    dirty();
}
void cxi_gui_theme_font(CxiStr* family, double size) { g_theme.font = S(family); if (size > 0) g_theme.fontSize = size; dirty(); }
void cxi_gui_background(int64_t c1, int64_t c2) { g_theme.bg1 = c1; g_theme.bg2 = c2; if (g_theme.bgKind == "aero" || g_theme.bgKind == "maximal" || g_theme.bgKind == "stars") g_theme.bgKind = "gradient"; G.bgPattern.clear(); dirty(); }
void cxi_gui_background_pattern(CxiStr* kind) { G.bgPattern = S(kind); dirty(); }
void cxi_gui_background_image(CxiStr* path) { G.bgImage = S(path); dirty(); }

// ----- colors --------------------------------------------------------------------------------------

int64_t cxi_gui_color(int64_t r, int64_t g, int64_t b) { return (std::clamp<int64_t>(r, 0, 255) << 16) | (std::clamp<int64_t>(g, 0, 255) << 8) | std::clamp<int64_t>(b, 0, 255); }
int64_t cxi_gui_rgba(int64_t r, int64_t g, int64_t b, int64_t a) { return packCol(r / 255.0, g / 255.0, b / 255.0, a / 255.0); }
int64_t cxi_gui_hsl(double h, double s, double l) {
    h = std::fmod(std::fmod(h, 360.0) + 360.0, 360.0) / 360.0;
    auto f = [&](double n) { double k = std::fmod(n + h * 12, 12.0); double a = s * std::min(l, 1 - l); return l - a * std::max(-1.0, std::min({k - 3, 9 - k, 1.0})); };
    return packCol(f(0), f(8), f(4));
}
int64_t cxi_gui_color_hex(CxiStr* hex) {
    std::string t = S(hex);
    if (!t.empty() && t[0] == '#') t.erase(0, 1);
    if (t.size() == 3) { std::string u; for (char c : t) { u += c; u += c; } t = u; }
    return static_cast<int64_t>(strtoll(t.c_str(), nullptr, 16)) & 0xFFFFFF;
}
int64_t cxi_gui_color_mix(int64_t a, int64_t b, double t) { return mixCol(a, b, t); }
int64_t cxi_gui_lighten(int64_t c, double amt) { return mixCol(c, 0xFFFFFF, std::clamp(amt, 0.0, 1.0)); }
int64_t cxi_gui_darken(int64_t c, double amt) { return mixCol(c, 0x000000, std::clamp(amt, 0.0, 1.0)); }
int64_t cxi_gui_with_alpha(int64_t c, double a) { Col k = colOf(c); return packCol(k.r, k.g, k.b, a); }
int64_t cxi_gui_color_r(int64_t c) { return (c >> 16) & 0xFF; }
int64_t cxi_gui_color_g(int64_t c) { return (c >> 8) & 0xFF; }
int64_t cxi_gui_color_b(int64_t c) { return c & 0xFF; }

// ----- widget creation ------------------------------------------------------------------------------------

int64_t cxi_gui_label(CxiStr* text, int64_t x, int64_t y) { Widget* w = make(K_Label, x, y, 0, 0); w->text = S(text); autosize(w); return w->id; }
int64_t cxi_gui_heading(CxiStr* text, int64_t x, int64_t y) { Widget* w = make(K_Label, x, y, 0, 0); w->text = S(text); w->num["size"] = g_theme.fontSize * 1.7; w->num["bold"] = 1; autosize(w); return w->id; }
int64_t cxi_gui_button(CxiStr* text, int64_t x, int64_t y, int64_t wd, int64_t h) { Widget* w = make(K_Button, x, y, static_cast<double>(wd), static_cast<double>(h)); w->text = S(text); return w->id; }
int64_t cxi_gui_checkbox(CxiStr* text, int64_t x, int64_t y) { Widget* w = make(K_Check, x, y, 0, 0); w->text = S(text); autosize(w); w->h = std::max(w->h, 24.0); return w->id; }
int64_t cxi_gui_radio(CxiStr* text, CxiStr* group, int64_t x, int64_t y) { Widget* w = make(K_Radio, x, y, 0, 0); w->text = S(text); w->group = S(group); autosize(w); w->h = std::max(w->h, 24.0); return w->id; }
int64_t cxi_gui_toggle(CxiStr* text, int64_t x, int64_t y) { Widget* w = make(K_Switch, x, y, 0, 0); w->text = S(text); autosize(w); w->h = std::max(w->h, 28.0); return w->id; }
int64_t cxi_gui_slider(int64_t x, int64_t y, int64_t wd, double mn, double mx, double v) { Widget* w = make(K_Slider, x, y, static_cast<double>(wd), 28); w->vmin = mn; w->vmax = mx; w->value = std::clamp(v, mn, mx); return w->id; }
int64_t cxi_gui_progress(int64_t x, int64_t y, int64_t wd, int64_t h) { Widget* w = make(K_Progress, x, y, static_cast<double>(wd), static_cast<double>(h)); w->vmin = 0; w->vmax = 1; return w->id; }
int64_t cxi_gui_textbox(int64_t x, int64_t y, int64_t wd, int64_t h, CxiStr* placeholder) { Widget* w = make(K_TextBox, x, y, static_cast<double>(wd), static_cast<double>(h)); w->placeholder = S(placeholder); return w->id; }
int64_t cxi_gui_password(int64_t x, int64_t y, int64_t wd, int64_t h, CxiStr* placeholder) { Widget* w = make(K_TextBox, x, y, static_cast<double>(wd), static_cast<double>(h)); w->placeholder = S(placeholder); w->password = true; return w->id; }
int64_t cxi_gui_textarea(int64_t x, int64_t y, int64_t wd, int64_t h) { Widget* w = make(K_TextArea, x, y, static_cast<double>(wd), static_cast<double>(h)); return w->id; }
int64_t cxi_gui_dropdown(int64_t x, int64_t y, int64_t wd, int64_t h, CxStrList items) { Widget* w = make(K_Dropdown, x, y, static_cast<double>(wd), static_cast<double>(h)); w->items = strList(items); w->sel = w->items.empty() ? -1 : 0; return w->id; }
int64_t cxi_gui_listbox(int64_t x, int64_t y, int64_t wd, int64_t h, CxStrList items) { Widget* w = make(K_List, x, y, static_cast<double>(wd), static_cast<double>(h)); w->items = strList(items); return w->id; }
int64_t cxi_gui_image(CxiStr* path, int64_t x, int64_t y, int64_t wd, int64_t h) { Widget* w = make(K_Image, x, y, static_cast<double>(wd), static_cast<double>(h)); w->image = S(path); return w->id; }
int64_t cxi_gui_link(CxiStr* text, CxiStr* url, int64_t x, int64_t y) { Widget* w = make(K_Link, x, y, 0, 0); w->text = S(text); w->url = S(url); autosize(w); return w->id; }
int64_t cxi_gui_panel(int64_t x, int64_t y, int64_t wd, int64_t h) { Widget* w = make(K_Panel, x, y, static_cast<double>(wd), static_cast<double>(h)); return w->id; }
int64_t cxi_gui_separator(int64_t x, int64_t y, int64_t wd) { Widget* w = make(K_Sep, x, y, static_cast<double>(wd), 10); return w->id; }
int64_t cxi_gui_canvas(int64_t x, int64_t y, int64_t wd, int64_t h) { Widget* w = make(K_Canvas, x, y, static_cast<double>(wd), static_cast<double>(h)); G.curCanvas = w->id; return w->id; }
int64_t cxi_gui_number_input(int64_t x, int64_t y, int64_t wd, double mn, double mx, double v) { Widget* w = make(K_Spin, x, y, static_cast<double>(wd), 36); w->vmin = mn; w->vmax = mx; w->value = std::clamp(v, mn, mx); w->step = 1; return w->id; }
int64_t cxi_gui_tabs(int64_t x, int64_t y, int64_t wd, int64_t h, CxStrList items) { Widget* w = make(K_Tabs, x, y, static_cast<double>(wd), static_cast<double>(h)); w->items = strList(items); w->sel = 0; return w->id; }
int64_t cxi_gui_tab_panel(int64_t tabs, int64_t index) {
    NEEDR(tabs, 0);
    for (int64_t k : w->kids) { Widget* p = W(k); if (p && p->tabIndex == index) return p->id; }
    std::string saved = G.buildScreen; G.buildScreen = w->screen;
    Widget* p = newWidget(K_Panel, 0, 34, w->w, w->h - 34);
    G.buildScreen = saved;
    reparent(p, w->id);
    p->tabIndex = static_cast<int>(index); p->num["transparent"] = 1; p->num["border_w"] = 0; p->visible = index == w->sel; p->anchor = 1 | 2 | 4 | 8;
    return p->id;
}

// ----- generic widget properties ---------------------------------------------------------------------------

void cxi_gui_set_text(int64_t id, CxiStr* t) { NEED(id); w->text = S(t); if (w->kind == K_TextBox || w->kind == K_TextArea) w->caret = w->selAnchor = w->text.size(); autosize(w); g_layoutDirty = true; dirty(); }
CxiStr* cxi_gui_get_text(int64_t id) { NEEDR(id, cxi_str_of("")); return cxi_str_of(w->text); }
void cxi_gui_set_value(int64_t id, double v) { NEED(id); w->value = (w->kind == K_Progress) ? std::clamp(v, w->vmin, w->vmax) : snapValue(w, v); dirty(); }
double cxi_gui_get_value(int64_t id) { NEEDR(id, 0); return w->value; }
void cxi_gui_set_range(int64_t id, double mn, double mx, double step) { NEED(id); w->vmin = mn; w->vmax = mx; w->step = step; w->value = std::clamp(w->value, mn, mx); dirty(); }
void cxi_gui_set_checked(int64_t id, cxbool b) { NEED(id); setChecked(w, B(b)); }
cxbool cxi_gui_is_checked(int64_t id) { NEEDR(id, 0); return w->checked ? 1 : 0; }
void cxi_gui_set_selected(int64_t id, int64_t i) {
    NEED(id);
    if (w->kind == K_Tabs) { selectTab(w, static_cast<int>(i)); return; }
    w->sel = static_cast<int>(std::clamp<int64_t>(i, -1, static_cast<int64_t>(w->items.size()) - 1)); dirty();
}
int64_t cxi_gui_get_selected(int64_t id) { NEEDR(id, -1); return w->sel; }
CxiStr* cxi_gui_selected_text(int64_t id) { NEEDR(id, cxi_str_of("")); return cxi_str_of(w->sel >= 0 && w->sel < static_cast<int>(w->items.size()) ? w->items[static_cast<size_t>(w->sel)] : ""); }
void cxi_gui_set_items(int64_t id, CxStrList items) { NEED(id); w->items = strList(items); if (w->sel >= static_cast<int>(w->items.size())) w->sel = static_cast<int>(w->items.size()) - 1; dirty(); }
void cxi_gui_add_item(int64_t id, CxiStr* item) { NEED(id); w->items.push_back(S(item)); if (w->sel < 0 && w->kind == K_Dropdown) w->sel = 0; dirty(); }
void cxi_gui_remove_item(int64_t id, int64_t i) { NEED(id); if (i >= 0 && i < static_cast<int64_t>(w->items.size())) { w->items.erase(w->items.begin() + i); if (w->sel >= static_cast<int>(w->items.size())) w->sel = static_cast<int>(w->items.size()) - 1; } dirty(); }
void cxi_gui_clear_items(int64_t id) { NEED(id); w->items.clear(); w->sel = -1; w->scrollY = 0; dirty(); }
int64_t cxi_gui_item_count(int64_t id) { NEEDR(id, 0); return static_cast<int64_t>(w->items.size()); }
CxiStr* cxi_gui_item_text(int64_t id, int64_t i) { NEEDR(id, cxi_str_of("")); return cxi_str_of(i >= 0 && i < static_cast<int64_t>(w->items.size()) ? w->items[static_cast<size_t>(i)] : ""); }
void cxi_gui_set_pos(int64_t id, int64_t x, int64_t y) { NEED(id); w->x = static_cast<double>(x); w->y = static_cast<double>(y); dirty(); }
void cxi_gui_set_size(int64_t id, int64_t wd, int64_t h) {
    NEED(id);
    double ow = w->w, oh = w->h;
    w->w = static_cast<double>(wd); w->h = static_cast<double>(h); w->num["fixed_w"] = 1; w->num["fixed_h"] = 1;
    if (w->kind == K_Panel || w->kind == K_Tabs) applyAnchors(w, ow, oh);
    g_layoutDirty = true; dirty();
}
void cxi_gui_set_bounds(int64_t id, int64_t x, int64_t y, int64_t wd, int64_t h) { cxi_gui_set_pos(id, x, y); cxi_gui_set_size(id, wd, h); }
int64_t cxi_gui_get_x(int64_t id) { NEEDR(id, 0); return static_cast<int64_t>(w->x); }
int64_t cxi_gui_get_y(int64_t id) { NEEDR(id, 0); return static_cast<int64_t>(w->y); }
int64_t cxi_gui_get_width(int64_t id) { NEEDR(id, 0); return static_cast<int64_t>(w->w); }
int64_t cxi_gui_get_height(int64_t id) { NEEDR(id, 0); return static_cast<int64_t>(w->h); }
void cxi_gui_set_visible(int64_t id, cxbool b) { NEED(id); w->visible = B(b); g_layoutDirty = true; dirty(); }
cxbool cxi_gui_is_visible(int64_t id) { NEEDR(id, 0); return effVisible(w) ? 1 : 0; }
void cxi_gui_set_enabled(int64_t id, cxbool b) { NEED(id); w->enabled = B(b); dirty(); }
cxbool cxi_gui_is_enabled(int64_t id) { NEEDR(id, 0); return effEnabled(w) ? 1 : 0; }
void cxi_gui_set_tooltip(int64_t id, CxiStr* t) { NEED(id); w->tooltip = S(t); }
void cxi_gui_set_placeholder(int64_t id, CxiStr* t) { NEED(id); w->placeholder = S(t); dirty(); }
void cxi_gui_set_readonly(int64_t id, cxbool b) { NEED(id); w->readonly = B(b); }
void cxi_gui_set_max_length(int64_t id, int64_t n) { NEED(id); w->num["max_length"] = static_cast<double>(n); }
void cxi_gui_set_parent(int64_t id, int64_t parent) { NEED(id); if (!needW(parent)) return; reparent(w, parent); }
void cxi_gui_destroy(int64_t id) { NEED(id); destroyWidget(id); }
void cxi_gui_destroy_children(int64_t id) { NEED(id); std::vector<int64_t> k = w->kids; for (int64_t c : k) destroyWidget(c); }
void cxi_gui_raise_widget(int64_t id) { NEED(id); Widget* p = W(w->parent); if (p) { p->kids.erase(std::remove(p->kids.begin(), p->kids.end(), id), p->kids.end()); p->kids.push_back(id); } dirty(); }
void cxi_gui_lower_widget(int64_t id) { NEED(id); Widget* p = W(w->parent); if (p) { p->kids.erase(std::remove(p->kids.begin(), p->kids.end(), id), p->kids.end()); p->kids.insert(p->kids.begin(), id); } dirty(); }
void cxi_gui_focus_widget(int64_t id) { NEED(id); setFocus(id); }
cxbool cxi_gui_has_focus(int64_t id) { return G.focus == id ? 1 : 0; }
void cxi_gui_set_name(int64_t id, CxiStr* name) { NEED(id); w->str["name"] = S(name); }
int64_t cxi_gui_find_widget(CxiStr* name) { std::string n = S(name); for (auto& kv : G.widgets) { auto it = kv.second->str.find("name"); if (it != kv.second->str.end() && it->second == n) return kv.first; } return 0; }
int64_t cxi_gui_child_count(int64_t id) { NEEDR(id, 0); return static_cast<int64_t>(w->kids.size()); }
int64_t cxi_gui_child_at(int64_t id, int64_t i) { NEEDR(id, 0); return i >= 0 && i < static_cast<int64_t>(w->kids.size()) ? w->kids[static_cast<size_t>(i)] : 0; }
int64_t cxi_gui_parent_of(int64_t id) { NEEDR(id, 0); Widget* p = W(w->parent); return p && p->parent != 0 ? p->id : 0; }
CxiStr* cxi_gui_widget_kind(int64_t id) {
    NEEDR(id, cxi_str_of(""));
    static const char* n[] = {"label", "button", "checkbox", "radio", "toggle", "slider", "progress", "textbox", "textarea", "dropdown", "listbox", "image", "link", "panel", "separator", "canvas", "number_input", "tabs"};
    return cxi_cstr_of(n[w->kind]);
}

// ----- style -----------------------------------------------------------------------------------------------------

void cxi_gui_set_bg(int64_t id, int64_t c) { NEED(id); w->col["bg"] = c; w->num.erase("transparent"); dirty(); }
void cxi_gui_set_bg2(int64_t id, int64_t c) { NEED(id); w->col["bg2"] = c; dirty(); }
void cxi_gui_set_gradient(int64_t id, int64_t c1, int64_t c2, cxbool horizontal) { NEED(id); w->col["bg"] = c1; w->col["bg2"] = c2; w->num["gradient_h"] = B(horizontal) ? 1 : 0; w->num.erase("transparent"); dirty(); }
void cxi_gui_set_fg(int64_t id, int64_t c) { NEED(id); w->col["fg"] = c; dirty(); }
void cxi_gui_set_accent(int64_t id, int64_t c) { NEED(id); w->col["accent"] = c; dirty(); }
void cxi_gui_set_border(int64_t id, int64_t c, double width) { NEED(id); w->col["border"] = c; w->num["border_w"] = width; dirty(); }
void cxi_gui_set_radius(int64_t id, double r) { NEED(id); w->num["radius"] = r; w->num["round"] = 1; dirty(); }
void cxi_gui_set_shadow(int64_t id, double blur, double dx, double dy, int64_t c) { NEED(id); w->num["shadow_blur"] = blur; w->num["shadow_dx"] = dx; w->num["shadow_dy"] = dy; w->col["shadow"] = c; w->num["shadow_on"] = 1; dirty(); }
void cxi_gui_no_shadow(int64_t id) { NEED(id); w->num["shadow_on"] = 0; dirty(); }
void cxi_gui_set_gloss(int64_t id, double a) { NEED(id); w->num["gloss"] = a; dirty(); }
void cxi_gui_set_opacity(int64_t id, double a) { NEED(id); w->opacity = std::clamp(a, 0.0, 1.0); dirty(); }
void cxi_gui_set_font_size(int64_t id, double s) { NEED(id); w->num["size"] = s; autosize(w); g_layoutDirty = true; dirty(); }
void cxi_gui_set_bold(int64_t id, cxbool b) { NEED(id); w->num["bold"] = B(b) ? 1 : 0; autosize(w); dirty(); }
void cxi_gui_set_italic(int64_t id, cxbool b) { NEED(id); w->num["italic"] = B(b) ? 1 : 0; autosize(w); dirty(); }
void cxi_gui_set_font(int64_t id, CxiStr* family) { NEED(id); w->str["font"] = S(family); autosize(w); dirty(); }
void cxi_gui_set_align(int64_t id, CxiStr* a) { NEED(id); std::string s = S(a); w->num["align"] = s == "left" ? 0 : s == "right" ? 2 : 1; dirty(); }
void cxi_gui_set_valign(int64_t id, CxiStr* a) { NEED(id); std::string s = S(a); w->num["valign"] = s == "top" ? 0 : s == "bottom" ? 2 : 1; dirty(); }
void cxi_gui_set_padding(int64_t id, double p) { NEED(id); w->num["pad"] = p; dirty(); }
void cxi_gui_set_wrap(int64_t id, cxbool b) { NEED(id); w->num["wrap"] = B(b) ? 1 : 0; if (B(b)) w->num["fixed_w"] = 1; autosize(w); dirty(); }
void cxi_gui_set_underline(int64_t id, cxbool b) { NEED(id); w->num["underline"] = B(b) ? 1 : 0; dirty(); }
void cxi_gui_set_hover_color(int64_t id, int64_t c) { NEED(id); w->col["hover"] = c; dirty(); }
void cxi_gui_set_press_color(int64_t id, int64_t c) { NEED(id); w->col["press"] = c; dirty(); }
void cxi_gui_set_image(int64_t id, CxiStr* path) { NEED(id); w->image = S(path); dirty(); }
void cxi_gui_set_image_fit(int64_t id, CxiStr* mode) { NEED(id); w->str["fit"] = S(mode); dirty(); }
void cxi_gui_set_round_image(int64_t id, cxbool b, double radius) { NEED(id); w->num["round"] = B(b) ? 1 : 0; if (radius >= 0) w->num["radius"] = radius; dirty(); }
void cxi_gui_set_style(int64_t id, CxiStr* key, double v) { NEED(id); w->num[S(key)] = v; autosize(w); dirty(); }
void cxi_gui_set_style_color(int64_t id, CxiStr* key, int64_t c) { NEED(id); w->col[S(key)] = c; dirty(); }
void cxi_gui_style_preset(int64_t id, CxiStr* name) {
    NEED(id);
    std::string n = S(name);
    const Theme& T = g_theme;
    auto solid = [&](int64_t c, int64_t fg) { w->col["bg"] = c; w->col["bg2"] = mixCol(c, 0x000000, 0.14); w->col["fg"] = fg; w->col["border"] = mixCol(c, 0x000000, 0.3); };
    if (n == "primary") solid(T.accent, T.accentText);
    else if (n == "danger") solid(0xDC2626, 0xFFFFFF);
    else if (n == "success") solid(0x16A34A, 0xFFFFFF);
    else if (n == "warning") solid(0xF59E0B, 0x1F2937);
    else if (n == "info") solid(0x0EA5E9, 0xFFFFFF);
    else if (n == "dark") solid(0x1F2937, 0xFFFFFF);
    else if (n == "flat") { w->col["bg"] = w->col["bg2"] = T.accent; w->col["fg"] = T.accentText; w->num["border_w"] = 0; w->num["shadow_on"] = 0; w->num["gloss"] = 0; }
    else if (n == "outline") { w->col["bg"] = w->col["bg2"] = 0; w->col["bg"] = withAlpha(T.accent, 0.001); w->col["bg2"] = w->col["bg"]; w->col["fg"] = T.accent; w->col["border"] = T.accent; w->num["border_w"] = 2; w->num["shadow_on"] = 0; w->num["gloss"] = 0; }
    else if (n == "ghost") { w->col["bg"] = w->col["bg2"] = withAlpha(T.accent, 0.001); w->col["fg"] = T.accent; w->num["border_w"] = 0; w->num["shadow_on"] = 0; w->num["gloss"] = 0; w->col["hover"] = withAlpha(T.accent, 0.15); }
    else if (n == "pill") w->num["radius"] = 999;
    else if (n == "square") w->num["radius"] = 0;
    else if (n == "glass") { w->col["bg"] = packCol(1, 1, 1, 0.3); w->col["bg2"] = packCol(1, 1, 1, 0.1); w->col["border"] = packCol(1, 1, 1, 0.6); w->col["fg"] = T.text; w->num["gloss"] = 0.5; }
    else if (n == "neon") { w->col["bg"] = w->col["bg2"] = 0x0B0418; w->col["fg"] = 0x00F0FF; w->col["border"] = 0x00F0FF; w->num["border_w"] = 2; w->num["shadow_on"] = 0; }
    else if (n == "aero") { w->col["bg"] = 0xCFEFFF; w->col["bg2"] = 0x4FB5F0; w->col["fg"] = 0x063049; w->col["border"] = 0x2B8CC4; w->num["gloss"] = 0.55; w->num["radius"] = 14; }
    else if (n == "card") { w->col["bg"] = w->col["bg2"] = T.panel1; w->num["shadow_on"] = 1; w->num["shadow_blur"] = 16; w->num["shadow_dy"] = 6; w->num["radius"] = 14; }
    else if (n == "title") { w->num["size"] = T.fontSize * 1.8; w->num["bold"] = 1; }
    else if (n == "subtitle") { w->num["size"] = T.fontSize * 1.25; w->col["fg"] = T.dim; }
    else if (n == "muted") w->col["fg"] = T.dim;
    else cxi_raise_cstr(("unknown style preset '" + n + "' (primary, danger, success, warning, info, dark, flat, outline, ghost, pill, square, glass, neon, aero, card, title, subtitle, muted)").c_str());
    autosize(w);
    dirty();
}

// ----- layout ----------------------------------------------------------------------------------------------------------

void cxi_gui_set_layout(int64_t id, CxiStr* kind, double gap, double pad) { NEED(id); w->layout = S(kind); w->gap = gap; w->pad = pad; g_layoutDirty = true; dirty(); }
void cxi_gui_set_grid_columns(int64_t id, int64_t n) { NEED(id); w->cols = static_cast<int>(std::max<int64_t>(1, n)); g_layoutDirty = true; dirty(); }
void cxi_gui_set_layout_align(int64_t id, CxiStr* a) { NEED(id); std::string s = S(a); w->num["layout_align"] = s == "center" ? 1 : s == "end" ? 2 : 0; g_layoutDirty = true; dirty(); }
void cxi_gui_set_layout_stretch(int64_t id, cxbool b) { NEED(id); w->num["layout_stretch"] = B(b) ? 1 : 0; g_layoutDirty = true; dirty(); }
void cxi_gui_set_anchor(int64_t id, CxiStr* flags) {
    NEED(id);
    std::string f = S(flags);
    w->anchor = 0;
    for (char c : f) { if (c == 'l') w->anchor |= 1; else if (c == 'r') w->anchor |= 2; else if (c == 't') w->anchor |= 4; else if (c == 'b') w->anchor |= 8; }
    Widget* p = W(w->parent);
    if (p) { w->mRight = p->w - (w->x + w->w); w->mBottom = p->h - (w->y + w->h); }
}
void cxi_gui_set_scrollable(int64_t id, cxbool b) { NEED(id); w->scrollable = B(b); g_layoutDirty = true; dirty(); }
void cxi_gui_set_clip(int64_t id, cxbool b) { NEED(id); w->clip = B(b); dirty(); }
void cxi_gui_center_widget(int64_t id) { NEED(id); Widget* p = W(w->parent); if (p) { w->x = (p->w - w->w) / 2; w->y = (p->h - w->h) / 2; } dirty(); }
void cxi_gui_center_x(int64_t id) { NEED(id); Widget* p = W(w->parent); if (p) w->x = (p->w - w->w) / 2; dirty(); }
void cxi_gui_center_y(int64_t id) { NEED(id); Widget* p = W(w->parent); if (p) w->y = (p->h - w->h) / 2; dirty(); }
void cxi_gui_fill_parent(int64_t id, int64_t margin) { NEED(id); Widget* p = W(w->parent); if (p) { w->x = static_cast<double>(margin); w->y = static_cast<double>(margin); w->w = p->w - 2.0 * static_cast<double>(margin); w->h = p->h - 2.0 * static_cast<double>(margin); } dirty(); }
void cxi_gui_set_scroll(int64_t id, double y) { NEED(id); w->scrollY = std::clamp(y, 0.0, std::max(0.0, w->contentH - w->h)); dirty(); }

// ----- events ---------------------------------------------------------------------------------------------------------------

void cxi_gui_on_event(int64_t id, CxiStr* ev, CxFnI fn) { NEED(id); w->cb[S(ev)] = fn; G.hasCallbacks = true; }
void cxi_gui_on_click(int64_t id, CxFnI fn) { NEED(id); w->cb["click"] = fn; }
void cxi_gui_on_change(int64_t id, CxFnI fn) { NEED(id); w->cb["change"] = fn; }
void cxi_gui_on_hover(int64_t id, CxFnI fn) { NEED(id); w->cb["hover"] = fn; }
void cxi_gui_on_leave(int64_t id, CxFnI fn) { NEED(id); w->cb["leave"] = fn; }
void cxi_gui_on_press(int64_t id, CxFnI fn) { NEED(id); w->cb["press"] = fn; }
void cxi_gui_on_release(int64_t id, CxFnI fn) { NEED(id); w->cb["release"] = fn; }
void cxi_gui_on_double_click(int64_t id, CxFnI fn) { NEED(id); w->cb["dblclick"] = fn; }
void cxi_gui_on_right_click(int64_t id, CxFnI fn) { NEED(id); w->cb["rclick"] = fn; }
void cxi_gui_on_enter(int64_t id, CxFnI fn) { NEED(id); w->cb["enter"] = fn; }
void cxi_gui_on_focus(int64_t id, CxFnI fn) { NEED(id); w->cb["focus"] = fn; }
void cxi_gui_on_blur(int64_t id, CxFnI fn) { NEED(id); w->cb["blur"] = fn; }
void cxi_gui_on_wheel(int64_t id, CxFnI fn) { NEED(id); w->cb["wheel"] = fn; }
void cxi_gui_on_drag(int64_t id, CxFnI fn) { NEED(id); w->cb["drag"] = fn; }
void cxi_gui_on_move(int64_t id, CxFnI fn) { NEED(id); w->cb["move"] = fn; }
void cxi_gui_on_draw(int64_t id, CxFnI fn) { NEED(id); w->cb["draw"] = fn; }
void cxi_gui_on_key(CxFnI fn) { G.winCb["key"] = fn; }
void cxi_gui_on_key_up(CxFnI fn) { G.winCb["key_up"] = fn; }
void cxi_gui_on_char(CxFnI fn) { G.winCb["char"] = fn; }
void cxi_gui_on_frame(CxFnF fn) { G.winCb["frame"] = fn; }
void cxi_gui_on_resize(CxFnI fn) { G.winCb["resize"] = fn; }
void cxi_gui_on_close(CxFnI fn) { G.winCb["close"] = fn; }
void cxi_gui_on_scroll(CxFnI fn) { G.winCb["wheel"] = fn; }
int64_t cxi_gui_after(int64_t ms, CxFn0 fn) { Timer t; t.id = G.nextTimer++; t.due = nowSec() + static_cast<double>(ms) / 1000.0; t.every = 0; t.fn = fn; t.dead = false; G.timers.push_back(t); return t.id; }
int64_t cxi_gui_every(int64_t ms, CxFn0 fn) { Timer t; t.id = G.nextTimer++; t.due = nowSec() + static_cast<double>(ms) / 1000.0; t.every = std::max(1.0, static_cast<double>(ms)) / 1000.0; t.fn = fn; t.dead = false; G.timers.push_back(t); return t.id; }
void cxi_gui_cancel_timer(int64_t id) { for (auto& t : G.timers) if (t.id == id) t.dead = true; }

// ----- animation -----------------------------------------------------------------------------------------------------------------

void cxi_gui_animate_then(int64_t id, CxiStr* prop, double to, int64_t ms, CxiStr* easing, CxFn0 done) {
    NEED(id);
    Anim a; a.w = id; a.prop = S(prop); a.from = getProp(w, a.prop); a.to = to; a.t0 = nowSec(); a.dur = static_cast<double>(ms) / 1000.0; a.ease = S(easing); a.done = done;
    G.anims.erase(std::remove_if(G.anims.begin(), G.anims.end(), [&](const Anim& o) { return o.w == id && o.prop == a.prop; }), G.anims.end());
    G.anims.push_back(a); dirty();
}
void cxi_gui_animate(int64_t id, CxiStr* prop, double to, int64_t ms, CxiStr* easing) { cxi_gui_animate_then(id, prop, to, ms, easing, nullptr); }
void cxi_gui_fade_in(int64_t id, int64_t ms) { NEED(id); w->visible = true; w->opacity = 0; cxi_gui_animate(id, cxi_cstr_of("opacity"), 1, ms, cxi_cstr_of("ease_out")); }
void cxi_gui_fade_out(int64_t id, int64_t ms) { cxi_gui_animate(id, cxi_cstr_of("opacity"), 0, ms, cxi_cstr_of("ease_out")); }
void cxi_gui_slide_to(int64_t id, int64_t x, int64_t y, int64_t ms) { cxi_gui_animate(id, cxi_cstr_of("x"), static_cast<double>(x), ms, cxi_cstr_of("ease_out")); cxi_gui_animate(id, cxi_cstr_of("y"), static_cast<double>(y), ms, cxi_cstr_of("ease_out")); }
void cxi_gui_stop_animations(int64_t id) { G.anims.erase(std::remove_if(G.anims.begin(), G.anims.end(), [&](const Anim& o) { return o.w == id; }), G.anims.end()); }

// ----- screens (pages) ----------------------------------------------------------------------------------------------------------------

void cxi_gui_screen(CxiStr* name) { std::string n = S(name); screenRoot(n); G.buildScreen = n; }
void cxi_gui_use_screen(CxiStr* name) { std::string n = S(name); screenRoot(n); G.buildScreen = n; }
void cxi_gui_show_screen(CxiStr* name) { showScreenInternal(S(name), true); }
CxiStr* cxi_gui_current_screen() { return cxi_str_of(G.curScreen); }
void cxi_gui_go_back() { if (!G.history.empty()) { std::string b = G.history.back(); G.history.pop_back(); showScreenInternal(b, false); } }
void cxi_gui_on_screen_show(CxiStr* name, CxFn0 fn) { G.screenShow[S(name)] = fn; }
cxbool cxi_gui_screen_exists(CxiStr* name) { return g_roots.count(S(name)) ? 1 : 0; }
void cxi_gui_remove_screen(CxiStr* name) {
    std::string n = S(name);
    auto it = g_roots.find(n);
    if (it == g_roots.end() || n == G.curScreen) return;
    destroyWidget(it->second);
    g_roots.erase(it);
    G.screenOrder.erase(std::remove(G.screenOrder.begin(), G.screenOrder.end(), n), G.screenOrder.end());
}
void cxi_gui_button_goto(int64_t id, CxiStr* screen) { NEED(id); w->gotoScreen = S(screen); screenRoot(w->gotoScreen); }
void cxi_gui_button_back(int64_t id) { NEED(id); w->gotoScreen = "@back"; }
void cxi_gui_button_quit(int64_t id) { NEED(id); w->num["quit"] = 1; }
void cxi_gui_button_url(int64_t id, CxiStr* url) { NEED(id); w->url = S(url); }
void cxi_gui_launch(CxiStr* cmd) { std::string c = S(cmd) + " >/dev/null 2>&1 &"; if (::system(c.c_str()) != 0) cxi_raise_cstr("cannot launch program"); }
void cxi_gui_button_launch(int64_t id, CxiStr* cmd) { NEED(id); w->str["launch"] = S(cmd); w->cb["click"] = reinterpret_cast<void*>(+[](int64_t i) { Widget* b = W(i); if (b && b->str.count("launch")) cxi_gui_launch(cxi_str_of(b->str["launch"])); }); }

// ----- input state ---------------------------------------------------------------------------------------------------------------------------

int64_t cxi_gui_mouse_x() { return static_cast<int64_t>(G.mouseX); }
int64_t cxi_gui_mouse_y() { return static_cast<int64_t>(G.mouseY); }
cxbool cxi_gui_mouse_down() { return G.mouseDown ? 1 : 0; }
cxbool cxi_gui_mouse_right_down() { return G.mouseRight ? 1 : 0; }
cxbool cxi_gui_key_down(int64_t code) { return G.keysDown.count(code) ? 1 : 0; }
cxbool cxi_gui_shift_down() { return G.keysDown.count(2002) ? 1 : 0; }
cxbool cxi_gui_ctrl_down() { return G.keysDown.count(2001) ? 1 : 0; }
int64_t cxi_gui_last_key() { return G.lastKey; }
int64_t cxi_gui_last_char() { return G.lastChar; }
double cxi_gui_wheel_delta() { return G.wheel; }
double cxi_gui_local_mouse_x(int64_t id) { NEEDR(id, 0); double ax, ay; absPos(w, ax, ay); return G.mouseX - ax; }
double cxi_gui_local_mouse_y(int64_t id) { NEEDR(id, 0); double ax, ay; absPos(w, ax, ay); return G.mouseY - ay; }
cxbool cxi_gui_is_hovered(int64_t id) { return G.hot == id ? 1 : 0; }
void cxi_gui_inject_move(int64_t x, int64_t y) { handleMove(static_cast<double>(x), static_cast<double>(y)); }
void cxi_gui_inject_click(int64_t x, int64_t y) { layoutAll(); handleMove(static_cast<double>(x), static_cast<double>(y)); handleDown(1, static_cast<double>(x), static_cast<double>(y)); handleUp(1, static_cast<double>(x), static_cast<double>(y)); }
void cxi_gui_inject_down(int64_t x, int64_t y) { handleMove(static_cast<double>(x), static_cast<double>(y)); handleDown(1, static_cast<double>(x), static_cast<double>(y)); }
void cxi_gui_inject_up(int64_t x, int64_t y) { handleUp(1, static_cast<double>(x), static_cast<double>(y)); }
void cxi_gui_inject_wheel(double dy) { handleWheel(dy); }
void cxi_gui_inject_key(int64_t code) { handleKey(code, "", true); handleKey(code, "", false); }
void cxi_gui_inject_text(CxiStr* text) { std::string t = S(text); for (size_t i = 0; i < t.size();) { size_t n = cpNext(t, i); std::string ch = t.substr(i, n - i); handleKey(static_cast<unsigned char>(ch[0]) < 128 ? ch[0] : 0, ch, true); handleKey(0, "", false); i = n; } }

// ----- dialogs -----------------------------------------------------------------------------------------------------------------------------------

void cxi_gui_message_box(CxiStr* title, CxiStr* msg) { std::string t; runModal(S(title), S(msg), {"OK"}, false, t); }
cxbool cxi_gui_confirm(CxiStr* title, CxiStr* msg) { std::string t; return runModal(S(title), S(msg), {"Yes", "No"}, false, t) == 0 ? 1 : 0; }
CxiStr* cxi_gui_prompt_box(CxiStr* title, CxiStr* msg, CxiStr* def) { std::string t = S(def); int r = runModal(S(title), S(msg), {"OK", "Cancel"}, true, t); return cxi_str_of(r == 0 ? t : ""); }
int64_t cxi_gui_choice_box(CxiStr* title, CxiStr* msg, CxStrList options) { std::string t; auto o = strList(options); if (o.empty()) o.push_back("OK"); return runModal(S(title), S(msg), o, false, t); }
void cxi_gui_toast(CxiStr* text, int64_t ms) { G.toasts.push_back({S(text), nowSec() + static_cast<double>(ms) / 1000.0}); dirty(); }

// ----- canvas drawing ------------------------------------------------------------------------------------------------------------------------------------

static Widget* canvasW() {
    Widget* w = W(G.curCanvas);
    if (!w || w->kind != K_Canvas) { cxi_raise_cstr("no canvas selected: create one with canvas(...) or call canvas_use(c)"); return nullptr; }
    int nw = std::max(1, static_cast<int>(w->w)), nh = std::max(1, static_cast<int>(w->h));
    if (!w->surf || w->cw != nw || w->ch != nh) {
        cairo_surface_t* ns = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, nw, nh);
        cairo_t* nc = cairo_create(ns);
        if (w->surf) { cairo_set_source_surface(nc, w->surf, 0, 0); cairo_paint(nc); cairo_destroy(w->cr); cairo_surface_destroy(w->surf); }
        w->surf = ns; w->cr = nc; w->cw = nw; w->ch = nh;
    }
    return w;
}
static cairo_t* cc() { Widget* w = canvasW(); return w ? w->cr : nullptr; }
#define CTX cairo_t* cr = cc(); if (!cr) return; dirty()
static int64_t fillC() { Widget* w = W(G.curCanvas); return w ? wcol(w, "c_fill", g_theme.text) : 0; }
static int64_t strokeC() { Widget* w = W(G.curCanvas); return w ? wcol(w, "c_stroke", g_theme.text) : 0; }
static double lineW() { Widget* w = W(G.curCanvas); return w ? wnum(w, "c_lw", 1) : 1; }
static void doFill(cairo_t* cr) { setCol(cr, fillC()); cairo_fill(cr); }
static void doStroke(cairo_t* cr) { setCol(cr, strokeC()); cairo_set_line_width(cr, lineW()); cairo_stroke(cr); }

void cxi_gui_canvas_use(int64_t id) { Widget* w = needW(id); if (w && w->kind == K_Canvas) G.curCanvas = id; }
void cxi_gui_fill_color(int64_t c) { Widget* w = canvasW(); if (w) w->col["c_fill"] = c; }
void cxi_gui_stroke_color(int64_t c) { Widget* w = canvasW(); if (w) w->col["c_stroke"] = c; }
void cxi_gui_line_width(double v) { Widget* w = canvasW(); if (w) w->num["c_lw"] = v; }
void cxi_gui_canvas_font(double size, CxiStr* family, cxbool bold) { Widget* w = canvasW(); if (!w) return; w->num["c_size"] = size; w->num["c_bold"] = B(bold) ? 1 : 0; if (family->len) w->str["c_font"] = S(family); else w->str.erase("c_font"); }
void cxi_gui_clear_canvas(int64_t c) { CTX; cairo_save(cr); cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE); setCol(cr, c); cairo_paint(cr); cairo_restore(cr); }
void cxi_gui_erase_canvas() { CTX; cairo_save(cr); cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR); cairo_paint(cr); cairo_restore(cr); }
void cxi_gui_rect(double x, double y, double w, double h) { CTX; cairo_rectangle(cr, x, y, w, h); doStroke(cr); }
void cxi_gui_fill_rect(double x, double y, double w, double h) { CTX; cairo_rectangle(cr, x, y, w, h); doFill(cr); }
void cxi_gui_round_rect(double x, double y, double w, double h, double r) { CTX; pathRound(cr, x, y, w, h, r); doStroke(cr); }
void cxi_gui_fill_round_rect(double x, double y, double w, double h, double r) { CTX; pathRound(cr, x, y, w, h, r); doFill(cr); }
void cxi_gui_circle(double x, double y, double r) { CTX; cairo_new_sub_path(cr); cairo_arc(cr, x, y, r, 0, 2 * M_PI); doStroke(cr); }
void cxi_gui_fill_circle(double x, double y, double r) { CTX; cairo_new_sub_path(cr); cairo_arc(cr, x, y, r, 0, 2 * M_PI); doFill(cr); }
void cxi_gui_ellipse(double x, double y, double rx, double ry) { CTX; cairo_save(cr); cairo_translate(cr, x, y); cairo_scale(cr, std::max(rx, 0.001), std::max(ry, 0.001)); cairo_new_sub_path(cr); cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI); cairo_restore(cr); doStroke(cr); }
void cxi_gui_fill_ellipse(double x, double y, double rx, double ry) { CTX; cairo_save(cr); cairo_translate(cr, x, y); cairo_scale(cr, std::max(rx, 0.001), std::max(ry, 0.001)); cairo_new_sub_path(cr); cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI); cairo_restore(cr); doFill(cr); }
void cxi_gui_line(double x1, double y1, double x2, double y2) { CTX; cairo_move_to(cr, x1, y1); cairo_line_to(cr, x2, y2); cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND); doStroke(cr); }
void cxi_gui_triangle(double x1, double y1, double x2, double y2, double x3, double y3) { CTX; cairo_move_to(cr, x1, y1); cairo_line_to(cr, x2, y2); cairo_line_to(cr, x3, y3); cairo_close_path(cr); doStroke(cr); }
void cxi_gui_fill_triangle(double x1, double y1, double x2, double y2, double x3, double y3) { CTX; cairo_move_to(cr, x1, y1); cairo_line_to(cr, x2, y2); cairo_line_to(cr, x3, y3); cairo_close_path(cr); doFill(cr); }
void cxi_gui_polyline(CxF64List pts) { CTX; auto v = f64List(pts); for (size_t i = 0; i + 1 < v.size(); i += 2) { if (i == 0) cairo_move_to(cr, v[i], v[i + 1]); else cairo_line_to(cr, v[i], v[i + 1]); } doStroke(cr); }
void cxi_gui_polygon(CxF64List pts) { CTX; auto v = f64List(pts); for (size_t i = 0; i + 1 < v.size(); i += 2) { if (i == 0) cairo_move_to(cr, v[i], v[i + 1]); else cairo_line_to(cr, v[i], v[i + 1]); } cairo_close_path(cr); doStroke(cr); }
void cxi_gui_fill_polygon(CxF64List pts) { CTX; auto v = f64List(pts); for (size_t i = 0; i + 1 < v.size(); i += 2) { if (i == 0) cairo_move_to(cr, v[i], v[i + 1]); else cairo_line_to(cr, v[i], v[i + 1]); } cairo_close_path(cr); doFill(cr); }
void cxi_gui_arc(double x, double y, double r, double a0, double a1) { CTX; cairo_new_sub_path(cr); cairo_arc(cr, x, y, r, a0 * M_PI / 180, a1 * M_PI / 180); doStroke(cr); }
void cxi_gui_fill_pie(double x, double y, double r, double a0, double a1) { CTX; cairo_move_to(cr, x, y); cairo_arc(cr, x, y, r, a0 * M_PI / 180, a1 * M_PI / 180); cairo_close_path(cr); doFill(cr); }
void cxi_gui_bezier(double x1, double y1, double c1x, double c1y, double c2x, double c2y, double x2, double y2) { CTX; cairo_move_to(cr, x1, y1); cairo_curve_to(cr, c1x, c1y, c2x, c2y, x2, y2); doStroke(cr); }
void cxi_gui_pixel(double x, double y, int64_t c) { CTX; cairo_rectangle(cr, std::floor(x), std::floor(y), 1, 1); setCol(cr, c); cairo_fill(cr); }
void cxi_gui_gradient_rect(double x, double y, double w, double h, int64_t c1, int64_t c2, cxbool vertical) { CTX; cairo_rectangle(cr, x, y, w, h); fillGradient(cr, x, y, w, h, c1, c2, !B(vertical), 1.0); cairo_new_path(cr); }
void cxi_gui_radial_gradient(double x, double y, double r, int64_t c1, int64_t c2) {
    CTX;
    cairo_pattern_t* p = cairo_pattern_create_radial(x, y, 0, x, y, r);
    Col a = colOf(c1), b = colOf(c2);
    cairo_pattern_add_color_stop_rgba(p, 0, a.r, a.g, a.b, a.a); cairo_pattern_add_color_stop_rgba(p, 1, b.r, b.g, b.b, b.a);
    cairo_set_source(cr, p); cairo_new_sub_path(cr); cairo_arc(cr, x, y, r, 0, 2 * M_PI); cairo_fill(cr); cairo_pattern_destroy(p);
}
static FontSpec canvasFont() {
    FontSpec f; Widget* w = W(G.curCanvas);
    f.family = g_theme.font; f.size = g_theme.fontSize;
    if (w) { f.size = wnum(w, "c_size", f.size); f.bold = wnum(w, "c_bold", 0) > 0.5; auto it = w->str.find("c_font"); if (it != w->str.end()) f.family = it->second; }
    return f;
}
void cxi_gui_draw_text(CxiStr* t, double x, double y) { CTX; FontSpec f = canvasFont(); applyFont(cr, f); cairo_font_extents_t fe; cairo_font_extents(cr, &fe); auto lines = wrapLines(S(t), f, 0); double lh = lineHeight(f); for (size_t i = 0; i < lines.size(); ++i) { cairo_move_to(cr, x, y + fe.ascent + lh * static_cast<double>(i)); setCol(cr, fillC()); cairo_show_text(cr, lines[i].c_str()); } }
void cxi_gui_draw_text_centered(CxiStr* t, double x, double y) { CTX; FontSpec f = canvasFont(); applyFont(cr, f); cairo_font_extents_t fe; cairo_font_extents(cr, &fe); double tw = textWidth(S(t), f); cairo_move_to(cr, x - tw / 2, y + fe.ascent - (fe.ascent + fe.descent) / 2); setCol(cr, fillC()); cairo_show_text(cr, S(t).c_str()); }
double cxi_gui_text_width(CxiStr* t) { return textWidth(S(t), canvasFont()); }
void cxi_gui_draw_image(CxiStr* path, double x, double y, double w, double h) {
    CTX;
    cairo_surface_t* s = loadImage(S(path));
    if (!s) return;
    double iw = cairo_image_surface_get_width(s), ih = cairo_image_surface_get_height(s);
    cairo_save(cr); cairo_translate(cr, x, y); cairo_scale(cr, w > 0 ? w / iw : 1, h > 0 ? h / ih : 1);
    cairo_set_source_surface(cr, s, 0, 0); cairo_paint(cr); cairo_restore(cr);
}
void cxi_gui_save_state() { CTX; cairo_save(cr); }
void cxi_gui_restore_state() { CTX; cairo_restore(cr); }
void cxi_gui_translate(double x, double y) { CTX; cairo_translate(cr, x, y); }
void cxi_gui_rotate(double deg) { CTX; cairo_rotate(cr, deg * M_PI / 180); }
void cxi_gui_scale(double sx, double sy) { CTX; cairo_scale(cr, sx, sy); }
void cxi_gui_canvas_alpha(double a) { CTX; (void)a; }
cxbool cxi_gui_canvas_save(CxiStr* path) { Widget* w = canvasW(); if (!w) return 0; cairo_surface_flush(w->surf); return cairo_surface_write_to_png(w->surf, S(path).c_str()) == CAIRO_STATUS_SUCCESS ? 1 : 0; }
int64_t cxi_gui_canvas_width() { Widget* w = W(G.curCanvas); return w ? w->cw : 0; }
int64_t cxi_gui_canvas_height() { Widget* w = W(G.curCanvas); return w ? w->ch : 0; }
int64_t cxi_gui_get_pixel(int64_t x, int64_t y) {
    Widget* w = canvasW();
    if (!w || x < 0 || y < 0 || x >= w->cw || y >= w->ch) return 0;
    cairo_surface_flush(w->surf);
    uint32_t* d = reinterpret_cast<uint32_t*>(cairo_image_surface_get_data(w->surf));
    uint32_t p = d[y * (cairo_image_surface_get_stride(w->surf) / 4) + x];
    return p & 0xFFFFFF;
}

// ----- hooks for the 3D module (not part of the language API) -----------------------------------------------------

uint32_t* cxi_gui_canvas_pixels(int64_t id, int* wd, int* ht, int* strideWords) {
    Widget* prev = W(G.curCanvas);
    int64_t keep = G.curCanvas;
    G.curCanvas = id;
    Widget* w = canvasW();
    G.curCanvas = prev ? keep : keep;
    if (!w) return nullptr;
    cairo_surface_flush(w->surf);
    *wd = w->cw; *ht = w->ch; *strideWords = cairo_image_surface_get_stride(w->surf) / 4;
    return reinterpret_cast<uint32_t*>(cairo_image_surface_get_data(w->surf));
}
bool cxi_gui_write_png(const uint32_t* argb, int wd, int ht, const char* path) {
    cairo_surface_t* s = cairo_image_surface_create_for_data(const_cast<unsigned char*>(reinterpret_cast<const unsigned char*>(argb)), CAIRO_FORMAT_ARGB32, wd, ht, wd * 4);
    bool ok = cairo_surface_write_to_png(s, path) == CAIRO_STATUS_SUCCESS;
    cairo_surface_destroy(s);
    return ok;
}
void cxi_gui_canvas_dirty(int64_t id) { Widget* w = W(id); if (w && w->surf) cairo_surface_mark_dirty(w->surf); dirty(); }

} // extern "C"

// ---- constants exported to C Xi (picked up by tools/gen_sigs.py) ----
// const WHITE: i64 = 16777215
// const BLACK: i64 = 0
// const RED: i64 = 15158332
// const GREEN: i64 = 3066993
// const BLUE: i64 = 3447003
// const YELLOW: i64 = 16312092
// const ORANGE: i64 = 15105570
// const PURPLE: i64 = 10181046
// const PINK: i64 = 16738740
// const CYAN: i64 = 1752220
// const GRAY: i64 = 9807270
// const LIGHT_GRAY: i64 = 13421772
// const DARK_GRAY: i64 = 4473924
// const BROWN: i64 = 10040115
// const TEAL: i64 = 1146986
// const NAVY: i64 = 2123412
// const LIME: i64 = 5025616
// const GOLD: i64 = 16766720
// const TRANSPARENT: i64 = 16777217
// const KEY_UP: i64 = 1001
// const KEY_DOWN: i64 = 1002
// const KEY_RIGHT: i64 = 1003
// const KEY_LEFT: i64 = 1004
// const KEY_HOME: i64 = 1005
// const KEY_END: i64 = 1006
// const KEY_DELETE: i64 = 1007
// const KEY_PAGEUP: i64 = 1008
// const KEY_PAGEDOWN: i64 = 1009
// const KEY_ENTER: i64 = 10
// const KEY_ESC: i64 = 27
// const KEY_TAB: i64 = 9
// const KEY_BACKSPACE: i64 = 127
// const KEY_SPACE: i64 = 32
// const KEY_F1: i64 = 1011
// const KEY_F2: i64 = 1012
// const KEY_F3: i64 = 1013
// const KEY_F4: i64 = 1014
// const KEY_F5: i64 = 1015
// const KEY_CTRL: i64 = 2001
// const KEY_SHIFT: i64 = 2002
// const KEY_ALT: i64 = 2003

extern "C" {
// ----- freedom: dragging, mouse events, sprites, clipping, cursors, clipboard ---------------------------------------------------------

// The widget can be picked up with the mouse and moved by itself. clamp = stay inside the parent.
void cxi_gui_set_draggable(int64_t id, cxbool on, cxbool clamp) { NEED(id); w->num["draggable"] = B(on) ? 1 : 0; if (B(clamp)) w->num["drag_clamp"] = 1; else w->num.erase("drag_clamp"); }
void cxi_gui_on_drop(int64_t id, CxFnI fn) { NEED(id); w->cb["drop"] = fn; }
// Window-level mouse events: fn(button) for press / release (1 left, 2 middle, 3 right); read mouse_x() / mouse_y() inside.
void cxi_gui_on_mouse_down(CxFnI fn) { G.winCb["mouse_down"] = fn; }
void cxi_gui_on_mouse_up(CxFnI fn) { G.winCb["mouse_up"] = fn; }
void cxi_gui_on_mouse_move(CxFnI fn) { G.winCb["mouse_move"] = fn; }
void cxi_gui_on_mouse_wheel(CxFnI fn) { G.winCb["wheel"] = fn; }
// Pointer movement since the last call (works with mouse_lock for 3D mouse look).
double cxi_gui_mouse_dx() { double v = G.mdx; G.mdx = 0; return v; }
double cxi_gui_mouse_dy() { double v = G.mdy; G.mdy = 0; return v; }
// Hides the pointer and keeps it in the middle of the window: mouse_dx() / mouse_dy() give endless relative motion.
#ifdef CXI_GUI_COCOA
void cxi_gui_mouse_lock(cxbool on) {
    G.mouseLock = B(on);
    if (!G.open || G.headless) return;
    cxi_pf_mouse_lock(G.mouseLock ? 1 : 0, G.W / 2, G.H / 2);
}
#else
void cxi_gui_mouse_lock(cxbool on) {
    G.mouseLock = B(on);
    if (!G.open || G.headless) return;
    if (G.mouseLock) {
        Pixmap blank = XCreatePixmap(G.dpy, G.win, 1, 1, 1);
        XColor c; memset(&c, 0, sizeof c);
        Cursor cur = XCreatePixmapCursor(G.dpy, blank, blank, &c, &c, 0, 0);
        XDefineCursor(G.dpy, G.win, cur);
        XFreeCursor(G.dpy, cur); XFreePixmap(G.dpy, blank);
        XWarpPointer(G.dpy, None, G.win, 0, 0, 0, 0, G.W / 2, G.H / 2);
    } else XUndefineCursor(G.dpy, G.win);
    XFlush(G.dpy);
}
#endif
cxbool cxi_gui_mouse_locked() { return G.mouseLock ? 1 : 0; }
// "arrow", "hand", "text", "cross", "move", "wait", "none"
#ifdef CXI_GUI_COCOA
void cxi_gui_set_cursor(CxiStr* name) {
    if (!G.open || G.headless || G.mouseLock) return;
    cxi_pf_cursor(S(name).c_str());
}
#else
void cxi_gui_set_cursor(CxiStr* name) {
    if (!G.open || G.headless || G.mouseLock) return;
    std::string n = S(name);
    unsigned shape = n == "hand" ? 60 : n == "text" ? 152 : n == "cross" ? 34 : n == "move" ? 52 : n == "wait" ? 150 : 68;   // X cursor font ids
    if (n == "none") { cxi_gui_mouse_lock(0); Pixmap blank = XCreatePixmap(G.dpy, G.win, 1, 1, 1); XColor c; memset(&c, 0, sizeof c); Cursor cur = XCreatePixmapCursor(G.dpy, blank, blank, &c, &c, 0, 0); XDefineCursor(G.dpy, G.win, cur); XFreeCursor(G.dpy, cur); XFreePixmap(G.dpy, blank); XFlush(G.dpy); return; }
    Cursor cur = XCreateFontCursor(G.dpy, shape);
    XDefineCursor(G.dpy, G.win, cur);
    XFreeCursor(G.dpy, cur);
    XFlush(G.dpy);
}
#endif
void cxi_gui_clipboard_set(CxiStr* text) {
    G.clipboard = S(text);
    FILE* p = popen("(xclip -selection clipboard -i || xsel -ib || pbcopy) 2>/dev/null", "w");
    if (p) { fwrite(G.clipboard.data(), 1, G.clipboard.size(), p); pclose(p); }
}
CxiStr* cxi_gui_clipboard_get() {
    std::string out;
    FILE* p = popen("(xclip -selection clipboard -o || xsel -ob || pbpaste) 2>/dev/null", "r");
    if (p) { char buf[4096]; size_t n; while ((n = fread(buf, 1, sizeof buf, p)) > 0) out.append(buf, n); if (pclose(p) != 0) out.clear(); }
    if (out.empty()) out = G.clipboard;
    return cxi_str_of(out);
}

// Images on the canvas (all formats: PNG, JPEG, BMP, TGA, PPM). Sprite sheets: draw_image_part.
int64_t cxi_gui_image_width(CxiStr* path) { cairo_surface_t* s = loadImage(S(path)); return s ? cairo_image_surface_get_width(s) : 0; }
int64_t cxi_gui_image_height(CxiStr* path) { cairo_surface_t* s = loadImage(S(path)); return s ? cairo_image_surface_get_height(s) : 0; }
// Draws the rectangle (sx, sy, sw, sh) of an image into (dx, dy, dw, dh).
void cxi_gui_draw_image_part(CxiStr* path, double sx, double sy, double sw, double sh, double dx, double dy, double dw, double dh) {
    CTX;
    cairo_surface_t* s = loadImage(S(path));
    if (!s || sw <= 0 || sh <= 0) return;
    cairo_save(cr);
    cairo_rectangle(cr, dx, dy, dw, dh); cairo_clip(cr);
    cairo_translate(cr, dx, dy); cairo_scale(cr, dw / sw, dh / sh);
    cairo_set_source_surface(cr, s, -sx, -sy);
    cairo_pattern_set_filter(cairo_get_source(cr), dw / sw > 2 ? CAIRO_FILTER_NEAREST : CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_restore(cr);
}
// Draws an image centred at (cx, cy) with size (w, h), rotated by angle degrees, with opacity alpha (0..1).
void cxi_gui_draw_image_ex(CxiStr* path, double cx, double cy, double w, double h, double angle, double alpha) {
    CTX;
    cairo_surface_t* s = loadImage(S(path));
    if (!s) return;
    double iw = cairo_image_surface_get_width(s), ih = cairo_image_surface_get_height(s);
    cairo_save(cr);
    cairo_translate(cr, cx, cy); cairo_rotate(cr, angle * M_PI / 180);
    cairo_scale(cr, (w > 0 ? w : iw) / iw, (h > 0 ? h : ih) / ih);
    cairo_set_source_surface(cr, s, -iw / 2, -ih / 2);
    cairo_paint_with_alpha(cr, std::clamp(alpha, 0.0, 1.0));
    cairo_restore(cr);
}
void cxi_gui_clip_rect(double x, double y, double w, double h) { CTX; cairo_rectangle(cr, x, y, w, h); cairo_clip(cr); }
void cxi_gui_clip_reset() { CTX; cairo_reset_clip(cr); }
void cxi_gui_line_dash(double on, double off) { CTX; if (on <= 0) cairo_set_dash(cr, nullptr, 0, 0); else { double d[2] = {on, off > 0 ? off : on}; cairo_set_dash(cr, d, 2, 0); } }
void cxi_gui_line_cap(CxiStr* kind) { CTX; std::string k = S(kind); cairo_set_line_cap(cr, k == "round" ? CAIRO_LINE_CAP_ROUND : k == "square" ? CAIRO_LINE_CAP_SQUARE : CAIRO_LINE_CAP_BUTT); }
void cxi_gui_line_join(CxiStr* kind) { CTX; std::string k = S(kind); cairo_set_line_join(cr, k == "round" ? CAIRO_LINE_JOIN_ROUND : k == "bevel" ? CAIRO_LINE_JOIN_BEVEL : CAIRO_LINE_JOIN_MITER); }
// "normal", "add", "multiply", "screen", "overlay", "darken", "lighten"
void cxi_gui_canvas_blend(CxiStr* mode) {
    CTX;
    std::string m = S(mode);
    cairo_operator_t op = m == "add" ? CAIRO_OPERATOR_ADD : m == "multiply" ? CAIRO_OPERATOR_MULTIPLY : m == "screen" ? CAIRO_OPERATOR_SCREEN :
                          m == "overlay" ? CAIRO_OPERATOR_OVERLAY : m == "darken" ? CAIRO_OPERATOR_DARKEN : m == "lighten" ? CAIRO_OPERATOR_LIGHTEN : CAIRO_OPERATOR_OVER;
    cairo_set_operator(cr, op);
}
// Draws a Gaussian-ish soft shadow under the next shapes: shadow(dx, dy, blur, color); shadow(0,0,0,0) switches it off.
void cxi_gui_draw_text_rotated(CxiStr* t, double x, double y, double angle) {
    CTX;
    FontSpec f = canvasFont(); applyFont(cr, f);
    cairo_save(cr); cairo_translate(cr, x, y); cairo_rotate(cr, angle * M_PI / 180);
    setCol(cr, fillC()); cairo_move_to(cr, 0, 0); cairo_show_text(cr, S(t).c_str());
    cairo_restore(cr);
}

}  // extern "C"

extern "C" int cxi_gui_has_window() { return G.open ? 1 : 0; }
extern "C" void cxi_keyboards_set_probe(int (*f)());
static struct KeyboardsProbe { KeyboardsProbe() { cxi_keyboards_set_probe(cxi_gui_has_window); } } g_keyboardsProbe;

extern "C" void cxi_gui_add_frame_hook(void (*fn)(double)) { for (auto h : g_frameHooks) if (h == fn) return; g_frameHooks.push_back(fn); }
