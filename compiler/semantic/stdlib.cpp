// Registration of native standard-library modules from their declarative tables.

#include "compiler/semantic/analyzer.h"
#include "compiler/semantic/stdlib.h"

#include <cctype>
#include <sstream>

namespace cxi {

namespace {

std::string trimStr(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

void skipWs(const std::string& t, size_t& p) {
    while (p < t.size() && (t[p] == ' ' || t[p] == '\t')) ++p;
}

} // namespace

Type* Analyzer::parseSigType(const std::string& text, size_t& pos) {
    skipWs(text, pos);
    size_t start = pos;
    while (pos < text.size() && (std::isalnum(static_cast<unsigned char>(text[pos])) || text[pos] == '_'))
        ++pos;
    std::string name = text.substr(start, pos - start);
    if (name.empty()) return nullptr;
    skipWs(text, pos);

    if (name == "list" || name == "set") {
        if (pos >= text.size() || text[pos] != '<') return nullptr;
        ++pos;
        Type* e = parseSigType(text, pos);
        skipWs(text, pos);
        if (!e || pos >= text.size() || text[pos] != '>') return nullptr;
        ++pos;
        return name == "list" ? ctx_.listOf(e) : ctx_.setOf(e);
    }
    if (name == "map") {
        if (pos >= text.size() || text[pos] != '<') return nullptr;
        ++pos;
        Type* k = parseSigType(text, pos);
        skipWs(text, pos);
        if (!k || pos >= text.size() || text[pos] != ',') return nullptr;
        ++pos;
        Type* v = parseSigType(text, pos);
        skipWs(text, pos);
        if (!v || pos >= text.size() || text[pos] != '>') return nullptr;
        ++pos;
        return ctx_.mapOf(k, v);
    }
    if (name == "fn") {
        if (pos >= text.size() || text[pos] != '(') return nullptr;
        ++pos;
        std::vector<Type*> params;
        skipWs(text, pos);
        while (pos < text.size() && text[pos] != ')') {
            Type* p = parseSigType(text, pos);
            if (!p) return nullptr;
            params.push_back(p);
            skipWs(text, pos);
            if (pos < text.size() && text[pos] == ',') ++pos;
            skipWs(text, pos);
        }
        if (pos >= text.size()) return nullptr;
        ++pos;  // ')'
        Type* ret = ctx_.voidT;
        size_t save = pos;
        skipWs(text, pos);
        if (pos + 1 < text.size() && text[pos] == '-' && text[pos + 1] == '>') {
            pos += 2;
            ret = parseSigType(text, pos);
            if (!ret) return nullptr;
        } else {
            pos = save;
        }
        return ctx_.funcOf(ret, std::move(params));
    }
    return ctx_.builtinNamed(name);
}

void Analyzer::addConstSymbol(const std::string& name, Type* type, const std::string& value) {
    auto* sym = new Symbol();
    sym->kind = Symbol::Kind::Value;
    sym->name = name;
    sym->type = type;
    sym->isConst = true;
    sym->hasValue = true;
    if (type->isFloat()) sym->floatValue = std::strtod(value.c_str(), nullptr);
    else if (type->isStr()) sym->strValue = value;
    else if (type->isBool()) sym->boolValue = value == "true" || value == "1";
    else sym->intValue = std::strtoll(value.c_str(), nullptr, 0);
    global_->symbols[name] = sym;
}

bool Analyzer::addSigLine(const std::string& module, const std::string& rawLine) {
    std::string line = trimStr(rawLine);
    if (line.empty() || line[0] == '#') return true;

    if (line.compare(0, 5, "poly ") == 0) {
        std::string n = trimStr(line.substr(5));
        addBuiltin(n.c_str(), ctx_.voidT, {}, BuiltinKind::Poly, "");
        return true;
    }
    if (line.compare(0, 6, "const ") == 0) {
        // const NAME: type = value
        size_t colon = line.find(':');
        size_t eq = line.find('=');
        if (colon == std::string::npos || eq == std::string::npos) return false;
        std::string n = trimStr(line.substr(6, colon - 6));
        size_t p = colon + 1;
        Type* t = parseSigType(line, p);
        if (!t) return false;
        std::string v = trimStr(line.substr(eq + 1));
        if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
        addConstSymbol(n, t, v);
        return true;
    }

    size_t paren = line.find('(');
    size_t eq = line.rfind('=');
    if (paren == std::string::npos || eq == std::string::npos) return false;
    std::string fname = trimStr(line.substr(0, paren));
    std::string symbol = trimStr(line.substr(eq + 1));

    size_t p = paren + 1;
    std::vector<Type*> params;
    skipWs(line, p);
    while (p < line.size() && line[p] != ')') {
        Type* t = parseSigType(line, p);
        if (!t) {
            error("E0108", "internal: bad signature in module '" + module + "': " + line,
                  SourceLoc{});
            return false;
        }
        params.push_back(t);
        skipWs(line, p);
        if (p < line.size() && line[p] == ',') ++p;
        skipWs(line, p);
    }
    ++p;  // ')'
    Type* ret = ctx_.voidT;
    skipWs(line, p);
    if (p + 1 < line.size() && line[p] == '-' && line[p + 1] == '>') {
        p += 2;
        ret = parseSigType(line, p);
        if (!ret) {
            error("E0108", "internal: bad return type in module '" + module + "': " + line,
                  SourceLoc{});
            return false;
        }
    }

    // Skip silently if an overload with the same parameter types already exists.
    if (Symbol* existing = global_->findLocal(fname)) {
        if (existing->kind == Symbol::Kind::Func) {
            for (FnSig* s : existing->overloads)
                if (s->params == params && s->bkind == BuiltinKind::Direct) return true;
        }
    }
    addBuiltin(fname.c_str(), ret, params, BuiltinKind::Direct, symbol.c_str());
    return true;
}

void Analyzer::registerTable(const std::string& name, bool& found) {
    const auto& table = stdlibTable();
    auto it = table.find(name);
    if (it == table.end()) return;
    found = true;
    std::istringstream in(it->second);
    std::string line;
    while (std::getline(in, line)) addSigLine(name, line);
}

void Analyzer::registerBuiltinModule(const std::string& name) {
    if (!builtinModules_.insert(name).second) return;
    bool found = registerLegacyModule(name);
    registerTable(name, found);
    if (!found) {
        error("E0104", "module '" + name + "' is not implemented yet (planned feature)",
              SourceLoc{},
              "available modules: core, math, text, array, collections, file, time, random, "
              "system, term, json, network, thread, gui, 3d");
    }
    // Every module may rely on the core helpers (print, str, length ...).
    if (name != "core") registerBuiltinModule("core");
}

} // namespace cxi
