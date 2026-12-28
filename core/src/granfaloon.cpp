// Granfaloon, the ball of the dead in the Catacombs (lair_fight.h). Our own
// implementation of how the original's boss/bo1 behaves; every number it
// stores as data is a granfaloon.* game table.
//
// The core floats inside nine shells of bodies, eight about it and one over
// it. While it drifts in a circle, and more so when it stops to scream, the
// shells shed the dead: some fall burning, some get up and walk. A shell
// struck down bares the tentacle behind it, and once three are gone the
// tentacle nearest Alucard, if bared, fires a beam that sweeps after him and
// kicks the core back. The core itself can be hurt once the shell over it is
// gone. With no shells left it throws homing lasers between beams. Beaten,
// it turns over, sinks and burns away.
#include <bitset>
#include <string>

#include <utility>

#include "enemy_tools.h"
#include "requiem/game_tables.h"
#include "requiem/lair_fight.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"

namespace rq {
namespace {
using namespace tools;

constexpr int CORE_ID = 0x127, SHELL_ID = 0x128, ZOMBIE_ID = 0x129, LASER_ID = 0x12A;
constexpr int SET = 3, PALETTE = 0x200, FLAME_PALETTE = 0x2E0;
constexpr int ARMS = 8, SHELLS = 9, OVER = 8;  // OVER: the shell over the core
constexpr int MID_X = 0x100, MID_Y = 0x120, FLOOR = 0x1B0, PIT = 0x1C8;
constexpr int BEFORE_ALL = 0x70, THE_DEAD = 0x4A;  // depths
constexpr int MOST_ABOUT = 48;                 // the dead and lasers there may be at once

const GameTable<int16_t> kFeet("granfaloon.feet", 4);
const GameTable<int16_t> kRest("granfaloon.rest", 9);       // which way each shell and tentacle points
const GameTable<int32_t> kSectors("granfaloon.sectors", 8);  // the arm for each eighth of a turn
const GameTable<int16_t> kParts("granfaloon.parts", 45);    // a shell's picture, depth, two pieces, back
const GameTable<int16_t> kRoots("granfaloon.roots", 16);    // where each tentacle grows from
const GameTable<int16_t> kShades("granfaloon.shades", 8);
const GameTable<uint8_t> kShamble("granfaloon.shamble", 18), kWave("granfaloon.wave", 26), kOpen("granfaloon.open", 8);
const GameTable<uint8_t> kClose("granfaloon.close", 8), kMuzzle("granfaloon.muzzle", 10), kGather("granfaloon.beam", 8);
const GameTable<int8_t> kBoxes("granfaloon.boxes", 164);
const GameTable<uint8_t> kBoxOf("granfaloon.box_of", 128);
const GameTable<uint8_t> kBurnA("granfaloon.flame_a", 28), kBurnB("granfaloon.flame_b", 28), kBurnC("granfaloon.flame_c", 30);
const GameTable<uint16_t> kFlames("granfaloon.flames", 42);  // six numbers a kind: set, page, palette, blend, ...
const GameTable<int32_t> kDust("granfaloon.dust", 14);

// How far gone the core is (its `life`).
enum : int { WHOLE, ASHES, SPENT };

int along(int angle, int far) { return icos(angle & 0xFFF) * far >> 12; }
int down(int angle, int far) { return isin(angle & 0xFFF) * far >> 12; }
void put(Enemy& e, int x, int y) { e.x = fx_from_int(x); e.y = fx_from_int(y); }
// Off at `sixteenths` of a px a frame, sixteen being one.
void fling(Enemy& e, int angle, int sixteenths) {
  e.vx = icos(angle & 0xFFF) * sixteenths;
  e.vy = isin(angle & 0xFFF) * sixteenths;
}
int toward(int v, int goal, int by) { return v < goal ? std::min(goal, v + by) : std::max(goal, v - by); }
int rest(int part) { return part < ARMS ? kRest[size_t(part)] : 0; }
int heading(const Enemy& e, const EnemyContext& c) { return iatan2(c.player_y - py(e), c.player_x - px(e)); }
bool beaten(const EnemyContext& c) { return c.lair && c.lair->has(LairFight::DYING); }
bool awake(const EnemyContext& c) { return c.lair && c.lair->has(LairFight::AWAKE); }
void raise(EnemyContext& c, uint32_t f) { if (c.lair) c.lair->flags |= f; }

Enemy* core_of(EnemyContext& c, const Enemy& e) { return kin(c, e, EnemyKind::Granfaloon); }
bool broken(const Enemy& core, int part) { return core.mail >> part & 1; }
int shells_broken(const Enemy& core) { return int(std::bitset<SHELLS>(core.mail).count()); }

void fit_box(Enemy& e) {
  if (!kBoxOf.loaded() || !kBoxes.loaded() || size_t(e.frame) >= kBoxOf.size()) return;
  const size_t at = size_t(kBoxOf[size_t(e.frame)]) * 4;
  e.off_back = kBoxes[at];
  e.off_y = kBoxes[at + 1];
  e.half_w = kBoxes[at + 2];
  e.half_h = kBoxes[at + 3];
}

Enemy flame(const Enemy& from, int kind, int z, int turn = 0) {
  Enemy f = shade(from, EnemyKind::GranfaloonFlame, kind);
  f.z = z;
  f.turn = turn;
  f.flip = false;
  f.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;  // (the pyre's feed themselves till they leave the screen)
  return f;
}
Enemy bit(const Enemy& from, EnemyKind kind, int params, int z) {
  Enemy n = shade(from, kind, params);
  n.anim_set = OVL | SET;
  n.palette = PALETTE;
  n.z = z;
  n.flip = false;
  return n;
}
bool crowded(const EnemyContext& c) {
  if (!c.everyone) return false;
  const auto counts = [](const Enemy& o) {
    return !o.gone && (o.kind == EnemyKind::GranfaloonZombie || o.kind == EnemyKind::GranfaloonFaller || o.kind == EnemyKind::GranfaloonLaser);
  };
  return std::count_if(c.everyone->begin(), c.everyone->end(), counts) >= MOST_ABOUT;
}

// --- the core ---------------------------------------------------------------
// mail: the shells broken, a bit each; cycle: the arms told to fire, a bit
// each; anchor: the arm chosen; aux_state: a beam is out; spin: how far round
// its circle; pal2: its glow, changing when the frame counter & turn_left is
// 0; sub: how freely the shells shed the dead (0 not at all).
namespace core {
enum : int { SETUP, LURK, RISE, DRIFT, SCREAM, AIM, RAGE, DYING };

void mood(Enemy& e, int glow_mask, int shed) {
  e.turn_left = glow_mask;
  e.sub = shed;
}
// Makes for a point that goes round the middle of the room.
void circle(Enemy& e, int turn, int far, int sixteenths) {
  drift(e);
  e.spin += turn;
  const int x = MID_X + along(e.spin, far), y = MID_Y + down(e.spin, far);
  fling(e, iatan2(y - py(e), x - px(e)), sixteenths);
}
int nearest_arm(const Enemy& e, const EnemyContext& c) {
  return kSectors[size_t(((heading(e, c) + 0x100) & 0xFFF) >> 9)];
}

void grow(Enemy& e, EnemyContext& c) {
  for (int k = 0; k < ARMS; ++k) {
    emit(c, bit(e, EnemyKind::GranfaloonTentacle, k, e.z + 1));
    emit(c, bit(e, EnemyKind::GranfaloonHead, k, e.z + 2));
  }
  for (int k = 0; k < SHELLS; ++k) {
    Enemy s = child_of(c, e, EnemyKind::GranfaloonShell, "granfaloon_shell", k);
    s.hitbox_state = 0;
    emit(c, s);
    if (kParts[size_t(k) * 5 + 4]) emit(c, bit(e, EnemyKind::GranfaloonBack, k, 0x3C));
  }
}

void rise(Enemy& e, EnemyContext& c) {
  if (!e.step_s) {
    raise(c, LairFight::SHUT | LairFight::AWAKE);
    e.vy = -FX(1);
    e.step_s = 1;
  }
  drift(e);
  if (c.timer % 16 == 0) {
    noise(c, e, sfx::GRANFALOON_APPEAR);
    if (c.shake) *c.shake = true;
  }
  const int y = py(e);
  if (y < 0x100) go(e, DRIFT);
  if (y < 0x1C0) e.sub = 0x7F;
  // The floor bursts where the ball, 0x70 round, comes through it.
  const int wide = along(iatan2(y + 0x70 - FLOOR, 0x70), 0x70);
  emit(c, make_explosion(px(e) - wide + (2 * wide * c.rnd() >> 8), FLOOR, 0x11, BEFORE_ALL));
}

void aim(Enemy& e) {
  switch (e.step_s) {
    case 0:
      mood(e, 7, 0);
      e.vx = e.vy = 0;
      e.aux_state = 0;
      e.cycle = 1 << e.anchor;
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (e.aux_state) e.step_s = 2;
      break;
    case 2:  // the beam kicks it back
      fling(e, rest(e.anchor) + 0x800, 32);
      mood(e, 0xFF, 0);
      e.step_s = 3;
      [[fallthrough]];
    default:
      drift(e);
      e.vx -= e.vx >> 4;
      e.vy -= e.vy >> 4;
      if (e.aux_state) break;
      e.cycle = 0;
      go(e, shells_broken(e) == SHELLS ? RAGE : DRIFT);
      break;
  }
}

void rage(Enemy& e, EnemyContext& c) {
  if (!e.step_s) {
    e.step_s = 1;
    e.timer = 0x80;
    e.cycle = 0;
    e.spin = c.rnd() << 4;
  }
  if (e.timer % 0x20 == 0) {
    noise(c, e, sfx::BAT_ECHO_A);
    for (int k = 0; k < 4 && !crowded(c); ++k) {
      Enemy l = child_of(c, e, EnemyKind::GranfaloonLaser, "granfaloon_laser");
      l.turn = heading(e, c) + 0x500 + k * 0x200;
      l.z = 0x38;
      emit(c, l);
    }
  }
  circle(e, 0x20, 0x40, 16);
  if (--e.timer) return;
  e.anchor = nearest_arm(e, c);
  go(e, AIM);
}

void die(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.hitbox_state = 0;
      raise(c, LairFight::DYING);
      e.vx = 0;
      e.vy = -FX(0.75);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      drift(e);
      e.vy += 0x400;
      if (e.vy <= 0) break;
      e.life = ASHES;
      e.opacity = 0x80;
      e.timer = 0x80;
      e.step_s = 2;
      break;
    case 2:  // turning over
      drift(e);
      e.vy = FX(0.5);
      e.rotate -= 0x40;
      if (e.timer % 4 == 0) --e.opacity;
      if (e.timer % 8 == 0) noise(c, e, sfx::FIREBALL_SHOT_B);
      if (--e.timer) break;
      e.life = SPENT;
      e.step_s = 3;
      break;
    case 3:
      drift(e);
      e.vy += FX(0.125);
      if (py(e) <= FLOOR) break;
      noise(c, e, sfx::BOSS_LARGE_FLAMES);
      e.delay = 0x100;  // the blaze's width
      e.step_s = 4;
      break;
    case 4:
      e.frame = 0;
      for (int k = 0; k < 2; ++k) {
        Enemy f = flame(e, 6, e.z);
        f.scale_x = e.delay;
        emit(c, f);
      }
      if (++e.timer % 0x20 == 0) noise(c, e, sfx::BOSS_LARGE_FLAMES);
      if (--e.delay == 0) e.step_s = 5;
      break;
    case 5:
      raise(c, LairFight::DOWN);
      e.step_s = 6;
      break;
    default:
      break;
  }
}

void keep_in(Enemy& e, const EnemyContext& c) {
  if (e.vx > 0) e.x = px(e) > 0x160 ? fx_from_int(0x160) : e.x;
  else if (px(e) < 0xA0) e.x = fx_from_int(0xA0);
  if (e.vy > 0) {
    if (py(e) > 0x180) e.y = fx_from_int(0x180);
  } else if (py(e) < 0xC0) {
    // The original's slip: kicked up past the top it is moved across, by
    // where the top is on the screen, and comes back at the left limit.
    e.x = fx_from_int(0xC0 - c.cam_y + c.cam_x);
  }
}

void update(Enemy& e, EnemyContext& c) {
  if (!kDust.loaded()) return;
  if (broken(e, OVER)) e.hitbox_state = 3;
  if (e.defeated && e.step != DYING) go(e, DYING);
  switch (e.step) {
    case SETUP:
      dress(e, c, CORE_ID, SET);
      e.frame = 1;
      e.z = 0x40;
      e.hitbox_state = 0;
      put(e, MID_X, 0x240);
      fit_box(e);
      grow(e, c);
      mood(e, 7, 0);
      go(e, LURK);
      [[fallthrough]];
    case LURK:
      if (gap_x(e, c) < 0x80) go(e, RISE);
      break;
    case RISE: rise(e, c); break;
    case DRIFT:
      if (!e.step_s) {
        e.step_s = 1;
        mood(e, 0xF, 0xFF);
        e.timer = 0x180;
        e.cycle = 0;
      }
      circle(e, 0x10, 0x50, 6);
      if (!--e.timer) {
        go(e, SCREAM);
        const int arm = nearest_arm(e, c);
        if (shells_broken(e) > 2 && broken(e, arm)) {
          e.anchor = arm;
          go(e, AIM);
        }
      }
      if (shells_broken(e) == SHELLS) go(e, RAGE);
      break;
    case SCREAM:
      if (e.step_s == 0) {
        mood(e, 3, 0);
        c.sfx(sfx::GRANFALOON_BODIES_FALL);
        e.timer = 0x40;
        e.step_s = 1;
      }
      if (--e.timer) break;
      if (e.step_s == 2) {
        go(e, DRIFT);
        break;
      }
      e.timer = 0x100;
      mood(e, 3, 0x1F);
      c.sfx(c.rnd() & 1 ? sfx::GRANFALOON_SCREAMS_A : sfx::GRANFALOON_SCREAMS_B);
      e.step_s = 2;
      break;
    case AIM: aim(e); break;
    case RAGE: rage(e, c); break;
    case DYING: die(e, c); break;
  }
  if (e.defeated) return;
  if (!(c.timer & uint32_t(e.turn_left))) e.pal2 = (e.pal2 + 1) & 3;
  if (e.step >= DRIFT) keep_in(e, c);
}
}  // namespace core

// --- its shells -------------------------------------------------------------
namespace shell {
const int16_t* row(const Enemy& e) { return &kParts.data()[size_t(e.params) * 5]; }

void shed(Enemy& e, EnemyContext& c) {
  const bool walks = !(c.rnd() & 1);
  Enemy z = child_of(c, e, walks ? EnemyKind::GranfaloonZombie : EnemyKind::GranfaloonFaller, "granfaloon_zombie", e.params);
  z.z = THE_DEAD;
  if (e.params != OVER) put(z, px(e) + along(rest(e.params), 0x60), py(e) + down(rest(e.params), 0x60));
  emit(c, z);
}
// The bodies behind it, seen until it breaks.
void back(Enemy& e, EnemyContext& c) {
  const Enemy* core = core_of(c, e);
  if (!core || beaten(c) || broken(*core, e.params)) { e.gone = true; return; }
  e.frame = row(e)[4];
  e.x = core->x;
  e.y = core->y;
}

// Half a shell, falling (sub: which half).
void piece(Enemy& e, EnemyContext&) {
  if (!e.step) {
    e.step = 1;
    e.flags = eflag::DESTROY_OFF;
    e.frame = row(e)[e.sub ? 3 : 2];
    const int way = rest(e.params) + (e.sub ? -0x80 : 0x80);
    e.vx = isin(way & 0xFFF) * 16;
    e.vy = icos(way & 0xFFF) * 16;
    return;
  }
  drift(e);
  e.vy += FX(1.0 / 16);
}

void debris(Enemy& e, EnemyContext& c) {
  if (!e.step) {
    e.step = 1;
    e.flags = eflag::DESTROY_OFF;
    e.frame = 0x79 + (c.rnd() & 3);
    e.flip = c.rnd() & 1;
    const int hard = (c.rnd() & 0x1F) + 0x10, way = 0x900 + c.rnd() * 6;
    fling(e, way, hard);
    e.vx /= 2;
    e.x += e.vx * 16;
    e.y += e.vy * 16;
  }
  drift(e);
  e.rotate = (e.rotate + 0x40) & 0xFFF;
  if (e.vy < FX(3)) e.vy += 0x1400;
  if (py(e) > PIT) e.gone = true;
}
void shatter(Enemy& e, EnemyContext& c, Enemy& core) {
  e.step = 2;
  e.hitbox_state = 0;
  e.frame = 0;
  core.mail |= 1u << e.params;
  for (int k = 0; k < 2; ++k) {
    Enemy p = bit(e, EnemyKind::GranfaloonPiece, e.params, 0x48);
    p.sub = k;
    piece(p, c);
    emit(c, p);
  }
  Enemy crumb = bit(e, EnemyKind::GranfaloonDebris, 0, THE_DEAD);
  if (e.params != OVER) put(crumb, px(e) + along(rest(e.params), 0x50), py(e) + down(rest(e.params), 0x50));
  for (int k = 0; k < 24; ++k) {
    Enemy d = crumb;
    debris(d, c);
    emit(c, d);
  }
  noise(c, e, sfx::BO1_UNK_7C7);
}

void update(Enemy& e, EnemyContext& c) {
  Enemy* core = core_of(c, e);
  if (!core) { e.gone = true; return; }
  if (beaten(c)) e.defeated = true;
  if (e.defeated && e.step < 2) return shatter(e, c, *core);
  switch (e.step) {
    case 0:
      dress(e, c, SHELL_ID, SET);
      e.frame = row(e)[0];
      e.z = row(e)[1];
      fit_box(e);
      e.step = 1;
      [[fallthrough]];
    case 1:
      e.hitbox_state = awake(c) ? 3 : 0;
      e.x = core->x;
      e.y = core->y;
      if (core->sub && !(c.rnd() & core->sub) && !crowded(c)) shed(e, c);
      break;
    default:
      break;
  }
}
}  // namespace shell

// --- the tentacles ----------------------------------------------------------
// params: which arm. The tentacle turns (rotate) off the way it rests, its
// head rides its end, and the head's beam comes out of that.
namespace arm {
constexpr int REACH = 40;

int way(const Enemy& e, const Enemy& tentacle) { return rest(e.params) + tentacle.rotate; }

void burn(Enemy& e, EnemyContext& c, const Enemy& core) {
  e.rotate = toward(e.rotate, along(e.spin, 160), 0x40);
  e.spin += 0x70;
  if (!e.step_s) {
    e.step_s = 1;
    e.timer = e.params;
    return;
  }
  ++e.timer;
  if (e.step_s == 1) {
    if (e.timer % 16 == 0) {
      noise(c, e, sfx::B07_STOMP);
      emit(c, flame(e, 4, BEFORE_ALL, rest(e.params)));
    }
    if (core.life < ASHES) return;
    noise(c, e, sfx::FIREBALL_SHOT_C);
    e.step_s = 2;
    return;
  }
  e.frame = 0;
  const int out = rest(e.params) + core.rotate;  // it goes round with the core
  put(e, px(core) + along(out, 24), py(core) + down(out, 24));
  if (e.timer % 4 == 0) emit(c, flame(e, 5, BEFORE_ALL, out + 0x200));
  if (core.life == SPENT) e.gone = true;
}

void tentacle(Enemy& e, EnemyContext& c) {
  const Enemy* core = core_of(c, e);
  if (!core) { e.gone = true; return; }
  const size_t root = size_t(e.params) * 2;
  put(e, px(*core) + kRoots[root], py(*core) + kRoots[root + 1]);
  if (beaten(c)) return burn(e, c, *core);
  e.opacity = kShades[size_t(e.params)];
  e.held = core->cycle >> e.params & 1;
  play_pairs(e.pose, e.pose_timer, e.sub, kWave.data());
  e.frame = e.sub + e.params * 7;
  if (!broken(*core, e.params)) return;
  if (!e.held) {
    e.rotate = toward(e.rotate, along(e.spin, 128), 0x10);
    e.spin += 0x30;
    return;
  }
  int at_him = heading(*core, c);
  if (at_him > 0x800) at_him -= 0x1000;
  e.rotate = toward(e.rotate, std::clamp(at_him - rest(e.params), -0x80, 0x80), 2);
}

void head(Enemy& e, EnemyContext& c) {
  const Enemy* stem = kin(c, e, EnemyKind::GranfaloonTentacle, e.params);
  const Enemy* core = core_of(c, e);
  if (!stem || !core) { e.gone = true; return; }
  const int out = way(e, *stem);
  put(e, px(*stem) + along(out, REACH), py(*stem) + down(out, REACH));
  e.rotate = out - 0x400;
  enum : int { IDLE, OPENING, FIRING, CLOSING, BURNING };
  if (beaten(c) && e.step != BURNING) {
    go(e, BURNING);
    e.timer = e.params;
    return;
  }
  switch (e.step) {
    case IDLE:
      if (!e.frame) e.frame = 0x3A;
      e.opacity = kShades[size_t(e.params)];
      if (stem->held) go(e, OPENING);
      break;
    case OPENING: {
      if (play(e, kOpen.data())) break;
      Enemy b = child_of(c, e, EnemyKind::GranfaloonBeam, "granfaloon_laser", e.params);
      b.z = e.z + 1;
      emit(c, b);
      go(e, FIRING);
      break;
    }
    case FIRING:
      if (!kin(c, e, EnemyKind::GranfaloonBeam, e.params)) go(e, CLOSING);
      break;
    case CLOSING:
      if (!play(e, kClose.data())) go(e, IDLE);
      break;
    case BURNING:
      if (++e.timer % 8 == 0) emit(c, flame(e, 3, BEFORE_ALL));
      if (core->life >= ASHES) e.gone = true;
      break;
  }
}

// The beam. x, y: its tip, which is what hurts, with the darts that run
// along it; aux_x, y: where it starts; life: how long; held: it has met the
// wall, at death_x, y; scale_x: its width.
void beam(Enemy& e, EnemyContext& c) {
  constexpr int START = 36;
  enum : int { SETUP, GATHER, SHINE, FADE };
  const Enemy* mouth = kin(c, e, EnemyKind::GranfaloonHead, e.params);
  Enemy* core = core_of(c, e);
  if (beaten(c) || !mouth || !core) { e.gone = true; return; }
  const int out = mouth->rotate + 0x400;
  const auto reach_out = [&](int far) { put(e, px(*mouth) + along(out, far), py(*mouth) + down(out, far)); };
  e.rotate = mouth->rotate;
  reach_out(START);
  e.aux_x = e.x;
  e.aux_y = e.y;
  switch (e.step) {
    case SETUP: {
      dress(e, c, LASER_ID, SET);
      e.half_w = e.half_h = 8;
      emit(c, bit(e, EnemyKind::GranfaloonMuzzle, e.params, e.z));
      e.step = GATHER;
      [[fallthrough]];
    }
    case GATHER:
      if (play(e, kGather.data())) return;
      emit(c, bit(e, EnemyKind::GranfaloonGlow, e.params, 0x88));
      e.frame = 0x66;
      e.life = START + 40;
      core->aux_state = 1;
      noise(c, e, sfx::GRANFALOON_LASER_ATTACK);
      go(e, SHINE);
      [[fallthrough]];
    case SHINE:
      e.life += 8;
      reach_out(e.life);
      if (e.held) {
        Enemy f = flame(e, 2, BEFORE_ALL);
        put(f, e.death_x + (c.rnd() & 0xF), e.death_y + (c.rnd() & 0xF));
        emit(c, f);
      } else if (solid(ground(c, px(e), py(e)))) {
        e.held = true;
        e.death_x = px(e);
        e.death_y = std::min(py(e), FLOOR);
      }
      if (std::min(px(e), py(e)) < -0x20 || std::max(px(e), py(e)) > 0x220) {
        e.scale_x = 0x100;
        go(e, FADE);
      }
      break;
    case FADE:
      reach_out(e.life);
      e.scale_x -= 4;
      if (e.scale_x > 0) break;
      core->aux_state = 0;
      e.gone = true;
      break;
  }
}

// The light where the beam starts, which sends its darts.
void glow(Enemy& e, EnemyContext& c) {
  const Enemy* from = kin(c, e, EnemyKind::GranfaloonBeam, e.params);
  if (!from) { e.gone = true; return; }
  constexpr int FADING = 3;
  e.frame = 0x64;
  e.x = from->aux_x;
  e.y = from->aux_y;
  e.rotate = from->rotate;
  e.scale_x = from->scale_x;
  if (++e.timer % 4 || from->step == FADING) return;
  Enemy d = child_of(c, e, EnemyKind::GranfaloonDart, "granfaloon_laser");
  d.turn = e.rotate + 0x400;
  emit(c, d);
}

// Nothing to see: it hurts, all along the beam.
void dart(Enemy& e, EnemyContext& c) {
  if (beaten(c)) { e.gone = true; return; }
  if (!e.step) {
    e.step = 1;
    e.frame = 0;
    e.anim_set = OVL | SET;
    e.half_w = e.half_h = 8;
    fling(e, e.turn, 96);
  }
  drift(e);
  if (!e.held && solid(ground(c, px(e), py(e)))) {
    e.held = true;
    Enemy f = flame(e, 2, BEFORE_ALL);
    f.x += fx_from_int(c.rnd() & 0xF);
    f.y += fx_from_int(c.rnd() & 0xF);
    emit(c, f);
  }
  if (px(e) < 0 || py(e) < 0 || px(e) > 0x200 || py(e) > 0x200) e.gone = true;
}

void muzzle(Enemy& e, EnemyContext& c) {
  const Enemy* mouth = kin(c, e, EnemyKind::GranfaloonHead, e.params);
  if (!mouth || beaten(c)) { e.gone = true; return; }
  e.rotate = mouth->rotate;
  put(e, px(*mouth) + along(e.rotate + 0x400, 24), py(*mouth) + down(e.rotate + 0x400, 24));
  if (!e.step_s) {
    if (play(e, kMuzzle.data())) return;
    e.step_s = 1;
    e.timer = 0x40;
    return;
  }
  e.frame = c.timer & 1 ? 0 : 0x60;
  e.scale_x = 0x100 + (e.timer & 7) * 3;
  if (--e.timer == 0) e.gone = true;
}
}  // namespace arm

// The core's laser: it bends toward him for a while, then flies straight.
// path: where it has been, x, y, the newest first.
void laser(Enemy& e, EnemyContext& c) {
  constexpr size_t TRAIL = 14;
  constexpr int BEND = 0x80;
  if (beaten(c)) { e.gone = true; return; }
  if (!e.step) {
    dress(e, c, LASER_ID, SET);
    e.frame = 0;
    e.half_w = e.half_h = 4;
    for (size_t k = 0; k < TRAIL; ++k) e.path.insert(e.path.end(), {px(e), py(e)});
    fling(e, e.turn, 128);
    e.timer = 12;
    e.step = 1;
  }
  drift(e);
  if (e.step == 1) {
    const int off = ((heading(e, c) - e.turn + 0x800) & 0xFFF) - 0x800;
    e.turn = (e.turn + std::clamp(off, -BEND, BEND)) & 0xFFF;
    fling(e, e.turn, 128);
    if (--e.timer == 0) {
      e.z = 0x50;  // out in front of the ball
      e.step = 2;
    }
  } else if (px(e) < -0x40 || py(e) < -0x40 || px(e) > 0x240 || py(e) > 0x200) {
    e.gone = true;
    return;
  }
  e.path.insert(e.path.begin(), {px(e), py(e)});
  e.path.resize(TRAIL * 2);
}

// --- the dead ---------------------------------------------------------------
namespace dead {
void smoulder(Enemy& e, EnemyContext& c, int kind, int dy, int behind) {
  Enemy f = flame(e, kind, e.z + behind);
  f.y += fx_from_int(dy);
  emit(c, f);
}

// One that falls: params, the shell it came off.
void faller(Enemy& e, EnemyContext& c) {
  if (beaten(c)) e.defeated = true;
  switch (e.step) {
    case 0: {
      dress(e, c, ZOMBIE_ID, SET);
      if (e.params != OVER) fling(e, rest(e.params) + c.rnd() - 0x80, 8);
      const int look = c.rnd() & 3;
      e.flip = c.rnd() & 1;
      e.frame = 0x73 + (look % 3) * 2;
      e.step = 1;
      [[fallthrough]];
    }
    case 1:
      drift(e);
      e.vy += FX(1.0 / 16);
      e.rotate = (e.rotate + 24) & 0xFFF;
      if (!e.defeated) break;
      noise(c, e, sfx::SMALL_FLAME_IGNITE);
      e.hitbox_state = 0;
      e.vy = 0;
      ++e.frame;  // the same, alight
      e.timer = 0x40;
      e.step = 2;
      break;
    default:
      drift(e);
      e.vy += FX(1.0 / 32);
      if (e.timer % 8 == 0) smoulder(e, c, 0, 0x14, -1);
      if (--e.timer == 0) e.gone = true;
      break;
  }
  if (py(e) > PIT) e.gone = true;
}

void burn(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      noise(c, e, sfx::SMALL_FLAME_IGNITE);
      e.hitbox_state = 0;
      e.frame = 0x71;
      e.timer = (c.rnd() & 0xF) + 0x10;
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (e.timer % 16 == 0) smoulder(e, c, 1, 0x18, 1);
      if (--e.timer) break;
      e.frame = 0x72;
      e.timer = 0x10;
      e.step_s = 2;
      break;
    default:
      if (e.timer % 8 == 0) smoulder(e, c, 0, 0x18, -1);
      if (--e.timer == 0) e.gone = true;
      break;
  }
}

void walker(Enemy& e, EnemyContext& c) {
  constexpr int FEET = 0x12;
  enum : int { SETUP, FALL, WALK, BURN };
  if (beaten(c)) e.defeated = true;
  if (e.defeated && e.step != BURN) go(e, BURN);
  switch (e.step) {
    case SETUP:
      dress(e, c, ZOMBIE_ID, SET);
      e.frame = 0x69;
      e.half_w = 8;
      e.half_h = FEET;
      e.flip = c.rnd() & 1;
      e.step = FALL;
      [[fallthrough]];
    case FALL: {
      drift(e);
      e.vy += FX(3.0 / 32);
      const Collider k = ground(c, px(e), py(e) + FEET);
      if (!solid(k)) break;
      e.y += fx_from_int(k.top);
      go(e, WALK);
      break;
    }
    case WALK:
      if (!e.step_s) {
        e.step_s = 1;
        e.flip = !he_is_left(e, c);
      }
      e.vx = e.flip ? FX(0.375) : -FX(0.375);
      play(e, kShamble.data());
      if (enemy_walk(e, c, kFeet.data()) & 0x80) e.gone = true;
      break;
    default:
      burn(e, c);
      break;
  }
}
}  // namespace dead

