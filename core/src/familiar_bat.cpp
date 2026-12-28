// The bat familiar. It flutters in half circles behind his shoulder. Once it
// has kept its place long enough it marks an enemy, "!", and swoops at it,
// trailing blue shadows; the higher its level the shorter the wait and the
// tighter it turns. When he takes the bat's form it is delighted: it calls
// its friends (up to three), and they fly after him in a line and spit a
// fireball each time he does. When he changes back they leave.
// Reference: sotn-decomp src/servant/tt_000/bat.c (US).
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "requiem/familiar.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {
namespace {

const GameTable<uint16_t> kPoses("fam.bat.poses", 166);
const GameTable<uint32_t> kAnims("fam.bat.anims", 5);
struct Icon { int x, y, w, h, palette, page, u0, v0, u1, v1; };
struct Skill { int patience, agility, friends, worth, foolish; };
}  // namespace
template <> struct detail::TableEntry<Icon> : detail::IntFields<Icon, 10> {};
template <> struct detail::TableEntry<Skill> : detail::IntFields<Skill, 5> {};
namespace {
const GameTable<Icon> kIcons("fam.bat.icons", 4);
const GameTable<Skill> kSkills("fam.bat.levels", 10);

enum { FLUTTER, UNUSED_FLUTTER, HURRY, ARRIVE, DIVE };       // its animations
enum Mark { NO_MARK, NOTICES, SAD, LOVES };                  // the little signs over its head
constexpr int kSwoop = 15;                                   // its attack, a spell of the game's list
constexpr int kMarkFrames = 30;

class BatFamiliar final : public Familiar {
  int gap() const override { return 18; }
  int height() const override { return 34; }

  enum Step { SETTLE, HOVER, NOTICE, SWOOP, HOME, JOY, FLOCK, PARTING };

  // One bat of the line behind him: it closes on the oldest of the places
  // where the one before it has been.
  struct Flyer {
    fx x = 0, y = 0;
    bool right = false, stirred = true, leaving = false;
    FamiliarAnim anim;
    std::array<FamiliarContext::Spot, 16> path{};
    int px() const { return fx_floor(x); }
    int py() const { return fx_floor(y); }
  };
  std::vector<Flyer> flock_;  // [0] is the familiar itself while they follow
  int spit_wait_ = 0;

  struct Shadow { int x = 0, y = 0, left = 0; bool right = false, shown = false; };
  std::vector<Shadow> shadows_;

  bool away_ = true;  // since it last reached its place
  Mark mark_ = NO_MARK;
  HitStats blow_;

  static const FamiliarPoses& poses() {
    static const FamiliarPoses p(kPoses, kAnims, kFamiliarProgram + 0x4A8);
    return p;
  }
  const Skill& skill(const FamiliarContext& c) const {
    return kSkills[size_t(std::clamp(c.level(BAT) / 10, 0, 9))];
  }

  void hover(FamiliarContext& c, FamiliarContext::Spot place) {
    face_like_him(c, place.x);
    static constexpr Pace kPace[] = {{30, FX(0.5), 0x20}, {60, FX(1.0), 0x40}, {100, FX(2.0), 0x60}, {256, FX(4.0), 0x80}};
    const int far = approach(place, kPace, 4);
    if (vy > FX(1.0)) anim.play(DIVE);
    else if (far < 60) anim.play(FLUTTER);
    else if (far > 100) anim.play(HURRY);
    if (!c.calm) return;
    if (distance(place) >= 24) { away_ = true; return; }
    if (away_) anim.play(ARRIVE);
    away_ = false;
    const Skill& s = skill(c);
    if (!kSkills.loaded() || ++timer <= s.patience) return;
    timer = 0;
    target = next_target(c, [&](const FamiliarTarget& t) {
      const int ahead = right ? t.x - px() : px() - t.x;
      const bool close = std::abs(t.x - px()) < 64 && std::abs(t.y - py()) < 64;
      return ahead >= 0 && !close && (s.foolish || !t.wasteful);
    }, [&](const FamiliarTarget& t) { return t.hp >= s.worth; });
    if (target) step = NOTICE;
  }

  void fly(fx speed) {
    vx = fx((int64_t(icos(facing_)) * speed) >> 12);
    vy = -fx((int64_t(isin(facing_)) * speed) >> 12);
  }

