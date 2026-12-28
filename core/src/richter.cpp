// Richter's body and mind (richter.h). Our own implementation of the rules
// of the original's src/boss/bo6 (richter.c, us_39144.c) and of the parts
// of src/ric it shares; every number it stores as data is a ric.* game
// table read from the disc. His weapons are in richter_weapons.cpp.
#include "requiem/richter.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "requiem/anim_pairs.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/status.h"
#include "requiem/trig.h"

namespace rq {
namespace {

using namespace ric;

// All his poses, one after another: (frames, picture | box << 9) pairs.
const GameTable<uint16_t> kPoses("ric.anims", 708);
// His hit boxes: centre x (ahead) and y, half width and height.
const GameTable<int8_t> kBoxes("ric.boxes", 72);
constexpr int BOXES = 18;
// The colours he flickers through when struck by lightning, by pose.
const GameTable<uint16_t> kShock("ric.shock_palettes", 16);

// Where each of his motions starts in ric.anims (in pairs).
enum : int {
  POSE_LOOK_UP = 0, POSE_RUN_STOP = 2, POSE_STAND = 10, POSE_WATCH = 59, POSE_WALK = 61, POSE_DUCK_QUICK = 71,
  POSE_CROUCH = 75, POSE_LAND_RUN = 77, POSE_DUCK = 79, POSE_RISE = 83, POSE_JUMP = 87, POSE_JUMP_AHEAD = 94,
  POSE_DROP_ARMS = 101, POSE_FALL = 104, POSE_DIE = 108, POSE_BACK_HOP = 114, POSE_WHIP = 125, POSE_WHIP_LOW = 133,
  POSE_WHIP_AIR = 141, POSE_THROW = 149, POSE_THROW_AIR = 169, POSE_RUN = 183, POSE_REEL = 192, POSE_FLINCH = 194,
  POSE_SHOCKED = 204, POSE_FLINCH_LOW = 220, POSE_HOLD = 231, POSE_HOLD_LOW = 233, POSE_HOLD_AIR = 235,
  POSE_SLIDE = 239, POSE_KICK = 250, POSE_TUMBLE = 253, POSE_DASH = 273, POSE_FLAME_WHIP = 299, POSE_ARMS_UP = 328,
  POSE_POINT = 340,
};
constexpr int HELD = 0xFFFF, TO_STAND = 0xFFFE;

constexpr int OWN_COLOURS = 0x8220, RED = 0x8166, BURNT = 0x8160, FROZEN = 0x8169, DARKENED = 0x8164, BLESSED = 0x8168;

constexpr fx WALK_SPEED = FX(1.25), RUN_SPEED = FX(2.25), BRAKE = FX(0.125), SLIDE_SPEED = FX(5.5);
constexpr fx TOP_FALL = FX(7), HARD_LANDING = FX(6.875);

// Steps within a move.
enum : int {
  FREE = 0, LOOKING_UP = 1, BACK_HOP = 2,
  DUCKING = 1, RISING = 2, LANDED = 4,
  WHIPPING = 0x40, HOLDING = 0x41, THROWING = 0x42,
  AIRBORNE = 1, FLINCHING = 6, FLINCHING_LOW = 7,
};

// What a move may turn into, asked of Body::answer.
enum : int { MAY_TURN = 1, MAY_JUMP = 2, MAY_CRASH = 4, MAY_ATTACK = 8, MAY_DUCK = 16, MAY_SLIDE = 32, MAY_FALL = 64, MAY_LAND = 128 };

enum Plan : int {
  CLOSE_IN, SPAR, HIGH_THROW, WHIP, DASH_OUT, DUCK, HOP_THROW, LEAP, THROW, AIR_THROW, LOW_WHIP, AIR_WHIP,
  BIBLE, AGUNEA, AXES, STORM, CROSSES, SLIDE_IN, READY, OPENING,
  HALF_GONE = 30, LAUGHING, ENRAGED, SET_FREE = 40, AT_PEACE, TRIUMPH = 50,
};

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }

struct Body {
  Enemy& e;
  RichterFight& f;
  EnemyContext& c;

  bool faces_left() const { return e.flip; }
  void sound(int id) { c.sfx(id); }
  void forward(fx v) { e.vx = e.flip ? -v : v; }
  void brake(fx by) {
    if (e.vx > 0) e.vx = std::max(0, e.vx - by);
    else e.vx = std::min(0, e.vx + by);
  }
  void pose(int start) {
    f.anim = start;
    e.pose = e.pose_timer = 0;
  }
  bool pose_over() const { return e.pose_timer < 0; }
  void go(Move m, int start) {
    f.move = m;
    f.sub = FREE;
    pose(start);
  }
  void clear_jump() { f.ran = f.hopping = f.still = f.bumped = f.keep_speed = false; }

  // Turns to the direction pressed: 1 or -1 along it, 0 with none.
  int steer() {
    if (f.hopping) return 0;
    if (f.pad & RIGHT) { e.flip = false; return 1; }
    if (f.pad & LEFT) { e.flip = true; return -1; }
    return 0;
  }

