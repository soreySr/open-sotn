// Drawing the Royal Chapel's halls of stained glass (decomp:
// st/e_stained_glass.h), seen down their length behind the room's openings.
// Pictures only: nothing here touches play or the state hash.
//
// - "stained_glass": two rows of windows running away from the viewer, six a
//   side. Those on the right let the daylight in: behind each a grey sheet,
//   the pane added over it, its colours thrown on the floor and a haze
//   hanging between the two. Those on the left are drawn plain.
// - "stained_glass_background": the hall round them: seven ceiling arches,
//   each deeper in the gloom than the one before, the wall at the far end,
//   and the path that leads to it.
//
// The hall is seen through a pinhole 1024 units from the screen whose centre
// is 128 px across the original's screen and 160 down, so it turns as the
// camera passes. Where everything stands comes from the disc (the
// "dai.glass_*" tables), and the pictures from the stage's texture page 15.
// Without pictures: the same shapes in flat colours; without the tables: a box.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "render.h"
#include "render_quad.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sprites.h"
#include "requiem/standin.h"
#include "requiem/trig.h"

namespace rq {

extern int g_screen_off;
extern std::string g_sprite_stage;
extern const SpriteBank* g_sprite_bank;

namespace {

// Corners (x, y, z, spare; 0 1 / 2 3) of a window, of the light it throws and
// of an arch, about their middles.
const GameTable<int16_t> kPane("dai.glass_pane", 16);
const GameTable<int16_t> kPool("dai.glass_pool", 16);
const GameTable<int16_t> kArch("dai.glass_arch", 16);
// By window, the lit row first, near to far: x, y, z and how often it is
// halved to keep its picture straight; its quarter turn; its colour, and how
// bright the sheet behind it is.
const GameTable<int32_t> kPlaces("dai.glass_places", 48);
const GameTable<int16_t> kTurns("dai.glass_turns", 12);
const GameTable<uint8_t> kTints("dai.glass_tints", 48);
// The far wall's place, then the arches', near to far (x, y, z, spare).
const GameTable<int32_t> kArchPlaces("dai.glass_arch_places", 36);

constexpr int kEye = 1024, kMidX = 128, kMidY = 160;
constexpr int kRow = 6, kArches = 7;
constexpr int kPanePalette = 0xE, kPoolPalette = 0x204, kArchPalette = 0xF, kEndPalette = 5;
constexpr int kGloom = 24;  // the grey the hall sinks into
// Draw priorities, back to front.
constexpr int kEndZ = 0x50, kEndVeilZ = 0x51, kPathZ = 0x52, kArchZ = 0x54, kSheetZ = 0x55, kPaneZ = 0x56, kHazeZ = 0x57;

const uint32_t kWhite = rgb(255, 255, 255);

struct Vec { int x = 0, y = 0, z = 0; };

Vec corner(const GameTable<int16_t>& t, int k) { return {t[size_t(k * 4)], t[size_t(k * 4 + 1)], t[size_t(k * 4 + 2)]}; }

// A point turned about the upright axis.
Vec turned(const Vec& p, int angle) {
  return {(p.x * icos(angle) + p.z * isin(angle)) >> 12, p.y, (p.z * icos(angle) - p.x * isin(angle)) >> 12};
}

// Where a hall stands on the original's screen, and points of it seen there.
struct Hall {
  int x = 0, y = 0;
  Corner see(const Vec& p, int u = 0, int v = 0) const {
    const double near = double(kEye) / std::max(1, p.z + kEye);
    Corner c;
    c.x = g_screen_off + kMidX + std::floor((x - kMidX + p.x) * near);
    c.y = kMidY + std::floor((y - kMidY + p.y) * near);
    c.u = u;
    c.v = v;
    return c;
  }
};

void colour(Corner& c, int r, int g, int b) { c.r = r, c.g = g, c.b = b; }

// A stage picture in one of its palettes, taken apart by how the console
// mixes it: texels with their colour's top bit set let what is behind them
// through when the polygon is a see-through one, the rest never do.
struct Glass {
  Framebuffer solid{1, 1}, clear{1, 1};
  bool here = false;
  int w = 1, h = 1;
};

using Colours = std::array<uint16_t, 16>;

// Corners lie on whole pixels, so a pixel's middle can fall exactly on the
// line two triangles share and be drawn twice or not at all: moved by a hair,
// none does.
void quad(Framebuffer& fb, const Framebuffer* pic, const Corner (&q)[4], int blend, uint32_t flat = 0) {
  Corner off[4] = {q[0], q[1], q[2], q[3]};
  for (Corner& c : off) c.x += 0.0013, c.y += 0.00037;
  shade_quad(fb, pic, off, blend, flat);
}

const Colours* stage_colours(int palette) { return g_sprite_bank ? g_sprite_bank->palettes.find(palette) : nullptr; }

Glass picture(const char* name, const Colours* colours) {
  Glass out;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_" + name) : nullptr;
  if (!set || !set->has_frame(1) || !colours) return out;
  const SpriteSet::Part& part = set->frames[1].front();
  out.here = true;
  out.w = part.w, out.h = part.h;
  for (Framebuffer* f : {&out.solid, &out.clear}) {
    f->resize(part.w, part.h);
    f->clear(0);
  }
  for (int y = 0; y < part.h; ++y)
    for (int x = 0; x < part.w; ++x) {
      const uint16_t c = (*colours)[part.index[size_t(y * part.w + x)] & 15];
      if (c) ((c & 0x8000) ? out.clear : out.solid).put(x, y, psx_rgb(c));
    }
  return out;
}

// A quad of it, every texel solid, or (blend not QUAD_OVER) its clear ones
// mixed in at 1 / `part` of their light; `flat` in its place without the
// picture.
void draw_glass(Framebuffer& fb, const Glass& g, const Corner (&q)[4], int blend, uint32_t flat, int part = 1) {
  Corner mixed[4] = {q[0], q[1], q[2], q[3]};
  for (Corner& c : mixed) colour(c, c.r / part, c.g / part, c.b / part);
  if (!g.here) return quad(fb, nullptr, mixed, blend, flat);
  quad(fb, &g.solid, q, QUAD_OVER);
  quad(fb, &g.clear, mixed, blend);
}

struct Pane { Vec at; int splits = 0, turn = 0, r = 0, g = 0, b = 0, sheet = 0; };

// Window k of a row (0 the lit one), 0 the nearest. -1 is one the original
// doesn't have, a step nearer still: its screen ends before the row does, a
// wider view doesn't.
Pane pane(int row, int k) {
  const size_t n = size_t(row * kRow + std::max(k, 0)), p = n * 4;
  Pane w{{kPlaces[p], kPlaces[p + 1], kPlaces[p + 2]}, std::clamp(int(kPlaces[p + 3]), 0, 4), kTurns[n],
         kTints[p], kTints[p + 1], kTints[p + 2], kTints[p + 3]};
  if (k < 0) w.at.z -= kPlaces[p + 6] - kPlaces[p + 2];
  return w;
}

Vec stood(const Vec& p, const Pane& w) {
  const Vec t = turned(p, w.turn);
  return {t.x + w.at.x, t.y + w.at.y, t.z + w.at.z};
}

// The window in level strips: the console stretches a picture evenly across
// each polygon, whatever its slant, so the near ones are cut finer.
void draw_pane(Framebuffer& fb, const Hall& hall, const Pane& w, const Glass& g, int blend) {
  const int strips = 1 << w.splits;
  auto edge = [&](int side, int k) {
    const Vec top = corner(kPane, side), foot = corner(kPane, side + 2);
    const Vec p{top.x + (foot.x - top.x) * k / strips, top.y + (foot.y - top.y) * k / strips, top.z + (foot.z - top.z) * k / strips};
    Corner c = hall.see(stood(p, w), side ? g.w - 1 : 0, (g.h - 1) * k / strips);
    colour(c, w.r, w.g, w.b);
    return c;
  };
  for (int k = 0; k < strips; ++k) {
    const Corner q[4] = {edge(0, k), edge(1, k), edge(0, k + 1), edge(1, k + 1)};
    draw_glass(fb, g, q, blend, rgb(120, 80, 170));
  }
}

// The sheet of daylight behind a lit window, half as bright at its foot.
void draw_sheet(Framebuffer& fb, const Hall& hall, const Pane& w) {
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    q[k] = hall.see(stood(corner(kPane, k), w));
    const int lit = k < 2 ? w.sheet : w.sheet / 2;
    colour(q[k], lit, lit, lit);
  }
  quad(fb, nullptr, q, QUAD_OVER, kWhite);
}

// Its light on the floor: the window laid down, its foot toward the wall.
void see_pool(const Hall& hall, const Pane& w, const Glass& g, Corner (&q)[4]) {
  constexpr int kAcross = 96, kFloor = 256;
  for (int k = 0; k < 4; ++k) {
    const Vec up = turned(corner(kPool, k), w.turn);
    q[k] = hall.see({up.y + kAcross, kFloor - up.x, up.z + w.at.z}, (k & 1) ? g.w - 1 : 0, (k & 2) ? g.h - 1 : 0);
    colour(q[k], w.r, w.g, w.b);
  }
}

// The haze from the window down to the middle of that light.
void draw_haze(Framebuffer& fb, const Hall& hall, const Pane& w) {
  Corner pool[4], q[4];
  see_pool(hall, w, Glass{}, pool);
  q[0] = hall.see(stood(corner(kPane, 1), w));
  q[1] = hall.see(stood(corner(kPane, 0), w));
  q[2] = hall.see(stood(corner(kPane, 3), w));
  q[3].x = std::floor((pool[0].x + pool[2].x) / 2);
  q[3].y = std::floor((pool[0].y + pool[1].y) / 2);
  colour(q[0], 24, 8, 32);
  colour(q[1], 24, 8, 32);
  colour(q[2], 8, 24, 8);
  colour(q[3], 0, 0, 0);
  quad(fb, nullptr, q, QUAD_ADD, kWhite);
}

void draw_windows(Framebuffer& fb, const Hall& hall, int z) {
  if (z < kSheetZ || z > kHazeZ) return;
  if (!kPlaces.loaded() || !kPane.loaded() || !kPool.loaded() || !kTurns.loaded() || !kTints.loaded()) {
    if (z == kPaneZ) draw_standin(fb, g_screen_off + hall.x - 24, hall.y - 48, 48, 96, Standin::Effect, "GLASS");
    return;
  }
  const bool panes = z == kPaneZ;
  const Glass glass = panes ? picture("glass", stage_colours(kPanePalette)) : Glass{};
  const Glass thrown = panes ? picture("glass", stage_colours(kPoolPalette)) : Glass{};
  const int nearest = fb.width() > ORIGINAL_SCREEN_W ? -1 : 0;
  for (int k = kRow - 1; k >= nearest; --k) {  // far to near
    const Pane lit = pane(0, k);
    if (z == kSheetZ) {
      draw_sheet(fb, hall, lit);
    } else if (z == kHazeZ) {
      draw_haze(fb, hall, lit);
    } else {
      Corner q[4];
      see_pool(hall, lit, thrown, q);
      draw_glass(fb, thrown, q, QUAD_ADD, rgb(120, 80, 170), 4);  // the console's fourth way to mix: a quarter of it added
      draw_pane(fb, hall, lit, glass, QUAD_ADD);
      draw_pane(fb, hall, pane(1, k), glass, QUAD_OVER);
    }
  }
}

// The wall at the hall's end: one picture and its mirror image, shaded from
// the left, then veiled half over with grey.
void draw_end_wall(Framebuffer& fb, const Corner& mid, bool veil) {
  constexpr int kWide = 45, kHigh = 62;
  static constexpr int kShades[2][4] = {{32, 48, 64, 48}, {80, 48, 160, 48}};  // by half: outer, inner; top, foot
  const Glass wall = veil ? Glass{} : picture("glass_end", stage_colours(kEndPalette));
  for (int half = 0; half < 2; ++half) {
    Corner q[4];
    for (int k = 0; k < 4; ++k) {
      const bool inner = k & 1, foot = k & 2;
      q[k].x = mid.x + (inner ? 0 : half ? kWide : -kWide);
      q[k].y = mid.y + (foot ? kHigh : -kHigh);
      q[k].u = inner ? wall.w - 1 : 0;
      q[k].v = foot ? wall.h - 1 : 0;
      const int s = veil ? kGloom : kShades[half][k];
      colour(q[k], s, s, s);
    }
    if (veil) quad(fb, nullptr, q, QUAD_HALF, kWhite);
    else draw_glass(fb, wall, q, QUAD_OVER, rgb(110, 105, 125));
  }
}

// The path from the end wall's foot to the front of the hall.
void draw_path(Framebuffer& fb, const Hall& hall, const Corner& mid) {
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    const int side = (k & 1) ? 1 : -1;
    if (k < 2) {
      q[k].x = mid.x + side * 8;
      q[k].y = mid.y + 56;
      colour(q[k], 64, 24, 72);
    } else {
      q[k].x = g_screen_off + hall.x + side * 24;
      q[k].y = hall.y + 194;
      colour(q[k], 128, 128, 128);
    }
  }
  quad(fb, nullptr, q, QUAD_OVER);
}

