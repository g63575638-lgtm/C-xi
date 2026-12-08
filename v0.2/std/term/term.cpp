// std/term — terminal control: colors, cursor, raw input, simple widgets.

#include "runtime/cxi_internal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <sstream>
#include <string>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <thread>
#include <unistd.h>

static std::string S(CxiStr* s) { return cxi_path_of(s); }

// Number of UTF-8 code points, ignoring ANSI escape sequences.
static int64_t visibleLen(const std::string& s) {
    int64_t n = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == 0x1B && i + 1 < s.size() && s[i + 1] == '[') {
            i += 2;
            while (i < s.size() && !(s[i] >= '@' && s[i] <= '~')) ++i;
            continue;
        }
        if ((c & 0xC0) != 0x80) ++n;
    }
    return n;
}

static CxiStr* wrap(const std::string& codes, CxiStr* text) {
    std::string r = "\033[" + codes + "m" + S(text) + "\033[0m";
    return cxi_str_of(r);
}

static CxiStr* out(const std::string& s) { return cxi_str_of(s); }

// ---------------------------------------------------------------------------
// Raw keyboard input
// ---------------------------------------------------------------------------

static struct termios g_saved;
static bool g_rawOn = false;

static void rawOn() {
    if (g_rawOn || !isatty(STDIN_FILENO)) return;
    tcgetattr(STDIN_FILENO, &g_saved);
    struct termios t = g_saved;
    t.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
    g_rawOn = true;
}

static void rawOff() {
    if (!g_rawOn) return;
    tcsetattr(STDIN_FILENO, TCSANOW, &g_saved);
    g_rawOn = false;
}

static bool inputReady(int ms) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    struct timeval tv;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    return select(STDIN_FILENO + 1, &fds, nullptr, nullptr, ms < 0 ? nullptr : &tv) > 0;
}

static int readByte() {
    unsigned char c;
    ssize_t n = read(STDIN_FILENO, &c, 1);
    return n == 1 ? c : -1;
}

// Key codes: printable keys return their Unicode code point; special keys:
//   1001 up  1002 down  1003 right  1004 left  1005 home  1006 end
//   1007 delete  1008 page up  1009 page down  1010 insert  1011..1022 F1..F12
static int64_t readKey() {
    int c = readByte();
    if (c < 0) return -1;
    if (c == 0x1B) {
        if (!inputReady(25)) return 27;
        int c2 = readByte();
        if (c2 == '[' || c2 == 'O') {
            int c3 = readByte();
            if (c2 == 'O') {
                if (c3 >= 'P' && c3 <= 'S') return 1011 + (c3 - 'P');
                return 27;
            }
            switch (c3) {
                case 'A': return 1001;
                case 'B': return 1002;
                case 'C': return 1003;
                case 'D': return 1004;
                case 'H': return 1005;
                case 'F': return 1006;
                default: break;
            }
            if (c3 >= '0' && c3 <= '9') {
                int num = c3 - '0';
                int c4 = readByte();
                while (c4 >= '0' && c4 <= '9') { num = num * 10 + (c4 - '0'); c4 = readByte(); }
                if (c4 == '~') {
                    switch (num) {
                        case 1: return 1005;
                        case 2: return 1010;
                        case 3: return 1007;
                        case 4: return 1006;
                        case 5: return 1008;
                        case 6: return 1009;
                        case 15: return 1015;
                        case 17: return 1016;
                        case 18: return 1017;
                        case 19: return 1018;
                        case 20: return 1019;
                        case 21: return 1020;
                        case 23: return 1021;
                        case 24: return 1022;
                        default: break;
                    }
                }
            }
            return 27;
        }
        return 27;
    }
    if (c < 0x80) return c;
    int extra = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
    int64_t cp = extra == 1 ? (c & 0x1F) : extra == 2 ? (c & 0x0F) : (c & 0x07);
    for (int i = 0; i < extra; ++i) {
        int b = readByte();
        if (b < 0) break;
        cp = (cp << 6) | (b & 0x3F);
    }
    return cp;
}

