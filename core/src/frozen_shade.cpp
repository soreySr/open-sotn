// The Frozen Shade (frozen_shade.h). Behaviour as the original's (decomp:
// src/st/no4/e_frozen_shade.c); its animations, drift offsets, the wind's
// spreads and the crystal's and icicles' shapes are no4.shade_* game tables.
#include "requiem/frozen_shade.h"

#include <algorithm>
#include <cstdlib>
#include "requiem/anim_pairs.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {
namespace {

const GameTable<uint8_t> kIdle("no4.shade_idle", 16);
const GameTable<uint8_t> kCrystal("no4.shade_crystal", 16);    // turning into the crystal
const GameTable<uint8_t> kWind("no4.shade_wind", 8);           // blowing
const GameTable<uint8_t> kWindEnd("no4.shade_wind_end", 20);
const GameTable<uint8_t> kTurn("no4.shade_turn", 20);           // turning round
const GameTable<int32_t> kFlakeDx("no4.shade_flake_dx", 8);     // a flake's drift a frame (16.16), by its spread
const GameTable<int32_t> kFlakeDy("no4.shade_flake_dy", 8);
const GameTable<uint8_t> kFlakeSpread("no4.shade_flake_spread", 16);  // the spread of the n-th flake made
const GameTable<int16_t> kDriftDy("no4.shade_drift_dy", 8);     // where about its home it drifts toward
const GameTable<int16_t> kDriftDx("no4.shade_drift_dx", 8);
const GameTable<int16_t> kCrystalCorners("no4.shade_crystal_corners", 54);  // 18 (x, y, z)
const GameTable<uint8_t> kCrystalFaces("no4.shade_crystal_faces", 64);      // 16 faces' corner numbers
const GameTable<int16_t> kCrystalNormals("no4.shade_crystal_normals", 48);  // the faces' facing (x, y, z)
const GameTable<int16_t> kIcicleAtX("no4.shade_icicle_at_x", 4);
const GameTable<int16_t> kIcicleAtY("no4.shade_icicle_at_y", 4);
const GameTable<int16_t> kIcicleCorners("no4.shade_icicle_corners", 30);    // 10 (x, y, z)
const GameTable<uint8_t> kIcicleFaces("no4.shade_icicle_faces", 32);        // 8 faces
const GameTable<int16_t> kIcicleNormals("no4.shade_icicle_normals", 24);
const GameTable<int16_t> kShardTurn("no4.shade_shard_turn", 8);   // a shattered icicle's pieces: their headings
const GameTable<int16_t> kShardSpeed("no4.shade_shard_speed", 8); // and speeds

constexpr int SHADE_ID = 0x063, OVL = 0x8000;

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
int play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs); }
void go(Enemy& e, int step) { e.step = step; e.step_s = 0; e.pose = e.pose_timer = 0; }
void emit(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }

// Turns `from` toward `to` by at most `step` (angles of 0x1000 a turn).
int turn_toward(int from, int to, int step) {
  const int d = ((to - from + 0x800) & 0xFFF) - 0x800;
  if (d > step) return (from + step) & 0xFFF;
  if (d < -step) return (from - step) & 0xFFF;
  return to & 0xFFF;
}
// A velocity `speed` along `angle` (the original's speed units: 16 = 1/4096 px).
fx along_x(int angle, int speed) { return fx(int64_t(icos(angle)) * speed / 16); }
fx along_y(int angle, int speed) { return fx(int64_t(isin(angle)) * speed / 16); }

// The wind's flakes (and, when it melts, the specks rising from it): 32,
// kept in the shade's path, a run of numbers each.
namespace flake {
enum : int { X, Y, SPREAD, SIZE, GROUP, LINK, WAIT, MODE, R, G, B, SHOWN, STRIDE };
constexpr int COUNT = 32;
constexpr int IDLE = 0xFF;      // WAIT: not in use
constexpr int MELT_SLICE = 2, SPECK = 4;  // MODE: a melting slice; a rising speck
}  // namespace flake

