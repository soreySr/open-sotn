// The Colosseum's moving parts (castle_mechanisms.h, Kinds Ar*). Our own
// implementation of the rules of the original's st/are entities
// (e_elevator.c, e_secrets.c, e_cavern_door.c, e_background_block.c,
// e_background_door_rubble.h, e_fountain_water.h, e_boss_torch.h,
// e_boss_doors.c; US):
//
// - The lift between the two floors: asleep, a floor of stone about it, until
//   the switch by its shaft is stood on; then its gates slide away and it
//   runs between three stops, a pixel a frame. Up and down choose the stop
//   while he stands on it; it comes for him if he waits near it for a while.
//   Its shaft runs through two rooms, and it keeps its place between them.
// - The shutter door to the Royal Chapel, that sinks for good once the switch
//   on this side has been stood on.
// - A cracked ceiling that takes three blows.
// - Pictures: blocks and broken doorways before the background, the
//   fountain, and the arena's torches and gates (its fight is the boss's room's).
#include <algorithm>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/collision.h"
#include "requiem/player.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

// The lift's stops are 256 px apart; its lower room starts a screen below.
constexpr int kStops = 3, kFirstStop = 129, kStopGap = 256;
constexpr int kLiftFrame = 0x10, kNear = 0x68, kPatience = 0x60;
enum LiftStep { Resting = 1, Asleep, Rising, Sinking };
constexpr int kEnterAbove = 0x18, kEnterBelow = 0x17;  // how much further on it is as he comes in after it

constexpr int kSwitchDown = 0xA3, kShutterSwitchDown = 0xC1;
constexpr int kGateLeft = 0x29, kGateRight = 0xF7;     // where the shaft's gates are out of sight
constexpr int kBlows = 3, kBetweenBlows = 16;
constexpr int kTorchScale[3] = {256, 200, 164};        // the arena's torches: nearer and further off
constexpr int kBlockZ[5] = {105, 105, 108, 108, 108};
constexpr int kBlockFrame[5] = {0xB, 0xC, 0x13, 0xD, 0xE};

int stop_y(int stop, bool lower) { return kFirstStop + (stop - (lower ? 1 : 0)) * kStopGap; }

bool stands_on(const Player& p, const Mechanism& m) {
  if (!m.solid_w || !p.contact.ground || p.vy < 0) return false;
  const int feet = fx_floor(p.y) + sensors::FEET, top = fx_floor(m.y) + m.solid_dy - m.solid_h;
  return std::abs(feet - top) <= 2 && std::abs(fx_floor(p.x) - fx_floor(m.x)) <= m.solid_w + 4;
}

}  // namespace

