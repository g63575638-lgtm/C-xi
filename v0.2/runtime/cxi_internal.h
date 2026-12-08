#pragma once

// Shared internals of the C Xi runtime and standard library modules.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

struct CxiStr {
    int64_t len;
    char data[1];
};

inline char* cxi_sdata(CxiStr* s) { return reinterpret_cast<char*>(s) + 8; }

struct CxiList {
    int64_t len;
    int64_t cap;
    int64_t elemSize;
    char* data;
};

inline char* cxi_ldata(CxiList* l) { return l ? l->data : nullptr; }

std::string cxi_asset_resolve(const std::string& name);
inline std::string cxi_path_of(CxiStr* s) {
    return s ? std::string(cxi_sdata(s), static_cast<size_t>(s->len)) : std::string();
}

extern "C" {

CxiStr* cxi_str_new(const char* p, int64_t len);
CxiStr* cxi_str_concat(CxiStr* a, CxiStr* b);
CxiStr* cxi_str_from_char(int32_t cp);
int32_t cxi_str_eq(CxiStr* a, CxiStr* b);
int32_t cxi_str_cmp(CxiStr* a, CxiStr* b);
int64_t cxi_str_length(CxiStr* s);

void* cxi_list_new(int64_t elemSize);
int64_t cxi_list_len(void* list);
void* cxi_list_ptr(void* list, int64_t index);

void cxi_raise_cstr(const char* msg);
void cxi_fail(CxiStr* msg);
CxiStr* cxi_ask(CxiStr* prompt);
void cxi_print_str(CxiStr* s);
void cxi_sleep_ms(int64_t ms);
CxiStr* cxi_str_from_i64(int64_t v);
CxiStr* cxi_str_from_f64(double v);
void cxi_list_push(void* list, void* elem);

int64_t cxi_random_int(int64_t lo, int64_t hi);
double cxi_random_float();

} // extern "C"

// Helpers shared by library modules.
inline CxiStr* cxi_str_of(const std::string& s) {
    return cxi_str_new(s.data(), static_cast<int64_t>(s.size()));
}

inline CxiStr* cxi_cstr_of(const char* s) {
    return cxi_str_new(s ? s : "", s ? static_cast<int64_t>(strlen(s)) : 0);
}

// Builds a list<str> from a vector of strings.
#include <vector>
inline void* cxi_strlist_of(const std::vector<std::string>& v) {
    void* list = cxi_list_new(8);
    for (const std::string& s : v) {
        CxiStr* p = cxi_str_of(s);
        cxi_list_push(list, &p);
    }
    return list;
}
