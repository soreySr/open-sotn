// The Castle Keep's own creatures (decomp: src/st/top). Our own
// implementation of the original's rules; every number it stores as data is
// a top.* game table read from the disc.
//
// - The Flea Rider (e_flea_rider.c): a bird with a flea man on its back. It
//   keeps choosing one of eight points around Alucard and wheels toward it,
//   turning a little each frame at a steady speed, its wings beating faster
//   for two beats each time it chooses. Beaten, it bursts into six pieces
//   that flutter down and falls away, smoking.
#include <algorithm>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {
namespace {

constexpr int OVL = 0x8000;

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
bool play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs) != 0; }
void emit(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }

// Angles here are 256ths of a turn, 0 straight up, turning clockwise.
int heading_to(int dx, int dy) { return ((iatan2(dy, dx) >> 4) + 0x40) & 0xFF; }
// `from` turned toward `to` by at most `most`, the short way round.
int turn_by(int from, int to, int most) {
  const int d = int(int8_t(uint8_t(to - from)));
  if (std::abs(d) <= most) return to & 0xFF;
  return (from + (d < 0 ? -most : most)) & 0xFF;
}
// A velocity along a heading at `speed` (16ths of a px... times 4096ths).
void head(Enemy& e, int heading, int speed) {
  e.vx = isin(heading << 4) * speed;
  e.vy = isin(((heading - 0x40) & 0xFF) << 4) * speed;
}

namespace flea_rider {
constexpr int ID = 0x030;
enum : int { SETUP, MOUNT, FLY, BURST, FALL, PIECE = 5 };
const GameTable<int16_t> kAround("top.flea_points", 16);  // eight points round Alucard (x, y)
const GameTable<uint8_t> kFlapFast("top.flea_fast", 12);
const GameTable<uint8_t> kFlapSlow("top.flea_slow", 12);

// e.timer: frames to its next choice; e.cycle: quick beats left; e.sub: the
// point chosen; e.spin: its heading.
void update(Enemy& e, EnemyContext& c) {
  if (e.defeated && e.step < BURST) {
    noise(c, e, sfx::FLEA_RIDER_EXPLODE);
    noise(c, e, sfx::FLEA_RIDER_DEATH);
    e.hitbox_state = 0;
    e.flags |= eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
    e.frame = 5;
    e.z -= 2;
    e.step = BURST;
  }
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(ID);
      e.anim_set = in ? in->at(0) : OVL | 3;
      e.palette = in ? in->at(3) : 0x206;
      e.off_y = -4;
      e.timer = 1;
      e.step = FLY;
      [[fallthrough]];
    }
    case FLY: {
      e.x += e.vx;
      e.y += e.vy;
      if (e.cycle) {
        if (!play(e, kFlapFast.data()) && --e.cycle == 0) e.pose = e.pose_timer = 0;
      } else {
        play(e, kFlapSlow.data());
      }
      if (e.pose == 2 && e.pose_timer == 0) noise(c, e, sfx::WING_FLAP_A);
      e.flip = px(e) <= c.player_x;
      if (--e.timer == 0) {
        e.cycle = 2;
        e.pose = e.pose_timer = 0;
        e.sub = c.rnd() & 7;
        e.timer = 0x80;
      }
      const int tx = c.player_x + kAround[size_t(e.sub * 2)], ty = c.player_y + kAround[size_t(e.sub * 2 + 1)];
      e.spin = turn_by(e.spin, heading_to(tx - px(e), ty - py(e)), 2);
      head(e, e.spin, 0x20);
      break;
    }
    case BURST:
      for (int k = 0; k < 6; ++k) {
        Enemy p;
        p.kind = EnemyKind::FleaRiderPiece;
        p.anim_set = e.anim_set;
        p.palette = e.palette;
        p.z = e.z;
        p.x = e.x + fx_from_int((c.rnd() & 0x3F) - 32);
        p.y = e.y + fx_from_int((c.rnd() & 0x3F) - 32);
        p.hitbox_state = 0;
        p.half_w = p.half_h = 0;
        p.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
        emit(c, p);
      }
      e.timer = 0;
      e.step = FALL;
      [[fallthrough]];
    case FALL:
      e.x += e.vx;
      e.y += e.vy;
      e.vy += FX(0.125);
      if (e.timer++ > 8) {  // a puff of smoke now and then
        emit(c, make_explosion(px(e), py(e), 1, e.z));
        e.timer = 0;
      }
      break;
    default:
      break;
  }
}

// A piece of a beaten one: it is thrown up, then flutters down, swaying.
void update_piece(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.frame = 6;
    e.rotate = (c.rnd() & 7) << 8;
    e.vy = -FX(1.5);
    const bool left = c.rnd() & 1;
    e.vx = left ? -FX(0.8125) : FX(0.8125);
    e.spin = left ? 0xD00 : -0xD00;
    e.step = 1;
  }
  e.x += e.vx;
  e.y += e.vy;
  if (e.vy < FX(1.5)) e.vy += FX(3.0 / 64);
  e.vx += e.spin;
  if (e.vx < -FX(0.8125) || e.vx > FX(0.8125)) e.spin = -e.spin;
}
}  // namespace flea_rider

}  // namespace

bool is_keep_enemy(EnemyKind k) { return k == EnemyKind::FleaRider; }

void update_keep_entity(Enemy& e, EnemyContext& c) {
  if (e.kind == EnemyKind::FleaRider) flea_rider::update(e, c);
  else if (e.kind == EnemyKind::FleaRiderPiece) flea_rider::update_piece(e, c);
}

}  // namespace rq
