// Cerberus, the three-headed dog of the Abandoned Mine (lair_fight.h). Our
// own implementation of how the original's boss/bo7 behaves, told from the
// disc's program; every number it stores as data is a cerberus.* game table.
//
// It walks toward Alucard, or backs off when he is close, for 64 frames,
// then picks by where he and the walls are: a leap back when he crowds it
// or gets behind it, eight fireballs from its heads in turn when it has
// room in front, a leap forward from the far end, beams up into the air when
// he is up on a ledge or a bat, or else a single fireball. Beaten, it bursts
// in fire where it stands and burns away.
#include <algorithm>
#include <cstdlib>
#include <string>

#include "requiem/anim_pairs.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/lair_fight.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq {
namespace {

constexpr int OVL = 0x8000;
constexpr int BOSS_ID = 0x16B, FIRE_ID = 0x16C, BEAM_ID = 0x16D;
constexpr int ROOM_W = 0x200, FLOOR = 0xD0;
constexpr int NEAREST = 0x68, FARTHEST = 0x1A0;  // it keeps this far off the gates
constexpr int HEADS = 3;
constexpr int PUFF_PALETTES = 0x2E0;

const GameTable<uint8_t> kSleep("cerberus.wait", 10);
const GameTable<uint8_t> kWalk("cerberus.walk", 18);
const GameTable<uint8_t> kVolley("cerberus.volley", 16);
const GameTable<uint8_t> kSpit("cerberus.spit", 12);
const GameTable<uint8_t> kRear("cerberus.rear", 12);
const GameTable<uint8_t> kAim("cerberus.aim", 12);
const GameTable<uint8_t> kBeamsDone("cerberus.beams_done", 10);
const GameTable<uint8_t> kDie("cerberus.die", 10);
const GameTable<uint8_t> kCrouch("cerberus.crouch", 14);
const GameTable<uint8_t> kLanded("cerberus.landed", 14);
const GameTable<uint8_t> kFires("cerberus.fires", 36);   // three of 12 bytes, one a head
const GameTable<uint8_t> kBeam("cerberus.beam", 28);
const GameTable<uint8_t> kPuffHang("cerberus.puff_hang", 30);
const GameTable<uint8_t> kPuffRise("cerberus.puff_rise", 28);
const GameTable<int16_t> kFeet("cerberus.feet", 2);
const GameTable<int16_t> kMouths("cerberus.mouths", 6);      // x, y a head
const GameTable<int16_t> kBeamColours("cerberus.beam_palettes", 3);
const GameTable<int8_t> kBoxes("cerberus.boxes", 56);        // off x, off y, half w, half h
const GameTable<uint8_t> kBoxOf("cerberus.box_of", 40);      // by picture
const GameTable<uint16_t> kPuffs("cerberus.puffs", 18);      // six numbers a kind: set, page, palette, blend, ...

enum : int { SETUP, WAIT = 2, PROWL, LEAP_IN, BEAMS, VOLLEY, DYING = 8, LEAP_BACK, SPIT };

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
int play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs); }
void go(Enemy& e, int step) { e.step = step; e.step_s = 0; e.pose = e.pose_timer = 0; }
void next(Enemy& e) { ++e.step_s; e.pose = e.pose_timer = 0; }
void drift(Enemy& e) { e.x += e.vx; e.y += e.vy; }
void emit(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }
bool on(const EnemyContext& c, uint32_t f) { return c.lair && c.lair->has(f); }
void raise(EnemyContext& c, uint32_t f) { if (c.lair) c.lair->flags |= f; }
fx ahead(const Enemy& e, fx v) { return e.flip ? v : -v; }
bool ends_pair(const Enemy& e, int n) { return e.pose == n && e.pose_timer == 0; }

Enemy shot(const EnemyContext& c, const Enemy& from, EnemyKind kind, const char* name, int id, int head) {
  Enemy n;
  if (c.defs)
    if (const auto d = c.defs->find(name); d != c.defs->end()) n = make_enemy(d->second, 0, 0);
  const auto* in = c.init_for(id);
  n.kind = kind;
  n.anim_set = in ? in->at(0) : kind == EnemyKind::CerberusBeam ? 14 : OVL | 2;
  n.palette = in ? in->at(3) : 0x200;
  n.frame = 0;
  n.params = head;
  n.x = from.x;
  n.y = from.y;
  n.z = from.z + 1;
  n.flip = from.flip;
  return n;
}

