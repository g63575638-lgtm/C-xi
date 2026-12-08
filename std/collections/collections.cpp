// std/collections — hash maps and sets (insertion ordered), plus list helpers.
//
// map<K, V> and set<T> share one runtime structure. Keys are either 64-bit
// integers (keyKind 0: integers, char, bool, enum) or strings (keyKind 1).
// Values are stored as raw bytes of the value type's storage size.

#include "runtime/cxi_internal.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

struct CxiMap {
    int64_t keyKind;
    int64_t valSize;
    std::unordered_map<std::string, size_t> index;   // serialized key -> entry slot
    std::vector<std::string> keys;                   // serialized key per slot
    std::vector<int64_t> intKeys;
    std::vector<CxiStr*> strKeys;
    std::vector<std::vector<char>> vals;
    std::vector<char> alive;
    int64_t count = 0;
};

static std::string serializeKey(CxiMap* m, int64_t ik, CxiStr* sk) {
    if (m->keyKind == 1) return std::string(sk ? cxi_sdata(sk) : "", sk ? static_cast<size_t>(sk->len) : 0);
    return std::string(reinterpret_cast<const char*>(&ik), sizeof(ik));
}

static void compact(CxiMap* m) {
    size_t w = 0;
    std::unordered_map<std::string, size_t> idx;
    for (size_t r = 0; r < m->keys.size(); ++r) {
        if (!m->alive[r]) continue;
        if (w != r) {
            m->keys[w] = std::move(m->keys[r]);
            m->intKeys[w] = m->intKeys[r];
            m->strKeys[w] = m->strKeys[r];
            m->vals[w] = std::move(m->vals[r]);
            m->alive[w] = 1;
        }
        idx[m->keys[w]] = w;
        ++w;
    }
    m->keys.resize(w);
    m->intKeys.resize(w);
    m->strKeys.resize(w);
    m->vals.resize(w);
    m->alive.assign(w, 1);
    m->index = std::move(idx);
}

