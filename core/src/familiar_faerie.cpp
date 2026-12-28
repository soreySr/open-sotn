// The faerie familiar. She doesn't fight; she looks after him. When she
// notices that he is hurt, cursed, poisoned, turned to stone or beaten over
// and over by the same element, she takes the medicine out of his
// belongings and uses it on him, the sooner and surer the higher her level.
// Should he fall, she gives him the Life Apple. Left in peace long enough
// she sits down on his shoulder, or beside him in a chair, where she sings
// to him, and in some rooms she points at what is
// hidden there.
// Reference: sotn-decomp src/servant/tt_002/faerie.c (US).
#include <algorithm>
#include <cstdlib>
#include <numeric>

#include "requiem/familiar.h"
#include "requiem/hand_items.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/status.h"
#include "requiem/trig.h"

namespace rq {
namespace {

const GameTable<uint16_t> kPoses("fam.faerie.poses", 648);
const GameTable<uint32_t> kAnims("fam.faerie.anims", 46);
struct Wing { int anim, behind; };                                             // for each animation from the sixth on
struct Skill { int patience, apple, hammer, uncurse, antivenom, resist, heal; };  // chances in a hundred
struct Resist { int buff, item, glow, dust; };
struct Potion { int item, glow; };
struct Hint { int x, y, line; };
}  // namespace
template <> struct detail::TableEntry<Wing> : detail::IntFields<Wing, 2> {};
template <> struct detail::TableEntry<Skill> : detail::IntFields<Skill, 7> {};
template <> struct detail::TableEntry<Resist> : detail::IntFields<Resist, 4> {};
template <> struct detail::TableEntry<Potion> : detail::IntFields<Potion, 2> {};
template <> struct detail::TableEntry<Hint> : detail::IntFields<Hint, 3> {};
namespace {
const GameTable<Wing> kWings("fam.faerie.wings", 40);
const GameTable<Skill> kSkills("fam.faerie.levels", 10);
const GameTable<Resist> kResists("fam.faerie.resists", 6);  // fire, thunder, ice, holy, dark, stone
const GameTable<Potion> kPotions("fam.faerie.potions", 2);
const GameTable<Hint> kHints("fam.faerie.hints", 10);
const GameTable<std::array<uint8_t, 28>> kDust("fam.faerie.motes", 11);

enum {  // her animations
  FALL = 11, RISE = 12, HOVER_POSE = 14, SPEED_UP = 15, SHRUG_BRIEF = 16, GIVE = 18, RAISE = 19, SHRUG = 20, HAMMER_BLOW = 23,
  SIT = 24, DOZE = 25, SING_POSE = 26, TUMBLE = 27, DESPAIR = 32, GREET_FIRST = 34, POINT = 36, POINT_FAR = 37, GREET = 38, SLOW_DOWN = 41
};
constexpr int kAntivenom = 0x90, kUncurse = 0x91, kLifeApple = 0x92, kHammer = 0x93;
constexpr int kElements[] = {0x8000, 0x4000, 0x2000, 0x1000, 0x800, 0x200};  // as kResists'
constexpr int kSitAfter = 1800, kSingAfter = 2400;

class FaerieFamiliar final : public Familiar {
  int gap() const override { return 24; }
  int height() const override { return 32; }

  enum Step { SETTLE, HOVER, GREET_COMING, GREET_SPEAKING, HINT_COMING, HINT_SPEAKING, TO_HIM, USE, AFTER, NOTHING_LEFT,
              TO_SHOULDER, SEATED, TUMBLING, APPLE };
  enum Care { NO_CARE, HAMMER, UNCURSE, ANTIVENOM, RESIST, POTION } care_ = NO_CARE;
  int which_ = 0;          // which resist or potion
  int check_ = 0;          // frames until she looks him over again; -1 not while she speaks
  int hint_ = -1;
  int hint_x_ = 0, hint_y_ = 0;
  bool hushed_ = false, greeted_ = false;
  bool shrugged_[POTION + 1] = {};  // she says only once that there is none

