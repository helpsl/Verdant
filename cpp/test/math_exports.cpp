// Exports every jsmath function by number, for test/parity.mjs.
#include "../src/jsmath.hpp"

namespace js = verdant::js;

extern "C" {
__attribute__((export_name("math1"))) double math1(int id, double x) {
  switch (id) {
    case 0: return js::sin(x);
    case 1: return js::cos(x);
    case 2: return js::tan(x);
    case 3: return js::exp(x);
    case 4: return js::log(x);
    case 5: return js::log2(x);
    case 6: return js::log10(x);
    case 7: return js::atan(x);
    case 8: return js::acos(x);
    case 9: return js::asin(x);
    case 10: return js::tanh(x);
    case 11: return js::sinh(x);
    case 12: return js::cosh(x);
    case 13: return js::expm1(x);
    case 14: return js::log1p(x);
    case 15: return js::cbrt(x);
    case 16: return js::round(x);
    case 17: return js::sign(x);
    case 18: return verdant::fdlibm::atanh(x);
    case 19: return verdant::fdlibm::asinh(x);
    case 20: return verdant::fdlibm::acosh(x);
  }
  return js::NaN;
}
__attribute__((export_name("math2"))) double math2(int id, double x, double y) {
  switch (id) {
    case 0: return js::pow(x, y);
    case 1: return js::atan2(x, y);
    case 2: return js::hypot(x, y);
    case 3: return js::max(x, y);
    case 4: return js::min(x, y);
  }
  return js::NaN;
}
__attribute__((export_name("math3"))) double math3(int id, double x, double y, double z) {
  switch (id) {
    case 0: return js::hypot(x, y, z);
  }
  return js::NaN;
}
}
