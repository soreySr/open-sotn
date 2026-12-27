// The Succubus (succubus.h): the boss, her petals, false selves, orbs and
// wing spikes. Behaviour as the original's (decomp: src/st/dre/
// e_succubus.c); every number it reads from the disc is a suc.* game table.
#include "requiem/succubus.h"

#include <algorithm>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

uint32_t DreamFight::hash() const {
  return uint32_t(active) | uint32_t(talked) << 1 | uint32_t(over) << 2 | uint32_t(clones) << 3 | uint32_t(stung) << 7 |
         uint32_t(hold) << 8 | uint32_t(music + 1) << 12;
}

namespace {

constexpr int OVL = 0x8000;
constexpr int BOSS_ID = 0x156, PETAL_ID = 0x157, CLONE_ID = 0x158, BALL_ID = 0x159, SPIKE_ID = 0x15A;

const GameTable<uint8_t> kBeckon("suc.beckon", 6);
const GameTable<uint8_t> kReveal("suc.reveal", 10);
const GameTable<uint8_t> kLaugh("suc.laugh", 18);
const GameTable<uint8_t> kCrouch("suc.crouch", 12);
const GameTable<uint8_t> kTakeOff("suc.take_off", 36);
const GameTable<uint8_t> kHover("suc.hover", 16);
const GameTable<uint8_t> kTurn("suc.turn", 20);
const GameTable<uint8_t> kFly("suc.fly", 16);
const GameTable<uint8_t> kPullUp("suc.pull_up", 20);
const GameTable<uint8_t> kPetals("suc.petals", 16);
const GameTable<uint8_t> kBite("suc.bite", 16);
const GameTable<uint8_t> kTaunt("suc.taunt", 6);
const GameTable<uint8_t> kSplit("suc.split", 20);
const GameTable<uint8_t> kSpikes("suc.spikes", 22);
const GameTable<uint8_t> kRecover("suc.recover", 8);
const GameTable<uint8_t> kTumble("suc.tumble", 6);
const GameTable<uint8_t> kFallen("suc.fallen", 8);
const GameTable<uint8_t> kDying("suc.dying", 6);
const GameTable<uint8_t> kShoot("suc.shoot", 18);
const GameTable<uint8_t> kBall("suc.ball", 6);
const GameTable<uint8_t> kMotherTurn("suc.mother_turn", 8);
const GameTable<uint8_t> kMotherPlead("suc.mother_plead", 10);
const GameTable<uint8_t> kShootOrder("suc.shoot_order", 28);
const GameTable<int16_t> kSpikeAngles("suc.spike_angles", 4);
const GameTable<int8_t> kBoxes("suc.boxes", 56);
const GameTable<uint8_t> kBoxOf("suc.box_of", 92);

// Pictures of overlay set 1 that aren't only in the animations.
namespace pic {
constexpr int WINGS_LEVEL = 26, SWOOP = 36, BACK_OFF = 47, HOLD_A = 50, HOLD_B = 51, WINGS_A = 62, WINGS_B = 63,
              PETAL = 64, MOTHER = 82, MOTHER_DOWN = 83, MOTHER_UP = 84, SPIKE = 85, SPIKE_TIP = 86, LOOK_UP = 4;
}

constexpr int kFalseSelves = 6;
constexpr int kMarkX = 416, kFloorY = 175;           // where she takes his mother's place (room px)
constexpr int kWest = 40, kEast = 480, kCeiling = 48;  // how far she may go
constexpr int kRoomWidth = 512;

// ---- small helpers ----
int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
void put_x(Enemy& e, int x) { e.x = fx_from_int(x) | (e.x & 0xFFFF); }
void put_y(Enemy& e, int y) { e.y = fx_from_int(y) | (e.y & 0xFFFF); }
void step_to(Enemy& e, int step) { e.step = step; e.step_s = 0; e.pose = 0; e.pose_timer = 0; }
void sub_to(Enemy& e, int step_s) { e.step_s = step_s; e.pose = 0; e.pose_timer = 0; }
int play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs); }
// The last frame of an animation's `n`th picture.
bool ending(const Enemy& e, int n) { return e.pose_timer == 0 && e.pose == n; }
void travel(Enemy& e) { e.x += e.vx; e.y += e.vy; }
void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }
int apart(const Enemy& e, const EnemyContext& c) { return std::abs(px(e) - c.player_x); }
// The way she turns to face Alucard (flip: facing right).
bool toward_him(const Enemy& e, const EnemyContext& c) { return px(e) <= c.player_x; }
fx slowed(fx v, int shift) { return v - (v >> shift); }
void head(Enemy& e, int angle, int speed) {  // 4096ths of a turn, 4096ths of a pixel (16.16 / 16)
  e.turn = angle & 0xFFF;
  e.vx = fx(speed * icos(e.turn));
  e.vy = fx(speed * isin(e.turn));
}
int turn_toward(int from, int to, int most) {
  const int d = ((to - from + 0x800) & 0xFFF) - 0x800;
  return (from + std::clamp(d, -most, most)) & 0xFFF;
}

