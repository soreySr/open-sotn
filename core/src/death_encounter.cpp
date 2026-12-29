// The Castle Entrance encounter where Death takes Alucard's gear; see
// death_encounter.h.
#include "requiem/game_tables.h"
#include "requiem/death_encounter.h"

#include "requiem/anim_pairs.h"
#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/status.h"
#include "requiem/trig.h"

namespace rq {

namespace {

// Death's animations (decomp: e_death.c, deathAnim1-15): pairs of frames to
// hold and picture, ending 0xFF (hold the last) or 0 (start over).
const GameTable<uint8_t> kGesture1("death_encounter.gesture1", 34);
const GameTable<uint8_t> kFloat("death_encounter.float", 9);
const GameTable<uint8_t> kSettle("death_encounter.settle", 9);
const GameTable<uint8_t> kScythe1("death_encounter.scythe1", 9);
const GameTable<uint8_t> kScythe2("death_encounter.scythe2", 9);
const GameTable<uint8_t> kTake1("death_encounter.take1", 16);
const GameTable<uint8_t> kTake2("death_encounter.take2", 8);
constexpr uint8_t kTake3[] = {16, 30, 0xFF, 0};
const GameTable<uint8_t> kAfterTake("death_encounter.after_take", 16);
const GameTable<uint8_t> kBeforeLeaving("death_encounter.before_leaving", 8);
const GameTable<uint8_t> kLeaving("death_encounter.leaving", 8);
const GameTable<uint8_t> kGesture3("death_encounter.gesture3", 32);
const GameTable<uint8_t> kGesture2("death_encounter.gesture2", 18);
const GameTable<uint8_t> kAppear("death_encounter.appear", 24);
constexpr uint8_t kLand[] = {5, 56, 16, 55, 0xFF, 0};
constexpr int kSwingFrame = 0x3A;

// One frame of one of his animations (anim_pairs.h).
int animate(DeathEncounter::Anim& a, const uint8_t* f) { return play_pairs(a.index, a.timer, a.frame, f); }

// Each stolen item's way out: an angle (4096 a turn) and a speed
// (stolenItemVels), and how long it waits (stolenItemTimers).
constexpr int kItemAngle[6] = {-256, -640, 512, -896, 0, 256};
constexpr int kItemSpeed[6] = {1024, 640, 768, 1024, 512, 896};
const GameTable<int> kItemHold("death_encounter.item_hold", 6);

// speed * cos / 16, rounding towards zero (the original's UnkEntityFunc0).
fx along(int trig, int speed) {
  int v = trig * speed;
  if (v < 0) v += 15;
  return v >> 4;
}

void take_gear(Status& s) {
  for (const int id : DeathEncounter::kStolen) {
    if (id < item::NUM_HAND) {
      for (int k : {slot::HAND_1, slot::HAND_2})
        if (s.equipment[size_t(k)] == id) s.equipment[size_t(k)] = item::EMPTY_HAND;
      s.hand_count[size_t(id)] = 0;
    } else {
      const int b = id - item::NUM_HAND;
      constexpr int empty[5] = {item::EMPTY_HEAD, item::NO_ARMOR, item::NO_CAPE, item::NO_ACCESSORY, item::NO_ACCESSORY};
      for (int k = slot::HEAD; k <= slot::OTHER_2; ++k)
        if (s.equipment[size_t(k)] == b) s.equipment[size_t(k)] = empty[k - slot::HEAD];
      if (b >= 0 && b < item::NUM_BODY) s.body_count[size_t(b)] = 0;
    }
  }
}

}  // namespace

void DeathEncounter::start_manager() {
  active = true;
  step = 0;
  timer = fade = ambience = 0;
  pad = 0;  // its first update takes the pad
  castle_music = done = false;
}

void DeathEncounter::spawn_death(int room_x, int room_y) {
  death_here = true;
  death_step = 0;
  dx = fx_from_int(room_x);
  dy = fx_from_int(room_y);
  dvx = dvy = 0;
  anim = Anim{};
  rotating = false;
  glow = false;
}

void DeathEncounter::start_unscripted(int cam_x, int cam_y) {
  *this = DeathEncounter{};
  scripted = false;
  start_manager();
  spawn_death(cam_x + kDeathX, cam_y + kDeathY);
}

void DeathEncounter::spawn_shadow(fx x, fx y, int frame, int params) {
  for (Shadow& s : shadows) {
    if (s.alive) continue;
    s = Shadow{};
    s.alive = true;
    s.x = x;
    s.y = y;
    s.frame = frame;
    if (params == 0) { s.rotating = true; s.rotate = rotate; s.timer = 0x20; s.fade = 2; }
    else { s.timer = 0x40; s.fade = 1; }
    // Its first picture is at 0x40, before it has begun to fade (update() still steps it this frame).
    ++s.timer;
    s.opacity = 0x40 + s.fade;
    return;
  }
}

namespace {

// His drift, before each step's own rules. While he talks (steps 4-12) he
// bobs: the vertical push swaps direction every 127 frames. While taking
// the gear (13-17) his vertical speed eases to nothing. Leaving (19 on), he
// speeds away up and to the left.
void drift(DeathEncounter& d) {
  const int st = d.death_step;
  if (st >= 4 && st <= 12) {
    if (d.move_timer > 0) --d.move_timer;
    if (d.move_timer == 0) {
      d.move_dir ^= 1;
      d.move_timer = 127;
    }
    d.dvy += d.move_dir ? 0x200 : -0x200;
  } else if (st >= 13 && st <= 17) {
    d.dvy -= ((d.dvy > 0) - (d.dvy < 0)) * 0x200;
  } else if (st >= 19) {
    d.dvx -= 0xC00;
    d.dvy -= FX(0.15625);
  } else {
    return;
  }
  d.dx += d.dvx;
  d.dy += d.dvy;
}

// While the dialogue runs, his steps are beats of one form: play an
// animation; when it ends go to `done` (if any); on the cue flag go to
// `on_cue`. The scythe is drawn raised (2) or lowered (1) as `scythe` says, or
// not at all: floating and taking the gear, he has it in his own pictures.
enum class ScytheRule { None, Lowered, RaisedInGesture, LoweredUnlessFrame30, RaisedUnlessFrame1 };
struct Beat {
  const uint8_t* anim;
  int done;                 // step after the animation ends (-1: keep playing)
  uint32_t cue;             // flag that moves him on at once (0: none)
  int on_cue;
  ScytheRule scythe;
};

const Beat* beat_for(int step) {
  using F = DeathEncounter;
  static const Beat kBeats[] = {
      /* 6 */ {kFloat, -1, F::F_LINE_1, 7, ScytheRule::None},
      /* 7 */ {kGesture1, 8, F::F_LINE_2, 9, ScytheRule::RaisedInGesture},
      /* 8 */ {kFloat, -1, F::F_LINE_2, 9, ScytheRule::None},
      /* 9 */ {kGesture2, 10, F::F_LINE_3, 11, ScytheRule::Lowered},
      /* 10 */ {kFloat, -1, F::F_LINE_3, 11, ScytheRule::None},
      /* 11 */ {kGesture3, 12, F::F_TAKE, 13, ScytheRule::Lowered},
      /* 12 */ {kFloat, -1, F::F_TAKE, 13, ScytheRule::None},
      /* 13 */ {kTake1, 14, 0, 0, ScytheRule::Lowered},
      /* 14 */ {kTake2, 15, 0, 0, ScytheRule::None},
      /* 15 */ {kTake3, 16, 0, 0, ScytheRule::None},
      /* 16 */ {kAfterTake, 18, 0, 0, ScytheRule::LoweredUnlessFrame30},
      /* 17 */ {nullptr, -1, 0, 0, ScytheRule::None},
      /* 18 */ {kBeforeLeaving, 19, 0, 0, ScytheRule::RaisedUnlessFrame1},
  };
  return step >= 6 && step <= 18 && kBeats[step - 6].anim ? &kBeats[step - 6] : nullptr;
}

int scythe_for(ScytheRule rule, int frame) {
  switch (rule) {
    case ScytheRule::None: return 0;
    case ScytheRule::Lowered: return 1;
    case ScytheRule::RaisedInGesture: return frame >= 7 && frame < 11 ? 2 : 1;
    case ScytheRule::LoweredUnlessFrame30: return frame != 30 ? 1 : 0;
    case ScytheRule::RaisedUnlessFrame1: return frame != 1 ? 2 : 1;
  }
  return 0;
}

}  // namespace

void DeathEncounter::update_death(int cam_y, uint32_t& f) {
  // A new step starts its animation over, but the picture he is in stays until
  // that has given another (SetStep): there is no frame without him, and he
  // stands in the last one all the while his glow brightens (step 4).
  auto go = [&](int s) {
    death_step = s;
    anim.index = anim.timer = 0;
  };
  // What starts with a step reached by an animation ending.
  auto arrive = [&](int s) {
    go(s);
    if (s == 15) sounds.push_back(SFX_TAKES_ITEMS);  // the gear is gone
    if (s == 16) f |= F_TAKEN;
    if (s == 19) {  // off he goes, laughing
      sounds.push_back(SFX_LAUGH);
      dvx = FX(1.0);
      dvy = FX(5.0);
      move_timer = 0;
    }
  };
  drift(*this);
  if (const Beat* b = beat_for(death_step)) {
    const bool ended = animate(anim, b->anim) == 0;
    if (ended && b->done >= 0) arrive(b->done);
    scythe_mode = scythe_for(b->scythe, anim.frame);
    if (b->cue && (f & b->cue)) go(b->on_cue);
    return;
  }
  switch (death_step) {
    case 0:  // unseen, until Alucard walks in
      if (!(f & F_DEATH_COMES)) return;
      scythe_here = true;
      scythe_mode = 0;
      scythe = Anim{};
      go(1);
      return;
    case 1:  // appearing; then lowered 16 px for the spin
      if (animate(anim, kAppear) != 0) return;
      go(2);
      rotating = true;
      rotate = 0x1000;
      dy = fx_from_int(fx_floor(dy) + 16);
      anim.frame = kSwingFrame;
      base_x = dx;
      base_y = dy;
      return;
    case 2: {  // a full turn, sweeping 0x1D px out and 0x28 up, leaving shadows
      rotate -= 0x40;
      const int turned = 0x1000 - rotate;
      dx = base_x + fx_from_int(turned * 0x1D / 0x1000);
      dy = base_y - fx_from_int(turned * 0x28 / 0x1000);
      if ((rotate & 0x70) == 0) spawn_shadow(dx, dy, kSwingFrame, 0);
      if (rotate != 0) return;
      rotating = false;
      go(3);
      return;
    }
    case 3:  // landing 16 px above the spin's start, with a laugh
      dx = base_x;
      dy = base_y - fx_from_int(16);
      if (animate(anim, kLand) != 0) return;
      go(4);
      sounds.push_back(SFX_LAUGH);
      move_timer = 64;
      move_dir = 0;
      counter = 0;
      return;
    case 4:  // his glow brightens; the dialogue box opens at 96
      counter += 4;
      glow = true;
      glow_level = counter;
      if (counter == 96) f |= F_IN_PLACE;
      if (counter != 128) return;
      glow = false;
      counter = 32;
      go(5);
      anim.frame = 16;
      return;
    case 5:  // settling for 32 frames
      animate(anim, kSettle);
      if (--counter == 0) go(6);
      return;
    case 19:  // away, shedding a shadow every 4 frames, until well off screen
      animate(anim, kLeaving);
      scythe_mode = scythe_for(ScytheRule::RaisedUnlessFrame1, anim.frame);
      if ((move_timer & 3) == 0) spawn_shadow(dx, dy, anim.frame, 1);
      ++move_timer;
      if (fx_floor(dy) - cam_y >= -32) return;
      f |= F_GONE;
      death_here = scythe_here = false;
      death_step = 20;
      return;
    default:
      return;
  }
}

void DeathEncounter::update(const Player& p, int cam_x, int cam_y, Status& status, uint32_t& f) {
  sounds.clear();

  // --- the manager ---
  if (active) {
    if (step < 4 && --ambience <= 0) { ambience = 512; sounds.push_back(sfx::DEATH_AMBIENCE); }
    switch (step) {
      case 0:
        f |= F_READY;
        pad = BTN_RIGHT;
        step = 1;
        break;
      case 1:
        if (fx_floor(p.x) - cam_x < kWalkToScreenX) {
          pad = BTN_RIGHT;
        } else {
          f |= F_DEATH_COMES;
          pad = 0;
          step = 2;
        }
        break;
      case 2:
        pad = 0;
        if (f & F_TAKEN) {
          take_gear(status);
          sounds.push_back(sfx::DEATH_SWISH);
          for (int i = 0; i < 6; ++i) {
            Item& it = items[size_t(i)];
            it = Item{};
            it.alive = true;
            it.id = kStolen[size_t(i)];
            it.x = p.x;
            it.y = p.y;
            it.vx = along(icos(kItemAngle[i]), kItemSpeed[i]);
            it.vy = along(isin(kItemAngle[i]), kItemSpeed[i]);
            it.hold = kItemHold[i];
            it.step = 3;
            it.timer = 16;
          }
          timer = 16;
          step = 3;
        }
        break;
      case 3:
        pad = 0;
        if (timer > 0) --timer;
        if ((f & F_GONE) && timer == 0) step = 4;
        break;
      case 4:
        fade += 8;
        if (fade >= 240) {
          fade = 240;
          castle_music = true;
          sounds.push_back(0xA1);  // SET_RELEASE_RATE_HIGH_20_21: the ambience lets go
          step = 5;
        }
        break;
      case 5:
        fade -= 8;
        if (fade <= 0) { fade = 0; active = false; pad = 0; }
        break;
    }
  }

  // --- stand-in beats, only without the script ---
  if (!scripted) {
    if (f & F_IN_PLACE) { f &= ~uint32_t(F_IN_PLACE); beat = 0; beat_timer = kBeatFrames; }
    if (beat_timer > 0 && --beat_timer == 0 && beat < 4) {
      static constexpr uint32_t kBeats[] = {F_LINE_1, F_LINE_2, F_LINE_3, F_TAKE};
      f |= kBeats[beat++];
      if (beat < 4) beat_timer = kBeatFrames;
    }
  }

  // --- Death, then his scythe (the next slot) ---
  if (death_here) update_death(cam_y, f);
  if (scythe_here) {
    switch (scythe_mode) {
      case 1: animate(scythe, kScythe1); break;
      case 2: animate(scythe, kScythe2); break;
      case 3: animate(scythe, kScythe2); spawn_shadow(dx, dy, scythe.frame, 1); break;
      default: scythe.frame = 0; break;
    }
    scythe_mode = 0;  // unless he tells it again next frame
  }
  for (Shadow& s : shadows) {
    if (!s.alive) continue;
    s.opacity -= s.fade;
    if (--s.timer <= 0 || s.opacity <= 0) s.alive = false;
  }

  // --- the stolen items ---
  for (Item& it : items) {
    if (!it.alive) continue;
    switch (it.step) {
      case 3: {  // out of him, growing
        const int half = (16 - it.timer) * 7 / 16;
        it.left = it.top = -half;
        it.right = it.bottom = half;
        it.x += it.vx;
        it.y += it.vy;
        if (--it.timer == 0) { it.step = 4; it.timer = it.hold; }
        break;
      }
      case 4:  // waiting, flashing
        it.left = it.top = -7;
        it.right = it.bottom = 7;
        if ((it.timer >> 1) & 1) { it.r = 192; it.g = it.b = 64; }
        else { it.r = it.g = it.b = 128; }
        if (--it.timer == 0) { it.step = 5; it.timer = 8; it.r = it.g = it.b = 128; sounds.push_back(SFX_YOINK); }
        break;
      case 5:  // yoink: the top first
        it.top -= 0x20;
        if (--it.timer == 0) { it.step = 6; it.timer = 16; }
        break;
      case 6:  // then the bottom
        it.bottom -= 0x10;
        if (--it.timer == 0) it.alive = false;
        break;
    }
  }

  flags = f;
  bool items_left = false;
  for (const Item& it : items) items_left |= it.alive;
  if (!active && !death_here && !items_left && step == 5) done = true;
}

}  // namespace rq
