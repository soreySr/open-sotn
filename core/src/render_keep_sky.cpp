// Drawing what stands behind the Castle Keep's open side (decomp:
// st/e_clouds_keep.h, st/e_clock_tower.h). Pictures only: nothing here
// touches play or the state hash.
//
// - "keep_clouds": a dark violet sky, the moon, fixed to the screen, and two
//   sheets of clouds, one overhead and one below, that slide sideways and
//   roll toward the viewer. A sheet is a flat plane of 8 x 8 cells, repeated,
//   a cloud or nothing in each. Moon and clouds change between two palettes
//   every frame, which the eye mixes.
// - "clock_tower_3d": the clock tower across the gap, a solid of textured
//   faces that shows a little more of one side or the other as the camera
//   passes. It doesn't turn by itself.
//
// The tower's shape and the clouds' plan come from the disc (the "top.*"
// tables below), the pictures from the stage's texture page 15. Without
// pictures: the same shapes in flat colours; without the tables: a box.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <tuple>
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

// Two 8 x 8 plans of cloud numbers (0 none, 1-8), then per sheet the address
// of its plan (two halves), its height from the eye and its priority.
const GameTable<uint8_t> kPlans("top.cloud_plans", 128);
const GameTable<int16_t> kSheets("top.cloud_sheets", 8);

// The tower's corners (x, y, z, spare), and where in that list each of its
// parts begins, as addresses.
const GameTable<int16_t> kCorners("top.tower_corners", 328);
const GameTable<int32_t> kParts("top.tower_parts", 12);
// Its faces, as a string of bytes: 0x80 and a part's number, then faces with
// their corners in that part: a cut of the picture, 3 corners (roof) or 4
// (walls) and a priority; 0xFF ends it.
const GameTable<uint8_t> kRoof("top.tower_roof", 56);
const GameTable<uint8_t> kWalls("top.tower_walls", 113);
// The cuts: 3 texture places (u, v) and a palette (low byte first) for the
// roof's; u, v, width, height and a palette for the walls'.
const GameTable<std::array<uint8_t, 8>> kRoofCuts("top.tower_roof_cuts", 3);
const GameTable<std::array<uint8_t, 6>> kWallCuts("top.tower_wall_cuts", 7);

constexpr int kMidX = 128;  // the middle of the original's screen, across

const uint32_t kWhite = rgb(255, 255, 255);

bool is_alive(const std::vector<int>* alive, size_t i) { return !alive || (i < alive->size() && (*alive)[i] >= 0); }

// The room's object of that name, if it is there now.
const Room::Object* standing(const Room& room, const std::vector<int>* alive, const char* name) {
  if (room.stage != "top") return nullptr;
  for (size_t i = 0; i < room.objects.size(); ++i)
    if (room.objects[i].name == name && is_alive(alive, i)) return &room.objects[i];
  return nullptr;
}

// Corners lie on whole pixels: moved by a hair, no pixel's middle falls on
// the line two faces share.
void quad(Framebuffer& fb, const Framebuffer* pic, const Corner (&q)[4], int blend, uint32_t flat = 0) {
  Corner off[4] = {q[0], q[1], q[2], q[3]};
  for (Corner& c : off) c.x += 0.0013, c.y += 0.00037;
  shade_quad(fb, pic, off, blend, flat);
}

// --- The moon ---------------------------------------------------------------

constexpr int kMoonZ = 4, kMoonPalette = 0x46;
constexpr int kMoonX = 75, kMoonW = 101, kMoonH = 123;

