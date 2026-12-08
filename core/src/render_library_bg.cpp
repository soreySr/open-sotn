// The Long Library's backdrops (decomp: st/lib/e_library_bg.c): rows of
// pictures cut from the stage's texture page 0xF, set back from the screen
// so they scroll slower than the room. Each lies at a depth behind its
// room spot; its pictures repeat across the whole view. Drawn by priority
// with the room's scenery.
#include <algorithm>
#include <map>
#include <string>

#include "render.h"
#include "requiem/game_tables.h"
#include "requiem/sprites.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;
extern std::string g_sprite_stage;
extern int g_screen_off;

namespace {

// How far back each one lies (the original's SVECTORs, every 16 bytes):
// the bookcases [0], the desk and chairs [8], the columns' shadows [16],
// the distant shelves [24].
const GameTable<int16_t> kDepths("lib.backdrop_depths", 25);
// The distant shelves: where each kind stands (room px, by params), and the
// grey of each corner of its 4 x 4 grid of pictures (5 x 5 a kind).
const GameTable<int16_t> kShelvesAt("lib.distant_shelves_at", 8);
const GameTable<uint8_t> kShelfShade0("lib.distant_shelves_shade_0", 25);
const GameTable<uint8_t> kShelfShade1("lib.distant_shelves_shade_1", 25);
const GameTable<uint8_t> kShelfShade2("lib.distant_shelves_shade_2", 25);
const GameTable<uint8_t> kShelfShade3("lib.distant_shelves_shade_3", 25);

constexpr int kScreenDistance = 1024;  // SetGeomScreen

// Where a point `depth` behind the screen and `across` px from its middle
// lands: pulled toward the middle (128) by distance / (distance + depth).
int project(int across, int depth) { return 128 + across * kScreenDistance / (kScreenDistance + depth); }

// A picture cut from the stage (sprites.json "rects"), drawn once with its
// palette into a picture we can sample.
const Framebuffer* cut(const char* name, int palette) {
  static std::map<std::pair<const SpriteSet*, int>, Framebuffer> made;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_" + name) : nullptr;
  if (!set || !set->has_frame(1)) return nullptr;
  auto it = made.find({set, palette});
  if (it == made.end()) {
    const SpriteSet::Part& part = set->frames[1].front();
    Framebuffer p(part.w, part.h);
    p.clear(0);
    SpriteDraw d;
    d.palette = 0x8000 | palette;
    draw_sprite(p, g_sprite_bank->palettes, *set, 1, 0, 0, d);
    it = made.emplace(std::make_pair(set, palette), std::move(p)).first;
  }
  return &it->second;
}

// A picture stretched over the box x0..x1, y0..y1 of the view (mirrored
// when `mirror`), each corner's colour scaled by its shade (0x80 as is),
// blended between them.
struct Shade { int tl = 0x80, tr = 0x80, bl = 0x80, br = 0x80; };
void stretch(Framebuffer& fb, const Framebuffer& pic, int x0, int x1, int y0, int y1, bool mirror, const Shade& s) {
  const int w = x1 - x0, h = y1 - y0;
  if (w <= 0 || h <= 0) return;
  for (int y = std::max(0, y0); y < std::min(fb.height(), y1); ++y) {
    const int fy = y - y0;
    const int v = fy * pic.height() / h;
    const int left = s.tl + (s.bl - s.tl) * fy / h, right = s.tr + (s.br - s.tr) * fy / h;
    for (int x = std::max(0, x0); x < std::min(fb.width(), x1); ++x) {
      const int fx = x - x0;
      int u = fx * pic.width() / w;
      if (mirror) u = pic.width() - 1 - u;
      const uint32_t c = pic.get(u, v);
      if (!(c >> 24)) continue;
      const int k = left + (right - left) * fx / w;
      auto ch = [k](int v) { return uint8_t(std::min(255, v * k / 0x80)); };
      fb.put(x, y, rgb(ch(red(c)), ch(green(c)), ch(blue(c))));
    }
  }
}

void darken(Framebuffer& fb, int x0, int y0, int w, int h) {
  for (int y = std::max(0, y0); y < std::min(fb.height(), y0 + h); ++y)
    for (int x = std::max(0, x0); x < std::min(fb.width(), x0 + w); ++x) {
      const uint32_t c = fb.get(x, y);
      fb.put(x, y, rgb(red(c) / 2, green(c) / 2, blue(c) / 2));
    }
}

// The first place a row repeating every `step` px starts so it covers the
// view's left edge (in the original screen's px), from where it projects.
int first_at(int x, int step) {
  const int left = -g_screen_off;
  while (x > left) x -= step;
  while (x + step <= left) x += step;
  return x;
}

// One row along the floor: pictures `step` px apart, `height` tall above
// the spot, set back by `depth`.
void row(Framebuffer& fb, const Room::Object& o, int cam_x, int cam_y, int depth, int step, int height,
         const Framebuffer* pic) {
  const int sx = o.x - (cam_x + g_screen_off), sy = o.y - cam_y;
  const int right = fb.width() - g_screen_off;
  for (int x = first_at(project(sx - 128, depth), step); x < right; x += step) {
    const int at = x + g_screen_off;
    if (pic) stretch(fb, *pic, at, at + step, sy - height, sy, false, {});
    else fb.fill_rect(at + 4, sy - height, step - 8, height, rgb(40, 32, 24));  // stand-in: a dark panel
  }
}

void shadows(Framebuffer& fb, const Room::Object& o, int cam_x, int cam_y) {
  const int sx = o.x - (cam_x + g_screen_off), sy = o.y - cam_y;
  const int right = fb.width() - g_screen_off;
  for (int x = first_at(project(sx - 128, kDepths[16]), 56); x < right; x += 56)
    darken(fb, x + g_screen_off, sy - 64, 24, 64);
  darken(fb, 0, sy - 112, fb.width(), 48);  // the band across the top
}

void distant_shelves(Framebuffer& fb, int kind, int cam_x, int cam_y) {
  if (kind < 0 || kind > 3) return;
  const GameTable<uint8_t>* shades[] = {&kShelfShade0, &kShelfShade1, &kShelfShade2, &kShelfShade3};
  const GameTable<uint8_t>& g = *shades[kind];
  const int depth = kDepths[24];
  // Its middle on the original screen: half way back toward the screen's
  // middle on both axes.
  const int mx = project(kShelvesAt[size_t(kind * 2)] - (cam_x + g_screen_off) - 128, depth);
  const int my = project(kShelvesAt[size_t(kind * 2 + 1)] - cam_y - 128, depth);
  const Framebuffer* pic = cut("shelves", 0x2F);
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) {
      const int x0 = mx + j * 120 - 240 + g_screen_off, y0 = my + i * 128 - 256;
      auto at = [&](int r, int c) { return int(g[size_t(r * 5 + c)]); };
      const Shade s{at(i, j), at(i, j + 1), at(i + 1, j), at(i + 1, j + 1)};
      if (pic) stretch(fb, *pic, x0, x0 + 120, y0, y0 + 128, (i * 4 + j) % 2 == 1, s);
      else fb.fill_rect(x0 + 2, y0 + 2, 116, 124, rgb(uint8_t(s.tl / 2), uint8_t(s.tl / 2), uint8_t(s.tl / 3)));
    }
}