void dress(Enemy& e, const EnemyContext& c, int id) {
  const auto* in = c.init_for(id);
  e.anim_set = in ? in->at(0) : (OVL | 1);
  e.palette = in ? in->at(3) : 0;
}
// Her hitbox goes with the picture.
void fit(Enemy& e) {
  if (e.frame < 0 || size_t(e.frame) >= kBoxOf.size() || !kBoxOf.loaded()) return;
  const int8_t* b = &kBoxes[size_t(kBoxOf[size_t(e.frame)]) * 4];
  e.off_back = b[0];
  e.off_y = b[1];
  e.half_w = b[2];
  e.half_h = b[3];
}

Enemy spawn_from(const Enemy& from, EnemyKind kind) {
  Enemy n;
  n.kind = kind;
  n.x = from.x;
  n.y = from.y;
  n.flip = from.flip;
  n.z = from.z;
  n.tag = from.tag;
  n.anim_set = from.anim_set;
  n.palette = from.palette;
  n.hitbox_state = 0;
  n.half_w = n.half_h = 0;
  n.flags = eflag::KEEP_ALIVE;
  return n;
}
Enemy attack_from(const EnemyContext& c, const Enemy& from, EnemyKind kind, const char* name, int id) {
  Enemy n = spawn_from(from, kind);
  if (c.defs) {
    if (const auto d = c.defs->find(name); d != c.defs->end()) {
      n = make_enemy(d->second, 0, 0);
      n.kind = kind;
      n.x = from.x;
      n.y = from.y;
      n.flip = from.flip;
      n.z = from.z;
      n.tag = from.tag;
    }
  }
  dress(n, c, id);
  return n;
}
// Puts in an entity she made: like the original's, made in a later slot
// than its maker, it already runs its first frame in this one.
void bring_in(EnemyContext& c, Enemy n) {
  update_succubus_entity(n, c);
  if (c.spawned && !n.gone) c.spawned->push_back(std::move(n));
}
Enemy* partner(EnemyContext& c, const Enemy& e, EnemyKind kind, int which = -1) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == kind && o.tag == e.tag && (which < 0 || o.anchor == which)) return &o;
  return nullptr;
}

