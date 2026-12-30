// Drawing the Master Librarian and his shop's card (librarian.h).
#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "render.h"
#include "render_quad.h"
#include "requiem/font.h"
#include "requiem/game_tables.h"
#include "requiem/librarian.h"
#include "requiem/sprites.h"
#include "requiem/standin.h"
#include "requiem/status.h"
#include "requiem/enemy_book.h"

namespace rq {

namespace {

constexpr int kSet = 11, kPalette = 0x210;
// The labels (LIB.BIN): a pointer per entry into the block of their text.
// Each label's first byte is how far in it starts, in 4 px steps: what puts
// it in the card's middle in the original's lettering, 8 px a letter. Ours is
// closer set, so that byte is passed over and the label's own width goes by.
const GameTable<uint32_t> kLabels("librarian.labels", 6);
const GameTable<uint8_t> kLabelText("librarian.label_text", 68);

std::string label(int entry) {
  if (!kLabels.loaded() || !kLabelText.loaded() || entry < 0 || entry >= int(kLabels.size())) return {};
  uint32_t base = kLabels[0];
  for (uint32_t p : kLabels) base = std::min(base, p);
  size_t at = kLabels[size_t(entry)] - base;
  if (at >= kLabelText.size()) return {};
  ++at;
  std::string s;
  while (at < kLabelText.size() && kLabelText[at]) s.push_back(char(kLabelText[at++]));
  return s;
}

// A label's letters set close: each one's inked columns and a pixel of space.
struct LabelLetter {
  int frame, x;    // its picture in the menu font, and where that goes
  bool box;        // no font: a box in its place
};
struct LabelRow {
  std::vector<LabelLetter> letters;
  int width = 0;   // from the first letter's ink to the last one's
};
LabelRow set_label(const std::string& text, const SpriteSet* menu) {
  LabelRow row;
  int x = 0;
  for (const char ch : text) {
    const int frame = ch - 0x20;
    if (frame <= 0) { x += 4; continue; }
    if (!menu || !menu->has_frame(frame)) {
      row.letters.push_back({frame, x, true});
      row.width = x + 5;
      x += 7;
      continue;
    }
    const SpriteSet::Part& part = menu->frames[size_t(frame)].front();
    int left = part.w, right = -1;
    for (int i = 0; i < part.w * part.h; ++i)
      if (part.index[size_t(i)]) { left = std::min(left, i % part.w); right = std::max(right, i % part.w); }
    if (right < 0) { x += 4; continue; }
    row.letters.push_back({frame, x - left - part.x, false});
    row.width = x + right - left + 1;
    x = row.width + 1;
  }
  return row;
}

// The card's face: the entries in rows 16 px apart, each in the middle of its 0x54 px.
Framebuffer card_face(const LibrarianScene& l, const SpriteBank* bank) {
  const int w = 2 * LibrarianScene::kCardHalfW, h = 2 * l.rows_h;
  Framebuffer f(w, std::max(h, 1));
  f.clear(0);
  const SpriteSet* menu = bank ? bank->find("menu") : nullptr;
  for (size_t i = 0; i < l.entries.size(); ++i) {
    const LabelRow row = set_label(label(l.entries[i]), menu);
    const int x0 = std::max(0, (w - row.width) / 2), y = 8 + int(i) * 16;
    for (const LabelLetter& k : row.letters) {
      if (k.box) f.fill_rect(x0 + k.x, y + 1, 5, 6, rgb(230, 230, 230));
      else draw_sprite(f, bank->palettes, *menu, k.frame, x0 + k.x, y, SpriteDraw{});  // in its own palette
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

// The card folded to the chosen entry: the shop screen's title.
void draw_shop_title(Framebuffer& fb, const LibrarianScene& l, const SpriteBank* bank, int ox) {
  int cx[4], cy[4], u[4], v[4];
  if (!l.title(cx, cy, u, v)) return;
  Corner q[4];
  for (int i = 0; i < 4; ++i) {
    q[i].x = cx[i] + ox;
    q[i].y = cy[i];
    q[i].u = std::max(0, u[i] - (i & 1));
    q[i].v = std::max(0, v[i] - (i >> 1));
  }
  Corner back[4];
  for (int i = 0; i < 4; ++i) { back[i] = q[i]; back[i].r = 0; back[i].g = 0; back[i].b = 0x40; }
  shade_quad(fb, nullptr, back, QUAD_HALF);
  static std::map<std::vector<int>, Framebuffer> faces;
  auto it = faces.find(l.entries);
  if (it == faces.end()) it = faces.emplace(l.entries, card_face(l, bank)).first;
  if (cy[2] > cy[0] && cx[1] > cx[0]) shade_quad(fb, &it->second, q, QUAD_OVER);
  for (int x = cx[0]; x <= cx[1]; ++x) {
    fb.put(x + ox, cy[0], rgb(0x80, 0x80, 0x80));
    fb.put(x + ox, cy[2], rgb(0x80, 0x80, 0x80));
  }
  for (int y = cy[0]; y <= cy[2]; ++y) {
    fb.put(cx[0] + ox, y, rgb(0x80, 0x80, 0x80));
    fb.put(cx[1] + ox, y, rgb(0x80, 0x80, 0x80));
  }
}

void draw_librarian_card(Framebuffer& fb, const LibrarianScene& l, const SpriteBank* bank, int ox) {
  draw_shop_title(fb, l, bank, ox);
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

// ---------------------------------------------------------------------------
// The shop's screens (librarian_shop.h): the list, the description and the
// panel. Each window spreads open from its middle with the sine of its
// angle; what is in it shows once it is open.
// TODO(verify): the panel's exact layout (the original places its words and
// digits from offset tables); the list's name column for long names.
// ---------------------------------------------------------------------------
namespace {

constexpr int kFont = 0x196, kFontRed = 0x191;

struct Text {
  Framebuffer& fb;
  const SpriteBank* bank;
  const SpriteSet* font;
  const SpriteSet* icons;
  int ox;

  void chr(int c, int x, int y, int palette) {
    x += ox;
    if (font && c >= 0 && c < int(font->frames.size()) && !font->frames[size_t(c)].empty()) {
      const SpriteSet::Part& p = font->frames[size_t(c)][0];
      if (const auto* pal = bank->palettes.find(palette))
        for (int yy = 0; yy < p.h; ++yy)
          for (int xx = 0; xx < p.w; ++xx)
            if (const uint16_t col = (*pal)[p.index[size_t(yy * p.w + xx)] & 15]) fb.put(x + xx, y + yy, psx_rgb(col));
      return;
    }
    const char one[2] = {char(c + 0x20), 0};
    draw_text(fb, x + 1, y + 1, one, palette == kFontRed ? rgb(230, 60, 60) : rgb(230, 230, 230));
  }
  int str(const std::string& s, int x, int y, int palette = kFont) {
    for (unsigned char c : s) {
      if (c > 0x20 && c < 0x80) chr(c - 0x20, x, y, palette);
      x += 8;
    }
    return x;
  }
  // Right-aligned: the last digit at x; `width` digits at least (leading zeros as blanks).
  void num(int n, int x, int y, int palette = kFont) {
    n = std::max(0, n);
    do { chr('0' - 0x20 + n % 10, x, y, palette); n /= 10; x -= 8; } while (n);
  }
  // Left-aligned: the first digit at x.
  void lnum(int n, int x, int y, int palette = kFont) {
    const std::string d = std::to_string(std::max(0, n));
    for (char c : d) { chr(c - 0x20, x, y, palette); x += 8; }
  }
  void icon(int n, int palette, int x, int y) {
    x += ox;
    if (!icons || n < 0 || n >= int(icons->frames.size()) || icons->frames[size_t(n)].empty()) {
      fb.fill_rect(x + 2, y + 2, 12, 12, rgb(90, 90, 110));  // stand-in: the icon's box
      return;
    }
    const SpriteSet::Part& p = icons->frames[size_t(n)][0];
    if (const auto* pal = bank->palettes.find(0x1000 + palette))
      for (int yy = 0; yy < p.h; ++yy)
        for (int xx = 0; xx < p.w; ++xx)
          if (const uint16_t col = (*pal)[p.index[size_t(yy * p.w + xx)] & 15]) fb.put(x + xx, y + yy, psx_rgb(col));
  }
};

// A window: its colours half-blended, top to bottom, spread from its middle.
// Returns false while it is not fully open.
bool shop_window(Framebuffer& fb, int wt, int wangle, int x0, int y0, int x1, int y1, int ox, const int (&top)[3],
                 const int (&bottom)[3]) {
  if (wt == 0) return false;
  const double spread = std::sin(wangle * (3.14159265358979 / 2) / 0x400);
  const double mid = (y0 + y1) / 2.0, half = (y1 - y0) / 2.0 * spread;
  if (half < 0.5) return false;
  Corner q[4];
  for (int i = 0; i < 4; ++i) {
    q[i].x = (i & 1 ? x1 : x0) + ox;
    q[i].y = i & 2 ? mid + half : mid - half;
    const int* c = i & 2 ? bottom : top;
    q[i].r = c[0]; q[i].g = c[1]; q[i].b = c[2];
  }
  shade_quad(fb, nullptr, q, QUAD_HALF);
  const int t = int(mid - half), b = int(mid + half);
  for (int x = x0; x <= x1; ++x) { fb.put(x + ox, t, rgb(0xC0, 0xC0, 0xC0)); fb.put(x + ox, b, rgb(0xC0, 0xC0, 0xC0)); }
  for (int y = t; y <= b; ++y) { fb.put(x0 + ox, y, rgb(0xC0, 0xC0, 0xC0)); fb.put(x1 + ox, y, rgb(0xC0, 0xC0, 0xC0)); }
  return wt == shop::kOpenFrames;
}
bool shop_window(Framebuffer& fb, const LibrarianShop::Window& w, int x0, int y0, int x1, int y1, int ox,
                 const int (&top)[3], const int (&bottom)[3]) {
  return shop_window(fb, w.t, w.angle, x0, y0, x1, y1, ox, top, bottom);
}

// A line's name, description and icon from your disc's item list, or the shop's own text.
struct LineInfo { std::string name, description; int icon = -1, palette = 0; };
LineInfo line_info(const ShopLine& l, const ItemDb& db) {
  LineInfo r;
  if (l.category == shop::HAND) {
    const ItemDb::Hand& h = db.hand_item(l.id);
    r = {h.name, h.description, h.icon, h.icon_palette};
  } else if (l.category <= shop::ACCESSORY) {
    const ItemDb::Body& b = db.body_item(l.id);
    r = {b.name, b.description, b.icon, b.icon_palette};
  } else {
    r.name = LibrarianShop::line_name(l);
    r.description = LibrarianShop::line_description(l);
    if (l.category == shop::RELIC) {
      const int relic = LibrarianShop::relic_of(l.id);
      if (relic >= 0 && relic < int(db.relics.size())) {
        if (r.name.empty()) r.name = db.relics[size_t(relic)].name;
        if (r.description.empty()) r.description = db.relics[size_t(relic)].description;
        r.icon = db.relics[size_t(relic)].icon;
        r.palette = db.relics[size_t(relic)].icon_palette;
      }
    }
  }
  return r;
}

// What wearing a line's item would make ATT (both hands), DEF and the four
// stats: the equipment with it in place, totalled again.
struct Totals { int att[2]; int def; std::array<int, 4> stats; };
Totals totals(const Status& s) { return {{s.attack_hands[0], s.attack_hands[1]}, s.defense, s.stats_total}; }
Totals worn(const Status& now, const ItemDb& db, const ShopLine& l) {
  auto with = [&](int slot) {
    Status s = now;
    s.equipment[size_t(slot)] = l.id;
    s.make_all(db);
    return totals(s);
  };
  switch (l.category) {
    case shop::HAND: return with(slot::HAND_1);
    case shop::HEAD: return with(slot::HEAD);
    case shop::BODY: return with(slot::BODY);
    case shop::CAPE: return with(slot::CLOAK);
    default: {  // a ring: whichever place loses less
      const Totals a = with(slot::OTHER_1), b = with(slot::OTHER_2);
      auto sum = [](const Totals& t) { return t.def + t.stats[0] + t.stats[1] + t.stats[2] + t.stats[3]; };
      return sum(a) >= sum(b) ? a : b;
    }
  }
}

}  // namespace

void draw_librarian_shop(Framebuffer& fb, const LibrarianScene& l, const SpriteBank* bank, const ItemDb& db,
                         const Status& st, int ox) {
  const LibrarianShop& sh = l.shop;
  if (!sh.active() && !sh.panel().shown && !sh.desc().shown) return;
  Text T{fb, bank, bank ? bank->find("menu") : nullptr, bank ? bank->find("items") : nullptr, ox};
  const int green_top[3] = {0x00, 0x40, 0x10}, green_bottom[3] = {0x00, 0x18, 0x08};
  const int purple_top[3] = {0x30, 0x10, 0x40}, purple_bottom[3] = {0x10, 0x00, 0x20};
  const auto& lines = sh.lines();
  // The list.
  if (shop_window(fb, sh.list(), 0x0C, 0x18, 0xF4, 0x78, ox, green_top, green_bottom)) {
    if (sh.step() == LibrarianShop::S_CHOOSE || sh.step() == LibrarianShop::S_THANKS)
      fb.fill_rect(0x11 + ox, 0x1F + sh.row() * 12, 0xEF - 0x11, 12, rgb(0x40, 0x10, 0x10));
    for (int r = 0; r < shop::kRows; ++r) {
      const int i = sh.scroll() + r;
      if (i >= int(lines.size())) break;
      const ShopLine& ln = lines[size_t(i)];
      const int y = 0x21 + r * 12;
      T.str(line_info(ln, db).name.substr(0, 14), 0x14, y);
      if (sh.stock(i) == 0) {
        T.str(LibrarianShop::sold_out(), 0x94, y);
        continue;
      }
      T.str("x", 0x94, y);
      T.num(sh.quantity(i), 0xAC, y);
      const bool short_of_gold = !sh.selling() && st.gold < std::max(1, sh.quantity(i)) * ln.price;
      T.num(ln.price, 0xE8, y, short_of_gold ? kFontRed : kFont);
    }
    // Arrows when there is more above or below: our own small triangles.
    for (int k = 0; k < 4; ++k) {
      if (sh.scroll() > 0) fb.fill_rect(0x7F - k + ox, 0x1A + k, 2 * k + 2, 1, rgb(0xE0, 0xE0, 0xE0));
      if (sh.scroll() < sh.max_scroll()) fb.fill_rect(0x7F - k + ox, 0x76 - k, 2 * k + 2, 1, rgb(0xE0, 0xE0, 0xE0));
    }
  }
  const int at = sh.shown_item();
  const bool have = at >= 0 && at < int(lines.size());
  const LineInfo info = have ? line_info(lines[size_t(at)], db) : LineInfo{};
  // The description, and the item's picture beside the panel.
  if (shop_window(fb, sh.desc(), 0x0C, 0xC9, 0xF4, 0xDF, ox, green_top, green_bottom) && have) {
    T.str(info.description.substr(0, 28), 0x14, 0xD0);
    if (info.icon >= 0) T.icon(info.icon, info.palette, 0x49, 0x96);
  }
  // The panel: gold, how many carried, and what wearing it would do.
  if (shop_window(fb, sh.panel(), 0x78, 0x76, 0xFC, 0xCA, ox, purple_top, purple_bottom) && have) {
    const ShopLine& ln = lines[size_t(at)];
    T.str("G", 0xF0, 0x7A);
    T.num(st.gold, 0xE8, 0x7A);
    T.str(LibrarianShop::word(0), 0x80, 0x88);
    T.num(LibrarianShop::owned(ln, st, sh.selling()), 0xE8, 0x88);
    const bool wearable = ln.category != shop::HAND || !db.hand_item(ln.id).consumable;
    if (!sh.selling() && ln.category <= shop::ACCESSORY && wearable) {
      const Totals now = totals(st), then = worn(st, db, ln);
      auto row = [&](const std::string& word, int a, int b, int y) {
        T.str(word, 0x80, y);
        T.num(a, 0xB0, y);
        for (int k = 0; k < 4; ++k)  // an arrow: our own small triangle
          fb.fill_rect(0xBE + k + ox, y + k, 1, 7 - 2 * k, rgb(0xE0, 0xE0, 0xE0));
        T.num(b, 0xE0, y, b < a ? kFontRed : kFont);
      };
      row(LibrarianShop::word(4), now.att[0], then.att[0], 0x98);
      row(LibrarianShop::word(5), now.def, then.def, 0xA6);
      if (ln.category != shop::HAND) {
        static const char* const kStat[4] = {"STR", "CON", "INT", "LCK"};
        for (int k = 0; k < 4; ++k)
          if (then.stats[size_t(k)] != now.stats[size_t(k)]) {
            row(kStat[k], now.stats[size_t(k)], then.stats[size_t(k)], 0xB4);
            break;
          }
      }
    }
  }
}

// ---------------------------------------------------------------------------
// Tactics, the Enemy list, an enemy's page and the Sound test
// (librarian_lists.h). TODO(verify): the page's picture and notes places
// (the original draws its notes with the dialogue's font into a texture).
// ---------------------------------------------------------------------------
void draw_librarian_lists(Framebuffer& fb, const LibrarianScene& l, const SpriteBank* bank, const ItemDb& db,
                          const EnemyBook& book, const Status& st, int ox) {
  const LibrarianLists& ls = l.lists;
  if (!ls.active()) return;
  Text T{fb, bank, bank ? bank->find("menu") : nullptr, bank ? bank->find("items") : nullptr, ox};
  const int green_top[3] = {0x00, 0x40, 0x10}, green_bottom[3] = {0x00, 0x18, 0x08};
  const int blue_top[3] = {0x10, 0x20, 0x40}, blue_bottom[3] = {0x00, 0x08, 0x20};
  const bool choosing = ls.step() == LibrarianLists::S_CHOOSE;
  auto bar = [&](int x0, int x1) {
    if (choosing) fb.fill_rect(x0 + ox, 0x1F + ls.row() * 12, x1 - x0, 12, rgb(0x40, 0x10, 0x10));
  };
  auto arrows = [&](int x) {  // more above or below: our own small triangles
    for (int k = 0; k < 4; ++k) {
      if (ls.scroll() > 0) fb.fill_rect(x - k + ox, 0x16 + k, 2 * k + 2, 1, rgb(0xE0, 0xE0, 0xE0));
      if (ls.scroll() < ls.max_scroll()) fb.fill_rect(x - k + ox, 0x77 - k, 2 * k + 2, 1, rgb(0xE0, 0xE0, 0xE0));
    }
  };
  const std::string dashes(14, '-');
  switch (ls.screen()) {
    case LibrarianLists::TACTICS: {
      if (!shop_window(fb, ls.t(), ls.angle(), 0x20, 0x16, 0xE0, 0x7A, ox, green_top, green_bottom)) break;
      bar(0x21, 0xDF);
      for (int r = 0; r < std::min(lists::kRows, ls.rows()); ++r) {
        const int i = ls.scroll() + r, boss = LibrarianLists::tactics_item(i), y = 0x21 + r * 12;
        if (st.bosses_met >> boss & 1) {
          const int price = (st.tactics_bought >> boss & 1) ? 0 : LibrarianLists::tactics_price(i);
          const int pal = st.gold < price ? 0x183 : kFont;
          T.str(LibrarianLists::boss_name(boss), 0x24, y, pal);
          T.num(price, 0xD4, y, pal);
        } else {
          T.str(dashes, 0x24, y, kFontRed);
          T.str(std::string(8, '-'), 0x9C, y, kFontRed);
        }
      }
      arrows(0x7F);
      break;
    }
    case LibrarianLists::ENEMIES: {
      if (!shop_window(fb, ls.t(), ls.angle(), 0x08, 0x16, 0xF8, 0x7A, ox, green_top, green_bottom)) break;
      if (ls.column()) bar(0x80, 0xF7);
      else bar(0x09, 0x80);
      for (int r = 0; r < lists::kRows; ++r)
        for (int c = 0; c < 2; ++c) {
          const int entry = (ls.scroll() + r) * 2 + c, x = c ? 0x84 : 0x0C, y = 0x21 + r * 12;
          if (entry >= lists::kBookEntries || LibrarianLists::book_enemy(entry) < 0) continue;
          const EnemyBook::Entry* e = book.entry(entry);
          if (LibrarianLists::known(st, entry)) T.str(e ? e->name.substr(0, 14) : "?", x, y);
          else T.str(dashes, x, y, kFontRed);
        }
      arrows(0x7F);
      break;
    }
    case LibrarianLists::PAGE: {
      if (!shop_window(fb, ls.t(), ls.angle(), 0x08, 0x16, 0xF8, 0xDA, ox, blue_top, blue_bottom)) break;
      const int entry = ls.page();
      const EnemyBook::Entry* e = book.entry(entry);
      if (!e) break;
      T.str(e->name, 0x18, 0x28);
      T.str(LibrarianLists::book_word(5), 0xB8, 0x28);
      T.num(entry + 1, 0xE0, 0x28);
      T.str(LibrarianLists::book_word(0), 0x1C, 0x34);
      if (entry) T.lnum(e->level, 0x2E, 0x34);
      else T.str(LibrarianLists::book_word(6).empty() ? "??" : LibrarianLists::book_word(6), 0x2E, 0x34);
      T.str(LibrarianLists::book_word(1), 0x44, 0x34);
      if (e->hp > 9999) T.str(LibrarianLists::unknown_mark(1), 0x56, 0x34);
      else T.lnum(e->hp, 0x56, 0x34);
      // The picture (your disc's), or its box.
      const int px = 0x16, py = 0x44;
      if (const std::vector<uint16_t>* pic = book.picture(entry)) {
        for (int y = 0; y < book.pic_h; ++y)
          for (int x = 0; x < book.pic_w; ++x)
            if (const uint16_t c = (*pic)[size_t(y * book.pic_w + x)]) fb.put(px + x + ox, py + y, psx_rgb(c));
      } else {
        draw_standin(fb, px + ox, py, 96, 112, Standin::Enemy, "");
      }
      // Strong, immune, weak, absorb: the element names, or "None".
      const int sides[4] = {e->strong, e->immune, e->weak, e->absorb};
      for (int k = 0; k < 4; ++k) {
        const int y = 0x34 + k * 0x14;
        T.str(LibrarianLists::book_word(7 + k), 0x80, y);
        int x = 0x84;
        bool any = false;
        for (int i = 0; i < LibrarianLists::element_count(); ++i)
          if (sides[k] & LibrarianLists::element_bit(i)) {
            T.str(LibrarianLists::element_name(i), x, y + 9, 0x15C);
            x += 0x1C;
            any = true;
          }
        if (!any) T.str(LibrarianLists::drop_name(0), 0x84, y + 9, 0x159);
      }
      // The drops: the uncommon one, then the rare one once seen.
      auto item_name = [&](int id) -> std::string {
        if (id < 0x80) return LibrarianLists::drop_name(id);
        id -= 0x80;
        return id < item::NUM_HAND ? db.hand_item(id).name : db.body_item(id - item::NUM_HAND).name;
      };
      T.str(LibrarianLists::book_word(4), 0x80, 0x85);
      const int pal = e->uncommon_item ? kFont : 0x159;
      T.str(item_name(e->uncommon_item), 0x84, 0x8F, pal);
      if (LibrarianLists::rare_known(st, entry) || !e->rare_item) T.str(item_name(e->rare_item), 0x84, 0x99, pal);
      else T.str(LibrarianLists::unknown_mark(0), 0x84, 0x99);
      T.str(LibrarianLists::book_word(3), 0x80, 0xA6);
      T.num(e->exp, 0xB4, 0xA6);
      // The notes, a line at a time.
      int y = 0xB8;
      std::string notes = LibrarianLists::enemy_notes(entry), line;
      notes.push_back('\n');
      for (char c : notes) {
        if (c != '\n') { line.push_back(c); continue; }
        T.str(line.substr(0, 28), 0x14, y);
        y += 10;
        line.clear();
      }
      break;
    }
    case LibrarianLists::SOUNDS: {
      if (!shop_window(fb, ls.t(), ls.angle(), 0x10, 0x16, 0xF0, 0x7A, ox, green_top, green_bottom)) break;
      bar(0x11, 0xEF);
      for (int r = 0; r < lists::kRows; ++r) {
        const int i = ls.scroll() + r;
        if (i < LibrarianLists::song_count()) T.str(LibrarianLists::song_name(i), 0x1C, 0x21 + r * 12);
      }
      arrows(0x7F);
      break;
    }
    default:
      break;
  }
}

}  // namespace rq
