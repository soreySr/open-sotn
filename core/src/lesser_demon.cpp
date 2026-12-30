// The Lesser Demon's fight (lesser_demon.h): the demon, its spit and blast,
// the walls that seal the arena, the Mudman it calls up, and the controller.
// Behaviour as the original's (decomp: src/st/lib/e_lesser_demon.c,
// unk_3B200.c, unk_3B53C.c, e_mudman.c); every number it reads from the disc
// is a lib.* / demon.* / mudman.* game table.
#include "requiem/lesser_demon.h"

#include <algorithm>
#include <cstdlib>
#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq {

// ---------------------------------------------------------------------------
// The controller (unk_3B53C.c, func_us_801BB53C): the fight starts when
// Alucard is well inside the arena; the demon down, the music fades; the
// demon gone, the walls open, the camera is let go, the stage's music comes
// back and the prize appears.

void LibDemonFight::start() {
  *this = LibDemonFight{};
  active = true;
}

void LibDemonFight::update(int player_x, int player_y) {
  prize_due = false;
  if (step == 0) {
    const bool inside = player_x > 0x170 && player_x < 0x290 && player_y > 0x220 && player_y < 0x2C0;
    if (!inside) return;
    flags |= lib_fight::ON | lib_fight::WALLS;
    music = lib_fight::BOSS_MUSIC;
    step = 1;
  } else if (step == 1 && (flags & lib_fight::DEMON_DOWN)) {
    music = 0;  // fades out
    won = true;
    step = 2;
  } else if (step == 2 && (flags & lib_fight::DEMON_GONE)) {
    flags &= ~(lib_fight::ON | lib_fight::WALLS);
    release_camera = true;
    prize_due = true;
    music = -1;
    step = 3;
  }
}

namespace {

constexpr int OVL = 0x8000;

const GameTable<int16_t> kFeet("demon.feet", 8);
const GameTable<int16_t> kSpitFloor("demon.spit_floor", 4);
const GameTable<int16_t> kWalkSteps("demon.walk_steps", 8);
const GameTable<uint8_t> kWalk("demon.walk", 16);
const GameTable<uint8_t> kPunch("demon.punch", 24);
const GameTable<uint8_t> kCrouch("demon.crouch", 6);
const GameTable<uint8_t> kHop("demon.hop", 14);
const GameTable<uint8_t> kLand("demon.land", 6);
const GameTable<uint8_t> kFly("demon.fly", 26);
const GameTable<uint8_t> kDash("demon.dash", 26);
const GameTable<uint8_t> kSpit("demon.spit", 12);
const GameTable<uint8_t> kBlast("demon.blast", 12);
const GameTable<uint8_t> kSummon("demon.summon", 14);
const GameTable<uint8_t> kDying("demon.dying", 16);
const GameTable<uint8_t> kFading("demon.fading", 16);
const GameTable<uint8_t> kSpitFly("demon.spit_fly", 10);
const GameTable<uint8_t> kSpitSplash("demon.spit_splash", 16);
const GameTable<uint8_t> kSpitFade("demon.spit_fade", 6);
const GameTable<uint8_t> kBlastFly("demon.blast_fly", 18);
const GameTable<int16_t> kHoverTimes("demon.hover_times", 4);
const GameTable<int16_t> kAhead("demon.ahead", 6);

const GameTable<uint8_t> kMudWalk("mudman.walk", 14);
const GameTable<uint8_t> kMudSwing("mudman.attack", 34);
const GameTable<int16_t> kMudFeet("mudman.feet", 8);
const GameTable<int16_t> kMudGround("mudman.ground", 4);
const GameTable<int32_t> kMudPieceV("mudman.piece_v", 8);
const GameTable<int16_t> kMudReachAt("mudman.reach_at", 6);
const GameTable<uint16_t> kMudReachSize("mudman.reach_size", 6);

constexpr int DEMON_ID = 0x17, SPIT_ID = 0x19, MUDMAN_ID = 0xD6;

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
void put_x(Enemy& e, int x) { e.x = fx_from_int(x) | (e.x & 0xFFFF); }
void put_y(Enemy& e, int y) { e.y = fx_from_int(y) | (e.y & 0xFFFF); }
int on_screen_x(const Enemy& e, const EnemyContext& c) { return px(e) - c.cam_x; }
int on_screen_y(const Enemy& e, const EnemyContext& c) { return py(e) - c.cam_y; }
// SetStep: a new step, its sub-step and animation from the start.
void begin(Enemy& e, int step) { e.step = step; e.step_s = 0; e.pose = 0; e.pose_timer = 0; }
void restart_anim(Enemy& e) { e.pose = 0; e.pose_timer = 0; }
int play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs); }
void emit(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, on_screen_x(e, c), on_screen_y(e, c)); }
// Turned toward Alucard (flip: facing right).
void turn_to_player(Enemy& e, const EnemyContext& c) { e.flip = px(e) <= c.player_x; }
int gap_x(const Enemy& e, const EnemyContext& c) { return std::abs(px(e) - c.player_x); }
bool solid(const EnemyContext& c, int x, int y) {
  if (!c.room || x < 0 || y < 0 || x >= c.room->pixel_width() || y >= c.room->pixel_height()) return false;
  return (classify(*c.room, x, y).effects & fx_bits::SOLID) != 0;
}
uint32_t effects_at(const EnemyContext& c, int x, int y) {
  if (!c.room || x < 0 || y < 0 || x >= c.room->pixel_width() || y >= c.room->pixel_height()) return 0;
  return classify(*c.room, x, y).effects;
}
uint32_t fight(const EnemyContext& c) { return c.lib_fight ? *c.lib_fight : 0; }
void raise_flag(EnemyContext& c, uint32_t bit) { if (c.lib_fight) *c.lib_fight |= bit; }

// Takes its pictures and palette from the stage's set-up for an enemy id.
void dress(Enemy& e, const EnemyContext& c, int enemy_id, int fallback_set) {
  const auto* in = c.init_for(enemy_id);
  e.anim_set = in ? in->at(0) : fallback_set;
  e.palette = in ? in->at(3) : 0;
  e.frame = in ? in->at(1) : 0;
}

