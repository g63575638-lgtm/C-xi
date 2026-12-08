#include "compiler/ast/ast.h"

namespace cxi {

// Defined out of line because TypeRef holds an incomplete Expr at its
// declaration point.
TypeRef::~TypeRef() = default;

} // namespace cxi
