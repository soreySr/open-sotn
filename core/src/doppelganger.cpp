// The Doppelganger's fight (doppelganger.h). Behaviour from the decomp's
// boss/bo4 (doppleganger.c, unk_465F0.c, doors.c, unk_365FC.c), written in
// Requiem's own structure: his body is our Player; his mind hands it buttons.
#include "requiem/doppelganger.h"

#include <cstdlib>

#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace {

// How fast each layer of the door parts (16.16 px a frame, gained each
// frame), by pair (index 0 unused).
const GameTable<int16_t> kDoorAccel("bo4.door_accel", 6);
// STAND-IN: without your disc the layers part at this rate.
constexpr int kStandInAccel = 0x200;

int door_accel(int pair) {
  const int a = kDoorAccel[size_t(pair)];
  return a ? a : kStandInAccel;
}

// ---------------------------------------------------------------------------
// The way in and the room's own steps
// ---------------------------------------------------------------------------

namespace room_step {
enum : int {
  WAIT_NEAR = 1,   // until Alucard comes near the middle
  OPEN = 3,        // the door starts to open
  FIGHT = 4,       // until he falls
  PULL_IN = 5,     // drawn into the middle
  FADE = 6,        // until he has dissolved
  CLOSE = 7,       // the door closes again
  CLOSING = 8,
  PRIZE = 9,
  DONE = 11,
};
}  // namespace room_step

constexpr int kNear = 64;            // how near the middle Alucard must come
constexpr int kHoldFrames = 0x240;   // how long he is held as the door opens
constexpr int kWalkIn = 0x18;        // the walk in from the door
constexpr int kWalkInStop = 9;       // the blocks start once this much of it is left
constexpr int kBlockTop = 0x68;      // where the blocks start falling from
constexpr int kBlockShake = 3;       // frames a block shakes before it drops
constexpr int kDoorShake = 64;       // the first layer's shudder
constexpr int kDoorCharges = 10;     // the lightning's colour steps (every other frame)
constexpr int kPartAt = 12;          // px a layer parts before the next one starts
constexpr int kGoneAt = 64;          // and before it is gone
constexpr int kPrizeWait = 0xC0;     // the door closing before the Life Max Up

int frac_px(fx v) { return v / 0x10000; }  // toward zero, as the original's divisions

}  // namespace

int DopDoorPiece::dx() const { return (pair & 1) ? -frac_px(dist) : 0; }
int DopDoorPiece::dy() const { return (pair & 1) ? 0 : -frac_px(dist); }

void DopFight::start(int room_x, int room_y, int width) {
  const auto keep_entrance = enter_step;
  const auto keep_blocks = blocks;
  const auto keep_hold = hold;
  const auto keep_pad = pad;
  const auto keep_dir = enter_dir;
  const auto keep_timer = enter_timer;
  *this = DopFight{};
  enter_step = keep_entrance;
  blocks = keep_blocks;
  hold = keep_hold;
  pad = keep_pad;
  enter_dir = keep_dir;
  enter_timer = keep_timer;
  active = true;
  x = room_x;
  y = room_y;
  room_w = width;
  step = room_step::WAIT_NEAR;
  for (int i = 0; i < 10; ++i) {
    DopDoorPiece& p = door[size_t(i)];
    p.pair = i / 2 + 1;
    p.reverse = (i & 1) == 0;
    p.opacity = p.pair > 1 ? 0x20 : 0x80;
  }
}

// The blocks: four in each doorway, dropped one after another from the
// bottom up, left doorway first.
void DopFight::start_entrance(int player_x) {
  active = true;
  enter_step = 1;
  enter_dir = player_x < 0x80 ? BTN_RIGHT : BTN_LEFT;
  hold = kWalkIn;
  pad = enter_dir;
  for (int i = 0; i < 8; ++i) {
    DopBlock& b = blocks[size_t(i)];
    b = DopBlock{};
    const int n = i & 3;
    const bool right = i >= 4;
    b.x = right ? 0x1F0 : 0x10;
    b.y = fx_from_int(kBlockTop);
    b.target = (3 - n) * 16 + 96;
    b.dir = right ? 1 : -1;
  }
}

