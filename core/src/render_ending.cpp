// Drawing the endings after Richter's death (ending.h): the cliff across the
// lake, the credits, and the film before them.
#include <algorithm>

#include "render.h"
#include "requiem/ending.h"
#include "requiem/font.h"
#include "requiem/standin.h"
#include "requiem/trig.h"

namespace rq {

namespace {

constexpr int kSceneFoot = 224;               // the backdrop's rows
constexpr int kWaterX = 64, kWaterY = 162;    // where the lake glitters
constexpr int kLetterPalette = 0x1A1;

uint32_t dimmed(uint32_t c, int by) {
  const auto less = [by](int v) { return uint8_t(std::max(0, v - by)); };
  return rgb(less(red(c)), less(green(c)), less(blue(c)));
}

void darken(Framebuffer& fb, int by) {
  if (by <= 0) return;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) fb.put(x, y, dimmed(fb.get(x, y), by));
}

const SpriteSet::Part* scenery(const SpriteBank* bank, int frame) {
  const SpriteSet* s = bank ? bank->find("sel_scene") : nullptr;
  return s && s->has_frame(frame) ? &s->frames[size_t(frame)][0] : nullptr;
}

uint16_t colour(const PaletteTable& pals, int palette, uint8_t ix) {
  const auto* p = pals.find(palette + (ix >> 4));
  return p ? (*p)[ix & 15] : uint16_t(0);
}

// The backdrop, and the water's 24 rows swaying 2 px to either side, each a
// sixteenth of a turn after the one above; a quarter of their light is added.
void draw_lake(Framebuffer& fb, const SpriteBank* bank, int ripple, int ox) {
  if (const auto* back = scenery(bank, 1)) {
    for (int y = 0; y < back->h; ++y)
      for (int x = 0; x < back->w; ++x)
        if (const uint16_t c = colour(bank->palettes, 0, back->index[size_t(y * back->w + x)])) fb.put(ox + x, y, psx_rgb(c));
  } else {
    fb.fill_rect(ox, 0, 256, 160, rgb(60, 36, 60));
    fb.fill_rect(ox, 160, 256, kSceneFoot - 160, rgb(24, 28, 56));
    draw_standin(fb, ox + 100, 70, 90, 88, Standin::Platform, "CASTLE");
  }
  const auto* water = scenery(bank, 2);
  if (!water) return;
  for (int y = 0; y < water->h; ++y) {
    const int left = ox + kWaterX + isin((ripple + 0x100 * y) & 0xFFF) / 0x800;
    for (int x = 0; x < water->w; ++x) {
      const uint16_t c = colour(bank->palettes, water->palette, water->index[size_t(y * water->w + x)]);
      if (!c) continue;
      const uint32_t p = psx_rgb(c), under = fb.get(left + x, kWaterY + y);
      const auto lit = [](int a, int b) { return uint8_t(std::min(255, a + b / 4)); };
      fb.put(left + x, kWaterY + y,
             (c & 0x8000) ? rgb(lit(red(under), red(p)), lit(green(under), green(p)), lit(blue(under), blue(p))) : p);
    }
  }
}

void draw_cliff(Framebuffer& fb, const Ending& e, const SpriteBank* bank, const PlayerAnimData* his, int ox) {
  draw_lake(fb, bank, e.ripple, ox);
  const int slide = ox + e.slide_px();
  const auto set = [&](int n) { return bank ? bank->find("sel_ovl" + std::to_string(n)) : nullptr; };
  if (const SpriteSet* rock = set(Ending::kRockSet)) {
    SpriteDraw d;
    d.palette = Ending::kRockPalette;
    draw_sprite(fb, bank->palettes, *rock, 1, slide + Ending::kRockX, Ending::kRockY, d);
  } else {
    draw_standin(fb, slide, 184, 180, 40, Standin::Platform, "CLIFF");
  }
  if (e.alucard.here) {
    Player him;
    him.anim.data = his;
    him.held_picture = e.alucard.frame;
    him.facing_left = e.alucard.flip;
    draw_hero(fb, him, slide + fx_floor(e.alucard.x), e.alucard.y);
  }
  if (e.maria.here) {
    const int x = slide + fx_floor(e.maria.x);
    if (const SpriteSet* her = set(e.maria.set)) {
      SpriteDraw d;
      d.palette = Ending::kMariaPalette;
      d.flip = e.maria.flip;
      draw_sprite(fb, bank->palettes, *her, e.maria.frame, x, e.maria.y, d);
    } else {
      draw_standin(fb, x - 8, e.maria.y - 16, 16, 40, Standin::Npc, "NPC");
    }
  }
  // Nothing beside the original's picture.
  fb.fill_rect(0, 0, ox, fb.height(), rgb(0, 0, 0));
  fb.fill_rect(ox + 256, 0, fb.width() - ox - 256, fb.height(), rgb(0, 0, 0));
  darken(fb, e.dark);
  if (e.data()) draw_dialogue(fb, e.talk, *e.data(), bank, "sel", ox);
}

// Each letter in a cell 12 px wide, the menu font's in the middle of it.
void draw_credits(Framebuffer& fb, const Ending& e, const SpriteBank* bank, int ox) {
  const CreditsText* text = e.roll.text();
  if (!text) return;
  constexpr int kCell = 12, kRows = 16;
  for (size_t n = 0; n < text->lines.size(); ++n) {
    const int y = e.roll.line_y(n);
    if (y <= -kRows || y >= fb.height()) continue;
    int x = ox + CreditsRoll::kLeft + text->lines[n].column * 4;
    for (int code : text->lines[n].letters) {
      int w = 0, h = 0;
      const uint8_t* g = e.talk.glyphs ? e.talk.glyphs->glyph(code, w, h) : nullptr;
      if (g && bank) {
        for (int v = 0; v < h; ++v)
          for (int u = 0; u < w; ++u)
            if (const uint16_t c = colour(bank->palettes, kLetterPalette, g[v * w + u]))
              fb.put(x + (kCell - w) / 2 + u, y + (kRows - h) / 2 + v, psx_rgb(c));
      } else if (const int plain = sjis_to_ascii(code); plain > ' ') {
        draw_text(fb, x + 2, y + 3, std::string(1, char(plain)), rgb(225, 225, 225), 2);
      }
      // The first line's spaces are narrower.
      x += code == 0x8140 && n == 0 ? 8 : kCell;
    }
  }
  darken(fb, e.dark);
}

// The film in the middle, black around it.
void draw_film(Framebuffer& fb, const Ending& e) {
  const Movie& film = e.film();
  const uint32_t* p = film.picture(e.film_picture());
  if (!p) return;
  const int ox = (fb.width() - film.width()) / 2, oy = (fb.height() - film.height()) / 2;
  for (int y = 0; y < film.height(); ++y)
    for (int x = 0; x < film.width(); ++x) fb.put(ox + x, oy + y, p[y * film.width() + x]);
}

}  // namespace

void draw_ending(Framebuffer& fb, const Ending& e, const SpriteBank* bank, const PlayerAnimData* his) {
  const uint8_t w = e.phase == Ending::Phase::Whiteout ? uint8_t(e.white) : uint8_t(0);
  fb.clear(rgb(w, w, w));
  const int ox = (fb.width() - e.canvas_width()) / 2;
  if (e.phase == Ending::Phase::Film) draw_film(fb, e);
  else if (e.phase == Ending::Phase::Cliff) draw_cliff(fb, e, bank, his, ox);
  else if (e.phase == Ending::Phase::Credits || e.phase == Ending::Phase::Fade) draw_credits(fb, e, bank, ox);
}

}  // namespace rq