  enum Flight { HOVERING, SIDEWAYS, UP_DOWN } flight_ = HOVERING;
  int idle_ = 0;
  int seat_ = 0, seat_timer_ = 0;     // on his shoulder: awake or dozing
  enum { NOT_SINGING, WAITING, PRELUDE, SINGING };
  int singing_ = NOT_SINGING;
  fx his_x_ = 0, his_y_ = 0;
  FamiliarAnim wings_;

  // What has been happening to him.
  std::array<int, 5> hurts_{};
  int hurt_at_ = 0, hurt_timer_ = 0, health_ = -1;
  int element_ = 0, element_blows_ = 0, element_timer_ = 0;

  struct Mote { fx x = 0, y = 0, vx = 0, vy = 0; int left = 0; FxColour colour; bool shown = false; };
  struct Dust { int kind = 0, flown = 0, shown = 0, wait = 0; std::vector<Mote> motes; };
  std::vector<Dust> dust_;
  int apple_ = 0, ray_ = -1, ray_x_ = 0;  // frames of the Life Apple's rite, and of its light

  static const FamiliarPoses& poses() {
    static const FamiliarPoses p(kPoses, kAnims, kFamiliarProgram + 0x2600);
    return p;
  }
  static const Skill& skill(const FamiliarContext& c) { return kSkills[size_t(std::clamp(c.level(FAERIE) / 10, 0, 9))]; }
  static uint8_t& count(FamiliarContext& c, int item) { return c.status->hand_count[size_t(item)]; }
  int item() const {
    switch (care_) {
      case HAMMER: return kHammer;
      case UNCURSE: return kUncurse;
      case ANTIVENOM: return kAntivenom;
      case RESIST: return kResists[size_t(which_)].item;
      default: return kPotions[size_t(which_)].item;
    }
  }

  void on_event(FamiliarContext& c, int what) override {
    if (what == 0) { hushed_ = true; c.voice->stop(); }
    else if (what <= int(kHints.size())) hint_ = what - 1;
  }

  // How her flight looks; she turns the way she goes.
  void flutter() {
    const fx across = std::abs(vx), along = std::abs(vy);
    const auto calm_down = [&] {
      if (flight_ == HOVERING) return;
      anim.play(flight_ == SIDEWAYS ? SLOW_DOWN : HOVER_POSE);
      flight_ = HOVERING;
    };
    if (along > across) {
      if (along < FX(0.5)) calm_down();
      else if (along > FX(1.0)) { flight_ = UP_DOWN; anim.play(vy >= 0 ? FALL : RISE); }
      return;
    }
    if (across > FX(0.5625) && flight_ == HOVERING) { flight_ = SIDEWAYS; anim.play(SPEED_UP); }
    else if (across > FX(0.5625) ? flight_ == UP_DOWN : across < FX(0.375)) calm_down();
    if (across > FX(0.5)) right = vx >= 0;
  }

  void settle(FamiliarContext& c) {
    anim.play(HOVER_POSE);
    if (step != SETTLE || greeted_) check_ = 120;
    care_ = NO_CARE;
    hint_ = -1;
    flight_ = HOVERING;
    idle_ = 0;
    health_ = c.status->hp;
    hurt_at_ = hurt_timer_ = 0;
    step = HOVER;
  }

  // --- looking after him ---

  void take_notes(FamiliarContext& c) {
    if (const int e = c.hurt_by & 0xFA00) {
      if ((element_ & e) == e) {
        element_ = e;
        ++element_blows_;
        element_timer_ = 0;
      } else {
        element_ |= e;
        element_blows_ = 0;
      }
    } else if (++element_timer_ > 3600) {
      element_ = element_blows_ = element_timer_ = 0;
    }
    const int lost = health_ - c.status->hp;
    if (lost > 0) {
      hurts_[size_t(hurt_at_)] = lost;
      hurt_at_ = (hurt_at_ + 1) % int(hurts_.size());
      health_ = c.status->hp;
      hurt_timer_ = 0;
    } else if (++hurt_timer_ > 120) {
      forget_hurts(c);
    }
  }

  void forget_hurts(FamiliarContext& c) {
    hurts_.fill(0);
    hurt_at_ = hurt_timer_ = 0;
    health_ = c.status->hp;
  }

  bool start(Care care, int which = 0) {
    care_ = care;
    which_ = which;
    step = TO_HIM;
    anim.play(HOVER_POSE);
    return true;
  }

