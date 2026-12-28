// The sword familiar: a living sword, the only one of the five that is a
// solid thing rather than pictures. It flies in depth as well as across the
// screen, nearer than Alucard or beyond him. Up to level 69 it looks for a
// place of its own, stops and spins there; from 70 on it sweeps out and back
// through its enemy, and only what it passes at Alucard's own depth is cut.
// At level 50 it gives him the Sword Familiar to hold and goes; called
// again, it comes with a new blade. Its great spell is Sword Brothers.
// Reference: sotn-decomp src/servant/tt_004/sword.c (US).
#include <algorithm>
#include <cstdlib>
#include <deque>

#include "requiem/familiar.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/status.h"
#include "requiem/subweapons.h"
#include "requiem/trig.h"

namespace rq {
namespace {

struct Rank { int sweeps, new_blade, shine; };  // for each ten levels; shine: 1 a trail, 2 a glow
struct Point { int x, y, z, pad; };             // of the sword, about its hilt
struct Face { int a, b, c, id; };
struct FaceUv { int u[3][2]; };
}  // namespace
template <> struct detail::TableEntry<Rank> : detail::IntFields<Rank, 3> {};
template <> struct detail::TableEntry<Point> : detail::IntFields<Point, 4> {};
template <> struct detail::TableEntry<Face> : detail::IntFields<Face, 4> {};
template <> struct detail::TableEntry<FaceUv> : detail::IntFields<FaceUv, 6> {};
namespace {
const GameTable<Rank> kRanks("fam.sword.levels", 10);
const GameTable<Point> kOutline("fam.sword.outline", 24);
const GameTable<Point> kOldPoints("fam.sword.model_a.points", 38), kNewPoints("fam.sword.model_b.points", 50);
const GameTable<Face> kOldFaces("fam.sword.model_a.faces", 72), kNewFaces("fam.sword.model_b.faces", 96);
const GameTable<FaceUv> kOldUv("fam.sword.model_a.uv_gold", 72), kNewUv("fam.sword.model_b.uv_gold", 96);
// Where in the outline: the corners of the flat picture, the blade's two
// ends, the four sheets of its glow, the two places it cuts with.
constexpr size_t kCorners = 0, kBlade = 4, kGlow = 6, kEdge = 22;

constexpr int kUnit = 32;                      // of its own measure to a pixel
constexpr int kEye = 1000, kFar = 6500;        // how strong the perspective is
constexpr int kDown = 0x400;                   // the heading with the point hanging down
constexpr int kStrikeSpin = 19, kStrikeSweep = 20;

class SwordFamiliar final : public Familiar {
  int gap() const override { return 28; }
  int height() const override { return 28; }

  enum Mode { HOVER, GREET, SPIN, SWEEP, GREAT, LEAVE } mode_ = HOVER;
  int z_ = 0;                  // depth: below 0 nearer than him
  int yaw_ = kDown, tilt_ = 0; // the heading of its point (clockwise from the right), and how far it leans into the picture
  int dx_ = 0, dy_ = 0, dz_ = 0;
  int goal_x_ = 0, goal_y_ = 0, goal_z_ = 0;  // in its own measure from the room's corner
  int bob_ = 0;
  bool hushed_ = false, placed_ = false, new_blade_ = false, cry_ = false;
  bool flat_ = false;          // a single picture, for the great spell
  int level_ = 0, pulse_ = 0;

  struct Spot { int x = 0, y = 0, z = 0; };    // on the screen
  struct Trail { Spot a, b; int layer = 1; };
  std::deque<Trail> trail_;    // the blade's last places
  struct Copy { Spot at[4]; int layer = 1; };
  std::vector<Copy> copies_;   // Sword Brothers'
  int great_blow_ = 0;
  Copy card_;                  // the flat picture's corners

  const Rank& rank() const { return kRanks[size_t(std::clamp(level_ / 10, 0, 9))]; }

  void enter(Mode m) { mode_ = m; step = timer = 0; }

  void on_event(FamiliarContext& c, int what) override {
    if (what == 0) { hushed_ = true; c.voice->stop(); }
  }

