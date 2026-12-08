#include "compiler/support/source.h"

#include <fstream>
#include <sstream>

namespace cxi {

bool SourceManager::readFile(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

SourceFile* SourceManager::load(const std::string& path) {
    std::string content;
    if (!readFile(path, content)) return nullptr;

    auto file = std::make_unique<SourceFile>();
    file->path = path;
    size_t slash = path.find_last_of("/\\");
    file->name = slash == std::string::npos ? path : path.substr(slash + 1);
    file->content = std::move(content);
    SourceFile* raw = file.get();
    files_.push_back(std::move(file));
    return raw;
}

SourceFile* SourceManager::loadVirtual(const std::string& name, const std::string& content) {
    auto file = std::make_unique<SourceFile>();
    file->path = name;
    file->name = name;
    file->content = content;
    SourceFile* raw = file.get();
    files_.push_back(std::move(file));
    return raw;
}

} // namespace cxi
