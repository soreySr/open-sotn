// Drawing the cutscene box (cutscene.h) and the Death encounter's actors
// (death_encounter.h), as the original's primitives draw them.
#include <algorithm>
#include <cstdint>
#include <string>

#include "render.h"
#include "requiem/standin.h"
#include "requiem/cutscene.h"
#include "requiem/death_encounter.h"
#include "requiem/clock_meeting.h"
#include "requiem/chapel_meeting.h"
#include "requiem/hip_meeting.h"
#include "requiem/maria_scene.h"
#include "requiem/fixed.h"
#include "requiem/sprites.h"
#include "requiem/status.h"

namespace rq {

namespace {

constexpr int kCompactTextX = 56;  // the compact box's lines (CutsceneUnk4)

int clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

// The PlayStation's semi-transparency on a flat colour.
enum class Blend { None, Half, Add, Sub };
void blend_put(Framebuffer& fb, int x, int y, int r, int g, int b, Blend m) {
  if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  const uint32_t c = fb.get(x, y);
  switch (m) {
    case Blend::Half: r = (red(c) + r) / 2; g = (green(c) + g) / 2; b = (blue(c) + b) / 2; break;
    case Blend::Add: r += red(c); g += green(c); b += blue(c); break;
    case Blend::Sub: r = red(c) - r; g = green(c) - g; b = blue(c) - b; break;
    case Blend::None: break;
  }
  fb.put(x, y, rgb(uint8_t(clamp8(r)), uint8_t(clamp8(g)), uint8_t(clamp8(b))));
}

// A colour index of a 4- or 8-bit picture through palette `pal` (8-bit
// pictures run on into the next palettes); 0 for see-through.
uint16_t colour(const PaletteTable& pals, int pal, uint8_t ix) {
  const auto* p = pals.find(pal + (ix >> 4));
  return p ? (*p)[ix & 15] : 0;
}

// A picture stretched onto a rectangle (a GT4/FT4 with square corners),
// shaded by r, g, b (128 as is); `mirror` flips it left to right.
void draw_quad(Framebuffer& fb, const PaletteTable& pals, const SpriteSet::Part& part, int u0, int v0, int uw, int vh,
               int pal, int x0, int y0, int x1, int y1, bool mirror, int sr = 128, int sg = 128, int sb = 128) {
  if (x1 <= x0 || y1 <= y0 || uw <= 0 || vh <= 0) return;
  for (int y = std::max(0, y0); y < std::min(fb.height(), y1); ++y) {
    const int v = v0 + (y - y0) * vh / (y1 - y0);
    if (v < 0 || v >= part.h) continue;
    for (int x = std::max(0, x0); x < std::min(fb.width(), x1); ++x) {
      int u = (x - x0) * uw / (x1 - x0);
      if (mirror) u = uw - 1 - u;
      u += u0;
      if (u < 0 || u >= part.w) continue;
      const uint16_t c = colour(pals, pal, part.index[size_t(v) * part.w + u]);
      if (!c) continue;
      const uint32_t p = psx_rgb(c);
      fb.put(x, y, rgb(uint8_t(clamp8(red(p) * sr / 128)), uint8_t(clamp8(green(p) * sg / 128)),
                       uint8_t(clamp8(blue(p) * sb / 128))));
    }
  }
}

}  // namespace

void draw_dialogue(Framebuffer& fb, const Dialogue& d, const CutsceneData& data, const SpriteBank* bank,
                   const std::string& stage, int ox) {
  if (!d.active && d.box == 0) return;
  const int sx = d.start_x + ox, sy = d.start_y;
  // The box: the red rows sweeping in, then the panel.
  if (d.box == 1) {
    for (int i = 0; i < Dialogue::kBoxRows; ++i) {
      const int x0 = std::max(4, d.row_x3[size_t(i)] / 16);
      for (int x = x0; x <= 0xF7; ++x) blend_put(fb, x + ox, sy + i, 0x7F, 0, 0, Blend::None);
    }
  } else if (d.box == 2) {
    for (int y = sy - 1; y < sy - 1 + 0x4A; ++y)
      for (int x = 3; x < 3 + d.tile_w; ++x) blend_put(fb, x + ox, y, d.tile_grey, d.tile_grey, d.tile_grey, Blend::Sub);
    for (int y = sy; y < sy + d.panel_h; ++y) {
      // The compact box's panel is a G4 shading to black at its foot.
      const int b = d.shaded ? d.panel_b * (sy + d.panel_h - y) / d.panel_h : d.panel_b;
      for (int x = 4; x < 0xF8; ++x) blend_put(fb, x + ox, y, d.panel_r, 0, b, Blend::Half);
    }
  }
  if (!bank) return;
  const PaletteTable& pals = bank->palettes;
  // The portrait.
  const SpriteSet* portraits = bank->find(stage + "_portraits");
  if (d.portrait_shown && portraits && portraits->has_frame(d.portrait_frame) && d.speaker >= 0 &&
      d.speaker < int(data.speakers.size())) {
    const SpriteSet::Part& part = portraits->frames[size_t(d.portrait_frame)][0];
    draw_quad(fb, pals, part, 0, 0, part.w, part.h, data.speakers[size_t(d.speaker)].portrait_palette, d.px0 + ox,
              d.py0, d.px1 + ox, d.py1, d.mirror);
  }
  // The speaker's name, in the menu font.
  const SpriteSet* menu = bank->find("menu");
  if (d.name_shown && menu && d.speaker >= 0 && d.speaker < int(data.speakers.size())) {
    int x = Dialogue::kNameX + ox;
    for (uint8_t ch : data.speakers[size_t(d.speaker)].name) {
      if (ch == 0) { x += Dialogue::kNameSpace; continue; }
      SpriteDraw sd;
      sd.palette = 0x8000 | 0x196;  // in place of the parts' own (not added to it)
      draw_sprite(fb, pals, *menu, ch, x, sy + 6, sd);
      x += Dialogue::kNameGap;
    }
  }
  // The text lines.
  const int text_pal = (d.menu_font && !d.compact && !d.open_box) ? 0x196 : d.text_palette;
  const int text_x = d.compact ? kCompactTextX + ox : sx + 4;
  for (const Dialogue::Strip& s : d.strips) {
    if (!s.shown || s.rows <= 0) continue;
    for (int r = 0; r < s.rows; ++r) {
      const int v = s.cut + r;
      if (v < 0 || v >= Dialogue::kLineH) continue;
      for (int u = 0; u < Dialogue::kLineW; ++u) {
        const uint8_t ix = s.px[size_t(v * Dialogue::kLineW + u)];
        if (!ix) continue;
        const uint16_t c = colour(pals, text_pal, ix);
        if (c) fb.put(text_x + u, s.y + r, psx_rgb(c));
      }
    }
  }
}

void draw_death_encounter(Framebuffer& fb, const DeathEncounter& d, const SpriteBank* bank, const ItemDb* items,
                          const std::string& stage, int cam_x, int cam_y) {
  const SpriteSet* set = bank ? bank->find(stage + "_ovl8") : nullptr;
  const int dx = fx_floor(d.dx) - cam_x, dy = fx_floor(d.dy) - cam_y;
  if (set) {
    const PaletteTable& pals = bank->palettes;
    // After-images: added, fading.
    for (const DeathEncounter::Shadow& s : d.shadows) {
      if (!s.alive || s.opacity <= 0) continue;
      SpriteDraw sd;
      sd.palette = DeathEncounter::kPalette;
      sd.blend = blend_mode::ADD;
      sd.opacity = s.opacity;
      if (s.rotating) sd.rotate = s.rotate;
      draw_sprite(fb, pals, *set, s.frame, fx_floor(s.x) - cam_x, fx_floor(s.y) - cam_y, sd);
    }
    // The scythe lies behind him: at one depth the earlier entity is on top.
    if (d.scythe_here && d.scythe.frame > 0) {
      SpriteDraw sd;
      sd.palette = DeathEncounter::kPalette;
      draw_sprite(fb, pals, *set, d.scythe.frame, dx, dy, sd);
    }
    if (d.death_here) {
      SpriteDraw sd;
      sd.palette = DeathEncounter::kPalette;
      if (d.rotating) sd.rotate = d.rotate;
      draw_sprite(fb, pals, *set, d.anim.frame, dx, dy, sd);
    }
    // His glow: the picture in white, subtracted, then in colour, added.
    const SpriteSet* glow = bank->find(stage + "_death_rise");
    if (d.glow && glow && glow->has_frame(1)) {
      const SpriteSet::Part& part = glow->frames[1][0];
      const int x0 = dx - 14, y0 = dy - 40, k = d.glow_level;
      for (int y = 0; y < part.h; ++y)
        for (int x = 0; x < part.w; ++x) {
          const uint8_t ix = part.index[size_t(y * part.w + x)];
          if (!ix) continue;
          const int w = std::min(255, 255 * k / 128);
          blend_put(fb, x0 + x, y0 + y, w, w, w, Blend::Sub);
          const uint16_t c = colour(pals, part.palette, ix);
          if (!c) continue;
          const uint32_t p = psx_rgb(c);
          blend_put(fb, x0 + x, y0 + y, red(p) * k / 128, green(p) * k / 128, blue(p) * k / 128, Blend::Add);
        }
    }
  } else if (d.death_here) {  // no pictures converted: a plain marker
    for (int y = -24; y <= 24; ++y)
      for (int x = -14; x <= 14; ++x) {
        if (x * x * 576 + y * y * 196 > 576 * 196) continue;
        const uint32_t c = fb.get(dx + x, dy + y);
        fb.put(dx + x, dy + y, rgb(uint8_t(red(c) / 3 + 20), uint8_t(green(c) / 3 + 10), uint8_t(blue(c) / 3 + 40)));
      }
  }
  // The stolen items: each its icon on a quad.
  const SpriteSet* icons = bank ? bank->find("items") : nullptr;
  for (const DeathEncounter::Item& it : d.items) {
    if (!it.alive || it.step < 3) continue;
    const int x = fx_floor(it.x) - cam_x, y = fx_floor(it.y) - cam_y;
    int icon = -1, pal = 0;
    if (items) {
      if (it.id < item::NUM_HAND) {
        const ItemDb::Hand& h = items->hand_item(it.id);
        icon = h.icon;
        pal = h.icon_palette;
      } else {
        const ItemDb::Body& b = items->body_item(it.id - item::NUM_HAND);
        icon = b.icon;
        pal = b.icon_palette;
      }
    }
    if (icons && icon >= 0 && icons->has_frame(icon)) {
      const SpriteSet::Part& part = icons->frames[size_t(icon)][0];
      draw_quad(fb, bank->palettes, part, 1, 1, 14, 14, 0x1000 + pal, x + it.left, y + it.top, x + it.right,
                y + it.bottom, false, it.r, it.g, it.b);
    } else {
      fb.fill_rect(x + it.left, y + it.top, it.right - it.left, it.bottom - it.top, rgb(200, 190, 120));
    }
  }
  // (The manager's glare is drawn with the background: set_background_effects.)
}

void draw_maria_scene(Framebuffer& fb, const MariaScene& m, const SpriteBank* bank, const std::string& stage, int ox) {
  const SpriteSet* set = bank ? bank->find(stage + "_ovl" + std::to_string(MariaScene::kSet)) : nullptr;
  if (m.anim.frame <= 0) return;
  if (!set) {  // stand-in: a person-sized box standing at her position
    draw_standin(fb, fx_floor(m.x) + ox - 8, m.y - 40, 16, 40, Standin::Npc, "NPC");
    return;
  }
  SpriteDraw sd;
  sd.palette = MariaScene::kPalette;  // facingLeft 0: drawn as stored
  draw_sprite(fb, bank->palettes, *set, m.anim.frame, fx_floor(m.x) + ox, m.y, sd);
}

void draw_clock_meeting(Framebuffer& fb, const ClockMeeting& m, const SpriteBank* bank, int ox) {
  const SpriteSet* set = bank ? bank->find("mar_ovl" + std::to_string(ClockMeeting::kSet)) : nullptr;
  if (!set) {
    draw_standin(fb, fx_floor(m.x) + ox - 8, fx_floor(m.y) - 40, 16, 40, Standin::Npc, "NPC");
    return;
  }
  SpriteDraw sd;
  sd.palette = ClockMeeting::kPalette;
  draw_sprite(fb, bank->palettes, *set, m.frame, fx_floor(m.x) + ox, fx_floor(m.y), sd);
}

namespace {

// A Belmont's balloon (HipMeeting::Balloon). The set has the two dots
// and the puff, which both balloons share, then Richter's picture and Trevor's.
void draw_balloon(Framebuffer& fb, const HipMeeting& m, int whose, const SpriteBank* bank, int ox) {
  const SpriteSet* set = bank ? bank->find("bo5_balloons") : nullptr;
  for (int n = 0; n < HipMeeting::Balloon::kPieces; ++n) {
    const HipMeeting::Balloon::Size s = m.balloons[size_t(whose)].piece(n);
    int x = 0, y = 0;
    if (!s.w || !HipMeeting::balloon_place(whose, n, x, y)) continue;
    x += ox;
    const int frame = 1 + n + (n == 3 ? whose : 0);
    if (set && set->has_frame(frame)) {
      const SpriteSet::Part& part = set->frames[size_t(frame)][0];
      draw_quad(fb, bank->palettes, part, 0, 0, part.w, part.h, part.palette, x - s.w, y - s.h, x + s.w, y + s.h, false);
    } else {
      fb.fill_rect(x - s.w, y - s.h, 2 * s.w, 2 * s.h, rgb(200, 200, 215));
    }
  }
}

}  // namespace

void draw_hip_meeting(Framebuffer& fb, const HipMeeting& m, const SpriteBank* bank, int cam_x, int cam_y, int ox) {
  for (const int whose : {HipMeeting::Richter, HipMeeting::Trevor}) draw_balloon(fb, m, whose, bank, ox);
  if (!m.here) return;
  const SpriteSet* set = bank ? bank->find("bo5_ovl" + std::to_string(HipMeeting::kSet)) : nullptr;
  const int sx = fx_floor(m.x) - cam_x, sy = m.y - cam_y;
  if (!set) {
    draw_standin(fb, sx - 8, sy - 40, 16, 40, Standin::Npc, "NPC");
    return;
  }
  SpriteDraw sd;
  sd.palette = HipMeeting::kPalette;
  draw_sprite(fb, bank->palettes, *set, m.frame, sx, sy, sd);
}

void draw_chapel_meeting(Framebuffer& fb, const ChapelMeeting& m, const SpriteBank* bank, int cam_x, int cam_y) {
  const SpriteSet* set = bank ? bank->find("dai_ovl" + std::to_string(ChapelMeeting::kSet)) : nullptr;
  const int sx = fx_floor(m.x) - cam_x, sy = fx_floor(m.y) - cam_y;
  if (!set) {
    draw_standin(fb, sx - 8, sy - 40, 16, 40, Standin::Npc, "NPC");
    return;
  }
  SpriteDraw sd;
  sd.palette = ChapelMeeting::kPalette;
  draw_sprite(fb, bank->palettes, *set, m.frame, sx, sy, sd);
}

}  // namespace rq