  // ---- what starts each move ----
  void stand(fx speed = 0) {
    clear_jump();
    e.vx = speed;
    e.vy = 0;
    go(Move::Stand, POSE_STAND);
  }
  void run() {
    clear_jump();
    go(Move::Run, POSE_RUN);
    forward(RUN_SPEED);
    e.vy = 0;
    f.run_wait = 40;
    puffs(e, c, 5, 5);
  }
  void walk() {
    if (f.walk_again) { run(); return; }
    f.walk_again = 12;
    clear_jump();
    go(Move::Walk, POSE_WALK);
    forward(WALK_SPEED);
    e.vy = 0;
  }
  void jump() {
    const bool from_run = f.move == Move::Run;
    const bool moving = steer() != 0 || f.move == Move::Slide;
    clear_jump();
    if (moving) {
      forward(from_run ? RUN_SPEED : WALK_SPEED);
      f.ran = from_run;
    } else {
      e.vx = 0;
      f.still = true;
    }
    go(Move::Jump, moving ? POSE_JUMP_AHEAD : POSE_JUMP);
    e.vy = -FX(4.6875);
  }
  void fall() {
    if (f.move != Move::Run && f.move != Move::Slide) e.vx = 0;
    const bool from_slide = f.move == Move::Slide;
    f.ran = f.move == Move::Run;
    go(Move::Fall, POSE_FALL);
    if (from_slide) {
      e.pose = 2;
      e.pose_timer = 1;
      e.vx /= 2;
      f.ran = true;
    }
    e.vy = FX(2);
    f.coyote = 8;
    f.arms = Arms::None;
  }
  enum Duck { DUCK_HELD, DUCK_HARD, DUCK_DOWN, DUCK_ROLL };
  void crouch(Duck how, fx speed) {
    clear_jump();
    f.arms = Arms::None;
    e.vx = speed;
    e.vy = 0;
    static constexpr int kStart[4] = {POSE_CROUCH, POSE_DUCK_QUICK, POSE_DUCK, POSE_LAND_RUN};
    static constexpr int kSub[4] = {FREE, LANDED, DUCKING, LANDED};
    go(Move::Crouch, kStart[how]);
    f.sub = kSub[how];
  }
  void slide() {
    clear_jump();
    steer();
    go(Move::Slide, POSE_SLIDE);
    forward(SLIDE_SPEED);
    e.vy = 0;
    sound(sfx::BOSS_RIC_SLIDE_SKID);
    puffs(e, c, 1, 3);
    reach_out(e, f, c, A_SLIDE);
  }
  void kick() {
    f.keep_speed = false;
    f.struck_him = false;
    go(Move::Kick, POSE_KICK);
    e.y -= fx_from_int(4);
    e.vy = -FX(2);
    forward(SLIDE_SPEED);
    sound(sfx::BOSS_RIC_ATTACK_C);
    reach_out(e, f, c, A_KICK);
  }
  void dash() {
    clear_jump();
    f.arms = Arms::Dash;
    go(Move::Dash, POSE_DASH);
    forward(SLIDE_SPEED);
    e.vy = 0;
    sound(sfx::BOSS_RIC_DASH_ATTACK);
    sound(sfx::RIC_SLIDE_SKID);
    reach_out(e, f, c, A_DASH);
  }
  bool airborne_move() const { return f.move == Move::Jump || f.move == Move::Fall || f.move == Move::Kick; }

  void shout() {
    static constexpr int kCries[4] = {sfx::BOSS_RIC_ATTACK_A, sfx::BOSS_RIC_ATTACK_B, sfx::BOSS_RIC_ATTACK_C, sfx::BOSS_RIC_ATTACK_D};
    if (const int roll = c.rnd() % 6; roll < 4) sound(kCries[roll]);
  }
  // The attack button: up with it throws his sub-weapon, else his whip.
  bool attack() {
    const bool low = f.move == Move::Crouch, high = airborne_move();
    if ((f.pad & UP) && throw_weapon(e, f, c)) {
      if (f.move == Move::Run) puffs(e, c, 1, 3);
      f.move = high ? Move::Jump : Move::Stand;
      pose(high ? POSE_THROW_AIR : POSE_THROW);
      f.sub = THROWING;
      f.arms = Arms::Throw;
      return true;
    }
    if (f.move == Move::Run) puffs(e, c, 1, 3);
    f.move = high ? Move::Jump : low ? Move::Crouch : Move::Stand;
    pose(high ? POSE_WHIP_AIR : low ? POSE_WHIP_LOW : POSE_WHIP);
    f.sub = WHIPPING;
    f.arms = Arms::Whip;
    sound(f.flame ? sfx::RIC_FLAME_WHIP : sfx::BOSS_RIC_WHIP_ATTACK);
    shout();
    swing_whip(e, f, c);
    return true;
  }
  void crash() {
    clear_jump();
    f.arms = Arms::Crash;
    f.crash_done = false;
    e.vx = e.vy = 0;
    switch (f.asked) {
      case Weapon::Axe: case Weapon::Cross:
        go(Move::Hover, POSE_ARMS_UP);
        e.vy = -FX(4.6875);
        sound(f.asked == Weapon::Axe ? sfx::BOSS_RIC_ITEM_CRASH_ATTACK : sfx::BOSS_RIC_HOLY_CROSS);
        break;
      case Weapon::HolyWater:
        go(Move::Storm, POSE_POINT);
        sound(sfx::BOSS_RIC_HYDRO_STORM);
        break;
      default:
        go(Move::Point, POSE_POINT);
        sound(sfx::BOSS_RIC_ITEM_CRASH_ATTACK);
        break;
    }
    glow(f, Light::Ring, 0, e.x, e.y, 20);
    glow(f, Light::Sweep, 0x40, e.x, e.y, 0x40);
    start_crash(e, f, c, f.asked);
  }