bool Mechanisms::spawn_colosseum(const Room::Object& o, int index, Room& room, const CastleFlags& f) {
  static const struct { const char* name; Kind kind; int z, frame; } kOurs[] = {
      {"elevator", Kind::ArLift, 0x80, kLiftFrame},      {"elevator_switch", Kind::ArLiftSwitch, 0x69, 9},
      {"elevator_gates", Kind::ArLiftGate, 0x69, 0xF},   {"cavern_door", Kind::ArShutter, 0x71, 1},
      {"cavern_door_switch", Kind::ArShutterSwitch, 0x71, 2}, {"breakable_ceiling_secret", Kind::ArCeiling, 0x69, 0xA},
      {"background_block", Kind::ArBlock, 105, 0},       {"background_door_rubble", Kind::ArRubble, 0x68, 0},
      {"unk_1d", Kind::ArFountain, 0x2A, 0},             {"boss_torch", Kind::ArTorch, 0x6A, 4},
      {"boss_doors", Kind::ArGate, 0x6A, 1},
  };
  const auto* it = std::find_if(std::begin(kOurs), std::end(kOurs), [&](const auto& k) { return o.name == k.name; });
  if (it == std::end(kOurs)) return false;
  for (const Mechanism& m : list)
    if (m.object == index || (m.kind == Kind::ArLift && it->kind == Kind::ArLift)) return true;
  Mechanism m;
  m.kind = it->kind;
  m.object = index;
  m.params = o.params;
  m.x = m.prev_x = fx_from_int(o.x);
  m.y = fx_from_int(o.y);
  m.z = it->z;
  m.frame = it->frame;
  m.set = 1;
  m.step = 1;
  const bool awake = f.has(UpperFlag::ColosseumLift);
  switch (m.kind) {
    case Kind::ArLift: {
      m.solid_w = 0x30;
      m.solid_h = 4;
      m.solid_dy = 0x22;
      room.apply_swap(awake ? "lift_awake" : "lift_asleep");
      const bool lower = m.params;
      int y = arena_lift_y - (lower ? kStopGap : 0);
      const int bound = stop_y(arena_lift_stop, lower);
      if (bound < y) {
        m.step = Rising;
        if (!lower) y -= kEnterAbove;
      } else if (bound > y) {
        m.step = Sinking;
        if (lower) y += kEnterBelow;
      }
      if (!awake) m.step = Asleep;
      m.y = fx_from_int(y);
      break;
    }
    case Kind::ArLiftSwitch:
      m.solid_w = 8;
      m.solid_h = 4;
      if (awake) {
        m.y += fx_from_int(3);
        m.step = 2;
      }
      break;
    case Kind::ArLiftGate:
      if (awake) return true;
      m.facing_left = m.params & 1;
      m.rotate = m.params & 0x100 ? 0x800 : 0;
      break;
    case Kind::ArShutter:
      m.set = 2;
      m.palette = 0x200;
      if (f.has(UpperFlag::ColosseumShutter)) return true;
      hold_specks(m, m.z);
      m.solid_w = 8;
      m.solid_h = 0x38;
      m.solid_block = true;
      break;
    case Kind::ArShutterSwitch:
      m.set = 2;
      m.palette = 0x200;
      m.solid_w = 8;
      m.solid_h = 4;
      if (f.has(UpperFlag::ColosseumShutter)) {
        m.y += fx_from_int(4);
        m.step = 2;
      }
      break;
    case Kind::ArCeiling:
      room.apply_swap(f.has(UpperFlag::ColosseumCeiling) ? "colosseum_ceiling_open" : "colosseum_ceiling_shut");
      if (f.has(UpperFlag::ColosseumCeiling)) return true;
      m.hit_state = 2;
      m.half_w = 0xD;
      m.half_h = 0x13;
      break;
    case Kind::ArBlock: {
      const size_t row = size_t(std::clamp(m.params, 0, 4));
      m.z = kBlockZ[row];
      m.frame = kBlockFrame[row];
      m.blend = row == 1 ? 0x30 : 0;
      break;
    }
    case Kind::ArTorch:
      m.scale = kTorchScale[size_t(std::clamp(m.params, 0, 2))];
      break;
    case Kind::ArGate: {
      // One of the arena's two gates, up: its bars, their gear and their foot.
      const bool left = !m.params;
      m.facing_left = left;
      const int x = left ? 0x4F : 0x1B1, y = left ? 0xA6 : 0x96;
      Mechanism gear = m, foot = m;
      gear.kind = Kind::ArGateGear;
      gear.frame = 2;
      gear.x = fx_from_int(x + (left ? -7 : 7));
      gear.y = fx_from_int(y + (left ? 0xD : 0x14));
      foot.kind = Kind::ArGateBase;
      foot.frame = 3;
      foot.z = 0x6B;
      foot.x = fx_from_int(x + (left ? -8 : 6));
      foot.y = fx_from_int(y + (left ? 0x31 : 0x41));
      m.x = fx_from_int(x);
      m.y = fx_from_int(y + (left ? 0x40 : 0x50));
      room.apply_swap("arena_open");
      list.push_back(m);
      list.push_back(gear);
      list.push_back(foot);
      return true;
    }
    default:
      break;
  }
  list.push_back(m);
  return true;
}

