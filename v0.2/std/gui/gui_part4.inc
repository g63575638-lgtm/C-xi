// ---------------------------------------------------------------------------
// Part 4: input handling, X11 window, main loop, dialogs
// ---------------------------------------------------------------------------

static double snapValue(const Widget* w, double v) {
    v = std::clamp(v, w->vmin, w->vmax);
    if (w->step > 0) v = w->vmin + std::round((v - w->vmin) / w->step) * w->step;
    return std::clamp(v, w->vmin, w->vmax);
}

static void setChecked(Widget* w, bool v);

static void selectTab(Widget* t, int idx) {
    if (idx < 0 || idx >= static_cast<int>(t->items.size())) return;
    t->sel = idx;
    for (int64_t k : t->kids) { Widget* p = W(k); if (p && p->tabIndex >= 0) p->visible = p->tabIndex == idx; }
    fire(t, "change");
    dirty();
}

static void setChecked(Widget* w, bool v) {
    if (w->kind == K_Radio && v) {
        Widget* par = W(w->parent);
        if (par) for (int64_t k : par->kids) {
            Widget* o = W(k);
            if (o && o != w && o->kind == K_Radio && o->group == w->group && o->checked) { o->checked = false; }
        }
    }
    w->checked = v;
    dirty();
}

static void openUrl(const std::string& u) {
    std::string c = "xdg-open '" + u + "' >/dev/null 2>&1 &";
    if (::system(c.c_str()) != 0) {}
}

static void activate(Widget* w) {
    if (!effEnabled(w)) return;
    switch (w->kind) {
        case K_Check: case K_Switch: setChecked(w, !w->checked); fire(w, "change"); break;
        case K_Radio: if (!w->checked) { setChecked(w, true); fire(w, "change"); } break;
        case K_Link: if (!w->url.empty()) openUrl(w->url); break;
        default: break;
    }
    if (w->kind == K_Button && !w->url.empty()) openUrl(w->url);
    if (!w->gotoScreen.empty()) {
        if (w->gotoScreen == "@back") { if (!G.history.empty()) { std::string b = G.history.back(); G.history.pop_back(); showScreenInternal(b, false); } }
        else showScreenInternal(w->gotoScreen, true);
    }
    if (w->kind == K_Button && w->num.count("quit")) G.quit = true;
    fire(w, "click");
}

static size_t caretFromX(Widget* w, double mx) {
    double ax, ay; absPos(w, ax, ay);
    FontSpec f = fontOf(w);
    std::string txt = shown(w);
    double rel = mx - (ax + wnum(w, "pad", 8)) + w->scrollX;
    size_t best = 0; double bestD = 1e18;
    for (size_t i = 0; i <= txt.size(); i = (i == txt.size() ? i + 1 : cpNext(txt, i))) {
        double d = std::fabs(textWidth(txt.substr(0, i), f) - rel);
        if (d < bestD) { bestD = d; best = i; }
        if (i >= txt.size()) break;
    }
    if (!w->password) return best;
    size_t n = 0, ti = 0;
    for (; ti < w->text.size() && n < best; ti = cpNext(w->text, ti)) n += 3;
    return ti;
}

static size_t caretFromXY(Widget* w, double mx, double my) {
    if (w->kind == K_TextBox) return caretFromX(w, mx);
    double ax, ay; absPos(w, ax, ay);
    FontSpec f = fontOf(w);
    double lh = lineHeight(f);
    int line = std::max(0, static_cast<int>((my - ay - wnum(w, "pad", 8) / 2 + w->scrollY) / lh));
    std::string txt = shown(w);
    size_t st = 0; int cur = 0;
    while (cur < line) { size_t nl = txt.find('\n', st); if (nl == std::string::npos) break; st = nl + 1; ++cur; }
    size_t en = txt.find('\n', st); if (en == std::string::npos) en = txt.size();
    double rel = mx - (ax + wnum(w, "pad", 8));
    size_t best = st; double bestD = 1e18;
    for (size_t i = st;; i = cpNext(txt, i)) {
        double d = std::fabs(textWidth(txt.substr(st, i - st), f) - rel);
        if (d < bestD) { bestD = d; best = i; }
        if (i >= en) break;
    }
    return best;
}

static void deleteSelection(Widget* w) {
    if (w->caret == w->selAnchor) return;
    size_t a = std::min(w->caret, w->selAnchor), b = std::max(w->caret, w->selAnchor);
    w->text.erase(a, b - a);
    w->caret = w->selAnchor = a;
}

static std::string selectedText(Widget* w) {
    size_t a = std::min(w->caret, w->selAnchor), b = std::max(w->caret, w->selAnchor);
    return w->text.substr(a, b - a);
}

