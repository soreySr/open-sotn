#pragma once
// Shaded quads for effects drawn the way the original draws its polygons
// (corner colours, an optional texture, added in, half-blended or drawn
// over). Shared by the renderers that need them.
#include <cstdint>

#include "requiem/framebuffer.h"

namespace rq {

struct Corner {
  double x = 0, y = 0;  // picture px
  int u = 0, v = 0;
  int r = 0x80, g = 0x80, b = 0x80;  // 0x80: the texel as is (untextured: the colour itself)
};

// How a quad meets what is under it: drawn over, added in, or averaged
// with it (the original's half-transparent mode), or taken from it.
enum QuadBlend : int { QUAD_OVER = 0, QUAD_ADD = 1, QUAD_HALF = 2, QUAD_SUB = 3,
                       // averaged as the console does it: light over full counts as full first
                       QUAD_MIX = 4 };

// A quad (corners 0 1 / 2 3) shaded corner to corner, textured from `pic`
// or filled with its corners' colours (times `flat`, if given).
void shade_quad(Framebuffer& fb, const Framebuffer* pic, const Corner (&q)[4], int blend, uint32_t flat = 0);

}  // namespace rq
