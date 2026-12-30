// The Underground Caverns' own creatures: the Toad and its tongue, the Frog
// and the Killer Fish (decomp: src/st/e_toad.h, e_frog.h, e_killer_fish.h,
// built into st/no4). Behaviour as the original's; every number it reads
// from the disc is a no4.* game table.
#include <algorithm>
#include <cstdlib>
#include <utility>
#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {
namespace {

constexpr int OVL = 0x8000;
constexpr int TOAD_ID = 0x06A, FROG_ID = 0x06B, KILLER_FISH_ID = 0x15E, FISHHEAD_ID = 0x115;

// The toad (e_toad.h).
const GameTable<uint8_t> kToadLook("no4.toad_look", 12);       // looking about
const GameTable<uint8_t> kToadCrouch("no4.toad_crouch", 16);   // gathering for a jump
const GameTable<uint8_t> kToadLand("no4.toad_land", 4);
const GameTable<uint8_t> kToadOpen("no4.toad_open", 12);       // mouth opening
const GameTable<uint8_t> kToadShut("no4.toad_shut", 8);
const GameTable<uint8_t> kToadTongue("no4.toad_tongue", 28);   // played by the tongue
const GameTable<int16_t> kToadFeet("no4.toad_feet", 8);
const GameTable<int16_t> kToadTongueBox("no4.toad_tongue_box", 14);  // per tongue frame 9-15: x offset, half width
const GameTable<int16_t> kToadJumpWaits("no4.toad_jump_waits", 8);
const GameTable<int16_t> kToadLickWaits("no4.toad_lick_waits", 8);
const GameTable<int32_t> kToadLeaps("no4.toad_leaps", 8);      // four (vx, vy) pairs, 16.16
// The frog (e_frog.h).
const GameTable<uint8_t> kFrogThroat("no4.frog_throat", 12);
const GameTable<uint8_t> kFrogTongue("no4.frog_tongue", 44);
const GameTable<uint8_t> kFrogHop("no4.frog_hop", 8);
const GameTable<int16_t> kFrogFeet("no4.frog_feet", 8);
const GameTable<int32_t> kFrogLeaps("no4.frog_leaps", 8);
const GameTable<uint8_t> kFrogRuns("no4.frog_runs", 8);       // four (pattern, starting leap) pairs
// The killer fish (e_killer_fish.h).
const GameTable<uint8_t> kFishIdle("no4.fish_idle", 12);
const GameTable<uint8_t> kFishSwim("no4.fish_swim", 20);
const GameTable<uint8_t> kFishTurn("no4.fish_turn", 12);
const GameTable<int16_t> kFishPuffAt("no4.fish_puff_at", 10);
const GameTable<uint8_t> kFishPuff("no4.fish_puff", 28);

// The fishhead (e_fishhead.c).
const GameTable<uint8_t> kHeadIdle("no4.fishhead_idle", 8);
const GameTable<uint8_t> kHeadWindUp("no4.fishhead_wind_up", 68);
const GameTable<uint8_t> kHeadAfter("no4.fishhead_after", 24);
const GameTable<uint8_t> kHeadTurn("no4.fishhead_turn", 28);
const GameTable<uint8_t> kHeadShot("no4.fishhead_shot", 12);
const GameTable<uint8_t> kHeadSmoke("no4.fishhead_smoke", 16);
const GameTable<uint8_t> kHeadBreath("no4.fishhead_breath", 24);
const GameTable<int8_t> kHeadBoxes("no4.fishhead_boxes", 16);     // four boxes: x offset, y offset, half width, half height
const GameTable<uint8_t> kHeadBoxOf("no4.fishhead_box_of", 20);   // by frame
const GameTable<int16_t> kHeadWaits("no4.fishhead_waits", 8);
const GameTable<int16_t> kHeadPartFeet("no4.fishhead_part_feet", 3);

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
int play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs); }
void go(Enemy& e, int step) { e.step = step; e.step_s = 0; e.pose = e.pose_timer = 0; }
void sub(Enemy& e, int s) { e.step_s = s; e.pose = e.pose_timer = 0; }
void emit(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }
// Faces Alucard (flip: the original's facingLeft, set when he is to its right).
void face(Enemy& e, const EnemyContext& c) { e.flip = px(e) <= c.player_x; }
bool solid_at(const EnemyContext& c, int x, int y) {
  if (!c.room || x < 0 || y < 0 || x >= c.room->pixel_width() || y >= c.room->pixel_height()) return false;
  return classify(*c.room, x, y).effects & fx_bits::SOLID;
}
void take_look(Enemy& e, const EnemyContext& c, int id, int set) {
  const auto* in = c.init_for(id);
  e.anim_set = in ? in->at(0) : OVL | set;
  e.palette = in ? in->at(3) : 0;
  e.frame = in ? in->at(1) : 1;
}
void hitbox(Enemy& e, int off_x, int off_y, int w, int h) {
  e.off_back = off_x;
  e.off_y = off_y;
  e.half_w = w;
  e.half_h = h;
}
Enemy* partner(EnemyContext& c, const Enemy& e, EnemyKind kind) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == kind && o.tag == e.tag && &o != &e) return &o;
  return nullptr;
}
void burst(EnemyContext& c, const Enemy& e, int kind) { emit(c, make_explosion(px(e), py(e), kind, e.z)); }