static void textKey(Widget* w, int64_t code, const std::string& typed, bool shift, bool ctrl) {
    if (w->readonly) { if (!(ctrl && (code == 'c' || code == 'a'))) return; }
    bool changed = false;
    bool multi = w->kind == K_TextArea;
    auto moveCaret = [&](size_t pos) { w->caret = pos; if (!shift) w->selAnchor = pos; };
    auto lineStart = [&](size_t p) { size_t s = w->text.rfind('\n', p == 0 ? 0 : p - 1); return (p == 0 || s == std::string::npos) ? 0 : s + 1; };
    if (ctrl) {
        if (code == 'a') { w->selAnchor = 0; w->caret = w->text.size(); }
        else if (code == 'c' && w->caret != w->selAnchor) { G.clipboard = selectedText(w); }
        else if (code == 'x' && w->caret != w->selAnchor) { G.clipboard = selectedText(w); deleteSelection(w); changed = true; }
        else if (code == 'v') {
            std::string clip = G.clipboard;
            FILE* p = popen("xclip -selection clipboard -o 2>/dev/null", "r");
            if (p) { std::string got; char b[512]; size_t n; while ((n = fread(b, 1, sizeof b, p)) > 0) got.append(b, n); if (pclose(p) == 0 && !got.empty()) clip = got; }
            if (!multi) { for (auto& ch : clip) if (ch == '\n' || ch == '\r') ch = ' '; }
            deleteSelection(w);
            w->text.insert(w->caret, clip); w->caret += clip.size(); w->selAnchor = w->caret; changed = true;
        }
        dirty();
        if (changed) fire(w, "change");
        return;
    }
    switch (code) {
        case 1004: moveCaret(!shift && w->caret != w->selAnchor ? std::min(w->caret, w->selAnchor) : cpPrev(w->text, w->caret)); break;
        case 1003: moveCaret(!shift && w->caret != w->selAnchor ? std::max(w->caret, w->selAnchor) : cpNext(w->text, w->caret)); break;
        case 1005: moveCaret(multi ? lineStart(w->caret) : 0); break;
        case 1006: { if (multi) { size_t e = w->text.find('\n', w->caret); moveCaret(e == std::string::npos ? w->text.size() : e); } else moveCaret(w->text.size()); break; }
        case 1001: case 1002:
            if (multi) {
                size_t ls = lineStart(w->caret);
                std::string before = w->text.substr(ls, w->caret - ls);
                double want = textWidth(before, fontOf(w));
                size_t target;
                if (code == 1001) { if (ls == 0) { moveCaret(0); break; } size_t pls = lineStart(ls - 1); target = pls; size_t pe = ls - 1; size_t best = pls; double bd = 1e18; for (size_t i = pls;; i = cpNext(w->text, i)) { double d = std::fabs(textWidth(w->text.substr(pls, i - pls), fontOf(w)) - want); if (d < bd) { bd = d; best = i; } if (i >= pe) break; } target = best; }
                else { size_t e = w->text.find('\n', w->caret); if (e == std::string::npos) { moveCaret(w->text.size()); break; } size_t nls = e + 1, ne = w->text.find('\n', nls); if (ne == std::string::npos) ne = w->text.size(); size_t best = nls; double bd = 1e18; for (size_t i = nls;; i = cpNext(w->text, i)) { double d = std::fabs(textWidth(w->text.substr(nls, i - nls), fontOf(w)) - want); if (d < bd) { bd = d; best = i; } if (i >= ne) break; } target = best; }
                moveCaret(target);
            }
            break;
        case 127: // backspace
            if (w->caret != w->selAnchor) deleteSelection(w);
            else if (w->caret > 0) { size_t p = cpPrev(w->text, w->caret); w->text.erase(p, w->caret - p); w->caret = w->selAnchor = p; }
            changed = true; break;
        case 1007: // delete
            if (w->caret != w->selAnchor) deleteSelection(w);
            else if (w->caret < w->text.size()) { size_t n = cpNext(w->text, w->caret); w->text.erase(w->caret, n - w->caret); }
            changed = true; break;
        case 10: case 13:
            if (multi) { deleteSelection(w); w->text.insert(w->caret, "\n"); ++w->caret; w->selAnchor = w->caret; changed = true; }
            else fire(w, "enter");
            break;
        default:
            if (!typed.empty() && static_cast<unsigned char>(typed[0]) >= 32 && typed[0] != 127) {
                deleteSelection(w);
                int64_t maxLen = static_cast<int64_t>(wnum(w, "max_length", 0));
                if (maxLen <= 0 || static_cast<int64_t>(w->text.size()) + static_cast<int64_t>(typed.size()) <= maxLen) {
                    w->text.insert(w->caret, typed); w->caret += typed.size(); w->selAnchor = w->caret; changed = true;
                }
            }
    }
    dirty();
    if (changed) fire(w, "change");
}

static std::vector<Widget*> focusOrder() {
    std::vector<Widget*> out;
    std::function<void(Widget*)> walk = [&](Widget* c) {
        for (int64_t k : c->kids) {
            Widget* w = W(k);
            if (!w || !w->visible) continue;
            if (focusable(w) && effEnabled(w)) out.push_back(w);
            walk(w);
        }
    };
    Widget* root = W(screenRoot(G.modalDepth > 0 ? "__modal" : G.curScreen));
    if (root) walk(root);
    return out;
}

static void setFocus(int64_t id) {
    if (G.focus == id) return;
    Widget* o = W(G.focus);
    if (o) fire(o, "blur");
    G.focus = id;
    Widget* n = W(id);
    if (n) fire(n, "focus");
    dirty();
}