  // ---- the ground coming and going ----
  void stomp(bool hard) { sound(hard ? sfx::STOMP_HARD_A : sfx::STOMP_SOFT_A); }
  // Off the ground's edge, whatever his hands do goes on in the air.
  void leave_ground() {
    if (f.arms == Arms::None || f.arms == Arms::Dash || f.arms == Arms::Crash) { fall(); return; }
    f.move = Move::Jump;
    f.anim = f.arms == Arms::Whip ? POSE_WHIP_AIR : f.arms == Arms::Hold ? POSE_HOLD_AIR : POSE_THROW_AIR;
    e.vx = 0;
    e.vy = 0;
    clear_jump();
  }
  void touch_down() {
    const bool hard = e.vy > HARD_LANDING;
    if (f.arms == Arms::None) {
      if (f.keep_speed) {
        crouch(DUCK_ROLL, e.vx);
        stomp(false);
        puffs(e, c, 1, 3);
      } else if (hard) {
        crouch(DUCK_HARD, 0);
        stomp(true);
        puffs(e, c, 1, 3);
      } else if (f.pad & (LEFT | RIGHT)) {
        const bool on = f.ran;
        steer();
        on ? run() : walk();
        stomp(false);
      } else {
        stand();
        stomp(false);
      }
      return;
    }
    const fx carried = f.keep_speed ? e.vx : 0;
    const bool low = hard && f.arms != Arms::Throw;
    f.move = low ? Move::Crouch : Move::Stand;
    if (f.arms == Arms::Whip) f.anim = low ? POSE_WHIP_LOW : POSE_WHIP;
    else if (f.arms == Arms::Hold) f.anim = low ? POSE_HOLD_LOW : POSE_HOLD;
    else f.anim = POSE_THROW;
    clear_jump();
    e.vx = carried;
    e.vy = 0;
    stomp(low);
    if (low) puffs(e, c, 1, 3);
  }

  // Everything a move may turn into this frame, by what is pressed and
  // where he is: true once it has.
  bool answer(int may) {
    const bool busy = f.arms != Arms::None;
    if ((may & MAY_TURN) && !busy) steer();
    if ((may & MAY_LAND) && e.vy >= 0 && f.ground) { touch_down(); return true; }
    if ((may & MAY_FALL) && !f.ground) { leave_ground(); return true; }
    if (busy) return false;
    if ((may & MAY_CRASH) && (f.tapped & CRASH)) { crash(); return true; }
    if ((may & MAY_SLIDE) && (f.pad & DOWN) && (f.tapped & JUMP)) {
      const bool cornered = faces_left() ? px(e) < 5 : px(e) > 0xFC;
      if (!cornered) { slide(); return true; }
    }
    if ((may & MAY_JUMP) && (f.tapped & JUMP)) { jump(); return true; }
    if ((may & MAY_ATTACK) && (f.tapped & ATTACK)) return attack();
    if ((may & MAY_DUCK) && (f.pad & DOWN)) { crouch(DUCK_DOWN, e.vx); return true; }
    return false;
  }
  void sink(fx pull) { e.vy = std::min(TOP_FALL, e.vy + pull); }
  void sink_jumping() {
    const bool floats = e.vy > -FX(0.125) && e.vy < FX(0.375) && (f.pad & JUMP) && !f.bumped;
    sink(floats ? FX(5.6 / 128) : FX(28.0 / 128));
  }
  void sink_reeling() { sink(e.vy > -FX(0.125) && e.vy < FX(0.375) ? FX(14.0 / 128) : FX(28.0 / 128)); }

  // His hands' part of a stance: the whip swung, then held out while the
  // button is down; a throw's follow-through. `after` takes over.
  template <class After> void work_hands(int holding, After after) {
    if (f.sub == WHIPPING && pose_over() && (f.pad & ATTACK)) {
      f.sub = HOLDING;
      f.arms = Arms::Hold;
      pose(holding);
      return;
    }
    const bool over = f.sub == HOLDING ? !(f.pad & ATTACK) : pose_over();
    if (!over) return;
    f.arms = Arms::None;
    f.sub = FREE;
    after();
  }

