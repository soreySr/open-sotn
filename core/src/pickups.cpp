#include "requiem/pickups.h"

#include <algorithm>

#include "requiem/collision.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"

namespace rq {
namespace {
const GameTable<int> kGold("pickups.gold", 10);
}

int pickup_gold(int item) { return (item >= 2 && item <= 11) ? kGold[item - 2] : 0; }
bool pickup_known(int item) { return item >= 0 && item <= 11; }

bool update_pickup(Pickup& p, const Room& room) {
  if (--p.life <= 0) return false;
  if (p.on_ground) return true;
  if (p.item == 0) p.vy = std::min<fx>(p.vy + 0x800, FX(0.5));  // small heart: drifts down
  else p.vy = std::min<fx>(p.vy + FX(22.0 / 128), FX(7.0));
  const fx ny = p.y + p.vy;
  const int foot = fx_floor(ny);
  const uint32_t f = classify(room, fx_floor(p.x), foot).effects;
  if (p.vy > 0 && ((f & fx_bits::SOLID) || (f & fx_bits::FROM_ABOVE) || (f & fx_bits::FLOOR_SLOPE))) {
    int top = foot;
    for (int i = 0; i < 16; ++i) {
      const uint32_t g = classify(room, fx_floor(p.x), top - 1).effects;
      if (!((g & fx_bits::SOLID) || (g & fx_bits::FLOOR_SLOPE))) break;
      --top;
    }
    p.y = fx_from_int(top);
    p.vy = 0;
    p.on_ground = true;
  } else {
    p.y = ny;
  }
  return true;
}

void collect_pickup(const Pickup& p, PlayerStats& stats) {
  if (p.item == 0 || p.item == 1) stats.hearts = std::min(stats.max_hearts, stats.hearts + (p.item == 0 ? 1 : 5));
  stats.gold += pickup_gold(p.item);
}

void draw_pickup(Framebuffer& fb, const Pickup& p, int cam_x, int cam_y, uint32_t frame) {
  if (p.life < 90 && (frame & 2)) return;  // blinking before it goes
  const int x = fx_floor(p.x) - cam_x, y = fx_floor(p.y) - cam_y;
  if (p.item == 0 || p.item == 1) {  // a heart: two lobes and a point
    const int s = p.item == 0 ? 1 : 2;
    const uint32_t c = rgb(235, 40, 70);
    for (int yy = 0; yy < 6 * s; ++yy)
      for (int xx = -4 * s; xx < 4 * s; ++xx) {
        const int ax = xx < 0 ? -xx - 1 : xx;
        const bool lobe = yy < 2 * s && ax >= s / 2 && ax < 3 * s + s / 2;
        const bool body = yy >= 2 * s / 2 + 1 && ax < 4 * s - (yy - 1) * 4 / 6;
        if (lobe || body) fb.put(x + xx, y - 6 * s + yy, c);
      }
  } else {  // money: a little bag
    fb.fill_rect(x - 4, y - 7, 9, 7, rgb(200, 160, 60));
    fb.fill_rect(x - 2, y - 9, 5, 2, rgb(160, 120, 40));
    fb.put(x, y - 4, rgb(255, 240, 160));
  }
}

}  // namespace rq