extern "C" void cxi_keyboards_feed(int64_t code, int down);
extern "C" void cxi_keyboards_keys_poll();
static void handleKey(int64_t code, const std::string& typed, bool down) {
    cxi_keyboards_feed(code, down ? 1 : 0);
    if (!down) { G.keysDown.erase(code); fireWin("key_up", code); return; }
    G.keysDown.insert(code);
    G.lastKey = code;
    bool shift = G.keysDown.count(2002) > 0, ctrl = G.keysDown.count(2001) > 0;
    if (!typed.empty()) { std::string t = typed; G.lastChar = static_cast<unsigned char>(t[0]); if ((static_cast<unsigned char>(t[0]) & 0x80)) { uint32_t cp = 0; unsigned char c = static_cast<unsigned char>(t[0]); int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1; cp = c & (0x3F >> n); for (int i = 1; i <= n && i < static_cast<int>(t.size()); ++i) cp = (cp << 6) | (static_cast<unsigned char>(t[i]) & 0x3F); G.lastChar = cp; } fireWin("char", G.lastChar); }
    fireWin("key", code);
    if (code >= 2001 && code <= 2003) return;
    if (G.openDropdown) {
        Widget* d = W(G.openDropdown);
        if (d) {
            if (code == 27) { d->open = false; G.openDropdown = 0; }
            else if (code == 1001 && d->sel > 0) { d->sel--; fire(d, "change"); }
            else if (code == 1002 && d->sel + 1 < static_cast<int>(d->items.size())) { d->sel++; fire(d, "change"); }
            else if (code == 10 || code == 13) { d->open = false; G.openDropdown = 0; }
            dirty();
            return;
        }
    }
    Widget* f = W(G.focus);
    if (code == 9) {
        auto order = focusOrder();
        if (!order.empty()) {
            size_t idx = 0;
            for (size_t i = 0; i < order.size(); ++i) if (order[i]->id == G.focus) idx = i + (shift ? order.size() - 1 : 1);
            setFocus(order[idx % order.size()]->id);
        }
        return;
    }
    if (f && effEnabled(f)) {
        if (f->kind == K_TextBox || f->kind == K_TextArea) { textKey(f, code, ctrl ? "" : typed, shift, ctrl); return; }
        if (code == 32 || code == 10 || code == 13) {
            if (f->kind == K_Dropdown) { f->open = !f->open; G.openDropdown = f->open ? f->id : 0; dirty(); }
            else { f->down = false; activate(f); }
            return;
        }
        if (f->kind == K_Slider && (code == 1003 || code == 1004 || code == 1001 || code == 1002)) {
            double st = f->step > 0 ? f->step : (f->vmax - f->vmin) / 20;
            f->value = snapValue(f, f->value + ((code == 1003 || code == 1001) ? st : -st)); fire(f, "change"); dirty(); return;
        }
        if (f->kind == K_Spin && (code == 1003 || code == 1004 || code == 1001 || code == 1002)) {
            double st = f->step > 0 ? f->step : 1;
            f->value = snapValue(f, f->value + ((code == 1003 || code == 1001) ? st : -st)); fire(f, "change"); dirty(); return;
        }
        if ((f->kind == K_List || f->kind == K_Dropdown) && (code == 1001 || code == 1002)) {
            int n = static_cast<int>(f->items.size());
            f->sel = std::clamp(f->sel + (code == 1002 ? 1 : -1), 0, std::max(0, n - 1)); fire(f, "change"); dirty(); return;
        }
    }
}

static void handleMove(double x, double y) {
    if (G.mouseLock && !G.headless) {   // relative mouse: movement from the window centre, then re-centre
        double cx = G.W / 2.0, cy = G.H / 2.0;
        if (x == cx && y == cy) return;
        G.mdx += x - cx; G.mdy += y - cy;
#ifndef CXI_GUI_COCOA
        XWarpPointer(G.dpy, None, G.win, 0, 0, 0, 0, G.W / 2, G.H / 2);
        XFlush(G.dpy);
#endif
        fireWin("mouse_move", 0);
        return;
    }
    G.mdx += x - G.mouseX; G.mdy += y - G.mouseY;
    G.mouseX = x; G.mouseY = y;
    if (G.dragW) {
        Widget* d = W(G.dragW);
        if (d && G.mouseDown) {
            if (std::fabs(x - G.dragStartX) + std::fabs(y - G.dragStartY) > 4) G.dragMoved = true;
            if (G.dragMoved) {
                double px = 0, py = 0;
                Widget* par = W(d->parent);
                if (par) absPos(par, px, py);
                d->x = x - G.dragOffX - px; d->y = y - G.dragOffY - py;
                if (d->num.count("drag_clamp") && par) { d->x = std::clamp(d->x, 0.0, std::max(0.0, par->w - d->w)); d->y = std::clamp(d->y, 0.0, std::max(0.0, par->h - d->h)); }
                d->anchor = 0;
                g_layoutDirty = true;
                fire(d, "drag");
            }
        }
    }
    fireWin("mouse_move", 0);
    int64_t id = hitAt(x, y);
    if (id != G.hot) {
        Widget* o = W(G.hot);
        if (o) { o->hover = false; fire(o, "leave"); }
        G.hot = id;
        Widget* n = W(id);
        if (n) { n->hover = true; fire(n, "hover"); }
        G.tipFor = id; G.hoverSince = nowSec();
    }
    Widget* p = W(G.pressed);
    if (p && G.mouseDown) {
        double ax, ay; absPos(p, ax, ay);
        if (p->kind == K_Slider) {
            double v = p->vmin + (p->vmax - p->vmin) * std::clamp((x - ax) / std::max(1.0, p->w), 0.0, 1.0);
            v = snapValue(p, v);
            if (v != p->value) { p->value = v; fire(p, "change"); }
        } else if (p->kind == K_TextBox || p->kind == K_TextArea) {
            p->caret = caretFromXY(p, x, y);
        } else if (p->kind == K_Canvas || p->kind == K_Panel) fire(p, "drag");
    }
    if (G.hot) { Widget* h = W(G.hot); if (h && h->kind == K_Canvas) fire(h, "move"); }
    dirty();
}

