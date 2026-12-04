// A native build of the core: checks it compiles and runs off wasm (any platform's
// compiler) and prints values the wasm build must equal (test/parity.mjs compares).
#include <cstdio>

#include "../src/base.hpp"

int main() {
  using namespace verdant;
  PRNG r(12345);
  double s = 0;
  for (int i = 0; i < 1000; i++) s += r.next();
  std::printf("prng %.17g\n", s);
  std::printf("hash32 %u\n", hash32(40921, 3, 17));
  const Vec3 n = transport({0, 1, 0}, {1, 0, 0}, V3::norm({0.3, 1, 0.2}));
  std::printf("transport %.17g %.17g %.17g\n", n[0], n[1], n[2]);
  std::printf("sin %.17g pow %.17g\n", js::sin(1e5), js::pow(0.7, 2.4));
  return 0;
}
