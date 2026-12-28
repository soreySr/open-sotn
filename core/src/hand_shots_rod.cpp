// The Shield Rod's spells, one for each shield held with it, and the Heart
// Refresh. How they behave follows the original's weapon files 8-11, 23-29,
// 52, 58 and 44; the numbers in tables come from your disc.
//
// All thirteen begin the same way: the world stops, a small shield floats up
// off his hand and swells before a round glow, waits, and closes again. Most
// then open into the shield's emblem, drawn large, over which waves of light
// run; the emblem sends out what the spell does and comes apart in ripples.
#include <array>
#include <cmath>

#include "hand_shots_internal.h"
#include "requiem/hero_lights.h"

namespace rq::shots {
namespace {

const GameTable<uint16_t> kCharge("weapon.knight_walk", 14), kChargeEnd("weapon.knight_burst", 6),
    kSpark("weapon.herald_star", 12), kEyesShut("weapon.medusa_open", 20), kStare("weapon.medusa_stare", 6),
    kDragonShield("weapon.dragon_shield", 5), kDragonBody("weapon.dragon_body", 10), kDragonOpen("weapon.dragon_open", 18);
const GameTable<uint8_t> kHaloArt("weapon.herald_uv", 32), kStarArt("weapon.shaman_uv", 8), kCardArt("weapon.alucard_uv", 44),
    kCardColours("weapon.alucard_colours", 44);

const GameTable<uint8_t> kCues("weapon.blessing_steps", 560);
const GameTable<int16_t> kLights("weapon.blessing_lights", 132);

// The weapon files, by what they do.
enum : int { LEATHER = 8, KNIGHT = 9, IRON = 10, AXE_LORD = 11, HERALD = 23, DARK = 24, GODDESS = 25, SHAMAN = 26, MEDUSA = 27,
             SKULL = 28, FIRE = 29, HEART_REFRESH = 44, ALUCARD = 52, ALUCART = 58 };
constexpr int CARDS = 11;
constexpr int kAlucardSpell = 214;  // the Alucard Shield's record beside the rod
constexpr int kGold = 0x19F, kBlack = 0x15E;  // the grey ramp the glow uses, and all black

// The emblem's picture on the file's page and how it is lit.
enum Tint : uint8_t { WHITE, RAINBOW, CYAN, BLUE };
struct Emblem {
  int file;
  int u, v, w, h;
  bool on_its_side;    // the page holds it turned a quarter
  bool upright_bands;  // the light runs across it, not down it
  int palette, bands;
  Tint tint;
  int sound;           // as it opens
};
constexpr Emblem kEmblems[] = {
    {LEATHER, 0, 0x30, 72, 56, false, true, 0x111, 9, WHITE, sfx::TRANSFORM_3X},
    {KNIGHT, 0, 0x30, 96, 80, false, false, 0x111, 10, RAINBOW, sfx::TRANSFORM_3X},
    {AXE_LORD, 0, 0x30, 32, 64, false, false, 0x111, 8, CYAN, sfx::MAGIC_WEAPON_APPEAR_A},
    {HERALD, 0, 0x38, 128, 72, true, false, 0x111, 16, BLUE, sfx::TRANSFORM_3X},
    {DARK, 0, 0x30, 112, 56, true, false, 0x11F, 14, WHITE, sfx::WEAPON_APPEAR},
    {GODDESS, 0x60, 0, 32, 120, false, false, 0x111, 15, WHITE, sfx::TRANSFORM_3X},
    {SHAMAN, 0, 0x48, 96, 56, true, false, 0x111, 12, RAINBOW, sfx::GLASS_SHARDS},
    {SKULL, 0, 0x30, 64, 80, false, false, 0x111, 10, WHITE, sfx::WEAPON_APPEAR},
};
const Emblem* emblem_of(int file) {
  for (const Emblem& e : kEmblems)
    if (e.file == file) return &e;
  return nullptr;
}

// The shield's own state, kept in HandShot's spare numbers:
//   scale   the small shield's size, then how far the emblem has opened
//   radius  the glow's half size     shade  its brightness (8 or less: gone)
//   speed   the light's strength     angle  how far its waves have run
//   a, b    how far the ripples push it sideways and up or down
struct Open {  // grains[0]
  int& across; int& down; int& run;
};
Open opened(HandShot& s) {
  if (s.grains.empty()) s.grains.resize(1);
  return {s.grains[0].a, s.grains[0].b, s.grains[0].c};
}
enum : int { RISE, WAIT, CLOSE, GROW, SETTLE, REST, FLARE, PART, FADE };  // its steps
constexpr int kEmblemShown = 1, kWavesShown = 2;                       // param bits

int wave(int angle, int push) { return (isin(angle) >> 5) * push / 256; }
int light(int angle, int strength) { return std::max(0, ((isin(angle) + 0x1000) >> 6) * strength / 256); }

// A picture stored on its side: its page's left edge is its top.
void lay(FxPrim& q, int u, int v, int w, int h) {
  const int us[4] = {u, u, u + w, u + w}, vs[4] = {v + h, v, v + h, v};
  std::copy(us, us + 4, q.u);
  std::copy(vs, vs + 4, q.v);
}

void draw_glow(HandShot& s, HandShots& all, const HandContext& c, int layer) {
  if (s.shade <= 8 || (c.clock & 1) || !s.radius) return;
  // It is on the rod's own page, beside the shields' in the original.
  const int x = px(s), y = py(s), r = s.radius;
  all.fx.quad({"weapon07_page", 1, 0x80, 0, 80, 80, kGold}, {x - r, x + r, x - r, x + r}, {y - r, y - r, y + r, y + r},
              grey(s.shade), blend_mode::QUARTER, layer);
}

void draw_shield(HandShot& s, HandShots& all, const HandContext& c, int frame, int palette, int layer = -1) {
  Look k;
  k.palette = palette;
  k.scale_x = k.scale_y = s.scale;
  k.layer = layer;
  if (s.scale > 0) picture(all, s, c, frame, k);
}

// The emblem, then its bands of light, each drawn as the picture in white.
void draw_emblem(HandShot& s, HandShots& all, const HandContext& c, const Emblem& e) {
  const Open o = opened(s);
  const int d = dir(s), left = px(s) - o.across * d, top = py(s) - o.down, wide = 2 * o.across * d, high = 2 * o.down;
  if (!wide || !high) return;
  const Sheet art = sheet(s, c);
  if (s.param & kEmblemShown) {
    const int x[4] = {left, left + wide, left, left + wide}, y[4] = {top, top, top + high, top + high};
    auto whole = [&](int palette) {
      FxPrim& q = all.fx.quad(art.at(e.u, e.v, e.w, e.h, weapon_palette(s, c, palette)), x, y, grey(128), 0, 2);
      if (e.on_its_side) lay(q, e.u, e.v, e.w, e.h);
    };
    if (e.file == SKULL) {  // two faces by turns, with a third behind
      whole(e.palette + 2);
      whole(e.palette + (c.clock >> 1 & 1));
    } else {
      whole(e.palette);
    }
  }
  if (!(s.param & kWavesShown)) return;
  auto phase = [&](int i) { return (i % e.bands) * 0x200 + s.angle; };
  auto lit = [&](int i) -> FxColour {
    const int v = light(phase(i), s.speed);
    switch (e.tint) {
      case RAINBOW: return {v, light(phase(i + 4), s.speed), light(phase(i + 8), s.speed)};
      case CYAN: return {0, v, v};
      case BLUE: return {0, 0, v};
      default: return grey(v);
    }
  };
  for (int i = 0; i < e.bands; ++i) {
    int x[4], y[4];
    FxList::Page piece = art.at(e.u, e.v, e.w, e.h, kWhite & 0x7FFF);
    const int near_lean = wave(phase(i + 6), s.b), far_lean = wave(phase(i + (e.upright_bands ? 7 : 1)), s.b);
    for (int k = 0; k < 4; ++k) {
      const int right = k & 1, below = k >> 1;
      if (e.upright_bands) {
        x[k] = left + wide * (i + right) / e.bands;
        y[k] = top + high * below + wave(phase(i + right), s.a);
      } else {
        x[k] = left + wide * right + wave(phase(i + below), s.a);
        y[k] = top + high * (i + below) / e.bands - (right ? far_lean : near_lean);
      }
    }
    if (e.upright_bands || e.on_its_side) { piece.w = e.w / e.bands; piece.u += i * piece.w; }
    else { piece.h = e.h / e.bands; piece.v += i * piece.h; }
    FxPrim& q = all.fx.quad(piece, x, y, grey(0), blend_mode::ADD, 2);
    if (e.on_its_side) lay(q, piece.u, piece.v, piece.w, piece.h);
    const FxColour before = lit(i), after = lit(i + 1);
    for (int k = 0; k < 4; ++k) q.c[k] = (e.upright_bands ? k & 1 : k >> 1) ? after : before;
  }
}

// The opening all of them share. True once the small shield has closed.
bool open_up(HandShot& s, HandContext& c, int wait) {
  switch (s.step) {
    case RISE:
      if (s.age == 0) {
        s.y -= FX(8);
        s.vx = -FX(2) * dir(s);
        s.scale = 0;
        s.radius = 0;
        s.speed = 0x100;
        s.blocking = true;
        c.shimmers.push_back(hero_light::ROD_EDGES);  // two lights on him as the world stops
        c.shimmers.push_back(hero_light::ROD_STRIPS);
        c.sound(sfx::ANIME_SWORD_C);
        return false;
      }
      s.vx = s.vx > 0 ? std::max(0, s.vx - FX(0.0625)) : std::min(0, s.vx + FX(0.0625));
      s.vy -= FX(20.0 / 128);
      move(s);
      s.scale += 12;
      if (s.scale >= 0x100) { s.scale = 0x100; s.t = wait; s.step = WAIT; }
      s.radius = s.scale * 40 / 256;
      return false;
    case WAIT:
      if (--s.t <= 0) { s.t = 16; s.step = CLOSE; }
      return false;
    case CLOSE:
      s.scale = std::max(0, s.scale - 16);
      if (--s.t > 0) return false;
      s.step = GROW;
      s.scale = 0;
      return true;
    default: return false;
  }
}

// The glow goes on out, dimming.
void spread_glow(HandShot& s) {
  s.radius += 8;
  if (s.shade > 8) s.shade -= 4;
}
bool dim(HandShot& s, int by) {  // the light sinks; true when it is out
  s.speed -= by;
  if (s.speed >= 0) return false;
  s.speed = 0;
  return true;
}
// It flares up until the emblem vanishes behind it.
bool flare(HandShot& s, int by, int enough = 0x120) {
  s.speed += by;
  if (s.speed <= enough) return false;
  s.param &= ~kEmblemShown;
  return true;
}
void next(HandShot& s, int step, int frames = 0) { s.step = step; s.t = frames; }

// What sets each emblem apart, once it has begun to open.
void emblem_step(HandShot& s, HandShots& all, HandContext& c, int file) {
  const Open o = opened(s);
  auto size = [&](int across, int down) { o.across = s.scale * across / 256; o.down = s.scale * down / 256; };
  auto grow = [&](int by) { s.scale = std::min(0x100, s.scale + by); spread_glow(s); return s.scale == 0x100; };
  auto send = [&](ShotKind kind, int param = 0) -> HandShot& {
    HandShot& p = child(all, c, s, kind);
    p.param = param;
    p.n = s.index;
    p.pinned = true;
    return p;
  };
  auto done = [&] { s.alive = false; s.blocking = false; };
  switch (file) {
    case LEATHER: case KNIGHT:  // defence, and attack
      switch (s.step) {
        case GROW:
          grow(16);
          if (file == LEATHER) size(36, 28); else size(48, 40);
          if (++s.t >= 32) next(s, SETTLE);
          break;
        case SETTLE: if (dim(s, 4)) next(s, FLARE); break;
        case FLARE:
          if (flare(s, 16)) { c.blessing = file == LEATHER ? blessing::DEFENCE : blessing::ATTACK; next(s, FADE); }
          break;
        default:
          if (file == LEATHER) {
            if (o.across > 2) o.down = std::max(0, o.down - 2);
            if (s.speed > 8) s.speed -= 8;
            s.a += 6;
            if (s.a > 0xC0) done();
          } else {
            if (o.down > 2) --o.down;
            s.a += 6;
            o.run += 4;
            s.speed -= 8;
            if (s.speed < 4) done();
          }
      }
      break;
    case AXE_LORD:  // his rider charges
      switch (s.step) {
        case GROW:
          grow(16);
          o.across = 16;
          o.down = s.scale * 32 / 256;
          s.a -= 12;
          if (s.a <= 0) { s.a = 0; s.param |= kEmblemShown; next(s, SETTLE); }
          break;
        case SETTLE:
          if (dim(s, 16)) {
            s.shade = 0;
            s.param &= ~kEmblemShown;
            send(ShotKind::RodKnight).pinned = false;
            s.blocking = false;
            next(s, FLARE);
          }
          break;
        case FLARE: s.speed += 8; if (s.speed >= 0x80) next(s, FADE, 4); break;
        default: if (--s.t <= 0) done();
      }
      break;
    case HERALD:  // a halo and sparks: against fire and thunder
      switch (s.step) {
        case GROW:
          if (grow(12)) {
            s.shade = 0;
            for (int i = 1; i < 24; ++i) send(ShotKind::RodRise, i);
            next(s, SETTLE);
          }
          size(36, 64);
          break;
        case SETTLE: if (dim(s, 10)) next(s, REST); break;
        case REST:
          if (s.t == 0x30) { send(ShotKind::RodHalo); c.blessing = blessing::FIRE; }
          if (++s.t == 0x70) { c.blessing = blessing::THUNDER; next(s, FLARE); }
          break;
        case FLARE: if (flare(s, 6, 0x130)) next(s, FADE); break;
        default: s.a += 3; s.b += 3; if (dim(s, 10)) done();
      }
      break;
    case DARK:  // the ground breaks up and flies
      switch (s.step) {
        case GROW: {
          const bool full = grow(6);
          o.across = 28;
          o.down = 56;
          if (s.a > 0) --s.a;
          if (s.scale >= 0x80) s.param |= kEmblemShown;
          if (s.t == 32) {
            for (int i = 0; i < 32; ++i) send(ShotKind::RodStone);
            box(s, 0x7F, 0x7F);
            s.blocking = false;
          }
          if (s.t >= 35 || full) no_box(s);
          ++s.t;
          s.turn = std::min(0xF8, s.turn + 3);
          if (full) { s.shade = 0; next(s, SETTLE); }
          break;
        }
        case SETTLE: if (dim(s, 10)) next(s, REST); break;
        case REST: if (++s.t == 0x70) next(s, FLARE); break;
        case FLARE: if (flare(s, 8)) next(s, FADE); break;
        default:
          s.turn = std::max(0, s.turn - 8);
          ++s.a;
          if (dim(s, 8)) done();
      }
      break;
    case GODDESS:  // against the dark
      if (s.step == GROW && s.t % 10 == 9) send(ShotKind::RodMist);
      switch (s.step) {
        case GROW: {
          const bool full = grow(12);
          o.across = s.scale * 16 / 256;
          o.down = (0x100 - s.scale) * 60 / 256 + 60;
          s.a = std::max(0, s.a - !(c.clock & 7) - !(c.clock & 1));
          ++s.t;
          if (full && !s.a) { s.param |= kEmblemShown; next(s, SETTLE); }
          break;
        }
        case SETTLE: if (dim(s, 10)) next(s, REST); break;
        case REST: if (++s.t == 0x40) { c.blessing = blessing::DARK; next(s, FLARE); } break;
        case FLARE: if (flare(s, 16)) { next(s, PART, 16); o.run = 0x20; } break;
        case PART: ++s.a; o.down += 2; dim(s, 16); if (--s.t <= 0) next(s, FADE, 0x40); break;
        default: dim(s, 16); if (--s.t <= 0) done();
      }
      break;
    case SHAMAN:  // stars gather round it: INT
      if (s.step <= FLARE && s.n++ % 22 == 0) c.sound(sfx::GLASS_SHARDS);
      switch (s.step) {
        case GROW:
          if (s.t++ == 0)
            for (int i = 0; i < 8; ++i) send(ShotKind::RodStar, i);
          if (grow(12)) { s.shade = 0; next(s, SETTLE); }
          size(28, 48);
          break;
        case SETTLE: if (dim(s, 10)) next(s, REST); break;
        case REST: if (++s.t == 0x30) next(s, FLARE); break;
        case FLARE: if (flare(s, 4)) { c.blessing = blessing::WITS; next(s, FADE); } break;
        default: s.a += 2; s.b += 2; if (dim(s, 8)) done();
      }
      break;
    default:  // SKULL: it spits a beam and is thrown back by it
      switch (s.step) {
        case GROW: if (grow(12)) { s.shade = 0; next(s, SETTLE); } size(32, 32); break;
        case SETTLE: if (dim(s, 10)) next(s, REST); break;
        case REST:
          if (s.t == 64) {
            send(ShotKind::RodBeam);
            s.blocking = false;
            s.vx = -FX(3.5) * dir(s);
            s.b = 0;
            s.turn = 0;
          } else if (s.t > 64) {
            const int shake = s.t < 128 ? int(c.clock & 1) : int(c.clock >> 1 & 1);
            s.y -= fx_from_int(shake - s.turn);
            s.turn = shake;
            s.x += s.vx;
            const fx slow = FX(22.0 / 128);
            s.vx = s.vx > 0 ? std::max(0, s.vx - slow) : std::min(0, s.vx + slow);
          }
          if (++s.t == 160) next(s, FLARE);
          break;
        case FLARE: if (flare(s, 16)) { next(s, FADE, 24); o.run = 0x20; } break;
        default: ++s.a; o.down += 2; dim(s, 10); if (--s.t <= 0) done();
      }
  }
}

void step_emblem(HandShot& s, HandShots& all, HandContext& c, const Emblem& e) {
  const int before = s.step;
  if (e.file == DARK) {  // it grows dark meanwhile, and the ground shakes
    if (s.step == CLOSE) s.turn += 2;
    if (s.turn > 0) all.fx.box(c.cam_x, c.cam_y, c.view_w, 240, grey(s.turn), blend_mode::SUB, -1);
  }
  if (e.file == GODDESS && (s.step == WAIT || s.step == CLOSE) && s.t % 10 == 1) {
    HandShot& m = child(all, c, s, ShotKind::RodMist);
    m.n = s.index;
    m.pinned = true;
  }
  if (open_up(s, c, 8)) {
    s.t = 0;
    s.param = kWavesShown;
    if (e.file == LEATHER || e.file == KNIGHT || e.file == HERALD || e.file == SHAMAN || e.file == SKULL) s.param |= kEmblemShown;
    s.a = e.file == AXE_LORD ? 0x120 : e.file == DARK || e.file == GODDESS ? 0x20 : 0;
    opened(s).run = e.file == LEATHER || e.file == KNIGHT || e.file == AXE_LORD ? 0x40 : 0x80;
    c.sound(e.sound);
  } else if (s.step >= GROW) {
    emblem_step(s, all, c, e.file);
  }
  if (e.file == DARK && before == WAIT && s.step == CLOSE) c.shake = std::max(c.shake, 2);
  if (!s.alive) return;
  draw_glow(s, all, c, s.step == CLOSE && !(s.t & 1) ? 2 : -1);
  if (s.step < GROW) { draw_shield(s, all, c, 0x3E, 0x110); return; }
  draw_emblem(s, all, c, e);
  s.angle += opened(s).run;
}

// The Iron Shield opens into a disc drawn round its middle: it empties from
// the middle out as its two spears fly.
void step_iron(HandShot& s, HandShots& all, HandContext& c) {
  int& inner = s.a;
  int& outer = s.b;
  if (open_up(s, c, 8)) {
    inner = 0;
    outer = 2;
    c.sound(sfx::MAGIC_WEAPON_APPEAR_B);
  } else {
    switch (s.step) {
      case GROW:
        spread_glow(s);
        outer += 2;
        inner += 2;
        if (outer >= 62) { outer = 62; s.shade = 0; next(s, SETTLE); }
        break;
      case SETTLE:
        inner -= 2;
        if (inner <= 0) {
          inner = 0;
          for (int i = 0; i < 2; ++i) {
            HandShot& p = child(all, c, s, ShotKind::RodSpear);
            p.index = i;
            p.pinned = true;
          }
          s.blocking = false;
          next(s, REST);
        }
        break;
      case REST: if (dim(s, 8)) next(s, FLARE, 0x40); break;
      case FLARE: if (--s.t <= 0) next(s, PART); break;
      case PART:
        s.speed = std::min(0x120, s.speed + 12);
        inner += 3;
        if (inner >= 54) { inner = 54; c.sound(sfx::TELEPORT_BANG_B); next(s, FADE); }
        break;
      case FADE: if (dim(s, 8)) { s.alive = false; return; } break;
      default: break;
    }
  }
  draw_glow(s, all, c, s.step == CLOSE && !(s.t & 1) ? 2 : -1);
  if (s.step < GROW) { draw_shield(s, all, c, 0x3E, 0x110); return; }
  const Sheet art = sheet(s, c);
  const int x = px(s), y = py(s), flip = dir(s);
  constexpr int kMidU = 0xC0, kMidV = 0x40, kArt = 62, kWedges = 16;
  for (int i = 0; i < kWedges; ++i) {
    int qx[4], qy[4], qu[4], qv[4];
    for (int k = 0; k < 4; ++k) {
      const int a = (i + (k < 2)) * 0x1000 / kWedges, r = k & 1 ? outer : inner, tr = k & 1 ? kArt : 0;
      qx[k] = x + ((icos(a) * r) >> 12);
      qy[k] = y - ((isin(a) * r) >> 12);
      qu[k] = kMidU + ((icos(a) * tr) >> 12) * flip;
      qv[k] = kMidV - ((isin(a) * tr) >> 12);
    }
    auto wedge = [&](int palette, int blend) -> FxPrim& {
      FxPrim& q = all.fx.quad(art.at(0, 0, 0, 0, palette), qx, qy, grey(128), blend, 2);
      std::copy(qu, qu + 4, q.u);
      std::copy(qv, qv + 4, q.v);
      return q;
    };
    if (s.step != FADE) wedge(weapon_palette(s, c, 0x111), 0);
    FxPrim& q = wedge(kWhite & 0x7FFF, blend_mode::ADD);
    const int now = light(i * 0x300 + s.angle, s.speed), then = light((i + 1) % kWedges * 0x300 + s.angle, s.speed);
    q.c[0] = q.c[2] = grey(0);
    q.c[1] = {then, then, 0};
    q.c[3] = {now, now, 0};
  }
  s.angle += 0xC0;
}

// One of its two spears: it hangs in the air, then goes round and round a
// point that flies ahead, wider and wider.
void step_spear(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    const bool under = ((s.left ? 1 : 0) ^ s.index) == 0;
    s.speed = under ? -0x100 : 0x100;
    s.angle = under ? 0x800 : 0;
    s.turn = under ? 0x200 : 0x600;
    s.radius = 0;
    s.shade = 0x100;
    s.t = 32;
    s.grains.resize(1);
    s.grains[0].x = s.x;
    s.grains[0].y = s.y;
    box(s, 16, 16);
    c.sound(sfx::MAGIC_SWITCH);
    s.step = 1;
  }
  s.shade = std::max(0, s.shade - 8);
  if (s.t > 0) {
    --s.t;
  } else {
    s.radius = std::min(0x280, s.radius + 0x18);
    s.turn += s.speed * 7 / 4;
    const int before = s.angle;
    s.angle += s.speed;
    if (((before ^ s.angle) & 0x1000) && s.index) c.sound(sfx::WEAPON_SCRAPE_ECHO);
    s.grains[0].x += FX(2.25) * dir(s);
  }
  s.x = s.grains[0].x + icos(s.angle) * s.radius;
  s.y = s.grains[0].y - isin(s.angle) * s.radius;
  if (s.t == 0 && off_screen(s, c, 64, 64, 64)) { s.alive = false; return; }
  const Sheet art = sheet(s, c);
  FxPrim whole = all.fx.patch(art.at(0, 0x30, 128, 32, weapon_palette(s, c, 0x112 + s.index)), px(s), py(s), 65, 12, s.turn, grey(128), 0, 2);
  constexpr int kBands = 16;
  for (int i = 0; s.shade > 0 && i < kBands; ++i) {
    int x[4], y[4];
    for (int k = 0; k < 4; ++k) {
      const int row = k & 2, along = i + (k & 1);
      x[k] = whole.x[row] + (whole.x[row + 1] - whole.x[row]) * along / kBands;
      y[k] = whole.y[row] + (whole.y[row + 1] - whole.y[row]) * along / kBands;
    }
    FxPrim& q = all.fx.quad(art.at(i * 8, 0x30, 8, 32, kWhite & 0x7FFF), x, y, grey(0), blend_mode::ADD, 2);
    q.c[0] = q.c[2] = grey(light(i * 0x300 + s.a, s.shade));
    q.c[1] = q.c[3] = grey(light((i + 1) % kBands * 0x300 + s.a, s.shade));
  }
  s.a += 0x80;
}

// The Axe Lord's rider: runs along the ground until something stops him.
void step_knight(HandShot& s, HandShots& all, HandContext& c) {
  const int d = dir(s);
  auto blocked = [&](int down) {
    const uint32_t e = tile(c, px(s) + 8 * d, py(s) + down);
    return (e & fx_bits::SOLID) && !(e & fx_bits::FLOOR_SLOPE);
  };
  Look k;
  k.w = 24;
  k.h = 40;
  if (s.step == 0) {
    s.vx = FX(1) * d;
    s.vy = 0;
    box(s, 8, 20);
    s.step = 1;
  }
  if (s.step == 3) {
    play(s, kChargeEnd);
    if (s.posed_out) { s.alive = false; return; }
    picture(all, s, c, s.frame, k);
    return;
  }
  if (s.step == 1) {  // in the air
    s.x += s.vx;
    s.y += s.vy;
    s.vy = std::min(FX(6), s.vy + FX(0.125));
  }
  const Collider under = classify(*c.room, px(s), py(s) + 25);
  bool stopped = s.hit != 0 || solid(c, px(s) + 8 * d, py(s) - 8);
  if (under.effects & fx_bits::SOLID) {
    s.y += fx_from_int(under.top);
    if (s.step == 1) { c.sound(sfx::STOMP_SOFT_A); s.step = 2; s.t = 0; }
  } else if (s.step == 2) {
    s.step = 1;
    s.vy = 0;
  }
  if (!(under.effects & fx_bits::FLOOR_SLOPE)) stopped = stopped || blocked(22) || blocked(8);
  if (s.step == 2) {
    fx pace = FX(2.5);
    const bool uphill = (under.effects & fx_bits::FLOOR_SLOPE) && bool(under.effects & fx_bits::RISES_LEFT) == s.left;
    if (uphill) pace = under.effects & fx_bits::GENTLER ? FX(2.25) : under.effects & fx_bits::GENTLE ? FX(2) : FX(1.25);
    s.vx = pace * d;
    if (s.t % 10 == 0) c.sound(sfx::STOMP_SOFT_A);
    if (!stopped) s.x += s.vx;
  }
  if (off_screen(s, c)) { s.alive = false; return; }
  play(s, kCharge);
  picture(all, s, c, s.frame, k);
  if (stopped) {
    c.sound(sfx::CANDLE_HIT);
    no_box(s);
    restart(s);
    s.step = 3;
  }
  if (stopped || s.t % 4 == 0) leave_ghost(all, c, s, 0x80, 2, 0x50, blend_mode::HALF);
  ++s.t;
}

// The Herald's sparks: up in a spiral, behind the emblem and before it. All
// of a spark's flight follows from `n`, the frames since it left the floor
// (below 0: still to leave, each four frames after the one before).
void step_rise(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kFlight = 63, kTurn = 32;  // frames in the air, and to go once round
  if (!s.step) {
    s.step = 1;
    s.a = fx_floor(s.x);
    s.y += FX(40);
    s.n = -std::max(1, s.param * 4);
    s.pose = rnd(c, 5);
    return;
  }
  const int risen = ++s.n;
  if (risen > kFlight) s.alive = false;
  if (risen <= 0 || !s.alive) return;
  const int round = ((risen + kTurn / 4) % kTurn) * (0x1000 / kTurn);
  const bool behind = round < 0x800;
  s.x = fx_from_int(s.a + (icos(round) >> 7));
  s.y -= FX(1.5);
  play(s, kSpark);
  Look k;
  k.layer = behind ? -1 : 2;
  k.scale_x = k.scale_y = 0xC0 - (isin(round) >> 5);
  picture(all, s, c, s.frame, k);
}

// A flat picture in space seen from in front: turned about the upright, then
// tipped towards the eye by `tip`; `away` px off, the eye `eye` px from the glass.
struct Seen { int x, y; };
Seen seen(int x, int y, int z, int spin, int tip, int away, int eye, int down = 0) {
  const int sx = (x * icos(spin) + z * isin(spin)) >> 12, sz = (z * icos(spin) - x * isin(spin)) >> 12;
  const int sy = ((y * icos(tip) - sz * isin(tip)) >> 12) + down;
  const int depth = std::max(1, ((y * isin(tip) + sz * icos(tip)) >> 12) + away);
  return {sx * eye / depth, sy * eye / depth};
}

// The Herald's halo, four quarters of one ring lying flat and turning as it rises.
void step_halo(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kTip = 0x80, kLean = 0xC0;
  if (s.step == 0) {
    s.y += FX(0x48);
    s.vy = -FX(0.875);
    s.shade = 0;
    s.step = 1;
  }
  s.y += s.vy;
  if (s.step == 1) { s.shade += 10; if (s.shade >= 0xF8) next(s, 2, 32); }
  else if (s.step == 2) { if (--s.t <= 0) s.step = 3; }
  else { s.shade -= 10; if (s.shade < 9) { s.alive = false; return; } }
  if (py(s) - c.cam_y < 16) { s.alive = false; return; }
  s.angle += 0x40;
  const Sheet art = sheet(s, c);
  for (int i = 0; i < 4; ++i) {
    int x[4], y[4];
    const int left = i & 1 ? 0 : -48, far = i & 2 ? 0 : 32;
    for (int k = 0; k < 4; ++k) {
      // First the ring itself leans a little, so that it wobbles as it turns.
      const int fx0 = left + (k & 1 ? 48 : 0), fz = far - (k & 2 ? 32 : 0);
      const int lx = (fx0 * icos(kLean)) >> 12, ly = (fx0 * isin(kLean)) >> 12;
      const int ty = ((ly * icos(kTip) - fz * isin(kTip)) >> 12) - 24, tz = (ly * isin(kTip) + fz * icos(kTip)) >> 12;
      const Seen p = seen(lx, ty, tz, s.angle, 0, 0x140, 0x200);
      x[k] = px(s) + p.x;
      y[k] = py(s) + p.y;
    }
    FxPrim& q = all.fx.quad(art.at(0x80, 0, 64, 64, weapon_palette(s, c, 0x113)), x, y, grey(s.shade), blend_mode::ADD, 2);
    if (kHaloArt.loaded())
      for (int k = 0; k < 4; ++k) { q.u[k] = kHaloArt[size_t(i * 8 + k * 2)]; q.v[k] = kHaloArt[size_t(i * 8 + k * 2 + 1)]; }
  }
}

// One of the Shaman's eight stars: in from the side to circle the emblem,
// and away again as it goes; each leaves its last four pictures behind it.
void step_star(HandShot& s, HandShots& all, HandContext& c) {
  int& out = s.a;
  int& down = s.b;
  if (s.step == 0) {
    out = 0xA0;
    down = 0x60;
    s.t = rnd(c, 15);
    s.angle = s.param << 9;
    s.step = 1;
  }
  s.angle += 0x28;
  const HandShot* shield = nullptr;
  for (const HandShot& o : all.shots)
    if (o.alive && o.kind == ShotKind::RodShield && o.index == s.n) shield = &o;
  if (s.step == 1) {
    if (s.t > 0) --s.t;
    else { out = std::max(0, out - 6); down = std::max(0, down - 6); }
    if (!shield || shield->step == FADE) next(s, 2, rnd(c, 16));
  } else if (s.t > 0) {
    --s.t;
  } else {
    out += 6;
    down -= 6;
    if (down < -0x80) { s.alive = false; return; }
  }
  const Sheet art = sheet(s, c);
  auto draw = [&](int spin, int away_x, int away_y) {
    int x[4], y[4];
    for (int k = 0; k < 4; ++k) {
      const Seen p = seen((k & 1 ? 56 : 8) + away_x, (k & 2 ? 28 : -28) + away_y, 0, spin, -0x100, 0x180, 0x280, 16);
      x[k] = px(s) + p.x;
      y[k] = py(s) + p.y;
    }
    const int side = spin & 0xFFF;
    FxPrim& q = all.fx.quad(art.at(0x50, 0, 48, 56, weapon_palette(s, c, 0x112)), x, y, grey(128), blend_mode::QUARTER,
                            side > 0x900 && side < 0xF00 ? 2 : -1);
    if (kStarArt.loaded())
      for (int k = 0; k < 4; ++k) { q.u[k] = kStarArt[size_t(k * 2)]; q.v[k] = kStarArt[size_t(k * 2 + 1)]; }
  };
  draw(s.angle, out, down);
  if (s.grains.size() < 4) s.grains.resize(4);
  for (const HandShot::Grain& g : s.grains)
    if (g.c && out > 0) draw(g.a, g.b, g.c - 0x1000);
  HandShot::Grain& g = s.grains[size_t(s.age >> 1) & 3];
  g.a = s.angle;
  g.b = out;
  g.c = down + 0x1000;
}

// The Goddess's veils: they swell and turn, drifting round above her.
void step_mist(HandShot& s, HandShots& all, HandContext& c) {
  const HandShot* shield = nullptr;
  for (const HandShot& o : all.shots)
    if (o.alive && o.kind == ShotKind::RodShield && o.index == s.n) shield = &o;
  if (s.step == 0) {
    s.x += fx_from_int(rnd(c, 160) - 80);
    s.y += fx_from_int(rnd(c, 192) - 64);
    s.scale = 0;
    s.shade = 0x80;
    s.b = rnd(c, 4) ? 2 : -1;
    s.t = rnd(c, 8) + 8;
    s.speed = rnd(c, 16) - 8;
    if (s.speed >= 0) ++s.speed;
    s.angle = rnd(c, 0x1000);
    s.step = 1;
  }
  if (s.step == 1) { s.scale += 8; if (s.t <= 0) next(s, 2, rnd(c, 64) + 0x60); }
  else if (s.step == 2) { s.scale += 2; if (s.t <= 0) s.step = 3; }
  else { s.shade -= 6; if (s.shade < 7) { s.alive = false; return; } }
  --s.t;
  s.angle += 0x40;
  if (!(s.t & 3)) {
    if (shield) {
      const int tx = px(*shield) + ((icos(s.angle) * 48) >> 12), ty = py(*shield) - 32 - ((isin(s.angle) * 64) >> 12);
      aim(s, angle_to(s, tx, ty), FX(0.5));
    } else {
      s.vx = s.vy = 0;
      s.step = 3;
    }
  }
  move(s);
  s.turn += s.speed;
  all.fx.patch(sheet(s, c).at(0, 0x28, 96, 88, weapon_palette(s, c, 0x112)), px(s), py(s), 51 * s.scale / 256, 43 * s.scale / 256, s.turn,
               grey(s.shade), blend_mode::ADD, s.b);
}

// A piece of the ground the Dark Shield tears up: creeps out of the floor,
// trembles, then shoots up faster and faster.
void step_ground(HandShot& s, HandShots& all, HandContext& c) {
  const HandShot* shield = nullptr;
  for (const HandShot& o : all.shots)
    if (o.alive && o.kind == ShotKind::RodShield && o.index == s.n) shield = &o;
  const bool big = s.param >= 8;
  if (s.step == 0) {
    s.param = rnd(c, 16);
    s.a = c.cam_x + 4 + rnd(c, c.view_w - 8);
    s.x = fx_from_int(s.a);
    s.y = fx_from_int(c.cam_y + 0xD8 + rnd(c, 64));
    s.left = rnd(c, 2);
    s.vy = -(s.param * FX(3.0 / 16) + FX(3));
    s.speed = -(s.param * 0x100 + 0x900);
    s.radius = 0;
    box(s, 0x40, 0x40);
    s.step = 1;
    return;
  }
  if (s.step == 1) {
    s.y += s.vy / 16;
    if (!shield || shield->step > SETTLE) next(s, 2, rnd(c, 48) + 10);
  } else {
    s.x = fx_from_int(s.a + (s.t & 1));
    if (s.step == 2) {
      s.y += s.vy / 32;
      if (--s.t <= 0) { s.vy /= 32; c.sound(sfx::START_SLAM_A); s.step = 3; }
    } else {
      s.y += s.vy;
      s.vy += s.speed;
      const int y = py(s) - c.cam_y;
      if (y < 0x80) { s.radius += 2; s.speed -= FX(0.125); }
      if (y < -0x40) { s.alive = false; return; }
    }
  }
  const int size = big ? s.param : s.param + 8;
  const int across = size * (big ? 16 : 8) / 10, up = size * (big ? 24 : 16) / 10;
  const int x = px(s), y = py(s), d = dir(s);
  FxPrim& q = all.fx.quad(big ? sheet(s, c).at(0x60, 0, 32, 48, weapon_palette(s, c, 0x120)) : sheet(s, c).at(0x50, 0, 16, 32, weapon_palette(s, c, 0x120)),
                          {x - across * d, x + across * d, x - across * d, x + across * d},
                          {y - up, y - up, y + up + s.radius, y + up + s.radius}, grey(128), 0, big ? 2 : -1);
  q.c[2] = q.c[3] = grey(big ? 128 - (15 - s.param) * 12 : 128 - (7 - s.param) * 15);  // darker towards the foot, the smaller the more
}

// The Medusa Shield keeps its own shape: its eyes open, and two rays leap out.
void step_medusa(HandShot& s, HandShots& all, HandContext& c) {
  const int was = s.step;
  if (s.step <= RISE) {
    open_up(s, c, 8);
  } else if (s.step == WAIT) {
    if (--s.t <= 0) { restart(s); s.step = CLOSE; }
  } else if (s.step == CLOSE) {
    spread_glow(s);
    if (s.radius >= 160) {
      s.shade = 0;
      for (int i = 0; i < 2; ++i) child(all, c, s, ShotKind::RodLaser).param = i;
      s.blocking = false;
      next(s, REST, 80);
    }
  } else if (s.step == REST) {
    if (s.t == 64) { restart(s); s.a = 1; }
    if (--s.t <= 0) s.step = FADE;
  } else {
    s.scale -= 12;
    if (s.scale < 0) { s.alive = false; return; }
  }
  if (was != RISE) play(s, s.step == WAIT || s.a ? kEyesShut : kStare);
  draw_glow(s, all, c, -1);
  draw_shield(s, all, c, was == RISE || !s.frame ? 0x3E : s.frame, 0x110, 1);
}

// A ray: it coils through the air after an enemy, a ribbon behind it. The
// coil comes towards us and goes away again, which sets its width.
void step_laser(HandShot& s, HandShots& all, HandContext& c) {
  constexpr size_t kLinks = 19;  // edges of the ribbon's 18 pieces
  int& coil = s.a;
  int& near = s.b;
  if (s.step == 0) {
    s.pinned = true;
    s.x += fx_from_int(s.param ? 14 : 6) * dir(s);
    s.angle = s.left ? 0x100 + (s.param << 9) : 0x700 - (s.param << 9);
    s.speed = 0x50;
    coil = 0x400;
    near = 0;
    s.n = 0x300;
    s.target = all.find_target(c);
    HandShot::Grain g;
    g.x = s.x; g.y = s.y; g.a = s.angle; g.b = 8;
    s.grains.push_back(g);
    c.sound(sfx::BIBLE_SCRAPE);
    s.step = 1;
  } else {
    if ((coil & 0x800) && !(s.radius & 0x800) && !off_screen(s, c, 32, 0, 16)) c.sound(sfx::BIBLE_SCRAPE);
    s.radius = coil;
    // Past the screen's edge, or with its prey gone, it flies straight on.
    const int over_x = px(s) - c.cam_x, over_y = py(s) - c.cam_y;
    const bool lost = (s.target && !target_of(s, c)) || over_x > c.view_w + 32 || over_x < -32 || over_y > 240 || over_y < 0;
    if (!lost) s.angle = turn_to(s.angle & 0xFFF, way_to_target(s, c), s.speed);
    s.speed = std::min(0x100, s.speed + 8);
    coil -= 0x58;
    near -= isin(coil) * 16;
    const int pace = std::abs(icos(coil)) - int(int64_t(s.n) * near / 0x10000);
    if (s.n > 0) --s.n;
    s.x += ((icos(s.angle) * pace) >> 7) * 3;
    s.y -= ((isin(s.angle) * pace) >> 7) * 3;
  }
  const int sx = px(s) - c.cam_x, sy = py(s) - c.cam_y;
  if (sx < -0x200 || sx > c.view_w + 0x100 || sy < -0xC0 || sy > 0x1A0 || s.age > 600) { s.alive = false; return; }
  if (!(c.clock & 1)) child(all, c, s, ShotKind::LaserHit).pinned = true;
  HandShot::Grain g;
  g.x = s.x;
  g.y = s.y - fx_from_int(near >> 15);
  g.a = s.angle;
  g.b = near > 0 ? std::max(1, 8 - (near >> 16)) : std::min(16, 8 - (near >> 19));
  s.grains.push_back(g);
  if (s.grains.size() > kLinks) s.grains.erase(s.grains.begin());
  auto edge = [&](const HandShot::Grain& at, int side, int& x, int& y) {
    const int a = at.a + side * 0x400;
    x = fx_floor(at.x) + ((icos(a) * at.b) >> 12);
    y = fx_floor(at.y) - ((isin(a) * at.b) >> 12);
  };
  const int links = int(s.grains.size()) - 1;
  const Sheet art = sheet(s, c);
  for (int i = 0; i < links; ++i) {
    int x[4], y[4];
    for (int k = 0; k < 4; ++k) edge(s.grains[size_t(i + (k & 1))], k & 2 ? -1 : 1, x[k], y[k]);
    const int from = 96 * i / links, to = 96 * (i + 1) / links;
    all.fx.quad(art.at(from, 0x30, to - from, 16, weapon_palette(s, c, 0x111)), x, y, grey(128), blend_mode::ADD, 2);
  }
}

// What strikes along a ray's or a dragon's way.
void step_mark(HandShot& s) {
  if (s.step == 0) {
    const bool ray = s.kind == ShotKind::LaserHit;
    box(s, ray ? 6 : 14, ray ? 6 : 14);
    s.t = ray ? 6 : 10;
    s.step = 1;
  } else if (--s.t <= 0) {
    s.alive = false;
  }
}

// The skull's beam: a black ball swells at its mouth, then light bursts from
// it to the screen's edge.
void step_beam(HandShot& s, HandShots& all, HandContext& c) {
  const HandShot* skull = nullptr;
  for (const HandShot& o : all.shots)
    if (o.alive && o.kind == ShotKind::RodShield && o.index == s.n) skull = &o;
  if (!skull) { s.alive = false; return; }
  const int d = dir(s);
  int& r = s.radius;
  s.x = skull->x + fx_from_int(24) * d;
  if (s.step == 0) {
    r += 2;
    if (r >= 32) { r = 32; c.sound(sfx::FIREBALL_SHOT_A); next(s, 1, 0x40); }
  } else if (s.step == 1) {
    const int reach = std::max(2, (s.left ? px(s) - c.cam_x + 24 : c.cam_x + c.view_w + 24 - px(s)) / 2);
    box(s, reach, 16, reach);
    if (--s.t <= 0) { no_box(s); s.step = 2; }
  } else {
    r -= 8;
    if (r < 0) { s.alive = false; return; }
  }
  const int x = px(s), y = py(s);
  const int bx[4] = {x - r * d, x + r * d, x - r * d, x + r * d}, by[4] = {y - r, y - r, y + r, y + r};
  if (s.step == 0) {
    all.fx.quad(page(0x1A, 0, 192, 64, 64, kBlack), bx, by, grey(128), 0, 2);
    return;
  }
  const int palette = weapon_palette(s, c, 0x114 + (c.clock >> 1 & 1));
  const Sheet art = sheet(s, c);
  lay(all.fx.quad(art.at(64, 64, 64, 64, palette), bx, by, grey(128), blend_mode::ADD, 2), 64, 64, 64, 64);
  const int far = s.left ? c.cam_x - 16 : c.cam_x + c.view_w + 16, h = r / 2;
  lay(all.fx.quad(art.at(80, 56, 32, 8, palette), {x + r * d, far, x + r * d, far}, {y - h, y - h, y + h, y + h}, grey(128),
                  blend_mode::ADD, 2), 80, 56, 32, 8);
}

// The Fire Shield turns into a dragon's head and breathes three of them.
void step_fire(HandShot& s, HandShots& all, HandContext& c) {
  if (open_up(s, c, 8)) {
    restart(s);
    s.t = 32;
    c.sound(sfx::TRANSFORM);
  } else if (s.step == GROW) {
    spread_glow(s);
    s.scale = std::min(0x100, s.scale + 16);
    if (--s.t <= 0) {
      s.shade = 0;
      c.sound(sfx::FIREBALL_SHOT_A);
      for (int i = 0; i < 3; ++i) {
        HandShot& p = child(all, c, s, ShotKind::RodDragon);
        p.param = i;
        p.t = i * 6;
        p.pinned = true;
      }
      s.blocking = false;
      next(s, REST, 24);
    }
  } else if (s.step == REST) {
    if (--s.t <= 0) s.step = FADE;
  } else if (s.step == FADE) {
    s.scale -= 16;
    if (s.scale <= 0) { s.alive = false; return; }
  }
  draw_glow(s, all, c, -1);
  if (s.step < GROW) {
    draw_shield(s, all, c, 0x3E, 0x110 + (kDragonShield.loaded() ? kDragonShield[c.clock / 2 % 5] : 0));
  } else {
    play(s, kDragonOpen);
    draw_shield(s, all, c, s.frame ? s.frame : 0x3F, 0x110, 2);
  }
}

// A dragon: a head that loops about and then winds off in a widening curl,
// and nineteen joints that follow where it went, two frames apart.
void step_dragon(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kJoints = 20, kApart = 2;
  if (s.t > 0) { --s.t; return; }  // the three leave one after another
  int& bend = s.a;
  int& swell = s.b;      // its size and speed throb with this
  if (s.step == 0) {
    s.angle = (s.left ? 0x800 : 0) + s.param * 0x540;
    bend = swell = 0xC00;
    s.speed = 0x70;
    s.shade = 0x100;     // how much
    s.radius = 0x40;     // the head's size
    box(s, 20, 20);
    s.step = 1;
  } else {
    swell += 0x80;
    s.shade = std::max(0, s.shade - 4);
    const int pace = isin(swell) / 2 + 0x1000;
    s.x += ((icos(s.angle) * s.speed) >> 12) * pace;
    s.y -= ((isin(s.angle) * s.speed) >> 12) * pace;
    s.angle += s.left ? -(bend >> 4) : bend >> 4;
    if (s.step == 1) {
      bend -= 40;
      if (swell > 0x1400) s.step = 2;
    } else if (s.step == 2) {
      bend -= 80;
      s.speed -= 4;
      if (s.speed < 0x40) s.step = 3;
    } else {
      swell -= 0x60;
      bend -= 48;
      const int x = px(s) - c.cam_x, y = py(s) - c.cam_y;
      if (x < -288 || x > c.view_w + 32 || y < 0 || y > 256) bend = 0;
      s.speed += 2;
      // Each joint cries as it comes through this point; the last ends it.
      if (!s.param && s.n < kJoints * kApart && s.n++ % kApart == 0) c.sound(sfx::FIREBALL_SHOT_A);
      if (s.speed > 0x100) { s.alive = false; return; }
    }
    s.radius = std::min(0x100, s.radius + 2);
  }
  HandShot::Grain now;
  now.x = s.x;
  now.y = s.y;
  now.a = s.angle;
  now.b = 0x1000 + isin(swell) * s.shade / 256;  // its thickness
  s.grains.insert(s.grains.begin(), now);
  if (s.grains.size() > size_t(kJoints * kApart)) s.grains.pop_back();
  child(all, c, s, ShotKind::DragonHit).pinned = true;

  const Sheet art = sheet(s, c);
  const int palette = weapon_palette(s, c, 0x110 + (kDragonBody.loaded() ? kDragonBody[c.clock / 2 % 10] : 10));
  auto joint = [&](int i) -> const HandShot::Grain& { return s.grains[std::min(size_t(i * kApart), s.grains.size() - 1)]; };
  auto off = [&](const HandShot::Grain& from, int a, int r, int& x, int& y) {
    x = fx_floor(from.x) + ((icos(a) * r) >> 12);
    y = fx_floor(from.y) - ((isin(a) * r) >> 12);
  };
  auto thick = [&](int i) { return (i == kJoints - 1 ? 0 : i == kJoints - 2 ? 10 : 20) * joint(i).b / 4096; };
  for (int i = kJoints - 2; i >= 1; --i) {
    int x[4], y[4];
    for (int k = 0; k < 4; ++k) {
      const int at = i + (k >> 1);
      off(joint(at), joint(at).a + (k & 1 ? 0x400 : -0x400), thick(at), x[k], y[k]);
    }
    all.fx.quad(art.at(0x50, 8, 48, 40, palette), x, y, grey(128), 0, 2);
  }
  const int r = s.radius * 54 / 256 * joint(0).b / 4096;
  static constexpr int kCorner[4] = {-0x199, 0x199, 0x999, 0x667};
  int x[4], y[4];
  for (int k = 0; k < 4; ++k) off(joint(1), joint(0).a + kCorner[k], r, x[k], y[k]);
  FxPrim& q = all.fx.quad(art.at(0, 0x30, 88, 64, palette), x, y, grey(128), 0, 2);
  const int us[4] = {0, 0, 88, 88}, vs[4] = {0x30, 0x70, 0x30, 0x70};
  std::copy(us, us + 4, q.u);
  std::copy(vs, vs + 4, q.v);
}

// One of the Alucard Shield's eleven cards, by its place on the page.
void draw_card(HandShot& s, HandShots& all, HandContext& c, int i, int left, int top, int right, int bottom) {
  const size_t at = size_t(i) * 4;
  const int u = kCardArt.loaded() ? kCardArt[at] : i % 5 * 24, v = kCardArt.loaded() ? kCardArt[at + 1] : 0x30;
  const int w = kCardArt.loaded() ? kCardArt[at + 2] + 1 - u : 24, h = kCardArt.loaded() ? kCardArt[at + 3] + 1 - v : 32;
  all.fx.quad(sheet(s, c).at(u, v, w, h, weapon_palette(s, c, 0x111 + i)), {left, right, left, right}, {top, top, bottom, bottom}, grey(128), 0, 2);
}

// Eleven cards circle over him, draw in, and stretch into a coloured
// curtain; from then on the shield itself strikes.
void step_alucard(HandShot& s, HandShots& all, HandContext& c) {
  int& circle = s.n;        // how wide the cards go round
  int& turning = s.b;       // how fast
  int& card = s.a;          // their size
  int& flat = s.speed;      // the circle's height against its width
  int& height = s.turn;     // the curtain's
  const int before = s.step;
  if (s.age == 0) s.grains.resize(CARDS);
  if (open_up(s, c, 0x40)) {
    s.t = 32;
  } else if (s.step == GROW) {
    spread_glow(s);
    card -= 2;
    flat = std::max(0x80, flat - 2);
    s.angle += ++turning;
    turning += 4;
    s.angle += turning;
    if (--s.t <= 0) {
      for (HandShot::Grain& g : s.grains) { g.a = rnd(c, 16) + 1; g.b = 2; }
      c.sound(sfx::TELEPORT_BANG_B);
      s.step = FLARE;
    }
  } else if (s.step == FLARE) {
    height += 12;
    if (height > 0xEC) {
      c.blink = true;
      next(s, FADE, 32);
    }
  } else if (s.step == FADE) {
    if (--s.t <= 0) { c.blessing = blessing::SHIELD_POWER; s.alive = false; s.blocking = false; return; }
  }
  if (s.age == 0) {
    circle = 0x78;
    turning = 0x40;
    flat = 0x100;
  } else if (before == RISE) {
    card = s.scale;
    s.angle += turning;
    circle -= 3;
  } else if (before == WAIT) {
    if (turning > 0) --turning;
    s.angle += turning;
    if (s.step == CLOSE) c.sound(sfx::TRANSFORM);
  } else if (before == CLOSE) {
    card -= 2;
    flat -= 2;
    turning += 3;
    s.angle += turning;
    --circle;
  }
  draw_glow(s, all, c, s.step == CLOSE && !(s.t & 1) ? 2 : -1);
  if (s.step < GROW) draw_shield(s, all, c, 0x3E, 0x110);
  const int x = fx_floor(c.player->x) - (c.player->facing_left ? -28 : 28), y = fx_floor(c.player->y) - 48;
  std::array<int, CARDS> cx{}, cy{};
  for (int i = 0; i < CARDS; ++i) {
    const int a = s.angle + i * 0x1000 / CARDS;
    HandShot::Grain& g = s.grains[size_t(i)];
    if (s.step < FLARE) {
      g.x = x + ((icos(a) * circle) >> 12);
      g.y = y - ((isin(a) * (circle * flat / 256)) >> 12);
      g.vx = card * 12 / 256;
      g.vy = card * (i == 6 ? 12 : 16) / 256;
    } else if (g.b == 2) {  // it narrows and shoots up and down
      if (g.vx > 0) --g.vx;
      g.vy += 12;
      if (g.vy > 240) g.b = 3;
    }
    cx[size_t(i)] = g.x;
    cy[size_t(i)] = g.y;
    if (g.b != 3 && g.vx > 0) draw_card(s, all, c, i, g.x - g.vx, g.y - g.vy, g.x + g.vx, g.y + g.vy);
  }
  if (s.step < FLARE) return;
  const int gone = s.step == FADE ? (32 - s.t) * 4 : 0;
  auto colour = [&](int i) -> FxColour {
    const size_t at = size_t(i % CARDS) * 4;
    auto part = [&](size_t k) {
      const int v = kCardColours.loaded() ? kCardColours[at + k] : 64;
      return v > 8 ? std::max(5, v - gone) : v;
    };
    return {part(0), part(1), part(2)};
  };
  for (int i = 0; i < CARDS; ++i) {
    const size_t a = size_t(i), b = size_t((i + 1) % CARDS);
    all.fx.shade({cx[a], cx[b], cx[a], cx[b]}, {cy[a] - height, cy[b] - height, cy[a] + height, cy[b] + height},
                 {colour(i), colour(i + 1), colour(i), colour(i + 1)}, blend_mode::ADD, 2);
  }
}

// The cards fly out of the shield again as its power ends.
void step_cards(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    s.pinned = true;
    s.grains.resize(CARDS);
    for (HandShot::Grain& g : s.grains) {
      g.x = c.player->x;
      g.y = c.player->y - FX(8);
      g.vx = rnd_fx(c, FX(3)) - FX(1.5);
      g.vy = -FX(2) - rnd_fx(c, FX(2));
      g.a = rnd(c, 16) + 1;
      g.b = g.c = 0;
    }
    s.scale = 0x20;
    s.t = 0;
    s.step = 1;
  }
  ++s.t;
  s.scale = std::min(0xC0, s.scale + 16);
  if (s.t > 32 && s.t < 57 && s.t % 4 == 0) c.sound(sfx::WEAPON_SWISH_C);
  if (s.t >= 128) { s.alive = false; return; }
  for (int i = 0; i < CARDS; ++i) {
    HandShot::Grain& g = s.grains[size_t(i)];
    int across = s.scale * 12 / 256, up = s.scale * (i == 6 ? 12 : 16) / 256;
    if (s.t <= 32) {
      g.x += g.vx;
      g.y += g.vy;
      g.vy += FX(0.125);
    } else if (--g.a < 0) {
      ++g.b;  // frames since it shot upwards
    }
    across = std::max(1, across - g.b);
    const int x = fx_floor(g.x), y = fx_floor(g.y), foot = y + up - 6 * g.b;
    if (foot < c.cam_y) continue;
    draw_card(s, all, c, i, x - across, y - up - 18 * g.b, x + across, foot);
  }
}

