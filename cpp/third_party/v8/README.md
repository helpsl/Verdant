# V8's fdlibm, fetched

The core's transcendental functions are V8's port of fdlibm (`src/base/ieee754.cc`), the
code V8 runs for `Math.sin`, `Math.exp` and the rest. `CMakeLists.txt` fetches that file and
V8's LICENSE unchanged, pinned to a V8 tag by hash, and compiles the file as it is.

The headers here stand in for the V8 headers it includes, with only what it uses:
`bit_cast`, `Divide` (as V8's: a defined result for division by zero), the wraparound
negation and subtraction, and two empty attribute macros. `V8_CC_MSVC` comes from the
build (CMakeLists.txt), not a header.
