// Placeholder software renderer.
//
// Everything here is drawn procedurally so the project has zero art assets of
// its own yet. Once the asset extractor exists, tiles and sprites will come
// from texture pages and palettes instead, but the rule stays the same: the
// core draws into a Framebuffer, and platforms only display it.
#include "render.h"

#include <utility>

#include "requiem/longer_layer.h"
#include "requiem/widen.h"
#include "requiem/fx_draw.h"
#include "requiem/frame_times.h"
#include "requiem/frozen_shade.h"
#include "requiem/game_tables.h"
#include "requiem/standin.h"
#include "requiem/succubus.h"
#include "requiem/twin_boss.h"
#include "requiem/doppelganger.h"

#include "requiem/scenery.h"
#include "requiem/pine_trees.h"
#include "requiem/castle_bridge.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <vector>

#include "requiem/collision.h"
#include "requiem/font.h"
#include "requiem/trig.h"
#include "render_quad.h"
#include "requiem/after_images.h"
#include "requiem/hero_lights.h"
#include "requiem/transform_fx.h"
#include "requiem/water_effects.h"
#include "requiem/red_door.h"
#include "requiem/death_encounter.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/marble_sky.h"
#include "requiem/status.h"
#include <cstdio>
#include <string>

namespace rq {

extern const SpriteBank* g_sprite_bank;  // defined below
extern std::string g_sprite_stage;
const SpriteSet* stage_overlay_set(int n);

// Where the original's screen sits in the picture (set_screen_offset).
int g_screen_off = 0;
const std::vector<RoomForeground>* g_room_fgs = nullptr;  // set per frame (set_room_foregrounds)
const std::map<int, ObjectSprites>* g_shared_sets = nullptr;
namespace {

uint32_t hash32(uint32_t v) {
  v ^= v >> 16; v *= 0x7feb352d; v ^= v >> 15; v *= 0x846ca68b; v ^= v >> 16;
  return v;
}

uint32_t lerp_color(uint32_t a, uint32_t b, int t, int n) {
  auto ch = [&](uint8_t x, uint8_t y) { return uint8_t(x + (int(y) - int(x)) * t / n); };
  return rgb(ch(red(a), red(b)), ch(green(a), green(b)), ch(blue(a), blue(b)));
}

void draw_background(Framebuffer& fb, int cam_x, int cam_y) {
  const uint32_t top = rgb(22, 12, 38), bottom = rgb(6, 4, 12);
  for (int y = 0; y < fb.height(); ++y) fb.fill_rect(0, y, fb.width(), 1, lerp_color(top, bottom, y, fb.height()));

  // Moon (barely moves: very distant).
  const int mx = 196 - cam_x / 32, my = 44 - cam_y / 32, r = 16;
  for (int dy = -r; dy <= r; ++dy)
    for (int dx = -r; dx <= r; ++dx) {
      int d2 = dx * dx + dy * dy;
      if (d2 <= r * r) fb.put(mx + dx, my + dy, d2 > (r - 2) * (r - 2) ? rgb(190, 180, 150) : rgb(226, 218, 192));
    }

  // Far silhouette of spires at 1/4 scroll speed.
  const uint32_t sil = rgb(30, 20, 46);
  const int scroll = cam_x / 4;
  for (int sx = 0; sx < fb.width(); ++sx) {
    int wx = sx + scroll;
    int seg = wx / 20, local = ((wx % 20) + 20) % 20;
    uint32_t h = hash32(uint32_t(seg) * 2654435761u);
    int height = 50 + int(h % 70);
    int spire_half = 3 + int((h >> 8) % 4);
    int dist = local < 10 ? 10 - local : local - 9;  // distance from segment centre
    int col_top = fb.height() - height;
    if (dist > spire_half) col_top += 18 + int((h >> 12) % 20);   // lower walls between spires
    else col_top -= (spire_half - dist) * 3;                       // pointed roof
    col_top -= cam_y / 8;
    for (int y = col_top < 0 ? 0 : col_top; y < fb.height(); ++y) fb.put(sx, y, sil);
  }
}

// The stand-in backdrops a room can name instead of the sky (Room::backdrop):
// a plain wall of dark blocks just behind the room (scrolling with it), or
// two rows of arches, the far one at a quarter of the room's scroll and the
// near one at half, for rooms with depth.
void draw_backdrop(Framebuffer& fb, const std::string& kind, int cam_x, int cam_y) {
  if (kind == "wall") {
    fb.fill_rect(0, 0, fb.width(), fb.height(), rgb(24, 26, 34));
    const uint32_t line = rgb(16, 17, 24);
    for (int y = 0; y < fb.height(); ++y) {
      const int wy = y + cam_y;
      const bool joint = ((wy % 16) + 16) % 16 == 0;
      for (int x = 0; x < fb.width(); ++x) {
        const int wx = x + cam_x + ((((wy / 16) % 2) + 2) % 2) * 16;
        if (joint || ((wx % 32) + 32) % 32 == 0) fb.put(x, y, line);
      }
    }
    return;
  }
  const uint32_t top = rgb(10, 14, 24), bottom = rgb(4, 6, 10);
  for (int y = 0; y < fb.height(); ++y) fb.fill_rect(0, y, fb.width(), 1, lerp_color(top, bottom, y, fb.height()));
  // A row of arches: piers `pier` wide every `span` px, the arch's opening
  // a half circle from `spring` px down; dark stone, the openings left clear.
  auto arches = [&](int scroll_x, int scroll_y, int span, int pier, int spring, uint32_t c) {
    const int r = (span - pier) / 2;
    for (int y = 0; y < fb.height(); ++y) {
      const int wy = y + scroll_y;
      for (int x = 0; x < fb.width(); ++x) {
        const int lx = ((x + scroll_x) % span + span) % span;
        bool open = false;
        if (lx >= pier) {
          const int dx = lx - pier - r, ly = ((wy % 256) + 256) % 256;
          open = ly >= spring || dx * dx + (ly - spring) * (ly - spring) <= r * r;
          if (ly >= 200) open = false;  // the wall under the arches
        }
        if (!open) fb.put(x, y, c);
      }
    }
  };
  arches(cam_x / 4, cam_y / 4, 96, 24, 120, rgb(18, 22, 32));
  arches(cam_x / 2, cam_y / 2 + 40, 128, 32, 96, rgb(28, 32, 44));
}

// Tiles are drawn straight from collision: every pixel is classified the way
// the player's sensors see it, so what you see is exactly what you collide
// with. (Real tile graphics come later, from the extracted assets.)
void draw_tile(Framebuffer& fb, const Room& room, int tx, int ty, int sx, int sy) {
  using namespace fx_bits;
  if (room.code(tx, ty) == 0) return;
  for (int ly = 0; ly < TILE_SIZE; ++ly) {
    for (int lx = 0; lx < TILE_SIZE; ++lx) {
      const int px = tx * TILE_SIZE + lx, py = ty * TILE_SIZE + ly;
      const uint32_t e = classify(room, px, py).effects;
      uint32_t c;
      if (e & HURT) {
        const int d = lx % 4 < 2 ? lx % 4 : 3 - lx % 4;
        if (ly < 12 - d * 10) continue;
        c = ly > 13 ? rgb(70, 70, 80) : rgb(200, 200, 215);
      } else if (e & MIST_ONLY) {
        if (!(lx % 4 == 1 || ly == 0 || ly == 15)) continue;
        c = rgb(120, 120, 135);
      } else if (e & FROM_ABOVE) {
        c = (py & 15) == 0 ? rgb(156, 108, 62) : rgb(116, 76, 42);
      } else if (e & WATER) {
        const uint32_t under = fb.get(sx + lx, sy + ly);
        c = rgb(uint8_t(red(under) / 2), uint8_t(green(under) / 2 + 30), uint8_t(blue(under) / 2 + 90));
      } else if (e & SOLID) {
        const bool edge = !(classify(room, px, py - 1).effects & SOLID);  // top surface
        const int bx = (ly < 8) ? lx : (lx + 8) % 16;
        const bool mortar = ly == 0 || ly == 8 || bx == 0;
        if (edge) c = rgb(104, 108, 136);
        else if (!(e & SIDE)) c = rgb(84, 86, 110);  // floor you can't bump into sideways
        else c = mortar ? rgb(30, 30, 44) : ((hash32(uint32_t(py * 4096 + px)) & 15) == 0 ? rgb(48, 50, 70) : rgb(62, 64, 88));
      } else {
        continue;
      }
      fb.put(sx + lx, sy + ly, c);
    }
  }
}

// The player as a plain box covering the collision body (sensors from 22 px
// above to 24 px below the centre, 7 px either side), with a notch showing
// which way it faces. Crouching draws the lower half; state sets the colour.
// Stand-in figure for the player when the original's animation data is
// loaded: a plain capsule filling the current frame's box (so it grows,
// shrinks and shifts with every pose exactly as the original's frames do),
// a darker outline, and a small bright notch on the side being faced.
// Deliberately abstract: it shows size, position and facing, not a likeness.
// The box and picture lists for the set the current animation draws from
// (the wolf's frames are drawn piece by piece, by draw_wolf).
const std::vector<PlayerAnimData::Box>* frame_boxes(const PlayerAnimData& d, FrameSet set) {
  if (set == FrameSet::Bat) return &d.bat_frames;
  if (set == FrameSet::Alucard) return &d.frames;
  return nullptr;
}
const std::vector<PlayerAnimData::Picture>* frame_pictures(const PlayerAnimData& d, FrameSet set) {
  if (set == FrameSet::Bat) return &d.bat_pictures;
  if (set == FrameSet::Alucard) return &d.pictures;
  return nullptr;
}

// The bat's frames sit lower by the drift still to come after changing from
// a crouch, so the picture stays put while the body sinks into place (the
// original rewrites the frame's offset each frame the same way).
int frame_drop(const Player& pl, FrameSet set) { return set == FrameSet::Bat ? pl.bat_drift : 0; }

bool draw_player_standin(Framebuffer& fb, const Player& pl, int cx, int cy) {
  const PlayerAnimData* d = pl.anim.data;
  const int f = pl.anim.frame();
  const FrameSet set = frame_set_of(pl.anim.anim);
  const auto* boxes = d ? frame_boxes(*d, set) : nullptr;
  if (!boxes || f < 0 || f >= int(boxes->size()) || (*boxes)[size_t(f)].w <= 0) return false;
  PlayerAnimData::Box b = (*boxes)[size_t(f)];
  b.y = int16_t(b.y + frame_drop(pl, set));
  const int x0 = pl.facing_left ? cx - b.x - b.w + 1 : cx + b.x;
  const int y0 = cy + b.y;
  const bool stone = pl.state == PlayerState::Stone;  // grey while turned to stone
  const uint32_t fill = stone ? rgb(150, 150, 150) : rgb(70, 150, 170), edge = rgb(20, 50, 60), mark = rgb(240, 230, 140);
  const int r = b.w < 8 || b.h < 8 ? 1 : 3;  // rounded corners
  for (int y = 0; y < b.h; ++y)
    for (int x = 0; x < b.w; ++x) {
      const int dx = x < r ? r - x : (x >= b.w - r ? x - (b.w - r - 1) : 0);
      const int dy = y < r ? r - y : (y >= b.h - r ? y - (b.h - r - 1) : 0);
      if (dx * dx + dy * dy > r * r) continue;
      const bool border = x == 0 || y == 0 || x == b.w - 1 || y == b.h - 1 || (dx * dx + dy * dy > (r - 1) * (r - 1) && (dx || dy));
      fb.put(x0 + x, y0 + y, border ? edge : fill);
    }
  // Facing notch, a third of the way down the box.
  const int ny = y0 + b.h / 3;
  const int nx = pl.facing_left ? x0 + 1 : x0 + b.w - 3;
  fb.fill_rect(nx, ny, 2, 3, mark);
  return true;
}

// Set while his picture is wanted for its shape and palette entries only (the
// light on him, draw_hero_lights): each pixel is then 0xFF0000 + its entry.
bool g_shape_only = false;
// The palette his pictures are drawn in (his double has one of its own).
int g_hero_palette = 0x100;
// The current frame's picture from your disc, placed in the frame's box and
// mirrored when facing left.
extern const HeroEffects* g_hero_effects;  // what flies off him (set_hero_effects)
const HeroEffects::Statue* cracks_on(const Player& pl) {
  const bool statue = pl.anim.anim == Anim::StoneA || pl.anim.anim == Anim::StoneB || pl.anim.anim == Anim::StoneCrouched;
  return statue && g_hero_effects && !g_hero_effects->statues.empty() ? &g_hero_effects->statues[0] : nullptr;
}

bool draw_player_picture(Framebuffer& fb, const Player& pl, int cx, int cy, FrameSet set, int f) {
  const PlayerAnimData* d = pl.anim.data;
  const auto* pics = d ? frame_pictures(*d, set) : nullptr;
  const auto* boxes = d ? frame_boxes(*d, set) : nullptr;
  if (!pics || f < 0 || f >= int(pics->size()) || (*pics)[size_t(f)].w <= 0) return false;
  const PlayerAnimData::Box b = (*boxes)[size_t(f)];
  const PlayerAnimData::Picture& pic = (*pics)[size_t(f)];
  const int x0 = pl.facing_left ? cx - b.x - b.w + 1 : cx + b.x;
  const int y0 = cy + b.y + frame_drop(pl, set);
  // His sixteen colours as they are now: the cloak he wears and the glow of
  // his eyes change palette 0x100 while he plays; turned to stone it is the
  // stone palette instead. (Without your disc's colours: the picture's own.)
  std::array<uint32_t, 16> now{};
  const bool indexed = pic.index.size() == pic.pixels.size();
  const auto* colours = indexed && g_sprite_bank ? g_sprite_bank->palettes.find(pl.tint ? pl.tint : g_hero_palette) : nullptr;
  if (g_shape_only) now.fill(0);
  else if (colours)
    for (size_t k = 1; k < 16; ++k) now[k] = (*colours)[k] ? psx_rgb((*colours)[k]) | 0xFF000000u : 0;
  const HeroEffects::Statue* const cracks = cracks_on(pl);
  const auto pixel = [&](int sx, int sy) -> uint32_t {
    const size_t at = size_t(sy) * size_t(pic.w) + size_t(sx);
    if (!(pic.pixels[at] >> 24)) return 0;
    if (g_shape_only) return 0xFF000000u | (indexed ? pic.index[at] : 1);
    if (cracks && colours && now[pic.index[at]] && cracks->cracked(sx, sy)) return now[1];  // (the stone's darkest colour)
    return colours ? now[pic.index[at]] : pic.pixels[at];
  };
  // A wriggle's tilt in stone is about a point 20 px below his centre (24
  // when level); the Secret Boots stretch him from 24 px below it.
  // With his feet against a wall (sub::HIT_WALL) he lies level, a quarter
  // turn about a point 16 px in front of him.
  const bool on_wall = pl.state == PlayerState::Hit && pl.sub == sub::HIT_WALL;
  const int side = pl.facing_left ? -1 : 1;
  const double turn = (on_wall ? side * 0x400 : pl.tilt()) * 6.283185307179586 / 4096.0;
  const double cs = std::cos(turn), sn = std::sin(turn);
  const int pivot_x = on_wall ? cx + side * 0x10 : cx, pivot_y = on_wall ? cy + 4 : cy + 0x14;
  if (turn == 0 && pl.stretch != 0x100) {
    const int pivot = cy + Player::STRETCH_PIVOT;
    const int from = pivot + (y0 - pivot) * pl.stretch / 0x100 - 1, to = pivot + (y0 + pic.h - pivot) * pl.stretch / 0x100 + 1;
    for (int py = from; py <= to; ++py) {
      const int off = (py - pivot) * 0x100 + 0x80;  // back to the row it comes from
      const int y = pivot + (off >= 0 ? off / pl.stretch : -((-off + pl.stretch - 1) / pl.stretch)) - y0;
      if (y < 0 || y >= pic.h) continue;
      for (int x = 0; x < pic.w; ++x)
        if (const uint32_t c = pixel(pl.facing_left ? pic.w - 1 - x : x, y); c >> 24) fb.put(x0 + x, py, c);
    }
    return true;
  }
  for (int y = 0; y < pic.h; ++y)
    for (int x = 0; x < pic.w; ++x) {
      const uint32_t c = pixel(x, y);
      if (!(c >> 24)) continue;
      int px = x0 + (pl.facing_left ? pic.w - 1 - x : x), py = y0 + y;
      if (turn != 0) {
        const double dx = px - pivot_x, dy = py - pivot_y;
        px = pivot_x + int(std::lround(dx * cs - dy * sn));
        py = pivot_y + int(std::lround(dx * sn + dy * cs));
      }
      fb.put(px, py, c);
    }
  return true;
}
bool draw_player_picture(Framebuffer& fb, const Player& pl, int cx, int cy) {
  if (pl.held_picture) return draw_player_picture(fb, pl, cx, cy, FrameSet::Alucard, pl.held_picture);
  return draw_player_picture(fb, pl, cx, cy, frame_set_of(pl.anim.anim), pl.anim.frame());
}

// --- the wolf -------------------------------------------------------------

// Where pixels go: the framebuffer, or the wolf's snapshot for after-images.
struct Canvas {
  Framebuffer* fb = nullptr;
  uint32_t* pixels = nullptr;  // snapshot: 64 x 64
  int w = 0, h = 0;
  void put(int x, int y, uint32_t c) const {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    if (pixels) { pixels[y * w + x] = c; return; }
    fb->put(x, y, c);
  }
};

// One rectangle of a wolf frame, drawn with its piece at (ox, oy), mirrored
// when facing left and, for pieces that turn, rotated about the piece's pivot.
void draw_wolf_part(const Canvas& cv, const PlayerAnimData::Part& part, const WolfBody::Pose& pose, int ox, int oy,
                    bool flip) {
  const PlayerAnimData::Box b = part.box;
  const PlayerAnimData::Picture& pic = part.picture;
  const bool has_pic = pic.w == b.w && pic.h == b.h && pic.w > 0;
  const int x0 = flip ? ox - b.x - b.w + 1 : ox + b.x;
  const int y0 = oy + b.y;
  auto texel = [&](int sx, int sy) -> uint32_t {
    if (flip) sx = b.w - 1 - sx;
    if (!has_pic) return g_shape_only ? 0xFF000001u : rgb(110, 115, 135) | 0xFF000000u;  // no pictures: plain box
    const uint32_t c = pic.pixels[size_t(sy) * size_t(pic.w) + size_t(sx)];
    return g_shape_only && c >> 24 ? 0xFF000001u : c;
  };
  const int turn = pose.rotates ? (flip ? -pose.turn : pose.turn) & 0xFFF : 0;
  if (turn == 0) {
    for (int y = 0; y < b.h; ++y)
      for (int x = 0; x < b.w; ++x) {
        const uint32_t c = texel(x, y);
        if (c >> 24) cv.put(x0 + x, y0 + y, c);
      }
    return;
  }
  // Rotated: map every pixel near the rectangle back onto it. Work in half
  // pixels so pixel centres line up.
  const int px = flip ? ox - pose.pivot_x : ox + pose.pivot_x, py = oy + pose.pivot_y;
  const int c = icos(turn), s = isin(turn);
  const int reach = b.w + b.h + 2 + std::abs(x0 - px) + std::abs(y0 - py);
  for (int y = py - reach; y <= py + reach; ++y)
    for (int x = px - reach; x <= px + reach; ++x) {
      const int64_t dx = 2 * (x - px) + 1, dy = 2 * (y - py) + 1;
      // Undo the turn (clockwise on screen for positive angles).
      const int64_t ux = (dx * c + dy * s), uy = (-dx * s + dy * c);  // half pixels x 4096
      const int64_t fx2 = ux + int64_t(2 * (px - x0)) * 4096, fy2 = uy + int64_t(2 * (py - y0)) * 4096;
      if (fx2 < 0 || fy2 < 0) continue;
      const int sx = int(fx2 / 8192), sy = int(fy2 / 8192);
      if (sx >= b.w || sy >= b.h) continue;
      const uint32_t col = texel(sx, sy);
      if (col >> 24) cv.put(x, y, col);
    }
}

// Every piece of the wolf in the original's depth order: deeper pieces
// first; at the same depth the player's frame and earlier pieces end up on
// top, and so do a frame's earlier rectangles.
// front_frame: the frame for the player's own piece (-1: the current one).
void draw_wolf_pieces(const Canvas& cv, const Player& pl, int cx, int cy, int front_frame = -1) {
  const PlayerAnimData* d = pl.anim.data;
  if (!d) return;
  struct Item { int depth, piece, part; const PlayerAnimData::Part* p; WolfBody::Pose pose; };
  std::vector<Item> items;
  auto add = [&](int piece, const WolfBody::Pose& pose) {
    if (pose.frame <= 0 || pose.frame >= int(d->wolf_frames.size())) return;
    const auto& parts = d->wolf_frames[size_t(pose.frame)];
    for (size_t k = 0; k < parts.size(); ++k)
      items.push_back({pose.depth + (parts[k].raised ? 4 : 0), piece, int(k), &parts[k], pose});
  };
  const WolfBody& w = pl.wolf_body;
  WolfBody::Pose front;
  front.x = w.from_x;
  front.y = w.from_y;
  front.frame = front_frame >= 0 ? front_frame : pl.anim.frame();
  add(0, front);
  for (int i = 0; i < WolfBody::PieceCount; ++i) add(i + 1, w.pieces[i]);
  std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
    if (a.depth != b.depth) return a.depth < b.depth;
    if (a.piece != b.piece) return a.piece > b.piece;
    return a.part > b.part;
  });
  const int wx = fx_floor(w.from_x), wy = fx_floor(w.from_y);  // (not where he is now: see WolfBody)
  for (const Item& it : items)
    draw_wolf_part(cv, *it.p, it.pose, cx + fx_floor(it.pose.x) - wx, cy + fx_floor(it.pose.y) - wy, pl.facing_left);
}

// The 64 x 64 snapshot of the wolf that its after-images are drawn from:
// the player's centre sits at (44, 24) facing right, (20, 24) facing left.
void wolf_snapshot(const Player& pl, uint32_t* out) {
  std::fill(out, out + 64 * 64, 0u);
  Canvas cv;
  cv.pixels = out;
  cv.w = cv.h = 64;
  draw_wolf_pieces(cv, pl, pl.facing_left ? 0x14 : 0x2C, 0x18);
}

// The snapshot drawn at (sx, sy), shaded by colours interpolated from the
// four corners (128 = unchanged), and added in at a quarter strength the
// way the original's translucent primitives are.
void draw_snapshot(Framebuffer& fb, const uint32_t* snap, int sx, int sy, const int (&corner)[4][3]) {
  constexpr int N = 63;
  for (int y = 0; y < N; ++y)
    for (int x = 0; x < N; ++x) {
      const uint32_t c = snap[y * 64 + x];
      if (!(c >> 24)) continue;
      const int X = sx + x, Y = sy + y;
      if (X < 0 || Y < 0 || X >= fb.width() || Y >= fb.height()) continue;
      int shade[3];
      for (int k = 0; k < 3; ++k) {
        const int top = corner[0][k] + (corner[1][k] - corner[0][k]) * x / (N - 1);
        const int bottom = corner[2][k] + (corner[3][k] - corner[2][k]) * x / (N - 1);
        shade[k] = top + (bottom - top) * y / (N - 1);
      }
      const uint32_t b = fb.get(X, Y);
      auto add = [](int back, int front, int s) {
        const int v = back + front * s / 128 / 4;
        return uint8_t(v > 255 ? 255 : v);
      };
      fb.put(X, Y, rgb(add(red(b), red(c), shade[0]), add(green(b), green(c), shade[1]), add(blue(b), blue(c), shade[2])));
    }
}

// The wolf. While it forms and turns back, the transformation effect
// ripples these pieces (draw_player, transform_fx.h). Faster than 3 px/frame
// the pieces are hidden and only a blue-white glowing copy shows, plus the
// after-images left behind.
bool draw_wolf(Framebuffer& fb, const Player& pl, int cx, int cy) {
  const PlayerAnimData* d = pl.anim.data;
  if (!d || d->wolf_frames.empty() || frame_set_of(pl.anim.anim) != FrameSet::Wolf) return false;
  const WolfBody& w = pl.wolf_body;
  const int speed = pl.vx < 0 ? -pl.vx : pl.vx;
  const bool trails = std::any_of(std::begin(w.trails), std::end(w.trails), [](const WolfBody::Trail& t) { return t.state == 3; });
  const bool fast = speed > FX(3);
  std::array<uint32_t, 64 * 64> snap;
  if (trails || fast) wolf_snapshot(pl, snap.data());

  const int off_x = cx - fx_floor(pl.x), off_y = cy - fx_floor(pl.y);
  for (const WolfBody::Trail& t : w.trails) {
    if (t.state != 3) continue;
    const int c[4][3] = {{t.left, t.left, t.left}, {t.right, t.right, t.right},
                         {t.left, t.left, t.left}, {t.right, t.right, t.right}};
    draw_snapshot(fb, snap.data(), t.x + off_x, t.y + off_y, c);
  }

  Canvas cv;
  cv.fb = &fb;
  cv.w = fb.width();
  cv.h = fb.height();
  if (!fast) {
    draw_wolf_pieces(cv, pl, cx, cy);
    return true;
  }
  int k = (speed - FX(3)) >> 8;
  if (k > 0x7F) k = 0x7F;
  const int hi = 0x80 + k, lo = 0x80 - k;
  // Corners: top-left, top-right, bottom-left, bottom-right (r, g, b).
  int c[4][3];
  if (!pl.facing_left) {
    const int v[4][3] = {{lo, lo, 0xFF}, {hi, hi, lo}, {lo, lo, 0xFF}, {hi, hi, 0xFF}};
    std::copy(&v[0][0], &v[0][0] + 12, &c[0][0]);
  } else {
    const int v[4][3] = {{hi, hi, hi}, {lo, lo, 0xFF}, {hi, hi, 0xFF}, {lo, lo, 0xFF}};
    std::copy(&v[0][0], &v[0][0] + 12, &c[0][0]);
  }
  draw_snapshot(fb, snap.data(), cx + (pl.facing_left ? -0x14 : -0x2C), cy - 0x18, c);
  return true;
}

const Player::Shadow* g_player_shadow = nullptr;  // set per frame too (set_player_shadow)
bool g_player_hidden = false;  // set per frame by Game::render (set_player_hidden)

// The player's picture as it stands this frame, without the transformation
// effect.
const AfterImages* g_after_images = nullptr;  // behind him (set_after_images)
const HeroEffects* g_hero_effects = nullptr;  // what flies off him (set_hero_effects)
const HeroLights* g_hero_lights = nullptr;  // the light on him (set_hero_lights)
const TransformFx* g_transform_fx = nullptr;  // set per frame by Game::render (set_transform_fx)

// A pose that shows no frame of its own (the original's frame 0, as in the
// form-change animation 0xCA).
bool blank_frame(const Player& pl) {
  const PlayerAnimData* d = pl.anim.data;
  if (!d) return false;
  const FrameSet set = frame_set_of(pl.anim.anim);
  if (set == FrameSet::Wolf) return false;
  const auto* boxes = frame_boxes(*d, set);
  const int f = pl.anim.frame();
  return !boxes || f <= 0 || f >= int(boxes->size()) || (*boxes)[size_t(f)].w <= 0;
}

// While a change ripples over a blank pose, the form being left stays in
// view: its last frame, as the change began (TransformFx::held_*).
bool draw_held_form(Framebuffer& fb, const Player& pl, int cx, int cy) {
  const TransformFx* t = g_transform_fx;
  if (!t || !t->rippling() || t->held_set < 0 || !blank_frame(pl)) return false;
  const FrameSet set = FrameSet(t->held_set);
  if (set == FrameSet::Wolf) {
    const PlayerAnimData* d = pl.anim.data;
    if (d->wolf_frames.empty()) return false;
    Canvas cv;
    cv.fb = &fb;
    cv.w = fb.width();
    cv.h = fb.height();
    draw_wolf_pieces(cv, pl, cx, cy, t->held_frame);
    return true;
  }
  return draw_player_picture(fb, pl, cx, cy, set, t->held_frame);
}

void draw_player_plain(Framebuffer& fb, const Player& pl, int cx, int cy);

// Struck down: his pose drawn apart, then tilted, coloured and dissolving,
// or a statue in pieces.
void draw_player_dying(Framebuffer& fb, const Player& pl, int cx, int cy) {
  using By = Player::DeathBy;
  constexpr int kSize = 128;
  static Framebuffer own(kSize, kSize);
  const bool statue = pl.death_by == By::Stone;
  if (pl.sub == sub::DYING_GONE && !statue) return;
  Player body = pl;
  body.state = PlayerState::Grabbed;  // (nothing but his pose and place)
  if (statue && pl.sub != sub::DYING_STONE) body.anim = pl.death_pose;
  if (statue && pl.sub == sub::DYING_STONE) { draw_player_plain(fb, body, cx, cy); return; }
  own.clear(0);
  draw_player_plain(own, body, kSize / 2, kSize / 2);
  if (statue) { draw_crumbling(fb, own, cx, cy, pl.death_dissolve / 2); return; }
  StruckDown how;
  how.turn = pl.facing_left ? -pl.death_turn : pl.death_turn;
  how.dots_gone = pl.death_dissolve * 4;
  if (!g_shape_only) {
    const int age = std::clamp(pl.death_age, 0, 120), warm = 128 + age, cold = 128 - age;
    how.r = how.g = how.b = cold;
    if (pl.death_by == By::Blow) how.r = warm;
    if (pl.death_by == By::Ice || pl.death_by == By::Water) how.b = warm;
    how.glows = pl.death_by == By::Ice || pl.death_by == By::Water;
  }
  draw_struck_down(fb, own, cx, cy, how);
}

void draw_player_plain(Framebuffer& fb, const Player& pl, int cx, int cy) {
  if (pl.state == PlayerState::Dying) { draw_player_dying(fb, pl, cx, cy); return; }
  if (pl.state == PlayerState::Wolf && draw_wolf(fb, pl, cx, cy)) return;
  if (frame_set_of(pl.anim.anim) == FrameSet::Wolf && pl.anim.data && !pl.anim.data->wolf_frames.empty()) return;
  if (draw_held_form(fb, pl, cx, cy)) return;
  if (draw_player_picture(fb, pl, cx, cy)) return;
  if (draw_player_standin(fb, pl, cx, cy)) return;
  // With the original's animation data loaded, a pose without a frame draws
  // nothing, as in the original; the shapes below are for running without it.
  if (pl.anim.data && !pl.anim.data->frames.empty()) return;
  uint32_t body = rgb(64, 170, 180);
  switch (pl.state) {
    case PlayerState::Jump:
    case PlayerState::Fall:     body = rgb(90, 140, 220); break;
    case PlayerState::Crouch:   body = rgb(180, 140, 70); break;
    case PlayerState::HighJump: body = rgb(200, 90, 200); break;
    default: break;
  }
  if (pl.state == PlayerState::Stand && pl.sub == sub::BACKDASH) body = rgb(210, 110, 80);
  if (pl.state == PlayerState::Bat || pl.state == PlayerState::UnmorphBat) {
    // The box follows the current floor and ceiling sensors, so it visibly
    // grows back when turning back from a bat.
    body = (pl.state == PlayerState::Bat && pl.sub == sub::BAT_SMASH) ? rgb(240, 80, 80) : rgb(150, 110, 210);
    if (pl.state == PlayerState::Bat && pl.sub == sub::BAT_ENTER) body = rgb(110, 90, 150);
  }
  const int top = cy + pl.sense.ceiling[1];
  const int bottom = cy + pl.sense.floor[1] - 1;
  if (pl.state == PlayerState::Mist || pl.state == PlayerState::UnmorphMist) {
    // Mist: a soft, see-through cloud filling the current sensor box.
    for (int yy = top - 3; yy <= bottom + 3; ++yy)
      for (int xx = cx - sensors::WALL_X - 3; xx <= cx + sensors::WALL_X + 3; ++xx) {
        const uint32_t c = fb.get(xx, yy);
        const bool core = yy >= top && yy <= bottom && xx >= cx - sensors::WALL_X && xx <= cx + sensors::WALL_X;
        const int a = core ? 70 : 30;
        auto mix = [&](int v) { return uint8_t(v + (215 - v) * a / 255); };
        fb.put(xx, yy, rgb(mix(red(c)), mix(green(c)), mix(blue(c))));
      }
    fb.put(cx, cy, rgb(20, 20, 20));
    return;
  }
  if (pl.state == PlayerState::Wolf || pl.state == PlayerState::UnmorphWolf) {
    // Wolf: the collision box, plus a lighter head/tail strip so its length
    // and facing read at a glance (the strip is drawing only).
    body = rgb(120, 125, 140);
    if (pl.state == PlayerState::Wolf && pl.sub == sub::WOLF_MOVE && pl.wolf_mode == sub::WOLF_RUNNING) body = rgb(90, 160, 220);
    if (pl.state == PlayerState::Wolf && pl.sub == sub::WOLF_MOVE && pl.wolf_mode == sub::WOLF_CHARGING) body = rgb(240, 80, 80);
    if (pl.state == PlayerState::Wolf && pl.sub == sub::WOLF_ENTER) body = rgb(90, 90, 105);
    const int f = pl.facing_left ? -1 : 1;
    fb.fill_rect(cx - sensors::WALL_X, top, sensors::WALL_X * 2 + 1, bottom - top + 1, body);
    const int head_x = f > 0 ? cx + sensors::WALL_X + 1 : cx - sensors::WALL_X - 9;
    const int tail_x = f > 0 ? cx - sensors::WALL_X - 12 : cx + sensors::WALL_X + 1;
    fb.fill_rect(head_x, top + 2, 9, 9, rgb(170, 175, 190));
    fb.fill_rect(tail_x, top + 4, 12, 4, rgb(95, 100, 115));
    fb.put(cx, cy, rgb(20, 20, 20));
    return;
  }
  fb.fill_rect(cx - sensors::WALL_X, top, sensors::WALL_X * 2 + 1, bottom - top + 1, body);
  const int nx = pl.facing_left ? cx - sensors::WALL_X : cx + sensors::WALL_X - 3;
  fb.fill_rect(nx, top + 4, 4, 4, rgb(250, 240, 200));
  fb.put(cx, cy, rgb(20, 20, 20));  // centre point
}