// The shade's state in the original's terms.
//   alpha: opacity cycle          turn: heading while drifting
//   turn_left: heading wanted     crawl: drift frames
//   anchor: countdown             attack_timer: frames into an attack
//   spin: the crystal's turn      delay: frames alive
//   sub: wind (0 none, 1 blowing, 2 dying down)
//   cycle: flakes made            mail: flakes laid to rest
//   timer2: glass sound beat      timer: the first icicle's place
//   death_x, death_y: home
enum : int { SETUP, DRIFT, TURN, BLOW, MELT, ICICLES };

int* flake_at(Enemy& e, int i) { return &e.path[size_t(i * flake::STRIDE)]; }
const int* flake_at(const Enemy& e, int i) { return &e.path[size_t(i * flake::STRIDE)]; }

void tint(int* f, int r, int g, int b) {
  f[flake::R] = r;
  f[flake::G] = g;
  f[flake::B] = b;
}

// Its crystals: the eight boxes that carry the wind's sting about.
Enemy* crystal(EnemyContext& c, const Enemy& e, int n) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == EnemyKind::FrozenShadeCrystal && o.tag == e.tag && o.params == n) return &o;
  return nullptr;
}

void drift(Enemy& e, const EnemyContext& c) {
  if ((e.crawl & 0x1F) == 0) {
    const int k = c.rnd() & 7;
    const int dy = e.death_y + kDriftDy[k] - py(e), dx = e.death_x + kDriftDx[k] - px(e);
    e.turn_left = iatan2(dy, dx);
  }
  ++e.crawl;
  e.turn = turn_toward(e.turn, e.turn_left, 0x40);
  e.x += icos(e.turn) * 8;  // half a pixel a frame
  e.y += isin(e.turn) * 8;
}

void ease_vy(Enemy& e) {
  if (e.vy < 0) e.vy += 0x200;
  else if (e.vy > 0) e.vy -= 0x200;
}

// A flake starts again from its mouth.
void make_flake(Enemy& e, int* f) {
  f[flake::GROUP] = e.cycle;
  f[flake::SPREAD] = kFlakeSpread[e.cycle];
  f[flake::GROUP] &= 3;
  f[flake::SIZE] = 0;
  f[flake::LINK] = 0;
  tint(f, 0x40, 0x40, 0xC0);
  f[flake::SHOWN] = 1;
  f[flake::MODE] = 0;
  f[flake::Y] = e.y - fx_from_int(7);
  f[flake::X] = e.x + fx_from_int(e.flip ? 14 : -14);
  e.cycle = (e.cycle + 1) & 0xF;
}

// The wind, every frame it lasts: flakes drift out growing and fading; a
// quarter of the young ones, in turn, carry a crystal's box; one that hits
// Alucard vanishes and waits to start again.
void blow_flakes(Enemy& e, EnemyContext& c) {
  using namespace flake;
  if (e.sub != 2) {
    if ((e.timer2 & 0x1F) == 0) noise(c, e, sfx::GLASS_SHARDS);
    ++e.timer2;
  }
  int carried = 0;
  for (int i = 0; i < COUNT; ++i) {
    int* f = flake_at(e, i);
    if (f[WAIT] == 0) {
      if (f[MODE] != 0) continue;
      f[X] += e.flip ? kFlakeDx[f[SPREAD]] : -kFlakeDx[f[SPREAD]];
      f[Y] += kFlakeDy[f[SPREAD]] - (f[SIZE] << 10);
      ++f[SIZE];
      tint(f, (f[R] - 1) & 0xFF, (f[G] - 1) & 0xFF, (f[B] - 3) & 0xFF);
      if (f[LINK]) {
        Enemy* box = crystal(c, e, f[LINK] - 1);
        if (box && box->hit_flags) {  // it struck: may strike again
          box->immune_for.fill(0);
          f[SHOWN] = 0;
          f[WAIT] = 0x40 - f[SIZE];
          continue;
        }
      }
      f[LINK] = 0;
      if (f[GROUP] == (e.delay & 3) && f[SIZE] < 0x30 && carried < 8) {
        if (Enemy* box = crystal(c, e, carried)) {
          box->x = f[X];
          box->y = f[Y];
          box->half_w = f[SIZE] / 8 + 1;
          box->half_h = f[SIZE] / 5 + 1;
        }
        f[LINK] = ++carried;
      }
      if (f[SIZE] == 0x40) {
        f[SHOWN] = 0;
        f[WAIT] = 1;
      }
    } else if (f[WAIT] != IDLE) {
      if ((e.sub == 2 || e.defeated) && f[MODE] == 0) {  // the wind is over: lay it to rest
        f[WAIT] = IDLE;
        if (int(e.mail) >= 0x1F) {
          e.sub = 0;
          e.flags |= eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
        } else {
          ++e.mail;
        }
        continue;
      }
      if (--f[WAIT] == 0) make_flake(e, f);
    }
  }
  for (int n = carried; n < 8; ++n)
    if (Enemy* box = crystal(c, e, n)) {
      if (e.sub) box->half_w = 0;
      else box->gone = true;
    }
}