Enemy offspring(const Enemy& from, EnemyKind kind) {
  Enemy n;
  n.kind = kind;
  n.x = from.x;
  n.y = from.y;
  n.flip = from.flip;
  n.z = from.z;
  n.hitbox_state = 0;
  n.half_w = n.half_h = 0;
  n.flags = eflag::DESTROY_OFF;
  return n;
}

void burst(EnemyContext& c, const Enemy& at, EnemyKind kind, int params, int dx, int dy) {
  Enemy x = offspring(at, kind);
  x.params = params;
  put_x(x, px(at) + dx);
  put_y(x, py(at) + dy);
  x.flags = eflag::KEEP_ALIVE;
  emit(c, x);
}

// ---------------------------------------------------------------------------
// The demon. Its notes: `timer` a countdown, `sub` the effect it is drawing
// (the original's unk84: each effect's own steps), `anchor` the beam's
// counter (unk85), `delay` its punch out (unk87), `cycle` its hit points
// kept aside while the beam's spell protects it. The effects' points are in
// `path` (render_lesser_demon.cpp draws them).

namespace demon {

using namespace lib_fight;

// The ground ahead (CheckColliderOffsets over demon.ahead): fine only with
// floor ahead and no wall. Each time a walking pair is about to begin it
// steps forward by that pair's stride.
bool blocked_ahead(Enemy& e, const EnemyContext& c) {
  int bits = 0;
  for (int k = 0; kAhead[size_t(k * 2)] != 0xFF; ++k) {
    const int dx = kAhead[size_t(k * 2)], dy = kAhead[size_t(k * 2 + 1)];
    bits = bits << 1 | (solid(c, px(e) + (e.flip ? dx : -dx), py(e) + dy) ? 1 : 0);
  }
  if (e.pose_timer == 0) {
    const int stride = kWalkSteps[size_t(std::clamp(e.pose, 0, 7))];
    put_x(e, px(e) + (e.flip ? stride : -stride));
  }
  return bits != 2;
}

bool on_screen(const Enemy& e, const EnemyContext& c) {
  const int sx = on_screen_x(e, c);
  return sx >= 0 && sx < 0x100;
}

// The spit's wind-up (func_us_801BBAB4): 24 sparks from a half circle about
// 96 px out (on the side it faces), each drawn in over 48 frames to its
// mouth, reddening; shown every other frame. True once it is done.
// path: [red, shown, then x, y, vx, vy (16.16) for each spark].
bool wind_up(Enemy& e, EnemyContext& c) {
  constexpr int SPARKS = 24, HEAD = 2;
  if (e.sub == 0) {
    e.path.assign(HEAD + SPARKS * 4, 0);
    const int mouth_x = px(e) + (e.flip ? 10 : -10), mouth_y = py(e) - 11;
    for (int k = 0; k < SPARKS; ++k) {
      const uint8_t turn = uint8_t((c.rnd() & 0x7F) + (e.flip ? -0x40 : 0x40));
      const int a = turn * 0x10;
      const int x = px(e) + ((icos(a) * 0x60) >> 12) + (c.rnd() & 0x3F) - 0x1F;
      const int y = py(e) + ((isin(a) * 0x60) >> 12) + (c.rnd() & 0x3F) - 0x1F;
      int* s = &e.path[size_t(HEAD + k * 4)];
      s[0] = x << 16;
      s[1] = y << 16;
      s[2] = -((x - mouth_x) << 16) / 48;
      s[3] = -((y - mouth_y) << 16) / 48;
    }
    e.path[1] = 1;
    e.timer = 0;
    e.sub = 1;
    return false;
  }
  if (e.sub == 2) return true;
  for (int k = 0; k < SPARKS; ++k) {
    int* s = &e.path[size_t(HEAD + k * 4)];
    s[0] += s[2];
    s[1] += s[3];
  }
  e.path[0] = (e.path[0] + 3) & 0xFF;
  e.path[1] ^= 1;
  if (e.timer++ > 0x30) {
    e.path.clear();
    e.timer = 0;
    e.sub = 2;
  }
  return false;
}

// The punch's flash (func_us_801BC28C): a 48 x 16 picture at its fist that
// widens and flattens as it dims, flickering between two palettes.
// path: [x, y, width, height, shade, flicker].
void punch_flash(Enemy& e) {
  if (e.sub == 0) {
    e.path = {px(e) + (e.flip ? 4 : -4), py(e) + 1, 0x28, 0x10, 0x80, 0};
    e.sub = 1;
  } else if (e.sub == 1) {
    int* s = e.path.data();
    s[5] ^= 1;
    s[2] += 2;
    s[3] -= 1;
    s[4] -= 4;
    if (s[2] > 0x38) e.sub = 2;
  } else if (e.sub == 2) {
    e.path.clear();
    e.sub = 3;
  }
}

// The blast's charge (func_us_801BC57C): a spinning glow in its hand that
// grows until the blast leaves. path: [x, y, turn, size (0x1000 = 16 px)].
void charge_glow(Enemy& e, EnemyContext& c) {
  if (e.sub == 0) {
    e.path = {px(e) + (e.flip ? -0x14 : 0x14), py(e) + 1, 0, 0x100};
    noise(c, e, sfx::ELECTRICITY);
    e.sub = 1;
  } else if (e.sub == 1) {
    e.path[2] += 0x40;
    e.path[3] += 0x40;
  } else if (e.sub == 2) {
    e.path.clear();
    e.sub = 3;
  }
}

// The beam that calls a minion up (func_us_801BD268, func_us_801BCFD4):
// two thin bands of colour rising 8 px a frame from below the screen under
// it, one in front and one behind, each made of 32 px pieces that hand on
// to the next as they come up into view and then fade. The bands widen,
// a minion appears, and when the spell ends they narrow and are gone.
// It stands in the room, where the demon hangs: the original keeps it on its
// screen, where it slides off him as the view moves (the owner's choice).
// path: pieces of BEAM_INTS each (room px):
//   x0, x1, y0, y1, y2, y3, colour (1-6), front, state, fade.
constexpr int BEAM_INTS = 10, BEAM_MAX = 30;
enum BeamSlot { BX0, BX1, BY0, BY1, BY2, BY3, BCOLOUR, BFRONT, BSTATE, BFADE };

void add_piece(Enemy& e, const int* p) {
  if (int(e.path.size()) / BEAM_INTS >= BEAM_MAX) return;
  e.path.insert(e.path.end(), p, p + BEAM_INTS);
}

void beam_pieces(Enemy& e, const EnemyContext& c) {
  const size_t count = e.path.size() / BEAM_INTS;
  for (size_t k = 0; k < count; ++k) {
    int* p = &e.path[k * BEAM_INTS];
    if (p[BSTATE] == 0) {
      p[BSTATE] = 1;
    } else if (p[BSTATE] == 1) {
      if (p[BY1] - c.cam_y >= 0xF0) continue;
      const int below[BEAM_INTS] = {p[BX0], p[BX1], p[BY2], p[BY3], p[BY2] + 0x20, p[BY3] + 0x20,
                                    p[BCOLOUR] % 6 + 1, p[BFRONT], 0, 0};
      p[BSTATE] = 2;
      add_piece(e, below);
      p = &e.path[k * BEAM_INTS];
    } else {
      ++p[BFADE];
    }
  }
  // Faded pieces gone off the top go.
  for (size_t k = e.path.size() / BEAM_INTS; k-- > 0;) {
    const int* p = &e.path[k * BEAM_INTS];
    if (p[BSTATE] == 2 && p[BY2] - c.cam_y < 0)
      e.path.erase(e.path.begin() + long(k * BEAM_INTS), e.path.begin() + long((k + 1) * BEAM_INTS));
  }
}

// Every piece up 8 px; `spread` 1 widens each band a pixel a side, -1 narrows.
void lift_pieces(Enemy& e, int spread) {
  for (size_t k = 0; k + BEAM_INTS <= e.path.size(); k += BEAM_INTS) {
    int* p = &e.path[k];
    if (spread) {
      const int out = p[BFRONT] ? spread : -spread;
      p[BX0] -= out;
      p[BX1] += out;
    }
    for (int s = BY0; s <= BY3; ++s) p[s] -= 8;
  }
}

// The beam and the minion that comes in it: 8 px behind his middle.
int minion_side(const Enemy& e) { return e.flip ? -8 : 8; }

void call_minion(Enemy& e, EnemyContext& c) {
  const int roll = c.rnd() & 3;
  const char* name = roll < 2 ? "mudman" : roll == 2 ? "ectoplasm" : "skeleton";
  EnemyDef def;
  bool found = false;
  if (c.defs) {
    const auto it = c.defs->find(name);
    if (it != c.defs->end()) { def = it->second; found = true; }
  }
  if (!found) {
    const EnemyDefs builtin = builtin_enemy_defs();
    const auto it = builtin.find(name);
    if (it == builtin.end()) return;
    def = it->second;
  }
  Enemy m = make_enemy(def, px(e) + minion_side(e), py(e) + 0x30);
  m.flip = e.flip;
  m.params = 0x10;
  m.flags |= 0x2000;
  if (m.kind == EnemyKind::Ectoplasm) m.tag = 0x10000 | int(c.timer & 0xFFFF);  // its wisps find it by this
  emit(c, m);
}

void beam(Enemy& e, EnemyContext& c) {
  const bool odd = e.timer & 1;
  switch (e.sub) {
    case 0:
      e.path.clear();
      e.sub = 1;
      break;
    case 1: {
      const int mid = px(e) + minion_side(e), y = c.cam_y + 0x100;  // from below the picture
      const int front[BEAM_INTS] = {mid - 1, mid + 1, y + 0x20, y, y + 0x40, y + 0x20, 1, 1, 0, 0};
      const int back[BEAM_INTS] = {mid + 1, mid - 1, y + 0x40, y + 0x20, y + 0x60, y + 0x40, 1, 0, 0, 0};
      add_piece(e, front);
      add_piece(e, back);
      e.anchor = 0x18;
      e.sub = 3;
      break;
    }
    case 2:
      beam_pieces(e, c);
      lift_pieces(e, odd ? 1 : 0);
      if (odd && --e.anchor == 0) {
        e.sub = 3;
        call_minion(e, c);
      }
      break;
    case 3:
      beam_pieces(e, c);
      lift_pieces(e, 0);
      if (e.anchor && --e.anchor == 0) {
        e.anchor = 0x18;
        e.sub = 2;
      }
      break;
    case 4:
      beam_pieces(e, c);
      lift_pieces(e, -1);
      if (++e.anchor > 0x18) e.sub = 5;
      break;
    case 5:
      e.path.clear();
      e.sub = 6;
      break;
  }
}

int base_palette(const EnemyContext& c) {
  const auto* in = c.init_for(DEMON_ID);
  return in ? in->at(3) : 0x249;
}

void walk(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    turn_to_player(e, c);
    e.timer = 0x30;
    e.step_s = 1;
  }
  if (blocked_ahead(e, c)) e.flip = !e.flip;
  if (!play(e, kWalk)) turn_to_player(e, c);
  // Too near a wall: hop back toward the middle.
  if (px(e) < 0x160) { e.flip = true; begin(e, HOP); }
  if (px(e) > 0x2B0) { e.flip = false; begin(e, HOP); }
  if (--e.timer) return;
  if (!on_screen(e, c) || !(c.rnd() & 3)) return begin(e, RISE);
  turn_to_player(e, c);
  e.sub = 0;
  begin(e, BLAST);
  if (gap_x(e, c) < 0x40 && (c.rnd() & 3)) begin(e, DIVE);
}

