// std/keyboards — reading the keyboard in the background.
//
//   #add keyboards;
//   while (!key_down(KEY_Q)) { if (key_down(KEY_W)) { ... } sleep_ms(16); }
//
// Sources of key events (keys_mode):
//   "window"   events of a GUI window (exact press/release; used automatically when a window exists)
//   "terminal" raw terminal input read by a background thread (no key-up in terminals: a key counts as
//              held while repeats keep arriving, see keys_hold_ms)
//   "global"   X11 keyboard state of the whole desktop (Linux/X11 only, works while the program has no
//              focus; loaded with dlopen, so no extra link dependency)
//   "auto"     window if the GUI is open, otherwise terminal (default)

#include "runtime/cxi_internal.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <dlfcn.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

static int (*g_hasWindow)() = nullptr;   // set by the GUI module when it is linked in

namespace {

using Clock = std::chrono::steady_clock;

struct KeyState {
    std::mutex mu;
    std::condition_variable cv;
    std::set<int64_t> down;                  // keys that are held right now (window / global mode)
    std::map<int64_t, Clock::time_point> lastSeen;   // terminal mode: last event of a key
    std::set<int64_t> pressedFlag, releasedFlag;     // edge flags, consumed by key_pressed / key_released
    std::deque<int64_t> queue;               // presses in order (key_next / key_wait)
    std::deque<std::pair<int64_t, bool>> pending;    // events waiting for callbacks
    int64_t last = 0;
    std::map<int64_t, std::vector<void*>> onPress, onRelease;
    std::vector<void*> onAny;
    bool background = false;                 // callbacks run on the reader thread
    std::string mode = "auto";
    int holdMs = 130;
    bool started = false, terminalActive = false, globalActive = false;
    std::atomic<bool> stop{false};
    std::thread worker;
    bool termSaved = false;
    struct termios savedTerm;
    bool windowSeen = false;
};

KeyState& K() { static KeyState* k = new KeyState; return *k; }

typedef void (*FnI)(int64_t);
typedef void (*Fn0)();

void restoreTerminal() {
    KeyState& k = K();
    if (k.termSaved) { tcsetattr(STDIN_FILENO, TCSANOW, &k.savedTerm); k.termSaved = false; }
}

// Records an event. Must be called without the lock held.
void post(int64_t code, bool down) {
    KeyState& k = K();
    std::vector<void*> direct;
    std::vector<void*> any;
    bool bg;
    {
        std::lock_guard<std::mutex> g(k.mu);
        bool was = k.down.count(code) > 0;
        if (down) {
            k.down.insert(code);
            k.lastSeen[code] = Clock::now();
            if (was && k.terminalActive) { return; }   // terminal repeat: only refresh the hold time
            if (was) return;                          // key repeat in window mode
            k.pressedFlag.insert(code);
            k.queue.push_back(code);
            if (k.queue.size() > 256) k.queue.pop_front();
            k.last = code;
        } else {
            if (!was) return;
            k.down.erase(code);
            k.releasedFlag.insert(code);
        }
        k.pending.push_back({code, down});
        if (k.pending.size() > 1024) k.pending.pop_front();
        bg = k.background;
        if (bg) {
            auto& m = down ? k.onPress : k.onRelease;
            auto it = m.find(code);
            if (it != m.end()) direct = it->second;
            if (down) any = k.onAny;
            k.pending.pop_back();
        }
    }
    k.cv.notify_all();
    if (bg) {
        for (void* f : direct) reinterpret_cast<Fn0>(f)();
        for (void* f : any) reinterpret_cast<FnI>(f)(code);
    }
}

// ---- terminal reader ------------------------------------------------------------------------------

void terminalLoop() {
    KeyState& k = K();
    unsigned char buf[64];
    std::string pend;
    auto flush = [&](bool timedOut) {
        while (!pend.empty()) {
            unsigned char c = static_cast<unsigned char>(pend[0]);
            if (c == 27) {
                if (pend.size() == 1) { if (timedOut) { post(27, true); pend.erase(0, 1); continue; } return; }
                // CSI / SS3 sequences.
                if (pend[1] == '[' || pend[1] == 'O') {
                    size_t i = 2;
                    while (i < pend.size() && (std::isdigit(static_cast<unsigned char>(pend[i])) || pend[i] == ';')) ++i;
                    if (i >= pend.size()) { if (timedOut) { pend.clear(); } return; }
                    std::string num = pend.substr(2, i - 2);
                    char fin = pend[i];
                    int64_t code = 0;
                    switch (fin) {
                        case 'A': code = 1001; break; case 'B': code = 1002; break; case 'C': code = 1003; break; case 'D': code = 1004; break;
                        case 'H': code = 1005; break; case 'F': code = 1006; break;
                        case 'P': code = 1011; break; case 'Q': code = 1012; break; case 'R': code = 1013; break; case 'S': code = 1014; break;
                        case '~': {
                            int n = std::atoi(num.c_str());
                            if (n == 3) code = 1007; else if (n == 1 || n == 7) code = 1005; else if (n == 4 || n == 8) code = 1006;
                            else if (n == 5) code = 1008; else if (n == 6) code = 1009; else if (n == 2) code = 1010;
                            else if (n == 15) code = 1015; else if (n >= 11 && n <= 14) code = 1011 + (n - 11);
                            break;
                        }
                        default: break;
                    }
                    pend.erase(0, i + 1);
                    if (code) post(code, true);
                    continue;
                }
                // Alt+key: ESC followed by a character.
                pend.erase(0, 1);
                continue;
            }
            int64_t code = c;
            size_t used = 1;
            if (c == 13 || c == 10) code = 10;
            else if (c == 8 || c == 127) code = 127;
            else if (c >= 1 && c <= 26 && c != 9) code = 'a' + c - 1;      // Ctrl+letter
            else if (c >= 'A' && c <= 'Z') code = c - 'A' + 'a';
            else if (c >= 0xC0) {
                size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
                if (pend.size() < n) { if (timedOut) pend.clear(); return; }
                uint32_t cp = c & (c >= 0xF0 ? 0x07 : c >= 0xE0 ? 0x0F : 0x1F);
                for (size_t i = 1; i < n; ++i) cp = (cp << 6) | (static_cast<unsigned char>(pend[i]) & 0x3F);
                code = cp; used = n;
            }
            pend.erase(0, used);
            post(code, true);
        }
    };
    while (!k.stop.load()) {
        struct pollfd pfd{STDIN_FILENO, POLLIN, 0};
        int r = poll(&pfd, 1, 15);
        if (r > 0 && (pfd.revents & POLLIN)) {
            ssize_t n = read(STDIN_FILENO, buf, sizeof buf);
            if (n <= 0) { if (n == 0) break; continue; }
            pend.append(reinterpret_cast<char*>(buf), static_cast<size_t>(n));
            flush(false);
        } else if (!pend.empty()) {
            flush(true);
        }
        // Release keys that stopped repeating.
        std::vector<int64_t> up;
        {
            std::lock_guard<std::mutex> g(k.mu);
            auto now = Clock::now();
            for (int64_t code : k.down) {
                auto it = k.lastSeen.find(code);
                if (it == k.lastSeen.end() || std::chrono::duration_cast<std::chrono::milliseconds>(now - it->second).count() > k.holdMs) up.push_back(code);
            }
        }
        for (int64_t c : up) post(c, false);
    }
}

// ---- global X11 reader (dlopen) --------------------------------------------------------------------------

struct X11Api {
    void* lib = nullptr;
    void* (*XOpenDisplay)(const char*) = nullptr;
    int (*XQueryKeymap)(void*, char[32]) = nullptr;
    unsigned long (*XKeycodeToKeysym)(void*, unsigned char, int) = nullptr;
    int (*XCloseDisplay)(void*) = nullptr;
};

int64_t keysymToCode(unsigned long ks) {
    if (ks >= 'a' && ks <= 'z') return static_cast<int64_t>(ks);
    if (ks >= 'A' && ks <= 'Z') return static_cast<int64_t>(ks - 'A' + 'a');
    if (ks >= '0' && ks <= '9') return static_cast<int64_t>(ks);
    if (ks == 0x20) return 32;
    if (ks >= 0x21 && ks < 0x7f) return static_cast<int64_t>(ks);
    switch (ks) {
        case 0xff0d: case 0xff8d: return 10; case 0xff1b: return 27; case 0xff09: return 9; case 0xff08: return 127;
        case 0xffff: return 1007; case 0xff52: return 1001; case 0xff54: return 1002; case 0xff53: return 1003; case 0xff51: return 1004;
        case 0xff50: return 1005; case 0xff57: return 1006; case 0xff55: return 1008; case 0xff56: return 1009; case 0xff63: return 1010;
        case 0xffe3: case 0xffe4: return 2001; case 0xffe1: case 0xffe2: return 2002; case 0xffe9: case 0xffea: return 2003;
        default: break;
    }
    if (ks >= 0xffbe && ks <= 0xffc9) return 1011 + static_cast<int64_t>(ks - 0xffbe);
    return 0;
}

void globalLoop(X11Api api, void* dpy) {
    KeyState& k = K();
    int64_t table[256];
    for (int kc = 0; kc < 256; ++kc) table[kc] = kc >= 8 ? keysymToCode(api.XKeycodeToKeysym(dpy, static_cast<unsigned char>(kc), 0)) : 0;
    char prev[32] = {0};
    while (!k.stop.load()) {
        char cur[32];
        api.XQueryKeymap(dpy, cur);
        for (int kc = 8; kc < 256; ++kc) {
            bool a = (prev[kc / 8] >> (kc % 8)) & 1, b = (cur[kc / 8] >> (kc % 8)) & 1;
            if (a != b && table[kc]) post(table[kc], b);
        }
        std::memcpy(prev, cur, 32);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    api.XCloseDisplay(dpy);
}

void startLocked() {
    KeyState& k = K();
    if (k.started) return;
    std::string mode = k.mode;
    if (mode == "auto") mode = (g_hasWindow && g_hasWindow()) ? "window" : (isatty(STDIN_FILENO) ? "terminal" : "window");
    if (mode == "window") { k.started = true; return; }
    k.stop = false;
    if (mode == "global") {
        X11Api api;
        api.lib = dlopen("libX11.so.6", RTLD_NOW);
        if (!api.lib) api.lib = dlopen("libX11.so", RTLD_NOW);
        if (api.lib) {
            api.XOpenDisplay = reinterpret_cast<decltype(api.XOpenDisplay)>(dlsym(api.lib, "XOpenDisplay"));
            api.XQueryKeymap = reinterpret_cast<decltype(api.XQueryKeymap)>(dlsym(api.lib, "XQueryKeymap"));
            api.XKeycodeToKeysym = reinterpret_cast<decltype(api.XKeycodeToKeysym)>(dlsym(api.lib, "XKeycodeToKeysym"));
            api.XCloseDisplay = reinterpret_cast<decltype(api.XCloseDisplay)>(dlsym(api.lib, "XCloseDisplay"));
        }
        void* dpy = (api.lib && api.XOpenDisplay && api.XQueryKeymap && api.XKeycodeToKeysym && api.XCloseDisplay) ? api.XOpenDisplay(nullptr) : nullptr;
        if (!dpy) { k.mode = "terminal"; mode = "terminal"; }   // no X11: fall back to the terminal
        else {
            k.globalActive = true;
            k.started = true;
            k.worker = std::thread(globalLoop, api, dpy);
            return;
        }
    }
    if (mode == "terminal") {
        if (!isatty(STDIN_FILENO)) { k.started = true; return; }
        if (tcgetattr(STDIN_FILENO, &k.savedTerm) == 0) {
            k.termSaved = true;
            struct termios raw = k.savedTerm;
            raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
            raw.c_cc[VMIN] = 0; raw.c_cc[VTIME] = 0;
            tcsetattr(STDIN_FILENO, TCSANOW, &raw);
            static bool registered = false;
            if (!registered) { registered = true; std::atexit(restoreTerminal); }
        }
        k.terminalActive = true;
        k.started = true;
        k.worker = std::thread(terminalLoop);
    }
}

void ensure() {
    KeyState& k = K();
    std::lock_guard<std::mutex> g(k.mu);
    startLocked();
}

bool heldNow(int64_t code) {
    KeyState& k = K();
    return k.down.count(code) > 0;
}

std::string lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }

const std::map<std::string, int64_t>& names() {
    static const std::map<std::string, int64_t> m = {
        {"up", 1001}, {"down", 1002}, {"right", 1003}, {"left", 1004}, {"home", 1005}, {"end", 1006}, {"delete", 1007}, {"del", 1007},
        {"pageup", 1008}, {"pagedown", 1009}, {"insert", 1010}, {"enter", 10}, {"return", 10}, {"esc", 27}, {"escape", 27}, {"tab", 9},
        {"backspace", 127}, {"space", 32}, {"ctrl", 2001}, {"control", 2001}, {"shift", 2002}, {"alt", 2003},
        {"f1", 1011}, {"f2", 1012}, {"f3", 1013}, {"f4", 1014}, {"f5", 1015}, {"f6", 1016}, {"f7", 1017}, {"f8", 1018}, {"f9", 1019}, {"f10", 1020}, {"f11", 1021}, {"f12", 1022}};
    return m;
}

}  // namespace

