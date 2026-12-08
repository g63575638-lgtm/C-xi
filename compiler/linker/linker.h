#pragma once

#include <string>
#include <vector>

namespace cxi {

// Invokes the system assembler and linker (gcc) to turn emitted assembly into
// an executable linked against the C Xi runtime object.
class Linker {
public:
    bool assembleAndLink(const std::string& asmPath, const std::string& runtimeObj,
                         const std::string& outputPath, std::string& error,
                         const std::vector<std::string>& extraObjects = {},
                         const std::vector<std::string>& extraFlags = {},
                         bool quiet = false);

    // Flags needed by the runtime for optional modules (gui, 3d): read from the
    // cxi_link_flags.txt file that is installed next to libcxi_runtime.a.
    static std::vector<std::string> runtimeFlags(const std::string& runtimeObj);

    // Locates libcxi runtime object near the compiler executable.
    static bool findRuntime(const std::string& explicitPath, std::string& out);

    static std::string executableDir();
};

} // namespace cxi
