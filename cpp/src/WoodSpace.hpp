// The wood already grown, as segments in two hashed grids (slender wood in fine cells, thick
// in coarse ones), so a growing tip can find what it is about to run into.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <vector>

#include "Base.hpp"
#include "Pool.hpp"
#include "JsMath.hpp"

namespace verdant {

class WoodSpace {
public:
  // the room kept between two axes, as a share of their radii's sum
  static constexpr double CLEARANCE = 1.25;

  struct Contact {
    Vec3 away;        // from the other axis to this one, unit, across both
    double shortfall; // how far inside the clearance
  };

  // thickestStem: the plant's thickest radius, which sizes the cells
  explicit WoodSpace(double thickestStem) : fineCell(Clamp(thickestStem * 0.5, 0.01, 0.1)), coarseCell(fineCell * COARSE_CELLS), thickFrom(fineCell * 0.5) {}

  void add(const Vec3& start, const Vec3& end, double radius, const void* axis) {
    const auto index = static_cast<uint32_t>(segments.size());
    if (axes.empty() || axes.back() != axis) axes.push_back(axis);
    // (a step's start is most often the step before's end: kept once)
    int32_t startAt = -1;
    if (!segments.empty() && segments.back().axis == axes.size() - 1 && std::memcmp(segments.back().end.data(), start.data(), sizeof start) == 0)
      startAt = static_cast<int32_t>(index - 1);
    else {
      startAt = -2 - static_cast<int32_t>(starts.size());
      starts.push_back(start);
    }
    segments.push_back({end, radius, static_cast<uint32_t>(axes.size() - 1), startAt});
    Grid& grid = radius >= thickFrom ? coarse : fine;
    const double cell = radius >= thickFrom ? coarseCell : fineCell, reach = radius * CLEARANCE;
    forCells(start, end, reach, cell, [&](uint64_t key) { grid.put(key, index); });
  }

  // The deepest contact of a step start..end of radius `radius` with another axis's wood.
  // grownLength: this axis's length so far; wood within twice the clearance of it is where
  // the axis came from (its parent, the others of its whorl) and is let be.
  std::optional<Contact> contact(const Vec3& start, const Vec3& end, double radius, const void* axis, double grownLength) const {
    std::optional<Contact> deepest;
    auto look = [&](const Grid& grid, double cell) {
      forCells(start, end, radius * CLEARANCE, cell, [&](uint64_t key) {
        for (int32_t entry = grid.first(key); entry >= 0; entry = grid.entries[static_cast<size_t>(entry)].next) {
          const Segment& other = segments[grid.entries[static_cast<size_t>(entry)].segment];
          if (axes[other.axis] == axis) continue;
          const double room = (radius + other.radius) * CLEARANCE;
          if (grownLength < 2 * room) continue;
          const Vec3 gap = gapBetween(start, end, startOf(other), other.end);
          const double distance = vector3::Len(gap);
          if (distance >= room || distance < 1e-9) continue;
          if (!deepest || room - distance > deepest->shortfall) deepest = Contact{vector3::Scale(gap, 1 / distance), room - distance};
        }
      });
    };
    if (radius < thickFrom) look(fine, fineCell);
    look(coarse, coarseCell);
    return deepest;
  }

  // A flattened axis (a pad, a cladode) fills its width: as round strands of its half
  // thickness side by side along `across` (unit, over the axis), out to its half width.
  struct Section {
    Vec3 across;
    double halfWidth, halfThickness;
    int strands() const { return halfWidth > halfThickness * 1.2 ? static_cast<int>(js::Min(MAX_STRANDS, 1 + js::Ceil((halfWidth - halfThickness) / halfThickness))) : 1; }
    // (strand `index` of `count`: its place across, from one edge to the other)
    Vec3 offset(int index, int count) const { return count > 1 ? vector3::Scale(across, (halfWidth - halfThickness) * (2.0 * index / (count - 1) - 1)) : Vec3{0, 0, 0}; }
  };
  void add(const Vec3& start, const Vec3& end, const Section& section, const void* axis) {
    const int count = section.strands();
    for (int index = 0; index < count; index++) {
      const Vec3 offset = section.offset(index, count);
      add(vector3::Add(start, offset), vector3::Add(end, offset), section.halfThickness, axis);
    }
  }
  std::optional<Contact> contact(const Vec3& start, const Vec3& end, const Section& section, const void* axis, double grownLength) const {
    std::optional<Contact> deepest;
    const int count = section.strands();
    for (int index = 0; index < count; index++) {
      const Vec3 offset = section.offset(index, count);
      const std::optional<Contact> found = contact(vector3::Add(start, offset), vector3::Add(end, offset), section.halfThickness, axis, grownLength);
      if (found && (!deepest || found->shortfall > deepest->shortfall)) deepest = found;
    }
    return deepest;
  }

private:
  static constexpr double COARSE_CELLS = 6, MAX_STRANDS = 9;
  // (40 bytes, not 64: a tall tree's steps run to millions)
  struct Segment {
    Vec3 end;
    double radius;
    uint32_t axis;   // in axes
    int32_t startAt; // the segment whose end is this one's start, or -2 - its place in starts
  };
  const Vec3& startOf(const Segment& segment) const {
    return segment.startAt >= 0 ? segments[static_cast<size_t>(segment.startAt)].end : starts[static_cast<size_t>(-2 - segment.startAt)];
  }
  // cells to their segments: an open-addressed table of each cell's newest entry, the entries chained
  struct Grid {
    struct Entry {
      uint32_t segment;
      int32_t next;
    };
    struct Slot {
      uint64_t key = 0;
      int32_t head = -1;
    };
    std::vector<Slot> slots = std::vector<Slot>(INITIAL_SLOTS);
    BlockList<Entry> entries;
    size_t used = 0;

