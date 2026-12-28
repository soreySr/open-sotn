// Olrox, the host of Olrox's Quarters (lair_fight.h): the man himself, his
// long table and the way he changes when he is beaten (olrox_demon.cpp has
// what comes after). Our own implementation of how the original's boss/bo0
// behaves; every number it keeps as data is an olrox.* game table.
//
// He sits at the head of his table until Alucard walks up to him, or breaks
// his chair. Then he keeps his distance: too near and he hops back or leaps
// over, against a wall he vanishes and is behind Alucard, too far and he
// glides in. In between he works through his four spells, by a list that is
// harder once a quarter of his strength is gone: bats that gather round him
// and are thrown one by one, a rift that lets skulls out, a bolt, and three
// pillars of fire out of the floor.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <tuple>

#include "enemy_tools.h"
#include "olrox_fight.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"

namespace rq {

using namespace tools;
using olrox::on;
using olrox::raise;

namespace {

constexpr int OLROX_ID = 0x32, COLOURS = 0x209;
constexpr int NEAR_WALL = 0x38, FAR_WALL = 0x1C8;
constexpr int BATS = 9;

const GameTable<uint8_t> kSpells("olrox.spells", 16);        // eight at his best, eight when hurt
const GameTable<int16_t> kGround("olrox.ground", 8);
const GameTable<int16_t> kWalls("olrox.walls", 4);
const GameTable<int16_t> kBatsFrom("olrox.bats_from", 18);   // screen x, y a bat
const GameTable<int16_t> kPillarWaits("olrox.pillar_waits", 4);
const GameTable<uint8_t> kRise("olrox.rise", 12);
const GameTable<uint8_t> kStand("olrox.stand", 24);
const GameTable<uint8_t> kBoltPose("olrox.bolt", 28);
const GameTable<uint8_t> kGather("olrox.gather", 20);
const GameTable<uint8_t> kThrow("olrox.throw", 20);
const GameTable<uint8_t> kSummon("olrox.summon", 44);
const GameTable<uint8_t> kOpen("olrox.open_rift", 16);
const GameTable<uint8_t> kShut("olrox.shut_rift", 8);
const GameTable<uint8_t> kFold("olrox.fold", 12);
const GameTable<uint8_t> kUnfold("olrox.unfold", 12);
const GameTable<uint8_t> kHopReady("olrox.hop_ready", 16);
const GameTable<uint8_t> kHopDone("olrox.hop_done", 20);
const GameTable<uint8_t> kLeapReady("olrox.leap_ready", 16);
const GameTable<uint8_t> kLeapDone("olrox.leap_done", 16);
const GameTable<uint8_t> kFall("olrox.fall", 12);
const GameTable<uint8_t> kBat("olrox.bat", 16);
const GameTable<uint8_t> kSpark("olrox.pillar_spark", 8);
const GameTable<uint8_t> kEmber("olrox.pillar_ember", 24);
const GameTable<uint8_t> kSkullGlow("olrox.skull_glow", 12);
const GameTable<uint8_t> kSkull("olrox.skull", 8);
const GameTable<uint8_t> kRift("olrox.rift", 24);
const GameTable<int16_t> kFurniture("olrox.furniture", 24);  // half w, half h, off x, off y, hits, z a piece
const GameTable<int16_t> kMorphBeats("olrox.morph_beats", 10);
const GameTable<uint8_t> kBurstA("olrox.burst_a", 28);
const GameTable<uint8_t> kBurstB("olrox.burst_b", 18);
const GameTable<uint8_t> kBurstC("olrox.burst_c", 30);

// Pictures he holds while he moves.
enum : int { SEATED = 14, FORWARD = 25, BACKWARD = 45, KNEEL_FIRST = 48, KNEEL_LAST = 50 };

// Olrox's steps. The spells' numbers are those of the spell list.
enum : int {
  SETUP, SIT, RISE, CHOOSE, LEAP, HOP, GLIDE, BATS_OUT = 8, RIFT, BOLT, PILLARS, VANISH = 13, BEATEN, CHANGED
};
// What he tells his spells (Enemy::mail).
enum : uint32_t { THROW_BATS = 1, SHUT_RIFT = 2, LIGHT_PILLARS = 4 };

bool facing_left(const Enemy& e) { return e.flip; }  // his pictures look to the right
fx ahead(const Enemy& e, fx v) { return facing_left(e) ? -v : v; }
void face_him(Enemy& e, const EnemyContext& c) { e.flip = he_is_left(e, c); }
int his_gap(const Enemy& e, const EnemyContext& c) { return c.player_x - px(e); }

const Enemy* master(const EnemyContext& c, const Enemy& e) {
  if (!c.everyone) return nullptr;
  for (const Enemy& o : *c.everyone)
    if (!o.gone && o.tag == e.tag && o.kind == EnemyKind::Olrox) return &o;
  return nullptr;
}
int how_many(const EnemyContext& c, EnemyKind kind) {
  if (!c.everyone) return 0;
  return int(std::count_if(c.everyone->begin(), c.everyone->end(),
                           [&](const Enemy& o) { return !o.gone && o.kind == kind && o.params == 0; }));
}

void leave_shadow(Enemy& e, EnemyContext& c) {
  constexpr int kEvery = 8, kViolet = 0x217, kBehind = 2;
  if (e.timer > 1) {
    --e.timer;
  } else if (c.spawned) {
    e.timer = kEvery;
    Enemy& left = c.spawned->emplace_back(shade(e, EnemyKind::OlroxShadow, 0));
    std::tie(left.frame, left.palette, left.z) = std::tuple(e.frame, kViolet, e.z - kBehind);
    std::tie(left.blend, left.opacity) = std::tuple(int(blend_mode::ADD), 0x80);
  }
}

void start_music(EnemyContext& c) { raise(c, LairFight::AWAKE); }

void choose(Enemy& e, EnemyContext& c) {
  constexpr int kCloseBy = 36, kCrowded = 64, kFar = 176, kLeapGap = 112;
  const int gap = his_gap(e, c), away = std::abs(gap), x = px(e);
  const bool left_end = gap >= 0, right_end = gap < 0;  // he is between Olrox and the hall
  if ((x < 80 && left_end && away < 64) || (x > 432 && right_end && away <= 64)) return go(e, VANISH);
  if (away < kCloseBy) {
    face_him(e, c);
    return go(e, HOP);
  }
  if ((x < 128 && left_end && away < kLeapGap) || (x > 384 && right_end && away <= kLeapGap)) return go(e, LEAP);
  face_him(e, c);
  if (away < kCrowded || away > kFar) {
    go(e, GLIDE);
    e.backward = away < kCrowded;
    return;
  }
  const bool hurt = e.hp < e.max_hp * 3 / 4;
  go(e, kSpells.loaded() ? kSpells[size_t(e.cycle + (hurt ? 8 : 0))] : BOLT);
  e.cycle = (e.cycle + 1) & 7;
}

// He folds up into nothing and is on Alucard's other side.
void vanish(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      if (e.pose > 1) e.hitbox_state = 0;
      if (play(e, kFold)) return;
      noise(c, e, sfx::BOSS_CLONE_DISAPPEAR);
      sub(e, 1);
      return;
    case 1: {
      e.scale_y -= 0x20;
      if (e.scale_y > 0) return;
      e.scale_y = 0x100;
      e.frame = 0;
      const int off = 32 + (c.rnd() & 0x3F);
      const int x = c.player_x + (px(e) < olrox::HALL_W / 2 ? off : -off);
      e.x = fx_from_int(std::clamp(x, 0x30, 0x1D0));
      face_him(e, c);
      sub(e, 2);
      return;
    }
    default:
      if (!play(e, kUnfold)) return go(e, CHOOSE);
      if (e.pose > 4) e.hitbox_state = 3;
  }
}

void glide(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.step_s = 1;
    e.vx = ahead(e, e.backward ? -FX(2.25) : FX(2.25));
    e.frame = e.backward ? BACKWARD : FORWARD;
    e.timer = 8;
    return;
  }
  enemy_walk(e, c, kWalls);
  leave_shadow(e, c);
  const int away = gap_x(e, c);
  if (e.vx == 0 || (e.backward ? away > 96 : away < 112)) {
    face_him(e, c);
    go(e, CHOOSE);
  }
}