typedef int32_t cxbool;
typedef int32_t cxchar;
typedef void* CxFn0;
typedef void* CxFnI;
typedef void* CxIntList;

extern "C" {

// Called by the GUI for every key event of its window.
void cxi_keyboards_set_probe(int (*f)()) { g_hasWindow = f; }
void cxi_keyboards_feed(int64_t code, int down) { if (code > 0) post(code, down != 0); }

// ----- constants (letters, digits and the special keys also found in the gui module) ----------------------------------
// const KEY_A: i64 = 97
// const KEY_B: i64 = 98
// const KEY_C: i64 = 99
// const KEY_D: i64 = 100
// const KEY_E: i64 = 101
// const KEY_F: i64 = 102
// const KEY_G: i64 = 103
// const KEY_H: i64 = 104
// const KEY_I: i64 = 105
// const KEY_J: i64 = 106
// const KEY_K: i64 = 107
// const KEY_L: i64 = 108
// const KEY_M: i64 = 109
// const KEY_N: i64 = 110
// const KEY_O: i64 = 111
// const KEY_P: i64 = 112
// const KEY_Q: i64 = 113
// const KEY_R: i64 = 114
// const KEY_S: i64 = 115
// const KEY_T: i64 = 116
// const KEY_U: i64 = 117
// const KEY_V: i64 = 118
// const KEY_W: i64 = 119
// const KEY_X: i64 = 120
// const KEY_Y: i64 = 121
// const KEY_Z: i64 = 122
// const KEY_0: i64 = 48
// const KEY_1: i64 = 49
// const KEY_2: i64 = 50
// const KEY_3: i64 = 51
// const KEY_4: i64 = 52
// const KEY_5: i64 = 53
// const KEY_6: i64 = 54
// const KEY_7: i64 = 55
// const KEY_8: i64 = 56
// const KEY_9: i64 = 57
// const KEY_UP: i64 = 1001
// const KEY_DOWN: i64 = 1002
// const KEY_RIGHT: i64 = 1003
// const KEY_LEFT: i64 = 1004
// const KEY_ENTER: i64 = 10
// const KEY_ESC: i64 = 27
// const KEY_TAB: i64 = 9
// const KEY_SPACE: i64 = 32
// const KEY_BACKSPACE: i64 = 127
// const KEY_SHIFT: i64 = 2002
// const KEY_CTRL: i64 = 2001
// const KEY_ALT: i64 = 2003

// ----- control ------------------------------------------------------------------------------------------------------------

void cxi_keyboards_keys_mode(CxiStr* mode) {
    std::string m = lower(cxi_path_of(mode));
    if (m != "auto" && m != "window" && m != "terminal" && m != "global") { cxi_raise_cstr("keys_mode: use \"auto\", \"window\", \"terminal\" or \"global\""); return; }
    KeyState& k = K();
    bool restart;
    {
        std::lock_guard<std::mutex> g(k.mu);
        restart = k.started && k.mode != m;
        k.mode = m;
    }
    if (restart) {
        k.stop = true;
        if (k.worker.joinable()) k.worker.join();
        restoreTerminal();
        std::lock_guard<std::mutex> g(k.mu);
        k.started = k.terminalActive = k.globalActive = false;
        k.down.clear();
    }
}
void cxi_keyboards_keys_start() { ensure(); }
void cxi_keyboards_keys_stop() {
    KeyState& k = K();
    k.stop = true;
    if (k.worker.joinable()) k.worker.join();
    restoreTerminal();
    std::lock_guard<std::mutex> g(k.mu);
    k.started = k.terminalActive = k.globalActive = false;
    k.down.clear();
}
void cxi_keyboards_keys_hold_ms(int64_t ms) { std::lock_guard<std::mutex> g(K().mu); K().holdMs = static_cast<int>(std::clamp<int64_t>(ms, 20, 2000)); }
void cxi_keyboards_keys_background(cxbool on) { std::lock_guard<std::mutex> g(K().mu); K().background = on != 0; }

// ----- state ----------------------------------------------------------------------------------------------------------------------

cxbool cxi_keyboards_key_down(int64_t code) { ensure(); std::lock_guard<std::mutex> g(K().mu); return heldNow(code) ? 1 : 0; }
cxbool cxi_keyboards_key_pressed(int64_t code) { ensure(); std::lock_guard<std::mutex> g(K().mu); return K().pressedFlag.erase(code) ? 1 : 0; }
cxbool cxi_keyboards_key_released(int64_t code) { ensure(); std::lock_guard<std::mutex> g(K().mu); return K().releasedFlag.erase(code) ? 1 : 0; }
cxbool cxi_keyboards_any_key_down() { ensure(); std::lock_guard<std::mutex> g(K().mu); return K().down.empty() ? 0 : 1; }
int64_t cxi_keyboards_key_last() { ensure(); std::lock_guard<std::mutex> g(K().mu); return K().last; }
CxIntList cxi_keyboards_keys_down() {
    ensure();
    CxiList* l = static_cast<CxiList*>(cxi_list_new(8));
    std::lock_guard<std::mutex> g(K().mu);
    for (int64_t c : K().down) cxi_list_push(l, &c);
    return l;
}
void cxi_keyboards_key_clear() { std::lock_guard<std::mutex> g(K().mu); K().queue.clear(); K().pressedFlag.clear(); K().releasedFlag.clear(); K().pending.clear(); }

// -1, 0 or 1 from two keys: axis(KEY_A, KEY_D)
int64_t cxi_keyboards_axis(int64_t neg, int64_t pos) { ensure(); std::lock_guard<std::mutex> g(K().mu); return (heldNow(pos) ? 1 : 0) - (heldNow(neg) ? 1 : 0); }
// A / D and the left / right arrows
int64_t cxi_keyboards_axis_x() { ensure(); std::lock_guard<std::mutex> g(K().mu); return ((heldNow('d') || heldNow(1003)) ? 1 : 0) - ((heldNow('a') || heldNow(1004)) ? 1 : 0); }
// W / S and the up / down arrows: up is +1
int64_t cxi_keyboards_axis_y() { ensure(); std::lock_guard<std::mutex> g(K().mu); return ((heldNow('w') || heldNow(1001)) ? 1 : 0) - ((heldNow('s') || heldNow(1002)) ? 1 : 0); }

// ----- waiting for keys ------------------------------------------------------------------------------------------------------

// Next key press from the queue, or 0 when there is none.
int64_t cxi_keyboards_key_next() {
    ensure();
    std::lock_guard<std::mutex> g(K().mu);
    if (K().queue.empty()) return 0;
    int64_t c = K().queue.front();
    K().queue.pop_front();
    return c;
}
// Waits for a key press (timeout in ms, 0 = forever) and returns its code, 0 on timeout.
int64_t cxi_keyboards_key_wait_ms(int64_t ms) {
    ensure();
    KeyState& k = K();
    std::unique_lock<std::mutex> lk(k.mu);
    auto ready = [&] { return !k.queue.empty(); };
    if (ms <= 0) k.cv.wait(lk, ready); else k.cv.wait_for(lk, std::chrono::milliseconds(ms), ready);
    if (k.queue.empty()) return 0;
    int64_t c = k.queue.front();
    k.queue.pop_front();
    return c;
}
int64_t cxi_keyboards_key_wait() { return cxi_keyboards_key_wait_ms(0); }

// ----- callbacks -------------------------------------------------------------------------------------------------------------------

void cxi_keyboards_key_on(int64_t code, CxFn0 fn) { std::lock_guard<std::mutex> g(K().mu); K().onPress[code].push_back(fn); }
void cxi_keyboards_key_on_release(int64_t code, CxFn0 fn) { std::lock_guard<std::mutex> g(K().mu); K().onRelease[code].push_back(fn); }
void cxi_keyboards_key_on_any(CxFnI fn) { std::lock_guard<std::mutex> g(K().mu); K().onAny.push_back(fn); }
void cxi_keyboards_key_off_all() { std::lock_guard<std::mutex> g(K().mu); K().onPress.clear(); K().onRelease.clear(); K().onAny.clear(); }

// Runs the callbacks of the events that arrived since the last call. The GUI calls it for every frame.
void cxi_keyboards_keys_poll() {
    KeyState& k = K();
    std::deque<std::pair<int64_t, bool>> ev;
    std::map<int64_t, std::vector<void*>> press, release;
    std::vector<void*> any;
    {
        std::lock_guard<std::mutex> g(k.mu);
        if (k.pending.empty()) return;
        ev.swap(k.pending);
        press = k.onPress; release = k.onRelease; any = k.onAny;
    }
    for (auto& e : ev) {
        auto& m = e.second ? press : release;
        auto it = m.find(e.first);
        if (it != m.end()) for (void* f : it->second) reinterpret_cast<Fn0>(f)();
        if (e.second) for (void* f : any) reinterpret_cast<FnI>(f)(e.first);
    }
}

// ----- names -----------------------------------------------------------------------------------------------------------------------------

int64_t cxi_keyboards_key(CxiStr* name) {
    std::string n = lower(cxi_path_of(name));
    auto it = names().find(n);
    if (it != names().end()) return it->second;
    if (n.size() == 1) return static_cast<unsigned char>(n[0]);
    cxi_raise_cstr(("unknown key name: " + n).c_str());
    return 0;
}
CxiStr* cxi_keyboards_key_name(int64_t code) {
    for (auto& kv : names()) if (kv.second == code && kv.first.size() > 1 && kv.first != "del" && kv.first != "return" && kv.first != "escape" && kv.first != "control") return cxi_str_of(kv.first);
    if (code >= 33 && code < 127) return cxi_str_of(std::string(1, static_cast<char>(code)));
    return cxi_str_of("key" + std::to_string(code));
}

}  // extern "C"
