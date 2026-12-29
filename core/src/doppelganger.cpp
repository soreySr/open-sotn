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
#include "requiem/status.h"
#include "requiem/weapons.h"

namespace rq {

namespace {

// How fast each layer of the door parts (16.16 px a frame, gained each
// frame), by pair (index 0 unused).
const GameTable<int16_t> kDoorAccel("bo4.door_accel", 6);
// How far each spins a frame once it flies off (4096 a turn), and its size.
const GameTable<int16_t> kDoorSpin("bo4.door_spin", 6);
const GameTable<int16_t> kDoorScale("bo4.door_scale", 6);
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
constexpr int kBlockStart = 0x68;    // where a block's middle hangs before it falls
constexpr int kBlockHalf = 8;        // half a block's height: it fills one row of tiles
constexpr int kDoorwayFloor = 160;   // the floor of both doorways, that the lowest block stands on
constexpr int kBlockShake = 3;       // frames a block shakes before it drops
constexpr int kDoorShake = 64;       // the first layer's shudder
constexpr int kDoorCharges = 10;     // the lightning's colour steps (every other frame)
constexpr int kPartAt = 12;          // px a layer parts before the next one starts
constexpr int kGoneAt = 64;          // and before it is gone
constexpr int kPrizeWait = 0xC0;     // the door closing before the Life Max Up

int frac_px(fx v) { return v / 0x10000; }  // toward zero, as the original's divisions

}  // namespace

// It moves the way its top points, so a spinning one flies in a curve.
int DopDoorPiece::dx() const { return (isin(turn) * frac_px(dist)) >> 12; }
int DopDoorPiece::dy() const { return (-icos(turn) * frac_px(dist)) >> 12; }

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
    p.turn = (p.pair & 1) ? -0x400 : 0;
    if (kDoorScale.loaded()) p.size = kDoorScale[size_t(p.pair)];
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
    b.y = fx_from_int(kBlockStart);
    b.target = kDoorwayFloor - kBlockHalf - n * 2 * kBlockHalf;
    b.dir = right ? 1 : -1;
  }
}

void DopFight::update(int player_x, uint16_t form, uint32_t frame) {
  if (!active) return;
  sounds.clear();
  swaps.clear();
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
          swaps.push_back("dop_shut" + std::to_string(i));
          if (i + 1 < blocks.size()) blocks[i + 1].armed = true;
          if (b.dir < 0) sounds.push_back(sfx::DOOR_CLOSE_B);
        }
        break;
      case 3:
        if (dissolved) { b.step = 4; swaps.push_back("dop_open" + std::to_string(i)); }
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
  if (close >= 0 && close < 128) {  // the two halves meet in 128 frames (half a px a frame)
    if ((frame & 0xF) == 0) sounds.push_back(sfx::STONE_MOVE_B);
    ++close;
  }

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
        ++p.flicker;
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
        ++p.flicker;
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
          p.turn += kDoorSpin[size_t(p.pair)];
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
      lit = true;
      swirl_go = true;
      sounds.push_back(sfx::DOPPLEGANGER_APPEAR);
      light_step = 4;
      break;
    case 4:
      if (flash > 8) flash -= 8;
      else { flash = 0; light_step = 5; }
      break;
    case 5:
      phase += 16;
      turning += 32;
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
    if (swirl_fade > 512) swirl = -1;
    if (hold == 0 && music < 0) {  // the hold over: his theme, and the swirl is gone
      music = dop::BOSS_MUSIC;
      swirl = -1;
    }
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
    s.y0 = b.target - kBlockHalf;
    s.y1 = b.target + kBlockHalf;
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
// His blades
// ---------------------------------------------------------------------------