  // The medicine if there is some and her luck holds; the first time there
  // is none she goes to tell him so.
  bool treat(FamiliarContext& c, Care care, bool has, int chance, int which = 0) {
    if (has && c.random() % 100 <= chance) {
      if (care != POTION) shrugged_[care] = false;
      return start(care, which);
    }
    if (shrugged_[care] || (care == POTION && has)) return false;
    shrugged_[care] = true;
    return start(care, which);
  }

  int potion_wanted(const FamiliarContext& c) const {  // 0 none, 1 a potion, 2 a high one
    const int hp = c.status->hp, most = c.status->hp_max, lately = std::accumulate(hurts_.begin(), hurts_.end(), 0);
    int want = 0;
    if (lately >= most / 2 || hp <= most / 10) want = most < 100 ? 1 : 2;
    if (hp <= most / 4) {
      if (lately >= most / 8) want = 2;
      else if (lately >= most / 16) want = 1;
    }
    return want;
  }

  void look_him_over(FamiliarContext& c) {
    if (!kSkills.loaded()) return;
    take_notes(c);
    if (c.dead) {
      step = APPLE;
      apple_ = 0;
      anim.play(HOVER_POSE);
      return;
    }
    if (check_ < 0 || check_-- > 0) return;
    const Skill& s = skill(c);
    check_ = s.patience;
    // (What she is at already isn't started again, nor what comes after it
    // in this order; something more urgent takes its place.)
    if (care_ == HAMMER) return;
    if (c.player->state == PlayerState::Stone && !c.moving && count(c, kHammer) && c.random() % 100 <= s.hammer) {
      start(HAMMER);
      return;
    }
    if (care_ == UNCURSE) return;
    if (c.status->curse > 0 && treat(c, UNCURSE, count(c, kUncurse), s.uncurse)) return;
    if (care_ == ANTIVENOM) return;
    if (c.poisoned && treat(c, ANTIVENOM, count(c, kAntivenom), s.antivenom)) return;
    if (element_blows_ >= 10) {
      const auto e = std::find_if(std::begin(kElements), std::end(kElements), [&](int bit) { return element_ & bit; });
      const size_t n = size_t(e - std::begin(kElements));
      if (n < kResists.size() && !c.status->buffs[size_t(kResists[n].buff)] && count(c, kResists[n].item) &&
          c.random() % 100 <= s.resist) {
        element_blows_ = element_timer_ = 0;
        start(RESIST, int(n));
        return;
      }
    }
    if (care_ == POTION) return;
    if (const int want = potion_wanted(c))
      if (treat(c, POTION, count(c, hand_item::POTION) || count(c, hand_item::HIGH_POTION), s.heal, want - 1)) forget_hurts(c);
  }

  void nurse(FamiliarContext& c) {
    const bool his_right = !c.player->facing_left;
    switch (step) {
      case TO_HIM: {
        const FamiliarContext::Spot by{fx_floor(c.player->x) + (his_right ? 24 : -24), fx_floor(c.player->y) - 24};
        approach(by, FX(2.0), 0x180);
        flutter();
        if (distance(by) >= 2) break;
        if (care_ == POTION && !count(c, item())) which_ = 1 - which_;
        timer = 0;
        right = !his_right;
        if (!count(c, item())) {
          const bool brief = care_ == HAMMER || care_ == RESIST;
          anim.play(brief ? SHRUG_BRIEF : SHRUG);
          if (brief) c.sound(sfx::FAERIE_NO_MEDICINE);
          step = brief ? AFTER : NOTHING_LEFT;
          break;
        }
        anim.play(care_ == HAMMER ? HAMMER_BLOW : GIVE);
        if (care_ == HAMMER) c.sound(sfx::FAERIE_HAMMER_A + c.random() % 4);
        step = USE;
        break;
      }
      case USE:
        if (care_ != HAMMER) right = his_right;
        if (anim.pose == (care_ == HAMMER ? 5 : 11)) give(c);
        break;
      case NOTHING_LEFT:
        right = !his_right;
        if (anim.pose != 32 && anim.anim == SHRUG) break;
        c.sound(sfx::FAERIE_NO_MEDICINE);
        timer = 0;
        step = AFTER;
        break;
      default:
        if (++timer > 60) step = SETTLE;
        break;
    }
  }

