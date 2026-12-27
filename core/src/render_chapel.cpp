// Drawing the Royal Chapel's sky and the Hippogryph's (chapel_sky.h): a dusky
// clear colour, the far land along the bottom of the view, then three
// layers of clouds laid out on flat planes, two overhead and one below,
// that drift sideways and roll toward the viewer. Each plane is a grid of
// 8 x 8 cells, 256 units square, a cloud picture or nothing in each; cells
// are seen through a pinhole 256 units from the screen whose centre sits at
// the screen's middle, 160 px down. Pictures from the stage's texture page
// 15 (sprites.json rects "sky_land", "sky_clouds"); without them, nothing.
#include <algorithm>
#include <string>

#include "render.h"
#include "render_quad.h"
#include "requiem/chapel_sky.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"

namespace rq {

extern int g_screen_off;
extern std::string g_sprite_stage;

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
constexpr int kLandPalette = 0xC5, kCloudPalette = 0xC0;
// Per plane, how far it slides each frame across and toward the viewer.
constexpr int kDrift[3][2] = {{1, 5}, {2, 3}, {0, 5}};

const ChapelSky* g_sky = nullptr;

}  // namespace

void set_chapel_sky(const ChapelSky* s) { g_sky = s; }

bool chapel_sky_here() { return g_sky && g_sky->here; }

// cam_x: the original's camera (the room x at the original screen's left).
void draw_chapel_sky(Framebuffer& fb, int cam_x) {
  if (!chapel_sky_here()) return;
  const bool boss = g_sprite_stage == "bo5";
  const GameTable<uint8_t>& grids = boss ? kGridsBo5 : kGridsDai;
  const GameTable<int16_t>& planes = boss ? kPlanesBo5 : kPlanesDai;
  fb.fill_rect(0, 0, fb.width(), fb.height(), rgb(0x30, 0x28, 0x40));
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
    }
  }
  if (!grids.loaded() || !planes.loaded() || !stage_picture_piece("sky_clouds", kCloudPalette, 1)) return;
  const double cx = off + 128;
  // The lower plane (priority 0x18) goes behind the other two (0x1C).
  int order[3] = {0, 1, 2};
  std::stable_sort(order, order + 3, [&](int a, int b) { return planes[size_t(a * 4 + 3)] < planes[size_t(b * 4 + 3)]; });
  for (int p : order) {
    const int height = planes[size_t(p * 4 + 2)];
    const uint32_t t = g_sky->ticks;
    const int slide = int(t * uint32_t(kDrift[p][0]));
    const int roll = int(uint16_t(t * uint32_t(kDrift[p][1])));
    // The plane's sideways place: the clouds object on the original screen.
    const int across = ((g_sky->anchor_x - cam_x + slide) % 0x800 + 0x800) % 0x800;
    // Rows far to near, so nearer clouds cover farther ones.
    for (int row = 7; row >= 0; --row) {
      const int z_near = row * 256 + kNearest - roll % 256;
      const int line = (row + roll / 256) % 8;
      const int depth = z_near - kNearest;
      // Nearer rows are brighter; each cell's far edge a little dimmer.
      const int r = (0x80000 - depth * 0xA0) >> 12, g = (0x80000 - depth * 0xB0) >> 12, b = (0x80000 - depth * 0x80) >> 12;
      auto project = [&](int x, int z, double& sx, double& sy) {
        sx = cx + double(x) * kEye / z;
        sy = kHorizonY + double(height) * kEye / z;
      };
      const int z_far = z_near + 256;
      // Every column whose cell could show: column k sits at across + 256k.
      const int k_lo = -(across + 128 + int(cx * z_far / kEye)) / 256 - 2;
      const int k_hi = (int((fb.width() - cx) * z_far / kEye) - across + 128) / 256 + 2;
      for (int k = k_lo; k <= k_hi; ++k) {
        const int cloud = grids[size_t(p * 64 + line * 8 + (k & 7))];
        if (cloud < 1 || cloud > 6) continue;
        const Framebuffer* pic = stage_picture_piece("sky_clouds", kCloudPalette, cloud);
        if (!pic) continue;
        const int x = across + k * 256;
        Corner q[4];
        project(x - 128, z_near, q[0].x, q[0].y);
        project(x + 128, z_near, q[1].x, q[1].y);
        project(x - 128, z_far, q[2].x, q[2].y);
        project(x + 128, z_far, q[3].x, q[3].y);
        if (q[1].x < 0 || q[0].x > fb.width()) continue;
        const int w = pic->width(), h = pic->height();
        q[0].u = 0, q[0].v = 0;
        q[1].u = w, q[1].v = 0;
        q[2].u = 0, q[2].v = h;
        q[3].u = w, q[3].v = h;
        for (int c = 0; c < 2; ++c) q[c].r = r, q[c].g = g, q[c].b = b;
        for (int c = 2; c < 4; ++c) q[c].r = r - 10, q[c].g = g - 11, q[c].b = b - 8;
        shade_quad(fb, pic, q, QUAD_OVER);
      }
    }
  }
}

}  // namespace rq
