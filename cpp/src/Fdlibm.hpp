// The transcendental functions, as V8 computes them for Math.* (fdlibm; src/Fdlibm.cpp
// forwards to V8's own code, fetched by the build: third_party/v8), so the core gives the
// plants JavaScript's Math gave, on every platform. The core calls these, never <cmath>'s
// sin, cos, exp, log or pow: those differ between C libraries in the last bit, and the
// plant would differ. sqrt, fabs, floor, ceil, trunc and fmod are exact everywhere and come
// from <cmath>.
#pragma once

namespace verdant::fdlibm {

double Acos(double x);
double Acosh(double x);
double Asin(double x);
double Asinh(double x);
double Atan(double x);
double Atanh(double x);
double Atan2(double y, double x);
double Cbrt(double x);
double Cos(double x);
double Cosh(double x);
double Exp(double x);
double Expm1(double x);
double Log(double x);
double Log1p(double x);
double Log2(double x);
double Log10(double x);
double Pow(double x, double y);
double Sin(double x);
double Sinh(double x);
double Tan(double x);
double Tanh(double x);

} // namespace verdant::fdlibm
