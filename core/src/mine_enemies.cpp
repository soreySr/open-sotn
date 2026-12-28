// The Abandoned Mine's own creatures (decomp: src/st/chi and the shared
// files named below). Our own implementation of the original's rules; every
// number it stores as data is a chi.* game table read from the disc.
//
// - The Gremlin (e_gremlin.h) runs through the air on a slant, bouncing off
//   whatever it meets, and drops a flame from its spoon now and then that
//   hangs burning for 1024 frames.
// - The Salem Witch (e_salem_witch.h) circles on the spot, shadows trailing
//   her, sizes Alucard up, flies to a place that suits her next spell and
//   casts it: three bolts that fan out and curl in, or a curse that flies
//   straight at his height, turn and turn about.
// - The Venus Weed (e_venus_weed.h) looks like a Thornweed until he comes
//   near, and cut down before that bursts at once. Then leaves, a stalk and a flower with a woman in it grow, and ten
//   tendrils that creep about beneath. She has the tendrils drive spikes up
//   and throws five thorns at him, by turns; blood the spikes draw reddens
//   her.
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
#include "enemy_tools.h"

namespace rq {
namespace {

using namespace tools;
constexpr int kSpellPalette = 0x2EB;  // the witch's spells

// ---------------------------------------------------------------------------
namespace gremlin {
constexpr int ID = 0x0E1, FLAME_ID = 0x0E2;
constexpr int REACH = 16;           // how far ahead it feels for walls
constexpr int REEL = 0x20;          // frames it tumbles when struck
constexpr int TUMBLING = 0x13;      // its picture then
enum : int { SETUP, RUN, STRUCK };
enum : int { GLOW, SPOON };
const GameTable<uint8_t> kRun("chi.gremlin_run", 24);
const GameTable<uint8_t> kSpoon("chi.gremlin_spoon", 24);
const GameTable<uint8_t> kGlow("chi.gremlin_glow", 8);
const GameTable<uint8_t> kFlame("chi.gremlin_flame", 24);

// Turns round at a wall or the edge of the room, on one axis.
void bounce(Enemy& e, const EnemyContext& c, bool across) {
  fx& v = across ? e.vx : e.vy;
  const int ahead = v > 0 ? REACH : -REACH;
  const int x = px(e) + (across ? ahead : 0), y = py(e) + (across ? 0 : ahead);
  const Collider k = ground(c, x, y);
  bool turn = solid(k);
  if (turn) {
    // Out of the wall; off a floor or ceiling too it is moved ACROSS by how
    // deep it went (as in the original).
    const int back = across ? (v > 0 ? k.left : k.right) : (v > 0 ? k.top : k.bottom);
    e.x += fx_from_int(back);
  } else if (across) {
    turn = v > 0 ? x > c.bound_right : x < c.bound_left;
  } else {
    turn = v > 0 ? y > (c.room ? c.room->pixel_height() : y) : y < 0;
  }
  if (turn) v = v > 0 ? -FX(1) : FX(1);
}

void update(Enemy& e, EnemyContext& c) {
  if ((e.hit_flags & 3) && e.step != STRUCK) {
    noise(c, e, sfx::GREMLIN_HURT);
    go(e, STRUCK);
  }
  if (e.defeated && e.step != STRUCK) go(e, STRUCK);
  if (e.defeated) e.hitbox_state = 0;
  switch (e.step) {
    case SETUP: {
      dress(e, c, ID, 2);
      e.frame = 1;
      e.off_back = 6;
      e.flip = e.params != 0;
      Enemy glow = shade(e, EnemyKind::GremlinGlow, GLOW);
      glow.z = e.z - 2;
      glow.blend = blend_mode::ADD;
      glow.opacity = 0xC0;
      glow.frame = 0;
      emit(c, glow);
      Enemy spoon = shade(e, EnemyKind::GremlinGlow, SPOON);
      spoon.z = e.z - 1;
      emit(c, spoon);
      e.step = RUN;
      [[fallthrough]];
    }
    case RUN:
      if (e.step_s == 0) {
        e.vx = e.flip ? FX(1) : -FX(1);
        e.vy = FX(1);
        e.step_s = 1;
      }
      play(e, kRun);
      drift(e);
      e.flip = e.vx > 0;
      bounce(e, c, true);
      bounce(e, c, false);
      if (e.timer > 0) { --e.timer; break; }
      noise(c, e, sfx::SMALL_FLAME_IGNITE);
      e.timer = (c.rnd() & 0x1F) + 0x28;
      {
        Enemy f = child_of(c, e, EnemyKind::GremlinFire, "gremlin_fire");
        f.tag = 0;
        emit(c, f);
      }
      break;
    case STRUCK:
      if (e.step_s == 0) { e.timer = REEL; e.step_s = 1; }
      e.frame = TUMBLING;
      drift(e);
      ease(e.vx, 16);
      ease(e.vy, 16);
      if (--e.timer > 0) break;
      if (!e.defeated) { go(e, RUN); break; }
      noise(c, e, sfx::GREMLIN_DEATH);
      blast(c, e, 0, 1);
      e.gone = true;
      break;
  }
}

// Its glow and the fire in its spoon go where it goes.
void update_glow(Enemy& e, EnemyContext& c) {
  const Enemy* g = kin(c, e, EnemyKind::Gremlin);
  if (!g) { e.gone = true; return; }
  play(e, e.params == GLOW ? kGlow : kSpoon);
  e.flip = g->flip;
  e.x = g->x;
  e.y = g->y - (g->frame == TUMBLING ? FX(16) : 0);
}

void update_fire(Enemy& e, EnemyContext& c) {
  enum : int { LIT = 1, DYING };
  if (e.step == 0) {
    dress(e, c, FLAME_ID, 2);
    e.timer = 0x400;
    e.step = LIT;
  }
  if (e.step == LIT && (e.defeated || e.timer == 0)) {
    e.hitbox_state = 0;
    e.flags |= eflag::DESTROY_OFF;
    go(e, DYING);
  }
  play(e, kFlame);
  if (e.step == LIT) {
    drift(e);
    e.vy = icos(e.spin);  // it bobs a little
    e.spin = (e.spin + 0x40) & 0xFFF;
    --e.timer;
    return;
  }
  e.scale_x -= 8;
  e.scale_y -= 6;
  if (e.scale_x <= 0) e.gone = true;
}
}  // namespace gremlin

// ---------------------------------------------------------------------------
namespace witch {
constexpr int ID = 0x0DD, CURSE_ID = 0x0DE, BOLT_ID = 0x0DF;
enum : int { SETUP, WAIT = 3, TURN = 4, CIRCLE = 5, CURSE = 6, PLACE = 7, BOLTS = 8, REEL = 10, DIE = 16 };
enum : int { P_START, P_FLY, P_REVERSE, P_BRAKE };  // PLACE
enum Fx : int { TWINKLE, AFTERIMAGE, CHARGE, BURST, BOLT_TRAIL, CURSE_LIGHT, CURSE_TRAIL };
// Her pictures held still.
enum : int { POSE_REST = 1, POSE_FORWARD = 3, POSE_PAUSE, POSE_BACK, POSE_STRUCK };
constexpr int BOLT_SET = OVL | 4, LIGHT_SET = OVL | 5, BURST_SET = OVL | 6;

const GameTable<uint8_t> kTurn("chi.witch_turn", 32);
const GameTable<uint8_t> kGesture("chi.witch_gesture", 68);
const GameTable<uint8_t> kKanji("chi.witch_kanji", 52);
const GameTable<uint8_t> kThrown("chi.witch_thrown", 20);
const GameTable<uint8_t> kHandsUp("chi.witch_hands_up", 28);
const GameTable<uint8_t> kHandsDown("chi.witch_hands_down", 44);
const GameTable<uint8_t> kTwinkle("chi.witch_twinkle", 12);
const GameTable<uint8_t> kCurse("chi.witch_curse", 36);
const GameTable<uint8_t> kCharge("chi.witch_charge", 52);
const GameTable<uint8_t> kBurst("chi.witch_burst", 16);
const GameTable<uint8_t> kBolt("chi.witch_bolt", 16);
const GameTable<uint8_t> kBoltTrail("chi.witch_bolt_trail", 28);

// Scratch: timer waits; spin the angle she circles at; sub: she drifts
// down; cycle: he seems to be coming at her (she backs away); turn: the
// curse is next.
void afterimage(const Enemy& e, EnemyContext& c) {
  if (c.timer & 0xF) return;
  Enemy s = shade(e, EnemyKind::SalemWitchFx, AFTERIMAGE);
  s.z = e.z - 1;
  s.frame = e.frame;
  s.blend = blend_mode::ADD;
  s.opacity = 0x60;
  emit(c, s);
}
bool wrong_way(const Enemy& e, const EnemyContext& c) { return e.flip != he_is_left(e, c); }

void circle(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.vx = e.vy = 0;
    e.sub = 0;
    e.frame = POSE_REST;
    e.step_s = 1;
  }
  drift(e);
  afterimage(e, c);
  e.spin = (e.spin + 32) & 0xFFF;
  e.vx = icos(e.spin) * 8;
  e.vy = isin(e.spin) * 8 + (e.sub ? FX(0.125) : -FX(0.125));
  if ((e.spin & 0x3FF) == 0) {  // every 32 frames: is he coming, or going?
    const int gap = gap_x(e, c);
    const bool same_way = e.flip == c.player_facing_left;
    if (same_way ? gap > 0x58 : gap < 0x68) {
      e.cycle = !same_way;
      go(e, PLACE);
    }
  }
  if (e.spin == 0) e.sub = py(e) - c.cam_y < 0x60;  // near the top: down now
  if (wrong_way(e, c)) go(e, TURN);
}

// Flies to where her next spell suits: level with him for the curse, high
// up for the bolts; toward him or away until she is as near as she likes.
void place(Enemy& e, EnemyContext& c) {
  if (e.step_s == P_START) {
    e.vy = 0;
    e.timer = (c.rnd() & 0x1F) + 0x10;
    e.step_s = P_FLY;
  }
  drift(e);
  afterimage(e, c);
  if (e.step_s != P_FLY) {
    ease(e.vx, 16);
    e.frame = POSE_PAUSE;
    if (std::abs(e.vx) >= FX(0.125)) return;
    if (e.step_s == P_REVERSE) {
      e.cycle ^= 1;
      sub(e, P_FLY);
    } else {
      go(e, e.turn ? CURSE : BOLTS);
      e.turn ^= 1;
    }
    return;
  }
  const int height = e.turn ? c.player_y : c.cam_y + 0x50;
  const int near = e.turn ? 0x60 : 0x40;
  e.vy = py(e) > height ? -FX(0.5) : FX(0.5);
  e.frame = e.cycle ? POSE_BACK : POSE_FORWARD;
  const bool leftward = e.flip != (e.cycle != 0);
  e.vx = std::clamp(e.vx + (leftward ? -FX(0.046875) : FX(0.046875)), -FX(1.25), FX(1.25));
  const int gap = gap_x(e, c);
  if (e.cycle ? gap > near : gap < near) sub(e, P_REVERSE);
  const int ahead = e.vx > 0 ? 0x18 : e.vx < 0 ? -0x18 : 0;
  if (solid(ground(c, px(e) + ahead, py(e)))) e.timer = 1;
  if (--e.timer == 0) sub(e, P_BRAKE);
  if (wrong_way(e, c)) go(e, TURN);
}

void curse(Enemy& e, EnemyContext& c) {
  ++e.timer;
  const bool beat = (e.timer & 0xF) == 0;
  if (e.step_s == 0) {
    noise(c, e, sfx::SALEM_WITCH_ATTACK);
    e.step_s = 1;
  }
  if (e.step_s == 1) {
    if (beat) noise(c, e, sfx::SALEM_WITCH_CURSE_ATTACK);
    if (!play(e, kGesture)) sub(e, 2);
  } else if (e.step_s == 2) {
    if (beat) noise(c, e, sfx::ELECTRICITY);
    if (!play(e, kKanji)) sub(e, 3);
  } else {
    const bool playing = play(e, kThrown) != 0;
    const bool thrown = playing && ends_pair(e, 5);
    if (!playing) go(e, CIRCLE);
    if (!thrown) return;
    noise(c, e, sfx::SALEM_WITCH_CURSE_PROJ);
    Enemy k = child_of(c, e, EnemyKind::SalemWitchCurse, "salem_witch_curse");
    k.x += fx_from_int(e.flip ? -0x18 : 0x18);
    k.flip = e.flip;
    k.tag = 0;
    emit(c, k);
  }
}

void bolts(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      noise(c, e, sfx::SALEM_WITCH_ATTACK);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (!play(e, kHandsUp)) sub(e, 2);
      break;
    case 2: {
      Enemy k = shade(e, EnemyKind::SalemWitchFx, CHARGE);
      k.z = e.z + 1;
      k.y -= FX(32);
      k.flip = false;
      emit(c, k);
      e.timer = 0x40;
      e.step_s = 3;
      [[fallthrough]];
    }
    case 3:
      if (--e.timer == 0) e.step_s = 4;
      break;
    case 4:
      if (!play(e, kHandsDown)) go(e, CIRCLE);
      break;
  }
}

void knocked_back(Enemy& e, int frames) {
  e.vx = e.flip ? FX(1) : -FX(1);
  e.vy = 0;
  e.timer = frames;
  e.frame = POSE_STRUCK;
  e.step_s = 1;
}

void update(Enemy& e, EnemyContext& c) {
  if ((e.step & 1) && (e.hit_flags & 3)) go(e, REEL);
  if (e.defeated && e.step < DIE) go(e, DIE);
  switch (e.step) {
    case SETUP: {
      dress(e, c, ID, 3);
      e.off_y = 10;
      Enemy t = shade(e, EnemyKind::SalemWitchFx, TWINKLE);
      t.z = e.z - 1;
      t.blend = blend_mode::QUARTER;
      emit(c, t);
      go(e, WAIT);
      break;
    }
    case WAIT:
      if (gap_x(e, c) < 0xA0 && gap_y(e, c) < 0x70) go(e, CIRCLE);
      break;
    case CIRCLE: circle(e, c); break;
    case TURN:
      if (e.step_s == 0) { e.flip = !e.flip; e.step_s = 1; }
      drift(e);
      afterimage(e, c);
      ease(e.vx, 16);
      ease(e.vy, 16);
      if (!play(e, kTurn)) go(e, CIRCLE);
      break;
    case PLACE: place(e, c); break;
    case CURSE: curse(e, c); break;
    case BOLTS: bolts(e, c); break;
    case REEL:
      if (e.step_s == 0) {
        knocked_back(e, 0x18);
        noise(c, e, sfx::SALEM_WITCH_HURT);
      }
      drift(e);
      afterimage(e, c);
      ease(e.vx, 32);
      if (--e.timer == 0) go(e, CIRCLE);
      break;
    case DIE:
      if (e.step_s == 0) {
        e.hitbox_state = 0;
        knocked_back(e, 0x10);
        noise(c, e, sfx::SALEM_WITCH_DEATH);
      }
      if (e.timer == 0) {
        noise(c, e, sfx::FM_EXPLODE_B);
        blast(c, e, 0, 2);
        e.gone = true;
        return;
      }
      drift(e);
      ease(e.vx, 32);
      --e.timer;
      break;
  }
  if (e.vx > 0) e.x = std::min(e.x, fx_from_int(c.bound_right));
  else e.x = std::max(e.x, fx_from_int(c.bound_left));
}

// The curse: a character spinning at 3.5 px a frame in a ball of light,
// bits of which swell and fade behind it.
void update_curse(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    dress(e, c, CURSE_ID, 3);
    e.flags |= eflag::DESTROY_OFF;
    e.vx = e.flip ? -FX(3.5) : FX(3.5);
    e.tag = -1000 - e.object - int(c.timer & 0xFFFF);  // its light finds it by this
    e.step = 1;
    Enemy l = shade(e, EnemyKind::SalemWitchFx, CURSE_LIGHT);
    l.z = e.z + 1;
    emit(c, l);
  }
  if (e.defeated) { e.gone = true; return; }
  drift(e);
  play(e, kCurse);
  if (c.rnd() & 1) {
    Enemy t = shade(e, EnemyKind::SalemWitchFx, CURSE_TRAIL);
    t.z = e.z + 1;
    emit(c, t);
  }
}