// Mix one pixel the way the PlayStation's semi-transparency modes do.
uint32_t blend(uint32_t back, uint32_t front, int mode) {
  auto mix = [mode](int b, int f) {
    int v;
    switch (mode) {
      case 0x00: v = (b + f) / 2; break;  // half and half
      case 0x20: v = b + f; break;        // add
      case 0x40: v = b - f; break;        // subtract
      default:   v = b + f / 4; break;    // add a quarter
    }
    return uint8_t(v < 0 ? 0 : (v > 255 ? 255 : v));
  };
  return rgb(mix(red(back), red(front)), mix(green(back), green(front)), mix(blue(back), blue(front)));
}

// The coloured light on him (hero_lights.h), over his picture.
void draw_hero_lights(Framebuffer& fb, const Player& pl, int cx, int cy) {
  if (!g_hero_lights || !g_hero_lights->any()) return;
  static Framebuffer shape(1, 1);
  if (shape.width() != fb.width() || shape.height() != fb.height()) shape.resize(fb.width(), fb.height());
  shape.clear(0);
  g_shape_only = true;
  draw_player_plain(shape, pl, cx, cy);
  g_shape_only = false;
  constexpr int REACH = 80;
  int x0 = fb.width(), x1 = -1, y0 = fb.height(), y1 = -1;
  for (int y = std::max(0, cy - REACH); y < std::min(fb.height(), cy + REACH); ++y)
    for (int x = std::max(0, cx - REACH); x < std::min(fb.width(), cx + REACH); ++x)
      if (shape.get(x, y) >> 24) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
  if (x1 < 0) return;
  const double mx = (x0 + x1) / 2.0, my = (y0 + y1) / 2.0, half_w = (x1 - x0 + 1) / 2.0, half_h = (y1 - y0 + 1) / 2.0;
  constexpr int WHITE = 0x15F, WHITE_TOO = 0x103;
  for (const HeroLights::Shimmer& s : g_hero_lights->shimmers) {
    HeroLightLook look;
    if (!hero_light_look(s, look)) continue;
    const auto* colours = look.palette == WHITE || look.palette == WHITE_TOO || !g_sprite_bank ? nullptr : g_sprite_bank->palettes.find(look.palette);
    std::array<std::array<int, 3>, 8> light;
    for (int k = 0; k < 8; ++k) light[size_t(k)] = hero_light_at(s, k);
    for (int y = y0; y <= y1; ++y)
      for (int x = x0; x <= x1; ++x) {
        const uint32_t c = shape.get(x, y);
        if (!(c >> 24)) continue;
        // Where along the wave, and how much of its light: from the top down;
        // or clockwise round his edges from the top left, dark in the middle.
        double at, much = 1;
        if (!(s.code & 0x40)) {
          at = 8.0 * (y - y0) / (y1 - y0 + 1);
        } else {
          const double u = (x + 0.0 - mx) / half_w, v = (y + 0.0 - my) / half_h;
          much = std::min(1.0, std::max(std::abs(u), std::abs(v)));
          if (much <= 0) continue;
          const double a = u / much, b = v / much;
          at = b <= -1 ? a + 1 : a >= 1 ? 2 + b + 1 : b >= 1 ? 4 + 1 - a : 6 + 1 - b;
        }
        const int k = std::clamp(int(at), 0, 7);
        const double part = at - k;
        const auto &one = light[size_t(k)], &two = light[size_t((k + 1) % 8)];
        const uint32_t own = colours ? psx_rgb((*colours)[c & 15]) : rgb(255, 255, 255);
        const auto lit = [&](size_t channel, int full) {
          const double l = (one[channel] + (two[channel] - one[channel]) * part) * much;
          return uint8_t(std::clamp(int(full * l / 128), 0, 255));
        };
        fb.put(x, y, blend(fb.get(x, y), rgb(lit(0, red(own)), lit(1, green(own)), lit(2, blue(own))), look.blend));
      }
  }
  for (const HeroLights::Outline& o : g_hero_lights->outlines) {
    std::array<int, 3> c{};
    if (!hero_outline_colour(o, c)) continue;
    const auto full = [](int v) { return uint8_t(std::clamp(v * 255 / 128, 0, 255)); };
    const uint32_t colour = rgb(full(c[0]), full(c[1]), full(c[2]));
    const int grow_w = (x1 - x0 + 1) * (o.scale - 0x100) / 0x100 + 2, grow_h = (y1 - y0 + 1) * (o.scale - 0x100) / 0x100 + 2;
    const auto back = [&](int v, int middle) { return middle + int(std::floor((v - middle + 0.5) * 0x100 / o.scale)); };
    for (int y = y0 - grow_h; y <= y1 + grow_h; ++y)
      for (int x = x0 - grow_w; x <= x1 + grow_w; ++x) {
        const int sx = back(x, cx), sy = back(y, cy);
        if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height() || sx < x0 || sx > x1 || sy < y0 || sy > y1) continue;
        if (shape.get(sx, sy) >> 24) fb.put(x, y, blend(fb.get(x, y), colour, 0x20));
      }
  }
}

// The player as drawn: through the transformation effect while it plays
// (rippled in place of the picture, or the flash over it).
void draw_player(Framebuffer& fb, const Player& pl, int cx, int cy) {
  if (g_player_hidden) {
    // (Dashing with his sword he is unseen, but the light on him isn't.)
    if (pl.state == PlayerState::SwordWarp) draw_hero_lights(fb, pl, cx, cy);
    return;
  }
  if (!g_transform_fx || !g_transform_fx->active()) {
    draw_player_plain(fb, pl, cx, cy);
    draw_hero_lights(fb, pl, cx, cy);
    return;
  }
  static Framebuffer scratch(1, 1);
  draw_with_transform_fx(fb, scratch, *g_transform_fx,
                         [&](Framebuffer& canvas) { draw_player_plain(canvas, pl, cx, cy); });
  if (!g_transform_fx->rippling()) draw_hero_lights(fb, pl, cx, cy);
}

// Himself in his present pose somewhere else, see-through unless solid.
void draw_player_shadow(Framebuffer& fb, const Player& pl, int cam_x, int cam_y) {
  if (!g_player_shadow || !g_player_shadow->on) return;
  Player there = pl;
  there.x = g_player_shadow->x;
  there.y = g_player_shadow->y;
  there.facing_left = g_player_shadow->left;
  const int x = fx_floor(there.x) - cam_x, y = fx_floor(there.y) - cam_y;
  if (g_player_shadow->solid) { draw_player_plain(fb, there, x, y); return; }
  const Framebuffer before = fb;
  draw_player_plain(fb, there, x, y);
  for (int sy = std::max(0, y - 80); sy < std::min(fb.height(), y + 80); ++sy)
    for (int sx = std::max(0, x - 80); sx < std::min(fb.width(), x + 80); ++sx)
      if (const uint32_t was = before.get(sx, sy), now = fb.get(sx, sy); was != now) fb.put(sx, sy, blend(was, now, 0x00));
}

// Blit one 16x16 tile picture. See-through pixels are skipped; pixels with
// the blend bit are mixed in when the layer is semi-transparent.
void blit_tile(Framebuffer& fb, const uint32_t* px, int sx, int sy, int flags) {
  const bool semi = flags & layer::SEMI_TRANS;
  const int mode = flags & layer::BLEND_MASK;
  for (int y = 0; y < 16; ++y)
    for (int x = 0; x < 16; ++x) {
      const uint32_t c = px[y * 16 + x];
      if (!(c >> 24)) continue;
      const int fx = sx + x, fy = sy + y;
      if (fx < 0 || fy < 0 || fx >= fb.width() || fy >= fb.height()) continue;
      if (semi && (c >> 24) != 0xFF) fb.put(fx, fy, blend(fb.get(fx, fy), c, mode));
      else fb.put(fx, fy, c | 0xFF000000u);
    }
}

// Each tile group's palette state (ShadeTiles::group; -1: the ordinary pictures).
int g_group_shades[ShadeTiles::GROUPS] = {-1, -1, -1, -1, -1, -1, -1, -1};

// The scenery colours that move by themselves (stage_colours.h), for the
// stage's ordinary pictures.
const StageColours* g_stage_colours = nullptr;
const Tileset* g_colour_tiles = nullptr;
bool colours_move(const Tileset& ts) { return g_stage_colours && &ts == g_colour_tiles; }
const uint32_t* layer_tile(const Tileset& ts, int id) {
  const uint32_t* px = colours_move(ts) ? g_stage_colours->tile(id) : nullptr;
  return px ? px : ts.tile(id);
}

// A background that doesn't go along with the room has rows of its own that
// the original never shows, above and below, and may have no tiles there. Here
// a high room brings them into the picture (room_edges.h). Such a tile is made
// from its neighbour on the inner side, mirrored, so that nothing ends in a
// straight cut; a column that is see-through where they meet has ended by
// itself and stays so.
bool blank_tile(const uint32_t* t) { return !t || std::all_of(t, t + 256, [](uint32_t c) { return !(c >> 24); }); }
std::array<uint32_t, 256> mirrored_tile(const uint32_t* inner, bool above) {
  std::array<uint32_t, 256> out{};
  for (int x = 0; x < 16; ++x)
    if (inner[(above ? 0 : 240) + x] >> 24)
      for (int y = 0; y < 16; ++y) out[size_t(y * 16 + x)] = inner[(15 - y) * 16 + x];
  return out;
}

// Draw a tile layer of w x h tiles scrolled to (scroll_x, scroll_y), the way
// the original walks its layers: tiles before the layer's start or past its
// end are simply not drawn, unless the layer wraps every 16 tiles.
void draw_layer(Framebuffer& fb, const Tileset& ts, const std::vector<uint16_t>& ids, int w, int h,
                int scroll_x, int scroll_y, int flags, const ShadeTiles* shade = nullptr, int state = -1) {
  if (state < 0 && (!shade || shade->group.empty())) shade = nullptr;
  const bool whole = flags & layer::WRAP_WHOLE;
  const bool wrap = flags & layer::WRAP_BG;
  const auto around = [](int v, int n) { v %= n; return v < 0 ? v + n : v; };
  const int sub_x = scroll_x & 15, sub_y = scroll_y & 15;
  int start_tx = scroll_x >> 4, start_ty = scroll_y >> 4;
  if (wrap) { start_tx &= 15; start_ty &= 15; }
  for (int i = 0, y0 = -sub_y; y0 < fb.height(); ++i, y0 += TILE_SIZE) {
    int ty = start_ty + i;
    if (wrap) ty &= 15;
    if (whole) ty = around(ty, h);
    if (ty < 0) continue;
    if (ty >= h) break;
    for (int j = 0, x0 = -sub_x; x0 < fb.width(); ++j, x0 += TILE_SIZE) {
      int tx = start_tx + j;
      if (wrap) tx &= 15;
      if (whole) tx = around(tx, w);
      if (tx < 0) continue;
      if (tx >= w) break;
      const int id = ids[size_t(ty) * w + tx];
      const uint32_t* px = shade ? shade->tile(id, state, g_group_shades) : nullptr;
      if (!px) px = layer_tile(ts, id);
      if (px) blit_tile(fb, px, x0, y0, flags);
    }
  }
}

// --- widening a fixed background ------------------------------------------
//
// A background that stays still (scroll mode 0) and doesn't repeat is one
// 256 px screen wide in the original: in a wider view it leaves bare strips
// at either side. Requiem's own addition (allowed for scenery by the
// project's rules): each side is filled from the layer itself. Repeating it
// as it is would show a hard seam where its right edge meets its left (the
// first Castle Entrance room's clouds: 62 against 8 between neighbouring
// columns), so each strip starts as the layer's own edge reflected (seamless
// by construction) and fades over kBgFade px into the layer repeated, so the
// reflection isn't left to show for long. The original 256 px are drawn
// untouched. Built once per room and tile set, drawing only.
//
// THE OLD WAY, drawn only for the preview the owner compares (widen.h): the
// fade's checks showed as a strip of dithering unlike the picture's own.
namespace {
constexpr int kBgExtend = 256, kBgFade = 48;
struct BgExtension {
  const Tileset* tiles = nullptr;
  std::string room;
  const uint16_t* ids = nullptr;
  int w = 0, h = 0;
  bool moves = false;      // some of its colours move by themselves:
  uint32_t version = 0;    // made with them as they were then
  std::vector<uint32_t> left, right;  // kBgExtend x h each; left's column 0 is the farthest out
};
std::vector<BgExtension> g_bg_ext;

const BgExtension& bg_extension(const Room& room, const Tileset& ts) {
  const uint32_t version = colours_move(ts) ? g_stage_colours->version() : 0;
  for (size_t k = 0; k < g_bg_ext.size(); ++k) {
    const BgExtension& e = g_bg_ext[k];
    if (e.tiles != &ts || e.room != room.id || e.ids != room.bg.data()) continue;
    if (!e.moves || e.version == version) return e;
    g_bg_ext.erase(g_bg_ext.begin() + std::ptrdiff_t(k));
    break;
  }
  if (g_bg_ext.size() > 8) g_bg_ext.erase(g_bg_ext.begin());
  BgExtension e;
  e.tiles = &ts;
  e.room = room.id;
  e.ids = room.bg.data();
  e.w = room.bg_width * 16;
  e.h = room.bg_height * 16;
  e.version = version;
  std::vector<uint32_t> img(size_t(e.w) * size_t(e.h), 0);
  for (int ty = 0; ty < room.bg_height; ++ty)
    for (int tx = 0; tx < room.bg_width; ++tx) {
      const int id = room.bg[size_t(ty) * size_t(room.bg_width) + size_t(tx)];
      const uint32_t* t = layer_tile(ts, id);
      if (!t) continue;
      e.moves |= colours_move(ts) && g_stage_colours->moves(id);
      for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) img[size_t(ty * 16 + y) * size_t(e.w) + size_t(tx * 16 + x)] = t[y * 16 + x];
    }
  auto at = [&](int x, int y) { x %= e.w; if (x < 0) x += e.w; return img[size_t(y) * size_t(e.w) + size_t(x)]; };
  // The fade's choice between two pixels when one is see-through: a 4 x 4
  // ordered pattern, so the cloud edges thin out rather than cut off.
  static constexpr int kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  auto mix = [&](uint32_t a, uint32_t b, int t, int x, int y) -> uint32_t {  // t: 0 all a, 256 all b
    const bool oa = a >> 24, ob = b >> 24;
    if (!oa && !ob) return 0;
    if (oa != ob) return (t * 16 / 256 > kBayer[(y & 3) * 4 + (x & 3)]) ? b : a;
    auto ch = [t](int u, int v) { return uint8_t((u * (256 - t) + v * t) / 256); };
    const uint32_t alpha = ((a >> 24) == 0xFF || (b >> 24) == 0xFF) ? 0xFF000000u : (a & 0xFF000000u);
    return alpha | uint32_t(ch(red(a), red(b))) << 16 | uint32_t(ch(green(a), green(b))) << 8 | ch(blue(a), blue(b));
  };
  e.left.assign(size_t(kBgExtend) * size_t(e.h), 0);
  e.right.assign(size_t(kBgExtend) * size_t(e.h), 0);
  for (int d = 1; d <= kBgExtend; ++d) {
    const int t = std::min(256, d * 256 / kBgFade);
    for (int y = 0; y < e.h; ++y) {
      // Right: d px past the last column; reflected is column w - d, repeated is column d - 1.
      e.right[size_t(y) * kBgExtend + size_t(d - 1)] = mix(at(e.w - d, y), at(d - 1, y), t, d, y);
      // Left: d px before the first column; reflected is column d - 1, repeated is column w - d.
      e.left[size_t(y) * kBgExtend + size_t(kBgExtend - d)] = mix(at(d - 1, y), at(e.w - d, y), t, d, y);
    }
  }
  g_bg_ext.push_back(std::move(e));
  return g_bg_ext.back();
}

// The two strips beside a fixed background drawn at (sx, sy) on screen.
void draw_bg_extension(Framebuffer& fb, const BgExtension& e, int sx, int sy, int flags) {
  const bool semi = flags & layer::SEMI_TRANS;
  const int mode = flags & layer::BLEND_MASK;
  auto strip = [&](const std::vector<uint32_t>& px, int x0) {
    for (int y = 0; y < e.h; ++y) {
      const int fy = sy + y;
      if (fy < 0 || fy >= fb.height()) continue;
      for (int x = 0; x < kBgExtend; ++x) {
        const int fx = x0 + x;
        if (fx < 0 || fx >= fb.width()) continue;
        const uint32_t c = px[size_t(y) * kBgExtend + size_t(x)];
        if (!(c >> 24)) continue;
        if (semi && (c >> 24) != 0xFF) fb.put(fx, fy, blend(fb.get(fx, fy), c, mode));
        else fb.put(fx, fy, c | 0xFF000000u);
      }
    }
  };
  if (sx > 0) strip(e.left, sx - kBgExtend);
  if (sx + e.w < fb.width()) strip(e.right, sx + e.w);
}

// The new way: the whole of it widened from its own picture (widen.h), as
// planned from its ordinary tiles, so that a flash of lightning or a moving
// colour lights the same clouds.
bool g_old_widening = false;
struct WideBackground {
  const Tileset* tiles = nullptr;
  uint64_t mark = 0;     // (another's tiles can come to stand at the same address)
  std::vector<uint16_t> ids;
  int w = 0, h = 0, extend = 0;
  uint32_t behind = 0;
  bool moves = false;    // some of its colours move by themselves:
  uint32_t version = 0;  // made with them as they were then
  const ShadeTiles* shade = nullptr;  // in these darker looks (draw_layer), and in which of them
  int state = -1;
  std::array<int, ShadeTiles::GROUPS> groups{};
  std::vector<uint32_t> px;  // (extend + w + extend) x h
};
std::vector<WideBackground> g_wide_bgs;

template <class TileOf>
std::vector<uint32_t> flat_background(const Room& room, const TileOf& tile_of) {
  const int w = room.bg_width * 16;
  std::vector<uint32_t> px(size_t(w) * size_t(room.bg_height * 16), 0);
  for (int ty = 0; ty < room.bg_height; ++ty)
    for (int tx = 0; tx < room.bg_width; ++tx)
    {
      const auto tile = [&](int row) { return tile_of(room.bg[size_t(row) * size_t(room.bg_width) + size_t(tx)]); };
      const uint32_t* t = tile(ty);
      // (It stands 4 px up: of its first tiles and its sixteenth nothing was ever shown.)
      std::array<uint32_t, 256> made;
      const int inner = ty == 0 ? 1 : ty == 15 ? 14 : -1;
      if (inner >= 0 && inner < room.bg_height && blank_tile(t) && !blank_tile(tile(inner)))
        made = mirrored_tile(tile(inner), ty == 0), t = made.data();
      if (t)
        for (int y = 0; y < 16; ++y) std::copy(t + y * 16, t + y * 16 + 16, px.begin() + std::ptrdiff_t((ty * 16 + y) * w + tx * 16));
    }
  return px;
}

// A number that goes with a background's pictures: a few dots of each.
uint64_t background_mark(const Room& room, const Tileset& ts) {
  uint64_t h = 1469598103934665603ull;
  for (const uint16_t id : room.bg)
    if (const uint32_t* t = ts.tile(id))
      for (const int k : {0, 37, 74, 111, 148, 185, 222, 255}) h = (h ^ t[k]) * 1099511628211ull;
  return h;
}

StillPicture still_picture(const Room& room, int view_w) {
  StillPicture p;
  p.px = flat_background(room, [&](int id) { return room.tiles->tile(id); });
  p.w = room.bg_width * 16;
  p.h = room.bg_height * 16;
  p.extend = view_w <= 640 ? 192 : (MAX_VIEW_W - ORIGINAL_SCREEN_W) / 2;
  p.behind = room.lightning ? rgb(0x10, 0x08, 0x38) : rgb(0, 0, 0);
  return p;
}

const WideBackground& wide_background(const Room& room, const Tileset& ts, int view_w, const ShadeTiles* shade = nullptr, int state = -1) {
  if (state < 0 && (!shade || shade->group.empty())) shade = nullptr;
  std::array<int, ShadeTiles::GROUPS> groups{};
  if (shade) std::copy(std::begin(g_group_shades), std::end(g_group_shades), groups.begin());
  else state = -1;
  const uint32_t version = colours_move(ts) ? g_stage_colours->version() : 0;
  const int extend = view_w <= 640 ? 192 : (MAX_VIEW_W - ORIGINAL_SCREEN_W) / 2;
  const uint64_t mark = background_mark(room, ts);
  for (size_t k = 0; k < g_wide_bgs.size(); ++k) {
    const WideBackground& b = g_wide_bgs[k];
    if (b.tiles != &ts || b.mark != mark || b.extend != extend || b.w != room.bg_width * 16 || b.shade != shade || b.state != state ||
        b.groups != groups || b.ids != room.bg) continue;
    if (!b.moves || b.version == version) return b;
    g_wide_bgs.erase(g_wide_bgs.begin() + std::ptrdiff_t(k));
    break;
  }
  if (g_wide_bgs.size() > 20) g_wide_bgs.erase(g_wide_bgs.begin());
  const std::shared_ptr<const WidePlan> plan = wide_plan(still_picture(room, view_w));
  WideBackground b;
  b.tiles = &ts;
  b.mark = mark;
  b.ids = room.bg;
  b.w = plan->w;
  b.h = plan->h;
  b.extend = extend;
  b.version = version;
  b.shade = shade;
  b.state = state;
  b.groups = groups;
  if (colours_move(ts)) b.moves = std::any_of(room.bg.begin(), room.bg.end(), [](int id) { return g_stage_colours->moves(id); });
  const std::vector<uint32_t> px = flat_background(room, [&](int id) {
    const uint32_t* px = shade ? shade->tile(id, state, g_group_shades) : nullptr;
    return px ? px : layer_tile(ts, id);
  });
  b.px.resize(plan->from.size());
  std::transform(plan->from.begin(), plan->from.end(), b.px.begin(), [&](uint32_t from) { return px[from]; });
  g_wide_bgs.push_back(std::move(b));
  return g_wide_bgs.back();
}

// Drawn with the picture's own corner at (sx, sy) on screen.
void draw_wide_background(Framebuffer& fb, const WideBackground& b, int sx, int sy, int flags) {
  const bool semi = flags & layer::SEMI_TRANS;
  const int mode = flags & layer::BLEND_MASK, across = b.w + 2 * b.extend, left = sx - b.extend;
  for (int y = std::max(0, -sy); y < b.h && sy + y < fb.height(); ++y)
    for (int x = std::max(0, -left); x < across && left + x < fb.width(); ++x) {
      const uint32_t c = b.px[size_t(y * across + x)];
      if (!(c >> 24)) continue;
      if (semi && (c >> 24) != 0xFF) fb.put(left + x, sy + y, blend(fb.get(left + x, sy + y), c, mode));
      else fb.put(left + x, sy + y, c | 0xFF000000u);
    }
}
}  // namespace
}  // namespace

bool still_background(const Room& room, int view_w) {
  return room.tiles && !room.bg.empty() && room.bg_width > 0 && room.bg_height > 0 && room.bg_scroll_mode == 0 &&
         !(room.bg_flags & (layer::WRAP_BG | layer::WRAP_WHOLE)) && room.bg_width * 16 < view_w;
}

void prepare_backgrounds(const std::vector<Room>& rooms, int view_w) {
  std::vector<StillPicture> all;
  std::vector<std::pair<const Tileset*, std::vector<uint16_t>>> seen;
  for (const Room& r : rooms) {
    if (!still_background(r, view_w)) continue;
    std::pair<const Tileset*, std::vector<uint16_t>> same{r.tiles, r.bg};
    if (std::find(seen.begin(), seen.end(), same) != seen.end()) continue;
    seen.push_back(std::move(same));
    all.push_back(still_picture(r, view_w));
  }
  plan_ahead(std::move(all));
}

void set_old_widening(bool on) { g_old_widening = on; }

