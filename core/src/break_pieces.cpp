// See break_pieces.h.
#include "requiem/break_pieces.h"

#include <algorithm>
#include <string>

#include "render.h"
#include "requiem/collision.h"
#include "requiem/fx_draw.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;
extern std::string g_sprite_stage;
const SpriteSet* stage_overlay_set(int n);

namespace {

// Where a brazier's pieces start from its middle: x, y for each of seven.
const GameTable<int16_t> kBrazierParts("chi.brazier_parts", 14);

constexpr int kStem = 16;              // a candelabrum's piece is this high
constexpr int kIronFirstPicture = 28;  // the brazier's pieces in the mine's own set
constexpr int kIronZ = 0x70, kPieceZ = 0x88;
constexpr int kFoot = 6;               // the tall brazier's part that stays standing

Enemy small_puff(int x, int y) { return make_explosion(x, y, 0, kPieceZ); }

const BreakPieces* g_pieces = nullptr;

}  // namespace

int BreakPieces::roll() {
  seed = seed * 0x41C64E6Du + 12345u;
  return int(seed >> 16) & 0xFF;
}

void BreakPieces::fall(FallsApart how, int x, int y, bool away_right, int burst) {
  const int way = away_right ? 1 : -1;
  if (how == FallsApart::TallCandelabrum || how == FallsApart::ShortCandelabrum) {
    const int count = how == FallsApart::TallCandelabrum ? 4 : 3;
    for (int k = 0; k < count; ++k) {
      const int at = y - 40 + k * kStem;
      Piece p;
      p.part = std::min(k, 2);  // below the neck it is all stem
      p.x = fx_from_int(x);
      p.y = fx_from_int(at);
      p.vx = way * (FX(0.5) + (roll() & 7) * FX(1.0 / 16));
      p.vy = (roll() & 7) * FX(1.0 / 16) - FX(0.5);
      p.spin = way * 16;
      p.burst = burst;
      pieces.push_back(p);
      puffs.push_back(small_puff(x, at));
    }
    return;
  }
  if (how != FallsApart::Brazier && how != FallsApart::TallBrazier) return;
  const bool tall = how == FallsApart::TallBrazier;
  for (int k = 0; k < (tall ? 7 : 4); ++k) {
    Piece p;
    p.iron = p.waits = true;
    p.part = k;
    const bool bowl = k < 4;  // the rest is its stand
    p.x = fx_from_int(x + kBrazierParts[size_t(k * 2)]);
    p.y = fx_from_int(y + kBrazierParts[size_t(k * 2 + 1)] - (tall && bowl ? 20 : 0));
    p.spin = ((roll() & 0x1E) + 8) * (bowl ? 1 : -1);
    p.vx = way * FX(1) + FX(0.5) - roll() * FX(1.0 / 256);
    p.vy = (k / 2) * FX(0.375) - FX(3);
    p.stands = k == kFoot;
    if (k == 0) flashes.push_back({fx_floor(p.x) + 4, fx_floor(p.y) - 8, 32, 16});
    pieces.push_back(p);
  }
}

bool BreakPieces::step_piece(const Room& room, Piece& p) {
  if (p.waits) { p.waits = false; return false; }
  if (p.stands) return false;
  p.x += p.vx;
  p.y += p.vy;
  p.turn = (p.turn + p.spin) & 0xFFF;
  p.vy += p.iron ? FX(0.25) : FX(0.125);
  const int x = fx_floor(p.x);
  const Collider floor = classify(room, x, fx_floor(p.y) + (p.iron ? 6 : 8));
  if (!(floor.effects & fx_bits::SOLID)) return false;
  if (!p.iron) {
    if (p.burst) sounds.push_back(p.burst);
    puffs.push_back(small_puff(x, fx_floor(p.y)));
    return true;
  }
  // Back up out of the floor with half the speed, a third slower across.
  p.y += fx_from_int(floor.top);
  p.vy = -p.vy / 2;
  p.vx -= p.vx / 3;
  if (p.vy <= -FX(0.625)) return false;
  puffs.push_back(make_intense_explosion(x, fx_floor(p.y), 0x10, kPieceZ));
  return true;
}

void BreakPieces::step(const Room& room, int cam_x, int cam_y, int margin) {
  sounds.clear();
  if (!any()) return;
  const auto out_of_view = [&](fx x, fx y) {
    const int sx = fx_floor(x) - cam_x, sy = fx_floor(y) - cam_y;
    return sx < -64 - margin || sx > 320 + margin || sy < -64 || sy > 288;
  };
  std::erase_if(pieces, [&](Piece& p) { return out_of_view(p.x, p.y) || step_piece(room, p); });
  EnemyContext nothing;  // (an explosion looks at nothing round it)
  for (Enemy& e : puffs) e.update(nothing);
  std::erase_if(puffs, [&](const Enemy& e) { return e.gone || out_of_view(e.x, e.y); });
  std::erase_if(flashes, [](Flash& f) {
    if (f.wait) { --f.wait; return false; }
    f.size += 4;
    if (f.size > 64) f.light -= 4;
    return f.light <= 0;
  });
}

// ---- drawing ----

void set_break_pieces(const BreakPieces* p) { g_pieces = p; }

// The iron ones lie behind the doors' leaves, the candelabra's just behind him
// with the explosions. Without the pictures: turning boxes of their size.
void draw_break_pieces(Framebuffer& fb, bool iron, int cam_x, int cam_y) {
  if (!g_pieces || !g_pieces->any()) return;
  const SpriteSet* set = !g_sprite_bank ? nullptr
                         : iron         ? stage_overlay_set(1)
                                        : g_sprite_bank->find(g_sprite_stage + "_candelabrum_pieces");
  FxList list;
  for (const BreakPieces::Piece& p : g_pieces->pieces) {
    if (p.iron != iron) continue;
    const int x = fx_floor(p.x), y = fx_floor(p.y), picture = iron ? kIronFirstPicture + p.part : p.part + 1;
    const bool drawn = set && set->has_frame(picture);
    if (drawn && iron) {
      SpriteDraw d;
      d.rotate = p.turn;
      draw_sprite(fb, g_sprite_bank->palettes, *set, picture, x - cam_x, y - cam_y, d);
      continue;
    }
    // A picture of 15 px, stretched over 16.
    const FxList::Page page{drawn ? "piece" : "", picture, 0, 0, 15, 15, 0};
    const int half = iron ? 4 : kStem / 2;
    FxPrim& q = list.patch(page, x, y, half, half, -p.turn, grey(128), 0);
    if (drawn) {
      q.set = g_sprite_stage + "_candelabrum_pieces";
      q.palette = set->frames[size_t(picture)][0].palette;
    }
  }
  if (iron)
    for (const BreakPieces::Flash& f : g_pieces->flashes)
      if (!f.wait && g_sprite_bank)
        list.patch({"fxpages", 1, 64, 0, 32, 32, 0x159}, f.x, f.y, f.size / 2, f.size / 2, 0, grey(f.light), blend_mode::QUARTER);
  draw_fx(fb, list, g_sprite_bank, 1, 1, cam_x, cam_y, 0);
  if (!iron)
    for (const Enemy& e : g_pieces->puffs) draw_enemy(fb, e, cam_x, cam_y);
}

}  // namespace rq