  void give(FamiliarContext& c) {
    if (uint8_t& left = count(c, item()); left) --left;
    switch (care_) {
      case HAMMER:
        c.sound(sfx::LEVER_METAL_BANG);
        c.shake = 16;
        c.wake_stone = true;
        scatter(c, 1);
        break;
      case UNCURSE:
        c.sound(sfx::FAERIE_HEALING);
        c.status->curse = 0;
        scatter(c, 4);
        break;
      case ANTIVENOM:
        c.sound(sfx::FAERIE_HEALING);
        c.poisoned = false;
        c.status->poison = 0;
        scatter(c, 3);
        break;
      case RESIST: {
        const Resist& r = kResists[size_t(which_)];
        c.sound(sfx::FAERIE_HAMMER_A + c.random() % 4);
        c.status->buffs[size_t(std::clamp(r.buff, 0, Status::BUFFS - 1))] = Status::BUFF_FRAMES;
        c.status->make_all(*c.items);
        c.drink = item();  // with the potion's own show, unless he is drinking already
        scatter(c, r.dust);
        break;
      }
      default:
        c.sound(sfx::FAERIE_POTION);
        c.drink = item();
        scatter(c, 2);
        break;
    }
    timer = 0;
    step = AFTER;
  }

  // The Life Apple: while the world stands still she flies above him, lets
  // fall its light, and he rises with all his strength.
  void raise_him(FamiliarContext& c) {
    enum { WAIT = 24, FLYING = 25, ARRIVED = 26, GONE = 1000 };
    if (apple_ >= GONE) return;  // there was none, and nothing she can do
    if (count(c, kLifeApple) || apple_ > WAIT) c.saving = c.dead;
    if (apple_ <= WAIT) {
      if (++apple_ <= WAIT) return;
      if (!count(c, kLifeApple)) {
        anim.play(DESPAIR);
        c.sound(sfx::FAERIE_OH_NO);
        apple_ = GONE;
        return;
      }
      --count(c, kLifeApple);
    }
    c.hold_world = true;
    if (apple_ == FLYING) {
      const FamiliarContext::Spot over = wander(c, {fx_floor(c.player->x), fx_floor(c.player->y) - 32});
      approach(over, FX(2.0), 0x180);
      flutter();
      if (distance(over) >= 2) return;
      right = !c.player->facing_left;
      right = !right;
      anim.play(RAISE);
      apple_ = ARRIVED;
      timer = 0;
      return;
    }
    if (apple_ == ARRIVED) {
      if (anim.pose != 10 && anim.anim == RAISE) return;
      c.sound(sfx::FAERIE_REGENERATION);
      ++apple_;
      return;
    }
    ++timer;
    constexpr int kDust = 61, kRay = kDust + 61, kRise = kRay + 91, kFree = kRise + 91, kDone = kFree + 61;
    if (timer == kDust) scatter(c, 0);
    if (timer == kRay) { ray_ = 0; ray_x_ = px() + (right ? -4 : 4); }
    if (timer == kRise) c.restored = true;
    if (timer >= kFree) c.hold_world = false;
    if (timer >= kDone) step = SETTLE;
  }

  // --- talk ---

  void speak(FamiliarContext& c, int line, int pose, Step next) {
    c.voice->say(line);
    anim.play(pose);
    check_ = -1;
    step = next;
  }

  void listen(FamiliarContext& c) {
    right = fx_floor(c.player->x) >= px();
    c.busy = c.voice->active();
    if (!c.busy) step = SETTLE;
  }

  void greet(FamiliarContext& c, FamiliarContext::Spot place) {
    place.x += c.player->facing_left ? -2 * gap() : 2 * gap();
    approach(place, kStroll, 3);
    if (step == GREET_SPEAKING) return listen(c);
    flutter();
    if (c.restless || !c.targets.empty() || hushed_ || !c.calm) { step = SETTLE; return; }
    if (distance(place) >= 32) return;
    const bool second = c.random() % 256 > 0x7F;
    if (c.status->familiars[FAERIE].calls == 1) speak(c, second ? 0x473 : 0x472, GREET_FIRST, GREET_SPEAKING);
    else speak(c, second ? 0x479 : 0x476, GREET, GREET_SPEAKING);
  }