  // ---- the moves ----
  void step_stand() {
    if (answer(MAY_FALL | MAY_TURN | MAY_JUMP | MAY_CRASH | MAY_ATTACK | MAY_DUCK | MAY_SLIDE)) return;
    brake(BRAKE);
    if (f.sub == FREE || f.sub == LOOKING_UP) {
      if (steer()) walk();
      else if (f.pad & UP) { if (f.sub == FREE) { pose(POSE_LOOK_UP); f.sub = LOOKING_UP; } }
      else if (f.sub == LOOKING_UP) stand();
      return;
    }
    if (e.pose < 3 && f.sub != HOLDING) {
      steer();
      if (f.sub == WHIPPING && (f.pad & DOWN)) { f.move = Move::Crouch; f.anim = POSE_WHIP_LOW; return; }
    }
    work_hands(POSE_HOLD, [&] { stand(); });
  }
  void step_walk() {
    if (answer(MAY_FALL | MAY_TURN | MAY_JUMP | MAY_CRASH | MAY_ATTACK | MAY_DUCK)) return;
    if (!steer()) { stand(); return; }
    forward(WALK_SPEED);
  }
  void step_run() {
    f.walk_again = 8;
    if (answer(MAY_FALL | MAY_TURN | MAY_JUMP | MAY_CRASH | MAY_ATTACK | MAY_DUCK)) return;
    brake(BRAKE);
    if (steer()) { forward(RUN_SPEED); return; }
    const bool short_run = f.run_wait > 0;
    const fx left = e.vx;
    stand(left);
    if (short_run) { e.vx = 0; return; }
    if (f.wall_left || f.wall_right) return;
    pose(POSE_RUN_STOP);
    puffs(e, c, 1, 3);
  }
  void step_crouch() {
    if (answer(MAY_FALL | MAY_TURN | MAY_ATTACK | MAY_SLIDE | MAY_CRASH)) return;
    if (f.arms == Arms::None && (f.tapped & JUMP)) { jump(); return; }
    brake(BRAKE);
    const bool down = f.pad & DOWN;
    switch (f.sub) {
      case FREE:
        if (!down) { pose(POSE_RISE); f.sub = RISING; }
        break;
      case DUCKING:
        if (!down) {
          if (steer()) { walk(); return; }
          f.anim = POSE_RISE;
          f.sub = RISING;
          e.pose = std::clamp(2 - e.pose, 0, 2);
          e.pose_timer = 1;
          break;
        }
        [[fallthrough]];
      case LANDED:
        if (pose_over()) { pose(POSE_CROUCH); f.sub = FREE; }
        break;
      case RISING:
        if (steer()) walk();
        else if (pose_over()) stand();
        break;
      default:
        if (f.sub == WHIPPING && e.pose < 3) {
          steer();
          if (!down) { f.move = Move::Stand; f.anim = POSE_WHIP; return; }
        }
        work_hands(POSE_HOLD_LOW, [&] { pose(POSE_CROUCH); });
        break;
    }
  }
  void drift_in_air() {
    const bool ahead = (f.pad & RIGHT && !faces_left()) || (f.pad & LEFT && faces_left());
    if (ahead) { forward(f.ran && e.pose < 3 ? RUN_SPEED : WALK_SPEED); f.still = false; }
    else f.ran = false;
  }
  void step_jump() {
    if (f.ceiling && e.vy < -FX(1)) { e.vy = -FX(0.25); f.bumped = true; }
    if (answer(MAY_LAND | MAY_TURN | MAY_ATTACK)) return;
    sink_jumping();
    if (f.sub == BACK_HOP) return;
    if (f.sub == FREE) {
      brake(FX(0.0625));
      if (steer()) { drift_in_air(); return; }
      f.ran = false;
      if (e.pose < 2 && f.still && !f.keep_speed && (f.tapped & JUMP)) {  // hops backwards
        pose(POSE_BACK_HOP);
        forward(-FX(1.5));
        e.vy = -FX(2.625);
        f.hopping = f.keep_speed = true;
        f.still = false;
        f.sub = BACK_HOP;
      }
      return;
    }
    if (f.sub != HOLDING) {
      if (e.pose < 3) steer();
      drift_in_air();
    }
    work_hands(POSE_HOLD_AIR, [&] { pose(POSE_DROP_ARMS); });
  }
  void step_fall() {
    if (answer(MAY_LAND | MAY_TURN | MAY_ATTACK)) return;
    sink(FX(28.0 / 128));
    brake(FX(1.0 / 16));
    if (f.coyote && (f.tapped & JUMP)) { jump(); return; }
    if (steer()) forward(FX(0.75));
  }
  void step_slide() {
    int may = MAY_FALL | MAY_CRASH;
    if (e.pose >= 5) may |= MAY_SLIDE;
    if (e.pose >= 7) may |= MAY_TURN;
    if (answer(may)) return;
    if (e.pose < 5 && (f.tapped & JUMP)) { kick(); return; }
    const bool blocked = faces_left() ? f.wall_left : f.wall_right;
    if (e.pose >= 3 && e.pose <= 5 && !(c.timer & 3)) puffs(e, c, 2, 1);
    if (blocked && e.pose < 6) {
      e.pose = 6;
      e.pose_timer = 1;
      forward(FX(2));
      puffs(e, c, 1, 3);
    }
    if (e.pose >= 4) brake(e.pose >= 6 ? FX(0.25) : FX(0.125));
    if (e.pose == 6 && e.pose_timer == 1) puffs(e, c, 1, 3);
    if (pose_over()) (f.pad & DOWN) ? crouch(DUCK_HELD, 0) : stand();
  }
  void step_kick() {
    if (f.struck_him && (f.pad & ATTACK)) {  // springs back off him
      go(Move::Jump, POSE_BACK_HOP);
      f.sub = BACK_HOP;
      clear_jump();
      f.hopping = f.keep_speed = true;
      forward(-FX(1.5));
      e.vy = -FX(4.5);
      return;
    }
    sink(FX(0.0625));
    brake(FX(1.0 / 16));
    const bool blocked = faces_left() ? f.wall_left : f.wall_right;
    if (f.ground && e.vy >= 0) {
      const fx left = e.vx / 2;
      e.flip = !e.flip;
      crouch(DUCK_ROLL, left);
      stomp(false);
      puffs(e, c, 1, 3);
    } else if (blocked || std::abs(e.vx) < FX(3)) {
      e.flip = !e.flip;
      e.vx /= 2;
      go(Move::Jump, POSE_TUMBLE);
      f.sub = BACK_HOP;
      clear_jump();
      f.hopping = f.keep_speed = true;
    }
  }
  void step_dash() {
    constexpr int SKIDDING = 18;
    brake(FX(0.109375));
    if (pose_over()) { f.arms = Arms::None; stand(); return; }
    if (e.pose >= SKIDDING && !f.ground) { fall(); return; }
    if (!f.ground) return;
    if (e.pose < SKIDDING && !(c.timer & 3)) puffs(e, c, 2, 1);
    if (e.pose == SKIDDING && e.pose_timer == 1) puffs(e, c, 1, 3);
  }
  void step_hover() {
    if (f.sub == FREE) {
      e.vy += FX(0.21875);
      if (e.vy > 0) { e.vy = 0; f.sub = 1; }
    } else if (f.crash_done) {
      f.arms = Arms::None;
      clear_jump();
      go(Move::Jump, POSE_DROP_ARMS);
    }
  }
  void step_planted() {  // the storm lasts as long as his pose, the others until they are over
    if (f.move == Move::Storm ? pose_over() : f.crash_done) { f.arms = Arms::None; stand(); }
  }