// A bolt: params 0-2, thrown at him 45 degrees to one side, straight or to
// the other, and curling back in for 64 frames.
void update_bolt(Enemy& e, EnemyContext& c) {
  const int bend = e.params - 1;
  if (e.step == 0) {
    dress(e, c, BOLT_ID, 4);
    e.scale_x = 0x80;
    e.rotate = iatan2(c.player_y - py(e), c.player_x - px(e)) + bend * 0x200 + 0x400;
    e.timer = 0x40;
    e.step = 1;
  }
  if (e.defeated) { e.gone = true; return; }
  drift(e);
  play(e, kBolt);
  int heading = e.rotate - 0x400;
  if (e.timer) {
    --e.timer;
    e.rotate -= bend * 0x10;
    heading = e.rotate - 0x400;
  } else {
    heading += bend * 0x200;
  }
  e.vx = icos(heading & 0xFFF) * 0x30;
  e.vy = isin(heading & 0xFFF) * 0x30;
  if (c.rnd() & 1) {
    Enemy t = shade(e, EnemyKind::SalemWitchFx, BOLT_TRAIL);
    t.z = e.z + 1;
    t.rotate = e.rotate;
    t.scale_x = e.scale_x;
    t.frame = t.pose = e.frame;
    t.blend = blend_mode::ADD;
    t.opacity = 0x60;
    emit(c, t);
  }
}

