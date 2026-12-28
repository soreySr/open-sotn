// The Succubus's dream (succubus.h): the clouds and the row of houses under
// its sky, and the white and the dark its two talks end in. Behaviour as the
// original's (decomp: src/st/dre/e_background_clouds.c, e_background_house.h).
#include <algorithm>
#include <cmath>

#include "render.h"
#include "render_quad.h"
#include "requiem/game_tables.h"
#include "requiem/succubus.h"
#include "requiem/trig.h"

namespace rq {
namespace {

// A house: nineteen corners (x, y, z, 0), its two fronts (four corners and
// the gable's peak), two long sides and the roof (five quads a slope, the
// first the whole slope: which way it faces).
const GameTable<int16_t> kPoints("dream.house_points", 76);
const GameTable<uint8_t> kFronts("dream.house_fronts", 10);
const GameTable<uint8_t> kSides("dream.house_sides", 8);
const GameTable<uint8_t> kRoofs("dream.house_roofs", 40);
// How each of the two kinds stands: its turn, how far back, then the walls'
// colours and shade, the sides' shade, the roof's colours and shade.
const GameTable<int16_t> kLooks("dream.house_looks", 14);
const GameTable<int16_t> kHouses("dream.houses", 16);  // x, y, kind; -1 ends

// The pieces of the backdrop picture (<stage>_backdrop's frames).
enum Piece { WALL = 1, GABLE = 2, ROOF = 3, CLOUDS = 4 };
constexpr int kCloudPalette = 5, kCloudZ = 0x20, kHouseZ = 0x58;
constexpr int kCloudW = 95, kCloudTop = 28, kCloudBottom = 106;  // on the screen: they don't scroll
constexpr double kScreenDistance = 0x400, kEyeX = 0x80, kEyeY = 0xC0;

struct Spot { double x = 0, y = 0; };
Spot middle(const Spot& a, const Spot& b) { return {std::floor((a.x + b.x) / 2), std::floor((a.y + b.y) / 2)}; }

struct Look { int turn, back, wall, front_shade, side_shade, roof, roof_shade; };

class House {
 public:
  // `x`, `y`: its foot on the original's screen; `ox`: where that screen
  // lies in the picture.
  House(Framebuffer& fb, const Look& look, int x, int y, int ox) : fb_(fb), look_(look) {
    const double cs = icos(look.turn) / 4096.0, sn = isin(look.turn) / 4096.0;
    for (int i = 0; i < kCorners; ++i) {
      const int16_t* p = &kPoints[size_t(i) * 4];
      const double depth = kScreenDistance + look.back - p[0] * sn + p[2] * cs;
      const double near = kScreenDistance / depth;
      at_[i].x = ox + std::floor(kEyeX + (x - kEyeX + p[0] * cs + p[2] * sn) * near);
      at_[i].y = std::floor(kEyeY + (y - kEyeY + p[1]) * near);
    }
  }
  void draw() {
    for (int i = 0; i < 2; ++i) front(&kFronts[size_t(i) * 5]);
    for (int i = 0; i < 2; ++i) side(&kSides[size_t(i) * 4]);
    for (int i = 0; i < 2; ++i) roof(&kRoofs[size_t(i) * 20]);
  }

