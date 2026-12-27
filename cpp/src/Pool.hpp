#pragma once
// Objects of one kind made in large chunks and freed all at once. Wasm's heap never shrinks:
// what a grower makes by the million (nodes, axes, bud azimuths) leaves gaps the size of its
// chunks when freed, room for what packing makes after.
#include <algorithm>
#include <cstddef>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

namespace verdant {

template <class T>
class Pool {
public:
  explicit Pool(size_t perChunk) : perChunk(perChunk) {}
  ~Pool() { clear(); }
  Pool(const Pool&) = delete;
  Pool& operator=(const Pool&) = delete;
  Pool(Pool&&) = delete;
  Pool& operator=(Pool&&) = delete;

  // one object, value-initialised; none moves once made
  T* make() { return std::construct_at(static_cast<T*>(take(1))); }
  // room for count objects side by side, left uninitialised (T trivial)
  T* takeRun(size_t count) {
    static_assert(std::is_trivially_copyable_v<T>);
    return static_cast<T*>(take(count));
  }
  // room for count objects side by side, as their first's place among all the pool holds
  // (a chunk's perChunk places each: count at most perChunk), and an object by its place
  size_t takeRunAt(size_t count) {
    static_assert(std::is_trivially_copyable_v<T>);
    if (chunks.empty() || chunks.back().used + count > chunks.back().capacity) chunks.push_back({std::unique_ptr<std::byte[]>(new std::byte[perChunk * sizeof(T)]), perChunk, 0});
    Chunk& chunk = chunks.back();
    const size_t place = (chunks.size() - 1) * perChunk + chunk.used;
    chunk.used += count;
    return place;
  }
  T* at(size_t place) const { return reinterpret_cast<T*>(chunks[place / perChunk].bytes.get()) + place % perChunk; }
  // each object made with make(), oldest first
  template <class F>
  void forEach(const F& visit) {
    for (const Chunk& chunk : chunks)
      for (size_t i = 0; i < chunk.used; i++) visit(*(reinterpret_cast<T*>(chunk.bytes.get()) + i));
  }
  void clear() {
    if constexpr (!std::is_trivially_destructible_v<T>) forEach([](T& object) { object.~T(); });
    std::vector<Chunk>().swap(chunks);
  }

private:
  struct Chunk {
    std::unique_ptr<std::byte[]> bytes;
    size_t capacity = 0, used = 0;
  };
  void* take(size_t count) {
    if (chunks.empty() || chunks.back().used + count > chunks.back().capacity) {
      const size_t capacity = std::max(perChunk, count);
      chunks.push_back({std::unique_ptr<std::byte[]>(new std::byte[capacity * sizeof(T)]), capacity, 0});
    }
    Chunk& chunk = chunks.back();
    void* place = chunk.bytes.get() + chunk.used * sizeof(T);
    chunk.used += count;
    return place;
  }
  size_t perChunk;
  std::vector<Chunk> chunks;
};

// A list grown one at a time in blocks of 2^16, never moved: a tall tree's steps run to
// millions, and a vector doubling to hold them keeps up to as many again spare
template <class T>
class BlockList {
public:
  void pushBack(const T& value) {
    if ((count >> SHIFT) == blocks.size()) blocks.emplace_back(new T[size_t{1} << SHIFT]);
    blocks[count >> SHIFT][count & MASK] = value;
    count++;
  }
  size_t size() const { return count; }
  bool empty() const { return count == 0; }
  const T& operator[](size_t i) const { return blocks[i >> SHIFT][i & MASK]; }
  T& operator[](size_t i) { return blocks[i >> SHIFT][i & MASK]; }
  const T& back() const { return (*this)[count - 1]; }
  // into a vector of just its size, each block let go once copied (so the two are never both
  // held whole), leaving this empty
  void moveInto(std::vector<T>& out) {
    out.clear();
    out.shrink_to_fit();
    out.reserve(count);
    for (size_t block = 0; block < blocks.size(); block++) {
      const size_t from = block << SHIFT, to = std::min(count, from + (size_t{1} << SHIFT));
      out.insert(out.end(), blocks[block].get(), blocks[block].get() + (to - from));
      blocks[block].reset();
    }
    blocks.clear();
    count = 0;
  }

private:
  static constexpr size_t SHIFT = 16, MASK = (size_t{1} << SHIFT) - 1;
  std::vector<std::unique_ptr<T[]>> blocks;
  size_t count = 0;
};

} // namespace verdant
