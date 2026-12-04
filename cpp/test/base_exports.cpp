// Exports the foundations (base.hpp) for test/parity.mjs.
#include "../src/base.hpp"

#define TEST_EXPORT(name) extern "C" __attribute__((export_name(#name)))

using namespace verdant;

// n draws from PRNG(seed), skipping the first `skip` (to reach long streams).
TEST_EXPORT(t_prng) void t_prng(double seed, double skip, int n, double* out) {
  PRNG r(seed);
  for (double i = 0; i < skip; i++) r.next();
  for (int i = 0; i < n; i++) out[i] = r.next();
}
TEST_EXPORT(t_prng_range) double t_prng_range(double seed, double a, double b) { PRNG r(seed); return r.range(a, b); }
TEST_EXPORT(t_hash32) uint32_t t_hash32(const double* xs, int n) { return hash32n(xs, n); }
TEST_EXPORT(t_hash32_3) uint32_t t_hash32_3(double a, double b, double c) { return hash32(a, b, c); }
// in: d0, n0, d1 (9 doubles); out: 3
TEST_EXPORT(t_transport) void t_transport(const double* in, double* out) {
  const Vec3 r = transport({in[0], in[1], in[2]}, {in[3], in[4], in[5]}, {in[6], in[7], in[8]});
  out[0] = r[0]; out[1] = r[1]; out[2] = r[2];
}
TEST_EXPORT(t_init_normal) void t_init_normal(const double* in, double* out) {
  const Vec3 r = initNormal({in[0], in[1], in[2]});
  out[0] = r[0]; out[1] = r[1]; out[2] = r[2];
}
// in: v, axis, ang (7 doubles)
TEST_EXPORT(t_rot_axis) void t_rot_axis(const double* in, double* out) {
  const Vec3 r = V3::rotAxis({in[0], in[1], in[2]}, {in[3], in[4], in[5]}, in[6]);
  out[0] = r[0]; out[1] = r[1]; out[2] = r[2];
}
TEST_EXPORT(t_hex_rgb) void t_hex_rgb(const char* s, int n, double* out) {
  const Vec3 r = hexRgb(std::string_view(s, n));
  out[0] = r[0]; out[1] = r[1]; out[2] = r[2];
}
TEST_EXPORT(t_srgb_lin) double t_srgb_lin(double c) { return srgbLin(c); }
TEST_EXPORT(t_deg2rad) double t_deg2rad(double d) { return deg2rad(d); }
TEST_EXPORT(t_clamp) double t_clamp(double v, double a, double b) { return clamp(v, a, b); }
