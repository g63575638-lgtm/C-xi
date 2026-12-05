// std/array — dynamic lists.
//
// Lists use a stable header allocation plus a growable data buffer, so a
// pointer to a list stays valid while elements are appended.

#include "runtime/cxi_internal.h"

#include <cstdlib>

extern "C" {

static CxiList* list_alloc(int64_t elemSize, int64_t cap) {
    if (elemSize < 1) elemSize = 1;
    if (cap < 1) cap = 1;
    CxiList* l = static_cast<CxiList*>(malloc(sizeof(CxiList)));
    if (!l) {
        fprintf(stderr, "C Xi runtime: out of memory\n");
        exit(71);
    }
    l->len = 0;
    l->cap = cap;
    l->elemSize = elemSize;
    l->data = static_cast<char*>(malloc(static_cast<size_t>(cap * elemSize)));
    if (!l->data) exit(71);
    return l;
}

void* cxi_list_new(int64_t elemSize) { return list_alloc(elemSize, 8); }

int64_t cxi_list_len(void* list) {
    CxiList* l = static_cast<CxiList*>(list);
    return l ? l->len : 0;
}

void cxi_list_push(void* list, void* elem) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l) return;
    if (l->len >= l->cap) {
        int64_t newCap = l->cap * 2;
        char* grown = static_cast<char*>(
            realloc(l->data, static_cast<size_t>(newCap * l->elemSize)));
        if (!grown) {
            fprintf(stderr, "C Xi runtime: out of memory\n");
            exit(71);
        }
        l->data = grown;
        l->cap = newCap;
    }
    memcpy(l->data + l->len * l->elemSize, elem, static_cast<size_t>(l->elemSize));
    ++l->len;
}

void* cxi_list_ptr(void* list, int64_t index) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || index < 0 || index >= l->len) {
        cxi_raise_cstr("list index out of range");
        return nullptr;
    }
    return l->data + index * l->elemSize;
}

void cxi_list_set(void* list, int64_t index, void* elem) {
    CxiList* l = static_cast<CxiList*>(list);
    void* p = cxi_list_ptr(list, index);
    if (p && l) memcpy(p, elem, static_cast<size_t>(l->elemSize));
}

void cxi_list_pop(void* list, void* out) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || l->len <= 0) {
        cxi_raise_cstr("pop from an empty list");
        return;
    }
    --l->len;
    if (out) memcpy(out, l->data + l->len * l->elemSize, static_cast<size_t>(l->elemSize));
}

void cxi_list_insert(void* list, int64_t index, void* elem) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l) return;
    if (index < 0 || index > l->len) {
        cxi_raise_cstr("list index out of range");
        return;
    }
    cxi_list_push(list, elem);
    memmove(l->data + (index + 1) * l->elemSize, l->data + index * l->elemSize,
            static_cast<size_t>((l->len - index - 1) * l->elemSize));
    memcpy(l->data + index * l->elemSize, elem, static_cast<size_t>(l->elemSize));
}

void cxi_list_remove(void* list, int64_t index, void* out) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || index < 0 || index >= l->len) {
        cxi_raise_cstr("list index out of range");
        return;
    }
    if (out) memcpy(out, l->data + index * l->elemSize, static_cast<size_t>(l->elemSize));
    memmove(l->data + index * l->elemSize, l->data + (index + 1) * l->elemSize,
            static_cast<size_t>((l->len - index - 1) * l->elemSize));
    --l->len;
}

void cxi_list_clear(void* list) {
    CxiList* l = static_cast<CxiList*>(list);
    if (l) l->len = 0;
}

void cxi_list_reverse(void* list, int64_t elemSize) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || !l->data || elemSize < 1) return;
    for (int64_t i = 0, j = l->len - 1; i < j; ++i, --j) {
        char tmp[16];
        memcpy(tmp, l->data + i * elemSize, static_cast<size_t>(elemSize));
        memcpy(l->data + i * elemSize, l->data + j * elemSize,
               static_cast<size_t>(elemSize));
        memcpy(l->data + j * elemSize, tmp, static_cast<size_t>(elemSize));
    }
}

static int g_sortKind = 0;
static int64_t g_sortSize = 8;

static int64_t readIntAt(const void* p) {
    switch (g_sortSize) {
        case 1: return *static_cast<const int8_t*>(p);
        case 2: return *static_cast<const int16_t*>(p);
        case 4: return *static_cast<const int32_t*>(p);
        default: return *static_cast<const int64_t*>(p);
    }
}

static int sortCompare(const void* a, const void* b) {
    if (g_sortKind == 0) {
        int64_t x = readIntAt(a), y = readIntAt(b);
        return x < y ? -1 : (x > y ? 1 : 0);
    }
    if (g_sortKind == 1) {
        double x, y;
        if (g_sortSize == 4) {
            x = *static_cast<const float*>(a);
            y = *static_cast<const float*>(b);
        } else {
            x = *static_cast<const double*>(a);
            y = *static_cast<const double*>(b);
        }
        return x < y ? -1 : (x > y ? 1 : 0);
    }
    CxiStr* x = *static_cast<CxiStr* const*>(a);
    CxiStr* y = *static_cast<CxiStr* const*>(b);
    return cxi_str_cmp(x, y);
}

void cxi_list_sort(void* list, int64_t elemSize, int64_t kind) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || !l->data || l->len < 2) return;
    g_sortKind = static_cast<int>(kind);
    g_sortSize = elemSize;
    qsort(l->data, static_cast<size_t>(l->len), static_cast<size_t>(elemSize), sortCompare);
}

void cxi_list_choice(void* list, void* out, int64_t elemSize) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || l->len <= 0) {
        cxi_raise_cstr("choice from an empty list");
        return;
    }
    int64_t idx = cxi_random_int(0, l->len - 1);
    if (out) memcpy(out, l->data + idx * elemSize, static_cast<size_t>(elemSize));
}

void cxi_shuffle(void* list, int64_t elemSize) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || !l->data || elemSize < 1) return;
    for (int64_t i = l->len - 1; i > 0; --i) {
        int64_t j = cxi_random_int(0, i);
        char tmp[16];
        memcpy(tmp, l->data + i * elemSize, static_cast<size_t>(elemSize));
        memcpy(l->data + i * elemSize, l->data + j * elemSize,
               static_cast<size_t>(elemSize));
        memcpy(l->data + j * elemSize, tmp, static_cast<size_t>(elemSize));
    }
}

} // extern "C"