  void hint(FamiliarContext& c) {
    const Hint& h = kHints[size_t(hint_)];
    FamiliarContext::Spot at{hint_x_, hint_y_};
    if (h.x < 0) at = {fx_floor(c.player->x) + (c.player->facing_left ? -gap() : gap()), fx_floor(c.player->y) - height()};
    at = wander(c, at);
    approach(at, kStroll, 3);
    if (step == HINT_SPEAKING) return listen(c);
    flutter();
    if (distance(at) >= 32) return;
    // Which line: told apart by where the disc keeps them, one after another.
    static constexpr struct { int line, pose; } kSays[] = {
        {0x492, HOVER_POSE}, {0x48E, HOVER_POSE}, {0x47A, POINT_FAR}, {0x48A, POINT}, {0x47A, POINT}};
    const auto& says = kSays[size_t(std::clamp((h.line - kHints[0].line) / 12, 0, 4))];
    speak(c, says.line, says.pose, HINT_SPEAKING);
  }

  // --- his shoulder ---
  // Her song, "Nocturne", is an addition to the US game, asked for by the
  // project's owner. The code for it is in her program, but only familiar 6
  // gets to it, the Sprite, whose card the Japanese release alone has; the
  // faerie never does. The waits and poses here are the Sprite's. The Sprite
  // also has to be at level 50, and below 90 sings one time in eight: the
  // faerie sings whenever he sits in a chair long enough.

  void sing(FamiliarContext& c) {
    switch (singing_) {
      case WAITING:
        if (seat_timer_ > 0) --seat_timer_;
        else if (c.may_sing && c.targets.empty()) {
          if (!c.song->begin()) { rest(c); break; }
          anim.play(DOZE);
          singing_ = PRELUDE;
          seat_timer_ = 0x421;
        }
        break;
      case PRELUDE:
        if (--seat_timer_ > 0) break;
        anim.play(SING_POSE);
        singing_ = SINGING;
        seat_timer_ = 0x15E1;
        break;
      default:
        if (--seat_timer_ > 0) break;
        anim.play(DOZE);
        singing_ = NOT_SINGING;
        seat_ = 1;
        seat_timer_ = 0x501;
        break;
    }
  }

  void rest(FamiliarContext& c) {
    singing_ = NOT_SINGING;
    seat_ = 0;
    seat_timer_ = 0x500 + c.random() % 0x800 + 0x400;
  }

  void sit(FamiliarContext& c) {
    const Player& p = *c.player;
    const int way = p.facing_left ? -1 : 1;
    const bool chair = p.sub == sub::CHAIR_SIT;
    if (c.restless) {
      if (step == TO_SHOULDER) { step = SETTLE; return; }
      if (step == SEATED) {  // he moves, and off she falls
        anim.play(TUMBLE);
        vx = right ? -FX(0.25) : FX(0.25);
        vy = FX(1.0);
        c.sound(sfx::FAERIE_FALL_OFF_A + c.random() % 4);
        step = TUMBLING;
        return;
      }
    }
    if (step == TO_SHOULDER) {
      const FamiliarContext::Spot seat{fx_floor(p.x) + way * (chair ? 16 : -6), fx_floor(p.y) - (chair ? 8 : 12)};
      approach(seat, FX(0.5), 0x180);
      flutter();
      if (distance(seat) >= 2) return;
      right = p.facing_left != chair;
      anim.play(SIT);
      if (chair && FamiliarSong{}.begin()) {
        singing_ = WAITING;
        seat_timer_ = kSingAfter;
      } else {
        rest(c);
      }
      his_x_ = p.x;
      his_y_ = p.y;
      step = SEATED;
    } else if (step == SEATED) {
      x += p.x - his_x_;
      y += p.y - his_y_;
      his_x_ = p.x;
      his_y_ = p.y;
      if (singing_) return sing(c);
      if (--seat_timer_ > 0) return;
      seat_ = !seat_;
      anim.play(seat_ ? DOZE : SIT);
      seat_timer_ = seat_ ? c.random() % 0x80 + 0x80 : c.random() % 0x800 + 0x400;
    } else {
      move();
      vy -= FX(0.03125);
    }
  }