void land(Enemy& e, EnemyContext& c, int next_sub) {
  if (!(enemy_land(e, c, kGround) & 1)) return;
  noise(c, e, sfx::STOMP_HARD_B);
  sub(e, next_sub);
}

void hop_back(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      if (play(e, kHopReady)) return;
      e.vx = ahead(e, -FX(4));
      e.vy = -FX(3);
      e.timer = 8;
      sub(e, 1);
      e.frame = BACKWARD;
      return;
    case 1:
      leave_shadow(e, c);
      e.x = std::clamp(e.x, fx_from_int(NEAR_WALL), fx_from_int(FAR_WALL));
      return land(e, c, 2);
    default:
      if (!play(e, kHopDone)) go(e, CHOOSE);
  }
}

// Up, over Alucard's head, and down behind him. e.sub: which way, -1 left.
void leap_over(Enemy& e, EnemyContext& c) {
  const auto looks = [&] { e.frame = facing_left(e) == (e.sub < 0) ? FORWARD : BACKWARD; };
  switch (e.step_s) {
    case 0:
      if (facing_left(e) ? px(e) < 0x60 : px(e) > 0x1B0) return go(e, CHOOSE);
      if (play(e, kLeapReady)) return;
      e.vx = 0;
      e.vy = -FX(4.5);
      e.sub = he_is_left(e, c) ? -1 : 1;
      sub(e, 1);
      e.frame = FORWARD;
      return;
    case 1:
      drift(e);
      e.vy += e.vy > -FX(1.5) ? FX(0.0625) : FX(0.125);
      if (e.vy < 0) return;
      e.vx = e.sub * FX(3);
      looks();
      e.timer = 0x18;
      e.step_s = 2;
      return;
    case 2:  // he hangs there a moment
      if (--e.timer == 0) {
        e.timer = 8;
        e.step_s = 3;
      }
      return;
    case 3: {
      leave_shadow(e, c);
      drift(e);
      face_him(e, c);
      looks();
      const bool past_him = gap_x(e, c) > 0x50 && he_is_left(e, c) != (e.sub < 0);
      if (past_him || (e.sub < 0 ? px(e) < NEAR_WALL : px(e) > FAR_WALL)) e.step_s = 4;
      return;
    }
    case 4:
      if (px(e) < NEAR_WALL || px(e) > FAR_WALL) {
        e.vx = 0;
        e.x = fx_from_int(std::clamp(px(e), NEAR_WALL, FAR_WALL));
      }
      e.vy -= FX(0.125);  // he comes down slower than he would fall
      return land(e, c, 5);
    default:
      if (!play(e, kLeapDone)) go(e, CHOOSE);
  }
}