// Flames of seven kinds: 0, 1 rise off the burning dead (1 the fainter); 2
// where a beam strikes; 3 off a tentacle's head; 4 along the way it is given
// (turn); 5 the same, spreading and turned; 6 the pyre, which feeds itself.
void burn(Enemy& e, EnemyContext& c) {
  enum : int { RISING, FAINT, STRUCK, SMOKING, SENT, SPREADING, PYRE };
  if (!kFlames.loaded()) { e.gone = true; return; }
  if (!e.step) {
    e.step = 1;
    const uint16_t* row = &kFlames.data()[size_t(e.params) * 6];
    e.anim_set = row[0];
    e.palette = FLAME_PALETTE + row[2];
    e.blend = row[3];
    switch (e.params) {
      case RISING: case FAINT: fling(e, e.turn - 0x400, 16); break;
      case SMOKING: e.vy = -FX(0.25); break;
      case SENT: fling(e, e.turn, 16); break;
      case SPREADING: {
        const int way = e.turn + 0x100 - c.rnd() * 2;
        fling(e, way, 28 * 2);  // (it moves twice a frame)
        e.rotate = (way + 0x400) & 0xFFF;
        e.scale_x = 0x20;
        e.scale_y = 0xC0;
        e.opacity = 0x80;
        break;
      }
      case PYRE:
        e.opacity = 0x80;
        e.flip = c.rnd() & 1;
        e.vx = (c.rnd() << 8) - FX(0.5);
        e.vy = -FX(2.5);
        e.ay = -(c.rnd() << 4) - 0x1000;
        break;
      default: break;
    }
    return;
  }
  drift(e);
  if (e.params == SPREADING) {
    e.scale_x += 6;
    e.scale_y += 2;
  }
  if (e.params == PYRE) {
    e.vy += e.ay;
    if (ends_pair(e, 8)) {
      Enemy f = flame(e, PYRE, e.z);
      f.scale_x = e.scale_x;
      emit(c, f);
    }
  }
  if (e.opacity > 0) --e.opacity;
  const auto& frames = e.params == STRUCK || e.params == SMOKING ? kBurnC : e.params >= SPREADING ? kBurnB : kBurnA;
  if (!play(e, frames.data())) e.gone = true;
}

