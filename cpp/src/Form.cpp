// A recorded organ set as bytes (a RecordedOrganSet's form): everything EvalOrganSet,
// OrganBase, OrganLight and PlaceInCrown read, so the page can hand it back to the module
// (VerdantFormLoad) and evaluate it at any age. Read only by the same build.
#include "ByteStream.hpp"
#include "OrganSet.hpp"
#include "Pack.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace verdant {

namespace {

constexpr uint32_t FORM_MAGIC = 0x6d726f66; // 'form'
constexpr uint32_t FORM_FORMAT = 5;

// Structs with padding are written field by field: a raw copy would carry the padding's
// bytes, which differ build to build, and the form's bytes must depend on the plant alone.

template <class T>
void SerializeVectors(ByteWriter& writer, const std::vector<std::vector<T>>& vectors) {
  writer.u32(static_cast<uint32_t>(vectors.size()));
  for (const auto& values : vectors) writer.vector(values);
}
template <class T>
void SerializeVectors(ByteReader& reader, std::vector<std::vector<T>>& vectors) {
  vectors.resize(reader.count(4));
  for (auto& values : vectors) reader.vector(values);
}

// Writer and reader behind one interface, so each Serialize* lists its fields once, in one
// order.
struct FormWriter {
  ByteWriter& writer;
  template <class T>
  void raw(const T& value) { writer.raw(value); }
  template <class T>
  void vec(const std::vector<T>& values) { writer.vector(values); }
  template <class T>
  void opt(const std::optional<T>& optionalValue) { writer.optional(optionalValue); }
  void flag(const bool& value) { writer.flag(value); }
  // an optional of a padded struct: its flag, then its fields
  template <class T, class F>
  void optBy(const std::optional<T>& optionalValue, F each) {
    writer.flag(optionalValue.has_value());
    if (optionalValue) each(*optionalValue);
  }
};
struct FormReader {
  ByteReader& reader;
  template <class T>
  void raw(T& value) { reader.raw(value); }
  template <class T>
  void vec(std::vector<T>& values) { reader.vector(values); }
  template <class T>
  void opt(std::optional<T>& optionalValue) { reader.optional(optionalValue); }
  void flag(bool& value) { value = reader.flag(); }
  template <class T, class F>
  void optBy(std::optional<T>& optionalValue, F each) {
    if (reader.flag()) {
      optionalValue.emplace();
      each(*optionalValue);
    } else
      optionalValue.reset();
  }
};

template <class IO, class C>
void SerializeCol(IO& io, C& color) {
  io.raw(color.values);
  io.raw(color.count);
}
template <class IO, class S>
void SerializeSheath(IO& io, S& sheath) {
  io.raw(sheath.length);
  io.raw(sheath.radiusScale);
  SerializeCol(io, sheath.color);
}
template <class IO, class KeyType>
void SerializeOrganKey(IO& io, KeyType& k) {
  io.raw(k.tag.kind);
  io.raw(k.tag.count);
  io.flag(k.tag.spur);
  io.raw(k.tag.values);
  io.raw(k.placeIndex);
}
template <class IO, class C>
void SerializeCap(IO& io, C& cap) {
  io.raw(cap.start);
  io.raw(cap.end);
  io.raw(cap.radius);
  io.raw(cap.kind);
  io.raw(cap.length);
  io.raw(cap.axis);
  io.flag(cap.hasDraw);
  io.raw(cap.draw0);
  io.raw(cap.draw1);
}

// Each field's packed value (and a string's Str, which has no padding), through the
// parameters' own getter and setter, then the values derived per order.
void SerializeParams(FormWriter& io, const Params& params) {
  io.writer.u32(static_cast<uint32_t>(PARAMS_FIELD_COUNT));
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
    const Str* stringValue = nullptr;
    const double value = GetParam(params, i, &stringValue);
    io.writer.f64(value);
    io.writer.flag(stringValue != nullptr);
    if (stringValue) io.writer.raw(*stringValue);
  }
  io.writer.flag(params.leafyWhenYoung);
}
void SerializeParams(FormReader& io, Params& params) {
  if (io.reader.u32() != static_cast<uint32_t>(PARAMS_FIELD_COUNT)) {
    io.reader.valid = false;
    return;
  }
  for (int i = 0; i < PARAMS_FIELD_COUNT && io.reader.valid; i++) {
    const double value = io.reader.f64();
    Str stringValue;
    const bool hasString = io.reader.flag();
    if (hasString) stringValue = io.reader.raw<Str>();
    if (io.reader.valid && !SetParam(params, i, value, hasString ? &stringValue : nullptr)) io.reader.valid = false;
  }
  params.leafyWhenYoung = io.reader.flag();
}