  // --- where it is, in its own measure from the middle of the screen ---
  int ux(const FamiliarContext& c) const { return (px() - c.origin_x - 128) * kUnit; }
  int uy(const FamiliarContext& c) const { return (py() - c.origin_y - 128) * kUnit; }
  void put(const FamiliarContext& c, int at_x, int at_y) {
    x = fx_from_int(at_x / kUnit + 128 + c.origin_x);
    y = fx_from_int(at_y / kUnit + 128 + c.origin_y);
  }
  void aim(const FamiliarContext& c, int at_x, int at_y, int at_z) {  // about the middle of the screen; stays with the room
    goal_x_ = at_x + c.origin_x * kUnit;
    goal_y_ = at_y + c.origin_y * kUnit;
    goal_z_ = at_z;
  }

  void lean(int across, int down, int deep, int most) {
    tilt_ = heading::turn(tilt_, iatan2(deep, std::max(std::abs(across), std::abs(down))), most);
  }
  void fly_on(const FamiliarContext& c) {
    put(c, ux(c) + dx_, uy(c) + dy_);
    z_ += dz_;
  }
  // Point first towards its goal; true when it is `near` it.
  bool fly(const FamiliarContext& c, int speed, int turn, int lean_turn, int near) {
    const auto far = [&] { return Spot{goal_x_ - c.origin_x * kUnit - ux(c), goal_y_ - c.origin_y * kUnit - uy(c), goal_z_ - z_}; };
    Spot d = far();
    yaw_ = heading::turn(yaw_, iatan2(d.y, d.x), turn);
    lean(d.x, d.y, d.z, lean_turn);
    dx_ = icos(yaw_) * speed >> 12;
    dy_ = isin(yaw_) * speed >> 12;
    dz_ = isin(tilt_) * speed >> 12;
    fly_on(c);
    d = far();
    return isqrt(int64_t(d.x) * d.x + int64_t(d.y) * d.y + int64_t(d.z) * d.z) < near;
  }

  // Floating to `at` and up and down there; the closer the slower. Returns
  // how far off it was.
  struct Ease { int within, shift; };
  template <size_t N> int float_to(const FamiliarContext& c, FamiliarContext::Spot at, const Ease (&ease)[N], int last) {
    bob_ = (bob_ + 16) & 0xFFF;
    const fx sway = icos(bob_) * 16 * 16;
    const fx to_x = fx_from_int(at.x), to_y = fx_from_int(at.y) + (resting(c) ? sway : -sway);
    const int ax = fx_floor(to_x - x), ay = fx_floor(to_y - y), far = heading::length(ax, ay);
    int shift = last;
    for (size_t i = N; i-- > 0;)
      if (far < ease[i].within) shift = ease[i].shift;
    x += (to_x - x) >> shift;
    y += (to_y - y) >> shift;
    yaw_ = heading::turn(yaw_, far > 16 ? iatan2(ay, ax) : kDown, 8);
    lean(ax * kUnit, ay * kUnit, -z_, 32);
    z_ += isin(tilt_) * 96 >> 12;
    return far;
  }

  bool foe(FamiliarContext& c) {
    if (find(c, target)) return true;
    const Pick any = [](const FamiliarTarget&) { return true; };
    return c.calm && (target = next_target(c, any, any));
  }

  void hover(FamiliarContext& c) {
    static constexpr Ease kEase[] = {{16, 6}, {64, 5}, {256, 4}};
    FamiliarContext::Spot at = perch(c, gap(), height());
    if (resting(c)) at.y = c.origin_y + 144;
    float_to(c, at, kEase, 2);
    target = 0;
    if (c.calm && !c.dead && foe(c)) enter(rank().sweeps ? SWEEP : SPIN);
  }