namespace {

// Where the background layer is scrolled to, from the room's scroll position
// and the background's scroll mode (the original's parallax rules; a few of
// them have extra offsets in specific stages).
void background_scroll(const Room& room, int cam_x, int cam_y, int& bx, int& by) {
  // Per scroll mode, how the background follows the camera on each axis
  // (1: with it, 2: at half speed, 0: not at all) and what is added to y.
  struct Follow { int x_div, y_div, y_add; };
  static constexpr Follow kModes[8] = {
      {0, 0, 4},     // unknown modes: fixed
      {1, 1, 0},     // 1: with the camera
      {2, 2, 0x76},  // 2: half speed, lowered
      {2, 1, 0},     // 3: half speed across only
      {1, 2, 0},     // 4: half speed down only
      {2, 2, 0},     // 5: half speed both ways
      {2, 2, 0},     // 6: half speed, bottoms of room and background lined up (below)
      {2, 0, 4},     // 7: half speed across, fixed down
  };
  const int mode = room.bg_scroll_mode >= 1 && room.bg_scroll_mode <= 7 ? room.bg_scroll_mode : 0;
  const Follow& f = kModes[mode];
  int y_add = f.y_add;
  if (mode == 6) y_add = (room.bg_height / 16 - room.height / 16 + 1) * 128;
  bx = f.x_div ? cam_x / f.x_div : 0;
  by = (f.y_div ? cam_y / f.y_div : 0) + y_add;
  // Stage-specific offsets.
  const bool rdai = room.stage == "rdai";
  if (mode == 4 && room.stage == "rchi") by += 0x80;
  if (rdai && (mode == 5 || mode == 6)) bx += 0x80;
  if (rdai && mode == 6) by = cam_y / 2;
}

// The tiles a background that moves by itself lacks in its rows never shown
// (mirrored_tile). bx, by: where it is scrolled to.
void draw_background_ends(Framebuffer& fb, const Room& room, const std::vector<uint16_t>& ids, int width, const Tileset& ts, int bx, int by,
                          const ShadeTiles* shade, int state) {
  if (room.bg_scroll_mode == 1 || (room.bg_flags & (layer::WRAP_BG | layer::WRAP_WHOLE))) return;
  int x = 0, first = 0, last = 0;
  background_scroll(room, 0, 4, x, first);
  background_scroll(room, 0, std::max(4, room.pixel_height() - 252), x, last);
  if (state < 0 && (!shade || shade->group.empty())) shade = nullptr;
  const auto tile = [&](int tx, int ty) -> const uint32_t* {
    if (ty < 0 || ty >= room.bg_height) return nullptr;
    const int id = ids[size_t(ty) * size_t(width) + size_t(tx)];
    const uint32_t* px = shade ? shade->tile(id, state, g_group_shades) : nullptr;
    return px ? px : layer_tile(ts, id);
  };
  const auto row = [&](int inner, int ty) {
    const int y = ty * TILE_SIZE - by;
    if (y <= -TILE_SIZE || y >= fb.height()) return;
    for (int tx = std::max(0, bx >> 4); tx < width && tx * TILE_SIZE - bx < fb.width(); ++tx) {
      const uint32_t* from = tile(tx, inner);
      if (blank_tile(from) || !blank_tile(tile(tx, ty))) continue;
      blit_tile(fb, mirrored_tile(from, ty < inner).data(), tx * TILE_SIZE - bx, y, room.bg_flags);
    }
  };
  const int top = (first + PLAY_TOP) >> 4, bottom = (last + PLAY_BOTTOM - 1) >> 4;  // the outermost rows of tiles that were shown
  row(top, top - 1);
  row(bottom, bottom + 1);
}

// A background at half the room's speed, with what a picture wider than the
// original's sees past its two ends (longer_layer.h). Null: it needs none.
struct LongerBackground {
  const Tileset* tiles = nullptr;
  const uint32_t* pixels = nullptr;
  std::vector<uint16_t> ids;
  int w = 0, first = 0, last = 0, extra = 0;
  bool forest = false;
  TileLayer layer;
};
std::vector<LongerBackground> g_longer_bgs;

const LongerBackground* longer_background(const Room& room) {
  if (g_screen_off <= 0 || !room.tiles || (room.bg_flags & (layer::WRAP_BG | layer::WRAP_WHOLE))) return nullptr;
  // The columns the original shows, its camera at either end of the room.
  int start = 0, next = 0, stop = 0, y = 0;
  const int far = std::max(0, room.pixel_width() - ORIGINAL_SCREEN_W);
  background_scroll(room, 0, 0, start, y);
  background_scroll(room, 2, 0, next, y);
  background_scroll(room, far, 0, stop, y);
  if (next - start != 1) return nullptr;  // still, or along with the room
  const int first = start >> 4, last = (stop + ORIGINAL_SCREEN_W - 1) >> 4, extra = g_screen_off / 32 + 2;
  const bool forest = room.stage == "dai";  // the chapel's stops short of its layer's end, behind a wall
  for (const LongerBackground& b : g_longer_bgs)
    if (b.tiles == room.tiles && b.pixels == room.tiles->pixels.data() && b.w == room.bg_width && b.first == first && b.last == last &&
        b.extra == extra && b.forest == forest && b.ids == room.bg)
      return &b;
  if (g_longer_bgs.size() > 8) g_longer_bgs.erase(g_longer_bgs.begin());
  LongerBackground b{room.tiles, room.tiles->pixels.data(), room.bg, room.bg_width, first, last, extra, forest, {}};
  const auto tile = [&](int id) { return room.tiles->tile(id); };
  b.layer = longer_layer(forest ? mended_rows(room.bg, room.bg_width, room.bg_height, g_screen_off / 16 + 2, tile) : room.bg, room.bg_width,
                         room.bg_height, first, last, extra, tile);
  g_longer_bgs.push_back(std::move(b));
  return &g_longer_bgs.back();
}

// --- background bushes and trees ------------------------------------------
//
// Outdoor rooms of the Castle Entrance place "background_bushes" and
// "background_trees" objects. Following the original, each draws rows of
// pictures cut from the stage's last texture page, spaced along a repeating
// pattern and shifted by a perspective projection of the object's position
// on screen (screen distance 0x400, each row at its own depth), so nearer
// rows slide past faster. Bushes don't move vertically; trees do. They sit
// in front of the background layer and behind the foreground.
// Only objects that are alive draw (see Game::object_alive); without that
// information, the one nearest the middle of the screen of each kind does.
namespace {

constexpr int kScenePage = 7;  // the stage's last texture page (the game's 0xF)

struct UVWH { int u, v, w, h; };
// Texture rectangles (u, v, w, h).
const GameTable<std::array<int, 4>> kBushPics("render.bush_pics", 6);
const GameTable<std::array<int, 4>> kBushTops("render.bush_tops", 2);
UVWH uvwh(const std::array<int, 4>& r) { return {r[0], r[1], r[2], r[3]}; }
// Each row's pattern: picture, then the distance to the next one.
const GameTable<int> kBushRow0("render.bush_row0", 12);
constexpr int kBushRow1[] = {3, 63};
constexpr int kBushRow2[] = {4, 64, 4, 96};
const GameTable<int> kBushRow3("render.bush_row3", 6);
struct BushRow { const int* pattern; int len; int depth, priority, clut, repeat, top_clut; };
const BushRow kBushRows[] = {
    {kBushRow0, 12, 0xC0, 0x5E, 0x17, 0x80, -1},
    {kBushRow1, 2, 0x200, 0x5B, 0x14, 0x3F, -1},
    {kBushRow2, 4, 0x140, 0x5D, 0x3C, 0xA0, 0x17},
    {kBushRow3, 6, 0x1C0, 0x5C, 0x3C, 0xD0, 0x49},
};
const GameTable<std::array<int, 2>> kTreeDepth("render.tree_depth", 4);  // depth, x shift
constexpr int kTreeClut[4] = {0x15, 0x46, 0x47, 0x48};

// Screen position of a point at depth z, as the PlayStation's projection
// works it out: offset + 0x400 * v / (z + 0x400).
int project(int v, int z, int offset) { return offset + (0x400 * v) / (z + 0x400); }

// C's remainder (rounds toward zero), as the original uses it.
int c_mod(int a, int b) { return a % b; }

void blit_page(Framebuffer& fb, const ScenePages& pages, int clut, bool lit, const UVWH& t, int x0, int y0) {
  const ScenePages::Page* pg = pages.find(kScenePage, clut, lit);
  if (!pg) return;
  for (int y = 0; y < t.h; ++y) {
    const int sy = y0 + y;
    if (sy < 0 || sy >= fb.height()) continue;
    for (int x = 0; x < t.w; ++x) {
      const int sx = x0 + x;
      if (sx < 0 || sx >= fb.width()) continue;
      const int u = t.u + x, v = t.v + y;
      if (u > 255 || v > 255) continue;
      const uint32_t c = pg->pixels[size_t(v) * 256 + size_t(u)];
      if (c >> 24) fb.put(sx, sy, c | 0xFF000000u);
    }
  }
}

const Room::Object* nearest_object(const Room& room, const char* name, int match_mask, int match, int cam_x,
                                   const std::vector<int>* alive) {
  const Room::Object* best = nullptr;
  int best_d = 0;
  for (size_t i = 0; i < room.objects.size(); ++i) {
    const Room::Object& o = room.objects[i];
    if (o.name != name || (o.params & match_mask) != match) continue;
    if (alive && (i >= alive->size() || (*alive)[i] < 0)) continue;
    const int d = std::abs(o.x - (cam_x + ORIGINAL_SCREEN_W / 2));  // nearest the original screen's centre
    if (!best || d < best_d) { best = &o; best_d = d; }
  }
  return best;
}

// cam_x here is the original's camera; g_screen_off moves the result into
// the picture, and the rows carry on to its right edge.
void draw_bushes(Framebuffer& fb, const Room& room, const Room::Object& o, int cam_x, int cam_y, bool lit) {
  const int sx = o.x - cam_x, sy = o.y - cam_y;
  const int tx = o.params ? sx - 0x200 : sx + 0x200;
  // Rows in the original's priority order: lower draws first.
  const int order[4] = {1, 3, 2, 0};
  for (int i : order) {
    const BushRow& row = kBushRows[i];
    int x = c_mod(int16_t(project(tx, row.depth, 0x80)), row.repeat) - row.repeat;
    int k = 0;
    // The pattern runs on from its start, so a wider picture starts it further
    // left by whole repeats (the pattern's own length) and ends further right.
    int lead = 0;
    for (int j = 0; j < row.len; j += 2) lead += row.pattern[j + 1];
    while (x + g_screen_off > -0x40) x -= lead;
    x += g_screen_off;
    while (x < fb.width() + 0x40) {
      const UVWH t = uvwh(kBushPics[row.pattern[k]]);
      blit_page(fb, *room.pages, row.clut, lit, t, x - t.w / 2, sy - t.h);
      if (row.top_clut >= 0) {
        const UVWH top = uvwh(kBushTops[i - 2]);
        blit_page(fb, *room.pages, row.top_clut, lit, top, x - top.w / 2, sy - t.h - top.h);
      }
      x += row.pattern[k + 1];
      k = (k + 2) % row.len;
    }
  }
}

void draw_trees(Framebuffer& fb, const Room& room, const Room::Object& o, int cam_x, int cam_y, bool lit) {
  const int layer = o.params & 0xF;
  if (layer > 3) return;
  const int z = kTreeDepth[layer][0];
  const int off_y = (o.params & 0x100) ? 0x98 : 0x80;
  const int px = project(o.x - cam_x - 128, z, 0x80);
  const int py = project(o.y - cam_y - 128, z, off_y);
  int x = c_mod(int16_t(px), 64) - 64 - kTreeDepth[layer][1] + g_screen_off;
  while (x > -64) x -= 64;
  const UVWH t = {0xBF, 0x80, 64, 56};
  for (; x < fb.width() + 64; x += 64) blit_page(fb, *room.pages, kTreeClut[layer], lit, t, x, py - 56);
}

// A textured four-cornered picture the way the PlayStation draws one: two
// triangles (corners 0-1-2 and 1-3-2) with the texture stretched across each
// without perspective correction. Colour 0 is see-through.
void draw_textured_quad(Framebuffer& fb, const ScenePages::Page& pg, const double (&x)[4], const double (&y)[4],
                        const int (&u)[4], const int (&v)[4]) {
  auto tri = [&](int a, int b, int c) {
    const double area = (x[b] - x[a]) * (y[c] - y[a]) - (x[c] - x[a]) * (y[b] - y[a]);
    if (area == 0) return;
    const int minx = std::max(0, int(std::floor(std::min({x[a], x[b], x[c]}))));
    const int maxx = std::min(fb.width() - 1, int(std::ceil(std::max({x[a], x[b], x[c]}))));
    const int miny = std::max(0, int(std::floor(std::min({y[a], y[b], y[c]}))));
    const int maxy = std::min(fb.height() - 1, int(std::ceil(std::max({y[a], y[b], y[c]}))));
    for (int py = miny; py <= maxy; ++py)
      for (int px = minx; px <= maxx; ++px) {
        const double cx = px + 0.5, cy = py + 0.5;
        const double w1 = ((x[c] - x[a]) * (cy - y[a]) - (cx - x[a]) * (y[c] - y[a])) / -area;
        const double w2 = ((cx - x[a]) * (y[b] - y[a]) - (x[b] - x[a]) * (cy - y[a])) / -area;
        const double w0 = 1 - w1 - w2;
        if (w0 < 0 || w1 < 0 || w2 < 0) continue;
        const int tu = int(w0 * u[a] + w1 * u[b] + w2 * u[c]) & 0xFF;
        const int tv = int(w0 * v[a] + w1 * v[b] + w2 * v[c]) & 0xFF;
        const uint32_t col = pg.pixels[size_t(tv) * 256 + size_t(tu)];
        if (col >> 24) fb.put(px, py, col | 0xFF000000u);
      }
  };
  tri(0, 1, 2);
  tri(1, 3, 2);
}

// The shutting window's two panels, each hinged on one side of the window,
// turned about the vertical axis and seen in perspective (screen distance
// 0x400, 0x400 deep), the way the original projects them.
void draw_shutting_window(Framebuffer& fb, const Room& room, const Prop& p, int cam_x, int cam_y) {
  const ScenePages::Page* pg = room.pages ? room.pages->find(kScenePage, 0x0D, false) : nullptr;
  if (!pg) return;
  const int ox = p.x - cam_x, oy = p.y - cam_y;
  for (int panel = 0; panel < 2; ++panel) {
    const int width = panel == 0 ? 25 : -25;   // panel 0 opens to the right of its hinge, 1 to the left
    const int hinge = panel == 0 ? -24 : 25;
    const int turn = panel == 0 ? -p.angle : p.angle;
    const double c = icos(turn) / 4096.0, s = isin(turn) / 4096.0;
    const int corner_x[4] = {0, width, 0, width}, corner_y[4] = {-120, -120, 0, 0};
    double sx[4], sy[4];
    for (int k = 0; k < 4; ++k) {
      const double X = corner_x[k] * c + hinge, Z = -corner_x[k] * s + 0x400;
      sx[k] = ox + 0x400 * X / Z;
      sy[k] = oy + 0x400 * corner_y[k] / Z;
    }
    const int u[4] = {0x9C, 0x84, 0x9C, 0x84}, v[4] = {4, 4, 0x7C, 0x7C};
    draw_textured_quad(fb, *pg, sx, sy, u, v);
  }
}

void draw_parallax(Framebuffer& fb, const Room& room, int cam_x, int cam_y, bool lit, const std::vector<int>* alive) {
  if (!room.pages) return;
  // Trees (priority 0x5A) behind the bushes (0x5B-0x5E); farthest first.
  for (int layer = 3; layer >= 0; --layer) {
    for (int flag : {0, 0x100}) {
      if (const Room::Object* o = nearest_object(room, "background_trees", 0x10F, flag | layer, cam_x, alive))
        draw_trees(fb, room, *o, cam_x, cam_y, lit);
    }
  }
  if (const Room::Object* o = nearest_object(room, "background_bushes", 0, 0, cam_x, alive))
    draw_bushes(fb, room, *o, cam_x, cam_y, lit);
}

// --- background blocks -------------------------------------------------------
//
// Blocks (bg_blocks.h) are drawn by draw priority among the room's layers and
// the player: below 0x5A behind the parallax trees and bushes; then up to
// the foreground layer's priority behind the room's tiles; then up to the
// player's (148) in front of the tiles; the rest in front of the player.
constexpr int kParallaxZ = 0x5A;  // the background trees' priority (bushes 0x5B-0x5E, windows 0x5F)

// The foreground layer's priority. Without the importer's value, 0x60:
// ASSUMED, just above the parallax scenery.
int fg_layer_z(const Room& room) { return room.fg_z >= 0 ? room.fg_z : 0x60; }

// One block's current picture from the stage's animation set, as the
// original draws it: each part where the frame puts it (facing right), in
// the kind's palette; shaded kinds scaled by opacity / 128 (0x80 = as is);
// blend-bit pixels added in for additive kinds, solid otherwise. Kinds drawn
// "scaled" use the block's scale, which nothing sets (so nothing is drawn).
void draw_block(Framebuffer& fb, const BgBlock& b, const StageSprites& sprites) {
  const BlockStyle* st = block_style(b.params);
  if (!st) return;
  if ((st->draw_flags & (BlockStyle::SCALE_X | BlockStyle::SCALE_Y)) && b.scale == 0) return;
  const ObjectSprites* set = sprites.find((st->palette & 0x8000) ? (st->palette & 0x7FFF) : 0, st->unk5a);
  if (!set || b.frame < 0 || b.frame >= int(set->frames.size())) return;
  const int sx = fx_floor(b.x) + g_screen_off, sy = fx_floor(b.y);  // screen-space: the original's screen
  const bool shade = st->draw_flags & BlockStyle::SHADE;
  for (const ObjectSprites::Part& part : set->frames[size_t(b.frame)])
    for (int y = 0; y < part.h; ++y) {
      const int fy = sy + part.y + y;
      if (fy < 0 || fy >= fb.height()) continue;
      for (int x = 0; x < part.w; ++x) {
        const int fx = sx + part.x + x;
        if (fx < 0 || fx >= fb.width()) continue;
        uint32_t c = part.pixels[size_t(y) * part.w + x];
        if (!(c >> 24)) continue;
        if (shade) {
          auto k = [&](int v) { const int s = v * b.opacity / 0x80; return uint8_t(s > 255 ? 255 : s); };
          c = (c & 0xFF000000u) | (uint32_t(k(red(c))) << 16) | (uint32_t(k(green(c))) << 8) | k(blue(c));
        }
        if (st->additive && (c >> 24) != 0xFF) fb.put(fx, fy, blend(fb.get(fx, fy), c, 0x20));
        else fb.put(fx, fy, c | 0xFF000000u);
      }
    }
}

// The blocks with priority in [z0, z1), lowest first.
void draw_blocks(Framebuffer& fb, const std::vector<BgBlock>* blocks, const StageSprites* sprites, int z0, int z1) {
  if (!blocks || !sprites) return;
  std::vector<std::pair<int, size_t>> order;  // (priority, index): ties keep their order
  for (size_t i = 0; i < blocks->size(); ++i)
    if (const BlockStyle* st = block_style((*blocks)[i].params); st && st->z >= z0 && st->z < z1) order.push_back({st->z, i});
  std::sort(order.begin(), order.end());
  for (const auto& [z, i] : order) draw_block(fb, (*blocks)[i], *sprites);
}

}  // namespace

// The room's own artwork: background layer, then foreground layer. Behind
// them, black, or in rooms with background lightning the night sky's colour
// (brighter during a flash, when the lit tile pictures are used too). The
// sky colours are the original's.
// The lightning's bolt and cloud for the frame being drawn (set by render_world).
const std::vector<SkyFlash>* g_sky_flashes = nullptr;
int g_hall_shade = -1;

int g_sky_angle = -1, g_glare = 0;

// EntityDeathSkySwirl: a 512-unit square (its texture: 256 x 128) lying flat
// 192 units above the eye and 512 ahead, turning about the vertical; seen
// with a projection distance of 256 from the original screen's (128, 192),
// each point tinted (0x80, 0xC0, 0xF0) and fogged towards (96, 96, 96) with
// distance (fog from 256), texels times tint / 128. The original cuts the
// square into 64 quads; this maps every pixel back onto it instead.
void draw_sky_swirl(Framebuffer& fb, int angle) {
  if (!g_sprite_bank) return;
  const SpriteSet* sky = g_sprite_bank->find(g_sprite_stage + "_death_sky");
  if (!sky || !sky->has_frame(1)) return;
  const SpriteSet::Part& tex = sky->frames[1][0];
  const auto* pal = g_sprite_bank->palettes.find(tex.palette);
  if (!pal) return;
  const double c = icos(angle) / 4096.0, sn = isin(angle) / 4096.0;
  const int cx = 128 + g_screen_off, cy = 192;
  for (int y = 0; y < std::min(fb.height(), cy); ++y) {
    const double z = 49152.0 / double(cy - y);       // depth of the plane on this row
    double p = 1.0 - 256.0 / z;                       // the fog: none at 256
    p = p < 0 ? 0 : p > 1 ? 1 : p;
    const double tr = 0x80 + p * (96 - 0x80), tg = 0xC0 + p * (96 - 0xC0), tb = 0xF0 + p * (96 - 0xF0);
    const double pz = z - 512;
    for (int x = 0; x < fb.width(); ++x) {
      const double px = (x + 0.5 - cx) * z / 256.0;
      // Back to the square's own coordinates (undoing RotMatrixY).
      const double qx = c * px - sn * pz, qz = sn * px + c * pz;
      if (qx < -256 || qx >= 256 || qz < -256 || qz >= 256) continue;
      const int u = std::clamp(int((qx + 256) * tex.w / 512), 0, tex.w - 1);
      const int v = std::clamp(int((qz + 256) * tex.h / 512), 0, tex.h - 1);
      const uint16_t col = (*pal)[tex.index[size_t(v * tex.w + u)] & 15];
      if (!col) continue;
      const uint32_t t = psx_rgb(col);
      fb.put(x, y, rgb(uint8_t(std::min(255.0, red(t) * tr / 128)), uint8_t(std::min(255.0, green(t) * tg / 128)),
                       uint8_t(std::min(255.0, blue(t) * tb / 128))));
    }
  }
}

// The manager's glare: grey added to everything drawn so far.
void add_glare(Framebuffer& fb, int k) {
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) {
      const uint32_t c = fb.get(x, y);
      fb.put(x, y, rgb(uint8_t(std::min(255, red(c) + k)), uint8_t(std::min(255, green(c) + k)),
                       uint8_t(std::min(255, blue(c) + k))));
    }
}

// The castle's mechanisms (castle_mechanisms.h), set for the frame drawn.
const Mechanisms* g_mechs = nullptr;
const WaterEffects* g_water_fx = nullptr;
const MarbleSky* g_marble_sky = nullptr;
const StageSprites* g_mech_set = nullptr;
const Tileset* g_mech_tiles = nullptr;
int g_mech_cam_y = 0;

// One frame of the stage's set 1 at (sx, sy): mirrored when it faces left,
// turned (4096 a turn) and scaled (0x100 as is) about that point.
// A shadow is a see-through dark copy: what lies under its pixels, halved.
namespace CtBridgeDraw {
constexpr int FALLEN_Z = 0x6E;  // sections 0 and 3 once loose
constexpr int CUT_Y = 0x4CF;    // room px
}
void draw_set1_frame(Framebuffer& fb, const ObjectSprites& set, int frame, int sx, int sy, bool mirror, int rotate,
                     int scale, int shade = 0x80, bool shadow = false) {
  // Shaded (the original's opacity, 0x80 as is): each colour scaled.
  auto lit = [shade](uint32_t c) {
    if (shade == 0x80) return c | 0xFF000000u;
    auto f = [shade](int v) { return uint8_t(std::min(255, v * shade / 0x80)); };
    return rgb(f(red(c)), f(green(c)), f(blue(c)));
  };
  auto put = [&](int x, int y, uint32_t c) {
    if (shadow) fb.put(x, y, blend(fb.get(x, y), rgb(0, 0, 0), 0x00));
    else fb.put(x, y, lit(c));
  };
  if (frame <= 0 || frame >= int(set.frames.size())) return;
  const bool plain = (rotate & 0xFFF) == 0 && scale == 0x100;
  const double cs = icos(rotate) / 4096.0, sn = isin(rotate) / 4096.0, k = scale / 256.0;
  // The first part on top, as the original's depth lists draw them (sprites.cpp).
  const auto& parts = set.frames[size_t(frame)];
  for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
    const ObjectSprites::Part& part = *it;
    const int px0 = mirror ? -part.x - part.w + 1 : part.x;  // the part's left, from the point
    if (plain) {
      for (int y = 0; y < part.h; ++y)
        for (int x = 0; x < part.w; ++x) {
          const uint32_t c = part.pixels[size_t(y) * part.w + (mirror ? part.w - 1 - x : x)];
          if (c >> 24) put(sx + px0 + x, sy + part.y + y, c);
        }
      continue;
    }
    // Turned or scaled: map each screen pixel around back onto the part.
    const int reach = int((std::abs(px0) + part.w + std::abs(part.y) + part.h) * k) + 2;
    for (int y = -reach; y <= reach; ++y)
      for (int x = -reach; x <= reach; ++x) {
        const double fx_ = (x + 0.5) * cs + (y + 0.5) * sn, fy_ = -(x + 0.5) * sn + (y + 0.5) * cs;
        const int u = int(std::floor(fx_ / k)) - px0, v = int(std::floor(fy_ / k)) - part.y;
        if (u < 0 || v < 0 || u >= part.w || v >= part.h) continue;
        const uint32_t c = part.pixels[size_t(v) * part.w + (mirror ? part.w - 1 - u : u)];
        if (c >> 24) put(sx + x, sy + y, c);
      }
  }
}

// Marble Gallery's Caverns gate (castle_mechanisms.h): three stone pieces
// cut from the stage's texture page (<stage>_no4_gate frames 1-3), each
// stretched over a quad whose corners the stage's table gives (left x,
// right x, top y, bottom y from the gate; left beyond right mirrors it),
// shut or open.
const GameTable<int16_t> kGateQuads("no0.gate_quads", 48);
void draw_cavern_gate(Framebuffer& fb, const Mechanism& m, int sx, int sy) {
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_no4_gate") : nullptr;
  const int16_t* q = &kGateQuads[size_t(std::clamp((m.params & 1) * 2 + m.count, 0, 3) * 12)];
  for (int k = 0; k < 3; ++k, q += 4) {
    const int x0 = sx + q[0], x1 = sx + q[1], y0 = sy + q[2], y1 = sy + q[3];
    const int left = std::min(x0, x1), w = std::abs(x1 - x0), h = y1 - y0;
    if (w <= 0 || h <= 0) continue;
    if (!set || !set->has_frame(k + 1)) {
      draw_standin(fb, left, y0, w, h, Standin::Platform);
      continue;
    }
    const SpriteSet::Part& part = set->frames[size_t(k + 1)].front();
    Framebuffer pic(part.w, part.h);
    pic.clear(0);
    draw_sprite(pic, g_sprite_bank->palettes, *set, k + 1, -part.x, -part.y, SpriteDraw{});
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        int u = x * part.w / w;
        if (x1 < x0) u = part.w - 1 - u;
        const uint32_t c = pic.get(u, y * part.h / h);
        if (c >> 24) fb.put(left + x, y0 + y, c);
      }
  }
}

// The lift (castle_mechanisms.h): its rope, cut from a shared texture page
// (<stage>_lift_rope: 1 straight, 2 across, 3 the pulley over the cage),
// drawn behind Alucard (priority 0x6A): straight up from 40 px over the
// cage, in Marble Gallery (way out down) to 68 px from the screen's top and
// then across to the right to x 176 at 44 px, over the pulleys there (the
// room is one screen); in the Center to the screen's top.
void draw_lift_rope(Framebuffer& fb, const Mechanism& m, int sx, int sy, int cam_x, int cam_y) {
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_lift_rope") : nullptr;
  auto picture = [&](int frame, Framebuffer& pic) {
    if (!set || !set->has_frame(frame)) return false;
    const SpriteSet::Part& part = set->frames[size_t(frame)].front();
    pic = Framebuffer(part.w, part.h);
    pic.clear(0);
    SpriteDraw d;
    draw_sprite(pic, g_sprite_bank->palettes, *set, frame, 0, 0, d);
    return true;
  };
  const bool across = m.count > 0;
  const int bottom = sy - 0x28, top = across ? 0x44 - cam_y : 0;
  Framebuffer straight(1, 1), side(1, 1), pulley(1, 1);
  const bool have = picture(1, straight) && picture(2, side) && picture(3, pulley);
  if (!have) {  // stand-ins: a thin line
    fb.fill_rect(sx - 1, top, 2, std::max(0, bottom - top), rgb(110, 90, 60));
    if (across) fb.fill_rect(sx, 0x34 - cam_y, std::max(0, 0xB0 - cam_x - sx), 2, rgb(110, 90, 60));
    return;
  }
  auto put = [&](const Framebuffer& pic, int u, int v, int x, int y) {
    const uint32_t c = pic.get(u, v);
    if (c >> 24) fb.put(x, y, c);
  };
  // Straight up: whole 32 px lengths from the bottom, the last cut off.
  for (int y = std::max(top, 0); y < bottom && y < fb.height(); ++y)
    for (int x = 0; x < straight.width(); ++x)
      put(straight, x, straight.height() - 1 - (bottom - 1 - y) % straight.height(), sx - 8 + x, y);
  if (across)
    for (int x = sx; x < 0xB0 - cam_x; ++x)
      for (int y = 0; y < side.height(); ++y) put(side, (x - sx) % side.width(), y, x, 0x2C - cam_y + y);
  for (int y = 0; y < pulley.height(); ++y)
    for (int x = 0; x < pulley.width(); ++x) put(pulley, x, y, sx - 8 + x, sy - 0x2F + y);
}

// The lift's cage and pulleys: the stage's overlay set 11, palette 0x223.
void draw_lift(Framebuffer& fb, const Mechanism& m, int sx, int sy) {
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ovl11") : nullptr;
  if (!set || !set->has_frame(m.frame)) {
    if (m.kind == Mechanism::Kind::Lift) draw_standin(fb, sx - 16, sy - 32, 32, 70, Standin::Platform);
    return;
  }
  SpriteDraw d;
  d.palette = 0x223;
  draw_sprite(fb, g_sprite_bank->palettes, *set, m.frame, sx, sy, d);
}

// The Outer Wall's lift and its parts: the cage (frames of the stage's set
// 1) with its rope up to y 0x300 of the room, the lever and gears (set 4,
// palette 0x207; the handle 0x41), and the notice as the lever goes over.
// Without the pictures: a cage outline, a bar, discs and a labelled box.
void draw_outer_wall_lift(Framebuffer& fb, const Mechanism& m, int sx, int sy, int cam_y) {
  using K = Mechanism::Kind;
  const SpriteSet* set1 = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ovl1") : nullptr;
  const SpriteSet* set4 = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ovl4") : nullptr;
  SpriteDraw d;
  switch (m.kind) {
    case K::OwLift: {
      const int top = std::max(0x300 - cam_y, -16);
      if (sy - 0x22 > top) draw_lift_rope(fb, sx - 4, top, sy - 0x22);
      if (set1 && set1->has_frame(m.frame)) draw_sprite(fb, g_sprite_bank->palettes, *set1, m.frame, sx, sy, d);
      else draw_standin(fb, sx - 20, sy - 36, 40, 56, Standin::Platform, "lift");
      break;
    }
    case K::OwLiftDoor:
      draw_lift_grate(fb, sx, sy, m.raised, m.sunk);
      break;
    case K::OwLiftLever:
    case K::OwLiftGear:
      if (set4 && set4->has_frame(m.frame)) {
        d.palette = 0x207;
        draw_sprite(fb, g_sprite_bank->palettes, *set4, m.frame, sx, sy, d);
      } else if (m.kind == K::OwLiftGear) {
        const int r = 8, turn = m.frame & 3;
        for (int y = -r; y <= r; ++y)
          for (int x = -r; x <= r; ++x)
            if (x * x + y * y <= r * r) fb.put(sx + x, sy + y, rgb(110, 100, 90));
        fb.fill_rect(sx - 1 + (turn == 1) * 4 - (turn == 3) * 4, sy - 1 - (turn == 0) * 4 + (turn == 2) * 4, 3, 3,
                     rgb(40, 35, 30));
      } else {
        draw_standin(fb, sx - 4, sy - 4, 8, 8, Standin::Platform);
      }
      break;
    case K::OwLiftHandle:
      if (set4 && set4->has_frame(m.frame)) {
        d.palette = 0x8000 | 0x41;
        d.rotate = m.rotate;
        draw_sprite(fb, g_sprite_bank->palettes, *set4, m.frame, sx, sy, d);
      } else {
        for (int k = 0; k <= 32; ++k)  // a bar out to where it is struck
          fb.fill_rect(sx - (isin(m.rotate) * k >> 12) - 2, sy + (icos(m.rotate) * k >> 12) - 2, 4, 4, rgb(150, 150, 160));
      }
      if (m.timer > 0) draw_lift_notice(fb, m.timer, g_screen_off);
      break;
    default:
      break;
  }
}

// The cracked wall (the stage's set 1: its cracks over the tiles), the lift
// behind it (set 1, added over what is behind), and the chips and stones
// (render_outer_wall.cpp). Without the pictures: a
// box per crack, a platform.
const Framebuffer* stage_picture(const char* name, int palette, int frame = 1);

// The Outer Wall's sky from your disc (decomp: st/no1/unk_36490.c), where the
// wall opens onto it: the glow over the horizon, the rippling sea, and the
// clouds rolling by in rows that sway, or on a clear night the moon. Each
// picture repeats across, so a wider screen's sky runs to its edges. Drawn
// over columns x0 to x1 of the picture. False without the pictures.
bool draw_outer_wall_sky(Framebuffer& fb, const Mechanisms::Weather& w, int x0, int x1) {
  const bool night = w.kind == 1;
  // The sea's four ripples, four frames each.
  static constexpr int kSeaRain[4] = {0x3C, 0xF8, 0xF9, 0xF8}, kSeaNight[4] = {0xFF, 0xFA, 0xFB, 0xFA};
  const int ripple = (w.ticks / 4) % 4;
  const Framebuffer* glow = stage_picture(night ? "sky_night" : "sky_glow", night ? 0x45 : 0x46);
  const Framebuffer* sea = stage_picture("sky_sea", night ? kSeaNight[ripple] : kSeaRain[ripple]);
  if (!glow || !sea) return false;
  const int off = g_screen_off;
  auto dot = [&](int x, int y, uint32_t c, int shade = 0x80) {
    if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height() || !(c >> 24)) return;
    fb.put(x, y, rgb(uint8_t(std::min(255, red(c) * shade / 0x80)), uint8_t(std::min(255, green(c) * shade / 0x80)),
                     uint8_t(std::min(255, blue(c) * shade / 0x80))));
  };
  // 127 of their 128 columns stretched over 128 px: the last is a blank edge.
  auto across = [](int x) { return (x & 0x7F) * 127 / 128; };
  const int top = night ? 0x14 : 0x8E, bottom = night ? 0x4F : 0xB4;
  for (int x = x0; x <= x1; ++x) {
    const int u = (x1 > x0) ? (x - x0) * glow->width() / (x1 - x0 + 1) : 0;
    for (int y = night ? 0 : top; y < bottom; ++y)  // (the night's reaches the picture's top as it begins)
      dot(x, y, glow->get(u, std::max(0, y - top) * glow->height() / (bottom - top)));
    if (!night)
      for (int y = 0xB4; y < 0xBC; ++y) dot(x, y, rgb(48, 8, 136));  // the horizon
    // The sea ends where the original's picture does; below, it is mirrored.
    constexpr int kSea = 0xE3 - 0xB5;
    for (int y = 0; y < fb.height() - 0xB5; ++y) dot(x, 0xB5 + y, sea->get(across(x - off), y < kSea ? y : 2 * kSea - 1 - y));
  }
  if (night)
    if (const Framebuffer* moon = stage_picture("sky_moon", 0x3A))
      for (int x = std::max(x0, off + 0xA0); x <= std::min(x1, off + 0xF8 - 1); ++x)
        for (int y = 0x14; y < 0x74; ++y) {
          const int lit = 0x30 + int(w.ticks & 1) * 0x10;  // its top flickers dimmer than its foot
          dot(x, y, moon->get(x - off - 0xA0, y - 0x14), lit + (0x80 - lit) * (y - 0x14) / 0x60);
        }
  if (w.kind == 2) return true;  // the fog covers the rest
  const Framebuffer* clouds = stage_picture("sky_clouds", night ? 0x3B : 0xFE);
  if (!clouds) return true;
  static constexpr int kSway[14] = {4, 5, 6, 7, 6, 6, 5, 5, 4, 4, 3, 3, 2, 2};
  auto sway = [&](int row) { return (isin((row * 0x1000 / 7 + w.ticks * 0x10) & 0xFFF) >> 10) * kSway[row] >> 3; };
  for (int row = 0; row < 13; ++row) {
    const int from = sway(row), to = sway(row + 1);
    for (int line = 0; line < 8; ++line) {
      const int shift = from + (to - from) * line / 8 - 0x10;
      for (int x = x0; x <= x1; ++x)
        dot(x, (night ? 0x50 : 0) + row * 8 + line, clouds->get(across(x - off - shift), row * 8 + line));
    }
  }
  return true;
}

// Where a sky object's openings lie in the picture (cam_x: its left edge in
// the room), as columns, both ends within.
std::vector<std::pair<int, int>> sky_columns(const Framebuffer& fb, int params, int cam_x, int cam_y) {
  std::vector<std::pair<int, int>> out;
  for (const Mechanisms::SkyStretch& s : Mechanisms::open_sky(params, cam_x + g_screen_off, cam_y)) {
    const int x0 = std::max(0, s.from - cam_x), x1 = std::min(fb.width() - 1, s.to - cam_x);
    if (s.from <= 0 && x0 > 0) out.push_back({0, x1});  // (a room narrower than the picture)
    else if (x0 <= x1) out.push_back({x0, x1});
  }
  return out;
}

// The weather over it: the rain's streaks, which fall over the original's
// screen and, in a wider picture, over as many more beside it as it takes;
// the fog's drifting veils. (Without the pictures the sky is three plain bands.)
void draw_outer_wall_weather(Framebuffer& fb, const Mechanism& m, int cam_x, int cam_y) {
  if (!g_mechs) return;
  const Mechanisms::Weather& w = g_mechs->weather;
  if (w.kind < 0) return;
  const int off = g_screen_off;
  const auto open = sky_columns(fb, m.kind == Mechanism::Kind::OwSky ? std::max(m.params, 0) : w.sky, cam_x, cam_y);
  auto band = [&](int y0, int y1, uint32_t c) {
    for (const auto& [lo, hi] : open) fb.fill_rect(lo, y0, hi - lo + 1, y1 - y0, c);
  };
  if (m.kind == Mechanism::Kind::OwSky) {
    bool drawn = true;
    for (const auto& [lo, hi] : open) drawn = draw_outer_wall_sky(fb, w, lo, hi) && drawn;
    if (drawn) return;
    if (w.kind == 1) {
      band(0, 0x4F, rgb(28, 30, 70));  // the clear night's glow, high up
    } else {
      band(0x8E, 0xB4, rgb(40, 24, 80));
      band(0xB4, 0xBC, rgb(48, 8, 136));  // the horizon
    }
    band(0xB5, SCREEN_H, rgb(14, 22, 60));  // the sea
    return;
  }
  if (w.kind == 0) {  // the streaks moved this frame, inside the open sky
    // Their places spread over 256 px and 64 more: repeated every 256, they
    // fall as thick everywhere.
    const auto streak = [&](int x0, const Mechanisms::Weather::Streak& s) {
      const int y0 = fx_floor(s.y), n = std::max(std::abs(s.dx), std::abs(s.dy));
      if (y0 > 0x100) return;
      if (std::none_of(open.begin(), open.end(), [&](const auto& o) { return x0 >= o.first && x0 + s.dx <= o.second; })) return;
      for (int k = 0; k <= n; ++k) {
        const int x = x0 + (n ? s.dx * k / n : 0), y = y0 + (n ? s.dy * k / n : 0);
        if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) continue;
        const int b = 8 + (0x4F - 8) * k / std::max(n, 1);
        fb.put(x, y, rgb(uint8_t(b), uint8_t(b), 0x4F));
      }
    };
    const bool wider = fb.width() > ORIGINAL_SCREEN_W;
    for (size_t i = size_t(w.tick & 3); i < w.rain.size(); i += 4) {
      int x = off + fx_floor(w.rain[i].x);
      if (wider) x = ((x % ORIGINAL_SCREEN_W) + ORIGINAL_SCREEN_W) % ORIGINAL_SCREEN_W;
      do streak(x, w.rain[i]);
      while (wider && (x += ORIGINAL_SCREEN_W) < fb.width() + ORIGINAL_SCREEN_W);
    }
    return;
  }
  if (w.kind == 2) {  // veils of fog, a 4 x 9 grid swaying, half see-through
    if (draw_outer_wall_fog(fb, *g_mechs, off, cam_x + off, cam_y)) return;
    int px = -((cam_x + off) * 5) / 4, py = -(cam_y * 5) / 4;
    while (px < -0x90) px += 0x90;
    while (py < -0x14A) py += 0x14A;
    for (int i = 0; i < 36; ++i) {
      const int a = (i >> 2) % 5;
      const int x = off + (i & 3) * 0x90 + (isin(w.fog_x[a]) >> 9) - 8 + px;
      const int y = (i >> 2) * 0x42 + (icos(w.fog_y[a]) >> 10) - 8 + py;
      for (int yy = std::max(0, y); yy < std::min(fb.height(), y + 0x42); ++yy)
        for (int xx = std::max(0, x); xx < std::min(fb.width(), x + 0x90); ++xx) {
          const uint32_t c = fb.get(xx, yy);
          fb.put(xx, yy, rgb(uint8_t((red(c) * 7 + 120) / 8), uint8_t((green(c) * 7 + 120) / 8),
                             uint8_t((blue(c) * 7 + 130) / 8)));
        }
    }
  }
}