static void handleDown(int button, double x, double y) {
    G.mouseX = x; G.mouseY = y;
    fireWin("mouse_down", button);
    if (button == 1) G.mouseDown = true; else if (button == 3) G.mouseRight = true;
    // Dropdown popup interaction first.
    if (G.openDropdown) {
        Widget* d = W(G.openDropdown);
        if (d) {
            double ax, ay; absPos(d, ax, ay);
            double ih = dropdownItemH(d), h = ih * static_cast<double>(d->items.size()) + 4;
            double py = ay + d->h + 2;
            if (py + h > G.H) py = std::max(0.0, ay - h - 2);
            if (x >= ax && x < ax + d->w && y >= py && y < py + h) {
                int idx = static_cast<int>((y - py - 2) / ih);
                if (idx >= 0 && idx < static_cast<int>(d->items.size())) { d->sel = idx; fire(d, "change"); }
            }
            bool onSelf = x >= ax && x < ax + d->w && y >= ay && y < ay + d->h;
            d->open = false; G.openDropdown = 0; dirty();
            if (onSelf || (x >= ax && x < ax + d->w && y >= py && y < py + h)) return;
        }
    }
    int64_t id = hitAt(x, y);
    Widget* w = W(id);
    if (!w || !effEnabled(w)) { if (!w) setFocus(0); G.pressed = 0; return; }
    if (button == 3) { fire(w, "rclick"); G.pressed = 0; return; }
    G.pressed = id; w->down = true;
    if (focusable(w)) setFocus(id); else setFocus(0);
    double ax, ay; absPos(w, ax, ay);
    G.dragW = 0; G.dragMoved = false;
    if (w->num.count("draggable") && w->num["draggable"] > 0) {
        G.dragW = id; G.dragOffX = x - ax; G.dragOffY = y - ay; G.dragStartX = x; G.dragStartY = y;
        { Widget* par = W(w->parent); (void)par; }
        raiseWidgetInternal(w);
    }
    static double lastClickT = 0; static int64_t lastClickId = 0;
    double now = nowSec();
    bool dbl = lastClickId == id && now - lastClickT < 0.35;
    lastClickT = now; lastClickId = id;
    switch (w->kind) {
        case K_Slider: { double v = snapValue(w, w->vmin + (w->vmax - w->vmin) * std::clamp((x - ax) / std::max(1.0, w->w), 0.0, 1.0)); if (v != w->value) { w->value = v; fire(w, "change"); } break; }
        case K_TextBox: case K_TextArea: {
            size_t c = caretFromXY(w, x, y);
            if (dbl) { w->selAnchor = 0; w->caret = w->text.size(); }
            else { w->caret = c; if (!G.keysDown.count(2002)) w->selAnchor = c; }
            break;
        }
        case K_Dropdown: w->open = true; G.openDropdown = id; break;
        case K_List: {
            double ih = std::max(24.0, lineHeight(fontOf(w)) + 8);
            int idx = static_cast<int>((y - ay + w->scrollY) / ih);
            if (idx >= 0 && idx < static_cast<int>(w->items.size())) { w->sel = idx; fire(w, "change"); if (dbl) fire(w, "dblclick"); }
            break;
        }
        case K_Spin: {
            double bwid = std::min(32.0, w->w / 3), st = w->step > 0 ? w->step : 1;
            if (x < ax + bwid) { w->value = snapValue(w, w->value - st); fire(w, "change"); }
            else if (x > ax + w->w - bwid) { w->value = snapValue(w, w->value + st); fire(w, "change"); }
            break;
        }
        case K_Tabs: {
            double tx = ax, f34 = 34;
            if (y - ay < f34) {
                FontSpec f = fontOf(w);
                for (size_t i = 0; i < w->items.size(); ++i) { double tw = textWidth(w->items[i], f) + 28; if (x >= tx && x < tx + tw) { selectTab(w, static_cast<int>(i)); break; } tx += tw + 4; }
            }
            break;
        }
        default: break;
    }
    fire(w, "press");
    if (dbl) fire(w, "dblclick");
    dirty();
}

static void handleUp(int button, double x, double y) {
    G.mouseX = x; G.mouseY = y;
    fireWin("mouse_up", button);
    if (button == 3) { G.mouseRight = false; return; }
    G.mouseDown = false;
    Widget* p = W(G.pressed);
    G.pressed = 0;
    bool wasDragged = G.dragW == (p ? p->id : -1) && G.dragMoved;
    if (G.dragW) { Widget* d = W(G.dragW); if (d && G.dragMoved) fire(d, "drop"); G.dragW = 0; G.dragMoved = false; }
    if (!p) return;
    p->down = false;
    fire(p, "release");
    if (wasDragged) { dirty(); return; }   // a drag is not a click
    int64_t id = hitAt(x, y);
    if (id == p->id && p->kind != K_Slider && p->kind != K_TextBox && p->kind != K_TextArea && p->kind != K_Dropdown &&
        p->kind != K_List && p->kind != K_Spin && p->kind != K_Tabs) activate(p);
    else if (id == p->id && (p->kind == K_Dropdown || p->kind == K_List || p->kind == K_Spin || p->kind == K_Tabs)) fire(p, "click");
    dirty();
}

