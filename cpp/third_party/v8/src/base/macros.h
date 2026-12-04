// Stands in for V8's src/base/macros.h: what ieee754.cc uses of it.
#pragma once

#include <stdint.h>  // V8's headers give ieee754.cc the fixed-width types unqualified

#include <bit>

#define V8_INLINE inline
#define V8_WARN_UNUSED_RESULT

namespace v8::base {
using std::bit_cast;
}  // namespace v8::base
