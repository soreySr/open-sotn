#pragma once
// Scenery objects the original places in rooms (Room::objects) that the
// engine brings to life: for now, candles. Their pictures come from your
// disc (import_sprites.cpp writes content/objects/dra<N>.sprites);
// without them a candle is drawn as a small stand-in flame.
#include <cstdint>
#include <functional>
#include <array>
#include <string>
#include <vector>
#include "requiem/combat.h"

namespace rq {

// An animation set's frames, each a few rectangles placed relative to the
// object (facing right). Pixel alpha as in tiles: 0 see-through, 0x7F has
// the blend bit, 0xFF solid.
struct ObjectSprites {
  struct Part { int x = 0, y = 0, w = 0, h = 0; std::vector<uint32_t> pixels; };
  std::vector<std::vector<Part>> frames;
};
bool load_object_sprites(const std::string& path, ObjectSprites& out, std::string& error);

// A stage's own animation set (the original's 0x8001: the Castle Entrance's
// bushes, trees and castle wall), written by import_sprites.cpp
// as <stage>_ovl1.sprites (each part in its own palette) and
// <stage>_ovl1_pXX.sprites (every part in palette XX, for objects that draw
// everything in one palette) and ..._t1.sprites (texture areas moved on by
// one, for objects with the original's unk5A = 1), in content/objects/.
struct StageSprites {
  struct Set { int palette = 0, shift = 0; ObjectSprites sprites; };
  std::vector<Set> sets;
  // The set drawn with that palette override (0: the parts' own palettes)
  // and texture shift.
  const ObjectSprites* find(int palette, int shift = 0) const {
    for (const Set& s : sets)
      if (s.palette == palette && s.shift == shift) return &s.sprites;
    return nullptr;
  }
};
// Which variant a file name (<prefix>[_pXX][_tN].sprites) holds; false if
// it isn't one of the set's files.
bool parse_stage_sprite_name(const std::string& name, const std::string& prefix, int& palette, int& shift);

// Whole 256x256 texture pages of a stage, each decoded with one palette (and
// again as lit by lightning, for palettes lightning swaps). Scenery that the
// original draws as textured quads (the background bushes and trees) cuts
// its pictures from these. Written by import_rooms.cpp as
// <stage>.pages beside the rooms.
struct ScenePages {
  struct Page { int page = 0, clut = 0; bool lit = false; std::vector<uint32_t> pixels; };
  std::vector<Page> pages;
  // The page with that palette; the unlit one if there's no lit version.
  const Page* find(int page, int clut, bool lit) const {
    const Page* plain = nullptr;
    for (const Page& p : pages) {
      if (p.page != page || p.clut != clut) continue;
      if (p.lit == lit) return &p;
      if (!p.lit) plain = &p;
    }
    return plain;
  }
};
bool load_scene_pages(const std::string& path, ScenePages& out, std::string& error);

// A breakable candle, following the original's breakable object: it loops
// its flicker (frame 1 for 4 frames, frame 2 for 4) from the shared
// animation set 3, is drawn just behind the player with its glow added in at
// a quarter, and breaks when the player's swing or a fireball touches it.
// Its hitbox is 8 px above and below its centre, as in the original.
// STAND-IN: the hitbox's half-width (4 px), the puff it leaves and the lack
// of an item drop are ours until the explosion and drop objects are done.
//
// A shutting window (the Castle Entrance hallway's shutters), following the
// original: two panels, hinged at either side of the window and turned in
// perspective, swing open by 8 per frame to 0x300 (of a 0x1000 turn), then
// slam shut, speeding up by 4 per frame, rest 32 frames and swing again,
// for as long as they're alive. Drawn just in front of the bushes.
struct Prop {
  // Candle: breakable type 0 (DRA's candles). Breakable: another type from
  // the stage's breakable table (import_stage_data.cpp), animated from
  // it and drawn from the stage's animation set (the laboratory's lamps).
  enum class Kind : uint8_t { Candle, ShuttingWindow, Breakable };
  Kind kind = Kind::Candle;
  int object = -1;        // index in the room's object list
  int x = 0, y = 0;       // room px
  int step = 0, timer = 0;
  int frame = 1;          // in the animation set
  bool broken = false;
  int puff = 0;           // frames of the break puff left
  uint32_t last_swing = 0;
  int angle = 0, speed = 0;  // shutting window: how far open (0x1000 a turn), slam speed
  uint32_t slams = 0;
  // Breakable: its animation ([frames, picture] pairs), animation set
  // (0x8000 | n: the stage's set n), palette, blend mode and hitbox height.
  std::vector<std::array<int, 2>> anim;
  int set = 0, palette = 0, blend = 0, hitbox_h = 8;
  // The laboratory's wall torches (NZ0 type 2) glow behind the flame: a
  // 48 x 32 picture at (x - 23, y - 23), its palette 0x21B and 0x21C in
  // turn every 2 frames (decomp: st/nz0/e_breakable.c). `ticks` counts frames.
  bool glow = false;
  uint32_t ticks = 0;
  int explosion = 0, explosion_dy = 0;  // the explosion kind it breaks with, and how far below it
  int hitbox_dy = 0;   // its hitbox's middle below its spot
  int hitbox_up = 0;   // and how much higher than the original's it reaches (standing_reach)
  int remains = 0;     // the picture left once broken (0: none)
  // The prize (index in the stage's PrizeDrops) it always drops (-1: the
  // one its parameters name; -2: none). It comes back whole when the room is
  // entered again, and gives the prize until it has been picked up.
  int drop = -2;
  // A lamp drawn with it (the Long Library's): its own animation and set,
  // blended; once the breakable is gone it shows `lamp_remains` (-1: it
  // plays on, as a candle table's glow).
  std::vector<std::array<int, 2>> lamp_anim;
  int lamp_set = 0, lamp_palette = 0, lamp_blend = 0, lamp_remains = 0, lamp_opacity = -1;
  int lamp_frame = 0, lamp_step = 0, lamp_timer = 0;

