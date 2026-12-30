// See car_check.h. The offsets are the garage car's (docs/known-data.md); the
// ranges are the sizes of the tables and archive blocks the game indexes
// (src/car_specs, src/car_makers, src/car_models, src/car_physics,
// src/accessories), wide enough for every car its own data and menus make.

#include "multiplayer/car_check.h"

#include <cstring>
#include <format>

namespace multiplayer {

namespace {

struct Range {
  uint16_t offset;
  int32_t min, max;
  const char* what;
};

constexpr Range kHalves[] = {
    // -2 the owner's own color, else one of the spec's 13 paints.
    {0, -2, 12, "paint"},
    {2, -2, 12, "second paint"},
    {4, -2, 12, "body class"},
    {6, 0, 1, "paint kind"},
    {8, 0, 360, "hue"},
};

constexpr Range kBytes[] = {
    {1568, 0, 2, "plate position"},
    {1569, 0, 68, "plate region"},
    {1573, 0, 37, "plate letter"},
    {1574, 0, 37, "plate letter"},
    {1575, 0, 37, "plate letter"},
    {1576, 0, 37, "plate letter"},
    {1577, 0, 37, "plate letter"},
    {1578, 0, 37, "plate letter"},
    {1579, 0, 37, "plate letter"},
    {1580, 0, 1, "model flag"},
};

constexpr Range kWords[] = {
    {1648, 0, 3, "class"},
    {1652, 0, 1, "turbo"},
    {1656, 0, 9, "engine stage"},
    {1660, 0, 1, "turbo"},
    {1664, 0, 6, "power part"},
    {1668, 0, 4, "cooling"},
    {1672, 0, 6, "power part"},
    {1676, 0, 6, "nitrous"},
    {1680, 0, 6, "drivetrain part"},
    {1684, 0, 6, "drivetrain part"},
    {1688, 0, 6, "drivetrain part"},
    {1692, 0, 6, "brake calipers"},
    {1696, 0, 6, "brakes"},
    {1700, 0, 2, "LSD"},
    {1704, 0, 3, "LSD"},
    {1708, 0, 6, "body level"},
    // The spec has 21 tires a side, five grades a type; the grip tables stop
    // at type 3.
    {1712, 0, 3, "front tire type"},
    {1716, 0, 4, "front tire grade"},
    {1720, 0, 3, "rear tire type"},
    {1724, 0, 4, "rear tire grade"},
    {1732, 0, 4, "front inch up"},
    {1740, 0, 4, "rear inch up"},
    // The parts' files are at fixed places in each car's archive block.
    {1744, 0, 12, "front bumper"},
    {1748, 0, 12, "side skirts"},
    {1752, 0, 12, "rear bumper"},
    {1756, -1, 12, "wing"},
    {1760, 0, 7, "bonnet"},
    {1764, 0, 2, "bonnet color"},
    {1768, 0, 11, "mirrors"},
    {1772, 0, 3, "headlights"},
    {1776, 0, 3, "tail lights"},
    {1780, 0, 5, "fenders"},
    {1784, 0, 2, "aero kit"},
    {1792, 0, 1, "doors"},
    {1796, 0, 5, "horn"},
    {1800, 0, 4, "seats"},
    {1804, 0, 3, "seat color"},
    {1808, 0, 3, "steering wheel"},
    {1812, 0, 5, "interior color"},
    {1816, 0, 3, "accessory"},
    {1820, 0, 5, "accessory color"},
};

// The cars with aero kits: the kit table has a row for each of these only.
constexpr uint32_t kCarsWithKits = 23;

class Reader {
 public:
  explicit Reader(const CarBytes& car) : car_(car) {}
  uint32_t Word(uint32_t at) const {
    return uint32_t(car_[at]) << 24 | uint32_t(car_[at + 1]) << 16 |
           uint32_t(car_[at + 2]) << 8 | car_[at + 3];
  }
  int32_t Signed(uint32_t at) const { return int32_t(Word(at)); }
  int32_t Half(uint32_t at) const { return int16_t(uint16_t(car_[at] << 8 | car_[at + 1])); }
  int32_t Byte(uint32_t at) const { return int8_t(car_[at]); }
  float Float(uint32_t at) const {
    const uint32_t bits = Word(at);
    float value;
    std::memcpy(&value, &bits, 4);
    return value;
  }

