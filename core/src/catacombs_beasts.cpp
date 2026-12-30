// The Catacombs' larger creatures: the Bone Ark, Lossoth, the Discus Lord and
// the Hellfire Beast (decomp: src/st/cat). Our own implementation of the
// original's rules; every number it stores as data is a cat.* game table read
// from the disc. What they show besides plain pictures is drawn by
// render_beasts.cpp from the state kept here.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"
#include "enemy_tools.h"

namespace rq {
namespace {

using namespace tools;

constexpr int kDepth = 0x88;  // where the stage's creatures are drawn

fx ahead(const Enemy& e, fx v) { return e.flip ? v : -v; }
int ahead_px(const Enemy& e, int v) { return e.flip ? v : -v; }
void face(Enemy& e, const EnemyContext& c) { e.flip = !he_is_left(e, c); }
void at_px(Enemy& e, int x, int y) { e.x = fx_from_int(x); e.y = fx_from_int(y); }

// Five puffs of dust along the floor.
void dust(EnemyContext& c, const Enemy& e, int dx, int gap) {
  for (int k = 0; k < 5; ++k) {
    Enemy p = shade(e, EnemyKind::GreyPuff, k);
    p.flip = false;
    p.z = e.z + 1;
    at_px(p, px(e) + dx + k * gap, py(e) + 0x30);
    emit(c, p);
  }
}
void burst(EnemyContext& c, const Enemy& e) {
  for (Enemy& f : make_fire_burst(px(e), py(e), [&c] { return c.rnd(); })) emit(c, f);
}

// ---------------------------------------------------------------------------
// The Bone Ark (e_bone_ark.c): two skeletons bear an ark, from which a skull
// rises on a neck of four links; four more dangle below. The ark hangs between
// the points the bearers hold it at. When Alucard is close on its left all of
// them crouch, the skull takes aim, gathers a charge and fires; the kick
// throws its neck back. Only the skull's death destroys the ark: bearers can
// be beaten singly (the other then bears it at half the pace) and run off when
// the ark is gone.
namespace ark {
constexpr int ID = 0x2D, BEARER_ID = 0x2E, SHOT_ID = 0x2F, SET = 5;
const GameTable<int16_t> kAhead("cat.ark_ahead", 4), kGround("cat.ark_ground", 8), kCarry("cat.ark_carry", 16);
const GameTable<uint8_t> kWalk("cat.ark_walk", 10), kFlee("cat.ark_flee", 18), kFall("cat.ark_fall", 24);
const GameTable<uint8_t> kFly("cat.ark_shot", 18), kStorm("cat.ark_storm", 26);

// Notes passed between the parts (mail). To a bearer or the skull:
enum : uint32_t { DOWN = 1, FIRE = 2, SCATTER = 4 };
// and to the ark: who is ready to fire, and that its skull is gone.
constexpr uint32_t SKULL_AIMED = 1, SKULL_CHARGED = 8, ALL_READY = 0xF, SKULL_GONE = 0x100;
constexpr uint32_t bearer_ready(const Enemy& b) { return 1u << b.params; }

constexpr int NECK = 4;                        // links above, and links below
constexpr int kSwing = 0x18, kRest = 0x800, kUpright = 0x400;
constexpr fx kSag = FX(1.5), kPace = FX(0.375);

namespace body {
// anchor: the neck's sway; spin: how it swings; held: walking right; path:
// the eight links' x, y (16.16; the dangling ones first), then their drift.
enum : int { SETUP, WALK, CROUCH, CHARGE, KICK, DYING };

Enemy* bearer_of(Enemy& e, EnemyContext& c, int n) { return kin(c, e, EnemyKind::BoneArkBearer, n); }
int* link(Enemy& e, int n) { return &e.path[size_t(n) * 2]; }

void swing(Enemy& e, int low, int high, int by) {
  e.anchor += e.spin;
  if (e.anchor > high) e.spin = -by;
  if (e.anchor < low) e.spin = by;
}

// A link hangs from the one above on a short thread, keeping some of its way.
void dangle(Enemy& e) {
  fx from[2] = {e.x, e.y}, pull[2] = {0, 0};
  for (int n = 0; n < NECK; ++n) {
    int* at = link(e, n);
    int* drift = link(e, n + 2 * NECK);
    const fx was[2] = {at[0] - from[0], at[1] - from[1]};
    fx to[2] = {was[0] + pull[0], was[1] + pull[1] + kSag};
    const double reach = std::hypot(to[0] / 65536.0, to[1] / 65536.0);
    if (reach > 6)
      for (fx& v : to) v = fx(v * 4 / reach);
    for (int k = 0; k < 2; ++k) {
      at[k] = from[k] + to[k];
      drift[k] = pull[k] = was[k] - to[k];
      from[k] = at[k];
    }
  }
}

// The neck curves from the way the ark sways to the way the skull looks.
void raise(Enemy& e, const Enemy* skull) {
  const int root = e.anchor + e.rotate, look = (skull ? skull->turn : kRest) + e.rotate;
  const int bend[NECK] = {root - root / 4, root - 2 * (root / 4), look / 3, 2 * (look / 3)};
  int x = px(e), y = py(e);
  for (int n = 0; n < NECK; ++n) {
    x += icos(bend[n] & 0xFFF) * 4 >> 12;
    y -= isin(bend[n] & 0xFFF) * 4 >> 12;
    int* at = link(e, NECK + n);
    at[0] = fx_from_int(x);
    at[1] = fx_from_int(y);
  }
}

void hang(Enemy& e, EnemyContext& c) {
  const Enemy *left = bearer_of(e, c, 1), *right = bearer_of(e, c, 2);
  if (!left || !right) return;
  const auto hold = [](const Enemy& b) { return py(b) + kCarry[size_t(b.frame & 0xF)] - b.life; };
  const int across = px(*right) - px(*left), down = hold(*right) - hold(*left);
  at_px(e, (px(*left) + px(*right)) / 2 + 3, (hold(*left) + hold(*right)) / 2);
  e.rotate = iatan2(down, across);
}

void set_up(Enemy& e, EnemyContext& c) {
  dress(e, c, ID, SET);
  e.z = kDepth;
  e.hitbox_state = 0;
  e.frame = 0xD;
  e.anchor = kUpright;
  e.spin = -kSwing;
  e.timer = 0x100;
  e.path.assign(size_t(3 * NECK) * 2, 0);
  for (int n = 0; n < 2 * NECK; ++n) {
    link(e, n)[0] = e.x;
    link(e, n)[1] = e.y;
  }
  for (const int n : {2, 1}) {
    Enemy b = child_of(c, e, EnemyKind::BoneArkBearer, "bone_ark_skeleton", n);
    b.x += fx_from_int(n == 1 ? -0x18 : 0x16);
    b.z = e.z + 1 - n;
    emit(c, b);
  }
  Enemy s = child_of(c, e, EnemyKind::BoneArkSkull, "bone_ark");
  s.z = e.z + 2;
  emit(c, s);
}

void tell(Enemy& e, EnemyContext& c, uint32_t note, bool on) {
  for (Enemy* p : {bearer_of(e, c, 1), bearer_of(e, c, 2), kin(c, e, EnemyKind::BoneArkSkull)})
    if (p) p->mail = on ? p->mail | note : p->mail & ~note;
}
void march(Enemy& e, EnemyContext& c, bool right) {
  e.held = right;
  for (const int n : {1, 2})
    if (Enemy* b = bearer_of(e, c, n)) b->step_s = 0;
}

void blow_up(Enemy& e, EnemyContext& c) {
  noise(c, e, sfx::FM_THUNDER_EXPLODE);
  blast(c, e, 0, 1);
  for (const int n : {1, 2})
    if (Enemy* b = bearer_of(e, c, n)) b->mail |= SCATTER;
  for (int n = 0; n < 4; ++n) {
    const int late = n >> 1;  // the lower two fly slower
    Enemy p = shade(e, EnemyKind::BoneArkPiece, n);
    p.spin = e.rotate;
    p.vx = (n & 1 ? FX(0.75) : -FX(0.75)) + (c.rnd() & 3) * FX(0.125) - FX(0.25);
    p.vy = -FX(4) - late * FX(0.125) + (c.rnd() & 3) * FX(0.25) - FX(0.5);
    emit(c, p);
  }
  e.defeated = e.gone = true;
}

void update(Enemy& e, EnemyContext& c) {
  if (!kStorm.loaded() || !kCarry.loaded()) return;
  Enemy* skull = kin(c, e, EnemyKind::BoneArkSkull);
  if ((e.mail & SKULL_GONE) && e.step != DYING) {
    go(e, DYING);
    e.timer = 8;
  }
  const int level = -e.rotate;
  switch (e.step) {
    case SETUP:
      set_up(e, c);
      e.step = WALK;
      return;
    case WALK: {
      if (!e.timer) {
        e.timer = 0x80;
        march(e, c, he_is_left(e, c) ? false : true);
      }
      const int gap = px(e) - c.player_x;  // to its left
      if (gap >= 0 && gap < 0x40) march(e, c, true);
      swing(e, level, level + kRest, kSwing);
      if (--e.timer || gap < 0 || gap >= 0xC0) break;
      tell(e, c, DOWN, true);
      go(e, CROUCH);
      break;
    }
    case CROUCH: {
      const int off = e.anchor - (level + kRest);
      if (std::abs(off) < 8) {
        go(e, CHARGE);
      } else {
        e.anchor += off > 0 ? -8 : 8;
      }
      break;
    }
    case CHARGE:
      if ((e.mail & ALL_READY) != ALL_READY) break;
      e.mail &= ~ALL_READY;
      tell(e, c, DOWN, false);
      if (skull) skull->mail |= FIRE;
      go(e, KICK);
      break;
    case KICK:
      if (e.step_s == 0) {
        if (skull && (skull->mail & FIRE)) break;
        e.anchor -= 0x80;
        if (e.anchor < level) e.step_s = 1;
      } else {
        e.anchor += 8;
        if (e.anchor > level + kUpright) {
          e.timer = 0;
          go(e, WALK);
        }
      }
      break;
    case DYING:
      swing(e, 0x100, 0xA00, 0x40);
      if (e.timer) {
        --e.timer;
      } else if (e.step_s++ < 4) {
        e.sub = 1;  // the neck is gone
        for (int n = NECK; n < 2 * NECK; ++n)
          emit(c, make_explosion(fx_floor(link(e, n)[0]), fx_floor(link(e, n)[1]), 0, e.z));
      } else {
        return blow_up(e, c);
      }
      break;
  }
  hang(e, c);
  dangle(e);
  raise(e, skull);
}
}  // namespace body

namespace bearer {
// life: how far he still stands above his crouch; turn: he bears it alone;
// held: he has stopped, until the pair sets off again.
enum : int { SETUP, LAND, WALK, CROUCH, DOWN_THERE, FLEE, DYING, SPIRIT };

void upright(Enemy& e) { e.half_h = 0x12, e.off_y = 0; }

void turn_back(Enemy& e, Enemy* mate, Enemy& load) {
  e.step_s = 0;
  load.held = !load.held;
  if (!mate) return;
  if (e.params == 1) mate->x -= mate->vx;  // the other has walked on already
  else mate->held = true;
  mate->vx = 0;
  mate->step_s = 0;
}

void walk(Enemy& e, EnemyContext& c, Enemy* mate, Enemy& load) {
  if (!e.step_s && !e.held) {
    e.vx = (load.held ? kPace : -kPace) / (e.turn ? 2 : 1);
    if (e.params == 2 && mate && !mate->defeated) {
      mate->held = false;
      mate->step_s = 0;
    }
    e.step_s = 1;
  }
  play(e, kWalk.data());
  if (enemy_walk(e, c, kAhead.data()) & 0x80) turn_back(e, mate, load);
  if (e.mail & DOWN) {
    e.vx = 0;
    e.timer = e.params * 0x10;
    go(e, CROUCH);
  }
}

void flee(Enemy& e, EnemyContext& c) {
  if (e.step_s) {
    if (enemy_land(e, c, kGround.data()) & 1) e.step_s = 0;
    return;
  }
  const int way = enemy_walk(e, c, kAhead.data());
  if (!play(e, kFlee.data())) e.flip = he_is_left(e, c);
  if (way == 0xFF) {
    e.flip = !e.flip;
    e.pose = e.pose_timer = 0;
  } else if (way == 0x80) {
    noise(c, e, sfx::BLIPS_A);
    e.vy = -FX(4);
    e.step_s = 1;
  }
  e.vx = ahead(e, FX(1.5));
}

void update(Enemy& e, EnemyContext& c) {
  Enemy* load = kin(c, e, EnemyKind::BoneArk);
  Enemy* mate = kin(c, e, EnemyKind::BoneArkBearer, 3 - e.params);
  if ((e.mail & SCATTER) && !e.defeated && e.step != FLEE) {
    e.flip = he_is_left(e, c);
    go(e, FLEE);
    upright(e);
    e.flags |= eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
  }
  if (e.defeated && e.step < DYING) {
    noise(c, e, sfx::RED_SKEL_COLLAPSE);
    e.hitbox_state = e.life = 0;
    e.vx = 0;
    if (mate) {
      mate->vx = 0;
      mate->held = true;
      if (!e.turn) mate->turn = 1;
    }
    go(e, DYING);
  }
  if (!load && e.step != FLEE && e.step != DYING) {
    e.gone = true;
    return;
  }
  switch (e.step) {
    case SETUP: {
      const int z = e.z;
      dress(e, c, BEARER_ID, SET);
      e.z = z;
      e.step = LAND;
      [[fallthrough]];
    }
    case LAND:
      if (enemy_land(e, c, kGround.data()) & 1) {
        e.step = WALK;
        e.pose = e.params;
      }
      break;
    case WALK: return walk(e, c, mate, *load);
    case CROUCH:
      if (e.step_s == 0) {
        if (--e.timer) break;
        e.half_h = 0xE;
        e.off_y = 7;
        e.frame = 4;
        e.life = 0xD;
        e.step_s = 1;
      } else if (e.life) {
        --e.life;
      } else {
        load->mail |= bearer_ready(e);
        go(e, DOWN_THERE);
      }
      break;
    case DOWN_THERE:
      if (load->step != body::WALK) break;
      upright(e);
      go(e, LAND);
      break;
    case FLEE: return flee(e, c);
    case DYING:
      if (play(e, kFall.data())) break;
      noise(c, e, sfx::FM_STUTTER_EXPLODE);
      e.frame = 0;
      blast(c, e, 0xA, 2);
      if (mate) {
        mate->held = false;
        mate->step_s = 0;
      }
      e.step = SPIRIT;
      break;
    case SPIRIT:  // unseen, he still holds his end up
      enemy_walk(e, c, kAhead.data());
      e.vx = mate ? mate->vx : 0;
      if (e.mail & DOWN) load->mail |= bearer_ready(e);
      break;
  }
}
}  // namespace bearer

namespace skull {
// turn: the way it looks; anchor: where it aims; alpha, life: its glow's
// strength and width; death_x/y, cycle: where the glow is and how it lies;
// path: the lines of light gathering on it (angle, age).
enum : int { SETUP, NOD, AIM, GATHER, READY, RECOIL };
constexpr int kLines = 8, kLineAge = 0x2C;

void glow(Enemy& e, EnemyContext& c, bool gathering) {
  if (gathering) {
    e.death_x = px(e);
    e.death_y = py(e);
    e.cycle = e.rotate;
    for (size_t k = 0; k < e.path.size();) {
      if (++e.path[k + 1] > kLineAge) e.path.erase(e.path.begin() + long(k), e.path.begin() + long(k) + 2);
      else k += 2;
    }
  } else if (e.alpha > 0) {
    e.path.clear();
    e.life += 4;
    e.alpha = std::max(0, e.alpha - 4);
  }
  (void)c;
}

void update(Enemy& e, EnemyContext& c) {
  Enemy* load = kin(c, e, EnemyKind::BoneArk);
  if (!load) {
    e.gone = true;
    return;
  }
  if (e.defeated) {
    noise(c, e, sfx::QUICK_STUTTER_EXPLODE_B);
    blast(c, e, 0, 1);
    load->mail |= SKULL_GONE;
    e.gone = true;
    return;
  }
  const int level = -load->rotate;
  switch (e.step) {
    case SETUP: {
      const int z = e.z;
      dress(e, c, ID, SET);
      e.z = z;
      e.frame = 0xE;
      e.turn = kRest;
      e.spin = 8;
      e.step = NOD;
      break;
    }
    case NOD:
      e.turn += e.spin;
      if (e.turn > level + 0x900) e.spin = -8;
      if (e.turn < level + 0x6D0) e.spin = 8;
      if (!(e.mail & DOWN)) break;
      e.timer = 0x20;
      go(e, AIM);
      break;
    case AIM:
      if (!e.step_s) {
        const int to = iatan2(-(c.player_y - py(e) - 0x10), c.player_x - px(e)) & 0xF80;
        e.anchor = std::clamp(to, level + 0x500, level + 0xA00) & 0xF00;
        e.step_s = 1;
      } else if (e.turn != e.anchor) {
        // The original steps by 4 until it is exactly there.
        e.turn += std::clamp(e.anchor - e.turn, -4, 4);
      } else if (!--e.timer) {
        e.frame = 0xF;
        e.alpha = 0;
        e.life = 0x100;
        e.path.clear();
        load->mail |= SKULL_AIMED;
        go(e, GATHER);
      }
      break;
    case GATHER:
      glow(e, c, true);
      if (e.alpha <= 0x78) {
        ++e.alpha;
        if (!(c.timer & 7) && e.path.size() < size_t(kLines) * 2) {
          e.path.push_back(((c.rnd() & 0x1F) + 0x70 + e.rotate / 16) * 0x10);
          e.path.push_back(0);
        }
        if (!(c.timer & 0x1F)) noise(c, e, sfx::BONE_ARK_CHARGE_ATTACK);
      } else if (e.timer++ > 0x20) {
        e.alpha = 0x88;
        e.path.clear();
        load->mail |= SKULL_CHARGED;
        go(e, READY);
      }
      break;
    case READY: {
      glow(e, c, true);
      if (!(e.mail & FIRE)) break;
      c.sfx(sfx::START_SLAM_B);
      Enemy s = child_of(c, e, EnemyKind::BoneArkShot, "bone_ark_shot");
      s.x -= fx_from_int(0x10);
      s.turn = e.anchor & 0xFFF;
      emit(c, s);
      e.mail &= ~FIRE;
      go(e, RECOIL);
      break;
    }
    case RECOIL:
      glow(e, c, false);
      if (e.step_s == 0) {
        e.turn -= 0x30;
        if (e.turn < e.anchor - 0x300) e.step_s = 1;
      } else if (e.step_s == 1) {
        e.turn += 0x18;
        if (e.turn > e.anchor + 0x100) {
          e.frame = 0xE;
          e.step_s = 2;
        }
      } else {
        e.turn -= 8;
        if (e.turn < level + kRest) go(e, NOD);
      }
      break;
  }
  if (e.step == NOD && e.alpha > 0) glow(e, c, false);
  e.rotate = kRest - e.turn;
  if (load->path.empty()) return;
  const int* last = body::link(*load, 2 * NECK - 1);
  at_px(e, fx_floor(last[0]) + (icos(e.turn & 0xFFF) * 2 >> 12), fx_floor(last[1]) - (isin(e.turn & 0xFFF) * 2 >> 12));
}
}  // namespace skull

namespace shot {
// turn: its way; aux_vx: its speed; sub: its light's size. The ball of
// lightning behind it once it bursts: life its scale, spin how it lies,
// alpha its light, cycle whether it grows (0), stays or goes. timer2: the age
// of the rings it ends in.
enum : int { SETUP, FLY, STORM, FADE };
constexpr int kStormTime = 0x40, kRingTime = 0x40;

void ball(Enemy& e) {
  if (e.step < STORM) return;
  e.spin += e.cycle == 2 && !e.life ? 0x128 : 2;
  if (e.cycle == 0) {
    if (e.delay) --e.delay;
    else if ((e.life += 0x10) == 0x100) e.cycle = 1;
  } else if (e.cycle == 2) {
    if (e.life) e.life -= 0x10;
    else if (e.alpha) e.alpha -= 2;
  }
}

void storm(Enemy& e, EnemyContext& c) {
  e.rotate = (e.rotate + 0x600) & 0xFFF;
  play(e, kStorm.data());
  if (e.step_s < 2) {
    e.scale_x += e.step_s ? 4 : 0x10;
    if (e.scale_x == (e.step_s ? 0x100 : 0xC0)) ++e.step_s;
  } else {
    e.scale_x += e.timer++ & 1 ? -0x20 : 0x20;
    if (!(e.timer & 0xF)) c.sfx(sfx::THUNDER_B);
  }
  e.scale_y = e.scale_x;
  // Its light comes up, then flickers; from then on it hurts.
  if (++e.timer2 > 0x10) {
    if (e.sub == 0) e.sub = 0x30;
    else if (e.timer2 <= 0x10 + 0x12) ++e.sub;
    else e.sub = c.timer & 1 ? 0x20 : 0x40;
    if (e.sub == 0x41) e.hitbox_state = 1;
  }
  if (e.timer <= kStormTime) return;
  c.sfx(sfx::FM_THUNDER_EXPLODE);
  e.blend = blend_mode::ADD;
  e.opacity = 0xC0;
  e.hitbox_state = 0;
  e.sub = 0x40;
  e.timer2 = 0;
  const int pose = e.pose, left = e.pose_timer;
  go(e, FADE);
  e.pose = pose;
  e.pose_timer = left;
}

void fade(Enemy& e, EnemyContext& c) {
  if (e.frame) play(e, kStorm.data());
  e.opacity = std::max(0, e.opacity - 4);
  e.scale_x += 0x20;
  e.scale_y = std::max(0, e.scale_y - 8);
  if (!e.opacity) e.frame = 0;
  if (e.step_s == 0) {
    if (c.timer % 3 == 0 && ++e.sub == 0x48) {
      e.step_s = 1;
      e.cycle = 2;
    }
    return;
  }
  e.sub = std::max(0, e.sub - 2);
  if (++e.timer2 > kRingTime && !e.alpha && !e.frame) e.gone = true;
}

void update(Enemy& e, EnemyContext& c) {
  switch (e.step) {
    case SETUP:
      dress(e, c, SHOT_ID, SET);
      e.palette = ALONE | 0x160;
      e.aux_vx = FX(8);
      e.alpha = 0xC0;
      e.delay = 8;
      e.step = FLY;
      break;
    case FLY:
      play(e, kFly.data());
      drift(e);
      e.aux_vx -= FX(0.25);
      e.vx = icos(e.turn) * (e.aux_vx >> 12);
      e.vy = -isin(e.turn) * (e.aux_vx >> 12);
      if (e.aux_vx > 0) break;
      c.sfx(sfx::FM_EXPLODE_B);
      e.palette = 0x200;
      e.scale_x = e.scale_y = 0;
      go(e, STORM);
      break;
    case STORM: storm(e, c); break;
    case FADE: fade(e, c); break;
  }
  ball(e);
}
}  // namespace shot

// A quarter of the ark: spins as it flies, and bursts on its way down.
void piece(Enemy& e, EnemyContext& c) {
  const int way = e.params & 1 ? 1 : -1, late = e.params >> 1;
  drift(e);
  e.spin += way * (0xD0 - late * 0x60);
  e.turn += way * ((c.rnd() & 3) * 0x10 + 0x100);   // tipping over
  e.cycle += way * ((c.rnd() & 3) * 0x10 + 0x20);   // and round
  e.vy += FX(3.0 / 16) - late * FX(1.0 / 16);
  if (e.vy <= FX(3.25) + late * FX(0.5)) return;
  blast(c, e, 0, late ? 2 : 3);
  e.gone = true;
}
}  // namespace ark

// ---------------------------------------------------------------------------
// Lossoth (e_lossoth.c) carries a lantern of oil. He paces till Alucard is in
// front of him, then comes on for a while and throws three balls of fire, or
// spills a fire that runs along the floor. Beaten, he drops the lantern and
// burns: flames rise about him, he staggers back and forth, and falls.
namespace lossoth {
constexpr int ID = 0x83, SET = 3, PALETTE = 0x216, PALETTES = 5;
const GameTable<uint8_t> kWalk("cat.lossoth_walk", 10), kThrow("cat.lossoth_throw", 18), kSpill("cat.lossoth_spill", 18);
const GameTable<uint8_t> kSplash("cat.lossoth_splash", 10), kStagger("cat.lossoth_stagger", 10), kFlames("cat.lossoth_flames", 8);
const GameTable<uint8_t> kSmash("cat.lossoth_smash", 16), kKneel("cat.lossoth_kneel", 14), kGlow("cat.lossoth_glow", 10);
const GameTable<int16_t> kAhead("cat.lossoth_ahead", 4), kFireAhead("cat.lossoth_fire_ahead", 4), kGround("cat.lossoth_ground", 8);
const GameTable<int16_t> kLanternGround("cat.lossoth_lantern_ground", 8), kBallsAt("cat.lossoth_balls_at", 6);
const GameTable<int32_t> kBallSpeeds("cat.lossoth_ball_speeds", 6);
const GameTable<int16_t> kChase("cat.lossoth_chase", 4), kFlamesAt("cat.lossoth_flames_at", 6);
enum : int { SETUP, LAND, PACE, CHASE, FIREBALLS, SPILL, DYING };
enum : int { BALL_EMBER, FIRE_EMBER, JACKET, DEATH_EMBER = 6 };  // an ember's params; the jacket's flames are 2-4
constexpr int BURNING = 0x2E, EMBER = 0x2D;

Enemy ember(const Enemy& from, int params) {
  Enemy f = shade(from, EnemyKind::LossothEmber, params);
  f.anim_set = OVL | SET;
  f.palette = PALETTE;
  f.flags = eflag::DESTROY_OFF;
  return f;
}
void smoulder(Enemy& e, const EnemyContext& c) {
  if (!(c.timer & 3)) e.palette = PALETTE + (e.palette - PALETTE + 1) % PALETTES;
}

void throw_fire(Enemy& e, EnemyContext& c) {
  noise(c, e, sfx::FIRE_SHOT);
  for (int k = 0; k < 3; ++k) {
    Enemy b = child_of(c, e, EnemyKind::LossothFireball, "lossoth_fire", k);
    b.flip = e.flip;
    b.x += fx_from_int(ahead_px(e, kBallsAt[size_t(k) * 2]));
    b.y += fx_from_int(kBallsAt[size_t(k) * 2 + 1]);
    emit(c, b);
  }
}
void spill_fire(Enemy& e, EnemyContext& c) {
  noise(c, e, sfx::LOSSOTH_NAPALM_GRUNT);
  noise(c, e, sfx::FIREBALL_SHOT_A);
  Enemy f = child_of(c, e, EnemyKind::LossothFire, "lossoth_fire");
  f.flip = e.flip;
  f.x += fx_from_int(ahead_px(e, 8));
  f.y += fx_from_int(18);
  emit(c, f);
}

void die(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.frame = BURNING;
      e.hitbox_state = 0;
      e.opacity = 0x80;
      for (int k = 0; k < 3; ++k) {
        Enemy f = ember(e, JACKET + k);
        f.z = e.z + (k ? 4 : -4);
        emit(c, f);
      }
      sub(e, 1);
      break;
    case 1:  // the lantern's fire takes over his picture
      if (e.opacity > 0 && kin(c, e, EnemyKind::LossothLantern)) break;
      e.opacity = -1;
      e.frame = 0x18;
      e.timer = 0;
      sub(e, 2);
      break;
    case 2: {
      if (!(c.timer & 0xF)) noise(c, e, sfx::NOISE_SWEEP_DOWN_A);
      const bool on = play(e, kStagger.data());
      if (ends_pair(e, 2)) ++e.timer;
      enemy_walk(e, c, kAhead.data());
      e.vx = int(e.flip) != e.timer ? FX(0.25) : -FX(0.25);
      if (!on && ++e.timer > 1) sub(e, 3);
      smoulder(e, c);
      break;
    }
    case 3:
      if (!play(e, kKneel.data())) {
        noise(c, e, sfx::EXPLODE_A);
        Enemy b = make_explosion(px(e) + ahead_px(e, 6), py(e), 2, e.z);
        emit(c, b);
        e.timer = 0x10;
        e.step_s = 4;
      }
      smoulder(e, c);
      break;
    case 4:
      smoulder(e, c);
      if (!--e.timer) e.gone = true;
      break;
  }
}

void chase(Enemy& e, EnemyContext& c) {
  if (!e.step_s) {
    face(e, c);
    e.timer = kChase[size_t(c.rnd() & 3)];
    e.step_s = 1;
  }
  if (!play(e, kWalk.data())) face(e, c);
  const bool stopped = enemy_walk(e, c, kAhead.data()) & 0x80;
  if (stopped) e.timer = 1;
  e.vx = ahead(e, FX(0.4375));
  if (!--e.timer) {
    face(e, c);
    const bool spill = c.rnd() & 1;
    go(e, spill && !stopped ? SPILL : FIREBALLS);
  }
  if (gap_x(e, c) > 0xC0) go(e, PACE);
}

void update(Enemy& e, EnemyContext& c) {
  if (!kGlow.loaded()) return;
  if (e.defeated && e.step != DYING) {
    noise(c, e, sfx::LOSSOTH_DEATH);
    go(e, DYING);
  }
  switch (e.step) {
    case SETUP: {
      dress(e, c, ID, SET);
      e.frame = 1;
      e.z = kDepth;
      face(e, c);
      Enemy l = shade(e, EnemyKind::LossothLantern, 0);
      l.z = e.z + 1;
      emit(c, l);
      e.step = LAND;
      [[fallthrough]];
    }
    case LAND:
      if (enemy_land(e, c, kGround.data()) & 1) go(e, PACE);
      break;
    case PACE:
      if (!e.step_s) {
        e.timer = 0x40;
        e.step_s = 1;
      }
      play(e, kWalk.data());
      enemy_walk(e, c, kAhead.data());
      e.vx = ahead(e, FX(0.25));
      if (!--e.timer) {
        e.flip = !e.flip;
        e.timer = 0x40;
      }
      if (gap_x(e, c) < 0x60 && e.flip != he_is_left(e, c)) go(e, CHASE);
      break;
    case CHASE: chase(e, c); break;
    case FIREBALLS:
    case SPILL: {
      const bool spill = e.step == SPILL;
      const bool on = play(e, (spill ? kSpill : kThrow).data());
      if (!on) go(e, CHASE);
      else if (ends_pair(e, 3)) spill ? spill_fire(e, c) : throw_fire(e, c);
      break;
    }
    case DYING: die(e, c); break;
  }
}

// The lantern's glow, and once it falls the fire it starts. alpha: the
// flames' brightness; life: how high they have climbed; path: their tops.
void lantern(Enemy& e, EnemyContext& c) {
  enum : int { SHINE, DROP, FALL, SMASH, SPREAD, FLARE, DIM };
  constexpr int kFull = 22;  // frames till the flames are up
  Enemy* owner = kin(c, e, EnemyKind::Lossoth);
  if (!owner) {
    e.gone = true;
    return;
  }
  switch (e.step) {
    case SHINE:
      e.blend = blend_mode::ADD;
      play(e, kGlow.data());
      e.flip = owner->flip;
      at_px(e, px(*owner) + ahead_px(e, 7), py(*owner) + 6);
      if (owner->defeated) go(e, DROP);
      break;
    case DROP:
      e.frame = 0x1C;
      e.blend = 0;
      e.vx = ahead(e, -FX(0.75));
      e.step = FALL;
      [[fallthrough]];
    case FALL:
      if (enemy_land(e, c, kLanternGround.data()) & 1) go(e, SMASH);
      break;
    case SMASH:
      if (!play(e, kSmash.data())) go(e, SPREAD);
      break;
    case SPREAD:
      if ((e.scale_x += 0x28) <= 0x280) break;
      e.scale_x = 0x100;
      e.death_x = px(e) - 0x10;
      e.death_y = py(e) + 4;
      e.path.assign(16, 0);
      e.alpha = 0x80;
      noise(c, e, sfx::EXPLODE_SMALL);
      e.frame = BURNING;
      e.palette = ALONE | 0x21A;
      e.blend = blend_mode::ADD;
      e.opacity = 0;
      at_px(e, px(*owner), py(*owner));
      e.flip = owner->flip;
      go(e, FLARE);
      [[fallthrough]];
    case FLARE:
      if (e.life < kFull) {
        ++e.life;
        for (int& top : e.path) top -= 4;
      }
      for (int& top : e.path) top += c.rnd() & 1 ? 4 : -4;
      e.opacity += 4;
      if (e.opacity > 0x80) {
        e.opacity = 0x80;
        e.frame = 0;
        e.step = DIM;
      }
      if (owner->opacity > 0) owner->opacity = 0x80 - e.opacity;
      for (int k = 0; k < 2; ++k) {
        Enemy f = ember(e, DEATH_EMBER);
        f.x += fx_from_int((c.rnd() & 0x1F) - 0x10);
        f.y += fx_from_int(0x10);
        f.z = e.z + 2;
        f.flip = false;
        emit(c, f);
      }
      break;
    case DIM:
      e.alpha = std::max(0, e.alpha - 7);
      break;
  }
}

void fireball(Enemy& e, EnemyContext& c) {
  if (e.hit_flags || e.defeated) {
    blast(c, e, 0, 0);
    e.gone = true;
    return;
  }
  if (e.step == 2) {
    if (!play(e, kSplash.data())) e.gone = true;
    return;
  }
  if (e.step == 0) {
    const bool flip = e.flip;
    dress(e, c, 0x84, SET);
    e.flip = flip;
    e.frame = 0x2B;
    e.rotate = c.rnd() * 0x10;
    const size_t k = size_t(e.params) * 2;
    e.vx = ahead(e, kBallSpeeds[k]);
    e.vy = kBallSpeeds[k + 1];
    e.step = 1;
  }
  drift(e);
  e.vy += FX(0.125);
  e.rotate = (e.rotate - 0xC0) & 0xFFF;
  if (!(c.timer & 3)) {
    Enemy f = ember(e, BALL_EMBER);
    f.flip = false;
    f.rotate = e.rotate;
    emit(c, f);
  }
  if (solid(ground(c, px(e) + (e.vx > 0 ? 8 : -8), py(e)))) e.defeated = true;
  const Collider under = ground(c, px(e), py(e) + 8);
  if (solid(under)) {
    e.y += fx_from_int(under.top);
    e.rotate = 0;
    go(e, 2);
  }
  if (under.effects & fx_bits::FLOOR_SLOPE) e.defeated = true;
}

// The fire along the floor. It leaves a flame every 8 px or so; each leaps
// up, sinks and goes out. In `path` a flame is: its state (0 not lit), where
// it starts, how far its top and its foot reach, its floor, its height, how
// much of the picture shows, and its brightness.
void fire(Enemy& e, EnemyContext& c) {
  enum Field : size_t { STATE, FROM, TOP, FOOT, FLOOR, HIGH, SHOWN, LIGHT, SIZE };
  constexpr size_t kFlames = 16;
  constexpr int kPicture = 0x24;
  const int way = e.flip ? 1 : -1;
  const auto begin = [&](int x) {
    for (size_t k = 0; k < kFlames; ++k)
      if (int* f = &e.path[k * SIZE]; !f[STATE]) {
        f[FROM] = x;
        f[FLOOR] = py(e);
        e.anchor = int(k);
        return true;
      }
    return false;
  };
  if (e.step == 0) {
    e.half_w = 0xC, e.half_h = 8, e.off_back = 0x10, e.off_y = -8;
    e.hitbox_state = 1;
    e.path.assign(kFlames * SIZE, 0);
    e.vx = way * FX(2);
    begin(px(e));
    e.step = 1;
  } else if (e.step == 1) {
    const bool stopped = enemy_walk(e, c, kFireAhead.data()) & 0x80;
    e.aux_x = stopped ? 0 : e.aux_x - std::abs(e.vx);
    if (stopped) e.step = 2;
    if (fx_floor(e.aux_x) <= 0) {
      int* f = &e.path[size_t(e.anchor) * SIZE];
      f[STATE] = 1;
      f[TOP] = f[FOOT] = px(e);
      f[FLOOR] = py(e);
      f[HIGH] = f[SHOWN] = 0;
      f[LIGHT] = 0x80;
      if (!begin(px(e) - way * 8)) {
        e.gone = true;
        return;
      }
      e.aux_x += (c.rnd() << 8) + FX(8);
    }
    if (!(c.timer & 3)) {
      Enemy s = ember(e, FIRE_EMBER);
      s.z = e.z + 2;
      emit(c, s);
    }
  } else {
    e.hitbox_state = 0;
  }
  bool lit = false;
  for (size_t k = 0; k < kFlames; ++k) {
    int* f = &e.path[k * SIZE];
    if (!f[STATE]) continue;
    lit = true;
    if (f[STATE] == 1) {
      const int grow = std::max(2, (kPicture - f[HIGH]) / 2);
      f[HIGH] += grow;
      f[SHOWN] += grow;
      f[FOOT] = px(e);
      if (f[SHOWN] >= kPicture) {
        f[SHOWN] = kPicture;
        f[FOOT] = f[FROM] + way * 0x10;
        f[STATE] = 2;
      }
    } else if (f[STATE] == 2) {
      if (--f[HIGH] < 0x10) f[STATE] = 3;
    } else {
      f[TOP] -= way;
      f[FOOT] -= way;
      if ((f[LIGHT] -= 7) <= 0) f[STATE] = 0;
    }
  }
  if (e.step == 2 && !lit) e.gone = true;
  if (!(c.timer & 3)) e.cycle = (e.cycle + 1) % PALETTES;
}

void drifting(Enemy& e, EnemyContext& c) {
  if (e.params >= JACKET && e.params < DEATH_EMBER) {  // on his jacket
    const Enemy* owner = kin(c, e, EnemyKind::Lossoth);
    if (!owner) {
      e.gone = true;
      return;
    }
    if (!e.step) {
      e.step = 1;
      e.scale_x = e.scale_y = 0;
      e.blend = blend_mode::ADD;
      e.timer = 0x40;
      return;
    }
    if (e.timer) {
      --e.timer;
      return;
    }
    e.scale_x = e.scale_y = std::min(0x100, e.scale_x + 4);
    play(e, kFlames.data());
    const size_t k = size_t(e.params - JACKET) * 2;
    int x = px(*owner) + ahead_px(e, -kFlamesAt[k]), y = py(*owner) + kFlamesAt[k + 1];
    if (owner->frame > 0x22 && owner->frame < 0x26) {  // he is on his knees
      x += ahead_px(e, 8);
      y += 4;
    }
    at_px(e, x, y);
    return;
  }
  if (!e.step) {
    e.step = 1;
    e.frame = EMBER;
    e.timer = e.params == BALL_EMBER ? 0x10 : e.params == FIRE_EMBER ? 0x20 : (c.rnd() & 0x1F) + 0x10;
    e.vx = e.params == BALL_EMBER ? icos(e.rotate) * 0x10 : 0;
    e.vy = e.params == BALL_EMBER ? isin(e.rotate) * 0x10 : e.params == FIRE_EMBER ? -FX(0.75) : -FX(0.25) - (c.rnd() << 8);
    return;
  }
  drift(e);
  if (!--e.timer) e.gone = true;
}
}  // namespace lossoth

// ---------------------------------------------------------------------------
// The Discus Lord (e_discus_lord.c) strikes with a spinning blade on a chain:
// held out in front from close by, or upward at someone above; from further
// off he throws it over Alucard, and it bounces on the floor and grinds its
// way back to him. Beaten, he bursts, and a black hole draws his pieces in.
namespace discus {
constexpr int ID = 0x4D, BLADE_ID = 0x4E, SET = 4, PALETTE = 0x224;
const GameTable<int16_t> kGround("cat.discus_ground", 8), kPiecesAt("cat.discus_pieces_at", 12), kBoxesAt("cat.discus_boxes_at", 4);
const GameTable<int16_t> kBoxes("cat.discus_boxes", 4), kBladeAhead("cat.discus_blade_ahead", 4), kHeldAt("cat.discus_held_at", 30);
const GameTable<int16_t> kChainAt("cat.discus_chain_at", 30);
const GameTable<uint8_t> kIdle("cat.discus_idle", 12), kThrow("cat.discus_throw", 28), kCatch("cat.discus_catch", 12);
const GameTable<uint8_t> kTurn("cat.discus_turn", 12), kStrike("cat.discus_strike", 16), kStrikeUp("cat.discus_strike_up", 20);
enum : int { SETUP, WAIT, WATCH, TURN, THROW, STRIKE, STRIKE_UP, DYING };

// The black hole. sub, life: its width and height; pal2: its colour.
void vanish(Enemy& e, EnemyContext& c) {
  constexpr int kColours = 5;
  switch (e.step_s) {
    case 0:
      for (int k = 5; k >= 0; --k) {
        Enemy p = shade(e, EnemyKind::DiscusPiece, k);
        p.x += fx_from_int((e.flip ? -1 : 1) * (kPiecesAt[size_t(k) * 2] + 0x10));
        p.y += fx_from_int(kPiecesAt[size_t(k) * 2 + 1] + 0x14);
        p.death_x = px(e);
        p.death_y = py(e);
        emit(c, p);
        emit(c, make_intense_explosion(px(p), py(p), 0, e.z));
      }
      e.frame = 0;
      noise(c, e, sfx::DISCUS_LORD_DEATH);
      noise(c, e, sfx::DISCUS_LORD_EXPLODE);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      e.life = e.sub += 3;
      if (e.sub <= 0x60) break;
      e.timer = 0x60;
      e.step_s = 2;
      break;
    case 2:
      if (--e.timer) break;
      e.timer = 0x20;
      e.step_s = 3;
      break;
    case 3:
      e.life = --e.sub;
      if (!--e.timer) e.step_s = 4;
      break;
    case 4:
      e.sub -= 4;
      e.life += 4;
      if (e.sub < 0) e.gone = true;
      break;
  }
  if (c.timer & 1) e.pal2 = (e.pal2 + kColours - 1) % kColours;
}

void strike(Enemy& e, EnemyContext& c, Enemy* blade, bool up) {
  if (blade && e.pose < (up ? 6 : 5)) blade->sub = 0;  // it is held still
  if (!play(e, (up ? kStrikeUp : kStrike).data())) return go(e, WATCH);
  if (ends_pair(e, up ? 4 : 3)) noise(c, e, sfx::BONE_SWORD_SWISH_C);
}

void throw_it(Enemy& e, EnemyContext& c, Enemy* blade) {
  if (e.step_s == 0) {
    if (!play(e, kThrow.data())) e.step_s = 1;
    if (e.frame != 9 || e.pose_timer) return;
    noise(c, e, sfx::DISCUS_BUZZ);
    noise(c, e, sfx::DISCUS_LORD_ATTACK);
    if (blade) blade->held = true;
    dust(c, e, e.flip ? -4 : 4, e.flip ? 7 : -7);
  } else if (e.step_s == 1) {
    if (blade && blade->held) return;
    noise(c, e, sfx::DISCUS_BUZZ);
    sub(e, 2);
  } else if (!play(e, kCatch.data())) {
    go(e, WATCH);
  }
}

void update(Enemy& e, EnemyContext& c) {
  if (!kHeldAt.loaded()) return;
  Enemy* blade = kin(c, e, EnemyKind::Discus);
  if (e.defeated && e.step != DYING) {
    e.hitbox_state = 0;
    if (blade) blade->defeated = true;
    e.flags &= ~eflag::DESTROY_OFF;
    e.pal2 = 4;
    e.sub = 0;
    go(e, DYING);
  }
  switch (e.step) {
    case SETUP: {
      dress(e, c, ID, SET);
      e.z = kDepth;
      face(e, c);
      Enemy b = child_of(c, e, EnemyKind::Discus, "discus");
      b.z = e.z + 1;
      emit(c, b);
      e.step = WAIT;
      [[fallthrough]];
    }
    case WAIT:
      enemy_land(e, c, kGround.data());
      play(e, kIdle.data());
      if (gap_x(e, c) < 0x80) e.step = WATCH;
      break;
    case WATCH: {
      if (!e.step_s) {
        e.timer = 0x40;
        e.step_s = 1;
      }
      const bool behind = e.flip == he_is_left(e, c);
      if (behind) go(e, TURN);
      play(e, kIdle.data());
      if (e.timer) {
        --e.timer;
      } else if (const int gap = gap_x(e, c); gap < 0x40) {
        go(e, c.player_y < py(e) ? STRIKE_UP : STRIKE);
      } else if (gap < 0xB0) {
        go(e, THROW);
      }
      break;
    }
    case TURN: {
      const int was = e.pose;
      const bool on = play(e, kTurn.data());
      if (on && e.pose == 3 && was != 3) face(e, c);
      if (!on) go(e, WATCH);
      break;
    }
    case THROW: throw_it(e, c, blade); break;
    case STRIKE: strike(e, c, blade, false); break;
    case STRIKE_UP: strike(e, c, blade, true); break;
    case DYING: vanish(e, c); return;
  }
  const size_t box = e.frame < 8 || e.frame == 14 ? 0 : 2;
  e.off_back = kBoxesAt[box];
  e.off_y = kBoxesAt[box + 1];
  e.half_w = kBoxes[box];
  e.half_h = kBoxes[box + 1];
}

// The blade. held: thrown; spin: its turn a frame; sub, anchor: how far
// (1/16 px) and which way it swings about its place in his hand; timer2: hot
// from striking; delay: sparks to come; life: the flash on the floor (its
// ends: aux_x, y behind and alpha, aux_state under it); death_x, y: where the
// chain leaves his hand; path: the sparks (x, y, vx, vy, frames left).
namespace blade {
enum : int { SETUP, IN_HAND, OVER, DROP, HOME, HOP };
constexpr size_t SPARK = 5, kSparks = 0x3A;
constexpr int kFlight = 0x40;

int held_x(const Enemy& e, const Enemy& lord) { return px(lord) - ahead_px(e, kHeldAt[size_t(lord.frame % 15) * 2]); }
int held_y(const Enemy& lord) { return py(lord) + kHeldAt[size_t(lord.frame % 15) * 2 + 1]; }

void launch(Enemy& e, EnemyContext& c) {
  // Over to where he is in kFlight frames, slowing across and rising.
  const fx across = std::max(std::abs(fx_from_int(c.player_x) - e.x), fx_from_int(0x20));
  const fx up = std::clamp(e.y - fx_from_int(c.player_y), fx_from_int(0x20), fx_from_int(0x60));
  e.vx = ahead(e, FX(6));
  e.vy = 0;
  e.ax = ahead(e, (across - kFlight * FX(6)) * 2 / (kFlight * kFlight));
  e.ay = -up * 2 / (kFlight * kFlight);
  e.timer = kFlight;
  noise(c, e, sfx::BONE_SWORD_SWISH_B);
}

// Where it meets the floor: a flash behind it.
void grind(Enemy& e, const EnemyContext& c, int flash) {
  e.life = flash;
  const int x = px(e) - ahead_px(e, -0x18);
  const Collider k = ground(c, x, py(e) + 0x18);
  e.aux_x = fx_from_int(x);
  e.aux_y = fx_from_int(py(e) + 0x18 + (solid(k) ? k.top : 0));
  e.alpha = px(e);
  e.aux_state = py(e) + 0xC;
}

void sparks(Enemy& e, EnemyContext& c) {
  for (size_t k = 0; k < e.path.size();) {
    int* s = &e.path[k];
    s[0] += s[2];
    s[1] += s[3];
    s[3] += FX(0.125);
    if (--s[4] > 0) k += SPARK;
    else e.path.erase(e.path.begin() + long(k), e.path.begin() + long(k + SPARK));
  }
  if (!e.delay || e.step < OVER) return;
  --e.delay;
  for (int k = 0; k < 4 && e.path.size() < kSparks * SPARK; ++k) {
    const fx back = -e.vx / 2;
    const auto stray = [&c] { return 0x7000 - (c.rnd() & 7) * 0x2000; };
    const int trail = e.vx > 0 ? -8 : e.vx < 0 ? 8 : 0;
    const int one[SPARK] = {fx_from_int(px(e) + trail), fx_from_int(py(e) + 0xC), back + stray(),
                            -(FX(4) - std::abs(back)) + stray(), 0x10};
    e.path.insert(e.path.end(), one, one + SPARK);
  }
}

void catch_it(Enemy& e, const Enemy& lord) {
  const int dx = px(e) - held_x(e, lord), dy = py(e) - held_y(lord);
  e.sub = int(std::sqrt(double(dx * dx + dy * dy))) * 0x10;
  e.anchor = iatan2(-dy, dx);
  go(e, IN_HAND);
}

void update(Enemy& e, EnemyContext& c) {
  const Enemy* lord = kin(c, e, EnemyKind::DiscusLord);
  if (e.defeated) burst(c, e);
  if (!lord || e.defeated) {
    e.gone = true;
    return;
  }
  e.flip = lord->flip;
  if (e.hit_flags & 0x80) e.timer2 = 0x20;
  e.palette = e.timer2 > 0x15 ? 0x21D : PALETTE - e.timer2 / 3;
  if (e.step && --e.cycle <= 0) {
    e.cycle = 4;
    Enemy t = shade(e, EnemyKind::DiscusTrail, 0);
    t.frame = e.frame;
    t.rotate = e.rotate;
    t.spin = e.spin;
    t.blend = blend_mode::ADD;
    t.opacity = e.sub ? 0x30 : 0x80;
    emit(c, t);
  }
  if (e.timer2) --e.timer2;
  if (e.life) --e.life;
  switch (e.step) {
    case SETUP: {
      const int z = e.z, hot = e.timer2;
      dress(e, c, BLADE_ID, SET);
      e.z = z;
      e.timer2 = hot;
      e.off_back = e.off_y = 1;
      e.cycle = 4;
      e.step = IN_HAND;
      [[fallthrough]];
    }
    case IN_HAND:
      e.rotate = (e.rotate + e.spin) & 0xFFF;
      e.spin = 0x180;
      at_px(e, held_x(e, *lord), held_y(*lord));
      e.x += e.sub * icos(e.anchor & 0xFFF);
      e.y -= e.sub * isin(e.anchor & 0xFFF);
      if (e.sub != 0x20) e.sub += e.sub > 0x20 ? -8 : 8;
      e.anchor += e.flip ? 0x100 : -0x100;
      if (e.held) {
        e.step = OVER;
        launch(e, c);
        drift(e);
        e.vx += e.ax;
        e.vy += e.ay;
      }
      break;
    case OVER:
      drift(e);
      e.vx += e.ax;
      e.vy += e.ay;
      if (--e.timer) break;
      e.vx = e.vy = e.ax = 0;
      e.step = DROP;
      break;
    case DROP: {
      drift(e);
      e.vy += FX(0.25);
      if (py(e) < py(*lord)) break;
      const Collider k = ground(c, px(e), py(e) + 0xC);
      if (!solid(k)) break;
      noise(c, e, sfx::ANIME_SWORD_B);
      e.delay = 8;
      e.spin = 0x300;
      e.y += fx_from_int(k.top);
      e.vy = -e.vy / 2;
      grind(e, c, 4);
      if (e.vy > -FX(0.5)) e.step = HOME;
      break;
    }
    case HOME:
      enemy_walk(e, c, kBladeAhead.data());
      if (c.timer % 6 == 0) noise(c, e, sfx::ANIME_SWORD_B);
      e.vx += ahead(e, -FX(0.125));
      e.delay = 0x10;
      grind(e, c, 1);
      if (std::abs(px(*lord) - px(e)) >= 0x48) break;
      e.vx = ahead(e, -FX(1.5));
      e.vy = -FX(6);
      e.held = false;
      noise(c, e, sfx::WEAPON_STAB_B);
      e.step = HOP;
      break;
    case HOP:
      drift(e);
      e.vy += FX(0.375);
      if (e.vy > 0) catch_it(e, *lord);
      break;
  }
  if (e.step >= OVER) {
    e.rotate = (e.rotate + e.spin) & 0xFFF;
    if (e.spin > 0x180) e.spin -= 8;
  }
  sparks(e, c);
  const size_t hand = size_t(lord->frame % 15) * 2;
  e.death_x = px(*lord) - ahead_px(e, kChainAt[hand]);
  e.death_y = py(*lord) + kChainAt[hand + 1];
}

void trail(Enemy& e) {
  e.rotate = (e.rotate + e.spin) & 0xFFF;
  e.opacity -= 4;
  if (e.opacity < 8) e.gone = true;
}
}  // namespace blade

// One of his pieces: thrown out, then drawn into the hole; there it flares
// and is gone. death_x, y: the hole.
void piece(Enemy& e, EnemyContext& c) {
  enum : int { SETUP, OUT, IN, FLARE };
  const auto toward = [&e](int angle, fx speed) {
    e.vx = icos(angle & 0xFFF) * (speed >> 12);
    e.vy = isin(angle & 0xFFF) * (speed >> 12);
  };
  switch (e.step) {
    case SETUP:
      e.frame = e.params + 0x11;
      e.opacity = 0x80;
      e.anchor = iatan2(py(e) - e.death_y, px(e) - e.death_x);
      e.ax = ((c.rnd() & 3) + 1) * FX(0.5);
      e.ay = e.ax / 0x20;
      e.step = OUT;
      [[fallthrough]];
    case OUT:
      toward(e.anchor, e.ax);
      drift(e);
      if ((e.ax -= e.ay) >= 0) break;
      e.timer = (c.rnd() & 0xF) * 4 + 0x40;
      toward(iatan2(e.death_y - py(e), e.death_x - px(e)),
             fx(std::hypot(e.death_x - px(e), e.death_y - py(e)) * 512));  // there in 128 frames
      e.step = IN;
      break;
    case IN:
      drift(e);
      e.rotate = (e.rotate + (e.params & 1 ? -4 : 4)) & 0xFFF;
      --e.opacity;
      e.scale_y = --e.scale_x;
      if (--e.timer) break;
      e.anim_set = 5;
      e.frame = 0;  // (the piece's own number is another picture there)
      e.palette = ALONE | 0x170;
      e.blend = blend_mode::ADD;
      e.opacity = 0x30;
      e.rotate = 0;
      e.step = FLARE;
      break;
    case FLARE:
      drift(e);
      e.frame = e.timer < 36 ? 1 + e.timer / 2 : 0;
      ++e.timer;
      e.scale_x = e.scale_y = std::max(0, e.scale_y - 4);
      if (!--e.opacity) e.gone = true;
      break;
  }
}
}  // namespace discus

// ---------------------------------------------------------------------------
// The Hellfire Beast (e_hellfire_beast.c) stands and breathes; close by it
// slides forward with a punch, and from further off it raises its arms and
// calls down lightning ahead of it or a pillar of fire under Alucard. Beaten,
// it comes apart, and shafts of light turn about where it stood.
namespace beast {
constexpr int ID = 0x47, SET = 4;
const GameTable<int16_t> kGround("cat.beast_ground", 8), kPieceGround("cat.beast_piece_ground", 8), kAhead("cat.beast_ahead", 4);
const GameTable<uint8_t> kBreathe("cat.beast_breathe", 12), kPunch("cat.beast_punch", 14), kSkid("cat.beast_skid", 18);
const GameTable<uint8_t> kHalt("cat.beast_halt", 12), kRaise("cat.beast_raise", 18), kCast("cat.beast_cast", 6);
const GameTable<int16_t> kPiecesAt("cat.beast_pieces_at", 12), kPieceTimes("cat.beast_piece_times", 6);
enum : int { SETUP, LAND, REST, PUNCH, CAST, DYING };
constexpr int kReady = 0x20;

// The light it casts by. alpha: brightness; life: scale (0x1000 whole);
// death_x, y: where; sub: which spell; cycle: its hand's light (frames).
void cast(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      if (play(e, kRaise.data())) return;
      sub(e, 1);
      e.sub = c.rnd() & 1;
      return;
    case 1:
      e.death_x = e.sub ? c.player_x : px(e) + ahead_px(e, 0x24);
      e.death_y = py(e) + (e.sub ? 0x2F : -8);
      e.alpha = e.life = e.cycle = 0;
      e.timer = kReady;
      e.step_s = 2;
      return;
    case 2: {
      e.alpha += 4;
      e.life += 0x30;
      ++e.cycle;
      if (--e.timer) return;
      Enemy s = child_of(c, e, e.sub ? EnemyKind::HellfirePillar : EnemyKind::HellfireBolt,
                         e.sub ? "hellfire_beast_pillar" : "hellfire_beast_bolt");
      s.flip = e.flip;
      at_px(s, e.death_x, e.death_y);
      emit(c, s);
      e.step_s = 3;
      return;
    }
    case 3:
      play(e, kCast.data());
      if (kin(c, e, EnemyKind::HellfirePillar) || kin(c, e, EnemyKind::HellfireBolt)) return;
      e.cycle = 0;
      e.frame = 0x25;
      e.step_s = 4;
      return;
    default:
      e.alpha -= 8;
      if (e.alpha >= 0x10) return;
      e.alpha = 0;
      go(e, REST);
  }
}

void punch(Enemy& e, EnemyContext& c) {
  enum : int { TURN, WIND_UP, SLIDE, SKID, HALT };
  if (e.step_s == TURN) {
    e.vx = 0;
    face(e, c);
    e.step_s = WIND_UP;
    return;
  }
  if (e.step_s != HALT) enemy_walk(e, c, kAhead.data());
  switch (e.step_s) {
    case WIND_UP: {
      const bool on = play(e, kPunch.data());
      if (e.pose == 4) e.vx = ahead(e, FX(4));
      if (on) break;
      noise(c, e, sfx::BONE_SWORD_SWISH_B);
      e.timer = 0xC;
      sub(e, SLIDE);
      break;
    }
    case SLIDE:
      e.vx -= ahead(e, FX(1.0 / 6));
      if (--e.timer) break;
      if (!e.vx) {
        sub(e, HALT);
        break;
      }
      dust(c, e, ahead_px(e, 0x18), e.flip ? -7 : 7);
      sub(e, SKID);
      break;
    case SKID:
      if (e.pose > 2) ease(e.vx, 8);
      if (!play(e, kSkid.data())) go(e, REST);
      break;
    case HALT:
      if (!play(e, kHalt.data())) go(e, REST);
      break;
  }
}

void come_apart(Enemy& e, EnemyContext& c) {
  noise(c, e, sfx::HELLFIRE_BEAST_DEATH);
  e.hitbox_state = e.frame = e.alpha = e.cycle = 0;
  for (const EnemyKind k : {EnemyKind::HellfirePillar, EnemyKind::HellfireBolt, EnemyKind::HellfirePunch})
    if (Enemy* s = kin(c, e, k)) s->gone = true;
  for (int k = 5; k >= 0; --k) {
    Enemy p = shade(e, EnemyKind::HellfirePiece, k);
    p.x += fx_from_int((e.flip ? -1 : 1) * (kPiecesAt[size_t(k) * 2] + 0x10));
    p.y += fx_from_int(kPiecesAt[size_t(k) * 2 + 1] + 0x14);
    p.frame = k + 0x2B;
    p.timer = kPieceTimes[size_t(k)];
    p.z = e.z + (k < 3 ? 5 : k < 4 ? 1 : 0);
    emit(c, p);
  }
  for (const int side : {-2, 2}) {  // the light behind it and before it
    Enemy l = shade(e, EnemyKind::HellfireLight, side);
    l.y += fx_from_int(0x2F);
    l.z = e.z + side;
    emit(c, l);
  }
  e.timer = 0x100;
  go(e, DYING);
}

void update(Enemy& e, EnemyContext& c) {
  if (!kPieceTimes.loaded()) return;
  if (e.defeated && e.step != DYING) return come_apart(e, c);
  switch (e.step) {
    case SETUP:
      dress(e, c, ID, SET);
      e.z = kDepth;
      face(e, c);
      emit(c, child_of(c, e, EnemyKind::HellfirePunch, "hellfire_beast_punch"));
      e.step = LAND;
      break;
    case LAND:
      if (enemy_land(e, c, kGround.data()) & 1) go(e, REST);
      break;
    case REST:
      if (!e.step_s) {
        e.timer = 0x40;
        e.step_s = 1;
        break;
      }
      if (!play(e, kBreathe.data())) face(e, c);
      if (e.timer) --e.timer;
      else go(e, gap_x(e, c) < 0x40 ? PUNCH : CAST);
      break;
    case PUNCH: punch(e, c); break;
    case CAST: cast(e, c); break;
    case DYING:
      if (!--e.timer) e.gone = true;
      return;
  }
  const bool lunging = e.frame > 0x1F && e.frame < 0x24;
  e.off_back = lunging ? -9 : 0;
  e.off_y = lunging ? 0xF : 9;
  e.half_w = lunging ? 0xC : 0xE;
  e.half_h = lunging ? 0x1E : 0x23;
}

void fist(Enemy& e, EnemyContext& c) {
  const Enemy* owner = kin(c, e, EnemyKind::HellfireBeast);
  if (!owner || owner->defeated) {
    e.gone = true;
    return;
  }
  e.half_w = 0xA, e.half_h = 4, e.off_back = -0x24, e.off_y = 4;
  e.x = owner->x;
  e.y = owner->y;
  e.flip = owner->flip;
  e.hitbox_state = owner->frame == 0x23;
}

// A line of light first shows the way (life: its length so far; alpha: its
// brightness), then the spell itself comes. True when that begins.
bool herald(Enemy& e, EnemyContext& c, bool past_the_edge) {
  if (e.step == 0) {
    e.frame = 0;
    e.half_w = e.half_h = 0;
    e.hitbox_state = 0;
    e.alpha = e.kind == EnemyKind::HellfireBolt ? 0x80 : 0xC0;
    noise(c, e, sfx::BAT_ECHO_C);
    e.step = 1;
  }
  if (e.step != 1) return false;
  if (!e.step_s) {
    e.life += 0x20;
    e.step_s = past_the_edge;
  } else if ((e.alpha -= 7) < 0) {
    go(e, 2);
    e.life = e.alpha = 0;
    return true;
  }
  return false;
}

// Lightning, a ribbon growing ahead of the beast that keeps bending toward a
// point running away from it. path: the two edges (x, y, x, y) of its joints.
void bolt(Enemy& e, EnemyContext& c) {
  constexpr int kJoints = 0x40, kLong = 12, kWide = 16;
  const int way = e.flip ? 1 : -1, tip = px(e) + way * (e.life + 0x20) - c.cam_x;
  if (herald(e, c, tip < 0 || tip > 0xFF)) {
    e.sub = 4;
    e.timer = 0x80;
    e.hitbox_state = 1;
  }
  if (e.step != 2) return;
  const int goal_x = px(e) + fx_floor(e.ax), goal_y = py(e) - way * 8;
  e.ax += e.aux_vx;
  e.aux_vx += way * FX(0.25);
  int look = (e.flip ? 0 : 0x800) + 0xD0 - ((c.rnd() & 7) << 6);
  e.cycle = e.cycle > 5 ? 1 : e.cycle + 1;  // which piece of its picture comes first
  int x = px(e), y = goal_y, reach = x;
  e.path.assign({x, y, x, y + way * 0x10});
  for (int k = 0; k < e.sub; ++k) {
    if (!e.crawl) {
      e.crawl = 4;
      int off = iatan2(y - goal_y, goal_x - x) - look;
      if (off > 0x800) off = 0x1000 - off;
      if (off < -0x800) off += 0x1000;
      e.turn = off / 4;
    }
    --e.crawl;
    look = (look + e.turn) & 0xFFF;
    reach = x;
    x += icos(look) * kLong >> 12;
    y -= isin(look) * kLong >> 12;
    const int side = (look - 0x400) & 0xFFF;
    e.path.insert(e.path.end(), {x, y, x + (icos(side) * kWide >> 12), y - (isin(side) * kWide >> 12)});
  }
  const int half = std::min(0x1FF, std::abs(reach - px(e))) / 2;
  e.off_back = -half;
  e.half_w = half;
  e.off_y = e.half_h = 8;
  if (c.timer % 3 == 0) ++e.sub;
  if (!(e.timer & 0x1F)) c.sfx(sfx::ELECTRICITY);
  if (!--e.timer || e.sub >= kJoints) e.gone = true;
}

// A pillar of fire: ribbons climbing about its middle (path's first kRibbons
// numbers: how high each has come, -1 none), their picture small flames that
// rise and sink (four numbers each: x, y, which way, age). sub: how wide.
void pillar(Enemy& e, EnemyContext& c) {
  constexpr size_t kRibbons = 8, kFlame = 4;
  constexpr int kTop = 0xA8, kNext = 0x20;
  if (herald(e, c, py(e) - (e.life + 0x20) - c.cam_y < 0)) {
    noise(c, e, sfx::FIREBALL_SHOT_A);
    e.path.assign(kRibbons, -1);
    e.path[0] = 0;
    e.sub = 0x18;
    e.timer = -0x10;
    return;
  }
  if (e.step != 2) return;
  for (size_t k = kRibbons; k < e.path.size();) {
    int* f = &e.path[k];
    f[1] += f[2];
    if (++f[3] > 0xF) e.path.erase(e.path.begin() + long(k), e.path.begin() + long(k + kFlame));
    else k += kFlame;
  }
  const int flame[kFlame] = {c.rnd() & 0xF, 0x20, c.rnd() & 1 ? 1 : -1, 0};
  e.path.insert(e.path.end(), flame, flame + kFlame);
  const bool rushing = ++e.timer < 0;
  bool another = false;
  for (size_t k = 0; k < kRibbons; ++k) {
    int& high = e.path[k];
    if (high < 0) continue;
    if (high == kNext) another = true;
    high = high > kTop ? -1 : high + (rushing ? 8 : 2);
  }
  if (another)
    if (const auto idle = std::find(e.path.begin(), e.path.begin() + long(kRibbons), -1);
        idle != e.path.begin() + long(kRibbons))
      *idle = 0;
  if (rushing) {
    e.sub = std::min(0x20, e.sub + 1);
  } else {
    if (!e.half_w) e.hitbox_state = 1;
    e.half_w = 0xC, e.half_h = 0x30, e.off_back = -4, e.off_y = -0x30;
    if (e.timer % 8 == 0) noise(c, e, sfx::EXPLODE_B);
  }
  if (e.timer > 0x60) {
    e.hitbox_state = 0;
    if (--e.sub < 0) e.gone = true;
  }
}

void piece(Enemy& e, EnemyContext& c) {
  if (e.timer) {
    if (!--e.timer) noise(c, e, sfx::WEAPON_STAB_B);
    return;
  }
  if (enemy_land(e, c, kPieceGround.data()) & 1) {
    noise(c, e, sfx::EXPLODE_B);
    burst(c, e);
    e.gone = true;
    return;
  }
  if (e.params >= 4) e.rotate = (e.rotate + e.spin) & 0xFFF;
  e.spin += 2;
  e.vy -= FX(0.125);
}
}  // namespace beast

