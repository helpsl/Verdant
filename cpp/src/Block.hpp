// A block (api/PlantOutput.vdef) as the library writes it: records and what they hold
// appended in turn, each at a multiple of 8 bytes, every reference an offset from the block's
// start. A record's value is filled in first (its lists, strings and offsets written as it
// goes), then added or put into a place reserved for it.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

#include "VerdantOutput.h"

namespace verdant {

class BlockWriter {
public:
  BlockWriter() : bytes(sizeof(VerdantBlock), 0) {}

  // count zeroed Ts at the end: their offset (never 0, even for none)
  template <class T>
  uint32_t reserve(size_t count = 1) {
    const size_t offset = (bytes.size() + 7) / 8 * 8, end = offset + count * sizeof(T);
    if (end > bytes.capacity()) bytes.reserve(end + end / 8); // past what expect made room for: grow by an eighth, not double
    bytes.resize(end, 0);
    return static_cast<uint32_t>(offset);
  }
  // room for about this many more bytes, so the lists that follow are written without regrowing
  void expect(size_t moreBytes) { bytes.reserve(bytes.size() + moreBytes + moreBytes / 16); }
  template <class T>
  void put(uint32_t offset, const T& value) { std::memcpy(bytes.data() + offset, &value, sizeof(T)); }
  // the i-th of the Ts reserved at offset
  template <class T>
  void putAt(uint32_t offset, size_t i, const T& value) { put(static_cast<uint32_t>(offset + i * sizeof(T)), value); }
  template <class T>
  uint32_t add(const T& value) {
    const uint32_t offset = reserve<T>();
    put(offset, value);
    return offset;
  }
  template <class T>
  VerdantList list(const T* data, size_t count) {
    const uint32_t offset = reserve<T>(count);
    if (count) std::memcpy(bytes.data() + offset, data, count * sizeof(T));
    return {offset, static_cast<uint32_t>(count)};
  }
  template <class T>
  VerdantList list(const std::vector<T>& values) { return list(values.data(), values.size()); }
  template <class T, size_t N>
  VerdantList list(const std::array<T, N>& values) { return list(values.data(), N); }
  // doubles as f32[]
  VerdantList floats(const std::vector<double>& values) {
    const std::vector<float> narrow(values.begin(), values.end());
    return list(narrow);
  }
  // count records to fill with putAt
  template <class T>
  VerdantList records(size_t count) { return {reserve<T>(count), static_cast<uint32_t>(count)}; }
  VerdantString string(std::string_view text) {
    const VerdantList data = list(text.data(), text.size());
    return {data.offset, data.count};
  }
  // 16-bit where every index fits
  VerdantIndex index(const std::vector<uint32_t>& indices, bool narrow) {
    if (!narrow) {
      const VerdantList data = list(indices);
      return {data.offset, data.count, 4};
    }
    const std::vector<uint16_t> narrowed(indices.begin(), indices.end());
    const VerdantList data = list(narrowed);
    return {data.offset, data.count, 2};
  }
  // the block, its root the record at root
  std::vector<uint8_t> finish(uint32_t root) {
    bytes.resize((bytes.size() + 7) / 8 * 8, 0);
    const VerdantBlock header{static_cast<uint32_t>(bytes.size()), root};
    put(0, header);
    return std::move(bytes);
  }

private:
  std::vector<uint8_t> bytes;
};

// a fixed array's values from any range of at least N
template <class T, size_t N, class Source>
void Fill(T (&to)[N], const Source& from) { // NOLINT(cppcoreguidelines-avoid-c-arrays): the generated structs' fixed arrays
  std::copy_n(std::begin(from), N, to);
}
template <class T, size_t N>
void Fill(T (&to)[N], std::initializer_list<double> from) { // NOLINT(cppcoreguidelines-avoid-c-arrays): the generated structs' fixed arrays
  std::copy_n(from.begin(), N, to);
}

} // namespace verdant
