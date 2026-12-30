#include "requiem/font.h"

#include <cstdint>

namespace rq {
namespace {

// Each glyph is 5 rows of 3 bits, most significant bit = leftmost pixel.
struct Glyph { char c; uint8_t rows[5]; };

constexpr Glyph kGlyphs[] = {
  {'0', {7,5,5,5,7}}, {'1', {2,6,2,2,7}}, {'2', {7,1,7,4,7}}, {'3', {7,1,7,1,7}},
  {'4', {5,5,7,1,1}}, {'5', {7,4,7,1,7}}, {'6', {7,4,7,5,7}}, {'7', {7,1,1,1,1}},
  {'8', {7,5,7,5,7}}, {'9', {7,5,7,1,7}},
  {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}}, {'C', {3,4,4,4,3}}, {'D', {6,5,5,5,6}},
  {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}}, {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}},
  {'I', {7,2,2,2,7}}, {'J', {1,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
  {'M', {5,7,7,5,5}}, {'N', {6,5,5,5,5}}, {'O', {2,5,5,5,2}}, {'P', {6,5,6,4,4}},
  {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}}, {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}},
  {'U', {5,5,5,5,7}}, {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
  {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
  {':', {0,2,0,2,0}}, {'.', {0,0,0,0,2}}, {'-', {0,0,7,0,0}}, {'/', {1,1,2,4,4}},
  {'+', {0,2,7,2,0}}, {'#', {5,7,5,7,5}}, {'(', {1,2,2,2,1}}, {')', {4,2,2,2,4}},
  {'?', {7,1,2,0,2}},
};

const Glyph* find_glyph(char c) {
  if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
  for (const Glyph& g : kGlyphs)
    if (g.c == c) return &g;
  return nullptr;
}

}  // namespace

void draw_text(Framebuffer& fb, int x, int y, std::string_view text, uint32_t color, int scale) {
  int cx = x;
  for (char ch : text) {
    if (ch == '\n') { cx = x; y += 6 * scale; continue; }
    if (const Glyph* g = find_glyph(ch)) {
      for (int row = 0; row < 5; ++row)
        for (int col = 0; col < 3; ++col)
          if (g->rows[row] & (4 >> col))
            fb.fill_rect(cx + col * scale, y + row * scale, scale, scale, color);
    }
    cx += 4 * scale;
  }
}

void draw_text_shadowed(Framebuffer& fb, int x, int y, std::string_view text, uint32_t color, int scale) {
  draw_text(fb, x + scale, y + scale, text, rgb(0, 0, 0), scale);
  draw_text(fb, x, y, text, color, scale);
}

int text_width(std::string_view text, int scale) { return int(text.size()) * 4 * scale; }

}  // namespace rq