void DopFight::update(int player_x, uint16_t form, uint32_t frame) {
  if (!active) return;
  sounds.clear();
  record_due = prize_due = spawn_due = false;

  // --- The blocks (EntityUnkId1B) ---------------------------------------
  if (enter_step == 1 && hold < kWalkInStop) {
    pad = 0;
    hold = 4;
    blocks[0].armed = true;
    enter_step = 2;
  }
  for (size_t i = 0; i < blocks.size(); ++i) {
    DopBlock& b = blocks[i];
    switch (b.step) {
      case 0:
        if (b.armed) { b.step = 1; b.timer = 0; }
        else break;
        [[fallthrough]];
      case 1:
        pad = 0;
        hold = 4;
        if (++b.timer >= kBlockShake) { b.vy = FX(4.0); b.step = 2; }
        break;
      case 2:
        pad = 0;
        hold = kWalkIn;
        b.y += b.vy;
        b.vy += FX(0.125);
        if (fx_floor(b.y) > b.target) {
          b.y = fx_from_int(b.target);
          b.vy = 0;
          b.step = 3;
          if (i + 1 < blocks.size()) blocks[i + 1].armed = true;
          if (b.dir < 0) sounds.push_back(sfx::DOOR_CLOSE_B);
        }
        break;
      case 3:
        if (dissolved) b.step = 4;
        break;
      case 4: {
        b.slide += b.dir * FX(0.5);
        const int bx = b.x + frac_px(b.slide);
        if (bx < -32 || bx > room_w + 32) b.step = 5;
        break;
      }
      default:
        break;
    }
  }
  if (enter_step == 2 && blocks.back().step >= 3) enter_step = 3;

  // --- The room (EntityUnkId18) -----------------------------------------
  switch (step) {
    case room_step::WAIT_NEAR:
      if (std::abs(player_x - x) < kNear) {
        if (form) {
          hold = 2;
          pad = form;  // turned back first
        } else {
          hold = kHoldFrames;
          pad = 0;
          step = room_step::OPEN;
        }
      }
      break;
    case room_step::OPEN:
      door[0].armed = door[1].armed = true;
      step = room_step::FIGHT;
      break;
    case room_step::FIGHT:
      if (beaten) {
        record_due = true;
        step = room_step::PULL_IN;
      }
      break;
    case room_step::PULL_IN: {
      // Drawn toward the middle a pixel a frame, until within 8 px.
      const int ox = x - fx_floor(die_x), oy = y - fx_floor(die_y);
      const int a = iatan2(-oy, ox);
      die_x += icos(a) << 4;
      die_y -= isin(a) << 4;
      if (ox * ox + oy * oy < 64) { pulled_in = true; step = room_step::FADE; }
      break;
    }
    case room_step::FADE:
      if (dissolved) {
        music = dop::STAGE_MUSIC;
        step = room_step::CLOSE;
      }
      break;
    case room_step::CLOSE:
      close = 0;
      timer = kPrizeWait;
      step = room_step::CLOSING;
      break;
    case room_step::CLOSING:
      if (--timer == 0) step = room_step::PRIZE;
      break;
    case room_step::PRIZE:
      prize_due = true;
      sounds.push_back(sfx::BOSS_DEFEATED);
      step = room_step::DONE;
      break;
    default:
      break;
  }
  if (close >= 0 && close < 128) ++close;  // the two halves meet in 128 frames (half a px a frame)

  // --- The door (EntityUnkId17), in the original's order ----------------
  bool light_go = false, swirl_go = false;
  for (size_t i = 0; i < door.size(); ++i) {
    DopDoorPiece& p = door[i];
    // What this piece sets off: the same side's piece of the next pair,
    // after the last pair the light (and the swirl).
    auto arm_next = [&]() {
      if (i + 2 < door.size()) door[i + 2].armed = true;
      else if (i + 2 == door.size()) light_go = true;
      else swirl_go = true;
    };
    switch (p.step) {
      case 0:
        if (!p.armed) break;
        p.step = p.pair == 1 ? 1 : 2;
        p.timer = p.pair == 1 ? kDoorShake : 0;
        break;
      case 1:
        if ((frame & 0xF) == 0 && !p.reverse) sounds.push_back(sfx::STONE_MOVE_B);
        if (--p.timer == 0) p.step = 2;
        break;
      case 2:
        if ((frame & 1) == 0 && ++p.charge >= kDoorCharges) {
          p.charge = 0;
          if (!p.reverse) sounds.push_back(sfx::ELECTRICITY);
          p.step = 3;
          if (i + 1 == door.size()) light_go = true;
        }
        break;
      case 3:
      case 4: {
        const int a = door_accel(p.pair);
        p.speed += p.reverse ? -a : a;
        p.dist += p.speed;
        if (p.step == 3) {
          if ((frame & 0xF) == 0 && !p.reverse) sounds.push_back(sfx::STONE_MOVE_B);
          if (i + 2 < door.size() && door[i + 2].opacity < 0x80) ++door[i + 2].opacity;
          if (std::abs(frac_px(p.dist)) > kPartAt) {
            arm_next();
            if (i + 1 == door.size()) light_go = true;
            p.step = 4;
          }
        } else {
          if (i + 2 < door.size()) door[i + 2].opacity = std::min(0x80, door[i + 2].opacity + 2);
          p.spin += 16;
          if (std::abs(frac_px(p.dist)) > kGoneAt) p.step = 5;
        }
        break;
      }
      default:
        break;
    }
  }

  // --- The light (EntityUnkId19) ----------------------------------------
  switch (light_step) {
    case 0:
      if (light_go) { light_step = 1; light = 8; light_go = false; }
      break;
    case 1:
      if (light_go) light_step = 2;
      break;
    case 2:
      if (light < 248) {
        light += 8;
      } else {
        swirl_go = true;
        light_step = 3;
      }
      break;
    case 3:
      // He stands in the light, and it flashes white.
      present = true;
      spawn_due = true;
      flash = 248;
      swirl_go = true;
      sounds.push_back(sfx::DOPPLEGANGER_APPEAR);
      light_step = 4;
      break;
    case 4:
      if (flash > 8) flash -= 8;
      else { flash = 0; light_step = 5; }
      break;
    default:
      break;
  }

  // --- The swirl round the door (EntityUnkId1A) -------------------------
  if (swirl == 0) {
    if (swirl_go) { swirl = 1; sounds.push_back(sfx::DOPPLEGANGER_DOOR_OPEN); }
  } else if (swirl > 0) {
    ++swirl;
    if (swirl_fade || (swirl_go && swirl > 1)) swirl_fade += 4;
    if (hold == 0 && music < 0) music = dop::BOSS_MUSIC;  // the hold over: his theme
    if (swirl_fade > 512) swirl = -1;
  }
  hold_player = hold > 0;
}

