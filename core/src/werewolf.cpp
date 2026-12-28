// The Werewolf of the arena (arena_fight.h): he slides, dashes, spins,
// throws a wave of light, and lets the Minotaur throw him.
#include <utility>

#include "arena_fight.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"

namespace rq {

using namespace tools;
using namespace arena;

namespace {

const GameTable<int16_t> kWall("werewolf.wall", 4), kGround("werewolf.ground", 8);
constexpr Feelers kPlain(27, 6);
const int16_t* walls() { return kWall.loaded() ? kWall.data() : kPlain.wall; }
const int16_t* floors() { return kGround.loaded() ? kGround.data() : kPlain.ground; }
const GameTable<uint8_t> kStand("werewolf.stand", 12), kWalk("werewolf.walk", 16), kPunch("werewolf.punch", 32), kReady("werewolf.ready", 8),
    kWave("werewolf.wave", 16), kSlide("werewolf.slide", 20), kDash("werewolf.dash", 12), kDashEnd("werewolf.dash_end", 16),
    kPain("werewolf.pain", 12), kMelt("werewolf.melt", 28), kCurl("werewolf.curl", 12);
const GameTable<int8_t> kBoxes("werewolf.boxes", 160), kReachBoxes("werewolf.reach_boxes", 76);
const GameTable<uint8_t> kBoxOf("werewolf.box_of", 68), kReachBoxOf("werewolf.reach_box_of", 68);

constexpr int kId = 0xCE, kReachId = 0xCF, kWaveId = 0xD0, kBlastId = 0xD1;
constexpr int kHalf = 8, kFeet = 0x1B;
// Pictures he holds.
enum : int { THROWN = 8, DROPPING = 0xA, LANDED = 0xB, CROUCHED = 0xC, BALL = 0x17, BLUR_A = 0x18, BLUR_B = 0x19, AIMING = 0x1B, DASHING = 0x2B,
             HOPPING = 0x2F, WAVE_FLAT = 0x39 };
constexpr int kRoll = 0x100, kFastRoll = 0x180;
constexpr int kHighest = 0x2C, kHangs = 0x28;

int colours(const EnemyContext& c) { const auto* in = c.init_for(kId); return in ? in->at(3) : 0x210; }
bool strikes_floor(Enemy& e, EnemyContext& c) { return enemy_land(e, c, floors()) & 1; }

void hum(const Enemy& e, EnemyContext& c) {
  if (c.timer % 8 == 0) noise(c, e, sfx::WEREWOLF_SPIN_ATTACK);
}
// His shape hangs behind him, every fourth frame.
void leave_shadow(const Enemy& e, EnemyContext& c) {
  if (c.timer % 4) return;
  Enemy s = shade(e, EnemyKind::WerewolfShadow, 0);
  s.z = e.z - 1;
  s.palette = ALONE | (colours(c) + 9);
  s.blend = blend_mode::ADD;
  s.opacity = 0x60;
  s.rotate = e.rotate;
  s.frame = e.frame;
  emit(c, s);
}
// There and not there while he gathers himself.
void flicker(Enemy& e, const EnemyContext& c) {
  e.blend = e.flash ? blend_mode::NONE : c.timer & 1 ? blend_mode::ADD : blend_mode::QUARTER;
}

void hop_and_wave(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0: {
      // If the Minotaur is beside him and faces the same way, the wave is
      // meant for him to strike on.
      Enemy* mino = partner(c, e);
      const bool together = mino && mino->flip == e.flip && std::abs(px(*mino) - px(e)) < 0x20;
      Fighter{e}.sign(together);
      if (mino) Fighter{*mino}.sign(!together);
      e.step_s = 1;
      [[fallthrough]];
    }
    case 1:
      if (play(e, kReady)) break;
      sub(e, 2);
      e.frame = HOPPING;
      e.vx = ahead(e, FX(2));
      e.vy = -FX(2);
      break;
    case 2:
      if (strikes_floor(e, c)) sub(e, 3);
      break;
    default: {
      const bool plays = play(e, kWave);
      if (ends_pair(e, 4)) {
        noise(c, e, sfx::EXPLODE_F);
        Enemy w = child_of(c, e, EnemyKind::WerewolfWave, "werewolf_wave", Fighter{e}.sign());
        w.y -= fx_from_int(0x10);
        w.flip = e.flip;
        emit(c, w);
      }
      if (!plays) go(e, WOLF_WALK);
    }
  }
}

void slide(Enemy& e, EnemyContext& c) {
  if (!e.step_s) {
    e.step_s = 1;
    e.vx = e.vy = 0;
    face_him(e, c);
  }
  enemy_walk(e, c, walls());
  const bool plays = play(e, kSlide);
  ease(e.vx, 16);
  if (ends_pair(e, 3)) {
    noise(c, e, sfx::SCRAPE_B);
    e.vx = ahead(e, FX(4));
  }
  if (!plays) go(e, STAND);
}

void dash(Enemy& e, EnemyContext& c) {
  flicker(e, c);
  switch (e.step_s) {
    case 0:
      e.vx = e.vy = 0;
      Fighter{e}.sign(false);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (Fighter{e}.sign() || !partner(c, e)) sub(e, 2);
      break;
    case 2: {
      const bool plays = play(e, kDash);
      if (ends_pair(e, 1)) {
        e.vx = ahead(e, FX(6));
        e.timer = 0x30;
      }
      if (!plays) sub(e, 3);
      break;
    }
    case 3:
      enemy_walk(e, c, walls());
      ease(e.vx, 64);
      e.frame = DASHING;
      if (--e.timer <= 0) sub(e, 4);
      break;
    default:
      enemy_walk(e, c, walls());
      ease(e.vx, 16);
      if (play(e, kDashEnd)) break;
      e.blend = blend_mode::NONE;
      go(e, WOLF_WALK);
  }
}

// He rolls into the Minotaur's swing, is sent up to the ceiling, and comes
// down on Alucard from there.
void launch(Enemy& e, EnemyContext& c) {
  enum : int { START, CURL, ROLL, STRUCK, FLY, TURN, AIM, FALL, REST };
  Enemy* mino = partner(c, e);
  switch (e.step_s) {
    case START:
      Fighter{e}.sign(false);
      if (!mino) return go(e, WOLF_SLIDE);
      face(e, px(*mino));
      e.vx = ahead(e, FX(3.5));
      e.vy = 0;
      e.step_s = CURL;
      [[fallthrough]];
    case CURL:
      if (play(e, kCurl)) break;
      sub(e, ROLL);
      e.frame = BALL;
      break;
    case ROLL: {
      enemy_walk(e, c, walls());
      e.rotate -= kRoll;
      hum(e, c);
      leave_shadow(e, c);
      if (!mino) {
        e.vy = 0;
        sub(e, FALL);
        break;
      }
      const int apart = e.flip ? px(*mino) - px(e) : px(e) - px(*mino);
      if (apart >= 0x20) break;
      Fighter{*mino}.sign(true);
      e.rotate = 0;
      sub(e, STRUCK);
      break;
    }
    case STRUCK:
      e.vx = (fx_from_int(c.player_x) - e.x) / 64;
      e.vy = -FX(8.5);
      e.flip = e.vx > 0;
      e.frame = THROWN;
      e.step_s = FLY;
      break;
    case FLY:
      drift(e);
      e.vy += FX(0.25);
      if (py(e) >= kHighest) break;
      e.y = fx_from_int(kHighest);
      e.timer = 8;
      e.step_s = TURN;
      break;
    case TURN:
      e.frame = BALL;
      e.rotate -= kFastRoll;
      if (--e.timer) break;
      e.timer = 12;
      e.step_s = AIM;
      break;
    case AIM: {
      e.frame = AIMING;
      e.rotate = 0;
      if (--e.timer) break;
      const int to = iatan2(c.player_y - py(e), c.player_x - px(e));
      e.vx = icos(to) * 0x50;
      e.vy = isin(to) * 0x50;
      e.attack_timer = e.contact_damage;
      e.contact_damage *= 2;
      e.step_s = FALL;
      break;
    }
    case FALL:
      e.frame = BALL;
      e.rotate -= kFastRoll;
      hum(e, c);
      leave_shadow(e, c);
      if (!strikes_floor(e, c)) break;
      noise(c, e, sfx::STOMP_HARD_B);
      if (e.attack_timer) e.contact_damage = e.attack_timer;
      e.attack_timer = 0;
      e.timer = 0x10;
      e.step_s = REST;
      break;
    default:
      e.rotate = 0;
      e.frame = CROUCHED;
      if (--e.timer <= 0) go(e, WOLF_WALK);
  }
}

// Up to the ceiling, over Alucard's head, and down as the Minotaur jumps.
void hang_and_drop(Enemy& e, EnemyContext& c) {
  enum : int { START, CURL, CLIMB, HANG, DROP, REST };
  if (e.step_s < REST) flicker(e, c);
  const auto blur = [&] {
    e.rotate -= kRoll;
    e.frame = c.timer & 1 ? BLUR_A : BLUR_B;
    hum(e, c);
  };
  switch (e.step_s) {
    case START:
      face_him(e, c);
      Fighter{e}.sign(false);
      e.step_s = CURL;
      [[fallthrough]];
    case CURL:
      if (play(e, kCurl)) break;
      e.vx = 0;
      e.vy = -FX(4);
      e.step_s = CLIMB;
      break;
    case CLIMB:
      drift(e);
      blur();
      leave_shadow(e, c);
      if (py(e) < kHangs) e.step_s = HANG;
      break;
    case HANG:
      face_him(e, c);
      e.vx = ahead(e, FX(2.5));
      e.vy = 0;
      drift(e);
      blur();
      if (!Fighter{e}.sign() && partner(c, e)) break;
      e.rotate = 0;
      e.frame = DROPPING;
      e.vx = 0;
      e.vy = FX(2);
      e.step_s = DROP;
      break;
    case DROP: {
      if (!strikes_floor(e, c)) break;
      e.frame = LANDED;
      e.blend = blend_mode::NONE;
      for (int n = 0; n < 3; ++n) {
        Enemy b = child_of(c, e, EnemyKind::WerewolfBlast, "werewolf_blast", n > 0);
        b.x += fx_from_int(n == 0 ? 0 : n == 1 ? -0x24 : 0x24);
        b.y += fx_from_int(kFeet);
        b.z = e.z - 1;
        emit(c, b);
      }
      noise(c, e, sfx::FIREBALL_SHOT_A);
      e.timer = 0x40;
      e.step_s = REST;
      break;
    }
    default:
      if (--e.timer <= 0) go(e, WOLF_WALK);
  }
}

// Through the Minotaur's breath, throwing it all round him.
void spin_in_breath(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      Fighter{e}.sign(false);
      face_him(e, c);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (Fighter{e}.sign() || !partner(c, e)) sub(e, 2);
      break;
    case 2:
      if (play(e, kCurl)) break;
      sub(e, 3);
      e.frame = BALL;
      e.vx = ahead(e, FX(3.5));
      e.vy = 0;
      e.timer = 0x40;
      break;
    default:
      enemy_walk(e, c, walls());
      e.rotate -= kRoll;
      hum(e, c);
      leave_shadow(e, c);
      if (partner(c, e)) {
        const int turn = e.flip ? -e.rotate : e.rotate;
        Enemy b = breath(c, e, turn);
        b.x += isin(turn) * 0xC0;
        b.y -= icos(turn) * 0xC0;
        emit(c, b);
      }
      if (--e.timer > 0) break;
      e.rotate = 0;
      go(e, WOLF_WALK);
  }
}

