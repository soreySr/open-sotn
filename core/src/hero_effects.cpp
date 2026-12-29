// What flies off Alucard; see hero_effects.h.
#include "requiem/hero_effects.h"

#include <algorithm>
#include <cstdlib>

#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/status.h"
#include "requiem/trig.h"

namespace rq {
namespace {

// The makers: what (the original's entity number), how many in all, how many
// at once (its low six bits), frames between, where from, frames before.
struct MakerRow { int what, amount, at_once, pause, from; int delay; };
const GameTable<uint8_t> kMakers("hero.effect_makers", 120 * 6);
enum What { SMOKE = 2, DOTS = 5, FIRE = 16, DARKNESS = 54, THUNDER = 30, STONE_SHELL = 32, FROST = 33, SMASH = 35, WORDS = 37, GHOST = 46, HOLINESS = 47 };
enum From { HERE = 1, WITH_HIM = 2, WHILE_WALKING = 4, WHILE_STRUCK = 7 };

MakerRow row_of(int row) {
  const uint8_t* r = kMakers + size_t(row) * 6;
  return {r[0], r[1], r[2] & 0x3F, r[3], r[4] >> 4, r[5]};
}

// Smoke, by its place in the run: how far to the side, how fast it rises, how
// large it is; and the order his wall sensors are tried in (all, the low ones).
const GameTable<int16_t> kSmokeAside("hero.smoke_aside", 6);
const GameTable<int32_t> kSmokeRise("hero.smoke_rise", 6);
const GameTable<int16_t> kSmokeSize("hero.smoke_size", 6);
const GameTable<uint8_t> kWallOrder("hero.smoke_walls", 14);
const GameTable<uint8_t> kLowWallOrder("hero.smoke_low_walls", 10);
constexpr int SMOKE_FRAMES = 24, DARK_FRAMES = 13, KICKED_FRAMES = 12, KICKED_FIRST = 9;

// Dots: 16 bytes a kind. How many, their colour, width, height, how far in
// front of him, how they are mixed in, how they move.
const GameTable<uint8_t> kDots("hero.dots", 15 * 16);
enum { DOT_COUNT, DOT_RED, DOT_GREEN, DOT_BLUE, DOT_WIDE, DOT_HIGH, DOT_AHEAD, DOT_MIX = 8, DOT_MOVES = 10, DOT_ROW = 16 };
enum Moves { FLY_OUT = 0, FALL = 1, SKITTER = 2, RISE = 3, GUSH = 4, KICKED = 8, FALL_TOO = 9, SPOUT = 12, BUBBLE = 13 };

// The flames' pictures: how long, which; up to 0xFFFF.
const GameTable<uint16_t> kFlamePoses("hero.flame_poses", 30);
const GameTable<uint16_t> kFlarePoses("hero.flare_poses", 26);

const GameTable<int16_t> kIcePoints("hero.ice_points", 36);
const GameTable<uint32_t> kIceShards("hero.ice_shards", 72);

// The lines of the cracks: eight dots each, by their place in a 16 px square.
const GameTable<uint8_t> kCracks("hero.stone_cracks", HeroEffects::Statue::kLines * HeroEffects::Statue::kDots);

bool is_statue(const Player& p) {
  return p.anim.anim == Anim::StoneA || p.anim.anim == Anim::StoneB || p.anim.anim == Anim::StoneCrouched;
}

constexpr int BEHIND_WATER = 25;  // from his centre to where water_depth is measured
constexpr fx QUARTER_PX = FX(0.25);

const uint16_t* poses_of(HeroEffects::Puff::Look look) {
  return look == HeroEffects::Puff::Flame ? kFlamePoses.data() : kFlarePoses.data();
}
size_t pose_count(HeroEffects::Puff::Look look) {
  return (look == HeroEffects::Puff::Flame ? kFlamePoses.size() : kFlarePoses.size()) / 2;
}

// Puts a puff on its nth picture; false past the last.
bool show_pose(HeroEffects::Puff& f, int n) {
  using Look = HeroEffects::Puff::Look;
  f.pose = n;
  if (f.look == Look::Kicked) {
    f.frame = KICKED_FIRST + n;
    f.left_of_pose = 2;
    return n < KICKED_FRAMES;
  }
  if (f.look == Look::Smoke || f.look == Look::Soot || f.look == Look::Dark) {
    f.frame = n + 1;
    f.left_of_pose = f.look == Look::Dark ? 2 : 1;
    return n < (f.look == Look::Dark ? DARK_FRAMES : SMOKE_FRAMES);
  }
  if (size_t(n) >= pose_count(f.look)) return false;
  const uint16_t* p = poses_of(f.look) + n * 2;
  if (p[0] == 0xFFFF || p[0] == 0) return false;
  f.left_of_pose = p[0];
  f.frame = p[1];
  return true;
}

// The Talisman's ghosts: thrown as he is by a blow, but at half the pace.
constexpr fx kGhostRise = FX(3), kGhostWeight = FX(5.0 / 32), kGhostBack = 0x1AAAA;
constexpr int GHOST_SWAY = 4, GHOST_WIDEST = 0x60, GHOST_WAVE = 0x100, GHOST_STRIP = 0x600;

// In the armor, as mist, inside a spell's light or between two shapes there
// is nothing of him to throw.
bool leaves_ghosts(const Player& p) {
  if (p.armored() || p.vanished) return false;
  switch (p.state) {
    case PlayerState::Mist: case PlayerState::UnmorphMist: case PlayerState::UnmorphBat: case PlayerState::UnmorphWolf: return false;
    case PlayerState::Bat: return p.sub != sub::BAT_ENTER;
    case PlayerState::Wolf: return p.sub != sub::WOLF_ENTER;
    default: return true;
  }
}

// One frame of a ghost; false once it has swayed as wide as it goes.
bool step_ghost(HeroEffects::Ghost& g) {
  if (++g.age & 1) {
    g.x += g.vx;
    g.y += g.vy;
    g.vy += kGhostWeight;
  }
  if (g.falling) {
    g.wave += GHOST_WAVE;
    g.sway += GHOST_SWAY;
  }
  g.falling = g.vy > 0;
  if (!g.red || g.falling) --g.light;
  return g.sway <= GHOST_WIDEST;
}

bool struck_now(const Player& p) { return p.state == PlayerState::Hit; }
bool on_slope(const Player& p) { return p.contact.vram & fx_bits::FLOOR_SLOPE; }

}  // namespace

int HeroEffects::roll(int n) {
  seed = seed * 1103515245u + 12345u;
  return int((seed >> 16) & 0x7FFF) % n;
}

void HeroEffects::at(int row, int kind, fx x, fx y) {
  if (!kMakers.loaded() || row < 0 || size_t(row) * 6 >= kMakers.size()) return;
  Maker m;
  m.row = row;
  m.kind = kind;
  m.wait = row_of(row).delay;
  m.x = x;
  m.y = y;
  makers.push_back(m);
}

void HeroEffects::kick_up(fx x, fx y) {
  if (!kMakers.loaded() || !kSmokeSize.loaded()) return;  // (as update: nothing would clear it away)
  const PuffLook look = enemy_puff_look(roll(4) + 1);
  Puff f;
  f.look = Puff::Kicked;
  f.x = x;
  f.y = y;
  f.vy = -look.rise;
  f.scale = look.scale;
  f.sheer = true;
  show_pose(f, 0);
  puffs.push_back(f);
}

void HeroEffects::cue(const Player& p, int row, int kind, int dx, int dy) {
  const size_t before = makers.size();
  at(row, kind, p.x + fx_from_int(dx), p.y + fx_from_int(dy));
  if (makers.size() > before) makers.back().left = p.facing_left;
}

void HeroEffects::struck(const Player& p, int element, bool strong, bool dead) {
  if (dead) {
    if (element & ELEMENT_FIRE) cue(p, maker::PYRE, 2);
    else if (element & ELEMENT_THUNDER) cue(p, maker::LIGHTNING, 1);
    else if (element & ELEMENT_ICE) cue(p, maker::ICE, 1);
    else cue(p, maker::BLOOD, 5);
    return;
  }
  if (element & (ELEMENT_CURSE | ELEMENT_POISON)) return;
  if (element & ELEMENT_FIRE) {
    if (strong) { cue(p, maker::FLARE); return; }
    cue(p, maker::BURNT, 1);
    cue(p, maker::FLAMES);
  } else if (element & ELEMENT_THUNDER) {
    cue(p, maker::LIGHTNING);
  } else if (element & ELEMENT_ICE) {
    cue(p, maker::ICE);
  } else {
    if (element & ELEMENT_HOLY) cue(p, maker::HOLY);
    if (element & ELEMENT_DARK) cue(p, maker::DARK);
    if (element & ELEMENT_CUT) cue(p, strong ? maker::CUT_DEEP : maker::CUT, 5);
  }
}

void HeroEffects::make_puff(const Player& p, const Maker& m, int step) {
  if (p.water_depth > 0) return;  // none under water
  Puff f;
  int nth = std::min(step, 5), aside = kSmokeAside[size_t(nth)];
  f.x = m.x;
  f.y = m.y;
  // Off a wall he touches: the first of his sensors there, each puff of a run
  // starting the search two further on.
  if (m.kind == 4 || m.kind == 8) {
    const GameTable<uint8_t>& order = m.kind == 4 ? kWallOrder : kLowWallOrder;
    size_t i = size_t(step) * 2;
    while (i < order.size() && !(p.wall_col[order[i] % 14].effects & fx_bits::BLOCK)) ++i;
    if (i >= order.size()) return;
    const int sensor = order[i] % 14;
    f.x = p.x + fx_from_int(sensor < 7 ? sensors::WALL_X : -sensors::WALL_X);
    f.y = p.y + fx_from_int(p.sense.wall[sensor % 7]);
    f.vy = m.kind == 4 ? -QUARTER_PX : kSmokeRise[size_t(nth)];
    f.scale = m.kind == 4 ? kSmokeSize[1] + 0x40 : kSmokeSize[size_t(nth)] + 0x20;
    show_pose(f, 0);
    puffs.push_back(f);
    return;
  }
  // Thrown about at random, up to `wide` across and `high` up.
  const auto scatter = [&](int wide, int middle, int high) {
    aside = roll(wide) - middle;
    nth = roll(4) + 2;
    f.y -= fx_from_int(high + roll(4));
  };
  switch (m.kind) {
    case 0: aside += 6; break;
    case 1: aside -= 8; if (on_slope(p)) aside /= 2; break;
    case 2: case 10: aside -= 2; break;
    case 3: scatter(30, 14, 0); break;
    case 5: aside = -6; break;
    case 6: aside = -24; break;
    case 7: scatter(60, 30, 0); break;
    case 9: scatter(16, 8, 20); break;
    default: break;
  }
  if (m.kind == 6 ? p.vx > 0 : m.left) aside = -aside;
  f.x += fx_from_int(aside);
  f.y += fx_from_int(m.kind == 10 ? 0x12 : 0x18);
  f.scale = kSmokeSize[size_t(m.kind == 1 ? 1 : nth)] + 0x40;
  f.vy = kSmokeRise[size_t(m.kind == 5 ? std::max(0, 4 - 2 * nth) : nth)];
  if (m.kind == 1) {
    f.vy = -QUARTER_PX;
    f.vx = m.left ? FX(0.1875) : -FX(0.1875);
  }
  show_pose(f, 0);
  puffs.push_back(f);
}

void HeroEffects::make_flame(const Player& p, const Maker& m, int step) {
  Puff f;
  if (m.kind == 1) {
    f.look = Puff::Flare;
    f.scale = 0xC0;
  } else if (step & 3) {
    f.look = Puff::Flame;
    f.scale = 0x120;
    f.sparks = !(step & 1);
  } else {
    f.look = Puff::Soot;  // (drawn at its own size)
  }
  f.front = roll(4) != 0;
  const Rect body = p.hurtbox();
  f.x = p.x + fx_from_int(m.kind == 2 ? roll(44) - 22 : roll(16) - 8);
  f.y = fx_from_int(body.y + body.h / 2 + roll(32) - 16);
  f.vy = -FX(0.5);
  f.vx = p.vx >> 2;
  if (show_pose(f, 0)) puffs.push_back(f);
}

void HeroEffects::make_dots(const Player& p, int kind, fx x, fx y) {
  if (!kDots.loaded() || kind < 0 || kind >= 15) return;
  const uint8_t* row = kDots + size_t(kind) * DOT_ROW;
  Dots d;
  d.kind = kind;
  d.size = row[DOT_WIDE];
  switch (kind) {
    case 13: d.life = 0x100; break;
    case 8: case 10: case 12: case 14: d.life = 0x3F; break;
    case 3: case 5: case 6: d.life = 0x2F; break;
    case 4: case 7: case 11: d.life = 0x1F; break;
    default: d.life = 0x100; break;  // until they are dark
  }
  const auto fraction = [this](int n) { return fx(roll(n)); };
  for (int i = 0; i < row[DOT_COUNT]; ++i) {
    Dot t;
    t.x = x;
    t.y = y;
    t.r = row[DOT_RED];
    t.g = row[DOT_GREEN];
    t.b = row[DOT_BLUE];
    switch (row[DOT_MOVES]) {
      case FLY_OUT: {
        const int a = roll(0x8000), fast = 4 << (a & 1);
        t.vx = icos(a) * fast;
        t.vy = -isin(a) * fast;
        break;
      }
      case FALL: case FALL_TOO:
        t.vx = (fraction(0x200) - 0x100) * 0x100;
        t.vy = (fraction(0x200) - 0x100) * 0x100;
        break;
      case SKITTER:
        t.vx = fraction(0x8000) - 0x4000;
        t.vy = -fraction(0x4000);
        t.x += t.vx * 19;
        t.y += fx_from_int(roll(8) - 3);
        t.wait = roll(16) + 16;
        break;
      case KICKED:
        t.vx = fraction(0x8000) * 4 - FX(1);
        t.vy = -fraction(0x4000);
        t.x += t.vx * 35 + fx_from_int(p.facing_left ? 12 : -12);
        t.y -= fx_from_int(roll(32));
        t.vx >>= 2;
        t.wait = roll(32) + 16;
        break;
      case RISE:
        t.x += fx_from_int(roll(16) - 7);
        t.y -= fx_from_int(roll(32));
        t.vy = -FX(0.75) - fraction(0x8000);
        t.wait = i * 2 + 15;
        break;
      case GUSH: {
        // Upwards and outwards (an eighth to under half a turn round), up to
        // twice as fast at most.
        t.x += fx_from_int(roll(32) - 16);
        t.y += fx_from_int(roll(32) - 20);
        const int a = roll(0x400) + 0x100, force = roll(0x100) + 0x100;
        t.vx = icos(a) * 16 * force / 256;
        t.vy = -isin(a) * 16 * force / 128;
        break;
      }
      case SPOUT: {  // half of them up, half down, each faster than the last
        const int n = i % 10, fast = n * n * 0x1800 + 0x2000;
        t.vy = i < 10 ? -fast : fast;
        t.wait = 0x3F;
        break;
      }
      case BUBBLE:
        t.vx = (fraction(0x8000) - 0x4000) / 2;
        t.vy = -(fraction(0x2000) + 0x6000);
        t.wait = i * 4;
        t.hidden = true;
        break;
      default: return;  // (the spells' own; nothing here asks for them)
    }
    d.dots.push_back(t);
  }
  dots.push_back(std::move(d));
}

void HeroEffects::make_ghost(const Player& p, bool red) {
  if (!leaves_ghosts(p)) return;
  Ghost g;
  g.x = p.x;
  g.y = p.y;
  g.vx = p.facing_left ? kGhostBack : -kGhostBack;
  g.vy = -kGhostRise;
  g.left = p.facing_left;
  g.red = red;
  ghosts.push_back(g);
}

// One of a maker's effects, the `step`th of its run.
void HeroEffects::make(const Player& p, Maker& m, int step, bool dying) {
  switch (row_of(m.row).what) {
    case SMOKE: make_puff(p, m, step); break;
    case DOTS: make_dots(p, m.kind, m.x, m.y); break;
    case FIRE: make_flame(p, m, step); break;
    case DARKNESS: {
      Puff f;
      f.look = Puff::Dark;
      f.sheer = true;
      f.quarter = dark_count++ & 1;
      f.opacity = 0xFF;
      f.scale = 0x40;
      f.x = m.x + fx_from_int(roll(20) - 10);
      f.y = m.y + fx_from_int(roll(35) - 15);
      f.vy = -FX(0.375) - roll(0x4000);
      show_pose(f, 0);
      puffs.push_back(f);
      break;
    }
    case THUNDER: {
      Ribbon r;
      r.nth = step & 15;
      r.colour = roll(2);
      r.angle = (r.nth << 9) + roll(0x40);
      r.phase = roll(0x8000);
      r.speed = roll(0x200) + 0x100;
      r.stays = m.kind != 0;
      r.thrown = p.vy != 0 && !dying;
      r.edges.fill({m.x, m.y, m.x, m.y, false});
      ribbons.push_back(r);
      sounds.push_back(sfx::MAGIC_SWITCH);
      sounds.push_back(sfx::THUNDER_B);
      break;
    }
    case FROST: {
      Ice i;
      i.x = p.x;
      i.y = p.y;
      i.stays = dying || m.kind != 0;
      i.thrown = p.vy != 0 && !i.stays;
      i.turn = p.vy != 0 ? (p.facing_left ? 0x100 : -0x100) : p.vx > 0 ? 0x80 : -0x80;
      for (Ice::Shard& s : i.shards) {
        s.r = roll(16) + 0x30;
        s.b = roll(128) + 0x80;
        s.g = roll(32) + 0x30;
        s.half = !roll(2);
      }
      ices.push_back(i);
      if (!his_double) sounds.push_back(sfx::MAGIC_SWITCH);
      break;
    }
    case STONE_SHELL: {
      if (!is_statue(p)) break;
      Statue s;
      s.line = roll(Statue::kLines);
      s.look = p.stone_look;
      s.tint = p.tint;
      s.left = p.facing_left;
      s.x = p.x;
      s.y = p.y;
      statues.assign(1, s);
      break;
    }
    case GHOST: make_ghost(p, m.kind + step == 0); break;
    case WORDS: words.push_back(m.kind + step); break;
    case SMASH: shapes.push_back({p.x, p.y, 0x80, 0x100, p.facing_left}); break;
    case HOLINESS: {
      const Rect body = p.hurtbox();
      for (int i = 0; i < 16; ++i) {
        Sparkle s;
        s.x = body.x + body.w / 2 + roll(24) - 12;
        s.y = body.y + body.h / 2 + roll(48) - 24;
        s.wait = roll(8) + 1;
        s.sub = roll(2);
        sparkles.push_back(s);
      }
      break;
    }
    default: break;
  }
}

bool HeroEffects::step_puff(const Player& p, Puff& f) {
  f.x += f.vx;
  f.y += f.vy;
  if (f.look == Puff::Flame || f.look == Puff::Flare) f.scale -= 4;
  if (f.look == Puff::Dark) {
    if (f.opacity > 16) f.opacity -= 8;
    f.scale += 8;
  }
  // A flame turns see-through towards its end, and may leave embers.
  if ((f.look == Puff::Flame || f.look == Puff::Flare) && f.pose == 8) {
    f.sheer = true;
    if (f.sparks && f.left_of_pose == 1) make_dots(p, 4, f.x, f.y);
  }
  if (f.look == Puff::Soot && f.pose == 16) f.sheer = true;
  return --f.left_of_pose > 0 || show_pose(f, f.pose + 1);
}

void HeroEffects::shift(fx dx, fx dy) {
  puffs.clear();
  hearts.clear();
  std::erase_if(statues, [](const Statue& st) { return st.broken; });
  const auto move = [&](auto& things) { for (auto& t : things) { t.x += dx; t.y += dy; } };
  move(makers);
  for (Dots& d : dots) move(d.dots);
  for (Ribbon& r : ribbons)
    for (Ribbon::Edge& e : r.edges) { e.x0 += dx; e.x1 += dx; e.y0 += dy; e.y1 += dy; }
  move(ices);
  for (Sparkle& s : sparkles) { s.x += fx_floor(dx); s.y += fx_floor(dy); }
  move(shapes);
  move(ghosts);
  move(statues);
  move(imprints);
}

bool HeroEffects::step_dots(const Player& p, Dots& d) {
  const int moves = kDots[size_t(d.kind) * DOT_ROW + DOT_MOVES];
  // (All but the gushes and those that go dark last half as long as it says.)
  if (moves != FLY_OUT && moves != FALL && moves != FALL_TOO) d.life -= moves == GUSH ? 1 : 2;
  if (d.life <= 0) return false;
  if (moves == GUSH) d.size = d.life < 4 ? 1 : d.life < 9 ? 2 : 3;
  const auto darker = [](Dot& t, int by) {
    t.r = std::max(0, t.r - by);
    t.g = std::max(0, t.g - by);
    t.b = std::max(0, t.b - by);
    return t.r >= 8;
  };
  bool lit = true;
  for (Dot& t : d.dots) {
    switch (moves) {
      case FLY_OUT: lit = darker(t, 6) && lit; break;
      case FALL: case FALL_TOO:
        lit = darker(t, 3) && lit;
        break;
      case SKITTER: case KICKED: case RISE: case SPOUT:
        if (--t.wait <= 0) t.hidden = true;
        break;
      case BUBBLE:
        if (t.wait > 0) { --t.wait; continue; }
        darker(t, 1);
        // Gone at the surface.
        t.hidden = p.water_depth == 0 || fx_floor(t.y) <= fx_floor(p.y) - p.water_depth + BEHIND_WATER;
        break;
      default: break;
    }
    t.x += t.vx;
    t.y += t.vy;
    if (moves == FALL || moves == FALL_TOO) t.vy += FX(5.0 / 32);
    if (moves == SKITTER || moves == KICKED) t.vy += FX(5.0 / 64);
    if (moves == GUSH) {
      t.vy -= t.vy >> 5;
      if (!(d.life & 7)) {  // slows by halves
        t.vx >>= 1;
        t.vy >>= d.life & 0x20 ? 2 : 1;
        if (d.life == 0x18) t.solid = true;
      }
    }
  }
  return lit;
}

// Winds round him, at each turn of the wave nearer or further, while the blow
// lasts; then thins, rises and is gone.
bool HeroEffects::step_ribbon(const Player& p, Ribbon& r) {
  const bool leaving = r.ending > 0;
  if (leaving) {
    if (--r.ending == 0) return false;
    if (r.width > 0) --r.width;
  }
  r.angle = (r.nth << 9) + roll(leaving ? 0x100 : 0x200);
  const int swing = isin(r.phase);
  r.phase += r.speed;
  const int across = (icos(r.angle) * swing) >> 7, up = -((isin(r.angle) * swing) >> 7);
  const fx x = p.x + across * (leaving ? roll(8) + 8 : 12);
  const fx y = p.y + up * (leaving ? roll(8) + 10 : 14) + r.lift;
  if (leaving) r.lift -= FX(0.5);
  ++r.clock;
  if (!leaving) {
    const bool struck_wall = r.thrown && (p.contact.wall_left || p.contact.wall_right || p.contact.ceiling);
    if (struck_wall || (r.stays ? r.clock > 0xA8 : !struck_now(p))) r.ending = roll(16) + 16;
  }
  std::rotate(r.edges.begin(), r.edges.begin() + 1, r.edges.end());
  const int wide = (r.width * isin(r.phase)) >> 12;
  const fx cx = x + fx_from_int(roll(8) - 4), cy = y + fx_from_int(roll(32) - 24);
  const fx ox = icos(r.angle + 0x400) * wide * 16, oy = -isin(r.angle + 0x400) * wide * 16;
  const int round = r.phase & 0xFFF;
  r.edges.back() = {cx + ox, cy + oy, cx - ox, cy - oy, round < 0x400 || round >= 0xC00};
  return true;
}

// On him while the blow lasts (or he is thrown into a wall); then the shards
// drop off one after another.
bool HeroEffects::step_ice(const Player& p, Ice& i) {
  ++i.clock;
  if (i.ending > 0) {
    if (--i.ending == 0) return false;
  } else {
    i.x = p.x;
    i.y = p.y;
    if (i.stays ? i.clock > 20 : !struck_now(p) || (i.thrown && (p.contact.wall_left || p.contact.wall_right))) {
      i.ending = 0x40;
      sounds.push_back(his_double ? sfx::MAGIC_SWITCH : sfx::GLASS_BREAK_B);
    }
  }
  if (i.ending == 0) return true;
  for (Ice::Shard& s : i.shards) {
    if (s.state == 0) { s.state = 1; s.wait = roll(16) + 1; }
    if (s.state == 1 && --s.wait == 0) { s.state = 2; s.left = 0x20; s.fall = -16; }
    if (s.state == 2) {
      if (s.fall < 0x70) s.fall += 4;
      s.dy += s.fall >> 4;
      if (--s.left <= 0) s.state = 3;
    }
  }
  return true;
}

// The texture is his picture's sheet, where it starts 4 px in and 1 down, and
// a dot's number has its row above, its column (pairs, right one first) below.
bool HeroEffects::Statue::cracked(int px, int py) const {
  const int u = px + 4, v = py + 1;
  const int square = (v >> 4) * kAcross + (u >> 4);
  if (px < 0 || py < 0 || (u >> 4) >= kAcross || (v >> 4) >= kDown) return false;
  const size_t dot = size_t((v & 15) << 4 | ((u & 15) ^ 1));
  return cracks[dot] >> square & 1;
}

bool HeroEffects::step_statue(const Player& p, Statue& s) {
  if (s.broken) {
    if (++s.clock % 3) ++s.beats;
    return s.beats < Statue::kBeats;
  }
  if (p.state == PlayerState::Dying) s.doomed = true;  // it falls to pieces with him in it (player_death.cpp)
  if (s.doomed) return p.state == PlayerState::Dying;
  if (!is_statue(p)) {
    s.broken = true;
    return true;
  }
  s.x = p.x;
  s.y = p.y;
  if (s.dot < Statue::kDots) {
    if (kCracks.loaded()) {
      uint64_t& squares = s.cracks[kCracks[size_t(s.line * Statue::kDots + s.dot)]];
      for (int k = 0; k < Statue::kAcross * Statue::kDown; ++k)
        if (roll(4)) squares |= uint64_t(1) << k;
    }
    if (++s.dot == Statue::kDots) s.line = (s.line + 1) % Statue::kLines;
  } else if (p.stone_tapped) {
    s.dot = 0;
  }
  return true;
}

void HeroEffects::raise_heart(const Player& p) {
  Heart h;
  h.x = p.x;
  h.y = p.y - fx_from_int(16);
  hearts.push_back(h);
}

bool HeroEffects::step_heart(Heart& h) {
  h.y -= FX(0.5);
  h.x += icos(h.sway) * 8;
  h.sway += h.pace;
  if (h.left % 4 == 0) --h.pace;
  return --h.left > 0;
}

void HeroEffects::stop_time(const Player& p) {
  imprints.clear();
  if (frame_set_of(p.anim.anim) != FrameSet::Alucard) return;
  imprints.push_back({p.x, p.y, int(FrameSet::Alucard), p.anim.frame(), 0x80, p.facing_left});
}

void HeroEffects::update(const Player& p, bool dying) {
  words.clear();
  sounds.clear();
  std::erase_if(hearts, [this](Heart& h) { return !step_heart(h); });
  std::erase_if(imprints, [](Imprint& i) { return --i.light < 4; });
  if (!kMakers.loaded() || !kSmokeSize.loaded()) return;
  // What is out moves first, so that what is made now shows as it is made.
  std::vector<Puff> old;
  old.swap(puffs);
  for (Puff& f : old)
    if (step_puff(p, f)) puffs.push_back(f);
  std::vector<Dots> before;
  before.swap(dots);
  // (Embers made by a flame above are among them, one frame early.)
  for (Dots& d : before)
    if (step_dots(p, d)) dots.push_back(std::move(d));
  std::erase_if(ribbons, [&](Ribbon& r) { return !step_ribbon(p, r); });
  std::erase_if(ices, [&](Ice& i) { return !step_ice(p, i); });
  std::erase_if(sparkles, [&](Sparkle& s) {
    if (s.wait > 0) { --s.wait; return !struck_now(p); }
    ++s.age;
    --s.y;
    return s.age >= 12 || !struck_now(p);
  });
  const bool smashing = p.state == PlayerState::Bat && p.sub == sub::BAT_SMASH;
  std::erase_if(shapes, [&](Shape& s) {
    s.scale -= 8;
    s.light -= 5;
    return s.light < 0 || !smashing;
  });

  std::erase_if(statues, [&](Statue& s) { return !step_statue(p, s); });

  if (!leaves_ghosts(p)) ghosts.clear();
  std::erase_if(ghosts, [](Ghost& g) { return !step_ghost(g); });

  for (int i = 0; i < p.effect_cues; ++i) {
    const EffectCue& c = p.effect_cue[size_t(i)];
    cue(p, c.maker, c.kind, c.dx, c.dy);
  }
  std::erase_if(makers, [&](Maker& m) {
    const MakerRow row = row_of(m.row);
    if (row.from == WITH_HIM || row.from == WHILE_WALKING || row.from == WHILE_STRUCK) {
      m.x = p.x;
      m.y = p.y;
      const bool begun = m.made > 0;
      if (begun && row.from == WHILE_WALKING && p.state != PlayerState::Walk) return true;
      if (begun && row.from == WHILE_STRUCK && !struck_now(p)) return true;
    }
    if (m.wait > 0 && --m.wait > 0) return false;
    for (int i = 0; i < row.at_once; ++i) {
      make(p, m, m.made, dying);
      if (++m.made >= row.amount) return true;
    }
    m.wait = row.pause;
    return false;
  });
}

int HeroEffects::Ghost::edge_shift(int k) const { return ((isin(wave + k * GHOST_STRIP) >> 7) * sway) / 0x100; }

DotLook dot_look(int kind) {
  if (!kDots.loaded() || kind < 0 || kind >= 15) return {};
  const uint8_t* row = kDots + size_t(kind) * DOT_ROW;
  constexpr int kMixes[4] = {blend_mode::HALF, blend_mode::ADD, blend_mode::SUB, blend_mode::QUARTER};
  return {row[DOT_WIDE], row[DOT_HIGH], row[DOT_MIX] & 1 ? kMixes[(row[DOT_MIX] >> 5) & 3] : blend_mode::NONE, row[DOT_AHEAD] < 0x80};
}

bool ice_shard(int shard, std::array<std::array<int, 2>, 3>& corners) {
  if (!kIcePoints.loaded() || !kIceShards.loaded()) return false;
  // The shards name their corners by address: the points lie right before them.
  const uint32_t first = *std::min_element(kIceShards.begin(), kIceShards.end());
  for (size_t k = 0; k < 3; ++k) {
    const size_t at = (kIceShards[size_t(shard) * 3 + k] - first) / 4 * 2;
    if (at + 1 >= kIcePoints.size()) return false;
    corners[k] = {kIcePoints[at], kIcePoints[at + 1]};
  }
  return true;
}

}  // namespace rq
