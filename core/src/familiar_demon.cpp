// The demon familiar. It keeps close to his shoulder and, every so often,
// flies up to an enemy near by and strikes with its spear or its tail; from
// level 10 on it also learns to charge the spear with fire, ice, lightning
// and at last a flight of three spears, each let go in three waves. It
// speaks to him when it is called, and in the Abandoned Mine it throws the
// switch in the ceiling that nobody else can reach.
// Reference: sotn-decomp src/servant/tt_003/demon.c (US).
#include <algorithm>
#include <cstdlib>

#include "requiem/familiar.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/status.h"
#include "requiem/trig.h"

namespace rq {
namespace {

const GameTable<uint16_t> kPoses("fam.demon.poses", 334);
const GameTable<uint32_t> kAnims("fam.demon.anims", 12);
const GameTable<std::array<int16_t, 6>> kChoices("fam.demon.choices", 10);  // plain blow, then the five charged ones
struct Skill { int patience, worth, foolish, reach; };
struct Charged { int anim, cry, blow; };
}  // namespace
template <> struct detail::TableEntry<Skill> : detail::IntFields<Skill, 4> {};
template <> struct detail::TableEntry<Charged> : detail::IntFields<Charged, 3> {};
namespace {
const GameTable<Skill> kSkills("fam.demon.levels", 10);
const GameTable<Charged> kCharged("fam.demon.attacks", 5);
const GameTable<std::array<int8_t, 4>> kBoxes("fam.demon.hitboxes", 10);     // where, and half its size
const GameTable<std::array<int16_t, 8>> kSpear("fam.demon.shape", 3);        // three planes of a spear of light
const GameTable<std::array<int32_t, 4>> kFlames("fam.demon.flame_rows", 8);
const GameTable<std::array<int32_t, 4>> kCrystals("fam.demon.spear_rows", 3);
const GameTable<std::array<uint16_t, 2>> kBurst("fam.demon.burst", 14);
const GameTable<uint16_t> kCrescent("fam.demon.reach", 14);

enum { FLY, JAB, IMPALE, SWIPE, THROW_SWITCH = 7, IDLE = 8, SPEAK = 9, DROP = 10, HURRY = 11 };  // animations
enum Magic { NONE_YET = -1, NO_MAGIC, FIRE, ICE, LIGHTNING, SPEARS };
enum { FIRE_COLOURS = 3, SPARK_COLOURS = 5, ICE_COLOURS = 6, LIGHT_COLOURS = 7 };
constexpr int kCharge = 50;                       // frames before the first wave
constexpr int kSwitchX = 200, kSwitchY = 36;      // where it hangs to reach the switch (on the screen)
constexpr int kFirstWords = 0x4E8, kGreeting = 0x4ED, kSwitchWords = 0x4EE;

class DemonFamiliar final : public Familiar {
  int gap() const override { return 24; }
  int height() const override { return 32; }

  enum Step { SETTLE, HOVER, CLOSE_IN, READY, STRIKING, DRAW_BACK, GREET_COMING, GREET_SPEAKING, TO_SWITCH, SWITCH_TALK, SWITCH_THROW };

  struct Wave {
    Magic magic = NO_MAGIC;
    int index = 0, age = 0;
    fx x = 0, y = 0, vx = 0, from_x = 0, from_y = 0;
    bool right = false, over = false;
    HitStats stats;
  };
  std::vector<Wave> waves_;

  bool charged_ = false, enemy_turned_ = false, chained_ = false;
  bool hushed_ = false, switch_near_ = false;
  bool struck_switch_ = false;
  int bob_ = 0;
  HitStats blow_;
  Magic magic_ = NONE_YET;
  int charge_ = 0;

  static const FamiliarPoses& poses() {
    static const FamiliarPoses p(kPoses, kAnims, kFamiliarProgram + 0x1D4C);
    return p;
  }
  static size_t rank(const FamiliarContext& c) { return size_t(std::clamp(c.level(DEMON) / 10, 0, 9)); }

