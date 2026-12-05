#pragma once

#include <string>

namespace cxi {

class Linker {
public:
    bool assembleAndLink(const std::string& asmPath, const std::string& runtimeObj,
                         const std::string& outputPath, std::string& error);

    // Locates the libcxi runtime library. Search order: the explicit --runtime
    // path, the CXI_RUNTIME environment variable, the path baked in at build
    // time, then a set of standard locations near the executable. Fills
    // "error" with the list of searched locations on failure.
    static bool findRuntime(const std::string& explicitPath, std::string& out,
                            std::string& error);

    static std::string executableDir();
};

} // namespace cxi
