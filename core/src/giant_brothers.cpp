// The giant brothers (giant_brothers.h): Gurkha, Hammer and Blade, their
// limbs and their weapons. Requiem's own code; the original's behaviour
// (decomp: src/st/e_gurkha.h, e_hammer.h, e_blade.h, giantbro_helpers.h)
// is the reference for the steps, speeds, distances and timings.
#include "requiem/giant_brothers.h"

#include <array>
#include <cstdlib>
#include "requiem/collision.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {
namespace {

constexpr int OVL = 0x8000;
constexpr int SET = OVL | 12;  // the brothers' pictures without the stage's set-up table

// Slots of a brother's body (the original's entity offsets from him).
enum Slot {
  PELVIS, HEAD, TORSO, SHOULDER, UPPER_ARM, FOREARM, BACK_SHOULDER, BACK_UPPER_ARM, BACK_FOREARM,
  THIGH, SHIN, FOOT, BACK_THIGH, BACK_SHIN, BACK_FOOT, WEAPON, WEAPON2, UNUSED, HIP, SLOTS
};
constexpr int SKIP = 0xFF;  // a pose list's gap: the pose's angle there is passed over

// Each brother's block of data on the disc: the floor sensors, his layout
// (slot, parent slot, length, frame, priority offset; slot 0 ends it), the
// lists of joints his poses turn, the poses and their sequences (entries of
// frames, a pad and the pose's address). Where each is: words into the block.
const GameTable<int16_t> kHammerRig("enemy.hammer_rig", 702);
const GameTable<int16_t> kGurkhaRig("enemy.gurkha_rig", 632);
const GameTable<int16_t> kBladeRig("enemy.blade_rig", 844);

struct Rig {
  const GameTable<int16_t>* data;
  int enemy_id, weapon_id, palette;
  int seq_ref, pose_ref;  // a sequence's first entry and the pose it names: the block's address
  int all;                // every limb and weapon, placed each frame if not already
  int front, back;        // the whole body, by which leg is planted
  int walk_front, walk_back;
  int stand, walk, back_step, crouch, leap, turn, flinch;
};
constexpr int SENSORS = 0, LAYOUT = 8;

const Rig kHammer{&kHammerRig, 0xBA, 0xBB, 0x2F0, 238, 224, 84, 100, 114, 160, 172,
                  238, 286, 314, 402, 422, 450, 690};
constexpr int H_SWING_FRONT = 184, H_SWING_BACK = 196, H_RAISE = 608, H_SWING = 616;

const Rig kGurkha{&kGurkhaRig, 0xBC, 0xBD, 0x2ED, 210, 196, 84, 100, 114, 156, 168,
                  210, 258, 286, 386, 402, 434, 620};
constexpr int G_THROW_FRONT = 128, G_THROW_BACK = 142, G_GUARD = 456, G_WINDUP = 566, G_STRIKE = 578,
              G_RECOVER = 598;

const Rig kBlade{&kBladeRig, 0xBE, 0xBF, 0x2EA, 226, 212, 88, 106, 122, 166, 178,
                 226, 270, 298, 398, 414, 446, 726};
constexpr int B_KICK_FRONT = 138, B_KICK_BACK = 152, B_LEGS_FRONT = 190, B_LEGS_BACK = 198, B_ARMS = 206,
              B_CROUCH = 624, B_SLASH = 580, B_FOLLOW = 604, B_KICK = 680, B_DIE = 800, B_DIE_ARMS = 820;

const Rig& rig_of(EnemyKind k) {
  return k == EnemyKind::Hammer ? kHammer : k == EnemyKind::Gurkha ? kGurkha : kBlade;
}

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
void set_py(Enemy& e, int y) { e.y = fx_from_int(y) | (e.y & 0xFFFF); }
void move(Enemy& e) { e.x += e.vx; e.y += e.vy; }
void sound(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }
void spawn(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
Collider probe_at(const EnemyContext& c, int x, int y) {
  if (!c.room || x < 0 || y < 0 || x >= c.room->pixel_width() || y >= c.room->pixel_height()) return Collider{};
  return classify(*c.room, x, y);
}
// The signed difference of two angles, the short way round.
int short_way(int to, int from) {
  int d = int(int16_t(to - from));
  if (d > 0x800) d -= 0x1000;
  if (d < -0x800) d += 0x1000;
  return d;
}
// An angle toward (dx, dy) as the joints measure it (0 straight down).
int toward(int dx, int dy) {
  int a = iatan2(-dx, dy);
  return a > 0x800 ? a - 0x1000 : a;
}
// (dx, dy) of a joint hanging `length` px along `angle` (mirrored facing right).
fx reach_x(int length, int angle, bool right) { return -fx(length) * isin(right ? -angle : angle) * 16; }
fx reach_y(int length, int angle, bool right) { return fx(length) * icos(right ? -angle : angle) * 16; }

// The brother's own state, kept in his Enemy:
//   joint.seq / joint.left   the pose sequence's entry and frames left
//   sub                      which leg is planted (1: the near leg)
//   delay                    attacks to wait out (Gurkha, Hammer)
//   joint.thrown             Gurkha: this attack throws the kukri
//   joint.ground             Blade: a wall or gap ahead (2 / 4)
//   joint.lit                Blade: his slash met Alucard (skips the follow-through)
//   timer                    the guard's sway; Blade's last moments
//   bite_damage, cycle       his weapon's attack and element
//   alpha, spin              Blade's kick
//   attack_timer, pal2       how his feet strike (as Blade's body, as in the original)
struct Giant {
  Enemy& e;
  EnemyContext& c;
  const Rig& rig;
  const GameTable<int16_t>& d;
  std::array<Enemy*, SLOTS> part{};
  bool whole = false;  // every slot of the layout found
  uint32_t block = 0;  // the block's address in the game's memory (sequences point into it)

  Giant(Enemy& self, EnemyContext& ctx) : e(self), c(ctx), rig(rig_of(self.kind)), d(*rig_of(self.kind).data) {
    part[PELVIS] = &e;
    if (c.everyone)
      for (Enemy& o : *c.everyone)
        if (!o.gone && o.tag == e.tag && &o != &e &&
            (o.kind == EnemyKind::GiantPart || o.kind == EnemyKind::GiantWeapon) && o.joint.slot > 0 &&
            o.joint.slot < SLOTS)
          part[size_t(o.joint.slot)] = &o;
    whole = d.loaded();
    for (int w = LAYOUT; whole && d[size_t(w)]; w += 5)
      if (d[size_t(w)] <= 0 || d[size_t(w)] >= SLOTS || !part[size_t(d[size_t(w)])]) whole = false;
    block = pointer(rig.seq_ref) - 2u * uint32_t(rig.pose_ref);
  }
  uint32_t pointer(int w) const { return uint16_t(d[size_t(w + 2)]) | uint32_t(uint16_t(d[size_t(w + 3)])) << 16; }
  // A limb, or a weapon that may be gone before him (a sword let fly out of
  // the picture): what is asked of that one goes nowhere.
  Enemy none;
  Enemy& at(int slot) { return slot >= 0 && slot < SLOTS && part[size_t(slot)] ? *part[size_t(slot)] : none; }
  Enemy& parent_of(Enemy& p) { return at(p.joint.parent); }
  // A list of slots (ends at 0), by its word in the block.
  const int16_t* list(int w) const { return d.data() + w; }
  int planted_list(int front_w, int back_w) const { return e.sub == 1 ? front_w : back_w; }

  // -- poses ----------------------------------------------------------------

  // Starts a joint turning to `target` over `frames` (func_801CDD00).
  static void aim(Enemy& j, int target, int frames) {
    j.joint.spin = short_way(target, j.joint.angle) / frames;
    j.joint.goal = target;
  }
  // Plays sequence `seq_w` on the joints of list `list_w`: at each entry's
  // start the joints set off for its pose, to arrive as it ends (func_801CDF1C).
  void play(int list_w, int seq_w) {
    const int at_w = seq_w + 4 * e.joint.seq;
    if (e.joint.left == 0) {
      const int frames = d[size_t(at_w)];
      const long pose = (long(pointer(at_w)) - long(block)) / 2;
      if (frames > 0 && pose >= 0 && pose + 16 < long(d.size())) {
        const int16_t* slots = list(list_w);
        for (int i = 0; slots[i]; ++i)
          if (slots[i] != SKIP && part[size_t(slots[i])]) aim(at(slots[i]), d[size_t(pose + i)], frames);
      }
      e.joint.left = frames;
    }
    if (--e.joint.left <= 0) {
      e.joint.left = 0;
      if (d[size_t(at_w + 4)] == 0) e.joint.seq = 0; else ++e.joint.seq;
    }
  }
  bool played() const { return e.joint.seq == 0 && e.joint.left == 0; }
  void restart() { e.joint.seq = 0; e.joint.left = 0; }
  void go(int step) { e.step = step; e.step_s = 0; e.pose = e.pose_timer = 0; restart(); }
  // The listed joints take a frame's turn.
  void turn(int list_w) {
    for (const int16_t* s = list(list_w); *s; ++s)
      if (*s != SKIP && part[size_t(*s)]) at(*s).joint.angle = int16_t(at(*s).joint.angle + at(*s).joint.spin);
  }

  // -- placing ---------------------------------------------------------------

  // A joint hung from its parent (polarPlacePart).
  void hang(int slot) {
    Enemy& j = at(slot);
    const Enemy& p = parent_of(j);
    j.x = p.x + reach_x(j.joint.length, j.joint.angle, e.flip);
    j.y = p.y + reach_y(j.joint.length, j.joint.angle, e.flip);
    j.joint.placed = true;
  }
  // A joint's parent put back from it: the joint stays where it is.
  void hold(int slot) {
    Enemy& j = at(slot);
    Enemy& p = parent_of(j);
    p.x = j.x - reach_x(j.joint.length, j.joint.angle, e.flip);
    p.y = j.y - reach_y(j.joint.length, j.joint.angle, e.flip);
    j.joint.placed = true;
  }
  void hang_from(const int16_t* s) {
    for (; *s; ++s)
      if (*s != SKIP) hang(*s);
  }
  // Striding: the planted leg (the list's second slot, its shin) holds, the
  // body is put back from it, then the other leg and the rest hang.
  void stride(int list_w) {
    const int16_t* s = list(list_w);
    hold(s[1]);
    hold(s[0]);
    if (e.kind == EnemyKind::Blade) hold(HIP);  // his legs hang from his hip
    hang(s[2]);
    hang(s[3]);
    hang_from(s + 4);
  }
  // In the air: everything hangs from him.
  void airborne(int list_w) {
    const int16_t* s = list(list_w);
    for (int i = 0; i < 4; ++i) hang(s[i]);
    hang_from(s + 4);
  }
  // Every joint not yet placed this frame.
  void place_rest() {
    for (const int16_t* s = list(rig.all); *s; ++s)
      if (!at(*s).joint.placed) hang(*s);
  }

  // A two-joint limb reaching for where its end is: `upper` hangs from its
  // parent, `end` from `upper`; both get the angles that put the end there
  // (bending the way the original's limbs bend) as their goals.
  void reach(int upper, int end) {
    Enemy& u = at(upper);
    Enemy& t = at(end);
    const Enemy& root = parent_of(u);
    const int mirror = e.flip ? -1 : 1;
    int64_t dx = int64_t(t.x - root.x) * mirror, dy = int64_t(t.y - root.y);
    const int base = toward(int(dx), int(dy));
    const int64_t a = int64_t(u.joint.length) << 8, b = int64_t(t.joint.length) << 8;  // 1/256 px
    const int64_t dist = isqrt((dx >> 8) * (dx >> 8) + (dy >> 8) * (dy >> 8));
    const int64_t along = a + b > 0 ? dist * a / (a + b) : 0;     // the knee's share of the way
    const int64_t off = isqrt(std::max<int64_t>(a * a - along * along, 0));
    int bend = iatan2(int(off), int(along));
    if (bend > 0x800) bend -= 0x1000;
    u.joint.goal = int16_t(base + bend);
    const fx kx = root.x + reach_x(u.joint.length, u.joint.goal, e.flip);
    const fx ky = root.y + reach_y(u.joint.length, u.joint.goal, e.flip);
    t.joint.goal = toward(int(int64_t(t.x - kx) * mirror), int(t.y - ky));
  }
  // A joint easing to its goal over `frames`, then hung (func_801CDFD8).
  void ease(int slot, int frames) {
    Enemy& j = at(slot);
    if (j.joint.left == 0) {
      aim(j, j.joint.goal, frames);
      j.joint.left = frames;
    }
    --j.joint.left;
    j.joint.angle = int16_t(j.joint.angle + j.joint.spin);
    hang(slot);
  }

  // -- the floor -------------------------------------------------------------

  // A shin's floor `below` px under it (func_801CE04C): 0 none, 1 flat,
  // 2 / 4 a slope rising ahead / behind.
  static int floor_kind(const Collider& k, bool right) {
    if (!(k.effects & fx_bits::SOLID)) return 0;
    if (!(k.effects & fx_bits::FLOOR_SLOPE)) return 1;
    const bool rises_left = (k.effects & fx_bits::RISES_LEFT) != 0;
    return rises_left == right ? 4 : 2;
  }
  // The planted shin found its floor: it stands on it, the other leg is
  // planted next, and the sequence starts over.
  bool step_down(Enemy& shin, int below, int extra = 0) {
    const Collider k = probe_at(c, px(shin), py(shin) + below);
    shin.joint.ground = floor_kind(k, e.flip);
    if (!shin.joint.ground) return false;
    set_py(shin, py(shin) + k.top + extra);
    e.sub ^= 1;
    restart();
    return true;
  }
  // What's 64 px ahead of (or behind) a shin: 2 a wall, 4 a gap, or both.
  int ahead_of(const Enemy& shin, bool right) const {
    const int x = px(shin) + (right ? 64 : -64), y = py(shin) + 9;
    int r = 0;
    if (probe_at(c, x, y - 6).effects & fx_bits::SOLID) r |= 2;
    if (!(probe_at(c, x, y + 6).effects & fx_bits::SOLID)) r |= 4;
    return r;
  }
  Enemy& planted_shin() { return at(e.sub == 1 ? SHIN : BACK_SHIN); }
  // How far ahead of `from` Alucard is (negative: behind).
  int ahead(const Enemy& from) const { return e.flip ? c.player_x - px(from) : px(from) - c.player_x; }

  // -- making the body -------------------------------------------------------

  void build() {
    const auto* in = c.init_for(rig.enemy_id);
    const auto* win = c.init_for(rig.weapon_id);
    const int set = in ? in->at(0) : SET, pal = in ? in->at(3) : rig.palette;
    for (int w = LAYOUT; d[size_t(w)]; w += 5) {
      Enemy p;
      p.kind = EnemyKind::GiantPart;
      p.def_name = e.def_name;
      p.tag = e.tag;
      p.x = e.x;
      p.y = e.y;
      p.flip = e.flip;
      p.joint.slot = d[size_t(w)];
      p.joint.parent = d[size_t(w + 1)];
      p.joint.length = d[size_t(w + 2)];
      p.frame = d[size_t(w + 3)] & 0xFF;
      p.z = e.z + d[size_t(w + 4)];
      p.anim_set = set;
      p.palette = pal;
      p.half_w = p.half_h = 6;
      p.hitbox_state = e.hitbox_state;
      p.hp = p.max_hp = 0;
      p.contact_damage = e.contact_damage;
      p.element = e.element;
      p.flags = e.flags & ~(eflag::COUNTS_KILL | eflag::DROP_A | eflag::DROP_B);
      // A foot strikes as Blade's body, or as his kick while it kicks.
      p.bite_damage = e.attack_timer;
      p.cycle = e.pal2;
      p.alpha = e.alpha;
      p.spin = e.spin;
      spawn(c, p);
    }
    auto weapon = [&](int slot, int parent, int length, int dz) {
      Enemy w;
      w.kind = EnemyKind::GiantWeapon;
      w.def_name = e.def_name;
      w.tag = e.tag;
      w.x = e.x;
      w.y = e.y;
      w.flip = e.flip;
      w.joint.slot = slot;
      w.joint.parent = parent;
      w.joint.length = length;
      w.z = e.z + dz;
      w.anim_set = win ? win->at(0) : set;
      w.palette = win ? win->at(3) : pal;
      w.frame = win ? win->at(1) : 0;
      w.hitbox_state = 1;  // it hurts, but can't be struck
      w.half_w = w.half_h = e.kind == EnemyKind::Hammer ? 10 : e.kind == EnemyKind::Gurkha ? 8 : 6;
      w.contact_damage = e.bite_damage;
      w.element = e.cycle;
      w.flags = e.flags & ~(eflag::COUNTS_KILL | eflag::DROP_A | eflag::DROP_B);
      w.params = int(e.kind);
      spawn(c, w);
    };
    switch (e.kind) {
      case EnemyKind::Hammer: weapon(WEAPON, FOREARM, 12, 3); break;
      case EnemyKind::Gurkha: weapon(WEAPON, FOREARM, 0, 3); break;
      default:
        weapon(WEAPON, FOREARM, 12, 3);
        weapon(WEAPON2, BACK_FOREARM, 12, -4);
        break;
    }
  }
  // The end of every update: the limbs face with him, and are free to be
  // placed next frame.
  void finish() {
    for (const int16_t* s = list(rig.all); *s; ++s) {
      at(*s).flip = e.flip;
      at(*s).joint.placed = false;
    }
  }
  // Beaten: the limbs and weapons fly apart.
  void scatter() {
    for (const int16_t* s = list(rig.all); *s; ++s) {
      Enemy& p = at(*s);
      p.step = 24;
      p.step_s = 0;
      p.hitbox_state = 0;
    }
  }
  // His body falls away, crackling with explosions.
  void fall_away() {
    move(e);
    e.vy += FX(24.0 / 128);
    if ((c.timer & 7) == 0) sound(c, e, (c.rnd() & 1) ? sfx::FM_EXPLODE_B : sfx::EXPLODE_D);
  }
};

// The original's steps, which the shared limb code and the flinch rule (a
// hit while walking, stepping back or standing guard) go by.
enum Step { INIT, FALL, BUILD, READY, WALK = 5, BACK = 7, TURN = 10, GUARD = 11, DYING = 24 };
enum GurkhaStep { G_ATTACK = 6, G_HOP = 8, G_FLINCH = 12 };
enum HammerStep { H_ATTACK = 6, H_HOP = 8, H_FLINCH = 12 };
enum BladeStep { B_HOP = 6, B_SLASH_STEP = 8, B_KICK_STEP = 10, B_TURN = 12, B_FLINCH = 14 };

const int16_t* sensors(const Rig& r) { return r.data->data() + SENSORS; }

// The start every brother shares: land, face Alucard, build the body.
// True once the body is there.
bool begin(Giant& g) {
  Enemy& e = g.e;
  if (e.step > BUILD && !g.whole) {
    // Beaten before his body stood (or his limbs are gone): he just bursts.
    if (e.defeated) {
      spawn(g.c, make_explosion(px(e), py(e), 0, e.z));
      e.gone = true;
    }
    return false;
  }
  switch (e.step) {
    case INIT:
      e.half_w = e.half_h = 6;
      e.frame = e.kind == EnemyKind::Blade ? 0 : 3;  // Blade's pelvis isn't drawn
      if (const auto* in = g.c.init_for(g.rig.enemy_id)) { e.anim_set = in->at(0); e.palette = in->at(3); }
      else { e.anim_set = SET; e.palette = g.rig.palette; }
      if (e.kind != EnemyKind::Hammer) e.flip = e.params != 0;
      e.step = FALL;
      [[fallthrough]];
    case FALL:
      if (enemy_land(e, g.c, sensors(g.rig)) & 1) {
        e.flip = !(px(e) > g.c.player_x);
        e.step = BUILD;
      }
      return false;
    case BUILD:
      if (g.d.loaded()) {
        g.build();
        e.step = READY;
      }
      return false;
    default:
      return g.whole;
  }
}

// ---------------------------------------------------------------------------
// Gurkha: strides at Alucard, hops when he is far, steps back from walls and
// gaps; near enough (and not just after an attack) he winds up and either
// swings his kukri or, from further off, throws it spinning like a
// boomerang and lunges after it. Between strides he may stand guard,
// swaying, his legs bending to keep his feet on the floor.

void gurkha_decide(Giant& g, const Enemy& from) {
  Enemy& e = g.e;
  if (e.delay) --e.delay;
  const int far = g.ahead(from);
  if (far < -16) { g.go(TURN); return; }
  if (g.ahead_of(g.planted_shin(), e.flip)) { g.go(BACK); return; }
  int next = far > 128 ? int(G_HOP) : int(WALK);
  if (!e.delay && far < 160) {
    e.delay = 3;
    next = G_ATTACK;
    e.joint.thrown = far >= 64;  // close in he swings it; further off he throws it
  }
  if (next != e.step) g.go(next);
}

// The kukri turns with his forearm, a little ahead of it.
void kukri_follows(Giant& g) { g.at(WEAPON).joint.angle = int16_t(g.at(FOREARM).joint.angle + 0x300); }

void update_gurkha(Giant& g) {
  Enemy& e = g.e;
  EnemyContext& c = g.c;
  if ((e.step == WALK || e.step == BACK || e.step == GUARD) && (e.hit_flags & 3) && g.whole) g.go(G_FLINCH);
  if (e.defeated && e.step < DYING && g.whole) {
    sound(c, e, sfx::GURKHA_DEATH);
    g.go(DYING);
  }
  if (!begin(g)) return;
  const int walk = g.planted_list(g.rig.walk_front, g.rig.walk_back);
  const int whole = g.planted_list(g.rig.front, g.rig.back);
  switch (e.step) {
    case READY:
      e.delay = 3;
      g.restart();
      g.go(GUARD);
      break;
    case WALK:
      g.play(walk, g.rig.walk);
      g.turn(walk);
      g.stride(walk);
      kukri_follows(g);
      g.place_rest();
      if (e.joint.seq > 1) {
        Enemy& shin = g.at(g.list(walk)[3]);
        if (g.step_down(shin, 9)) gurkha_decide(g, shin);
      }
      break;
    case BACK:
      if (e.step_s == 0) { e.joint.seq = 1; e.step_s = 1; }
      g.play(walk, g.rig.back_step);
      g.turn(walk);
      g.stride(walk);
      g.place_rest();
      kukri_follows(g);
      if (e.joint.seq > 1) {
        Enemy& shin = g.at(g.list(walk)[3]);
        if (g.step_down(shin, 9)) {
          if (g.ahead_of(shin, !e.flip)) g.go(WALK);
          else gurkha_decide(g, e);
        }
      }
      break;
    case G_HOP:
      switch (e.step_s) {
        case 0:  // settles into his stance
          g.play(whole, g.rig.stand);
          g.turn(whole);
          g.stride(whole);
          if (g.played()) e.step_s = 1;
          break;
        case 1:  // crouches
          g.play(walk, g.rig.crouch);
          g.turn(walk);
          g.stride(walk);
          kukri_follows(g);
          if (g.played()) e.step_s = 2;
          break;
        case 2:
          e.vx = e.flip ? FX(2.5) : FX(-2.5);
          e.vy = FX(-1);
          g.restart();
          e.step_s = 3;
          [[fallthrough]];
        default: {  // in the air until a foot comes down
          move(e);
          e.vy += FX(11.0 / 128);
          g.play(walk, g.rig.leap);
          g.turn(walk);
          g.airborne(walk);
          kukri_follows(g);
          Enemy& shin = g.at(g.list(walk)[3]);
          if (g.step_down(shin, 9)) {
            sound(c, e, sfx::STOMP_HARD_C);
            e.step_s = 1;
            gurkha_decide(g, shin);
          }
          break;
        }
      }
      g.place_rest();
      break;
    case GUARD:
      if (e.step_s == 0) {
        g.play(whole, G_GUARD);
        g.turn(whole);
        g.stride(whole);
        g.place_rest();
        if (g.played()) { e.timer = 0; e.step_s = 1; }
      } else {
        // Sways up and down; each leg bends to keep its foot where it is.
        e.timer = int16_t(e.timer + 0x80);
        e.y += fx(icos(e.timer)) * 2;
        for (const auto [upper, end] : {std::array<int, 2>{THIGH, SHIN}, std::array<int, 2>{BACK_THIGH, BACK_SHIN}}) {
          g.reach(upper, end);
          g.at(upper).joint.angle = g.at(upper).joint.goal;
          g.at(end).joint.angle = g.at(end).joint.goal;
          g.at(end).joint.placed = true;
        }
        g.place_rest();
        if ((e.timer & 0x7FF) == 0) gurkha_decide(g, e);
      }
      break;
    case G_ATTACK: {
      Enemy& kukri = g.at(WEAPON);
      const bool throwing = e.joint.thrown;
      // Once the kukri is away, the pose lists leave it out.
      const int body = throwing ? g.planted_list(G_THROW_FRONT, G_THROW_BACK) : whole;
      switch (e.step_s) {
        case 0:  // winds up
          g.play(whole, G_WINDUP);
          g.turn(whole);
          g.stride(whole);
          g.place_rest();
          if (g.played()) {
            sound(c, e, sfx::GURKHA_ATTACK);
            e.timer = 0x10;
            kukri.joint.spin = 0;
            e.step_s = throwing ? 1 : 2;
          }
          break;
        case 1:  // twirls the kukri round once before the throw
          kukri.joint.spin += kukri.joint.angle > -0x800 ? -0x10 : 0x10;
          if (kukri.joint.spin > -0x20) kukri.joint.spin = -0x20;
          kukri.joint.angle = int16_t(kukri.joint.angle + kukri.joint.spin);
          g.place_rest();
          if (kukri.joint.angle < -0x1100) {
            kukri.joint.angle = -0x100;
            e.step_s = 2;
          }
          break;
        case 2:
          if (--e.timer == 0) e.step_s = 3;
          break;
        case 3:  // strikes
          g.play(whole, G_STRIKE);
          g.turn(whole);
          g.stride(whole);
          g.place_rest();
          if (g.played()) {
            e.vx = e.flip ? FX(4) : FX(-4);
            e.step_s = 4;
          }
          break;
        case 4:
          kukri.joint.thrown = throwing;
          e.step_s = 5;
          [[fallthrough]];
        case 5:  // lunges a little after it, slowing
          if (throwing) kukri.joint.placed = true;
          g.at(g.list(body)[1]).x += e.vx;
          e.vx -= e.vx / 8;
          g.play(body, G_RECOVER);
          g.turn(body);
          g.stride(body);
          g.place_rest();
          if (g.played()) e.step_s = 6;
          break;
        case 6:  // waits for the kukri to come back
          if (!kukri.joint.thrown) e.step_s = 7;
          break;
        default:
          g.play(body, g.rig.stand);
          g.turn(body);
          g.stride(body);
          kukri.joint.angle = int16_t(kukri.joint.angle + kukri.joint.spin);
          kukri.joint.spin -= kukri.joint.spin / 16;
          g.place_rest();
          if (g.played()) { e.step = WALK; e.step_s = 0; e.pose = e.pose_timer = 0; }
          break;
      }
      break;
    }
    case TURN:
      g.play(walk, g.rig.turn);
      g.turn(walk);
      g.stride(walk);
      g.place_rest();
      if (e.joint.left == 0) {
        e.flip = !e.flip;
        gurkha_decide(g, e);
      }
      break;
    case G_FLINCH:
      if (e.step_s == 0) { sound(c, e, sfx::GURKHA_PAIN); e.step_s = 1; }
      g.play(whole, g.rig.flinch);
      g.turn(whole);
      g.stride(whole);
      g.place_rest();
      if (g.played()) gurkha_decide(g, e);
      break;
    case DYING:
      if (e.step_s == 0) {
        g.scatter();
        e.vy = FX(-2);
        e.hitbox_state = 0;
        e.flags |= eflag::DESTROY_OFF;
        e.step_s = 1;
      }
      g.fall_away();
      return;
  }
  g.finish();
}

// ---------------------------------------------------------------------------
// Hammer: strides at Alucard but keeps back when he is close, hops when he
// is far or a ledge opens under his stride; within 96 px (between rests) he
// raises his hammer in both hands and brings it down, shaking the ground.

void hammer_decide(Giant& g, const Enemy& from) {
  Enemy& e = g.e;
  if (e.delay) --e.delay;
  const int far = g.ahead(from);
  if (far < -16) { g.go(TURN); return; }
  if (g.ahead_of(g.planted_shin(), e.flip)) { g.go(BACK); return; }
  if (g.ahead_of(g.planted_shin(), !e.flip)) { g.go(WALK); return; }
  int next;
  if (e.step == H_HOP) next = far < 80 ? WALK : H_HOP;
  else next = far < 80 ? BACK : far > 160 ? H_HOP : WALK;
  if (!e.delay && far < 96) {
    e.delay = 3;
    next = H_ATTACK;
  }
  if (next != e.step) g.go(next);
}

void update_hammer(Giant& g) {
  Enemy& e = g.e;
  EnemyContext& c = g.c;
  if ((e.step == WALK || e.step == BACK || e.step == GUARD) && (e.hit_flags & 3) && g.whole) g.go(H_FLINCH);
  if (e.defeated && e.step < DYING && g.whole) {
    sound(c, e, sfx::HAMMER_DEATH);
    g.go(DYING);
  }
  if (!begin(g)) return;
  const int walk = g.planted_list(g.rig.walk_front, g.rig.walk_back);
  const int whole = g.planted_list(g.rig.front, g.rig.back);
  if (e.step == READY) {
    // He starts with his arms and hammer as he stands.
    g.restart();
    const int16_t* s = g.list(g.rig.front);
    const long pose = (long(g.pointer(g.rig.stand)) - long(g.block)) / 2;
    for (int i = 0; s[i] && pose >= 0; ++i)
      if (s[i] == UPPER_ARM || s[i] == FOREARM || s[i] == WEAPON) g.at(s[i]).joint.angle = g.d[size_t(pose + i)];
    g.go(WALK);
  }
  // The back hand keeps hold of the hammer's haft.
  auto grip = [&](int frames) {
    Enemy& hand = g.at(BACK_FOREARM);
    hand.x = g.at(WEAPON).x;
    hand.y = g.at(WEAPON).y;
    g.reach(BACK_UPPER_ARM, BACK_FOREARM);
    g.ease(BACK_UPPER_ARM, frames);
    g.ease(BACK_FOREARM, frames);
  };
  switch (e.step) {
    case WALK:
    case BACK:
      g.play(walk, e.step == WALK ? g.rig.walk : g.rig.back_step);
      g.turn(walk);
      g.stride(walk);
      g.place_rest();
      if (e.joint.seq > 1) {
        Enemy& shin = g.at(g.list(walk)[3]);
        if (g.step_down(shin, 9)) {
          if (e.step == WALK) hammer_decide(g, shin);
          else if (g.ahead_of(shin, !e.flip)) g.go(WALK);
          else hammer_decide(g, e);
        } else if (e.step == WALK && e.joint.seq == 2 && e.joint.left == 1) {
          g.go(H_HOP);  // nothing under his stride: he leaps
        }
      }
      break;
    case H_HOP:
      switch (e.step_s) {
        case 0:
          g.play(whole, g.rig.stand);
          g.turn(whole);
          g.stride(whole);
          if (g.played()) e.step_s = 1;
          break;
        case 1:
          g.play(walk, g.rig.crouch);
          g.turn(walk);
          g.stride(walk);
          if (g.played()) e.step_s = 2;
          break;
        case 2:
          e.vx = e.flip ? FX(2) : FX(-2);
          e.vy = FX(-0.75);
          g.restart();
          e.step_s = 3;
          [[fallthrough]];
        default: {
          move(e);
          e.vy += FX(0.375);
          g.play(walk, g.rig.leap);
          g.turn(walk);
          g.airborne(walk);
          Enemy& shin = g.at(g.list(walk)[3]);
          if (g.step_down(shin, 10, 1)) {
            sound(c, e, sfx::STOMP_HARD_C);
            e.step_s = 1;
            hammer_decide(g, shin);
          }
          break;
        }
      }
      g.place_rest();
      break;
    case H_ATTACK: {
      const int swing = g.planted_list(H_SWING_FRONT, H_SWING_BACK);
      switch (e.step_s) {
        case 0:
          e.step_s = 1;
          [[fallthrough]];
        case 1:  // raises the hammer
          g.play(swing, H_RAISE);
          g.turn(swing);
          g.stride(swing);
          grip(0x10);
          g.place_rest();
          if (g.played()) {
            sound(c, e, sfx::HAMMER_ATTACK);
            e.step_s = 2;
          }
          break;
        case 2:  // brings it down, stepping into the blow
          g.play(swing, H_SWING);
          g.turn(swing);
          g.stride(swing);
          grip(2);
          g.place_rest();
          if (e.joint.seq == 4 && e.joint.left == 0) e.sub ^= 1;
          if (e.joint.seq == 6 && e.joint.left == 0) {
            sound(c, e, sfx::FM_EXPLODE_D);
            if (c.shake) *c.shake = true;
          }
          if (g.played()) {
            e.sub ^= 1;
            e.step_s = 3;
          }
          break;
        case 3:  // lifts it again
          g.play(swing, H_RAISE);
          g.turn(swing);
          g.stride(swing);
          g.place_rest();
          if (g.played()) e.step_s = 4;
          break;
        default:
          hammer_decide(g, e);
          break;
      }
      break;
    }
    case TURN:
      g.play(walk, g.rig.turn);
      g.turn(walk);
      g.stride(walk);
      g.place_rest();
      if (e.joint.left == 0) {
        e.flip = !e.flip;
        hammer_decide(g, e);
      }
      break;
    case H_FLINCH:
      if (e.step_s == 0) { sound(c, e, sfx::HAMMER_PAIN); e.step_s = 1; }
      g.play(whole, g.rig.flinch);
      g.turn(whole);
      g.stride(whole);
      g.place_rest();
      if (g.played()) hammer_decide(g, e);
      break;
    case DYING:
      if (e.step_s == 0) {
        g.scatter();
        e.vy = FX(-2);
        e.hitbox_state = 0;
        e.flags |= eflag::DESTROY_OFF;
        e.step_s = 1;
      }
      g.fall_away();
      return;
  }
  g.finish();
}

// ---------------------------------------------------------------------------
// Blade: strides, hops in when Alucard is far, slashes with both swords
// (following through unless the second sword met him), kicks when he is
// close, steps back from walls and gaps and turns to face him. Beaten, he
// stands until a foot is on the floor, sags, flings a sword away and comes
// apart.

// Blade's next move from where Alucard is (0: carry on).
int blade_choice(Giant& g) {
  Enemy& e = g.e;
  const int dist = std::abs(g.c.player_x - px(e));
  const bool blocked = e.joint.ground != 0;
  int r = 0;
  switch (e.step) {
    case B_SLASH_STEP:
      if (dist < 64) r = B_KICK_STEP;
      if (dist > 80) r = B_HOP;
      if (blocked) r = BACK;
      break;
    case B_KICK_STEP:
      if (dist < 88) r = B_SLASH_STEP;
      if (dist < 56) r = BACK;
      if (dist > 80) r = B_HOP;
      if (blocked) r = BACK;
      break;
    case B_TURN:
      if (dist < 64) r = B_KICK_STEP;
      break;
    case B_HOP:
      if (blocked) r = BACK;
      if (dist < 48) r = B_KICK_STEP;
      if (dist < 80) r = B_SLASH_STEP;
      break;
    default:
      if (dist > 80) r = B_HOP;
      if (dist < 64) r = B_KICK_STEP;
      if (blocked) r = BACK;
      break;
  }
  if (e.flip != !(px(e) > g.c.player_x)) r = B_TURN;  // facing away from him
  return r;
}
void blade_next(Giant& g) {
  const int r = blade_choice(g);
  g.go(r ? r : WALK);
}

// His swords hang from his forearms, turned back along them.
void swords_follow(Giant& g) {
  g.at(WEAPON).joint.angle = int16_t(g.at(FOREARM).joint.angle - 0x600);
  g.at(WEAPON2).joint.angle = int16_t(g.at(BACK_FOREARM).joint.angle - 0x600);
}

void update_blade(Giant& g) {
  Enemy& e = g.e;
  EnemyContext& c = g.c;
  if ((e.step == WALK || e.step == BACK) && (e.hit_flags & 3) && g.whole) g.go(B_FLINCH);
  // Beaten, he goes down once a foot is on the floor.
  if (e.defeated && e.step < DYING && g.whole && (g.at(BACK_SHIN).joint.ground || g.at(SHIN).joint.ground)) {
    sound(c, e, sfx::BLADE_ENEMY_DEATH);
    g.go(DYING);
  }
  if (!begin(g)) return;
  const int walk = g.planted_list(g.rig.walk_front, g.rig.walk_back);
  const int whole = g.planted_list(g.rig.front, g.rig.back);
  if (e.step == READY) {
    g.restart();
    g.go(WALK);
  }
  // After a stride, the next: what's ahead, then what to do.
  auto landed = [&](Enemy& shin) {
    e.joint.ground = g.ahead_of(shin, e.flip);
    if (const int r = blade_choice(g)) { g.go(r); return true; }
    return false;
  };
  switch (e.step) {
    case WALK:
      g.play(walk, g.rig.walk);
      g.turn(walk);
      g.stride(walk);
      swords_follow(g);
      g.place_rest();
      if (e.joint.seq > 1) {
        Enemy& shin = g.at(g.list(walk)[3]);
        if (g.step_down(shin, 9)) landed(shin);
      }
      break;
    case BACK: {
      if (e.step_s == 0) { e.joint.seq = 1; e.step_s = 1; }
      const int legs = g.planted_list(B_LEGS_FRONT, B_LEGS_BACK);
      g.play(legs, g.rig.back_step);
      g.turn(legs);
      g.stride(legs);
      swords_follow(g);
      g.place_rest();
      if (e.joint.seq > 1) {
        Enemy& shin = g.at(g.list(legs)[3]);
        if (g.step_down(shin, 9)) {
          if (g.ahead_of(shin, !e.flip)) g.go(B_HOP);
          landed(shin);
        }
      }
      break;
    }
    case B_HOP:
      switch (e.step_s) {
        case 0:  // one frame of crouching into his stance
          g.play(whole, B_CROUCH);
          g.turn(whole);
          g.stride(whole);
          swords_follow(g);
          e.step_s = g.played() ? 2 : 1;
          break;
        case 1:
          g.play(walk, g.rig.crouch);
          g.turn(walk);
          g.stride(walk);
          swords_follow(g);
          if (g.played()) e.step_s = 2;
          break;
        case 2:
          e.vx = e.flip ? FX(2.5) : FX(-2.5);
          e.vy = FX(-1);
          g.restart();
          e.step_s = 3;
          [[fallthrough]];
        default: {
          move(e);
          e.vy += FX(11.0 / 128);
          g.play(walk, g.rig.leap);
          g.turn(walk);
          g.airborne(walk);
          swords_follow(g);
          Enemy& shin = g.at(g.list(walk)[3]);
          if (g.step_down(shin, 9)) {
            sound(c, e, sfx::STOMP_HARD_C);
            if (!landed(shin)) e.step_s = 1;
          }
          break;
        }
      }
      g.place_rest();
      break;
    case B_SLASH_STEP:
      switch (e.step_s) {
        case 0:
          g.at(WEAPON).joint.lit = g.at(WEAPON2).joint.lit = true;
          e.joint.lit = false;
          e.step_s = 1;
          [[fallthrough]];
        case 1:  // the slash
          g.play(whole, B_SLASH);
          g.turn(whole);
          g.stride(whole);
          g.place_rest();
          if (g.at(WEAPON2).hit_flags) e.joint.lit = true;
          if (g.played()) e.step_s = e.joint.lit ? 3 : 2;
          break;
        case 2:  // the follow-through
          g.play(whole, B_FOLLOW);
          g.turn(whole);
          g.stride(whole);
          if (e.joint.seq == 1 && e.joint.left == 0) sound(c, e, sfx::BONE_SWORD_SWISH_C);
          g.place_rest();
          if (g.played()) {
            g.at(WEAPON).joint.lit = g.at(WEAPON2).joint.lit = false;
            e.step_s = 3;
          }
          break;
        default:  // back to his stance
          g.play(whole, g.rig.stand);
          g.turn(whole);
          g.stride(whole);
          g.place_rest();
          if (g.played()) blade_next(g);
          break;
      }
      break;
    case B_KICK_STEP: {
      if (e.step_s == 0) { sound(c, e, sfx::BLADE_ENEMY_ATTACK); e.step_s = 1; }
      const int body = g.planted_list(B_KICK_FRONT, B_KICK_BACK);
      g.play(body, B_KICK);
      g.turn(body);
      g.stride(body);
      swords_follow(g);
      g.place_rest();
      Enemy& foot = g.at(g.list(body)[5]);  // the leg off the floor
      foot.joint.lit = true;
      if (g.played()) {
        foot.joint.lit = false;
        blade_next(g);
      }
      break;
    }
    case B_TURN:
      g.play(walk, g.rig.turn);
      g.turn(walk);
      g.stride(walk);
      swords_follow(g);
      g.place_rest();
      if (e.joint.left == 0) {
        e.flip = !e.flip;
        e.joint.ground = 0;
        blade_next(g);
      }
      break;
    case B_FLINCH:
      if (e.step_s == 0) { sound(c, e, sfx::BLADE_ENEMY_PAIN); e.step_s = 1; }
      g.play(whole, g.rig.flinch);
      g.turn(whole);
      g.stride(whole);
      g.place_rest();
      if (g.played()) blade_next(g);
      break;
    case DYING:
      switch (e.step_s) {
        case 0:
          for (const int16_t* s = g.list(g.rig.all); *s; ++s) g.at(*s).hitbox_state = 0;
          e.hitbox_state = 0;
          e.step_s = 1;
          [[fallthrough]];
        case 1:  // sags to his knees
          g.play(whole, B_DIE);
          g.turn(whole);
          g.stride(whole);
          g.place_rest();
          if (e.joint.seq == 3 && e.joint.left == 0) sound(c, e, sfx::STOMP_HARD_A);
          if (g.played()) e.step_s = 2;
          break;
        case 2:  // swings his sword arm back and lets the sword fly
          g.play(B_ARMS, B_DIE_ARMS);
          for (const int16_t* s = g.list(B_ARMS); *s; ++s) {
            g.at(*s).joint.angle = int16_t(g.at(*s).joint.angle + g.at(*s).joint.spin);
            g.hang(*s);
          }
          g.place_rest();
          if (g.played()) {
            sound(c, e, sfx::ARROW_SHOT_A);
            Enemy& sword = g.at(WEAPON);
            sword.joint.thrown = true;
            sword.joint.angle = sword.rotate = 0x400;
            e.timer = 0x20;
            e.step_s = 3;
          }
          break;
        case 3:
          if (--e.timer == 0) e.step_s = 4;
          break;
        case 4:
          g.scatter();
          e.timer = 0x40;
          e.step_s = 5;
          [[fallthrough]];
        default:
          if ((c.timer & 7) == 0) sound(c, e, (c.rnd() & 1) ? sfx::FM_EXPLODE_B : sfx::EXPLODE_D);
          if (--e.timer == 0) e.gone = true;
          return;
      }
      break;
  }
  g.finish();
}

// ---------------------------------------------------------------------------
// Limbs and weapons.

Enemy* brother_of(EnemyContext& c, const Enemy& p) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.tag == p.tag && is_giant(o.kind)) return &o;
  return nullptr;
}
Enemy* slot_of(EnemyContext& c, const Enemy& p, int slot) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.tag == p.tag && o.joint.slot == slot &&
        (o.kind == EnemyKind::GiantPart || o.kind == EnemyKind::GiantWeapon))
      return &o;
  return nullptr;
}

