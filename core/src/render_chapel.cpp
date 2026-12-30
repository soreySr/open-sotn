// Drawing the Royal Chapel's sky and the Hippogryph's (chapel_sky.h): a dusky
// clear colour (a deep blue over the long staircase), the far land along the bottom of the view, then three
// layers of clouds laid out on flat planes, two overhead and one below,
// that drift sideways and roll toward the viewer. Each plane is a grid of
// 8 x 8 cells, 256 units square, a cloud picture or nothing in each, that
// goes on for ever; it is seen through a pinhole 256 units from the screen
// whose centre sits at the screen's middle, 160 px down. Each dot of the
// picture looks up where on the plane it falls, so the clouds reach every
// edge of a picture of any size. (The original lays each cell as two flat
// triangles, which bends the near ones and makes their dots large.) Pictures
// from the stage's texture page 15 (sprites.json rects "sky_land",
// "sky_clouds"); without them, nothing.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include "render.h"
#include "render_quad.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/chapel_sky.h"
#include "requiem/collision.h"
#include "requiem/trig.h"
#include "requiem/enemy.h"
#include "requiem/sprites.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/standin.h"

namespace rq {

extern int g_screen_off;
extern std::string g_sprite_stage;
extern const SpriteBank* g_sprite_bank;
const SpriteSet* stage_overlay_set(int n);  // render.cpp

namespace {

// Each stage keeps its own copy of the planes: three 8 x 8 grids of cloud
// numbers (0 none), then per plane its pointer, height and priority.
const GameTable<uint8_t> kGridsDai("chapel.cloud_grids", 192);
const GameTable<int16_t> kPlanesDai("chapel.cloud_planes", 12);
const GameTable<uint8_t> kGridsBo5("hippogryph.cloud_grids", 192);
const GameTable<int16_t> kPlanesBo5("hippogryph.cloud_planes", 12);

constexpr int kEye = 256;           // the pinhole's distance from the screen
constexpr int kHorizonY = 160;      // where the planes meet the distance
constexpr int kNearest = 0x1C0;     // the first row's distance
constexpr int kCell = 256, kCells = 8, kClouds = 6;
constexpr int kLandPalette = 0xC5, kCloudPalette = 0xC0;
constexpr int kBellPalette = 0x75, kRopePalette = 0x76;
constexpr int kWallPalette = 0x74, kFarWallPalette = 0xC8;
// Per plane, how far it slides each frame across and toward the viewer.
constexpr int kDrift[3][2] = {{1, 5}, {2, 3}, {0, 5}};

const ChapelSky* g_sky = nullptr;
const Room* g_stair_room = nullptr;
int g_stair_screen = 0;

}  // namespace

void set_chapel_sky(const ChapelSky* s) { g_sky = s; }

void set_stair_shade(const Room* room, int screen_x) {
  g_stair_room = room;
  g_stair_screen = screen_x;
}

uint32_t room_sky_ticks() { return g_sky ? g_sky->ticks : 0; }

bool chapel_sky_here() { return g_sky && g_sky->here; }

// cam_x: the original's camera (the room x at the original screen's left).
void draw_chapel_sky(Framebuffer& fb, int cam_x) {
  if (!chapel_sky_here()) return;
  const bool boss = g_sprite_stage == "bo5";
  const GameTable<uint8_t>& grids = boss ? kGridsBo5 : kGridsDai;
  const GameTable<int16_t>& planes = boss ? kPlanesBo5 : kPlanesDai;
  fb.fill_rect(0, 0, fb.width(), fb.height(), g_sky->night ? rgb(0x10, 0x08, 0x38) : rgb(0x30, 0x28, 0x40));
  const int off = g_screen_off;
  // The far land: one picture, repeated along the bottom 192 to 228 px down.
  if (const Framebuffer* land = stage_picture_piece("sky_land", kLandPalette, 1)) {
    const int w = land->width();
    for (int x = off - ((off + w - 1) / w) * w; x < fb.width(); x += w) {
      Corner q[4];
      q[0] = {double(x), 192, 0, 0};
      q[1] = {double(x + w), 192, w, 0};
      q[2] = {double(x), 228, 0, land->height()};
      q[3] = {double(x + w), 228, w, land->height()};
      shade_quad(fb, land, q, QUAD_OVER);
      // Below what the original shows, down to the picture's edge: mirrored.
      q[0] = {double(x), 228, 0, land->height()};
      q[1] = {double(x + w), 228, w, land->height()};
      q[2] = {double(x), 264, 0, 0};
      q[3] = {double(x + w), 264, w, 0};
      shade_quad(fb, land, q, QUAD_OVER);
    }
  }
  if (!grids.loaded() || !planes.loaded() || !stage_picture_piece("sky_clouds", kCloudPalette, 1)) return;
  const Framebuffer* clouds[kClouds] = {};
  for (int k = 0; k < kClouds; ++k) clouds[k] = stage_picture_piece("sky_clouds", kCloudPalette, k + 1);
  // The lower plane (priority 0x18) goes behind the other two (0x1C).
  int order[3] = {0, 1, 2};
  std::stable_sort(order, order + 3, [&](int a, int b) { return planes[size_t(a * 4 + 3)] < planes[size_t(b * 4 + 3)]; });
  for (int p : order) {
    const int height = planes[size_t(p * 4 + 2)];
    const uint32_t t = g_sky->ticks;
    const int roll = int(uint16_t(t * uint32_t(kDrift[p][1])));
    // The plane's sideways place: the clouds object on the original screen.
    const int across = ((g_sky->anchor_x - cam_x + int(t * uint32_t(kDrift[p][0]))) % 0x800 + 0x800) % 0x800;
    for (int y = 0; y < fb.height(); ++y) {
      // How far off this line of the picture sees the plane, and on which row
      // of its cells. One nearer than the first is seen only above what the
      // original shows of its picture; it goes on there with the grid.
      const double down = y + 0.5 - kHorizonY;
      if (down * height <= 0) continue;  // the other side of the horizon
      const double z = height * kEye / down, depth = z - kNearest, rows = (depth + roll % kCell) / kCell;
      const int row = int(std::floor(rows));
      if (row >= kCells) continue;
      const uint8_t* line = &grids[size_t(p * kCells * kCells + ((row + roll / kCell) & (kCells - 1)) * kCells)];
      // The nearer, the brighter.
      auto light = [&](int fade) { return std::max(0, int(0x80000 - depth * fade) >> 12); };
      const int r = light(0xA0), g = light(0xB0), b = light(0x80);
      for (int x = 0; x < fb.width(); ++x) {
        const double cells = ((x + 0.5 - off - ORIGINAL_SCREEN_W / 2) * z / kEye - across) / kCell + 0.5;
        const double cell = std::floor(cells);
        const int cloud = line[int(cell) & (kCells - 1)];
        const Framebuffer* pic = cloud >= 1 && cloud <= kClouds ? clouds[cloud - 1] : nullptr;
        if (!pic) continue;
        const uint32_t c = pic->get(int((cells - cell) * pic->width()), int((rows - row) * pic->height()));
        if (!(c >> 24)) continue;
        auto lit = [](int v, int by) { return uint8_t(std::min(255, v * by / 0x80)); };
        fb.put(x, y, rgb(lit(red(c), r), lit(green(c), g), lit(blue(c), b)));
      }
    }
  }
}

namespace {

// One part of a picture, coloured, as a picture of its own.
Framebuffer part_picture(const SpriteSet::Part& p, int palette) {
  Framebuffer pic(std::max(1, p.w), std::max(1, p.h));
  for (int y = 0; y < pic.height(); ++y)
    for (int x = 0; x < pic.width(); ++x) pic.put(x, y, 0);
  const auto* colours = g_sprite_bank ? g_sprite_bank->palettes.find(palette) : nullptr;
  if (!colours) return pic;
  for (int y = 0; y < p.h; ++y)
    for (int x = 0; x < p.w; ++x) {
      const uint8_t i = p.index[size_t(y * p.w + x)];
      if (i) pic.put(x, y, psx_rgb((*colours)[i & 15]));
    }
  return pic;
}

}  // namespace

void draw_stretched_picture(Framebuffer& fb, int set_number, int frame, int palette, const int (&x)[4], const int (&y)[4],
                            uint32_t flat, int cam_x, int cam_y) {
  const SpriteSet* set = stage_overlay_set(set_number);
  if (!set || !set->has_frame(frame)) {
    draw_picture_quad(fb, nullptr, x, y, {0, 1, 0, 1}, {0, 0, 1, 1}, flat, cam_x, cam_y);
    return;
  }
  const Framebuffer pic = part_picture(set->frames[size_t(frame)][0], palette);
  const int w = pic.width(), h = pic.height();
  draw_picture_quad(fb, &pic, x, y, {0, w, 0, w}, {0, 0, h, h}, flat, cam_x, cam_y);
}

void draw_embers(Framebuffer& fb, const std::vector<int>& at, int lost, int cam_x, int cam_y) {
  const int r = std::max(0, 224 - lost), g = std::max(0, 160 - lost), b = std::max(0, 136 - lost);
  for (size_t i = 0; i + 3 <= at.size(); i += 3) {
    const int sx = at[i] - cam_x, sy = at[i + 1] - cam_y;
    if (sx < 0 || sy < 0 || sx >= fb.width() || sy >= fb.height()) continue;
    const uint32_t was = fb.get(sx, sy);
    fb.put(sx, sy, rgb(std::min(255, red(was) + r), std::min(255, green(was) + g), std::min(255, blue(was) + b)));
  }
}

namespace {

// A Bone Pillar's breath: its picture stretched along a slant away from the
// skull, up and right from the upper one, down and left from the lower. The
// flame has a set to itself (the pillar's own, 5, has the skulls in the frames
// of the same numbers), brought by the importer's `stretched_sets`.
constexpr int kBreathSet = 6;
void draw_breath(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  static constexpr int kUpX[4] = {48, -4, 64, 4}, kUpY[4] = {-96, -8, -32, 8};
  static constexpr int kDownX[4] = {-64, -4, -48, 4}, kDownY[4] = {0, -8, 64, 8};
  int x[4], y[4];
  for (int k = 0; k < 4; ++k) {
    x[k] = fx_floor(e.x) + (e.flip ? kUpX[k] : kDownX[k]);
    y[k] = fx_floor(e.y) + (e.flip ? kUpY[k] : kDownY[k]);
  }
  draw_stretched_picture(fb, kBreathSet, e.frame, e.pal2, x, y, rgb(230, 120, 40), cam_x, cam_y);
}

// The ring of spikes behind a pillar's ball, 32 px across.
void draw_spike_ring(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int l = fx_floor(e.x) - 15, t = fx_floor(e.y) - 16;
  draw_stage_quad(fb, "spike_ring", e.alpha, {l, l + 32, l, l + 32}, {t, t, t + 32, t + 32}, {0, 31, 0, 31},
                  {0, 0, 31, 31}, rgb(150, 150, 160), cam_x, cam_y);
}

// A line added in, its colour going from (r0, g0, b0) at one end to
// (r1, g1, b1) at the other.
void add_line(Framebuffer& fb, int x0, int y0, int x1, int y1, const int (&c0)[3], const int (&c1)[3]) {
  const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
  for (int k = 0; k <= n; ++k) {
    const int x = x0 + (n ? (x1 - x0) * k / n : 0), y = y0 + (n ? (y1 - y0) * k / n : 0);
    if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) continue;
    const uint32_t was = fb.get(x, y);
    auto mix = [&](int i, int under) { return std::min(255, under + (n ? c0[i] + (c1[i] - c0[i]) * k / n : c0[i])); };
    fb.put(x, y, rgb(mix(0, red(was)), mix(1, green(was)), mix(2, blue(was))));
  }
}

const GameTable<int16_t> kGirlSpirits("dai.girl_spirits", 30);

// The Hunting Girl's spirit, a picture added in at its brightness, mirrored
// with her; and her sword's streaks. The spirit has colours of its own, just
// before hers, and keeps them while a blow makes her flash.
void draw_girl(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.alpha > 0 && e.pal2 > 0 && kGirlSpirits.loaded()) {
    const size_t k = size_t(std::clamp(e.alpha - 1, 0, 4)) * 6;
    const int w = kGirlSpirits[k + 2], h = kGirlSpirits[k + 3];
    const int near_x = fx_floor(e.x) - cam_x + (e.flip ? -kGirlSpirits[k + 4] : kGirlSpirits[k + 4]);
    const int top = fx_floor(e.y) - cam_y + kGirlSpirits[k + 5];
    const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_girl_spirit") : nullptr;
    if (set && set->has_frame(e.alpha)) {
      SpriteDraw d;
      d.palette = 0x8000 | ((e.hit_effect ? e.hit_effect : e.palette) - 1);
      d.flip = e.flip;
      d.blend = blend_mode::ADD;
      d.opacity = e.pal2;
      draw_sprite(fb, g_sprite_bank->palettes, *set, e.alpha, e.flip ? near_x - 1 : near_x, top, d);
    } else {
      const int l = e.flip ? near_x - w : near_x;
      draw_picture_quad(fb, nullptr, {l, l + w, l, l + w}, {top, top, top + h, top + h}, {0, w, 0, w}, {0, 0, h, h},
                        rgb(e.pal2 / 2, e.pal2 / 2, e.pal2), 0, 0, e.pal2, true);
    }
  }
  for (size_t i = 0; i + 8 <= e.path.size(); i += 8) {
    const int* l = &e.path[i];
    const int lit[3] = {l[5], l[6], l[7]};
    add_line(fb, l[0] - cam_x, l[1] - cam_y, l[2] - cam_x, l[3] - cam_y, lit, lit);
  }
}

}  // namespace