void start_blowing(Enemy& e, EnemyContext& c) {
  int boxes = 0;
  if (c.everyone)
    for (const Enemy& o : *c.everyone)
      if (!o.gone && (o.kind == EnemyKind::FrozenShadeCrystal || o.kind == EnemyKind::FrozenShadeIcicle ||
                      o.kind == EnemyKind::FrozenShadeIcicleTip))
        ++boxes;
  if (boxes > 24) {  // no room for its eight boxes: icicles instead
    e.step = ICICLES;
    e.attack_timer = 0;
    return;
  }
  for (int n = 0; n < 8; ++n) {
    Enemy box;
    box.kind = EnemyKind::FrozenShadeCrystal;
    box.x = e.x;
    box.y = e.y;
    box.tag = e.tag;
    box.params = n;
    box.z = e.z;
    box.half_w = 0;
    box.half_h = 0;
    box.flags = 0;
    if (c.defs) {
      for (const auto& [name, def] : *c.defs)
        if (name == "frozen_shade_crystal") {
          const Enemy d = make_enemy(def, px(e), py(e));
          box.contact_damage = d.contact_damage;
          box.element = d.element;
          box.hp = d.hp;
          box.max_hp = d.max_hp;
          box.hitbox_state = d.hitbox_state | 6;
          box.flags = d.flags & ~(eflag::COUNTS_KILL | eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF);
        }
    }
    box.half_w = 0;
    emit(c, box);
  }
  go(e, BLOW);
  noise(c, e, sfx::UI_SUBWEAPON_TINK);
  e.spin = 0;
  e.attack_timer = 0;
}

void drifting(Enemy& e, EnemyContext& c) {
  play(e, kIdle);
  const int dx = std::abs(px(e) - c.player_x), side = c.player_x - px(e);
  if (dx < 0x10 || (side < 0 && e.flip) || (side >= 0 && !e.flip)) go(e, TURN);
  if (((px(e) - c.cam_x) & 0x100) == 0 && --e.anchor == 0) {
    if (dx < 0x60 && std::abs(py(e) - c.player_y) < 0x40 && (c.rnd() & 3)) {
      start_blowing(e, c);
    } else {
      e.step = ICICLES;
      e.attack_timer = 0;
    }
  }
  drift(e, c);
}

void turning(Enemy& e, EnemyContext& c) {
  play(e, kTurn);
  if (std::abs(px(e) - c.player_x) > 0x10) {
    const bool right_of_him = px(e) > c.player_x;
    const bool done = right_of_him == e.flip ? e.pose == 5 : e.pose == 1;
    if (done) {
      if (right_of_him == e.flip) e.flip = !e.flip;
      go(e, DRIFT);
      play(e, kIdle);
    }
  }
  drift(e, c);
}

void blowing(Enemy& e, EnemyContext& c) {
  using namespace flake;
  if (e.step_s == 0) {
    ease_vy(e);
    const bool more = play(e, kCrystal) != 0;
    e.aux_state = e.attack_timer++;  // the crystal's age, for its picture
    e.spin += 0x20;
    if (!more) {
      e.step_s = 1;
      e.pose = e.pose_timer = 0;
      e.anchor = 0x80;
      e.timer2 = 0;
      e.sub = 1;
      e.cycle = 0;
      e.mail = 0;
      e.vy = 0;
      e.vx = e.flip ? -FX(0.75) : FX(0.75);
      e.flags &= ~(eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF);
      for (int i = 0; i < COUNT; ++i) flake_at(e, i)[WAIT] = i * 2 + 1;
    }
  } else if (e.step_s == 1) {
    play(e, kWind);
    if (e.vx != 0) e.vx += e.flip ? 0x600 : -0x600;
    if (--e.anchor == 0) {
      e.step_s = 2;
      e.pose = e.pose_timer = 0;
      e.sub = 2;
    }
    e.x += e.vx;  // it moves twice a frame while it blows
    e.y += e.vy;
  } else if (!play(e, kWindEnd)) {
    go(e, DRIFT);
    e.turn = 0xC00;
    e.anchor = (c.rnd() & 0x1F) + 0x80;
  }
  e.x += e.vx;
  e.y += e.vy;
}