// The Alucart Shield's: nothing at all, and he wonders.
void step_alucart(HandShot& s, HandShots& all, HandContext& c) {
  const int before = s.step;
  if (open_up(s, c, 0x40)) s.t = 32;
  else if (s.step == GROW) { spread_glow(s); if (--s.t <= 0) next(s, REST, 0x28); }
  else if (s.step == REST && --s.t <= 0) { s.alive = false; return; }
  if (before == WAIT && s.step == CLOSE) c.sound(sfx::TRANSFORM);
  draw_glow(s, all, c, s.step == CLOSE && !(s.t & 1) ? 2 : -1);
  if (s.step < GROW) draw_shield(s, all, c, 0x3E, 0x110);
  if (s.step != REST) return;
  const int x = fx_floor(c.player->x) + (c.player->facing_left ? 2 : -6), y = fx_floor(c.player->y) - 34;
  all.fx.quad(page(0x1E, 0x78, 8, 8, 8, 0x190), {x, x + 8, x, x + 8}, {y, y, y + 8, y + 8}, grey(128), 0, 2);
}

void step_shield(HandShot& s, HandShots& all, HandContext& c) {
  const WeaponData::Equip* record = c.weapons->equip(s.item);
  const int file = record ? record->weapon / WeaponData::PER_FILE : 0;
  if (const Emblem* e = emblem_of(file)) step_emblem(s, all, c, *e);
  else if (file == IRON) step_iron(s, all, c);
  else if (file == MEDUSA) step_medusa(s, all, c);
  else if (file == FIRE) step_fire(s, all, c);
  else if (file == ALUCARD) step_alucard(s, all, c);
  else step_alucart(s, all, c);
  if (!s.alive) s.blocking = false;
}