void send_bats(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      if (!play(e, kGather)) sub(e, 1);
      return;
    case 1: {
      e.mail &= ~THROW_BATS;
      const int left = c.view_right > c.view_left ? c.view_left : c.cam_x;
      const int right = c.view_right > c.view_left ? c.view_right : c.cam_x + 256;
      for (int n = 0; n < BATS; ++n) {
        Enemy b = child_of(c, e, EnemyKind::OlroxBat, "olrox_bat", n);
        const int sx = kBatsFrom[size_t(n * 2)];
        b.x = fx_from_int(sx < 0 ? left + sx : sx >= 256 ? right + sx - 256 : c.cam_x + sx);
        b.y = fx_from_int(c.cam_y + kBatsFrom[size_t(n * 2 + 1)]);
        emit(c, b);
      }
      noise(c, e, sfx::OLROX_BAT_ATTACK);
      e.step_s = 2;
      return;
    }
    case 2:
      if (c.everyone && std::any_of(c.everyone->begin(), c.everyone->end(), [&](const Enemy& b) {
            return !b.gone && b.kind == EnemyKind::OlroxBat && b.hitbox_state == 0;
          }))
        return;
      return sub(e, 3);
    default:
      if (!play(e, kThrow)) go(e, CHOOSE);
      else if (ends_pair(e, 5)) {
        noise(c, e, sfx::OLROX_ATTACK);
        e.mail |= THROW_BATS;
      }
  }
}

void open_rift(Enemy& e, EnemyContext& c) {
  constexpr int kTooMany = 4;
  switch (e.step_s) {
    case 0:
      if (e.pose == 0 && how_many(c, EnemyKind::OlroxSkull) > kTooMany) return go(e, CHOOSE);
      if (play(e, kOpen)) return;
      {
        Enemy r = shade(e, EnemyKind::OlroxRift, 0);
        r.y -= fx_from_int(0x46);
        r.z = e.z - 1;
        r.scale_x = r.scale_y = 0;
        emit(c, r);
      }
      noise(c, e, sfx::TELEPORT_BANG_B);
      e.mail &= ~SHUT_RIFT;
      e.timer = 0x60;
      sub(e, 1);
      return;
    case 1:
      if (--e.timer) return;
      e.mail |= SHUT_RIFT;
      return sub(e, 2);
    default:
      if (!play(e, kShut)) go(e, CHOOSE);
  }
}

void throw_bolt(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    const int sx = px(e) - c.cam_x;
    if (sx < 0 || sx >= std::max(256, c.view_right - c.cam_x)) return go(e, CHOOSE);
    e.step_s = 1;
  }
  if (!play(e, kBoltPose)) return go(e, CHOOSE);
  if (!ends_pair(e, 4)) return;
  noise(c, e, sfx::SCIFI_BLAST);
  Enemy b = child_of(c, e, EnemyKind::OlroxBolt, "olrox_bolt");
  b.flip = e.flip;
  emit(c, b);
}