  void on_event(FamiliarContext& c, int what) override {
    if (what == 1) { switch_near_ = true; return; }
    if (what != 0) return;
    hushed_ = true;
    c.voice->stop();
  }

  uint32_t look_for_prey(FamiliarContext& c) {
    if (!kSkills.loaded()) return 0;
    const Skill& s = kSkills[rank(c)];
    return next_target(c, [&](const FamiliarTarget& t) {
      const int ahead = right ? t.x - px() : px() - t.x;
      return ahead >= 0 && ahead <= s.reach && std::abs(t.y - py()) <= s.reach && (s.foolish || !t.wasteful);
    }, [&](const FamiliarTarget& t) { return t.hp >= s.worth; });
  }

  void go_for_it(FamiliarContext& c) {
    charged_ = c.random() % 256 > kChoices[rank(c)][0];
    const FamiliarTarget* prey = find(c, target);
    enemy_turned_ = prey && prey->turned;
    step = CLOSE_IN;
  }

  int fly(FamiliarContext::Spot to, const Pace* pace, int paces) {
    const int far = approach(to, pace, paces);
    if (vy > FX(1.0)) anim.play(DROP);
    else if (far < 60) anim.play(FLY);
    else if (far > 100) anim.play(HURRY);
    return far;
  }

  void hover(FamiliarContext& c, FamiliarContext::Spot place) {
    face_like_him(c, place.x, 40);
    fly(place, kHoverPace, 4);
    if (!c.calm) return;
    if (switch_near_) {
      switch_near_ = false;
      bob_ = 0;
      step = TO_SWITCH;
      return;
    }
    if (distance(place) >= 32 || !kSkills.loaded() || ++timer <= kSkills[rank(c)].patience) return;
    timer = 0;
    if ((target = look_for_prey(c))) go_for_it(c);
  }

  // Called for in a quiet moment, it comes round in front of him to report.
  void greet(FamiliarContext& c, FamiliarContext::Spot place) {
    if (step == GREET_COMING) {
      place.x += c.player->facing_left ? -2 * gap() : 2 * gap();
      fly(place, kStroll, 3);
      if (c.restless || !c.targets.empty() || hushed_ || !c.calm) { step = HOVER; return; }
      if (distance(place) >= 32) { face_like_him(c, place.x, 40); return; }
      c.voice->say(c.status->familiars[DEMON].calls == 1 ? kFirstWords : kGreeting);
      anim.play(SPEAK);
      step = GREET_SPEAKING;
    }
    right = fx_floor(c.player->x) >= px();
    c.busy = c.voice->active();
    if (!c.busy) step = HOVER;
  }

  void work_switch(FamiliarContext& c) {
    const fx to_x = fx_from_int(c.origin_x + kSwitchX);
    bob_ = (bob_ + 0x40) & 0xFFF;
    const fx to_y = fx_from_int(c.origin_y + kSwitchY) + isin(bob_) * 128;
    vx = (to_x - x) / 32;
    vy = (to_y - y) / 32;
    move();
    switch (step) {
      case TO_SWITCH:
        right = vx > 0;
        if (heading::length(fx_floor(to_x - x), fx_floor(to_y - y)) >= 16) break;
        right = true;
        c.voice->say(kSwitchWords + (c.random() % 256 > 0x7F));
        anim.play(FLY);
        step = SWITCH_TALK;
        break;
      case SWITCH_TALK:
        c.busy = true;
        if (c.voice->active()) break;
        anim.play(THROW_SWITCH);
        struck_switch_ = false;
        timer = 0;
        step = SWITCH_THROW;
        break;
      default:
        if (anim.anim == THROW_SWITCH && anim.pose == 8 && !struck_switch_) {
          struck_switch_ = true;
          HitStats push;
          push.hit_effect = 7;
          const int sx = fx_floor(to_x) + 24, sy = c.origin_y + kSwitchY + 4;
          blows.push_back({Rect{sx - 2, sy - 2, 4, 4}, push, sx});
        }
        if (++timer > 120) { timer = 0; step = SETTLE; }
        break;
    }
  }

  bool find_prey(FamiliarContext& c) {
    if (!find(c, target)) target = look_for_prey(c);
    return target != 0;
  }