template <class IO, class OrganType>
void SerializeOrgan(IO& io, OrganType& organ) {
  io.raw(organ.base);
  io.raw(organ.direction);
  io.raw(organ.side);
  io.raw(organ.length);
  io.raw(organ.aspect);
  io.raw(organ.arch);
  io.raw(organ.camber);
  io.raw(organ.ruffle);
  io.raw(organ.petioleRatio);
  io.raw(organ.wind);
  io.raw(organ.order);
  io.raw(organ.tint);
  SerializeCol(io, organ.color);
  io.raw(organ.light);
  io.raw(organ.phase);
  io.opt(organ.timeline);
  io.flag(organ.hasDraws);
  io.vec(organ.draws);
  io.opt(organ.crown);
  io.optBy(organ.sheath, [&](auto& sheath) { SerializeSheath(io, sheath); });
  io.opt(organ.life);
  io.raw(organ.radialOffset);
  io.flag(organ.hasRadiusKeys);
  io.flag(organ.hasLightKeys);
  io.flag(organ.hasBend);
  io.vec(organ.radiusKeys);
  io.vec(organ.lightKeys);
  io.vec(organ.bend);
  io.raw(organ.furl);
  io.raw(organ.wilt);
  io.raw(organ.leafAge);
  io.raw(organ.position);
  io.raw(organ.radial);
  io.raw(organ.coils);
  io.raw(organ.fullRun);
  io.raw(organ.radius);
  io.raw(organ.occlusion);
  io.vec(organ.layout);
  io.optBy(organ.stalk, [&](auto& shape) {
    io.raw(shape.start);
    io.raw(shape.control);
    io.raw(shape.end);
    io.raw(shape.startRadius);
    io.raw(shape.endRadius);
    io.raw(shape.segments);
    io.opt(shape.anchor);
    io.opt(shape.origin);
  });
  io.raw(organ.car);
  io.raw(organ.attachPoint);
  io.optBy(organ.key, [&](auto& k) { SerializeOrganKey(io, k); });
}

template <class IO, class S>
void SerializeScene(IO& io, S& scene) {
  io.raw(scene.gravityScale);
  io.raw(scene.gravityDirection);
  io.raw(scene.upAxis);
  io.raw(scene.waterY);
  io.raw(scene.floor);
}

template <class IO, class A>
void SerializeAnchor(IO& io, A& anchor) {
  io.vec(anchor.times);
  io.vec(anchor.radius);
  io.vec(anchor.occlusion);
  io.vec(anchor.position);
  io.vec(anchor.direction);
  io.vec(anchor.normal);
  io.vec(anchor.wind);
  io.raw(anchor.tipRadius);
  io.raw(anchor.upTo);
}

template <class IO, class L>
void SerializeLightHead(IO& io, L& lightKeys) {
  io.raw(lightKeys.fieldExtent);
  io.raw(lightKeys.cellsPerSide);
  io.raw(lightKeys.extinction);
  io.raw(lightKeys.sunDirection);
  io.vec(lightKeys.sky);
  io.vec(lightKeys.samples);
  io.raw(lightKeys.skyFraction);
  io.raw(lightKeys.end);
  io.raw(lightKeys.last);
  io.vec(lightKeys.intervals);
}

