#include "requiem/shield.h"

#include <algorithm>

#include "requiem/player.h"
#include "requiem/status.h"

namespace rq {

BlockShare block_share(const Rect& attack, const Rect& shield, const Rect& body) {
  auto area = [](const Rect& a, const Rect& b) {
    if (!overlaps(a, b)) return 0;
    const int w = std::min(a.right(), b.right()) - std::max(a.x, b.x);
    const int h = std::min(a.bottom(), b.bottom()) - std::max(a.y, b.y);
    return w * h;
  };
  return BlockShare{area(attack, shield), area(attack, body)};
}

bool breaks_on_shield(EnemyKind k) {
  using K = EnemyKind;
  switch (k) {
    // The entrance, the laboratory, the gallery.
    case K::Fireball: case K::WaterBlast: case K::SkeletonBone: case K::KnightAxe: case K::Spit:
    case K::TwinGroundShot: case K::TwinFlyerShot: case K::TwinFlyerBigShot: case K::SlingerRib: case K::SkelerangRang:
    case K::OuijaPiece: case K::RoseSeed: case K::RoseSpore: case K::CtulhuFireball: case K::CtulhuShockwave:
    case K::DiploFireball: case K::WraithHook: case K::SpoutJet:
    // The Outer Wall, the library, the Clock Tower.
    case K::ThrownSpear: case K::BoneArcherArrow: case K::MusketShot: case K::ApeBarrel: case K::ArmorLordFlame:
    case K::DopKnife: case K::BookSpell: case K::CorpseweedSpit: case K::DemonSpit: case K::DemonBlast:
    case K::HarpyDagger: case K::HarpyFlame: case K::KaraFeatherShot: case K::KaraOrb: case K::KaraRaven:
    // The caverns, the chapel, the keep.
    case K::FishheadFireball: case K::FishheadBubble: case K::FishheadFlame: case K::FrozenShadeCrystal:
    case K::FrozenShadeIcicle: case K::FrozenShadeIcicleTip: case K::ScyllaBlade: case K::ScyllaSkull: case K::ScyllaOrb:
    case K::ScyllaRock: case K::SuccubusPetal: case K::SuccubusBall: case K::BonePillarFire: case K::HipFire:
    case K::HipEgg: case K::RicArm:
    // The mine, the catacombs.
    case K::GremlinFire: case K::SalemWitchCurse: case K::SalemWitchBolt: case K::VenusDart: case K::WereskeletonBone:
    case K::BoneArkShot: case K::LossothFireball: case K::LossothFire: case K::HellfireBolt: case K::HellfirePillar:
    case K::CerberusFire: case K::GranfaloonLaser: case K::GranfaloonDart:
    // The Colosseum, Olrox's Quarters.
    case K::BladeMasterFire: case K::ParanthropusBone: case K::OlroxSkull: case K::OlroxBolt: case K::OlroxFire:
    case K::MinotaurBreath: case K::WerewolfWave:
      return true;
    default:
      return false;
  }
}

int shield_hold_index(const Player& p) {
  // The original picks by Alucard's animation number: his walk's poses (7-13),
  // settling after a walk or run (14, 15), turning in the air (24, 25) and
  // the moving jump (26) have their own; anything else holds it plainly.
  switch (int(p.anim.anim)) {
    case 9: case 10: case 11: return 9;
    case 7: return 8;
    case 8: return 7;
    case 12: return 6;
    case 13: return 5;
    case 24: case 25: return 4;
    case 14: case 15: return 3;
    case 26: return 2;
    default: return p.state == PlayerState::Crouch ? 1 : 0;
  }
}

void ShieldState::play(int index, const WeaponData::Weapon& w) {
  anim = index;
  step = 0;
  done = false;
  timer = index < int(w.anims.size()) && !w.anims[size_t(index)].steps.empty()
              ? w.anims[size_t(index)].steps[0].duration : 1;
}

// One frame of the shield's animation: the step's timer runs down, then the
// next step; at the end a holding animation stays on its last, others loop.
void ShieldState::tick(const WeaponData::Weapon& w) {
  if (anim >= int(w.anims.size()) || w.anims[size_t(anim)].steps.empty()) { done = true; return; }
  const auto& a = w.anims[size_t(anim)];
  if (done || --timer > 0) return;
  if (++step >= int(a.steps.size())) {
    if (a.hold) { step = int(a.steps.size()) - 1; done = true; return; }
    step = 0;
  }
  timer = a.steps[size_t(step)].duration;
}

void ShieldState::stop(bool broken) {
  if (up() && (item == item::IRON_SHIELD || item == item::HERALD_SHIELD))
    stopped = broken ? Stopped::Broken : Stopped::Turned;
}

void ShieldState::knock_away(const Player& p) {
  if (phase == Phase::Off || phase == Phase::Flying) return;
  phase = Phase::Flying;
  launching = true;
  x = p.x;
  y = p.y;
  facing_left = p.facing_left;
  angle = 0;
  life = shield_tuning::FLY_FRAMES;
}

void ShieldState::update(const Player& p, const WeaponData& data) {
  if (phase == Phase::Flying) {
    using namespace shield_tuning;
    if (launching) {
      // Off his speed (doubled in the air, as the original reads it), up.
      launching = false;
      vx = p.contact.ground ? p.vx : p.vx * 2;
      vy = LAUNCH_VY;
    }
    x += vx;
    y += vy;
    vy += GRAVITY;
    angle = (angle + (facing_left ? SPIN : -SPIN)) & 0xFFF;
    box = 0;
    if (--life <= 0) phase = Phase::Off;
    return;
  }
  const WeaponData::Equip* e = p.guarding ? data.equip(p.guard_hand ? p.weapon_item2 : p.weapon_item) : nullptr;
  const WeaponData::Weapon* w = e ? data.weapon(e->weapon) : (weapon >= 0 ? data.weapon(weapon) : nullptr);
  if (!w) { phase = Phase::Off; frame = box = 0; return; }
  facing_left = p.facing_left;
  const bool crouching = p.state == PlayerState::Crouch;
  if (p.guarding) {
    item = p.guard_hand ? p.weapon_item2 : p.weapon_item;
    weapon = e->weapon;
    if (phase == Phase::Off || phase == Phase::Lower || p.guard_started) {
      phase = Phase::Raise;
      stopped = Stopped::Nothing;
      heart_wait = 0;
      crouch = crouching;
      play(10 + (crouch ? 1 : 0), *w);
    } else if (phase == Phase::Raise) {
      tick(*w);
      if (done) { phase = Phase::Hold; play(shield_hold_index(p), *w); }
    } else {
      const int want = shield_hold_index(p);
      if (want != anim) play(want, *w);
      else tick(*w);
    }
  } else if (phase == Phase::Raise || phase == Phase::Hold) {
    phase = Phase::Lower;
    crouch = crouching;
    play(12 + (crouch ? 1 : 0), *w);
  } else if (phase == Phase::Lower) {
    tick(*w);
    if (done) phase = Phase::Off;
  }
  if (phase == Phase::Off || anim >= int(w->anims.size()) || w->anims[size_t(anim)].steps.empty()) {
    frame = box = 0;
    return;
  }
  const WeaponData::Weapon::Step& st = w->anims[size_t(anim)].steps[size_t(step)];
  frame = st.frame;
  box = phase == Phase::Lower ? 0 : st.box;  // only a raised shield guards
}

bool ShieldState::visible() const {
  if (phase == Phase::Off || !frame) return false;
  if (phase != Phase::Flying || life > shield_tuning::BLINK_FRAMES) return true;
  return (life >> 1) & 1;
}

Rect ShieldState::hitbox(const Player& p, const WeaponData& data) const {
  if (!up() || box <= 0) return Rect{};
  const WeaponData::Weapon* w = data.weapon(weapon);
  if (!w || box >= int(w->boxes.size())) return Rect{};
  const WeaponData::Box& b = w->boxes[size_t(box)];
  if (b.w <= 0 || b.h <= 0) return Rect{};
  const int cx = fx_floor(p.x) + (p.facing_left ? -b.x : b.x), cy = fx_floor(p.y) + b.y;
  return Rect{cx - b.w, cy - b.h, b.w * 2, b.h * 2};
}

uint32_t ShieldState::hash() const {
  uint32_t h = 2166136261u;
  auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
  mix(uint32_t(phase)); mix(uint32_t(item)); mix(uint32_t(weapon)); mix(uint32_t(anim)); mix(uint32_t(step));
  mix(uint32_t(timer)); mix(done | crouch << 1 | facing_left << 2 | launching << 3);
  mix(uint32_t(frame)); mix(uint32_t(box)); mix(uint32_t(x)); mix(uint32_t(y)); mix(uint32_t(vx)); mix(uint32_t(vy));
  mix(uint32_t(angle)); mix(uint32_t(life));
  if (stopped != Stopped::Nothing || heart_wait) mix(uint32_t(stopped) | uint32_t(heart_wait) << 8);
  return h;
}

}  // namespace rq