void calling_icicles(Enemy& e, EnemyContext& c) {
  play(e, kIdle);
  if (e.step_s == 0) {
    ease_vy(e);
    if (++e.attack_timer > 0x40) {
      e.attack_timer = 0;
      e.timer = c.rnd() & 3;
      noise(c, e, sfx::TINK_JINGLE);
      e.step_s = 1;
    }
  } else {
    if (++e.attack_timer == 1) {
      int at = e.timer;
      for (int i = 0; i < 3; ++i) {
        Enemy ice;
        ice.kind = EnemyKind::FrozenShadeIcicle;
        ice.x = e.x + fx_from_int(kIcicleAtX[at]);
        ice.y = e.y + fx_from_int(kIcicleAtY[at]);
        ice.params = i;
        ice.tag = e.tag;
        ice.anchor = e.tag * 4 + i;
        ice.z = e.z;
        ice.flags = 0;
        ice.hitbox_state = 0;
        emit(c, ice);
        at = (at + 1) & 3;
      }
    }
    if (e.attack_timer >= 0x40) {
      e.anchor = (c.rnd() & 0x1F) + 0x80;
      go(e, DRIFT);
    }
  }
  e.x += e.vx;
  e.y += e.vy;
}

// Beaten: it screams, holds a moment, then its body melts away from the
// bottom up, sending up specks (frozen_shade_melt draws the slices).
void melting(Enemy& e, EnemyContext& c) {
  using namespace flake;
  if (e.step_s == 0) {
    e.frame = 9;
    e.anchor = 0x10;
    c.sfx(sfx::FROZEN_SHADE_SCREAM);
    e.step_s = 1;
  } else if (e.step_s == 1) {
    if (e.anchor != 0) {
      --e.anchor;
    } else {
      for (int i = 0; i < COUNT; ++i) {
        int* f = flake_at(e, i);
        if (f[MODE]) f[SHOWN] = 0;
      }
      // Two unshown flakes become the body's slices.
      int slices = 0;
      for (int i = 0; i < COUNT && slices < 2; ++i) {
        int* f = flake_at(e, i);
        if (f[SHOWN]) continue;
        f[MODE] = MELT_SLICE;
        f[SHOWN] = 1;
        ++slices;
      }
      if (slices == 2) {
        c.sfx(sfx::GLASS_SHARDS);
        e.frame = 0;
        e.step_s = 2;
      }
    }
  } else {
    const int t = e.anchor++;  // the slices' shapes count frames melted (frozen_shade_melt)
    const ShadeMelt m = frozen_shade_melt(e);
    if (t < 0x40) {
      for (int i = 0; i < COUNT; ++i) {
        int* f = flake_at(e, i);
        if (f[SHOWN] || (f[MODE] == 0 && f[WAIT] != IDLE)) continue;
        const int wide = (m.bottom_r + m.top_r) - (m.bottom_l + m.top_l);
        f[X] = fx_from_int((m.bottom_l + m.top_l) / 2 + c.rnd() * wide / 0x200);
        f[Y] = fx_from_int((m.bottom + m.cut) / 2);
        f[MODE] = SPECK;
        f[SPREAD] = f[SIZE] = 0;
        tint(f, 0x40, 0x40, 0xC0);
        f[SHOWN] = 1;
        break;
      }
    }
    if (e.anchor > 0x50) e.gone = true;
  }
  for (int i = 0; i < COUNT; ++i) {
    int* f = flake_at(e, i);
    if (f[MODE] != SPECK) continue;
    f[Y] -= FX(2);
    tint(f, (f[R] - 2) & 0xFF, (f[G] - 2) & 0xFF, (f[B] - 6) & 0xFF);
    if (f[R] == 0) f[SHOWN] = 0;
  }
}