extern "C" {

void* cxi_map_new(int64_t keyKind, int64_t valSize) {
    CxiMap* m = new CxiMap();
    m->keyKind = keyKind;
    m->valSize = valSize;
    return m;
}

int64_t cxi_map_len(void* mp) {
    CxiMap* m = static_cast<CxiMap*>(mp);
    return m ? m->count : 0;
}

// Returns a pointer to the value slot or nullptr when the key is missing.
// Keys are passed as an integer or as a CxiStr* (reinterpreted).
void* cxi_map_find(void* mp, int64_t key) {
    CxiMap* m = static_cast<CxiMap*>(mp);
    if (!m) return nullptr;
    std::string k = m->keyKind == 1 ? serializeKey(m, 0, reinterpret_cast<CxiStr*>(key))
                                    : serializeKey(m, key, nullptr);
    auto it = m->index.find(k);
    if (it == m->index.end()) return nullptr;
    auto& v = m->vals[it->second];
    return v.empty() ? static_cast<void*>(m) : static_cast<void*>(v.data());
}

void* cxi_map_pick(void* found, void* fallback) { return found ? found : fallback; }

int32_t cxi_map_has(void* mp, int64_t key) { return cxi_map_find(mp, key) ? 1 : 0; }

static size_t slotFor(CxiMap* m, int64_t key, bool create, bool* created) {
    CxiStr* sk = m->keyKind == 1 ? reinterpret_cast<CxiStr*>(key) : nullptr;
    std::string k = serializeKey(m, key, sk);
    auto it = m->index.find(k);
    if (it != m->index.end()) {
        if (created) *created = false;
        return it->second;
    }
    if (!create) return static_cast<size_t>(-1);
    size_t slot = m->keys.size();
    m->keys.push_back(k);
    m->intKeys.push_back(m->keyKind == 1 ? 0 : key);
    m->strKeys.push_back(sk ? cxi_str_new(cxi_sdata(sk), sk->len) : nullptr);
    m->vals.emplace_back(static_cast<size_t>(m->valSize), 0);
    m->alive.push_back(1);
    m->index[k] = slot;
    ++m->count;
    if (created) *created = true;
    return slot;
}

void* cxi_map_slot(void* mp, int64_t key) {
    CxiMap* m = static_cast<CxiMap*>(mp);
    if (!m) { cxi_raise_cstr("map is not initialized"); return nullptr; }
    size_t s = slotFor(m, key, true, nullptr);
    auto& v = m->vals[s];
    return v.empty() ? static_cast<void*>(m) : static_cast<void*>(v.data());
}

void* cxi_map_ref(void* mp, int64_t key) {
    CxiMap* m = static_cast<CxiMap*>(mp);
    void* p = cxi_map_find(mp, key);
    if (!p) {
        std::string msg = "key not found in map";
        if (m && m->keyKind == 1) {
            CxiStr* sk = reinterpret_cast<CxiStr*>(key);
            msg += ": \"" + std::string(sk ? cxi_sdata(sk) : "", sk ? static_cast<size_t>(sk->len) : 0) + "\"";
        } else if (m) {
            msg += ": " + std::to_string(key);
        }
        cxi_raise_cstr(msg.c_str());
    }
    return p;
}

void cxi_map_put(void* mp, int64_t key, void* val) {
    CxiMap* m = static_cast<CxiMap*>(mp);
    if (!m) { cxi_raise_cstr("map is not initialized"); return; }
    size_t s = slotFor(m, key, true, nullptr);
    if (m->valSize > 0 && val) memcpy(m->vals[s].data(), val, static_cast<size_t>(m->valSize));
}

int32_t cxi_map_erase(void* mp, int64_t key) {
    CxiMap* m = static_cast<CxiMap*>(mp);
    if (!m) return 0;
    CxiStr* sk = m->keyKind == 1 ? reinterpret_cast<CxiStr*>(key) : nullptr;
    std::string k = serializeKey(m, key, sk);
    auto it = m->index.find(k);
    if (it == m->index.end()) return 0;
    m->alive[it->second] = 0;
    m->index.erase(it);
    --m->count;
    if (m->keys.size() > 32 && static_cast<size_t>(m->count) * 2 < m->keys.size()) compact(m);
    return 1;
}

void cxi_map_clear(void* mp) {
    CxiMap* m = static_cast<CxiMap*>(mp);
    if (!m) return;
    m->index.clear();
    m->keys.clear();
    m->intKeys.clear();
    m->strKeys.clear();
    m->vals.clear();
    m->alive.clear();
    m->count = 0;
}

void* cxi_map_keys(void* mp, int64_t elemSize) {
    CxiMap* m = static_cast<CxiMap*>(mp);
    void* list = cxi_list_new(elemSize);
    if (!m) return list;
    for (size_t i = 0; i < m->keys.size(); ++i) {
        if (!m->alive[i]) continue;
        if (m->keyKind == 1) {
            CxiStr* s = m->strKeys[i];
            cxi_list_push(list, &s);
        } else {
            int64_t k = m->intKeys[i];
            cxi_list_push(list, &k);   // little endian: the low bytes hold the narrower value
        }
    }
    return list;
}

void* cxi_map_values(void* mp) {
    CxiMap* m = static_cast<CxiMap*>(mp);
    void* list = cxi_list_new(m ? (m->valSize > 0 ? m->valSize : 1) : 8);
    if (!m) return list;
    for (size_t i = 0; i < m->keys.size(); ++i) {
        if (!m->alive[i]) continue;
        cxi_list_push(list, m->vals[i].data());
    }
    return list;
}

void* cxi_map_copy(void* mp) {
    CxiMap* m = static_cast<CxiMap*>(mp);
    if (!m) return nullptr;
    CxiMap* c = new CxiMap(*m);
    // String keys are immutable, so sharing them between copies is fine.
    return c;
}

static void* setFrom(CxiMap* a, CxiMap* b, int mode) {
    CxiMap* r = static_cast<CxiMap*>(cxi_map_new(a->keyKind, 0));
    auto addAll = [&](CxiMap* src, CxiMap* filter, bool wantIn) {
        for (size_t i = 0; i < src->keys.size(); ++i) {
            if (!src->alive[i]) continue;
            bool in = filter ? filter->index.count(src->keys[i]) > 0 : true;
            if (filter && in != wantIn) continue;
            int64_t key = src->keyKind == 1 ? reinterpret_cast<int64_t>(src->strKeys[i]) : src->intKeys[i];
            slotFor(r, key, true, nullptr);
        }
    };
    if (mode == 0) { addAll(a, nullptr, true); addAll(b, nullptr, true); }       // union
    else if (mode == 1) addAll(a, b, true);                                      // intersection
    else addAll(a, b, false);                                                    // difference
    return r;
}

void* cxi_set_union(void* a, void* b, int64_t) { return setFrom(static_cast<CxiMap*>(a), static_cast<CxiMap*>(b), 0); }
void* cxi_set_intersect(void* a, void* b, int64_t) { return setFrom(static_cast<CxiMap*>(a), static_cast<CxiMap*>(b), 1); }
void* cxi_set_diff(void* a, void* b, int64_t) { return setFrom(static_cast<CxiMap*>(a), static_cast<CxiMap*>(b), 2); }

// ---------------------------------------------------------------------------
// List helpers (type-directed from the analyzer)
// ---------------------------------------------------------------------------

static bool elemEq(const char* a, const char* b, int64_t kind, int64_t size) {
    if (kind == 2) return cxi_str_eq(*reinterpret_cast<CxiStr* const*>(a), *reinterpret_cast<CxiStr* const*>(b)) != 0;
    if (kind == 1) {
        if (size == 4) return *reinterpret_cast<const float*>(a) == *reinterpret_cast<const float*>(b);
        return *reinterpret_cast<const double*>(a) == *reinterpret_cast<const double*>(b);
    }
    return memcmp(a, b, static_cast<size_t>(size)) == 0;
}

int64_t cxi_list_find(void* list, void* elem, int64_t kind, int64_t size) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l) return -1;
    for (int64_t i = 0; i < l->len; ++i)
        if (elemEq(l->data + i * l->elemSize, static_cast<char*>(elem), kind, size)) return i;
    return -1;
}