namespace {
// Each blade's picture and hitbox for every pose of the swing: runs that end
// with kRunEnd, a picture in the low 9 bits and a box in the rest. And the
// boxes (middle and half size).
const GameTable<uint16_t> kSlash1Poses("bo4.slash1_poses", 78), kSlash2Poses("bo4.slash2_poses", 54);
const GameTable<std::array<int8_t, 4>> kSlash1Boxes("bo4.slash1_boxes", 25), kSlash2Boxes("bo4.slash2_boxes", 15);
constexpr uint16_t kRunEnd = 0xFFFF;

struct Blade { int anim, committed, kind; };          // Alucard's swing, the poses he can't break off in, its kind
constexpr Blade kBlades[2] = {{0x41, 13, 1}, {0xA7, 8, 2}};
constexpr int kBladeSoundPose = 4;

void add_blade(WeaponData& out, int which, const GameTable<uint16_t>& poses,
               const GameTable<std::array<int8_t, 4>>& boxes, int attack, int element) {
  const Blade& own = kBlades[which];
  WeaponData::Equip item;
  item.name = "blade";
  item.attack = attack;
  item.element = element;
  item.weapon = which;
  item.kind = own.kind;
  item.player_anim = own.anim;
  item.lock = own.committed;
  out.equips.push_back(item);
  WeaponData::Weapon blade;
  blade.present = true;
  blade.first_anim = own.anim;
  blade.sound = sfx::WEAPON_SWISH_B;
  blade.sound_pose = kBladeSoundPose;
  for (const auto& b : boxes) blade.boxes.push_back({b[0], b[1], b[2], b[3]});
  // The first run serves standing, at a ledge or not; the rest the crouching
  // and the air swings in turn.
  size_t at = 0;
  for (int variant = 1; variant < 7; ++variant)
    for (; at < poses.size(); ++at) {
      if (poses[at] == kRunEnd) { ++at; break; }
      blade.frames[variant].push_back(poses[at] & 0x1FF);
      blade.poses[variant].push_back(uint8_t(std::min(size_t(poses[at] >> 9), blade.boxes.size() - 1)));
    }
  blade.frames[0] = blade.frames[1];
  blade.poses[0] = blade.poses[1];
  out.weapons.push_back(std::move(blade));
}
}  // namespace

const WeaponData* dop_blades(const DopFight& f) {
  if (!kSlash1Poses.loaded() || !kSlash2Poses.loaded() || !kSlash1Boxes.loaded() || !kSlash2Boxes.loaded()) return nullptr;
  static WeaponData blades;
  blades = WeaponData{};
  blades.equips.emplace_back();  // the empty hand: nameless, so nothing
  add_blade(blades, 0, kSlash1Poses, kSlash1Boxes, f.blade_attack, f.blade_element);
  add_blade(blades, 1, kSlash2Poses, kSlash2Boxes, f.blade2_attack, f.blade2_element);
  return &blades;
}

// ---------------------------------------------------------------------------
// The Doppelganger's mind (DopplegangerThinking)
// ---------------------------------------------------------------------------

namespace {

// His plans, by the original's numbers.
enum Plan : int {
  CLOSE_IN = 0,     // walk at Alucard until near, then spar
  SPAR = 1,         // face him; cut up close, throw a knife from further off; dodge his swings
  BACK_OFF = 2,     // after a backdash: wait, then a knife
  BAT_OFF = 3,      // cornered: a bat, then
  BAT_CHARGE = 4,   // the wing smash across the room, drifting up, and back again
  DUCK = 5,         // crouch, cutting low when near
  HOP = 6,          // jump straight up, knives from the air
  LEAP = 7,         // jump at him, diving and cutting as he comes down
  AS_MIST = 14,     // mist until Alucard's spell has passed
  AS_STONE = 15,    // turned to stone: struggle free
  GLOAT = 16,       // Alucard has fallen
  OPENING = 18,     // a backdash as he appears,
  PAUSE = 19,       // then a moment's wait
};

namespace mind {
constexpr int FAR = 80;           // further than this: close in
constexpr int CLOSE = 56;         // nearer than this: cut
constexpr int ABOVE = 32;         // Alucard this far above or below: leap at him
constexpr int LEVEL = 16;         // diving, this level with him: cut
constexpr int OVER = 16;          // a leap steers while further off than this
constexpr int CORNER_LEFT = 96, CORNER_RIGHT = 416;  // a wall behind him (room px)
constexpr int SPAR_TIME = 16, KNIFE_TIME = 112, SWING_GAP = 32;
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
        if (f.swing_wait) --f.swing_wait;
        else { pad |= BTN_ATTACK; f.swing_wait = mind::SWING_GAP; }
      } else if (--f.plan_timer == 0) {
        pad |= BTN_UP | BTN_ATTACK;
        f.plan_timer = mind::KNIFE_TIME;
        f.swing_wait = mind::SWING_GAP;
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
        f.swing_wait = mind::SWING_GAP;
      }
      if (b.facing_left != left) pad = toward(left);
      pad |= BTN_DOWN;
      if (gap < mind::CLOSE) {
        if (f.swing_wait) --f.swing_wait;
        else { pad |= BTN_DOWN | BTN_ATTACK; f.swing_wait = mind::SWING_GAP; }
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
        f.swing_wait = mind::PAUSE_TIME;
      }
      break;