void update_fx(Enemy& e, EnemyContext& c) {
  switch (e.params) {
    case TWINKLE: {
      const Enemy* w = kin(c, e, EnemyKind::SalemWitch);
      if (!w) { e.gone = true; return; }
      play(e, kTwinkle);
      e.flip = w->flip;
      e.x = w->x + (e.flip ? FX(6) : -FX(6));
      e.y = w->y + FX(2);
      return;
    }
    case AFTERIMAGE:
      if ((e.opacity -= 4) < 0x20) e.gone = true;
      return;
    case CHARGE:
      if (e.step == 0) {
        e.anim_set = 5;
        e.palette = ALONE | kSpellPalette;
        e.blend = blend_mode::ADD;
        e.opacity = 0x60;
        noise(c, e, sfx::CANDLE_HIT);
        e.step = 1;
      }
      if (!play(e, kCharge)) {
        e.params = BURST;
        e.step = e.pose = e.pose_timer = 0;
      }
      return;
    case BURST:
      if (e.step == 0) {
        e.anim_set = BURST_SET;
        e.scale_x = e.scale_y = 0x80;
        e.opacity = 0x80;
        noise(c, e, sfx::FIREBALL_SHOT_A);
        for (int i = 0; i < 3; ++i) {
          Enemy b = child_of(c, e, EnemyKind::SalemWitchBolt, "salem_witch_bolt", i);
          b.tag = 0;
          emit(c, b);
        }
        e.step = 1;
      }
      e.scale_x = e.scale_y += 0x40;
      e.opacity -= 4;
      if (!play(e, kBurst)) e.gone = true;
      return;
    case BOLT_TRAIL:
      e.opacity -= 4;
      if (!play(e, kBoltTrail)) e.gone = true;
      return;
    case CURSE_LIGHT: {  // pictures 1-7 round and round, half size
      const Enemy* k = kin(c, e, EnemyKind::SalemWitchCurse);
      if (!k) { e.gone = true; return; }
      e.anim_set = LIGHT_SET;
      e.palette = ALONE | kSpellPalette;
      e.blend = blend_mode::ADD;
      e.scale_x = e.scale_y = 0x80;
      if ((e.timer++ & 1) == 0) e.frame = e.frame % 7 + 1;
      e.x = k->x;
      e.y = k->y;
      return;
    }
    case CURSE_TRAIL:  // pictures 9-14, 2 px bigger with each
      if (e.step == 0) {
        e.anim_set = LIGHT_SET;
        e.palette = ALONE | kSpellPalette;
        e.blend = blend_mode::ADD;
        e.opacity = 0x60;
        e.frame = 8;
        e.scale_x = e.scale_y = 0x80;
        e.step = 1;
      }
      e.opacity -= 4;
      if ((e.timer++ & 1) == 0) {
        e.scale_x = e.scale_y += 16;
        if (++e.frame > 14) e.gone = true;
      }
      return;
  }
}
}  // namespace witch