static void handleWheel(double dy) {
    G.wheel = dy;
    fireWin("wheel", static_cast<int64_t>(dy));
    int64_t id = hitAt(G.mouseX, G.mouseY);
    Widget* w = W(id);
    while (w) {
        if (w->kind == K_List && w->contentH > w->h) { w->scrollY = std::clamp(w->scrollY + dy * 36, 0.0, w->contentH - w->h); dirty(); return; }
        if (w->kind == K_Panel && w->scrollable && w->contentH > w->h) { w->scrollY = std::clamp(w->scrollY + dy * 40, 0.0, w->contentH - w->h); dirty(); return; }
        if (w->kind == K_Slider) { double st = w->step > 0 ? w->step : (w->vmax - w->vmin) / 20; w->value = snapValue(w, w->value - dy * st); fire(w, "change"); dirty(); return; }
        if (w->kind == K_TextArea) { w->scrollY = std::max(0.0, w->scrollY + dy * 30); dirty(); return; }
        if (w->cb.count("wheel")) { fire(w, "wheel"); return; }
        w = w->parent ? W(w->parent) : nullptr;
    }
    fireWin("wheel", static_cast<int64_t>(dy));
}

// ----- window / rendering ------------------------------------------------------------------------

static void ensureRoots() {
    screenRoot("main");
    for (auto& kv : g_roots) { Widget* r = W(kv.second); if (r) { r->w = G.W; r->h = G.H; } }
}

static void resizeRoots(int nw, int nh) {
    for (auto& kv : g_roots) {
        Widget* r = W(kv.second);
        if (!r) continue;
        double ow = r->w, oh = r->h;
        r->w = nw; r->h = nh;
        applyAnchors(r, ow, oh);
    }
    g_layoutDirty = true;
}

#ifndef CXI_GUI_COCOA
static const char* keyName(KeySym ks);

static int64_t mapKeysym(KeySym ks, const std::string& typed) {
    switch (ks) {
        case XK_Return: case XK_KP_Enter: return 10;
        case XK_Escape: return 27;
        case XK_Tab: case XK_ISO_Left_Tab: return 9;
        case XK_BackSpace: return 127;
        case XK_Delete: case XK_KP_Delete: return 1007;
        case XK_Up: return 1001; case XK_Down: return 1002; case XK_Right: return 1003; case XK_Left: return 1004;
        case XK_Home: return 1005; case XK_End: return 1006; case XK_Prior: return 1008; case XK_Next: return 1009; case XK_Insert: return 1010;
        case XK_Control_L: case XK_Control_R: return 2001;
        case XK_Shift_L: case XK_Shift_R: return 2002;
        case XK_Alt_L: case XK_Alt_R: return 2003;
        default: break;
    }
    if (ks >= XK_F1 && ks <= XK_F12) return 1011 + static_cast<int64_t>(ks - XK_F1);
    if (ks >= 'A' && ks <= 'Z') return static_cast<int64_t>(ks - 'A' + 'a');
    if (ks >= 32 && ks < 127) return static_cast<int64_t>(ks);
    if (!typed.empty()) {
        unsigned char c = static_cast<unsigned char>(typed[0]);
        if (c < 0x80) return c;
        uint32_t cp = c & (c >= 0xF0 ? 0x07 : c >= 0xE0 ? 0x0F : 0x1F);
        for (size_t i = 1; i < typed.size(); ++i) cp = (cp << 6) | (static_cast<unsigned char>(typed[i]) & 0x3F);
        return cp;
    }
    return static_cast<int64_t>(ks);
}

#endif

static void renderTarget(cairo_t* cr, int w, int h) {
    layoutAll();
    cairo_push_group(cr);
    drawFrame(cr, w, h);
    cairo_pop_group_to_source(cr);
    cairo_paint(cr);
}

#ifdef CXI_GUI_COCOA
static bool openWindow() {
    if (G.open) return true;
    ensureRoots();
    const char* hl = getenv("CXI_GUI_HEADLESS");
    G.t0 = nowSec();
    if ((hl && hl[0] == '1') || G.headless || !cxi_pf_open(G.W, G.H, G.title.c_str(), G.resizable ? 1 : 0)) {
        G.headless = true;
        G.offsurf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, G.W, G.H);
        G.open = true;
        return true;
    }
    G.xsurf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, G.W, G.H);
    G.open = true;
    return true;
}

static void presentFrame() {
    if (!G.open) return;
    if (G.headless) {
        cairo_t* cr = cairo_create(G.offsurf);
        renderTarget(cr, G.W, G.H);
        cairo_destroy(cr);
    } else {
        if (cairo_image_surface_get_width(G.xsurf) != G.W || cairo_image_surface_get_height(G.xsurf) != G.H) {
            cairo_surface_destroy(G.xsurf);
            G.xsurf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, G.W, G.H);
        }
        cairo_t* cr = cairo_create(G.xsurf);
        renderTarget(cr, G.W, G.H);
        cairo_destroy(cr);
        cairo_surface_flush(G.xsurf);
        cxi_pf_present(cairo_image_surface_get_data(G.xsurf), G.W, G.H, cairo_image_surface_get_stride(G.xsurf));
    }
    G.dirty = false;
    ++G.frames;
}