// The Heart Refresh: a great heart gathers out of waves of light high on the
// screen, hangs there, and another swells from it and fades: 500 hearts.
void step_heart(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kBands = 16;
  int& strength = s.speed;
  int& push = s.a;
  int& faster = s.b;
  bool whole = false, swelling = false;
  switch (s.step) {
    case 0:
      strength = 0;
      push = 0x180;
      s.blocking = true;
      c.sound(sfx::TRANSFORM_3X);
      s.step = 1;
      break;
    case 1:
      strength = std::min(0x100, strength + 4);
      push -= push >= 0x40 ? 4 : 1;
      if (push < 0) {
        push = 0;
        c.flash = 16;
        c.flash_colour = {0x3F, 0x3F, 0x3F};
        next(s, 2, 32);
      }
      break;
    case 2:
      whole = true;
      if (--s.t <= 0) { s.scale = 0; s.shade = 0x80; faster = 10; s.step = 3; }
      break;
    default:
      whole = s.step == 3;
      swelling = true;
      s.scale += faster;
      faster += 2;
      if (s.scale > 0x200) s.shade = std::max(0, s.shade - 1);
      if (s.step == 3) {
        if (s.scale > 0x380) { c.hearts += 500; c.sound(sfx::TELEPORT_BANG_B); s.step = 4; }
        break;
      }
      strength -= 3;
      push += 6;
      if (strength < 0) { s.alive = false; s.blocking = false; return; }
  }
  const Sheet art = sheet(s, c);
  const int middle = c.cam_x + c.view_w / 2, left = middle - 64, top = c.cam_y + (s.step >= 2 ? 56 : 64), high = s.step >= 2 ? 72 : 64;
  for (int i = 0; i < kBands; ++i) {
    // Before it is whole, its light is half of a smaller heart and its mirror image.
    FxList::Page piece = s.step >= 2 ? art.at(i * 8, 0, 8, 72, weapon_palette(s, c, 0x110))
                         : i == 0 || i == kBands - 1 ? art.at(0x7A, 0x48, 2, 56, weapon_palette(s, c, 0x110))
                                                     : i < kBands / 2 ? art.at(0x47 + (7 - i) * 8, 0x48, -8, 56, weapon_palette(s, c, 0x110))
                                                     : art.at(0x40 + (i - 8) * 8, 0x48, 8, 56, weapon_palette(s, c, 0x110));
    const int now = i * 0x100 + s.angle, then = (i + 1) % kBands * 0x100 + s.angle;
    const int y0 = top + wave(now, push), y1 = top + wave(then, push), x = left + i * 8;
    FxPrim& q = all.fx.quad(piece, {x, x + 8, x, x + 8}, {y0, y1, y0 + high, y1 + high}, grey(128), whole ? 0 : blend_mode::ADD, 2);
    if (whole) continue;
    q.c[0] = q.c[2] = grey(light(now, strength));
    q.c[1] = q.c[3] = grey(light(then, strength));
  }
  s.angle += 0x40;
  if (!swelling || s.shade <= 0) return;
  const int r = (0xB50 * s.scale) >> 16, y = c.cam_y + 0x68;
  all.fx.quad(art.at(0, 0x48, 56, 56, weapon_palette(s, c, 0x111)), {middle - r, middle + r, middle - r, middle + r},
              {y - r, y - r, y + r, y + r}, grey(s.shade), blend_mode::ADD, 2);
}