void die(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.hitbox_state = 0;
      e.rotate = 0;
      e.vx = e.vy = 0;
      e.blend = blend_mode::NONE;
      e.opacity = -1;
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      e.frame = 0xC;
      if (strikes_floor(e, c)) sub(e, 2);
      break;
    case 2: {
      if (play(e, kPain)) break;
      noise(c, e, sfx::EXPLODE_A);
      Enemy p = shade(e, EnemyKind::WerewolfPyre, 0);
      p.y += fx_from_int(kFeet);
      emit(c, p);
      sub(e, 3);
      break;
    }
    default:
      if (!play(e, kMelt)) e.gone = true;
  }
}

// ---- What he leaves about ----

// Its picture leans with how it flies. e.params: the Minotaur is to strike it on.
void fly_wave(Enemy& e, EnemyContext& c) {
  if (on(c, LairFight::DYING)) { e.gone = true; return; }
  if (e.step == 0) {
    dress(e, c, kWaveId, 3);
    e.step = e.params ? 1 : 2;
    e.vx = ahead(e, FX(4.5));
    e.vy = 0;
    e.frame = WAVE_FLAT;
    if (!e.params)
      if (Enemy* mino = kin(c, e, EnemyKind::Minotaur)) Fighter{*mino}.sign(true);
  }
  drift(e);
  if (e.step == 1) {
    Enemy* mino = kin(c, e, EnemyKind::Minotaur);
    if (!mino || mino->defeated) {
      e.step = 2;
    } else {
      noise(c, e, sfx::ANIME_SWORD_B);
      const int past = (px(e) - px(*mino)) * (e.vx > 0 ? 1 : -1);
      if (past > 0x10) {
        Fighter{*mino}.sign(true);  // it has missed him
        e.step = 2;
      } else if (past > -0x10) {
        Fighter{*mino}.sign(true);
        e.vx *= -2;
        e.vy = FX(2);
        e.flip = !e.flip;
        e.frame = WAVE_FLAT;
        e.step = 3;
      }
    }
  }
  if (e.step == 2) {
    e.vy -= 0x1400;
    const int lean = std::clamp(int(int64_t(-e.vy) * 4 / std::max<fx>(std::abs(e.vx), 1)), 0, 4);
    e.frame = WAVE_FLAT + lean;
  }
  if (std::abs(px(e) - c.cam_x - 0x80) > 0x180 || py(e) - c.cam_y < -0x40) e.gone = true;
}