void hop(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    if (play(e, kCrouch)) return;
    restart_anim(e);
    e.step_s = 1;
    e.vy = FX(-6.0);
    e.vx = e.flip ? FX(1.5) : FX(-1.5);
  } else if (e.step_s == 1) {
    play(e, kHop);
    if (!(enemy_land(e, c, kFeet) & 1)) { e.vy -= FX(0.125); return; }
    noise(c, e, sfx::STOMP_HARD_B);
    restart_anim(e);
    e.step_s = 2;
  } else if (!play(e, kLand)) {
    begin(e, WALK);
  }
}

void flap(Enemy& e, EnemyContext& c) {
  if (e.pose == 7 && e.pose_timer == 0) noise(c, e, sfx::WING_FLAP_B);
}

void rise(Enemy& e, EnemyContext& c) {
  if (!play(e, kFly)) turn_to_player(e, c);
  flap(e, c);
  e.x += e.vx;
  e.y += e.vy;
  e.vx = 0;
  e.vy = FX(-1.5);
  if (on_screen_y(e, c) >= 0x50) return;
  e.vy = 0;
  begin(e, HOVER);
}

void choose_from_air(Enemy& e, EnemyContext& c) {
  if (!on_screen(e, c)) {
    begin(e, (c.rnd() & 3) ? SUMMON : DASH);
  } else if (gap_x(e, c) <= 0x40) {
    begin(e, SUMMON);
  } else if ((c.rnd() & 7) == 0) {
    begin(e, DIVE);
  } else {
    begin(e, SPIT);
    if ((c.rnd() & 3) == 0) begin(e, SUMMON);
  }
  if (on_screen_y(e, c) < 0) begin(e, DESCEND);
}

