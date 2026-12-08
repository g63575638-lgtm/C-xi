#pragma once

// Fourth-wall-breaking one-liners that the compiler adds to its messages.
// Turn them off with --no-quips or CXI_QUIPS=0.

#include <string>

namespace cxi {

struct Diagnostic;

bool quipsEnabled();
void setQuipsEnabled(bool on);

// A quip for an error diagnostic. `repeat` is how many builds in a row failed with the same error.
std::string quipFor(const Diagnostic& d, int repeat);
// A quip for a clean build / check.
std::string successQuip();
// Reads and updates .cxi-build/.last_error; returns how many times in a row this error was seen (1 = new).
int noteRepeatedError(const std::string& key);
void clearRepeatedError();

} // namespace cxi