extern "C" {

// ----- colors and styles ------------------------------------------------------

CxiStr* cxi_term_red(CxiStr* s) { return wrap("31", s); }
CxiStr* cxi_term_green(CxiStr* s) { return wrap("32", s); }
CxiStr* cxi_term_yellow(CxiStr* s) { return wrap("33", s); }
CxiStr* cxi_term_blue(CxiStr* s) { return wrap("34", s); }
CxiStr* cxi_term_magenta(CxiStr* s) { return wrap("35", s); }
CxiStr* cxi_term_cyan(CxiStr* s) { return wrap("36", s); }
CxiStr* cxi_term_white(CxiStr* s) { return wrap("37", s); }
CxiStr* cxi_term_gray(CxiStr* s) { return wrap("90", s); }
CxiStr* cxi_term_bold(CxiStr* s) { return wrap("1", s); }
CxiStr* cxi_term_dim(CxiStr* s) { return wrap("2", s); }
CxiStr* cxi_term_italic(CxiStr* s) { return wrap("3", s); }
CxiStr* cxi_term_underline(CxiStr* s) { return wrap("4", s); }
CxiStr* cxi_term_blink(CxiStr* s) { return wrap("5", s); }
CxiStr* cxi_term_invert(CxiStr* s) { return wrap("7", s); }
CxiStr* cxi_term_strike(CxiStr* s) { return wrap("9", s); }

CxiStr* cxi_term_rgb(CxiStr* s, int64_t r, int64_t g, int64_t b) {
    return wrap("38;2;" + std::to_string(std::clamp<int64_t>(r, 0, 255)) + ";" +
                    std::to_string(std::clamp<int64_t>(g, 0, 255)) + ";" +
                    std::to_string(std::clamp<int64_t>(b, 0, 255)),
                s);
}

CxiStr* cxi_term_bg_rgb(CxiStr* s, int64_t r, int64_t g, int64_t b) {
    return wrap("48;2;" + std::to_string(std::clamp<int64_t>(r, 0, 255)) + ";" +
                    std::to_string(std::clamp<int64_t>(g, 0, 255)) + ";" +
                    std::to_string(std::clamp<int64_t>(b, 0, 255)),
                s);
}

// style("text", "bold red on_blue underline")
CxiStr* cxi_term_style(CxiStr* text, CxiStr* spec) {
    static const std::map<std::string, int> codes = {
        {"bold", 1}, {"dim", 2}, {"italic", 3}, {"underline", 4}, {"blink", 5}, {"invert", 7},
        {"strike", 9}, {"black", 30}, {"red", 31}, {"green", 32}, {"yellow", 33}, {"blue", 34},
        {"magenta", 35}, {"cyan", 36}, {"white", 37}, {"gray", 90}, {"bright_red", 91},
        {"bright_green", 92}, {"bright_yellow", 93}, {"bright_blue", 94}, {"bright_magenta", 95},
        {"bright_cyan", 96}, {"bright_white", 97}, {"on_black", 40}, {"on_red", 41},
        {"on_green", 42}, {"on_yellow", 43}, {"on_blue", 44}, {"on_magenta", 45}, {"on_cyan", 46},
        {"on_white", 47}, {"on_gray", 100},
    };
    std::istringstream is(S(spec));
    std::string w, joined;
    while (is >> w) {
        auto it = codes.find(w);
        if (it == codes.end()) continue;
        if (!joined.empty()) joined += ";";
        joined += std::to_string(it->second);
    }
    if (joined.empty()) return text;
    return wrap(joined, text);
}

CxiStr* cxi_term_strip(CxiStr* s) {
    std::string in = S(s), r;
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == 0x1B && i + 1 < in.size() && in[i + 1] == '[') {
            i += 2;
            while (i < in.size() && !(in[i] >= '@' && in[i] <= '~')) ++i;
            continue;
        }
        r.push_back(in[i]);
    }
    return out(r);
}

int64_t cxi_term_visible_length(CxiStr* s) { return visibleLen(S(s)); }

// ----- cursor and screen ------------------------------------------------------