// ---------------------------------------------------------------------------
// The Toad: sits looking about (now and then turning to face Alucard),
// jumps when its jump wait runs out and licks when its lick wait does. Its
// tongue is an entity of its own that only touches; the toad plays the
// tongue's picture through it.
namespace toad {
enum : int { SETUP, SETTLE, SIT, JUMP, LICK, TONGUE = 6 };

void sit(Enemy& e, EnemyContext& c) {
  if (e.step_s == 1) {  // looking round, then facing him
    if (!play(e, kToadLook)) {
      face(e, c);
      sub(e, 0);
    }
    return;
  }
  e.frame = 1;
  if (c.rnd() == 0) sub(e, 1);
  if (e.timer > 0) --e.timer;
  else return go(e, JUMP);
  if (e.timer2 > 0) --e.timer2;
  else return go(e, LICK);
  noise(c, e, sfx::TOAD_CROAK);
}

void jump(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    if (play(e, kToadCrouch)) return;
    const int pick = (c.rnd() & 3) * 2;
    e.vx = e.flip ? kToadLeaps[pick] : -kToadLeaps[pick];
    e.vy = kToadLeaps[pick + 1];
    hitbox(e, 1, -7, 7, 12);
    noise(c, e, sfx::BLIPS_A);
    e.step_s = 1;
    return;
  }
  if (e.step_s == 1) {
    // Stopped by a wall ahead, or a ceiling while it rises.
    const int ahead = px(e) + (e.vx > 0 ? 16 : e.vx < 0 ? -16 : 0);
    if (solid_at(c, ahead, py(e))) e.vx = 0;
    if (e.vy < 0 && solid_at(c, ahead, py(e) - 16)) e.vy = 0;
    if (enemy_land(e, c, kToadFeet) & 1) sub(e, 2);
    if (e.vy < 0) {
      e.frame = 4;
      return;
    }
    e.frame = 5;
    hitbox(e, -4, -4, 8, 10);
    return;
  }
  hitbox(e, 0, 2, 9, 10);
  if (!play(e, kToadLand)) {
    e.timer = kToadJumpWaits[c.rnd() & 7];
    go(e, SIT);
  }
}

void lick(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0: {
      Enemy t;
      t.kind = EnemyKind::ToadTongue;
      t.x = e.x;
      t.y = e.y;
      t.flip = e.flip;
      t.z = e.z + 1;
      t.tag = e.tag;
      t.anim_set = e.anim_set;
      t.palette = e.palette;
      t.contact_damage = e.contact_damage;
      t.element = e.element;
      t.hp = t.max_hp = 0x7FFF;
      t.hitbox_state = 1;
      t.half_w = 4;
      t.half_h = 3;
      t.off_y = -1;
      t.flags = 0;
      t.frame = 0;
      t.step = TONGUE;
      emit(c, t);
      e.step_s = 1;
      break;
    }
    case 1:
      if (!play(e, kToadOpen)) {
        noise(c, e, sfx::FROG_TOAD_TONGUE);
        sub(e, 2);
      }
      break;
    case 2: {
      Enemy* t = partner(c, e, EnemyKind::ToadTongue);
      if (!t || !play(*t, kToadTongue)) {
        if (t) t->gone = true;
        sub(e, 3);
      }
      break;
    }
    default:
      if (!play(e, kToadShut)) {
        e.timer2 = kToadLickWaits[c.rnd() & 7];
        go(e, SIT);
      }
      break;
  }
}
}  // namespace toad

