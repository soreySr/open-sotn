// The moving parts and scenery of Olrox's Quarters and the Colosseum
// (olrox_works.cpp, colosseum_works.cpp): mostly frames of the stage's own
// animation sets, and pieces cut from its texture pages.
#include <algorithm>
#include <string>
#include <vector>

#include "render.h"
#include "render_quad.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sprites.h"
#include "requiem/standin.h"
#include "requiem/trig.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;
extern std::string g_sprite_stage;
extern int g_screen_off;

namespace {

using Kind = Mechanism::Kind;

const GameTable<int16_t> kHouses("no2.houses", 34);
const GameTable<int16_t> kHouseLooks("no2.house_looks", 14);
const GameTable<uint8_t> kRubble("are.rubble", 64);  // each doorway's piece: u, v, u, v (a byte each), x, y

const SpriteSet* own_set(int n) {
  return g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ovl" + std::to_string(n)) : nullptr;
}

void draw_frame(Framebuffer& fb, const Mechanism& m, int frame, int sx, int sy, int blend, int opacity) {
  const SpriteSet* set = own_set(m.set);
  if (!set || !set->has_frame(frame)) return;
  SpriteDraw d;
  d.palette = m.palette;
  d.flip = m.facing_left;
  d.blend = blend;
  d.opacity = opacity;
  d.rotate = m.rotate;
  d.scale_x = d.scale_y = m.scale;
  draw_sprite(fb, g_sprite_bank->palettes, *set, frame, sx, sy, d);
}

// A picture as it is, its corner at (x, y), maybe mirrored.
void lay(Framebuffer& fb, const Framebuffer* pic, int x, int y, int blend, bool mirror = false) {
  if (!pic) return;
  const int w = pic->width(), h = pic->height();
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    q[k].x = x + (k & 1 ? w : 0);
    q[k].y = y + (k & 2 ? h : 0);
    q[k].u = ((k & 1) != 0) != mirror ? w - 1 : 0;
    q[k].v = k & 2 ? h - 1 : 0;
  }
  shade_quad(fb, pic, q, blend);
}

// The hall's far bookcases, on the screen: 72 x 104 pieces, 64 x 100 apart,
// four rows of them or (params 0) one.
void draw_shelves(Framebuffer& fb, const Mechanism& m) {
  const Framebuffer* pic = stage_picture_piece("shelves", 0x36, 1);
  constexpr int kAcross = 64, kDown = 100;
  int left = g_screen_off % kAcross;
  if (left > 0) left -= kAcross;
  for (int row = 0; row < (m.params ? 4 : 1); ++row)
    for (int x = left; x < fb.width(); x += kAcross) lay(fb, pic, x, (m.params ? -64 : 88) + row * kDown, QUAD_OVER);
}

// The moon's glow: what is bright in the sky about it, blurred to twice its
// size and faintly added back.
void draw_moon_glow(Framebuffer& fb) {
  constexpr int kSide = 40, kFromX = 0x8B, kFromY = 0x37, kToX = 0x7B, kToY = 0x27, kInset = 4, kShown = 0x48;
  constexpr int kDull[3] = {0x40, 0x38, 0x38}, kStrength[3] = {0x10, 8, 0x10};
  const int ox = g_screen_off;
  std::vector<int> bright(size_t(kSide * kSide) * 3);
  for (int y = 0; y < kSide; ++y)
    for (int x = 0; x < kSide; ++x) {
      const int px = std::clamp(ox + kFromX + x, 0, fb.width() - 1);
      const uint32_t c = fb.get(px, kFromY + y);
      const int v[3] = {red(c), green(c), blue(c)};
      for (int k = 0; k < 3; ++k) bright[size_t(y * kSide + x) * 3 + size_t(k)] = std::max(0, v[k] - kDull[k]);
    }
  auto soft = [&](int x, int y, int k) {
    int sum = 0;
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        const int u = std::clamp(x + dx, 0, kSide - 1), v = std::clamp(y + dy, 0, kSide - 1);
        sum += bright[size_t(v * kSide + u) * 3 + size_t(k)];
      }
    return sum / 9;
  };
  for (int y = 0; y < kShown; ++y)
    for (int x = 0; x < kShown; ++x) {
      const int px = ox + kToX + x, py = kToY + y;
      if (px < 0 || px >= fb.width() || py >= fb.height()) continue;
      const int u = (x + kInset) / 2, v = (y + kInset) / 2;
      const uint32_t c = fb.get(px, py);
      auto lit = [&](int at, int k) { return uint8_t(std::min(255, at + soft(u, v, k) * kStrength[k] / 0x80)); };
      fb.put(px, py, rgb(lit(red(c), 0), lit(green(c), 1), lit(blue(c), 2)));
    }
}