// A burst of fire out of the floor: e.sub px of it are out.
void burn_blast(Enemy& e, EnemyContext& c) {
  constexpr int kTall = 0x40;
  const bool small = e.params;
  if (e.step == 0) {
    dress(e, c, kBlastId, 3);
    e.anim_set = 0;
    e.frame = 0;
    e.off_back = 0;
    e.half_w = small ? 0xC : 0x18;
    e.half_h = 0;
    e.hitbox_state = 1;
    e.sub = 0;
    e.step = 1;
  }
  const int speed = small ? 2 : 4;
  if (e.step == 1) {
    e.sub += speed;
    if (e.sub >= kTall) { e.sub = kTall; e.step = 2; }
  } else {
    e.sub -= speed;
    if (e.sub <= 0) { e.gone = true; return; }
  }
  e.half_h = e.sub / 2;
  e.off_y = -e.half_h;
}

// Flames that swirl up from where he melts, three every fourth frame.
void burn_pyre(Enemy& e, EnemyContext& c) {
  constexpr int kLasts = 0x140;
  if (c.timer % 32 == 0) noise(c, e, sfx::FIREBALL_SHOT_B);
  if (++e.timer > kLasts) { e.gone = true; return; }
  if (e.timer % 4) return;
  for (int n = 0; n < 3; ++n) {
    Enemy f = puff(e, 0, 0, 0);
    f.kind = EnemyKind::WerewolfFlame;
    f.anchor = px(e);
    f.spin = e.timer * 0x58 + n * 0x555;
    f.vy = -FX(3);
    f.scale_x = f.scale_y = 0x80;
    emit(c, f);
  }
}
void swirl_flame(Enemy& e, EnemyContext&) {
  constexpr int kWide = 0x18;
  e.spin += 0x60;
  e.x = fx_from_int(e.anchor) + icos(e.spin) * 16 * kWide * e.opacity / 0x80;
  e.y += e.vy;
  e.z = 0x90 + (isin(e.spin) > 0 ? 4 : -4);
  e.opacity -= 4;
  play(e, puff_pictures());
  if (e.opacity <= 0) e.gone = true;
}

}  // namespace