// Flung away when the brother is beaten: up and out at random, falling.
void fling(Enemy& p, EnemyContext& c, bool timed) {
  const int speed = (c.rnd() & 0x1F) + 0x10;
  const int angle = c.rnd() * 6 + 0x900;
  p.vx = fx(speed) * icos(angle) / 2;
  p.vy = fx(speed) * isin(angle);
  if (timed) p.timer = (c.rnd() & 0x1F) + 0x20;
  p.flags |= eflag::DESTROY_OFF;
  p.hitbox_state = 0;
}
// A flung piece bursts into an explosion.
void burst(Enemy& p, EnemyContext& c) {
  spawn(c, make_explosion(px(p), py(p), 0, p.z));
  p.gone = true;
}

void update_limb(Enemy& p, EnemyContext& c) {
  switch (p.step) {
    case 0:
      p.step = 1;
      break;
    case 1:
      p.rotate = p.joint.angle;
      break;
    case 24:
      if (p.step_s == 0) {
        fling(p, c, true);
        p.step_s = 1;
        break;
      }
      move(p);
      p.vy += FX(0.125);
      p.rotate += p.joint.spin;
      if (--p.timer == 0) burst(p, c);
      return;
  }
  switch (p.joint.slot) {
    case SHIN:
    case BACK_SHIN:
      p.joint.ground = Giant::floor_kind(probe_at(c, px(p), py(p) + 9), p.flip);
      break;
    case FOOT:
    case BACK_FOOT:
      // A foot lies along the slope its shin stands on; kicking, it strikes
      // a little below its heel, harder.
      if (const Enemy* shin = slot_of(c, p, p.joint.parent)) {
        if (shin->joint.ground == 2) p.joint.angle = 0x200;
        else if (shin->joint.ground == 4) p.joint.angle = -0x200;
        else if (shin->joint.ground == 1) p.joint.angle = 0;
      }
      if (p.joint.lit) {
        p.off_back = (isin(p.rotate) * -8) >> 12;
        p.off_y = (icos(p.rotate) * 8) >> 12;
        p.contact_damage = p.alpha;
        p.element = p.spin;
      } else {
        p.off_back = p.off_y = 0;
        p.contact_damage = p.bite_damage;
        p.element = p.cycle;
      }
      break;
    case UPPER_ARM:
    case BACK_UPPER_ARM:
      // The shoulder turns with the upper arm.
      if (Enemy* shoulder = slot_of(c, p, p.joint.parent)) shoulder->joint.angle = p.joint.angle;
      break;
  }
}

