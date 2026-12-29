#pragma once
#include <cstdint>
#include <vector>

namespace rq {

// The original's play screen (DISP_STAGE_W x DISP_STAGE_H). Game rules that
// the original ties to its screen (spawn windows, the camera's lead, scripted
// scenes, positional sound) keep using ORIGINAL_SCREEN_W, so they behave 1:1
// whatever the picture's shape.
constexpr int ORIGINAL_SCREEN_W = 256;
constexpr int SCREEN_H = 240;
// The rows of it the original draws while playing: its drawing area leaves
// out the first 20 and the last 13 (decomp: dra/42398.c, func_800E34DC, 207
// rows from the 20th). Here they show the room too, but for what the original
// never shows of it: that is black (room_edges.h). The talks and the message
// boxes all lie inside; the HUD stands at the picture's own top (hud.h). Scenery that stays with the screen was made
// for the rows between; what draws it carries it on to the picture's edges.
constexpr int PLAY_TOP = 20, PLAY_BOTTOM = 227;

// The picture itself is SCREEN_H tall and as wide as its aspect ratio asks
// (square pixels), never narrower than the original's 256. The default is
// 16:9; platforms can pick another at any time (Game::set_aspect).
struct Aspect {
  int num = 16, den = 9;
};
constexpr Aspect DEFAULT_ASPECT{16, 9};
constexpr int MIN_VIEW_W = ORIGINAL_SCREEN_W, MAX_VIEW_W = 1024;
// The width for an aspect ratio at SCREEN_H, rounded to the nearest even
// number (426 for 16:9, 320 for 4:3, 384 for 16:10, 560 for 21:9).
constexpr int view_width_for(Aspect a) {
  if (a.num <= 0 || a.den <= 0) return ORIGINAL_SCREEN_W;
  const int w = (SCREEN_H * a.num + a.den) / (2 * a.den) * 2;  // nearest even: the extra splits evenly
  return w < MIN_VIEW_W ? MIN_VIEW_W : w > MAX_VIEW_W ? MAX_VIEW_W : w;
}

// Pixels are packed 0xAARRGGBB (SDL_PIXELFORMAT_ARGB8888).
constexpr uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return 0xFF000000u | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
}
constexpr uint8_t red(uint32_t c)   { return uint8_t(c >> 16); }
constexpr uint8_t green(uint32_t c) { return uint8_t(c >> 8); }
constexpr uint8_t blue(uint32_t c)  { return uint8_t(c); }

class Framebuffer {
 public:
  explicit Framebuffer(int w = view_width_for(DEFAULT_ASPECT), int h = SCREEN_H);
  // Changes the size (contents are cleared to black).
  void resize(int w, int h);

  int width() const { return w_; }
  int height() const { return h_; }
  const uint32_t* data() const { return px_.data(); }
  uint32_t* data() { return px_.data(); }
  int pitch_bytes() const { return w_ * 4; }

  void clear(uint32_t c);
  void put(int x, int y, uint32_t c) {
    if (x >= 0 && y >= 0 && x < w_ && y < h_) px_[size_t(y) * w_ + x] = c;
  }
  uint32_t get(int x, int y) const {
    return (x >= 0 && y >= 0 && x < w_ && y < h_) ? px_[size_t(y) * w_ + x] : 0;
  }
  void fill_rect(int x, int y, int w, int h, uint32_t c);
  // Copy another framebuffer in at (dx, dy), clipped.
  void blit(const Framebuffer& src, int dx, int dy);

 private:
  int w_, h_;
  std::vector<uint32_t> px_;
};

}  // namespace rq