void update_shade(Enemy& e, EnemyContext& c) {
  using namespace flake;
  ++e.delay;
  if (e.step != SETUP && !e.defeated) {
    ++e.alpha;
    e.opacity = (e.alpha & 0x40) ? (e.alpha & 0x3F) + 0x40 : 0x80 - (e.alpha & 0x3F);
  }
  if (e.defeated && e.step != MELT) go(e, MELT);
  if (e.sub) blow_flakes(e, c);
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(SHADE_ID);
      e.anim_set = in ? in->at(0) : OVL | 7;
      e.frame = in ? in->at(1) : 1;
      e.palette = (in ? in->at(3) : 0) + e.params;
      e.opacity = 0x40;
      e.blend = 0x30;
      e.alpha = 0;
      e.flip = px(e) < c.player_x;
      e.turn = e.flip ? 0 : 0x800;
      e.death_x = px(e);
      e.death_y = py(e);
      e.anchor = 0x10;
      e.sub = 0;
      e.vy = FX(0.25);
      e.path.assign(size_t(COUNT * STRIDE), 0);
      for (int i = 0; i < COUNT; ++i) flake_at(e, i)[WAIT] = IDLE;
      e.step = DRIFT;
      break;
    }
    case DRIFT: drifting(e, c); break;
    case TURN: turning(e, c); break;
    case BLOW: blowing(e, c); break;
    case MELT: melting(e, c); break;
    default: calling_icicles(e, c); break;
  }
  if (e.frame >= 10 && e.frame < 18) {
    e.half_w = 6;
    e.half_h = 12;
    e.off_back = 4;
    e.off_y = 0;
  } else {
    e.half_w = 4;
    e.half_h = 20;
    e.off_back = 0;
    e.off_y = 12;
  }
}

// ---------------------------------------------------------------------------
// The icicles. state:
//   spin: turn about its length   turn: its lean
//   scale_x: girth                scale_y: length
//   timer: countdown / frames     turn_left: heading
//   death_x, death_y, pal2: its colour
//   aux_x, aux_y: where it sticks on Alucard
enum : int { I_SETUP, I_GROW, I_WAIT, I_AIM, I_FLY, I_SHATTER, I_STUCK };

const Enemy* shade_of(const EnemyContext& c, const Enemy& e) {
  if (!c.everyone) return nullptr;
  for (const Enemy& o : *c.everyone)
    if (!o.gone && o.kind == EnemyKind::FrozenShade && o.tag == e.tag) return &o;
  return nullptr;
}

void icicle_dims(Enemy& e, int r, int g, int b) {
  e.death_x = (e.death_x + r) & 0xFF;
  e.death_y = (e.death_y + g) & 0xFF;
  e.pal2 = (e.pal2 + b) & 0xFF;
}

// Breaks when struck down, or when its shade is beaten before it flies;
// one not yet grown just goes. True: it is gone.
bool icicle_breaks(Enemy& e, EnemyContext& c) {
  if (e.step >= I_SHATTER) return false;
  const Enemy* shade = shade_of(c, e);
  const bool shade_down = shade && shade->defeated && e.step != I_FLY;
  if (!e.defeated && !shade_down) return false;
  if (e.step < I_WAIT) {
    e.gone = true;
    return true;
  }
  e.step = I_SHATTER;
  e.timer = 0;
  e.turn_left = (e.turn + 0x400) & 0xFFF;
  e.hitbox_state = 0;
  c.sfx(sfx::DRA_GLASS_BREAK);
  return false;
}