  void greet(FamiliarContext& c) {
    enum { COMING, SPEAKING };
    static constexpr Ease kEase[] = {{60, 6}, {100, 5}};
    const Player& p = *c.player;
    const int far = float_to(c, {fx_floor(p.x) + (p.facing_left ? -24 : 24), fx_floor(p.y) - 28}, kEase, 4);
    if (step == SPEAKING) {
      c.busy = c.voice->active();
      if (!c.busy) enter(HOVER);
      return;
    }
    const bool returned = c.sword_given && !c.sword_thanked;
    if (c.restless || !c.targets.empty() || hushed_ || !c.calm) {
      c.thanked = returned;
      enter(HOVER);
      return;
    }
    if (far >= 32) return;
    constexpr int kFirst = 0x4FB, kYoung = 0x4FC, kReturned = 0x4FE, kGrown = 0x4FF;
    if (c.status->familiars[SWORD].calls == 1) {
      c.voice->say(kFirst);
    } else if (returned) {
      c.voice->say(kReturned);
      c.thanked = true;
    } else {
      c.voice->say(level_ < 50 ? kYoung : kGrown);
    }
    step = SPEAKING;
  }

  // Somewhere on the screen, a full turn about its hilt.
  void spin(FamiliarContext& c) {
    enum { CHOOSE, TURN, FLY, BEFORE, WHIRL, AFTER, NEXT };
    const int at_x = goal_x_, at_y = goal_y_;
    switch (step) {
      case CHOOSE:
        cry_ = true;
        goal_x_ = c.random() % 128 + 64 + c.origin_x;
        goal_y_ = c.random() % 128 + 64 + c.origin_y;
        ++step;
        break;
      case TURN: {
        const int way = iatan2(at_y - py(), at_x - px());
        yaw_ = heading::turn(yaw_, way, 32);
        if (yaw_ == way) ++step;
        break;
      }
      case FLY:
        x += (fx_from_int(at_x) - x) >> 4;
        y += (fx_from_int(at_y) - y) >> 4;
        if (distance({at_x, at_y}) >= 2) break;
        timer = 0;
        ++step;
        break;
      case BEFORE:
        if (++timer <= 30) break;
        c.sound(sfx::NOISE_SWEEP_DOWN_A);
        timer = 0;
        ++step;
        break;
      case WHIRL:
        yaw_ = (yaw_ + 128) & 0xFFF;
        cut(c, kStrikeSpin);
        if (++timer < 4096 / 128) break;
        timer = 0;
        ++step;
        break;
      case AFTER:
        if (++timer > 30) ++step;
        break;
      case NEXT:
        if (c.calm && foe(c)) enter(SPIN);
        else enter(HOVER);
        break;
    }
  }

  // Out into the distance, and back through them.
  void sweep(FamiliarContext& c) {
    enum { START, GATHER, SETTLE, WAIT, OUT, PAST, PICK, THROUGH, BEYOND };
    const auto still_on = [&] {
      if (c.calm && foe(c)) return true;
      enter(HOVER);
      return false;
    };
    switch (step) {
      case START:
        aim(c, c.player->facing_left ? 0x800 : -0x800, -0x400, -0x400);
        ++step;
        [[fallthrough]];
      case GATHER:
        if (fly(c, 160, 0x80, 0x40, 0x200)) ++step;
        break;
      case SETTLE:
        dx_ = (goal_x_ - c.origin_x * kUnit - ux(c)) >> 4;
        dy_ = (goal_y_ - c.origin_y * kUnit - uy(c)) >> 4;
        dz_ = (goal_z_ - z_) >> 4;
        fly_on(c);
        yaw_ = heading::turn(yaw_, kDown, 32);
        tilt_ = heading::turn(tilt_, 0, 32);
        if (yaw_ != kDown || tilt_) break;
        timer = 0;
        ++step;
        break;
      case WAIT:
        if (++timer > 60) ++step;
        break;
      case OUT:
        if (!timer_out_) {
          if (!still_on()) return;
          aim(c, dx_ >= 0 ? 0x800 : -0x800, -0x800, dz_ >= 0 ? 0x800 : -0x800);
          c.sound(sfx::BOSS_WING_FLAP);
          timer_out_ = true;
        }
        if (!fly(c, 192, 0x80, 0x80, 0x200)) break;
        timer_out_ = false;
        timer = 0;
        ++step;
        break;
      case PICK:
        if (!still_on()) return;
        cry_ = true;
        ++step;
        [[fallthrough]];
      case THROUGH:
        if (const FamiliarTarget* t = find(c, target))
          aim(c, (t->x - c.origin_x - 128) * kUnit, (t->y - c.origin_y - 128) * kUnit, 0);
        if (!fly(c, 192, 0x80, 0x80, 0x200)) break;
        timer = 0;
        ++step;
        break;
      default:  // carried on by its own weight
        fly_on(c);
        yaw_ = heading::turn(yaw_, iatan2(dy_, dx_), 0x80);
        lean(dx_, dy_, dz_, 0x80);
        if (++timer > 15) step = step == PAST ? int(PICK) : int(START);
        break;
    }
    if (step >= OUT && std::abs(z_) <= 0x200) cut(c, kStrikeSweep);
  }
  bool timer_out_ = false;