  // Up to its prey, on the side it had its face to when it was picked.
  void close_in(FamiliarContext& c) {
    if (!find_prey(c)) { step = SETTLE; return; }
    const FamiliarTarget prey = *find(c, target);
    const int face = enemy_turned_ ? 1 : -1;
    const fx left_x = ease(vx, x, prey.x + face * 32), left_y = ease(vy, y, prey.y);
    right = vx > 0;
    if (left_x >= FX(8.0) || left_y >= FX(1.0)) return;
    right = face < 0;
    step = READY;
  }
  // An eighth of the way there; how far is left.
  static fx ease(fx& speed, fx& at, int to) {
    speed = (fx_from_int(to) - at) >> 3;
    at += speed;
    return std::abs(fx_from_int(to) - at);
  }

  // Its choice: a plain blow of the spear, or one with magic behind it. The
  // table's row gives each magic's upper limit out of 256.
  void raise_spear(FamiliarContext& c) {
    int pose, with, cry;
    if (charged_) {
      const auto& limits = kChoices[rank(c)];
      const auto last = limits.begin() + 5;
      const Magic kind = Magic(std::lower_bound(limits.begin() + 1, last, c.random() % 256) - limits.begin() - 1);
      const Charged& how = kCharged[size_t(kind)];
      pose = how.anim;
      with = how.blow;
      cry = how.cry + 1;  // (one of its voices lies between and is never used)
      magic_ = kind;
      charge_ = 0;
    } else {
      const bool jab = c.random() % 2;
      pose = jab ? JAB : SWIPE;
      with = jab ? 21 : 22;
      cry = c.random() % 8;  // mostly silent
    }
    if (charged_ || cry < 3) c.sound(sfx::DEMON_GRUNT_1 + cry);
    blow_ = c.strike(with);
    anim.restart(pose);
    chained_ = false;
    step = STRIKING;
  }

  void fight(FamiliarContext& c) {
    if (step == CLOSE_IN) return close_in(c);
    if (step == READY) return raise_spear(c);
    if (step == STRIKING) {
      if (!chained_ && kPoses.loaded()) return;
      timer = 30;
      step = DRAW_BACK;
      return;
    }
    // Rising backwards for half a second; a plain blow may follow another.
    x -= right ? FX(0.125) : -FX(0.125);
    y -= FX(0.25);
    if (--timer >= 0) return;
    timer = 0;
    step = SETTLE;
    if (!charged_ && c.calm && (target = look_for_prey(c))) go_for_it(c);
  }

  void act(FamiliarContext& c) override {
    const FamiliarContext::Spot place = wander(c, perch(c, gap(), height()));
    switch (step) {
      case SETTLE:
        anim.play(FLY);
        step = how_ == CALLED && !greeted_ && !c.save_or_scene ? GREET_COMING : HOVER;
        greeted_ = true;
        break;
      case HOVER: hover(c, place); break;
      case GREET_COMING:
      case GREET_SPEAKING: greet(c, place); break;
      case TO_SWITCH:
      case SWITCH_TALK:
      case SWITCH_THROW: work_switch(c); break;
      default: fight(c); break;
    }
    const int before = anim.anim;
    chained_ |= anim.step(poses()) == FamiliarAnim::CHAINED;
    // The spear's reach as it swings.
    if (step == STRIKING && before == anim.anim && kBoxes.loaded())
      if (const auto& b = kBoxes[size_t(std::min(anim.box(poses()), 9))]; b[2] && b[3]) strike(blow_, b[2], b[3], b[0], b[1]);
    SpriteDraw d;
    d.palette = familiar_palette(DEMON, 0);
    d.flip = !right;
    FxPrim& p = look.sprite("fam_demon", anim.picture(poses()), px(), py(), d, -1);
    p.w = 24;
    p.h = 32;
    if (magic_ != NONE_YET) charge(c);
    for (size_t i = 0; i < waves_.size(); ++i) travel(c, i);
    std::erase_if(waves_, [](const Wave& w) { return w.over; });
  }
  bool greeted_ = false;