// A chapel bell: the cap it hangs from, the rope's pieces, then the knob
// and the bell's two halves (the right one the left mirrored), turned with
// the rope's last piece about where it ends.
void draw_chapel_bell(Framebuffer& fb, const Mechanism& m, int cam_x, int cam_y) {
  const BellShape s = bell_shape(m);
  if (s.edge.size() < 2) return;
  const int x = fx_floor(m.x), y = fx_floor(m.y);
  const uint32_t rope = rgb(150, 110, 60), brass = rgb(190, 150, 60);
  draw_stage_quad(fb, "bell_cap", kRopePalette, {x - 16, x + 16, x - 16, x + 16}, {y - 10, y - 10, y + 14, y + 14},
                  {0, 32, 0, 32}, {0, 0, 24, 24}, rope, cam_x, cam_y);
  for (size_t k = 2; k + 1 < s.edge.size(); k += 2) {
    const auto &a = s.edge[k - 2], &b = s.edge[k - 1], &c = s.edge[k], &d = s.edge[k + 1];
    draw_stage_quad(fb, "bell_rope", kRopePalette, {a.x, b.x, c.x, d.x}, {a.y, b.y, c.y, d.y}, {0, 8, 0, 8},
                    {0, 0, s.length, s.length}, rope, cam_x, cam_y);
  }
  const int cs = icos(s.turn), sn = isin(s.turn);
  auto at = [&](int px, int py, int& ox, int& oy) {
    ox = s.end_x + ((px * cs - py * sn) >> 12);
    oy = s.end_y + ((px * sn + py * cs) >> 12);
  };
  auto piece = [&](const char* name, int pal, const int (&px)[4], const int (&py)[4], const int (&u)[4],
                   const int (&v)[4], uint32_t flat) {
    int qx[4], qy[4];
    for (int k = 0; k < 4; ++k) at(px[k], py[k], qx[k], qy[k]);
    draw_stage_quad(fb, name, pal, qx, qy, u, v, flat, cam_x, cam_y);
  };
  piece("bell_knob", kRopePalette, {-16, 16, -16, 16}, {0, 0, 26, 26}, {0, 32, 0, 32}, {0, 0, 26, 26}, brass);
  piece("bell", kBellPalette, {-50, 0, -50, 0}, {26, 26, 128, 128}, {0, 47, 0, 47}, {0, 0, 96, 96}, brass);
  piece("bell", kBellPalette, {50, 0, 50, 0}, {26, 26, 128, 128}, {0, 47, 0, 47}, {0, 0, 96, 96}, brass);
}