void draw_ct_clouds(Framebuffer& fb, const Mechanism& m, const ObjectSprites* set);
}  // namespace
// A picture of one of DRA.BIN's sets that come in finished colours (below).
void draw_shared_frame(Framebuffer& fb, int set, int frame, int ox, int oy, bool turned);
namespace {

void draw_outer_wall_secret(Framebuffer& fb, const Mechanism& m, int sx, int sy) {
  using K = Mechanism::Kind;
  const SpriteSet* set1 = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ovl1") : nullptr;
  SpriteDraw d;
  switch (m.kind) {
    case K::OwWall:
      if (set1 && set1->has_frame(m.frame)) draw_sprite(fb, g_sprite_bank->palettes, *set1, m.frame, sx, sy, d);
      else if (m.frame < 0x50) draw_standin(fb, sx, sy - 0x40, 32, 0x40, Standin::Platform, "wall " + std::to_string(m.frame - 0x4B));
      break;
    case K::OwSecretLift:
      if (set1 && set1->has_frame(m.frame)) {
        d.blend = blend_mode::ADD;
        draw_sprite(fb, g_sprite_bank->palettes, *set1, m.frame, sx, sy, d);
      } else {
        draw_standin(fb, sx - 16, sy - m.solid_h, 32, m.solid_h * 2, Standin::Platform, "lift");
      }
      break;
    case K::StageBlock: {
      // The Outer Wall's row 6 (the dark bricks) also darkens a 48 x 80 box behind itself.
      if (m.params == 6 && g_sprite_stage == "no1")
        for (int y = sy - 0x28; y < sy + 0x28; ++y)
          for (int x = sx - 0x30; x < sx; ++x) {
            if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) continue;
            const uint32_t c = fb.get(x, y);
            fb.put(x, y, rgb(uint8_t((red(c) + 16) / 2), uint8_t((green(c) + 16) / 2), uint8_t((blue(c) + 16) / 2)));
          }
      const SpriteSet* set = !g_sprite_bank        ? nullptr
                             : (m.set & 0x8000) ? stage_overlay_set(m.set & 0x7FFF)
                                                : g_sprite_bank->find("dra" + std::to_string(m.set));
      if (set && m.frame && set->has_frame(m.frame)) {
        d.palette = m.palette;
        d.blend = m.blend;
        draw_sprite(fb, g_sprite_bank->palettes, *set, m.frame, sx, sy, d);
      } else if (!set && !(m.set & 0x8000)) {
        draw_shared_frame(fb, m.set, m.frame, sx, sy, false);
      }
      break;
    }
    case K::OwFurniture:
      // The stage's set 8 as the room's graphics bank leaves it, shaded.
      if (const SpriteSet* set = stage_overlay_set(m.set & 0x7FFF); set && set->has_frame(m.frame)) {
        d.palette = m.palette;
        d.opacity = m.shade;
        draw_sprite(fb, g_sprite_bank->palettes, *set, m.frame, sx, sy, d);
      } else {
        draw_standin(fb, sx - 8, sy - 8, 16, 16, Standin::Platform);
      }
      break;
    case K::OwMouse:
      if (set1 && set1->has_frame(m.frame)) {
        d.flip = m.facing_left;
        draw_sprite(fb, g_sprite_bank->palettes, *set1, m.frame, sx, sy, d);
      } else {
        draw_standin(fb, sx - 6, sy - 6, 12, 6, Standin::Enemy, "");
      }
      break;
    case K::OwNest:
    case K::OwBird:
    case K::OwFledgling:
      // The bird waiting off to the right isn't drawn (it would show on a
      // screen wider than the original's).
      if (!m.frame || (m.kind == K::OwBird && m.step == 1)) break;
      if (set1 && set1->has_frame(m.frame)) {
        d.flip = m.facing_left;
        draw_sprite(fb, g_sprite_bank->palettes, *set1, m.frame, sx, sy, d);
      } else if (m.kind == K::OwNest) {
        draw_standin(fb, sx - 12, sy - 4, 24, 8, Standin::Platform, "");
      } else {
        draw_standin(fb, sx - 8, sy - 6, 16, 12, Standin::Npc, "");
      }
      break;
    case K::OwSpyglass:
      if (!m.frame) break;
      if (set1 && set1->has_frame(m.frame)) {
        d.flip = m.facing_left;
        draw_sprite(fb, g_sprite_bank->palettes, *set1, m.frame, sx, sy, d);
      } else {
        draw_standin(fb, sx - 4, sy - 16, 8, 24, Standin::Platform, "");
      }
      break;
    case K::OwFish:  // drawn in the spyglass's view (draw_spyglass_view)
      break;
    case K::OwChip:
    case K::OwStone: {
      draw_wall_stone(fb, sx, sy, m.kind == K::OwChip ? 4 : std::max(2, m.count), m.rotate);
      break;
    }
    default:
      break;
  }
}

// One of the ferry's pictures cut from its texture page (<stage>_ferry,
// frame piece + 1) in its own palette, or null.
const Framebuffer* ferry_piece(int piece) {
  static std::map<std::pair<uint32_t, int>, Framebuffer> made;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ferry") : nullptr;
  if (!set || !set->has_frame(piece + 1)) return nullptr;
  auto it = made.find({set->id, piece});
  if (it == made.end()) {
    const SpriteSet::Part& part = set->frames[size_t(piece + 1)].front();
    Framebuffer p(part.w, part.h);
    p.clear(0);
    draw_sprite(p, g_sprite_bank->palettes, *set, piece + 1, -part.x, -part.y, SpriteDraw{});
    it = made.emplace(std::make_pair(set->id, piece), std::move(p)).first;
  }
  return &it->second;
}

void draw_pic_quad(Framebuffer& fb, const Framebuffer* pic, const int (&x)[4], const int (&y)[4], const int (&u)[4],
                   const int (&v)[4], int shade, bool add, uint32_t flat, int cam_x, int cam_y);

// The Underground Caverns' ferry (ferry.cpp): the lifts' hangers and the
// chains as quads, the boat with the Ferryman in it, the lifts' cradles
// and the gate from the stage's set 1; stand-ins without them.
void draw_ferry(Framebuffer& fb, const Mechanism& m, const ObjectSprites* set, int cam_x, int cam_y, int z0, int z1) {
  const int sx = fx_floor(m.x) - cam_x, sy = fx_floor(m.y) - cam_y;
  auto shown = [&](int z) { return z >= z0 && z < z1; };
  MechQuad quads[16];
  const int n = ferry_quads(m, quads, 16);
  for (int k = 0; k < n; ++k) {
    const MechQuad& q = quads[size_t(k)];
    if (!shown(q.z)) continue;
    const Framebuffer* pic = ferry_piece(q.piece);
    const int w = pic ? pic->width() : 1, h = pic ? pic->height() : 1;
    const int u[4] = {0, w, 0, w}, v[4] = {0, 0, h, h};
    draw_pic_quad(fb, pic, q.x, q.y, u, v, 0x80, false, rgb(110, 100, 90), cam_x, cam_y);
  }
  if (!shown(m.z) || m.kind == Mechanism::Kind::BoatLiftChains) return;
  const int turn = m.rotating ? m.rotate : 0;
  if (m.kind == Mechanism::Kind::FerryBoat) {
    const int fx_x = sx + (m.facing_left ? 4 : -4);
    if (set) {
      draw_set1_frame(fb, *set, m.frame, sx, sy, m.facing_left, turn, 0x100);
      draw_set1_frame(fb, *set, m.oar_frame, fx_x, sy, m.facing_left, turn, 0x100);
    } else {
      draw_standin(fb, sx - 0x24, sy - 5, 0x48, 10, Standin::Platform);
      draw_standin(fb, fx_x - 8, sy - 45, 16, 40, Standin::Npc, "NPC");
    }
    return;
  }
  if (set && m.frame > 0) {
    draw_set1_frame(fb, *set, m.frame, sx, sy, m.facing_left, turn, 0x100);
  } else if (m.kind == Mechanism::Kind::FerryGate) {
    draw_standin(fb, sx - 16, sy - 56, 32, 112, Standin::Platform);
  }
}

// Maria's chamber in the Center (center_chamber.cpp): the platform on its
// pole, the stone under it and Maria from the stage's sets; the dark taken
// away from the picture, thinning out down the shaft.
void draw_chamber(Framebuffer& fb, const Mechanism& m, int sx, int sy, int cam_y) {
  using K = Mechanism::Kind;
  if (m.kind == K::ChamberDark) {
    constexpr int kTop = 288, kFloor = 480, kShaftEnd = 512;  // room px
    for (int y = std::max(0, kTop - cam_y); y < std::min(fb.height(), kShaftEnd - cam_y); ++y) {
      const int below = y + cam_y - kFloor;
      const int half = below < 0 ? 112 : 32;
      const int k = below < 0 ? m.shade : m.shade * (kShaftEnd - kFloor - below) / (kShaftEnd - kFloor);
      const uint32_t grey = rgb(uint8_t(k), uint8_t(k), uint8_t(k));
      for (int x = std::max(0, sx - half); x < std::min(fb.width(), sx + half); ++x) fb.put(x, y, blend(fb.get(x, y), grey, 0x40));
    }
    return;
  }
  if (m.kind == K::ChamberPlatform) {  // its pole, down to y 616
    const int top = sy + 15, bottom = 616 - cam_y;
    const SpriteSet* pole = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_chamber_pole") : nullptr;
    if (pole && pole->has_frame(1) && bottom > top) {
      const SpriteSet::Part& part = pole->frames[1].front();
      Framebuffer pic(part.w, part.h);
      pic.clear(0);
      draw_sprite(pic, g_sprite_bank->palettes, *pole, 1, -part.x, -part.y, SpriteDraw{});
      for (int y = std::max(0, top); y < std::min(fb.height(), bottom); ++y)
        for (int x = 0; x < pic.width(); ++x) {
          const uint32_t c = pic.get(x, (y - top) * pic.height() / (bottom - top));
          if (c >> 24) fb.put(sx - 8 + x, y, c);
        }
    } else if (!pole && bottom > top) {
      draw_standin(fb, sx - 8, top, 16, bottom - top, Standin::Platform);
    }
  }
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ovl" + std::to_string(m.set)) : nullptr;
  if (set && set->has_frame(m.frame)) {
    SpriteDraw d;
    d.palette = m.palette;
    draw_sprite(fb, g_sprite_bank->palettes, *set, m.frame, sx, sy, d);
  } else if (m.kind == K::ChamberPlatform) {
    draw_standin(fb, sx - 32, sy - 25, 64, 34, Standin::Platform);
  } else if (m.kind == K::ChamberMaria) {
    draw_standin(fb, sx - 8, sy - 24, 16, 48, Standin::Npc, "NPC");
  }
}

// The mine's cracked wall: two pictures side by side (<stage>_wall, frames 1
// and 2), the right one gone after one layer, half the left after two (3).
void draw_mine_wall(Framebuffer& fb, const Mechanism& m, int sx, int sy) {
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_wall") : nullptr;
  if (!set || !set->has_frame(3)) {
    draw_standin(fb, sx - 23, sy - 31, 48 - 16 * std::min(m.count, 2), 64, Standin::Platform);
    return;
  }
  SpriteDraw d;
  draw_sprite(fb, g_sprite_bank->palettes, *set, m.count >= 2 ? 3 : 1, sx - 23, sy - 31, d);
  if (m.count == 0) draw_sprite(fb, g_sprite_bank->palettes, *set, 2, sx + 9, sy - 31, d);
}

// The laboratory's lever stands in a base that is part of the room's tiles,
// so it is drawn just before them (the owner's wish, Dec 29; the original's
// goes over them). Were there wall all behind it, it would vanish: then it
// stays in front, and only the tiles at its foot go over it.
int g_lever_z = -1;  // its priority while the room is drawn; -1 its own
const Mechanism* cannon_lever() {
  if (g_mechs)
    for (const Mechanism& m : g_mechs->list)
      if (m.kind == Mechanism::Kind::CannonLever && !m.gone) return &m;
  return nullptr;
}
bool wall_behind_lever(const Room& room, const Tileset& ts, const Mechanism& m) {
  int covered = 0;
  for (int y = fx_floor(m.y) + m.pic_dy; y < fx_floor(m.y); ++y)
    for (int x = fx_floor(m.x) - 4; x < fx_floor(m.x) + 4; ++x) {
      if (x < 0 || y < 0 || x >= room.pixel_width() || y >= room.pixel_height()) continue;
      const uint32_t* t = layer_tile(ts, room.fg[size_t(y / 16) * size_t(room.width) + size_t(x / 16)]);
      covered += t && t[(y & 15) * 16 + (x & 15)] >> 24;
    }
  return covered > -m.pic_dy * 8 / 2;
}
void draw_tiles_at_lever_foot(Framebuffer& fb, const Room& room, const Tileset& ts, const Mechanism& m, int cam_x, int cam_y) {
  const int x = fx_floor(m.x), top = (fx_floor(m.y) + m.pic_pivot_dy) / 16;
  for (int ty = std::max(top, 0); ty <= top + 1 && ty < room.height; ++ty)
    for (int tx = std::max((x - 12) / 16, 0); tx <= (x + 8) / 16 && tx < room.width; ++tx)
      if (const uint32_t* t = layer_tile(ts, room.fg[size_t(ty) * size_t(room.width) + size_t(tx)]))
        blit_tile(fb, t, tx * 16 - cam_x, ty * 16 - cam_y, room.fg_flags);
}

// The mechanisms with priority in [z0, z1).
const Room* g_drawn_room = nullptr;  // while a room's picture is drawn
void draw_twin_blocks(Framebuffer& fb, int cam_x, int cam_y, int z0, int z1);
void draw_mechanisms(Framebuffer& fb, int cam_x, int cam_y, int z0, int z1) {
  draw_twin_blocks(fb, cam_x, cam_y, z0, z1);
  draw_dop_room(fb, cam_x, cam_y, z0, z1);
  if (!g_mechs) return;
  const ObjectSprites* set = g_mech_set ? g_mech_set->find(0, 0) : nullptr;
  const SpriteSet* chain = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_chain") : nullptr;
  for (const Mechanism& m : g_mechs->list) {
    const int z = m.z + ((m.kind == Mechanism::Kind::SmallWeight || m.kind == Mechanism::Kind::TallWeight) ? 1 : 0);
    const int sx = fx_floor(m.x) - cam_x, sy = fx_floor(m.y) - cam_y;
    // The weights' chains (priority one above the weight), up to the screen's top.
    if ((m.kind == Mechanism::Kind::SmallWeight || m.kind == Mechanism::Kind::TallWeight) && z >= z0 && z < z1 &&
        chain && chain->has_frame(1)) {
      for (int top = fx_floor(m.y) - g_mech_cam_y - (m.kind == Mechanism::Kind::TallWeight ? 64 : 16); top > 0; top -= 32) {
        SpriteDraw d;
        draw_sprite(fb, g_sprite_bank->palettes, *chain, 1, sx - 8, top - 32 + (g_mech_cam_y - cam_y), d);
      }
    }
    if (m.kind >= Mechanism::Kind::ShBlock && m.kind <= Mechanism::Kind::ShStatue) {
      if (z >= z0 && z < z1) draw_chapel_shortcut(fb, m, sx, sy);
      continue;
    }
    if (m.kind >= Mechanism::Kind::OxWall) continue;  // draw_quarters
    if (m.kind == Mechanism::Kind::Lift && 0x6A >= z0 && 0x6A < z1) draw_lift_rope(fb, m, sx, sy, cam_x, cam_y);
    if (m.kind >= Mechanism::Kind::FerryBoat && m.kind < Mechanism::Kind::CvBox) {
      draw_ferry(fb, m, set, cam_x, cam_y, z0, z1);
      continue;
    }
    if (const int at = m.kind == Mechanism::Kind::CannonLever && g_lever_z >= 0 ? g_lever_z : m.z; at < z0 || at >= z1) continue;
    if (m.kind == Mechanism::Kind::Lift || m.kind == Mechanism::Kind::LiftPiece) {
      draw_lift(fb, m, sx, sy);
      continue;
    }
    if (m.kind >= Mechanism::Kind::ChamberPlatform && m.kind <= Mechanism::Kind::ChamberDark) {
      if (!m.gone) draw_chamber(fb, m, sx, sy, cam_y);
      continue;
    }
    if (m.kind == Mechanism::Kind::MistDoor) continue;  // not drawn
    if (m.kind == Mechanism::Kind::ChBell) {
      draw_chapel_bell(fb, m, cam_x, cam_y);
      continue;
    }
    if (m.kind >= Mechanism::Kind::ChWall1 && m.kind <= Mechanism::Kind::ChStairShade) {
      draw_chapel_scenery(fb, m, g_drawn_room, cam_x, cam_y);
      continue;
    }
    if (m.kind == Mechanism::Kind::CtWater) {  // the Clock Tower's pools: blue, half see-through
      const uint32_t blue = rgb(0x48, 0x40, 0xC0);
      for (int y = std::max(sy, 0); y < std::min(sy + m.half_h, fb.height()); ++y)
        for (int x = std::max(sx, 0); x < std::min(sx + m.half_w, fb.width()); ++x) fb.put(x, y, blend(fb.get(x, y), blue, 0));
      continue;
    }
    if (m.kind == Mechanism::Kind::CtBgGears) {  // the wall of gears behind, 128 px squares
      const SpriteSet* gears = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_bg_gears") : nullptr;
      const int ox = -(((cam_x % 128) + 128) % 128), oy = -(((cam_y % 128) + 128) % 128);
      for (int y = oy; y < fb.height(); y += 128)
        for (int x = ox; x < fb.width(); x += 128) {
          if (gears && gears->has_frame(m.frame)) {
            SpriteDraw d;
            draw_sprite(fb, g_sprite_bank->palettes, *gears, m.frame, x, y, d);
          } else {
            draw_standin(fb, x + 32, y + 32, 64, 64, Standin::Platform);
          }
        }
      continue;
    }
    if (m.kind == Mechanism::Kind::CtClouds) continue;  // drawn before the background layer (draw_room_art)
    if (m.kind == Mechanism::Kind::LibShelf) {
      draw_lib_shelf(fb, m, sx, sy);
      continue;
    }
    if (m.kind == Mechanism::Kind::OwSky || m.kind == Mechanism::Kind::OwWeather) {
      draw_outer_wall_weather(fb, m, cam_x, cam_y);
      continue;
    }
    if (m.kind >= Mechanism::Kind::OwWall && m.kind < Mechanism::Kind::CtConveyor) {
      draw_outer_wall_secret(fb, m, sx, sy);
      continue;
    }
    if (m.kind >= Mechanism::Kind::OwLift && m.kind < Mechanism::Kind::CtConveyor) {
      draw_outer_wall_lift(fb, m, sx, sy, cam_y);
      continue;
    }
    if (m.kind == Mechanism::Kind::CannonShot) {  // DRA's explosion set, frame 1, palette 0x1AF
      const SpriteSet* boom = g_sprite_bank ? g_sprite_bank->find("dra2") : nullptr;
      if (boom && boom->has_frame(1)) {
        SpriteDraw d;
        d.palette = 0x8000 | 0x1AF;
        draw_sprite(fb, g_sprite_bank->palettes, *boom, 1, sx, sy, d);
      }
      continue;
    }
    if (m.kind == Mechanism::Kind::FallingPiece) {
      // The stairway's tile, 16 px, turning about its centre.
      const uint32_t* t = g_mech_tiles ? g_mech_tiles->tile(m.picture) : nullptr;
      if (!t) continue;
      const double cs = icos(m.rotate) / 4096.0, sn = isin(m.rotate) / 4096.0;
      for (int y = -12; y <= 12; ++y)
        for (int x = -12; x <= 12; ++x) {
          const double u = (x + 0.5) * cs + (y + 0.5) * sn + 8, v = -(x + 0.5) * sn + (y + 0.5) * cs + 8;
          if (u < 0 || v < 0 || u >= 16 || v >= 16) continue;
          const uint32_t c = t[size_t(int(v)) * 16 + size_t(int(u))];
          if (c >> 24) fb.put(sx + x, sy + y, c | 0xFF000000u);
        }
      continue;
    }
    if (m.pic > 0 && g_sprite_bank) {  // the laboratory's pieces: <stage>_lab frames, centred
      const SpriteSet* lab = g_sprite_bank->find(g_sprite_stage + "_lab");
      if (!lab || !lab->has_frame(m.pic)) draw_standin(fb, sx - 8, sy - 8, 16, 16, Standin::Platform);
      if (lab && lab->has_frame(m.pic)) {
        const SpriteSet::Part& part = lab->frames[size_t(m.pic)].front();
        SpriteDraw d;
        const int dx = m.pic_set ? m.pic_dx : -part.w / 2, dy = m.pic_set ? m.pic_dy : -part.h / 2;
        if (m.rotating) {
          d.rotate = m.rotate;
          d.pivot_x = -dx;
          d.pivot_y = m.pic_pivot_dy - dy;
        }
        draw_sprite(fb, g_sprite_bank->palettes, *lab, m.pic, sx + dx, sy + dy, d);
        // The elevators' rope: 64 px pieces upward from 56 px above it.
        if (m.ropes && lab->has_frame(8))
          for (int k = 0; k < m.ropes; ++k) {
            const int ry = sy - 56 - 64 * k;
            if (ry + 64 < 0) break;
            draw_sprite(fb, g_sprite_bank->palettes, *lab, 8, sx - 3, ry, d);
          }
      }
      continue;
    }
    if (m.kind >= Mechanism::Kind::KpLift && m.kind <= Mechanism::Kind::KpWall && draw_keep_part(fb, m, sx, sy, cam_y)) continue;
    if (m.kind == Mechanism::Kind::CvLeak || m.kind == Mechanism::Kind::CvGlint) {
      // The caverns' leak in its own colours, and the glint off broken ice added in.
      const SpriteSet* own = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ovl1") : nullptr;
      if (!m.frame || !own || !own->has_frame(m.frame)) continue;
      SpriteDraw d;
      d.palette = m.palette;
      d.blend = m.blend;
      if (m.blend) d.opacity = m.shade;
      d.rotate = m.rotate;
      draw_sprite(fb, g_sprite_bank->palettes, *own, m.frame, sx, sy, d);
      continue;
    }
    if (m.kind >= Mechanism::Kind::CbWall && draw_catacombs_part(fb, m, sx, sy)) continue;
    if (m.kind == Mechanism::Kind::MnWall) {
      draw_mine_wall(fb, m, sx, sy);
      continue;
    }
    if (m.kind == Mechanism::Kind::CavernGate) {
      draw_cavern_gate(fb, m, sx, sy);
      continue;
    }
    if (m.kind == Mechanism::Kind::ClockFlash) {
      // The clock room's glow: white added over the screen, as the original.
      const int k = g_mechs->flash;
      if (k > 0)
        for (int y = 0; y < fb.height(); ++y)
          for (int x = 0; x < fb.width(); ++x) fb.put(x, y, blend(fb.get(x, y), rgb(uint8_t(k), uint8_t(k), uint8_t(k)), 0x20));
      continue;
    }
    if (m.kind == Mechanism::Kind::StatueGear) fb.fill_rect(sx - 6, sy - 16, 12, 32, rgb(0, 0, 0));  // behind the gear
    if (set && m.frame > 0 && m.shadow_dy)
      draw_set1_frame(fb, *set, m.frame, sx, sy + m.shadow_dy, m.facing_left, m.rotating ? m.rotate : 0, m.scale, 0x80,
                      true);
    if (set && m.frame > 0 && m.kind == Mechanism::Kind::CtBridge && m.z == CtBridgeDraw::FALLEN_Z) {
      // The two sections that fall furthest show only down to a line across
      // the pit (e_breakable_bridge.c, EntityBridgeBackgroundPiece, narrows
      // the drawing area around them).
      const int cut = std::clamp(CtBridgeDraw::CUT_Y - cam_y, 0, fb.height());
      const size_t kept = size_t(cut) * size_t(fb.width());
      const std::vector<uint32_t> below(fb.data() + kept, fb.data() + size_t(fb.height()) * size_t(fb.width()));
      draw_set1_frame(fb, *set, m.frame, sx, sy, m.facing_left, m.rotating ? m.rotate : 0, m.scale, m.shade);
      std::copy(below.begin(), below.end(), fb.data() + kept);
      continue;
    }
    if (set && m.frame > 0)
      draw_set1_frame(fb, *set, m.frame, sx, sy, m.facing_left, m.rotating ? m.rotate : 0, m.scale, m.shade);
    else if (!set && (m.frame > 0 || m.pic > 0)) {  // stand-in: its hit box, or 16 px
      const int hw = m.half_w > 0 ? m.half_w : 8, hh = m.half_h > 0 ? m.half_h : 8;
      draw_standin(fb, sx - hw, sy - hh, hw * 2, hh * 2, Standin::Platform);
    }
  }
  // The doors' specks: one blue pixel each.
  for (const DoorSpeck& s : g_mechs->specks)
    if (s.alive && s.z >= z0 && s.z < z1) {
      const uint32_t c = s.kind == DoorSpeck::Dust     ? rgb(0x60, 0x60, 0x20)
                         : s.kind == DoorSpeck::Pebble ? rgb(0x60, 0x80, 0x30)
                         : s.kind == DoorSpeck::Chip   ? rgb(0x40, 0x90, 0x70)
                         : s.kind == DoorSpeck::Spark  ? rgb(0x80, 0x80, 0xC0)
                                                       : rgb(64, 96, 128);
      fb.fill_rect(fx_floor(s.x) - cam_x, fx_floor(s.y) - cam_y, s.size, s.kind == DoorSpeck::Chip ? 2 : s.size, c);
    }
}

// The Clock Tower's sky (Mechanism::Kind::CtClouds): columns 128 px apart
// drifting left to right, each five points from 0x90 up to 0x10 that sway
// with the two angles, joined to the next column by four strips of the
// <stage>_clouds picture (32 rows each). Screen-fixed. Then the moon: set 1
// frame 2 at (0x50, 0x30), a quarter of half its colour added.
// Stand-in: nothing (it is all sky).
void draw_ct_clouds(Framebuffer& fb, const Mechanism& m, const ObjectSprites* set) {
  const SpriteSet* sky = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_clouds") : nullptr;
  if (sky && sky->has_frame(1)) {
    const SpriteSet::Part& tex = sky->frames[1].front();
    struct Column { int x[5], y[5]; };
    std::vector<Column> cols;
    // A wider picture has more columns each side, the sways wound back or on
    // by a column's share (as when the drift starts over, clock_tower.cpp).
    const int before = std::max(0, g_screen_off - 0x30 + 0x7F) / 0x80;
    int up = m.timer - before * 0x500, side = m.count - before * 0x8C0;
    const int end = std::max(0x1C0, fb.width() - g_screen_off + 0x90);
    for (int left = (m.sub >> 16) - 0xC0 - before * 0x80; left < end; left += 0x80) {
      Column c;
      int y = 0x90;
      for (int i = 4; i >= 0; --i) {
        c.y[i] = y;
        y -= (icos(up) * 4 >> 12) + 0x1C;
        c.x[i] = left + ((8 - i * 3) * icos(side) >> 12) + g_screen_off;
        up += 0x80;
        side += 0x1C0;
      }
      c.y[0] = 0x10;
      up += 0x280;
      cols.push_back(c);
    }
    // Each strip: a four-cornered picture split into two triangles the
    // way the PlayStation draws it (0-1-2, 1-3-2), unwarped.
    auto strip = [&](const double (&qx)[4], const double (&qy)[4], int v0) {
      const int qu[4] = {0, 0x7F, 0, 0x7F}, qv[4] = {v0, v0, v0 + 0x20, v0 + 0x20};
      auto tri = [&](int a, int b, int c) {
        const double area = (qx[b] - qx[a]) * (qy[c] - qy[a]) - (qx[c] - qx[a]) * (qy[b] - qy[a]);
        if (area == 0) return;
        const int x0 = std::max(0, int(std::floor(std::min({qx[a], qx[b], qx[c]}))));
        const int x1 = std::min(fb.width() - 1, int(std::ceil(std::max({qx[a], qx[b], qx[c]}))));
        const int y0 = std::max(0, int(std::floor(std::min({qy[a], qy[b], qy[c]}))));
        const int y1 = std::min(fb.height() - 1, int(std::ceil(std::max({qy[a], qy[b], qy[c]}))));
        for (int py = y0; py <= y1; ++py)
          for (int px = x0; px <= x1; ++px) {
            const double cx = px + 0.5, cy = py + 0.5;
            const double wb = ((cx - qx[a]) * (qy[c] - qy[a]) - (qx[c] - qx[a]) * (cy - qy[a])) / area;
            const double wc = ((qx[b] - qx[a]) * (cy - qy[a]) - (cx - qx[a]) * (qy[b] - qy[a])) / area;
            const double wa = 1 - wb - wc;
            if (wa < 0 || wb < 0 || wc < 0) continue;
            const int u = int(wa * qu[a] + wb * qu[b] + wc * qu[c]), v = int(wa * qv[a] + wb * qv[b] + wc * qv[c]);
            if (u < 0 || v < 0 || u >= tex.w || v >= tex.h) continue;
            const uint8_t ix = tex.index[size_t(v) * size_t(tex.w) + size_t(u)];
            const auto* pal = g_sprite_bank->palettes.find(tex.palette);
            const uint16_t col = pal ? (*pal)[ix & 15] : 0;
            if (col) fb.put(px, py, psx_rgb(col) | 0xFF000000u);
          }
      };
      tri(0, 1, 2);
      tri(1, 3, 2);
    };
    for (size_t k = 0; k + 1 < cols.size(); ++k)
      for (int i = 0; i < 4; ++i) {
        const double qx[4] = {double(cols[k].x[i]), double(cols[k + 1].x[i]), double(cols[k].x[i + 1]),
                              double(cols[k + 1].x[i + 1])};
        const double qy[4] = {double(cols[k].y[i]), double(cols[k + 1].y[i]), double(cols[k].y[i + 1]),
                              double(cols[k + 1].y[i + 1])};
        strip(qx, qy, i * 0x20);
        if (i) continue;
        // Above the first the original shows no more; on to the picture's
        // edge, its mirror image.
        const double up_x[4] = {qx[0], qx[1], qx[0], qx[1]}, up_y[4] = {qy[0], qy[1], qy[0] - 0x20, qy[1] - 0x20};
        strip(up_x, up_y, 0);
      }
  }
  if (set && 2 < int(set->frames.size()))
    for (const ObjectSprites::Part& part : set->frames[2])
      for (int y = 0; y < part.h; ++y)
        for (int x = 0; x < part.w; ++x) {
          const uint32_t c = part.pixels[size_t(y) * part.w + size_t(x)];
          if (!(c >> 24)) continue;
          const int px = 0x50 + g_screen_off + part.x + x, py = 0x30 + part.y + y;
          const uint32_t b = fb.get(px, py);
          auto add = [](int dst, int src) { return uint8_t(std::min(255, dst + src / 8)); };
          fb.put(px, py, rgb(add(red(b), red(c)), add(green(b), green(c)), add(blue(b), blue(c))));
        }
}