void update_toad(Enemy& e, EnemyContext& c) {
  using namespace toad;
  if (e.defeated) {
    if (Enemy* t = partner(c, e, EnemyKind::ToadTongue)) t->gone = true;
    burst(c, e, 1);
    noise(c, e, sfx::FROG_CROAK);
    e.gone = true;
    return;
  }
  switch (e.step) {
    case SETUP:
      take_look(e, c, TOAD_ID, 3);
      e.step = SETTLE;
      break;
    case SETTLE:
      if (enemy_land(e, c, kToadFeet) & 1) {
        face(e, c);
        e.timer = 0x20;
        e.timer2 = 0x40;
        e.step = SIT;
      }
      break;
    case SIT: sit(e, c); break;
    case JUMP: jump(e, c); break;
    case LICK: lick(e, c); break;
    default: break;
  }
}

// The tongue: its box reaches out with its picture (frames 9-15).
void update_toad_tongue(Enemy& e, EnemyContext&) {
  const int k = std::clamp(e.frame - 9, 0, 6) * 2;
  e.off_back = kToadTongueBox[k];
  e.half_w = kToadTongueBox[k + 1];
}

// ---------------------------------------------------------------------------
// The Frog: puffs its throat, facing Alucard; licks when he is within 64 px
// in front of it (once its lick wait is over), and now and then sets off on
// a run of hops: nine tiny ones, small-medium-big, big-medium-small, or two
// small and a big.
namespace frog {
enum : int { SETUP, SETTLE, SIT, HOPS, LICK };
enum : int { TINY = 1, RISING, FALLING, TWO_AND_BIG };

// One hop of strength `leap`; true once it has landed and crouched again.
bool hop(Enemy& e, EnemyContext& c, int leap) {
  switch (e.sub) {
    case 0:
      if (play(e, kFrogHop)) break;
      e.vx = e.flip ? kFrogLeaps[leap * 2] : -kFrogLeaps[leap * 2];
      e.vy = kFrogLeaps[leap * 2 + 1];
      e.timer = 4;
      noise(c, e, sfx::BLIPS_C);
      e.sub = 1;
      break;
    case 1: {
      const int ahead = px(e) + (e.vx > 0 ? 12 : e.vx < 0 ? -12 : 0);
      if (solid_at(c, ahead, py(e))) e.vx = 0;
      if (enemy_land(e, c, kFrogFeet) & 1) {
        e.pose = e.pose_timer = 0;
        e.sub = 2;
      }
      e.frame = std::abs(e.vy) < FX(2) ? 0x1B : 0x1A;
      if (e.timer > 0) {
        e.frame = 0x1B;
        --e.timer;
      }
      break;
    }
    default:
      return !play(e, kFrogHop);
  }
  return false;
}

void hops(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    const int k = (c.rnd() & 3) * 2;
    e.sub = 0;
    e.step_s = kFrogRuns[k];
    e.delay = kFrogRuns[k + 1];
    return;
  }
  int& n = e.delay;
  switch (e.step_s) {
    case TINY:
      if (hop(e, c, 0)) { e.sub = 0; ++n; }
      if (n > 8) go(e, SIT);
      break;
    case RISING:
      if (hop(e, c, n)) { e.sub = 0; ++n; }
      if (n > 3) go(e, SIT);
      break;
    case FALLING:
      if (hop(e, c, n)) { e.sub = 0; --n; }
      if (n == 0) go(e, SIT);
      break;
    default:
      if (hop(e, c, n < 2 ? 1 : 3)) {
        e.sub = 0;
        if (++n > 2) go(e, SIT);
      }
      break;
  }
}

void lick(Enemy& e, EnemyContext& c) {
  if (!play(e, kFrogTongue)) {
    e.timer2 = 0x80;
    go(e, SIT);
  }
  if (e.pose_timer == 0 && e.pose == 9) noise(c, e, sfx::FROG_TOAD_TONGUE);
  // The tongue's reach is part of its body box while it is out.
  switch (e.frame) {
    case 23: hitbox(e, -0xF, 0, 0x14, 4); break;
    case 24: hitbox(e, -0x15, 0, 0x1B, 4); break;
    case 25: hitbox(e, -0x20, 0, 0x20, 4); break;
    default: hitbox(e, 1, 1, 8, 7); break;
  }
}
}  // namespace frog