  void act(FamiliarContext& c) override {
    const FamiliarContext::Spot place = wander(c, perch(c, gap(), height()));
    if (step == SETTLE) {
      const bool greets = how_ == CALLED && !greeted_ && !c.save_or_scene;
      settle(c);
      if (greets) { step = GREET_COMING; check_ = -1; }
      greeted_ = true;
    } else {
      switch (step) {
        case HOVER:
          approach(place, kHoverPace, 4);
          flutter();
          idle_ = c.calm && !c.restless && c.targets.empty() && !resting(c) ? idle_ + 1 : 0;
          if (idle_ > kSitAfter) { step = TO_SHOULDER; anim.play(HOVER_POSE); }
          else if (hint_ >= 0 && kHints.loaded()) {
            hint_x_ = kHints[size_t(hint_)].x + c.origin_x;
            hint_y_ = kHints[size_t(hint_)].y + c.origin_y;
            check_ = -1;
            step = HINT_COMING;
          }
          break;
        case GREET_COMING:
        case GREET_SPEAKING: greet(c, place); break;
        case HINT_COMING:
        case HINT_SPEAKING: hint(c); break;
        case TO_SHOULDER:
        case SEATED:
        case TUMBLING: sit(c); break;
        case APPLE: raise_him(c); break;
        default: nurse(c); break;
      }
    }
    if (step != APPLE && step != HINT_COMING && step != HINT_SPEAKING && (c.calm || step != HOVER)) look_him_over(c);
    if (step != SEATED) {  // up from his chair, or she has him to look after
      singing_ = NOT_SINGING;
      if (c.song->active()) c.song->cut();
    }
    if (anim.step(poses()) == FamiliarAnim::ENDED && step == TUMBLING) step = SETTLE;
    draw();
    drift_dust(c);
    shine(c);
  }

  // --- pictures ---

  void draw() {
    const auto body = [&](const FamiliarAnim& a) {
      if (a.picture(poses()) == 1) return;  // the empty picture: her wings beat too fast to be seen
      SpriteDraw d;
      d.palette = familiar_palette(FAERIE, 0);
      d.flip = right;
      FxPrim& p = look.sprite("fam_faerie", a.picture(poses()), px(), py(), d, -1);
      p.w = 12;
      p.h = 20;
    };
    const size_t n = size_t(std::clamp(anim.anim - 6, 0, 39));
    wings_.play(std::abs(kWings[n].anim));
    wings_.step(poses());
    if (kWings[n].behind) body(wings_);
    body(anim);
    if (!kWings[n].behind) body(wings_);
  }

  // What she spills: a table's row says how many motes, how many at a time
  // and how often, how they fly, their size and colour.
  static int dust(int kind, int field) {
    const auto& row = kDust[size_t(kind)];
    return row[size_t(field * 2)] | row[size_t(field * 2 + 1)] << 8;
  }
  enum { DUST_COUNT, DUST_BATCH, DUST_EVERY, DUST_FLIGHT, DUST_W, DUST_H, DUST_R, DUST_G, DUST_B };

  void scatter(FamiliarContext& c, int kind) {
    if (!kDust.loaded() || kind < 0 || kind >= int(kDust.size())) return;
    Dust d;
    d.kind = kind;
    d.motes.resize(size_t(dust(kind, DUST_COUNT)));
    const int ahead = right ? -1 : 1;
    for (Mote& m : d.motes) {
      m.colour = {dust(kind, DUST_R), dust(kind, DUST_G), dust(kind, DUST_B)};
      switch (dust(kind, DUST_FLIGHT)) {
        case 0:  // out of the apple, up to the sky
          m.x = x + fx_from_int(4 * ahead);
          m.y = y - fx_from_int(26);
          m.vx = (c.random() % 0x2000 - 0x1000) * 16;
          m.left = 1 << 30;
          break;
        case 1:  // chips off the stone
          m.x = x + fx_from_int(-24 * ahead + c.random() % 16 - 8);
          m.y = y + fx_from_int(16);
          m.vx = (c.random() % 0x2000 - 0x1000) * 16;
          m.vy = -(c.random() % 0x1000 + 0x1800) * 16;
          m.left = 45;
          break;
        default:  // out of the bottle
          m.x = x + fx_from_int(14 * ahead);
          m.y = y - fx_from_int(8);
          m.vx = (c.random() % 0x800) * 16 * ahead;
          m.vy = -(c.random() % 0x1000 + 0x800) * 16;
          m.left = 40;
          break;
      }
    }
    dust_.push_back(std::move(d));
  }