// ---------------------------------------------------------------------------
// Herself. e.step is one of Step; a hit makes her tumble only in the odd
// ones. e.timer: frames left of what she is doing; e.cycle: the step that
// follows the turn or pull-up she is in; e.sub: her signal to what she has
// made (spikes out, false selves loose); e.delay: this cloud of petals can
// be the one that curses him.
namespace boss {
enum Step {
  SETUP = 0, MOTHER = 1, MOTHER_TALKS = 2, HERSELF = 3, RISES = 4, HOVER = 5, FLY = 7, PETALS = 8, CHARGE = 9,
  SPLIT = 11, SPIKES = 12, TAUNT = 13, TUMBLE = 14, TURN = 15, PULL_UP = 16, BEATEN = 18,
};

void turn_then(Enemy& e, int next) { step_to(e, TURN); e.cycle = next; }
void pull_up_then(Enemy& e, int next) { step_to(e, PULL_UP); e.cycle = next; }
void on_her_mark(Enemy& e) {
  e.flip = false;
  put_x(e, kMarkX);
  put_y(e, kFloorY);
}
void flap(Enemy& e, EnemyContext& c, const uint8_t* wings) {
  play(e, wings);
  if (ending(e, 3)) noise(c, e, sfx::BOSS_WING_FLAP);
}

void mother(Enemy& e, DreamFight& f) {
  e.frame = pic::MOTHER;
  if (f.talked) {  // no disguise: she waits crouched for him to come near
    on_her_mark(e);
    step_to(e, RISES);
    e.step_s = 3;
  }
  if (f.cue() & dream::before::SHE_TURNS) step_to(e, MOTHER_TALKS);
}

// His mother's part of the talk: each cue moves her on to the next pose.
void mother_talks(Enemy& e, DreamFight& f) {
  using namespace dream::before;
  if (f.skipping) sub_to(e, 4);
  const auto on = [&](uint32_t cue) { return (f.cue() & cue) != 0; };
  switch (e.step_s) {
    case 0:
      play(e, kMotherTurn);
      if (on(PLEADS)) sub_to(e, 1);
      break;
    case 1:
      play(e, kMotherPlead);
      if (on(LOOKS_DOWN)) {
        e.frame = pic::MOTHER_UP;
        sub_to(e, 2);
      }
      break;
    case 2:
      if (on(STARTS)) sub_to(e, 3);
      break;
    case 3:
      e.frame = pic::MOTHER_DOWN;
      if (on(SETTLES)) sub_to(e, 4);
      break;
    case 4:
      e.frame = pic::MOTHER_UP;
      if (on(UNMASKED)) step_to(e, HERSELF);
      break;
  }
}

void unmasked(Enemy& e, DreamFight& f) {
  using namespace dream::before;
  if (f.skipping && e.step_s) {
    step_to(e, RISES);
    return;
  }
  const auto until = [&](uint32_t cue, int next) { if (f.cue() & cue) sub_to(e, next); };
  switch (e.step_s) {
    case 0:
      on_her_mark(e);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      play(e, kBeckon);
      until(LOOKS_UP, 2);
      break;
    case 2:
      e.frame = pic::LOOK_UP;
      until(UNFOLDS, 3);
      break;
    case 3:
      play(e, kReveal);
      until(LAUGHS, 4);
      break;
    case 4:
      if (!play(e, kLaugh)) step_to(e, RISES);
      break;
  }
}

void rises(Enemy& e, EnemyContext& c, DreamFight& f) {
  if (e.step_s == 3) {
    play(e, kCrouch);
    if (apart(e, c) < 96) sub_to(e, 1);
    return;
  }
  if (e.step_s == 0) {
    if (!play(e, kCrouch)) sub_to(e, 1);
    return;
  }
  if (e.step_s == 1) {
    f.music = dream::BOSS_MUSIC;
    f.met_due = true;
    e.vx = 0;
    e.vy = -FX(4);
    e.step_s = 2;
  }
  travel(e);
  e.vy = std::min(e.vy + FX(0.125), fx(0));
  if (!play(e, kTakeOff)) step_to(e, HOVER);
}

void hover(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.timer = 64;
    e.step_s = 1;
  }
  flap(e, c, kHover);
  if (--e.timer <= 0 || apart(e, c) < 80) turn_then(e, FLY);
}

// Drifting: she speeds up toward the way she looks, or back from it (e.backward).
void drift(Enemy& e) {
  const fx push = e.flip != e.backward ? FX(0.09375) : -FX(0.09375);
  e.vx = std::clamp(e.vx + push, -FX(1.375), FX(1.375));
}

void fly(Enemy& e, EnemyContext& c) {
  if (e.step_s == 2) {  // away from the wall behind her
    drift(e);
    flap(e, c, kFly);
    travel(e);
    if (--e.timer == 0) e.step_s = 0;
    return;
  }
  // e.attack_timer: the attack she has in mind; e.alpha: how high up the
  // screen she keeps.
  if (e.step_s == 0) {
    e.vy = 0;
    e.timer = (c.rnd() & 31) + 32;
    e.attack_timer = PETALS;
    e.alpha = 88;
    if ((c.rnd() & 3) == 0) {
      if (c.rnd() & 1) {
        e.attack_timer = SPIKES;
        e.alpha = 120;
      } else {
        e.attack_timer = SPLIT;
      }
    }
    e.backward = false;
    e.step_s = 1;
  }
  flap(e, c, kFly);
  travel(e);
  const int low = py(e) - c.cam_y - e.alpha;
  if (std::abs(low) > 8) e.vy = low > 0 ? -FX(0.75) : FX(0.75);
  drift(e);

  const int gap = apart(e, c), keep = e.attack_timer == SPLIT ? 64 : 96;
  if (gap != keep) e.backward = gap < keep;
  if (e.flip != toward_him(e, c) && gap > 16) pull_up_then(e, SPLIT);  // he got behind her
  const int behind = e.flip ? kRoomWidth - px(e) : px(e);
  if (behind > 416) {
    e.backward = false;
    e.timer = 96;
    ++e.step_s;
  }
  if (e.timer) {
    --e.timer;
  } else if (gap < 96) {
    if (e.attack_timer == PETALS) step_to(e, PETALS);
    else pull_up_then(e, e.attack_timer);
  }
}