    size_t slotOf(uint64_t key) const {
      size_t slot = static_cast<size_t>((key * 0x9e3779b97f4a7c15ull) >> 32) & (slots.size() - 1);
      while (slots[slot].head >= 0 && slots[slot].key != key) slot = (slot + 1) & (slots.size() - 1);
      return slot;
    }
    int32_t first(uint64_t key) const { return slots[slotOf(key)].head; }
    void put(uint64_t key, uint32_t segment) {
      if (2 * (used + 1) > slots.size()) {
        std::vector<Slot> old(2 * slots.size());
        old.swap(slots);
        for (const Slot& slot : old)
          if (slot.head >= 0) slots[slotOf(slot.key)] = slot;
      }
      Slot& slot = slots[slotOf(key)];
      if (slot.head < 0) used++;
      entries.push_back({segment, slot.head});
      slot = {key, static_cast<int32_t>(entries.size() - 1)};
    }
  };
  static constexpr size_t INITIAL_SLOTS = 1024;

  // from the nearest point of c..d to the nearest of a..b
  static Vec3 gapBetween(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
    const Vec3 first = vector3::Sub(b, a), second = vector3::Sub(d, c), between = vector3::Sub(a, c);
    const double firstSquared = vector3::Dot(first, first), secondSquared = vector3::Dot(second, second), along = vector3::Dot(second, between);
    const double across = vector3::Dot(first, between), both = vector3::Dot(first, second), denominator = firstSquared * secondSquared - both * both;
    double s = denominator > 1e-12 ? Clamp((both * along - across * secondSquared) / denominator, 0, 1) : 0;
    double t = secondSquared > 1e-12 ? (both * s + along) / secondSquared : 0;
    if (t < 0) {
      t = 0;
      s = firstSquared > 1e-12 ? Clamp(-across / firstSquared, 0, 1) : 0;
    } else if (t > 1) {
      t = 1;
      s = firstSquared > 1e-12 ? Clamp((both - across) / firstSquared, 0, 1) : 0;
    }
    return vector3::Sub(vector3::AddScaled(a, first, s), vector3::AddScaled(c, second, t));
  }

  template <typename F>
  static void forCells(const Vec3& start, const Vec3& end, double reach, double cell, const F& visit) {
    int low[3], high[3];
    for (size_t axis = 0; axis < 3; axis++) {
      low[axis] = static_cast<int>(js::Floor((js::Min(start[axis], end[axis]) - reach) / cell));
      high[axis] = static_cast<int>(js::Floor((js::Max(start[axis], end[axis]) + reach) / cell));
    }
    for (int x = low[0]; x <= high[0]; x++)
      for (int y = low[1]; y <= high[1]; y++)
        for (int z = low[2]; z <= high[2]; z++)
          visit((static_cast<uint64_t>(static_cast<uint32_t>(x) & 0x1fffffu) << 42) | (static_cast<uint64_t>(static_cast<uint32_t>(y) & 0x1fffffu) << 21) | (static_cast<uint32_t>(z) & 0x1fffffu));
  }

  double fineCell, coarseCell, thickFrom;
  BlockList<Segment> segments;
  BlockList<Vec3> starts;
  BlockList<const void*> axes; // each run of segments' axis, in the order added
  Grid fine, coarse;
};

} // namespace verdant