// --- the gates --------------------------------------------------------------
// One hangs over each way in (params 0 the right, 1 the left), drops and
// bounces as the ball wakes, and slides back up once the prize is out.
void gate(Enemy& e, EnemyContext& c) {
  enum : int { SETUP, HANG, FALL, STAND, RISE };
  const bool left = e.params & 1;
  const auto tiles = [&](const char* how) {
    if (c.tile_swaps) c.tile_swaps->push_back(std::string("crypt_") + how + (left ? "_1" : "_0"));
  };
  const auto dust = [&](int dy, bool upward) {
    Enemy d = shade(e, EnemyKind::CryptDust, e.params);
    d.sub = upward;
    d.x += fx_from_int(left ? 8 : -8);
    d.y += fx_from_int(dy);
    emit(c, d);
  };
  switch (e.step) {
    case SETUP:
      e.anim_set = OVL | 1;
      e.palette = 0;
      e.frame = 0x10 + (left ? 1 : 0);
      e.z = 0x5F;
      put(e, left ? 7 : 0x1F7, left ? 0x141 : 0x41);
      tiles("open");
      e.step = HANG;
      break;
    case HANG:
      if (awake(c)) e.step = FALL;
      break;
    case FALL: {
      constexpr int FOOT = 0x20;
      e.y += e.vy;
      e.vy += FX(0.5);
      const Collider k = ground(c, px(e), py(e) + FOOT);
      if (k.effects) {
        e.y += fx_from_int(k.top);
        e.vy = -e.vy / 4;
        if (c.lair && !c.lair->has(LairFight::THUD)) {
          c.lair->flags |= LairFight::THUD;
          noise(c, e, sfx::EXPLODE_B);
        }
        emit(c, make_intense_explosion(px(e) - 8 + (c.rnd() & 7) * 2, py(e) + FOOT, 0x10, e.z));
        dust(FOOT, false);
        if (e.vy > -FX(0.125)) {
          tiles("shut");
          e.step = STAND;
        }
      } else if (!e.held && e.vy > FX(4)) {
        e.held = true;
        dust(0x10, true);
      }
      break;
    }
    case STAND:
      if (!c.lair || !c.lair->has(LairFight::PRIZE)) break;
      tiles("open");
      e.flags |= eflag::DESTROY_OFF;
      e.step = RISE;
      break;
    default:
      e.y -= fx_from_int(1);
      break;
  }
}