// A waterfall (EnemyKind::Waterfall): its pack's pictures when it has them
// (the set named after its definition: frames 1-8 a 16 x 32 run of falling
// water, 9-12 a 32 x 16 splash, 13 the 16 x 8 lip it pours over), else a
// stand-in: a see-through box. Behind the tiles it is drawn darker.
void draw_waterfall(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int w = std::max(1, e.params & 0xFF), h = std::max(2, (e.params >> 8) & 0xFF);
  const int x0 = fx_floor(e.x) - cam_x, y0 = fx_floor(e.y) - cam_y;
  const bool front = e.params & 0x10000;
  const SpriteSet* set = g_sprite_bank && !e.def_name.empty() ? g_sprite_bank->find(e.def_name) : nullptr;
  if (!set || !set->has_frame(13)) {
    for (int y = 0; y < h * TILE_SIZE; ++y)
      for (int x = (y & 1); x < w * TILE_SIZE; x += 2) fb.put(x0 + x, y0 + y, front ? rgb(150, 200, 240) : rgb(60, 90, 130));
    return;
  }
  SpriteDraw d;
  d.palette = 0x8000 | e.palette;
  d.blend = 0x10;  // the see-through colours average with what is behind
  if (!front) d.opacity = 0x58;
  const int t = int(e.timer);
  for (int c = 0; c < w; ++c) {
    for (int y = 0; y < h * TILE_SIZE; y += 32) draw_sprite(fb, g_sprite_bank->palettes, *set, 1 + (t / 2 + c * 3) % 8, x0 + c * TILE_SIZE, y0 + y, d);
    draw_sprite(fb, g_sprite_bank->palettes, *set, 13, x0 + c * TILE_SIZE, y0 - 4, d);
  }
  for (int x = -8, k = 0; x < w * TILE_SIZE; x += 24, ++k)
    draw_sprite(fb, g_sprite_bank->palettes, *set, 9 + (t / 4 + k) % 4, x0 + x, y0 + h * TILE_SIZE - 10, d);
}
// A copy of the picture's rows [top, bottom), or of all but those, to put back
// over what is drawn after it.
class KeptRows {
 public:
  KeptRows(Framebuffer& fb, int top, int bottom, bool others = false)
      : fb_(fb), top_(std::clamp(top, 0, fb.height())), bottom_(std::clamp(bottom, top_, fb.height())), others_(others) {
    if (top_ < bottom_ || others_) was_.assign(fb.data(), fb.data() + size_t(fb.width()) * size_t(fb.height()));
  }
  void put_back() {
    const size_t w = size_t(fb_.width());
    for (int y = 0; y < fb_.height() && !was_.empty(); ++y)
      if ((y >= top_ && y < bottom_) != others_) std::copy_n(was_.data() + size_t(y) * w, w, fb_.data() + size_t(y) * w);
  }

 private:
  Framebuffer& fb_;
  int top_, bottom_;
  bool others_;
  std::vector<uint32_t> was_;
};
std::function<void()> g_hero_deep;  // draws him (and a door's leaf) behind the tiles, when that is where he is
const std::vector<Enemy>* g_falls = nullptr;  // the room's entities, for the falls behind its tiles

// Granfaloon comes up from under its room's floor, and the Hippogryph's gates
// slide into the stone over and under the doorways: what is deeper than the
// tiles is drawn before them there (elsewhere enemies go over the tiles).
bool behind_tiles(const Room& room, const Enemy& e) {
  const bool of_the_crypt = e.kind >= EnemyKind::Granfaloon && e.kind <= EnemyKind::CryptDust;
  return (of_the_crypt || e.kind == EnemyKind::HipGate) && e.z < fg_layer_z(room);
}
void draw_behind_tiles(Framebuffer& fb, const Room& room, int cam_x, int cam_y) {
  if (!g_falls) return;
  std::vector<const Enemy*> deep;
  for (const Enemy& e : *g_falls)
    if (behind_tiles(room, e)) deep.push_back(&e);
  std::stable_sort(deep.begin(), deep.end(), [](const Enemy* a, const Enemy* b) { return a->z < b->z; });
  if (deep.empty()) return;
  // Its lowest row is an empty one the original never showed: the ball,
  // waiting under the floor, stays out of sight there too.
  const int end = std::max(0, room.pixel_height() - 16 - cam_y);
  std::vector<uint32_t> below;
  for (int y = end; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) below.push_back(fb.get(x, y));
  for (const Enemy* e : deep) draw_enemy(fb, *e, cam_x, cam_y);
  for (size_t k = 0; k < below.size(); ++k) fb.put(int(k) % fb.width(), end + int(k) / fb.width(), below[k]);
}

void draw_room_art(Framebuffer& fb, const Room& room, int cam_x, int cam_y, bool lit,
                   const std::vector<int>* alive, const std::vector<Prop>* props,
                   const std::vector<BgBlock>* blocks, const StageSprites* sprites) {
  uint32_t sky = rgb(0, 0, 0);
  if (room.lightning) sky = lit ? rgb(0x30, 0x30, 0x48) : rgb(0x10, 0x08, 0x38);
  sky = library_backdrop_colour(room, sky);
  if (cavern_backdrop()) sky = rgb(8, 8, 0x10);
  const bool dream = room.stage == dream::STAGE;  // the Succubus's nightmare
  if (dream) sky = rgb(40, 24, 24);
  sky = quarters_sky(g_mechs, room, sky);
  sky = outer_wall_sky_colour(g_mechs, sky);
  sky = chapel_hall_backdrop(room, alive, sky);
  sky = keep_sky_colour(room, alive, sky);
  fb.fill_rect(0, 0, fb.width(), fb.height(), sky);
  // Marble Gallery's view outside (marble_sky.h), by priority; what lies
  // below the background layer's priority is drawn before it.
  const int bg_z = std::max(room.bg_z, 0);
  auto marble_sky = [&](int z0, int z1) {
    if (!g_marble_sky || z1 <= z0) return;
    const SpriteSet* strip = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_sky_strip") : nullptr;
    draw_marble_sky(fb, *g_marble_sky, g_mech_set, strip, g_sprite_bank ? &g_sprite_bank->palettes : nullptr, z0, z1,
                    g_screen_off);
  };
  marble_sky(0, bg_z);
  draw_cavern_scenery(fb, cam_x, cam_y, 0, bg_z);
  draw_catacombs(fb, cam_x, cam_y, 0, bg_z);
  draw_quarters(fb, g_mechs, cam_x, cam_y, 0, bg_z);
  draw_chapel_sky(fb, cam_x + g_screen_off);
  draw_chapel_halls(fb, room, alive, cam_x + g_screen_off, cam_y, 0, bg_z);
  draw_keep_sky(fb, room, alive, cam_x + g_screen_off, cam_y, 0, bg_z);
  // The Clock Tower's clouds: priority 0x16, under the background layer.
  if (g_mechs)
    for (const Mechanism& m : g_mechs->list)
      if (m.kind == Mechanism::Kind::CtClouds && !m.gone)
        draw_ct_clouds(fb, m, g_mech_set ? g_mech_set->find(0, 0) : nullptr);
  const Tileset& ts = (lit && room.lit_tiles) ? *room.lit_tiles : *room.tiles;
  // Death's swirling sky (priority 0x1F), in place of background layer 0.
  if (g_sky_angle >= 0) draw_sky_swirl(fb, g_sky_angle);
  if (g_sky_angle < 0 && !room.bg.empty() && room.bg_width > 0 && room.bg_height > 0) {
    int bx = 0, by = 0;
    background_scroll(room, cam_x + g_screen_off, cam_y, bx, by);  // the original's camera...
    bx -= g_screen_off;                                             // ...drawn into the picture
    // A still background narrower than the view: widened at its sides (above).
    const bool still = still_background(room, fb.width());
    if (still && g_old_widening && g_hall_shade < 0) draw_bg_extension(fb, bg_extension(room, ts), -bx, -by, room.bg_flags);
    if (still && !g_old_widening)
      draw_wide_background(fb, wide_background(room, ts, fb.width(), room.hall_tiles, g_hall_shade), -bx, -by, room.bg_flags);
    else {
      const LongerBackground* const longer = longer_background(room);
      const std::vector<uint16_t>& ids = longer ? longer->layer.ids : room.bg;
      const int width = longer ? longer->layer.w : room.bg_width;
      if (longer) bx += longer->extra * TILE_SIZE;
      draw_layer(fb, ts, ids, width, room.bg_height, bx, by, room.bg_flags, room.hall_tiles, g_hall_shade);
      draw_background_ends(fb, room, ids, width, ts, bx, by, room.hall_tiles, g_hall_shade);
    }
  }
  // Waterfalls behind the room's tiles; the fire behind Cerberus's.
  if (g_falls) draw_cerberus_blaze(fb, *g_falls);
  if (g_falls)
    for (const Enemy& e : *g_falls)
      if (e.kind == EnemyKind::Waterfall && !e.gone && e.z < 0x40) draw_waterfall(fb, e, cam_x, cam_y);
  // The laboratory's purple brick wall (decomp: st/nz0/e_purple_brick.c):
  // a 128 x 64 brick picture tiled behind the room's tiles (priority 0x20),
  // fixed to the room, wherever the room places the object.
  if (g_sprite_bank && std::any_of(room.objects.begin(), room.objects.end(),
                                   [](const Room::Object& o) { return o.name == "purple_brick_bg"; })) {
    const SpriteSet* lab = g_sprite_bank->find(g_sprite_stage + "_lab");
    if (lab && lab->has_frame(9)) {
      SpriteDraw d;
      const int x0 = -((cam_x + g_screen_off) & 0x7F) - g_screen_off, y0 = -(cam_y & 0x3F);
      for (int y = y0; y < fb.height(); y += 0x40)
        for (int x = x0; x < fb.width(); x += 0x80) draw_sprite(fb, g_sprite_bank->palettes, *lab, 9, x, y, d);
    }
  }
  const Mechanism* lever = room.fg.empty() ? nullptr : cannon_lever();
  const bool lever_on_wall = lever && wall_behind_lever(room, ts, *lever);
  g_lever_z = lever && !lever_on_wall ? std::min(lever->z, fg_layer_z(room) - 1) : -1;
  // Far scenery up to the bushes, by priority: blocks, pine rows and the
  // distant tree line interleave here.
  for (int z = 0; z < kParallaxZ; ++z) {
    if (z == 0x50 && g_glare > 0) add_glare(fb, g_glare);  // the encounter's glare tile
    if (dream) draw_dream_backdrop(fb, cam_x + g_screen_off, cam_y, g_screen_off, z);
    draw_blocks(fb, blocks, sprites, z, z + 1);
    draw_mechanisms(fb, cam_x, cam_y, z, z + 1);
    if (z >= bg_z) draw_cavern_scenery(fb, cam_x, cam_y, z, z + 1);
    if (z >= bg_z) draw_catacombs(fb, cam_x, cam_y, z, z + 1);
    if (z >= bg_z) draw_quarters(fb, g_mechs, cam_x, cam_y, z, z + 1);
    if (z >= bg_z) draw_chapel_halls(fb, room, alive, cam_x + g_screen_off, cam_y, z, z + 1);
    if (z >= bg_z) draw_keep_sky(fb, room, alive, cam_x + g_screen_off, cam_y, z, z + 1);
    draw_library_backdrop(fb, room, cam_x, cam_y, alive, z, z + 1);
    if (z >= bg_z) marble_sky(z, z + 1);
    draw_pines_at(fb, room, alive, cam_x + g_screen_off, cam_y, lit, z, g_screen_off);
    if (g_sky_flashes && sprites) draw_sky_flashes(fb, *g_sky_flashes, *sprites, cam_x, cam_y, z);
  }
  draw_parallax(fb, room, cam_x + g_screen_off, cam_y, lit, alive);
  if (props)  // shutting windows: priority 0x5F, in front of the bushes
    for (const Prop& p : *props)
      if (p.kind == Prop::Kind::ShuttingWindow) draw_shutting_window(fb, room, p, cam_x, cam_y);
  // The foreground layer at its own priority: usually behind the player, but
  // some rooms (the merman rooms and caverns, priority 0xA0) put it in front,
  // so he passes behind its rock (drawn after him, draw_room_fg_front).
  const int fg_z = std::min(fg_layer_z(room), kPlayerZ);
  draw_blocks(fb, blocks, sprites, kParallaxZ, fg_z);
  draw_mechanisms(fb, cam_x, cam_y, kParallaxZ, fg_z);
  draw_library_backdrop(fb, room, cam_x, cam_y, alive, kParallaxZ, fg_z + 1);  // TODO(verify): the shadows tie the layer (0x60)
  marble_sky(std::max(kParallaxZ, bg_z), fg_z);
  draw_cavern_scenery(fb, cam_x, cam_y, std::max(kParallaxZ, bg_z), fg_z);
  draw_catacombs(fb, cam_x, cam_y, std::max(kParallaxZ, bg_z), fg_z);
  draw_quarters(fb, g_mechs, cam_x, cam_y, std::max(kParallaxZ, bg_z), fg_z);
  draw_behind_tiles(fb, room, cam_x, cam_y);
  draw_warp_glow(fb, cam_x, cam_y);
  if (g_hero_deep) g_hero_deep();
  draw_warp_light(fb, cam_x, cam_y);
  if (fg_layer_z(room) <= kPlayerZ)
    draw_layer(fb, ts, room.fg, room.width, room.height, cam_x, cam_y, room.fg_flags, room.hall_tiles, g_hall_shade);
  draw_blocks(fb, blocks, sprites, fg_z, kPlayerZ);
  draw_mechanisms(fb, cam_x, cam_y, fg_z, kPlayerZ);
  if (lever_on_wall) draw_tiles_at_lever_foot(fb, room, ts, *lever, cam_x, cam_y);
  marble_sky(std::max(fg_z, bg_z), kPlayerZ);
  draw_cavern_scenery(fb, cam_x, cam_y, std::max(fg_z, bg_z), kPlayerZ);
  draw_catacombs(fb, cam_x, cam_y, std::max(fg_z, bg_z), kPlayerZ);
  draw_quarters(fb, g_mechs, cam_x, cam_y, std::max(fg_z, bg_z), kPlayerZ);
  draw_room_foregrounds(fb, cam_x, cam_y, false);  // the pieces behind the player
}

// The foreground layer when its priority puts it in front of the player.
void draw_room_fg_front(Framebuffer& fb, const Room& room, int cam_x, int cam_y, bool lit) {
  const Tileset& ts = (lit && room.lit_tiles) ? *room.lit_tiles : *room.tiles;
  draw_layer(fb, ts, room.fg, room.width, room.height, cam_x, cam_y, room.fg_flags, room.hall_tiles, g_hall_shade);
}

}  // namespace

void draw_still_background(Framebuffer& fb, const Room& room) {
  fb.clear(room.lightning ? rgb(0x10, 0x08, 0x38) : rgb(0, 0, 0));
  const int sx = (fb.width() - ORIGINAL_SCREEN_W) / 2, sy = -4;  // (as background_scroll places it)
  if (!still_background(room, fb.width())) return;
  if (!g_old_widening) { draw_wide_background(fb, wide_background(room, *room.tiles, fb.width()), sx, sy, room.bg_flags); return; }
  draw_bg_extension(fb, bg_extension(room, *room.tiles), sx, sy, room.bg_flags);
  draw_layer(fb, *room.tiles, room.bg, room.bg_width, room.bg_height, -sx, -sy, room.bg_flags);
}

void draw_spyglass_view(Framebuffer& fb) {
  if (g_mechs) draw_spyglass_scene(fb, *g_mechs, g_screen_off);
}

const SpriteBank* g_sprite_bank = nullptr;
const ItemDb* g_item_db = nullptr;
const WeaponPicture* g_weapon = nullptr;

void set_weapon_picture(const WeaponPicture* w) { g_weapon = w; }
const std::vector<RedDoor>* g_red_doors = nullptr;
void set_red_doors(const std::vector<RedDoor>* doors) { g_red_doors = doors; }
const ClockMeeting* g_clock_meeting = nullptr;
int g_clock_meeting_ox = 0;
void set_clock_meeting(const ClockMeeting* m, int ox) { g_clock_meeting = m; g_clock_meeting_ox = ox; }
const HipMeeting* g_hip_meeting = nullptr;
void set_hip_meeting(const HipMeeting* m) { g_hip_meeting = m; }
const ChapelMeeting* g_chapel_meeting = nullptr;
void set_chapel_meeting(const ChapelMeeting* m) { g_chapel_meeting = m; }
const ArenaScene* g_arena_scene = nullptr;
void set_arena_scene(const ArenaScene* m) { g_arena_scene = m; }
const SaveCoffin::Picture* g_coffin = nullptr;
const SaveCoffinData* g_coffin_data = nullptr;
void set_save_coffin(const SaveCoffin::Picture* pic, const SaveCoffinData* data) { g_coffin = pic; g_coffin_data = data; }

namespace {
// A triangle of the coffin: the texture's colour indices through its
// palette, brightened by `shade` (128 as is), drawn over or added in.
void draw_coffin_tri(Framebuffer& fb, const CoffinTri& t, const SaveCoffinData& d, int shade, bool add, int ox, int oy) {
  const float x0 = t.x[0] + ox, y0 = t.y[0] + oy, x1 = t.x[1] + ox, y1 = t.y[1] + oy, x2 = t.x[2] + ox, y2 = t.y[2] + oy;
  const float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
  if (std::fabs(area) < 0.5f) return;
  const int minx = std::max(0, int(std::floor(std::min({x0, x1, x2}))));
  const int maxx = std::min(fb.width() - 1, int(std::ceil(std::max({x0, x1, x2}))));
  const int miny = std::max(0, int(std::floor(std::min({y0, y1, y2}))));
  const int maxy = std::min(fb.height() - 1, int(std::ceil(std::max({y0, y1, y2}))));
  // Texture coordinates as the triangle has them; when it was turned round
  // (seen from behind), its last two corners swapped places.
  const int u[3] = {t.u[0], t.back ? t.u[2] : t.u[1], t.back ? t.u[1] : t.u[2]};
  const int v[3] = {t.v[0], t.back ? t.v[2] : t.v[1], t.back ? t.v[1] : t.v[2]};
  // Its palette from the colour table (where the room's effects put the
  // panels' colours), else the one the coffin came with.
  const std::array<uint16_t, 16>* pal = g_sprite_bank ? g_sprite_bank->palettes.find(t.palette) : nullptr;
  if (!pal) pal = &d.palette;
  for (int y = miny; y <= maxy; ++y)
    for (int x = minx; x <= maxx; ++x) {
      const float px = float(x) + 0.5f, py = float(y) + 0.5f;
      const float w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) / area;
      const float w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) / area;
      const float w2 = 1.f - w0 - w1;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      int tu = int(w0 * float(u[0]) + w1 * float(u[1]) + w2 * float(u[2])) - 128;
      int tv = int(w0 * float(v[0]) + w1 * float(v[1]) + w2 * float(v[2])) - 128;
      uint16_t c = 0x3DEF;  // without your disc's texture: a plain grey
      if (d.tex_w > 0) {
        tu = std::clamp(tu, 0, d.tex_w - 1);
        tv = std::clamp(tv, 0, d.tex_h - 1);
        c = (*pal)[d.texture[size_t(tv) * size_t(d.tex_w) + size_t(tu)] & 15];
        if (!c) continue;
      }
      const uint32_t p = psx_rgb(c);
      auto sh = [&](int ch) { return std::min(255, ch * shade / 128); };
      int r = sh(red(p)), g = sh(green(p)), b = sh(blue(p));
      if (add) {
        const uint32_t q = fb.get(x, y);
        r = std::min(255, r + red(q)); g = std::min(255, g + green(q)); b = std::min(255, b + blue(q));
      }
      fb.put(x, y, rgb(uint8_t(r), uint8_t(g), uint8_t(b)));
    }
}

// One glowing edge: white fading between its two ends' brightness, added in.
void draw_coffin_line(Framebuffer& fb, const CoffinTri& l, int g0, int g1, int ox, int oy) {
  const float x0 = l.x[0] + ox, y0 = l.y[0] + oy, x1 = l.x[1] + ox, y1 = l.y[1] + oy;
  const int n = std::max(1, int(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0))));
  for (int i = 0; i <= n; ++i) {
    const float k = float(i) / float(n);
    const int x = int(x0 + (x1 - x0) * k), y = int(y0 + (y1 - y0) * k);
    if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) continue;
    const int g = int(float(g0) + float(g1 - g0) * k);
    const uint32_t q = fb.get(x, y);
    fb.put(x, y, rgb(uint8_t(std::min(255, red(q) + g)), uint8_t(std::min(255, green(q) + g)),
                     uint8_t(std::min(255, blue(q) + g))));
  }
}

// The coffin's panels and edges facing away (behind Alucard) or facing us
// (in front of him), far ones first.
void draw_save_coffin(Framebuffer& fb, bool front, int cam_x, int cam_y) {
  if (!g_coffin || !g_coffin_data) return;
  if (g_coffin->behind && front) return;
  // The original places it on its screen (x 0x80, y 0x88); Requiem keeps it
  // in the room, where that is with the original's view (kRoomY).
  const int ox = -cam_x, oy = SaveCoffin::kRoomY - SaveCoffin::kCentreY - cam_y;
  std::vector<const CoffinTri*> order;
  for (const CoffinTri& t : g_coffin->tris)
    if (g_coffin->behind || t.back != front) order.push_back(&t);
  std::sort(order.begin(), order.end(), [](const CoffinTri* a, const CoffinTri* b) { return a->depth > b->depth; });
  for (const CoffinTri* t : order) draw_coffin_tri(fb, *t, *g_coffin_data, g_coffin->tri_shade, g_coffin->tris_add, ox, oy);
  for (const CoffinTri& l : g_coffin->lines)
    if (g_coffin->behind || l.back != front) draw_coffin_line(fb, l, g_coffin->line_grey[0], g_coffin->line_grey[1], ox, oy);
}
}  // namespace
const WeaponPicture* g_shield = nullptr;
bool g_shield_flying = false;
const FxList* g_hand_fx = nullptr;  // set per frame by Game::render (set_hand_fx)
int g_hand_fx_x = 0;
void set_hand_fx(const FxList* list, int screen_x) { g_hand_fx = list; g_hand_fx_x = screen_x; }
void set_shield_picture(const WeaponPicture* w, bool flying) { g_shield = w; g_shield_flying = flying; }
void draw_hero(Framebuffer& fb, const Player& p, int x, int y) { draw_player(fb, p, x, y); }
void set_hall_shade(int state) { g_hall_shade = state; }
void set_group_shades(const std::array<int, 8>& states) { std::copy(states.begin(), states.end(), g_group_shades); }
void set_background_effects(int sky_angle, int glare) { g_sky_angle = sky_angle; g_glare = glare; }
const TwinBossFight* g_twin = nullptr;
void set_twin_fight(const TwinBossFight* t) { g_twin = t; }
void set_mechanisms(const Mechanisms* m, const StageSprites* set1, const Tileset* tiles, int cam_y) {
  g_mechs = m;
  g_mech_set = set1;
  g_mech_tiles = tiles;
  g_mech_cam_y = cam_y;
}
void set_stage_colours(const StageColours* colours, const Tileset* tiles) {
  g_stage_colours = colours;
  g_colour_tiles = tiles;
}
void set_marble_sky(const MarbleSky* sky) { g_marble_sky = sky; }
void set_screen_offset(int x) { g_screen_off = x; }
void set_player_hidden(bool hidden) { g_player_hidden = hidden; }
void set_player_shadow(const Player::Shadow* shadow) { g_player_shadow = shadow; }
void set_transform_fx(const TransformFx* fx) { g_transform_fx = fx; }
void set_hero_lights(const HeroLights* lights) { g_hero_lights = lights; }
void set_after_images(const AfterImages* images) { g_after_images = images; }
const HeroEffects* set_hero_effects(const HeroEffects* effects) { return std::exchange(g_hero_effects, effects); }

// Darkened and turned blue as they age; the darkest are mixed half and half
// with what lies behind (those of their colours that can be).
void draw_after_images(Framebuffer& fb, const AfterImages& images, const Player& who, int palette, int cam_x, int cam_y) {
  if (!who.anim.data) return;
  for (int i = 0; i < int(images.images.size()); ++i) {
    if (!images.shows(i)) continue;
    const AfterImages::Image& im = images.images[size_t(i)];
    const auto* pics = frame_pictures(*who.anim.data, im.set);
    const auto* boxes = frame_boxes(*who.anim.data, im.set);
    if (!pics || !boxes || im.frame >= int(pics->size()) || (*pics)[size_t(im.frame)].w <= 0) continue;
    const PlayerAnimData::Picture& pic = (*pics)[size_t(im.frame)];
    const PlayerAnimData::Box box = (*boxes)[size_t(im.frame)];
    const auto* colours = g_sprite_bank && pic.index.size() == pic.pixels.size()
                              ? g_sprite_bank->palettes.find(im.palette ? im.palette : palette) : nullptr;
    const int left = im.x - cam_x + (im.left ? 1 - box.x - box.w : box.x), top = im.y - cam_y + box.y;
    const auto lit = [](int v, int light) { return uint8_t(std::min(255, v * light / 128)); };
    for (int y = 0; y < pic.h; ++y)
      for (int x = 0; x < pic.w; ++x) {
        const size_t at = size_t(y) * size_t(pic.w) + size_t(im.left ? pic.w - 1 - x : x);
        const uint16_t own = colours ? (*colours)[pic.index[at]] : 0x8000;
        const uint32_t c = colours ? psx_rgb(own) : pic.pixels[at];
        if (!(pic.pixels[at] >> 24) || !(c >> 24)) continue;
        const uint32_t shade = rgb(lit(red(c), im.light), lit(green(c), im.light), lit(blue(c), im.blue));
        const int px = left + x, py = top + y;
        fb.put(px, py, im.sheer && (own & 0x8000) ? blend(fb.get(px, py), shade, 0x00) : shade);
      }
  }
}

// The stone he broke out of, cracks and all, falling to pieces where he stood.
void draw_statue_pieces(Framebuffer& fb, const HeroEffects& fx, const Player& who, int cam_x, int cam_y) {
  constexpr int kSize = 128;
  static constexpr Anim kLooks[3] = {Anim::StoneA, Anim::StoneB, Anim::StoneCrouched};
  static Framebuffer own(kSize, kSize);
  const HeroEffects* const others = set_hero_effects(&fx);  // (his double's, it may be)
  for (const HeroEffects::Statue& s : fx.statues) {
    if (!s.broken) continue;
    Player shell = who;
    shell.state = PlayerState::Grabbed;  // nothing but its pose and place
    shell.anim.set(kLooks[s.look]);
    shell.tint = s.tint;
    shell.facing_left = s.left;
    shell.held_picture = shell.stone_tilt = 0;
    shell.stretch = 0x100;
    own.clear(0);
    draw_player_plain(own, shell, kSize / 2, kSize / 2);
    draw_crumbling(fb, own, fx_floor(s.x) - cam_x, fx_floor(s.y) - cam_y, s.beats);
  }
  set_hero_effects(others);
}

// Always his picture 0x9F, whatever he is doing, in eight strips that sway.
// The red one takes only the red of its colours, a quarter of it added in;
// the other his own colours, added in. Without the picture: its box.
void draw_hero_ghost(Framebuffer& fb, const Player& who, const HeroEffects::Ghost& g, int cam_x, int cam_y) {
  constexpr size_t kPose = 0x9F;
  constexpr int kStrips = 8, kAdd = 0x20, kAddQuarter = 0x60;
  const PlayerAnimData* data = who.anim.data;
  const auto* boxes = data ? frame_boxes(*data, FrameSet::Alucard) : nullptr;
  const auto* pics = data ? frame_pictures(*data, FrameSet::Alucard) : nullptr;
  PlayerAnimData::Box box;
  box.x = -8; box.y = -24; box.w = 16; box.h = 48;
  if (boxes && kPose < boxes->size() && (*boxes)[kPose].w > 0) box = (*boxes)[kPose];
  const PlayerAnimData::Picture* pic = pics && kPose < pics->size() && (*pics)[kPose].w > 0 ? &(*pics)[kPose] : nullptr;
  HeroLights::Shimmer tone;
  tone.code = hero_light::GHOST;
  HeroLightLook look;
  const int palette = g.red && hero_light_look(tone, look) ? look.palette : g_hero_palette;
  const auto* colours = pic && g_sprite_bank && pic->index.size() == pic->pixels.size() ? g_sprite_bank->palettes.find(palette) : nullptr;
  const int left = fx_floor(g.x) - cam_x + (g.left ? 1 - box.x - box.w : box.x), top = fx_floor(g.y) - cam_y + box.y;
  const int w = pic ? pic->w : box.w, h = pic ? pic->h : box.h;
  const auto lit = [&](int v) { return uint8_t(std::min(255, v * g.light / 128)); };
  for (int y = 0; y < h; ++y) {
    const int strip = y * kStrips / h, from = h * strip / kStrips, to = std::max(from + 1, h * (strip + 1) / kStrips);
    const int above = g.edge_shift(strip), below = g.edge_shift(strip + 1);
    const int px = left + above + (below - above) * (y - from) / (to - from), py = top + y;
    for (int x = 0; x < w; ++x) {
      uint32_t c = rgb(70, 150, 170);
      bool sheer = true;
      if (pic) {
        const size_t at = size_t(y) * size_t(w) + size_t(g.left ? w - 1 - x : x);
        if (!(pic->pixels[at] >> 24)) continue;
        const uint16_t own = colours ? (*colours)[pic->index[at]] : 0x8000;
        c = colours ? psx_rgb(own) : pic->pixels[at];
        if (!(c >> 24)) continue;
        sheer = own & 0x8000;
      }
      const uint32_t shade = g.red ? rgb(lit(red(c)), 0, 0) : rgb(lit(red(c)), lit(green(c)), lit(blue(c)));
      fb.put(px + x, py, sheer ? blend(fb.get(px + x, py), shade, g.red ? kAddQuarter : kAdd) : shade);
    }
  }
}

// Him all in white, added in. Without the picture: its box.
void draw_hero_imprint(Framebuffer& fb, const Player& who, const HeroEffects::Imprint& im, int cam_x, int cam_y) {
  constexpr int kAdd = 0x20;
  const PlayerAnimData* data = who.anim.data;
  const auto* boxes = data ? frame_boxes(*data, FrameSet(im.set)) : nullptr;
  const auto* pics = data ? frame_pictures(*data, FrameSet(im.set)) : nullptr;
  const size_t f = size_t(std::max(0, im.frame));
  PlayerAnimData::Box box;
  box.x = -8; box.y = -24; box.w = 16; box.h = 48;
  if (boxes && f < boxes->size() && (*boxes)[f].w > 0) box = (*boxes)[f];
  const PlayerAnimData::Picture* pic = pics && f < pics->size() && (*pics)[f].w > 0 ? &(*pics)[f] : nullptr;
  const int w = pic ? pic->w : box.w, h = pic ? pic->h : box.h;
  const int left = fx_floor(im.x) - cam_x + (im.left ? 1 - box.x - box.w : box.x), top = fx_floor(im.y) - cam_y + box.y;
  const uint8_t v = uint8_t(std::min(255, 255 * im.light / 128));
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      if (!pic || pic->pixels[size_t(y) * size_t(w) + size_t(im.left ? w - 1 - x : x)] >> 24)
        fb.put(left + x, top + y, blend(fb.get(left + x, top + y), rgb(v, v, v), kAdd));
}

void draw_bat_shape(Framebuffer& fb, const Player& who, int palette, const HeroEffects::Shape& at, int cam_x, int cam_y) {
  if (!who.anim.data || frame_set_of(who.anim.anim) != FrameSet::Bat || at.scale <= 0) return;
  const size_t frame = size_t(who.anim.frame());
  const auto &pics = who.anim.data->bat_pictures;
  const auto &boxes = who.anim.data->bat_frames;
  if (frame >= pics.size() || frame >= boxes.size() || pics[frame].w <= 0) return;
  const PlayerAnimData::Picture& pic = pics[frame];
  const PlayerAnimData::Box box = boxes[frame];
  const auto* colours = g_sprite_bank && pic.index.size() == pic.pixels.size() ? g_sprite_bank->palettes.find(palette) : nullptr;
  const int cx = fx_floor(at.x) - cam_x, cy = fx_floor(at.y) - cam_y;
  const auto lit = [&](int v) { return uint8_t(std::min(255, v * at.light / 128)); };
  constexpr int REACH = 48;
  for (int y = -REACH; y <= REACH; ++y)
    for (int x = -REACH; x <= REACH; ++x) {
      const auto back = [&](int v) { return int(std::floor(v * 256.0 / at.scale)); };
      const int px = (at.left ? -back(x) : back(x)) - box.x, py = back(y) - box.y;
      if (px < 0 || py < 0 || px >= pic.w || py >= pic.h) continue;
      const size_t i = size_t(py) * size_t(pic.w) + size_t(px);
      if (!(pic.pixels[i] >> 24)) continue;
      const uint32_t c = colours ? psx_rgb((*colours)[pic.index[i]]) : rgb(40, 60, 160);
      if (c >> 24) fb.put(cx + x, cy + y, blend(fb.get(cx + x, cy + y), rgb(lit(red(c)), lit(green(c)), lit(blue(c))), 0x20));
    }
}
void set_water_effects(const WaterEffects* fx) { g_water_fx = fx; }
std::string g_sprite_stage = "no3";
int g_sprite_gfx_bank = -1;
std::string g_own_stage;  // the room's stage, where it draws with another's sets ("sprites_like")

