#pragma once
// Shared by the hand_shots*.cpp files: small helpers for movement, aiming,
// animation and drawing.
#include <algorithm>
#include <cstdlib>
#include <string>

#include "requiem/collision.h"
#include "requiem/game_tables.h"
#include "requiem/hand_shots.h"
#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"
#include "requiem/weapons.h"

namespace rq::shots {

inline constexpr int kWhite = 0x8000 | 0x15F;  // the palette that is white all over

// Each file's behaviours: true if the shot's kind was one of its own.
bool step_thrown(HandShot& s, HandShots& all, HandContext& c);
bool step_move(HandShot& s, HandShots& all, HandContext& c);
bool step_dawn(HandShot& s, HandShots& all, HandContext& c);
bool step_rod(HandShot& s, HandShots& all, HandContext& c);
// What using an item makes (false: nothing).
bool start_thrown(int item, int hand, HandShots& all, HandContext& c);
bool start_move(int item, int hand, HandShots& all, HandContext& c);
bool start_rod(int item, int hand, HandShots& all, HandContext& c);
// Each frame of a swing with a data weapon.
struct SwingFrame { int item, hand, file, record, param, variant, pose; bool first_of_pose, started; };
void swing_effects(const SwingFrame& w, HandShots& all, HandContext& c);

inline int rnd(HandContext& c, int n) { return n > 0 ? ((c.random() << 8) | c.random()) % n : 0; }
inline fx rnd_fx(HandContext& c, fx n) { return n > 0 ? fx(((int64_t(c.random()) << 8 | c.random()) * n) >> 16) : 0; }
inline int dir(const HandShot& s) { return s.left ? -1 : 1; }
inline int px(const HandShot& s) { return fx_floor(s.x); }
inline int py(const HandShot& s) { return fx_floor(s.y); }
inline uint32_t tile(const HandContext& c, int x, int y) { return classify(*c.room, x, y).effects; }
inline bool solid(const HandContext& c, int x, int y) { return tile(c, x, y) & fx_bits::SOLID; }
inline bool wall(const HandContext& c, int x, int y) { return tile(c, x, y) & fx_bits::SIDE; }
inline void box(HandShot& s, int w, int h, int x = 0, int y = 0) { s.bw = w; s.bh = h; s.bx = x; s.by = y; }
inline void no_box(HandShot& s) { s.bw = s.bh = 0; }
inline void move(HandShot& s) { s.x += s.vx; s.y += s.vy; }
// Speed along an angle (4096 a turn, 0 right, 0x400 up); `speed` in px.
inline void aim(HandShot& s, int angle, fx speed) {
  s.vx = fx(int64_t(icos(angle)) * speed >> 12);
  s.vy = -fx(int64_t(isin(angle)) * speed >> 12);
}
inline bool off_screen(const HandShot& s, const HandContext& c, int margin_x = 32, int above = 16, int below = 16) {
  const int x = px(s) - c.cam_x, y = py(s) - c.cam_y;
  return x < -margin_x || x > c.view_w + margin_x || y < -above || y > 240 + below;
}
inline int angle_to(const HandShot& s, int x, int y) { return iatan2(-(y - py(s)), x - px(s)); }
// `from` turned towards `to` by at most `limit`, the short way round.
inline int turn_to(int from, int to, int limit) {
  const int d = ((to - from + 0x800) & 0xFFF) - 0x800;
  return (from + std::clamp(d, -limit, limit)) & 0xFFF;
}
inline const HandTarget* target_of(const HandShot& s, const HandContext& c) {
  if (s.target)
    for (const HandTarget& t : c.targets)
      if (t.id == s.target) return &t;
  return nullptr;
}
// The way to its target, or to a spot past the screen's edge ahead of him.
inline int way_to_target(const HandShot& s, const HandContext& c) {
  if (const HandTarget* t = target_of(s, c)) return angle_to(s, t->x, t->y);
  return angle_to(s, c.cam_x + (s.left ? -32 : c.view_w + 32), c.cam_y + 112);
}

// The next pose of a list of {frames, box << 9 | picture} pairs that ends in
// 0 (round again) or 0xFFFF (stay). True on a pose's first frame.
inline bool play(HandShot& s, const GameTable<uint16_t>& list) {
  const int pairs = int(list.size() / 2);
  auto length = [&](int p) { return p < pairs ? int(list[size_t(p) * 2]) : 0xFFFF; };
  if (!list.loaded()) {  // no numbers from the disc: ends after half a second
    if (++s.pose_t > 30) s.posed_out = true;
    return false;
  }
  if (s.posed_out) return false;
  bool fresh = false;
  if (s.pose_t == 0) {
    s.pose_t = length(s.pose);
    fresh = true;
  } else if (--s.pose_t == 0) {
    ++s.pose;
    if (length(s.pose) == 0) s.pose = int(list[size_t(s.pose) * 2 + 1]);
    if (length(s.pose) == 0xFFFF) { --s.pose; s.posed_out = true; return false; }
    s.pose_t = length(s.pose);
    fresh = true;
  }
  s.frame = int(list[size_t(s.pose) * 2 + 1]) & 0x1FF;
  return fresh;
}
inline int pose_box(const HandShot& s, const GameTable<uint16_t>& list) {
  const size_t i = size_t(s.pose) * 2 + 1;
  return i < list.size() ? int(list[i]) >> 9 : 0;
}

// The box a list's pose names, from the file's own list of {x, y, w, h}.
inline void boxed(HandShot& s, int n, const GameTable<int8_t>& boxes, bool reversed = false) {
  const size_t at = size_t(n) * 4;
  if (at + 3 >= boxes.size() || !boxes.loaded()) return;
  box(s, boxes[at + 2], boxes[at + 3], reversed ? -boxes[at] : boxes[at], boxes[at + 1]);
}
inline void restart(HandShot& s) { s.pose = s.pose_t = 0; s.posed_out = false; }

// --- drawing ---
// A weapon file's palette `n` (the original's numbers, 0x110 up), in the
// set the item uses.
inline int weapon_palette(const HandShot& s, const HandContext& c, int n) {
  const WeaponData::Equip* e = c.weapons ? c.weapons->equip(s.item) : nullptr;
  return e && e->weapon >= 0 ? 0x2000 + e->weapon / WeaponData::PER_FILE * 0x100 + e->clut * 0x20 + (n - 0x110) : 0;
}
inline std::string weapon_set(const HandShot& s, const HandContext& c, const char* which = "") {
  const WeaponData::Equip* e = c.weapons ? c.weapons->equip(s.item) : nullptr;
  char name[24];
  std::snprintf(name, sizeof name, "weapon%02d%s", e && e->weapon >= 0 ? e->weapon / WeaponData::PER_FILE : 0, which);
  return name;
}
struct Look {
  int palette = 0x110;
  int blend = 0, opacity = -1, rotate = 0, layer = 1;
  int scale_x = 0x100, scale_y = 0x100;
  bool white = false;
  bool reversed = false;  // stored facing the other way
  int pivot_y = 0;
  int w = 16, h = 16;
};
// The item's own picture: both of its lists (behind and in front of him).
inline void picture(HandShots& all, const HandShot& s, const HandContext& c, int frame, const Look& k,
                    const char* list = "") {
  if (frame <= 0) return;
  SpriteDraw d;
  d.palette = k.white ? kWhite : weapon_palette(s, c, k.palette);
  d.flip = s.left != k.reversed;
  d.pivot_y = k.pivot_y;
  d.blend = k.blend;
  d.opacity = k.opacity;
  d.rotate = k.rotate;
  d.scale_x = k.scale_x;
  d.scale_y = k.scale_y;
  FxPrim& p = all.fx.sprite(weapon_set(s, c, list), frame, px(s), py(s), d, k.layer);
  p.w = k.w;
  p.h = k.h;
}
// One of Alucard's shared effect pictures (they face left as stored).
inline FxPrim& shared(HandShots& all, const HandShot& s, const char* set, int frame, int palette, int blend, int layer = 1) {
  SpriteDraw d;
  d.palette = palette;
  d.flip = !s.left;
  d.blend = blend;
  d.rotate = s.turn;
  return all.fx.sprite(set, frame, px(s), py(s), d, layer);
}
// The weapon's sheet and the shared effect pages.
struct Sheet {
  std::string set;
  FxList::Page at(int u, int v, int w, int h, int palette) const { return {set.c_str(), 1, u, v, w, h, palette}; }
};
inline Sheet sheet(const HandShot& s, const HandContext& c) { return {weapon_set(s, c, "_page")}; }
inline FxList::Page page(int number, int u, int v, int w, int h, int palette) {
  return {"fxpages", number == 0x1A ? 1 : number == 0x1C ? 2 : number == 0x1E ? 3 : 4, u, v, w, h, palette};
}
// A fading copy of what was drawn last: its shade falls by `by` a frame from
// `from` until it is under `end`.
HandShot& leave_ghost(HandShots& all, HandContext& c, const HandShot& s, int from, int by, int end,
                      int blend = blend_mode::ADD);
// One of the six pictures of a small puff of smoke.
void draw_smoke(HandShots& all, int x, int y, int cell, int palette, int blend, int layer = 1);
// Small smoke, starting after `wait` frames; it rises 1 px a frame.
void puff(HandShots& all, HandContext& c, const HandShot& s, int x, int y, int wait = 0, fx rise = FX(1));
// A bright line that shrinks away: for sparks and lightning.
void spark(HandShots& all, HandContext& c, const HandShot& s, int x, int y, fx vx, fx vy, FxColour colour, int life,
           fx gravity = 0);

// Where something leaves his hand: the middle of his body, `up` px higher
// and `standing` more unless he crouches.
void at_hand(HandShot& s, const HandContext& c, int up, int standing);
// He caught it again (what comes back to him ends on touching him).
bool caught(const HandShot& s, const HandContext& c, int w, int h);
// Turned towards him by at most `limit`, then flown on at `speed`.
void home_to_him(HandShot& s, const HandContext& c, int limit, fx speed);
// Something tossed: what it ran into after moving, put right again.
enum : int { HIT_WALL = 1, HIT_CEILING = 2, HIT_FLOOR = 4 };
int toss(HandShot& s, const HandContext& c, int across, int above, int below);
// A new piece of an item's, with the item's numbers.
HandShot& piece(HandShots& all, HandContext& c, ShotKind kind, int item, int hand);
// The same from a piece that is out already: its place, way and numbers.
HandShot& child(HandShots& all, HandContext& c, const HandShot& from, ShotKind kind);

}  // namespace rq::shots
