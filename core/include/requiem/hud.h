#pragma once
// The status display (HP, MP, hearts, sub-weapon) and the "Level up" style
// announcements, drawn from your disc's pictures (import_hud.cpp).
//
// Re-implemented from the decomp (src/dra/5F60C.c DrawHud and
// DrawHudSubweapon; src/dra/7E4BC.c EntityLevelUpAnimation):
// - Fourteen pictures, each at its place beside the others: the HP orb, the
//   sub-weapon box, the MP gauge, four HP digits, four heart digits, and the
//   sub-weapon's icon (added in), its sparkle and a small corner piece. The
//   original has them right under its 20 black rows; here they go to the
//   picture's own top left corner (hud_shift), by the owner's wish.
// - The HP shown runs toward the real HP: a tenth of the gap a frame while
//   more than 10 away, else 1 a frame. A blow or a cure first leaves the
//   number standing (HudState::hold). Leading zeros are hidden; under 100
//   the digits spread out (7 px apart instead of 6).
// - The MP gauge is an 8 x 56 strip lying on its side: its first
//   mp * 50 / mp_max rows show, filling from the left.
//   Full, it glows (palette 0x162).
// - The HP digits stand out when full and turn yellow at a quarter or less;
//   the hearts flicker while there are enough for the sub-weapon.
// - With the Twin Emblem (our own), the sub-weapon in reserve shows to the right
//   of the box: the same round holder and icon again, all of it faded.
// - The sparkle runs through fourteen pictures at random moments, a few
//   times in a row.
// - An announcement is fourteen 8 px strips of its text picture, bent along
//   a wave that sweeps through them: it opens up (8 a frame) while fading
//   in, holds solid for 32 frames, then stretches away and fades out.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/sprites.h"

namespace rq {

struct Status;
struct TouchRect;

// How much of the picture's left, top and right lies under a phone's rounded
// corners or its camera, in the picture's own pixels.
struct SafeMargins {
  int left = 0, top = 0, right = 0;
  bool operator==(const SafeMargins&) const = default;
};
// `picture` is where the game's picture (SCREEN_H rows) shows and `safe` the
// part of the screen that is all there, both in the screen's pixels.
SafeMargins safe_margins(const TouchRect& picture, const TouchRect& safe);

struct HudLayout {
  struct Sprite { int x = 0, y = 0, w = 0, h = 0, palette = 0, mode = 0; };
  std::array<Sprite, 14> sprites{};
  std::array<int, 14> sparkle_palettes{};
  struct Text { int palette = 0, v = 0; };
  std::array<Text, 4> texts{};
  std::array<int, 16> angles{};
  // The mist cloud's tables (mist_cloud.h).
  std::array<int, 8> mist_order_left{}, mist_order_right{};
  std::array<int, 32> mist_size{}, mist_follow{};
  // Its colours: where they start, the mist's, the Gas Cloud's, and turning
  // back's (the game's palettes 0x10A, 0x10C, 0x10B, 0x100).
  enum { MIST_PAL_START, MIST_PAL_FORM, MIST_PAL_GAS, MIST_PAL_UNFORM };
  std::array<std::array<uint16_t, 16>, 4> mist_palettes{};
  bool mist_loaded = false;
  bool loaded = false;
};

// Reads hud.txt (import_hud.cpp). False if missing or malformed.
bool load_hud_layout(const std::string& path, HudLayout& out, std::string& error);

// Frames in hud.isprites.
namespace hud_frame {
constexpr int SPRITE = 0, HP_DIGIT = 20, HEART_DIGIT = 30, SPARKLE = 40, ICON = 60, TEXT = 80, MIST = 90;
}

// The display's distance from what it keeps clear of, and its size.
constexpr int HUD_EDGE = 2, HUD_W = 104, HUD_H = 32;
// How far to the right of the sub-weapon the one in reserve shows, and how
// much of it does (of 256).
constexpr int HUD_RESERVE = 20, HUD_RESERVE_SHOWS = 0x70;
// How far the layout's places move to put it in the picture's corner: its orb,
// the piece furthest up and left, HUD_EDGE px inside the margins.
struct HudShift { int x = 0, y = 0; };
HudShift hud_shift(const HudLayout& layout, const SafeMargins& margins);

// What changes on the display from frame to frame. Drawing only: nothing
// here affects play, so it isn't part of the game's state hash.
struct HudState {
  int display_hp = -1;  // -1: not started (shows the real HP at once)
  int held = 0;         // frames the HP shown still stands
  int sparkle = 0;      // 0: none; 1-14: the picture shown
  int sparkle_wait = 0, sparkle_runs = 0;
  uint32_t rng = 0x31415926u;
  uint32_t clock = 0;
  bool enough_hearts = false;  // for the sub-weapon he carries
  int colours = 0;             // the colour program last started for the HP
  // The colour program (palette_anims.h) for the HP digits: 1 as usual,
  // 2 full, 3 at a quarter or less.
  int hp_colours(const Status& s) const;
  // He has just been struck and lives, or was given HP: the number stands for
  // 64 frames, this one included, before it runs after the real HP. Struck
  // again meanwhile, it waits no longer (func_800FE8F0, dra/5D5BC.c).
  static constexpr int WAIT = 64, WAIT_SAVING = 16;
  void hold() { if (!held) held = WAIT - 1; }
  void hold_saving() { held = WAIT_SAVING - 1; }  // a save room fills him up
  void show_now() { display_hp = -1; held = 0; }  // the real HP, with no counting
  int rand8();
  void update(const Status& s, bool has_subweapon);
};

void draw_hud(Framebuffer& fb, const SpriteBank& bank, const HudLayout& layout, const HudState& state,
              const Status& s, int subweapon, int reserve = 0, const SafeMargins& margins = {});

// One announcement (the original's level-up text object).
struct Announcement {
  enum Kind { LEVEL_UP = 0, HEART_MAX_UP = 1, LIFE_MAX_UP = 2, GOT_ITEM = 3 };
  int kind = LEVEL_UP;
  int x = 0, y = 0;     // room px: the centre, 48 above the player when made
  int step = 0, timer = 0;
  int alpha = 0;        // 0-255 (the original's unk7E)
  int spread_y = 0x100, spread_x = 0x100, sweep = 0x40;
  bool solid = false;   // drawn opaque while held, added in otherwise
  std::array<int, 16> angles{};
  bool done = false;
  bool opens = false;   // this frame it lets go and stretches away
  void start(int kind, int room_x, int room_y, const HudLayout& layout);
  void update();
};

void draw_announcement(Framebuffer& fb, const SpriteBank& bank, const HudLayout& layout, const Announcement& a,
                       int cam_x, int cam_y);

}  // namespace rq
