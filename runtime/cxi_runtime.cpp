// C Xi runtime core: string primitives, memory and error handling.
//
// Higher-level standard library modules live under std/<module>/ and are
// linked together with this file into the runtime object.

#include "runtime/cxi_internal.h"

#include <cmath>
#include <setjmp.h>

extern "C" {

// ---------------------------------------------------------------------------
// String primitives
// ---------------------------------------------------------------------------

CxiStr* cxi_str_new(const char* p, int64_t len) {
    CxiStr* s = static_cast<CxiStr*>(malloc(8 + static_cast<size_t>(len) + 1));
    if (!s) {
        fprintf(stderr, "C Xi runtime: out of memory\n");
        exit(71);
    }
    s->len = len;
    if (len > 0) memcpy(cxi_sdata(s), p, static_cast<size_t>(len));
    cxi_sdata(s)[len] = 0;
    return s;
}

CxiStr* cxi_str_from_i64(int64_t v) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(v));
    return cxi_str_new(buf, static_cast<int64_t>(strlen(buf)));
}

CxiStr* cxi_str_from_f64(double v) {
    if (std::isnan(v)) return cxi_str_new("nan", 3);
    if (std::isinf(v)) return cxi_str_new(v > 0 ? "inf" : "-inf", v > 0 ? 3 : 4);
    char buf[64];
    snprintf(buf, sizeof(buf), "%g", v);
    // Keep a decimal point so float values stay distinguishable from ints.
    if (!strchr(buf, '.') && !strchr(buf, 'e') && !strchr(buf, 'n') &&
        !strchr(buf, 'i')) {
        size_t n = strlen(buf);
        buf[n] = '.';
        buf[n + 1] = '0';
        buf[n + 2] = 0;
    }
    return cxi_str_new(buf, static_cast<int64_t>(strlen(buf)));
}

CxiStr* cxi_str_from_bool(int32_t b) {
    return cxi_str_new(b ? "true" : "false", b ? 4 : 5);
}

CxiStr* cxi_str_from_char(int32_t cp) {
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
    return cxi_str_new(buf, n);
}

CxiStr* cxi_str_concat(CxiStr* a, CxiStr* b) {
    int64_t la = a ? a->len : 0;
    int64_t lb = b ? b->len : 0;
    CxiStr* s = static_cast<CxiStr*>(malloc(8 + static_cast<size_t>(la + lb) + 1));
    if (!s) {
        fprintf(stderr, "C Xi runtime: out of memory\n");
        exit(71);
    }
    s->len = la + lb;
    if (la) memcpy(cxi_sdata(s), cxi_sdata(a), static_cast<size_t>(la));
    if (lb) memcpy(cxi_sdata(s) + la, cxi_sdata(b), static_cast<size_t>(lb));
    cxi_sdata(s)[s->len] = 0;
    return s;
}

int32_t cxi_str_eq(CxiStr* a, CxiStr* b) {
    if (!a || !b) return a == b ? 1 : 0;
    if (a->len != b->len) return 0;
    return memcmp(cxi_sdata(a), cxi_sdata(b), static_cast<size_t>(a->len)) == 0 ? 1 : 0;
}

int32_t cxi_str_cmp(CxiStr* a, CxiStr* b) {
    int64_t la = a ? a->len : 0;
    int64_t lb = b ? b->len : 0;
    int64_t n = la < lb ? la : lb;
    int c = n ? memcmp(cxi_sdata(a), cxi_sdata(b), static_cast<size_t>(n)) : 0;
    if (c != 0) return c < 0 ? -1 : 1;
    if (la < lb) return -1;
    if (la > lb) return 1;
    return 0;
}

int64_t cxi_str_length(CxiStr* s) { return s ? s->len : 0; }

// ---------------------------------------------------------------------------
// Memory
// ---------------------------------------------------------------------------

void* cxi_alloc(int64_t size) {
    if (size < 8) size = 8;
    void* p = calloc(1, static_cast<size_t>(size));
    if (!p) {
        fprintf(stderr, "C Xi runtime: out of memory\n");
        exit(71);
    }
    return p;
}

void* cxi_memcpy(void* dst, const void* src, int64_t n) {
    if (dst && src && n > 0) memmove(dst, src, static_cast<size_t>(n));
    return dst;
}

// ---------------------------------------------------------------------------
// Errors (attempt / catch)
// ---------------------------------------------------------------------------


// ---------------------------------------------------------------------------
// Fourth-wall-breaking one-liners for runtime panics (CXI_QUIPS=0 turns them off)
// ---------------------------------------------------------------------------
#include <csignal>
#include <ctime>
#include <unistd.h>

static bool quipsOn() {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("CXI_QUIPS");
        v = !(e && (!strcmp(e, "0") || !strcmp(e, "off") || !strcmp(e, "no") || !strcmp(e, "false")));
    }
    return v != 0;
}