// Where a weapon's reach is, `r` px along its angle (negative: the other way).
void reach_box(Enemy& w, int r) {
  w.off_back = (isin(w.rotate) * r) >> 12;
  w.off_y = (icos(w.rotate) * -r) >> 12;
}

// Gurkha's kukri: held, or thrown spinning out 8 px a frame, slowing, and
// coming back the same way.
void update_kukri(Enemy& w, EnemyContext& c) {
  switch (w.step) {
    case 0:
      w.step = 1;
      break;
    case 1:
      w.rotate = w.joint.angle;
      reach_box(w, 16);
      if (w.joint.thrown) w.step = 2;
      break;
    case 2:
      w.vx = w.flip ? FX(8) : FX(-8);
      w.step = 3;
      [[fallthrough]];
    case 3:
      move(w);
      w.rotate -= 0x100;
      w.joint.angle = w.rotate;
      w.joint.spin = -0xC0;
      reach_box(w, 16);
      w.vx += w.flip ? FX(-0.25) : FX(0.25);
      if ((c.timer & 0xF) == 0) sound(c, w, sfx::ARROW_SHOT_A);
      if (std::abs(w.vx) == FX(8)) {
        w.joint.thrown = false;
        w.step = 1;
      }
      break;
    case 24:
      if (w.step_s == 0) {
        fling(w, c, true);
        w.step_s = 1;
        break;
      }
      move(w);
      w.vy += FX(0.125);
      w.rotate += w.joint.spin;
      if (--w.timer == 0) burst(w, c);
      break;
  }
}