void draw_moon(Framebuffer& fb, uint32_t ticks) {
  const Framebuffer* pic = stage_picture_piece("keep_moon", kMoonPalette + int(ticks & 1), 1);
  const double l = g_screen_off + kMoonX, r = l + kMoonW;
  if (pic) {
    const int u = pic->width() - 1, v = pic->height() - 1;
    const Corner q[4] = {{l, 0, 0, 0}, {r, 0, u, 0}, {l, kMoonH, 0, v}, {r, kMoonH, u, v}};
    quad(fb, pic, q, QUAD_OVER);
    return;
  }
  for (int y = 0; y < std::min(kMoonH, fb.height()); ++y)
    for (int x = 0; x < kMoonW; ++x) {
      const double dx = (x + 0.5) * 2 / kMoonW - 1, dy = (y + 0.5) * 2 / kMoonH - 1;
      if (dx * dx + dy * dy < 1 && int(l) + x >= 0 && int(l) + x < fb.width()) fb.put(int(l) + x, y, rgb(150, 145, 170));
    }
}

// --- The clouds -------------------------------------------------------------

constexpr int kCloudEye = 320, kHorizonY = 160;
constexpr int kCell = 256, kCellDeep = 224, kCells = 8;
constexpr int kNearest = 576;   // how far off the first row is, before it rolls in
constexpr int kLevelY = 0x340;  // the camera's height at which the sheets hang as the disc has them
// By sheet: how far it slides across and rolls in each frame.
constexpr struct { uint32_t across, roll; } kDrift[2] = {{3, 8}, {8, 4}};

// A cloud taken apart by how the console mixes it: a texel whose colour has
// its top bit set is averaged with what is behind it, the rest hide it.
struct Cloud {
  Framebuffer solid{1, 1}, clear{1, 1};
  bool any_solid = false, any_clear = false;
};

const Cloud* cloud_picture(int kind, int palette) {
  static std::map<std::tuple<const SpriteSet*, int, int>, Cloud> made;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_keep_clouds") : nullptr;
  if (!set || !set->has_frame(kind)) return nullptr;
  const auto* colours = g_sprite_bank->palettes.find(palette);
  if (!colours) return nullptr;
  const auto [it, fresh] = made.try_emplace({set, kind, palette});
  Cloud& c = it->second;
  if (!fresh) return &c;
  const SpriteSet::Part& part = set->frames[size_t(kind)].front();
  for (Framebuffer* f : {&c.solid, &c.clear}) f->resize(part.w, part.h), f->clear(0);
  for (size_t n = 0; n < part.index.size(); ++n) {
    const uint16_t texel = (*colours)[part.index[n] & 15];
    if (!texel) continue;
    const bool clear = texel & 0x8000;
    (clear ? c.any_clear : c.any_solid) = true;
    (clear ? c.clear : c.solid).put(int(n) % part.w, int(n) / part.w, psx_rgb(texel));
  }
  return &c;
}

// The light on a sheet `deep` units behind its first row at rest. The console
// keeps only the low byte: what has rolled in past full light starts again
// from black.
void light(Corner& c, int deep) {
  static constexpr int kFade[3] = {475, 512, 402};
  int* const out[3] = {&c.r, &c.g, &c.b};
  for (int k = 0; k < 3; ++k) *out[k] = uint8_t((0xF0000 - deep * kFade[k]) >> 12);
}