// Made: its point comes with it, and it starts as a thin sliver.
void icicle_setup(Enemy& e, EnemyContext& c) {
  Enemy tip;
  tip.kind = EnemyKind::FrozenShadeIcicleTip;
  tip.x = e.x;
  tip.y = e.y;
  tip.tag = e.tag;
  tip.anchor = e.anchor;
  tip.z = e.z;
  tip.half_w = tip.half_h = 2;
  tip.hitbox_state = 0;
  tip.flags = 0;
  if (c.defs) {
    const auto def = c.defs->find("frozen_shade_icicle");
    if (def != c.defs->end()) {
      const Enemy d = make_enemy(def->second, px(e), py(e));
      tip.contact_damage = e.contact_damage = d.contact_damage;
      tip.element = e.element = d.element;
      e.hp = d.hp;
      e.max_hp = d.max_hp;
      e.half_w = d.half_w;
      e.half_h = d.half_h;
      e.flags = d.flags & ~(eflag::COUNTS_KILL | eflag::DROP_A | eflag::DROP_B);
      tip.flags = e.flags & ~(eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF);
    }
  }
  emit(c, tip);
  e.hitbox_state = 0;
  e.spin = e.turn = 0;
  e.scale_y = 0x1200;
  e.scale_x = 0;
  e.timer = 0;
  e.death_x = e.death_y = e.pal2 = 0x10;
  e.step = I_GROW;
}

void update_icicle(Enemy& e, EnemyContext& c) {
  if (e.hit_flags & 0x80) {  // it struck Alucard: it sticks to him
    e.aux_x = px(e) - c.player_x;
    e.aux_y = py(e) - c.player_y;
    e.timer = 0;
    e.step = I_STUCK;
  }
  if (icicle_breaks(e, c)) return;
  if (e.step == I_SETUP) return icicle_setup(e, c);
  if (e.step >= I_SHATTER) {  // fading away, in pieces or on him
    if (e.step == I_STUCK) {
      e.x = fx_from_int(c.player_x + int(e.aux_x));
      e.y = fx_from_int(c.player_y + int(e.aux_y));
    }
    if (++e.timer >= 0x20) e.gone = true;
    else icicle_dims(e, -1, -2, -4);
    return;
  }
  e.spin += 0x20;  // it turns about its length the whole time
  if (e.step == I_GROW) {
    e.scale_y -= 0x80;
    e.scale_x += 0x78;
    icicle_dims(e, 1, 3, 7);
    if (++e.timer > 0x10) {
      e.step = I_WAIT;
      e.timer = e.params * 0x18 + 0x20;  // they fly one after another
      e.hitbox_state = 0xE;
    }
  } else if (e.step == I_WAIT) {
    if (--e.timer == 0) {
      e.step = I_AIM;
      e.timer = 0;
      e.turn_left = (iatan2(c.player_y - py(e), c.player_x - px(e)) - 0x400) & 0xFFF;
    }
  } else if (e.step == I_AIM) {
    e.turn = turn_toward(e.turn, e.turn_left, 0x40);
    if (e.turn != e.turn_left) return;
    e.step = I_FLY;
    noise(c, e, sfx::UI_SUBWEAPON_TINK);
    e.timer = 8;
    e.turn_left = (e.turn_left + 0x400) & 0xFFF;
  } else if (e.timer > 0) {
    --e.timer;
  } else {
    e.vx = along_x(e.turn_left, 0x600);
    e.vy = along_y(e.turn_left, 0x600);
    e.x += e.vx;
    e.y += e.vy;
  }
}

// Its point: 24 px out along the icicle's lean, the part that hurts.
void update_icicle_tip(Enemy& e, EnemyContext& c) {
  const Enemy* ice = nullptr;
  if (c.everyone)
    for (const Enemy& o : *c.everyone)
      if (!o.gone && o.kind == EnemyKind::FrozenShadeIcicle && o.anchor == e.anchor) ice = &o;
  if (!ice) {
    e.gone = true;
    return;
  }
  e.step = 1;
  const int lean = (ice->turn + 0x400) & 0xFFF;
  e.hitbox_state = ice->hitbox_state ? ice->hitbox_state | 1 : 0;
  e.x = ice->x + along_x(lean, 0x1800);
  e.y = ice->y + along_y(lean, 0x1800);
}

// ---------------------------------------------------------------------------
// Shapes. A 3-D shape turned by `m` (4096 = 1), set 256 px before the eye
// at (ox, oy) as the original's (SetGeomScreen 256), each face shaded by how
// it faces three lights (the turned facing's x, y and z) weighed by
// `weights`, plus `ambient`, all of 4096.
struct Mat { int m[3][3]; };