void hover(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    turn_to_player(e, c);
    e.timer = kHoverTimes[size_t(c.rnd() & 3)];
    e.step_s = 1;
  }
  play(e, kFly);
  e.x += e.vx;
  e.y += e.vy;
  flap(e, c);
  e.vx = e.flip ? FX(1.0) : FX(-1.0);
  if (--e.timer == 0) choose_from_air(e, c);
}

void dash(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    turn_to_player(e, c);
    e.vx = e.flip ? FX(2.0) : FX(-2.0);
    e.timer = 0x60;
    e.step_s = 1;
    return;
  }
  e.x += e.vx;
  e.y += e.vy;
  play(e, kDash);
  if (c.timer % 8 == 0) noise(c, e, sfx::WING_FLAP_B);
  if (--e.timer == 0) begin(e, HOVER);
}

void descend(Enemy& e, EnemyContext& c) {
  play(e, kFly);
  flap(e, c);
  if (enemy_land(e, c, kFeet) & 1) {
    noise(c, e, sfx::STOMP_HARD_B);
    begin(e, WALK);
  }
  if (on_screen_y(e, c) > 0xD0) begin(e, RISE);
}

// Dives at Alucard (aimed 32 px short of him, 26 px below), lands and
// punches the floor; the punch reaches out 20 px ahead while it lands.
void dive(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    int dx = c.player_x - px(e);
    const int dy = c.player_y - py(e) + 0x1A;
    dx += dx < 0 ? 0x20 : -0x20;
    const int a = iatan2(-dy, dx);
    e.vx = icos(a) * 0x40;
    e.vy = std::max(fx(-isin(a) * 0x40), FX(1.0));
    e.flip = e.vx > 0;
    e.sub = 0;
    e.delay = 0;
    e.step_s = 1;
  }
  if (e.step_s == 1) {
    e.x += e.vx;
    e.y += e.vy;
    const int fx_ = px(e), fy = py(e) + 0x20;
    const Collider k = c.room ? classify(*c.room, fx_, fy) : Collider{};
    if (!(k.effects & fx_bits::SOLID)) { e.frame = 0x18; return; }
    noise(c, e, sfx::STOMP_HARD_B);
    put_y(e, py(e) + k.top);
    turn_to_player(e, c);
    e.step_s = 2;
  } else {
    if (!play(e, kPunch) && e.path.empty() && e.sub != 1) {
      e.delay = 0;
      begin(e, WALK);
      return;
    }
    if (e.pose == 5 && e.pose_timer == 0) noise(c, e, sfx::LESSER_DEMON_SWIPE_ATTACK);
    if (e.pose >= 5 && e.pose <= 10) {
      e.delay = 1;
      const int lead = e.flip ? 0x14 : -0x14;
      e.reach = Rect{px(e) + lead - 0x1C, py(e) - 4, 0x38, 8};
      for (int k = 0; k < 5; ++k) {  // dust along the floor
        Enemy p = offspring(e, EnemyKind::GreyPuff);
        put_x(p, px(e) + (e.flip ? -4 : 4) + k * (e.flip ? 7 : -7));
        put_y(p, py(e) + 32);
        p.params = k;
        p.z = e.z + 1;
        p.flags = eflag::KEEP_ALIVE;
        emit(c, p);
      }
    }
  }
  if (e.delay) punch_flash(e);
}

void spit(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    turn_to_player(e, c);
    play(e, kSpit);
    if (e.pose != 2) return;
    noise(c, e, sfx::LESSER_DEMON_POISON);
    e.sub = 0;
    e.timer = 0;
    e.step_s = 1;
  } else if (e.step_s == 1) {
    if (!wind_up(e, c)) return;
    Enemy s = offspring(e, EnemyKind::DemonSpit);
    put_x(s, px(e) + (e.flip ? 12 : -12));
    put_y(s, py(e) - 8);
    s.contact_damage = e.alpha;
    s.element = e.spin;
    s.half_w = e.death_x >> 8;
    s.half_h = e.death_x & 0xFF;
    emit(c, s);
    e.sub = 0;
    noise(c, e, sfx::FM_EXPLODE_D);
    e.step_s = 2;
  } else if (!play(e, kSpit)) {
    begin(e, HOVER);
  }
}

void blast(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.sub = 0;
    e.step_s = 1;
  }
  if (!play(e, kBlast)) {
    e.sub = 0;
    e.path.clear();
    begin(e, WALK);
    return;
  }
  if (e.pose == 3 && e.pose_timer == 0) {
    noise(c, e, sfx::SCIFI_BLAST);
    e.sub = 2;
    Enemy b = offspring(e, EnemyKind::DemonBlast);
    b.contact_damage = e.attack_timer;
    b.element = e.timer2;
    b.half_w = e.death_y >> 8;
    b.half_h = e.death_y & 0xFF;
    emit(c, b);
  }
  if (e.pose > 1) charge_glow(e, c);
}