  // --- the magic ---

  static FxList::Page page(int u, int v, int w, int h, int colours) {
    return {"fxpages", 1, u, v, w, h, familiar_palette(DEMON, colours)};
  }

  // Light gathers at the spear's head while the magic forms there.
  void charge(FamiliarContext& c) {
    const int age = charge_++, grown = std::min(age * 8, 256), closing = 256 - grown;
    if (magic_ == NO_MAGIC || age > kCharge) {
      if (magic_ != NO_MAGIC) {
        Wave w;
        w.magic = magic_;
        w.x = w.from_x = x;
        w.y = w.from_y = y;
        w.right = right;
        launch(c, w);
      }
      magic_ = NONE_YET;
      return;
    }
    const int side = right ? -1 : 1;
    const int cx = px() + side * (magic_ == SPEARS ? 4 : 6), cy = py() - 12;
    if (magic_ == FIRE && kFlames.loaded()) {  // (its picture lies on its side)
      const auto& f = kFlames[size_t(age % 8)];
      const int half = grown * 8 / 256, tall = grown * 32 / 256;
      FxPrim& p = look.quad(page(0, 0, 1, 1, FIRE_COLOURS), {cx - half, cx + half, cx - half, cx + half}, {cy - tall, cy - tall, cy, cy},
                            grey(0xC0), blend_mode::ADD, -1);
      p.u[0] = p.u[1] = f[0];
      p.u[2] = p.u[3] = f[1];
      p.v[0] = p.v[2] = f[2];
      p.v[1] = p.v[3] = f[3];
    } else if (magic_ == ICE && kCrystals.loaded()) {
      const auto& f = kCrystals[size_t(std::min(age / 10, 2))];
      const int half = grown * 16 / 256;
      look.patch(page(f[0], f[2], f[1] - f[0], f[3] - f[2], ICE_COLOURS), cx, cy, half, half, 0, grey(0x80), blend_mode::ADD, -1);
    } else if (magic_ == LIGHTNING) {
      const int half = grown * 16 / 256;
      look.patch(page(0xE0, 0x80, 32, 32, LIGHT_COLOURS), cx, cy, half, half, (age * 0x400) & 0xFFF, grey((age & 1) * 128), blend_mode::ADD, -1);
    } else if (magic_ == SPEARS) {  // the spear he will throw, at a slant
      const int slant = right ? 0xA00 : 0xE00;
      spear(px() + side * 2, cy, icos(slant), isin(slant), grown, age);
    }
    const int around = closing * 32 / 256;
    look.patch(page(0, 0xC0, 64, 64, magic_ == FIRE ? FIRE_COLOURS : magic_ == ICE ? SPARK_COLOURS : LIGHT_COLOURS), cx, cy, around, around, 0,
               grey(grown / 2), blend_mode::ADD, -1);
  }

  // A spear of light: three planes across each other, turned (c, s) and sized.
  void spear(int cx, int cy, int c, int s, int size, int age) {
    if (!kSpear.loaded()) return;
    for (size_t plane = 0; plane < kSpear.size(); ++plane) {
      int qx[4], qy[4];
      for (size_t k = 0; k < 4; ++k) {
        const int a = kSpear[plane][k * 2], b = kSpear[plane][k * 2 + 1];
        qx[k] = cx + ((c * a - s * b) >> 12) * size / 256;
        qy[k] = cy + ((s * a + c * b) >> 12) * size / 256;
      }
      look.quad(page(0x0B, 0xCB, 42, 42, LIGHT_COLOURS), qx, qy, grey((age & 1) * 64 + 64), blend_mode::ADD, -1);
    }
  }

  void launch(FamiliarContext& c, Wave w) {
    const int way = w.right ? 1 : -1;
    static constexpr struct { int blow; fx speed; } kKinds[] = {{0, 0}, {24, FX(0.75)}, {25, FX(4.0)}, {26, 0}, {27, FX(16.0)}};
    w.x = w.from_x;
    w.y = w.from_y;
    w.age = 0;
    w.vx = way * kKinds[w.magic].speed;
    w.stats = c.strike(kKinds[w.magic].blow);
    // Each wave starts a little lower than the one before.
    if (w.magic != ICE) {
      w.x += fx_from_int(way * (w.magic == LIGHTNING ? 32 - 8 * w.index : 32));
      w.y += fx_from_int(8 * w.index);
    }
    waves_.push_back(w);
  }