namespace {

// The outside of a hall beside a tower, a run of panels of one kind.
struct HallRun {
  int from, end, way;  // where it starts, where the original's panels end, and which way it runs (1 or -1)
  int top, bottom;
};
HallRun hall_run(bool near_wall, int x, int y, int params) {
  if (near_wall) return {x, params ? x + 144 : x - 144, params ? 1 : -1, y, y + 96};
  const int way = (params & 0x100) ? -1 : 1;
  return {x, x + way * 3 * 61, way, y, y + (params & 0xF) * 61};
}

// Whether the room's own tiles show anything in column tx of the run's rows.
bool tiles_there(const Room& room, int tx, const HallRun& h) {
  const auto shows = [&](const std::vector<uint16_t>& ids, int w, int rows) {
    if (ids.empty() || tx >= w) return false;
    for (int ty = std::max(h.top, 0) / 16; ty <= (h.bottom - 1) / 16 && ty < rows; ++ty)
      if (const uint32_t* t = room.tiles->tile(ids[size_t(ty) * size_t(w) + size_t(tx)]); t && std::any_of(t, t + 256, [](uint32_t c) { return c >> 24; }))
        return true;
    return false;
  };
  if (!room.tiles) return false;
  return shows(room.fg, room.width, room.height) || (room.bg_scroll_mode == 1 && shows(room.bg, room.bg_width, room.bg_height));
}

// How far such a run goes. The original's panels reach past its own screen's
// side and no farther; a wider picture sees their end, in mid-air. There the
// hall goes on, up to the room's next tiles (another tower), the panels that
// come from there, or the room's end. An end well inside the original's
// screen is one it shows, and stays.
int hall_end(const Room* room, const HallRun& h, bool near_wall, int cam_x) {
  constexpr int kShown = 32;  // he comes in past the tower's edge by less
  const int screen = cam_x + g_screen_off;
  if (!room || (h.way > 0 ? screen + ORIGINAL_SCREEN_W - h.end : h.end - screen) > kShown) return h.end;
  int stop = h.way > 0 ? room->pixel_width() : 0;
  for (const Room::Object& o : room->objects) {
    if (o.name != (near_wall ? "castle_wall_1" : "castle_wall_2")) continue;
    const HallRun other = hall_run(near_wall, o.x, o.y, o.params);
    if (other.way == h.way || other.top >= h.bottom || other.bottom <= h.top || (other.from - h.from) * h.way <= 0) continue;
    if (h.way < 0) return h.end;  // the one that runs right fills what is between
    stop = std::min(stop, other.end);
  }
  for (int tx = (h.way > 0 ? h.end : h.end - 1) >> 4; tx >= 0 && tx < room->width; tx += h.way)
    if (tiles_there(*room, tx, h)) {
      stop = h.way > 0 ? std::min(stop, tx * 16) : std::max(stop, tx * 16 + 16);
      break;
    }
  return h.way > 0 ? std::max(stop, h.end) : std::min(stop, h.end);
}

// Where the ground starts in the room's column x, looking down from y: he can
// stand there. The room's bottom when there is none.
int ground_below(const Room& room, int x, int y) {
  for (int at = std::max(0, y >> 4) * 16 + 8; at < room.pixel_height(); at += 16) {
    const Collider c = classify(room, x, at);
    if (c.effects & (fx_bits::SOLID | fx_bits::FROM_ABOVE)) return at + c.top;
  }
  return room.pixel_height();
}

// The dark under the long staircase, behind the room's tiles, which end in
// steps some way below the stairs. The original lays a flat brown wedge on
// its screen: from a point near the bottom, up to the right edge, higher by
// `high` while Alucard is in the screen's top half. What a larger picture
// sees past that screen goes on from it: to the right as steep as the stairs
// (1 px up for each px across), but never above the ground there; and down
// to the picture's bottom, short of which the wedge ended.
void draw_stair_shade(Framebuffer& fb, int high, int cam_x, int cam_y) {
  constexpr int kPoint = 104, kPointY = 232, kEdgeY = 112;
  constexpr int kThick = 160;  // the stairs can be this far over the wedge
  const uint32_t brown = psx_rgb(uint16_t(64 >> 3 | 56 >> 3 << 5 | 48 >> 3 << 10));  // (the tiles' own brown)
  for (int sx = 0; sx < fb.width(); ++sx) {
    const int x = sx - g_stair_screen;  // on the original's screen
    int top = kPointY + kPoint - x;
    if (x >= ORIGINAL_SCREEN_W) {
      top = kEdgeY - high - (x - ORIGINAL_SCREEN_W);
      if (g_stair_room) top = std::max(top, ground_below(*g_stair_room, cam_x + sx, cam_y + top - kThick) - cam_y);
    } else if (x >= kPoint) {
      top = kPointY - (x - kPoint) * (kPointY - kEdgeY + high) / (ORIGINAL_SCREEN_W - kPoint);
    }
    fb.fill_rect(sx, top, 1, fb.height() - top, brown);
  }
}

}  // namespace

