// The Royal Chapel's moving parts (castle_mechanisms.h, Kinds Ch*). Our own
// implementation of the rules of the original's st/dai entities (e_bell.h,
// e_gargoyle.c; US):
//
// - The bells in its towers (from a bell spawner: two, at the stage's own
//   places). Each hangs on a rope of a few pieces and swings toward a rest
//   it eases into. Standing below one (on the floor or on its rim) swings it
//   aside, out and back as he leaves; bumping up into it rings it from
//   inside. Inside its mouth he is held still (unless a bat or mist) until
//   he drops out of it.
// - The gargoyle statues at the gallery's ends: a tongue and the block in
//   front of each, pictures only.
// - Pictures only (render_chapel.cpp): the castle's walls beyond the towers
//   (e_castle_walls.h) and the shade under the long staircase
//   (e_staircase.h).
#include <algorithm>
#include <cstdlib>

#include "requiem/castle_mechanisms.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

// By bell kind: the rope's pieces, a piece's length, its draw priority.
const GameTable<int16_t> kBellRig("dai.bell_rig", 6);
// Where a spawner hangs its two bells (room px) and of what kind.
const GameTable<int16_t> kBellAt("dai.bell_at", 6);

constexpr fx kSwingLimit = FX(64.0);
constexpr fx kKick = FX(10.0), kKnock = FX(8.0), kLean = FX(20.0);
constexpr int kRingGap = 64;

enum : int { BELL_STILL, BELL_LEANED, BELL_KNOCKED };

int rig(const Mechanism& m, int k) { return kBellRig[size_t(std::clamp(m.params, 0, 1) * 3 + k)]; }

}  // namespace

// The rope's pieces end to end from where it hangs, each turned a little
// more than the last by the swing; the bell hangs from the last.
BellShape bell_shape(const Mechanism& m) {
  BellShape s;
  if (!kBellRig.loaded()) return s;
  const int pieces = rig(m, 0), length = rig(m, 1);
  int x = fx_floor(m.x), y = fx_floor(m.y), turn = 0;
  s.edge.push_back({x - 4, y});
  s.edge.push_back({x + 4, y});
  for (int k = 0; k < pieces; ++k) {
    x -= (length * isin(turn)) >> 12;
    y += (length * icos(turn)) >> 12;
    turn = int(int64_t(m.vy / pieces) * k / 65536);
    s.edge.push_back({x - ((isin(turn + 0x400) * 4) >> 12), y + ((icos(turn + 0x400) * 4) >> 12)});
    s.edge.push_back({x - ((isin(turn - 0x400) * 4) >> 12), y + ((icos(turn - 0x400) * 4) >> 12)});
  }
  s.end_x = x;
  s.end_y = y;
  s.turn = turn;
  s.length = length;
  return s;
}

bool Mechanisms::spawn_chapel(Mechanism& m, const Room::Object& o, Room& room) {
  (void)room;
  if (m.kind == Kind::ChWall1 || m.kind == Kind::ChWall2 || m.kind == Kind::ChStairShade) {
    if (room.stage != "dai") return false;  // other stages' objects of these names are their own
    m.z = m.kind == Kind::ChStairShade ? 94 : 160;
    list.push_back(m);
    return true;
  }
  if (m.kind == Kind::ChGargoyle) {
    // The tongue, then (but for a block alone) the block before it at y 160.
    m.z = 92;
    m.frame = (o.params & 2) ? 14 : (o.params & 1) ? 13 : 12;
    list.push_back(m);
    if (!(o.params & 2)) {
      Mechanism b = m;
      b.object = -1;
      b.frame = 14;
      b.y = fx_from_int(160);
      if (o.params) b.x += fx_from_int(16);
      list.push_back(b);
    }
    return true;
  }
  // A bell spawner: its two bells, once a room however many spawners it has.
  if (!kBellAt.loaded()) return true;
  for (int k = 0; k < 2; ++k) {
    const int x = kBellAt[size_t(k * 3)], y = kBellAt[size_t(k * 3 + 1)];
    const bool there = std::any_of(list.begin(), list.end(), [&](const Mechanism& b) {
      return b.kind == Kind::ChBell && !b.gone && fx_floor(b.x) == x && fx_floor(b.y) == y;
    });
    if (there) continue;
    Mechanism b = m;
    b.object = -1;
    b.kind = Kind::ChBell;
    b.x = fx_from_int(x);
    b.y = fx_from_int(y);
    b.params = kBellAt[size_t(k * 3 + 2)];
    b.sub = BELL_STILL;
    b.vx = b.vy = b.pull = 0;
    b.timer = 0;
    list.push_back(b);
  }
  // The spawner itself stays as a marker that does nothing.
  m.kind = Kind::ChGargoyle;
  m.frame = 0;
  list.push_back(m);
  return true;
}

void Mechanisms::update_chapel(Mechanism& m, Player& p, int cam_y) {
  // The staircase's shade rises with him while he is in the screen's top half.
  if (m.kind == Kind::ChStairShade) m.count = std::max(0, 128 - (fx_floor(p.y) - cam_y));
  if (m.kind != Kind::ChBell || !kBellRig.loaded()) return;
  // The swing eases toward its rest, losing an eighth of its speed a frame,
  // and settles once slow and near.
  m.vy += m.vx;
  m.vx += m.vy > m.pull ? -FX(0.25) : m.vy < m.pull ? FX(0.25) : 0;
  m.vx -= m.vx / 8;
  if (std::abs(m.vx) < FX(0.375) && std::abs(m.vy - m.pull) < FX(0.375)) {
    m.vx = 0;
    m.vy = m.pull;
  }
  m.vy = std::clamp(m.vy, -kSwingLimit, kSwingLimit);
  const bool airy = p.state == PlayerState::Mist || p.state == PlayerState::Bat;
  m.z = rig(m, 2);
  if (p.state == PlayerState::Mist) m.z = 0x80 - 4 + (m.z - 169);
  const BellShape s = bell_shape(m);
  // Inside its mouth: held still.
  const int in_x = fx_floor(p.x) - s.end_x, in_y = s.end_y + 124 - fx_floor(p.y);
  if (in_y >= 0 && in_y < 80 && std::abs(in_x) < 24 && !airy) {
    pad = 0;
    pad_active = true;
  }
  const int dx = fx_floor(p.x) - fx_floor(m.x), below = fx_floor(p.y) - (s.end_y - 8);
  bool rang = false;
  switch (m.sub) {
    case BELL_STILL:
      m.pull = 0;
      if (below >= 0 && below < 128 && std::abs(dx) < 56) {
        if (p.contact.ground) {
          rang = true;
          m.sub = BELL_LEANED;
          m.vx = dx > 0 ? kKick : -kKick;
        }
        if (p.contact.ceiling) {
          rang = true;
          m.sub = BELL_KNOCKED;
          m.vx = dx > 0 ? -kKnock : kKnock;
        }
      }
      break;
    case BELL_LEANED:
      if (!p.contact.ground) {
        rang = true;
        m.sub = BELL_STILL;
        m.vx = dx > 0 ? kKick : -kKick;
      } else {
        m.pull = dx > 0 ? kLean : -kLean;
      }
      break;
    default:
      m.pull = 0;
      if (!p.contact.ceiling) {
        rang = true;
        m.sub = BELL_STILL;
      }
      break;
  }
  if (m.timer > 0) {
    --m.timer;
  } else if (rang) {
    sounds.push_back(sfx::CHAPEL_BELL);
    m.timer = kRingGap;
  }
}

}  // namespace rq