void DopFight::write_solids(Room& room) const {
  if (!active) return;
  for (const DopBlock& b : blocks) {
    if (b.step != 3) continue;
    Room::Solid s;
    s.x0 = b.x - 16;
    s.x1 = b.x + 16;
    s.y0 = b.target;
    s.y1 = b.target + 16;
    s.effects = fx_bits::BLOCK;
    room.solids.push_back(s);
  }
}

uint32_t DopFight::hash() const {
  uint32_t h = uint32_t(active) | uint32_t(step) << 1 | uint32_t(enter_step) << 5 | uint32_t(light_step) << 8 |
               uint32_t(hold & 0x3FF) << 12 | uint32_t(music & 0x3FF) << 22;
  auto mix = [&](uint32_t v) { h = (h ^ v) * 0x01000193u; };
  for (const DopBlock& b : blocks) mix(uint32_t(b.step) | uint32_t(b.y) << 3);
  for (const DopDoorPiece& p : door) mix(uint32_t(p.step) | uint32_t(p.dist) << 3);
  mix(uint32_t(dying) | uint32_t(plan) << 16);
  if (present) mix(uint32_t(body.x) ^ uint32_t(body.y) * 3 ^ uint32_t(body.state) << 24);
  return h;
}

// ---------------------------------------------------------------------------
// The Doppelganger's mind (DopplegangerThinking)
// ---------------------------------------------------------------------------