// Handles one platform event. Returns false when there was none.
static bool processOnePlatformEvent(double waitSec) {
    CxPfEvent ev;
    if (!cxi_pf_poll(waitSec, &ev)) return false;
    switch (ev.type) {
        case 1: handleMove(ev.x, ev.y); break;
        case 2: handleDown(ev.button, ev.x, ev.y); break;
        case 3: handleUp(ev.button, ev.x, ev.y); break;
        case 4: handleWheel(ev.button); break;
        case 5: case 6: handleKey(ev.code, std::string(ev.typed), ev.type == 5); break;
        case 7:
            if (static_cast<int>(ev.x) != G.W || static_cast<int>(ev.y) != G.H) {
                G.W = static_cast<int>(ev.x); G.H = static_cast<int>(ev.y);
                resizeRoots(G.W, G.H);
                fireWin("resize", G.W);
            }
            dirty();
            break;
        case 8: if (G.winCb.count("close") && G.winCb["close"]) fireWin("close", 0); else G.quit = true; break;
        case 9: { Widget* o = W(G.hot); if (o) { o->hover = false; fire(o, "leave"); } G.hot = 0; G.tipFor = 0; dirty(); break; }
        case 10: dirty(); break;
        default: break;
    }
    return true;
}

static void processXEvents() { while (processOnePlatformEvent(0)) {} }
#else
static bool openWindow() {
    if (G.open) return true;
    ensureRoots();
    const char* hl = getenv("CXI_GUI_HEADLESS");
    G.t0 = nowSec();
    if ((hl && hl[0] == '1') || G.headless || !getenv("DISPLAY")) {
        if (!G.headless && !(hl && hl[0] == '1') && !getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY"))
            fprintf(stderr, "[cxi gui] no display found: running headless (screenshots and simulated input only)\n");
        G.headless = true;
        G.offsurf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, G.W, G.H);
        G.open = true;
        return true;
    }
    G.dpy = XOpenDisplay(nullptr);
    if (!G.dpy) {
        fprintf(stderr, "[cxi gui] cannot open the X display: running headless\n");
        G.headless = true;
        G.offsurf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, G.W, G.H);
        G.open = true;
        return true;
    }
    int scr = DefaultScreen(G.dpy);
    int px = std::max(0, (DisplayWidth(G.dpy, scr) - G.W) / 2), py = std::max(0, (DisplayHeight(G.dpy, scr) - G.H) / 2);
    G.win = XCreateSimpleWindow(G.dpy, RootWindow(G.dpy, scr), px, py, static_cast<unsigned>(G.W), static_cast<unsigned>(G.H), 0, 0, 0);
    XStoreName(G.dpy, G.win, G.title.c_str());
    XChangeProperty(G.dpy, G.win, XInternAtom(G.dpy, "_NET_WM_NAME", False), XInternAtom(G.dpy, "UTF8_STRING", False), 8, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(G.title.c_str()), static_cast<int>(G.title.size()));
    XSelectInput(G.dpy, G.win, ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                                   StructureNotifyMask | LeaveWindowMask | FocusChangeMask);
    G.wmDelete = XInternAtom(G.dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(G.dpy, G.win, &G.wmDelete, 1);
    if (!G.resizable) {
        XSizeHints* sh = XAllocSizeHints();
        sh->flags = PMinSize | PMaxSize; sh->min_width = sh->max_width = G.W; sh->min_height = sh->max_height = G.H;
        XSetWMNormalHints(G.dpy, G.win, sh); XFree(sh);
    }
    XSetLocaleModifiers("");
    G.xim = XOpenIM(G.dpy, nullptr, nullptr, nullptr);
    if (G.xim) G.xic = XCreateIC(G.xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, G.win, XNFocusWindow, G.win, nullptr);
    XMapWindow(G.dpy, G.win);
    G.xsurf = cairo_xlib_surface_create(G.dpy, G.win, DefaultVisual(G.dpy, scr), G.W, G.H);
    G.open = true;
    return true;
}

static void presentFrame() {
    if (!G.open) return;
    if (G.headless) {
        cairo_t* cr = cairo_create(G.offsurf);
        renderTarget(cr, G.W, G.H);
        cairo_destroy(cr);
    } else {
        cairo_t* cr = cairo_create(G.xsurf);
        renderTarget(cr, G.W, G.H);
        cairo_destroy(cr);
        cairo_surface_flush(G.xsurf);
        XFlush(G.dpy);
    }
    G.dirty = false;
    ++G.frames;
}