  // ---- struck ----
  // What a blow does to him goes by its elements, in the original's order.
  enum class Blow { Plain, Lightning, Fire, Blade, Ice, Dark, Holy };
  static Blow blow_of(int element) {
    constexpr std::pair<int, Blow> kOrder[] = {{ELEMENT_THUNDER, Blow::Lightning}, {ELEMENT_FIRE, Blow::Fire}, {ELEMENT_CUT, Blow::Blade},
                                               {ELEMENT_ICE, Blow::Ice}, {ELEMENT_HOLY, Blow::Holy}, {ELEMENT_DARK, Blow::Dark}};
    for (const auto& [mask, blow] : kOrder)
      if (element & mask) return blow;
    return Blow::Plain;
  }
  void take_blow(int lost, int element) {
    const Blow blow = blow_of(element);
    const Move was = f.move;
    const bool in_air = airborne_move() || was == Move::Hover;
    clear_jump();
    f.arms = Arms::None;
    f.knocked = px(e) <= c.player_x ? 1 : -1;
    f.move = Move::Hurt;
    f.sub = FREE;
    e.vx = f.knocked * -FX(1.25);
    const bool shocked = blow == Blow::Lightning;
    const bool heavy = lost >= 10 || (element & ELEMENT_ICE);
    int cry = 0;
    if (shocked) {
      e.vy = -FX(4);
      f.sub = AIRBORNE;
      pose(POSE_SHOCKED);
      cry = sfx::BOSS_RIC_PAIN_F;
    } else if (was == Move::Crouch) {
      e.vy = 0;
      f.sub = FLINCHING_LOW;
      pose(POSE_FLINCH_LOW);
      cry = heavy ? sfx::BOSS_RIC_PAIN_E : sfx::BOSS_RIC_PAIN_A;
      puffs(e, c, 1, 3);
    } else if (in_air) {
      e.vy = -FX(3);
      f.sub = AIRBORNE;
      pose(POSE_REEL);
      cry = heavy ? sfx::BOSS_RIC_PAIN_E : sfx::BOSS_RIC_PAIN_C;
      if (heavy) sound(sfx::VO_RIC_PAIN_B);
    } else if (heavy) {
      e.vy = -FX(4);
      f.sub = AIRBORNE;
      pose(POSE_REEL);
      cry = sfx::BOSS_RIC_PAIN_D;
    } else {
      e.vy = 0;
      f.sub = FLINCHING;
      pose(POSE_FLINCH);
      cry = sfx::BOSS_RIC_PAIN_B;
      puffs(e, c, 1, 3);
    }
    sound(cry);
    f.tint = shocked ? OWN_COLOURS : RED;
    f.tint_left = 6;
    switch (blow) {
      case Blow::Fire: f.tint = BURNT; f.tint_left = 16; flames(e, c, 6); break;
      case Blow::Ice: f.tint = FROZEN; f.tint_left = 12; break;
      case Blow::Holy: f.tint = BLESSED; f.tint_left = 8; break;
      case Blow::Dark: f.tint = DARKENED; f.tint_left = 16; break;
      case Blow::Blade: f.tint_left = 16; specks(f, c, 5, e.x, e.y); break;
      case Blow::Plain: case Blow::Lightning: break;
    }
    glow(f, Light::Sweep, 0, e.x, e.y, 0x30);
  }
  void step_hurt() {
    if (f.sub == AIRBORNE) {
      if (f.ceiling && e.vy < -FX(1)) e.vy = -FX(1);
      if (e.vy >= 0 && f.ground) {
        crouch(DUCK_HARD, e.vx);
        stomp(false);
        puffs(e, c, 1, 3);
        return;
      }
      sink_reeling();
      return;
    }
    brake(BRAKE);
    if (!f.ground) { fall(); return; }
    if (!pose_over()) return;
    const bool low = f.sub == FLINCHING_LOW;
    low ? crouch(DUCK_HELD, e.vx) : stand(e.vx);
  }

  // ---- his end ----
  void die() {
    clear_jump();
    f.arms = Arms::None;
    f.knocked = px(e) <= c.player_x ? 1 : -1;
    f.move = Move::Fallen;
    f.sub = FREE;
    pose(POSE_DIE);
    e.vx = f.knocked * -FX(0.75);
    e.vy = -FX(1.625);
    f.tint = OWN_COLOURS;
    f.tint_left = 0;
    f.script = 2;
    f.end = RichterFight::End::Fallen;
    sound(sfx::BOSS_RIC_DEATH);
    glow(f, Light::White, 0, 0, 0, 10);
    glow(f, Light::Sweep, 0, e.x, e.y, 0x40);
    flames(e, c, 6);
  }
  void step_fallen() {
    constexpr int KNEELING = 4;
    switch (f.sub) {
      case FREE:
        if (e.pose >= KNEELING) f.sub = 1;
        break;
      case 1:  // sinks ever slower, then starts to fade
        e.vy += FX(11.0 / 256);
        if (e.vy <= FX(0.0625)) break;
        e.vy /= 4;
        e.vx /= 8;
        f.dissolve = 0x40;
        f.sub = 2;
        break;
      case 2:
        if (c.timer & 1) break;
        if (f.dissolve < 16) e.vx = 0;
        f.red = std::min(0xF8, f.red + 2);
        f.others = std::max(8, f.others - 2);
        if (--f.dissolve == 0) { e.vx = e.vy = 0; f.sub = 3; }
        break;
      default: break;
    }
  }
  void set_free() {
    clear_jump();
    f.arms = Arms::None;
    f.knocked = px(e) <= c.player_x ? 1 : -1;
    f.move = Move::Freed;
    f.sub = FREE;
    pose(POSE_REEL);
    e.vx = f.knocked * -FX(1);
    e.vy = -FX(5);
    f.tint = RED;
    f.tint_left = 8;
    sound(sfx::BOSS_RIC_DEATH);
    glow(f, Light::Sweep, 0, e.x, e.y, 0x40);
  }
  void step_freed() {
    if (f.sub == FREE) {
      if (f.ceiling && e.vy < -FX(1)) e.vy = -FX(1);
      if (e.vy >= 0 && f.ground) {
        const fx left = e.vx;
        crouch(DUCK_HARD, left);
        f.move = Move::Freed;
        f.sub = 1;
        stomp(false);
        return;
      }
      sink_reeling();
      return;
    }
    brake(BRAKE);
    e.flip = px(e) >= c.player_x;
    if (pose_over()) pose(POSE_CROUCH);
  }