// The beam needs clear air for three tiles beneath it and a floor within
// the next seven; then its spell guards it (its hit points set aside) while
// it flickers for 128 frames and the beam calls a minion.
void summon(Enemy& e, EnemyContext& c) {
  const int base = base_palette(c);
  if (e.step_s == 0) {
    bool floor = false;
    for (int k = 0; k < 10; ++k) {
      const bool something = effects_at(c, px(e), py(e) + k * 16) != 0;
      if (k < 3 && something) { e.delay = 0; return begin(e, HOVER); }
      if (k >= 3 && something) { floor = true; break; }
    }
    if (!floor) { e.delay = 0; return begin(e, HOVER); }
    play(e, kSummon);
    turn_to_player(e, c);
    if (e.pose != 3) return;
    e.sub = 0;
    noise(c, e, sfx::RAPID_SYNTH_BUBBLE);
    e.step_s = 1;
    e.cycle = e.hp;
    e.hp = 0x7FFF;
    e.timer = 0x80;
  } else if (e.step_s == 1) {
    e.palette = (e.timer & 1) ? base : base + 5;
    if (--e.timer == 0) {
      e.palette = e.hit_effect = base;
      e.flash = 0;
      noise(c, e, sfx::TELEPORT_BANG_A);
      e.hp = e.cycle;
      e.step_s = 2;
      ++e.sub;
    }
    beam(e, c);
  } else {
    --e.timer;
    if (!play(e, kSummon) && e.sub >= 6) {
      e.delay = 0;
      begin(e, HOVER);
      return;
    }
    beam(e, c);
  }
}

// Beaten: it burns with bursts about it, drops to the floor, staggers on
// (or until it meets a wall) and fades away amid smaller ones.
void go_down(Enemy& e, EnemyContext& c) {
  e.palette = 0x8000 | 0x160;
  if (c.timer % 7 == 0) burst(c, e, EnemyKind::IntenseExplosion, 0, (c.rnd() & 0x1F) - 0x10, (c.rnd() & 0x3F) - 0x20);
  if ((c.timer & 0xF) == 0) noise(c, e, sfx::EXPLODE_B);
  switch (e.step_s) {
    case 0:
      e.hitbox_state = 0;
      raise_flag(c, lib_fight::DEMON_DOWN);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      play(e, kFly);
      flap(e, c);
      if (enemy_land(e, c, kFeet) & 1) {
        e.step_s = 2;
        restart_anim(e);
      } else {
        e.vy -= FX(3.5 / 16);
      }
      break;
    case 2: {
      const bool stopped = blocked_ahead(e, c);
      if (play(e, kDying) && !stopped) break;
      restart_anim(e);
      e.blend = blend_mode::ADD;
      e.opacity = 0x80;
      e.timer = 0x40;
      e.step_s = 3;
      break;
    }
    case 3:
      play(e, kFading);
      e.opacity -= 2;
      if (c.timer % 5 == 0) burst(c, e, EnemyKind::Explosion, 1, (c.rnd() & 0x1F) - 0x10, (c.rnd() & 0x1F) - 0x10);
      if (--e.timer) break;
      noise(c, e, sfx::EXPLODE_SMALL);
      e.frame = 0;
      raise_flag(c, lib_fight::DEMON_GONE);
      e.step_s = 4;
      break;
    default:
      e.gone = true;
      break;
  }
}

void update(Enemy& e, EnemyContext& c) {
  if (e.defeated && e.step < DOWN) {
    e.path.clear();
    e.hitbox_state = 0;
    begin(e, DOWN);
  }
  e.reach = Rect{};
  switch (e.step) {
    case SETUP:
      dress(e, c, DEMON_ID, OVL | 10);
      if (!e.frame) e.frame = 1;
      e.flags &= ~(eflag::DROP_A | eflag::DROP_B | eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF);
      e.flags |= eflag::KEEP_ALIVE;
      e.z = 0x86;
      e.off_back = 0;
      e.off_y = 2;
      e.step = DROP;
      break;
    case DROP:
      if (enemy_land(e, c, kFeet) & 1) begin(e, WAIT);
      break;
    case WAIT:
      e.hitbox_state = 0;
      turn_to_player(e, c);
      if (fight(c) & lib_fight::ON) {
        e.hitbox_state = 3;
        begin(e, WALK);
      }
      break;
    case WALK: walk(e, c); break;
    case HOP: hop(e, c); break;
    case RISE: rise(e, c); break;
    case HOVER: hover(e, c); break;
    case DASH: dash(e, c); break;
    case DESCEND: descend(e, c); break;
    case DIVE: dive(e, c); break;
    case SPIT: spit(e, c); break;
    case BLAST: blast(e, c); break;
    case SUMMON: summon(e, c); break;
    case DOWN: go_down(e, c); break;
  }
  if (e.gone) return;
  // It keeps to the arena.
  put_x(e, std::clamp(px(e), 0x138, 0x2C8));
  put_y(e, std::clamp(py(e), 0x230, 0x2A0));
}

}  // namespace demon

// ---------------------------------------------------------------------------
// Its spit (EntityLesserDemonSpit): drops slanting 4 px a frame each way
// until it meets the floor, splashes, and a column of poison shoots up 56 px
// where it landed (its hitbox growing with it), sinks back and fades.
// path: the column, room px [x0, x1, top, bottom, texture bottom, shown].

namespace spit {
enum Phase { DRESS, AIM, FLY, SPLASH, RISE, SPRAY, SHRINK, FADE };
enum Col { LEFT, RIGHT, TOP, BOTTOM, ALPHA, SHOWN };

// The column's hit box hangs from its top edge down to the floor.
void fit_box(Enemy& e) {
  e.half_h = (e.path[BOTTOM] - e.path[TOP]) / 2 - 0x10;
  e.off_y = -e.half_h;
}

bool hit_floor(const Enemy& e, EnemyContext& c) {
  const int ahead = e.flip ? kSpitFloor[0] : -kSpitFloor[0];
  return solid(c, px(e) + ahead, py(e) + kSpitFloor[1]);
}

void burst_open(Enemy& e, EnemyContext& c) {
  const int x = px(e), y = py(e);
  e.path = {x - 0x10, x + 0x1C, y - 0x30, y + 0xC, 0xFF, 1};
  e.frame = 0x25;
  e.timer = 0;
  restart_anim(e);
  noise(c, e, sfx::FM_EXPLODE_B);
}
}  // namespace spit

