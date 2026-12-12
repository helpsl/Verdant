#include "Layout.hpp"

#include <algorithm>
#include <map>
#include <stdexcept>

namespace verdant::gen {

Layouts::Layouts(const Definition& definition) : definition(definition) {
  for (const Record& record : definition.records) layout(record);
}

const RecordLayout& Layouts::of(const std::string& record) const { return layouts.at(record); }

uint32_t Layouts::enumSize(const Enum& declared) const {
  if (declared.numeric()) {
    static const std::map<std::string, uint32_t> SIZES{{"u8", 1}, {"u16", 2}, {"u32", 4}, {"i32", 4}};
    return SIZES.at(declared.storage);
  }
  return declared.members.size() <= 256 ? 1 : 2;
}

bool Layouts::OptionalInPlace(const TypeRef& element) {
  return element.kind == TypeRef::Kind::List || element.kind == TypeRef::Kind::String || element.kind == TypeRef::Kind::Index || element.kind == TypeRef::Kind::Union;
}

Slot Layouts::slot(const TypeRef& type) const {
  using Kind = TypeRef::Kind;
  switch (type.kind) {
  case Kind::Json:
  case Kind::Bytes:
    throw std::logic_error("a function's type in a record");
  case Kind::Scalar: {
    static const std::map<std::string, uint32_t> SIZES{{"u8", 1}, {"i8", 1}, {"bool", 1}, {"u16", 2}, {"i16", 2}, {"u32", 4}, {"i32", 4}, {"f32", 4}, {"u64", 8}, {"f64", 8}};
    const uint32_t size = SIZES.at(type.name);
    return {size, size};
  }
  case Kind::Hash:
    return {8, 8};
  case Kind::String:
  case Kind::List:
  case Kind::Union:
    return {8, 4};
  case Kind::Index:
    return {12, 4};
  case Kind::Enum: {
    const uint32_t size = enumSize(*definition.findEnum(type.name));
    return {size, size};
  }
  case Kind::Record:
    return of(type.name).slot;
  case Kind::Literal:
    return {0, 1};
  case Kind::Fixed: {
    const Slot element = slot(*type.element);
    return {element.size * type.length, element.align};
  }
  case Kind::Optional:
    return OptionalInPlace(*type.element) ? slot(*type.element) : Slot{4, 4};
  }
  return {};
}

const RecordLayout& Layouts::layout(const Record& record) {
  if (const auto found = layouts.find(record.name); found != layouts.end()) return found->second;
  if (std::ranges::find(visiting, record.name) != visiting.end()) throw DefinitionError(definition.sourceName + ": record " + record.name + " holds itself inline (make it T? or T[])");
  visiting.push_back(record.name);
  // the records it holds inline first
  const auto inlineRecords = [&](const TypeRef& type, const auto& self) -> void {
    if (type.kind == TypeRef::Kind::Record) layout(*definition.findRecord(type.name));
    if (type.kind == TypeRef::Kind::Fixed) self(*type.element, self);
  };
  for (const RecordField& field : record.fields) inlineRecords(field.type, inlineRecords);
  visiting.pop_back();
  RecordLayout result{&record, {}, 0, {}};
  uint32_t offset = 0, align = 1;
  for (const RecordField& field : record.fields) {
    const Slot fieldSlot = slot(field.type);
    const uint32_t aligned = (offset + fieldSlot.align - 1) / fieldSlot.align * fieldSlot.align;
    result.fields.push_back({&field, aligned, fieldSlot, aligned - offset});
    offset = aligned + fieldSlot.size;
    align = std::max(align, fieldSlot.align);
  }
  const uint32_t size = std::max<uint32_t>(1, (offset + align - 1) / align * align);
  result.tailPadding = size - offset;
  result.slot = {size, align};
  return layouts.emplace(record.name, result).first->second;
}

} // namespace verdant::gen
