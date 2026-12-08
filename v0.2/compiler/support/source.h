#pragma once

#include <memory>
#include <string>
#include <vector>

namespace cxi {

struct SourceFile {
    std::string path;     // absolute or resolved path used in diagnostics
    std::string name;     // short display name
    std::string content;
};

struct SourceLoc {
    SourceFile* file = nullptr;
    int line = 1;
    int col = 1;
    int offset = 0;
    int length = 1;

    bool valid() const { return file != nullptr; }
};

// Owns all source buffers loaded during a compilation session.
class SourceManager {
public:
    SourceFile* load(const std::string& path);
    SourceFile* loadVirtual(const std::string& name, const std::string& content);

    // Returns nullptr when the file cannot be read.
    static bool readFile(const std::string& path, std::string& out);

    const std::vector<std::unique_ptr<SourceFile>>& files() const { return files_; }

private:
    std::vector<std::unique_ptr<SourceFile>> files_;
};

} // namespace cxi