// A puff of flame: 0 the backdrop's (which fills a 64 px wide picture of its
// own), 1 that hangs, 2 that shoots up.
Enemy puff(int kind, int x, int y, int z) {
  Enemy n;
  n.kind = EnemyKind::CerberusPuff;
  n.params = kind;
  n.x = fx_from_int(x);
  n.y = fx_from_int(y);
  n.z = z;
  n.hitbox_state = n.half_w = n.half_h = 0;
  n.flags = 0;
  return n;
}

void update_puff(Enemy& e, EnemyContext& c) {
  const bool hangs = e.params == 1;
  if (e.step == 0) {
    e.step = 1;
    const size_t row = size_t(e.params * 6);
    e.anim_set = kPuffs.loaded() ? kPuffs[row] : OVL | (hangs ? 3 : 4);
    e.palette = PUFF_PALETTES + (kPuffs.loaded() ? kPuffs[row + 2] : 1);
    e.blend = blend_mode::ADD;
    if (hangs) {
      e.vy = -FX(0.25);
    } else {
      const bool shoots = e.params == 2;
      e.opacity = shoots ? 0xC0 : 0x50;
      e.flip = c.rnd() & 1;
      e.vx = (c.rnd() << 8) - FX(0.5);
      e.vy = shoots ? -FX(0.75) : -FX(1.5);
      e.ay = -(c.rnd() << 4) - (shoots ? 0x4000 : 0x1000);
    }
  }
  drift(e);
  if (!hangs) {
    e.vy += e.ay;
    e.opacity = std::max(0, e.opacity - 1);
  }
  if (!play(e, hangs ? kPuffHang : kPuffRise)) e.gone = true;
}

// What it does once a stretch of walking is over.
int choose(const Enemy& e, const EnemyContext& c) {
  const bool up_on_something = c.player_y - c.cam_y < 0xA0 && c.player_grounded;
  if (c.player_bat || up_on_something) return BEAMS;
  // How much room there is in front of it, gate to gate.
  const int room = e.flip ? ROOM_W - px(e) : px(e);
  const bool facing_him = e.flip == (px(e) <= c.player_x);
  if (facing_him && room > 0x180) return LEAP_IN;
  if (facing_him && room > 0x140) return VOLLEY;
  if (facing_him ? room < 0xD0 : room > 0x50) return LEAP_BACK;
  return SPIT;
}

void prowl(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.step_s = 1;
    e.timer = 0x40;
  }
  if (!play(e, kWalk)) noise(c, e, sfx::WARG_GROWL);
  const int gap = std::abs(px(e) - c.player_x);
  if (gap < 0x68) e.backward = true;
  if (gap > 0x80) e.backward = false;
  if (gap > 0x30) e.flip = px(e) <= c.player_x;
  drift(e);
  e.vx = ahead(e, e.backward ? -FX(0.5) : FX(0.5));
  if (--e.timer == 0) go(e, choose(e, c));
}

void leap(Enemy& e, EnemyContext& c, bool forward) {
  switch (e.step_s) {
    case 0:
      if (!play(e, kCrouch)) next(e);
      break;
    case 1:
      e.vy = -FX(6);
      e.vx = ahead(e, forward ? FX(2.5) : -FX(2.5));
      e.step_s = 2;
      [[fallthrough]];
    case 2: {
      drift(e);
      e.vy += 0x3800;
      const int deep = py(e) + (kFeet.loaded() ? kFeet[1] : 0x20) - FLOOR;
      if (deep < 0) break;
      e.y -= fx_from_int(deep);
      e.vx = e.vy = 0;
      noise(c, e, sfx::START_SLAM_B);
      if (c.shake) *c.shake = true;
      next(e);
      break;
    }
    default:
      if (!play(e, kLanded)) go(e, PROWL);
      break;
  }
}

void spit_fire(Enemy& e, EnemyContext& c) {
  c.sfx(sfx::B07_STOMP);
  c.sfx(sfx::WARG_ATTACK);
  Enemy f = shot(c, e, EnemyKind::CerberusFire, "cerberus_fire", FIRE_ID, e.cycle);
  f.x += ahead(e, fx_from_int(0x18));
  emit(c, f);
}