  void act(FamiliarContext& c) override {
    // Its place wanders over half a circle behind his shoulder.
    if (sway_ < 0) { sway_ = c.random() % 0x1000; timer = c.random() % 0x1000; }
    const FamiliarContext::Spot shoulder = perch(c, gap(), height());
    const FamiliarContext::Spot place{shoulder.x + (icos(sway_) * 12 >> 12), shoulder.y - (isin(sway_ / 2) * 12 >> 12)};
    sway_ = (sway_ + 0x10) & 0x1FFF;
    const bool he_is_bat = c.player->state == PlayerState::Bat;
    const FamiliarTarget* prey = find(c, target);
    switch (step) {
      case SETTLE:
        anim.play(FLUTTER);
        turn_ = 0x20;
        step = HOVER;
        break;
      case HOVER:
        if (he_is_bat) { timer = 0; step = JOY; break; }
        hover(c, place);
        break;
      case NOTICE:
        if (++timer == 1) {
          c.sound(sfx::UI_ALERT_TINK);
          mark_ = NOTICES;
        } else if (timer > kMarkFrames) {
          timer = 0;
          mark_ = NO_MARK;
          blow_ = c.strike(kSwoop);
          facing_ = 0xC00;  // it drops first
          anim.play(DIVE);
          step = SWOOP;
        }
        break;
      case SWOOP:
        shadows_.push_back({px(), py(), 256, right, false});
        if (prey) {
          facing_ = heading::turn(facing_, heading::to(px(), py(), prey->x, prey->y), skill(c).agility);
          fly(FX(4.0));
          if (vx) right = vx > 0;
          move();
        }
        strike(blow_, 5, 5);
        if (!prey || heading::length(prey->x - px(), prey->y - py()) < 8) {
          timer = 0;
          anim.play(ARRIVE);
          step = HOME;
        }
        break;
      case HOME:
        facing_ = heading::turn(facing_, heading::to(px(), py(), place.x, place.y), 0x10);
        fly(FX(4.0));
        right = vx >= 0;
        move();
        if (++timer > kMarkFrames) step = HOVER;
        else strike(blow_, 5, 5);
        break;
      case JOY:
        if (++timer == 1) {
          c.sound(sfx::BAT_SCREECH);
          mark_ = LOVES;
        } else if (timer > kMarkFrames) {
          mark_ = NO_MARK;
          gather(c);
          step = FLOCK;
        }
        break;
      case FLOCK:
        if (!he_is_bat) { timer = 0; step = PARTING; }
        break;
      case PARTING:
        if (++timer == 1) {
          c.sound(sfx::BAT_SCREECH);
          mark_ = SAD;
        } else if (timer > kMarkFrames) {
          mark_ = NO_MARK;
          disperse(c);
          step = SETTLE;
        }
        break;
    }
    anim.step(poses());
    fly_flock(c);
    draw(c);
  }

  // His friends come in from the side he has his back to... wherever that is
  // on the way, at any height.
  void gather(FamiliarContext& c) {
    const Player& p = *c.player;
    const int friends = std::min(skill(c).friends, 3);
    flock_.resize(std::max(flock_.size(), size_t(1 + friends)));
    for (int i = 0; i <= friends; ++i) {
      Flyer& f = flock_[size_t(i)];
      const int back = 16 * (i + 1);
      f.path.fill({fx_floor(p.x) + (p.facing_left ? back : -back), fx_floor(p.y)});
      if (i > 0 && !f.leaving) {
        f.x = fx_from_int(c.origin_x + (p.facing_left ? 0x180 + c.margin : -0x80 - c.margin));
        f.y = fx_from_int(c.origin_y + c.random() % 256);
        f.right = !p.facing_left;
      }
      f.leaving = false;
      f.stirred = false;
      f.anim.restart(FLUTTER);
    }
    flock_[0].x = x;
    flock_[0].y = y;
    flock_[0].right = right;
  }

  void disperse(FamiliarContext& c) {
    if (flock_.empty()) return;
    flock_[0].leaving = true;  // (the familiar itself: gone from the line at once)
    for (size_t i = 1; i < flock_.size(); ++i) {
      flock_[i].leaving = true;
      flock_[i].path[0] = {c.player->facing_left ? -0x80 - c.margin : 0x180 + c.margin, c.random() % 256};  // on the screen
      flock_[i].anim.play(FLUTTER);
    }
  }

