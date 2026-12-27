// Drawing the Underground Caverns' water scenery (cavern_scenery.h), by the
// original's priorities. The pictures are the stage's own, cut from its
// texture pages (sprites.json, no4 rects "cavern"); without them falling
// water is a plain blue veil and the far scenery is left out.
#include <algorithm>
#include <cmath>
#include <string>

#include "render.h"
#include "requiem/cavern_scenery.h"
#include "requiem/game_tables.h"
#include "requiem/scylla.h"
#include "requiem/sprites.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;
extern std::string g_sprite_stage;
extern int g_screen_off;

namespace {

struct SurfaceRow { int x, width, y, bottom, drift; };
struct Box { int x, width, y, bottom; };
struct WindowRow { int left, right, top, bottom; };
struct ColumnRow { int x, y, flips; };
struct FrontRow { int x, start; };

}  // namespace
template <> struct detail::TableEntry<SurfaceRow> : detail::IntFields<SurfaceRow, 5> {};
template <> struct detail::TableEntry<Box> : detail::IntFields<Box, 4> {};
template <> struct detail::TableEntry<WindowRow> : detail::IntFields<WindowRow, 4> {};
template <> struct detail::TableEntry<ColumnRow> : detail::IntFields<ColumnRow, 3> {};
template <> struct detail::TableEntry<FrontRow> : detail::IntFields<FrontRow, 2> {};
namespace {

const GameTable<SurfaceRow> kSurfaces("cavern.surfaces", 25);
const GameTable<Box> kTints("cavern.tints", 30);
const GameTable<WindowRow> kWindows("cavern.windows", 53);
const GameTable<ColumnRow> kColumns("cavern.columns", 4);
const GameTable<int> kThreads("cavern.far_falls", 5);
const GameTable<FrontRow> kFronts("cavern.front_falls", 5);

// The pictures, in the order sprites.json lists them.
enum Pic { SURFACE = 1, WINDOW = 4, COLUMN, THREAD, NARROW, BROAD, FALL_HEAD, FALL_BODY, POUR };
constexpr int kFlow = 14;            // falling water runs through so many palettes
constexpr int kRiver = 0xB0;         // where the caverns' rivers lie, room px
constexpr int kBroadNear = 0x20;     // the near falls' palettes, from the front ones'
constexpr int kLand = 0x5B0, kMistTop = 0x3E0, kMistEnd = 0x5E0;

const CavernScenery* g_cavern = nullptr;
const ScyllaFight* g_flood = nullptr;  // Scylla's rising water moves her rooms' rows
int g_player_x = 0, g_room_width = 0;

int wrap(int v, int m) { return (v % m + m) % m; }

struct Colour { int r, g, b; };

void mix_in(Framebuffer& fb, int x, int y, Colour c, int blend) {
  const uint32_t under = fb.get(x, y);
  auto one = [&](int below, int top) {
    switch (blend) {
      case blend_mode::HALF: return (below + top) / 2;
      case blend_mode::ADD: return std::min(255, below + top);
      case blend_mode::SUB: return std::max(0, below - top);
      case blend_mode::QUARTER: return std::min(255, below + top / 4);
      default: return std::min(255, top);
    }
  };
  fb.put(x, y, rgb(uint8_t(one(red(under), c.r)), uint8_t(one(green(under), c.g)), uint8_t(one(blue(under), c.b))));
}

// One of the pictures over a box of the view, its texel for each spot given
// by `at` (dx, dy from the box's corner; the box is cut to the view first).
struct Paint {
  int pic = 0, palette = 0, blend = 0;
  int red_blue = 0x80;  // the shade of its red and blue
  bool veil = false;    // falling water: shown plain without the picture
};
template <class At>
void paint(Framebuffer& fb, const Paint& p, int x0, int y0, int w, int h, At at) {
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_cavern") : nullptr;
  const SpriteSet::Part* part = set && set->has_frame(p.pic) ? &set->frames[size_t(p.pic)].front() : nullptr;
  const auto* pal = part ? g_sprite_bank->palettes.find(part->palette + p.palette) : nullptr;
  if (!pal && !p.veil) return;
  for (int y = std::max(0, y0); y < std::min(fb.height(), y0 + h); ++y)
    for (int x = std::max(0, x0); x < std::min(fb.width(), x0 + w); ++x) {
      if (!pal) {
        mix_in(fb, x, y, {60, 80, 130}, blend_mode::HALF);
        continue;
      }
      const auto [u, v] = at(x - x0, y - y0);
      if (u < 0 || v < 0 || u >= part->w || v >= part->h) continue;
      const uint16_t raw = (*pal)[part->index[size_t(v) * size_t(part->w) + size_t(u)] & 15];
      if (!raw) continue;
      const uint32_t c = psx_rgb(raw);
      const Colour shown{red(c) * p.red_blue / 0x80, int(green(c)), blue(c) * p.red_blue / 0x80};
      mix_in(fb, x, y, shown, (raw & 0x8000) ? p.blend : 0);
    }
}
using Texel = std::pair<int, int>;

struct View {
  Framebuffer& fb;
  int x, y;       // the picture's corner, room px
  int cam;        // the original's camera (its picture is 256 wide)
};

// The pools: a tint over everything in the water, and a line of light along
// the top, sliding with the current. Where a surface ends at a fall the
// edge flutters, taking the next one's with it.
// The alcove's row of each table, which rises as it floods.
constexpr int kAlcove = 13;

void draw_tints(const View& v, const CavernScenery& c, int params) {
  for (int i = params & 0xFF, n = params >> 8; n > 0 && size_t(i) < kTints.size(); ++i, --n) {
    const Box& b = kTints[size_t(i)];
    const int top = g_flood ? g_flood->tint_y(i, b.y) : b.y - (i == kAlcove ? c.alcove : 0);
    for (int y = std::max(0, top - v.y); y < std::min(v.fb.height(), b.bottom - v.y); ++y)
      for (int x = std::max(0, b.x - v.x); x < std::min(v.fb.width(), b.x + b.width - v.x); ++x)
        mix_in(v.fb, x, y, {0, 0x10, 0x20}, blend_mode::HALF);
  }
}

void draw_surfaces(const View& v, const CavernScenery& c, int params) {
  constexpr int kSheen[4] = {0, 1, 2, 1};
  const int first = params & 0xFF, end = std::min(int(kSurfaces.size()), first + (params >> 8));
  const bool pours = c.has(CavernScenery::Pouring);
  for (int i = first; i < end; ++i) {
    const SurfaceRow& s = kSurfaces[size_t(i)];
    int left = s.x, right = s.x + s.width;
    if (pours && i + 1 < end && kSurfaces[size_t(i + 1)].x + kSurfaces[size_t(i + 1)].width == left) left += c.flutter;
    if (pours && i > first && kSurfaces[size_t(i - 1)].x == right) right += c.flutter;
    Paint p{SURFACE + kSheen[c.ticks / 10 % 4], 0, blend_mode::HALF};
    const int y = g_flood ? g_flood->surface_y(i, s.y) : s.y - (i == kAlcove ? c.alcove : 0);
    paint(v.fb, p, left - v.x, y - v.y, right - left, 1,
          [&](int dx, int) { return Texel{wrap(left + dx - s.drift * c.ticks, 126), 0}; });
  }
}

// Far off, slower than the room: light behind the gaps in the rock (it
// brightens and dims in red and blue), the columns, and threads of water.
void draw_windows(const View& v, const CavernScenery& c, int params) {
  const int beat = c.ticks & 0xFF;
  Paint p{WINDOW};
  p.red_blue = 0x80 + (beat < 0x80 ? 0 : beat < 0xC0 ? beat - 0x80 : 0xFF - beat);
  const int slide = (v.cam - 0x10) / 4 - g_screen_off, top = 0x58 - v.y / 4;
  for (int i = params & 0xFF, n = params >> 8; n > 0 && size_t(i) < kWindows.size(); ++i, --n) {
    const WindowRow& w = kWindows[size_t(i)];
    const int x = w.left - v.x, y = w.top - v.y;
    paint(v.fb, p, x, y, w.right - w.left, w.bottom - w.top,
          [&](int dx, int dy) { return Texel{wrap(slide + x + dx, 126), y + dy - top}; });
  }
}

void draw_columns(const View& v) {
  if (v.y >= kRiver) return;
  const int slide = v.cam / 2 - g_screen_off;
  for (int turn = (slide >> 8) - 1; turn * 256 - slide < v.fb.width(); ++turn)
    for (const ColumnRow& c : kColumns)
      paint(v.fb, Paint{COLUMN}, c.x + turn * 256 - slide, c.y - v.y / 2, 20, 126,
            [&](int dx, int dy) { return Texel{c.flips & 1 ? 19 - dx : dx, c.flips & 2 ? dy : 125 - dy}; });
}

void draw_threads(const View& v, int flow) {
  const int slide = v.cam * 3 / 8 - g_screen_off, top = std::max(0, 0x50 - v.y), bottom = kRiver - v.y;
  const int start = (v.y * 3 / 8 + top) % 32;
  for (int turn = (slide >> 8) - 1; turn * 256 - slide < v.fb.width(); ++turn)
    for (int x : kThreads)
      paint(v.fb, Paint{THREAD, flow, blend_mode::QUARTER}, x + turn * 256 - slide, top, 2, bottom - top,
            [&](int dx, int dy) { return Texel{dx, (start + dy) % 96}; });
}

void draw_near_fall(const View& v, const CavernScenery::Piece& p, int flow) {
  const int width = p.params ? 27 : 14, x = p.x - width / 2 - v.x;
  const Paint how{p.params ? BROAD : NARROW, flow + (p.params ? kBroadNear : 0), blend_mode::QUARTER, 0x80, true};
  paint(v.fb, how, x, 0, width, p.y - v.y, [&](int dx, int dy) { return Texel{dx, (v.y % 32 + dy) % 96}; });
}

// In front of everything, faster than the room.
void draw_front_falls(const View& v, int flow) {
  const int slide = v.cam * 5 / 4 - g_screen_off;
  for (const FrontRow& f : kFronts) {
    const int start = v.y * 5 / 4 % 32 + f.start;
    paint(v.fb, Paint{BROAD, flow, blend_mode::QUARTER}, f.x - slide, 0, 27, v.fb.height(),
          [&](int dx, int dy) { return Texel{dx, (start + dy) % 96}; });
  }
}

// The great fall down the shaft: its head once, then its body over and over.
void draw_great_fall(const View& v, int flow) {
  constexpr int kHead = 254, kX = 0xC0;
  paint(v.fb, Paint{FALL_HEAD, flow, blend_mode::HALF, 0x80, true}, kX - v.x, kRiver - v.y, 96, kHead,
        [](int dx, int dy) { return Texel{dx, dy}; });
  paint(v.fb, Paint{FALL_BODY, flow, blend_mode::HALF, 0x80, true}, kX - v.x, kRiver + kHead - v.y, 49,
        kLand - kRiver - kHead, [](int dx, int dy) { return Texel{dx, dy % 126}; });
}

// Its mist: white gathering toward the pool, thinning out to both sides,
// trembling from frame to frame.
void draw_mist(const View& v, int ticks) {
  for (int y = std::max(0, kMistTop - v.y); y < std::min(v.fb.height(), kMistEnd - v.y); ++y) {
    const int full = (y + v.y - kMistTop) * (ticks & 1 ? 19 : 18) / 40;
    for (int x = 0; x < v.fb.width(); ++x) {
      const int at = x + v.x, in = std::clamp(std::min(at - 0x20, 0x180 - at), 0, 0x60), lit = full * in / 0x60;
      if (lit > 0) mix_in(v.fb, x, y, {lit, lit, lit}, blend_mode::ADD);
    }
  }
}

// The river of room 25 over its two edges, one the other's mirror image.
void draw_pouring(const View& v, int flow) {
  const Paint how{POUR, flow, blend_mode::HALF, 0x80, true};
  paint(v.fb, how, 0x218 - v.x, kRiver - v.y, 111, 126, [](int dx, int dy) { return Texel{dx, dy}; });
  paint(v.fb, how, 0x468 - v.x, kRiver - v.y, 111, 126, [](int dx, int dy) { return Texel{110 - dx, dy}; });
}

// The way out beside the pool looks like solid rock until he walks into it:
// the dark begins just ahead of him.
void draw_dark_passage(const View& v, int player_x, int room_width) {
  constexpr int kMouth = 0x120, kTop = 0x550, kFade = 48;
  const int from = std::max(kMouth, player_x + 16);
  for (int y = std::max(0, kTop - v.y); y < std::min(v.fb.height(), kTop + 0x80 - v.y); ++y)
    for (int x = std::max(0, from - v.x); x < std::min(v.fb.width(), room_width - v.x); ++x) {
      const int in = x + v.x - from, dark = std::min(255, 255 * in / kFade), rock = in < 1 ? 0 : in < 3 ? 1 : 2;
      mix_in(v.fb, x, y, {dark, dark, dark}, blend_mode::SUB);
      mix_in(v.fb, x, y, {kCavernRock[0] * rock / 2, kCavernRock[1] * rock / 2, kCavernRock[2] * rock / 2},
             blend_mode::ADD);
    }
}

int depth_of(CavernScenery::Kind k) {
  using C = CavernScenery;
  switch (k) {
    case C::Window: return 0x18;
    case C::Threads: return 0x1A;
    case C::Columns: return 0x1C;
    case C::NearFall: return 0x62;
    case C::GreatFall: case C::Pouring: return 0x9C;
    case C::Tint: return 0x9D;
    case C::Surface: case C::Mist: return 0x9E;
    case C::FrontFalls: case C::DarkPassage: return 0xC0;
    default: return -1;
  }
}

}  // namespace