// Seven crumbs of stone (path: x, y, and speeds; 16.16).
void crumbs(Enemy& e, EnemyContext&) {
  constexpr size_t CRUMBS = 7;
  if (!e.step) {
    e.step = 1;
    e.timer = 0x40;
    for (size_t k = 0; k < CRUMBS && kDust.loaded(); ++k) {
      int x = kDust[k * 2], y = kDust[k * 2 + 1];
      if (e.sub) x = std::exchange(y, -x);
      e.path.insert(e.path.end(), {e.x, e.y, e.params & 1 ? -x : x, y});
    }
  }
  for (size_t k = 0; k + 3 < e.path.size(); k += 4) {
    e.path[k] += e.path[k + 2];
    e.path[k + 1] += e.path[k + 3];
    e.path[k + 3] += 0x1000;
  }
  if (--e.timer == 0) e.gone = true;
}

}  // namespace

void update_granfaloon_entity(Enemy& e, EnemyContext& c) {
  // They all share the core's glow, a palette that runs through four.
  if (const Enemy* core = core_of(c, e)) e.pal2 = core->pal2;
  switch (e.kind) {
    case EnemyKind::Granfaloon: return core::update(e, c);
    case EnemyKind::GranfaloonShell: return shell::update(e, c);
    case EnemyKind::GranfaloonBack: return shell::back(e, c);
    case EnemyKind::GranfaloonPiece: return shell::piece(e, c);
    case EnemyKind::GranfaloonDebris: return shell::debris(e, c);
    case EnemyKind::GranfaloonTentacle: return arm::tentacle(e, c);
    case EnemyKind::GranfaloonHead: return arm::head(e, c);
    case EnemyKind::GranfaloonBeam: return arm::beam(e, c);
    case EnemyKind::GranfaloonGlow: return arm::glow(e, c);
    case EnemyKind::GranfaloonMuzzle: return arm::muzzle(e, c);
    case EnemyKind::GranfaloonDart: return arm::dart(e, c);
    case EnemyKind::GranfaloonLaser: return laser(e, c);
    case EnemyKind::GranfaloonZombie: return dead::walker(e, c);
    case EnemyKind::GranfaloonFaller: return dead::faller(e, c);
    case EnemyKind::GranfaloonFlame: return burn(e, c);
    case EnemyKind::CryptGate: return gate(e, c);
    case EnemyKind::CryptDust: return crumbs(e, c);
    default: return;
  }
}

}  // namespace rq