  // The two places along its blade that cut, there for two frames each.
  void cut(FamiliarContext& c, int with) {
    if (cry_) {
      cry_ = false;
      if (const int r = c.random() % 16; r < 2) c.sound(r ? sfx::SWORD_SERVANT_SLASH : sfx::SWORD_SERVANT_SLICE);
    }
    const HitStats stats = c.strike(with);
    for (int i = 0; i < 2; ++i) {
      const Spot at = seen(c, kOutline[kEdge + size_t(i)]);
      strike(stats, 4, 4);
      FamiliarBlow& b = blows.back();
      b.box.x += at.x + c.origin_x - px();
      b.box.y += at.y + c.origin_y - py();
      b.arm = i + int(c.clock & 1) * 2;
    }
  }

  // Sword Brothers: down the middle of the screen as a picture of itself,
  // round once leaving one behind at every step, and they all fly out.
  void great(FamiliarContext& c) {
    enum { START, UP, TURN_FLAT, DROP, SAY, COME, ROUND, HOLD, SCATTER, END };
    constexpr int kTop = -0x1000, kNear = -0xC00;
    switch (step) {
      case START:
        c.sound(sfx::ANIME_SWORD_A);
        ++step;
        [[fallthrough]];
      case UP:
        aim(c, 0, kTop, kNear);
        if (!fly(c, 128, 0x180, 0x40, 0x100)) break;
        put(c, 0, kTop);
        z_ = kNear;
        ++step;
        break;
      case TURN_FLAT:
        flat_ = true;
        tilt_ = 0;
        yaw_ = kDown;
        c.sound(sfx::ANIME_SWORD_A);
        ++step;
        [[fallthrough]];
      case DROP:
        put(c, 0, uy(c) + 0x100);
        if (uy(c) < 0) break;
        put(c, 0, 0);
        c.sound(sfx::SWORD_SERVANT_BROS_SPELL);
        timer = 0;
        ++step;
        break;
      case SAY:
        c.busy = true;
        if (++timer > 70) ++step;
        break;
      case COME:
        c.busy = true;
        put(c, 0, 0);
        yaw_ = (yaw_ + 0x40) & 0xFFF;
        z_ += 0x60;
        if (z_ < 0) break;
        z_ = 0;
        timer = 0;
        ++step;
        break;
      case ROUND:
        c.busy = true;
        put(c, 0, 0);
        copies_.push_back(card_);
        yaw_ = (yaw_ + 0x40) & 0xFFF;
        if (++timer < 4096 / 0x40) break;
        timer = 0;
        ++step;
        break;
      case HOLD:
        c.busy = true;
        put(c, 0, 0);
        if (++timer <= 15) break;
        timer = 0;
        great_blow_ = 8;
        c.sound(sfx::MAGIC_SWITCH);
        ++step;
        break;
      case SCATTER: {
        const int out = timer * 16;
        for (size_t i = 0; i < copies_.size(); ++i) {
          const int a = timer * 32 + int(i) * 64, co = icos(a), si = isin(a);
          for (int k = 0; k < 4; ++k) {
            const int fx0 = card_.at[k].x - 128, fy0 = card_.at[k].y - 128;
            copies_[i].at[k] = {128 + (icos(a + 0xC00) * out >> 12) + ((co * fx0 - si * fy0) >> 12),
                                128 + (isin(a + 0xC00) * out >> 12) + ((si * fx0 + co * fy0) >> 12), 0};
          }
        }
        if (++timer <= 15) break;
        timer = 0;
        ++step;
        break;
      }
      default:
        if (++timer <= 30) break;
        flat_ = false;
        copies_.clear();
        enter(HOVER);
        break;
    }
  }