void update_spit(Enemy& e, EnemyContext& c) {
  using namespace spit;
  const int phase = e.step;
  if (phase == DRESS) {
    dress(e, c, SPIT_ID, OVL | 10);
    e.blend = blend_mode::ADD;
    e.scale_x = e.scale_y = 0x180;
    e.hitbox_state = 1;
    e.step = AIM;
    return;
  }
  if (phase == AIM) {
    const int32_t speed = FX(4.0);
    e.vx = e.flip ? speed : -speed;
    e.vy = speed;
    e.step = FLY;
    return;
  }
  if (phase == FLY) {
    e.x += e.vx;
    e.y += e.vy;
    play(e, kSpitFly);
    if (hit_floor(e, c)) {
      restart_anim(e);
      e.scale_x = 0x140;
      e.scale_y = 0x200;
      e.half_w = e.half_h = 8;
      e.step = SPLASH;
    }
    return;
  }
  if (phase == SPLASH) {
    if (!play(e, kSpitSplash)) { burst_open(e, c); e.step = RISE; }
    return;
  }
  if (phase == RISE) {  // shoots up, slowing, for 17 frames
    const int t = e.timer++;
    if (t <= 0x10) {
      e.path[TOP] -= 0x10 - e.timer;
      fit_box(e);
      return;
    }
    e.half_h = 0x40;
    e.off_y -= 0x20;
    e.timer = 0x1D;
    e.step = SPRAY;
    return;
  }
  if (phase == SPRAY) {  // falls back and dims for 28 frames
    if (--e.timer != 0) {
      e.path[TOP] += 4;
      e.path[ALPHA] -= 2;
      fit_box(e);
      return;
    }
    e.path[SHOWN] = 0;
    e.hitbox_state = 0;
    restart_anim(e);
    e.step = SHRINK;
    return;
  }
  if (phase == SHRINK) {
    e.scale_y -= 0x20;
    if (!play(e, kSpitFade)) { e.opacity = 0x80; e.step = FADE; }
    return;
  }
  e.scale_y -= 0x10;
  e.opacity -= 0x10;
  e.gone = e.opacity <= 0;
}

// ---------------------------------------------------------------------------
// Its blast (func_us_801BCC10): a ball (DRA set 9, stretched across) that
// flies straight 5 px a frame. Behind it a streak of light stretches out up
// to 128 px, and three threads of lightning crackle about it: each grows an
// 8 px segment a frame, turning a fifth of the way toward a point near the
// ball every five segments; each segment lasts eight frames, its colours
// flickering down.
// path: [streak tail x, streak y, then lightning segments of ARC_INTS].
constexpr int ARC_INTS = 16, ARC_MAX = 59;
enum ArcSlot { AX0, AY0, AX1, AY1, ATURN, ASTEER, ALEFT, ASTATE, AWAIT, ALIVE, START_RGB, END_RGB = START_RGB + 3 };
// AX*, AY*: 16.16; START_RGB and END_RGB the two ends' colours.

void arc_segment(Enemy& e, EnemyContext& c, size_t k) {
  int* a = &e.path[2 + k * ARC_INTS];
  if (a[ASTATE] == 0) {
    for (int k2 = 0; k2 < 6; ++k2) a[START_RGB + k2] = 0x80;
    a[ATURN] = (a[ATURN] + a[ASTEER]) & 0xFFF;
    a[AX1] = a[AX0] + (icos(a[ATURN]) << 7);
    a[AY1] = a[AY0] - (isin(a[ATURN]) << 7);
    if (a[ALEFT] == 0) {
      a[ALEFT] = 5;
      const int along = (c.rnd() & 1) * 16;
      const int tx = px(e) + (e.flip ? along : -along);
      const int ty = py(e) + (c.rnd() & 3) * 8 - 12;
      const int want = iatan2(-(ty - (a[AY1] >> 16)), tx - (a[AX1] >> 16));
      a[ASTEER] = turn_between(a[ATURN], want) / 5;
    }
    a[AWAIT] = 1;
    a[ASTATE] = 1;
  } else if (a[ASTATE] == 1) {
    if (--a[AWAIT] != 0) return;
    if (int(e.path.size() - 2) / ARC_INTS >= ARC_MAX) return;
    int next[ARC_INTS] = {};
    next[AX0] = a[AX1] + (e.flip ? FX(1) : -FX(1));
    next[AY0] = a[AY1];
    next[ATURN] = a[ATURN];
    next[ASTEER] = a[ASTEER];
    next[ALEFT] = a[ALEFT] - 1;
    next[ALIVE] = 1;
    a[AWAIT] = 8;
    a[ASTATE] = 2;
    e.path.insert(e.path.end(), next, next + ARC_INTS);
  } else {
    auto dim = [&](int v, int big, int small) {
      v = (v - ((c.rnd() & 1) ? big : small)) & 0xFF;
      return v > 0xC0 ? 0 : v;
    };
    for (int k2 = 0; k2 < 3; ++k2) a[END_RGB + k2] = dim(a[END_RGB + k2], 24, 12);
    for (int k2 = 0; k2 < 3; ++k2) a[START_RGB + k2] = dim(a[START_RGB + k2], 16, 8);
    if (--a[AWAIT] == 0) a[ALIVE] = 0;
  }
}