void update_frog(Enemy& e, EnemyContext& c) {
  using namespace frog;
  if (e.defeated) {
    noise(c, e, sfx::FROG_CROAK);
    burst(c, e, 0);
    e.gone = true;
    return;
  }
  switch (e.step) {
    case SETUP:
      take_look(e, c, FROG_ID, 3);
      e.frame = 16;
      hitbox(e, 1, 1, 8, 7);
      e.timer2 = 0x80;
      e.step = SETTLE;
      break;
    case SETTLE:
      face(e, c);
      if (enemy_land(e, c, kFrogFeet) & 1) e.step = SIT;
      break;
    case SIT: {
      if (!play(e, kFrogThroat)) {
        face(e, c);
        noise(c, e, sfx::FROG_CROAK);
      }
      const bool in_front = (px(e) > c.player_x) != e.flip;
      if (e.timer2 > 0) --e.timer2;
      else if (std::abs(px(e) - c.player_x) < 0x40 && in_front) go(e, LICK);
      if (!(c.rnd() & 0x7F)) go(e, HOPS);
      break;
    }
    case LICK: lick(e, c); break;
    case HOPS: hops(e, c); break;
    default: break;
  }
}

// ---------------------------------------------------------------------------
// The Killer Fish: idles, then swims one way for 256 frames (a push of
// 1.5 px a frame on two of its strokes, easing off by 1/64 px a frame),
// turns, swims back, turns, and idles again. Beaten, it bursts into five
// puffs of bubbles.
namespace fish {
enum : int { SETUP, IDLE, SWIM, TURN, DEAD };
}

void update_killer_fish(Enemy& e, EnemyContext& c) {
  using namespace fish;
  if (e.defeated && e.step != DEAD) go(e, DEAD);
  switch (e.step) {
    case SETUP:
      take_look(e, c, KILLER_FISH_ID, 9);
      e.flip = e.params & 1;
      e.step = IDLE;
      break;
    case IDLE:
      if (!play(e, kFishIdle) && !(c.rnd() & 3)) {
        go(e, SWIM);
        e.timer = 0x100;
      }
      break;
    case SWIM: {
      // In the caverns a fish facing left swims right (its pictures face
      // the other way from most).
      const fx forward = e.flip ? FX(1.5) : -FX(1.5);
      if ((play(e, kFishSwim) & 0x80) && (e.pose == 3 || e.pose == 7)) e.vx = forward;
      if (e.vx != 0) e.vx -= forward / 96;
      e.x += e.vx;
      e.y += e.vy;
      if (--e.timer == 0) {
        e.vx = 0;
        go(e, TURN);
      }
      break;
    }
    case TURN:
      if (!play(e, kFishTurn)) {
        const bool rest = e.cycle++ & 1;
        if (rest) go(e, IDLE);
        else {
          e.timer = 0x100;
          go(e, SWIM);
        }
        e.frame = 1;
        e.flip = !e.flip;
        e.x += fx_from_int(e.flip ? 8 : -8);
      }
      break;
    default: {
      noise(c, e, sfx::EXPLODE_B);
      for (int i = 0; i < 5; ++i) {
        Enemy p;
        p.kind = EnemyKind::KillerFishPuff;
        p.x = e.x + fx_from_int(e.flip ? kFishPuffAt[i * 2] : -kFishPuffAt[i * 2]);
        p.y = e.y + fx_from_int(kFishPuffAt[i * 2 + 1]);
        p.z = e.z;
        p.hitbox_state = 0;
        p.half_w = p.half_h = 0;
        p.flags = 0;
        p.anim_set = 0xE;  // the shared effects page, drawn faint and added
        p.palette = 0x2E8;
        p.blend = 0x30;
        p.opacity = 0x60;
        p.step = 1;
        emit(c, p);
      }
      e.gone = true;
      return;
    }
  }
  // Its box: narrower as it turns side-on.
  if (e.frame == 9) hitbox(e, -10, 2, 6, 8);
  else if (e.frame >= 10 && e.frame < 13) hitbox(e, 4, 2, 0x10, 8);
  else hitbox(e, 0, 2, 0x14, 8);
}

// A puff of bubbles: DRA set 14 in palette 0x2E8, added at 0x60, rising
// 1 px a frame.
void update_fish_puff(Enemy& e, EnemyContext&) {
  // Made by the fish already dressed (see its DEAD step); it only rises
  // 1 px a frame until its puff has played.
  e.y -= FX(1.0);
  if (!play(e, kFishPuff)) e.gone = true;
}


