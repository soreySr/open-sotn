// The Minotaur and the Werewolf in the Colosseum's arena (boss/bo2): the
// master who tells them what to do, the dark columns they step out of, and
// what the two have in common; see arena_fight.h.
#include "arena_fight.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"

namespace rq {

using namespace tools;
using namespace arena;

namespace {

const GameTable<uint32_t> kMoves("arena.moves", 16);
const GameTable<uint8_t> kSmoke("arena.smoke", 28);
const GameTable<uint8_t> kPuff("minotaur.puff", 28);

constexpr int kMinotaurX = 0x160, kMinotaurY = 0xA8, kWerewolfX = 0xA0, kWerewolfY = 0xB5;
// The fire each comes in is in line with him, the owner's word (Dec 30 2026).
// We had the Minotaur's 16 px nearer the middle (0x150), INFERRED to be the
// original's (its code for this isn't in the decomp to check): his own
// place is at the very edge of its screen there, and in our wider picture the
// fire stood beside him.
constexpr int kColumnX[2] = {kMinotaurX, kWerewolfX};

// Who does what from how far, a row a turn: the Minotaur's distance and
// move, then the Werewolf's (the disc's table without its end mark; with no
// disc, turns of our own that need no signs).
struct Turn { int mino_far, mino_move, wolf_far, wolf_move; };
constexpr Turn kPlain[] = {{104, MINO_LUNGE, 88, WOLF_SLIDE}, {96, MINO_LEAP, 112, WOLF_WAVE}};
Turn turn_of(int n) {
  if (!kMoves.loaded()) return kPlain[n % 2];
  const uint32_t* row = kMoves + (n % 4) * 4;
  return {int(row[0]), int(row[1]), int(row[2]), int(row[3])};
}

Enemy fighter(EnemyContext& c, const Enemy& from, bool minotaur) {
  Enemy n = child_of(c, from, minotaur ? EnemyKind::Minotaur : EnemyKind::Werewolf, minotaur ? "minotaur" : "werewolf");
  n.x = fx_from_int(minotaur ? kMinotaurX : kWerewolfX);
  n.y = fx_from_int(minotaur ? kMinotaurY : kWerewolfY);
  return n;
}

// The master: e.cycle is the turn they are on.
void update_master(Enemy& e, EnemyContext& c) {
  enum : int { WAITING, OPENING, COMING, SET_TURN, READYING, BEATEN, SPEAKING, OVER };
  constexpr int kMiddle = 0x100, kNear = 0x10;
  const bool no_talk = e.params & 1, no_last_word = e.params & 2;
  switch (e.step) {
    case WAITING:
      if (no_talk) {
        if (std::abs(c.player_x - kMiddle) >= kNear) break;
        raise(c, LairFight::SHUT | LairFight::AWAKE | LairFight::CALLED);
      }
      if (!on(c, LairFight::CALLED)) break;
      for (int n = 0; n < 2; ++n) {
        Enemy p = shade(e, EnemyKind::ArenaPortal, n);
        p.x = fx_from_int(kColumnX[n]);
        p.y = fx_from_int(FLOOR);
        emit(c, p);
      }
      e.timer = 0x80;
      go(e, OPENING);
      break;
    case OPENING:
      if (--e.timer) break;
      emit(c, fighter(c, e, true));
      emit(c, fighter(c, e, false));
      e.timer = 0x100;
      go(e, COMING);
      break;
    case COMING:
      if (e.timer > 0) { --e.timer; break; }
      if (no_talk) raise(c, LairFight::FIGHT);
      if (!on(c, LairFight::FIGHT)) break;
      raise(c, LairFight::AWAKE);
      go(e, SET_TURN);
      break;
    case SET_TURN:
    case READYING: {
      Enemy* mino = kin(c, e, EnemyKind::Minotaur);
      Enemy* wolf = kin(c, e, EnemyKind::Werewolf);
      if (mino && mino->defeated) mino = nullptr;
      if (wolf && wolf->defeated) wolf = nullptr;
      if (!mino && !wolf) {
        raise(c, LairFight::DYING);
        e.timer = 0x100;
        go(e, BEATEN);
        break;
      }
      if (e.step == SET_TURN) {
        const Turn t = turn_of(e.cycle);
        const auto tell = [](Enemy* who, int far, int move) {
          if (!who) return;
          Fighter f{*who};
          f.distance() = far;
          f.planned() = move;
          f.ready(false);
        };
        tell(mino, t.mino_far, t.mino_move);
        tell(wolf, t.wolf_far, t.wolf_move);
        go(e, READYING);
        break;
      }
      if ((mino && !Fighter{*mino}.ready()) || (wolf && !Fighter{*wolf}.ready())) break;
      // The charge has the Werewolf run ahead of it. Standing together they
      // do the breath instead.
      if (mino && wolf && Fighter{*mino}.planned() == MINO_CHARGE && Fighter{*wolf}.planned() == WOLF_DASH &&
          std::abs(px(*mino) - px(*wolf)) < 0x40) {
        Fighter{*mino}.planned() = MINO_BREATHE;
        Fighter{*wolf}.planned() = WOLF_SPIN;
      }
      for (Enemy* who : {mino, wolf})
        if (who) {
          Fighter f{*who};
          f.order() = f.planned();
          f.ready(false);
        }
      ++e.cycle;
      go(e, SET_TURN);
      break;
    }
    case BEATEN:
      if (--e.timer) break;
      if (no_last_word) {
        raise(c, LairFight::DOWN);
        go(e, OVER);
      } else {
        raise(c, LairFight::LAST_WORD);  // the game has him say it, then it is over
        go(e, SPEAKING);
      }
      break;
    default:
      if (on(c, LairFight::DOWN)) e.gone = true;
  }
}

// e.sub: half its width.
void update_portal(Enemy& e, EnemyContext& c) {
  constexpr int kLinger = 0x80;
  if (e.step < 2 && c.timer % 16 == 0) noise(c, e, sfx::FIREBALL_SHOT_B);
  switch (e.step) {
    case 0:
      e.z = 0x80;
      e.anim_set = 0;
      e.step = 1;
      [[fallthrough]];
    case 1:
      if (e.sub < COLUMN && ++e.timer % 2 == 0) ++e.sub;
      if (!on(c, LairFight::ARRIVED)) break;
      e.step = 2;
      e.timer = kLinger;
      return;
    default:
      if (e.timer > 0) { --e.timer; break; }
      if (--e.sub <= 0) e.gone = true;
      return;
  }
  if (e.sub < 4 || (c.timer & 1)) return;
  // From either half, leaning any way, so that together they stand evenly
  // about the middle; each speeds up the way it leans. Over all the fighters
  // and Alucard (0x94), as in the original.
  Enemy s = shade(e, EnemyKind::ArenaSmoke, 0);
  const int half = c.rnd() & 1 ? 1 : -1;
  s.x += fx_from_int(half * (e.sub / 2 + (c.rnd() & 0xF)));
  s.rotate = -half * (0x40 + c.rnd());
  s.flip = c.rnd() & 1;
  const int lean = s.flip ? -s.rotate : s.rotate, push = c.rnd() * 16 + 0x1000;
  s.vx = isin(lean) * 0x28;
  s.vy = -icos(lean) * 0x28;
  s.ax = int(int64_t(isin(lean)) * push >> 12);
  s.ay = -int(int64_t(icos(lean)) * push >> 12);
  s.anchor = px(e);
  s.sub = e.sub;
  s.z = 0xA0 + e.params * 4;
  s.anim_set = 0xE;
  s.palette = 0x227;
  s.blend = blend_mode::ADD;
  s.opacity = 0x80;
  s.scale_y = 0x180;
  s.frame = 0;
  emit(c, s);
}

void update_smoke(Enemy& e) {
  drift(e);
  e.vx += e.ax;
  e.vy += e.ay;
  e.opacity -= 2;
  if (e.opacity <= 0 || !play(e, kSmoke)) e.gone = true;
}

void update_puff(Enemy& e) {
  drift(e);
  e.vy -= FX(0.0625);
  e.opacity -= 2;
  e.scale_x += 8;
  e.scale_y -= 4;
  if (e.opacity <= 0 || !play(e, kPuff)) e.gone = true;
}

}  // namespace

Enemy* arena::partner(EnemyContext& c, const Enemy& e) {
  Enemy* p = kin(c, e, e.kind == EnemyKind::Minotaur ? EnemyKind::Werewolf : EnemyKind::Minotaur);
  return p && !p->defeated ? p : nullptr;
}

void arena::give_sign(EnemyContext& c, const Enemy& e) {
  if (Enemy* p = partner(c, e)) Fighter{*p}.sign(true);
}

bool arena::arriving(Enemy& e, EnemyContext& c, int colours) {
  constexpr int kWhite = ALONE | 0x15F, kFull = 0x80, kRate = 4;
  face_him(e, c);
  switch (e.step_s) {
    case 0:
      e.palette = kWhite;
      e.blend = blend_mode::SUB;
      e.opacity = 0;
      e.hitbox_state = 0;
      e.step_s = 1;
      break;
    case 1:
    case 2:
      e.opacity += kRate;
      if (e.opacity < kFull) break;
      if (e.step_s == 1) {
        e.palette = colours;
        e.blend = blend_mode::NONE;
        e.opacity = 0;
      } else {
        e.opacity = -1;
        raise(c, LairFight::ARRIVED);
      }
      ++e.step_s;
      break;
    default:
      if (!on(c, LairFight::FIGHT)) break;
      e.hitbox_state = 3;
      return false;
  }
  return true;
}

bool arena::stands(Enemy& e, EnemyContext& c, int walk_step) {
  Fighter f{e};
  if (!e.step_s) {
    e.step_s = 1;
    if (!f.patience()) f.patience() = 0x20;
    f.ready(false);
  }
  face_him(e, c);
  if (f.patience() > 0) --f.patience();
  const bool idle = f.patience() == 0;
  if (f.distance()) {
    f.ready(false);
    go(e, walk_step);
    return true;
  }
  if (const int order = f.order()) {
    f.order() = 0;
    f.ready(false);
    go(e, order);
    return true;
  }
  f.ready(idle);
  return false;
}

bool arena::walks(Enemy& e, EnemyContext& c, fx speed, const uint8_t* anim, const int16_t* walls) {
  constexpr int kFirst = 0x70, kLast = 0x190;
  Fighter f{e};
  if (!e.step_s) {
    e.step_s = 1;
    e.sub = px(e) > c.player_x ? std::min(c.player_x + f.distance(), kLast) : std::max(c.player_x - f.distance(), kFirst);
    f.distance() = 0;
    e.vx = e.sub > px(e) ? speed : -speed;
    e.vy = 0;
  }
  face_him(e, c);
  play(e, anim);
  enemy_walk(e, c, walls);
  return e.vx > 0 ? px(e) > e.sub : px(e) < e.sub;
}

void arena::wear_box(Enemy& e, int picture, const int8_t* boxes, const uint8_t* index, size_t pictures) {
  if (picture < 0 || size_t(picture) >= pictures) return;
  const int8_t* b = boxes + index[picture] * 4;
  e.off_back = b[0];
  e.off_y = b[1];
  e.half_w = b[2];
  e.half_h = b[3];
}

void arena::keep_inside(Enemy& e, int half) {
  if (e.vx > 0 && px(e) + half > RIGHT_END) e.x = fx_from_int(RIGHT_END - half);
  if (e.vx < 0 && px(e) - half < LEFT_END) e.x = fx_from_int(LEFT_END + half);
}

const uint8_t* arena::puff_pictures() { return kPuff; }

Enemy arena::puff(const Enemy& from, int dx, int dy, int params) {
  Enemy n = shade(from, EnemyKind::MinotaurPuff, params);
  n.x += fx_from_int(dx);
  n.y += fx_from_int(dy);
  n.z = from.z + 1;
  n.vy = -FX(3);
  n.anim_set = PUFF_SET;
  n.palette = PUFF_COLOURS;
  n.blend = blend_mode::ADD;
  n.opacity = 0x80 - params * 2;
  n.scale_x = 0xA0;
  n.scale_y = 0x180;
  n.frame = 0;
  n.pose = n.pose_timer = 0;
  return n;
}

void update_arena_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::ArenaMaster: return update_master(e, c);
    case EnemyKind::ArenaPortal: return update_portal(e, c);
    case EnemyKind::ArenaSmoke: return update_smoke(e);
    case EnemyKind::Minotaur: return update_minotaur(e, c);
    case EnemyKind::MinotaurAxe: return update_minotaur_axe(e, c);
    case EnemyKind::MinotaurBreath: return update_minotaur_breath(e, c);
    case EnemyKind::MinotaurPuff: return update_puff(e);
    case EnemyKind::Werewolf: return update_werewolf(e, c);
    case EnemyKind::WerewolfReach: return update_werewolf_reach(e, c);
    default: return update_werewolf_wave(e, c);
  }
}

}  // namespace rq