void set_enemy_sprites(const SpriteBank* bank, const std::string& stage, const ItemDb* items, int gfx_bank,
                       const std::string& own_stage) {
  g_own_stage = own_stage == stage ? std::string() : own_stage;
  g_sprite_bank = bank;
  g_item_db = items;
  g_sprite_stage = stage.empty() ? "no3" : stage;
  g_sprite_gfx_bank = gfx_bank;
}

// The stage overlay's animation set n as the room's graphics bank leaves
// video memory: the importer's copy cut with that bank where one differs
// (<stage>_ovl<n>_b<bank>), otherwise the stage's usual one.
const SpriteSet* stage_overlay_set(int n) {
  if (!g_sprite_bank) return nullptr;
  // A stage that borrows another's sets may still have some of its own.
  if (!g_own_stage.empty())
    if (const SpriteSet* own = g_sprite_bank->find(g_own_stage + "_ovl" + std::to_string(n))) return own;
  if (g_sprite_gfx_bank >= 0)
    if (const SpriteSet* own = g_sprite_bank->find(g_sprite_stage + "_ovl" + std::to_string(n) + "_b" +
                                                   std::to_string(g_sprite_gfx_bank)))
      return own;
  return g_sprite_bank->find(g_sprite_stage + "_ovl" + std::to_string(n));
}

namespace {
// The animation set an entity draws from: 0x8000 | n the stage overlay's set
// n, otherwise DRA.BIN's set n; equipment drops draw their item's icon.
const SpriteSet* enemy_set(const Enemy& e) {
  if (!g_sprite_bank) return nullptr;
  if (e.kind == EnemyKind::EquipDrop) return g_sprite_bank->find("items");
  // A pack's own enemy: the set named after its definition, if a pack has one.
  if (e.anim_set == 0 && !e.def_name.empty())
    if (const SpriteSet* own = g_sprite_bank->find(e.def_name)) return own;
  if (e.anim_set == ENTRANCE_BURSTS) return g_sprite_bank->find("no3_ovl9");
  const int n = e.anim_set & 0x7FFF;
  if (e.anim_set & 0x8000) return stage_overlay_set(n);
  return g_sprite_bank->find("dra" + std::to_string(n));
}

// Without the pictures: a plain box over the hitbox (white while flashing).
// The Dhuron's lightning (enemy.cpp, update_dhuron_bolt): a strip of quads
// between the edges in e.path, each textured with the next of six 16 px
// pieces of the stage's bolt picture (<stage>_bolt), dimmed to 0x50 and
// added in. Without the picture, flat pale blue quads.
void draw_dhuron_bolt(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_bolt") : nullptr;
  Framebuffer pic(1, 1);
  const bool have = set && set->has_frame(1);
  if (have) {
    const SpriteSet::Part& part = set->frames[1].front();
    pic = Framebuffer(part.w, part.h);
    pic.clear(0);
    SpriteDraw d;
    draw_sprite(pic, g_sprite_bank->palettes, *set, 1, 0, 0, d);
  }
  const size_t edges = e.path.size() / 4;
  const int lit = have ? 0x50 : 0x80;
  for (size_t i = 1; i < edges; ++i) {
    const int* a = e.path.data() + (i - 1) * 4;
    const int* b = e.path.data() + i * 4;
    const int u0 = int(i % 6) * 16;
    const auto corner = [&](int x, int y, int u, int v) {
      return Corner{double(x - cam_x), double(y - cam_y), u, v, lit, lit, lit};
    };
    // The last edge's two ends, then this edge's.
    const Corner q[4] = {corner(a[0], a[1], u0, 16), corner(a[2], a[3], u0, 0), corner(b[0], b[1], u0 + 16, 16),
                         corner(b[2], b[3], u0 + 16, 0)};
    shade_quad(fb, have ? &pic : nullptr, q, QUAD_ADD, rgb(70, 90, 160));
  }
}

// A flying book (enemy.cpp, book::pose): its faces as update_book left them
// in e.path, farthest first, each a quad textured from the stage's book
// page (<stage>_book) in the face's palette. Without the page: flat
// shapes, the covers brown and the pages pale.
void draw_book(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_book") : nullptr;
  const bool have = set && set->has_frame(1);
  const int ox = fx_floor(e.x) - cam_x, oy = fx_floor(e.y) - cam_y;
  std::vector<int> order;
  for (int n = 0; n * 15 + 14 < int(e.path.size()); ++n)
    if (e.path[size_t(n * 15 + 9)]) order.push_back(n);
  std::stable_sort(order.begin(), order.end(),
                   [&](int a, int b) { return e.path[size_t(a * 15 + 10)] > e.path[size_t(b * 15 + 10)]; });
  std::map<int, Framebuffer> pages;  // the page drawn in each palette used
  for (int n : order) {
    const int* f = e.path.data() + n * 15;
    const Framebuffer* pic = nullptr;
    if (have) {
      auto it = pages.find(f[8]);
      if (it == pages.end()) {
        const SpriteSet::Part& part = set->frames[1].front();
        Framebuffer p(part.w, part.h);
        p.clear(0);
        SpriteDraw d;
        d.palette = 0x8000 | (f[8] & 0x7FFF);
        draw_sprite(p, g_sprite_bank->palettes, *set, 1, 0, 0, d);
        it = pages.emplace(f[8], std::move(p)).first;
      }
      pic = &it->second;
    }
    const double qx[4] = {double(ox + f[0]), double(ox + f[2]), double(ox + f[4]), double(ox + f[6])};
    const double qy[4] = {double(oy + f[1]), double(oy + f[3]), double(oy + f[5]), double(oy + f[7])};
    // Corners 0 and 2 take u0, 1 and 3 u1; 0 and 1 v0, 2 and 3 v1.
    const int qu[4] = {f[11], f[13], f[11], f[13]}, qv[4] = {f[12], f[12], f[14], f[14]};
    const uint32_t flat = (n % 6) < 2 ? rgb(120, 70, 40) : rgb(220, 210, 180);
    auto tri = [&](int p0, int p1, int p2) {
      const double area = (qx[p1] - qx[p0]) * (qy[p2] - qy[p0]) - (qx[p2] - qx[p0]) * (qy[p1] - qy[p0]);
      if (area == 0) return;
      const int x0 = std::max(0, int(std::floor(std::min({qx[p0], qx[p1], qx[p2]}))));
      const int x1 = std::min(fb.width() - 1, int(std::ceil(std::max({qx[p0], qx[p1], qx[p2]}))));
      const int y0 = std::max(0, int(std::floor(std::min({qy[p0], qy[p1], qy[p2]}))));
      const int y1 = std::min(fb.height() - 1, int(std::ceil(std::max({qy[p0], qy[p1], qy[p2]}))));
      for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
          const double cx = x + 0.5, cy = y + 0.5;
          const double w1 = ((cx - qx[p0]) * (qy[p2] - qy[p0]) - (qx[p2] - qx[p0]) * (cy - qy[p0])) / area;
          const double w2 = ((qx[p1] - qx[p0]) * (cy - qy[p0]) - (cx - qx[p0]) * (qy[p1] - qy[p0])) / area;
          const double w0 = 1 - w1 - w2;
          if (w0 < 0 || w1 < 0 || w2 < 0) continue;
          uint32_t col = flat;
          if (pic) {
            const int tu = std::clamp(int(w0 * qu[p0] + w1 * qu[p1] + w2 * qu[p2]), 0, pic->width() - 1);
            const int tv = std::clamp(int(w0 * qv[p0] + w1 * qv[p1] + w2 * qv[p2]), 0, pic->height() - 1);
            col = pic->get(tu, tv);
            if (!(col >> 24)) continue;
          }
          fb.put(x, y, col | 0xFF000000u);
        }
    };
    tri(0, 1, 2);
    tri(1, 3, 2);
  }
}

// A quad (corners 0 1 / 2 3, room px) textured from a picture, its colours
// scaled by shade / 0x80; added in, or drawn over (see-through texels
// skipped). Without the picture, `flat` fills it.
void draw_pic_quad(Framebuffer& fb, const Framebuffer* pic, const int (&x)[4], const int (&y)[4], const int (&u)[4],
                   const int (&v)[4], int shade, bool add, uint32_t flat, int cam_x, int cam_y) {
  double qx[4], qy[4];
  for (int k = 0; k < 4; ++k) { qx[k] = x[k] - cam_x; qy[k] = y[k] - cam_y; }
  auto tri = [&](int p0, int p1, int p2) {
    const double area = (qx[p1] - qx[p0]) * (qy[p2] - qy[p0]) - (qx[p2] - qx[p0]) * (qy[p1] - qy[p0]);
    if (area == 0) return;
    const int x0 = std::max(0, int(std::floor(std::min({qx[p0], qx[p1], qx[p2]}))));
    const int x1 = std::min(fb.width() - 1, int(std::ceil(std::max({qx[p0], qx[p1], qx[p2]}))));
    const int y0 = std::max(0, int(std::floor(std::min({qy[p0], qy[p1], qy[p2]}))));
    const int y1 = std::min(fb.height() - 1, int(std::ceil(std::max({qy[p0], qy[p1], qy[p2]}))));
    for (int py = y0; py <= y1; ++py)
      for (int px = x0; px <= x1; ++px) {
        const double cx = px + 0.5, cy = py + 0.5;
        const double w1 = ((cx - qx[p0]) * (qy[p2] - qy[p0]) - (qx[p2] - qx[p0]) * (cy - qy[p0])) / area;
        const double w2 = ((qx[p1] - qx[p0]) * (cy - qy[p0]) - (cx - qx[p0]) * (qy[p1] - qy[p0])) / area;
        const double w0 = 1 - w1 - w2;
        if (w0 < 0 || w1 < 0 || w2 < 0) continue;
        uint32_t c = flat;
        if (pic) {
          const int tu = std::clamp(int(w0 * u[p0] + w1 * u[p1] + w2 * u[p2]), 0, pic->width() - 1);
          const int tv = std::clamp(int(w0 * v[p0] + w1 * v[p1] + w2 * v[p2]), 0, pic->height() - 1);
          c = pic->get(tu, tv);
          if (!(c >> 24)) continue;
        }
        const int r = std::min(255, red(c) * shade / 0x80), g = std::min(255, green(c) * shade / 0x80),
                  b = std::min(255, blue(c) * shade / 0x80);
        if (add) {
          const uint32_t was = fb.get(px, py);
          fb.put(px, py, rgb(uint8_t(std::min(255, red(was) + r)), uint8_t(std::min(255, green(was) + g)),
                             uint8_t(std::min(255, blue(was) + b))));
        } else {
          fb.put(px, py, rgb(uint8_t(r), uint8_t(g), uint8_t(b)));
        }
      }
  };
  tri(0, 1, 2);
  tri(1, 3, 2);
}

// A whole picture of the stage's, cut from a texture page (<stage>_<name>),
// in a palette.
const Framebuffer* stage_picture(const char* name, int palette, int frame) {
  // Made again when the palette's colours have changed since.
  struct Made { Framebuffer picture; std::array<uint16_t, 16> colours; };
  static std::map<std::tuple<uint32_t, int, int>, Made> made;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_" + name) : nullptr;
  if (!set || !set->has_frame(frame)) return nullptr;
  const std::tuple key{set->id, palette, frame};
  const auto* own = g_sprite_bank->palettes.find(palette);
  const std::array<uint16_t, 16> colours = own ? *own : std::array<uint16_t, 16>{};
  auto it = made.find(key);
  if (it == made.end() || it->second.colours != colours) {
    const SpriteSet::Part& part = set->frames[size_t(frame)].front();
    Framebuffer p(part.w, part.h);
    p.clear(0);
    SpriteDraw d;
    d.palette = 0x8000 | palette;
    draw_sprite(p, g_sprite_bank->palettes, *set, frame, 0, 0, d);
    it = made.insert_or_assign(key, Made{std::move(p), colours}).first;
  }
  return &it->second.picture;
}
// (The Abandoned Mine keeps its colours elsewhere.)
int weed_colours() { return g_sprite_stage == "chi" ? 0x206 : 0x252; }
const Framebuffer* weed_picture(int palette) { return stage_picture("weed", palette); }

// Plate Lord's legs, forearm and chain (enemy.cpp): strips of his armour
// and the links, stretched between his joints; plain strokes without them.
const GameTable<int16_t> kPlateLimbs("enemy.plate_lord_legs", 8);  // thigh, its half-width, shin, its half-width, for each leg

// One strip from (x0, y0) to (x1, y1), `half` px to either side across
// `angle` (0 straight down, a 0x1000 turn; mirrored with him).
void draw_plate_limb(Framebuffer& fb, int palette, int x0, int y0, int x1, int y1, int angle, int half, bool flip,
                     const int (&u)[4], const int (&v)[4], int cam_x, int cam_y) {
  const int across = (half * icos(angle) >> 12) * (flip ? -1 : 1), down = half * isin(angle) >> 12;
  const int x[4] = {x0 - across, x0 + across, x1 - across, x1 + across};
  const int y[4] = {y0 - down, y0 + down, y1 - down, y1 + down};
  draw_pic_quad(fb, stage_picture("plate_limbs", palette), x, y, u, v, 0x80, false, rgb(140, 140, 155), cam_x, cam_y);
}

void draw_plate_lord_limbs(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int kSteel = g_sprite_stage == "are" ? 0x226 : 0x22B, kPlate = kSteel + 1;  // his colours, as the stage keeps them
  if (e.kind == EnemyKind::PlateLordFoot) {  // his thigh, then his shin from 4 px over the knee
    const bool near = e.delay != 0;
    const int hip = e.anchor, knee = e.cycle;
    const int half_thigh = kPlateLimbs[size_t(e.delay * 4 + 1)], half_shin = kPlateLimbs[size_t(e.delay * 4 + 3)];
    const int kx = fx_floor(e.aux_x), ky = fx_floor(e.aux_y);
    static constexpr int far_u[4] = {0x7A, 0x82, 0x6D, 0x77}, far_v[4] = {0x19, 0x22, 0x25, 0x2E};
    static constexpr int near_u[4] = {0x6B, 0x7A, 0x73, 0x82}, near_v[4] = {2, 2, 0xF, 0xF};
    static constexpr int far_shin_u[4] = {0x24, 0x34, 0x24, 0x34}, far_shin_v[4] = {0x39, 0x39, 0x57, 0x57};
    static constexpr int near_shin_u[4] = {0x36, 0x47, 0x3F, 0x4F}, near_shin_v[4] = {0x3B, 0x3B, 0x59, 0x59};
    draw_plate_limb(fb, kPlate, e.death_x, e.death_y, kx, ky, hip, half_thigh, e.flip, near ? near_u : far_u,
                    near ? near_v : far_v, cam_x, cam_y);
    const int top_x = fx_floor(e.aux_x + (e.flip ? -1 : 1) * 4 * isin(knee) * 16), top_y = fx_floor(e.aux_y - 4 * icos(knee) * 16);
    draw_plate_limb(fb, kSteel, top_x, top_y, fx_floor(e.x), fx_floor(e.y), knee, half_shin, e.flip,
                    near ? near_shin_u : far_shin_u, near ? near_shin_v : far_shin_v, cam_x, cam_y);
  } else if (e.kind == EnemyKind::PlateLordArm) {  // his forearm, then the whip's handle
    const auto& t = e.joint.trail;
    static constexpr int fore_u[4] = {0x37, 0x3F, 0x30, 0x38}, fore_v[4] = {0, 5, 0xC, 0x10};
    static constexpr int grip_u[4] = {0x50, 0x50, 0x38, 0x38}, grip_v[4] = {0x10, 0x20, 0x10, 0x20};
    draw_plate_limb(fb, kPlate, t[0], t[1], t[2], t[3], e.turn_left, 4, e.flip, fore_u, fore_v, cam_x, cam_y);
    draw_plate_limb(fb, kSteel, t[4], t[5], t[6], t[7], e.cycle, 8, e.flip, grip_u, grip_v, cam_x, cam_y);
  } else {  // the ten links, 6 px each
    static constexpr int u[4] = {0x68, 0x6E, 0x68, 0x6E}, v[4] = {0x48, 0x48, 0x4E, 0x4E};
    for (size_t i = 0; i < 10; ++i) {
      const int x = (e.joint.trail[i * 2] >> 8) - 3, y = (e.joint.trail[i * 2 + 1] >> 8) - 3;
      draw_pic_quad(fb, stage_picture("plate_limbs", kPlate), {x, x + 6, x, x + 6}, {y, y, y + 6, y + 6}, u, v, 0x80, false,
                    rgb(110, 110, 120), cam_x, cam_y);
    }
  }
}

// The Corpseweed's stalk and leaves (enemy.cpp, update_corpseweed), behind
// its head: the stalk mirrored (u 0x40 to 0x18), its foot's v sinking as it
// withers.
void draw_corpseweed_growth(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.path.size() < 20) return;
  const int* q = e.path.data();
  const Framebuffer* pic = weed_picture(weed_colours());
  {
    const int x[4] = {q[8], q[9], q[10], q[11]}, y[4] = {q[12], q[13], q[14], q[15]};
    const int u[4] = {0x40, 0x18, 0x40, 0x18}, v[4] = {0, 0, q[18], q[19]};
    draw_pic_quad(fb, pic, x, y, u, v, q[17], false, rgb(60, 140, 60), cam_x, cam_y);
  }
  const int x[4] = {q[0], q[1], q[2], q[3]}, y[4] = {q[4], q[5], q[6], q[7]};
  const int u[4] = {0, 0x18, 0, 0x18}, v[4] = {0x28, 0x28, 0x50, 0x50};
  draw_pic_quad(fb, pic, x, y, u, v, q[16], false, rgb(40, 170, 70), cam_x, cam_y);
}

// The spit's splash: a fan of spray added in, fading.
void draw_spit_splash(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.path.size() < 9 || e.step_s == 0) return;
  const int* q = e.path.data();
  const int x[4] = {q[0], q[1], q[2], q[3]}, y[4] = {q[4], q[5], q[6], q[7]};
  const int u[4] = {0x40, 0x80, 0x40, 0x80}, v[4] = {0x40, 0x40, 0x80, 0x80};
  draw_pic_quad(fb, weed_picture(weed_colours() + 3), x, y, u, v, q[8], true, rgb(40, 90, 40), cam_x, cam_y);
}

void draw_enemy_placeholder(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  Rect b = e.body();
  if (b.empty()) {
    if (e.is_effect() || e.frame == 0) return;
    b = Rect{fx_floor(e.x) - 3, fx_floor(e.y) - 3, 6, 6};
  }
  uint32_t c = rgb(140, 150, 170);
  switch (e.kind) {
    case EnemyKind::Zombie: c = rgb(110, 140, 100); break;
    case EnemyKind::Bat: c = rgb(90, 70, 110); break;
    case EnemyKind::BoneScimitar: c = rgb(225, 220, 200); break;
    case EnemyKind::Warg: c = rgb(120, 110, 140); break;
    case EnemyKind::Merman: case EnemyKind::Merman2: c = rgb(60, 140, 120); break;
    case EnemyKind::Fireball: case EnemyKind::WaterBlast: c = rgb(250, 140, 40); break;
    case EnemyKind::PrizeDrop: c = rgb(240, 80, 120); break;
    case EnemyKind::EquipDrop: c = rgb(240, 220, 120); break;
    default: break;
  }
  if (e.flash & 1) c = rgb(255, 255, 255);
  fb.fill_rect(b.x - cam_x, b.y - cam_y, b.w, b.h, c);
}

// The Sluice Wraith and its hook (an original enemy; no pictures yet):
// stand-in shapes. The wraith a tall dark-blue box, a pale square where
// its face would be on the side it faces; the hook a small grey square,
// its chain a dotted line back to where it was thrown from.
void draw_wraith_standin(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const bool lit = e.flash & 1;
  if (e.kind == EnemyKind::WraithHook) {
    const int x0 = fx_floor(e.aux_x) - cam_x, y0 = fx_floor(e.aux_y) - cam_y;
    const int x1 = fx_floor(e.x) - cam_x, y1 = fx_floor(e.y) - cam_y;
    const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
    for (int k = 0; k <= n; k += 3)
      fb.fill_rect(x0 + (x1 - x0) * k / std::max(n, 1), y0 + (y1 - y0) * k / std::max(n, 1), 2, 2, rgb(150, 120, 90));
    fb.fill_rect(x1 - 4, y1 - 4, 8, 8, rgb(170, 170, 180));
    return;
  }
  const Rect b = e.body();
  if (b.empty()) return;
  fb.fill_rect(b.x - cam_x, b.y - cam_y, b.w, b.h, lit ? rgb(255, 255, 255) : rgb(40, 70, 130));
  const int face_x = e.flip ? b.x + b.w - 7 : b.x + 1;
  fb.fill_rect(face_x - cam_x, b.y + 4 - cam_y, 6, 6, rgb(200, 230, 255));
}

// The Gargoyle Spout and its jet, and the Silt Leech (original enemies; no
// pictures yet): stand-in shapes. The spout a grey stone square with a dark
// mouth on the side it spouts from, a crack across it once it has taken
// half its hits, darker and mouthless when broken; before a jet a thin
// trickle runs from the mouth (step 2: the warning). The jet a pale blue
// bar. The leech a short pale bar, flattening as it burrows.
void draw_channel_standin(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const bool lit = e.flash & 1;
  if (e.kind == EnemyKind::SpoutJet) {
    const Rect b = e.body();
    fb.fill_rect(b.x - cam_x, b.y - cam_y, b.w, b.h, rgb(150, 200, 240));
    return;
  }
  if (e.kind == EnemyKind::SiltLeech) {
    const Rect b = e.body();
    if (b.empty()) return;
    fb.fill_rect(b.x - cam_x, b.y - cam_y, b.w, b.h, lit ? rgb(255, 255, 255) : rgb(215, 200, 170));
    const int mouth_x = e.flip ? b.x + b.w - 3 : b.x + 1;
    fb.fill_rect(mouth_x - cam_x, b.y + b.h / 2 - 1 - cam_y, 2, 2, rgb(120, 40, 40));
    return;
  }
  const int facing = e.params & 3;
  const int dx = facing == 1 ? -1 : facing == 2 ? 1 : 0, dy = facing == 0 ? 1 : 0;
  const int x = fx_floor(e.x) - cam_x, y = fx_floor(e.y) - cam_y;
  const bool broken = e.step == 4;
  fb.fill_rect(x - 8, y - 8, 16, 16, lit ? rgb(255, 255, 255) : broken ? rgb(70, 70, 75) : rgb(130, 130, 140));
  if (e.aux_state >= 5 || broken)
    for (int k = 0; k < 12; ++k) fb.fill_rect(x - 6 + k, y - 5 + k * 3 / 4, 1, 1, rgb(30, 30, 35));
  if (broken) return;
  fb.fill_rect(x + dx * 6 - 2, y + dy * 6 - 2, 4, 4, rgb(20, 20, 30));
  if (e.step == 2) {  // the warning trickle, as long as the jet will be
    const int len = std::max(e.anchor, 8);
    const int mx = x + dx * 9, my = y + dy * 9;
    if (dx) fb.fill_rect(dx < 0 ? mx - len : mx, my - 1, len, 2, rgb(150, 200, 240));
    else fb.fill_rect(mx - 1, my, 2, len, rgb(150, 200, 240));
  }
}

}  // namespace

namespace {
// The twin boss fight's sealing blocks (priority 0x88): the stage's overlay
// set 1, frame 8, in its parts' own palettes, as the original's
// EntityBossRoomBlock draws them (decomp: st/nz0/bossfight.c, g_EInitBossDoor).
// Plain stone squares only when the pack has no pictures for the stage.
void draw_twin_blocks(Framebuffer& fb, int cam_x, int cam_y, int z0, int z1) {
  constexpr int kBlockZ = 0x88, kBlockFrame = 8;
  if (!g_twin || !g_twin->active || kBlockZ < z0 || kBlockZ >= z1) return;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ovl1") : nullptr;
  if (set && !set->has_frame(kBlockFrame)) set = nullptr;
  for (const TwinBlock& b : g_twin->blocks) {
    if (b.step == 0 || b.step == 4) continue;
    if (set) {
      draw_sprite(fb, g_sprite_bank->palettes, *set, kBlockFrame, fx_floor(b.x) - cam_x, b.y - cam_y, SpriteDraw{});
      continue;
    }
    const int x = fx_floor(b.x) - b.half - cam_x, y = b.y - b.half - cam_y, w = b.half * 2;
    fb.fill_rect(x, y, w, w, rgb(118, 112, 104));
    fb.fill_rect(x, y, w, 1, rgb(168, 160, 150));
    fb.fill_rect(x, y, 1, w, rgb(150, 142, 132));
    fb.fill_rect(x, y + w - 1, w, 1, rgb(62, 58, 54));
    fb.fill_rect(x + w - 1, y, 1, w, rgb(70, 66, 60));
  }
}
}  // namespace

// The twin bosses and their pieces: original stand-in shapes, by pose.
void draw_twin_standin(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  using namespace twin_pose;
  Rect b = e.body();
  if (b.empty()) return;
  b.x -= cam_x;
  b.y -= cam_y;
  const bool white = e.flash & 1;
  auto col = [&](uint32_t c) { return white ? rgb(255, 255, 255) : c; };
  switch (e.kind) {
    case EnemyKind::TwinGround: {
      fb.fill_rect(b.x, b.y, b.w, b.h, col(e.frame == P_DYING ? rgb(200, 90, 60) : rgb(150, 128, 96)));
      fb.fill_rect(b.x + 3, b.y, b.w - 6, 9, col(rgb(110, 92, 70)));          // head
      const int eye = e.flip ? b.x + b.w - 9 : b.x + 5;                       // the side it faces
      fb.fill_rect(eye, b.y + 3, 4, 2, col(rgb(250, 230, 120)));
      fb.fill_rect(b.x, b.y + b.h - 3, b.w, 3, col(rgb(90, 76, 58)));         // feet
      break;
    }
    case EnemyKind::TwinFlyer: {
      const bool rage = e.anchor || e.frame == F_RAGE;
      fb.fill_rect(b.x, b.y, b.w, b.h, col(rage ? rgb(190, 60, 70) : rgb(112, 84, 150)));
      const int eye = e.flip ? b.x + b.w - 8 : b.x + 4;
      fb.fill_rect(eye, b.y + 4, 4, 2, col(rgb(255, 240, 160)));
      const bool flying = e.frame < F_LAND || e.frame == F_BIG || e.frame == F_CARRY;
      if (flying) {  // wings: bars beside the body, up on a beat
        const int wy = (e.frame == F_FLAP || e.frame == F_CARRY) ? b.y - 2 : b.y + 8;
        const uint32_t wing = col(rage ? rgb(150, 40, 50) : rgb(80, 60, 112));
        fb.fill_rect(b.x - 14, wy, 14, 4, wing);
        fb.fill_rect(b.x + b.w, wy, 14, 4, wing);
      }
      break;
    }
    case EnemyKind::TwinWeapon:
      fb.fill_rect(b.x, b.y, b.w, b.h, col(rgb(196, 200, 212)));
      break;
    case EnemyKind::TwinGroundShot:
      fb.fill_rect(b.x, b.y, b.w, b.h, col(rgb(120, 220, 255)));
      break;
    case EnemyKind::TwinFlyerShot:
      fb.fill_rect(b.x, b.y, b.w, b.h, col(rgb(255, 110, 50)));
      break;
    case EnemyKind::TwinFlyerBigShot:
      fb.fill_rect(b.x, b.y, b.w, b.h, col(rgb(255, 190, 60)));
      fb.fill_rect(b.x + b.w / 4, b.y + b.h / 4, b.w / 2, b.h / 2, col(rgb(255, 245, 200)));
      break;
    case EnemyKind::TwinTrail:
      for (int y = 0; y < b.h; ++y)
        for (int x = (y & 1); x < b.w; x += 2) fb.put(b.x + x, b.y + y, rgb(200, 120, 40));
      break;
    default:
      break;
  }
}

namespace {
// A triangle of grey added onto the picture, its shade blended between the
// corners' (the original's Gouraud-shaded translucent primitives).
void add_grey_triangle(Framebuffer& fb, const int (&x)[3], const int (&y)[3], const int (&v)[3]) {
  const int x0 = std::min({x[0], x[1], x[2]}), x1 = std::max({x[0], x[1], x[2]});
  const int y0 = std::min({y[0], y[1], y[2]}), y1 = std::max({y[0], y[1], y[2]});
  const int area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
  if (area == 0) return;
  for (int py = y0; py <= y1; ++py)
    for (int px = x0; px <= x1; ++px) {
      // Weights of the corners at this pixel (all one sign inside).
      const int w0 = (x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py);
      const int w1 = (x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py);
      const int w2 = area - w0 - w1;
      if ((area > 0 && (w0 < 0 || w1 < 0 || w2 < 0)) || (area < 0 && (w0 > 0 || w1 > 0 || w2 > 0))) continue;
      const int k = (w0 * v[0] + w1 * v[1] + w2 * v[2]) / area;
      if (k <= 0) continue;
      const uint32_t b = fb.get(px, py);
      auto add = [k](int c) { return uint8_t(std::min(255, c + k)); };
      fb.put(px, py, rgb(add(red(b)), add(green(b)), add(blue(b))));
    }
}
// Blade's sword trail (giant_brothers.cpp): quads between the blade's edge
// in each of its last seven frames, brighter toward the newest.
void draw_sword_trail(Framebuffer& fb, const Enemy& e) {
  const auto& t = e.joint.trail;
  for (int k = 0; k < 6; ++k) {
    const int* o = &t[size_t(k * 4)];        // the older edge
    const int* n = &t[size_t(k * 4 + 4)];    // the newer
    const int older = (k + 1) * 10, newer = k * 10;
    add_grey_triangle(fb, {n[0], n[2], o[0]}, {n[1], n[3], o[1]}, {newer, newer, older});
    add_grey_triangle(fb, {n[2], o[2], o[0]}, {n[3], o[3], o[1]}, {newer, older, older});
  }
}
}  // namespace

// The Owl Knight melting away (enemy.cpp, his FADING step): his kneeling
// picture in a 40 x 48 window about where he stood, drawn below the melt
// line, and above it a band of the 10 rows over the line, stretched down to
// it and added on, shaded from its top to its bottom.
void draw_knight_melt(Framebuffer& fb, const SpriteSet& set, const Enemy& e, int cam_x, int cam_y) {
  constexpr int W = 40, H = 48, BAND = 10;
  if (!set.has_frame(e.art)) return;
  Framebuffer pic(W, H);
  pic.clear(0);
  SpriteDraw d;
  d.palette = e.palette;
  d.flip = e.flip;
  draw_sprite(pic, g_sprite_bank->palettes, set, e.art, e.flip ? 27 : 13, 16, d);
  const int left = e.death_x - (e.flip ? 27 : 13) - cam_x, top = e.death_y - 16 - cam_y;
  const int melted = e.timer2;
  for (int r = BAND + melted; r < H; ++r)
    for (int x = 0; x < W; ++x)
      if (const uint32_t c = pic.get(x, r); c >> 24) fb.put(left + x, top + r, c);
  const int band_top = top + e.anchor, band_bottom = top + BAND + melted;
  const int h = band_bottom - band_top;
  for (int j = 0; j < h; ++j) {
    const int r = melted + j * BAND / h;
    if (r >= H) break;
    const int shade = e.alpha + (e.pal2 - e.alpha) * j / h;
    for (int x = 0; x < W; ++x) {
      const uint32_t c = pic.get(x, r);
      if (!(c >> 24)) continue;
      const uint32_t b = fb.get(left + x, band_top + j);
      auto add = [shade](int under, int over) { return uint8_t(std::min(255, under + over * shade / 128)); };
      fb.put(left + x, band_top + j, rgb(add(red(b), red(c)), add(green(b), green(c)), add(blue(b), blue(c))));
    }
  }
}

// Ctulhu burning away (enemy.cpp, ctulhu::burn): its last picture, gone
// below the rising line and darkening over the 40 px above it.
// TODO(verify): the original eats the picture away with rising smoke drawn
// into a copy of it; this shades it by distance from the line instead.
void draw_ctulhu_burn(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int W = 64, H = 112, OX = 32, OY = 72, FADE = 40;
  const int left = fx_floor(e.x) - OX - cam_x, top = fx_floor(e.y) - OY - cam_y;
  const int line = OY + e.anchor + 4;  // rows from the picture's top
  const SpriteSet* set = enemy_set(e);
  if (!set || !set->has_frame(e.art)) {  // stand-in: what is left above the line
    const int keep = std::clamp(line - FADE / 2, 0, H);
    fb.fill_rect(left + 12, top + 24, W - 24, std::max(0, keep - 24), rgb(140, 150, 170));
    return;
  }
  Framebuffer pic(W, H);
  pic.clear(0);
  SpriteDraw d;
  d.palette = e.palette;
  d.flip = e.flip;
  draw_sprite(pic, g_sprite_bank->palettes, *set, e.art, OX, OY, d);
  for (int r = 0; r < std::min(line, H); ++r) {
    const int keep = std::min(FADE, line - r);  // of FADE
    for (int x = 0; x < W; ++x) {
      const uint32_t c = pic.get(x, r);
      if (!(c >> 24)) continue;
      fb.put(left + x, top + r, rgb(red(c) * keep / FADE, green(c) * keep / FADE, blue(c) * keep / FADE));
    }
  }
}