// ---------------------------------------------------------------------------
// The Fishhead: two heads stacked on a post (the spawner; params bit 0 the
// lower head faces right, bit 1 the upper, bit 8 they never turn). Each
// idles with bubbles rising from its mouth and its colours cycling, waits
// its turn, turns to face Alucard if it may, then winds up flashing and
// spits a fireball, or breathes fire when he is within 72 px. A head can be
// stood on. When the lower head is beaten the upper one sinks to the post.
namespace head {
enum : int { SETUP, IDLE = 2, TURN = 3, SPIT = 4, DEAD = 5 };

Enemy piece(const Enemy& from, EnemyKind kind) {
  Enemy n;
  n.kind = kind;
  n.x = from.x;
  n.y = from.y;
  n.flip = from.flip;
  n.z = from.z + 1;
  n.tag = from.tag;
  n.anim_set = from.anim_set;
  n.palette = from.pal2;
  n.hitbox_state = 0;
  n.half_w = n.half_h = 0;
  n.flags = 0;
  return n;
}
int ahead(const Enemy& e, int d) { return e.flip ? d : -d; }

// The heads' bubbles, shots and smoke share room for 32 at a time, as in
// the original; past that, a new one is not made.
bool pool_has_room(const EnemyContext& c) {
  const auto small = [](const Enemy& o) {
    return !o.gone && (o.kind == EnemyKind::FishheadBubble || o.kind == EnemyKind::FishheadFireball ||
                       o.kind == EnemyKind::FishheadFlame);
  };
  int n = 0;
  for (const auto* list : {c.everyone, c.spawned})
    if (list) n += int(std::count_if(list->begin(), list->end(), small));
  return n < 32;
}

void bubbles(Enemy& e, EnemyContext& c, int n) {
  for (int i = 0; i < n && pool_has_room(c); ++i) {
    Enemy b = piece(e, EnemyKind::FishheadBubble);
    b.x += fx_from_int(ahead(e, 0x12));
    b.y -= fx_from_int(4 + (c.rnd() & 7));
    b.x += fx_from_int((c.rnd() & 7) - 4);
    emit(c, b);
  }
}

void idle(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.timer = kHeadWaits[e.cycle];
    e.cycle = (e.cycle + 1) & 7;
    e.step_s = 1;
  }
  if (e.step_s == 1) {
    play(e, kHeadIdle);
    if (e.flash == 0) {  // its colours wash back and forth over eleven palettes
      e.anchor += 0x10;
      if (e.anchor > 0xA80) e.anchor = -e.anchor;
      e.palette = e.pal2 + 5 + (std::abs(e.anchor) >> 8);
    }
    if ((e.timer & 0xF) == 0) bubbles(e, c, 5);
    if (e.timer == 0) e.step_s = 2;
    else --e.timer;
    return;
  }
  e.palette = e.pal2;
  e.sub = std::abs(px(e) - c.player_x) < 0x48;  // close enough to breathe fire
  const bool toward = px(e) <= c.player_x;
  go(e, SPIT);
  if (e.flip != toward && !(e.params & 0x100)) go(e, TURN);
}

void spit(Enemy& e, EnemyContext& c) {
  if (e.flash == 0) e.palette = e.pal2 + ((c.timer & 2) ? 0 : 2);
  if (e.step_s == 0) {
    if (!play(e, kHeadWindUp)) sub(e, 1);
    return;
  }
  if (e.step_s == 1) {
    noise(c, e, sfx::FIRE_SHOT);
    Enemy f = piece(e, e.sub ? EnemyKind::FishheadFlame : EnemyKind::FishheadFireball);
    const auto* defs = c.defs;
    const auto shot_def = defs ? defs->find(e.sub ? "fishhead_flame" : "fishhead_fireball") : decltype(defs->end()){};
    if (defs && shot_def != defs->end()) {
      const Enemy d = make_enemy(shot_def->second, px(e), py(e));
      f.contact_damage = d.contact_damage;
      f.element = d.element;
      f.hp = d.hp;
      f.max_hp = d.max_hp;
      f.half_w = d.half_w;
      f.half_h = d.half_h;
      f.hitbox_state = d.hitbox_state;
      f.flags = d.flags;  // gone once off camera
    }
    f.x += fx_from_int(ahead(e, 0xE));
    f.y += fx_from_int(1);
    f.timer = e.tag;
    f.anchor = e.aux_state;  // which head it came from
    if (pool_has_room(c)) emit(c, f);
    Enemy smoke = piece(e, EnemyKind::FishheadBubble);
    smoke.params = 1;
    smoke.x += fx_from_int(ahead(e, 0x12));
    smoke.y -= fx_from_int(4);
    if (pool_has_room(c)) emit(c, smoke);
    e.step_s = 2;
  }
  if (!play(e, kHeadAfter)) go(e, IDLE);
}