static bool hasText(const char* hay, const char* needle) { return hay && strstr(hay, needle) != nullptr; }

static void printRuntimeQuip(const char* msg) {
    if (!quipsOn() || !isatty(2)) return;
    const char* q = nullptr;
    unsigned pick = static_cast<unsigned>(time(nullptr));
    if (hasText(msg, "division by zero") || hasText(msg, "modulo by zero"))
        q = "Congratulations, you just tried to divide by zero on bare-metal x86-64.";
    else if (hasText(msg, "out of range") || hasText(msg, "out of bounds"))
        q = (pick & 1) ? "That array index just walked right off a cliff. Good thing I stopped it."
                       : "Segmentation fault avoided! You owe me a coffee.";
    else if (hasText(msg, "assert"))
        q = "Your `assert` failed. Reality did not match your expectations.";
    else if (hasText(msg, "null") || hasText(msg, "nullptr"))
        q = "Null pointer? In *my* runtime? Absolutely not.";
    else if (hasText(msg, "progressive"))
        q = "Progressive JPEG? What is this, 1998? Save it as baseline.";
    else if (hasText(msg, "GUI is not available") || hasText(msg, "X11") || hasText(msg, "Cocoa"))
        q = "No X11 or Cocoa window found. I can't draw Frutiger Aero buttons into the void.";
    else if (hasText(msg, "texture") || hasText(msg, "cannot open") || hasText(msg, "cannot load") ||
             hasText(msg, "not found") || hasText(msg, "asset"))
        q = "I tried loading that texture, and it literally doesn't exist. Check `assets/`.";
    else if (hasText(msg, "mesh") || hasText(msg, ".obj"))
        q = "Your 3D mesh has weird geometry. Even Blinn-Phong lighting can't save it.";
    else if (hasText(msg, "audio") || hasText(msg, "sound"))
        q = "I tried to play that sound and the speakers filed a complaint.";
    else if (pick % 3 == 0)
        q = "Somewhere, a C++ compiler is laughing at both of us right now.";
    if (q) fprintf(stderr, "  = cxi says: %s\n", q);
}

static void onInterrupt(int) {
    if (quipsOn() && isatty(2)) {
        const char m[] = "\n  = cxi says: Infinite loop vibes detected. Are you trying to heat up your room?\n";
        ssize_t r = write(2, m, sizeof(m) - 1);
        (void)r;
    }
    _exit(130);
}

__attribute__((constructor)) static void installInterruptQuip() {
    struct sigaction cur;
    if (sigaction(SIGINT, nullptr, &cur) == 0 && cur.sa_handler == SIG_DFL) signal(SIGINT, onInterrupt);
}

static thread_local jmp_buf* g_tryBuffers[256];
static thread_local int g_tryTop = -1;
static thread_local CxiStr* g_lastError = nullptr;

void cxi_raise_cstr(const char* msg) {
    g_lastError = cxi_str_new(msg, static_cast<int64_t>(strlen(msg)));
    if (g_tryTop >= 0) {
        jmp_buf* buf = g_tryBuffers[g_tryTop--];
        longjmp(*buf, 1);
    }
    fprintf(stderr, "C Xi runtime error: %s\n", msg);
    printRuntimeQuip(msg);
    exit(70);
}

void cxi_try_push(void* buf) {
    if (!buf) return;
    if (g_tryTop < 255) g_tryBuffers[++g_tryTop] = static_cast<jmp_buf*>(buf);
}

void cxi_try_pop() {
    if (g_tryTop >= 0) --g_tryTop;
}

CxiStr* cxi_last_error() {
    if (!g_lastError) return cxi_str_new("", 0);
    return g_lastError;
}

void cxi_fail(CxiStr* msg) {
    if (!msg) cxi_raise_cstr("fail");
    g_lastError = cxi_str_new(cxi_sdata(msg), msg->len);
    if (g_tryTop >= 0) {
        jmp_buf* buf = g_tryBuffers[g_tryTop--];
        longjmp(*buf, 1);
    }
    fprintf(stderr, "C Xi runtime error: %.*s\n", static_cast<int>(msg->len),
            cxi_sdata(msg));
    printRuntimeQuip(std::string(cxi_sdata(msg), static_cast<size_t>(msg->len)).c_str());
    exit(70);
}

void cxi_raise_divzero() { cxi_raise_cstr("division by zero"); }

void cxi_assert(int32_t cond, CxiStr* msg) {
    if (!cond) {
        if (msg && msg->len > 0) cxi_fail(msg);
        else cxi_raise_cstr("assertion failed");
    }
}

void cxi_assert_nomsg(int32_t cond) {
    if (!cond) cxi_raise_cstr("assertion failed");
}

} // extern "C"
