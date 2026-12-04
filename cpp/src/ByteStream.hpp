// Bytes for what the module hands out and takes back: cluster pools (ClusterPool.cpp) and
// recorded organ sets (Form.cpp). Plain little-endian copies, read only by this build's
// module (each blob starts with a magic and a format number).
#pragma once

#include <cstdint>
#include <cstring>
#include <optional>
#include <type_traits>
#include <vector>

#include "Mesh.hpp"

namespace verdant {

struct ByteWriter {
  std::vector<uint8_t>& out;
  template <class T>
  void raw(const T& v) {
    static_assert(std::is_trivially_copyable_v<T>);
    const uint8_t* b = reinterpret_cast<const uint8_t*>(&v);
    out.insert(out.end(), b, b + sizeof(T));
  }
  void u32(uint32_t v) { raw(v); }
  void f64(double v) { raw(v); }
  void flag(bool b) { out.push_back(b ? 1 : 0); }
  template <class T>
  void vec(const std::vector<T>& v) {
    static_assert(std::is_trivially_copyable_v<T>);
    u32(static_cast<uint32_t>(v.size()));
    const uint8_t* b = reinterpret_cast<const uint8_t*>(v.data());
    out.insert(out.end(), b, b + v.size() * sizeof(T));
  }
  template <class T>
  void opt(const std::optional<T>& o) {
    flag(o.has_value());
    if (o) raw(*o);
  }
  void mesh(const MeshBuf& m) {
    vec(m.pos);
    vec(m.norm);
    vec(m.uv);
    vec(m.col);
    vec(m.wind);
    vec(m.order);
    vec(m.ao);
    vec(m.idx);
    u32(m.count);
    flag(m.hasColK);
    u32(static_cast<uint32_t>(m.colK.size()));
    for (const auto& k : m.colK) vec(k);
    flag(m.hasTl);
    vec(m.tl);
    flag(m.hasOrg);
    vec(m.org);
    flag(m.hasLo);
    vec(m.lo);
    flag(m.hasCarRuns);
    vec(m.carRuns);
  }
};

struct ByteReader {
  const uint8_t* p;
  const uint8_t* end;
  bool ok = true;
  template <class T>
  T raw() {
    static_assert(std::is_trivially_copyable_v<T>);
    T v{};
    if (size_t(end - p) < sizeof(T)) {
      ok = false;
      return v;
    }
    std::memcpy(&v, p, sizeof(T));
    p += sizeof(T);
    return v;
  }
  template <class T>
  void raw(T& v) { v = raw<T>(); }
  uint32_t u32() { return raw<uint32_t>(); }
  double f64() { return raw<double>(); }
  bool flag() { return raw<uint8_t>() != 0; }
  // a count no larger than what's left could hold at `each` bytes apiece
  uint32_t count(size_t each) {
    const uint32_t n = u32();
    if (!ok || (each && size_t(end - p) / each < n)) {
      ok = false;
      return 0;
    }
    return n;
  }
  template <class T>
  void vec(std::vector<T>& v) {
    const uint32_t n = count(sizeof(T));
    v.resize(n);
    if (n) std::memcpy(v.data(), p, n * sizeof(T));
    p += n * sizeof(T);
  }
  template <class T>
  void opt(std::optional<T>& o) {
    if (flag())
      o = raw<T>();
    else
      o.reset();
  }
  void mesh(MeshBuf& m) {
    vec(m.pos);
    vec(m.norm);
    vec(m.uv);
    vec(m.col);
    vec(m.wind);
    vec(m.order);
    vec(m.ao);
    vec(m.idx);
    m.count = u32();
    m.hasColK = flag();
    m.colK.resize(count(4));
    for (auto& k : m.colK) vec(k);
    m.hasTl = flag();
    vec(m.tl);
    m.hasOrg = flag();
    vec(m.org);
    m.hasLo = flag();
    vec(m.lo);
    m.hasCarRuns = flag();
    vec(m.carRuns);
  }
};

} // namespace verdant