  void drift_dust(const FamiliarContext& c) {
    for (Dust& d : dust_) {
      if (d.shown < int(d.motes.size()) && --d.wait <= 0) {
        const int upto = std::min(int(d.motes.size()), d.shown + std::max(1, dust(d.kind, DUST_BATCH)));
        for (; d.shown < upto; ++d.shown) d.motes[size_t(d.shown)].shown = true;
        d.wait = dust(d.kind, DUST_EVERY);
      }
      const int flight = dust(d.kind, DUST_FLIGHT);
      bool any = false;
      for (Mote& m : d.motes) {
        if (!m.shown) continue;
        m.x += m.vx;
        m.y += m.vy;
        if (flight == 0) {
          m.vx = std::abs(m.vx) <= 0x1000 ? 0 : m.vx > 0 ? m.vx - 0x1000 : m.vx + 0x1000;
          m.vy -= FX(0.125);
          if (fx_floor(m.y) < c.origin_y) m.shown = false;
        } else {
          m.vy += flight == 1 ? FX(0.125) : FX(0.09375);
          if (flight == 2) for (int* v : {&m.colour.r, &m.colour.g, &m.colour.b}) *v = std::max(0, *v - 1);
          if (--m.left < 0) m.shown = false;
        }
        if (!m.shown) continue;
        any = true;
        look.box(fx_floor(m.x), fx_floor(m.y), dust(d.kind, DUST_W), dust(d.kind, DUST_H), m.colour, flight == 1 ? 0 : blend_mode::ADD, 1);
      }
      d.flown = any || d.shown < int(d.motes.size());
    }
    std::erase_if(dust_, [](const Dust& d) { return !d.flown; });
  }

  // The apple's light: a shaft from above that opens over the whole picture
  // and closes again.
  void shine(const FamiliarContext& c) {
    if (ray_ < 0) return;
    const int t = ++ray_;
    constexpr int kFallen = 16, kOpens = kFallen + 16, kOpen = kOpens + 60, kCloses = kOpen + 61;
    const int down = std::min(t * 16, 256);
    int wide = 16, light = 0x40, fan = std::min(t * 4, 64);
    if (t > kOpens) {
      wide = std::min(16 + (t - kOpens) * 4, 256);
      light = std::min(0x40 + (t - kOpens) * 4, 0xFF);
    }
    if (t > kCloses) {
      wide = 256 - (t - kCloses) * 8;
      light = std::max(0x40, 0xFF - (t - kCloses) * 4);
      fan = std::max(0, 64 - (t - kCloses));
      if (wide <= 0) { ray_ = -1; return; }
    }
    const int top = c.origin_y, stretch = wide * (128 + c.margin) / 128;  // (a wider picture is covered too)
    for (const int side : {-1, 1})
      look.shade({ray_x_ + side * stretch, ray_x_, ray_x_ + side * stretch, ray_x_}, {top, top, top + down, top + down},
                 {grey(light), grey(0xFF), grey(light), grey(0xFF)}, blend_mode::ADD, 2);
    for (int i = 0; i < 8; ++i) {
      const int a = i * 256, b = a + 256;
      look.shade({ray_x_, ray_x_, ray_x_ + (icos(a) * 96 >> 12), ray_x_ + (icos(b) * 96 >> 12)},
                 {top, top, top + (isin(a) * 96 >> 12), top + (isin(b) * 96 >> 12)}, {grey(fan), grey(fan), grey(0), grey(0)},
                 blend_mode::ADD, 2);
    }
  }
};

}  // namespace

std::unique_ptr<Familiar> make_faerie_familiar() { return std::make_unique<FaerieFamiliar>(); }

}  // namespace rq
