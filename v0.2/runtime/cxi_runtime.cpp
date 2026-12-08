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