// A blessing takes hold: rings of coloured light run over him one after
// another, and he flashes. The potions' effect in the original, whose cues
// (when, what, which colours) are rows of a table on your disc.
constexpr int kCueRow = 28, kCueWhat = 8, kCueLook = 16, kCueDoes = 24, kRing = 0x35, kOutline = 0x28, kFlash = 0x2C, kEnd = 0xFF;
constexpr int kDrink = 0x100;  // a drink's own number, not a blessing's
int cue_row(int which) {
  if (which >= kDrink) return which - kDrink;
  switch (which) {
    case blessing::DEFENCE: return 8;
    case blessing::ATTACK: return 7;
    case blessing::WITS: return 6;
    case blessing::FIRE: return 9;
    case blessing::THUNDER: return 10;
    default: return 15;
  }
}
void step_blessing(HandShot& s, HandShots& all, HandContext& c) {
  const size_t row = size_t(cue_row(s.param) * kCueRow);
  if (!kCues.loaded()) { s.alive = false; return; }
  if (s.age == 0) { s.t = kCues[row]; c.sound(sfx::TRANSFORM); }
  if (--s.t > 0) return;
  const size_t cue = row + size_t(s.n++);
  const int what = kCues[cue + kCueWhat];
  if (what == kRing) child(all, c, s, ShotKind::BlessingRing).param = kCues[cue + kCueLook];
  if (what == kOutline) { c.sound(sfx::UI_MP_FULL); c.outlines.push_back(kCues[cue + kCueLook]); }
  if (what == kFlash) c.shimmers.push_back(kCues[cue + kCueLook]);
  s.t = kCues[cue + 1];
  if (s.t == kEnd || s.n >= 6) {
    const int does = kCues[row + kCueDoes];  // (health coming back has a sound of its own)
    if (does < drink::ANTIVENOM || does <= drink::UNCURSE || does == drink::MANNA) c.sound(sfx::MAGIC_WEAPON_APPEAR_A);
    if (does < drink::ANTIVENOM) c.given.push_back(does);
    s.alive = false;
  }
}

