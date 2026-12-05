#include "requiem/intro_wildlife.h"

#include <algorithm>

#include "requiem/game_tables.h"
#include "requiem/scenery.h"
#include "requiem/sfx_ids.h"

namespace rq {
namespace {

// Flapping: (frames, picture) pairs, looping (from your disc's NO3.BIN at
// 0x801819D0 and 0x801819DC).
const GameTable<int> kFlapFar("intro_wildlife.flap_far", 8);
const GameTable<int> kFlapNear("intro_wildlife.flap_near", 8);
constexpr int kParallax = 0x1C0;
// Each leaf's starting speed (x, y) in px a frame (NO3.BIN 0x801819E8).
constexpr double kLeafSpeed[8][2] = {{3, 0},     {5, 1},  {6.375, 1.25}, {4.5, 2.5},
                                     {6, -0.75}, {7, 1.75}, {5.25, 2},   {4, -1.0 / 32}};

fx to_fx(double v) { return fx(v * 65536.0 + (v >= 0 ? 0.5 : -0.5)); }

// Returns true as the flap comes round to its first frame again (the
// original's AnimateEntity returning 0: the wing-flap sound).
bool flap(Critter& c) {
  const int* t = c.params ? kFlapNear : kFlapFar;
  if (c.pose_timer == 0) {
    c.frame = t[c.pose * 2 + 1];
    c.pose_timer = t[c.pose * 2];
  }
  if (--c.pose_timer == 0) {
    c.pose = (c.pose + 1) % 4;
    return c.pose == 0;
  }
  return false;
}

}  // namespace

void IntroWildlife::spawn_owl(int object, int params, int room_x, int room_y, int cam_x, int cam_y) {
  Critter o;
  o.kind = Critter::Kind::Owl;
  o.object = object;
  o.params = params;
  o.x = fx_from_int(room_x - cam_x);
  o.y = fx_from_int(room_y - cam_y);
  if (params) {
    o.scale = 0x180;
    o.opacity = 0x60;
    o.y = fx_from_int(-16);
    o.z = 0xC1;
  } else {
    o.opacity = 0x20;
    o.z = 0xBF;
  }
  critters_.push_back(o);
}

void IntroWildlife::remove_object(int object) {
  std::erase_if(critters_, [object](const Critter& c) { return c.object == object && c.kind == Critter::Kind::Owl; });
}

void IntroWildlife::update(int cam_x, int extra) {
  std::vector<Critter> born;
  for (Critter& c : critters_) {
    if (c.kind == Critter::Kind::Leaf) {
      if (c.vx > 0) c.vx -= FX(1.0 / 16);
      if (c.vy < FX(1.0)) c.vy += FX(1.0 / 64);
      if (c.vy > FX(1.0)) c.vy -= FX(1.0 / 64);
      c.x += c.vx;
      c.y += c.vy;
      continue;
    }
    switch (c.step) {
      case 1:
        if (fx_floor(c.x) < 224) { c.timer = 0; c.step = 2; }
        break;
      case 2:
        if (!(c.timer++ & 7)) sounds_.push_back(sfx::TREE_BRANCH_SNAP);  // every 8 frames
        if (fx_floor(c.x) < 192) {
          c.step = 3;
          if (c.params) {
            c.vx = FX(8);
            c.vy = FX(3);
          } else {
            c.vx = FX(10);
            c.vy = FX(1.625);
            for (int i = 0; i < 8; ++i) {
              Critter leaf;
              leaf.kind = Critter::Kind::Leaf;
              leaf.params = i;
              leaf.x = c.x;
              leaf.y = c.y;
              leaf.frame = 63 + (i & 1);
              leaf.z = 0xC1;
              leaf.vx = to_fx(kLeafSpeed[i][0]);
              leaf.vy = to_fx(kLeafSpeed[i][1]);
              born.push_back(leaf);
            }
          }
        }
        break;
      case 3:
        if (flap(c)) sounds_.push_back(sfx::WING_FLAP_A);  // TODO: by position
        if (c.params) c.vy -= 0xA00;
        else if (c.vy > FX(-2)) c.vy -= FX(1.0 / 32);
        c.x += c.vx;
        c.y += c.vy;
        if (!c.params && cam_x > 0xD80) c.step = 4;
        break;
      default:
        if (c.vy > FX(-2)) c.vy -= FX(1.0 / 32);
        if (flap(c)) sounds_.push_back(sfx::WING_FLAP_A);
        c.x += c.vx;
        c.y += c.vy;
        if (c.opacity < 0x78) c.opacity += 2;
        break;
    }
  }
  critters_.insert(critters_.end(), born.begin(), born.end());
  std::erase_if(critters_, [extra](const Critter& c) {
    const int sx = fx_floor(c.x), sy = fx_floor(c.y);
    if (c.kind == Critter::Kind::Owl) return c.step >= 3 && (sx > 288 + extra || sy < -16);
    return sx < -128 - extra || sx > ORIGINAL_SCREEN_W + 128 + extra || sy < -128 || sy > SCREEN_H + 128;
  });
}

void IntroWildlife::scroll(int dx, int dy) {
  for (Critter& c : critters_) {
    c.x = fx(uint32_t(c.x) + uint32_t(dx) * uint32_t(kParallax) * 0x100u);
    c.y = fx(uint32_t(c.y) + uint32_t(dy) * uint32_t(kParallax) * 0x100u);
  }
}

void draw_critters(Framebuffer& fb, const std::vector<Critter>& critters, const StageSprites& sprites, int z, int off_x) {
  const ObjectSprites* set = sprites.find(0, 0);
  if (!set) return;
  for (const Critter& c : critters) {
    if (c.z != z || c.frame < 0 || c.frame >= int(set->frames.size())) continue;
    const int cx = fx_floor(c.x) + off_x, cy = fx_floor(c.y);
    for (const ObjectSprites::Part& part : set->frames[size_t(c.frame)]) {
      // Scaled about the object's position, nearest pixel.
      const int x0 = cx + part.x * c.scale / 0x100, y0 = cy + part.y * c.scale / 0x100;
      const int w = part.w * c.scale / 0x100, h = part.h * c.scale / 0x100;
      for (int y = 0; y < h; ++y) {
        const int fy = y0 + y;
        if (fy < 0 || fy >= fb.height()) continue;
        for (int x = 0; x < w; ++x) {
          const int fxp = x0 + x;
          if (fxp < 0 || fxp >= fb.width()) continue;
          const uint32_t col = part.pixels[size_t(y * 0x100 / c.scale) * part.w + size_t(x * 0x100 / c.scale)];
          if (!(col >> 24)) continue;
          auto k = [&](int v) { const int s = v * c.opacity / 0x80; return uint8_t(s > 255 ? 255 : s); };
          fb.put(fxp, fy, rgb(k(red(col)), k(green(col)), k(blue(col))));
        }
      }
    }
  }
}

}  // namespace rq
