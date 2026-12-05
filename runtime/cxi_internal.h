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

inline std::string cxi_path_of(CxiStr* s) {
    return s ? std::string(cxi_sdata(s), static_cast<size_t>(s->len)) : std::string();
}

extern "C" {

CxiStr* cxi_str_new(const char* p, int64_t len);
CxiStr* cxi_str_concat(CxiStr* a, CxiStr* b);
int32_t cxi_str_eq(CxiStr* a, CxiStr* b);
int32_t cxi_str_cmp(CxiStr* a, CxiStr* b);
int64_t cxi_str_length(CxiStr* s);

void* cxi_list_new(int64_t elemSize);
int64_t cxi_list_len(void* list);
void cxi_list_push(void* list, void* elem);
void* cxi_list_ptr(void* list, int64_t index);

void cxi_raise_cstr(const char* msg);

int64_t cxi_random_int(int64_t lo, int64_t hi);
double cxi_random_float();

} // extern "C"