void draw_sheet(Framebuffer& fb, int sheet, int anchor_x, int cam_x, int cam_y, uint32_t ticks) {
  const int across = int((uint32_t(anchor_x - cam_x) + ticks * kDrift[sheet].across) % (kCells * kCell));
  const int roll = int(ticks * kDrift[sheet].roll & 0xFFFF);
  const int height = kSheets[size_t(sheet * 4 + 2)] + ((kLevelY - cam_y) >> 3);
  const int mid = g_screen_off + kMidX;
  for (int row = kCells - 1; row >= 0; --row) {  // far to near
    const int deep = row * kCellDeep - roll % kCellDeep;
    const int line = (row + roll / kCellDeep) % kCells;
    const int z[2] = {kNearest + deep, kNearest + deep + kCellDeep};
    double y[2];
    for (int e = 0; e < 2; ++e) y[e] = std::floor(kHorizonY + double(height) * kCloudEye / z[e]);
    if (std::max(y[0], y[1]) < 0 || std::min(y[0], y[1]) > fb.height()) continue;
    auto see = [&](int x, int e) { return std::floor(mid + double(x) * kCloudEye / z[e]); };
    // The columns that reach into the view at the row's far edge, its widest.
    const int first = int(std::floor((-double(mid) * z[1] / kCloudEye - across) / kCell)) - 1;
    const int last = int(std::ceil((double(fb.width() - mid) * z[1] / kCloudEye - across) / kCell)) + 1;
    for (int col = first; col <= last; ++col) {
      const int kind = kPlans[size_t(sheet * kCells * kCells + line * kCells + (col & (kCells - 1)))];
      if (kind < 1 || kind > 8) continue;
      Corner q[4];
      for (int k = 0; k < 4; ++k) {
        const int e = k >> 1;
        q[k].x = see(across + col * kCell + ((k & 1) ? kCell : -kCell) / 2, e);
        q[k].y = y[e];
        light(q[k], deep + e * kCellDeep);
      }
      if (std::max(q[1].x, q[3].x) < 0 || std::min(q[0].x, q[2].x) > fb.width()) continue;
      const Cloud* pic = cloud_picture(kind, (kind < 5 ? 0x4A : 0x48) + int(ticks & 1));
      if (!pic) {
        quad(fb, nullptr, q, QUAD_MIX, rgb(70, 60, 95));
        continue;
      }
      q[1].u = q[3].u = pic->solid.width() - 1;
      q[2].v = q[3].v = pic->solid.height() - 1;
      if (pic->any_solid) quad(fb, &pic->solid, q, QUAD_OVER);
      if (pic->any_clear) quad(fb, &pic->clear, q, QUAD_MIX);
    }
  }
}

// --- The clock tower --------------------------------------------------------

constexpr int kTowerEye = 768, kTowerMidY = 128;
constexpr int kTowerX = 0x700, kTowerY = 0x3C0;  // where it stands in the room
constexpr int kTowerFar = 1408, kTowerTurn = -0x90;
constexpr int kTowerZ = 0x40, kTowerFront = 0x4F;  // its faces' priorities

struct Face { int corners = 0, at[4] = {}, cut = 0, z = 0; };

// The faces a string of bytes tells of, their corners as places in kCorners;
// what makes no sense ends it.
void read_faces(const GameTable<uint8_t>& bytes, int corners, size_t cuts, std::vector<Face>& out) {
  int from = 0;
  const size_t length = size_t(corners) + 2;
  for (size_t i = 0; i + 1 < bytes.size() && bytes[i] != 0xFF;) {
    if (bytes[i] & 0x80) {
      const size_t part = bytes[i + 1];
      if (part >= kParts.size()) return;
      from = int((int64_t(kParts[part]) - kParts[0]) / 8);
      i += 2;
      continue;
    }
    if (i + length > bytes.size() || bytes[i] >= cuts) return;
    Face f;
    f.corners = corners;
    f.cut = bytes[i];
    f.z = kTowerZ + bytes[i + length - 1];
    for (int k = 0; k < corners; ++k) {
      f.at[k] = from + bytes[i + 1 + size_t(k)];
      if (f.at[k] < 0 || size_t(f.at[k]) * 4 + 3 >= kCorners.size()) return;
    }
    out.push_back(f);
    i += length;
  }
}

bool tower_known() {
  return kCorners.loaded() && kParts.loaded() && kRoof.loaded() && kWalls.loaded() && kRoofCuts.loaded() && kWallCuts.loaded();
}