// The arch `k` steps down the hall (1 the nearest), its colours k eighths of
// the way to the gloom: a half and its mirror image.
void draw_arch(Framebuffer& fb, const Hall& hall, int k) {
  const Vec at{kArchPlaces[size_t(k * 4)], kArchPlaces[size_t(k * 4 + 1)], kArchPlaces[size_t(k * 4 + 2)]};
  auto see = [&](int c) {
    const Vec p = corner(kArch, c);
    return hall.see({p.x + at.x, p.y + at.y, p.z + at.z});
  };
  const Corner edge[4] = {see(0), see(1), see(2), see(3)};
  if (edge[2].y < 0) return;  // above the view
  Colours deep{};
  const Colours* near = stage_colours(kArchPalette);
  if (near)
    for (size_t i = 0; i < deep.size(); ++i) {
      const int c = (*near)[i];
      if (!(c & 0x7FFF)) { deep[i] = uint16_t(c); continue; }
      int mixed = c & 0x8000;
      for (int s = 0; s < 15; s += 5) mixed |= (((c >> s & 31) * (8 - k) + kGloom / 8 * k) / 8) << s;
      deep[i] = uint16_t(mixed);
    }
  const Glass g = picture("glass_arch", near ? &deep : nullptr);
  for (int side = 0; side < 2; ++side) {
    Corner q[4] = {edge[side], edge[side], edge[2 + side], edge[2 + side]};
    q[1].x = std::floor((edge[0].x + edge[1].x) / 2);
    q[3].x = std::floor((edge[2].x + edge[3].x) / 2);
    q[1].u = q[3].u = g.w - 1;
    q[2].v = q[3].v = g.h - 1;
    const int s = 130 * (8 - k) / 8;
    draw_glass(fb, g, q, QUAD_OVER, rgb(uint8_t(s), uint8_t(s), uint8_t(s + 12)));
  }
}