void turn(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.flip = toward_him(e, c);
    e.step_s = 1;
  }
  if (!play(e, kTurn)) step_to(e, e.cycle);
}

void petals(Enemy& e, EnemyContext& c, DreamFight& f) {
  if (e.step_s == 0) {
    e.flip = toward_him(e, c);
    e.delay = !f.cursed;
    f.stung = false;
    e.step_s = 1;
  }
  if (e.step_s == 1) {
    if (play(e, kPetals)) return;
    e.timer = 128;
    noise(c, e, sfx::SUCCUBUS_LAUGH);
    e.step_s = 2;
    return;
  }
  if (e.timer % 2 == 0) {
    Enemy p = attack_from(c, e, EnemyKind::SuccubusPetal, "succubus_petal", PETAL_ID);
    p.z = e.z - 1;
    bring_in(c, p);
  }
  if (e.timer % 64 == 0) noise(c, e, sfx::GLASS_SHARDS);
  if (--e.timer == 0) step_to(e, FLY);
  if (e.delay) {
    if (f.cursed) step_to(e, CHARGE);  // it took: now for a bite
  } else if (f.stung && apart(e, c) > 72) {
    turn_then(e, TAUNT);
  }
}

void charge(Enemy& e, EnemyContext& c, DreamFight& f) {
  using Hold = DreamFight::Hold;
  const int ahead = e.flip ? 1 : -1;
  const int lips_x = c.player_x - 16 * ahead;  // where she stands to bite
  switch (e.step_s) {
    case 0:
      e.timer = 112;
      e.frame = pic::SWOOP;
      noise(c, e, sfx::UNK_SUCCUBUS_86F);
      e.step_s = 1;
      [[fallthrough]];
    case 1: {
      head(e, iatan2(c.player_y - py(e), lips_x - px(e)), 32);
      if (e.vx * ahead < 0) e.vx = 0;  // she never backs up
      travel(e);
      const int reach = (c.player_x - px(e)) * ahead - 4;
      const bool caught = f.catchable && std::abs(c.player_y - py(e)) < 12 && reach >= 0 && reach < 24;
      if (caught) {
        f.hold = Hold::Caught;
        e.hitbox_state = 0;
        e.step_s = 2;
      }
      if (py(e) > 176) put_y(e, 176);
      if (!caught && --e.timer == 0) {
        e.delay = 0;
        step_to(e, FLY);
      }
      break;
    }
    case 2:
      put_x(e, lips_x);
      put_y(e, c.player_y);
      noise(c, e, sfx::SUCCUBUS_ILL_SUCK_YOU_DRY);
      e.step_s = 3;
      [[fallthrough]];
    case 3: {
      if (play(e, kBite)) break;
      f.bite_damage = 35;  // STAND-IN; the disc's is the bite's own entry
      if (c.defs)
        if (const auto d = c.defs->find("succubus_bite"); d != c.defs->end()) f.bite_damage = d->second.attack;
      f.hold = Hold::Bitten;
      e.timer = 48;
      e.step_s = 4;
      break;
    }
    case 4:
      if (--e.timer) break;
      f.hold = Hold::Free;
      e.hitbox_state = 3;
      e.vx = -FX(4) * ahead;
      e.vy = -FX(4);
      e.frame = pic::BACK_OFF;
      e.timer = 24;
      e.step_s = 5;
      break;
    case 5:
      travel(e);
      e.vx = slowed(e.vx, 5);
      e.vy = slowed(e.vy, 5);
      if (--e.timer == 0) step_to(e, TAUNT);
      break;
  }
}

void taunt(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.timer = 80;
    e.flip = toward_him(e, c);
    noise(c, e, e.delay ? sfx::SUCCUBUS_DELICIOUS : sfx::SUCCUBUS_LAUGH);
    e.delay = 0;
    e.step_s = 1;
  }
  play(e, kTaunt);
  if (--e.timer == 0 || apart(e, c) < 32) step_to(e, FLY);
}

