// The bytes of cluster pools (ClusterPool.cpp) and recorded organ sets (Form.cpp). Plain
// little-endian copies, read only by the same build; each blob starts with a magic and a
// format number.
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
  void raw(const T& value) {
    static_assert(std::is_trivially_copyable_v<T>);
    const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
  }
  void u32(uint32_t value) { raw(value); }
  void f64(double value) { raw(value); }
  void flag(bool value) { out.push_back(value ? 1 : 0); }
  template <class T>
  void vec(const std::vector<T>& values) {
    static_assert(std::is_trivially_copyable_v<T>);
    u32(static_cast<uint32_t>(values.size()));
    const auto* bytes = reinterpret_cast<const uint8_t*>(values.data());
    out.insert(out.end(), bytes, bytes + values.size() * sizeof(T));
  }
  template <class T>
  void opt(const std::optional<T>& optionalValue) {
    flag(optionalValue.has_value());
    if (optionalValue) raw(*optionalValue);
  }
  void mesh(const MeshBuf& buffer) {
    vec(buffer.pos);
    vec(buffer.norm);
    vec(buffer.uv);
    vec(buffer.col);
    vec(buffer.wind);
    vec(buffer.order);
    vec(buffer.occlusion);
    vec(buffer.idx);
    u32(buffer.count);
    flag(buffer.hasColK);
    u32(static_cast<uint32_t>(buffer.colK.size()));
    for (const auto& k : buffer.colK) vec(k);
    flag(buffer.hasTimelines);
    vec(buffer.timelines);
    flag(buffer.hasOrigins);
    vec(buffer.origins);
    flag(buffer.hasCropOffsets);
    vec(buffer.cropOffsets);
    flag(buffer.hasCarRuns);
    vec(buffer.carRuns);
  }
};

struct ByteReader {
  const uint8_t* cursor{};
  const uint8_t* end{};
  bool valid = true;
  template <class T>
  T raw() {
    static_assert(std::is_trivially_copyable_v<T>);
    T value{};
    if (size_t(end - cursor) < sizeof(T)) {
      valid = false;
      return value;
    }
    std::memcpy(&value, cursor, sizeof(T));
    cursor += sizeof(T);
    return value;
  }
  template <class T>
  void raw(T& value) { value = raw<T>(); }
  uint32_t u32() { return raw<uint32_t>(); }
  double f64() { return raw<double>(); }
  bool flag() { return raw<uint8_t>() != 0; }
  // a count no larger than the bytes left can hold at `each` bytes apiece
  uint32_t count(size_t each) {
    const uint32_t elementCount = u32();
    if (!valid || (each && size_t(end - cursor) / each < elementCount)) {
      valid = false;
      return 0;
    }
    return elementCount;
  }
  template <class T>
  void vec(std::vector<T>& values) {
    const uint32_t elementCount = count(sizeof(T));
    values.resize(elementCount);
    if (elementCount) std::memcpy(values.data(), cursor, elementCount * sizeof(T));
    cursor += elementCount * sizeof(T);
  }
  template <class T>
  void opt(std::optional<T>& optionalValue) {
    if (flag())
      optionalValue = raw<T>();
    else
      optionalValue.reset();
  }
  void mesh(MeshBuf& buffer) {
    vec(buffer.pos);
    vec(buffer.norm);
    vec(buffer.uv);
    vec(buffer.col);
    vec(buffer.wind);
    vec(buffer.order);
    vec(buffer.occlusion);
    vec(buffer.idx);
    buffer.count = u32();
    buffer.hasColK = flag();
    buffer.colK.resize(count(4));
    for (auto& k : buffer.colK) vec(k);
    buffer.hasTimelines = flag();
    vec(buffer.timelines);
    buffer.hasOrigins = flag();
    vec(buffer.origins);
    buffer.hasCropOffsets = flag();
    vec(buffer.cropOffsets);
    buffer.hasCarRuns = flag();
    vec(buffer.carRuns);
  }
};

} // namespace verdant
