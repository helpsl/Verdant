// How a definition's records lie in a block: each field's offset, each record's size, with
// the padding between them written out so every compiler lays the C structs out alike.
//
// A block starts with its header (VerdantBlock: its size in bytes, then its root record's
// offset) and every offset in it counts from the block's start, so 0 is never data: an
// offset of 0 means absent. What a field holds in place:
//
//   u8 .. f64, bool (1 byte), hash64 (8)       the value
//   enum                                       its value's number (u8; u16 past 256 members)
//   record                                     the record, inline
//   T[N]                                       N of T, inline
//   T[], string, index                         an offset and a count (index: and its width, 2 or 4)
//   union                                      its record's tag (the variant's place in the
//                                              union) and offset
//   T? of those four                           the same, offset 0: absent
//   T? of anything else                        the offset of a T
//   "literal"                                  nothing
//
// A list's elements lie one after another, each at the element's size.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Definition.hpp"

namespace verdant::gen {

struct Slot {
  uint32_t size = 0, align = 1;
};

struct FieldLayout {
  const RecordField* field;
  uint32_t offset;
  Slot slot;
  uint32_t paddingBefore; // bytes of padding between it and the field before
};

struct RecordLayout {
  const Record* record;
  std::vector<FieldLayout> fields;
  uint32_t tailPadding = 0;
  Slot slot;
};

class Layouts {
public:
  explicit Layouts(const Definition& definition);
  [[nodiscard]] const RecordLayout& of(const std::string& record) const;
  [[nodiscard]] Slot slot(const TypeRef& type) const;
  // An enum's stored width: 1 or 2 bytes
  [[nodiscard]] uint32_t enumSize(const Enum& declared) const;
  // T? held as T itself (its offset 0: absent), not as an offset to a T
  [[nodiscard]] static bool OptionalInPlace(const TypeRef& element);

private:
  const Definition& definition;
  std::map<std::string, RecordLayout> layouts;
  std::vector<std::string> visiting; // the records being laid out, to catch one inside itself
  const RecordLayout& layout(const Record& record);
};

} // namespace verdant::gen