int64_t cxi_list_count(void* list, void* elem, int64_t kind, int64_t size) {
    CxiList* l = static_cast<CxiList*>(list);
    int64_t n = 0;
    if (!l) return 0;
    for (int64_t i = 0; i < l->len; ++i)
        if (elemEq(l->data + i * l->elemSize, static_cast<char*>(elem), kind, size)) ++n;
    return n;
}

static CxiList* newLike(CxiList* l) { return static_cast<CxiList*>(cxi_list_new(l ? l->elemSize : 8)); }

void* cxi_list_slice(void* list, int64_t a, int64_t b) {
    CxiList* l = static_cast<CxiList*>(list);
    CxiList* r = newLike(l);
    if (!l) return r;
    if (a < 0) a += l->len;
    if (b < 0) b += l->len;
    if (a < 0) a = 0;
    if (b > l->len) b = l->len;
    for (int64_t i = a; i < b; ++i) cxi_list_push(r, l->data + i * l->elemSize);
    return r;
}

void* cxi_list_concat(void* a, void* b) {
    CxiList* x = static_cast<CxiList*>(a);
    CxiList* y = static_cast<CxiList*>(b);
    CxiList* r = newLike(x ? x : y);
    if (x) for (int64_t i = 0; i < x->len; ++i) cxi_list_push(r, x->data + i * x->elemSize);
    if (y) for (int64_t i = 0; i < y->len; ++i) cxi_list_push(r, y->data + i * y->elemSize);
    return r;
}

void* cxi_list_copy(void* list) {
    CxiList* l = static_cast<CxiList*>(list);
    CxiList* r = newLike(l);
    if (l) for (int64_t i = 0; i < l->len; ++i) cxi_list_push(r, l->data + i * l->elemSize);
    return r;
}

void cxi_list_fill(void* list, void* elem) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l) return;
    for (int64_t i = 0; i < l->len; ++i) memcpy(l->data + i * l->elemSize, elem, static_cast<size_t>(l->elemSize));
}

void cxi_list_swap(void* list, int64_t i, int64_t j) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || i < 0 || j < 0 || i >= l->len || j >= l->len) { cxi_raise_cstr("list index out of range"); return; }
    std::vector<char> tmp(static_cast<size_t>(l->elemSize));
    memcpy(tmp.data(), l->data + i * l->elemSize, static_cast<size_t>(l->elemSize));
    memcpy(l->data + i * l->elemSize, l->data + j * l->elemSize, static_cast<size_t>(l->elemSize));
    memcpy(l->data + j * l->elemSize, tmp.data(), static_cast<size_t>(l->elemSize));
}