void raise_pillars(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    if (kin(c, e, EnemyKind::OlroxPillar)) return go(e, CHOOSE);
    const int first = std::clamp(c.cam_x + 32, 80, 272);
    const int order = c.rnd() & 3;
    for (int n = 0; n < 3; ++n) {
      Enemy p = child_of(c, e, EnemyKind::OlroxPillar, "olrox_pillar", (order + n) & 3);
      p.x = fx_from_int(first + n * 0x50);
      p.y = e.y + fx_from_int(30);
      emit(c, p);
    }
    e.mail &= ~LIGHT_PILLARS;
    c.sfx(sfx::FM_THUNDER_EXPLODE);
    e.step_s = 1;
    return;
  }
  if (!play(e, kSummon)) return go(e, CHOOSE);
  if (ends_pair(e, 16)) e.mail |= LIGHT_PILLARS;
}

// Beaten: down on his knees (first back from a wall, that there is room for
// what comes), and he changes.
void beaten(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.vx = 0;
      if (!(enemy_land(e, c, kGround) & 1)) return;
      raise(c, LairFight::WRECK);
      return sub(e, px(e) < 0x60 || px(e) > 0x1A0 ? 1 : 3);
    case 1:
      if (play(e, kFold)) return;
      e.scale_y -= 0x20;
      if (e.scale_y > 0) return;
      e.scale_y = 0x100;
      e.x += fx_from_int(px(e) < 0x60 ? 0x60 : -0x60);
      return sub(e, 2);
    case 2:
      if (!play(e, kUnfold)) sub(e, 3);
      return;
    case 3:
      raise(c, LairFight::LULL);
      if (play(e, kFall)) return;
      {
        Enemy m = shade(e, EnemyKind::OlroxMorph, 0);
        m.y = fx_from_int(olrox::FLOOR);
        m.flip = !e.flip;
        m.frame = 0;
        m.z = 0xE0;
        emit(c, m);
      }
      e.timer = 0xA0;
      e.step_s = 4;
      return;
    default:
      if (--e.timer) return;
      e.frame = 0;
      go(e, CHANGED);
  }
}

void fit_box(Enemy& e) {
  const auto box = [&](int back, int y, int w, int h) { e.off_back = back; e.off_y = y; e.half_w = w; e.half_h = h; };
  if (e.frame == BACKWARD || e.frame == BACKWARD + 1) box(0, 1, 4, 0x12);
  else if (e.frame >= KNEEL_FIRST && e.frame <= KNEEL_LAST) box(0, 0xA, 4, 0xD);
  else box(1, 1, 5, 0x1C);
}

void update_olrox(Enemy& e, EnemyContext& c) {
  if (e.defeated && e.step < BEATEN) {
    e.hitbox_state = 0;
    e.scale_y = 0x100;
    go(e, BEATEN);
  }
  switch (e.step) {
    case SETUP:
      dress(e, c, OLROX_ID, 6);
      e.frame = SEATED;
      e.hitbox_state = 0;
      e.step = SIT;
      break;
    case SIT:
      if (gap_x(e, c) < 0x60 && c.player_grounded) go(e, RISE);
      [[fallthrough]];
    case RISE:
      if (on(c, LairFight::SEAT)) {
        start_music(c);
        go(e, VANISH);
        e.hitbox_state = 3;
      } else if (e.step == RISE) {
        if (e.step_s == 0) {
          if (!play(e, kRise)) sub(e, 1);
        } else if (!play(e, kStand)) {
          start_music(c);
          e.hitbox_state = 3;
          go(e, CHOOSE);
        }
      }
      break;
    case CHOOSE: choose(e, c); break;
    case LEAP: leap_over(e, c); break;
    case HOP: hop_back(e, c); break;
    case GLIDE: glide(e, c); break;
    case BATS_OUT: send_bats(e, c); break;
    case RIFT: open_rift(e, c); break;
    case BOLT: throw_bolt(e, c); break;
    case PILLARS: raise_pillars(e, c); break;
    case VANISH: vanish(e, c); break;
    case BEATEN: beaten(e, c); break;
    default: break;
  }
  fit_box(e);
}

// ---- His spells ----

int turn_by(int from, int to, int most) {  // 0x1000 a full turn
  const int off = ((to - from) & 0xFFF) - ((to - from) & 0x800 ? 0x1000 : 0);
  return (from + std::clamp(off, -most, most)) & 0xFFF;
}