// ---------------------------------------------------------------------------
namespace venus {
constexpr int ROOT_ID = 0x0A1, FLOWER_ID = 0x0A2, TENDRIL_ID = 0x0A3, DART_ID = 0x0A4;
constexpr int TENDRILS = 10;
constexpr int LEAF_W = 0x38, LEAF_H = 0x22, STALK_W = 0xC, STALK_H = 0x22;
constexpr int REDDEST = 0x219;             // the flower's last palette, full of blood
constexpr int FLASH_FIRST = 0x224, FLASH_LAST = 0x232;
constexpr int WITHERED = 6;                // palettes the plant browns through

const GameTable<int16_t> kFeet("chi.venus_feet", 8);
const GameTable<int16_t> kCreep("chi.venus_creep", 4);
const GameTable<uint8_t> kReveal("chi.venus_reveal", 24);
const GameTable<uint8_t> kSpikesCharge("chi.venus_spikes_charge", 12);
const GameTable<uint8_t> kSpikesLaunch("chi.venus_spikes_launch", 8);
const GameTable<uint8_t> kSpikesRest("chi.venus_spikes_rest", 28);
const GameTable<uint8_t> kPulse("chi.venus_pulse", 12);
const GameTable<uint8_t> kDartsCharge("chi.venus_darts_charge", 16);
const GameTable<uint8_t> kDartsLaunch("chi.venus_darts_launch", 24);
const GameTable<uint8_t> kStab("chi.venus_stab", 66);
const GameTable<uint8_t> kStabBack("chi.venus_stab_back", 32);
const GameTable<uint8_t> kSquirm("chi.venus_squirm", 12);
const GameTable<uint8_t> kSway("chi.venus_sway", 12);
const GameTable<uint8_t> kShiver("chi.venus_shiver", 12);
const GameTable<int8_t> kBoxes("chi.venus_boxes", 16);      // (x, y, half w, half h)
const GameTable<uint8_t> kBoxOf("chi.venus_box_of", 22);    // by picture, from 0x22
const GameTable<int16_t> kStabWait("chi.venus_stab_wait", 8);

enum : int { SETUP, DROP, DISGUISED, GROW, REST, URGE, STILL, DIE = 8 };
enum : int { F_SETUP, F_SWELL, F_REVEAL, F_REST, F_SPIKES, F_DARTS, F_DIE = 8 };
enum : int { T_SETUP, T_DROP, T_CREEP, T_STAB, T_DIE = 8 };

// The root's leaves (left, right) and stalk, in `path`: four corners across
// then four down each (0 1 above 2 3), room px, then whether it shows.
constexpr int QUAD = 9, SHOWN = 8;
int* quad(Enemy& e, int n) { return e.path.data() + n * QUAD; }
void set_quad(int* q, int x0, int x1, int top, int bottom) {
  q[0] = q[2] = x0;
  q[1] = q[3] = x1;
  q[4] = q[5] = top;
  q[6] = q[7] = bottom;
  q[SHOWN] = 1;
}

// Grown so far: anchor the leaves' width, turn their height, turn_left the
// stalk's half width, crawl its height.
bool stretch(int& v, int most) {
  if (++v <= most) return false;
  v = most;
  return true;
}
void grow(Enemy& e, EnemyContext& c) {
  const int x = px(e), y = py(e);
  switch (e.step_s) {
    case 0: {
      const bool wide = stretch(e.anchor, LEAF_W), tall = stretch(e.turn, LEAF_H);
      set_quad(quad(e, 0), x, x - e.anchor, y - e.turn, y);
      set_quad(quad(e, 1), x, x + e.anchor, y - e.turn, y);
      if (wide && tall) e.step_s = 1;
      break;
    }
    case 1: {
      const bool wide = stretch(e.turn_left, STALK_W), tall = stretch(e.crawl, STALK_H);
      set_quad(quad(e, 2), x - e.turn_left, x + e.turn_left, y - e.crawl, y);
      if (wide && tall) e.step_s = 2;
      break;
    }
    case 2: {
      Enemy f = child_of(c, e, EnemyKind::VenusFlower, "venus_weed_flower");
      f.y -= FX(0x1B);
      f.flip = he_is_left(e, c);
      f.object = e.object;
      emit(c, f);
      e.step_s = 3;
      break;
    }
    case 3:
      for (int i = 0; i < TENDRILS; ++i) {
        Enemy t = child_of(c, e, EnemyKind::VenusTendril, "venus_weed_tendril", i);
        t.z = e.z + 1;
        emit(c, t);
      }
      e.step_s = 4;
      break;
  }
}

void wither(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.attack_timer = 0;
    e.hitbox_state = 0;
    e.timer = 0;
    e.step_s = 1;
  }
  if (e.step_s == 1) {  // browning, a shade every 8 frames
    if ((c.timer & 7) == 0) {
      ++e.palette;
      if (++e.pal2 == WITHERED) e.step_s = 2;
    }
    return;
  }
  if (e.step_s == 2) {  // sinking into the floor
    int down = 0;
    if (++e.timer & 1) {
      if (e.anchor > 0) --e.anchor;
      for (int side = 0; side < 2; ++side) {
        int* q = quad(e, side);
        const int out = side ? 1 : -1;
        q[1] = px(e) + (e.anchor + LEAF_W) / 2 * out;
        q[3] = px(e) + e.anchor * out;
        ++q[4];
        if (++q[5] > q[6]) q[SHOWN] = 0, ++down;
      }
    }
    int* s = quad(e, 2);
    s[4] = ++s[5];
    if (s[4] > s[6]) s[SHOWN] = 0, ++down;
    if (down == 3) e.step_s = 3;
    return;
  }
  blast(c, e, -0xC, 2);
  noise(c, e, sfx::EXPLODE_B);
  e.gone = true;
}

