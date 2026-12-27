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
  void vector(const std::vector<T>& values) {
    static_assert(std::is_trivially_copyable_v<T>);
    u32(static_cast<uint32_t>(values.size()));
    const auto* bytes = reinterpret_cast<const uint8_t*>(values.data());
    out.insert(out.end(), bytes, bytes + values.size() * sizeof(T));
  }
  template <class T>
  void optional(const std::optional<T>& optionalValue) {
    flag(optionalValue.has_value());
    if (optionalValue) raw(*optionalValue);
  }
  // about the bytes mesh writes, so the whole can be made room for at once
  static size_t meshBytes(const MeshBuffer& buffer) {
    auto bytes = [](const auto& values) { return 4 + values.size() * sizeof(values[0]); };
    size_t total = 64 + bytes(buffer.positions) + bytes(buffer.normals) + bytes(buffer.uv) + bytes(buffer.colors) + bytes(buffer.wind) + bytes(buffer.order) + bytes(buffer.occlusion) +
                   bytes(buffer.indices) + bytes(buffer.timelines) + bytes(buffer.origins) + bytes(buffer.cropOffsets) + bytes(buffer.carRuns) + bytes(buffer.attachPoints);
    for (const auto& keys : buffer.colorKeys) total += bytes(keys);
    return total;
  }
  void mesh(const MeshBuffer& buffer) {
    vector(buffer.positions);
    vector(buffer.normals);
    vector(buffer.uv);
    vector(buffer.colors);
    vector(buffer.wind);
    vector(buffer.order);
    vector(buffer.occlusion);
    vector(buffer.indices);
    u32(buffer.count);
    flag(buffer.hasColorKeys);
    u32(static_cast<uint32_t>(buffer.colorKeys.size()));
    for (const auto& k : buffer.colorKeys) vector(k);
    flag(buffer.hasTimelines);
    vector(buffer.timelines);
    flag(buffer.hasOrigins);
    vector(buffer.origins);
    flag(buffer.hasCropOffsets);
    vector(buffer.cropOffsets);
    flag(buffer.hasCarRuns);
    vector(buffer.carRuns);
    flag(buffer.hasAttach);
    vector(buffer.attachPoints);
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
  void vector(std::vector<T>& values) {
    const uint32_t elementCount = count(sizeof(T));
    values.resize(elementCount);
    if (elementCount) std::memcpy(values.data(), cursor, elementCount * sizeof(T));
    cursor += elementCount * sizeof(T);
  }
  template <class T>
  void optional(std::optional<T>& optionalValue) {
    if (flag())
      optionalValue = raw<T>();
    else
      optionalValue.reset();
  }
  void mesh(MeshBuffer& buffer) {
    vector(buffer.positions);
    vector(buffer.normals);
    vector(buffer.uv);
    vector(buffer.colors);
    vector(buffer.wind);
    vector(buffer.order);
    vector(buffer.occlusion);
    vector(buffer.indices);
    buffer.count = u32();
    buffer.hasColorKeys = flag();
    buffer.colorKeys.resize(count(4));
    for (auto& k : buffer.colorKeys) vector(k);
    buffer.hasTimelines = flag();
    vector(buffer.timelines);
    buffer.hasOrigins = flag();
    vector(buffer.origins);
    buffer.hasCropOffsets = flag();
    vector(buffer.cropOffsets);
    buffer.hasCarRuns = flag();
    vector(buffer.carRuns);
    buffer.hasAttach = flag();
    vector(buffer.attachPoints);
  }
};

} // namespace verdant
