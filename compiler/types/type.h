#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace cxi {

struct Type;

struct RecordFieldDef {
    std::string name;
    Type* type = nullptr;
    int64_t offset = 0;
};

struct RecordDef {
    std::string name;
    std::vector<RecordFieldDef> fields;
    int64_t size = 0;

    const RecordFieldDef* findField(const std::string& name) const {
        for (const auto& f : fields)
            if (f.name == name) return &f;
        return nullptr;
    }
};

struct EnumDef {
    struct Member {
        std::string name;
        int64_t value = 0;
    };
    std::string name;
    std::vector<Member> members;

    const Member* find(const std::string& n) const {
        for (const auto& m : members)
            if (m.name == n) return &m;
        return nullptr;
    }
};

// Interned type descriptor. Types are compared by pointer identity.
struct Type {
    enum class Kind {
        Void, Bool, Char, Int, Float, Str, List, Array, Record, Enum, Func, Sink, Null, Map, Set,
    };

    Kind kind = Kind::Null;
    int bits = 64;          // integer/float width
    bool isSigned = true;   // integer signedness
    Type* elem = nullptr;   // list/array/set element, map value
    Type* key = nullptr;    // map key
    int64_t length = 0;     // fixed array length
    RecordDef* record = nullptr;
    EnumDef* enumDef = nullptr;
    Type* ret = nullptr;    // function return type
    std::vector<Type*> params;
    std::string name;       // record/enum name

    bool isVoid() const { return kind == Kind::Void; }
    bool isBool() const { return kind == Kind::Bool; }
    bool isChar() const { return kind == Kind::Char; }
    bool isInteger() const { return kind == Kind::Int; }
    bool isSignedInt() const { return kind == Kind::Int && isSigned; }
    bool isUnsignedInt() const { return kind == Kind::Int && !isSigned; }
    bool isFloat() const { return kind == Kind::Float; }
    bool isNumeric() const { return kind == Kind::Int || kind == Kind::Float; }
    bool isStr() const { return kind == Kind::Str; }
    bool isList() const { return kind == Kind::List; }
    bool isArray() const { return kind == Kind::Array; }
    bool isIndexable() const {
        return kind == Kind::List || kind == Kind::Array || kind == Kind::Str;
    }
    bool isRecord() const { return kind == Kind::Record; }
    bool isEnum() const { return kind == Kind::Enum; }
    bool isSink() const { return kind == Kind::Sink; }
    bool isFunc() const { return kind == Kind::Func; }
    bool isMap() const { return kind == Kind::Map; }
    bool isSet() const { return kind == Kind::Set; }
    bool isNull() const { return kind == Kind::Null; }
    bool isAggregate() const {
        return kind == Kind::Str || kind == Kind::List || kind == Kind::Array ||
               kind == Kind::Record || kind == Kind::Map || kind == Kind::Set;
    }
    bool isPrintable() const {
        return kind != Kind::Void && kind != Kind::Sink && kind != Kind::Func &&
               kind != Kind::Null;
    }

    // Size of a value of this type when stored in memory.
    int64_t storageSize() const;
    int64_t alignment() const;

    std::string toString() const;
};

class TypeContext {
public:
    TypeContext();

    Type* voidT = nullptr;
    Type* boolT = nullptr;
    Type* charT = nullptr;
    Type* byteT = nullptr;
    Type* strT = nullptr;
    Type* sinkT = nullptr;
    Type* nullT = nullptr;

    Type* intTy(int bits, bool isSigned);
    Type* floatTy(int bits);
    Type* listOf(Type* elem);
    Type* arrayOf(Type* elem, int64_t length);
    Type* recordOf(RecordDef* def);
    Type* enumOf(EnumDef* def);
    Type* funcOf(Type* ret, std::vector<Type*> params);
    Type* mapOf(Type* key, Type* value);
    Type* setOf(Type* elem);

    bool same(const Type* a, const Type* b) const { return a == b; }

    // Widening conversion rules used by the checker.
    bool canConvert(const Type* from, const Type* to) const;
    // -1 not possible, 0 exact, 1 widening.
    int conversionScore(const Type* from, const Type* to) const;

    // Common type for a binary arithmetic expression (nullptr => invalid).
    Type* commonNumeric(const Type* a, const Type* b);

    // Resolve a builtin type name such as "i32" or "float64".
    Type* builtinNamed(const std::string& name) const;

private:
    std::vector<std::unique_ptr<Type>> types_;
    std::unordered_map<std::string, Type*> named_;
    std::unordered_map<int64_t, Type*> ints_;
    std::unordered_map<int64_t, Type*> floats_;
    std::unordered_map<int64_t, Type*> lists_;
    std::unordered_map<int64_t, Type*> arrays_;
    std::unordered_map<std::string, Type*> funcs_;
    std::unordered_map<std::string, Type*> maps_;
    std::unordered_map<int64_t, Type*> sets_;
    std::unordered_map<RecordDef*, Type*> records_;
    std::unordered_map<EnumDef*, Type*> enums_;

    Type* make(Type::Kind kind);
};

} // namespace cxi