// One ring: closing on him from outside, or spreading out from him.
void step_ring(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kSides = 16, kUnit = 32;
  const bool spreading = s.param & 0x40;
  int& wide = s.a;    // the outer edge across and down, 256 = 32 px
  int& tall = s.b;
  int& in_wide = s.scale;  // the inner edge
  int& in_tall = s.radius;
  if (s.age == 0) {
    wide = tall = spreading ? 0x40 : 0x280;
    in_wide = in_tall = spreading ? 0 : 0x240;
    s.shade = 0xC0;
  } else if (spreading) {
    if (s.step == 0) {
      in_tall += 9; in_wide += 6; tall += 3; wide += 2;
      if (in_tall > 0x200) { in_tall = 0x200; s.step = 1; }
    } else if ((s.shade -= 4) < 0) {
      s.alive = false;
    }
  } else if (s.step == 0) {
    in_tall = in_wide = std::max(0, in_tall - 10);
    wide -= 5; tall -= 5;
    if (!in_tall) next(s, 1, 32);
  } else {
    wide -= 6; tall -= 3;
    if (s.t > 0) --s.t;
    else if ((s.shade -= 12) < 0) s.alive = false;
  }
  if (!s.alive) return;
  s.angle += 0x40;
  const size_t look = size_t((s.param & 0x3F) * 6);
  if (!kLights.loaded() || look + 6 > kLights.size()) return;
  const int x = fx_floor(c.player->x), y = fx_floor(c.player->y);
  auto part = [&](int i, int channel) {
    const int a = s.angle + i * kLights[look + 5] + (channel ? kLights[look + size_t(channel) - 1] : 0);
    return ((isin(a) + 0x1000) >> 7) * s.shade / std::max<int>(1, kLights[look + 2 + size_t(channel)]);
  };
  auto lit = [&](int i) -> FxColour { return {part(i, 0), part(i, 1), part(i, 2)}; };
  auto across = [&](int i, int r) { return x + ((icos(i * 0x1000 / kSides) * kUnit) >> 12) * r / 256; };
  auto down = [&](int i, int r) { return y - ((isin(i * 0x1000 / kSides) * kUnit) >> 12) * r / 256; };
  for (int i = 0; i < kSides; ++i) {
    int ox[2], oy[2], ix[2], iy[2], mx[2], my[2];
    for (int k = 0; k < 2; ++k) {
      ox[k] = across(i + k, wide); oy[k] = down(i + k, tall);
      ix[k] = across(i + k, in_wide); iy[k] = down(i + k, in_tall);
      mx[k] = (ox[k] + ix[k]) / 2; my[k] = (oy[k] + iy[k]) / 2;
    }
    const FxColour from = lit(i), to = lit(i + 1), dark = grey(0);
    all.fx.shade({ox[0], ox[1], mx[0], mx[1]}, {oy[0], oy[1], my[0], my[1]}, {dark, dark, from, to}, blend_mode::ADD, 2);
    all.fx.shade({mx[0], mx[1], ix[0], ix[1]}, {my[0], my[1], iy[0], iy[1]}, {from, to, dark, dark}, blend_mode::ADD, 2);
  }
}

}  // namespace