  // Its gift given, it circles away and its card goes out.
  void leave(FamiliarContext& c) {
    constexpr int kAway = 0x1000;
    if (step == 0 || step == 2) { c.sound(sfx::ANIME_SWORD_A); ++step; }
    const int way = step == 1 ? kAway : -kAway;
    aim(c, way, way, -kAway);
    if (!fly(c, 256, 0x180, 0x40, 0x100)) return;
    if (step == 3) { c.put_away = true; return; }
    put(c, kAway, kAway);
    z_ = -kAway;
    yaw_ = 0xA00;
    tilt_ = 0;
    step = 2;
  }

  bool great_spell(FamiliarContext&) override {
    if (mode_ == GREAT || mode_ == LEAVE) return false;
    copies_.clear();
    timer_out_ = false;
    enter(GREAT);
    return true;
  }

  uint32_t hash() const override {
    uint32_t h = Familiar::hash();
    for (const int v : {int(mode_), z_, yaw_, tilt_, dx_, dy_, dz_, goal_x_, goal_y_, bob_, great_blow_, int(copies_.size())})
      h = (h ^ uint32_t(v)) * 16777619u;
    return h;
  }

  void act(FamiliarContext& c) override {
    level_ = c.level(SWORD);
    if (!placed_) {
      placed_ = true;
      new_blade_ = rank().new_blade;
      if (how_ == CALLED) {
        if (c.save_or_scene) c.thanked = c.sword_given;
        else enter(GREET);
      }
    }
    if (level_ >= 50 && !c.sword_given && mode_ != LEAVE) c.give_sword = true;
    if (c.give_sword) gift_ = true;
    if (gift_ && mode_ == HOVER) { gift_ = false; enter(LEAVE); }
    switch (mode_) {
      case HOVER: hover(c); break;
      case GREET: greet(c); break;
      case SPIN: spin(c); break;
      case SWEEP: sweep(c); break;
      case GREAT: great(c); break;
      case LEAVE: leave(c); break;
    }
    if (great_blow_ > 0) {
      --great_blow_;
      strike(c.strike(spell::SWORD_BROTHERS), 0, 0);
    }
    draw(c);
  }
  bool gift_ = false;

  // --- pictures ---

  // A point of the sword as it stands now, on the original's screen.
  Spot seen(const FamiliarContext& c, const Point& p) const {
    const int st = isin(tilt_), ct = icos(tilt_), sy = isin(yaw_ - kDown), cy = icos(yaw_ - kDown);
    const int down = (p.y * ct - p.z * st) >> 12, deep = (p.y * st + p.z * ct) >> 12;  // leant
    const int across = (p.x * cy - down * sy) >> 12, along = (p.x * sy + down * cy) >> 12;
    const int far = std::max(kEye / 2, z_ + deep + kFar);
    return {128 + (ux(c) / 5 + across) * kEye / far, 128 + (uy(c) / 5 + along) * kEye / far, far / 4};
  }

  FxPrim& piece(const FamiliarContext& c, const FxList::Page& page, const Spot& a, const Spot& b, const Spot& d, const Spot& e,
                FxColour colour, int blend, int layer) {
    const int ox = c.origin_x, oy = c.origin_y;
    return look.quad(page, {a.x + ox, b.x + ox, d.x + ox, e.x + ox}, {a.y + oy, b.y + oy, d.y + oy, e.y + oy}, colour, blend, layer);
  }

