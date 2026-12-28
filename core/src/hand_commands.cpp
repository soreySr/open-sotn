// The button commands (hand_commands.h).
#include "requiem/hand_commands.h"

#include <span>

#include "requiem/input.h"

namespace rq {
namespace {

// Directions as seen from him.
constexpr uint8_t F = 1, B = 2, U = 4, D = 8;

enum class Read : uint8_t {
  Held,     // these directions and no others
  Within,   // at least these
  Tapped,   // pressed this very frame
  Alone,    // and nothing else pressed with it
  Kept,     // held without a break for all of the window
  Let_go,   // held as long as he likes, then let go
};
struct Step {
  Read how;
  uint8_t dirs;
  int window;          // frames until the next step must be done
  bool aim = false;    // which way is forward is settled here
  bool loose = false;  // (Kept, Let_go) other directions beside them don't matter
};

constexpr Step kBackForward[] = {{Read::Held, B, 15, true}, {Read::Held, F, 15}};
constexpr Step kQuarterCircle[] = {{Read::Held, D, 20, true}, {Read::Held, D | F, 20}, {Read::Held, F, 20}};
constexpr Step kDarkMetamorphosis[] = {
    {Read::Tapped, B, 20, true}, {Read::Within, U | B, 20}, {Read::Held, U, 20}, {Read::Within, U | F, 20}, {Read::Held, F, 20}};
constexpr Step kSummonSpirit[] = {
    {Read::Alone, B, 20, true}, {Read::Held, F, 20}, {Read::Held, U, 20}, {Read::Held, D, 20}};
constexpr Step kHellfire[] = {
    {Read::Alone, U, 20}, {Read::Held, D, 21, true}, {Read::Within, D | F, 20}, {Read::Held, F, 20}};
constexpr Step kTetraSpirit[] = {{Read::Alone, U, 32},          {Read::Kept, U, 32, true},   {Read::Let_go, U, 32},
                                 {Read::Within, U | F, 20},     {Read::Held, F, 20},         {Read::Within, D | F, 20},
                                 {Read::Held, D, 20}};
constexpr Step kSoulSteal[] = {{Read::Alone, B, 24, true}, {Read::Held, F, 24}, {Read::Within, D | F, 24}, {Read::Held, D, 24},
                               {Read::Within, D | B, 24},  {Read::Held, B, 24}, {Read::Held, F, 24}};

// (This one goes by the way he faces at each step.)
constexpr Step kSwordBrothers[] = {
    {Read::Held, D, 20, true},     {Read::Held, D | F, 20, true},       {Read::Held, F, 20, true},
    {Read::Held, U | F, 20, true}, {Read::Held, U, 64, true},           {Read::Kept, U, 20, true, true},
    {Read::Let_go, U, 20, true, true}, {Read::Held, D, 20, true}};

std::span<const Step> steps_of(int id) {
  switch (id) {
    case HandCommands::BACK_FORWARD: return kBackForward;
    case HandCommands::QUARTER_CIRCLE: return kQuarterCircle;
    case HandCommands::DARK_METAMORPHOSIS: return kDarkMetamorphosis;
    case HandCommands::SUMMON_SPIRIT: return kSummonSpirit;
    case HandCommands::HELLFIRE: return kHellfire;
    case HandCommands::TETRA_SPIRIT: return kTetraSpirit;
    case HandCommands::SWORD_BROTHERS: return kSwordBrothers;
    default: return kSoulSteal;
  }
}

constexpr uint16_t kDirections = BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN;

uint8_t seen(uint16_t pad, bool facing_left) {
  uint8_t out = 0;
  if (pad & BTN_UP) out |= U;
  if (pad & BTN_DOWN) out |= D;
  if (pad & (facing_left ? BTN_LEFT : BTN_RIGHT)) out |= F;
  if (pad & (facing_left ? BTN_RIGHT : BTN_LEFT)) out |= B;
  return out;
}

}  // namespace

bool HandCommands::ready(Id id) const { return track_[size_t(id)].step == int(steps_of(id).size()); }

bool HandCommands::any() const {
  for (const Track& t : track_)
    if (t.step) return true;
  return false;
}

void HandCommands::update(uint16_t held, uint16_t pressed, bool facing_left, bool low_ceiling) {
  for (int id = 0; id < COUNT; ++id) {
    Track& t = track_[size_t(id)];
    const std::span<const Step> steps = steps_of(id);
    // Under a low ceiling there is no room for these three.
    if (t.step == int(steps.size()) && low_ceiling && (id == BACK_FORWARD || id == QUARTER_CIRCLE || id == HELLFIRE)) {
      t = Track{};
      continue;
    }
    if (t.step < int(steps.size())) {
      const Step& next = steps[size_t(t.step)];
      const bool way = next.aim ? facing_left : t.facing_left;
      const uint8_t now = seen(held & kDirections, way), tap = seen(pressed & kDirections, way);
      const bool on = next.loose ? (now & next.dirs) == next.dirs : now == next.dirs;
      bool done = false;
      switch (next.how) {
        case Read::Held: done = now == next.dirs; break;
        case Read::Within: done = (now & next.dirs) == next.dirs; break;
        case Read::Tapped: done = (tap & next.dirs) == next.dirs; break;
        case Read::Alone: done = tap == next.dirs && !(pressed & ~kDirections); break;
        case Read::Kept:
          if (!on) { t = Track{}; continue; }
          done = t.left_frames <= 1;
          break;
        case Read::Let_go:
          if (on) continue;
          done = true;
          break;
      }
      if (done) {
        t.facing_left = way;
        t.left_frames = next.window;
        ++t.step;
        continue;
      }
    }
    if (t.step && --t.left_frames <= 0) t = Track{};
  }
}

uint32_t HandCommands::hash() const {
  uint32_t h = 2166136261u;
  for (const Track& t : track_) h = (h ^ uint32_t(t.step | t.left_frames << 8 | int(t.facing_left) << 16)) * 16777619u;
  return h;
}

}  // namespace rq