bool step_rod(HandShot& s, HandShots& all, HandContext& c) {
  switch (s.kind) {
    case ShotKind::RodShield: step_shield(s, all, c); return true;
    case ShotKind::RodSpear: step_spear(s, all, c); return true;
    case ShotKind::RodKnight: step_knight(s, all, c); return true;
    case ShotKind::RodRise: step_rise(s, all, c); return true;
    case ShotKind::RodHalo: step_halo(s, all, c); return true;
    case ShotKind::RodStar: step_star(s, all, c); return true;
    case ShotKind::RodMist: step_mist(s, all, c); return true;
    case ShotKind::RodStone: step_ground(s, all, c); return true;
    case ShotKind::RodLaser: step_laser(s, all, c); return true;
    case ShotKind::LaserHit: case ShotKind::DragonHit: step_mark(s); return true;
    case ShotKind::RodBeam: step_beam(s, all, c); return true;
    case ShotKind::RodDragon: step_dragon(s, all, c); return true;
    case ShotKind::RodCards: step_cards(s, all, c); return true;
    case ShotKind::HeartRefresh: step_heart(s, all, c); return true;
    case ShotKind::Blessing: step_blessing(s, all, c); return true;
    case ShotKind::BlessingRing: step_ring(s, all, c); return true;
    default: return false;
  }
}