// Six false selves glide out to places 64 px apart along the room, leaving
// the one she stands in, each with its turn to shoot.
void part_from_herself(const Enemy& e, EnemyContext& c) {
  int first = px(e) - 192;
  if (first < 32) first = 96 - (32 - first) % 64;
  if (first + 384 > 480) first = 32 + (first + 384 - 480) % 64;
  const uint8_t* turns = &kShootOrder[size_t(c.rnd() & 3) * 7];
  int place = first;
  for (int i = 0; i < kFalseSelves; ++i, place += 64) {
    if (place == px(e)) place += 64;
    Enemy n = attack_from(c, e, EnemyKind::SuccubusClone, "succubus_clone", CLONE_ID);
    n.anchor = i;
    n.params = turns[i];
    n.death_x = place;
    bring_in(c, n);
  }
}

void split(Enemy& e, EnemyContext& c, DreamFight& f) {
  enum { FOLD, PART, GLIDE, SWAP, UNFOLD, SIGNAL, HIDE };
  switch (e.step_s) {
    case PART:
      f.clones = kFalseSelves;
      part_from_herself(e, c);
      e.hitbox_state = 0;
      e.timer = 64;
      noise(c, e, sfx::SUCCUBUS_DUPLICATES);
      noise(c, e, sfx::PSWORD_TWIRL);
      e.step_s = GLIDE;
      [[fallthrough]];
    case GLIDE:
      if (--e.timer == 0) e.step_s = SWAP;
      [[fallthrough]];
    case FOLD:
      e.sub = 0;
      play(e, kSplit);
      if (e.step_s == FOLD && ending(e, 4)) e.step_s = PART;
      break;
    case SWAP:
      if (Enemy* o = partner(c, e, EnemyKind::SuccubusClone, c.rnd() % kFalseSelves)) {
        std::swap(o->x, e.x);
        std::swap(o->y, e.y);
      }
      e.hitbox_state = 3;
      e.step_s = UNFOLD;
      [[fallthrough]];
    case UNFOLD:
      if (!play(e, kSplit)) sub_to(e, SIGNAL);
      break;
    case SIGNAL:
      if (play(e, kRecover)) break;
      e.sub = 1;
      sub_to(e, HIDE);
      break;
    case HIDE:
      // She never shoots herself: the one that doesn't is the one to strike.
      e.frame = pic::WINGS_LEVEL;
      if (f.clones == 0) step_to(e, HOVER);
      break;
  }
}

void spikes(Enemy& e, EnemyContext& c, DreamFight& f) {
  enum { SPREAD, READY, OUT, BACK, REST };
  switch (e.step_s) {
    case SPREAD:
      e.flip = false;
      e.sub = 0;
      f.stung = false;
      for (int i = 0; i < 8; ++i) {
        const bool right = i >= 4;
        Enemy s = spawn_from(e, EnemyKind::SuccubusSpike);
        dress(s, c, BOSS_ID);
        s.anchor = i;
        s.params = i & 3;
        s.flip = right;
        s.x += fx_from_int(right ? 4 : -5);
        s.y -= fx_from_int(27);
        Enemy t = attack_from(c, s, EnemyKind::SuccubusSpikeTip, "succubus_spike_tip", SPIKE_ID);
        t.anchor = i;
        t.rotate = kSpikeAngles[size_t(s.params)];
        bring_in(c, s);
        bring_in(c, t);
      }
      e.step_s = READY;
      [[fallthrough]];
    case READY:
      if (play(e, kSpikes)) break;
      e.sub = 1;
      noise(c, e, sfx::GUARD_TINK);
      noise(c, e, sfx::SUCCUBUS_WING_ATTACK);
      e.timer = 64;
      sub_to(e, OUT);
      break;
    case OUT:
      if (--e.timer) break;
      e.sub = 0;
      e.timer = 64;
      e.step_s = BACK;
      break;
    case BACK:
      if (--e.timer == 0) e.step_s = REST;
      break;
    case REST:
      if (!play(e, kRecover)) step_to(e, HOVER);
      if (f.stung && apart(e, c) > 64) turn_then(e, TAUNT);
      break;
  }
}