// The shafts of light: which way round each stands, and its wait.
const GameTable<int16_t> kShaftTurns("cat.beast_shaft_turns", 8);
const GameTable<uint8_t> kShaftDelays("cat.beast_shaft_delays", 8);

}  // namespace

// The shafts of light about a beaten Hellfire Beast, `age` frames on: each
// waits, shoots up, widens and closes again, standing a little way out from
// the middle at its own angle.
std::vector<LightShaft> hellfire_shafts(int age) {
  constexpr int kRise = 17, kWidest = 0xB;
  std::vector<LightShaft> out;
  if (!kShaftTurns.loaded() || !kShaftDelays.loaded()) return out;
  for (size_t k = 0; k < 8; ++k) {
    const int t = age - kShaftDelays[k];
    if (t <= 0) continue;
    LightShaft s;
    s.turn = kShaftTurns[k] & 0xFFF;
    s.height = std::min(t, kRise) * 0xF;
    const int since = std::max(0, t - kRise);
    s.half = since < kWidest ? 1 + since : 2 * kWidest - since;
    s.sings = t == kRise && kShaftTurns[k] < 0;
    if (s.half > 0) out.push_back(s);
  }
  return out;
}

bool is_catacombs_beast(EnemyKind k) {
  return k == EnemyKind::BoneArk || k == EnemyKind::Lossoth || k == EnemyKind::DiscusLord || k == EnemyKind::HellfireBeast;
}