  // Struck like any other but never drawn: a hidden spot, or one whose
  // picture is another object's (the torches of Olrox's Quarters).
  bool unseen() const { return kind == Kind::Breakable && !(set & 0x8000); }
  bool breakable() const { return kind == Kind::Candle || kind == Kind::Breakable; }
  Rect hitbox() const {
    if (broken || !breakable()) return Rect{};
    return kind == Kind::Candle ? Rect{x - 4, y - 8, 8, 16} : Rect{x - 4, y + hitbox_dy - hitbox_h - hitbox_up, 8, 2 * hitbox_h + hitbox_up};
  }
  void update();
  void smash() { if (!broken) { broken = true; puff = 16; } }
};

struct Room;
// THE OWNER'S OWN RULE (Dec 30 2026), not the original's: the tall vases (an
// "urn" or a "jug") and the busts (the Long Library's and the Castle Keep's)
// are struck by him standing, in every area. In the original a standing swing
// passes over them. How many px higher than the original's such a breakable's
// hitbox is to reach; 0 for any other, and where the original's is high enough.
// Don't take it out to match the original.
int standing_reach(const Room& room, const Prop& p, const std::string& what);

// The area name banner (room object "stage_name_popup"), following the
// original's US EntityStageNamePopup (sotn-decomp: src/st/e_stage_name_us.h,
// stage_name_dissolver.h): after 32 frames a box grows from the middle of
// the screen's lower part (4 px a frame up and down, 8 sideways, to
// 12..244 x 155..199); the name's outline brightens 3 a frame, then fades 2
// a frame while its fill comes in; once full the stage's flag is set (shown
// once); it holds 64 frames, one layer fades, then the name breaks into its
// 80 rows, which wait in turn and drift away sideways fading, for 112
// frames; then the box shrinks 2 px a frame each way until gone. Positions
// are on the original's 256 px screen.
struct StageNameBanner {
  enum Step : uint8_t { Off, Wait, Expand, Outline, Fill, Hold, FadeOut, Dissolve, Shrink };
  Step step = Off;
  int timer = 0;
  int outline = 0, fill = 0, fill2 = 0;  // brightness 0..128 of the outline and the two fill layers
  int x0 = 128, x1 = 128, y0 = 177, y1 = 177;  // the box
  // One row of the name while it breaks up: 40 rows a half, left half first.
  struct Strip {
    uint8_t count = 0;   // the original's p1: counts to 0 down (upper rows) or up (lower rows)
    uint8_t state = 0;   // 0 waiting, 1 drifting right, 2 drifting left
    uint8_t speed = 0;   // p2: up to 20, the drift a frame is speed / 5
    int dx = 0, bright = 128;
  };
  std::array<Strip, 80> strips{};
  static constexpr int kLeft = 12, kRight = 244, kTop = 155, kBottom = 199, kTextY = 157, kMiddle = 128;
  void start() { *this = StageNameBanner{}; step = Wait; timer = 32; }
  bool active() const { return step != Off; }
  // One frame; true on the frame the name is fully shown (set the flag then).
  bool update(const std::function<int()>& random);
};

// A room's foreground piece (room object "room_foreground"), following the
// original's EntityRoomForeground (sotn-decomp: src/st/e_room_fg.h): one
// frame of a shared animation set (DRA's 6 or 12, import_sprites.cpp),
// fixed in the room at its object's spot, in front of the player or behind
// him by its priority, drawn see-through (pixels with the blend bit mixed).
// The parameter picks the kind from the original's table (US: six kinds;
// above 4 the picture is turned half round). Their pictures come from
// DRA.BIN's graphics lists 3 (set 12) and 4 (set 6), which the game loads
// into video memory (import_sprites.cpp). A picture's first part is on top:
// the save rooms' ornament and the arch it hangs from are parts of one.
struct RoomForeground {
  int object = -1;
  int x = 0, y = 0;    // room px
  int set = 6;         // DRA animation set
  int frame = 1;
  int z = 0x1EC;       // draw priority (kPlayerZ and above: in front of the player)
  bool turned = false; // drawn turned half round
  int slot = -1;       // its object's: of two pieces at one priority the lower slot is on top
};
// The piece for a "room_foreground" object (false: a parameter beyond the table).
bool make_room_foreground(int object, int x, int y, int params, RoomForeground& out);

// A prop for one of the room's objects, if the engine knows that kind.
bool make_prop(const Room& room, int object, Prop& out);

}  // namespace rq
