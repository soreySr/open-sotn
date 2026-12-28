// The short cut between the Royal Chapel and Olrox's Quarters
// (castle_mechanisms.h, Kinds Sh*). Our own implementation of the rules of
// the original's st/e_dai_no2_shortcut.h (US):
//
// - A tall block stands at the top of a slope, with a ledge jutting from its
//   right side, and a small statue under the ledge holds it there. The
//   statue is on the side of Olrox's Quarters, and one who comes from the
//   chapel's side can't harm it.
// - Once the statue is broken the castle remembers it, and the block grinds
//   down the slope, a pixel every four frames, until it meets level floor
//   (or a wall, where the original would grind on for ever).
//   What is left over its top is the way through.
// - Whoever comes later finds it 32 px down and to the right.
#include <algorithm>

#include "requiem/castle_mechanisms.h"
#include "requiem/collision.h"
#include "requiem/player.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

enum BlockStep { Held = 1, Sliding, Settled };
enum StatueStep { Unseen = 1, Standing };

constexpr int kSlid = 32;              // how far across and down it has gone
constexpr int kFoot = 15;              // the block's foot is this far above its own place
constexpr int kReach = 3;              // how far the floor may fall away under it in a frame
constexpr int kGrindEvery = 8;
constexpr int kStatueHp = 4;
constexpr int kMiddle = 128;           // of the original's screen
constexpr int kZ = 0x88;

// Whether the block, its foot at (x, foot), still has slope to go down: no
// wall ahead of it, and what it stands on slopes.
bool on_slope(const Room& room, int x, int foot) {
  constexpr uint32_t kSlope = fx_bits::FLOOR_SLOPE | fx_bits::SOLID;
  if ((classify(room, x, foot - 7).effects & (kSlope | fx_bits::SIDE)) == fx_bits::BLOCK) return false;
  return (classify(room, x, foot + 8).effects & kSlope) == kSlope;
}

}  // namespace

bool Mechanisms::spawn_shortcut(const Room::Object& o, int index, const CastleFlags& f) {
  if (o.name != "block") return false;
  if (std::any_of(list.begin(), list.end(), [&](const Mechanism& m) { return m.object == index; })) return true;
  const bool open = f.has(UpperFlag::ChapelShortcut);
  Mechanism block;
  block.kind = Kind::ShBlock;
  block.object = index;
  block.step = open ? Settled : Held;
  block.x = block.prev_x = fx_from_int(o.x + (open ? kSlid : 0));
  block.y = fx_from_int(o.y + (open ? kSlid : 0));
  block.z = kZ;
  block.frame = 1;
  block.solid_dx = -16;
  block.solid_dy = -60;
  block.solid_w = 16;
  block.solid_h = 48;
  block.solid_block = true;

  // Only its top holds him, a pixel into it.
  Mechanism ledge = block;
  ledge.kind = Kind::ShLedge;
  ledge.frame = 0;
  ledge.solid_dx = 8;
  ledge.solid_dy = -67;
  ledge.solid_w = 8;
  ledge.solid_h = 6;
  ledge.solid_block = false;
  list.push_back(block);
  list.push_back(ledge);
  if (open) return true;

  Mechanism statue;
  statue.kind = Kind::ShStatue;
  statue.object = index;
  statue.step = Unseen;
  statue.x = statue.prev_x = fx_from_int(o.x + 16);
  statue.y = fx_from_int(o.y + 16);
  statue.z = kZ;
  statue.frame = 2;
  statue.hp = kStatueHp;
  statue.box_dx = -8;
  statue.box_dy = -32;
  statue.half_w = 8;
  statue.half_h = 16;
  list.push_back(statue);
  return true;
}

void Mechanisms::update_shortcut(Mechanism& m, const Room& room, const Player& p, CastleFlags& f, uint32_t frame) {
  auto part = [&](Kind kind) {
    return std::find_if(list.begin(), list.end(), [&](const Mechanism& o) { return o.kind == kind && o.object == m.object && !o.gone; });
  };
  if (m.kind == Kind::ShStatue) {
    if (m.step == Unseen) {
      m.step = Standing;
      if (fx_floor(p.x) - cam_x >= kMiddle) m.hit_state = 2;
    }
    if (!m.dead) return;
    spawned.push_back(make_explosion(fx_floor(m.x) - 8, fx_floor(m.y) - 8, 1, m.z));
    sounds.push_back(sfx::EXPLODE_B);
    m.gone = true;
    return;
  }
  if (m.kind == Kind::ShLedge) {
    const auto block = part(Kind::ShBlock);
    if (block == list.end()) return;
    m.x = block->x;
    m.y = block->y;
    return;
  }
  if (m.step == Held) {
    if (part(Kind::ShStatue) != list.end()) return;
    f.set(UpperFlag::ChapelShortcut);
    m.step = Sliding;
    return;
  }
  if (m.step != Sliding) return;
  if (frame % kGrindEvery == 0) sounds.push_back(sfx::WALL_DEBRIS_B);
  m.x += FX(0.25);
  const int x = fx_floor(m.x), foot = fx_floor(m.y) + kReach - kFoot;
  const Collider floor = classify(room, x, foot);
  const bool stands = floor.effects & fx_bits::SOLID;
  m.y += fx_from_int(kReach + (stands ? floor.top : 0));
  if (!stands || !on_slope(room, x, foot)) m.step = Settled;
}

}  // namespace rq
