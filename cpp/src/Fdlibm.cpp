// verdant::fdlibm (Fdlibm.hpp) over V8's fdlibm (src/base/ieee754.cc, fetched unchanged;
// third_party/v8 stands in for the V8 headers it includes). V8's names stay in this file.
#include "Fdlibm.hpp"

#include "src/base/ieee754.h"

namespace verdant::fdlibm {

double Acos(double x) { return v8::base::ieee754::acos(x); }
double Acosh(double x) { return v8::base::ieee754::acosh(x); }
double Asin(double x) { return v8::base::ieee754::asin(x); }
double Asinh(double x) { return v8::base::ieee754::asinh(x); }
double Atan(double x) { return v8::base::ieee754::atan(x); }
double Atanh(double x) { return v8::base::ieee754::atanh(x); }
double Atan2(double y, double x) { return v8::base::ieee754::atan2(y, x); }
double Cbrt(double x) { return v8::base::ieee754::cbrt(x); }
double Cos(double x) { return v8::base::ieee754::cos(x); }
double Cosh(double x) { return v8::base::ieee754::cosh(x); }
double Exp(double x) { return v8::base::ieee754::exp(x); }
double Expm1(double x) { return v8::base::ieee754::expm1(x); }
double Log(double x) { return v8::base::ieee754::log(x); }
double Log1p(double x) { return v8::base::ieee754::log1p(x); }
double Log2(double x) { return v8::base::ieee754::log2(x); }
double Log10(double x) { return v8::base::ieee754::log10(x); }
double Pow(double x, double y) { return v8::base::ieee754::pow(x, y); }
double Sin(double x) { return v8::base::ieee754::sin(x); }
double Sinh(double x) { return v8::base::ieee754::sinh(x); }
double Tan(double x) { return v8::base::ieee754::tan(x); }
double Tanh(double x) { return v8::base::ieee754::tanh(x); }

} // namespace verdant::fdlibm