// A bat of his: it spirals in from the edge of the screen, a shape in the
// air, and is a bat once it reaches him; then it flutters round him until it
// is thrown.
void update_bat(Enemy& e, EnemyContext& c) {
  const Enemy* host = master(c, e);
  if (e.defeated || !host || host->defeated) {
    emit(c, make_explosion(px(e), py(e), 2, e.z));
    noise(c, e, sfx::BAT_SCREECH);
    e.gone = true;
    return;
  }
  switch (e.step) {
    case SETUP:
      e.anim_set = olrox::OLROX_SET;
      e.palette = 0x219;
      e.hitbox_state = 0;
      e.off_back = e.off_y = 1;
      e.z = host->z + 2;
      e.pose = (c.rnd() & 3) * 2 % 6;
      e.timer = (e.params + 1) * 14;
      e.sub = c.rnd() & 3;  // how much bigger it is far off
      e.step = 1;
      break;
    case 1: {
      play(e, kBat);
      const int hx = px(*host), hy = py(*host) - 32;
      const int dx = px(e) - hx, dy = hy - py(e);
      const int around = iatan2(dy, dx) + (facing_left(*host) ? 0x10 : -0x10);
      const int out = int(isqrt(int64_t(dx) * dx + int64_t(dy) * dy)) - 2;
      const int was = px(e);
      e.x = fx_from_int(hx + out * icos(around) / 4096);
      e.y = fx_from_int(hy - out * isin(around) / 4096);
      e.scale_x = e.scale_y = std::min(0x300, 0x100 + out * e.sub);
      e.flip = px(e) <= was;
      if (out >= 8) break;
      e.spin = c.rnd() << 4;
      e.palette = COLOURS;
      e.hitbox_state = 3;
      e.scale_x = e.scale_y = 0x100;
      e.step = 2;
      break;
    }
    case 2: {
      play(e, kBat);
      drift(e);
      e.flip = e.vx > 0;
      e.z = host->z + (e.flip ? 2 : -2);
      e.spin = turn_by(e.spin, iatan2(py(*host) - py(e), px(*host) - px(e)), 0x20);
      e.vx = icos(e.spin) * 16;
      e.vy = isin(e.spin) * 16;
      if ((host->mail & THROW_BATS) && --e.timer <= 0) {
        const int at_him = iatan2(c.player_y - py(e), c.player_x - px(e));
        e.vx = icos(at_him) * 32;
        e.vy = isin(at_him) * 32;
        e.step = 3;
      }
      break;
    }
    default:
      play(e, kBat);
      drift(e);
      e.flip = e.vx <= 0;
      if (std::abs(px(e) - c.cam_x) > 0x200 || std::abs(py(e) - c.cam_y) > 0x200) e.gone = true;
  }
}

void update_rift(Enemy& e, EnemyContext& c) {
  constexpr int kMostSkulls = 8;
  const Enemy* host = master(c, e);
  if (!host || host->defeated) e.step = 3;
  play(e, kRift);
  switch (e.step) {
    case SETUP: e.step = 1; [[fallthrough]];
    case 1:
      e.scale_x = e.scale_y = e.scale_x + 8;
      if (e.scale_x >= 0x100) e.step = 2;
      break;
    case 2:
      if (c.timer % 12 == 0 && how_many(c, EnemyKind::OlroxSkull) < kMostSkulls) {
        Enemy s = child_of(c, e, EnemyKind::OlroxSkull, "olrox_skull");
        s.anim_set = olrox::OLROX_SET;
        s.palette = COLOURS;
        s.opacity = 0;
        s.hitbox_state = 0;
        s.off_y = -1;
        s.spin = (c.rnd() & 0x3F) * 16 + 0x200;
        emit(c, s);
        noise(c, e, sfx::SMALL_FLAME_IGNITE);
      }
      e.palette = ALONE | (c.timer % 5 ? 0x213 : 0x215);
      if (host->mail & SHUT_RIFT) e.step = 3;
      break;
    default:
      e.scale_x = e.scale_y = std::max(0, e.scale_x - 8);
      if (e.scale_x == 0) e.gone = true;
  }
}

// A skull that drifts after Alucard; its glow (drawn with it) plays on by
// itself (e.aux_state, e.crawl, e.turn: that animation).
void update_skull(Enemy& e, EnemyContext& c) {
  if (e.defeated || on(c, LairFight::LULL) || on(c, LairFight::DYING)) {
    noise(c, e, sfx::EXPLODE_B);
    emit(c, olrox::light_burst(px(e), py(e), 2, e.z));
    e.gone = true;
    return;
  }
  if (e.opacity < 0x80) e.opacity += 4;
  else e.hitbox_state = 3;
  play(e, kSkull);
  play_pairs(e.aux_state, e.crawl, e.turn, kSkullGlow);
  drift(e);
  const int at_him = iatan2(py(e) - (c.player_y - 32), c.player_x - px(e));
  e.spin = turn_by(e.spin, at_him, 8);
  e.vx = icos(e.spin) * 16;
  e.vy = -isin(e.spin) * 16;
  e.flip = e.vx > 0;
}