void set_cavern_scenery(const CavernScenery* c, int player_x, int room_width, const ScyllaFight* flood) {
  g_flood = flood;
  g_cavern = c && !c->pieces.empty() ? c : nullptr;
  g_player_x = player_x;
  g_room_width = room_width;
}

bool cavern_backdrop() { return g_cavern && g_cavern->has(CavernScenery::Window); }

void draw_cavern_scenery(Framebuffer& fb, int cam_x, int cam_y, int z0, int z1) {
  if (!g_cavern) return;
  using C = CavernScenery;
  const C& c = *g_cavern;
  const View v{fb, cam_x, cam_y, cam_x + g_screen_off};
  const int flow = c.ticks % kFlow;
  for (int z = z0; z < z1; ++z) {
    if (z == 0x6C || z == 0x9B)
      for (const C::Speck& s : c.specks)
        if (s.z == z)
          fb.fill_rect(int(std::floor(s.x)) - cam_x, int(std::floor(s.y)) - cam_y, s.size, s.size,
                       rgb(uint8_t(s.shade), uint8_t(s.shade), uint8_t(s.shade)));
    if (z == 0x9D)
      for (const C::Puff& p : c.puffs) draw_spray_puff(fb, p.x - cam_x, p.top - cam_y, p.foot - cam_y, p.lit_top, p.lit_foot);
    for (const C::Piece& p : c.pieces) {
      if (depth_of(p.kind) != z) continue;
      switch (p.kind) {
        case C::Window: draw_windows(v, c, p.params); break;
        case C::Threads: draw_threads(v, flow); break;
        case C::Columns: draw_columns(v); break;
        case C::NearFall: draw_near_fall(v, p, flow); break;
        case C::GreatFall: draw_great_fall(v, flow); break;
        case C::Pouring: draw_pouring(v, flow); break;
        case C::Tint: draw_tints(v, c, p.params); break;
        case C::Surface: draw_surfaces(v, c, p.params); break;
        case C::Mist: draw_mist(v, c.ticks); break;
        case C::FrontFalls: draw_front_falls(v, flow); break;
        case C::DarkPassage: draw_dark_passage(v, g_player_x, g_room_width); break;
        default: break;
      }
    }
  }
}

}  // namespace rq
