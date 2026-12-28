// The Library Card's pillar of light; see library_card.h.
#include "requiem/library_card.h"

#include <algorithm>

#include "requiem/game_tables.h"

namespace rq {
namespace {

// Where each of a spark's six pictures is on its page: four corners each.
const GameTable<uint8_t> kSparkCorners("hero.sparks", 48);
constexpr int kSparkPictures = 6, kFullWidth = 16, kFullHeight = 0x100;

}  // namespace

void LibraryCard::start() {
  *this = LibraryCard{};
  phase = Phase::Raising;
}

void LibraryCard::arrive() {
  phase = Phase::There;
  width = kFullWidth;
  height = kFullHeight;
  light = 0x80;
  veil = 0xFF;
  wait = 0x20;
}

LibraryCard::Events LibraryCard::update(int x, int y, int cam_y, bool raised, const std::function<int()>& random) {
  Events now;
  switch (phase) {
    case Phase::Off: return now;
    case Phase::Raising:
      if (!raised) return now;
      width = 1;
      height = 16;
      light = 0x80;
      for (Spark& s : sparks) s = {x + random() % 28 - 14, cam_y + 0xE0 - (random() & 63), (random() & 31) + 1, 0};
      now.up = true;
      phase = Phase::Rising;
      break;
    case Phase::Rising:
      if ((height += 32) > kFullHeight) phase = Phase::Widening;
      break;
    case Phase::Widening:
      if (++width >= kFullWidth) { wait = 0x80; phase = Phase::Glowing; }
      break;
    case Phase::Glowing:
      light = std::min(light + 4, 0x100);
      for (Spark& s : sparks) {
        if (s.wait > 0) { --s.wait; continue; }
        ++s.age;
        s.y -= 16;
      }
      if (--wait == 0) phase = Phase::Narrowing;
      break;
    case Phase::Narrowing:
      if (--width <= 0) phase = Phase::Whitening;
      break;
    case Phase::Whitening:
      if ((veil += 4) >= 0xFF) { veil = 0xFF; wait = 0x20; phase = Phase::White; }
      break;
    case Phase::White:
      if (wait > 0 && --wait == 0) now.go = true;
      break;
    case Phase::There:
      if (wait == 0x20) now.down = true;
      if (--wait == 0) phase = Phase::Clearing;
      break;
    case Phase::Clearing:
      if ((veil -= 4) <= 0) { veil = 0; phase = Phase::Closing; }
      break;
    case Phase::Closing:
      if (--width < 2) {
        now.bang = now.over = true;
        *this = LibraryCard{};
        return now;
      }
      break;
  }
  draw(x, y, cam_y);
  return now;
}

void LibraryCard::draw(int x, int y, int cam_y) {
  fx.clear();
  if (width > 0) {
    // Gold at its edges, white in the middle.
    const FxColour middle = grey(0xFF * light / 256), edge{0x7F * light / 256, 0x7F * light / 256, 0x3F * light / 256};
    const int top = std::max(y - height, cam_y), bottom = std::min(y + height, cam_y + 240);
    if (bottom > top)
      for (int side : {-1, 1})
        fx.shade({x + side * width, x, x + side * width, x}, {top, top, bottom, bottom}, {edge, middle, edge, middle},
                 blend_mode::ADD, 2);
  }
  if (phase == Phase::Glowing)
    for (const Spark& s : sparks) {
      const int picture = s.age / 2;
      if (s.age == 0 || picture >= kSparkPictures) continue;
      const int half = picture >= 3 ? 4 : 6;
      if (!kSparkCorners.loaded()) { fx.box(s.x - 1, s.y - 1, 2, 2, grey(200), 0, 1); continue; }
      const uint8_t* c = kSparkCorners + size_t(picture) * 8;
      fx.quad({"fxpages", 1, c[0], c[1], c[2] - c[0], c[5] - c[1], 0x1BA}, {s.x - half, s.x + half, s.x - half, s.x + half},
              {s.y - half, s.y - half, s.y + half, s.y + half}, grey(128), 0, 1);
    }
  if (veil > 0) fx.box(-512, 0, 1536, 240, grey(veil), blend_mode::ADD, 2).screen = true;
}

uint32_t LibraryCard::hash() const {
  return uint32_t(phase) | uint32_t(width) << 4 | uint32_t(height) << 9 | uint32_t(wait) << 18 ^ uint32_t(veil) << 24;
}

}  // namespace rq
