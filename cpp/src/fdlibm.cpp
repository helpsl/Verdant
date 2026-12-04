// verdant::fdlibm (fdlibm.hpp) over V8's fdlibm (src/base/ieee754.cc, fetched unchanged;
// third_party/v8 stands in for the V8 headers it includes). V8's names stay in this file.
#include "fdlibm.hpp"

#include "src/base/ieee754.h"

namespace verdant::fdlibm {

double acos(double x) { return v8::base::ieee754::acos(x); }
double acosh(double x) { return v8::base::ieee754::acosh(x); }
double asin(double x) { return v8::base::ieee754::asin(x); }
double asinh(double x) { return v8::base::ieee754::asinh(x); }
double atan(double x) { return v8::base::ieee754::atan(x); }
double atanh(double x) { return v8::base::ieee754::atanh(x); }
double atan2(double y, double x) { return v8::base::ieee754::atan2(y, x); }
double cbrt(double x) { return v8::base::ieee754::cbrt(x); }
double cos(double x) { return v8::base::ieee754::cos(x); }
double cosh(double x) { return v8::base::ieee754::cosh(x); }
double exp(double x) { return v8::base::ieee754::exp(x); }
double expm1(double x) { return v8::base::ieee754::expm1(x); }
double log(double x) { return v8::base::ieee754::log(x); }
double log1p(double x) { return v8::base::ieee754::log1p(x); }
double log2(double x) { return v8::base::ieee754::log2(x); }
double log10(double x) { return v8::base::ieee754::log10(x); }
double pow(double x, double y) { return v8::base::ieee754::pow(x, y); }
double sin(double x) { return v8::base::ieee754::sin(x); }
double sinh(double x) { return v8::base::ieee754::sinh(x); }
double tan(double x) { return v8::base::ieee754::tan(x); }
double tanh(double x) { return v8::base::ieee754::tanh(x); }

} // namespace verdant::fdlibm