static void processXEvents() {
    while (G.dpy && XPending(G.dpy)) {
        XEvent ev;
        XNextEvent(G.dpy, &ev);
        if (XFilterEvent(&ev, None)) continue;
        switch (ev.type) {
            case Expose: dirty(); break;
            case ConfigureNotify:
                if (ev.xconfigure.width != G.W || ev.xconfigure.height != G.H) {
                    G.W = ev.xconfigure.width; G.H = ev.xconfigure.height;
                    cairo_xlib_surface_set_size(G.xsurf, G.W, G.H);
                    resizeRoots(G.W, G.H);
                    fireWin("resize", G.W);
                    dirty();
                }
                break;
            case MotionNotify: handleMove(ev.xmotion.x, ev.xmotion.y); break;
            case LeaveNotify: { Widget* o = W(G.hot); if (o) { o->hover = false; fire(o, "leave"); } G.hot = 0; G.tipFor = 0; dirty(); break; }
            case ButtonPress:
                if (ev.xbutton.button == 4) handleWheel(-1);
                else if (ev.xbutton.button == 5) handleWheel(1);
                else if (ev.xbutton.button == 1 || ev.xbutton.button == 3) handleDown(static_cast<int>(ev.xbutton.button), ev.xbutton.x, ev.xbutton.y);
                else if (ev.xbutton.button == 2) fireWin("middle_click", 0);
                break;
            case ButtonRelease:
                if (ev.xbutton.button == 1 || ev.xbutton.button == 3) handleUp(static_cast<int>(ev.xbutton.button), ev.xbutton.x, ev.xbutton.y);
                break;
            case KeyPress: case KeyRelease: {
                if (ev.type == KeyRelease && XPending(G.dpy)) {   // ignore X auto-repeat releases
                    XEvent nx; XPeekEvent(G.dpy, &nx);
                    if (nx.type == KeyPress && nx.xkey.time == ev.xkey.time && nx.xkey.keycode == ev.xkey.keycode) break;
                }
                char buf[64] = {0};
                KeySym ks = 0;
                Status st = 0;
                int n = 0;
                if (ev.type == KeyPress && G.xic) n = Xutf8LookupString(G.xic, &ev.xkey, buf, sizeof buf - 1, &ks, &st);
                else n = XLookupString(&ev.xkey, buf, sizeof buf - 1, &ks, nullptr);
                if (ks == 0) ks = XLookupKeysym(&ev.xkey, 0);
                std::string typed(buf, static_cast<size_t>(std::max(0, n)));
                if (!typed.empty() && static_cast<unsigned char>(typed[0]) < 32) typed.clear();
                handleKey(mapKeysym(ks, typed), typed, ev.type == KeyPress);
                break;
            }
            case ClientMessage:
                if (static_cast<Atom>(ev.xclient.data.l[0]) == G.wmDelete) {
                    if (G.winCb.count("close") && G.winCb["close"]) fireWin("close", 0); else G.quit = true;
                }
                break;
            default: break;
        }
    }
}

#endif

static bool g_inModalLoop = false;

// One iteration of the loop. Returns false when the program should stop.
static std::vector<void (*)(double)> g_frameHooks;   // used by the 3D module (scene_attach)
static bool loopOnce(double maxWaitSec) {
    if (!G.open) openWindow();
    cxi_keyboards_keys_poll();
    double now = nowSec();
#ifdef CXI_GUI_COCOA
    if (!G.headless) {
        if (maxWaitSec > 0) processOnePlatformEvent(maxWaitSec);   // sleeps until an event arrives or the time is up
        processXEvents();
    } else if (maxWaitSec > 0) {
        usleep(static_cast<useconds_t>(std::min(maxWaitSec, 0.01) * 1e6));
    }
#else
    if (!G.headless) {
        processXEvents();
        if (!XPending(G.dpy) && maxWaitSec > 0) {
            int fd = ConnectionNumber(G.dpy);
            fd_set fds; FD_ZERO(&fds); FD_SET(fd, &fds);
            struct timeval tv; tv.tv_sec = static_cast<long>(maxWaitSec); tv.tv_usec = static_cast<long>((maxWaitSec - std::floor(maxWaitSec)) * 1e6);
            select(fd + 1, &fds, nullptr, nullptr, &tv);
            processXEvents();
        }
    } else if (maxWaitSec > 0) {
        usleep(static_cast<useconds_t>(std::min(maxWaitSec, 0.01) * 1e6));
    }
#endif
    now = nowSec();
    double dt = std::min(0.1, now - (G.lastFrame > 0 ? G.lastFrame : now));
    G.lastFrame = now;
    G.frameDt = dt;
    tickTimers(now);
    bool anim = tickAnimations(now);
    bool hv = tickHover(std::max(dt, 0.001));
    G.toasts.erase(std::remove_if(G.toasts.begin(), G.toasts.end(), [&](const Toast& t) { return t.until < now; }), G.toasts.end());
    auto fr = G.winCb.find("frame");
    if (fr != G.winCb.end() && fr->second) { reinterpret_cast<PFnD>(fr->second)(dt); G.dirty = true; }
    for (auto hook : g_frameHooks) { hook(dt); G.dirty = true; }
    if (anim || hv || !G.toasts.empty()) G.dirty = true;
    Widget* f = W(G.focus);
    if (f && (f->kind == K_TextBox || f->kind == K_TextArea)) { static int lastPhase = -1; int ph = static_cast<int>((now - G.t0) * 2); if (ph != lastPhase) { lastPhase = ph; G.dirty = true; } }
    if (G.tipFor && now - G.hoverSince > 0.55 && now - G.hoverSince < 0.7) G.dirty = true;
    if (g_theme.bgKind == "aero" || g_theme.bgKind == "stars" || g_theme.bgKind == "maximal") {
        static double lastBg = 0;
        if (G.bgPattern.empty() && now - lastBg > 1.0 / 24) { lastBg = now; G.dirty = true; }
    }
    for (auto& kv : G.widgets) if (kv.second->kind == K_Canvas && kv.second->cb.count("draw")) { G.dirty = true; break; }
    if (g_layoutDirty) G.dirty = true;
    if (G.dirty) presentFrame();
    return !G.quit;
}

