// The transcendental functions, as V8 computes them for Math.* (fdlibm; src/Fdlibm.cpp
// forwards to V8's own code, fetched by the build: third_party/v8), so the core gives the
// plants JavaScript's Math gave, on every platform. The core calls these, never <cmath>'s
// sin, cos, exp, log or pow: those differ between C libraries in the last bit, and the
// plant would differ. sqrt, fabs, floor, ceil, trunc and fmod are exact everywhere and come
// from <cmath>.
#pragma once

namespace verdant::fdlibm {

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

} // namespace verdant::fdlibm