void Mechanisms::update_colosseum(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f, uint32_t frame,
                                  const std::function<int()>& random) {
  const int x = fx_floor(m.x), y = fx_floor(m.y);
  // A floor switch: it sinks a pixel in four frames, and he with it, until it clicks.
  auto press = [&](int down, UpperFlag flag) {
    if (m.step != 1 || !stands_on(p, m)) return;
    m.y += FX(0.25);
    p.y += fx_from_int(fx_floor(m.y) - y);
    if (fx_floor(m.y) <= down) return;
    m.y = fx_from_int(down);
    f.set(flag);
    sounds.push_back(sfx::SWITCH_CLICK);
    m.step = 2;
  };
  auto jiggle = [&] { m.x += fx_from_int((++m.count & 1) ? 1 : -1); };
  switch (m.kind) {
    case Kind::ArLift: {
      const bool lower = m.params, on = stands_on(p, m);
      if (m.step == Asleep) {
        if (f.has(UpperFlag::ColosseumLift)) {
          room.apply_swap("lift_woken");
          m.step = Resting;
        }
      } else if (m.step == Resting) {
        if (on) {
          if (pressed & BTN_UP) arena_lift_stop = std::max(arena_lift_stop - 1, 0);
          if (pressed & BTN_DOWN) arena_lift_stop = std::min(arena_lift_stop + 1, kStops - 1);
        } else if (p.contact.ground && std::abs(fx_floor(p.x) - x) < kNear) {
          if (--m.timer == 0) arena_lift_stop = std::clamp((fx_floor(p.y) + (lower ? kStopGap : 0)) / kStopGap, 0, kStops - 1);
        } else {
          m.timer = kPatience;
        }
        const int bound = stop_y(arena_lift_stop, lower);
        if (bound != y) {
          m.step = bound < y ? Rising : Sinking;
          m.pose_timer = 0;
        }
      } else {
        const int way = m.step == Rising ? -1 : 1, bound = stop_y(arena_lift_stop, lower);
        m.frame = kLiftFrame + ((m.pose_timer++ / 4) & 1);
        if ((bound - y) * way <= 0) {
          sounds.push_back(sfx::LEVER_METAL_BANG);
          m.y = fx_from_int(bound);
          m.step = Resting;
        } else {
          m.y += fx_from_int(way);
          if (!(frame & 15)) sounds.push_back(sfx::METAL_CLANG_A);
          if (on) p.y += fx_from_int(way);
        }
      }
      arena_lift_y = fx_floor(m.y) + (lower ? kStopGap : 0);
      break;
    }

    case Kind::ArLiftSwitch:
      press(kSwitchDown, UpperFlag::ColosseumLift);
      break;

    case Kind::ArLiftGate:
      if (m.step == 1) {
        if (!f.has(UpperFlag::ColosseumLift)) break;
        sounds.push_back(sfx::STONE_MOVE_B);
        m.step = 2;
        break;
      }
      m.x += m.facing_left ? -FX(1.125) : FX(1.125);
      jiggle();
      if (fx_floor(m.x) < kGateLeft || fx_floor(m.x) > kGateRight) m.gone = true;
      break;

    case Kind::ArShutterSwitch:
      press(kShutterSwitchDown, UpperFlag::ColosseumShutter);
      break;

    case Kind::ArShutter:
      if (m.step == 1) {
        if (f.has(UpperFlag::ColosseumShutter)) m.step = 2;
      } else if (m.step == 2) {
        const bool on = stands_on(p, m);
        m.y += FX(0.375);
        jiggle();
        if (on) p.y += fx_from_int(fx_floor(m.y) - y);
        if (!(m.count & 15)) sounds.push_back(sfx::STONE_MOVE_A);
        if ((fx_floor(m.y) - cam_y - 0x70) / 16 > 8) {
          m.solid_w = m.solid_h = 0;
          m.step = 3;
        }
        if (frame & 1) break;
        throw_speck(m, cam_y, random);
        if (frame & 15) break;
        Enemy dust = make_intense_explosion(x + (random() & 15) - 8, 0xBC + cam_y, 0x10, m.z + 2);
        dust.scale_x = dust.scale_y = 0xC0;
        spawned.push_back(dust);
      }
      break;

    case Kind::ArCeiling:
      if (m.step == 1 && hit) {
        sounds.push_back(sfx::WALL_DEBRIS_B);
        spawned.push_back(make_explosion(x, y, 0x13, m.z + 2));
        ++m.frame;
        m.timer = kBetweenBlows;
        m.step = 2;
        if (++m.count < kBlows) break;
        f.set(UpperFlag::ColosseumCeiling);
        room.apply_swap("colosseum_ceiling_open");
        m.gone = true;
      } else if (m.step == 2 && --m.timer == 0) {
        m.step = 1;
      }
      break;

    case Kind::ArBlock:
      if (m.params == 1) m.frame = kBlockFrame[1] + (m.timer++ / 8) % 5;
      break;

    case Kind::ArGate: {
      // Down it goes out of sight; to shut, it climbs, shaking, and bangs home.
      const int climb = m.params ? 0x50 : 0x40;
      constexpr int kSinks = 0x60;
      if (m.step == 1) {
        if (arena_gates != 1) break;
        sounds.push_back(sfx::STONE_MOVE_A);
        room.apply_swap("arena_shut");
        m.timer = climb;
        m.step = 2;
      } else if (m.step == 2) {
        m.y -= fx_from_int(1);
        jiggle();
        if (--m.timer) break;
        sounds.push_back(sfx::LEVER_METAL_BANG);
        m.step = 3;
      } else if (m.step == 3) {
        if (arena_gates != 2) break;
        sounds.push_back(sfx::STONE_MOVE_A);
        room.apply_swap("arena_open");
        m.timer = kSinks;
        m.step = 4;
      } else if (m.step == 4) {
        m.y += fx_from_int(1);
        jiggle();
        if (--m.timer == 0) m.step = 5;
      }
      break;
    }

    case Kind::ArGateGear:
      m.palette = arena_gates == 1 ? 1 + (frame & 1) : 0;
      break;

    case Kind::ArTorch:
      m.frame = 4 + (m.timer++ / 5) % 5;
      m.palette = 0x8000 | ((frame & 4 ? 0x5A : 0x5B) + m.params * 2);
      break;

    default:
      break;
  }
}

}  // namespace rq