// The whole plant shakes for a while when the flower is struck.
void shake(Enemy& e, EnemyContext& c) {
  if (e.attack_timer <= 0) return;
  const int angle = e.spin;
  e.spin = (e.spin + 0x180) & 0xFFF;
  int dx = (icos(angle) * 3) >> 12;
  const int dy = (isin(angle) * 3) >> 12, x = px(e), y = py(e);
  for (int side = 0; side < 2; ++side) {
    int* q = quad(e, side);
    const int out = side ? 1 : -1;
    q[1] = x + (dx + LEAF_W) * out;
    q[5] = y - LEAF_H + dy * out;
  }
  dx = --e.attack_timer ? dx / 2 : 0;
  int* s = quad(e, 2);
  s[0] = x - STALK_W + dx;
  s[1] = x + STALK_W + dx;
  if (Enemy* f = kin(c, e, EnemyKind::VenusFlower)) f->x = fx_from_int(x + dx);
}

void update_root(Enemy& e, EnemyContext& c) {
  if (e.defeated && e.step > DISGUISED && e.step < DIE) go(e, DIE);
  if (e.path.empty()) e.path.assign(size_t(QUAD) * 3, 0);
  switch (e.step) {
    case SETUP:
      dress(e, c, ROOT_ID, 8);
      e.off_back = 1;
      e.off_y = -7;
      e.step = DROP;
      break;
    case DROP:
      if (enemy_land(e, c, kFeet) & 1) go(e, DISGUISED);
      break;
    case DISGUISED:
      play(e, kSway);
      if (gap_x(e, c) < 0x70) {
        e.hitbox_state = 0;
        go(e, GROW);
      }
      if (e.defeated) {  // cut down before she shows herself: gone at once
        blast(c, e, -4, 0);
        noise(c, e, sfx::STUTTER_EXPLODE_LOW);
        e.gone = true;
        return;
      }
      break;
    case GROW:
      play(e, kShiver);
      grow(e, c);
      break;
    case REST: play(e, kSway); break;
    case URGE:  // the spikes are out: it shivers for 48 frames each time one draws blood
      if (e.mail) { e.mail = 0; e.timer = 0x30; }
      if (e.timer > 0) { play(e, kShiver); --e.timer; }
      break;
    case STILL: break;
    case DIE:
      wither(e, c);
      if (e.gone) return;
      break;
  }
  shake(e, c);
}

