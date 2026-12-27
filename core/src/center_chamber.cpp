// Maria's chamber in the Center, under Marble Gallery's clock room (room cen
// 1): the stone platform that lifts Alucard into it, the dark that clears as
// he arrives, and Maria waiting there. Our own implementation of the rules
// of EntityPlatform, EntityRoomDarkness and EntityMaria (sotn-decomp:
// src/st/cen/e_chamber.c, e_maria.c, US). The talk is the stage's cutscene
// script (cutscene.h), started by the game when the platform asks for it.
//
// Flags traded with the script (g_CutsceneFlags): 1 the platform has set off
// (the talk starts), 4 it has arrived (the dark clears), 8 the script hands
// over the Holy Glasses, 2 the talk is done (the platform goes back down).
//
// The platform waits level with the lower floor. Alucard within 32 px of its
// middle, and no more than 80 px above it, loses his buttons: he changes back
// to himself, lands, walks to the middle and is carried up 96 px at a pixel a
// frame, then turned to the left, to Maria. Meanwhile the bottom of the
// camera's area closes in on the chamber a pixel a frame, and opens out again
// on the way down. Once the scene has been had, the platform only stands
// there, and neither Maria nor the dark is made.
#include <algorithm>
#include <cstdlib>

#include "requiem/castle_mechanisms.h"
#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"

namespace rq {

namespace {

enum PlatformStep { WAITING = 1, CHANGING, WALKING, RISING, TALKING, GIVEN, SINKING, SETTLING, IDLE };

constexpr int kReachX = 32, kReachY = 80;       // how near he sets it off
constexpr int kLowY = 600, kHighY = 504;        // where it stops (room px)
constexpr int kStandDy = -8;                    // its standing box's middle
constexpr int kChamberBottom = 0x200, kRoomBottom = 0x300;  // the camera's area
constexpr uint32_t TALK_DONE = 2, ARRIVED = 4, HAND_OVER = 8;

int toward(int from, int to) { return from + (to > from) - (to < from); }

}  // namespace

void Mechanisms::spawn_chamber(Mechanism& m, Room& room, const CastleFlags& f) {
  switch (m.kind) {
    case Mechanism::Kind::ChamberPlatform:
      room.apply_swap("cen_shaft_open");  // the hole in the chamber's floor it fills
      m.set = 2;
      m.frame = 9;
      m.solid_w = 32;
      m.solid_h = 17;
      m.solid_dy = kStandDy;
      m.step = f.met_maria_cen ? IDLE : WAITING;
      break;
    case Mechanism::Kind::ChamberBase:
      m.set = 2;
      m.frame = 7;
      m.z = 0x81;
      break;
    case Mechanism::Kind::ChamberMaria:
      m.gone = f.met_maria_cen;
      m.set = 1;
      m.frame = 10;
      m.palette = 0x210;
      break;
    case Mechanism::Kind::ChamberDark:
      m.gone = f.met_maria_cen;
      m.shade = 255;
      m.z = 0x88;  // over the chamber, behind Alucard
      break;
    default:
      break;
  }
}

void Mechanisms::update_chamber(Mechanism& m, Player& p, int cam_y, uint32_t frame) {
  if (m.kind == Mechanism::Kind::ChamberDark) {
    if (m.step == 1 && (cutscene_flags & ARRIVED)) m.step = 2;
    if (m.step == 2 && --m.shade <= 0) m.gone = true;
    return;
  }
  if (m.kind != Mechanism::Kind::ChamberPlatform || m.step == IDLE) return;

  const int middle = fx_floor(m.x), off = fx_floor(p.x) - middle;
  if (m.step == WAITING) {
    if (std::abs(off) >= kReachX || fx_floor(m.y) + kStandDy - fx_floor(p.y) >= kReachY) return;
    m.step = CHANGING;
  } else if (m.step == SETTLING) {  // his again; only the camera is still opening out
    m.count = toward(m.count, kRoomBottom);
    chamber_bottom = m.count;
    if (m.count == kRoomBottom) m.step = IDLE;
    return;
  }

  pad = 0;
  pad_active = no_pause = hold_enemies = true;
  // Standing on it, in the middle, wherever it has got to.
  auto carry = [&] {
    p.x = m.x;
    p.y = m.y + fx_from_int(m.solid_dy - m.solid_h - sensors::FEET);
    p.vx = p.vy = 0;
  };
  switch (m.step) {
    case CHANGING: {
      const PlayerState s = p.state;
      const uint16_t back = s == PlayerState::Bat ? BTN_BAT : s == PlayerState::Mist ? BTN_MIST
                            : s == PlayerState::Wolf ? BTN_WOLF : 0;
      const bool returning =
          s == PlayerState::UnmorphBat || s == PlayerState::UnmorphMist || s == PlayerState::UnmorphWolf;
      if (back) pad = (frame & 1) ? back : 0;  // tapped, as he would
      else if (!returning && p.contact.ground) m.step = WALKING;
      break;
    }
    case WALKING:
      // He stops on or just past the middle, from whichever side he came.
      if (m.sub == 0) m.sub = off > 0 ? -1 : 1;
      if (off * m.sub < 0) {
        pad = m.sub > 0 ? BTN_RIGHT : BTN_LEFT;
        break;
      }
      carry();
      sounds.push_back(sfx::METAL_CLANG_A);
      m.count = cam_y + 0x100;
      chamber_talk = true;
      m.step = RISING;
      break;
    case RISING:
      if (fx_floor(m.y) > kHighY) {
        m.y -= FX_ONE;
      } else {
        sounds.push_back(sfx::DOOR_CLOSE_A);
        if (!p.facing_left) pad = BTN_LEFT;
        chamber_flags |= ARRIVED;
        m.step = TALKING;
      }
      carry();
      m.count = toward(m.count, kChamberBottom);
      break;
    case TALKING:
      m.count = toward(m.count, kChamberBottom);
      if (cutscene_flags & HAND_OVER) {
        chamber_gift = true;
        m.step = GIVEN;
      }
      break;
    case GIVEN:
      if (cutscene_flags & TALK_DONE) {
        sounds.push_back(sfx::METAL_CLANG_A);
        m.step = SINKING;
      }
      break;
    case SINKING:
      if (fx_floor(m.y) < kLowY) {
        m.y += FX_ONE;
        carry();
      } else {
        sounds.push_back(sfx::DOOR_CLOSE_A);
        no_pause = false;
        m.step = SETTLING;
      }
      m.count = toward(m.count, kRoomBottom);
      break;
    default:
      break;
  }
  if (m.count) chamber_bottom = m.count;
}

}  // namespace rq
