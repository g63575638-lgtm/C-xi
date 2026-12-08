#pragma once

// Types and helpers shared by the generated and the hand-written standard-library files.

#include "runtime/cxi_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <cstring>
#include <cctype>
#include <string>
#include <vector>

typedef int32_t cxbool;
typedef int32_t cxchar;
typedef void* CxStrList;
typedef void* CxF64List;
typedef void* CxIntList;
typedef double (*CxFnFR)(double);

namespace cxu {

inline std::vector<double> floatsOf(void* l) {
    std::vector<double> v;
    CxiList* list = static_cast<CxiList*>(l);
    if (list) for (int64_t i = 0; i < list->len; ++i) v.push_back(*reinterpret_cast<double*>(list->data + i * list->elemSize));
    return v;
}
inline std::vector<int64_t> intsOf(void* l) {
    std::vector<int64_t> v;
    CxiList* list = static_cast<CxiList*>(l);
    if (list) for (int64_t i = 0; i < list->len; ++i) v.push_back(*reinterpret_cast<int64_t*>(list->data + i * list->elemSize));
    return v;
}
inline std::vector<std::string> strsOf(void* l) {
    std::vector<std::string> v;
    CxiList* list = static_cast<CxiList*>(l);
    if (list) for (int64_t i = 0; i < list->len; ++i) {
        CxiStr* s = *reinterpret_cast<CxiStr**>(list->data + i * list->elemSize);
        v.push_back(cxi_path_of(s));
    }
    return v;
}
inline void* listOfFloats(const std::vector<double>& v) {
    void* l = cxi_list_new(8);
    for (double d : v) cxi_list_push(l, &d);
    return l;
}
inline void* listOfInts(const std::vector<int64_t>& v) {
    void* l = cxi_list_new(8);
    for (int64_t d : v) cxi_list_push(l, &d);
    return l;
}
inline std::string S(CxiStr* s) { return cxi_path_of(s); }

}  // namespace cxu
