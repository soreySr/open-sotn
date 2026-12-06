#include "requiem/twin_boss.h"
#include "requiem/collision.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"

namespace rq {

uint32_t TwinLink::hash() const {
  uint32_t h = flags * 0x9E3779B1u;
  auto mix = [&](uint32_t v) { h = (h ^ v) * 0x01000193u; };
  mix(uint32_t(ground_x)); mix(uint32_t(ground_y)); mix(uint32_t(ground_pose));
  mix(uint32_t(ground_flip) | uint32_t(ground_catchable) << 1 | uint32_t(ground_disarmed) << 2 |
      uint32_t(ground_alive) << 3 | uint32_t(lifting) << 4 | uint32_t(carrying) << 5);
  mix(uint32_t(carry_x)); mix(uint32_t(carry_y)); mix(uint32_t(meeting));
  return h;
}

void TwinBossFight::start(int room_width) {
  *this = TwinBossFight{};
  active = true;
  // Four blocks in each wall's doorway; the right wall has a second doorway
  // lower down. They start just outside the room and slide 16 px in.
  static constexpr int kLeft[] = {104, 120, 136, 152};
  static constexpr int kRight[] = {104, 120, 136, 152, 360, 376, 392, 408};
  for (int y : kLeft) blocks.push_back(TwinBlock{fx_from_int(-8), y, 1});
  for (int y : kRight) blocks.push_back(TwinBlock{fx_from_int(room_width + 8), y, -1});
}

void TwinBossFight::start_meeting(const TwinArena& arena) {
  *this = TwinBossFight{};
  active = true;
  link.meeting = true;
  link.arena = arena;
}

void TwinBossFight::update(int player_x, uint32_t frame) {
  sounds.clear();
  prize_due = false;
  if (!active || link.meeting) return;  // the first meeting needs no manager
  const TwinArena& a = link.arena;
  switch (step) {
    case 0:  // waiting: the player steps in and the room shuts
      if (player_x > a.close_min_x && player_x < a.close_max_x) {
        link.flags |= twin::DOORS_CLOSED;
        music = 0;
        step = 1;
      }
      break;
    case 1:  // shut: far enough in (or a boss struck) and the fight begins
      if (player_x > a.begin_min_x && player_x < a.begin_max_x) link.flags |= twin::FIGHT_BEGIN;
      if (link.flags & twin::FIGHT_BEGIN) { step = 2; timer = 8; }
      break;
    case 2:  // a moment's silence, then the boss theme
      if (--timer <= 0) { music = twin::BOSS_MUSIC; step = 3; }
      break;
    case 3:
      if ((link.flags & twin::GROUND_DEAD) && (link.flags & twin::FLYER_DEAD)) {
        music = 0;
        link.flags |= twin::DOORS_OPEN;
        prize_due = true;
        won = true;
        timer = 60;
        step = 4;
      }
      break;
    case 4:  // the theme stops; then the stage's own music returns
      if (--timer <= 0) { music = -1; step = 5; }
      break;
    default:
      break;
  }
  for (TwinBlock& b : blocks) {
    switch (b.step) {
      case 0:
        if (link.flags & twin::DOORS_CLOSED) { b.step = 1; b.timer = 16; }
        break;
      case 1:
        b.x += fx_from_int(b.dir);
        if (!(frame & 3)) sounds.push_back(sfx::STONE_MOVE_B);
        if (--b.timer <= 0) b.step = 2;
        break;
      case 2:
        if (link.flags & twin::DOORS_OPEN) { b.step = 3; b.timer = 16; }
        break;
      case 3:
        b.x -= fx_from_int(b.dir);
        if (!(frame & 3)) sounds.push_back(sfx::STONE_MOVE_B);
        if (--b.timer <= 0) b.step = 4;
        break;
      default:
        break;
    }
  }
}

void TwinBossFight::write_solids(Room& room) const {
  if (!active) return;
  for (const TwinBlock& b : blocks) {
    if (b.step == 0 || b.step == 4) continue;
    Room::Solid s;
    s.x0 = fx_floor(b.x) - b.half;
    s.x1 = fx_floor(b.x) + b.half;
    s.y0 = b.y - b.half;
    s.y1 = b.y + b.half;
    s.effects = fx_bits::BLOCK;
    room.solids.push_back(s);
  }
}

uint32_t TwinBossFight::hash() const {
  uint32_t h = uint32_t(active) | uint32_t(step) << 1 | uint32_t(timer & 0xFF) << 8 | uint32_t(music & 0xFFF) << 16;
  for (const TwinBlock& b : blocks) h = (h ^ uint32_t(b.x) ^ uint32_t(b.step) << 28) * 0x01000193u;
  return h ^ link.hash();
}

}  // namespace rq
