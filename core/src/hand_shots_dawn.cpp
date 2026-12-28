// The Sword of Dawn's move (hand_shots.h): the sword is tossed up, glows, and
// calls a warrior out of the ground, now and then six. After sotn-decomp's
// src/weapon/w_030.c for the rules; the code is ours.
//
// The six kinds: two that walk into what is in front of them, two archers,
// one that throws blades which find their own way, and one that charges and
// lets fly a ball of fire.
#include "hand_shots_internal.h"

namespace rq::shots {
namespace {

const GameTable<uint16_t> kWalk("weapon.dawn_walk", 10), kWalk2("weapon.dawn_walk2", 10),
    kArcher("weapon.dawn_archer", 34), kArcher2("weapon.dawn_archer2", 34), kThrower("weapon.dawn_thrower", 10),
    kMage("weapon.dawn_mage", 84), kMagic("weapon.dawn_magic", 26), kMagic2("weapon.dawn_magic2", 6);
const GameTable<int8_t> kBoxes("weapon.dawn_boxes", 116);
const GameTable<uint8_t> kPlaces("weapon.dawn_places", 15), kFirst("weapon.dawn_first", 16),
    kPalettes("weapon.dawn_palettes", 6), kTimes("weapon.dawn_times", 6);
const GameTable<int32_t> kSpeed("weapon.dawn_speed", 2);
const GameTable<uint16_t> kStrong("weapon.dawn_strong", 6);
const GameTable<int16_t> kBladeFrom("weapon.dawn_sword_at", 3);

constexpr int KINDS = 6, HARDY = 1, THROWER = 4, MAGE = 5;
constexpr int FEET = 25;  // how far their place is over the ground
bool walks(int kind) { return kind < 2; }
bool shoots(int kind) { return kind == 2 || kind == 3; }

HitStats warrior_blow(int attack) {
  HitStats h;
  h.attack = attack;
  h.element = 0x20;
  h.invincible = 4;
  h.stun = 4;
  h.hit_effect = 1;
  return h;
}

// The ground near `from`, looked for as if walking to it: steps of 7 px that
// may climb or fall by no more than that. False where there is none.
struct Spot { int x = 0, y = 0; bool free = false; };
void look_along(const HandContext& c, std::vector<Spot>& out, int x, int y, int step, int count) {
  for (int i = 0; i < count; ++i, x += step) {
    Spot s{x, y, false};
    if (solid(c, x, y + 7)) {
      int up = y + 7;
      for (int k = 0; k < 16 && solid(c, x, up - 1); ++k) --up;
      if (!solid(c, x, up - 1)) { s.y = y = up; s.free = true; }
    }
    out.push_back(s);
  }
}

void call_warriors(HandShot& s, HandShots& all, HandContext& c) {
  // Fifteen places, eight ahead of him from his own feet on, seven behind,
  // tried in the order the disc gives.
  std::vector<Spot> spots;
  const int feet = s.b + FEET, step = 7 * dir(s);
  look_along(c, spots, s.a, feet, step, 8);
  look_along(c, spots, s.a - step, feet, -step, 7);
  const bool army = s.n == KINDS;
  int kind = kFirst.loaded() ? kFirst[size_t(rnd(c, 16))] : rnd(c, KINDS);
  for (int i = 0; i < s.n; ++i) {
    for (size_t p = 0; p < 15; ++p) {
      Spot& at = spots[kPlaces.loaded() ? kPlaces[p] % 15 : p];
      if (!at.free) continue;
      const bool taken = std::any_of(all.shots.begin(), all.shots.end(), [&](const HandShot& o) {
        return o.alive && o.kind == ShotKind::DawnWarrior && std::abs(px(o) - at.x) < 3;
      });
      if (taken) continue;
      HandShot& w = child(all, c, s, ShotKind::DawnWarrior);
      w.loose = false;  // they count towards the sword's limit
      w.param = kind;
      w.index = army;
      w.t = 8 + 10 + 4 * kind;  // they come up one after another
      w.x = fx_from_int(at.x);
      w.y = fx_from_int(at.y - FEET);
      w.left = c.player->facing_left;
      s.radius = at.x;  // the last one called: the light points at it
      s.speed = at.y;
      s.angle = 1;
      at.free = false;
      kind = (kind + 1) % KINDS;
      break;
    }
  }
}

void step_sword(HandShot& s, HandShots& all, HandContext& c) {
  enum { START, RISE, WAIT, GLOW, FADE };
  constexpr int kBright = 0x120;
  switch (s.step) {
    case START:
      s.a = px(s);
      s.b = py(s);
      s.n = rnd(c, 8) ? 1 : KINDS;
      s.vx = FX(1.5) * dir(s);
      s.vy = -FX(5.125);
      s.t = 8;
      s.shade = 0;
      s.step = RISE;
      [[fallthrough]];
    case RISE:
      move(s);
      if (--s.t == 0) {
        call_warriors(s, all, c);
        c.sound(sfx::TELEPORT_BANG_A, 0x58);
        s.t = 8;
        s.step = WAIT;
      }
      break;
    case WAIT:
      if (--s.t == 0) { s.step = GLOW; s.t = 0; }
      break;
    case GLOW:
      ++s.t;
      s.shade = std::min(kBright, s.shade + 4);
      if (s.t >= 10 + 4 * KINDS && s.shade == kBright) { s.step = FADE; s.t = 0; }
      break;
    case FADE:
      ++s.t;
      s.shade -= 8;
      if (s.shade < 0) { s.alive = false; return; }
      break;
  }
  const int x = px(s), y = py(s), grown = std::min(8, s.age + 1), tall = std::min(32, (s.age + 1) * 4) + 4;
  const int fade = s.step == FADE ? s.t * 6 : 0;
  if (s.step != FADE || (s.t & 1))
    all.fx.quad(sheet(s, c).at(0x70, 0x38, 16, 72, weapon_palette(s, c, 0x110)), {x - grown, x + grown, x - grown, x + grown},
                {y - tall, y - tall, y + tall, y + tall},
                {std::min(240, 128 + fade), std::max(10, 128 - fade), std::max(10, 128 - fade)}, 0);
  // A red glow that runs along it.
  if (s.step >= GLOW) {
    s.turn = (s.turn + 0x80) & 0xFFF;
    auto lit = [&](int i) { return FxColour{std::min(255, ((icos(s.turn + 0x199 * i) + 0x1000) >> 6) * s.shade / 0x100), 0, 0}; };
    for (int i = 0; i < 9; ++i) {
      const int top = y - 36 + i * 8;
      FxPrim& p = all.fx.quad(sheet(s, c).at(0x70, 0x38 + i * 8, 16, 8, kWhite), {x - 8, x + 8, x - 8, x + 8},
                              {top, top, top + 8, top + 8}, grey(0), blend_mode::ADD);
      p.c[0] = p.c[1] = lit(i);
      p.c[2] = p.c[3] = lit(i + 1);
    }
  }
  if (s.step == GLOW && s.angle) {
    const int reach = std::min(10, s.t), lit = std::max(0, 255 - s.t * 8);
    all.fx.line(x, y, x + (s.radius - x) * reach / 10, y + (s.speed - y) * reach / 10, {lit / 2, 0, 0}, {lit, 0, 0}, blend_mode::ADD, 2);
  }
}

const GameTable<uint16_t>& poses_of(int kind) {
  switch (kind) {
    case 0: return kWalk;
    case 1: return kWalk2;
    case 2: return kArcher;
    case 3: return kArcher2;
    case THROWER: return kThrower;
    default: return kMage;
  }
}

// The light it comes out of, and the smoke about its feet.
void draw_light(HandShot& s, HandShots& all, HandContext& c) {
  const int x = px(s), ground = py(s) + FEET;
  const int tall = (c.clock & 1 ? s.a : s.b) * 6 >> 8;
  const int spread = 16 + s.age / 8, waver = rnd(c, 16);
  const Sheet art = sheet(s, c);
  const int palette = weapon_palette(s, c, 0x112);
  if (tall < 0)
    all.fx.quad(art.at(0xE0, 0, 31, 95, palette), {x - 16 - waver, x + 16 + waver, x - spread, x + spread},
                {ground + tall, ground + tall, ground, ground}, grey(128), blend_mode::ADD);
  if (s.grains.empty()) s.grains.resize(8);
  for (int i = 0; i < 8; ++i) {
    HandShot::Grain& g = s.grains[size_t(i)];
    if (int(c.clock & 7) == i) {
      const int less = rnd(c, 8);
      g.a = less + 10;  // half its size
      g.b = x + rnd(c, 32) - 16;
      g.c = ground - rnd(c, 24) + 0;
      if (s.a >= -0x480) g.a = 0;  // no more once the light has sunk
    }
    if (c.clock & 1) --g.c;
    if (g.a && ((unsigned(i) ^ c.clock) & 1))
      all.fx.quad(art.at(0xE0, 0x60, 31, 31, palette), {g.b - g.a, g.b + g.a, g.b - g.a, g.b + g.a},
                  {g.c - g.a, g.c - g.a, g.c + g.a, g.c + g.a}, grey(128), blend_mode::ADD, 2);
  }
}

void step_warrior(HandShot& s, HandShots& all, HandContext& c) {
  enum { WAITING, RISING, ACTING, FALLING, STUNNED, LEAVING };
  constexpr int kBlink = 24;
  const int kind = s.param % KINDS;
  if (s.step == WAITING) {
    if (--s.t > 0) return;
    s.stats = {};
    s.a = s.b = -0x1000;        // how much of the light is left, two layers
    s.radius = s.speed = -0x100;  // and how fast each is going
    s.angle = kind == HARDY ? 3 : 1;  // blows it can take
    s.n = (kTimes.loaded() ? kTimes[size_t(kind)] : 2);
    s.scale = rnd(c, 2);        // one of two sets of colours
    s.n += s.scale;
    c.shake = std::max(c.shake, 2);
    c.sound(sfx::EXPLODE_A);
    s.step = RISING;
    s.t = 0;
  }
  auto leave = [&] { no_box(s); s.step = LEAVING; s.t = kBlink; };
  if (s.hit && s.step >= ACTING && s.step < STUNNED) {
    no_box(s);
    s.t = kBlink;
    s.step = --s.angle > 0 ? STUNNED : LEAVING;
  }
  bool moving = true, fresh = false;
  switch (s.step) {
    case RISING:
      moving = false;
      s.radius = std::min(0x60, s.radius + 0x18);
      s.speed = std::min(0x80, s.speed + 0x10);
      s.a = std::min(0, s.a + s.radius);
      s.b = std::min(0, s.b + s.speed);
      if (s.a == 0 && s.b == 0) {
        s.stats = warrior_blow(4);
        s.y += fx_from_int(kind == MAGE ? 2 : 1);
        if (walks(kind)) s.vx = -(kSpeed.loaded() ? kSpeed[size_t(kind)] : -FX(0.8)) * dir(s);
        s.t = 0;
        s.step = ACTING;
      }
      break;
    case ACTING:
    case FALLING: {
      if (!walks(kind)) break;
      if (px(s) < 0 || px(s) > c.room->pixel_width()) { leave(); break; }
      if (s.step == ACTING) {
        s.y += FX(4);  // held to the ground, up and down its slopes
        const int below = py(s) + FEET - 1;
        if (solid(c, px(s), below)) {
          for (int i = 0; i < 16 && solid(c, px(s), py(s) + FEET - 1); ++i) s.y -= FX(1);
          s.x += s.vx;
        } else {
          s.step = FALLING;
          s.vy = 0;
        }
      } else {
        move(s);
        s.vy = std::min(s.vy + FX(0.15625), FX(8));
        if (solid(c, px(s), py(s) + FEET)) {
          for (int i = 0; i < 16 && solid(c, px(s), py(s) + FEET - 1); ++i) s.y -= FX(1);
          s.step = ACTING;
        }
        if (py(s) - c.cam_y > 0x180) { s.alive = false; return; }
      }
      const int front = px(s) + (s.vx < 0 ? -8 : 8);
      if (wall(c, front, py(s) + 10) || wall(c, front, py(s) - 6)) leave();
      break;
    }
    case STUNNED:
    case LEAVING:
      moving = false;
      if (--s.t > 0) break;
      if (s.step == LEAVING) { s.alive = false; return; }
      s.step = ACTING;
      break;
  }
  const GameTable<uint16_t>& poses = poses_of(kind);
  if (moving) {
    fresh = play(s, poses);
    if (s.step == ACTING || s.step == FALLING) boxed(s, pose_box(s, poses), kBoxes, true);
  } else if (s.frame == 0) {
    s.frame = poses.loaded() ? int(poses[1]) & 0x1FF : 1;
  }
  if (moving && s.step == ACTING) {
    if (shoots(kind)) {
      if (fresh && s.pose == 2) c.sound(sfx::BONE_CREAK);
      if (fresh && s.pose == 5) {
        c.sound(sfx::ARROW_SHOT_C);
        HandShot& a = child(all, c, s, ShotKind::DawnArrow);
        a.param = kind;
      }
      if (s.posed_out) { restart(s); if (--s.n <= 0) leave(); }
    } else if (kind == THROWER) {
      if (s.t == 0) {
        if (--s.n < 0) {
          leave();
        } else {
          for (int i = 0, many = 2 + rnd(c, 2); i < many; ++i) child(all, c, s, ShotKind::DawnBlade).index = i;
          s.t = s.n == 0 ? 0x60 : 0x50 + rnd(c, 0x20);
        }
      }
      if (s.step == ACTING) --s.t;
    } else if (kind == MAGE) {
      if (fresh && s.pose == 4)
        for (int i = 0; i < 2; ++i) {
          HandShot& o = child(all, c, s, ShotKind::DawnOrb);
          o.index = i;
          o.t = i * 4;
        }
      if (s.posed_out) leave();
    }
  }
  draw_light(s, all, c);
  if ((s.step == STUNNED || s.step == LEAVING) && (s.t & 1)) return;
  if (s.step == RISING && s.a < -0xC00 && s.b < -0xC00) return;  // still behind the light
  // One set of colours covers the whole figure, whatever its parts ask for;
  // the six that come together are ghosts in one colour each.
  int colours = 0x110 + (kPalettes.loaded() ? kPalettes[size_t(kind)] : 6) + s.scale;
  if (s.index && kStrong.loaded()) colours = kStrong[size_t(kind)] & 0x7FFF;
  SpriteDraw d;
  d.palette = weapon_palette(s, c, colours) | 0x8000;
  d.flip = !s.left;
  FxPrim& p = all.fx.sprite(weapon_set(s, c), s.frame, px(s), py(s), d, 1);
  p.w = 16;
  p.h = 40;
}

// An archer's arrow; it blinks out where it strikes.
void step_arrow(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    s.y -= fx_from_int(s.param == 2 ? 16 : 4);
    s.vx = FX(5.5) * dir(s);
    s.x += s.vx * 5;
    s.stats = warrior_blow(4);
    box(s, 8, 4);
    s.step = 1;
  } else if (s.step == 1) {
    if (s.hit) { no_box(s); s.step = 2; s.t = 10; }
    move(s);
  } else if (--s.t == 0) {
    s.alive = false;
    return;
  }
  if (off_screen(s, c)) { s.alive = false; return; }
  if (s.step == 2 && (s.t & 1)) return;
  Look k;
  k.reversed = true;
  k.w = 16;
  k.h = 4;
  picture(all, s, c, 0x64, k);
}

// A blade that spins where it was thrown, then goes for the nearest enemy.
void step_blade(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    s.y -= fx_from_int(28 + rnd(c, 16));
    s.x += fx_from_int((kBladeFrom.loaded() ? kBladeFrom[size_t(all.thrown++ % 3)] : 0) - 4 + rnd(c, 8));
    s.angle = rnd(c, 0x1000);
    s.t = s.index * 4 + 0x30;
    s.stats = warrior_blow(4);
    c.sound(sfx::FAST_SWORD_SWISHES);
    s.step = 1;
  }
  if (s.step == 1) {
    s.angle = (s.angle + 0x100) & 0xFFF;
    if (--s.t == 0) {
      s.target = all.find_target(c);
      s.a = 0x20;  // how sharply it turns
      box(s, 8, 4);
      c.sound(sfx::ARROW_SHOT_C);
      s.step = 2;
    }
  } else if (s.step == 2) {
    s.angle = turn_to(s.angle, way_to_target(s, c), s.a);
    s.a += 0x18;
    aim(s, s.angle, FX(6) / 2);
    move(s);
    if (s.hit) { no_box(s); s.step = 3; s.t = 10; }
    if (off_screen(s, c, 48, 48, 48)) { s.alive = false; return; }
  } else if (--s.t == 0) {
    s.alive = false;
    return;
  }
  if (s.step == 3 && (s.t & 1)) return;
  Look k;
  k.rotate = -s.angle + 0x800;
  k.w = 16;
  k.h = 4;
  const bool left = s.left;
  s.left = false;  // turned, never mirrored
  picture(all, s, c, 0x64, k);
  s.left = left;
}