void die(Enemy& e, EnemyContext& c) {
  for (int i = 0; i < 3; ++i) {
    Enemy p = piece(e, EnemyKind::FishheadPart);
    p.params = i;
    p.z = e.z + 4 - i;
    emit(c, p);
  }
  emit(c, make_explosion(px(e), py(e), 2, e.z));
  noise(c, e, sfx::EXPLODE_B);
  e.gone = true;
}
}  // namespace head

// The post: places its two heads (the upper one 24 px higher) and stays,
// showing frame 0x13.
void update_fishhead_post(Enemy& e, EnemyContext& c) {
  if (e.step != 0) return;
  take_look(e, c, FISHHEAD_ID, 4);
  e.frame = 0x13;
  e.hitbox_state = 0;
  e.flags &= ~(eflag::COUNTS_KILL);
  e.step = 1;
  if (!c.defs) return;
  const auto def = c.defs->find("fishhead");
  if (def == c.defs->end()) return;
  for (int upper = 0; upper < 2; ++upper) {
    Enemy h = make_enemy(def->second, px(e), py(e) - (upper ? 0x18 : 0));
    h.x = e.x;
    h.y = e.y - fx_from_int(upper ? 0x18 : 0);
    h.tag = e.tag;
    h.params = (e.params & 0x100) | upper;
    h.flip = upper ? (e.params & 2) != 0 : (e.params & 1) != 0;
    h.z = e.z + 1 + upper;
    emit(c, h);
  }
}

void update_fishhead(Enemy& e, EnemyContext& c) {
  using namespace head;
  if (e.defeated && e.step != DEAD) go(e, DEAD);
  switch (e.step) {
    case SETUP:
      take_look(e, c, FISHHEAD_ID, 4);
      e.pal2 = e.palette;
      e.palette += 5;
      e.frame = 1;
      e.aux_state = (e.params & 1) ? 1 : 0;   // 1: the upper head
      e.cycle = c.rnd() & 7;
      e.step = IDLE;
      head::idle(e, c);
      break;
    case 1:
    case IDLE: head::idle(e, c); break;
    case TURN:
      if (!play(e, kHeadTurn)) {
        e.flip = !e.flip;
        e.frame = 2;
        go(e, IDLE);
      }
      break;
    case SPIT: spit(e, c); break;
    default: return die(e, c);
  }
  // The upper head sinks onto the post once the lower one is gone.
  if (e.aux_state == 1) {
    bool below = false;
    if (c.everyone)
      for (const Enemy& o : *c.everyone)
        if (&o != &e && !o.gone && !o.defeated && o.kind == EnemyKind::Fishhead && o.tag == e.tag && o.aux_state == 0)
          below = true;
    if (!below) {
      e.y += fx_from_int(1);
      const Enemy* post = partner(c, e, EnemyKind::FishheadPost);
      if (!post || py(e) >= py(*post)) e.aux_state = 0;
    }
  }
  const int k = std::clamp(e.frame, 0, 19);
  const int b = kHeadBoxOf[k] * 4;
  hitbox(e, kHeadBoxes[b], kHeadBoxes[b + 1], kHeadBoxes[b + 2], kHeadBoxes[b + 3]);
}

// A fireball: 4 px a frame ahead; struck, it bursts.
void update_fishhead_fireball(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.vx = e.flip ? FX(4.0) : -FX(4.0);
    e.flags |= eflag::DESTROY_OFF;
    e.step = 1;
  }
  e.x += e.vx;
  play(e, kHeadShot);
  if (e.defeated) {
    burst(c, e, 0);
    e.gone = true;
  }
}

