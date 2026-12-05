// The transcendental functions as V8 computes them for Math.* (its fdlibm), so the plant is
// the same on every platform. Never use <cmath>'s sin, cos, exp, log or pow: C libraries
// differ in the last bit. sqrt, fabs, floor, ceil, trunc and fmod are exact everywhere and
// come from <cmath>.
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
