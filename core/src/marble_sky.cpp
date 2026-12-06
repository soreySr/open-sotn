#include "requiem/marble_sky.h"

#include <algorithm>

#include "requiem/game_tables.h"
#include "requiem/scenery.h"
#include "requiem/sprites.h"
#include "requiem/standin.h"
#include "requiem/trig.h"

namespace rq {
namespace {

// The eight points the drifter heads for, screen px (NO0.BIN 0x1C14, 0x1C24).
const GameTable<int16_t> kDriftX("no0.sky_drift_x", 8);
const GameTable<int16_t> kDriftY("no0.sky_drift_y", 8);

constexpr int kPillarFrame = 3, kDrifterFrame = 5;
constexpr int kPillarGap = 96, kPillarY = 142, kPillarParallax = 0xC0;
constexpr int kStripLeft = -16, kStripStep = 30, kStripTop = 145, kStripW = 32, kStripH = 48;
constexpr int kPillarZ = 148 - 0x54;  // the player's priority (bg_blocks.h kPlayerZ) less 0x54
constexpr int kDriftTurn = 8;         // 256ths of a turn a frame
constexpr int kDriftSpeed = 4;        // sine (4096 = 1) times this, in 1/65536 px: 1/4 px a frame

int whole(fx v) { return int(int16_t(uint32_t(v) >> 16)); }
fx plus_whole(fx v, int n) { return fx(uint32_t(v) + (uint32_t(n) << 16)); }

// Heading toward (dx, dy) in 256ths of a turn, counted from straight up.
int heading_toward(int dx, int dy) { return ((iatan2(dy, dx) >> 4) + 0x40) & 0xFF; }

// The shorter way round from `from` to `to`, no more than `most`.
int turn_toward(int from, int to, int most) {
  const int diff = int(int8_t(uint8_t(to - from)));
  if (diff > most || diff < -most) return (from + (diff < 0 ? -most : most)) & 0xFF;
  return to & 0xFF;
}

}  // namespace

void MarbleSky::spawn_strip(int extra) {
  strip_ = true;
  std::erase_if(pieces_, [](const Piece& p) { return p.kind == Piece::Kind::Pillar; });
  // Pillars beyond the original four reach a wider picture's sides.
  const int more = (std::max(extra, 0) / 2 + kPillarGap - 1) / kPillarGap;
  wrap_left_ = -64 - more * kPillarGap;
  wrap_span_ = (4 + 2 * more) * kPillarGap;
  for (int k = -more; k < 4 + more; ++k) {
    Piece p;
    p.kind = Piece::Kind::Pillar;
    p.x = fx_from_int(kStripLeft + k * kPillarGap);
    p.y = fx_from_int(kPillarY);
    p.frame = kPillarFrame;
    p.z = kPillarZ;
    pieces_.push_back(p);
  }
}

void MarbleSky::spawn_drifter(int screen_x, int screen_y) {
  Piece p;
  p.kind = Piece::Kind::Drifter;
  p.x = fx_from_int(screen_x);
  p.y = fx_from_int(screen_y);
  p.frame = kDrifterFrame;
  p.z = 1;
  pieces_.push_back(p);
}

void MarbleSky::update(uint32_t clock, const std::function<int()>& random) {
  for (Piece& p : pieces_) {
    if (!p.started) {  // the first frame only sets up
      p.started = true;
      continue;
    }
    if (p.kind == Piece::Kind::Pillar) {
      const int right = wrap_left_ + wrap_span_;
      if (whole(p.x) < wrap_left_) p.x = plus_whole(p.x, wrap_span_);
      if (whole(p.x) > right) p.x = plus_whole(p.x, -wrap_span_);
      continue;
    }
    if ((clock & 0xF) == 0 && kDriftX.loaded()) {
      const size_t at = size_t(random() & 7);
      p.target = heading_toward(kDriftX[at] - whole(p.x), kDriftY[at] - whole(p.y));
    }
    p.heading = turn_toward(p.heading, p.target, kDriftTurn);
    // Heading 0 is up, 0x40 right.
    p.x = fx(uint32_t(p.x) + uint32_t(isin(p.heading << 4) * kDriftSpeed));
    p.y = fx(uint32_t(p.y) - uint32_t(icos(p.heading << 4) * kDriftSpeed));
  }
}

void MarbleSky::scroll(int dx, int dy) {
  for (Piece& p : pieces_) {
    if (p.kind != Piece::Kind::Pillar) continue;  // the drifter keeps to the screen
    p.x = fx(uint32_t(p.x) + uint32_t(dx) * uint32_t(kPillarParallax) * 0x100u);
    p.y = fx(uint32_t(p.y) + uint32_t(dy) * uint32_t(kPillarParallax) * 0x100u);
  }
}

void draw_marble_sky(Framebuffer& fb, const MarbleSky& sky, const StageSprites* set1, const SpriteSet* strip,
                     const PaletteTable* pals, int z0, int z1, int off_x) {
  if (sky.strip() && z0 <= 0 && 0 < z1) {
    auto tile = [&](int k) {
      const int x = off_x + kStripLeft + k * kStripStep;
      if (x >= fb.width() || x + kStripW <= 0) return;
      if (strip && pals && strip->frames.size() > 1)
        draw_sprite(fb, *pals, *strip, 1, x, kStripTop, SpriteDraw{});
      else
        draw_standin(fb, x, kStripTop, kStripW, kStripH, Standin::Platform);
    };
    // A wider picture's sides first, then the original nine over them, so
    // the original screen looks as it did.
    const int reach = (std::max(off_x, fb.width() - off_x - 256) + kStripW) / kStripStep + 1;
    for (int k = 1; k <= reach; ++k) {
      tile(-k);
      tile(8 + k);
    }
    for (int k = 0; k < 9; ++k) tile(k);
  }
  const ObjectSprites* set = set1 ? set1->find(0, 0) : nullptr;
  for (const MarbleSky::Piece& p : sky.pieces()) {
    if (p.z < z0 || p.z >= z1) continue;
    const int sx = whole(p.x) + off_x, sy = whole(p.y);
    if (!set || p.frame >= int(set->frames.size())) {
      draw_standin(fb, sx - 8, sy - 8, 16, 16, Standin::Platform);
      continue;
    }
    for (const ObjectSprites::Part& part : set->frames[size_t(p.frame)])
      for (int y = 0; y < part.h; ++y)
        for (int x = 0; x < part.w; ++x) {
          const uint32_t c = part.pixels[size_t(y) * size_t(part.w) + size_t(x)];
          if (c >> 24) fb.put(sx + part.x + x, sy + part.y + y, c);
        }
  }
}

}  // namespace rq