  // Half his strength gone: he laughs, and sets his whip alight.
  void step_laugh() {
    switch (f.sub) {
      case FREE:
        pose(POSE_LOOK_UP);
        sound(sfx::BOSS_RIC_LAUGH);
        e.flip = px(e) >= 0x80;
        e.vx = 0;
        f.script = 1;
        f.scene = 20;
        f.sub = 1;
        break;
      case 1:  // until the talk gives the word
        if (!f.cue(4)) break;
        pose(POSE_FLAME_WHIP);
        glow(f, Light::Ring, 1, e.x, e.y, 20);
        f.sub = 2;
        break;
      default:
        if (e.frame == 0xB5 && e.pose_timer == 1) {
          glow(f, Light::PowerRing, 0, e.x, e.y, 0x5A);
          sound(sfx::WEAPON_APPEAR);
        }
        if (!pose_over()) break;
        f.scene = 40;
        if (f.cues) *f.cues |= 8;
        f.flame = true;
        glow(f, Light::Sweep, 0x45, e.x, e.y, 0x40);
        stand();
        break;
    }
  }

  // ---- one frame ----
  void count_down() {
    if (f.walk_again) --f.walk_again;
    if (f.run_wait) --f.run_wait;
    if (f.coyote) --f.coyote;
    if (f.shimmer) --f.shimmer;
    if (f.safe) --f.safe;
    if (f.no_copies) --f.no_copies;
    if (f.tint_left && --f.tint_left == 0) f.tint = OWN_COLOURS;
  }
  bool out_of_it() const { return f.move == Move::Fallen || f.move == Move::Freed; }

  void act() {
    const Move was = f.move;
    count_down();
    f.tapped = uint16_t(f.pad & ~f.held);
    if (!out_of_it()) {
      // The orb broken first, a blow that lands after it no longer kills him.
      if (e.hp <= 0 && !f.orb_broken) die();
      else if (f.orb_broken) set_free();
      else if (!f.safe && (e.hit_flags & 3)) take_blow(f.last_hp - e.hp, e.struck_element);
    }
    if (f.arms == Arms::None && (f.tapped & DASH) &&
        (f.move == Move::Stand || f.move == Move::Walk || f.move == Move::Crouch || f.move == Move::Jump || f.move == Move::Fall))
      dash();
    switch (f.move) {
      case Move::Stand: step_stand(); break;
      case Move::Walk: step_walk(); break;
      case Move::Run: step_run(); break;
      case Move::Crouch: step_crouch(); break;
      case Move::Jump: step_jump(); break;
      case Move::Fall: step_fall(); break;
      case Move::Slide: step_slide(); break;
      case Move::Kick: step_kick(); break;
      case Move::Dash: step_dash(); break;
      case Move::Hurt: step_hurt(); break;
      case Move::Fallen: step_fallen(); break;
      case Move::Hover: step_hover(); break;
      case Move::Storm: case Move::Point: step_planted(); break;
      case Move::Laugh: step_laugh(); break;
      case Move::Freed: step_freed(); break;
    }
    f.held = f.pad;
    if (was == Move::Hurt && f.move != Move::Hurt && !out_of_it()) {
      f.safe = std::max(f.safe, 8);
      f.shimmer = 8;
      f.tint = OWN_COLOURS;
      f.tint_left = 0;
    }
    switch (f.move) {
      case Move::Hurt: case Move::Fallen: case Move::Hover: case Move::Storm: case Move::Point:
      case Move::Laugh: case Move::Freed: f.safe = std::max(f.safe, 8); break;
      default: break;
    }
  }
  void show() {
    if (kPoses.loaded()) {
      const int next = e.pose_timer == 1 ? kPoses[size_t(f.anim + e.pose + 1) * 2] : 0;
      if (next == TO_STAND) pose(POSE_STAND);
      play_frames16(e.pose, e.pose_timer, e.frame, kPoses.data() + f.anim * 2);
      const int box = kPoses[size_t(f.anim + e.pose) * 2 + 1] >> 9;
      if (box < BOXES) {
        const int8_t* b = kBoxes.data() + box * 4;
        e.off_back = b[0];
        e.off_y = b[1];
        e.half_w = b[2];
        e.half_h = b[3];
      }
    } else if (e.pose_timer >= 0) {  // STAND-IN: every motion six short poses
      e.frame = 1;
      if (++e.pose_timer > 6) { e.pose_timer = e.pose >= 5 ? -1 : 0; e.pose = std::min(5, e.pose + 1); }
    }
    e.palette = f.tint;
    if (f.anim == POSE_SHOCKED && kShock.loaded()) e.palette = kShock[size_t(std::min(e.pose, 15))];
    const bool faded = f.move == Move::Fallen && f.sub == 3;
    e.opacity = -1;
    if (faded) e.frame = 0;
    e.hitbox_state = f.safe || out_of_it() ? 0 : 3;
  }
  void travel() {
    e.x += e.vx;
    e.y += e.vy;
    f.ground = e.y >= fx_from_int(FLOOR);
    f.ceiling = e.y <= fx_from_int(CEILING);
    f.wall_right = e.x >= fx_from_int(RIGHT_WALL);
    f.wall_left = e.x <= fx_from_int(LEFT_WALL);
    e.x = std::clamp(e.x, fx_from_int(LEFT_WALL), fx_from_int(RIGHT_WALL));
    e.y = std::clamp(e.y, fx_from_int(CEILING), fx_from_int(FLOOR));
  }
  // His fading copies, one more every third frame, while he moves fast.
  void trail() {
    const bool fast = f.move == Move::Run || f.move == Move::Slide || f.move == Move::Kick || f.move == Move::Dash || f.move == Move::Hover;
    if (!fast) f.no_copies = 4;
    for (Copy& k : f.copies) {
      if (!k.frame) continue;
      k.bright -= 8;
      k.tint = std::min(240, k.tint + 6);
      if (k.bright <= 16 || f.no_copies) k.frame = 0;
    }
    if (f.no_copies || c.timer % 3) return;
    f.copies[size_t(f.copy_at)] = {px(e), py(e), e.frame, 0x80, 0x80, e.flip};
    f.copy_at = (f.copy_at + 1) % COPIES;
  }