void tumble(Enemy& e, EnemyContext& c, DreamFight& f) {
  if (e.step_s == 0) {
    noise(c, e, (c.rnd() & 1) ? sfx::SUCCUBUS_PAIN_A : sfx::SUCCUBUS_PAIN_B);
    e.timer = 32;
    f.clones = 0;
    e.vx = toward_him(e, c) ? -FX(2) : FX(2);
    e.vy = -FX(2);
    e.step_s = 1;
  }
  play(e, kTumble);
  travel(e);
  e.vx = slowed(e.vx, 5);
  e.vy = slowed(e.vy, 5) + FX(0.0625);
  if (--e.timer == 0) pull_up_then(e, (c.rnd() & 1) ? SPIKES : SPLIT);
}

void beaten(Enemy& e, EnemyContext& c, DreamFight& f) {
  enum { CRY, HOP, FALL, LIE, FADE };
  switch (e.step_s) {
    case CRY:
      noise(c, e, sfx::SUCCUBUS_DEFEAT);
      f.won_due = true;
      f.over = true;
      if (f.hold != DreamFight::Hold::None) f.hold = DreamFight::Hold::Free;
      f.clones = 0;
      e.vx = e.vy = 0;
      if (py(e) > 160) {  // too near the floor to fall: up a little first
        e.vy = -FX(2);
        e.step_s = HOP;
      } else {
        e.step_s = FALL;
      }
      break;
    case HOP:
    case FALL:
      play(e, kTumble);
      travel(e);
      e.vy += FX(0.125);
      if (e.step_s == HOP) {
        if (e.vy > 0) e.step_s = FALL;
        break;
      }
      if (py(e) <= kFloorY) break;
      noise(c, e, sfx::STOMP_HARD_A);
      put_y(e, kFloorY);
      sub_to(e, LIE);
      // Toward him, unless a wall leaves him no room on that side.
      e.flip = px(e) < 80 || (px(e) <= 432 && toward_him(e, c));
      f.fell_facing_right = e.flip;
      f.raise(dream::after::SHE_LANDED);
      break;
    case LIE:
      play(e, kFallen);
      if (f.cue() & dream::after::WHITE_OUT) sub_to(e, FADE);
      break;
    case FADE:
      play(e, kDying);
      break;
  }
}

void setup(Enemy& e, EnemyContext& c) {
  dress(e, c, BOSS_ID);
  e.flags |= eflag::KEEP_ALIVE;
  Enemy w = spawn_from(e, EnemyKind::SuccubusWings);
  w.z = 0x94 + 4;  // in front of Alucard
  bring_in(c, w);
  step_to(e, MOTHER);
}
}  // namespace boss

void update_boss(Enemy& e, EnemyContext& c, DreamFight& f) {
  using namespace boss;
  if ((e.hit_flags & 3) && (e.step & 1)) step_to(e, TUMBLE);
  if (e.defeated && e.step != BEATEN) {
    e.hitbox_state = 0;
    step_to(e, BEATEN);
  }
  if (e.step == SETUP) setup(e, c);
  switch (e.step) {
    case MOTHER: mother(e, f); break;
    case MOTHER_TALKS: mother_talks(e, f); break;
    case HERSELF: unmasked(e, f); break;
    case RISES: rises(e, c, f); break;
    case HOVER: hover(e, c); break;
    case FLY: fly(e, c); break;
    case PETALS: petals(e, c, f); break;
    case CHARGE: charge(e, c, f); break;
    case SPLIT: split(e, c, f); break;
    case SPIKES: spikes(e, c, f); break;
    case TAUNT: taunt(e, c); break;
    case TUMBLE: tumble(e, c, f); break;
    case TURN: turn(e, c); break;
    case PULL_UP: if (!play(e, kPullUp)) step_to(e, e.cycle); break;
    case BEATEN: beaten(e, c, f); break;
  }
  if (e.vx < 0) put_x(e, std::max(px(e), kWest));
  else put_x(e, std::min(px(e), kEast));
  if (e.vy < 0) put_y(e, std::max(py(e), kCeiling));
  fit(e);
  f.boss_x = px(e);
  f.boss_faces_right = e.flip;
}

// ---------------------------------------------------------------------------
// What she makes.

// Her wings folding over Alucard while she holds him.
void update_wings(Enemy& e, EnemyContext& c) {
  const Enemy* b = partner(c, e, EnemyKind::Succubus);
  if (!b) { e.gone = true; return; }
  e.x = b->x;
  e.y = b->y;
  e.flip = b->flip;
  e.anim_set = b->anim_set;
  e.palette = b->palette;
  e.frame = b->frame == pic::HOLD_A ? pic::WINGS_A : b->frame == pic::HOLD_B ? pic::WINGS_B : 0;
}