// A bolt that lengthens and gathers speed: e.sub px long.
void update_bolt(Enemy& e, EnemyContext& c) {
  if (e.step == SETUP) {
    e.step = 1;
    e.x -= ahead(e, fx_from_int(0x1C));
    e.y -= fx_from_int(12);
    e.vx = ahead(e, FX(0.5));
    e.sub = 0x30;
    e.half_w = 0;
    e.half_h = 5;
    e.anim_set = 0;
    noise(c, e, sfx::SCIFI_BLAST);
    return;
  }
  drift(e);
  e.vx += ahead(e, FX(0.125));
  e.sub += 5;
  e.half_w = e.sub / 4;
  e.off_back = e.sub - e.half_w - 4;
  if (std::abs(px(e) - c.cam_x) > 0x280) e.gone = true;
}

// A pillar of fire: a spark on the floor, then the air above it splits, then
// seven rings climb out one after another with the fire between them
// (e.path: how high each is).
void update_pillar(Enemy& e, EnemyContext& c) {
  constexpr int kHighest = 0x280, kSplit = 24;
  const Enemy* host = master(c, e);
  const bool waiting = e.step < 4;
  if (waiting && on(c, LairFight::LULL)) { e.gone = true; return; }
  if (e.step && waiting && e.scale_y < 0x100) e.scale_y += 0x10;
  switch (e.step) {
    case SETUP:
      e.anim_set = olrox::OLROX_SET;
      e.palette = COLOURS;
      e.z += 12;
      e.half_w = 16;
      e.half_h = 0;
      e.scale_y = 0;
      e.timer = kPillarWaits[size_t(e.params)];
      e.step = 1;
      break;
    case 1:
      if (play(e, kSpark)) break;
      e.step = 2;
      e.pose = c.rnd() & 7;
      e.pose_timer = 0;
      break;
    case 2:
      play(e, kEmber);
      if (host && (host->mail & LIGHT_PILLARS) && --e.timer < 0) {
        e.step = 3;
        e.sub = 0;
      }
      break;
    case 3:  // the split: e.sub frames of 24, two px a side narrower and higher
      if (++e.sub < kSplit) break;
      c.sfx(sfx::BO0_UNK_7CA);
      for (int n = 0; n < olrox::RINGS; ++n) e.path.push_back(-0x20 * n);
      e.step = 4;
      break;
    default: {
      play(e, kEmber);
      for (int n = 0; n < olrox::RINGS; ++n) e.path[size_t(n)] = std::min(kHighest, e.path[size_t(n)] + 8 - n);
      // It burns from the second ring down to the sixth, or to the floor
      // until that is out.
      const int top = e.path[1], foot = e.path[5], last = e.path[6];
      if (top > 0) {
        int tall = foot > 0 ? top - foot + std::max(0, last > 0 ? (foot - last) / 2 : 0) : top;
        e.half_h = std::min(0xFF, tall / 2);
        e.off_y = e.half_h - top;
      }
      if (last > 0) e.scale_x = std::max(0, e.scale_x - 2);
      if (last > 0x200) e.gone = true;
    }
  }
}

void update_burst(Enemy& e, EnemyContext& c) {
  (void)c;
  const int kind = e.params & 0xF;
  drift(e);
  if (kind < 2) e.vy = -FX(1);
  const uint8_t* show = kind == 0 ? kBurstA.data() : kind == 1 ? kBurstB.data() : kBurstC.data();
  if (e.step == 0) {
    const bool plays = play(e, show);
    if (kind == 2 && e.pose >= 5) {
      if (e.opacity < 0) e.opacity = 0x80;
      e.opacity = std::max(0, e.opacity - 4);
    }
    if (plays) return;
    if (kind != 1) { e.gone = true; return; }
    e.step = 1;
    e.opacity = 0x80;
    return;
  }
  e.scale_x = e.scale_y = e.scale_y + 4;
  e.opacity -= 0x10;
  if (e.opacity <= 0) e.gone = true;
}

// ---- His hall ----

// What stands on and about the table. Whole it is one of four (params & 0xFF:
// his chair, the table, a candlestick on it, a tall one); struck, it leaves
// pieces, 5 to 13, that fall each in its way.
enum : int { SEAT = 1, TABLE, CANDLE, TALL_CANDLE, TABLE_END, SHARD_A, SHARD_B, CANDLE_TOP, CANDLE_FOOT, SEAT_DOWN,
             TALL_TOP, TALL_MIDDLE, TALL_FOOT };

Enemy furniture(const Enemy& from, int what, int dx, int dy) {
  Enemy p = shade(from, EnemyKind::OlroxFurniture, what);
  p.x += fx_from_int(dx);
  p.y += fx_from_int(dy);
  p.anim_set = olrox::OLROX_SET;
  p.palette = COLOURS;
  p.frame = what;
  p.flags = 0;
  return p;
}

