// std/text — string utilities.
//
// Strings are immutable UTF-8 byte sequences. Indexing and iteration decode
// UTF-8 code points; length() reports the byte length.

#include "runtime/cxi_internal.h"

#include <cctype>
#include <string>

extern "C" {

int32_t cxi_str_char_at(CxiStr* s, int64_t i) {
    if (!s || i < 0 || i >= s->len) {
        cxi_raise_cstr("string index out of range");
        return 0;
    }
    const unsigned char* p =
        reinterpret_cast<const unsigned char*>(cxi_sdata(s) + i);
    if (*p < 0x80) return *p;
    if ((*p & 0xE0) == 0xC0 && i + 1 < s->len)
        return ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    if ((*p & 0xF0) == 0xE0 && i + 2 < s->len)
        return ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    if ((*p & 0xF8) == 0xF0 && i + 3 < s->len)
        return ((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) |
               ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
    return *p;
}

int64_t cxi_str_char_len(CxiStr* s, int64_t i) {
    if (!s || i < 0 || i >= s->len) return 1;
    const unsigned char* p =
        reinterpret_cast<const unsigned char*>(cxi_sdata(s) + i);
    if (*p < 0x80) return 1;
    if ((*p & 0xE0) == 0xC0) return 2;
    if ((*p & 0xF0) == 0xE0) return 3;
    if ((*p & 0xF8) == 0xF0) return 4;
    return 1;
}

CxiStr* cxi_str_upper(CxiStr* s) {
    CxiStr* r = cxi_str_new(s ? cxi_sdata(s) : "", s ? s->len : 0);
    for (int64_t i = 0; i < r->len; ++i)
        cxi_sdata(r)[i] = static_cast<char>(
            toupper(static_cast<unsigned char>(cxi_sdata(r)[i])));
    return r;
}

CxiStr* cxi_str_lower(CxiStr* s) {
    CxiStr* r = cxi_str_new(s ? cxi_sdata(s) : "", s ? s->len : 0);
    for (int64_t i = 0; i < r->len; ++i)
        cxi_sdata(r)[i] = static_cast<char>(
            tolower(static_cast<unsigned char>(cxi_sdata(r)[i])));
    return r;
}

CxiStr* cxi_str_trim(CxiStr* s) {
    if (!s) return cxi_str_new("", 0);
    int64_t a = 0, b = s->len;
    while (a < b && isspace(static_cast<unsigned char>(cxi_sdata(s)[a]))) ++a;
    while (b > a && isspace(static_cast<unsigned char>(cxi_sdata(s)[b - 1]))) --b;
    return cxi_str_new(cxi_sdata(s) + a, b - a);
}

int32_t cxi_str_contains(CxiStr* s, CxiStr* needle) {
    if (!s || !needle) return 0;
    if (needle->len == 0) return 1;
    if (needle->len > s->len) return 0;
    for (int64_t i = 0; i + needle->len <= s->len; ++i)
        if (memcmp(cxi_sdata(s) + i, cxi_sdata(needle),
                   static_cast<size_t>(needle->len)) == 0)
            return 1;
    return 0;
}

int32_t cxi_str_starts(CxiStr* s, CxiStr* prefix) {
    if (!s || !prefix) return 0;
    if (prefix->len > s->len) return 0;
    return memcmp(cxi_sdata(s), cxi_sdata(prefix),
                  static_cast<size_t>(prefix->len)) == 0
               ? 1
               : 0;
}

int32_t cxi_str_ends(CxiStr* s, CxiStr* suffix) {
    if (!s || !suffix) return 0;
    if (suffix->len > s->len) return 0;
    return memcmp(cxi_sdata(s) + s->len - suffix->len, cxi_sdata(suffix),
                  static_cast<size_t>(suffix->len)) == 0
               ? 1
               : 0;
}

int64_t cxi_str_find(CxiStr* s, CxiStr* needle) {
    if (!s || !needle) return -1;
    if (needle->len == 0) return 0;
    for (int64_t i = 0; i + needle->len <= s->len; ++i)
        if (memcmp(cxi_sdata(s) + i, cxi_sdata(needle),
                   static_cast<size_t>(needle->len)) == 0)
            return i;
    return -1;
}

CxiStr* cxi_str_replace(CxiStr* s, CxiStr* from, CxiStr* to) {
    if (!s) return cxi_str_new("", 0);
    if (!from || from->len == 0) return cxi_str_new(cxi_sdata(s), s->len);
    std::string out;
    int64_t i = 0;
    while (i < s->len) {
        if (i + from->len <= s->len &&
            memcmp(cxi_sdata(s) + i, cxi_sdata(from),
                   static_cast<size_t>(from->len)) == 0) {
            if (to) out.append(cxi_sdata(to), static_cast<size_t>(to->len));
            i += from->len;
        } else {
            out.push_back(cxi_sdata(s)[i]);
            ++i;
        }
    }
    return cxi_str_new(out.data(), static_cast<int64_t>(out.size()));
}

CxiStr* cxi_str_slice(CxiStr* s, int64_t start, int64_t end) {
    if (!s) return cxi_str_new("", 0);
    if (start < 0) start = 0;
    if (end > s->len) end = s->len;
    if (end < start) end = start;
    return cxi_str_new(cxi_sdata(s) + start, end - start);
}

CxiStr* cxi_str_insert(CxiStr* s, int64_t pos, CxiStr* value) {
    if (!s) return cxi_str_new("", 0);
    if (pos < 0) pos = 0;
    if (pos > s->len) pos = s->len;
    int64_t vl = value ? value->len : 0;
    CxiStr* r = static_cast<CxiStr*>(malloc(8 + static_cast<size_t>(s->len + vl) + 1));
    if (!r) exit(71);
    r->len = s->len + vl;
    memcpy(cxi_sdata(r), cxi_sdata(s), static_cast<size_t>(pos));
    if (vl) memcpy(cxi_sdata(r) + pos, cxi_sdata(value), static_cast<size_t>(vl));
    memcpy(cxi_sdata(r) + pos + vl, cxi_sdata(s) + pos,
           static_cast<size_t>(s->len - pos));
    cxi_sdata(r)[r->len] = 0;
    return r;
}

CxiStr* cxi_str_remove(CxiStr* s, int64_t start, int64_t count) {
    if (!s) return cxi_str_new("", 0);
    if (start < 0) start = 0;
    if (start > s->len) start = s->len;
    if (count < 0) count = 0;
    if (start + count > s->len) count = s->len - start;
    std::string out(cxi_sdata(s), static_cast<size_t>(s->len));
    out.erase(static_cast<size_t>(start), static_cast<size_t>(count));
    return cxi_str_new(out.data(), static_cast<int64_t>(out.size()));
}

int32_t cxi_str_empty(CxiStr* s) { return (!s || s->len == 0) ? 1 : 0; }

CxiStr* cxi_str_split(CxiStr* s, CxiStr* sep) {
    CxiList* list = static_cast<CxiList*>(cxi_list_new(8));
    if (!s) return reinterpret_cast<CxiStr*>(list);
    int64_t sepLen = sep ? sep->len : 0;
    int64_t start = 0;
    if (sepLen == 0) {
        for (int64_t i = 0; i < s->len; ++i) {
            CxiStr* part = cxi_str_new(cxi_sdata(s) + i, 1);
            cxi_list_push(list, &part);
        }
        return reinterpret_cast<CxiStr*>(list);
    }
    for (int64_t i = 0; i + sepLen <= s->len; ++i) {
        if (memcmp(cxi_sdata(s) + i, cxi_sdata(sep),
                   static_cast<size_t>(sepLen)) == 0) {
            CxiStr* part = cxi_str_new(cxi_sdata(s) + start, i - start);
            cxi_list_push(list, &part);
            start = i + sepLen;
            i = start - 1;
        }
    }
    CxiStr* last = cxi_str_new(cxi_sdata(s) + start, s->len - start);
    cxi_list_push(list, &last);
    return reinterpret_cast<CxiStr*>(list);
}

CxiStr* cxi_str_join(CxiList* list, CxiStr* sep) {
    if (!list) return cxi_str_new("", 0);
    std::string out;
    for (int64_t i = 0; i < list->len; ++i) {
        if (i && sep) out.append(cxi_sdata(sep), static_cast<size_t>(sep->len));
        CxiStr* item =
            *reinterpret_cast<CxiStr**>(list->data + i * list->elemSize);
        if (item) out.append(cxi_sdata(item), static_cast<size_t>(item->len));
    }
    return cxi_str_new(out.data(), static_cast<int64_t>(out.size()));
}

} // extern "C"
