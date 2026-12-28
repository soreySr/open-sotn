#pragma once
// Small helpers the areas' enemy files share (mine_enemies.cpp,
// catacombs_enemies.cpp).
#include <algorithm>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/room.h"
#include "requiem/trig.h"

namespace rq::tools {

inline constexpr int OVL = 0x8000;
inline constexpr int ALONE = 0x8000;       // on a palette: use it by itself

inline int px(const Enemy& e) { return fx_floor(e.x); }
inline int py(const Enemy& e) { return fx_floor(e.y); }
inline int play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs); }
inline void go(Enemy& e, int step) { e.step = step; e.step_s = 0; e.pose = e.pose_timer = 0; }
inline void sub(Enemy& e, int s) { e.step_s = s; e.pose = e.pose_timer = 0; }
inline void drift(Enemy& e) { e.x += e.vx; e.y += e.vy; }
inline void ease(fx& v, int part) { v -= v / part; }
inline void emit(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
inline void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }
inline int gap_x(const Enemy& e, const EnemyContext& c) { return std::abs(px(e) - c.player_x); }
inline int gap_y(const Enemy& e, const EnemyContext& c) { return std::abs(py(e) - c.player_y); }
inline bool he_is_left(const Enemy& e, const EnemyContext& c) { return px(e) > c.player_x; }
// The pair just begun is number `n` (counting from 1) and is on its last frame.
inline bool ends_pair(const Enemy& e, int n) { return e.pose == n && e.pose_timer == 0; }
inline Collider ground(const EnemyContext& c, int x, int y) {
  if (!c.room || x < 0 || y < 0 || x >= c.room->pixel_width() || y >= c.room->pixel_height()) return Collider{};
  return classify(*c.room, x, y);
}
inline bool solid(const Collider& k) { return (k.effects & fx_bits::SOLID) != 0; }

// Walls ahead along chained sensors (the original's UnkCollisionFunc): 2 on
// one, else 0.
inline int wall_ahead(const Enemy& e, const EnemyContext& c, const int16_t* s, int count) {
  if (e.vx == 0) return 0;
  int x = px(e), y = py(e);
  for (int i = 0; i < count; ++i) {
    x += e.vx < 0 ? s[i * 2] : -s[i * 2];
    y += s[i * 2 + 1];
    const Collider k = ground(c, x, y);
    if ((k.effects & fx_bits::SIDE) && (i || !(k.effects & fx_bits::FLOOR_SLOPE))) return 2;
  }
  return 0;
}
// And pushed back out of one (CheckFieldCollision).
inline void out_of_wall(Enemy& e, const EnemyContext& c, const int16_t* s, int count) {
  if (e.vx == 0) return;
  int x = px(e), y = py(e);
  for (int i = 0; i < count; ++i) {
    x += e.vx < 0 ? s[i * 2] : -s[i * 2];
    y += s[i * 2 + 1];
    const Collider k = ground(c, x, y);
    if ((k.effects & fx_bits::SIDE) && (i || !(k.effects & fx_bits::FLOOR_SLOPE))) {
      e.x += fx_from_int(e.vx < 0 ? k.right : k.left);
      return;
    }
  }
}

inline void dress(Enemy& e, const EnemyContext& c, int id, int set) {
  const auto* in = c.init_for(id);
  e.anim_set = in ? in->at(0) : OVL | set;
  e.palette = in ? in->at(3) : 0;
  e.frame = in ? in->at(1) : 0;
}
inline void blast(EnemyContext& c, const Enemy& e, int dy, int size) {
  emit(c, make_explosion(px(e), py(e) + dy, size, e.z));
}
inline Enemy* kin(EnemyContext& c, const Enemy& e, EnemyKind kind, int params = -1) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == kind && o.tag == e.tag && (params < 0 || o.params == params)) return &o;
  return nullptr;
}
// Something for show at `from`'s place: it neither hurts nor can be struck.
inline Enemy shade(const Enemy& from, EnemyKind kind, int params) {
  Enemy n;
  n.kind = kind;
  n.params = params;
  n.x = from.x;
  n.y = from.y;
  n.flip = from.flip;
  n.z = from.z;
  n.tag = from.tag;
  n.anim_set = from.anim_set;
  n.palette = from.palette;
  n.hitbox_state = n.half_w = n.half_h = 0;
  return n;
}
// Something with an entry of its own in the enemy table.
inline Enemy child_of(const EnemyContext& c, const Enemy& from, EnemyKind kind, const char* name, int params = 0) {
  Enemy n;
  if (c.defs)
    if (const auto d = c.defs->find(name); d != c.defs->end()) n = make_enemy(d->second, 0, 0);
  n.kind = kind;
  n.params = params;
  n.x = from.x;
  n.y = from.y;
  n.z = from.z;
  n.tag = from.tag;
  n.anim_set = from.anim_set;  // until it dresses itself: no picture, not a stand-in
  return n;
}

}  // namespace rq::tools