void update_blast(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.anim_set = 9;
    e.palette = 0x8000 | 0x1B0;
    e.scale_x = 0x180;
    e.vx = e.flip ? FX(5.0) : FX(-5.0);
    e.hitbox_state = 1;
    e.z = 0x88;
    e.path = {px(e) + (e.flip ? -16 : 16), py(e)};
    for (int k = 0; k < 3; ++k) {
      int a[ARC_INTS] = {};
      a[AX0] = a[AX1] = fx_from_int(px(e) + (e.flip ? -15 : 15));
      a[AY0] = a[AY1] = fx_from_int(py(e) + k * 2 - 2);
      a[ATURN] = e.flip ? 0 : 0x800;
      a[ALEFT] = 3;
      a[ALIVE] = 1;
      e.path.insert(e.path.end(), a, a + ARC_INTS);
    }
    e.step = 1;
    return;
  }
  play(e, kBlastFly);
  e.x += e.vx;
  // The streak's tail trails no more than 128 px behind its lead (16 px ahead).
  const int lead = px(e) + (e.flip ? 16 : -16);
  if (std::abs(lead - e.path[0]) > 0x80) e.path[0] = lead + (e.flip ? -0x80 : 0x80);
  const size_t arcs = (e.path.size() - 2) / ARC_INTS;
  for (size_t k = 0; k < arcs; ++k)
    if (e.path[2 + k * ARC_INTS + ALIVE]) arc_segment(e, c, k);
  // Spent segments make room.
  for (size_t k = (e.path.size() - 2) / ARC_INTS; k-- > 0;)
    if (!e.path[2 + k * ARC_INTS + ALIVE])
      e.path.erase(e.path.begin() + long(2 + k * ARC_INTS), e.path.begin() + long(2 + (k + 1) * ARC_INTS));
}

// ---------------------------------------------------------------------------
// The walls (func_us_801BB200): four stone pieces each side, hanging above
// the arena's doorways (room x 0x120 and 0x2E0). Called, the left's lowest
// drops first; each that lands sets the next going and turns its tile solid
// (the room's "lib_wall_<l|r><n>_shut" tile swap). When the fight is over
// each bursts and its tile reopens. params: 0x100 the right side, + n.

void update_wall(Enemy& e, EnemyContext& c) {
  const int n = e.params & 0xFF;
  const bool right = e.params & 0x100;
  const std::string name = std::string("lib_wall_") + (right ? "r" : "l") + std::to_string(n);
  switch (e.step) {
    case 0:
      e.anim_set = OVL | 1;
      e.frame = n + 0xF;
      e.palette = 0;
      e.z = 0x69;
      e.flip = right;
      e.hitbox_state = 0;
      e.half_w = e.half_h = 0;
      e.flags = eflag::KEEP_ALIVE;
      put_x(e, right ? 0x2E0 : 0x120);
      put_y(e, 0x258);
      e.step = 1;
      break;
    case 1:
      if (((fight(c) & lib_fight::WALLS) && e.params == 0) || e.mail) e.step = 2;
      break;
    case 2:
      e.vy = FX(4.0);
      e.step = 3;
      [[fallthrough]];
    case 3: {
      e.y += e.vy;
      e.vy += FX(0.125);
      const int rest = (3 - n) * 16 + 0x268;
      if (py(e) <= rest) break;
      // The next piece down the line (left 0-3, then right 0-3).
      const int next = n < 3 ? e.params + 1 : right ? -1 : 0x100;
      if (c.everyone && next >= 0)
        for (Enemy& o : *c.everyone)
          if (o.kind == EnemyKind::DemonWall && o.tag == e.tag && o.params == next) o.mail = 1;
      put_y(e, rest);
      e.y &= ~0xFFFF;
      if (c.tile_swaps) c.tile_swaps->push_back(name + "_shut");
      if (right) c.sfx(sfx::DOOR_CLOSE_B);
      e.vy = 0;
      e.step = 4;
      break;
    }
    case 4:
      if (!(fight(c) & lib_fight::WALLS)) e.step = 5;
      break;
    case 5:
      if (c.tile_swaps) c.tile_swaps->push_back(name + "_open");
      burst(c, e, EnemyKind::Explosion, 3, 0, 0);
      e.frame = 0;
      e.step = 6;
      break;
    default:
      break;
  }
}

// ---------------------------------------------------------------------------
// The Mudman (EntityMudman): it drops to the floor as a mound of mud that
// swells up out of the ground into its shape (a picture from texture page
// 0x14, stretched and lifted at one corner after another over 124 frames),
// then shambles at Alucard a quarter pixel a frame and swings an arm when he
// is within 64 px. At a wall or the floor's edge it slumps back into a mound
// and sinks away. Beaten (or when the demon falls) it bursts into four clods.
// Its notes: `timer` the mound's count (unk80). path: the mound, room px
// [x0, x1, x2, x3, y0, y1, y2, y3, top shade, bottom shade, shown].

namespace mud {
enum Step { SETUP, DROP, SWELL, SETTLE, WALK, SWING, SLUMP, SINK, BREAK, PIECE };
enum Slot { X0, X1, X2, X3, Y0, Y1, Y2, Y3, TOP, BOTTOM, SHOWN, SLOTS };

int dir(const Enemy& e) { return e.flip ? 1 : -1; }

void mound(Enemy& e) {
  e.path.assign(SLOTS, 0);
  int* m = e.path.data();
  m[X0] = m[X1] = m[X2] = m[X3] = px(e) + 1;
  m[Y0] = m[Y1] = py(e) + 0x14;
  m[Y2] = m[Y3] = py(e) + 0x16;
  m[TOP] = 0x80;
  m[BOTTOM] = 0x42;
  m[SHOWN] = 1;
}

// A step of the mound growing (every other frame): wider for 16 steps,
// then its corners lift one after the other.
void grow(Enemy& e) {
  int* m = e.path.data();
  const int t = e.timer;
  if (t == 0x10) m[X0] -= 8 * dir(e);
  if (t < 0x10) {
    m[X0] += dir(e);
    m[X1] -= dir(e);
    m[X2] = m[X0];
    m[X3] = m[X1];
  } else {
    --m[Y1];
    if (t >= 0x20) --m[Y0];
    if (t >= 0x36) { ++m[Y1]; --m[Y0]; }
  }
  if (t >= 0x3D) m[X0] += dir(e);
  ++e.timer;
  m[BOTTOM] = e.timer * 2 + 4;
}

void reach_box(Enemy& e) {
  const int k = (e.frame == 14 || e.frame == 15) ? e.frame - 13 : 0;
  const int w = kMudReachSize[size_t(k * 2)], h = kMudReachSize[size_t(k * 2 + 1)];
  if (!w || !h || !(e.hitbox_state & 1)) { e.reach = Rect{}; return; }
  const int cx = px(e) + (e.flip ? -kMudReachAt[size_t(k * 2)] : kMudReachAt[size_t(k * 2)]);
  const int cy = py(e) + kMudReachAt[size_t(k * 2 + 1)];
  e.reach = Rect{cx - w, cy - h, w * 2, h * 2};
}

void fall_apart(Enemy& e, EnemyContext& c) {
  for (int k = 0; k < 4; ++k) {
    Enemy p = offspring(e, EnemyKind::MudmanPiece);
    p.anim_set = e.anim_set;
    p.palette = e.palette;
    p.frame = (c.rnd() & 1) + 0x10;
    p.vx = kMudPieceV[size_t(k * 2)];
    p.vy = kMudPieceV[size_t(k * 2 + 1)];
    p.step = PIECE;
    p.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF | 0x2000;
    emit(c, p);
  }
  burst(c, e, EnemyKind::Explosion, 2, 0, 0);
  noise(c, e, sfx::SKELETON_DEATH_C);
  e.gone = true;
}
}  // namespace mud