// The chapel's pictures only. The near castle wall: panels running out from x
// (left, or right for parameter 1), 80 px and then 64, from one strip of the
// stage's page whose picture comes again every 64 px; either way its columns
// 1 to 80, the last one outermost first. The far wall: rows (the low nibble)
// of 61 px squares running right, or left for 0x100. The original has two
// panels of the one and three squares a row of the other; see hall_end. And
// the staircase's shade. room: the one drawn.
void draw_chapel_scenery(Framebuffer& fb, const Mechanism& m, const Room* room, int cam_x, int cam_y) {
  const int x = fx_floor(m.x), y = fx_floor(m.y);
  const uint32_t stone = rgb(90, 90, 110);
  if (m.kind == Mechanism::Kind::ChWall1 || m.kind == Mechanism::Kind::ChWall2) {
    const bool near_wall = m.kind == Mechanism::Kind::ChWall1;
    const HallRun h = hall_run(near_wall, x, y, m.params);
    const int end = hall_end(room, h, near_wall, cam_x);
    const int rows = near_wall ? 1 : m.params & 0xF, high = near_wall ? 96 : 61;
    for (int from = h.from; (end - from) * h.way > 0;) {
      const int whole = !near_wall ? 61 : from == h.from ? 80 : 64;
      const int width = std::min(whole, (end - from) * h.way), to = from + h.way * width;
      const int u0 = near_wall ? whole + 1 : 0, u1 = near_wall ? u0 - width : width;
      if (std::max(from, to) > cam_x && std::min(from, to) < cam_x + fb.width())
        for (int r = 0; r < rows; ++r) {
          const int t = y + r * high, b = t + high;
          draw_stage_quad(fb, near_wall ? "castle_wall_1" : "castle_wall_2", near_wall ? kWallPalette : kFarWallPalette,
                          {from, to, from, to}, {t, t, b, b}, {u0, u1, u0, u1}, {0, 0, high, high}, stone, cam_x, cam_y);
        }
      from = to;
    }
    return;
  }
  draw_stair_shade(fb, m.count, cam_x, cam_y);
}