Mat yaw(int a) {
  const int c = icos(a), s = isin(a);
  return {{{c, 0, s}, {0, 4096, 0}, {-s, 0, c}}};
}
Mat roll(int a) {
  const int c = icos(a), s = isin(a);
  return {{{c, -s, 0}, {s, c, 0}, {0, 0, 4096}}};
}
Mat times(const Mat& a, const Mat& b) {
  Mat r{};
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) {
      int64_t v = 0;
      for (int k = 0; k < 3; ++k) v += int64_t(a.m[i][k]) * b.m[k][j];
      r.m[i][j] = int(v >> 12);
    }
  return r;
}
void turned(const Mat& m, const int (&v)[3], int64_t (&out)[3]) {
  // Each row of the turn weighs the point's three parts.
  for (int row = 0; row < 3; ++row) {
    int64_t sum = 0;
    for (int part = 0; part < 3; ++part) sum += int64_t(m.m[row][part]) * v[part];
    out[row] = sum >> 12;
  }
}

struct Shape {
  const GameTable<int16_t>* corners;
  const GameTable<uint8_t>* faces;
  const GameTable<int16_t>* normals;
  int count;
};

void add_shape(std::vector<ShadePolygon>& out, const Shape& s, const Mat& light, const Mat& shape, int ox, int oy,
               const int (&weights)[3], const int (&ambient)[3], const int (&base)[3], int shift = 0,
               int shift_angle = 0, int shard = -1) {
  for (int f = 0; f < s.count; ++f) {
    ShadePolygon p;
    for (int k = 0; k < 4; ++k) {
      const int n = (*s.faces)[f * 4 + k];
      const int v[3] = {(*s.corners)[n * 3], (*s.corners)[n * 3 + 1], (*s.corners)[n * 3 + 2]};
      int64_t t[3];
      turned(shape, v, t);
      const int64_t z = t[2] + 0x100;
      p.x[k] = ox + int(z > 0 ? t[0] * 256 / z : 0);
      p.y[k] = oy + int(z > 0 ? t[1] * 256 / z : 0);
    }
    const int nv[3] = {(*s.normals)[f * 3], (*s.normals)[f * 3 + 1], (*s.normals)[f * 3 + 2]};
    int64_t l[3];
    turned(light, nv, l);
    for (int64_t& x : l) x = std::clamp<int64_t>(x, 0, 0x7FFF);
    const int64_t lit = weights[0] * l[0] + weights[1] * l[1] + weights[2] * l[2];
    uint8_t rgb[3];
    for (int ch = 0; ch < 3; ++ch) {
      const int64_t level = std::clamp<int64_t>(ambient[ch] + (lit >> 12), 0, 0x7FFF);
      rgb[ch] = uint8_t(std::clamp<int64_t>(base[ch] * level >> 12, 0, 255));
    }
    p.r = rgb[0];
    p.g = rgb[1];
    p.b = rgb[2];
    if (shard >= 0) {  // a shattered piece, thrown out
      const int a = (shift_angle + kShardTurn[f]) & 0xFFF, speed = kShardSpeed[f] * shift;
      const int dx = fx_floor(along_x(a, speed)), dy = fx_floor(along_y(a, speed));
      for (int k = 0; k < 4; ++k) {
        p.x[k] += dx;
        p.y[k] += dy;
      }
    }
    out.push_back(p);
  }
}

void diamond(ShadePolygon& p, const int* f) {
  using namespace flake;
  const int x = fx_floor(f[X]), y = fx_floor(f[Y]);
  const int w = f[SIZE] / 16 + 2, h = f[SIZE] / 4 + 2;
  p.x[0] = p.x[3] = x;
  p.x[1] = x + w;
  p.x[2] = x - w;
  p.y[1] = p.y[2] = y;
  p.y[0] = y - h;
  p.y[3] = y + h;
}

}  // namespace

void update_frozen_shade_entity(Enemy& e, EnemyContext& c) {
  if (e.kind == EnemyKind::FrozenShade) return update_shade(e, c);
  if (e.kind == EnemyKind::FrozenShadeIcicle) return update_icicle(e, c);
  if (e.kind == EnemyKind::FrozenShadeIcicleTip) return update_icicle_tip(e, c);
  e.step = 1;  // a crystal: its shade moves it and sizes its box
}