  // ---- his mind ----
  void plan(int p) { f.plan = p; f.stage = f.wait = 0; }
  bool coin() { return c.rnd() & 1; }
  bool beat() const { return c.timer & 1; }  // taps land on every other frame
  bool enraged() const { return f.flame; }
  // Presses `keys` until the move they ask for has come; then waits for its
  // end. True once it is over.
  bool until_done(Move m, uint16_t keys, Weapon w) {
    if (f.stage == 0) {
      if (f.move == m) f.stage = 1;
      else if (beat()) { f.pad = keys; f.asked = w; }
      return false;
    }
    return f.move != m;
  }
  // One tap, then waits for his hands to be free again.
  bool one_blow(uint16_t keys) {
    if (f.arms != Arms::None) return false;
    if (f.stage) return true;
    if (beat()) f.pad |= keys;
    f.stage = 1;
    return false;
  }
  void think() {
    const int apart = std::abs(px(e) - c.player_x), above = c.player_y - py(e);  // > 0: he is higher
    const bool to_left = px(e) >= c.player_x;
    const uint16_t toward = to_left ? LEFT : RIGHT;
    f.pad = 0;
    if (f.last_hp > f.half && e.hp <= f.half && e.hp > 0) plan(HALF_GONE);
    if (f.orb_broken && f.plan < SET_FREE) plan(SET_FREE);
    if (c.player_dead) f.plan = TRIUMPH;
    if (f.plan < READY) {
      if (f.move == Move::Hurt) plan(CLOSE_IN);
      else if (c.player_casting && f.plan != AXES) plan(AXES);
    }
    switch (f.plan) {
      case CLOSE_IN:
        if (f.move == Move::Hurt) break;
        if (c.player_threw) plan(coin() ? LEAP : DUCK);
        else if (std::abs(above) > 0x20) plan(LEAP);
        else if (apart > 0x58) f.pad = toward;
        else plan(SPAR);
        break;
      case SPAR: spar(apart, above, to_left, toward); break;
      case HIGH_THROW:
        if (f.stage < 2 && beat()) f.pad = JUMP;
        if (f.stage == 0) {
          if (f.move == Move::Jump) f.stage = 1;
        } else if (f.stage == 1) {
          if (f.keep_speed) f.stage = 2;
          else if (f.ground) plan(CLOSE_IN);
        } else if (f.ground) {
          plan(enraged() ? BIBLE : CLOSE_IN);
        } else if (!enraged()) {
          plan(AIR_THROW);
        }
        break;
      case WHIP: if (one_blow(ATTACK)) plan(CLOSE_IN); break;
      case THROW: if (one_blow(UP | ATTACK)) plan(CLOSE_IN); break;
      case LOW_WHIP:
        f.pad = DOWN;
        if (one_blow(ATTACK)) plan(CLOSE_IN);
        break;
      case AIR_THROW: case AIR_WHIP:
        if (f.ground || one_blow(f.plan == AIR_THROW ? uint16_t(UP | ATTACK) : uint16_t(ATTACK))) plan(CLOSE_IN);
        break;
      case DASH_OUT:
        if (beat()) f.pad = DASH;
        if (f.move == Move::Dash) f.plan = SPAR;
        break;
      case DUCK:
        f.pad = DOWN;
        if (f.stage == 0) {
          if (e.flip != to_left) f.pad |= toward;
          if (f.move == Move::Crouch) { f.stage = 1; f.wait = 8; }
        } else if (--f.wait <= 0) {
          plan(SLIDE_IN);
        } else if (apart < 0x40) {
          plan(LOW_WHIP);
        }
        break;
      case HOP_THROW: case LEAP:
        if (f.plan == LEAP) f.pad = e.flip ? LEFT : RIGHT;
        if (f.stage == 0) {
          if (f.move == Move::Jump) f.stage = 1;
          else if (beat()) f.pad |= JUMP;
        } else if (f.ground) {
          plan(CLOSE_IN);
        } else if (e.vy > FX(0.25)) {
          plan(f.plan == LEAP && coin() ? AIR_WHIP : AIR_THROW);
        }
        break;
      case BIBLE: if (until_done(Move::Point, CRASH, Weapon::Bible)) plan(SLIDE_IN); break;
      case AGUNEA: if (until_done(Move::Point, CRASH, Weapon::Agunea)) plan(CLOSE_IN); break;
      case AXES: if (until_done(Move::Hover, CRASH, Weapon::Axe)) plan(CLOSE_IN); break;
      case STORM: if (until_done(Move::Storm, CRASH, Weapon::HolyWater)) plan(CLOSE_IN); break;
      case CROSSES: if (until_done(Move::Hover, CRASH, Weapon::Cross)) plan(CLOSE_IN); break;
      case SLIDE_IN: slide_in(); break;
      case READY:
        f.safe = std::max(f.safe, 4);
        if (f.move == Move::Stand) plan(OPENING);
        break;
      case OPENING:
        f.safe = std::max(f.safe, 4);
        if (f.stage == 0) { f.wait = 0x40; f.stage = 1; }
        else if (f.cue(2) && --f.wait <= 0) { call_orb(e, f, c); plan(CROSSES); }
        break;
      case HALF_GONE:
        f.spare = true;
        f.safe = 8;
        f.pad = UP;
        if (f.move == Move::Stand && f.sub == LOOKING_UP) { f.move = Move::Laugh; f.sub = FREE; f.plan = LAUGHING; }
        break;
      case LAUGHING:
        f.spare = true;
        f.safe = 8;
        if (f.move != Move::Laugh) plan(ENRAGED);
        break;
      case ENRAGED:
        f.spare = true;
        f.safe = 8;
        if (f.stage++) plan(STORM);
        break;
      case SET_FREE: f.scene = 50; f.plan = AT_PEACE; [[fallthrough]];
      case AT_PEACE: f.spare = true; break;
      case TRIUMPH:
        if (!c.player_dead) plan(CLOSE_IN);
        f.pad = UP;
        break;
      default: plan(CLOSE_IN); break;
    }
  }
  void spar(int apart, int above, bool to_left, uint16_t toward) {
    if (e.flip != to_left) f.pad = toward;
    if (f.stage == 0) { f.stage = 1; f.wait = 8; return; }
    const bool cornered = (px(e) < 0x10 && !e.flip) || (px(e) > 0xF0 && e.flip);
    if (apart > 0x58) plan(CLOSE_IN);
    else if (cornered) plan(enraged() ? AGUNEA : DASH_OUT);
    else if (c.player_crouching) plan(coin() ? HOP_THROW : DUCK);
    else if (c.player_striking) {
      static constexpr Plan kDodges[8] = {HOP_THROW, DUCK, HIGH_THROW, HIGH_THROW, HIGH_THROW, HIGH_THROW, HOP_THROW, LEAP};
      plan(kDodges[c.rnd() & 7]);
    } else if (c.player_threw) plan(coin() ? LEAP : DUCK);
    else if (f.wait) --f.wait;
    else plan(apart < 0x40 && -above < 0x18 ? WHIP : THROW);
  }
  void slide_in() {
    if (f.stage == 0) {
      f.pad = DOWN;
      if (f.move == Move::Crouch) f.stage = 1;
    } else if (f.stage == 1) {
      if (f.move == Move::Slide) {
        const bool room = e.flip ? px(e) > 0x80 : px(e) < 0x80;
        if (enraged() && room) f.stage = 2;
        else plan(CLOSE_IN);
      } else {
        f.pad = DOWN | (beat() ? JUMP : 0);
      }
    } else if (f.stage == 2) {
      if (f.move == Move::Kick) f.stage = 3;
      else if (f.move != Move::Slide) plan(CLOSE_IN);
      else f.pad = DOWN | (beat() ? JUMP : 0);
    } else {
      f.pad = ATTACK;
      if (f.move != Move::Kick) plan(CLOSE_IN);
    }
  }
};

void update_boss(Enemy& e, RichterFight& f, EnemyContext& c) {
  Body b{e, f, c};
  if (e.step == 0) {
    e.step = 1;
    e.anim_set = 0x8001;
    e.z = 0x9C;
    e.flip = false;
    e.flags |= eflag::KEEP_ALIVE | 0x400000;
    e.flags &= ~(eflag::DESTROY_OFF | eflag::DROP_A | eflag::DROP_B);  // he leaves no prize
    f.last_hp = e.hp;
    f.half = e.hp / 2;
    b.stand();
    b.pose(POSE_WATCH);
    b.plan(READY);
    f.no_copies = 48;
  } else {
    f.spare = false;
    b.think();
    b.act();
  }
  b.show();
  b.travel();
  b.trail();
  if (f.arms == Arms::Whip || f.arms == Arms::Hold) move_whip(e, f, c);
  step_lights(f);
  if (f.shake && c.shake) *c.shake = true;
  f.shake = false;
  f.last_hp = e.hp;
  // The game's own hit flash would hide his colours.
  e.flash = 0;
  e.hit_effect = 0;
  e.defeated = false;
}

}  // namespace

uint32_t RichterFight::hash() const {
  if (!active) return 0;
  uint32_t h = 2166136261u;
  const auto mix = [&h](int v) { h = (h ^ uint32_t(v)) * 16777619u; };
  for (int v : {int(move), int(arms), sub, anim, int(pad), plan, stage, wait, safe, scene, aim, dissolve, int(flame),
                int(orb_out), int(orb_broken), shade, int(end), script})
    mix(v);
  for (const ric::Link& k : links) { mix(k.x); mix(k.y); }
  return h;
}

void update_richter_entity(Enemy& e, EnemyContext& c) {
  if (!c.ric) { if (e.kind != EnemyKind::Richter) e.gone = true; return; }
  switch (e.kind) {
    case EnemyKind::Richter: update_boss(e, *c.ric, c); break;
    case EnemyKind::RicArm: update_arm(e, *c.ric, c); break;
    case EnemyKind::ShaftOrb: update_orb(e, *c.ric, c); break;
    default: update_effect(e, *c.ric, c); break;
  }
}

}  // namespace rq