  void fly_flock(FamiliarContext& c) {
    if (flock_.empty()) return;
    if (c.fired && !spit_wait_ && step == FLOCK) {
      for (const Flyer& f : flock_)
        if (!f.leaving) c.fireballs.push_back({f.px(), f.py()});
      spit_wait_ = 4;
    } else if (spit_wait_ > 0) {
      --spit_wait_;
    }
    for (size_t i = 0; i < flock_.size(); ++i) {
      Flyer& f = flock_[i];
      if (f.leaving) {
        if (i == 0) continue;
        const int sx = f.px() - c.origin_x, sy = f.py() - c.origin_y;
        f.x += fx_from_int(f.path[0].x - sx) / 64;
        f.y += fx_from_int(f.path[0].y - sy) / 64;
        f.anim.step(poses());
        continue;
      }
      if (step == FLOCK) follow(c, f, i);
      f.anim.step(poses());
    }
    if (!flock_[0].leaving) {  // the familiar is the first of them
      x = flock_[0].x;
      y = flock_[0].y;
      right = flock_[0].right;
      anim = flock_[0].anim;
    }
    while (flock_.size() > 1) {
      const Flyer& last = flock_.back();
      const int sx = last.px() - c.origin_x;
      if (!last.leaving || (sx >= -0x20 - c.margin && sx <= 0x120 + c.margin)) break;
      flock_.pop_back();
    }
    if (flock_.size() == 1 && flock_[0].leaving) flock_.clear();
  }

  void follow(FamiliarContext& c, Flyer& f, size_t place) {
    const fx dx = fx_from_int(f.path[0].x - f.px()) / 16, dy = fx_from_int(f.path[0].y - f.py()) / 16;
    f.x += dx;
    f.y += dy;
    if (dx || dy) f.anim.play(dy > FX(1.0) ? DIVE : FLUTTER);
    else if (f.stirred) f.anim.play(ARRIVE);
    f.stirred = dx || dy;
    f.right = !c.player->facing_left;
    const int ahead_x = place ? flock_[place - 1].px() : fx_floor(c.player->x);
    const int ahead_y = place ? flock_[place - 1].py() : fx_floor(c.player->y);
    if (!c.moving && heading::length(ahead_x - f.px(), ahead_y - f.py()) <= 0x18) return;
    std::rotate(f.path.begin(), f.path.begin() + 1, f.path.end());
    f.path.back() = {ahead_x, ahead_y};
  }

  void picture(const FamiliarAnim& a, int at_x, int at_y, bool faces_right) {
    SpriteDraw d;
    d.palette = familiar_palette(BAT, 0);
    d.flip = faces_right;
    FxPrim& p = look.sprite("fam_bat", a.picture(poses()), at_x, at_y, d, -1);
    p.w = 20;
    p.h = 20;
  }

  void sign(int at_x, int at_y, bool faces_right) {
    if (mark_ == NO_MARK) return;
    const Icon& i = kIcons[size_t(mark_ - 1)];
    int left = at_x + (faces_right ? 2 : -16) - i.x, top = at_y - 16 - i.y;
    if (mark_ == LOVES) {  // the heart drifts up from side to side
      left += isin(timer * 0x80) * 8 >> 12;
      top -= timer / 2;
    }
    look.quad({"fxpages", 3, i.u0, i.v0, i.u1 - i.u0, i.v1 - i.v0, familiar_palette(BAT, 4)},
            {left, left + i.w, left, left + i.w}, {top, top, top + i.h, top + i.h}, grey(128), 0, -1);
  }

  void draw(FamiliarContext&) {
    for (Shadow& s : shadows_) {  // each shrinks and darkens, seen every other frame
      s.shown = !s.shown;
      const int side = s.right ? 1 : -1, size = s.left, light = s.left - 64;
      if (s.shown) {
        const int near = s.x + side * (size * 11 / 256), far = s.x - side * (size * 13 / 256);
        const int top = s.y - size * 24 / 256, bottom = s.y + size * 8 / 256;
        look.quad({"fam_bat_page", 1, 64, 0, 24, 32, familiar_palette(BAT, 3)}, {near, far, near, far},
                {top, top, bottom, bottom}, grey(light), blend_mode::HALF, -1);
      }
      s.left -= 8;
    }
    std::erase_if(shadows_, [](const Shadow& s) { return s.left - 64 < 81; });
    for (size_t i = flock_.size(); i-- > 1;) {
      picture(flock_[i].anim, flock_[i].px(), flock_[i].py(), flock_[i].right);
      if (!flock_[i].leaving && step == PARTING) sign(flock_[i].px(), flock_[i].py(), flock_[i].right);
    }
    picture(anim, px(), py(), right);
    sign(px(), py(), right);
  }

 public:
  uint32_t hash() const override {
    uint32_t h = Familiar::hash();
    for (const Flyer& f : flock_) h = (h ^ uint32_t(f.x) ^ uint32_t(f.y) << 1) * 16777619u;
    return h;
  }
};

}  // namespace

std::unique_ptr<Familiar> make_bat_familiar() { return std::make_unique<BatFamiliar>(); }

}  // namespace rq