namespace {

// His plans, by the original's numbers.
enum Plan : int {
  CLOSE_IN = 0,     // walk at Alucard until near, then spar
  SPAR = 1,         // face him; punch up close, throw a knife from further off; dodge his swings
  BACK_OFF = 2,     // after a backdash: wait, then a knife
  BAT_OFF = 3,      // cornered: a bat, then
  BAT_CHARGE = 4,   // the wing smash across the room, drifting up, and back again
  DUCK = 5,         // crouch, punching low when near
  HOP = 6,          // jump straight up, knives from the air
  LEAP = 7,         // jump at him, diving and punching as he comes down
  AS_MIST = 14,     // mist until Alucard's spell has passed
  AS_STONE = 15,    // turned to stone: struggle free
  GLOAT = 16,       // Alucard has fallen
  OPENING = 18,     // a backdash as he appears,
  PAUSE = 19,       // then a moment's wait
};

namespace mind {
constexpr int FAR = 80;           // further than this: close in
constexpr int CLOSE = 56;         // nearer than this: punch
constexpr int ABOVE = 32;         // Alucard this far above or below: leap at him
constexpr int LEVEL = 16;         // diving, this level with him: punch
constexpr int OVER = 16;          // a leap steers while further off than this
constexpr int CORNER_LEFT = 96, CORNER_RIGHT = 416;  // a wall behind him (room px)
constexpr int SPAR_TIME = 16, KNIFE_TIME = 112, PUNCH_GAP = 32;
constexpr int DODGE_TIME = 72, BACK_TIME = 32, BAT_TIME = 64, CHARGE_TIME = 24, MIST_TIME = 64, PAUSE_TIME = 64;
constexpr fx DIVE_SPEED = FX(2.0);
}  // namespace mind

struct Sight {
  int px = 0, py = 0;
  bool crouching = false, striking = false, threw = false, casting = false, dead = false;
  uint32_t frame = 0;
};

uint16_t toward(bool left) { return left ? BTN_LEFT : BTN_RIGHT; }

// Alucard throwing something: leap at him or duck under it, at a coin's toss.
uint16_t dodge_throw(DopFight& f, int coin, bool left) {
  if (coin & 1) {
    f.plan = LEAP;
    return uint16_t(toward(left) | BTN_JUMP);
  }
  f.plan = DUCK;
  f.plan_timer = mind::DODGE_TIME;
  return BTN_DOWN;
}

uint16_t think(DopFight& f, const Sight& s, const std::function<int()>& rnd) {
  Player& b = f.body;
  const int bx = fx_floor(b.x), by = fx_floor(b.y);
  const bool in_mist = b.state == PlayerState::Mist || b.state == PlayerState::UnmorphMist;
  const bool in_bat = b.state == PlayerState::Bat || b.state == PlayerState::UnmorphBat;
  uint16_t pad = 0;

  if (s.dead) f.plan = GLOAT;
  if (b.state == PlayerState::Hit) f.plan = CLOSE_IN;
  if (b.state == PlayerState::Stone) f.plan = AS_STONE;
  if (s.casting && f.plan != GLOAT && !in_mist) {
    pad = BTN_MIST;
    f.plan_timer = mind::MIST_TIME;
    f.plan = AS_MIST;
  }
  const bool left = bx - s.px >= 0;  // which way Alucard is
  const int gap = std::abs(bx - s.px);
  const int rise = std::abs(by - s.py);

  switch (f.plan) {
    case CLOSE_IN:
      if (b.state == PlayerState::Hit) break;
      if (s.threw) pad = dodge_throw(f, rnd(), left);
      else if (rise > mind::ABOVE) { pad = uint16_t(toward(left) | BTN_JUMP); f.plan = LEAP; }
      else if (gap > mind::FAR) pad = toward(left);
      else { f.plan_timer = mind::SPAR_TIME; f.plan = SPAR; }
      break;

    case SPAR: {
      if (b.facing_left != left) pad = toward(left);
      if (gap > mind::FAR) { f.plan = CLOSE_IN; break; }
      const bool cornered = (bx < mind::CORNER_LEFT && !b.facing_left) || (bx > mind::CORNER_RIGHT && b.facing_left);
      if (cornered) {
        f.plan_timer = mind::BAT_TIME;
        pad |= BTN_BAT;
        f.plan = BAT_OFF;
        break;
      }
      if (s.striking || (s.crouching && (rnd() & 1))) {
        const int roll = rnd() & 7;
        if (roll == 0 || roll >= 6) {
          pad |= BTN_JUMP;
          f.plan = HOP;
          f.plan_timer = mind::DODGE_TIME;
        } else if (roll == 1 || (roll == 2 && s.crouching)) {
          pad |= BTN_DOWN;
          f.plan = DUCK;
          f.plan_timer = mind::DODGE_TIME;
        } else {
          pad |= BTN_BACKDASH;
          f.plan = BACK_OFF;
          f.plan_timer = mind::BACK_TIME;
        }
      } else if (s.threw) {
        pad = dodge_throw(f, rnd(), left);
      } else if (gap < mind::CLOSE) {
        if (f.punch_wait) --f.punch_wait;
        else { pad |= BTN_ATTACK; f.punch_wait = mind::PUNCH_GAP; }
      } else if (--f.plan_timer == 0) {
        pad |= BTN_UP | BTN_ATTACK;
        f.plan_timer = mind::KNIFE_TIME;
        f.punch_wait = mind::PUNCH_GAP;
      }
      break;
    }

    case BACK_OFF:
      if (--f.plan_timer == 0) {
        pad = BTN_UP | BTN_ATTACK2;
        f.plan = CLOSE_IN;
        f.plan_timer = mind::KNIFE_TIME;
      }
      break;

    case BAT_OFF:
      if (b.state == PlayerState::Bat && b.sub != sub::BAT_ENTER) {
        pad = BTN_ATTACK;
        f.plan_timer = mind::CHARGE_TIME;
        f.plan = BAT_CHARGE;
      }
      break;

    case BAT_CHARGE:
      if (s.frame % 2 == 0) pad = BTN_UP;
      if (--f.plan_timer == 0) {
        pad = BTN_BAT;
        f.plan = CLOSE_IN;
      }
      break;

    case DUCK:
      if (--f.plan_timer == 0 || b.state != PlayerState::Crouch) {
        f.plan = CLOSE_IN;
        f.punch_wait = mind::PUNCH_GAP;
      }
      if (b.facing_left != left) pad = toward(left);
      pad |= BTN_DOWN;
      if (gap < mind::CLOSE) {
        if (f.punch_wait) --f.punch_wait;
        else { pad |= BTN_DOWN | BTN_ATTACK; f.punch_wait = mind::PUNCH_GAP; }
      }
      break;

    case HOP:
      if (b.contact.ground) { f.plan = CLOSE_IN; break; }
      pad |= BTN_JUMP;
      if (s.frame % 32 == 0) pad |= BTN_UP | BTN_ATTACK2;
      break;

    case LEAP:
      if (b.contact.ground) { f.plan = CLOSE_IN; break; }
      if (gap > mind::OVER) pad = toward(b.facing_left);
      pad |= BTN_JUMP;
      if (b.vy > 0) {
        if (b.vy > mind::DIVE_SPEED) pad |= BTN_DOWN | BTN_ATTACK | BTN_JUMP;
        if (rise < mind::LEVEL) pad |= BTN_DOWN | BTN_ATTACK;
      }
      break;

    case AS_MIST:
      if (s.frame % 8 == 0) pad = BTN_UP;
      if (!in_mist && (s.frame & 1)) pad = BTN_MIST;
      if (--f.plan_timer == 0) {
        if (in_mist) pad = BTN_MIST;
        f.plan = CLOSE_IN;
      }
      break;

    case AS_STONE:
      if (b.state != PlayerState::Stone) f.plan = CLOSE_IN;
      if ((s.frame & 0xF) == 0) pad = BTN_UP;
      break;

    case GLOAT:
      if (!s.dead) f.plan = CLOSE_IN;
      pad = BTN_UP;
      if (in_bat) pad = BTN_BAT;  // himself again
      if (in_mist) pad = BTN_MIST;
      break;

    case OPENING:
      if (b.state == PlayerState::Stand) {
        pad |= BTN_BACKDASH;
        f.plan = PAUSE;
        f.punch_wait = mind::PAUSE_TIME;
      }
      break;

    case PAUSE:
      if (--f.punch_wait == 0) f.plan = CLOSE_IN;
      break;

    default:
      break;
  }
  return pad;
}

// ---------------------------------------------------------------------------
// His entity
// ---------------------------------------------------------------------------

constexpr int kDeathPose = 64;   // TODO(verify): his falling pose (animation 0xC0 in BO4's tables)
constexpr int kDissolve = 64;    // frames he takes to dissolve
constexpr fx kKnifeSpeed = FX(8.0);
constexpr int kKnifeRise = 9;    // thrown standing, from this far up
constexpr int kKnifeFall = 64;   // frames a glancing knife falls before it's gone

// His body's box as the entity's hitbox.
void body_to_entity(const Player& b, Enemy& e) {
  e.x = b.x;
  e.y = b.y;
  e.flip = !b.facing_left;
  const Rect hb = b.hurtbox();
  if (hb.empty()) { e.half_w = e.half_h = 0; return; }
  e.half_w = hb.w / 2;
  e.half_h = hb.h / 2;
  const int bx = fx_floor(b.x), cx = hb.x + e.half_w;
  e.off_back = e.flip ? bx - cx : cx - bx;
  e.off_y = hb.y + e.half_h - fx_floor(b.y);
}

void throw_knife(DopFight& f, EnemyContext& c) {
  Enemy k;
  k.kind = EnemyKind::DopKnife;
  k.def_name.clear();
  k.x = f.body.x;
  k.y = f.body.y - (f.body.state == PlayerState::Crouch ? 0 : fx_from_int(kKnifeRise));
  k.flip = !f.body.facing_left;
  k.vx = k.flip ? kKnifeSpeed : -kKnifeSpeed;
  k.half_w = 8;
  k.half_h = 5;
  k.off_back = -4;
  k.hitbox_state = 3;
  k.hp = k.max_hp = 1;
  k.contact_damage = f.knife_attack;
  k.element = f.knife_element;
  k.flags = eflag::DESTROY_OFF;
  k.step = 1;
  k.frame = 1;
  if (c.spawned) c.spawned->push_back(k);
}

void update_knife(Enemy& e, EnemyContext& c) {
  if (e.step == 1) {
    // Eight 1-px steps a frame, glancing off the first wall in its way.
    const int ahead = e.vx > 0 ? 8 : -8;
    bool glance = e.defeated;
    for (int i = 0; i < 8 && !glance; ++i) {
      e.x += e.vx > 0 ? fx_from_int(1) : fx_from_int(-1);
      if (c.room && (classify(*c.room, fx_floor(e.x) + ahead, fx_floor(e.y)).effects & fx_bits::BLOCK)) glance = true;
    }
    if (glance) {
      e.vx = -(e.vx >> 3);
      e.vy = FX(-2.5);
      e.hitbox_state = 0;
      e.timer = kKnifeFall;
      e.step = 2;
      e.frame = 2;
      c.sfx(sfx::UI_SUBWEAPON_TINK);
      return;
    }
    if (e.hit_flags & 0x80) {  // it struck Alucard
      e.hitbox_state = 0;
      e.timer = 4;
      e.step = 3;
    }
    return;
  }
  if (--e.timer <= 0) { e.gone = true; return; }
  if (e.step == 2) {
    e.x += e.vx;
    e.y += e.vy;
    e.vy += FX(0.125);
    e.spin -= 0x80;
  }
}

void update_dying(DopFight& f, Enemy& e) {
  ++f.dying;
  if (f.dying > 1) {
    f.die_vy += FX(11.0 / 128);
    if (f.die_vy > FX(0.25)) f.die_vy = FX(1.0 / 16);
    f.die_x += f.die_vx;
    f.die_y += f.die_vy;
    if (f.die_vx > 0) f.die_vx = std::max<fx>(0, f.die_vx - FX(1.0 / 64));
    else f.die_vx = std::min<fx>(0, f.die_vx + FX(1.0 / 64));
  }
  if (f.dying > kDeathPose) {
    if (f.dissolve < kDissolve) ++f.dissolve;
    else f.dissolved = true;
  }
  e.x = f.die_x;
  e.y = f.die_y;
  e.hitbox_state = 0;
  e.reach = Rect{};
  e.frame = f.dissolved ? dop::P_NONE : f.dying > kDeathPose ? dop::P_DISSOLVING : dop::P_DYING;
  e.alpha = f.dissolve;
}

}  // namespace

