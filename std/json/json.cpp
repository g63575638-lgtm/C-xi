// std/json — a small JSON DOM. Documents are plain strings; paths look like "a.b[2].c".

#include "runtime/cxi_internal.h"

#include <cmath>
#include <map>
#include <memory>
#include <vector>

namespace {

struct J {
    enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
    bool b = false;
    double n = 0;
    bool isInt = false;
    std::string s;
    std::vector<J> a;
    std::vector<std::pair<std::string, J>> o;
};

struct Parser {
    const std::string& s;
    size_t p = 0;
    bool ok = true;
    explicit Parser(const std::string& str) : s(str) {}
    void ws() { while (p < s.size() && isspace(static_cast<unsigned char>(s[p]))) ++p; }
    bool lit(const char* w) {
        size_t n = strlen(w);
        if (s.compare(p, n, w) == 0) { p += n; return true; }
        return false;
    }
    static void utf8(std::string& o, uint32_t cp) {
        if (cp < 0x80) o.push_back(static_cast<char>(cp));
        else if (cp < 0x800) { o.push_back(static_cast<char>(0xC0 | (cp >> 6))); o.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else if (cp < 0x10000) { o.push_back(static_cast<char>(0xE0 | (cp >> 12))); o.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); o.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else { o.push_back(static_cast<char>(0xF0 | (cp >> 18))); o.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); o.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); o.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    }
    std::string str() {
        std::string r;
        ++p;  // opening quote
        while (p < s.size() && s[p] != '"') {
            char c = s[p++];
            if (c != '\\') { r.push_back(c); continue; }
            if (p >= s.size()) { ok = false; break; }
            char e = s[p++];
            switch (e) {
                case 'n': r.push_back('\n'); break;
                case 't': r.push_back('\t'); break;
                case 'r': r.push_back('\r'); break;
                case 'b': r.push_back('\b'); break;
                case 'f': r.push_back('\f'); break;
                case 'u': {
                    if (p + 4 > s.size()) { ok = false; break; }
                    uint32_t cp = static_cast<uint32_t>(strtol(s.substr(p, 4).c_str(), nullptr, 16));
                    p += 4;
                    if (cp >= 0xD800 && cp < 0xDC00 && p + 6 <= s.size() && s[p] == '\\' && s[p + 1] == 'u') {
                        uint32_t lo = static_cast<uint32_t>(strtol(s.substr(p + 2, 4).c_str(), nullptr, 16));
                        p += 6;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(r, cp);
                    break;
                }
                default: r.push_back(e);
            }
        }
        if (p >= s.size()) ok = false; else ++p;
        return r;
    }
    J value(int depth = 0) {
        J v;
        ws();
        if (p >= s.size() || depth > 200) { ok = false; return v; }
        char c = s[p];
        if (c == '{') {
            v.t = J::Obj; ++p; ws();
            if (p < s.size() && s[p] == '}') { ++p; return v; }
            for (;;) {
                ws();
                if (p >= s.size() || s[p] != '"') { ok = false; return v; }
                std::string k = str();
                ws();
                if (p >= s.size() || s[p] != ':') { ok = false; return v; }
                ++p;
                J x = value(depth + 1);
                if (!ok) return v;
                v.o.emplace_back(k, std::move(x));
                ws();
                if (p < s.size() && s[p] == ',') { ++p; continue; }
                if (p < s.size() && s[p] == '}') { ++p; break; }
                ok = false; return v;
            }
        } else if (c == '[') {
            v.t = J::Arr; ++p; ws();
            if (p < s.size() && s[p] == ']') { ++p; return v; }
            for (;;) {
                J x = value(depth + 1);
                if (!ok) return v;
                v.a.push_back(std::move(x));
                ws();
                if (p < s.size() && s[p] == ',') { ++p; continue; }
                if (p < s.size() && s[p] == ']') { ++p; break; }
                ok = false; return v;
            }
        } else if (c == '"') { v.t = J::Str; v.s = str(); }
        else if (lit("true")) { v.t = J::Bool; v.b = true; }
        else if (lit("false")) { v.t = J::Bool; }
        else if (lit("null")) { v.t = J::Null; }
        else {
            char* end = nullptr;
            v.n = strtod(s.c_str() + p, &end);
            if (end == s.c_str() + p) { ok = false; return v; }
            std::string tok(s.c_str() + p, static_cast<size_t>(end - (s.c_str() + p)));
            v.isInt = tok.find_first_of(".eE") == std::string::npos;
            p = static_cast<size_t>(end - s.c_str());
            v.t = J::Num;
        }
        return v;
    }
};

bool parse(const std::string& text, J& out) {
    Parser ps(text);
    out = ps.value();
    ps.ws();
    return ps.ok && ps.p == text.size();
}

std::string quote(const std::string& s) {
    std::string r = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': r += "\\\""; break;
            case '\\': r += "\\\\"; break;
            case '\n': r += "\\n"; break;
            case '\r': r += "\\r"; break;
            case '\t': r += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); r += b; }
                else r.push_back(static_cast<char>(c));
        }
    }
    return r + "\"";
}

