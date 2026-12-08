#pragma once

#include <string>
#include <vector>

namespace cxi {

struct CompileOptions {
    std::string input;
    std::string output;
    std::string target = "native";
    std::string runtimeObj;
    std::string emit;          // "", "asm", "ir"
    bool release = false;
    bool debug = false;
    bool checkOnly = false;
    bool run = false;
    bool quiet = false;
    bool color = true;
    bool keepTemp = false;
    int optLevel = 1;
    std::vector<std::string> runArgs;
    // From a project file (cxi.project): extra files to connect and assets to embed, relative to projectDir.
    std::string projectDir;
    std::vector<std::string> projectConnect, projectAssets;
};

class Driver {
public:
    explicit Driver(CompileOptions options) : opts_(std::move(options)) {}

    // Returns the process exit code.
    int run();

private:
    CompileOptions opts_;
};

} // namespace cxi
