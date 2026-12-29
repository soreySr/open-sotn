#pragma once
// The save rooms' coffin, following the original's save point (decomp
// src/dra/62DEC.c: func_801042C4, func_80105428, func_80104790,
// func_80105078). Our own implementation of its rules.
//
// - Waiting: a gem of 20 textured triangles floats in the middle of the room
//   (screen x 0x80, y 0x88), turning (6 a frame of 4096), swelling now and
//   then (size 0xA0-0xC0), with a heartbeat every 128 frames.
// - Standing in the middle (x 0x60-0xA0) and pressing up starts it: HP and MP
//   are filled, pausing is off, Alucard is walked to x 0x80; the gem grows,
//   spins faster, bursts outward and fades while a glowing wireframe coffin
//   (18 lines) appears around him; its 24 panels close in and settle with
//   the lid's picture, the game is saved, "data saved." shows (about 112
//   frames, or until Cross); then the coffin spins up and its panels fly
//   outward and down while the lines glow and fade. Control comes back
//   halfway through. The point stays spent until the room is entered again.
// - A loaded game starts here with the coffin open around Alucard (x 128,
//   y 164), going straight to its spin-up and launch.
//
// - The nightmare (start_nightmare): the caverns' far save room, until the
//   Succubus is beaten. The coffin looks the same but closes in the dream's
//   colours, saves nothing and shows no message: the picture fades slowly to
//   black, and Frame::dream says to go on into her stage (succubus.h).
//
// Shapes, the morph and the lid's texture coordinates are read from your
// disc (import_extras.cpp → objects/save_coffin.txt).
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace rq {

struct Player;

struct SaveCoffinData {
  std::vector<std::array<int, 3>> gem, coffin;         // corners
  std::vector<std::array<int, 3>> gem_tris, coffin_tris, edges;
  std::vector<int> morph_from, morph_to;               // 14 gem / coffin corners
  std::vector<std::array<int, 6>> uv;                  // the lid's (24 triangles)
  std::array<uint16_t, 16> palette{};
  int tex_w = 0, tex_h = 0;
  std::vector<uint8_t> texture;                        // page 0x1B, u 128-255, v 128-255
  bool loaded() const { return !gem.empty() && !coffin.empty(); }
};
bool load_save_coffin(const std::string& path, SaveCoffinData& out, std::string& error);
// A small built-in shape (a box) for when your disc's isn't there: rules and
// tests still work.
SaveCoffinData builtin_save_coffin();

// One projected triangle or line: screen positions (relative to the
// original's 256-wide screen), depth, whether it faces away, and texture
// coordinates (triangles).
struct CoffinTri {
  float x[3], y[3];
  float depth = 0;
  bool back = false;
  int u[3], v[3];
  int palette = 0x1F1;  // the shared palette it is drawn with
};

class SaveCoffin {
 public:
  enum Step : int {
    Idle = 0, WalkIn = 1, Rise = 2, Spin = 3, Burst = 4, Settle = 5, Result = 6, Open = 7, SpinUp = 8,
    Launch = 9, Fade = 10, Spent = 11, Cancel = 0x20, Darken = 0x30, Dreaming = 0x31,
  };
  static constexpr int kCentreX = 0x80, kCentreY = 0x88;    // on the original's screen
  static constexpr int kLoadX = 128, kLoadY = 164;          // where a loaded game puts Alucard
  // Palette effects (palette_anims.h): the room's coffin colours, set on
  // entering; the panels' trim fading once it settles (group 2).
  static constexpr int kRoomColours = 0x18, kSettledColours = 0x4020;
  static constexpr int kNightmareColours[2] = {0x19, 0x401E};
  // Its middle's height in the room: the original's view of a room one screen
  // high starts 4 px down (update_camera). Its foot, 50 below and a little
  // nearer than its middle, is then at 192, where every save room's floor is.
  static constexpr int kRoomY = kCentreY + 4;

  void reset() { *this = SaveCoffin{}; }
  void start_loaded();  // a game loaded in this room
  void start_spent() { reset(); step_ = Spent; }  // nothing here (any more)
  void start_nightmare();  // entering the room the dream starts in
  bool nightmare() const { return nightmare_; }
  // How dark the picture has gone on the way into the dream, 0-255.
  int darkness() const { return dark_; }
  // What the coffin wants this frame.
  struct Frame {
    bool hold_pad = false;   // the player's buttons are replaced by `pad`
    uint16_t pad = 0;
    bool fill = false;       // fill HP and MP now
    bool save = false;       // write the save now, then call saved()
    bool pause_locked = false;
    bool dream = false;      // all is black: into the nightmare now
    int palette_fx = 0;      // a palette effect to start (palette_anims.h), 0 none
  };
  Frame update(const Player& p, uint16_t pressed, uint32_t timer, std::vector<int>& sounds);
  void saved(bool ok) { result_ = ok ? 6 : 7; }

  int step() const { return step_; }
  bool active() const { return step_ != Idle && step_ != Spent; }
  // The message box: 0 none, else how far it has opened (0-16); `ok` the text.
  int box() const { return box_open_; }
  bool box_ok() const { return result_ == 6; }

  // The triangles and lines to draw this frame (screen coordinates on the
  // original's 256 x 240 screen), with their shading: `shade` 0-255 for the
  // panels (128 as the texture is), `fade` additive when below 256; lines:
  // their two ends' brightness.
  struct Picture {
    std::vector<CoffinTri> tris;
    bool tris_add = false;
    int tri_shade = 176;
    std::vector<CoffinTri> lines;  // x/y[0..1] the ends
    int line_grey[2] = {255, 255};
    bool behind = false;  // all of it behind Alucard (the floating gem)
  };
  void picture(const SaveCoffinData& d, Picture& out) const;

 private:
  void project(const SaveCoffinData& d, int mode, int size, int counter, std::vector<CoffinTri>& out) const;
  void project_lines(const SaveCoffinData& d, int size, std::vector<CoffinTri>& out) const;

  int step_ = Idle;
  int yaw_ = 0, speed_ = 8;
  int size_ = 0xA0;        // the panels' scale (the original's D_80137EE4)
  int counter_ = 0;        // the original's D_80137EEC
  int light_ = 0;          // the lines' scale (0: hidden)
  int light_grey_ = 0;     // the lines' brightness argument
  int mode_ = 0;           // 0 gem, 1 coffin, 2 flying apart, 3 morph
  bool panels_ = true;
  int result_ = 0;         // 0 not yet, 6 saved, 7 failed
  int box_open_ = 0, box_timer_ = 0;
  bool slowing_ = false;
  bool nightmare_ = false;
  int dark_ = 0;
};

}  // namespace rq