std::string numStr(const J& j) {
    char b[64];
    if (j.isInt && std::fabs(j.n) < 9e15) snprintf(b, sizeof b, "%lld", static_cast<long long>(j.n));
    else snprintf(b, sizeof b, "%.15g", j.n);
    return b;
}

void dump(const J& j, std::string& o, int indent, int level) {
    auto nl = [&](int lv) { if (indent > 0) { o.push_back('\n'); o.append(static_cast<size_t>(indent * lv), ' '); } };
    switch (j.t) {
        case J::Null: o += "null"; break;
        case J::Bool: o += j.b ? "true" : "false"; break;
        case J::Num: o += numStr(j); break;
        case J::Str: o += quote(j.s); break;
        case J::Arr:
            if (j.a.empty()) { o += "[]"; break; }
            o.push_back('[');
            for (size_t i = 0; i < j.a.size(); ++i) { if (i) o.push_back(','); nl(level + 1); dump(j.a[i], o, indent, level + 1); }
            nl(level); o.push_back(']');
            break;
        case J::Obj:
            if (j.o.empty()) { o += "{}"; break; }
            o.push_back('{');
            for (size_t i = 0; i < j.o.size(); ++i) {
                if (i) o.push_back(',');
                nl(level + 1);
                o += quote(j.o[i].first);
                o += indent > 0 ? ": " : ":";
                dump(j.o[i].second, o, indent, level + 1);
            }
            nl(level); o.push_back('}');
            break;
    }
}

// Splits "a.b[2].c" into steps; numeric steps address arrays.
std::vector<std::pair<bool, std::string>> steps(const std::string& path) {
    std::vector<std::pair<bool, std::string>> v;
    std::string cur;
    auto flush = [&]() { if (!cur.empty()) { v.push_back({false, cur}); cur.clear(); } };
    for (size_t i = 0; i < path.size(); ++i) {
        char c = path[i];
        if (c == '.') flush();
        else if (c == '[') {
            flush();
            size_t e = path.find(']', i);
            if (e == std::string::npos) e = path.size();
            v.push_back({true, path.substr(i + 1, e - i - 1)});
            i = e;
        } else cur.push_back(c);
    }
    flush();
    return v;
}

J* find(J& root, const std::string& path) {
    J* cur = &root;
    for (auto& st : steps(path)) {
        if (st.first) {
            if (cur->t != J::Arr) return nullptr;
            long i = atol(st.second.c_str());
            if (i < 0 || static_cast<size_t>(i) >= cur->a.size()) return nullptr;
            cur = &cur->a[static_cast<size_t>(i)];
        } else {
            if (cur->t != J::Obj) return nullptr;
            J* nx = nullptr;
            for (auto& kv : cur->o) if (kv.first == st.second) { nx = &kv.second; break; }
            if (!nx) return nullptr;
            cur = nx;
        }
    }
    return cur;
}

std::string S(CxiStr* s) { return cxi_path_of(s); }