void draw_chip(Framebuffer& fb, const Mechanism& m, int sx, int sy) {
  const bool splinter = m.step == 2 && (m.params < 8 || m.params > 11);
  const double half = m.count / 2.0, cs = icos(m.rotate & 0xFFF) / 4096.0, sn = isin(m.rotate & 0xFFF) / 4096.0;
  const bool mirror = !splinter && (m.params & 1), upside_down = !splinter && (m.params & 2);
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    const double dx = k & 1 ? half : -half, dy = k & 2 ? half : -half;
    q[k].x = sx + dx * cs - dy * sn;
    q[k].y = sy + dx * sn + dy * cs;
    q[k].u = ((k & 1) != 0) != mirror ? 15 : 0;
    q[k].v = ((k & 2) != 0) != upside_down ? 15 : 0;
  }
  const Framebuffer* pic = stage_picture_piece("chips", 0x33, splinter ? 2 : 1);
  shade_quad(fb, pic, q, QUAD_OVER, pic ? 0 : rgb(110, 90, 80));
}

void draw_prisoner(Framebuffer& fb, const Mechanism& m, int sx, int sy, int z0, int z1) {
  constexpr int kRattling = 3, kLeaving = 8, kHandsZ = 0x6A;
  auto now = [&](int z) { return z >= z0 && z < z1; };
  if (!m.frame) return;
  if (now(m.z)) draw_frame(fb, m, m.frame, sx, sy, 0, -1);
  // The dark lies over him, a shadow of his own shape, until he is out of it;
  // his hands are on this side of the bars.
  if (m.step == kRattling && now(kHandsZ)) draw_frame(fb, m, m.frame + 2, sx, sy, 0, -1);
  if ((m.step < kRattling || m.step == kLeaving) && m.shade && now(m.z + 1))
    draw_frame(fb, m, m.frame, sx, sy, blend_mode::SUB, m.shade);
}

void draw_rubble(Framebuffer& fb, const Mechanism& m, int cam_x, int cam_y) {
  if (!kRubble.loaded() || m.params > 7) return;
  const uint8_t* r = &kRubble[size_t(m.params) * 8];
  const int x = r[4] | r[5] << 8, y = r[6] | r[7] << 8;
  lay(fb, stage_picture_piece("rubble", 0x9E, m.params == 7 ? 2 : 1), x - cam_x, y - cam_y, QUAD_OVER, r[0] > r[2]);
}

// The fountain's water behind, ever running, and a blue veil before it.
void draw_fountain(Framebuffer& fb, const Mechanism& m, int cam_x, int cam_y, int z0, int z1) {
  constexpr int kColours = 11, kFirstColour = 0xC0, kVeilZ = 0x9F;
  static uint32_t runs = 0;
  if (m.z >= z0 && m.z < z1) {
    const int palette = kFirstColour + int(runs++ / 4 % kColours);
    lay(fb, stage_picture_piece("fountain", palette, 1), 0x4F - cam_x, 0x8C - cam_y, QUAD_ADD);
  }
  if (kVeilZ < z0 || kVeilZ >= z1) return;
  for (int y = std::max(0, 0xB9 - cam_y); y < std::min(fb.height(), 0xD9 - cam_y); ++y)
    for (int x = std::max(0, 0x48 - cam_x); x < std::min(fb.width(), 0xD8 - cam_x); ++x) {
      const uint32_t c = fb.get(x, y);
      fb.put(x, y, rgb(uint8_t(std::min(255, red(c) + 8)), uint8_t(std::min(255, green(c) + 0x20)),
                       uint8_t(std::min(255, blue(c) + 0x30))));
    }
}

}  // namespace

bool draw_quarters_special(Framebuffer&, const Enemy& e, int, int) {
  switch (e.kind) {  // boxes only
    case EnemyKind::ValhallaPart: case EnemyKind::BladeSoldierBlade: case EnemyKind::BladeMasterBlade:
    case EnemyKind::ParanthropusClub: case EnemyKind::ArmorLordBurn: return true;
    case EnemyKind::ArmorLordReach: return e.frame == 0;  // but for the flash of its swing
    default: return false;
  }
}