 private:
  static constexpr int kCorners = 19;
  const Spot& at(int i) const { return at_[std::clamp(i, 0, kCorners - 1)]; }
  bool faces_us(const uint8_t* c) const {
    const Spot &a = at(c[0]), &b = at(c[1]), &d = at(c[2]);
    return (b.x - a.x) * (d.y - a.y) - (d.x - a.x) * (b.y - a.y) > 0;
  }
  void piece(Piece what, int palette, int shade, const Spot (&s)[4], const int (&u)[4], const int (&v)[4], uint32_t flat) {
    Corner q[4];
    for (int k = 0; k < 4; ++k) q[k] = {s[k].x, s[k].y, u[k], v[k], shade, shade, shade};
    shade_quad(fb_, stage_picture_piece("backdrop", palette, what), q, QUAD_OVER, flat);
  }
  void wall(const Spot& a, const Spot& b, const Spot& c, const Spot& d, int shade) {
    piece(WALL, look_.wall, shade, {a, b, c, d}, {0, 120, 0, 120}, {0, 0, 155, 155}, rgb(110, 90, 80));
  }
  void front(const uint8_t* c) {
    if (!faces_us(c)) return;
    wall(at(c[0]), at(c[1]), at(c[2]), at(c[3]), look_.front_shade);
    // The gable: half its picture, mirrored about the peak.
    piece(GABLE, look_.wall, look_.front_shade, {at(c[0]), at(c[4]), middle(at(c[0]), at(c[1])), at(c[1])},
          {60, 0, 0, 60}, {64, 0, 64, 64}, rgb(120, 100, 90));
  }
  void side(const uint8_t* c) {
    if (!faces_us(c)) return;
    const Spot top = middle(at(c[0]), at(c[1])), foot = middle(at(c[2]), at(c[3]));
    wall(at(c[0]), top, at(c[2]), foot, look_.side_shade);
    wall(top, at(c[1]), foot, at(c[3]), look_.side_shade);
  }
  void roof(const uint8_t* c) {
    if (!faces_us(c)) return;
    for (int i = 0; i < 4; ++i) {
      c += 4;
      piece(ROOF, look_.roof, look_.roof_shade, {at(c[0]), at(c[1]), at(c[2]), at(c[3])}, {0, 60, 0, 60}, {0, 0, 56, 56},
            rgb(90, 50, 50));
    }
  }

  Framebuffer& fb_;
  Look look_;
  Spot at_[kCorners];
};

void draw_clouds(Framebuffer& fb, int ox) {
  fb.fill_rect(0, kCloudBottom, fb.width(), fb.height() - kCloudBottom, rgb(16, 16, 16));
  const Framebuffer* pic = stage_picture_piece("backdrop", kCloudPalette, CLOUDS);
  int x = ox % kCloudW;
  if (x > 0) x -= kCloudW;
  for (; x < fb.width(); x += kCloudW) {
    const double x0 = x, x1 = x + kCloudW, y0 = kCloudTop, y1 = kCloudBottom;
    const Corner q[4] = {{x0, y0, 0, 0}, {x1, y0, 95, 0}, {x0, y1, 0, 78}, {x1, y1, 95, 78}};
    if (pic) shade_quad(fb, pic, q, QUAD_OVER);
  }
}

}  // namespace

void draw_dream_backdrop(Framebuffer& fb, int cam_x, int cam_y, int ox, int z) {
  if (z == kCloudZ) draw_clouds(fb, ox);
  if (kHouses.loaded()) draw_house_row(fb, kHouses.data(), kHouses.size(), kLooks.data(), cam_x, cam_y, ox, z);
}

void draw_house_row(Framebuffer& fb, const int16_t* rows, size_t count, const int16_t* looks, int cam_x, int cam_y, int ox,
                    int z) {
  if (!kPoints.loaded()) return;
  for (size_t i = 0; i + 2 < count && rows[i] != -1; i += 3) {
    const int kind = rows[i + 2] & 1;
    if (z != kHouseZ - kind) continue;
    const int16_t* l = looks + size_t(kind) * 7;
    House(fb, {l[0], l[1], l[2], l[3], l[4], l[5], l[6]}, rows[i] - cam_x, rows[i + 1] - cam_y, ox).draw();
  }
}

void draw_dream_veil(Framebuffer& fb, const DreamScene& s) {
  if (!s.solid && !s.white && !s.black) return;
  const auto through = [&](int v) {
    const int lit = s.solid ? 255 : std::min(255, v + s.white);
    return uint8_t(std::max(0, lit - s.black));
  };
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) {
      const uint32_t c = fb.get(x, y);
      fb.put(x, y, rgb(through(red(c)), through(green(c)), through(blue(c))));
    }
}

}  // namespace rq
