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

#include "VerdantConstants.hpp"
#include "VerdantOutput.h"

namespace verdant {

// The bytes go in pages of PART_BYTES: a large plant's block is never one request the heap
// must find room for, and a page fits the gaps the grown axes leave when they are freed
// (wasm's heap never shrinks). The first page grows with the block until it is full.
class BlockWriter {
public:
  static constexpr size_t PAGE_BYTES = PART_BYTES;
  BlockWriter() { reserve<VerdantBlock>(); }

  // count zeroed Ts at the end: their offset (never 0, even for none)
  template <class T>
  uint32_t reserve(size_t count = 1) {
    const size_t offset = (size + 7) / 8 * 8;
    size = offset + count * sizeof(T);
    room();
    return static_cast<uint32_t>(offset);
  }
  template <class T>
  void put(uint32_t offset, const T& value) { write(offset, &value, sizeof(T)); }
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
    if (count) write(offset, data, count * sizeof(T));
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
  // the block, its root the record at root: its pages, the last cut to the block's end
  std::vector<std::vector<uint8_t>> finish(uint32_t root) {
    size = (size + 7) / 8 * 8;
    room();
    const VerdantBlock header{static_cast<uint32_t>(size), root};
    put(0, header);
    pages.back().resize(size - (pages.size() - 1) * PAGE_BYTES);
    pages.back().shrink_to_fit();
    return std::move(pages);
  }

private:
  // zeroed pages to the block's end
  void room() {
    if (pages.empty()) pages.emplace_back();
    if (pages.size() == 1 && pages[0].size() < PAGE_BYTES) {
      if (size <= PAGE_BYTES) {
        if (pages[0].size() < size) pages[0].resize(size, 0);
        return;
      }
      pages[0].resize(PAGE_BYTES, 0);
    }
    while (pages.size() * PAGE_BYTES < size) pages.emplace_back(PAGE_BYTES, 0);
  }
  void write(size_t offset, const void* data, size_t count) {
    const auto* from = static_cast<const uint8_t*>(data);
    while (count) {
      const size_t page = offset / PAGE_BYTES, at = offset % PAGE_BYTES, run = std::min(count, PAGE_BYTES - at);
      std::memcpy(pages[page].data() + at, from, run);
      offset += run;
      from += run;
      count -= run;
    }
  }
  std::vector<std::vector<uint8_t>> pages;
  size_t size = 0;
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