 private:
  const CarBytes& car_;
};

std::string Out(const char* what, uint32_t at, int64_t value) {
  return std::format("{} {} at +{}", what, value, at);
}

// False for NaN too.
bool Within(float value, float min, float max) {
  return value >= min && value <= max;
}

// A sticker or vinyl's 32 bytes. The rasterizer walks every row it covers
// and loads its image by number from `images` that exist.
std::string DecalTrouble(const Reader& r, uint32_t at, int32_t images) {
  const int32_t image = r.Signed(at + 24);
  if (image < -1 || image >= images) {
    return Out("decal image", at + 24, image);
  }
  if (r.Word(at + 28) > 1) {
    return Out("decal mirroring", at + 28, r.Signed(at + 28));
  }
  // The editors keep the scale within 0.1 to 2. With no image the placement is
  // anything (some of the game's own rivals have 0 or -30).
  const float min = image < 0 ? -4096.0f : 0.05f, max = image < 0 ? 4096.0f : 4.0f;
  const bool good = Within(r.Float(at), min, max) && Within(r.Float(at + 4), min, max) &&
                    Within(r.Float(at + 8), -4096.0f, 4096.0f) &&
                    Within(r.Float(at + 12), -4096.0f, 4096.0f) &&
                    Within(r.Float(at + 16), -1000.0f, 1000.0f);
  return good ? "" : std::format("decal placement at +{}", at);
}

}  // namespace

std::string CarTrouble(const CarBytes& car, const CarLimits& limits) {
  const Reader r(car);
  const uint32_t id = r.Word(12);
  if (id >= limits.cars) {
    return Out("car id", 12, r.Signed(12));
  }
  for (const Range& range : kHalves) {
    if (const int32_t v = r.Half(range.offset); v < range.min || v > range.max) {
      return Out(range.what, range.offset, v);
    }
  }
  for (const Range& range : kBytes) {
    if (const int32_t v = r.Byte(range.offset); v < range.min || v > range.max) {
      return Out(range.what, range.offset, v);
    }
  }
  for (const Range& range : kWords) {
    if (const int32_t v = r.Signed(range.offset); v < range.min || v > range.max) {
      return Out(range.what, range.offset, v);
    }
  }
  for (uint32_t at = 1570; at <= 1572; at++) {
    if (const int32_t v = r.Byte(at); (v < 0 || v > 9) && v != 38) {  // 38 a blank
      return Out("plate digit", at, v);
    }
  }
  for (const uint32_t at : {1728u, 1736u}) {
    if (r.Word(at) > limits.wheels) {
      return Out("wheel", at, r.Signed(at));
    }
  }
  if (r.Word(1784) != 0 && id >= kCarsWithKits) {
    return Out("aero kit on car", 12, id);
  }
  // The final drive divides; an unused gear is 0.
  if (!Within(r.Float(36), 0.1f, 50.0f)) {
    return "final drive at +36";
  }
  for (uint32_t at = 40; at < 72; at += 4) {
    if (!Within(r.Float(at), 0.0f, 50.0f)) {
      return std::format("gear ratio at +{}", at);
    }
  }
  // The settings: -10 to 10, but the torque split in percent.
  for (uint32_t at = 72; at < 95; at++) {
    const int32_t v = r.Byte(at), min = at == 93 ? 0 : -10, max = at == 93 ? 100 : 10;
    if (v < min || v > max) {
      return Out("setting", at, v);
    }
  }
  // Six vinyls, three of the first set and three of the second, then forty
  // stickers: their images are the archive's 163, 189 and 383 on.
  for (uint32_t i = 0; i < 46; i++) {
    if (std::string trouble = DecalTrouble(r, 96 + 32 * i, i < 3 ? 26 : i < 6 ? 194 : 199);
        !trouble.empty()) {
      return trouble;
    }
  }
  // The light kits.
  for (uint32_t i = 0; i < 3; i++) {
    const uint32_t at = 1588 + 20 * i;
    if (r.Word(at) > 11) {
      return Out("light kit", at, r.Signed(at));
    }
    if (r.Word(at + 4) > 7) {
      return Out("light kit color", at + 4, r.Signed(at + 4));
    }
    for (uint32_t k = 8; k < 20; k += 4) {
      if (!Within(r.Float(at + k), -1000.0f, 1000.0f)) {
        return std::format("light kit angle at +{}", at + k);
      }
    }
  }
  // The gauges: maker, color, kind (0 none). With a kind the maker counts
  // from 1: the game indexes with (maker - 1) x 3.
  for (uint32_t i = 0; i < 5; i++) {
    const uint32_t at = 1824 + 12 * i;
    const uint32_t maker = r.Word(at), color = r.Word(at + 4), kind = r.Word(at + 8);
    if (kind > 4 || maker > 2 || color > 3 || (kind != 0 && maker == 0)) {
      return std::format("gauge {} {} {} at +{}", maker, color, kind, at);
    }
  }
  return "";
}

}  // namespace multiplayer
