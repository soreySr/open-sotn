// Drawing the Master Librarian and his shop's card (librarian.h).
#include <algorithm>
#include <map>
#include <string>

#include "render.h"
#include "render_quad.h"
#include "requiem/game_tables.h"
#include "requiem/librarian.h"
#include "requiem/sprites.h"
#include "requiem/standin.h"

namespace rq {

namespace {

constexpr int kSet = 11, kPalette = 0x210;
// The labels (LIB.BIN): a pointer per entry into the block of their text;
// each label's first byte is how far in it starts (4 px steps).
const GameTable<uint32_t> kLabels("librarian.labels", 6);
const GameTable<uint8_t> kLabelText("librarian.label_text", 68);

std::string label(int entry, int& indent) {
  indent = 0;
  if (!kLabels.loaded() || !kLabelText.loaded() || entry < 0 || entry >= int(kLabels.size())) return {};
  uint32_t base = kLabels[0];
  for (uint32_t p : kLabels) base = std::min(base, p);
  size_t at = kLabels[size_t(entry)] - base;
  if (at >= kLabelText.size()) return {};
  indent = kLabelText[at++];
  std::string s;
  while (at < kLabelText.size() && kLabelText[at]) s.push_back(char(kLabelText[at++]));
  return s;
}

// The card's face: the entries in rows 16 px apart, 0x54 px wide.
Framebuffer card_face(const LibrarianScene& l, const SpriteBank* bank) {
  const int w = 2 * LibrarianScene::kCardHalfW, h = 2 * l.rows_h;
  Framebuffer f(w, std::max(h, 1));
  f.clear(0);
  const SpriteSet* menu = bank ? bank->find("menu") : nullptr;
  for (size_t i = 0; i < l.entries.size(); ++i) {
    int indent = 0;
    const std::string text = label(l.entries[i], indent);
    int x = indent * 4;
    const int y = 8 + int(i) * 16;
    for (char ch : text) {
      if (ch <= ' ') { x += 4; continue; }
      if (!menu || !menu->has_frame(ch - 0x20)) {  // no font: a box per letter
        f.fill_rect(x + 1, y + 1, 5, 6, rgb(230, 230, 230));
        x += 7;
        continue;
      }
      // The letters set close, as the original's proportional font does:
      // each one's inked columns and a pixel of space.
      const SpriteSet::Part& part = menu->frames[size_t(ch - 0x20)].front();
      int left = part.w, right = -1;
      for (int yy = 0; yy < part.h; ++yy)
        for (int xx = 0; xx < part.w; ++xx)
          if (part.index[size_t(yy * part.w + xx)]) { left = std::min(left, xx); right = std::max(right, xx); }
      if (right < 0) { x += 4; continue; }
      draw_sprite(f, bank->palettes, *menu, ch - 0x20, x - left - part.x, y, SpriteDraw{});  // in its own palette
      x += right - left + 2;
    }
  }
  return f;
}

}  // namespace

void draw_librarian(Framebuffer& fb, const LibrarianScene& l, const SpriteBank* bank, const std::string& stage,
                    int cam_x, int cam_y) {
  if (!l.here) return;
  const SpriteSet* set = bank ? bank->find(stage + "_ovl" + std::to_string(kSet)) : nullptr;
  const int sx = l.x - cam_x, sy = l.y - cam_y;
  if (set && set->has_frame(l.anim.frame)) {
    SpriteDraw sd;
    sd.palette = kPalette;
    sd.flip = l.flip;
    draw_sprite(fb, bank->palettes, *set, l.anim.frame, sx, sy, sd);
  } else {  // stand-in: a seated figure's box at the chair
    draw_standin(fb, sx - 12, sy - 40, 24, 40, Standin::Npc, "LIB");
  }
}

void draw_librarian_card(Framebuffer& fb, const LibrarianScene& l, const SpriteBank* bank, int ox) {
  int cx[4], cy[4];
  bool face = true;
  if (!l.card(cx, cy, face)) return;
  Corner q[4];
  for (int i = 0; i < 4; ++i) {
    q[i].x = cx[i] + ox;
    q[i].y = cy[i];
  }
  // The card's dark blue, half-blended over the room.
  Corner back[4];
  for (int i = 0; i < 4; ++i) { back[i] = q[i]; back[i].r = 0; back[i].g = 0; back[i].b = 0x40; }
  shade_quad(fb, nullptr, back, QUAD_HALF);
  // The bar on the chosen entry (while choosing).
  if (l.m_step == 4) {
    const int top = 0x64 - l.rows_h + l.m_sel * 16;
    fb.fill_rect(0x98 + ox, top, 0xE8 - 0x98, 16, rgb(0x40, 0x10, 0x10));
  }
  // Its letters, on the face only.
  if (face) {
    static std::map<std::vector<int>, Framebuffer> faces;
    auto it = faces.find(l.entries);
    if (it == faces.end()) it = faces.emplace(l.entries, card_face(l, bank)).first;
    const int w = 2 * LibrarianScene::kCardHalfW, h = 2 * l.rows_h;
    const int u[4] = {0, w - 1, 0, w - 1}, v[4] = {0, 0, h - 1, h - 1};
    for (int i = 0; i < 4; ++i) { q[i].u = u[i]; q[i].v = v[i]; }
    shade_quad(fb, &it->second, q, QUAD_OVER);
  }
  // Its grey edges.
  const int order[4] = {0, 1, 3, 2};
  for (int k = 0; k < 4; ++k) {
    const int a = order[k], b = order[(k + 1) % 4];
    const int steps = std::max({1, std::abs(cx[b] - cx[a]), std::abs(cy[b] - cy[a])});
    for (int s = 0; s <= steps; ++s)
      fb.put(cx[a] + (cx[b] - cx[a]) * s / steps + ox, cy[a] + (cy[b] - cy[a]) * s / steps, rgb(0x80, 0x80, 0x80));
  }
}

}  // namespace rq
