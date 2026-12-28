// The transformation effect between forms; see transform_fx.h.
#include "requiem/transform_fx.h"

#include <algorithm>

#include "requiem/player.h"
#include "requiem/trig.h"

namespace rq {

namespace {
constexpr int kStrips = 8;
constexpr int kWaveStep = 0x100;   // the ripple's phase, per frame
constexpr int kEdgeStep = 0x600;   // ... and from one strip edge to the next
constexpr int kAngleStep = 0x200;  // the flash's shimmer, per frame (row[9])

bool wolf_kind(TransformFx::Kind k) { return k == TransformFx::WolfIn || k == TransformFx::WolfOut; }

// A hit ends the form on the spot (Player::start_hit), and the change with it.
bool change_cut_short(const Player& p) { return p.state == PlayerState::Hit || p.state == PlayerState::Dying; }

// Turning back: the ripple holds until the body has grown back (the
// original's g_Player.unk66 == 1, set by the player code).
bool body_grown(TransformFx::Kind k, const Player& p) {
  if (k == TransformFx::BatOut) return p.sub != sub::UNBAT_GROW;
  if (k == TransformFx::WolfOut) return p.sub != sub::UNWOLF_GROW;
  return true;
}
}  // namespace

void TransformFx::start(Kind k) {
  *this = TransformFx{};
  if (k == None) return;
  kind = k;
  for (int i = 0; i < kStrips; ++i) angle[size_t(i)] = i << 9;
  phase = (k == FlashQuick || k == FlashSlow) ? FlashUp : Rise;
}

void TransformFx::update(const Player& p) {
  if (phase == Off) return;
  if (p.state == PlayerState::Mist || p.state == PlayerState::UnmorphMist) { stop(); return; }

  if (rippling()) {
    if (change_cut_short(p)) { stop(); return; }
    wave += kWaveStep;
    const int rate = wolf_kind(kind) ? 0x10 : 8, cap = wolf_kind(kind) ? 0x100 : 0x80;
    if (phase == Rise) {
      if (kind == BatIn || kind == WolfIn) {
        // Forming: up to the peak, where the form changes, then down.
        amp += rate;
        if (amp > cap) { amp = cap; phase = Fall; }
      } else {
        amp = std::min(amp + rate, cap);
        if (body_grown(kind, p)) phase = Fall;
      }
      return;
    }
    amp -= 8;
    if (amp < 0) start(kind == WolfIn ? FlashSlow : FlashQuick);  // the ripple has died away
    return;
  }

  // The flash. Its shimmer moves on after each frame it has been drawn.
  if (flash_frames++ > 0)
    for (int& a : angle) a += kAngleStep;
  switch (phase) {
    case FlashUp:
      level += kind == FlashQuick ? 0x50 : 0xA;
      if (level > 0x100) { level = 0x100; phase = FlashHold; }
      break;
    case FlashHold:  // TODO(verify): the original may hold longer, see the header
      phase = FlashDown;
      [[fallthrough]];
    case FlashDown:
      level -= 10;
      if (level < 0) stop();
      break;
    default:
      break;
  }
}

int TransformFx::edge_shift(int k) const {
  if (!rippling()) return 0;
  return ((isin(wave - k * kEdgeStep) >> 7) * amp) / 256;
}

int TransformFx::edge_shade(int k) const {
  if (!flashing()) return 0;
  return ((isin(angle[size_t(k % kStrips)]) + 0x1000) >> 6) * level / 0x100;
}

void composite_transform_fx(Framebuffer& fb, const Framebuffer& picture, const TransformFx& t) {
  // The picture's extent: the strips divide its height in eight.
  int x0 = picture.width(), x1 = -1, y0 = picture.height(), y1 = -1;
  for (int y = 0; y < picture.height(); ++y) {
    const uint32_t* row = picture.data() + size_t(y) * size_t(picture.width());
    for (int x = 0; x < picture.width(); ++x)
      if (row[x] >> 24) {
        x0 = std::min(x0, x); x1 = std::max(x1, x);
        y0 = std::min(y0, y); y1 = std::max(y1, y);
      }
  }
  if (x1 < 0) return;
  const int h = y1 - y0 + 1;
  std::array<int, kStrips + 1> edge_y{}, shift{}, shade{};
  for (int k = 0; k <= kStrips; ++k) {
    edge_y[size_t(k)] = y0 + h * k / kStrips;
    shift[size_t(k)] = t.edge_shift(k);
    shade[size_t(k)] = t.edge_shade(k);
  }
  int s = 0;
  for (int y = y0; y <= y1; ++y) {
    while (s < kStrips - 1 && y >= edge_y[size_t(s + 1)]) ++s;
    // Between the strip's top and bottom edges (gouraud shading and the
    // shear of a quad whose top and bottom have moved apart).
    const int span = std::max(1, edge_y[size_t(s + 1)] - edge_y[size_t(s)]);
    const int along = y - edge_y[size_t(s)];
    auto lerp = [&](const std::array<int, kStrips + 1>& v) {
      const int a = v[size_t(s)], b = v[size_t(s + 1)];
      const int num = (b - a) * along;
      return a + (num >= 0 ? (num + span / 2) / span : -((-num + span / 2) / span));
    };
    const uint32_t* row = picture.data() + size_t(y) * size_t(picture.width());
    if (t.rippling()) {
      const int dx = lerp(shift);
      for (int x = x0; x <= x1; ++x)
        if (row[x] >> 24) fb.put(x + dx, y, row[x]);
    } else {
      // White, shaded, added at a quarter strength.
      const int add = 255 * lerp(shade) / 0x80 / 4;
      if (add <= 0) continue;
      for (int x = x0; x <= x1; ++x) {
        if (!(row[x] >> 24)) continue;
        const uint32_t c = fb.get(x, y);
        auto up = [add](int v) { return uint8_t(std::min(255, v + add)); };
        fb.put(x, y, rgb(up(red(c)), up(green(c)), up(blue(c))));
      }
    }
  }
}

}  // namespace rq