namespace {

// Light added to what is there (the original's additive lines and tiles).
void add_light(Framebuffer& fb, int x, int y, int r, int g, int b) {
  if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  const uint32_t q = fb.get(x, y);
  fb.put(x, y, rgb(uint8_t(std::min(255, red(q) + r)), uint8_t(std::min(255, green(q) + g)),
                   uint8_t(std::min(255, blue(q) + b))));
}
// The Hippogryph's death (hippogryph.cpp keeps its numbers in e.path): two
// beams out along the floor, then rays wheeling out from it and sparks
// flying off, shrinking.
void draw_hippogryph_death(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int x = fx_floor(e.x) - cam_x, y = fx_floor(e.y) - cam_y;
  if (e.step_s == 4 && e.path.size() >= 2) {
    static constexpr int kNear[3] = {0x80, 0x60, 0x60}, kFar[3] = {0x40, 0x20, 0x20};
    add_line(fb, x, y, x + e.path[0], y, kNear, kFar);
    add_line(fb, x, y, x + e.path[1], y, kNear, kFar);
    return;
  }
  constexpr int RAYS = 31, SPARKS = 80, SPARK_AT = 2 + RAYS;
  if ((e.step_s != 6 && e.step_s != 7) || e.path.size() < size_t(SPARK_AT + SPARKS * 6)) return;
  for (int k = 0; k < SPARKS; ++k) {
    const int* s = &e.path[size_t(SPARK_AT + k * 6)];
    const int size = s[5] > 0x30 ? 0 : s[5] > 0x20 ? 1 : 2;
    for (int dy = 0; dy < size; ++dy)
      for (int dx = 0; dx < size; ++dx) add_light(fb, fx_floor(s[0]) - cam_x + dx, fx_floor(s[1]) - cam_y + dy, 0x70, 0x70, 0x70);
  }
  const int dim = e.step_s == 7 ? e.alpha : 0;
  const int c0[3] = {std::max(0, 0x60 - dim * 2), std::max(0, 0x40 - dim), std::max(0, 0x40 - dim)};
  static constexpr int kTip[3] = {0x10, 8, 8};
  for (int k = 0; k < RAYS; ++k) {
    const int turn = (k << 7) + e.timer * 16, len = fx_floor(e.path[size_t(2 + k)]);
    add_line(fb, x, y, x + ((len * icos(turn)) >> 12), y + ((len * isin(turn)) >> 12), c0, kTip);
  }
}

}  // namespace