// A thick straight stroke between two screen points (stand-in shapes for
// the pieces the original draws as stretched quads from its texture pages).
void stroke(Framebuffer& fb, int x0, int y0, int x1, int y1, int width, uint32_t color) {
  const int steps = std::max({std::abs(x1 - x0), std::abs(y1 - y0), 1});
  for (int k = 0; k <= steps; ++k) {
    const int x = x0 + (x1 - x0) * k / steps, y = y0 + (y1 - y0) * k / steps;
    fb.fill_rect(x - width / 2, y - width / 2, width, width, color);
  }
}

void draw_enemy_body(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);

// The shared effect pictures (extras.json, "effects"), by frame.
namespace effect_picture {
constexpr int BLOOD_SMALL = 1, BLOOD_BIG = 5, BLOOD_DROP = 11, ROUND_GLOW = 12, SMALL_LIGHT = 13, WATER_SHEET = 14, SPRAY = 15;
}
const SpriteSet* effect_pictures(int frame) {
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find("effects") : nullptr;
  return set && set->has_frame(frame) ? set : nullptr;
}

// One of them stretched to w x h px about (x, y).
void draw_effect(Framebuffer& fb, const SpriteSet& set, int frame, int x, int y, int w, int h, SpriteDraw d) {
  const SpriteSet::Part& p = set.frames[size_t(frame)][0];
  if (w <= 0 || h <= 0 || !p.w || !p.h) return;
  d.scale_x = w * 0x100 / p.w;
  d.scale_y = h * 0x100 / p.h;
  draw_sprite(fb, g_sprite_bank->palettes, set, frame, x, y, d);
}

// A standing piece of water: straight sides from x0 to x1, its top and foot
// (left and right end each) shaded `lit_top` to `lit_foot`, added in whole or
// at a quarter. `u0`-`u1` are the picture's columns, all of its rows from top
// to foot; a palette of 0 is white. Without the picture, plain pale blue.
struct WaterSheetDraw {
  int x0, x1, top_l, top_r, foot_l, foot_r;
  double u0, u1;
  int lit_top, lit_foot, palette;
  bool quarter;
};
void draw_water_sheet(Framebuffer& fb, int picture, const WaterSheetDraw& s) {
  const SpriteSet* set = effect_pictures(picture);
  const SpriteSet::Part* part = set ? &set->frames[size_t(picture)][0] : nullptr;
  const auto* pal = part && s.palette ? g_sprite_bank->palettes.find(s.palette) : nullptr;
  if (s.x1 <= s.x0) return;
  for (int x = std::max(0, s.x0); x < std::min(fb.width(), s.x1); ++x) {
    const double across = (x - s.x0 + 0.5) / (s.x1 - s.x0);
    const double top = s.top_l + (s.top_r - s.top_l) * across, foot = s.foot_l + (s.foot_r - s.foot_l) * across;
    if (top == foot) continue;
    const int from = std::max(0, int(std::ceil(std::min(top, foot) - 0.5)));
    const int to = std::min(fb.height(), int(std::ceil(std::max(top, foot) - 0.5)));
    for (int y = from; y < to; ++y) {
      const double down = std::clamp((y + 0.5 - top) / (foot - top), 0.0, 0.9999);
      uint32_t c = rgb(150, 170, 220);
      if (part) {
        const int u = std::clamp(int(s.u0 + (s.u1 - s.u0) * across), 0, part->w - 1), v = int(down * part->h);
        const uint8_t ink = part->index[size_t(v) * size_t(part->w) + size_t(u)];
        if (!ink) continue;
        if (s.palette && !pal) continue;
        const uint16_t raw = pal ? (*pal)[ink & 15] : 0x7FFF;
        if (!raw) continue;
        c = psx_rgb(raw);
      }
      const double lit = (s.lit_top + (s.lit_foot - s.lit_top) * down) / 128 / (s.quarter ? 4 : 1);
      const uint32_t under = fb.get(x, y);
      auto add = [&](int below, int ch) { return uint8_t(std::min(255, below + std::min(255, int(ch * lit)))); };
      fb.put(x, y, rgb(add(red(under), red(c)), add(green(under), green(c)), add(blue(under), blue(c))));
    }
  }
}

// What Alucard throws up in the water (water_effects.h), over him.
void draw_water_effects(Framebuffer& fb, int cam_x, int cam_y) {
  if (!g_water_fx) return;
  constexpr int kBlue = 0x162, kPale = 0x161;
  for (const WaterEffects::Sheet& s : g_water_fx->sheets) {
    if (!s.age) continue;
    const int foot = fx_floor(s.base) - cam_y, top = foot - fx_floor(s.rise);
    WaterSheetDraw d{s.left - cam_x, s.right - cam_x, top + s.lean, top - s.lean, foot + s.lean, foot - s.lean,
                     0, 30, s.top, s.foot, kBlue, true};
    if (!s.ripple) {
      d.u0 = s.cut_left * 32.0 / 28;
      d.u1 = d.u0 + (s.right - s.left) * 32.0 / 28;
    }
    draw_water_sheet(fb, effect_picture::WATER_SHEET, d);
    // Again over it: a ripple in a paler tone, a splash as plain white light
    // from its foot.
    if (s.ripple) {
      d.palette = kPale;
    } else {
      d.palette = 0;
      d.quarter = false;
      d.lit_top = 0;
      d.lit_foot = s.glow;
    }
    draw_water_sheet(fb, effect_picture::WATER_SHEET, d);
  }
  for (const WaterEffects::Puff& p : g_water_fx->puffs) {
    if (!p.age) continue;
    const int x = fx_floor(p.x) - cam_x, y = fx_floor(p.y) - cam_y, half = (p.age - 1) / 2 + 4;
    draw_water_sheet(fb, effect_picture::SPRAY,
                     {x - half, x + half, y - half, y - half, y + half, y + half, 0, 15, 128 - 3 * p.age,
                      std::max(0, 128 - 4 * p.age), kPale, false});
  }
  for (const WaterEffects::Drop& w : g_water_fx->drops) {
    if (!w.age) continue;
    const int x = fx_floor(w.x) - cam_x, y = fx_floor(w.y) - cam_y, k = w.light / 4;
    for (int dy = 0; dy < 2; ++dy)
      for (int dx = 0; dx < 2; ++dx) {
        const uint32_t c = fb.get(x + dx, y + dy);
        fb.put(x + dx, y + dy, rgb(uint8_t(std::min(255, red(c) + k)), uint8_t(std::min(255, green(c) + k)),
                                   uint8_t(std::min(255, blue(c) + k))));
      }
  }
}

// The bloody zombie's blood (enemy.cpp, update_blood).
void draw_blood(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int x = fx_floor(e.x) - cam_x, y = fx_floor(e.y) - cam_y;
  if (e.kind == EnemyKind::BloodDrip) {  // a red streak 8 px long, added in, shortening into the floor
    for (int k = 0; k < 8 - e.timer; ++k) {
      const uint32_t b = fb.get(x, y - k);
      fb.put(x, y - k, rgb(uint8_t(std::min(255, red(b) + 255 - k * 28)), green(b),
                           uint8_t(std::min(255, blue(b) + 48 - k * 4))));
    }
    return;
  }
  const SpriteSet* set = effect_pictures(effect_picture::BLOOD_DROP);
  if (e.kind == EnemyKind::BloodSpurt) {
    if (!e.step) return;
    if (set) draw_effect(fb, *set, effect_picture::BLOOD_DROP, x, y, 16, 16, SpriteDraw{});
    else fb.fill_rect(x - 1, y - 1, 3, 3, rgb(160, 0, 16));
    return;
  }
  const int t = e.timer - 2, way = e.flip ? 1 : -1;  // frames since the clouds came out
  if (t < 1) return;
  if (!set) {  // stand-in: a few red specks flung its way
    for (int k = 0; k < 6 && t < 28; ++k)
      fb.fill_rect(x + way * (t * (k + 2)) / 6, y - (t * (8 - k)) / 10 + t * t / 40, 2, 2, rgb(uint8_t(200 - t * 4), 0, 16));
    return;
  }
  // The small cloud: 16 px, a px wider every other frame, drifting 5/8 px a
  // frame and up at 3/8, slowing by 3/64; it turns a little faster as it
  // goes and flickers between its red and the shared red cycle.
  SpriteDraw d;
  const int small_x = x + way * 4 + fx_floor(way * t * FX(0.625));
  const int small_y = y + fx_floor(-t * FX(0.375) + t * (t - 1) / 2 * FX(0.046875));
  const int small = 16 + (t - 1) / 2;
  d.rotate = way * (0x200 + (t - 1) * 0x18);
  d.opacity = 0x60 - (t - 1) * 2;
  if (t & 1) d.palette = 0x8000 | 0x16D;
  draw_effect(fb, *set, effect_picture::BLOOD_SMALL + std::min((t - 1) / 8, 3), small_x, small_y, small, small, d);
  // The big one: for 24 frames, 8 x 16 px and 2 px more each way a frame,
  // drifting 3/4 px across and 1/2 up; its last pictures are 16 px high.
  if (t > 24) return;
  d = SpriteDraw{};
  const int k = (t - 1) / 4;
  d.rotate = way * 0x200;
  d.opacity = 0x80 - (t - 1) * 3;
  draw_effect(fb, *set, effect_picture::BLOOD_BIG + k, x + fx_floor(way * t * FX(0.75)), y - t / 2, 8 + (t - 1) * 2,
              k >= 4 ? 16 : 16 + (t - 1) * 2, d);
}

// The glow an Outer Wall axe knight or a sword lord goes up in, and the
// light over a sub-weapon thrown back out: `alpha` px across about it, its
// shade `pal2` (0x80 full), added in. Without the pictures, a soft white disc.
void draw_knight_glow(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int frame = e.kind == EnemyKind::PrizeDrop ? effect_picture::SMALL_LIGHT : effect_picture::ROUND_GLOW;
  if (const SpriteSet* set = effect_pictures(frame)) {
    SpriteDraw d;
    d.blend = e.spin == 2 ? blend_mode::QUARTER : blend_mode::ADD;
    d.opacity = e.pal2;
    draw_effect(fb, *set, frame, fx_floor(e.x) - cam_x, fx_floor(e.y) - cam_y, e.alpha, e.alpha, d);
    return;
  }
  const int size = e.alpha, r = size / 2;
  if (r <= 0) return;
  const int cx = fx_floor(e.x) - cam_x, cy = fx_floor(e.y) - cam_y;
  for (int y = -r; y < r; ++y)
    for (int x = -r; x < r; ++x) {
      const int d2 = x * x + y * y;
      if (d2 >= r * r) continue;
      const int k = (r * r - d2) * e.pal2 / (r * r);  // brightest in the middle
      const uint32_t was = fb.get(cx + x, cy + y);
      fb.put(cx + x, cy + y, rgb(uint8_t(std::min(255, red(was) + k)), uint8_t(std::min(255, green(was) + k)),
                                 uint8_t(std::min(255, blue(was) + k * 3 / 4))));
    }
}

// A Fishhead's bubble: one dot of blue light added in. Its red, green and blue
// lose the same amount each frame, so that only the blue (alpha) is left at the end.
void draw_fishhead_bubble(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int kRed = 0x60, kGreen = 0x40, kBlue = 0xC0;
  const int x = fx_floor(e.x) - cam_x, y = fx_floor(e.y) - cam_y, lost = kBlue - e.alpha;
  if (e.step != 1 || x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  const uint32_t was = fb.get(x, y);
  const auto lit = [lost](int under, int light) { return uint8_t(std::min(255, under + std::max(0, light - lost))); };
  fb.put(x, y, rgb(lit(red(was), kRed), lit(green(was), kGreen), lit(blue(was), kBlue)));
}

// A Fishhead's breath: a picture stretched out from the mouth, wide at its far
// end, then embers. It stays at the height it was breathed at (death_y), though
// its box follows a head that sinks.
void draw_fishhead_flame(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int kSet = 5, kPalette = 0x2E0, kEmbers = 0x30;  // set 4 is the heads'
  if (e.step == 0) return;
  if (e.step == 2 && e.timer2 < kEmbers) return draw_embers(fb, e.path, 2 * (kEmbers - e.timer2), cam_x, cam_y);
  const int mouth = fx_floor(e.x), at = e.death_y, way = e.flip ? 1 : -1;
  draw_stretched_picture(fb, kSet, e.frame, kPalette, {mouth + 52 * way, mouth, mouth + 64 * way, mouth},
                         {at - 48, at - 16, at + 12, at + 8}, rgb(230, 120, 40), cam_x, cam_y);
}

// The Frozen Shade's polygons (frozen_shade.h): its crystal, the wind's
// flakes and specks, and its icicles, each a flat colour added in.
void draw_shade_polygons(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  static std::vector<ShadePolygon> polys;
  polys.clear();
  frozen_shade_polygons(e, polys);
  static const int u[4] = {}, v[4] = {};
  for (const ShadePolygon& p : polys) draw_pic_quad(fb, nullptr, p.x, p.y, u, v, 0x80, true, rgb(p.r, p.g, p.b), cam_x, cam_y);
}

// The shade melting: its body's picture (frame 9) cut in two at the melt
// line; the upper part as it was, the lower part spread and dimming
// downward, both mixed half and half over what is behind.
void draw_shade_melt(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const ShadeMelt m = frozen_shade_melt(e);
  if (!m.shown) return;
  static Framebuffer body(1, 1);
  if (body.width() != fb.width() || body.height() != fb.height()) body.resize(fb.width(), fb.height());
  body.clear(0);
  Enemy whole = e;
  whole.frame = 9;
  whole.blend = 0;
  whole.opacity = -1;
  draw_enemy_body(body, whole, cam_x, cam_y);
  auto texel = [&](int room_x, int room_y) -> uint32_t {
    const int bx = room_x - cam_x, by = room_y - cam_y;
    if (bx < 0 || by < 0 || bx >= body.width() || by >= body.height()) return 0;
    return body.get(bx, by);
  };
  auto mix = [&](int room_x, int room_y, uint32_t c, int shade) {
    const int sx = room_x - cam_x, sy = room_y - cam_y;
    if (!(c >> 24) || sx < 0 || sy < 0 || sx >= fb.width() || sy >= fb.height()) return;
    const uint32_t lit = rgb(uint8_t(red(c) * shade / 0x80), uint8_t(green(c) * shade / 0x80), uint8_t(blue(c) * shade / 0x80));
    fb.put(sx, sy, blend(fb.get(sx, sy), lit, 0x00));
  };
  if (m.upper_shown)
    for (int y = m.top; y < m.cut; ++y)
      for (int x = m.left; x < m.left + 0x10; ++x) mix(x, y, texel(x, y), 0x80);
  const int rows = m.bottom - m.cut;
  for (int y = m.cut; y < m.bottom; ++y) {
    const double t = rows > 0 ? double(y - m.cut) / rows : 0;
    const double l = m.top_l + (m.bottom_l - m.top_l) * t, r = m.top_r + (m.bottom_r - m.top_r) * t;
    const int shade = int(0x80 + (m.bottom_shade - 0x80) * t);
    const int row = m.top + int(m.cut_v + (m.bottom_v - m.cut_v) * t);
    for (int x = int(std::floor(l)); x < int(std::ceil(r)); ++x) {
      const int col = m.left + std::clamp(int((x + 0.5 - l) * 0x10 / std::max(1.0, r - l)), 0, 0xF);
      mix(x, y, texel(col, row), shade);
    }
  }
}

// The red of the Skull Lord's eye, 6 px square (the `skull_eye` picture; a red
// square without it). It lies over the eye's own picture, the black of the
// socket, and under the skull (decomp: e_skull_lord.h, one depth above the eye's).
void draw_skull_pupil(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.step == 0 || e.frame <= 0) return;
  const int l = e.death_x - 3, r = e.death_x + 3, t = e.death_y - 3, b = e.death_y + 3;
  draw_pic_quad(fb, stage_picture("skull_eye", 0x16D), {l, r, l, r}, {t, t, b, b}, {0, 7, 0, 7}, {0, 0, 7, 7}, 0x80,
                false, rgb(0xD0, 0x20, 0x20), cam_x, cam_y);
}

void draw_enemy(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const bool lib_fight_entity = e.kind >= EnemyKind::LesserDemon && e.kind <= EnemyKind::MudmanPiece;
  if (lib_fight_entity && !e.gone) draw_lib_fight_extras(fb, e, cam_x, cam_y, false);
  draw_enemy_wake(fb, e, cam_x, cam_y);
  draw_enemy_body(fb, e, cam_x, cam_y);
  if (e.gone) return;
  if (e.kind == EnemyKind::DiploFireball) draw_fireball_trail(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::FishheadBubble) draw_fishhead_bubble(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::FrozenShade || e.kind == EnemyKind::FrozenShadeIcicle) draw_shade_polygons(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::FrozenShade) draw_shade_melt(fb, e, cam_x, cam_y);
  if (lib_fight_entity) draw_lib_fight_extras(fb, e, cam_x, cam_y, true);
  if (e.kind == EnemyKind::ArmorLord || e.kind == EnemyKind::ArmorLordFlame) draw_armor_lord_fire(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::PrizeDrop && e.step == 7 && e.alpha) draw_knight_glow(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::AxeKnightBlue && e.spin) draw_knight_glow(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::SwordLord && e.step == 6 && e.step_s && e.timer2 < 5) draw_knight_glow(fb, e, cam_x, cam_y);
  draw_beast_after(fb, e, cam_x, cam_y);
  draw_quarters_after(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::LairGate) draw_lair_gate_top(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::HuntingGirl || e.kind == EnemyKind::Hippogryph) draw_chapel_after(fb, e, cam_x, cam_y);
}

void draw_enemy_body(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.gone) return;
  if (e.smoky) {  // the same picture in the dull colours, mixed half
    Enemy dull = e;
    dull.smoky = false;
    dull.palette = 0x8000 | 0x195;
    dull.blend = blend_mode::HALF;
    return draw_enemy_body(fb, dull, cam_x, cam_y);
  }
  if (e.kind == EnemyKind::Ctulhu && e.art > 0 && e.frame == 0) return draw_ctulhu_burn(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::OwlKnight && e.art > 0 && e.frame == 0) {
    if (const SpriteSet* set = enemy_set(e)) {
      draw_knight_melt(fb, *set, e, cam_x, cam_y);
    } else {  // stand-in: what is left below the melt line
      const int left = e.death_x - (e.flip ? 27 : 13) - cam_x, top = e.death_y - 16 - cam_y + 10 + e.timer2;
      fb.fill_rect(left, top, 40, std::max(0, 38 - e.timer2), rgb(140, 150, 170));
    }
    return;
  }
  if (e.kind == EnemyKind::GiantWeapon && e.params == int(EnemyKind::Blade) && e.joint.lit) draw_sword_trail(fb, e);
  if (draw_enemy_shape(fb, e, cam_x, cam_y)) return;
  if (e.kind == EnemyKind::FishheadFlame) return draw_fishhead_flame(fb, e, cam_x, cam_y);
  if (draw_scylla_special(fb, e, cam_x, cam_y)) return;
  if (draw_chapel_special(fb, e, cam_x, cam_y)) return;
  if (draw_mine_special(fb, e, cam_x, cam_y) || draw_catacombs_special(fb, e, cam_x, cam_y)) return;
  if (draw_granfaloon_special(fb, e, cam_x, cam_y)) return;
  if (draw_olrox_special(fb, e, cam_x, cam_y)) return;
  if (draw_arena_special(fb, e, cam_x, cam_y)) return;
  if (draw_quarters_special(fb, e, cam_x, cam_y)) return;
  if (draw_richter_special(fb, e, cam_x, cam_y)) return;
  if (e.kind == EnemyKind::Doppelganger || e.kind == EnemyKind::DopKnife) { draw_dop(fb, e, cam_x, cam_y); return; }
  if (e.kind == EnemyKind::TwinGround || e.kind == EnemyKind::TwinFlyer ||
      (e.kind >= EnemyKind::TwinWeapon && e.kind <= EnemyKind::TwinTrail)) {
    // The stage's own pictures once the entity has taken its set (twin
    // boss pieces with art 0 show nothing: the held weapon is part of the
    // ground fighter's frames); stand-ins without them.
    const SpriteSet* set = e.anim_set ? enemy_set(e) : nullptr;
    if (!set) { draw_twin_standin(fb, e, cam_x, cam_y); return; }
    if (!set->has_frame(e.art)) return;
    SpriteDraw d;
    d.palette = e.palette;
    d.flip = e.flip;
    d.blend = e.blend;
    d.opacity = e.opacity;
    d.scale_x = e.scale_x;
    d.scale_y = e.scale_y;
    d.rotate = e.rotate;
    const int sx = fx_floor(e.x) - cam_x, sy = fx_floor(e.y) - cam_y;
    draw_sprite(fb, g_sprite_bank->palettes, *set, e.art, sx, sy, d);
    // The flyer's far leg is a second entity in the original, shown only
    // with the frames that leave it out (32-37: carrying its partner) and
    // drawn over it (decomp: st/nz0/gaibon.c, EntityGaibonLeg).
    if (e.kind == EnemyKind::TwinFlyer && e.art >= 32 && e.art <= 37) {
      const int leg = e.art < 35 ? 38 : e.art == 35 ? 39 : 40;
      if (set->has_frame(leg)) draw_sprite(fb, g_sprite_bank->palettes, *set, leg, sx, sy, d);
    }
    return;
  }
  if (e.kind == EnemyKind::DhuronBolt && (e.step == 1 || e.step == 2)) { draw_dhuron_bolt(fb, e, cam_x, cam_y); return; }
  if (e.kind == EnemyKind::Spellbook || e.kind == EnemyKind::MagicTome) { draw_book(fb, e, cam_x, cam_y); return; }
  if (e.kind == EnemyKind::Corpseweed) draw_corpseweed_growth(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::CorpseweedSpit && e.step == 2) draw_spit_splash(fb, e, cam_x, cam_y);
  if ((e.kind == EnemyKind::PlateLordFoot || e.kind == EnemyKind::PlateLordArm || e.kind == EnemyKind::PlateLordChain) &&
      e.step != 0)
    draw_plate_lord_limbs(fb, e, cam_x, cam_y);
  if (e.kind == EnemyKind::FlailGuardFlail && e.path.size() == 4) {
    // Its chain: three links out from the guard's hand toward the ball,
    // each a small round light shrunk to 3 px and darkened.
    const Framebuffer* link = effect_picture_piece(13);
    const int x = e.path[0], y = e.path[1], dx = e.path[2] / 4, dy = e.path[3] / 4;
    for (int k = 1; k <= 3; ++k) {
      const int lx = x + dx * k - 3 - cam_x, ly = y + dy * k - 3 - cam_y;
      constexpr int DARK = 0x30;
      const Corner q[4] = {{double(lx), double(ly), 0, 0, DARK, DARK, DARK}, {lx + 3.0, double(ly), 32, 0, DARK, DARK, DARK},
                           {double(lx), ly + 3.0, 0, 32, DARK, DARK, DARK}, {lx + 3.0, ly + 3.0, 32, 32, DARK, DARK, DARK}};
      if (link) shade_quad(fb, link, q, QUAD_OVER);
      else fb.fill_rect(lx, ly, 3, 3, rgb(0x50, 0x50, 0x58));
    }
  }
  if (e.kind == EnemyKind::MusketShot && e.aux_state) {  // the shot's grey line, (0x68, 0x68, 0x70)
    const int y = e.alpha - cam_y;
    const int a = std::min(e.death_x, e.death_y) - cam_x, b = std::max(e.death_x, e.death_y) - cam_x;
    fb.fill_rect(a, y, b - a + 1, 1, rgb(0x68, 0x68, 0x70));
  }
  if (e.kind == EnemyKind::DiploDrool) {
    // A streak from its top (anchor) to the drop, added in: (64, 64, 255)
    // at the drop fading to (0, 0, 16) at the top.
    if (e.step == 0) return;
    const int x = fx_floor(e.x) - cam_x, y0 = fx_floor(e.y) - cam_y, y1 = e.anchor - cam_y;
    const int len = std::max(1, y0 - y1);
    for (int y = y1; y <= y0; ++y) {
      const int k = y - y1;
      const int r = 64 * k / len, b = 16 + (255 - 16) * k / len;
      const uint32_t was = fb.get(x, y);
      fb.put(x, y, rgb(uint8_t(std::min(255, red(was) + r)), uint8_t(std::min(255, green(was) + r)),
                       uint8_t(std::min(255, blue(was) + b))));
    }
    return;
  }
  if (e.kind == EnemyKind::AcidDrop) {  // a 1 x 2 tile, (0x20, 0x20, 0xC0) added in
    if (e.frame < 0) return;
    const int x = fx_floor(e.x) - cam_x, y = fx_floor(e.y) - cam_y;
    for (int k = 0; k < 2; ++k) {
      const uint32_t b = fb.get(x, y + k);
      fb.put(x, y + k, rgb(uint8_t(std::min(255, red(b) + 0x20)), uint8_t(std::min(255, green(b) + 0x20)),
                           uint8_t(std::min(255, blue(b) + 0xC0))));
    }
    return;
  }
  if (e.kind == EnemyKind::BloodDrip || e.kind == EnemyKind::BloodSplatter || e.kind == EnemyKind::BloodSpurt) {
    draw_blood(fb, e, cam_x, cam_y);
    return;
  }
  if (e.def_name == "relic_orb") {
    // The relic's own icon (the equipment icons' picture and palette, or the
    // set a pack gives for a relic of its own), its brightness flickering between full and half every 4 frames.
    if (g_sprite_bank && g_item_db && e.params >= 0 && e.params < int(g_item_db->relics.size())) {
      const ItemDb::Relic& rl = g_item_db->relics[size_t(e.params)];
      const SpriteSet* icons = g_sprite_bank->find(rl.set.empty() ? "items" : rl.set);
      if (icons && icons->has_frame(rl.icon)) {
        SpriteDraw d;
        d.palette = 0x8000 | (rl.set.empty() ? 0x1000 + rl.icon_palette : rl.icon_palette);
        d.opacity = (e.timer & 4) ? 0x80 : 0xFF;
        draw_sprite(fb, g_sprite_bank->palettes, *icons, rl.icon, fx_floor(e.x) - cam_x, fx_floor(e.y) - cam_y, d);
        return;
      }
    }
    // Without the icons: a plain glow.
    const int cx = fx_floor(e.x) - cam_x, cy = fx_floor(e.y) - cam_y;
    const int pulse = int((e.age / 4) % 8), r = 6;
    for (int y = -r; y <= r; ++y)
      for (int x = -r; x <= r; ++x) {
        const int d = x * x + y * y;
        if (d > r * r) continue;
        const uint32_t b = fb.get(cx + x, cy + y);
        const int k = 40 + (r * r - d) * (6 + pulse);
        auto add = [k](int v, int f) { const int t = v + k * f / 8; return uint8_t(t > 255 ? 255 : t); };
        fb.put(cx + x, cy + y, rgb(add(red(b), 6), add(green(b), 7), add(blue(b), 8)));
      }
    return;
  }
  if (e.kind == EnemyKind::Waterfall) {
    if (e.z >= 0x40) draw_waterfall(fb, e, cam_x, cam_y);  // those behind were drawn with the room
    return;
  }
  if (e.kind == EnemyKind::WaterSheet) { draw_water_sheet(fb, e, cam_x, cam_y); return; }
  if (e.kind == EnemyKind::ChannelBits) { draw_channel_bits(fb, e, cam_x, cam_y); return; }
  if (e.kind == EnemyKind::BossPrize) { draw_boss_prize(fb, e, g_sprite_bank, cam_x, cam_y); return; }
  // The Northern Channel's enemies: their pack's pictures when it has them
  // (a set named after the definition), else stand-in shapes.
  const bool channel = e.kind == EnemyKind::SluiceWraith || e.kind == EnemyKind::WraithHook ||
                       e.kind == EnemyKind::GargoyleSpout || e.kind == EnemyKind::SpoutJet ||
                       e.kind == EnemyKind::SiltLeech;
  if (e.kind == EnemyKind::WraithHook && e.frame > 0 && enemy_set(e) && enemy_set(e)->has_frame(18)) {
    // Its chain: links back to where it was thrown from (frame 18).
    const SpriteSet& set = *enemy_set(e);
    SpriteDraw d;
    d.palette = e.palette;
    const int x0 = fx_floor(e.aux_x), y0 = fx_floor(e.aux_y), x1 = fx_floor(e.x), y1 = fx_floor(e.y);
    const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0)) / 4;
    for (int k = 0; k < n; ++k)
      draw_sprite(fb, g_sprite_bank->palettes, set, 18, x0 + (x1 - x0) * k / std::max(n, 1) - cam_x,
                  y0 + (y1 - y0) * k / std::max(n, 1) - cam_y, d);
  }
  if (e.kind == EnemyKind::SpoutJet && enemy_set(e) && enemy_set(e)->has_frame(33)) {
    // A tight, twisting run of water down its length, or one flying sideways.
    const SpriteSet& set = *enemy_set(e);
    SpriteDraw d;
    d.palette = 0x8000 | e.palette;
    d.blend = 0x10;
    const Rect b = e.body();
    const int t = e.frame;
    // How far a 32 px run would stand out past the jet's end: the last one is
    // laid that much further back, in the picture whose twist meets the one before.
    const auto past = [](int to, int end, int all) { return all >= 32 ? std::max(0, to - end) : 0; };
    if (e.params == 0) {
      for (int y = b.y; y < b.y + b.h; y += 32) {
        const int over = past(y + 32, b.y + b.h, b.h);
        draw_sprite(fb, g_sprite_bank->palettes, set, 26 + (t + over / 4) % 8, fx_floor(e.x) - cam_x, y - over - cam_y, d);
      }
      draw_sprite(fb, g_sprite_bank->palettes, set, 9 + (t / 4) % 4, fx_floor(e.x) - 16 - cam_x, b.y + b.h - 12 - cam_y, d);
    } else {
      d.flip = e.params == 2;
      for (int x = b.x; x < b.x + b.w; x += 32) {
        const int over = past(x + 32, b.x + b.w, b.w), on = d.flip ? over / 4 : 8 - over / 4;
        draw_sprite(fb, g_sprite_bank->palettes, set, 14 + (t + on) % 8, (d.flip ? x + 32 : x) - over - cam_x,
                    fx_floor(e.y) - cam_y, d);
      }
      // Where it breaks against the wall: spray thrown back (frames 22-25).
      if (set.has_frame(25))
        draw_sprite(fb, g_sprite_bank->palettes, set, 22 + (t / 3) % 4, (d.flip ? b.x + b.w : b.x) - cam_x,
                    fx_floor(e.y) - cam_y, d);
    }
    return;
  }
  if (channel && (e.anim_set != 0 || e.frame <= 0 || !enemy_set(e))) {
    if (e.kind == EnemyKind::SluiceWraith || e.kind == EnemyKind::WraithHook) draw_wraith_standin(fb, e, cam_x, cam_y);
    else draw_channel_standin(fb, e, cam_x, cam_y);
    return;
  }
  const SpriteSet* set = enemy_set(e);
  if (!set) {  // (just made and not dressed yet: nothing, as in the original)
    // A box stands in for a picture that isn't there. With the disc's pictures
    // in, what shows none (frame 0) is meant to be unseen: the reach of a
    // weapon already drawn in its owner's hand.
    const bool unseen = g_sprite_bank && !g_sprite_bank->empty() && e.frame <= 0 && e.kind != EnemyKind::Dummy && e.kind != EnemyKind::Walker;
    if (e.age > 0 && !unseen) draw_enemy_placeholder(fb, e, cam_x, cam_y);
    if (e.kind == EnemyKind::SkullLordEye) draw_skull_pupil(fb, e, cam_x, cam_y);
    return;
  }
  SpriteDraw d;
  d.flip = e.flip;
  d.blend = e.blend;
  d.opacity = e.opacity;
  d.scale_x = e.scale_x;
  d.scale_y = e.scale_y;
  d.rotate = e.rotate;
  int frame = e.frame;
  if (e.kind == EnemyKind::EquipDrop) {
    // The item's icon (16x16 about its centre) in the icon's palette; it
    // blinks bright for its first moments (the original cycles the icon's
    // palette slot; TODO: the exact brightening).
    if (!g_item_db) return;
    const int id = e.item & 0x7FFF;
    int icon = 0, pal = 0;
    if (id < item::NUM_HAND) {
      const ItemDb::Hand& h = g_item_db->hand_item(id);
      icon = h.icon;
      pal = h.icon_palette;
    } else {
      const ItemDb::Body& b = g_item_db->body_item(id - item::NUM_HAND);
      icon = b.icon;
      pal = b.icon_palette;
    }
    if (e.step >= 4 && (e.life & 2)) return;  // blinking out
    frame = icon;
    d.palette = 0x8000 | (0x1000 + pal);
    d.flip = false;
    if (e.timer > 0) d.opacity = (e.timer & 2) ? 0xFF : 0x80;  // glints as it lies there
  } else {
    if (frame <= 0) return;
    d.palette = e.palette;
    granfaloon_glow(e, d);
    if (e.kind == EnemyKind::KnightPiece || e.kind == EnemyKind::MarionettePiece || e.kind == EnemyKind::ChapelPart) {  // one part of a last picture
      if (e.params >= int(set->frames[size_t(frame)].size())) return;
      d.only_part = e.params;
    }
  }
  draw_sprite(fb, g_sprite_bank->palettes, *set, frame, fx_floor(e.x) - cam_x, fx_floor(e.y) - cam_y, d);
  if (e.kind == EnemyKind::SkullLordEye) draw_skull_pupil(fb, e, cam_x, cam_y);
}