bool start_rod(int item, int hand, HandShots& all, HandContext& c) {
  const WeaponData::Equip* e = c.weapons ? c.weapons->equip(item) : nullptr;
  if (!e || e->weapon < 0) return false;
  const int file = e->weapon / WeaponData::PER_FILE;
  constexpr int kShieldSpell = 86, kDrunk = 50;
  if (e->effect == kShieldSpell) {
    HandShot& s = piece(all, c, ShotKind::RodShield, item, hand);
    s.index = ++all.thrown;  // what it sends out knows it by this
    s.pinned = true;
    return true;
  }
  if (e->effect == kDrunk && file == HEART_REFRESH) { piece(all, c, ShotKind::HeartRefresh, item, hand); return true; }
  return false;
}

}  // namespace rq::shots

void rq::HandShots::bless(int which, HandContext& c) {
  const bool over = which == blessing::SHIELD_POWER;  // the cards leave as it ends
  HandShot& s = add(over ? ShotKind::RodCards : ShotKind::Blessing, c);
  s.loose = true;
  s.param = which;
  if (over) s.item = shots::kAlucardSpell;
}

void rq::HandShots::drink(int which, HandContext& c) {
  HandShot& s = add(ShotKind::Blessing, c);
  s.loose = true;
  s.param = shots::kDrink + which;
}

rq::DrinkEffect rq::drink_effect(int which) {
  using namespace shots;
  const size_t row = size_t(which) * kCueRow;
  if (which < 0 || !kCues.loaded() || row + kCueRow > kCues.size()) return {};
  DrinkEffect e{kCues[row + kCueDoes], 0};
  for (size_t k = 0; k < kCueWhat && kCues[row + k] != kEnd; ++k) e.frames += kCues[row + k];
  return e;
}