void beams(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      if (!play(e, kAim)) next(e);
      break;
    case 1:
      if (play(e, kRear)) break;
      noise(c, e, sfx::WARG_ATTACK);
      noise(c, e, sfx::SHAFT_FIRE_ATTACK);
      e.timer = 0x80;
      next(e);
      break;
    case 2:
      if (e.timer % 4 == 0)
        for (int h = 0; h < HEADS; ++h) {
          Enemy b = shot(c, e, EnemyKind::CerberusBeam, "cerberus_beam", BEAM_ID, h);
          b.x += fx_from_int(e.flip ? -kMouths[size_t(h * 2)] : kMouths[size_t(h * 2)]);
          b.y += fx_from_int(kMouths[size_t(h * 2 + 1)]);
          emit(c, b);
        }
      if (--e.timer == 0) ++e.step_s;
      break;
    default:
      if (play(e, kBeamsDone)) go(e, PROWL);  // cut short on its first picture, as the original
      break;
  }
}

void die(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.hitbox_state = 0;
      raise(c, LairFight::DYING);
      noise(c, e, sfx::WARG_DEATH_HOWL);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (c.timer % 8 == 0) {
        noise(c, e, sfx::EXPLODE_B);
        const int dx = (c.rnd() & 0x3F) - 0x20, dy = (c.rnd() & 0x1F) - 0xC;
        emit(c, puff(1, px(e) + dx, py(e) + dy, e.z + 1));
      }
      if (play(e, kDie)) break;
      noise(c, e, sfx::BOSS_LARGE_FLAMES);
      e.timer = 0x50;
      e.step_s = 2;
      break;
    case 2: {
      const int dx = (c.rnd() & 0x3F) - 0x20 + (e.flip ? -0xC : 0xC);
      emit(c, puff(2, px(e) + dx, py(e) + 0x18, e.z + 1));
      if (--e.timer) break;
      e.frame = 0;
      e.step_s = 3;
      break;
    }
    case 3:
      raise(c, LairFight::DOWN);
      e.step_s = 4;
      break;
    default:
      break;
  }
}

void update_boss(Enemy& e, EnemyContext& c) {
  if (e.defeated && e.step != DYING) go(e, DYING);
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(BOSS_ID);
      e.anim_set = in ? in->at(0) : OVL | 2;
      e.palette = in ? in->at(3) : 0x200;
      go(e, WAIT);
      [[fallthrough]];
    }
    case WAIT:
      play(e, kSleep);
      if (on(c, LairFight::AWAKE)) go(e, PROWL);
      break;
    case PROWL: prowl(e, c); break;
    case LEAP_IN: leap(e, c, true); break;
    case LEAP_BACK: leap(e, c, false); break;
    case BEAMS: beams(e, c); break;
    case VOLLEY:
      if (e.step_s == 0) {
        e.step_s = 1;
        e.sub = 8;
      }
      if (!play(e, kVolley) && --e.sub == 0) go(e, PROWL);
      if (e.step == VOLLEY && ends_pair(e, 5)) {
        spit_fire(e, c);
        e.cycle = (e.cycle + 1) % HEADS;
      }
      break;
    case SPIT:
      if (!play(e, kSpit)) go(e, PROWL);
      if (e.step == SPIT && ends_pair(e, 3)) spit_fire(e, c);
      break;
    case DYING: die(e, c); break;
    default: break;
  }
  if (e.vx < 0) e.x = std::max(e.x, fx_from_int(NEAREST));
  else if (px(e) > FARTHEST) e.x = fx_from_int(FARTHEST);
  if (kBoxOf.loaded() && kBoxes.loaded() && size_t(e.frame) < kBoxOf.size()) {
    const size_t box = size_t(kBoxOf[size_t(e.frame)] * 4);
    e.off_back = kBoxes[box];
    e.off_y = kBoxes[box + 1];
    e.half_w = kBoxes[box + 2];
    e.half_h = kBoxes[box + 3];
  }
}

void update_fire(Enemy& e, EnemyContext& c) {
  if (on(c, LairFight::DYING)) { e.gone = true; return; }
  if (e.defeated) {
    emit(c, make_explosion(px(e), py(e), 1, e.z));
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    e.step = 1;
    e.vx = ahead(e, FX(6));
  }
  drift(e);
  play(e, kFires.data() + e.params * 12);
}

// A burst of light that flies slantwise up; as it goes out it sets off
// another from where it has got to.
void update_beam(Enemy& e, EnemyContext& c) {
  if (on(c, LairFight::DYING)) { e.gone = true; return; }
  if (e.step == 0) {
    e.step = 1;
    e.scale_x = 0x80;
    e.rotate = -0x280;
    e.palette = kBeamColours.loaded() ? kBeamColours[size_t(e.params)] : 0x2E4;
    const int way = e.flip ? -0x180 : -0x680;
    e.vx = icos(way) * 6 * 16;
    e.vy = isin(way) * 6 * 16;
  }
  drift(e);
  if (!play(e, kBeam)) e.gone = true;
  if (ends_pair(e, 8)) {
    Enemy n = shot(c, e, EnemyKind::CerberusBeam, "cerberus_beam", BEAM_ID, e.params);
    n.z = e.z;
    emit(c, n);
  }
}

