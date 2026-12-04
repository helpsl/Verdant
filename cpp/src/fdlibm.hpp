// The fdlibm functions V8 uses for Math.* (its src/base/ieee754.cc, fetched unchanged by
// CMakeLists.txt; third_party/v8), so the core gives the plants JavaScript's Math gave, on
// every platform. The core calls these, never <cmath>'s sin, cos, exp, log or pow: those
// differ between C libraries in the last bit, and the plant would differ. sqrt, fabs,
// floor, ceil, trunc and fmod are exact everywhere and come from <cmath>.
#pragma once

namespace v8::base::ieee754 {
double acos(double x);
double acosh(double x);
double asin(double x);
double asinh(double x);
double atan(double x);
double atanh(double x);
double atan2(double y, double x);
double cbrt(double x);
double cos(double x);
double cosh(double x);
double exp(double x);
double expm1(double x);
double log(double x);
double log1p(double x);
double log2(double x);
double log10(double x);
double pow(double x, double y);
double sin(double x);
double sinh(double x);
double tan(double x);
double tanh(double x);
}  // namespace v8::base::ieee754

namespace verdant::fdlibm {
using v8::base::ieee754::acos;
using v8::base::ieee754::acosh;
using v8::base::ieee754::asin;
using v8::base::ieee754::asinh;
using v8::base::ieee754::atan;
using v8::base::ieee754::atanh;
using v8::base::ieee754::atan2;
using v8::base::ieee754::cbrt;
using v8::base::ieee754::cos;
using v8::base::ieee754::cosh;
using v8::base::ieee754::exp;
using v8::base::ieee754::expm1;
using v8::base::ieee754::log;
using v8::base::ieee754::log1p;
using v8::base::ieee754::log2;
using v8::base::ieee754::log10;
using v8::base::ieee754::pow;
using v8::base::ieee754::sin;
using v8::base::ieee754::sinh;
using v8::base::ieee754::tan;
using v8::base::ieee754::tanh;
}  // namespace verdant::fdlibm