// A stand-in streak over the swing's hitbox. TODO: the weapon's own
// pictures (WEAPON0.BIN's graphics for each weapon file) aren't drawn yet.
void draw_swing(Framebuffer& fb, const Player& pl, int cam_x, int cam_y) {
  const Rect a = pl.attack_box();
  if (a.empty()) return;
  const int x0 = a.x - cam_x, y0 = a.y - cam_y;
  const int mid = y0 + a.h / 2;
  for (int x = 0; x < a.w; ++x) {
    // Thickest near the body, tapering to the tip.
    const int along = pl.facing_left ? a.w - 1 - x : x;
    const int half = 1 + (a.h / 2 - 1) * (a.w - along) / a.w;
    for (int y = -half; y <= half; ++y) {
      const uint32_t b = fb.get(x0 + x, mid + y);
      const int k = 160 - 100 * (y < 0 ? -y : y) / (half + 1);
      auto add = [k](int v, int f) { const int r = v + f * k / 255; return uint8_t(r > 255 ? 255 : r); };
      fb.put(x0 + x, mid + y, rgb(add(red(b), 200), add(green(b), 220), add(blue(b), 255)));
    }
  }
}

// A candle: its current frame from the shared animation set, with glowing
// (blend-bit) pixels added in at a quarter as the original draws it; a plain
// little flame without the pictures. Once broken, a fading puff (ours).
void draw_prop(Framebuffer& fb, const Prop& p, const ObjectSprites* sprites, int cam_x, int cam_y) {
  if (p.kind == Prop::Kind::Breakable) {  // the stage's own set, by its table
    if (p.unseen()) return;
    if (g_sprite_bank && !p.lamp_anim.empty()) {  // its lamp, lit or left bare
      const SpriteSet* lamp = stage_overlay_set(p.lamp_set & 0x7FFF);
      if (lamp && lamp->has_frame(p.lamp_frame)) {
        SpriteDraw l;
        l.palette = p.lamp_palette;
        l.blend = p.lamp_blend;
        l.opacity = p.lamp_opacity;
        draw_sprite(fb, g_sprite_bank->palettes, *lamp, p.lamp_frame, p.x - cam_x, p.y - cam_y, l);
      }
    }
    if (p.broken && p.remains == 0) return;
    if (!g_sprite_bank) { draw_standin(fb, p.x - 8 - cam_x, p.y - 8 - cam_y, 16, 16, Standin::Item); return; }
    if (p.glow) {  // behind the flame, added in at a quarter (the quad's draw mode 0x60)
      const SpriteSet* glow = g_sprite_bank->find(g_sprite_stage + "_torch_glow");
      if (glow && glow->has_frame(1)) {
        SpriteDraw g;
        g.palette = 0x8000 | ((p.ticks & 2) ? 0x21B : 0x21C);
        g.blend = blend_mode::QUARTER;
        draw_sprite(fb, g_sprite_bank->palettes, *glow, 1, p.x - 23 - cam_x, p.y - 23 - cam_y, g);
      }
    }
    const SpriteSet* set = stage_overlay_set(p.set & 0x7FFF);
    if (!set) { draw_standin(fb, p.x - 8 - cam_x, p.y - 8 - cam_y, 16, 16, Standin::Item); return; }
    const int picture = p.broken ? p.remains : p.frame;
    if (!set->has_frame(picture)) return;
    SpriteDraw d;
    d.palette = p.palette;
    d.blend = p.broken ? 0 : p.blend;  // what's left is a plain picture (the bust's debris)
    draw_sprite(fb, g_sprite_bank->palettes, *set, picture, p.x - cam_x, p.y - cam_y, d);
    return;
  }
  if (p.kind != Prop::Kind::Candle) return;  // drawn with the room's scenery
  const int sx = p.x - cam_x, sy = p.y - cam_y;
  if (p.broken) {
    if (g_sprite_bank || p.puff <= 0) return;  // with the sets, the explosion entity shows it
    const int r = 2 + (16 - p.puff) / 2, k = p.puff * 8;
    for (int y = -r; y <= r; ++y)
      for (int x = -r; x <= r; ++x) {
        const int d = x * x + y * y;
        if (d > r * r || d < (r - 2) * (r - 2)) continue;
        const uint32_t b = fb.get(sx + x, sy + y);
        auto add = [k](int v) { return uint8_t(v + k > 255 ? 255 : v + k); };
        fb.put(sx + x, sy + y, rgb(add(red(b)), add(green(b)), add(blue(b))));
      }
    return;
  }
  if (sprites && p.frame >= 0 && p.frame < int(sprites->frames.size()) && !sprites->frames[size_t(p.frame)].empty()) {
    for (const ObjectSprites::Part& part : sprites->frames[size_t(p.frame)])
      for (int y = 0; y < part.h; ++y)
        for (int x = 0; x < part.w; ++x) {
          const uint32_t c = part.pixels[size_t(y) * part.w + x];
          const int fx = sx + part.x + x, fy = sy + part.y + y;
          if (!(c >> 24) || fx < 0 || fy < 0 || fx >= fb.width() || fy >= fb.height()) continue;
          fb.put(fx, fy, (c >> 24) == 0xFF ? c : blend(fb.get(fx, fy), c, 0x60));
        }
    return;
  }
  const bool tall = p.frame == 1;
  fb.fill_rect(sx - 1, sy, 3, 8, rgb(220, 210, 190));
  fb.fill_rect(sx - 1, sy - (tall ? 5 : 4), 3, tall ? 5 : 4, rgb(255, 170, 60));
  fb.put(sx, sy - 2, rgb(255, 240, 160));
}

void render_world(Framebuffer& fb, const Room& room, const Player& player, int cam_x, int cam_y,
                  bool show_collision, const std::vector<Enemy>* enemies, bool lightning_lit,
                  const std::vector<Prop>* props, const ObjectSprites* candle_sprites,
                  const std::vector<int>* object_slots, const std::vector<BgBlock>* blocks,
                  const StageSprites* stage_sprites, const CastleBridge* bridge, bool hide_player,
                  const CastleDoor* castle_door, const std::vector<Critter>* critters,
                  const std::vector<SkyFlash>* sky_flashes) {
  g_falls = enemies;
  // For the debug info: what the room and what the figures take.
  using Clock = std::chrono::steady_clock;
  const auto since = [](Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); };
  const Clock::time_point began = Clock::now();
  draw_times() = DrawTimes{};
  // Behind the tiles: a door inside the room, and him as he goes through it
  // or stands in a warp room's light.
  const bool show_hero = !hide_player;
  bool deep_door = false, hero_deep = hero_behind_tiles();
  if (g_red_doors)
    for (const RedDoor& d : *g_red_doors)
      if (d.inner) { deep_door = true; hero_deep |= d.step == RedDoor::PassThrough || d.step == RedDoor::PushOut; }
  hero_deep = hero_deep && room.has_art() && !show_collision;
  hide_player |= hero_deep;
  // Going through a floor on the Outer Wall's hidden lift, he is behind the
  // tiles, in the floor's rows alone.
  Mechanisms::Rows sunk;
  if (g_mechs && !hide_player && room.has_art() && !show_collision) sunk = g_mechs->rows_hiding(player);
  const bool hero_sunk = sunk.top < sunk.bottom;
  g_hero_deep = nullptr;
  if (deep_door || hero_deep || hero_sunk)
    g_hero_deep = [&, show_hero, hero_deep] {
      if (g_red_doors)
        for (const RedDoor& d : *g_red_doors)
          if (d.inner) draw_red_door(fb, d, cam_x, cam_y);
      if (hero_deep && show_hero) draw_player(fb, player, fx_floor(player.x) - cam_x, fx_floor(player.y) - cam_y);
      if (hero_sunk) {
        KeptRows rest(fb, sunk.top - cam_y, sunk.bottom - cam_y, true);
        draw_player(fb, player, fx_floor(player.x) - cam_x, fx_floor(player.y) - cam_y);
        rest.put_back();
      }
    };
  auto draw_actors = [&]() {
    if (props)
      for (const Prop& p : *props) draw_prop(fb, p, candle_sprites, cam_x, cam_y);
    // Entities by priority around the player's (0x94): behind first.
    std::vector<const Enemy*> order;
    if (enemies) {
      const bool tiles_drawn = room.has_art() && !show_collision;
      for (const Enemy& e : *enemies)
        if (!tiles_drawn || !behind_tiles(room, e)) order.push_back(&e);
      std::stable_sort(order.begin(), order.end(), [](const Enemy* a, const Enemy* b) { return a->z < b->z; });
    }
    size_t i = 0;
    // The red doors' leaves, at the player's priority less 0x20.
    draw_break_pieces(fb, true, cam_x, cam_y);
    for (; i < order.size() && order[i]->z <= kPlayerZ - 0x20; ++i) draw_enemy(fb, *order[i], cam_x, cam_y);
    draw_warp_rocks(fb, cam_x, cam_y);
    if (g_red_doors)
      for (const RedDoor& d : *g_red_doors)
        if (!d.inner || !room.has_art() || show_collision) draw_red_door(fb, d, cam_x, cam_y);
    if (g_clock_meeting) draw_clock_meeting(fb, *g_clock_meeting, g_sprite_bank, g_clock_meeting_ox);
    draw_richter_actors(fb, cam_x, cam_y);
    if (g_hip_meeting) draw_hip_meeting(fb, *g_hip_meeting, g_sprite_bank, cam_x, cam_y, g_screen_off);
    if (g_chapel_meeting) draw_chapel_meeting(fb, *g_chapel_meeting, g_sprite_bank, cam_x, cam_y);
    if (g_arena_scene) draw_arena_scene(fb, *g_arena_scene, g_sprite_bank, cam_x, cam_y);
    draw_save_coffin(fb, false, cam_x, cam_y);  // its far side, behind Alucard
    for (; i < order.size() && order[i]->z <= 0x88; ++i) draw_enemy(fb, *order[i], cam_x, cam_y);
    draw_break_pieces(fb, false, cam_x, cam_y);
    for (; i < order.size() && order[i]->z <= kPlayerZ; ++i) draw_enemy(fb, *order[i], cam_x, cam_y);
    KeptRows floor(fb, sunk.top - cam_y, sunk.bottom - cam_y);  // he, and what goes with him, is not over it
    if (g_hero_effects && !hide_player) draw_hero_effects(fb, *g_hero_effects, player, false, cam_x, cam_y);
    if (g_after_images && !hide_player && !g_player_hidden) draw_after_images(fb, *g_after_images, player, 0x100, cam_x, cam_y);
    // The weapon's own picture (priority just below the player's).
    const bool weapon = g_weapon && g_weapon->set && g_sprite_bank && !hide_player;
    if (weapon)
      draw_sprite(fb, g_sprite_bank->palettes, *g_weapon->set, g_weapon->frame, g_weapon->x - cam_x,
                  g_weapon->y - cam_y, g_weapon->draw);
    // The shield, held: its pictures behind and in front of him like a
    // weapon's; knocked away: on top.
    const bool shield = g_shield && g_sprite_bank && (g_shield_flying || !hide_player);
    auto draw_shield = [&](const SpriteSet* set) {
      if (set) draw_sprite(fb, g_sprite_bank->palettes, *set, g_shield->frame, g_shield->x - cam_x, g_shield->y - cam_y,
                           g_shield->draw);
    };
    if (shield && !g_shield_flying) draw_shield(g_shield->set);
    if (g_hand_fx) draw_fx(fb, *g_hand_fx, g_sprite_bank, -1, -1, cam_x, cam_y, g_hand_fx_x);
    if (!hide_player) draw_player(fb, player, fx_floor(player.x) - cam_x, fx_floor(player.y) - cam_y);
    if (!hide_player) draw_player_shadow(fb, player, cam_x, cam_y);
    if (g_hero_effects && !hide_player) draw_hero_effects(fb, *g_hero_effects, player, true, cam_x, cam_y);
    draw_save_coffin(fb, true, cam_x, cam_y);  // its near side, in front of him
    if (weapon && g_weapon->front)
      draw_sprite(fb, g_sprite_bank->palettes, *g_weapon->front, g_weapon->frame, g_weapon->x - cam_x,
                  g_weapon->y - cam_y, g_weapon->draw);
    if (shield && !g_shield_flying) draw_shield(g_shield->front);
    if (g_hand_fx) draw_fx(fb, *g_hand_fx, g_sprite_bank, 1, 1, cam_x, cam_y, g_hand_fx_x);
    floor.put_back();
    draw_water_effects(fb, cam_x, cam_y);
    if (shield && g_shield_flying) { draw_shield(g_shield->set); draw_shield(g_shield->front); }
    // A stand-in streak for the stand-in sword only: a swing from your disc's
    // weapon data with no picture (a punch) shows Alucard's own pose alone.
    if (!weapon && !player.swing.data) draw_swing(fb, player, cam_x, cam_y);
    for (; i < order.size() && order[i]->z < CURTAIN_Z; ++i) draw_enemy(fb, *order[i], cam_x, cam_y);
    draw_confessional_curtains(fb, order, cam_x, cam_y);
    for (; i < order.size(); ++i) draw_enemy(fb, *order[i], cam_x, cam_y);
  };
  if (room.has_art() && !show_collision) {
    g_drawn_room = &room;
    g_sky_flashes = sky_flashes;
    draw_room_art(fb, room, cam_x, cam_y, lightning_lit, object_slots, props, blocks, stage_sprites);
    g_hero_deep = nullptr;
    g_sky_flashes = nullptr;
    if (castle_door && room.pages) draw_castle_door(fb, *room.pages, *castle_door, cam_x, cam_y);  // priority 0x6A
    draw_times().room = since(began);
    draw_actors();
    // In front of the player, by priority: blocks and the drawbridge (191-192).
    for (int z = kPlayerZ; z < 0x100; ++z) {
      if (z == fg_layer_z(room) && z > kPlayerZ) draw_room_fg_front(fb, room, cam_x, cam_y, lightning_lit);
      draw_blocks(fb, blocks, stage_sprites, z, z + 1);
      draw_mechanisms(fb, cam_x, cam_y, z, z + 1);
      draw_cavern_scenery(fb, cam_x, cam_y, z, z + 1);
      draw_catacombs(fb, cam_x, cam_y, z, z + 1);
      draw_quarters(fb, g_mechs, cam_x, cam_y, z, z + 1);
      if (z == 0xD8 && !hide_player && hero_over_the_dark())
        draw_player(fb, player, fx_floor(player.x) - cam_x, fx_floor(player.y) - cam_y);
      if (bridge && room.pages) draw_castle_bridge(fb, *room.pages, *bridge, cam_x, z);
      if (critters && stage_sprites) draw_critters(fb, *critters, *stage_sprites, z, g_screen_off);
    }
    draw_blocks(fb, blocks, stage_sprites, 0x100, 0x10000);
    draw_mechanisms(fb, cam_x, cam_y, 0x100, 0x10000);
    draw_quarters(fb, g_mechs, cam_x, cam_y, 0x100, 0x10000);
    draw_times().figures = since(began) - draw_times().room;
    g_drawn_room = nullptr;
    return;
  }
  if (room.backdrop.empty()) draw_background(fb, cam_x, cam_y);
  else draw_backdrop(fb, room.backdrop, cam_x, cam_y);

  const int tx0 = cam_x >> 4, ty0 = cam_y >> 4;
  const int tx1 = (cam_x + fb.width() - 1) >> 4, ty1 = (cam_y + fb.height() - 1) >> 4;
  for (int ty = ty0; ty <= ty1; ++ty) {
    for (int tx = tx0; tx <= tx1; ++tx) {
      if (tx < 0 || ty < 0 || tx >= room.width || ty >= room.height) continue;
      const int sx = tx * TILE_SIZE - cam_x, sy = ty * TILE_SIZE - cam_y;
      draw_tile(fb, room, tx, ty, sx, sy);
    }
  }

  draw_times().room = since(began);
  draw_actors();
  draw_times().figures = since(began) - draw_times().room;
}

}  // namespace rq

namespace rq {

namespace {
// One of the leaf's quads: a rectangle whose corners 0 and 2 stand at xa and
// 1 and 3 at xb (xb < xa mirrors it), the texture's u running ua to ub and
// v 33-95 down its height, shaded sa to sb across (128 as is), opaque.
// Where a door's leaf texture lies: its palette, the v range drawn down the
// quad, and the texel at the cut picture's top left corner.
struct LeafTexture {
  int palette = 0x198, v_top = 33, v_bottom = 95, u_base = 128, v_base = 32;
};

void draw_leaf_quad(Framebuffer& fb, const SpriteSet::Part& tex, int xa, int xb, int ua, int ub, int sa, int sb,
                    int top, int bottom, int cam_x, int cam_y, const LeafTexture& lt = {}) {
  if (xa == xb) return;
  const PaletteTable& pals = g_sprite_bank->palettes;
  const auto* pal = pals.find(lt.palette);
  if (!pal) return;
  const int lo = std::min(xa, xb), hi = std::max(xa, xb);
  for (int py = top; py < bottom; ++py) {
    const int sy = py - cam_y;
    if (sy < 0 || sy >= fb.height()) continue;
    const int v = lt.v_top + (py - top) * (lt.v_bottom - lt.v_top) / (bottom - top) - lt.v_base;
    if (v < 0 || v >= tex.h) continue;
    for (int px = lo; px < hi; ++px) {
      const int sx = px - cam_x;
      if (sx < 0 || sx >= fb.width()) continue;
      const int num = (2 * (px - xa) + 1), den = 2 * (xb - xa);  // the pixel's centre, 0..1 from a to b
      const int u = ua + (ub - ua) * num / den - lt.u_base;
      if (u < 0 || u >= tex.w) continue;
      const uint8_t ix = tex.index[size_t(v) * size_t(tex.w) + size_t(u)];
      const uint16_t c = (*pal)[ix & 15];
      if (!c) continue;
      const int shade = sa + (sb - sa) * num / den;
      const uint32_t p = psx_rgb(c);
      auto sh = [&](int ch) { return uint8_t(std::clamp(ch * shade / 128, 0, 255)); };
      fb.put(sx, sy, rgb(sh(red(p)), sh(green(p)), sh(blue(p))));
    }
  }
}
}  // namespace

// The sealed door (e_sealed_door.h): the red door's swing with its own
// texture (page 0x15, its palette the stage's own: edge u 3-13, or 4-12 nearly face-on;
// face u 0x13-0x3D, v 3-0x45). Shut, its edge stands solid in the doorway as
// a red door's does, and over it lies its glow: a 16 x 72 strip (u 0x40-0x50),
// added in whole where its colours are see-through and solid where they aren't,
// its palette stepping through the four after the leaf's and back as a counter
// climbs by 0x20 to 0x380 and flips sign.
void draw_sealed_door(Framebuffer& fb, const RedDoor& d, int cam_x, int cam_y) {
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_sealed_door") : nullptr;
  if (!set || !set->has_frame(1)) return;
  const int top = d.y - 31, bottom = d.y + 31;
  // Olrox's Quarters' has a leaf of its own colours and no glow: shut, its edge shows.
  const bool plain = !set->has_frame(2);
  const bool shut = d.step == RedDoor::Closed;
  const SpriteSet::Part& tex = set->frames[1][0];
  const LeafTexture lt{tex.palette, 3, 0x45, 0, 0};
  const int a = shut ? RedDoor::kClosedAngle : d.angle;
  const int c = (icos(a) * 32) >> 12, sn = (isin(a) * 6) >> 12;
  const int turn = (a & 0x3FF) >> 4;
  if (!d.opens_right) {
    const int base = d.x - 3;
    const bool full = (a & 0xFFF) == 0;
    const int ea = base + c, eb = a > 0xF80 ? ea + 1 : ea - sn;
    const bool narrow = a > 0xE00;
    draw_leaf_quad(fb, tex, base, ea, 0x13, 0x3D, full ? 63 : turn, 127, top, bottom, cam_x, cam_y, lt);
    draw_leaf_quad(fb, tex, ea, eb, narrow ? 4 : 3, narrow ? 12 : 13, 127, full ? 63 : 127 - turn,
                   top, bottom, cam_x, cam_y, lt);
  } else {
    const int base = d.x + 3;
    const bool full = a == 0x800;
    const int eb = base + c, ea = a < 0x880 ? eb - 1 : eb + sn;
    const bool narrow = a < 0xA00;
    draw_leaf_quad(fb, tex, eb - 1, base, 0x3D, 0x13, 127, full ? 63 : 63 - turn, top, bottom, cam_x, cam_y, lt);
    draw_leaf_quad(fb, tex, ea, eb, narrow ? 4 : 3, narrow ? 12 : 13, full || shut ? 127 : 63 + turn, 127,
                   top, bottom, cam_x, cam_y, lt);
  }
  if (plain || !shut) return;
  const SpriteSet::Part& strip = set->frames[2][0];
  const int counter = (d.glow * 0x20 + 0x3A0) % 0x740 - 0x3A0;
  SpriteDraw glow;
  glow.palette = 0x8000 | (strip.palette + std::abs(counter) / 256);
  glow.blend = blend_mode::ADD;
  draw_sprite(fb, g_sprite_bank->palettes, *set, 2, d.x - 8 - strip.x - cam_x, d.y - 0x24 - strip.y - cam_y, glow);
}

// The leaf (the original's three shaded quads, priority just under the
// player's): its edge, a 6 px strip while edge-on, and its face, which
// widens to 32 px as it turns; the side it opens toward picks which face
// quad shows. See red_door.h. Without the converted picture, a plain
// stand-in.
void draw_red_door(Framebuffer& fb, const RedDoor& d, int cam_x, int cam_y) {
  if (d.sealed) { draw_sealed_door(fb, d, cam_x, cam_y); return; }
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find("red_door") : nullptr;
  const int top = d.y - 31, bottom = d.y + 31;
  if (set && d.step == RedDoor::Closed && set->has_frame(2)) {
    // Waiting shut, the original hides the leaf's quads and shows the
    // entity's own picture: DRA set 7 frame 1, the door edge-on inside a red
    // outline. The shared palette programs cycle its colours (palette 0x16D,
    // palette_anims.h), so the glow runs round it.
    const PaletteTable& pals = g_sprite_bank->palettes;
    const auto& parts = set->frames[2];
    for (size_t k = parts.size(); k-- > 0;) {  // the first part on top
      const SpriteSet::Part& part = parts[k];
      const auto* pal = pals.find(part.palette);
      if (!pal) continue;
      const std::array<uint16_t, 16>& colours = *pal;
      for (int yy = 0; yy < part.h; ++yy) {
        const int sy = d.y + part.y + yy - cam_y;
        if (sy < 0 || sy >= fb.height()) continue;
        for (int xx = 0; xx < part.w; ++xx) {
          const int sx = d.x + part.x + xx - cam_x;
          if (sx < 0 || sx >= fb.width()) continue;
          const uint16_t c = colours[part.index[size_t(yy) * size_t(part.w) + size_t(xx)] & 15];
          if (c) fb.put(sx, sy, psx_rgb(c));
        }
      }
    }
    return;
  }
  if (set && set->has_frame(1)) {
    // Angles as the original's: 0x1000 a full turn; shut edge-on at
    // ROT(270) = 0xC00, open facing out at ROT(360) (left) or ROT(180) (right).
    const SpriteSet::Part& tex = set->frames[1][0];
    const int a = d.angle;
    const int c = (icos(a) * 32) >> 12, sn = (isin(a) * 6) >> 12;
    const int turn = (a & 0x3FF) >> 4;
    if (!d.opens_right) {
      const int base = d.x - 3;
      const bool full = (a & 0xFFF) == 0;  // ROT(360)
      const int ea = base + c, eb = a > 0xF80 ? ea + 1 : ea - sn;
      const bool narrow = a > 0xE00;
      draw_leaf_quad(fb, tex, base, ea, 136, 168, full ? 63 : turn, 127, top, bottom, cam_x, cam_y);
      draw_leaf_quad(fb, tex, ea, eb, narrow ? 178 : 177, narrow ? 182 : 183, 127, full ? 63 : 127 - turn,
                     top, bottom, cam_x, cam_y);
    } else {
      const int base = d.x + 3;
      const bool full = a == 0x800;  // ROT(180)
      const int eb = base + c, ea = a < 0x880 ? eb - 1 : eb + sn;
      const bool narrow = a < 0xA00;
      draw_leaf_quad(fb, tex, eb - 1, base, 168, 136, 127, full ? 63 : 63 - turn, top, bottom, cam_x, cam_y);
      draw_leaf_quad(fb, tex, ea, eb, narrow ? 178 : 177, narrow ? 182 : 183, full ? 127 : 63 + turn, 127,
                     top, bottom, cam_x, cam_y);
    }
    return;
  }
  const uint32_t body = rgb(120, 24, 30), edge = rgb(200, 60, 60), dark = rgb(50, 10, 14);
  const int sx = d.x - cam_x, h = bottom - top, st = top - cam_y;
  auto slab = [&](int x0, int w) {
    if (w <= 0) return;
    fb.fill_rect(x0, st, w, h, body);
    fb.fill_rect(x0, st, w, 1, edge);
    fb.fill_rect(x0, st + h - 1, w, 1, dark);
    fb.fill_rect(x0, st, 1, h, edge);
    fb.fill_rect(x0 + w - 1, st, 1, h, dark);
  };
  if (d.step == RedDoor::Closed) {  // shut in the doorway
    slab(sx - 4, 8);
    return;
  }
  const int w = std::abs(icos(d.angle)) * 24 / 4096;
  if (d.opens_right) slab(sx - 4 - w, w);
  else slab(sx + 4, w);
}

}  // namespace rq

namespace rq {


}  // namespace rq

namespace rq {

void set_room_foregrounds(const std::vector<RoomForeground>* pieces, const std::map<int, ObjectSprites>* sets) {
  g_room_fgs = pieces;
  g_shared_sets = sets;
}

LentForOnePicture::~LentForOnePicture() {
  // Him.
  set_player_hidden(false);
  set_player_shadow(nullptr);
  set_transform_fx(nullptr);
  set_hero_lights(nullptr);
  set_after_images(nullptr);
  set_hero_effects(nullptr);
  set_weapon_picture(nullptr);
  set_shield_picture(nullptr, false);
  set_hand_fx(nullptr, 0);
  // The room and what stands in it.
  set_enemy_sprites(nullptr, "", nullptr);
  set_room_foregrounds(nullptr, nullptr);
  set_mechanisms(nullptr, nullptr, nullptr, 0);
  set_stage_colours(nullptr, nullptr);
  set_break_pieces(nullptr);
  set_water_effects(nullptr);
  set_cavern_scenery(nullptr, 0, 0);
  set_catacombs(nullptr, nullptr, nullptr, nullptr, nullptr);
  set_marble_sky(nullptr);
  set_chapel_sky(nullptr);
  set_stair_shade(nullptr, 0);
  set_warp_room(nullptr);
  set_red_doors(nullptr);
  set_save_coffin(nullptr, nullptr);
  g_falls = nullptr;
  // Fights and meetings.
  set_twin_fight(nullptr);
  set_dop_fight(nullptr, 0, 0);
  set_richter_fight(nullptr, nullptr, 0);
  set_arena_scene(nullptr);
  set_clock_meeting(nullptr, 0);
  set_hip_meeting(nullptr);
  set_chapel_meeting(nullptr);
}

// TODO(verify): the original's BLEND_TRANSP mode for these; pixels with the
// blend bit are mixed half and half here, the rest drawn solid.
void draw_shared_frame(Framebuffer& fb, int set, int frame, int ox, int oy, bool turned) {
  if (!g_shared_sets) return;
  const auto it = g_shared_sets->find(set);
  if (it == g_shared_sets->end() || frame < 0 || frame >= int(it->second.frames.size())) return;
  // The first part on top (sprites.cpp): the save rooms' ornament lies over their arch.
  const std::vector<ObjectSprites::Part>& parts = it->second.frames[size_t(frame)];
  for (size_t k = parts.size(); k-- > 0;) {
    const ObjectSprites::Part& part = parts[k];
    for (int y = 0; y < part.h; ++y)
      for (int x = 0; x < part.w; ++x) {
        const uint32_t c = part.pixels[size_t(y) * size_t(part.w) + size_t(x)];
        if (!(c >> 24)) continue;
        const int px = turned ? ox - part.x - x : ox + part.x + x;
        const int py = turned ? oy - part.y - y : oy + part.y + y;
        if (px < 0 || py < 0 || px >= fb.width() || py >= fb.height()) continue;
        if ((c >> 24) != 0xFF) fb.put(px, py, blend(fb.get(px, py), c, blend_mode::HALF));
        else fb.put(px, py, c);
      }
  }
}

void draw_room_foregrounds(Framebuffer& fb, int cam_x, int cam_y, bool front) {
  if (!g_room_fgs) return;
  for (const RoomForeground& f : *g_room_fgs)
    if ((f.z >= kPlayerZ) == front) draw_shared_frame(fb, f.set, f.frame, f.x - cam_x, f.y - cam_y, f.turned);
}

void draw_spray_puff(Framebuffer& fb, int x, int top, int foot, int lit_top, int lit_foot) {
  draw_water_sheet(fb, effect_picture::WATER_SHEET, {x, x + 18, top, top, foot, foot, 0, 30, lit_top, lit_foot, 0x161, true});
}

bool draw_hero_double(Framebuffer& fb, const Player& pl, const TransformFx* change, int palette, int cx, int cy, const HeroLights* lights) {
  if (!pl.anim.data || pl.anim.data->pictures.empty()) return false;
  const TransformFx* const own = g_transform_fx;
  g_transform_fx = change;
  g_hero_palette = palette;
  static Framebuffer scratch(1, 1);
  if (change && change->active())
    draw_with_transform_fx(fb, scratch, *change, [&](Framebuffer& canvas) { draw_player_plain(canvas, pl, cx, cy); });
  else
    draw_player_plain(fb, pl, cx, cy);
  if (lights && !(change && change->rippling())) {
    const HeroLights* const his = g_hero_lights;
    g_hero_lights = lights;
    draw_hero_lights(fb, pl, cx, cy);
    g_hero_lights = his;
  }
  g_transform_fx = own;
  g_hero_palette = 0x100;
  return true;
}

const Framebuffer* effect_picture_piece(int piece) {
  static std::map<std::pair<uint32_t, int>, Framebuffer> made;
  const SpriteSet* set = effect_pictures(piece);
  if (!set) return nullptr;
  auto [it, fresh] = made.try_emplace({set->id, piece}, Framebuffer(1, 1));
  if (fresh) {
    const SpriteSet::Part& part = set->frames[size_t(piece)].front();
    it->second.resize(part.w, part.h);
    it->second.clear(0);
    draw_sprite(it->second, g_sprite_bank->palettes, *set, piece, part.w / 2, part.h / 2, SpriteDraw{});
  }
  return &it->second;
}
const Framebuffer* stage_picture_piece(const char* name, int palette, int piece) {
  return stage_picture(name, palette, piece);
}

void draw_stage_quad(Framebuffer& fb, const char* name, int palette, const int (&x)[4], const int (&y)[4],
                     const int (&u)[4], const int (&v)[4], uint32_t flat, int cam_x, int cam_y) {
  draw_pic_quad(fb, stage_picture(name, palette), x, y, u, v, 0x80, false, flat, cam_x, cam_y);
}

const SpriteSet* sprite_set_of(const Enemy& e) { return enemy_set(e); }

void draw_picture_quad(Framebuffer& fb, const Framebuffer* pic, const int (&x)[4], const int (&y)[4],
                       const int (&u)[4], const int (&v)[4], uint32_t flat, int cam_x, int cam_y, int shade, bool add) {
  draw_pic_quad(fb, pic, x, y, u, v, shade, add, flat, cam_x, cam_y);
}

}  // namespace rq
