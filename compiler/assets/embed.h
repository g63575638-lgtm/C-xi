#pragma once

// Files added with #addasset are built into the executable: the compiler generates a small C++ file that
// pulls each file in with the assembler's .incbin and registers it with the runtime at start-up.

#include <string>
#include <vector>

#include "compiler/modules/module_manager.h"

namespace cxi {

// Builds <buildDir>/assets.o. Returns false and sets `error` on failure.
bool buildAssetObject(const std::vector<AssetRequest>& assets, const std::string& buildDir,
                      std::string& objectPath, std::string& error);

}  // namespace cxi