void draw_hall(Framebuffer& fb, const Hall& hall, int z) {
  if (z < kEndZ || z > kArchZ) return;
  if (!kArch.loaded() || !kArchPlaces.loaded()) return;
  if (z == kArchZ) {
    for (int k = kArches; k >= 1; --k) draw_arch(fb, hall, k);
    return;
  }
  const Corner mid = hall.see({kArchPlaces[0], kArchPlaces[1], kArchPlaces[2]});
  if (z == kPathZ) draw_path(fb, hall, mid);
  else if (z == kEndZ || z == kEndVeilZ) draw_end_wall(fb, mid, z == kEndVeilZ);
}

bool is_alive(const std::vector<int>* alive, size_t i) { return !alive || (i < alive->size() && (*alive)[i] >= 0); }

}  // namespace

// What shows past the ends of such a hall.
uint32_t chapel_hall_backdrop(const Room& room, const std::vector<int>* alive, uint32_t sky) {
  for (size_t i = 0; i < room.objects.size(); ++i)
    if (room.objects[i].name == "stained_glass_background" && is_alive(alive, i)) return rgb(kGloom, kGloom, kGloom);
  return sky;
}

// The room's halls, their priorities in [z0, z1).
void draw_chapel_halls(Framebuffer& fb, const Room& room, const std::vector<int>* alive, int cam_x, int cam_y, int z0, int z1) {
  z0 = std::max(z0, kEndZ);
  z1 = std::min(z1, kHazeZ + 1);
  if (z0 >= z1) return;
  for (int z = z0; z < z1; ++z)
    for (size_t i = 0; i < room.objects.size(); ++i) {
      const Room::Object& o = room.objects[i];
      const bool windows = o.name == "stained_glass";
      if ((!windows && o.name != "stained_glass_background") || !is_alive(alive, i)) continue;
      const Hall hall{o.x - cam_x, o.y - cam_y};
      if (windows) draw_windows(fb, hall, z);
      else draw_hall(fb, hall, z);
    }
}

}  // namespace rq