  void travel(FamiliarContext& c, size_t n) {
    Wave w = waves_[n];
    ++w.age;
    w.x += w.vx;
    if (w.index < 2 && w.age == (w.magic == FIRE ? 7 : 3)) {
      Wave next = w;
      ++next.index;
      launch(c, next);
    }
    const int x0 = fx_floor(w.x), y0 = fx_floor(w.y), way = w.right ? 1 : -1;
    int half_w = 12, half_h = 10, ahead = 0;
    switch (w.magic) {
      case FIRE: {
        int frame = 0, left = w.age;
        for (; frame < 13 && kBurst.loaded() && left > kBurst[size_t(frame)][0]; ++frame) left -= kBurst[size_t(frame)][0];
        if (frame >= 13 || !kBurst.loaded()) { w.over = true; break; }
        SpriteDraw d;
        d.palette = 0x8000 | familiar_palette(DEMON, FIRE_COLOURS);
        d.flip = !w.right;
        d.blend = blend_mode::ADD;
        d.scale_y = 0xC0;
        FxPrim& p = look.sprite("dra14", 0x79 + kBurst[size_t(frame)][1], x0, y0, d, -1);
        p.w = p.h = 24;
        break;
      }
      case ICE:  // a crescent of twelve thin strips
        ahead = 28;
        if (w.age > 8) { w.over = true; break; }
        for (int i = 0; i < 12 && kCrescent.loaded(); ++i) {
          const int in0 = x0 + way * kCrescent[size_t(i)], in1 = x0 + way * kCrescent[size_t(i + 1)], top = y0 - 12 + i * 2;
          look.quad(page((i % 4) * 4 + 8, 0x60, 4, 32, ICE_COLOURS), {in0 + way * (i ? 32 : 16), in1 + way * (i < 11 ? 32 : 16), in0, in1},
                    {top, top + 2, top, top + 2}, grey(0x80), blend_mode::ADD, -1);
        }
        break;
      case LIGHTNING: {  // eight lengths, lit one after another and fading
        if (w.age > 16) { w.over = true; break; }
        const int out = std::min(w.age, 8);
        ahead = half_w = out * 4;
        half_h = 4;
        for (int i = 0; i < 8; ++i) {
          const int light = 0x80 - 8 * (w.age - i);
          if (i >= w.age || light < 0x20) continue;
          const int near = x0 + way * i * 8, far = near + way * 8, half = i < 7 ? 6 : 4;
          FxList::Page p{"fxpages", 1, 0x90 + (c.random() % 5) * 16, 0xC0, 16, 16, 0x194};
          look.quad(p, {near, far, near, far}, {y0 - half, y0 - half, y0 + half, y0 + half}, grey(light), blend_mode::ADD, -1);
        }
        break;
      }
      default:  // the thrown spears
        ahead = -4;
        half_w = 28;
        half_h = 4;
        spear(x0, y0, way * 4096, 0, 256, w.age);
        if (const int sx = x0 - c.origin_x; sx < -0x20 - c.margin || sx > 0x120 + c.margin) w.over = true;
        break;
    }
    if (!w.over)
      blows.push_back({Rect{x0 + way * ahead - half_w, y0 - half_h, 2 * half_w, 2 * half_h}, w.stats, x0, 1 + w.index});
    waves_[n] = w;
  }

 public:
  uint32_t hash() const override {
    uint32_t h = Familiar::hash();
    for (const Wave& w : waves_) h = (h ^ uint32_t(w.x) ^ uint32_t(w.age) << 4) * 16777619u;
    return h;
  }
};

}  // namespace

std::unique_ptr<Familiar> make_demon_familiar() { return std::make_unique<DemonFamiliar>(); }

}  // namespace rq