void arena::update_werewolf(Enemy& e, EnemyContext& c) {
  if (e.defeated && e.step != WOLF_DEATH) go(e, WOLF_DEATH);
  switch (e.step) {
    case ARRIVE:
      if (!e.step_s) {
        dress(e, c, kId, 3);
        e.z += 8;
        Enemy reach = child_of(c, e, EnemyKind::WerewolfReach, "werewolf_reach");
        reach.hitbox_state = 0;
        emit(c, reach);
      }
      play(e, kStand);
      enemy_land(e, c, floors());
      if (!arriving(e, c, colours(c))) go(e, STAND);
      break;
    case STAND:
      play(e, kStand);
      if (stands(e, c, WOLF_WALK)) break;
      if (!faces_him_facing(e, c) || gap_x(e, c) >= 0x38 || !he_nears(e, c)) break;
      Fighter{e}.ready(false);
      go(e, WOLF_PUNCH);
      break;
    case WOLF_WALK:
      if (walks(e, c, FX(1.125), kWalk, walls())) go(e, STAND);
      break;
    case WOLF_PUNCH: {
      const bool plays = play(e, kPunch);
      if (ends_pair(e, 6)) noise(c, e, sfx::WHIP_TWIRL_SWISH);
      if (!plays) go(e, STAND);
      break;
    }
    case WOLF_WAVE: hop_and_wave(e, c); break;
    case WOLF_SLIDE: slide(e, c); break;
    case WOLF_DASH: dash(e, c); break;
    case WOLF_DROP: hang_and_drop(e, c); break;
    case WOLF_LAUNCH: launch(e, c); break;
    case WOLF_SPIN: spin_in_breath(e, c); break;
    default: die(e, c); return;
  }
  if (e.hitbox_state && kBoxOf.loaded()) wear_box(e, e.frame, kBoxes, kBoxOf, kBoxOf.size());
  keep_inside(e, kHalf);
}