// The fire behind the room, and the fight's course: he comes in, the gates
// shut, the boss wakes. e.alpha and e.spin are the glow's red and green.
void update_blaze(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.step = 1;
    e.alpha = 0xFF;
    c.sfx(sfx::BOSS_LARGE_FLAMES);
  }
  const int x = c.player_x;
  if (!on(c, LairFight::AWAKE)) {
    if (c.timer % 95 == 0) c.sfx(sfx::BOSS_LARGE_FLAMES);
    if (on(c, LairFight::SHUT) && x > 0x80 && x < 0x180) raise(c, LairFight::AWAKE);
    if (x > 0x40 && x < 0x1C0) raise(c, LairFight::SHUT);
  }
  if (on(c, LairFight::DYING)) {
    e.alpha = std::max(0, e.alpha - 4);
    e.spin = std::max(0, e.spin - 4);
    return;
  }
  e.timer += 0x100;
  e.spin = std::abs(icos(e.timer)) * 128 >> 12;
  if (c.timer % 4 == 0) emit(c, puff(0, (c.rnd() & 0x3F) + 10, 0xB0, 0x10));
}

// A stone gate at one end: it drops and bounces once he is in; once the
// prize is out it grinds back up, dust falling (e.path: x, y a speck).
void update_gate(Enemy& e, EnemyContext& c) {
  const bool right = e.params & 1;
  const std::string side = right ? "1" : "0";
  const auto swap = [&](const std::string& n) { if (c.tile_swaps) c.tile_swaps->push_back(n + side); };
  enum : int { HANG = 1, FALL, STAND, RISE, SETTLE, OVER };
  switch (e.step) {
    case 0:
      e.anim_set = OVL | 1;
      e.palette = 0;
      e.frame = right ? 6 : 5;
      e.z = 0x6A;
      e.x = fx_from_int(right ? 0x1FA : 6);
      e.step = HANG;
      break;
    case HANG:
      if (on(c, LairFight::SHUT)) e.step = FALL;
      break;
    case FALL: {
      drift(e);
      e.vy += FX(0.5);
      constexpr int REST = 0xA0 - 0x22;  // its foot on the passage's floor
      if (py(e) < REST) break;
      e.y -= fx_from_int(py(e) - REST);  // (what is over a whole px stays, and settles it)
      e.vy = -e.vy / 4;
      noise(c, e, sfx::EXPLODE_B);
      emit(c, make_intense_explosion(px(e) - 8 + (c.rnd() & 7) * 2, py(e) + 0x20, 0x10, e.z));
      if (e.vy <= -FX(0.125)) break;
      swap("cerberus_shut_");
      e.step = STAND;
      break;
    }
    case STAND:
      if (on(c, LairFight::PRIZE)) {
        e.step = RISE;
        e.sub = 0;
      }
      break;
    case RISE:
      e.y -= FX(0.25);
      if (c.timer & 1) {
        const int dx = (c.rnd() & 0xF) - 8;
        e.path.insert(e.path.end(), {px(e) + dx, 0x5C});
      }
      for (; e.sub < 4 && e.sub < (0x7A - py(e)) >> 4; ++e.sub) swap("cerberus_open" + std::to_string(e.sub) + "_");
      e.timer = 0x20;
      if (py(e) < 0x3A) e.step = SETTLE;
      break;
    case SETTLE:
      if (--e.timer <= 0) e.step = OVER;
      break;
    default:
      e.path.clear();
      break;
  }
  size_t keep = 0;
  for (size_t k = 0; k + 1 < e.path.size(); k += 2) {
    const int y = e.path[k + 1] + 2;
    if (y > 0xA0) continue;
    const int x = e.path[k];
    e.path[keep++] = x;
    e.path[keep++] = y;
  }
  e.path.resize(keep);
}

}  // namespace

void update_cerberus_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::Cerberus: return update_boss(e, c);
    case EnemyKind::CerberusFire: return update_fire(e, c);
    case EnemyKind::CerberusBeam: return update_beam(e, c);
    case EnemyKind::CerberusBlaze: return update_blaze(e, c);
    case EnemyKind::CerberusPuff: return update_puff(e, c);
    case EnemyKind::LairGate: return update_gate(e, c);
    default: return;
  }
}

}  // namespace rq
