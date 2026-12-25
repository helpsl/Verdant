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
  T* make() { return new (take(1)) T(); }
  // room for count objects side by side, left uninitialised (T trivial)
  T* takeRun(size_t count) {
    static_assert(std::is_trivially_copyable_v<T>);
    return static_cast<T*>(take(count));
  }
  // each object made with make(), oldest first
  template <class F>
  void forEach(F&& visit) {
    for (Chunk& chunk : chunks)
      for (size_t i = 0; i < chunk.used; i++) visit(*(reinterpret_cast<T*>(chunk.bytes.get()) + i));
  }
  void clear() {
    if constexpr (!std::is_trivially_destructible_v<T>) forEach([](T& object) { object.~T(); });
    std::vector<Chunk>().swap(chunks);
  }

private:
  struct Chunk {
    std::unique_ptr<std::byte[]> bytes;
    size_t capacity, used;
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

} // namespace verdant
