#pragma once
// A list of things to draw for one frame: pictures, stretched pieces of a
// texture page, lines and flat boxes. What Alucard throws and casts
// (hand_shots.h) is made of these rather than of one picture each, so its
// code fills this list every update and the renderer draws it
// (render_fx.cpp). Positions are room px, or screen px with `screen`.
//
// Colours follow the console: a texture's colour times c / 128, so 128
// leaves it as it is. Without the picture (no disc content) each piece shows
// as a plain shape of the same size.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "requiem/sprites.h"

namespace rq {

struct FxColour {
  int r = 128, g = 128, b = 128;
};
constexpr FxColour grey(int v) { return {v, v, v}; }

struct FxPrim {
  enum class Kind : uint8_t { Sprite, Quad, Line };
  Kind kind = Kind::Sprite;
  int layer = 1;            // -1 behind Alucard, 1 in front of him, 2 over the whole scene
  bool screen = false;      // in px of the original's 256 px screen instead of the room's
  std::string set;          // which sprite set (empty: flat colours only)
  int frame = 0;
  SpriteDraw draw;          // sprites: how
  int x[4] = {}, y[4] = {}; // sprites: [0]; lines: two ends; quads: top left, top right, bottom left, bottom right
  int u[4] = {}, v[4] = {};
  FxColour c[4];
  int palette = 0, blend = 0;
  int w = 8, h = 8;         // the plain shape's size when the picture is missing (sprites)
};

class FxList {
 public:
  std::vector<FxPrim> prims;
  void clear() { prims.clear(); }

  FxPrim& sprite(const std::string& set, int frame, int x, int y, const SpriteDraw& d, int layer = 1);
  // A piece (u, v, w, h) of a page stretched between four corners.
  struct Page { const char* set; int frame; int u, v, w, h; int palette; };
  FxPrim& quad(const Page& p, const int (&x)[4], const int (&y)[4], FxColour c, int blend, int layer = 1);
  // The same about a centre, `half_w` x `half_h`, turned by `angle` (4096 a turn, anticlockwise).
  FxPrim& patch(const Page& p, int cx, int cy, int half_w, int half_h, int angle, FxColour c, int blend, int layer = 1);
  // Flat colours, one per corner.
  FxPrim& shade(const int (&x)[4], const int (&y)[4], const FxColour (&c)[4], int blend, int layer = 1);
  FxPrim& box(int x, int y, int w, int h, FxColour c, int blend, int layer = 1);
  FxPrim& line(int x0, int y0, int x1, int y1, FxColour from, FxColour to, int blend, int layer = 1);
};

}  // namespace rq
