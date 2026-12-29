// What still moves while the stopwatch holds time (stopped_time.h).
#include "requiem/stopped_time.h"

#include <algorithm>

namespace rq {
namespace {

// The original's flags for it, as an enemy's table entry on the disc has them.
constexpr uint32_t NEVER_HELD = 0x2000;  // the stopwatch doesn't touch it
constexpr uint32_t SLOWED = 0x200;       // it goes on at a quarter of its pace

bool has_flag(const Enemy& e, uint32_t flag) {
  // (Its entry has both, but the original takes them off a Spittle Bone.)
  return (e.flags & flag) && e.kind != EnemyKind::Spittlebone;
}

// What the original marks by hand as it makes it, whatever its entry says.
bool marked(const Enemy& e) {
  switch (e.kind) {
    case EnemyKind::Mudman:
    case EnemyKind::Richter:
    case EnemyKind::GremlinGlow:
    case EnemyKind::SalemWitchFx:
    case EnemyKind::CloakedKnightCloak:
    case EnemyKind::EctoplasmWisp:
    case EnemyKind::LossothFire:
    case EnemyKind::WerewolfShadow:
    case EnemyKind::TwinTrail:
      return true;
    case EnemyKind::SkeletonApe:
      return e.params == 2;  // the one a button calls
    default:
      return false;
  }
}

// Bosses alone in their rooms with what belongs to the fight: the fight's own
// state tells the rest of it that they fell, not always a shared tag.
bool rules_the_room(EnemyKind k) {
  switch (k) {
    case EnemyKind::LesserDemon: case EnemyKind::Karasuman: case EnemyKind::Hippogryph: case EnemyKind::Scylla:
    case EnemyKind::Succubus: case EnemyKind::Cerberus: case EnemyKind::Granfaloon: case EnemyKind::Olrox:
    case EnemyKind::OlroxDemon: case EnemyKind::Doppelganger:
      return true;
    default:
      return false;
  }
}

bool belongs_to(const Enemy& part, const Enemy& owner) {
  if (lives_by_itself(part.kind) || part.is_drop()) return false;
  if (owner.tag && part.tag == owner.tag) return true;
  if (owner.object >= 0 && part.object == owner.object) return true;
  if (part.kind == EnemyKind::DhuronBolt) return owner.kind == EnemyKind::Dhuron && part.anchor == owner.object;
  if (part.kind == EnemyKind::TwinWeapon) return owner.kind == EnemyKind::TwinGround;
  if (part.kind == EnemyKind::PhantomSkullTrail) return owner.kind == EnemyKind::PhantomSkull;
  return false;
}

}  // namespace

bool lives_by_itself(EnemyKind k) {
  switch (k) {
    case EnemyKind::Dummy: case EnemyKind::Walker: case EnemyKind::Zombie: case EnemyKind::Bat: case EnemyKind::Warg:
    case EnemyKind::BoneScimitar: case EnemyKind::Merman: case EnemyKind::Merman2: case EnemyKind::Skeleton:
    case EnemyKind::BloodSkeleton: case EnemyKind::BloodyZombie: case EnemyKind::AxeKnight: case EnemyKind::Spittlebone:
    case EnemyKind::GlobeTable: case EnemyKind::Container: case EnemyKind::Ornament: case EnemyKind::Cloche:
    case EnemyKind::TwinGround: case EnemyKind::TwinFlyer: case EnemyKind::Owl: case EnemyKind::OwlKnight:
    case EnemyKind::Gurkha: case EnemyKind::Hammer: case EnemyKind::Blade: case EnemyKind::Slinger: case EnemyKind::Skelerang:
    case EnemyKind::Ghost: case EnemyKind::FleaMan: case EnemyKind::OuijaTable: case EnemyKind::Marionette:
    case EnemyKind::Ctulhu: case EnemyKind::Diplocephalus: case EnemyKind::PlateLord:
    case EnemyKind::SluiceWraith: case EnemyKind::GargoyleSpout: case EnemyKind::SiltLeech:
    case EnemyKind::MedusaHead: case EnemyKind::SpearGuard: case EnemyKind::BoneArcher: case EnemyKind::BoneMusket:
    case EnemyKind::AxeKnightBlue: case EnemyKind::SkeletonApe: case EnemyKind::SwordLord: case EnemyKind::ArmorLord:
    case EnemyKind::Doppelganger: case EnemyKind::FleaArmor: case EnemyKind::Dhuron: case EnemyKind::Spellbook:
    case EnemyKind::MagicTome: case EnemyKind::Ectoplasm: case EnemyKind::LesserDemon: case EnemyKind::Mudman:
    case EnemyKind::PhantomSkull: case EnemyKind::FlailGuard: case EnemyKind::Harpy: case EnemyKind::SkullLord:
    case EnemyKind::CloakedKnight: case EnemyKind::Karasuman: case EnemyKind::Toad: case EnemyKind::Frog:
    case EnemyKind::KillerFish: case EnemyKind::Fishhead: case EnemyKind::FrozenShade: case EnemyKind::Scylla:
    case EnemyKind::Wyrm: case EnemyKind::Succubus: case EnemyKind::BoneHalberd: case EnemyKind::CornerGuard:
    case EnemyKind::BonePillar: case EnemyKind::WingedGuard: case EnemyKind::BlackCrow: case EnemyKind::BlueRaven:
    case EnemyKind::HuntingGirl: case EnemyKind::SpectralSword: case EnemyKind::ConfessionalGhost: case EnemyKind::Hippogryph:
    case EnemyKind::FleaRider: case EnemyKind::Richter: case EnemyKind::Gremlin: case EnemyKind::SalemWitch:
    case EnemyKind::VenusFlower: case EnemyKind::Slime: case EnemyKind::LargeSlime: case EnemyKind::Wereskeleton:
    case EnemyKind::GraveKeeper: case EnemyKind::BoneArk: case EnemyKind::Lossoth: case EnemyKind::DiscusLord:
    case EnemyKind::HellfireBeast: case EnemyKind::Cerberus: case EnemyKind::Granfaloon: case EnemyKind::GranfaloonZombie:
    case EnemyKind::ValhallaKnight: case EnemyKind::BladeSoldier: case EnemyKind::BladeMaster: case EnemyKind::Paranthropus:
    case EnemyKind::Armory: case EnemyKind::Olrox: case EnemyKind::OlroxDemon: case EnemyKind::Minotaur: case EnemyKind::Werewolf:
      return true;
    default:
      return false;
  }
}

void StoppedTime::look(std::vector<Enemy>& all, uint32_t clock) {
  beat_ = clock % 4 == 0;
  movers_.clear();
  for (size_t i = 0; i < all.size(); ++i) {
    const Enemy& owner = all[i];
    // (Any part of a stone rose tells of the rose; a thornweed and what grew on it fall together.)
    const bool whole = lives_by_itself(owner.kind) || owner.kind == EnemyKind::StoneRose || owner.kind == EnemyKind::Thornweed ||
                       owner.kind == EnemyKind::Corpseweed;
    if (owner.gone || !whole) continue;
    if (!owner.defeated) {
      if (moves_alive(owner)) movers_.push_back(i);
      continue;
    }
    for (Enemy& part : all)
      if (&part != &owner && !part.gone &&
          (belongs_to(part, owner) || (rules_the_room(owner.kind) && !lives_by_itself(part.kind))))
        part.loose = true;
  }
}

bool StoppedTime::moves_alive(const Enemy& e) const {
  return marked(e) || has_flag(e, NEVER_HELD) || (beat_ && has_flag(e, SLOWED));
}

bool StoppedTime::moves(const Enemy& e, const std::vector<Enemy>& all) const {
  // What has just been made still gets its picture, dead or alive.
  if (e.defeated || e.loose || e.age == 0 || e.is_drop() || e.is_effect() || e.kind == EnemyKind::BossPrize) return true;
  if (moves_alive(e)) return true;
  return std::any_of(movers_.begin(), movers_.end(), [&](size_t i) { return belongs_to(e, all[i]); });
}

void StoppedTime::made_by(const Enemy& maker, std::vector<Enemy>& made, size_t from) {
  if (!maker.defeated && !maker.loose) return;
  for (size_t i = from; i < made.size(); ++i)
    if (!lives_by_itself(made[i].kind)) made[i].loose = true;
}

}  // namespace rq
