#pragma once

#include <map>
#include <string>

namespace cxi {

// Declarative description of native standard-library modules.
//
// Each module is a block of lines:
//
//   name(type, type) -> ret = c_symbol      native function
//   name(type)             = c_symbol       native function returning void
//   poly name                               type-directed builtin (see poly.cpp)
//   const NAME: type = value                compile-time constant
//
// Types: void bool char i8..i64 u8..u64 f32 f64 int float str, list<T>,
// map<K, V>, set<T>, fn(T, ...) -> R.
const std::map<std::string, std::string>& stdlibTable();

} // namespace cxi