void arena::update_werewolf_reach(Enemy& e, EnemyContext& c) {
  const Enemy* him = kin(c, e, EnemyKind::Werewolf);
  if (!him || him->defeated) { e.gone = true; return; }
  if (e.step == 0) {
    dress(e, c, kReachId, 3);
    e.frame = 0;
    e.step = 1;
  }
  e.x = him->x;
  e.y = him->y;
  e.flip = him->flip;
  e.hitbox_state = him->hitbox_state && kReachBoxOf.loaded() ? 1 : 0;
  if (e.hitbox_state) wear_box(e, him->frame, kReachBoxes, kReachBoxOf, kReachBoxOf.size());
}

// The smaller things he makes.
void arena::update_werewolf_wave(Enemy& e, EnemyContext& c) {
  constexpr int kFade = 8;
  using Ways = std::pair<EnemyKind, void (*)(Enemy&, EnemyContext&)>;
  static constexpr Ways kWays[] = {{EnemyKind::WerewolfWave, fly_wave}, {EnemyKind::WerewolfBlast, burn_blast}, {EnemyKind::WerewolfPyre, burn_pyre},
                                   {EnemyKind::WerewolfFlame, swirl_flame}};
  for (const Ways& w : kWays)
    if (w.first == e.kind) return w.second(e, c);
  e.opacity = std::max(0, e.opacity - kFade);  // a shadow only fades
  e.gone = e.opacity == 0;
}

}  // namespace rq