void cxi_term_cursor_to(int64_t row, int64_t col) { printf("\033[%lld;%lldH", (long long)row, (long long)col); }
void cxi_term_cursor_up(int64_t n) { if (n > 0) printf("\033[%lldA", (long long)n); }
void cxi_term_cursor_down(int64_t n) { if (n > 0) printf("\033[%lldB", (long long)n); }
void cxi_term_cursor_right(int64_t n) { if (n > 0) printf("\033[%lldC", (long long)n); }
void cxi_term_cursor_left(int64_t n) { if (n > 0) printf("\033[%lldD", (long long)n); }
void cxi_term_cursor_hide() { fputs("\033[?25l", stdout); }
void cxi_term_cursor_show() { fputs("\033[?25h", stdout); }
void cxi_term_cursor_save() { fputs("\033[s", stdout); }
void cxi_term_cursor_restore() { fputs("\033[u", stdout); }
void cxi_term_clear_line() { fputs("\033[2K\r", stdout); }
void cxi_term_clear_screen() { fputs("\033[2J\033[H", stdout); }
void cxi_term_clear_below() { fputs("\033[J", stdout); }
void cxi_term_alt_screen(int32_t on) { fputs((on & 0xFF) ? "\033[?1049h" : "\033[?1049l", stdout); }
void cxi_term_set_title(CxiStr* t) { printf("\033]0;%s\007", S(t).c_str()); }
void cxi_term_beep() { fputc('\a', stdout); fflush(stdout); }
void cxi_term_reset() { fputs("\033[0m\033[?25h", stdout); }

int64_t cxi_term_width() {
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0 && w.ws_col > 0) return w.ws_col;
    const char* c = getenv("COLUMNS");
    return c ? atoi(c) : 80;
}

int64_t cxi_term_height() {
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0 && w.ws_row > 0) return w.ws_row;
    const char* c = getenv("LINES");
    return c ? atoi(c) : 24;
}

int32_t cxi_term_is_tty() { return isatty(STDOUT_FILENO) ? 1 : 0; }

// ----- keyboard ---------------------------------------------------------------

void cxi_term_raw_mode(int32_t on) {
    if (on & 0xFF) { rawOn(); atexit(rawOff); }
    else rawOff();
}

int64_t cxi_term_getch() {
    fflush(stdout);
    bool was = g_rawOn;
    if (!was) rawOn();
    int64_t k = readKey();
    if (!was) rawOff();
    return k;
}

// Waits up to `ms` milliseconds; returns -1 when nothing was pressed.
int64_t cxi_term_getch_timeout(int64_t ms) {
    fflush(stdout);
    bool was = g_rawOn;
    if (!was) rawOn();
    int64_t k = -1;
    if (inputReady(static_cast<int>(ms))) k = readKey();
    if (!was) rawOff();
    return k;
}

int32_t cxi_term_kbhit() { return inputReady(0) ? 1 : 0; }

CxiStr* cxi_term_key_name(int64_t k) {
    switch (k) {
        case 1001: return out("up");
        case 1002: return out("down");
        case 1003: return out("right");
        case 1004: return out("left");
        case 1005: return out("home");
        case 1006: return out("end");
        case 1007: return out("delete");
        case 1008: return out("pageup");
        case 1009: return out("pagedown");
        case 1010: return out("insert");
        case 10: case 13: return out("enter");
        case 27: return out("esc");
        case 127: case 8: return out("backspace");
        case 9: return out("tab");
        case 32: return out("space");
        default: break;
    }
    if (k >= 1011 && k <= 1022) return out("f" + std::to_string(k - 1010));
    if (k < 0) return out("");
    if (k < 32) return out("ctrl+" + std::string(1, static_cast<char>('a' + k - 1)));
    return cxi_str_from_char(static_cast<int32_t>(k));
}

CxiStr* cxi_term_read_password(CxiStr* prompt) {
    if (prompt && prompt->len) { cxi_print_str(prompt); fflush(stdout); }
    struct termios old, t;
    bool tty = isatty(STDIN_FILENO);
    if (tty) { tcgetattr(STDIN_FILENO, &old); t = old; t.c_lflag &= ~static_cast<tcflag_t>(ECHO); tcsetattr(STDIN_FILENO, TCSANOW, &t); }
    std::string line;
    int c;
    while ((c = fgetc(stdin)) != EOF && c != '\n') line.push_back(static_cast<char>(c));
    if (tty) { tcsetattr(STDIN_FILENO, TCSANOW, &old); fputc('\n', stdout); }
    return out(line);
}

// ----- widgets ----------------------------------------------------------------

