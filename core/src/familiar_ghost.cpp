// The ghost familiar: a skull in a blue flame that drifts after him, fading
// in and out. Whatever comes near enough in front of it, it goes to and
// sits on; sparks close in on it and it bites, and from level 70 the bite
// brings its victim's life back to him. It doesn't know him as a bat: it
// looks about, puzzled, and leaves until he is himself again.
// Reference: sotn-decomp src/servant/tt_001/ghost.c (US).
#include <algorithm>
#include <cstdlib>

#include "requiem/familiar.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {
namespace {

const GameTable<uint16_t> kPoses("fam.ghost.poses", 44);
const GameTable<uint32_t> kAnims("fam.ghost.anims", 2);
const GameTable<int16_t> kMarks("fam.ghost.marks", 7);  // where the question marks go: three across, one spare, three up
struct Skill { int patience, bite, foolish; };
}  // namespace
template <> struct detail::TableEntry<Skill> : detail::IntFields<Skill, 3> {};
namespace {
const GameTable<Skill> kSkills("fam.ghost.levels", 10);

constexpr int kReach = 48, kClosing = 30;

class GhostFamiliar final : public Familiar {
  int gap() const override { return 18; }
  int height() const override { return 32; }

  enum Step { SETTLE, DRIFT, CHASE, CLING, PUZZLED, LEAVING, AWAY };
  int bob_ = 0;
  int glow_ = 128, glow_by_ = -1;
  int sparks_ = -1;               // frames until they meet; -1 none
  int puzzle_ = 0, asking_ = -1;  // frames of its confusion, and of its question marks
  int stay_y_ = 0;                // (on the screen)

  static const FamiliarPoses& poses() {
    static const FamiliarPoses p(kPoses, kAnims, kFamiliarProgram + 0x4A8);
    return p;
  }

  // Straight for a place, faster the farther it is; returns how far.
  int drift(int to_x, int to_y, int share) {
    facing_ = heading::turn(facing_, heading::to(px(), py(), to_x, to_y), 0x200);
    const int far = heading::length(to_x - px(), to_y - py());
    if (far > 256) {
      vx = fx_from_int(to_x - px()) / 4;
      vy = fx_from_int(to_y - py()) / 4;
      return far;
    }
    auto pull = [&](int part) {
      const fx v = fx(int64_t(part) * far * 16 / share);
      return v == 0 ? 0 : v > 0 ? std::max(v, FX(0.25)) : std::min(v, -FX(0.25));
    };
    vx = pull(icos(facing_));
    vy = pull(-isin(facing_));
    return far;
  }

  void act(FamiliarContext& c) override {
    FamiliarContext::Spot place = perch(c, gap(), height());
    place.y += isin(bob_) >> 10;
    bob_ = (bob_ + 32) & 0xFFF;
    const bool lost = c.player->state == PlayerState::Bat;
    if (lost && step >= DRIFT && step <= CLING) {
      step = PUZZLED;
      puzzle_ = 0;
      stay_y_ = place.y - c.origin_y;
    }
    if (!lost && step >= PUZZLED) {
      asking_ = -1;
      step = DRIFT;
      return finish(c);
    }
    switch (step) {
      case SETTLE:
        anim.play(0);
        step = DRIFT;
        break;
      case DRIFT: {
        face_like_him(c, place.x);
        drift(place.x, place.y, 64);
        move();
        const Skill& s = skill(c);
        if (!c.calm || !kSkills.loaded()) break;
        const auto near = [&](const FamiliarTarget& t) {
          const int ahead = right ? t.x - px() : px() - t.x;
          return ahead >= 0 && ahead <= kReach && std::abs(t.y - py()) <= kReach && (s.foolish || !t.wasteful);
        };
        target = next_target(c, near, near);
        if (target) step = CHASE;
        break;
      }
      case CHASE:
      case CLING: {
        const FamiliarTarget* prey = find(c, target);
        if (!prey || !c.calm) {
          step = DRIFT;
          sparks_ = -1;
          break;
        }
        if (vx) right = vx > 0;
        const int far = drift(prey->x, prey->y, step == CHASE ? 8 : 2);
        if (step == CHASE) {
          if (far < 8) { timer = 0; step = CLING; }
        } else if (far >= 8) {  // shaken off
          timer = 0;
          sparks_ = -1;
        } else {
          const Skill& s = skill(c);
          ++timer;
          if (timer == s.patience - kClosing) {
            sparks_ = kClosing;
            spin_ = 0;
            c.sound(sfx::GLASS_SHARDS);
          } else if (timer > s.patience) {
            timer = 0;
            strike(c.strike(s.bite), 8, 8);
          }
        }
        move();
        break;
      }
      case PUZZLED: {
        drift(px(), c.origin_y + stay_y_, 64);
        y += vy;
        // A second's wait, four looks over its shoulder, another second,
        // then it asks.
        ++puzzle_;
        constexpr int kFirst = 61, kLook = 16, kLooks = kFirst + 4 * kLook, kAsk = kLooks + 61;
        if (puzzle_ > kFirst && puzzle_ <= kLooks && (puzzle_ - kFirst) % kLook == 1) right = !right;
        if (puzzle_ == kAsk + 1) asking_ = 0;
        if (puzzle_ > kAsk + 60) step = LEAVING;
        break;
      }
      case LEAVING:
        if (vy > -FX(1.5)) vy -= FX(0.25);
        y += vy;
        if (py() - c.origin_y < -16) { vy = 0; step = AWAY; }
        break;
      case AWAY:
        x = fx_from_int(c.origin_x + 128);
        y = fx_from_int(c.origin_y - 16);
        break;
    }
    finish(c);
  }

  const Skill& skill(const FamiliarContext& c) const {
    return kSkills[size_t(std::clamp(c.level(GHOST) / 10, 0, 9))];
  }

  int spin_ = 0;

  void finish(FamiliarContext&) {
    glow_ += glow_by_;
    if (glow_ <= 0x20 || glow_ >= 0x80) glow_by_ = -glow_by_;
    anim.step(poses());
    SpriteDraw d;
    d.palette = familiar_palette(GHOST, 0);
    d.flip = right;
    d.blend = blend_mode::ADD;
    d.opacity = glow_;
    FxPrim& p = look.sprite("fam_ghost", anim.picture(poses()), px(), py(), d, -1);
    p.w = p.h = 24;
    if (sparks_ >= 0) {
      spin_ = (spin_ + 50) & 0xFFF;
      if (--sparks_ >= 0)
        for (int i = 0; i < 8; ++i) {
          const int a = spin_ + i * 0x200;
          piece(1, 0x78, 0x30, px() + (icos(a) * sparks_ >> 12) - 4, py() - (isin(a) * sparks_ >> 12) - 4, blend_mode::ADD);
        }
    }
    if (asking_ >= 0) {
      const int shown = std::min(3, 1 + asking_ / 11);
      for (int i = 0; i < shown; ++i) {
        const int across = kMarks[size_t(i)];
        piece(3, 0x78, 8, px() + (right ? -across - 8 : across), py() + kMarks[size_t(4 + i)], 0);
      }
      if (++asking_ > 62) asking_ = -1;
    }
  }

  void piece(int page, int u, int v, int left, int top, int blend) {
    look.quad({"fxpages", page, u, v, 8, 8, familiar_palette(GHOST, 3)}, {left, left + 8, left, left + 8},
            {top, top, top + 8, top + 8}, grey(128), blend, -1);
  }
};

}  // namespace

std::unique_ptr<Familiar> make_ghost_familiar() { return std::make_unique<GhostFamiliar>(); }

}  // namespace rq