// A petal: thrown out ahead of her, slowing, then drifting on as it spins.
// Anything it touches, or that touches it, is its end.
void update_petal(Enemy& e, EnemyContext& c, DreamFight& f) {
  if (e.hit_flags & 0x80) f.stung = true;
  if (f.over || e.defeated || e.hit_flags) {
    Enemy x = spawn_from(e, EnemyKind::Explosion);
    x.anim_set = x.palette = 0;
    x.flags = eflag::DESTROY_OFF;
    if (c.spawned) c.spawned->push_back(x);
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    e.flags |= 0x500000;  // nothing holds it up as it is struck
    e.rotate = (c.rnd() << 4 | (c.rnd() & 15)) & 0xFFF;
    e.frame = pic::PETAL + (c.rnd() & 3) % 3;
    const int down = (c.rnd() & 31) * 16 + 0xC0;
    head(e, e.flip ? down : 0x800 - down, 0x38 + (c.rnd() & 31));
    e.timer = (c.rnd() & 31) + 16;
    e.step = 1;
  }
  if (e.step == 2) {
    travel(e);
    e.rotate = (e.rotate + e.timer) & 0xFFF;
    return;
  }
  e.vx = slowed(e.vx, 6);
  e.vy = slowed(e.vy, 6);
  travel(e);
  if (--e.timer) return;
  e.timer = (c.rnd() & 31) + 32;
  e.step = 2;
}

// A false self: glides to its place copying her every pose, then waits its
// turn and throws two orbs, again and again. Any blow undoes it.
void update_clone(Enemy& e, EnemyContext& c, DreamFight& f) {
  enum { SETUP, GLIDE, COPY, WAIT, SHOOT, VANISH };
  const Enemy* real = partner(c, e, EnemyKind::Succubus);
  if (e.step != VANISH && (f.clones == 0 || e.defeated || e.hit_flags || !real)) {
    if (f.clones) --f.clones;
    e.defeated = true;
    e.hitbox_state = 0;
    if (c.sounds) c.sounds->push_back(sfx::BOSS_CLONE_DISAPPEAR | 0x54 << 16 | 9 << 24);
    step_to(e, VANISH);
    e.timer = 32;
    e.art = e.frame;
  }
  const auto copy_her = [&] {
    e.frame = real->frame;
    e.flip = real->flip;
  };
  switch (e.step) {
    case SETUP:
      e.flags |= 0x500000 | eflag::KEEP_ALIVE;
      e.hitbox_state = 0;
      e.vx = fx_from_int(e.death_x - px(e)) / 64;
      e.vy = 0;
      e.timer = 64;
      e.step = GLIDE;
      [[fallthrough]];
    case GLIDE:
      travel(e);
      copy_her();
      if (--e.timer) break;
      e.hitbox_state = 3;
      step_to(e, COPY);
      break;
    case COPY:
      copy_her();
      if (!real->sub) break;
      e.timer = e.params * 48 + 1;
      step_to(e, WAIT);
      break;
    case WAIT:
      e.frame = pic::WINGS_LEVEL;
      if (--e.timer == 0) step_to(e, SHOOT);
      break;
    case SHOOT:
      if (e.step_s == 0) {
        e.sub = 0;  // set as she lets the orbs go
        e.step_s = 1;
      }
      if (!play(e, kShoot)) {
        e.timer = 288;
        step_to(e, WAIT);
        break;
      }
      if (ending(e, 4)) {
        noise(c, e, sfx::RIC_SUC_REVIVE);
        for (int i = 0; i < 2; ++i) {
          Enemy o = attack_from(c, e, EnemyKind::SuccubusBall, "succubus_ball", BALL_ID);
          o.anchor = e.anchor;
          o.params = i;
          o.x += fx_from_int(i ? -2 : 2);
          o.y -= fx_from_int(10);
          o.z = e.z + 1;
          bring_in(c, o);
        }
      }
      if (ending(e, 5)) {
        noise(c, e, sfx::SUCCUBUS_HOMING_ORB_ATTACK);
        noise(c, e, sfx::SUCCUBUS_HOMING_ORB);
        noise(c, e, sfx::FIRE_SHOT);
        e.sub = 1;
      }
      break;
    case VANISH:
      e.frame = (e.timer & 1) ? 0 : e.art;
      if (--e.timer == 0) e.gone = true;
      return;
  }
  fit(e);
}