static void runLoop() {
    openWindow();
    const char* maxms = getenv("CXI_GUI_MAX_MS");
    double limit = maxms ? atof(maxms) / 1000.0 : 0;
    double start = nowSec();
    bool first = true;
    while (!G.quit) {
        double wait = 0.016;
        if (!G.dirty && G.anims.empty() && !G.winCb.count("frame") && g_frameHooks.empty()) wait = 0.05;
        loopOnce(first ? 0 : wait);
        first = false;
        if (G.headless && nowSec() - start >= limit && G.timers.empty()) break;
        if (G.headless && nowSec() - start > limit + 600) break;
    }
}

static void closeWindow() {
    if (!G.open) return;
    if (G.xsurf) { cairo_surface_destroy(G.xsurf); G.xsurf = nullptr; }
    if (G.offsurf) { cairo_surface_destroy(G.offsurf); G.offsurf = nullptr; }
#ifdef CXI_GUI_COCOA
    if (!G.headless) cxi_pf_close();
#else
    if (G.xic) { XDestroyIC(G.xic); G.xic = nullptr; }
    if (G.xim) { XCloseIM(G.xim); G.xim = nullptr; }
    if (G.dpy) { XDestroyWindow(G.dpy, G.win); XCloseDisplay(G.dpy); G.dpy = nullptr; }
#endif
    G.open = false;
}

static bool saveScreenshot(const std::string& path) {
    if (!G.open) openWindow();
    cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, G.W, G.H);
    cairo_t* cr = cairo_create(s);
    renderTarget(cr, G.W, G.H);
    cairo_destroy(cr);
    bool ok = cairo_surface_write_to_png(s, path.c_str()) == CAIRO_STATUS_SUCCESS;
    cairo_surface_destroy(s);
    return ok;
}

// ----- modal dialogs -------------------------------------------------------------------------------

static int g_modalResult = -1;
static std::string g_modalText;

static void modalClose(int64_t id) { Widget* w = W(id); if (w) g_modalResult = static_cast<int>(wnum(w, "modal_index", 0)); }

static int runModal(const std::string& title, const std::string& msg, const std::vector<std::string>& buttons, bool input, std::string& textIO) {
    if (!G.open) openWindow();
    if (G.headless && !getenv("CXI_GUI_MODAL")) { if (input) {} return 0; }
    std::string saved = G.buildScreen;
    G.buildScreen = "__modal";
    ++G.modalDepth;
    screenRoot("__modal");
    FontSpec f; f.family = g_theme.font; f.size = g_theme.fontSize;
    auto lines = wrapLines(msg, f, 360);
    double bodyH = lineHeight(f) * static_cast<double>(lines.size());
    double pw = 420, ph = 56 + bodyH + (input ? 52 : 0) + 64;
    double px = (G.W - pw) / 2, py = (G.H - ph) / 2;
    Widget* panel = newWidget(K_Panel, px, py, pw, ph); panel->modal = true; panel->text = title;
    panel->num["shadow_on"] = 1;
    Widget* lbl = newWidget(K_Label, 30, 46, 360, bodyH); lbl->modal = true; lbl->text = msg; lbl->num["wrap"] = 1; lbl->num["fixed_w"] = 1; lbl->num["fixed_h"] = 1;
    reparent(lbl, panel->id);
    Widget* tb = nullptr;
    if (input) { tb = newWidget(K_TextBox, 30, 50 + bodyH + 6, 360, 36); tb->modal = true; tb->text = textIO; tb->caret = tb->selAnchor = tb->text.size(); reparent(tb, panel->id); setFocus(tb->id); }
    double bx = pw - 20;
    g_modalResult = -1;
    for (size_t i = buttons.size(); i-- > 0;) {
        double bw = std::max(80.0, textWidth(buttons[i], f) + 36);
        bx -= bw;
        Widget* b = newWidget(K_Button, bx, ph - 56, bw, 38); b->modal = true; b->text = buttons[i]; b->num["modal_index"] = static_cast<double>(i);
        if (i == 0 && buttons.size() > 1) { b->col["bg"] = g_theme.accent; b->col["bg2"] = mixCol(g_theme.accent, 0x000000, 0.15); b->col["fg"] = g_theme.accentText; }
        b->cb["click"] = reinterpret_cast<void*>(&modalClose);
        reparent(b, panel->id);
        bx -= 10;
        if (i == 0 && !input) setFocus(b->id);
    }
    if (tb) tb->cb["enter"] = reinterpret_cast<void*>(+[](int64_t) { g_modalResult = 0; });
    G.buildScreen = saved;
    layoutAll();
    bool wasQuit = G.quit;
    while (g_modalResult < 0 && !G.quit) loopOnce(0.016);
    if (tb) textIO = tb->text;
    int64_t rid = screenRoot("__modal");
    Widget* root = W(rid);
    std::vector<int64_t> kids = root->kids;
    for (int64_t k : kids) destroyWidget(k);
    --G.modalDepth;
    G.focus = 0;
    (void)wasQuit;
    dirty();
    return g_modalResult < 0 ? static_cast<int>(buttons.size()) - 1 : g_modalResult;
}