void break_up(Enemy& e, EnemyContext& c) {
  const fx away = he_is_left(e, c) ? FX(1) : -FX(1);
  switch (e.params & 0xFF) {
    case SEAT: {
      raise(c, LairFight::SEAT);
      Enemy s = furniture(e, SEAT_DOWN, 0, 0);
      s.vx = away;
      emit(c, s);
      break;
    }
    case TABLE:
      for (int n = 0; n < 4; ++n) {
        Enemy p = furniture(e, n < 3 ? TABLE_END + n : TABLE_END, 48 - 30 * n, 0);
        if (n == 3) p.flip = true;
        emit(c, p);
        emit(c, make_explosion(px(p), py(p), 0x13, e.z));
      }
      // What stood on it goes too.
      if (c.everyone)
        for (Enemy& o : *c.everyone)
          if (o.kind == EnemyKind::OlroxFurniture && o.params == CANDLE && !o.gone && std::abs(o.x - e.x) < fx_from_int(64)) o.defeated = true;
      break;
    case CANDLE: {
      emit(c, furniture(e, CANDLE_TOP, 0, 0));
      Enemy foot = furniture(e, CANDLE_FOOT, 0, 8);
      foot.vx = away / 2;
      foot.vy = -FX(1);
      emit(c, foot);
      noise(c, e, sfx::SMALL_FLAME_IGNITE);
      break;
    }
    default:
      for (int n = 0; n < 3; ++n) emit(c, furniture(e, TALL_TOP + n, 0, 28 * n - 28));
      noise(c, e, sfx::CANDLE_HIT_WHOOSH_B);
  }
  e.gone = true;
}

struct Fall { int weight, turn, foot, z; bool bursts; };
constexpr Fall kFalls[] = {
    // by piece, from TABLE_END: how fast it falls, turns, where it stops
    {0, 0, 0, 0x6A, false},
    {FX(0.0625), 0, 8, 0x6A, false},
    {FX(0.0625), 0, 8, 0x6A, false},
    {FX(0.09375), -16, 4, 0x6C, true},
    {FX(0.125), 0x80, 0, 0x6C, true},
    {FX(0.0625), 0, 10, 0x6A, false},
    {FX(0.09375), -8, 6, 0x6B, true},
    {FX(0.09375), 40, 6, 0x6B, true},
    {0, 0, 0, 0x6A, false},
};

void update_furniture(Enemy& e, EnemyContext& c) {
  const int what = e.params & 0xFF;
  if (what <= TALL_CANDLE) {
    if (e.step == SETUP) {
      e.step = 1;
      e.anim_set = olrox::OLROX_SET;
      e.palette = COLOURS;
      e.frame = what;
      e.flip = (e.params & 0x100) != 0;
      e.hitbox_state = 2;
      const auto at = [&](int n) { return int(kFurniture[size_t((what - 1) * 6 + n)]); };
      e.half_w = at(0);
      e.half_h = at(1);
      e.off_back = at(2);
      e.off_y = at(3);
      e.hp = e.max_hp = std::max(1, at(4));
      e.z = at(5);
    }
    if (e.defeated || on(c, LairFight::WRECK)) break_up(e, c);
    return;
  }
  const Fall& f = kFalls[what - TABLE_END];
  e.z = f.z;
  if (e.step == 2 || !f.weight) return;
  e.rotate += f.turn;
  drift(e);
  e.vy += f.weight;
  if (!solid(ground(c, px(e), py(e) + f.foot))) return;
  e.step = 2;
  if (!f.bursts) return;
  emit(c, make_explosion(px(e), py(e), 0, e.z));
  e.gone = true;
}

// The two stone doors: they slide in from beyond the hall's ends once he is
// well inside, and back out when the demon is gone.
void update_gate(Enemy& e, EnemyContext& c) {
  constexpr int kIn = 0x1E8, kOut = 0x218;
  const bool right = e.params & 1;
  const std::string side = right ? "1" : "0";
  const auto swap = [&](const char* n) { if (c.tile_swaps) c.tile_swaps->push_back(n + side); };
  const auto place = [&](fx in_from_right) { e.x = right ? in_from_right : fx_from_int(olrox::HALL_W) - in_from_right; };
  enum : int { AWAY = 1, CLOSING, SHUT, OPENING };
  const auto grind = [&] { if (c.timer % 16 == 0) noise(c, e, sfx::STONE_MOVE_B); };
  switch (e.step) {
    case SETUP:
      e.anim_set = OVL | 2;
      e.palette = 0;
      e.frame = 0xE;
      e.z = 0x69;
      e.aux_x = fx_from_int(kOut);
      place(e.aux_x);
      swap("olrox_open_");
      e.step = AWAY;
      break;
    case AWAY:
      if (c.player_x >= kIn) break;
      raise(c, LairFight::SHUT);
      noise(c, e, sfx::STONE_MOVE_B);
      e.step = CLOSING;
      break;
    case CLOSING:
      grind();
      e.aux_x -= FX(0.5);
      if (e.aux_x <= fx_from_int(kIn)) {
        e.aux_x = fx_from_int(kIn);
        swap("olrox_shut_");
        e.step = SHUT;
      }
      place(e.aux_x);
      break;
    case SHUT:
      if (!on(c, LairFight::PRIZE)) break;
      swap("olrox_open_");
      e.step = OPENING;
      break;
    default:
      e.aux_x += FX(0.5);
      place(e.aux_x);
      if (e.aux_x > fx_from_int(kOut)) e.gone = true;
  }
}