// The short cut's block and statue (chapel_shortcut.cpp): frames 1 and 2 of
// the stage's own objects. Without the pictures, the block, its ledge and the
// statue as boxes where they stand or are hit.
void draw_chapel_shortcut(Framebuffer& fb, const Mechanism& m, int sx, int sy) {
  if (const SpriteSet* set = stage_overlay_set(1); set && set->has_frame(1) && set->has_frame(2)) {
    if (m.frame) draw_sprite(fb, g_sprite_bank->palettes, *set, m.frame, sx, sy, SpriteDraw{});
    return;
  }
  const bool statue = m.kind == Mechanism::Kind::ShStatue;
  const int x = sx + (statue ? m.box_dx : m.solid_dx), y = sy + (statue ? m.box_dy : m.solid_dy);
  const int hw = statue ? m.half_w : m.solid_w, hh = statue ? m.half_h : m.solid_h;
  draw_standin(fb, x - hw, y - hh, hw * 2, hh * 2, Standin::Platform);
}

void draw_chapel_after(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.kind == EnemyKind::Hippogryph && e.step == 36) draw_hippogryph_death(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::HuntingGirl) draw_girl(fb, e, cam_x, cam_y);
}

// The confessional's curtains, gathered up to one side until a wicked ghost
// draws its own; the foot shakes as the blades come. They hang in front of
// Alucard, and of the blades and splinters that come out through the screen
// (CURTAIN_Z), though the ghosts themselves are behind him.
void draw_confessional_curtains(Framebuffer& fb, const std::vector<const Enemy*>& order, int cam_x, int cam_y) {
  for (const Enemy* e : order) {
    if (e->kind != EnemyKind::ConfessionalGhost || e->step <= 0 || e->gone) continue;
    const int l = e->aux_y, r = e->aux_state, t = e->spin, sh = e->delay;
    draw_stage_quad(fb, "curtain", e->palette - ((e->params & 0x100) ? 5 : 0) + 3, {l, r, l + sh, r + sh}, {t, t, t + 64, t + 64}, {0, 39, 0, 39},
                    {0, 0, 64, 64}, rgb(120, 40, 50), cam_x, cam_y);
  }
}

bool draw_chapel_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  switch (e.kind) {
    case EnemyKind::BonePillarFire:
      if (e.step >= 3) draw_embers(fb, e.path, e.life, cam_x, cam_y);  // (its last picture stays the frame between)
      else draw_breath(fb, e, cam_x, cam_y);
      return true;
    case EnemyKind::BonePillarBall:
      if (e.alpha) draw_spike_ring(fb, e, cam_x, cam_y);
      return false;
    default:
      return false;
  }
}

}  // namespace rq