// The mage's: grows over its head until the arms come down. The first only
// marks the place; the second flies.
void step_orb(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kLetGo = 0x20;
  if (s.t > 0) { --s.t; return; }
  const HandShot* mage = nullptr;
  for (const HandShot& o : all.shots)
    if (o.alive && o.kind == ShotKind::DawnWarrior && o.param == MAGE && std::abs(px(o) - (s.step ? s.a : px(s))) < 4) mage = &o;
  if (s.step < 2 && !mage) { s.alive = false; return; }
  switch (s.step) {
    case 0:
      s.a = px(s);
      s.y -= FX(39);
      s.vx = FX(3.5) * dir(s);
      s.scale = 0x20;
      s.b = 0x30;
      s.stats = warrior_blow(0x14);
      s.step = 1;
      break;
    case 1:
      if (!(c.clock & 7)) { c.sound(sfx::EXPLODE_FAST_A, s.b); s.b = std::min(0x7F, s.b + 8); }
      s.turn = (s.turn + 0x100) & 0xFFF;
      s.scale = std::min(0x100, s.scale + 2);
      if (mage->pose < kLetGo) break;
      c.sound(sfx::EXPLODE_SMALL);
      if (!s.index) { s.alive = false; return; }
      s.step = 2;
      break;
    case 2:
      s.x += s.vx;
      if (!(c.clock & 3)) s.turn = (s.turn + 0x400) & 0xFFF;
      if (!(c.clock & 1) && rnd(c, 2)) puff(all, c, s, px(s) + rnd(c, 16) - 8, py(s) + rnd(c, 16) - 8);
      if (off_screen(s, c, 48)) { s.alive = false; return; }
      if (s.hit) s.step = 3;
      break;
    case 3:
      s.scale -= 16;
      if (s.scale < 0x40) { s.alive = false; return; }
      break;
  }
  box(s, s.scale / 64 * 3, s.scale / 64 * 3);
  play(s, s.index ? kMagic2 : kMagic);
  FxPrim& p = shared(all, s, "dra9", std::max(1, s.frame), 0, s.step == 2 && s.index ? blend_mode::SUB : 0, 2);
  p.draw.scale_x = p.draw.scale_y = s.scale;
}

}  // namespace

bool step_dawn(HandShot& s, HandShots& all, HandContext& c) {
  switch (s.kind) {
    case ShotKind::DawnSword: step_sword(s, all, c); return true;
    case ShotKind::DawnWarrior: step_warrior(s, all, c); return true;
    case ShotKind::DawnArrow: step_arrow(s, all, c); return true;
    case ShotKind::DawnBlade: step_blade(s, all, c); return true;
    case ShotKind::DawnOrb: step_orb(s, all, c); return true;
    default: return false;
  }
}

}  // namespace rq::shots