void draw_quarters_after(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.kind != EnemyKind::Paranthropus || e.alpha <= 0) return;
  // The hole its bones go down: wider than it is deep.
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    q[k].x = e.death_x - cam_x + (k & 1 ? e.alpha : -e.alpha);
    q[k].y = e.death_y - cam_y + (k & 2 ? e.alpha : -e.alpha) / 2.0;
    q[k].u = k & 1 ? 31 : 0;
    q[k].v = k & 2 ? 31 : 0;
    q[k].r = q[k].g = q[k].b = e.alpha;
  }
  const Framebuffer* pic = stage_picture_piece("vortex", 0x170, 1);
  shade_quad(fb, pic, q, QUAD_SUB, pic ? 0 : rgb(200, 200, 200));
}

uint32_t quarters_sky(const Mechanisms* mechs, const Room& room, uint32_t sky) {
  if (room.stage != "no2") return sky;
  if (mechs && std::any_of(mechs->list.begin(), mechs->list.end(), [](const Mechanism& m) { return m.kind == Kind::OxNight; }))
    return rgb(0x20, 0x18, 0x28);
  const bool spikes = std::any_of(room.objects.begin(), room.objects.end(), [](const Room::Object& o) { return o.name == "spikes"; });
  return spikes ? rgb(0x10, 0x10, 0x10) : sky;
}

void draw_quarters(Framebuffer& fb, const Mechanisms* mechs, int cam_x, int cam_y, int z0, int z1) {
  if (!mechs || z1 <= z0) return;
  auto now = [&](int z) { return z >= z0 && z < z1; };
  for (const Mechanism& m : mechs->list) {
    if (m.kind < Kind::OxWall || m.kind > Kind::ArGateBase || m.gone) continue;
    const int sx = fx_floor(m.x) - cam_x, sy = fx_floor(m.y) - cam_y;
    switch (m.kind) {
      case Kind::OxPrisoner:
        draw_prisoner(fb, m, sx, sy, z0, z1);
        continue;
      case Kind::OxHouses:
        for (int kind = 0; kind < 2; ++kind)
          if (now(m.z - kind) && kHouses.loaded() && kHouseLooks.loaded())
            draw_house_row(fb, kHouses.data(), kHouses.size(), kHouseLooks.data(), cam_x + g_screen_off, cam_y,
                           g_screen_off, m.z - kind);
        continue;
      case Kind::ArFountain:
        draw_fountain(fb, m, cam_x, cam_y, z0, z1);
        continue;
      case Kind::ArLift:
        // The chain it hangs from, up out of sight.
        if (now(0x69))
          for (int top = sy - 0x8F; top > -0x60; top -= 0x60) lay(fb, stage_picture_piece("chain", 0xBD, 1), sx - 4, top, QUAD_OVER);
        break;
      default:
        break;
    }
    if (!now(m.z)) continue;
    switch (m.kind) {
      case Kind::OxShelves: draw_shelves(fb, m); break;
      case Kind::OxMoon: draw_moon_glow(fb); break;
      case Kind::OxChip: draw_chip(fb, m, sx, sy); break;
      case Kind::OxSlab: lay(fb, stage_picture_piece("chips", 0x21, 3), sx, sy, QUAD_OVER); break;
      case Kind::OxFountain: draw_frame(fb, m, m.frame, sx, sy, blend_mode::QUARTER, -1); break;
      case Kind::OxNight: case Kind::OxCeiling: case Kind::OxRubble: break;
      case Kind::ArRubble: draw_rubble(fb, m, cam_x, cam_y); break;
      default: {
        if (!own_set(m.set)) {
          const int hw = m.half_w ? m.half_w : m.solid_w, hh = m.half_h ? m.half_h : m.solid_h;
          if (hw) draw_standin(fb, sx - hw, sy + m.solid_dy - hh, hw * 2, hh * 2, Standin::Platform);
          break;
        }
        // The shutter and its switch go down into the floor.
        constexpr int kFloor = 0xC0;
        const bool sinks = m.kind == Kind::ArShutter || m.kind == Kind::ArShutterSwitch;
        const int cut = sinks ? std::clamp(kFloor - cam_y, 0, fb.height()) : fb.height();
        const size_t kept = size_t(cut) * size_t(fb.width());
        const std::vector<uint32_t> below(fb.data() + kept, fb.data() + size_t(fb.height()) * size_t(fb.width()));
        draw_frame(fb, m, m.frame, sx, sy, m.blend, -1);
        std::copy(below.begin(), below.end(), fb.data() + kept);
      }
    }
  }
}

}  // namespace rq