bool alive(const std::vector<int>* slots, size_t i) { return !slots || (i < slots->size() && (*slots)[i] >= 0); }

}  // namespace

uint32_t library_backdrop_colour(const Room& room, uint32_t sky) {
  for (const Room::Object& o : room.objects) {
    if (o.name == "distant_shelves") return rgb(0x40, 0x38, 0x28);
    if (o.name == "bg_bookcase") return rgb(16, 16, 16);
  }
  return sky;
}

void draw_library_backdrop(Framebuffer& fb, const Room& room, int cam_x, int cam_y, const std::vector<int>* slots,
                           int z0, int z1) {
  if (room.stage != "lib") return;
  auto in = [&](int z) { return z >= z0 && z < z1; };
  bool shelves_done[4] = {};
  for (size_t i = 0; i < room.objects.size(); ++i) {
    const Room::Object& o = room.objects[i];
    if (!alive(slots, i)) continue;
    if (o.name == "distant_shelves" && in(0x20) && o.params >= 0 && o.params < 4 && !shelves_done[o.params]) {
      shelves_done[o.params] = true;  // the room places some twice
      distant_shelves(fb, o.params, cam_x, cam_y);
    } else if (o.name == "bg_bookcase" && in(0x40)) {
      row(fb, o, cam_x, cam_y, kDepths[0], 124, 76, cut("bookcase", 0x35));
    } else if (o.name == "bg_furniture" && in(0x50)) {
      row(fb, o, cam_x, cam_y, kDepths[8], 120, 28, cut("furniture", 0x34));
    } else if (o.name == "bg_shadow" && in(0x60)) {
      shadows(fb, o, cam_x, cam_y);
    }
  }
}

}  // namespace rq