// A bright flash over the whole plant, flower and all, as she attacks.
void flash_over(const Enemy& flower, EnemyContext& c) {
  noise(c, flower, sfx::GLASS_SHARDS);
  Enemy f = shade(flower, EnemyKind::VenusFlash, 0);
  f.frame = flower.frame;
  f.z = flower.z + 1;
  f.palette = ALONE | FLASH_FIRST;
  emit(c, f);
}
void tell_root(EnemyContext& c, const Enemy& e, int step) {
  if (Enemy* root = kin(c, e, EnemyKind::VenusWeed); root && !root->defeated) root->step = step, root->step_s = 0;
}

// Five thorns fanned out from 24 px in front of her, the first straight at
// him as far as she can aim, the rest each a little higher (or lower, if he
// is below).
void throw_darts(const Enemy& e, EnemyContext& c) {
  noise(c, e, sfx::ARROW_SHOT_B);
  const int x = px(e) + (e.flip ? -0x18 : 0x18), y = py(e) - 0x18;
  // As if she faced right: 0 straight ahead, negative above.
  const int across = (c.player_x - x) * (e.flip ? -1 : 1);
  const int raw = iatan2(c.player_y - y, across) & 0xFFF;
  int aim = raw >= 0x800 ? raw - 0x1000 : raw;
  const bool above = aim < 0;
  aim = std::clamp(aim, -0x380, 0x300);
  // Facing right the fan spreads back toward level; facing left, away from it.
  const int spread = (above ? 0x60 : -0x60);
  for (int i = 0; i < 5; ++i) {
    Enemy d = child_of(c, e, EnemyKind::VenusDart, "venus_weed_dart", i);
    d.x = fx_from_int(x);
    d.y = e.y - FX(0x18);
    d.tag = 0;
    const int a = aim + spread * i;
    d.rotate = (e.flip ? 0x800 - a : a) & 0xFFF;
    emit(c, d);
  }
}