// Hammer's hammer: its head strikes 52 px along it. Beaten, it's flung and
// tips over head first as it falls.
void update_hammer_weapon(Enemy& w, EnemyContext& c) {
  switch (w.step) {
    case 0:
      w.step = 1;
      [[fallthrough]];
    case 1:
      w.rotate = w.joint.angle;
      reach_box(w, 0x34);
      break;
    case 24:
      if (w.step_s == 0) {
        fling(w, c, false);
        w.step_s = 1;
        break;
      }
      move(w);
      w.vy += FX(0.125);
      if (std::abs(w.rotate - 0x800) < 0x20) w.rotate = 0x800;
      else w.rotate += w.rotate > 0x800 ? -0x20 : 0x20;
      break;
  }
}

// One of Blade's swords: held (its trail shown while he slashes), or flung
// away flat when he falls.
void update_sword(Enemy& w, EnemyContext& c) {
  if (w.joint.thrown) w.step = 8;
  switch (w.step) {
    case 0:
      w.step = 1;
      [[fallthrough]];
    case 1:
      w.rotate = w.joint.angle;
      break;
    case 24:
      w.flags |= eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF;
      w.hitbox_state = 0;
      break;
    case 8:
      w.vx = w.flip ? FX(8) : FX(-8);
      move(w);
      w.flags |= eflag::DESTROY_OFF;
      break;
  }
  reach_box(w, -13);
  // The trail: the blade's edge from 4 px behind the hand to 20 px along,
  // kept for the last seven frames (screen px; the oldest first).
  auto& t = w.joint.trail;
  for (size_t i = 0; i + 4 < t.size(); ++i) t[i] = t[i + 4];
  const int a = w.flip ? -w.rotate : w.rotate;
  const int sx = px(w) - c.cam_x, sy = py(w) - c.cam_y;
  t[24] = ((isin(a) * -20) >> 12) + sx;
  t[25] = ((icos(a) * 20) >> 12) + sy;
  t[26] = ((isin(a) * 4) >> 12) + sx;
  t[27] = ((icos(a) * -4) >> 12) + sy;
}

}  // namespace

void update_giant_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::Gurkha: case EnemyKind::Hammer: case EnemyKind::Blade: {
      Giant g(e, c);
      if (e.kind == EnemyKind::Gurkha) update_gurkha(g);
      else if (e.kind == EnemyKind::Hammer) update_hammer(g);
      else update_blade(g);
      break;
    }
    case EnemyKind::GiantPart:
      update_limb(e, c);
      break;
    case EnemyKind::GiantWeapon:
      if (e.params == int(EnemyKind::Gurkha)) update_kukri(e, c);
      else if (e.params == int(EnemyKind::Hammer)) update_hammer_weapon(e, c);
      else update_sword(e, c);
      break;
    default:
      break;
  }
}

}  // namespace rq
