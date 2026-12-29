// The warp rooms' dais, light and rocks; see warp_room.h.
#include "requiem/warp_room.h"

#include <algorithm>

#include "requiem/game_tables.h"
#include "requiem/trig.h"

namespace rq {
namespace {

const GameTable<std::array<int16_t, 2>> kPlaces("wrp.places", WarpRoom::kRooms);  // map squares

constexpr int kRockCount = 32, kRockY = 0xCC, kFloor = 208;
constexpr int kLightStep = 2, kLightBang = 96, kLightFull = 0xF0;
constexpr int kVeilFull = 0xF8, kVeilClears = 4, kRocksDrop = 0x28;
constexpr fx kPerPixel = 0x10000;

}  // namespace

int WarpRoom::roll() {
  seed_ ^= seed_ << 13;
  seed_ ^= seed_ >> 17;
  seed_ ^= seed_ << 5;
  return int(seed_ >> 9) & 0x7FFF;
}

void WarpRoom::enter(const Room& room, int player_x) {
  const uint32_t seed = seed_;
  *this = WarpRoom{};
  seed_ = seed;
  if (room.stage != "wrp") return;
  const auto dais = std::find_if(room.objects.begin(), room.objects.end(),
                                 [](const Room::Object& o) { return o.name == "warp"; });
  if (dais == room.objects.end()) return;
  active = true;
  number = std::clamp(int(dais->params), 0, kRooms - 1);
  x = dais->x;
  y = dais->y;
  if (player_x > 0x60 && player_x < 0xA0) {
    phase = Phase::Arriving;
    veil = kVeilFull;
    stirred_ = true;
  }
  rocks.resize(kRockCount);
  for (Rock& r : rocks) {
    r.x = fx_from_int(0x40 + (roll() & 0x7F));
    r.y = fx_from_int(stirred_ ? 0x94 + (roll() & 0x1F) : kRockY);
    r.turn = roll() * 0x10 & 0xFFF;
    r.frame = 1 + roll() % 5;
    r.state = stirred_ ? Rock::Hanging : Rock::Lying;
  }
}

WarpRoom::Events WarpRoom::update(const Rect& body, bool calls, int cam_y) {
  Events out;
  if (!active) return out;
  switch (phase) {
    case Phase::Idle: {
      const Rect middle{x - 2, y, 4, 32};
      if (calls && overlaps(body, middle)) phase = Phase::Lighting;
      break;
    }
    case Phase::Lighting:
      light += kLightStep;
      if (light > kLightBang) {
        stirred_ = out.bang = true;
        phase = Phase::Whitening;
      }
      break;
    case Phase::Whitening:
      light = std::min(kLightFull, light + kLightStep);
      if (veil < kVeilFull) veil += kLightStep;
      else { phase = Phase::Leaving; out.go = true; }
      break;
    case Phase::Leaving:
      break;  // the room change does the rest
    case Phase::Arriving:
      veil -= kVeilClears;
      if (veil < kRocksDrop) stirred_ = false;
      if (veil < 0) { veil = 0; phase = Phase::Idle; }
      break;
  }
  pulse = (pulse + 0x10) & 0xFFF;
  turning = (turning + 0x20) & 0xFFF;
  for (Rock& r : rocks) update_rock(r, cam_y, out);
  return out;
}

void WarpRoom::update_rock(Rock& r, int cam_y, Events& out) {
  const auto drift = [&r] { r.x += r.vx; r.y += r.vy; };
  switch (r.state) {
    case Rock::Lying:
      if (!stirred_) return;
      r.wait = roll() & 0x3F;
      r.vx = 0;
      r.vy = -4 * kPerPixel;
      r.state = Rock::Waiting;
      return;
    case Rock::Waiting:
      if (r.wait-- > 0) return;
      r.state = Rock::Rising;
      [[fallthrough]];
    case Rock::Rising:
      drift();
      r.vy += kPerPixel / 4;
      if (r.vy > -kPerPixel) r.state = Rock::Pulled;
      return;
    case Rock::Pulled: {
      // Two pixels a frame to the middle of the picture, shrinking as it nears.
      const int away_x = 0x80 - fx_floor(r.x), away_y = 0x80 + cam_y - fx_floor(r.y);
      const int heading = iatan2(away_y, away_x);
      r.vx = icos(heading) * 32;
      r.vy = isin(heading) * 32;
      drift();
      r.size = std::min(0x100, 2 * int(isqrt(int64_t(away_x) * away_x + int64_t(away_y) * away_y)));
      if (r.size < 8) r.state = Rock::Gone;
      return;
    }
    case Rock::Hanging:
      r.turn = (r.turn + 0x20) & 0xFFF;
      if (stirred_) return;
      r.vx = 0;
      r.vy = isin(r.turn) * 4;
      r.wait = 16;
      r.state = Rock::Falling;
      return;
    case Rock::Falling:
      if (r.wait > 0 && --r.wait == 0) out.rattles.push_back({fx_floor(r.x), fx_floor(r.y)});
      drift();
      r.vy += kPerPixel * 3 / 16;
      if (fx_floor(r.y) + 5 > kFloor) {
        r.y = fx_from_int(kFloor - 5);
        r.state = Rock::Lying;
      }
      return;
    case Rock::Gone:
      return;
  }
}

const char* WarpRoom::area(int number) {
  static constexpr const char* kAreas[kRooms] = {"no3", "chi", "no1", "top", "no2"};
  return kAreas[size_t(std::clamp(number, 0, kRooms - 1))];
}

int WarpRoom::next(uint8_t open) const {
  for (int k = 1; k < kRooms; ++k) {
    const int there = (number + k) % kRooms;
    if (open >> there & 1) return there;
  }
  return number;
}

bool WarpRoom::square(int which, int& map_x, int& map_y) {
  if (!kPlaces.loaded() || which < 0 || which >= kRooms) return false;
  map_x = kPlaces[size_t(which)][0];
  map_y = kPlaces[size_t(which)][1];
  return true;
}

uint64_t WarpRoom::hash() const {
  uint64_t h = uint64_t(phase) | uint64_t(number) << 4 | uint64_t(light) << 8 | uint64_t(veil) << 16 |
               uint64_t(pulse) << 24 | uint64_t(stirred_) << 40 | uint64_t(turning) << 41;
  for (const Rock& r : rocks)
    h = (h ^ uint32_t(r.x) ^ uint64_t(uint32_t(r.y)) << 20 ^ uint64_t(r.state) << 56) * 1099511628211ull;
  return h;
}

}  // namespace rq