void update_mudman(Enemy& e, EnemyContext& c) {
  using namespace mud;
  if (fight(c) & lib_fight::DEMON_DOWN) e.defeated = true;
  if (e.defeated && e.step < BREAK) e.step = BREAK;
  const bool even = c.timer % 2 == 0;
  switch (e.step) {
    case SETUP:
      dress(e, c, MUDMAN_ID, OVL | 14);
      e.z = 0x78;
      e.hitbox_state = 0;
      e.flags |= 0x2000;
      e.timer = 0;
      turn_to_player(e, c);
      e.step = DROP;
      break;
    case DROP:
      if (!(enemy_land(e, c, kMudFeet) & 1)) break;
      mound(e);
      e.step = SWELL;
      break;
    case SWELL:
      if (!even) break;
      grow(e);
      if (e.timer < 0x3E) break;
      e.timer = 0;
      e.step = SETTLE;
      break;
    case SETTLE:
      if (c.timer % 6) break;
      e.path[X0] += dir(e);
      if (e.timer++ <= 3) break;
      e.path.clear();
      e.vx = e.flip ? FX(0.25) : FX(-0.25);
      e.frame = 1;
      e.timer = 0;
      e.step = WALK;
      break;
    case WALK: {
      play(e, kMudWalk);
      const int r = enemy_walk(e, c, kMudGround);
      e.hitbox_state = 3;
      if (gap_x(e, c) < 0x40) { restart_anim(e); e.step = SWING; }
      if (r & 0xE0) e.step = SLUMP;
      break;
    }
    case SWING:
      if (!play(e, kMudSwing)) { restart_anim(e); e.step = WALK; }
      if (e.pose == 3 && e.pose_timer == 0) noise(c, e, sfx::MUDMAN_ATTACK);
      break;
    case SLUMP: {
      e.path.assign(SLOTS, 0);
      int* m = e.path.data();
      m[X0] = m[X2] = px(e) + (e.flip ? 0x11 : -0xF);
      m[X1] = m[X3] = px(e) + (e.flip ? -0xF : 0x11);
      m[Y0] = m[Y1] = py(e) - 0x13;
      m[Y2] = m[Y3] = py(e) + 0x15;
      m[TOP] = m[BOTTOM] = 0x80;
      m[SHOWN] = 1;
      e.frame = 0;
      e.timer = 0;
      e.step_s = 0;
      e.hitbox_state = 0;
      noise(c, e, sfx::NOISE_SWEEP_DOWN_A);
      e.step = SINK;
      break;
    }
    case SINK:
      if (!even) break;
      if (e.timer < 0x10) e.path[X0] -= dir(e);
      if (e.timer < 0x26) { ++e.path[Y0]; ++e.path[Y1]; }
      if (e.timer++ > 0x26) e.gone = true;
      break;
    case BREAK:
      fall_apart(e, c);
      break;
  }
  reach_box(e);
}

void update_mud_piece(Enemy& e) {
  if (e.step == 0) return;  // made by fall_apart with its step set
  e.x += e.vx;
  e.y += e.vy;
  e.vy += FX(0.25);
}

}  // namespace

// The summons' reveal (func_us_801BB8DC): hidden and harmless, it drops to
// the floor first (with sensors), then fades in over 40 frames and flickers
// 32 frames against a bright palette before it can be hit.
namespace reveal {
enum Stage { HIDE, LAND, FADE_IN, FLICKER };
constexpr int FLASH_PAL = 0x8000 | 0x19F;

void hide(Enemy& e, bool falls) {
  e.art_pal = e.palette;  // (the twins' field; free here)
  e.frame = 0;
  e.z -= 0x10;
  e.hitbox_state = 0;
  e.opacity = 2;
  e.flags = (e.flags | 0x2000) & ~(eflag::DROP_A | eflag::DROP_B);
  e.step_s = falls ? LAND : FADE_IN;
}
}  // namespace reveal

bool lib_summon_reveal(Enemy& e, EnemyContext& c, const int16_t* sensors) {
  using namespace reveal;
  const int stage = e.step_s;
  if (stage == HIDE) { hide(e, sensors != nullptr); return false; }
  if (stage == LAND) {
    if (enemy_land(e, c, sensors) & 1) { e.frame = 1; e.step_s = FADE_IN; }
    return false;
  }
  if (stage == FADE_IN) {
    e.opacity += 4;
    if (e.opacity <= 0xA0) return false;
    e.opacity = -1;  // solid from here
    e.blend = 0;
    e.art_timer = 0x20;
    e.step_s = FLICKER;
    return false;
  }
  // Odd frames show its own colours, even ones the bright flash.
  const bool done = --e.art_timer == 0;
  const bool own = done || (e.art_timer + 1) % 2 != 0;
  e.palette = own ? e.art_pal : FLASH_PAL;
  if (!done) return false;
  e.hitbox_state = 3;
  e.step_s = HIDE;
  return true;
}

void update_lib_fight_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::LesserDemon: demon::update(e, c); break;
    case EnemyKind::DemonSpit: update_spit(e, c); break;
    case EnemyKind::DemonBlast: update_blast(e, c); break;
    case EnemyKind::DemonWall: update_wall(e, c); break;
    case EnemyKind::Mudman: update_mudman(e, c); break;
    case EnemyKind::MudmanPiece: update_mud_piece(e); break;
    default: break;
  }
}

}  // namespace rq