CxiStr* cxi_term_progress_bar(double fraction, int64_t width) {
    fraction = std::clamp(fraction, 0.0, 1.0);
    if (width < 3) width = 3;
    int64_t filled = static_cast<int64_t>(std::lround(fraction * static_cast<double>(width)));
    std::string r = "[";
    for (int64_t i = 0; i < width; ++i) r += i < filled ? "█" : "░";
    char pct[16];
    snprintf(pct, sizeof pct, "] %3d%%", static_cast<int>(std::lround(fraction * 100)));
    return out(r + pct);
}

CxiStr* cxi_term_spinner(int64_t i) {
    static const char* frames[] = {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"};
    return out(frames[((i % 10) + 10) % 10]);
}

CxiStr* cxi_term_hr(int64_t width, CxiStr* ch) {
    std::string c = ch && ch->len ? S(ch) : "─";
    std::string r;
    for (int64_t i = 0; i < width; ++i) r += c;
    return out(r);
}

static std::vector<std::string> splitLines(const std::string& s) {
    std::vector<std::string> v;
    std::string cur;
    for (char c : s) {
        if (c == '\n') { v.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    v.push_back(cur);
    return v;
}

static std::string rep(const std::string& s, int64_t n) {
    std::string r;
    for (int64_t i = 0; i < n; ++i) r += s;
    return r;
}

// box("text", "single|double|round|bold|ascii")
CxiStr* cxi_term_box(CxiStr* text, CxiStr* style) {
    std::string st = S(style);
    const char *tl = "┌", *tr = "┐", *bl = "└", *br = "┘", *h = "─", *v = "│";
    if (st == "double") { tl = "╔"; tr = "╗"; bl = "╚"; br = "╝"; h = "═"; v = "║"; }
    else if (st == "round") { tl = "╭"; tr = "╮"; bl = "╰"; br = "╯"; }
    else if (st == "bold") { tl = "┏"; tr = "┓"; bl = "┗"; br = "┛"; h = "━"; v = "┃"; }
    else if (st == "ascii") { tl = "+"; tr = "+"; bl = "+"; br = "+"; h = "-"; v = "|"; }
    auto lines = splitLines(S(text));
    int64_t w = 0;
    for (auto& l : lines) w = std::max(w, visibleLen(l));
    std::string r = std::string(tl) + rep(h, w + 2) + tr + "\n";
    for (auto& l : lines) r += std::string(v) + " " + l + std::string(static_cast<size_t>(w - visibleLen(l)), ' ') + " " + v + "\n";
    r += std::string(bl) + rep(h, w + 2) + br;
    return out(r);
}

// table(rows) renders a list<list<str>>; the first row is the header.
CxiStr* cxi_term_table(void* rowsList) {
    CxiList* rows = static_cast<CxiList*>(rowsList);
    std::vector<std::vector<std::string>> cells;
    std::vector<int64_t> widths;
    if (rows) {
        for (int64_t i = 0; i < rows->len; ++i) {
            CxiList* row = *reinterpret_cast<CxiList**>(rows->data + i * rows->elemSize);
            std::vector<std::string> r;
            if (row) for (int64_t j = 0; j < row->len; ++j) {
                CxiStr* c = *reinterpret_cast<CxiStr**>(row->data + j * row->elemSize);
                r.push_back(S(c));
            }
            for (size_t j = 0; j < r.size(); ++j) {
                if (widths.size() <= j) widths.push_back(0);
                widths[j] = std::max(widths[j], visibleLen(r[j]));
            }
            cells.push_back(r);
        }
    }
    auto line = [&](const char* l, const char* m, const char* r) {
        std::string s = l;
        for (size_t j = 0; j < widths.size(); ++j) { s += rep("─", widths[j] + 2); s += j + 1 < widths.size() ? m : r; }
        return s;
    };
    std::string res = line("┌", "┬", "┐") + "\n";
    for (size_t i = 0; i < cells.size(); ++i) {
        res += "│";
        for (size_t j = 0; j < widths.size(); ++j) {
            std::string c = j < cells[i].size() ? cells[i][j] : "";
            res += " " + c + std::string(static_cast<size_t>(widths[j] - visibleLen(c)), ' ') + " │";
        }
        res += "\n";
        if (i == 0 && cells.size() > 1) res += line("├", "┼", "┤") + "\n";
    }
    res += line("└", "┴", "┘");
    return out(res);
}

CxiStr* cxi_term_center_text(CxiStr* text, int64_t width) {
    std::string t = S(text);
    int64_t len = visibleLen(t);
    if (width <= len) return text;
    int64_t left = (width - len) / 2;
    return out(std::string(static_cast<size_t>(left), ' ') + t);
}

void cxi_term_typewriter(CxiStr* text, int64_t ms) {
    std::string t = S(text);
    for (size_t i = 0; i < t.size();) {
        size_t n = 1;
        unsigned char c = static_cast<unsigned char>(t[i]);
        if ((c & 0xE0) == 0xC0) n = 2; else if ((c & 0xF0) == 0xE0) n = 3; else if ((c & 0xF8) == 0xF0) n = 4;
        fwrite(t.data() + i, 1, std::min(n, t.size() - i), stdout);
        fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        i += n;
    }
}

CxiStr* cxi_term_rainbow(CxiStr* text) {
    std::string t = S(text), r;
    int idx = 0;
    for (size_t i = 0; i < t.size();) {
        size_t n = 1;
        unsigned char c = static_cast<unsigned char>(t[i]);
        if ((c & 0xE0) == 0xC0) n = 2; else if ((c & 0xF0) == 0xE0) n = 3; else if ((c & 0xF8) == 0xF0) n = 4;
        double h = std::fmod(idx * 0.12, 1.0) * 6.0;
        int ii = static_cast<int>(h);
        double f = h - ii;
        double R = 0, G = 0, B = 0;
        switch (ii % 6) {
            case 0: R = 1; G = f; B = 0; break;
            case 1: R = 1 - f; G = 1; B = 0; break;
            case 2: R = 0; G = 1; B = f; break;
            case 3: R = 0; G = 1 - f; B = 1; break;
            case 4: R = f; G = 0; B = 1; break;
            default: R = 1; G = 0; B = 1 - f; break;
        }
        char buf[40];
        snprintf(buf, sizeof buf, "\033[38;2;%d;%d;%dm", int(R * 255), int(G * 255), int(B * 255));
        r += buf;
        r.append(t, i, std::min(n, t.size() - i));
        if (t[i] != ' ') ++idx;
        i += n;
    }
    r += "\033[0m";
    return out(r);
}

// Big block letters (5 rows). Supports A-Z, 0-9 and a few symbols.
CxiStr* cxi_term_banner(CxiStr* text) {
    static const std::map<char, std::vector<std::string>> font = {
        {'A', {" ███ ", "█   █", "█████", "█   █", "█   █"}}, {'B', {"████ ", "█   █", "████ ", "█   █", "████ "}},
        {'C', {" ████", "█    ", "█    ", "█    ", " ████"}}, {'D', {"████ ", "█   █", "█   █", "█   █", "████ "}},
        {'E', {"█████", "█    ", "████ ", "█    ", "█████"}}, {'F', {"█████", "█    ", "████ ", "█    ", "█    "}},
        {'G', {" ████", "█    ", "█  ██", "█   █", " ████"}}, {'H', {"█   █", "█   █", "█████", "█   █", "█   █"}},
        {'I', {"█████", "  █  ", "  █  ", "  █  ", "█████"}}, {'J', {"  ███", "    █", "    █", "█   █", " ███ "}},
        {'K', {"█   █", "█  █ ", "███  ", "█  █ ", "█   █"}}, {'L', {"█    ", "█    ", "█    ", "█    ", "█████"}},
        {'M', {"█   █", "██ ██", "█ █ █", "█   █", "█   █"}}, {'N', {"█   █", "██  █", "█ █ █", "█  ██", "█   █"}},
        {'O', {" ███ ", "█   █", "█   █", "█   █", " ███ "}}, {'P', {"████ ", "█   █", "████ ", "█    ", "█    "}},
        {'Q', {" ███ ", "█   █", "█ █ █", "█  █ ", " ██ █"}}, {'R', {"████ ", "█   █", "████ ", "█  █ ", "█   █"}},
        {'S', {" ████", "█    ", " ███ ", "    █", "████ "}}, {'T', {"█████", "  █  ", "  █  ", "  █  ", "  █  "}},
        {'U', {"█   █", "█   █", "█   █", "█   █", " ███ "}}, {'V', {"█   █", "█   █", "█   █", " █ █ ", "  █  "}},
        {'W', {"█   █", "█   █", "█ █ █", "██ ██", "█   █"}}, {'X', {"█   █", " █ █ ", "  █  ", " █ █ ", "█   █"}},
        {'Y', {"█   █", " █ █ ", "  █  ", "  █  ", "  █  "}}, {'Z', {"█████", "   █ ", "  █  ", " █   ", "█████"}},
        {'0', {" ███ ", "█  ██", "█ █ █", "██  █", " ███ "}}, {'1', {"  █  ", " ██  ", "  █  ", "  █  ", " ███ "}},
        {'2', {" ███ ", "█   █", "  ██ ", " █   ", "█████"}}, {'3', {"████ ", "    █", " ███ ", "    █", "████ "}},
        {'4', {"█  █ ", "█  █ ", "█████", "   █ ", "   █ "}}, {'5', {"█████", "█    ", "████ ", "    █", "████ "}},
        {'6', {" ███ ", "█    ", "████ ", "█   █", " ███ "}}, {'7', {"█████", "    █", "   █ ", "  █  ", "  █  "}},
        {'8', {" ███ ", "█   █", " ███ ", "█   █", " ███ "}}, {'9', {" ███ ", "█   █", " ████", "    █", " ███ "}},
        {' ', {"     ", "     ", "     ", "     ", "     "}}, {'!', {"  █  ", "  █  ", "  █  ", "     ", "  █  "}},
        {'?', {" ███ ", "█   █", "  ██ ", "     ", "  █  "}}, {'.', {"     ", "     ", "     ", "     ", "  █  "}},
        {'-', {"     ", "     ", "█████", "     ", "     "}}, {':', {"     ", "  █  ", "     ", "  █  ", "     "}},
        {'+', {"     ", "  █  ", "█████", "  █  ", "     "}}, {'_', {"     ", "     ", "     ", "     ", "█████"}},
    };
    std::string t = S(text);
    std::vector<std::string> rows(5);
    for (char ch : t) {
        char u = static_cast<char>(toupper(static_cast<unsigned char>(ch)));
        auto it = font.find(u);
        if (it == font.end()) it = font.find('?');
        for (int r = 0; r < 5; ++r) rows[r] += it->second[r] + " ";
    }
    std::string res;
    for (int r = 0; r < 5; ++r) { res += rows[r]; if (r < 4) res += "\n"; }
    return out(res);
}

// Arrow-key menu. Returns the selected index, or -1 on Esc.
int64_t cxi_term_menu(CxiStr* title, void* itemsList) {
    CxiList* items = static_cast<CxiList*>(itemsList);
    int64_t n = items ? items->len : 0;
    if (n == 0) return -1;
    if (!isatty(STDIN_FILENO)) {
        // Non-interactive: read a number.
        if (title && title->len) { cxi_print_str(title); fputc('\n', stdout); }
        for (int64_t i = 0; i < n; ++i)
            printf("  %lld) %s\n", (long long)(i + 1), S(*reinterpret_cast<CxiStr**>(items->data + i * items->elemSize)).c_str());
        fputs("> ", stdout);
        fflush(stdout);
        int v = 0;
        if (scanf("%d", &v) == 1 && v >= 1 && v <= n) return v - 1;
        return -1;
    }
    int64_t sel = 0;
    rawOn();
    fputs("\033[?25l", stdout);
    if (title && title->len) { cxi_print_str(title); fputc('\n', stdout); }
    for (;;) {
        for (int64_t i = 0; i < n; ++i) {
            std::string label = S(*reinterpret_cast<CxiStr**>(items->data + i * items->elemSize));
            if (i == sel) printf("\033[2K\r\033[36m❯ %s\033[0m\n", label.c_str());
            else printf("\033[2K\r  %s\n", label.c_str());
        }
        fflush(stdout);
        int64_t k = readKey();
        if (k == 1001) sel = (sel + n - 1) % n;
        else if (k == 1002) sel = (sel + 1) % n;
        else if (k == 10 || k == 13) break;
        else if (k == 27 || k == -1) { sel = -1; break; }
        else if (k >= '1' && k <= '9' && k - '1' < n) { sel = k - '1'; break; }
        printf("\033[%lldA", (long long)n);
    }
    fputs("\033[?25h", stdout);
    rawOff();
    return sel;
}

} // extern "C"