// ---- The change ----

// His picture and the demon's, each cut into pieces hung on the same points,
// one fading as the other comes (render_olrox_fight.cpp). e.alpha: how many
// of the 128 frames have gone, e.sub what is left of the light; the
// whole breathes in and out by e.spin steps, holding still meanwhile.
void update_morph(Enemy& e, EnemyContext& c) {
  constexpr int kLinger = 0x20;
  switch (e.step) {
    case SETUP:
      c.sfx(sfx::OLROX_MONSTER_PAIN);
      e.sub = olrox::MORPH_FRAMES;
      e.timer = kMorphBeats[0];
      e.step = 1;
      break;
    case 1: {
      if (c.timer % 8 == 0) c.sfx(sfx::OLROX_TRANSFORM);
      const bool breathing = e.pose & 1;
      if (!breathing) {
        if (e.alpha < olrox::MORPH_FRAMES) ++e.alpha;
        if (--e.sub < -0x10) {
          e.step = 2;
          e.timer = kLinger;
          break;
        }
      } else if (e.timer % 8 == 0) {
        e.spin += e.timer > kMorphBeats[size_t(e.pose)] / 2 ? 1 : -1;
      }
      if (--e.timer > 0) break;
      if (breathing) e.spin = 0;
      e.pose = std::min(e.pose + 1, 8);
      e.timer = kMorphBeats[size_t(e.pose)];
      break;
    }
    default: {
      if (--e.timer) break;
      if (c.lair) c.lair->flags &= ~uint32_t(LairFight::LULL);
      Enemy d = child_of(c, e, EnemyKind::OlroxDemon, "olrox_demon");
      d.flip = e.flip;
      d.y = fx_from_int(0x1CC);
      emit(c, d);
      e.gone = true;
    }
  }
}

}  // namespace

Enemy olrox::light_burst(int x, int y, int params, int z) {
  struct Look { int set, palette, blend; };
  constexpr Look kLooks[3] = {{10, 0x226, 0}, {11, 0x229, blend_mode::ADD}, {12, 0x22F, 0}};
  const Look& l = kLooks[params & 0xF];
  Enemy n;
  n.kind = EnemyKind::OlroxBurst;
  n.params = params;
  n.x = fx_from_int(x);
  n.y = fx_from_int(y);
  n.z = z;
  n.anim_set = OVL | l.set;
  n.palette = params & 0x10 ? ALONE | 0x19F : l.palette;
  n.blend = params & 0x10 ? blend_mode::HALF : l.blend;
  n.flip = params & 0x10;
  n.hitbox_state = n.half_w = n.half_h = 0;
  n.flags = 0;
  return n;
}

bool olrox_gate_box(const Enemy& e, Rect& r) {
  if (e.kind != EnemyKind::OlroxGate || e.gone || e.step < 2 || e.step == 4) return false;
  r = Rect{px(e) - 0x18, py(e) - 0x20, 0x30, 0x40};
  return true;
}

void update_olrox_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::Olrox: return update_olrox(e, c);
    case EnemyKind::OlroxBat: return update_bat(e, c);
    case EnemyKind::OlroxRift: return update_rift(e, c);
    case EnemyKind::OlroxSkull: return update_skull(e, c);
    case EnemyKind::OlroxBolt: return update_bolt(e, c);
    case EnemyKind::OlroxPillar: return update_pillar(e, c);
    case EnemyKind::OlroxShadow:
      e.opacity -= 2;
      if (e.opacity <= 0) e.gone = true;
      return;
    case EnemyKind::OlroxBurst: return update_burst(e, c);
    case EnemyKind::OlroxFurniture: return update_furniture(e, c);
    case EnemyKind::OlroxGate: return update_gate(e, c);
    case EnemyKind::OlroxMorph: return update_morph(e, c);
    default: return update_olrox_demon(e, c);
  }
}

}  // namespace rq