void update_catacombs_beast(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::BoneArk: return ark::body::update(e, c);
    case EnemyKind::BoneArkBearer: return ark::bearer::update(e, c);
    case EnemyKind::BoneArkSkull: return ark::skull::update(e, c);
    case EnemyKind::BoneArkShot: return ark::shot::update(e, c);
    case EnemyKind::BoneArkPiece: return ark::piece(e, c);
    case EnemyKind::Lossoth: return lossoth::update(e, c);
    case EnemyKind::LossothLantern: return lossoth::lantern(e, c);
    case EnemyKind::LossothFireball: return lossoth::fireball(e, c);
    case EnemyKind::LossothFire: return lossoth::fire(e, c);
    case EnemyKind::LossothEmber: return lossoth::drifting(e, c);
    case EnemyKind::DiscusLord: return discus::update(e, c);
    case EnemyKind::Discus: return discus::blade::update(e, c);
    case EnemyKind::DiscusTrail: return discus::blade::trail(e);
    case EnemyKind::DiscusPiece: return discus::piece(e, c);
    case EnemyKind::HellfireBeast: return beast::update(e, c);
    case EnemyKind::HellfirePunch: return beast::fist(e, c);
    case EnemyKind::HellfireBolt: return beast::bolt(e, c);
    case EnemyKind::HellfirePillar: return beast::pillar(e, c);
    case EnemyKind::HellfirePiece: return beast::piece(e, c);
    case EnemyKind::HellfireLight: {
      ++e.timer;
      if (e.params > 0)
        for (const LightShaft& s : hellfire_shafts(e.timer))
          if (s.sings) noise(c, e, sfx::BONE_SWORD_SWISH_B);
      if (e.timer >= 0x100) e.gone = true;
      return;
    }
    default: return;
  }
}

}  // namespace rq
