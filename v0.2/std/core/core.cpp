#include "runtime/cxi_internal.h"

#include <chrono>
#include <thread>

extern "C" {

// ---------------------------------------------------------------------------
// Core I/O
// ---------------------------------------------------------------------------

void cxi_print_str(CxiStr* s) {
    if (s && s->len > 0) fwrite(cxi_sdata(s), 1, static_cast<size_t>(s->len), stdout);
}

void cxi_print_i64(int64_t v) { printf("%lld", static_cast<long long>(v)); }

void cxi_print_f64(double v) { printf("%g", v); }

void cxi_print_char(int32_t cp) {
    char buf[8];
    int n = 0;
    if (cp < 0x80) {
        buf[n++] = static_cast<char>(cp);
    } else if (cp < 0x800) {
        buf[n++] = static_cast<char>(0xC0 | (cp >> 6));
        buf[n++] = static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        buf[n++] = static_cast<char>(0xE0 | (cp >> 12));
        buf[n++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        buf[n++] = static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        buf[n++] = static_cast<char>(0xF0 | (cp >> 18));
        buf[n++] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        buf[n++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        buf[n++] = static_cast<char>(0x80 | (cp & 0x3F));
    }
    fwrite(buf, 1, static_cast<size_t>(n), stdout);
}

void cxi_print_bool(int32_t b) { fputs(b ? "true" : "false", stdout); }

void cxi_print_space() { fputc(' ', stdout); }

void cxi_print_nl() { fputc('\n', stdout); }

void cxi_log(CxiStr* s) {
    fprintf(stderr, "[cxi] %.*s\n", s ? static_cast<int>(s->len) : 0, s ? cxi_sdata(s) : "");
}

static CxiStr* read_line_impl() {
    std::string line;
    int c;
    bool any = false;
    while ((c = fgetc(stdin)) != EOF && c != '\n') {
        line.push_back(static_cast<char>(c));
        any = true;
    }
    if (!any && c == EOF) return cxi_str_new("", 0);
    return cxi_str_new(line.data(), static_cast<int64_t>(line.size()));
}

CxiStr* cxi_read_line() { return read_line_impl(); }

CxiStr* cxi_ask(CxiStr* prompt) {
    if (prompt && prompt->len > 0) cxi_print_str(prompt);
    fflush(stdout);
    return read_line_impl();
}

CxiStr* cxi_ask_empty() {
    fflush(stdout);
    return read_line_impl();
}

void cxi_pause() {
    fflush(stdout);
    fgetc(stdin);
}

void cxi_clear() { fputs("\033[2J\033[H", stdout); }

void cxi_exit(int32_t code) { exit(code); }

void cxi_sleep_ms(int64_t ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

} // extern "C"