J parseOrRaise(CxiStr* doc, bool& ok) {
    J j;
    ok = parse(S(doc), j);
    if (!ok) cxi_raise_cstr("invalid JSON");
    return j;
}

// Parses a user supplied value: valid JSON stays as is, anything else becomes a string.
J valueFrom(const std::string& text) {
    J j;
    if (parse(text, j)) return j;
    J s; s.t = J::Str; s.s = text;
    return s;
}

} // namespace

extern "C" {

int32_t cxi_json_valid(CxiStr* doc) { J j; return parse(S(doc), j) ? 1 : 0; }

int32_t cxi_json_has(CxiStr* doc, CxiStr* path) {
    J j;
    if (!parse(S(doc), j)) return 0;
    return find(j, S(path)) ? 1 : 0;
}

// Returns the value at `path` serialized as JSON ("" when missing).
CxiStr* cxi_json_get_raw(CxiStr* doc, CxiStr* path) {
    bool ok; J j = parseOrRaise(doc, ok);
    if (!ok) return cxi_str_of("");
    J* f = find(j, S(path));
    if (!f) return cxi_str_of("");
    std::string o; dump(*f, o, 0, 0);
    return cxi_str_of(o);
}

// Returns the value at `path` as text: strings unquoted, everything else as JSON.
CxiStr* cxi_json_get(CxiStr* doc, CxiStr* path) {
    bool ok; J j = parseOrRaise(doc, ok);
    if (!ok) return cxi_str_of("");
    J* f = find(j, S(path));
    if (!f) return cxi_str_of("");
    if (f->t == J::Str) return cxi_str_of(f->s);
    std::string o; dump(*f, o, 0, 0);
    return cxi_str_of(o);
}

int64_t cxi_json_get_int(CxiStr* doc, CxiStr* path, int64_t def) {
    bool ok; J j = parseOrRaise(doc, ok);
    if (!ok) return def;
    J* f = find(j, S(path));
    return f && f->t == J::Num ? static_cast<int64_t>(f->n) : def;
}

double cxi_json_get_float(CxiStr* doc, CxiStr* path, double def) {
    bool ok; J j = parseOrRaise(doc, ok);
    if (!ok) return def;
    J* f = find(j, S(path));
    return f && f->t == J::Num ? f->n : def;
}

int32_t cxi_json_get_bool(CxiStr* doc, CxiStr* path, int32_t def) {
    bool ok; J j = parseOrRaise(doc, ok);
    if (!ok) return def;
    J* f = find(j, S(path));
    return f && f->t == J::Bool ? (f->b ? 1 : 0) : def;
}

CxiStr* cxi_json_type(CxiStr* doc, CxiStr* path) {
    bool ok; J j = parseOrRaise(doc, ok);
    if (!ok) return cxi_str_of("");
    J* f = find(j, S(path));
    if (!f) return cxi_str_of("missing");
    static const char* n[] = {"null", "bool", "number", "string", "array", "object"};
    return cxi_cstr_of(n[f->t]);
}

int64_t cxi_json_len(CxiStr* doc, CxiStr* path) {
    bool ok; J j = parseOrRaise(doc, ok);
    if (!ok) return 0;
    J* f = find(j, S(path));
    if (!f) return 0;
    return f->t == J::Arr ? static_cast<int64_t>(f->a.size()) : f->t == J::Obj ? static_cast<int64_t>(f->o.size()) : f->t == J::Str ? static_cast<int64_t>(f->s.size()) : 0;
}

void* cxi_json_keys(CxiStr* doc, CxiStr* path) {
    std::vector<std::string> v;
    bool ok; J j = parseOrRaise(doc, ok);
    if (ok) if (J* f = find(j, S(path))) if (f->t == J::Obj) for (auto& kv : f->o) v.push_back(kv.first);
    return cxi_strlist_of(v);
}

// Sets (creating objects on the way) `path` to `value` (JSON text, or a plain string).
CxiStr* cxi_json_set(CxiStr* doc, CxiStr* path, CxiStr* value) {
    J root;
    std::string text = S(doc);
    if (text.empty()) { root.t = J::Obj; }
    else { bool ok; root = parseOrRaise(doc, ok); if (!ok) return doc; }
    J* cur = &root;
    auto st = steps(S(path));
    for (size_t i = 0; i < st.size(); ++i) {
        bool last = i + 1 == st.size();
        J* next = nullptr;
        if (st[i].first) {
            if (cur->t != J::Arr) { *cur = J(); cur->t = J::Arr; }
            size_t idx = static_cast<size_t>(atol(st[i].second.c_str()));
            if (cur->a.size() <= idx) cur->a.resize(idx + 1);
            next = &cur->a[idx];
        } else {
            if (cur->t != J::Obj) { *cur = J(); cur->t = J::Obj; }
            for (auto& kv : cur->o) if (kv.first == st[i].second) { next = &kv.second; break; }
            if (!next) { cur->o.emplace_back(st[i].second, J()); next = &cur->o.back().second; }
        }
        if (last) *next = valueFrom(S(value));
        else if (next->t != J::Obj && next->t != J::Arr) {
            next->t = (i + 1 < st.size() && st[i + 1].first) ? J::Arr : J::Obj;
        }
        cur = next;
    }
    if (st.empty()) root = valueFrom(S(value));
    std::string o; dump(root, o, 0, 0);
    return cxi_str_of(o);
}

CxiStr* cxi_json_remove(CxiStr* doc, CxiStr* path) {
    bool ok; J root = parseOrRaise(doc, ok);
    if (!ok) return doc;
    auto st = steps(S(path));
    if (st.empty()) return doc;
    std::string last = st.back().second; bool lastIdx = st.back().first;
    st.pop_back();
    std::string parent;
    for (auto& s2 : st) parent += s2.first ? "[" + s2.second + "]" : "." + s2.second;
    if (!parent.empty() && parent[0] == '.') parent.erase(0, 1);
    J* par = parent.empty() ? &root : find(root, parent);
    if (par) {
        if (lastIdx && par->t == J::Arr) { size_t i = static_cast<size_t>(atol(last.c_str())); if (i < par->a.size()) par->a.erase(par->a.begin() + static_cast<long>(i)); }
        else if (!lastIdx && par->t == J::Obj) for (size_t i = 0; i < par->o.size(); ++i) if (par->o[i].first == last) { par->o.erase(par->o.begin() + static_cast<long>(i)); break; }
    }
    std::string o; dump(root, o, 0, 0);
    return cxi_str_of(o);
}

CxiStr* cxi_json_pretty(CxiStr* doc) {
    bool ok; J j = parseOrRaise(doc, ok);
    if (!ok) return doc;
    std::string o; dump(j, o, 2, 0);
    return cxi_str_of(o);
}

CxiStr* cxi_json_minify(CxiStr* doc) {
    bool ok; J j = parseOrRaise(doc, ok);
    if (!ok) return doc;
    std::string o; dump(j, o, 0, 0);
    return cxi_str_of(o);
}

CxiStr* cxi_json_quote(CxiStr* s) { return cxi_str_of(quote(S(s))); }

// Appends `value` to the array at `path`.
CxiStr* cxi_json_push(CxiStr* doc, CxiStr* path, CxiStr* value) {
    bool ok; J root = parseOrRaise(doc, ok);
    if (!ok) return doc;
    J* f = S(path).empty() ? &root : find(root, S(path));
    if (!f || f->t != J::Arr) { cxi_raise_cstr("json_push: target is not an array"); return doc; }
    f->a.push_back(valueFrom(S(value)));
    std::string o; dump(root, o, 0, 0);
    return cxi_str_of(o);
}

CxiStr* cxi_json_from_list(void* l) {
    CxiList* list = static_cast<CxiList*>(l);
    std::string o = "[";
    if (list) for (int64_t i = 0; i < list->len; ++i) {
        if (i) o += ",";
        o += quote(S(*reinterpret_cast<CxiStr**>(list->data + i * list->elemSize)));
    }
    return cxi_str_of(o + "]");
}

} // extern "C"