    case PAUSE:
      if (--f.swing_wait == 0) f.plan = CLOSE_IN;
      break;

    default:
      break;
  }
  return pad;
}

// ---------------------------------------------------------------------------
// His entity
// ---------------------------------------------------------------------------

constexpr Anim kFalling = Anim(0xC0);  // his falling pose
constexpr int kFallFrames = 120;       // and how long it takes, without your disc's animations
constexpr int kTipFrom = 15, kTipJolt = 22;  // the poses he starts tipping over at, and is jolted at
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

void throw_knife(DopFight& f, EnemyContext& c, int e_z) {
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
  k.z = e_z + 2;
  c.sfx(sfx::WEAPON_SWISH_C);
  if (c.spawned) c.spawned->push_back(k);
}

void update_knife(Enemy& e, EnemyContext& c) {
  if (e.step == 1) {
    ++e.timer2;  // frames in flight: how long its trail is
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
      if (c.dop) c.dop->effects.at(maker::SPARKS, 0, e.x + fx_from_int(ahead), e.y);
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

// Whether something solid is `ahead` px to his side, or above him.
bool blocked(const EnemyContext& c, int x, int y) {
  return classify(*c.room, x, y).effects & fx_bits::BLOCK;
}

// The one thing a blow counts as on him, of all its elements.
int counts_as(int element) {
  for (int e : {ELEMENT_FIRE, ELEMENT_THUNDER, ELEMENT_ICE, ELEMENT_HOLY, ELEMENT_DARK, ELEMENT_STONE, ELEMENT_CURSE})
    if (element & e) return e;
  return 0;
}

// What he and what clings to him are heard doing. As stone he moves, and
// cries out as he breaks free, in a voice of his own.
void hear(const DopFight& f, const EnemyContext& c, bool as_stone) {
  for (int id : f.effects.sounds) c.sfx(id);
  if (as_stone) c.sfx(f.body.sound == sfx::VO_ALU_PAIN_A ? sfx::VO_DOP_YELL : f.body.sound);
}

void turn_to_stone(DopFight& f, const EnemyContext& c) {
  constexpr int kTaps = 8, kUpright = 2;
  Player& b = f.body;
  b.petrify(kTaps, kUpright, false);
  b.vy = FX(-4);
  b.vx = c.player_x >= fx_floor(b.x) ? FX(-0.625) : FX(0.625);
  f.tint = f.tint_left = 0;
  c.sfx(sfx::VO_DOP_PAIN_F);
}

void start_dying(DopFight& f, Enemy& e, EnemyContext& c) {
  Player& b = f.body;
  f.beaten = true;
  f.dying = 1;
  f.die_x = b.x;
  f.die_y = b.y;
  if (b.state == PlayerState::Stone) {
    f.crumbling = true;
    c.sfx(sfx::VO_DOP_DEATH);
    b.die(Player::DeathBy::Stone, false);
    return;
  }
  f.die_vy = FX(-3.25);
  f.die_vx = b.facing_left ? FX(1.25) : FX(-1.25);  // thrown back
  c.sfx(sfx::VO_DOP_DEATH);
  f.effects.struck(b, e.struck_element, false, true);
  // Himself again, whatever he was.
  b.state = PlayerState::Hit;
  b.swing.active = false;
  b.tint = 0;
  b.anim.set(kFalling);
  f.change.stop();
  f.images.stop(4);
  f.cloud.step = MistCloud::OFF;
  f.tint = f.tint_left = 0;
  e.spin = 0;
}

// Beaten as a statue, on his own body: 80 frames of rocking, then the pieces.
void update_crumbling(DopFight& f, Enemy& e, const EnemyContext& c) {
  Player& b = f.body;
  ++f.dying;
  b.x = f.die_x;
  b.y = f.die_y;
  b.update(0, 0, *c.room, f.relics);
  f.effects.update(b, true);
  hear(f, c, true);
  f.dissolved = b.dead_and_gone();
  e.x = b.x = f.die_x;
  e.y = b.y = f.die_y;
  e.hitbox_state = 0;
  e.reach = Rect{};
  e.frame = f.dissolved ? dop::P_NONE : dop::P_DYING;
}

void update_dying(DopFight& f, Enemy& e, const EnemyContext& c) {
  if (f.crumbling) { update_crumbling(f, e, c); return; }
  AnimTimer& pose = f.body.anim;
  const bool posed = pose.data && pose.data->has(kFalling);
  if (f.dying++ > 1) {
    if (f.dissolving) {
      if (f.dissolve < kDissolve) ++f.dissolve;
      else f.dissolved = true;
    } else {
      f.die_vy += FX(11.0 / 128);
      if (f.die_vy > FX(0.25)) f.die_vy = FX(1.0 / 16);
      f.dissolving = posed ? pose.timer < 0 : f.dying > kFallFrames + 1;
    }
    if (f.die_vx > 0) f.die_vx = std::max<fx>(0, f.die_vx - FX(1.0 / 64));
    else f.die_vx = std::min<fx>(0, f.die_vx + FX(1.0 / 64));
    // He tips over backwards as he falls.
    if (pose.pose >= kTipFrom) {
      f.die_turn -= pose.pose == kTipJolt && pose.timer == 1 ? 0x106 : 6;
      f.die_turn = std::max(f.die_turn, -0x280);
    }
  }
  if (posed) pose.tick();
  if (!f.dissolved) {
    const int px = fx_floor(f.die_x), py = fx_floor(f.die_y);
    if (f.die_vx && blocked(c, px + (f.die_vx > 0 ? 8 : -8), py)) f.die_vx = 0;
    if (f.die_vy < 0 && blocked(c, px, py - 24)) f.die_vy = 0;
    if (f.die_vy > 0 && blocked(c, px, py + 24)) f.die_vy = 0;
    f.die_x += f.die_vx;
    f.die_y += f.die_vy;
  }
  e.x = f.die_x;
  e.y = f.die_y;
  Player there = f.body;
  there.x = f.die_x;
  there.y = f.die_y;
  there.effect_cues = 0;
  f.effects.update(there, true);
  hear(f, c, false);
  e.hitbox_state = 0;
  e.reach = Rect{};
  e.frame = f.dissolved ? dop::P_NONE : f.dissolving ? dop::P_DISSOLVING : dop::P_DYING;
  e.alpha = f.dissolve;
}

// The colours a blow leaves on him for a moment, by what it counts as.
void colour_hit(DopFight& f, int blow) {
  struct Look { int palette, frames; };
  Look look{0x166, 6};
  if (blow == ELEMENT_FIRE) look = {0x160, 16};
  else if (blow == ELEMENT_THUNDER) look = {0x202, 24};
  else if (blow == ELEMENT_ICE) look = {0x169, 12};
  else if (blow == ELEMENT_HOLY) look = {0x164, 8};
  else if (blow == ELEMENT_DARK) look = {0x164, 16};
  else if (blow == ELEMENT_CURSE) look = {0x165, 6};
  f.tint = look.palette;
  f.tint_left = look.frames;
}

// What he does out loud, and the ripple as he changes form.
void show_changes(DopFight& f, EnemyContext& c, PlayerState was, FrameSet set_was, int frame_was) {
  const Player& b = f.body;
  if (b.land_sound) c.sfx(b.land_sound);
  if (b.swing_sound) c.sfx(b.swing_sound);
  if (b.state != was) {
    if (b.state == PlayerState::Bat || b.state == PlayerState::Mist) c.sfx(sfx::TRANSFORM_LOW);
    if (b.state == PlayerState::Bat || b.state == PlayerState::UnmorphBat) {
      f.change.start(b.state == PlayerState::Bat ? TransformFx::BatIn : TransformFx::BatOut);
      f.change.hold(int(set_was), frame_was);
    }
  }
  f.change.update(b);
  if (f.tint_left > 0 && --f.tint_left == 0) f.tint = 0;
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
    f.effects.his_double = true;
    f.hp_seen = e.hp;
    f.plan = OPENING;
  }
  if (f.dying || e.defeated) {
    if (!f.dying) start_dying(f, e, c);
    update_dying(f, e, c);
    return;
  }

  // Struck: knocked back, harder when the blow took 10 or more.
  const bool struck = e.hit_flags >= 1 && e.hit_flags <= 3;
  const int blow = counts_as(e.struck_element);
  if (struck && b.state == PlayerState::Stone) {
    b.stone_struck = true;  // counts as a tap
  } else if (struck && blow == ELEMENT_STONE) {
    turn_to_stone(f, c);
  } else if (struck) {
    const bool hard = f.hp_seen - e.hp >= 10;
    b.hit(c.player_x > fx_floor(b.x), hard ? 3 : 2);
    const bool other = c.random() & 1;
    c.sfx(hard ? (other ? sfx::VO_DOP_PAIN_C : sfx::VO_DOP_PAIN_D) : (other ? sfx::VO_DOP_PAIN_A : sfx::VO_DOP_PAIN_B));
    if (blow == ELEMENT_FIRE) c.sfx(sfx::FM_EXPLODE_SWISHES);
    if (blow == ELEMENT_CURSE) f.cursed = 0x400;
    colour_hit(f, blow);
    f.effects.struck(b, blow & ~ELEMENT_HOLY, false, false);
    f.lights.struck(blow, false, true);
  }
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
  // Without your disc's weapon data he has the stand-in sword, on the one
  // attack button.
  if (!f.weapons && (pad & BTN_ATTACK2)) pad = uint16_t((pad & ~BTN_ATTACK2) | BTN_ATTACK);
  const uint16_t pressed = pad & ~f.prev_pad;
  const bool buttons = pad != f.prev_pad;
  f.prev_pad = pad;
  // Up and either attack throws a knife.
  b.throw_request = 0;
  b.throw_button = BTN_ATTACK;
  if ((pad & BTN_UP) && (pressed & (BTN_ATTACK | BTN_ATTACK2)) && f.throw_anim) {
    b.throw_request = f.throw_anim;
    b.throw_button = (pressed & BTN_ATTACK) ? BTN_ATTACK : BTN_ATTACK2;
  }
  b.swing_roll = 1;
  const PlayerState was = b.state;
  const FrameSet set_was = frame_set_of(b.anim.anim);
  const int frame_was = b.anim.frame();
  b.update(pad, pressed, *c.room, f.relics);
  show_changes(f, c, was, set_was, frame_was);
  if (was != PlayerState::Mist && was != PlayerState::UnmorphMist) f.frame_before = set_was == FrameSet::Alucard ? frame_was : -1;
  f.images.update(b, buttons, leaves_after_images(b));
  f.effects.update(b);
  hear(f, c, was == PlayerState::Stone);
  if (b.stone_thud && c.shake) *c.shake = true;
  if (f.cursed > 0) --f.cursed;
  HeroLights::Causes why;
  why.curse = f.cursed;
  f.lights.update(b, why);
  if (b.threw) throw_knife(f, c, e.z);

  body_to_entity(b, e);
  e.hitbox_state = b.invincible_timer > 0 ? 0 : 3;
  e.frame = dop::P_BODY;
  // His blade while a swing is out; the bat's charge with the wing smash.
  e.reach = Rect{};
  if (b.state == PlayerState::Bat && b.sub == sub::BAT_SMASH) {
    e.reach = b.hurtbox();
    e.bite_damage = f.smash_attack;
    e.bite_element = f.smash_element;
  } else if (b.swing.active && b.swing.item >= 0) {
    e.reach = b.attack_box();
    e.bite_damage = b.swing.hand ? f.blade2_attack : f.blade_attack;
    e.bite_element = b.swing.hand ? f.blade2_element : f.blade_element;
  }
}

}  // namespace rq