void update_flower(Enemy& e, EnemyContext& c) {
  if (e.hit_flags & 3) {
    noise(c, e, sfx::VENUS_WEED_HURT);
    if (Enemy* root = kin(c, e, EnemyKind::VenusWeed)) root->attack_timer = 0x40;
  }
  if (e.defeated && e.step < F_DIE) {
    noise(c, e, sfx::VENUS_WEED_DEATH);
    go(e, F_DIE);
  }
  switch (e.step) {
    case F_SETUP:
      dress(e, c, FLOWER_ID, 8);
      e.off_back = 6;
      e.off_y = -16;
      e.half_w = e.half_h = 14;
      e.frame = 1;
      e.scale_x = e.scale_y = 0;
      e.hitbox_state = 0;
      e.step = F_SWELL;
      break;
    case F_SWELL:
      e.scale_x = e.scale_y += 6;
      if (e.scale_x < 0x100) break;
      e.scale_x = e.scale_y = 0x100;
      e.hitbox_state = 3;
      noise(c, e, sfx::MAGIC_WEAPON_APPEAR_A);
      go(e, F_REVEAL);
      break;
    case F_REVEAL:
      if (play(e, kReveal)) break;
      tell_root(c, e, REST);
      go(e, F_REST);
      break;
    case F_REST:  // straight on to the next attack: spikes, then thorns
      play(e, kPulse);
      e.flip = he_is_left(e, c);
      go(e, e.turn ? F_DARTS : F_SPIKES);
      e.turn ^= 1;
      break;
    case F_SPIKES:
      if (e.step_s == 0) {
        tell_root(c, e, URGE);
        if (c.everyone)
          for (Enemy& t : *c.everyone)
            if (t.kind == EnemyKind::VenusTendril && t.tag == e.tag && !t.defeated) t.step = T_STAB, t.step_s = 0;
        e.step_s = 1;
      }
      if (e.step_s == 1) {
        if (!play(e, kSpikesCharge)) sub(e, 2);
      } else if (e.step_s == 2) {
        if (e.pose == 0 && e.pose_timer == 0) flash_over(e, c);
        if (!play(e, kSpikesLaunch)) {
          // Each tendril's wait comes from a list of eight, begun at the
          // first or the fifth.
          const int first = (c.timer & 1) ? 0 : 4;
          for (int i = 0; i < TENDRILS; ++i)
            if (Enemy* t = kin(c, e, EnemyKind::VenusTendril, i)) t->mail = uint32_t(((first + i) & 7) + 1);
          sub(e, 3);
        }
      } else if (e.step_s == 3) {
        if (!play(e, kSpikesRest)) sub(e, 4);
      } else {
        tell_root(c, e, REST);
        go(e, F_REST);
      }
      if (e.mail) {  // blood drawn
        if (Enemy* root = kin(c, e, EnemyKind::VenusWeed)) root->mail = 1;
        if (!(e.palette & ALONE)) {
          e.palette = std::min(e.palette + int(e.mail), REDDEST);
          e.mail = 0;
        }
      }
      break;
    case F_DARTS:
      if (e.step_s == 0) {
        tell_root(c, e, STILL);
        e.step_s = 1;
      }
      if (e.step_s == 1) {
        if (!play(e, kDartsCharge)) sub(e, 2);
      } else if (e.step_s == 2) {
        if (e.pose == 0 && e.pose_timer == 0) flash_over(e, c);
        if (!play(e, kDartsLaunch)) e.step_s = 3;
        else if (ends_pair(e, 3)) throw_darts(e, c);
      } else {
        tell_root(c, e, REST);
        go(e, F_REST);
      }
      break;
    case F_DIE:
      if (c.everyone)
        for (Enemy& o : *c.everyone)
          if (o.tag == e.tag && (o.kind == EnemyKind::VenusTendril || o.kind == EnemyKind::VenusWeed)) o.defeated = true;
      noise(c, e, sfx::FM_EXPLODE_B);
      blast(c, e, 0, 3);
      e.gone = true;
      break;
  }
}

void update_tendril(Enemy& e, EnemyContext& c) {
  if (e.defeated && e.step < T_DIE) go(e, T_DIE);
  Enemy* flower = kin(c, e, EnemyKind::VenusFlower);
  switch (e.step) {
    case T_SETUP:
      dress(e, c, TENDRIL_ID, 8);
      e.frame = 0;
      e.step = T_DROP;
      break;
    case T_DROP:
      if (enemy_land(e, c, kFeet) & 1) go(e, T_CREEP);
      break;
    case T_CREEP: {
      if (e.step_s == 0) {  // a place of its own, farther out for the first and last
        const int n = e.params * 2 - (TENDRILS - 1);
        const int out = 0x18 + n * n;
        e.anchor = (n < 0 ? -out : out) + (c.rnd() & 0x1F) - 0xF;
        e.step_s = 1;
      }
      play(e, kSquirm);
      enemy_walk(e, c, kCreep);
      if (!flower) break;
      const int left = px(*flower) + e.anchor - px(e);
      if (std::abs(left) < 2) e.step_s = 0;
      else e.vx = left * 0x400;
      break;
    }
    case T_STAB:
      if (e.step_s == 0) {
        play(e, kSquirm);
        if (e.mail) {
          e.timer = kStabWait[size_t((e.mail - 1) & 7)];
          e.mail = 0;
          sub(e, 1);
        }
      } else {
        if (e.step_s == 1 && e.timer > 0) { --e.timer; break; }
        if (e.step_s == 1) e.step_s = 2;
        if (e.step_s == 2) {
          if (!play(e, kStab)) sub(e, 3);
          if (ends_pair(e, 10)) noise(c, e, sfx::VENUS_WEED_CHARGE_ATTACK);
        } else if (!play(e, kStabBack)) {
          go(e, T_CREEP);
        }
      }
      if ((e.hit_flags & 0x80) && flower) ++flower->mail;
      break;
    case T_DIE:
      if (e.step_s == 0) {
        e.hitbox_state = 0;
        e.timer = e.params * 8 + 8;
        e.step_s = 1;
      }
      if (--e.timer == 0) {
        blast(c, e, -0xC, 2);
        noise(c, e, sfx::EXPLODE_B);
        e.gone = true;
        return;
      }
      break;
  }
  const int n = e.frame - 0x22;
  const size_t b = n >= 0 && n < 22 ? size_t(kBoxOf[size_t(n)]) * 4 : 0;
  e.off_back = kBoxes[b];
  e.off_y = kBoxes[b + 1];
  e.half_w = kBoxes[b + 2];
  e.half_h = kBoxes[b + 3];
}

