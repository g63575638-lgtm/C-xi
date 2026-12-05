#pragma once

#include <string>

namespace cxi {
namespace platform {

// Host operating system the compiler itself runs on: "macos", "linux" or
// "other". Determined at compiler build time.
std::string hostOs();
bool isMacos();

// True when the compiler binary itself runs on Apple Silicon (arm64 macOS).
// Generated programs are always x86-64 and run there through Rosetta 2.
bool isAppleSilicon();

// Best-effort check: is Rosetta 2 installed (Apple Silicon only).
bool isRosettaInstalled();

// Absolute path of the running executable (empty when it cannot be
// determined). Works on macOS and Linux; falls back to the shell "_" env var.
std::string executablePath();

// Directory part of executablePath(), "." when unknown.
std::string executableDir();

} // namespace platform
} // namespace cxi