  void draw(const FamiliarContext& c) {
    const int layer = z_ < 0 ? 1 : -1;
    if (!kOutline.loaded()) {  // a plain blade
      look.box(px() - 2, py(), 4, 40, grey(160), 0, layer);
      return;
    }
    const FxList::Page plain{"fam_sword_page", 1, 0, 0, 16, 16, familiar_palette(SWORD, 1)};
    // Its trail: the ground it has covered, brightest where it is now.
    const Trail now{seen(c, kOutline[kBlade]), seen(c, kOutline[kBlade + 1]), layer};
    trail_.push_back(now);
    if (trail_.size() > 17) trail_.pop_front();
    if (rank().shine & 1)
      for (size_t i = 1; i < trail_.size(); ++i) {
        const Trail &from = trail_[i - 1], &to = trail_[i];
        const int n = int(i + 17 - trail_.size()) - 1;  // 0 the oldest
        FxPrim& p = piece(c, plain, to.a, to.b, from.a, from.b, {}, blend_mode::QUARTER, to.layer);
        for (int k = 0; k < 4; ++k) {
          const int m = k < 2 ? n + 1 : n;
          p.c[k] = {m * 4 + 8, m * 14 + 8, m * 8 + 8};
        }
      }
    const FxList::Page whole{"fam_sword_page", 1, new_blade_ ? 0x60 : 0x30, 0, 0x2F, 0x70, familiar_palette(SWORD, 0)};
    if (flat_) {
      for (int k = 0; k < 4; ++k) card_.at[k] = seen(c, kOutline[kCorners + size_t(k)]);
      card_.layer = layer;
      piece(c, whole, card_.at[0], card_.at[1], card_.at[2], card_.at[3], {}, 0, layer);
      FxList::Page ghostly = whole;
      ghostly.palette = familiar_palette(SWORD, 2);
      for (const Copy& k : copies_) piece(c, ghostly, k.at[0], k.at[1], k.at[2], k.at[3], {}, blend_mode::QUARTER, k.layer);
    } else {
      solid(c, layer);
    }
    if (rank().shine & 2) glow(c, layer);
  }

  void solid(const FamiliarContext& c, int layer) {
    const auto& points = new_blade_ ? kNewPoints : kOldPoints;
    const auto& faces = new_blade_ ? kNewFaces : kOldFaces;
    const auto& uv = new_blade_ ? kNewUv : kOldUv;
    std::vector<Spot> at(points.size());
    for (size_t i = 0; i < at.size(); ++i) at[i] = seen(c, points[i]);
    struct Shown { size_t face; int depth; };
    std::vector<Shown> shown;
    for (size_t i = 0; i < faces.size(); ++i) {
      const size_t last = at.size() - 1;
      const Spot &p = at[std::min(size_t(faces[i].a), last)], &q = at[std::min(size_t(faces[i].b), last)],
                 &r = at[std::min(size_t(faces[i].c), last)];
      if ((q.x - p.x) * (r.y - p.y) - (r.x - p.x) * (q.y - p.y) < 0) continue;  // its back
      shown.push_back({i, std::max({p.z, q.z, r.z})});
    }
    std::stable_sort(shown.begin(), shown.end(), [](const Shown& l, const Shown& r) { return l.depth > r.depth; });
    const FxList::Page page{"fam_sword_page", 1, 0, 0, 0, 0, familiar_palette(SWORD, 0)};
    for (const Shown& s : shown) {
      const Face& f = faces[s.face];
      FxPrim& p = piece(c, page, at[size_t(f.a)], at[size_t(f.b)], at[size_t(f.c)], at[size_t(f.c)], {}, 0, layer);
      for (int k = 0; k < 4; ++k) {
        p.u[k] = uv[s.face].u[std::min(k, 2)][0];
        p.v[k] = uv[s.face].u[std::min(k, 2)][1];
      }
    }
  }

  void glow(const FamiliarContext& c, int layer) {
    const FxList::Page plain{"fam_sword_page", 1, 0, 0, 16, 16, familiar_palette(SWORD, 1)};
    const int s = isin(pulse_) * 32 >> 12, k = icos(pulse_) * 32 >> 12;
    const FxColour dim{32 + s, 32 + s, 64}, bright{96 + s, 96 + s, 192}, rim{32 + k, 32 + k, 96};
    for (size_t i = 0; i < 4; ++i) {
      Spot at[4];
      for (size_t n = 0; n < 4; ++n) at[n] = seen(c, kOutline[kGlow + i * 4 + n]);
      FxPrim& p = piece(c, plain, at[0], at[1], at[2], at[3], {}, blend_mode::ADD, layer);
      p.c[0] = i < 2 ? dim : bright;
      p.c[1] = bright;
      p.c[2] = p.c[3] = rim;
    }
    pulse_ = (pulse_ + 0x60) & 0xFFF;
  }
};

}  // namespace

std::unique_ptr<Familiar> make_sword_familiar() { return std::make_unique<SwordFamiliar>(); }

}  // namespace rq