// A pink orb: grows between its maker's hands, then homes in for 128
// frames and flies straight on.
void update_ball(Enemy& e, EnemyContext& c, DreamFight& f) {
  enum { SETUP, GROW, LOOSE, HOME, STRAIGHT };
  if (f.over) { e.gone = true; return; }
  if (e.step == SETUP) {
    e.blend = 0x30;
    e.scale_x = 0;
    e.step = GROW;
  }
  play(e, kBall);
  if (e.step == GROW) {
    e.scale_x = std::min(e.scale_x + 4, 0x100);
    e.scale_y = e.scale_x;
    const Enemy* maker = partner(c, e, EnemyKind::SuccubusClone, e.anchor);
    // Made this frame, by one that is still going through its own update.
    if (!maker || maker->defeated) { e.gone = true; return; }
    if (maker->sub) {
      e.scale_x = e.scale_y = 0x100;
      e.step = LOOSE;
    }
    return;
  }
  if (e.step == LOOSE) {
    head(e, (e.params << 10) + 0x200, 0x38);
    e.timer = 128;
    e.step = HOME;
  }
  travel(e);
  if (e.step == STRAIGHT) return;
  head(e, turn_toward(e.turn, iatan2(c.player_y - py(e), c.player_x - px(e)), 0x10), 0x38);
  if (--e.timer == 0 || (e.hit_flags & 0x80)) {
    e.flags = (e.flags & ~eflag::KEEP_ALIVE) | eflag::DESTROY_OFF;
    e.step = STRAIGHT;
  }
}

// A wing's spike, stretching out along its angle while she signals, and its
// tip, the part that hurts, riding 44 px down it (longer as it stretches).
void update_spike(Enemy& e, EnemyContext& c, DreamFight& f) {
  enum { SETUP, WAIT, OUT, BACK };
  const Enemy* real = partner(c, e, EnemyKind::Succubus);
  if (f.over || !real) { e.gone = true; return; }
  if (e.step == SETUP) {
    e.frame = 0;
    e.rotate = kSpikeAngles[size_t(e.params)];
    e.scale_x = 0x100;
    e.step = WAIT;
  }
  if (e.step == WAIT) {
    if (real->sub) e.step = OUT;
    return;
  }
  if (e.step == OUT) {
    e.frame = pic::SPIKE;
    e.scale_x = std::min(e.scale_x + 0x40, 0x600);
    if (!real->sub) e.step = BACK;
  } else {
    e.scale_x -= 0x40;
    if (e.scale_x < 0x100) e.gone = true;
  }
}

void update_spike_tip(Enemy& e, EnemyContext& c, DreamFight& f) {
  if (e.step == 0) {
    e.hitbox_state = 0;
    e.frame = 0;
    e.step = 1;
    return;
  }
  const Enemy* s = partner(c, e, EnemyKind::SuccubusSpike, e.anchor);
  if (f.over || !s) { e.gone = true; return; }
  if (e.hit_flags) f.stung = true;
  if (!s->frame) return;
  e.frame = pic::SPIKE_TIP;
  e.hitbox_state = 1;
  const int along = s->scale_x * 44 >> 8, angle = e.flip ? e.rotate : 0x800 - e.rotate;
  put_x(e, px(*s) + (along * icos(angle) >> 12));
  put_y(e, py(*s) - (along * isin(angle) >> 12));
}

}  // namespace

void update_succubus_entity(Enemy& e, EnemyContext& c) {
  DreamFight none;  // out of her dream (a test, a mod's room): nobody to share with
  DreamFight& f = c.dream ? *c.dream : none;
  switch (e.kind) {
    case EnemyKind::Succubus: update_boss(e, c, f); break;
    case EnemyKind::SuccubusPetal: update_petal(e, c, f); break;
    case EnemyKind::SuccubusWings: update_wings(e, c); break;
    case EnemyKind::SuccubusClone: update_clone(e, c, f); break;
    case EnemyKind::SuccubusBall: update_ball(e, c, f); break;
    case EnemyKind::SuccubusSpike: update_spike(e, c, f); break;
    case EnemyKind::SuccubusSpikeTip: update_spike_tip(e, c, f); break;
    default: break;
  }
}

}  // namespace rq