// Bubbles (params 0): a pixel drifting up and sideways, fading from blue to
// nothing by 4 a frame. The fireball's smoke (params 1): its puff rising.
void update_fishhead_bubble(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    if (e.params) {
      e.step = 2;
      return;
    }
    e.alpha = 0xC0;  // the blue, the brightest of its three
    e.vx = fx(c.rnd()) * 128 - FX(0.25);
    e.step = 1;
  }
  e.x += e.vx;
  e.y += e.vy;
  if (e.vy > -FX(2)) e.vy -= 0x400;
  if (e.step == 2) {
    if (!play(e, kHeadSmoke)) e.gone = true;
    return;
  }
  e.alpha -= 4;
  if (e.alpha <= 0) e.gone = true;
}

// Fire breath: a sheet of flame from the mouth (its box 64 px ahead) for its
// eleven frames, riding with the head; then sixteen embers rising and
// dimming for 48 frames.
void update_fishhead_flame(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.anim_set = 0;
    e.half_w = 0x14;
    e.half_h = 0x10;
    e.off_back = -0x20;
    e.off_y = -8;
    e.death_y = py(e);  // where the flame is drawn
    noise(c, e, sfx::FIREBALL_SHOT_B);
    e.step = 1;
  }
  if (e.step == 1) {
    if (c.everyone)
      for (const Enemy& o : *c.everyone)
        if (!o.gone && o.kind == EnemyKind::Fishhead && o.tag == e.timer && o.aux_state == e.anchor)
          e.y = o.y + fx_from_int(1);
    if (play(e, kHeadBreath)) return;
    e.hitbox_state = 0;
    e.step = 2;
    // The embers: x, y, rising every n frames.
    e.path.clear();
    for (int i = 0; i < 16; ++i) {
      const int dx = (c.rnd() & 0x1F) + 0x10;
      e.path.push_back(px(e) + (e.flip ? dx : -dx));
      e.path.push_back(py(e) - (c.rnd() & 0x1F) + 8);
      e.path.push_back((c.rnd() & 7) + 1);
    }
    e.timer2 = 0x30;
    return;
  }
  for (size_t i = 0; i + 2 < e.path.size(); i += 3)
    if (c.timer % uint32_t(e.path[i + 2]) == 0) --e.path[i + 1];
  if (--e.timer2 == 0) e.gone = true;
}

// A piece of a beaten head (frames 0x14-0x16): holds a moment, falls to
// the floor, rests 14 frames and bursts.
void update_fishhead_part(Enemy& e, EnemyContext& c) {
  switch (e.step) {
    case 0:
      e.frame = 0x14 + e.params;
      e.timer = 0xC + e.params;
      e.step = 1;
      break;
    case 1:
      if (--e.timer == 0) e.step = 2;
      break;
    case 2: {
      e.x += e.vx;
      e.y += e.vy;
      e.vy += FX(0.15625);
      const int foot = py(e) + kHeadPartFeet[std::clamp(e.params, 0, 2)];
      if (c.room && px(e) >= 0 && foot >= 0 && px(e) < c.room->pixel_width() && foot < c.room->pixel_height()) {
        const Collider g = classify(*c.room, px(e), foot);
        if (g.effects & fx_bits::SOLID) {
          e.y += fx_from_int(g.top);
          e.timer = 0xE;
          e.step = 3;
        }
      }
      break;
    }
    default:
      if (--e.timer == 0) {
        burst(c, e, 2);
        e.gone = true;
      }
      break;
  }
}

}  // namespace

void update_caverns_entity(Enemy& e, EnemyContext& c) {
  using Update = void (*)(Enemy&, EnemyContext&);
  static const std::pair<EnemyKind, Update> kUpdates[] = {
      {EnemyKind::Toad, update_toad},
      {EnemyKind::ToadTongue, update_toad_tongue},
      {EnemyKind::Frog, update_frog},
      {EnemyKind::KillerFish, update_killer_fish},
      {EnemyKind::KillerFishPuff, update_fish_puff},
      {EnemyKind::FishheadPost, update_fishhead_post},
      {EnemyKind::Fishhead, update_fishhead},
      {EnemyKind::FishheadFireball, update_fishhead_fireball},
      {EnemyKind::FishheadBubble, update_fishhead_bubble},
      {EnemyKind::FishheadFlame, update_fishhead_flame},
      {EnemyKind::FishheadPart, update_fishhead_part},
  };
  for (const auto& [kind, update] : kUpdates)
    if (kind == e.kind) return update(e, c);
}

}  // namespace rq