// A thorn: slow off the mark, then faster and faster. It sticks where it
// strikes: in Alucard, reddening, for 49 frames; in a wall for 32.
void update_dart(Enemy& e, EnemyContext& c) {
  enum : int { FLY = 1, IN_HIM, IN_WALL };
  constexpr int FASTEST = 0x60000;
  if (e.step == 0) {
    dress(e, c, DART_ID, 8);
    e.frame = 0x37;
    e.off_back = (icos(e.rotate) * 6) >> 12;
    e.off_y = (isin(e.rotate) * 6) >> 12;
    e.cycle = 0x8000;  // speed
    e.step = FLY;
  }
  if (e.step == FLY) {
    drift(e);
    e.vx = fx((int64_t(e.cycle) * icos(e.rotate)) >> 12);
    e.vy = fx((int64_t(e.cycle) * isin(e.rotate)) >> 12);
    e.cycle = std::min(e.cycle + e.turn, FASTEST);
    e.turn = std::min(e.turn + (e.params + 1) * 0x800, 0x10000);
    const Collider k = ground(c, px(e) + ((icos(e.rotate) * 8) >> 12), py(e) + ((isin(e.rotate) * 8) >> 12));
    if (solid(k)) {
      noise(c, e, sfx::STOMP_HARD_E);
      if (e.vy > 0) e.y += fx_from_int(k.top);
      if (e.vy < 0) e.y += fx_from_int(k.bottom);
      e.hitbox_state = 0;
      e.timer = 0x20;
      e.step = IN_WALL;
    }
    if (e.hit_flags & 0x80) {
      e.death_x = px(e) - c.player_x;
      e.death_y = py(e) - c.player_y;
      e.hitbox_state = 0;
      e.timer = 0;
      e.step = IN_HIM;
    }
  } else if (e.step == IN_HIM) {
    if (!(e.palette & ALONE)) {
      const auto* in = c.init_for(DART_ID);
      ++e.timer;
      e.palette = std::min((in ? in->at(3) : 0x20A) + e.timer, REDDEST);
    }
    if (e.timer > 0x30) e.defeated = true;
    e.x = fx_from_int(c.player_x + e.death_x);
    e.y = fx_from_int(c.player_y + e.death_y);
  } else if (--e.timer == 0) {
    e.defeated = true;
  }
  if (!e.defeated) return;
  blast(c, e, 0, 0);
  e.gone = true;
}

void update_flash(Enemy& e, EnemyContext& c) {
  const Enemy* flower = kin(c, e, EnemyKind::VenusFlower);
  const Enemy* root = kin(c, e, EnemyKind::VenusWeed);
  if (!flower || !root || (e.palette & 0xFFF) >= FLASH_LAST) { e.gone = true; return; }
  if (e.path.empty()) {
    e.path = root->path;
    e.art = root->frame;
    e.aux_x = root->x;
    e.aux_y = root->y;
  }
  e.frame = flower->frame;
  ++e.palette;
}
}  // namespace venus

}  // namespace

bool is_mine_enemy(EnemyKind k) {
  return k == EnemyKind::Gremlin || k == EnemyKind::SalemWitch || k == EnemyKind::VenusWeed;
}

void update_mine_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::Gremlin: return gremlin::update(e, c);
    case EnemyKind::GremlinGlow: return gremlin::update_glow(e, c);
    case EnemyKind::GremlinFire: return gremlin::update_fire(e, c);
    case EnemyKind::SalemWitch: return witch::update(e, c);
    case EnemyKind::SalemWitchFx: return witch::update_fx(e, c);
    case EnemyKind::SalemWitchCurse: return witch::update_curse(e, c);
    case EnemyKind::SalemWitchBolt: return witch::update_bolt(e, c);
    case EnemyKind::VenusWeed: return venus::update_root(e, c);
    case EnemyKind::VenusFlower: return venus::update_flower(e, c);
    case EnemyKind::VenusTendril: return venus::update_tendril(e, c);
    case EnemyKind::VenusDart: return venus::update_dart(e, c);
    case EnemyKind::VenusFlash: return venus::update_flash(e, c);
    default: return;
  }
}

}  // namespace rq