void update_dop_entity(Enemy& e, EnemyContext& c) {
  if (e.kind == EnemyKind::DopKnife) { update_knife(e, c); return; }
  DopFight* fp = c.dop;
  if (!fp || !c.room) return;
  DopFight& f = *fp;
  Player& b = f.body;
  if (e.step == 0) {
    e.step = 1;
    f.hp_seen = e.hp;
    f.plan = OPENING;
  }
  if (f.dying || e.defeated) {
    if (!f.dying) {
      f.beaten = true;
      f.die_x = b.x;
      f.die_y = b.y;
      f.die_vy = FX(-3.25);
      f.die_vx = b.facing_left ? FX(1.25) : FX(-1.25);  // thrown back
      c.sfx(sfx::VO_DOP_DEATH);
    }
    update_dying(f, e);
    return;
  }

  // Struck: knocked back, harder when the blow took 10 or more.
  if (e.hit_flags >= 1 && e.hit_flags <= 3)
    b.hit(c.player_x > fx_floor(b.x), f.hp_seen - e.hp >= 10 ? 3 : 2);
  f.hp_seen = e.hp;

  Sight s;
  s.px = c.player_x;
  s.py = c.player_y;
  s.crouching = c.player_crouching;
  s.striking = c.player_striking;
  s.threw = c.player_threw;
  s.casting = c.player_casting;
  s.dead = c.player_dead;
  s.frame = c.timer;
  uint16_t pad = think(f, s, c.random);
  // Without your disc's weapon data his fists are the stand-in sword, on the
  // one attack button.
  if (!f.weapons && (pad & BTN_ATTACK2)) pad = uint16_t((pad & ~BTN_ATTACK2) | BTN_ATTACK);
  const uint16_t pressed = pad & ~f.prev_pad;
  f.prev_pad = pad;
  // Up and either attack throws a knife.
  b.throw_request = 0;
  b.throw_button = BTN_ATTACK;
  if ((pad & BTN_UP) && (pressed & (BTN_ATTACK | BTN_ATTACK2)) && f.throw_anim) {
    b.throw_request = f.throw_anim;
    b.throw_button = (pressed & BTN_ATTACK) ? BTN_ATTACK : BTN_ATTACK2;
  }
  b.swing_roll = 1;
  b.update(pad, pressed, *c.room, f.relics);
  if (b.threw) throw_knife(f, c);

  body_to_entity(b, e);
  e.hitbox_state = b.invincible_timer > 0 ? 0 : 3;
  e.frame = dop::P_BODY;
  // His fists while a punch is out; the bat's charge with the wing smash.
  e.reach = Rect{};
  if (b.state == PlayerState::Bat && b.sub == sub::BAT_SMASH) {
    e.reach = b.hurtbox();
    e.bite_damage = f.smash_attack;
  } else if (b.swing.active && b.swing.item >= 0) {
    e.reach = b.attack_box();
    e.bite_damage = b.swing.hand ? f.punch2_attack : f.punch_attack;
  }
}

}  // namespace rq