void cxi_list_rotate(void* list, int64_t k) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || l->len < 2) return;
    int64_t n = l->len;
    k %= n;
    if (k < 0) k += n;
    if (k == 0) return;
    std::vector<char> tmp(static_cast<size_t>(n * l->elemSize));
    for (int64_t i = 0; i < n; ++i)
        memcpy(tmp.data() + ((i + k) % n) * l->elemSize, l->data + i * l->elemSize, static_cast<size_t>(l->elemSize));
    memcpy(l->data, tmp.data(), tmp.size());
}

void* cxi_list_unique(void* list, int64_t kind, int64_t size) {
    CxiList* l = static_cast<CxiList*>(list);
    CxiList* r = newLike(l);
    if (!l) return r;
    for (int64_t i = 0; i < l->len; ++i) {
        char* e = l->data + i * l->elemSize;
        if (cxi_list_find(r, e, kind, size) < 0) cxi_list_push(r, e);
    }
    return r;
}

static double readF(const char* p, int64_t size) {
    return size == 4 ? static_cast<double>(*reinterpret_cast<const float*>(p)) : *reinterpret_cast<const double*>(p);
}
static int64_t readI(const char* p, int64_t size) {
    switch (size) {
        case 1: return *reinterpret_cast<const int8_t*>(p);
        case 2: return *reinterpret_cast<const int16_t*>(p);
        case 4: return *reinterpret_cast<const int32_t*>(p);
        default: return *reinterpret_cast<const int64_t*>(p);
    }
}

int64_t cxi_list_sum_i(void* list, int64_t size) {
    CxiList* l = static_cast<CxiList*>(list);
    int64_t s = 0;
    if (l) for (int64_t i = 0; i < l->len; ++i) s += readI(l->data + i * l->elemSize, size);
    return s;
}
double cxi_list_sum_f(void* list, int64_t size) {
    CxiList* l = static_cast<CxiList*>(list);
    double s = 0;
    if (l) for (int64_t i = 0; i < l->len; ++i) s += readF(l->data + i * l->elemSize, size);
    return s;
}
double cxi_list_avg(void* list, int64_t size, int64_t isFloat) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || l->len == 0) { cxi_raise_cstr("average of an empty list"); return 0; }
    double s = isFloat ? cxi_list_sum_f(list, size) : static_cast<double>(cxi_list_sum_i(list, size));
    return s / static_cast<double>(l->len);
}
int64_t cxi_list_min_i(void* list, int64_t size) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || l->len == 0) { cxi_raise_cstr("min_of() of an empty list"); return 0; }
    int64_t m = readI(l->data, size);
    for (int64_t i = 1; i < l->len; ++i) m = std::min(m, readI(l->data + i * l->elemSize, size));
    return m;
}
int64_t cxi_list_max_i(void* list, int64_t size) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || l->len == 0) { cxi_raise_cstr("max_of() of an empty list"); return 0; }
    int64_t m = readI(l->data, size);
    for (int64_t i = 1; i < l->len; ++i) m = std::max(m, readI(l->data + i * l->elemSize, size));
    return m;
}
double cxi_list_min_f(void* list, int64_t size) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || l->len == 0) { cxi_raise_cstr("min_of() of an empty list"); return 0; }
    double m = readF(l->data, size);
    for (int64_t i = 1; i < l->len; ++i) m = std::min(m, readF(l->data + i * l->elemSize, size));
    return m;
}
double cxi_list_max_f(void* list, int64_t size) {
    CxiList* l = static_cast<CxiList*>(list);
    if (!l || l->len == 0) { cxi_raise_cstr("max_of() of an empty list"); return 0; }
    double m = readF(l->data, size);
    for (int64_t i = 1; i < l->len; ++i) m = std::max(m, readF(l->data + i * l->elemSize, size));
    return m;
}

void* cxi_range_2(int64_t a, int64_t b);
void* cxi_range(int64_t a, int64_t b, int64_t step) {
    void* list = cxi_list_new(8);
    if (step == 0) { cxi_raise_cstr("range() step must not be zero"); return list; }
    if (step > 0) for (int64_t i = a; i < b; i += step) cxi_list_push(list, &i);
    else for (int64_t i = a; i > b; i += step) cxi_list_push(list, &i);
    return list;
}

void* cxi_range_2(int64_t a, int64_t b) { return cxi_range(a, b, a <= b ? 1 : -1); }

} // extern "C"