template <class IO, class OrganSetType>
void SerializeHead(IO& io, OrganSetType& organSet) {
  io.raw(organSet.kind);
  io.raw(organSet.years);
  io.raw(organSet.age);
  io.flag(organSet.gpu);
  io.flag(organSet.axis);
  io.raw(organSet.rows);
  io.raw(organSet.columns);
  SerializeParams(io, organSet.blade);
  io.raw(organSet.derived.peakPow);
  io.raw(organSet.derived.vFoldAngle);
  SerializeCol(io, organSet.derived.variegationColor);
  SerializeCol(io, organSet.derived.abaxialColor);
  SerializeCol(io, organSet.derived.stipeColor);
  io.raw(organSet.initialCoil);
  io.raw(organSet.coilRows);
  SerializeScene(io, organSet.scene);
  io.flag(organSet.hasLightKeyTimes);
  io.vec(organSet.lightKeyTimes);
  io.vec(organSet.rate);
  io.vec(organSet.layout);
}

} // namespace

void WriteOrganSet(const OrganSet& organSet, std::vector<uint8_t>& out) {
  ByteWriter writer{out};
  FormWriter io{writer};
  writer.u32(FORM_MAGIC);
  writer.u32(FORM_FORMAT);
  SerializeHead(io, organSet);
  const auto& support = organSet.scene.support;
  writer.flag(support.has_value());
  if (support) {
    writer.raw(support->mode);
    writer.u32(static_cast<uint32_t>(support->caps.size()));
    for (const Support::Cap& cap : support->caps) SerializeCap(io, cap);
    writer.optional(support->wall);
    writer.optional(support->pod);
    if (support->mode == SupportKind::Given) writer.vector(support->boxes);
  }
  writer.flag(organSet.anchor.has_value());
  if (organSet.anchor) SerializeAnchor(io, *organSet.anchor);
  writer.flag(organSet.light != nullptr);
  if (organSet.light) {
    SerializeLightHead(io, *organSet.light);
    SerializeVectors(writer, organSet.light->snaps);
  }
  writer.mesh(organSet.mesh);
  writer.u32(static_cast<uint32_t>(organSet.organs.size()));
  for (const Organ& organ : organSet.organs) SerializeOrgan(io, organ);
}

bool ReadOrganSet(std::span<const uint8_t> bytes, LoadedForm& form) {
  ByteReader reader{bytes.data(), bytes.data() + bytes.size()};
  FormReader io{reader};
  if (reader.u32() != FORM_MAGIC || reader.u32() != FORM_FORMAT) return false;
  OrganSet& organSet = form.organSet;
  SerializeHead(io, organSet);
  if (static_cast<uint8_t>(organSet.kind) > static_cast<uint8_t>(OrganKind::Stalk)) return false;
  if (reader.flag()) {
    Support support;
    reader.raw(support.mode);
    support.caps.resize(reader.count(1));
    for (Support::Cap& cap : support.caps) SerializeCap(io, cap);
    reader.optional(support.wall);
    reader.optional(support.pod);
    if (support.mode == SupportKind::Given) reader.vector(support.boxes);
    organSet.scene.support = std::move(support);
  }
  if (reader.flag()) {
    organSet.anchor.emplace();
    SerializeAnchor(io, *organSet.anchor);
  }
  if (reader.flag()) {
    form.light.emplace();
    SerializeLightHead(io, *form.light);
    SerializeVectors(reader, form.light->snaps);
  }
  reader.mesh(organSet.mesh);
  organSet.organs.resize(reader.count(64));
  for (Organ& organ : organSet.organs) SerializeOrgan(io, organ);
  if (!reader.valid || reader.cursor != reader.end) return false;
  organSet.light = form.light ? &*form.light : nullptr;
  // the light field's snapshot and interval indices must stay inside it
  if (form.light) {
    const LightKeys& lightKeys = *form.light;
    const int snapshotCount = static_cast<int>(lightKeys.snaps.size());
    if (lightKeys.last < 0 || (snapshotCount && lightKeys.last >= snapshotCount) || lightKeys.cellsPerSide < 1) return false;
    for (const auto& interval : lightKeys.intervals)
      if (interval.fromSnapshot < 0 || interval.toSnapshot < 0 || interval.fromSnapshot >= snapshotCount || interval.toSnapshot >= snapshotCount) return false;
  }
  return true;
}

} // namespace verdant