ShadeMelt frozen_shade_melt(const Enemy& e) {
  ShadeMelt m;
  if (e.kind != EnemyKind::FrozenShade || e.step != MELT || e.step_s != 2) return m;
  const int x = px(e), y = py(e);
  const int n = e.anchor;  // frames melted
  m.shown = true;
  m.upper_shown = n <= 0x30;
  m.left = e.flip ? x - 9 : x - 7;
  m.top = y - 0x10;
  const int rose = std::min(n, 0x30);
  m.cut = y + 0x20 - rose;
  m.cut_v = 0x30 - rose;
  const int spread_top = std::max(0, n - 0x30);
  m.top_l = m.left - spread_top;
  m.top_r = m.left + 0x10 + spread_top;
  const int spread_bottom = std::min(n, 0x20);
  m.bottom_l = m.left - spread_bottom;
  m.bottom_r = m.left + 0x10 + spread_bottom;
  const int sank = std::max(0, n - 0x20);
  m.bottom = y + 0x20 - sank;
  m.bottom_v = 0x30 - sank;
  m.bottom_shade = n <= 0x20 ? 0x80 - 4 * spread_bottom : 0;
  return m;
}

void frozen_shade_polygons(const Enemy& e, std::vector<ShadePolygon>& out) {
  if (e.gone) return;
  if (e.kind == EnemyKind::FrozenShade) {
    using namespace flake;
    // The crystal, while it forms.
    if (e.step == BLOW && e.step_s == 0) {
      const int j = e.aux_state;
      const int k = std::min(j, 0x10);
      const int base[3] = {k * 2, k * 3, k * 4};
      const int size = j < 0x30 ? 0x1000 : j > 0x40 ? 0 : (0x40 - j) * 0x100;
      const Mat turn = yaw(e.spin);
      Mat shape = turn;
      for (auto& row : shape.m)
        for (int& v : row) v = int(int64_t(v) * size >> 12);
      const Shape s{&kCrystalCorners, &kCrystalFaces, &kCrystalNormals, 16};
      const size_t first = out.size();
      add_shape(out, s, turn, shape, px(e) + (e.flip ? 1 : -1), py(e) + 0xC, {-0x400, 0x1000, 0x1800},
                {0x600, 0x600, 0x600}, base);
      // A glint runs over three of its faces as it sets.
      for (size_t f = 0; f < 16 && first + f < out.size(); ++f) {
        const bool glint = ((j == 0x24 || j == 0x25) && f == 9) || ((j == 0x26 || j == 0x27) && (f == 14 || f == 15)) ||
                           ((j == 0x28 || j == 0x29) && f == 12);
        if (glint) out[first + f].r = out[first + f].g = out[first + f].b = 0xFF;
      }
    }
    if (e.path.size() < size_t(COUNT * STRIDE)) return;
    for (int i = 0; i < COUNT; ++i) {
      const int* f = flake_at(e, i);
      if (!f[SHOWN] || (f[MODE] != 0 && f[MODE] != SPECK) || (f[MODE] == 0 && f[WAIT] != 0)) continue;
      ShadePolygon p;
      diamond(p, f);
      p.r = uint8_t(f[R]);
      p.g = uint8_t(f[G]);
      p.b = uint8_t(f[B]);
      out.push_back(p);
    }
    return;
  }
  if (e.kind == EnemyKind::FrozenShadeIcicle && e.step >= I_GROW) {
    const Mat light = times(roll(e.turn), yaw(e.spin));
    Mat shape = light;
    const int scale[3] = {e.scale_x, e.scale_y, e.scale_x};
    for (auto& row : shape.m)
      for (int j = 0; j < 3; ++j) row[j] = int(int64_t(row[j]) * scale[j] >> 12);
    const Shape s{&kIcicleCorners, &kIcicleFaces, &kIcicleNormals, 8};
    const int base[3] = {e.death_x, e.death_y, e.pal2};
    add_shape(out, s, light, shape, px(e), py(e), {-0x600, 0x600, 0x1000}, {0x600, 0x600, 0x800}, base,
              e.timer, e.turn_left, e.step == I_SHATTER ? 1 : -1);
  }
}

}  // namespace rq
