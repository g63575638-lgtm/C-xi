#include "compiler/types/type.h"

#include <sstream>

namespace cxi {

int64_t Type::storageSize() const {
    switch (kind) {
        case Kind::Void: return 0;
        case Kind::Bool: return 1;
        case Kind::Char: return 1;
        case Kind::Int:
        case Kind::Float:
            return bits / 8;
        case Kind::Str:
        case Kind::List:
        case Kind::Array:
        case Kind::Record:
        case Kind::Enum:
            return 8;
        case Kind::Func: return 8;
        case Kind::Map:
        case Kind::Set: return 8;
        case Kind::Sink: return 0;
        case Kind::Null: return 8;
    }
    return 8;
}

int64_t Type::alignment() const {
    switch (kind) {
        case Kind::Bool:
        case Kind::Char: return 1;
        case Kind::Int:
        case Kind::Float: {
            int64_t s = bits / 8;
            return s < 1 ? 1 : s;
        }
        default: return 8;
    }
}

std::string Type::toString() const {
    switch (kind) {
        case Kind::Void: return "void";
        case Kind::Bool: return "bool";
        case Kind::Char: return "char";
        case Kind::Int: {
            std::ostringstream os;
            os << (isSigned ? "i" : "u") << bits;
            return os.str();
        }
        case Kind::Float:
            return bits == 32 ? "f32" : "f64";
        case Kind::Str: return "str";
        case Kind::List:
            return "list<" + (elem ? elem->toString() : "?") + ">";
        case Kind::Array:
            return "array<" + (elem ? elem->toString() : "?") + ", " +
                   std::to_string(length) + ">";
        case Kind::Record: return record ? record->name : "record";
        case Kind::Enum: return enumDef ? enumDef->name : "enum";
        case Kind::Func: {
            std::string r = "fn(";
            for (size_t i = 0; i < params.size(); ++i) {
                if (i) r += ", ";
                r += params[i] ? params[i]->toString() : "?";
            }
            r += ")";
            if (ret && !ret->isVoid()) r += " -> " + ret->toString();
            return r;
        }
        case Kind::Sink: return "Sink";
        case Kind::Null: return "null";
        case Kind::Map:
            return "map<" + (key ? key->toString() : "?") + ", " +
                   (elem ? elem->toString() : "?") + ">";
        case Kind::Set:
            return "set<" + (elem ? elem->toString() : "?") + ">";
    }
    return "?";
}

TypeContext::TypeContext() {
    voidT = make(Type::Kind::Void);
    boolT = make(Type::Kind::Bool);
    charT = make(Type::Kind::Char);
    byteT = intTy(8, false);
    strT = make(Type::Kind::Str);
    sinkT = make(Type::Kind::Sink);
    nullT = make(Type::Kind::Null);

    // Canonical builtin names. Both spellings (i32 and int32) are available.
    named_["void"] = voidT;
    named_["bool"] = boolT;
    named_["char"] = charT;
    named_["byte"] = byteT;
    named_["str"] = strT;

    struct Alias { const char* a; const char* b; };
    const Alias aliases[] = {
        {"i8", "int8"}, {"i16", "int16"}, {"i32", "int32"}, {"i64", "int64"},
        {"u8", "uint8"}, {"u16", "uint16"}, {"u32", "uint32"}, {"u64", "uint64"},
        {"f32", "float32"}, {"f64", "float64"},
    };
    for (const Alias& al : aliases) {
        Type* t = nullptr;
        if (al.a[0] == 'f') t = floatTy(al.a[1] == '3' ? 32 : 64);
        else {
            int bits = al.a[1] == '8' ? 8 : (al.a[1] == '1' ? 16 : (al.a[1] == '3' ? 32 : 64));
            bool sign = al.a[0] == 'i';
            t = intTy(bits, sign);
        }
        named_[al.a] = t;
        named_[al.b] = t;
    }
    named_["int"] = intTy(64, true);
    named_["uint"] = intTy(64, false);
    named_["float"] = floatTy(64);
    named_["double"] = floatTy(64);
}

Type* TypeContext::make(Type::Kind kind) {
    auto t = std::make_unique<Type>();
    t->kind = kind;
    Type* raw = t.get();
    types_.push_back(std::move(t));
    return raw;
}

Type* TypeContext::intTy(int bits, bool isSigned) {
    int64_t key = (static_cast<int64_t>(bits) << 1) | (isSigned ? 1 : 0);
    auto it = ints_.find(key);
    if (it != ints_.end()) return it->second;
    Type* t = make(Type::Kind::Int);
    t->bits = bits;
    t->isSigned = isSigned;
    ints_[key] = t;
    return t;
}

Type* TypeContext::floatTy(int bits) {
    auto it = floats_.find(bits);
    if (it != floats_.end()) return it->second;
    Type* t = make(Type::Kind::Float);
    t->bits = bits;
    floats_[bits] = t;
    return t;
}

Type* TypeContext::listOf(Type* elem) {
    if (!elem) return nullptr;
    auto it = lists_.find(reinterpret_cast<int64_t>(elem));
    if (it != lists_.end()) return it->second;
    Type* t = make(Type::Kind::List);
    t->elem = elem;
    lists_[reinterpret_cast<int64_t>(elem)] = t;
    return t;
}

Type* TypeContext::arrayOf(Type* elem, int64_t length) {
    if (!elem) return nullptr;
    int64_t key = reinterpret_cast<int64_t>(elem) * 1000003LL + length;
    auto it = arrays_.find(key);
    if (it != arrays_.end()) return it->second;
    Type* t = make(Type::Kind::Array);
    t->elem = elem;
    t->length = length;
    arrays_[key] = t;
    return t;
}

Type* TypeContext::recordOf(RecordDef* def) {
    auto it = records_.find(def);
    if (it != records_.end()) return it->second;
    Type* t = make(Type::Kind::Record);
    t->record = def;
    t->name = def->name;
    records_[def] = t;
    return t;
}

Type* TypeContext::enumOf(EnumDef* def) {
    auto it = enums_.find(def);
    if (it != enums_.end()) return it->second;
    Type* t = make(Type::Kind::Enum);
    t->enumDef = def;
    t->name = def->name;
    enums_[def] = t;
    return t;
}

Type* TypeContext::funcOf(Type* ret, std::vector<Type*> params) {
    std::string key = std::to_string(reinterpret_cast<int64_t>(ret)) + "(";
    for (Type* p : params) key += std::to_string(reinterpret_cast<int64_t>(p)) + ",";
    auto it = funcs_.find(key);
    if (it != funcs_.end()) return it->second;
    Type* t = make(Type::Kind::Func);
    funcs_[key] = t;
    t->ret = ret;
    t->params = std::move(params);
    return t;
}

Type* TypeContext::mapOf(Type* key, Type* value) {
    if (!key || !value) return nullptr;
    std::string k = std::to_string(reinterpret_cast<int64_t>(key)) + ":" +
                    std::to_string(reinterpret_cast<int64_t>(value));
    auto it = maps_.find(k);
    if (it != maps_.end()) return it->second;
    Type* t = make(Type::Kind::Map);
    t->key = key;
    t->elem = value;
    maps_[k] = t;
    return t;
}

Type* TypeContext::setOf(Type* elem) {
    if (!elem) return nullptr;
    auto it = sets_.find(reinterpret_cast<int64_t>(elem));
    if (it != sets_.end()) return it->second;
    Type* t = make(Type::Kind::Set);
    t->elem = elem;
    sets_[reinterpret_cast<int64_t>(elem)] = t;
    return t;
}

int TypeContext::conversionScore(const Type* from, const Type* to) const {
    if (!from || !to) return -1;
    if (from == to) return 0;

    if (from->isEnum() && to->isInteger()) return 1;
    if (from->isChar() && to->isInteger()) return 1;
    if (from->isInteger() && to->isInteger()) {
        if (from->isSigned == to->isSigned && from->bits <= to->bits) return 1;
        if (from->isSigned && !to->isSigned) return -1;
        if (!from->isSigned && to->isSigned && from->bits < to->bits) return 1;
        return -1;
    }
    if (from->isInteger() && to->isFloat()) return 1;
    if (from->isChar() && to->isFloat()) return 1;
    if (from->isFloat() && to->isFloat()) return from->bits <= to->bits ? 1 : -1;
    if (from->isEnum() && to->isFloat()) return 1;
    if (from->isFunc() && to->isFunc()) {
        // A handler may ignore trailing arguments, and its result is dropped
        // when the callback is declared as returning void.
        if (to->ret && !to->ret->isVoid() && from->ret != to->ret) return -1;
        if (from->params.size() > to->params.size()) return -1;
        for (size_t i = 0; i < from->params.size(); ++i)
            if (from->params[i] != to->params[i]) return -1;
        return 1;
    }
    if (from->isNull() && (to->isStr() || to->isList() || to->isArray() ||
                           to->isRecord() || to->isEnum() || to->isFunc() || to->isMap() ||
                           to->isSet()))
        return 1;
    return -1;
}

bool TypeContext::canConvert(const Type* from, const Type* to) const {
    return conversionScore(from, to) >= 0;
}

Type* TypeContext::commonNumeric(const Type* a, const Type* b) {
    if (!a || !b) return nullptr;
    if (a->isEnum()) a = intTy(64, true);
    if (b->isEnum()) b = intTy(64, true);
    if (a->isChar()) a = intTy(64, true);
    if (b->isChar()) b = intTy(64, true);

    if (a->isFloat() || b->isFloat()) {
        if (a->isNumeric() && b->isNumeric()) return floatTy(64);
        return nullptr;
    }
    if (a->isInteger() && b->isInteger()) {
        if (a->isSigned == b->isSigned) {
            return intTy(std::max(a->bits, b->bits), a->isSigned);
        }
        // Mixed signs: widen to i64.
        return intTy(64, true);
    }
    return nullptr;
}

Type* TypeContext::builtinNamed(const std::string& name) const {
    auto it = named_.find(name);
    return it == named_.end() ? nullptr : it->second;
}

} // namespace cxi