// A corner of the tower on the screen, the camera at (cam_x, cam_y).
Corner tower_corner(int n, int cam_x, int cam_y) {
  const size_t p = size_t(n) * 4;
  const int x = kCorners[p], z = kCorners[p + 2], c = icos(kTowerTurn), s = isin(kTowerTurn);
  const double near = double(kTowerEye) / std::max(1, ((z * c - x * s) >> 12) + kTowerFar);
  Corner out;
  out.x = g_screen_off + std::floor(kMidX + (((x * c + z * s) >> 12) + kTowerX - cam_x - kMidX) * near);
  out.y = std::floor(kTowerMidY + (kCorners[p + 1] + kTowerY - cam_y - kTowerMidY) * near);
  return out;
}

void draw_face(Framebuffer& fb, const Face& f, int cam_x, int cam_y) {
  // Without the picture: the roof dark, each cut of the walls a grey of its own.
  const bool roof = f.corners == 3;
  const uint8_t grey = uint8_t(roof ? 50 + 12 * f.cut : 70 + 10 * f.cut);
  Corner q[4];
  for (int k = 0; k < 4; ++k) q[k] = tower_corner(f.at[std::min(k, f.corners - 1)], cam_x, cam_y);
  int palette = 0;
  if (roof) {
    const auto& cut = kRoofCuts[size_t(f.cut)];
    for (int k = 0; k < 4; ++k) q[k].u = cut[size_t(std::min(k, 2) * 2)], q[k].v = cut[size_t(std::min(k, 2) * 2 + 1)];
    palette = cut[6] | cut[7] << 8;
  } else {
    const auto& cut = kWallCuts[size_t(f.cut)];
    for (int k = 0; k < 4; ++k) q[k].u = cut[0] + ((k & 1) ? cut[2] : 0), q[k].v = cut[1] + ((k & 2) ? cut[3] : 0);
    palette = cut[4] | cut[5] << 8;
  }
  quad(fb, stage_picture_piece("keep_tower", palette, 1), q, QUAD_OVER, rgb(grey, grey, uint8_t(grey + 14)));
}

}  // namespace

uint32_t keep_sky_colour(const Room& room, const std::vector<int>* alive, uint32_t sky) {
  return standing(room, alive, "keep_clouds") ? rgb(24, 0, 40) : sky;
}

void draw_keep_sky(Framebuffer& fb, const Room& room, const std::vector<int>* alive, int cam_x, int cam_y, int z0, int z1) {
  if (z1 <= 0 || z0 > kTowerFront) return;
  const Room::Object* const clouds = standing(room, alive, "keep_clouds");
  const Room::Object* const tower = standing(room, alive, "clock_tower_3d");
  if (clouds) {
    const uint32_t ticks = room_sky_ticks();
    if (z0 <= kMoonZ && kMoonZ < z1) draw_moon(fb, ticks);
    if (kPlans.loaded() && kSheets.loaded())
      for (int z = std::max(z0, kMoonZ + 1); z < std::min(z1, kTowerZ); ++z)
        for (int sheet = 0; sheet < 2; ++sheet)
          if (kSheets[size_t(sheet * 4 + 3)] == z) draw_sheet(fb, sheet, clouds->x, cam_x, cam_y, ticks);
  }
  if (!tower || z1 <= kTowerZ) return;
  if (!tower_known()) {
    if (z0 > kTowerZ) return;
    const double near = double(kTowerEye) / kTowerFar;
    const int x = g_screen_off + kMidX + int((kTowerX - cam_x - kMidX) * near), y = kTowerMidY + int((kTowerY - cam_y - kTowerMidY) * near);
    draw_standin(fb, x - 36, y - 54, 72, 590, Standin::Effect, "TOWER");
    return;
  }
  std::vector<Face> faces;
  read_faces(kRoof, 3, kRoofCuts.size(), faces);
  read_faces(kWalls, 4, kWallCuts.size(), faces);
  // Of faces alike in priority the console draws the first of the list last.
  for (int z = std::max(z0, kTowerZ); z < std::min(z1, kTowerFront + 1); ++z)
    for (size_t k = faces.size(); k-- > 0;)
      if (faces[k].z == z) draw_face(fb, faces[k], cam_x, cam_y);
}

}  // namespace rq
