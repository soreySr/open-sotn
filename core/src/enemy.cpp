#include "requiem/enemy.h"
#include "requiem/boss_prize.h"
#include "requiem/frozen_shade.h"
#include "requiem/hippogryph.h"
#include "requiem/lair_fight.h"
#include "requiem/richter.h"
#include "requiem/karasuman.h"
#include "requiem/succubus.h"
#include "requiem/scylla.h"
#include "requiem/lesser_demon.h"

#include <cmath>
#include <string_view>

#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/game_tables.h"
#include "requiem/doppelganger.h"
#include "requiem/giant_brothers.h"
#include "requiem/sfx_ids.h"
#include "requiem/sound.h"
#include "requiem/json.h"
#include "requiem/room.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"
#include "requiem/twin_boss.h"

namespace rq {

// ---------------------------------------------------------------------------
// Names and definitions

const char* enemy_kind_name(EnemyKind k) {
  switch (k) {
    case EnemyKind::Dummy: return "dummy";
    case EnemyKind::Walker: return "walker";
    case EnemyKind::Zombie: return "zombie";
    case EnemyKind::Bat: return "bat";
    case EnemyKind::Warg: return "warg";
    case EnemyKind::BoneScimitar: return "bone_scimitar";
    case EnemyKind::Merman: return "merman";
    case EnemyKind::Merman2: return "merman2";
    case EnemyKind::Skeleton: return "skeleton";
    case EnemyKind::BloodSkeleton: return "blood_skeleton";
    case EnemyKind::BloodyZombie: return "bloody_zombie";
    case EnemyKind::AxeKnight: return "axe_knight";
    case EnemyKind::Spittlebone: return "spittlebone";
    case EnemyKind::GlobeTable: return "globe_table";
    case EnemyKind::Container: return "container";
    case EnemyKind::Cloche: return "cloche";
    case EnemyKind::TwinGround: return "twin_ground";
    case EnemyKind::TwinFlyer: return "twin_flyer";
    case EnemyKind::TwinWeapon: return "twin_weapon";
    case EnemyKind::TwinGroundShot: return "twin_ground_shot";
    case EnemyKind::TwinFlyerShot: return "twin_flyer_shot";
    case EnemyKind::TwinFlyerBigShot: return "twin_flyer_big_shot";
    case EnemyKind::TwinTrail: return "twin_trail";
    case EnemyKind::ClocheGlass: return "cloche_glass";
    case EnemyKind::ClocheBubble: return "cloche_bubble";
    case EnemyKind::BurningDrop: return "burning_drop";
    case EnemyKind::Ornament: return "ornament";
    case EnemyKind::JarShine: return "jar_shine";
    case EnemyKind::Spit: return "spit";
    case EnemyKind::WallDebris: return "wall_debris";
    case EnemyKind::SpittlePiece: return "spittle_piece";
    case EnemyKind::AcidDrop: return "acid_drop";
    case EnemyKind::KnightAxe: return "knight_axe";
    case EnemyKind::KnightPiece: return "knight_piece";
    case EnemyKind::BloodDrip: return "blood_drip";
    case EnemyKind::BloodSplatter: return "blood_splatter";
    case EnemyKind::BloodSpurt: return "blood_spurt";
    case EnemyKind::SkeletonBone: return "skeleton_bone";
    case EnemyKind::SkeletonPiece: return "skeleton_piece";
    case EnemyKind::Fireball: return "fireball";
    case EnemyKind::WaterBlast: return "water_blast";
    case EnemyKind::FlameSpit: return "flame_spit";
    case EnemyKind::Explosion: return "explosion";
    case EnemyKind::ExplosionVariant: return "explosion_variant";
    case EnemyKind::GreyPuff: return "grey_puff";
    case EnemyKind::IntenseExplosion: return "intense_explosion";
    case EnemyKind::PuffOpaque: return "puff_opaque";
    case EnemyKind::PuffTrans: return "puff_trans";
    case EnemyKind::BonePart: return "bone_part";
    case EnemyKind::JumpBubble: return "jump_bubble";
    case EnemyKind::WaterSplash: return "water_splash";
    case EnemyKind::HighSplash: return "high_splash";
    case EnemyKind::SplashDrop: return "splash_drop";
    case EnemyKind::MermanBurst: return "merman_burst";
    case EnemyKind::DeadMerman: return "dead_merman";
    case EnemyKind::PrizeDrop: return "prize_drop";
    case EnemyKind::EquipDrop: return "equip_drop";
    case EnemyKind::Owl: return "owl";
    case EnemyKind::OwlKnight: return "owl_knight";
    case EnemyKind::OwlKnightSword: return "owl_knight_sword";
    case EnemyKind::Gurkha: return "gurkha";
    case EnemyKind::Hammer: return "hammer";
    case EnemyKind::Blade: return "blade";
    case EnemyKind::GiantPart: return "giant_part";
    case EnemyKind::GiantWeapon: return "giant_weapon";
    case EnemyKind::Slinger: return "slinger";
    case EnemyKind::SlingerRib: return "slinger_rib";
    case EnemyKind::SlingerPiece: return "slinger_piece";
    case EnemyKind::Skelerang: return "skelerang";
    case EnemyKind::SkelerangRang: return "skelerang_boomerang";
    case EnemyKind::SkelerangPiece: return "skelerang_piece";
    case EnemyKind::Ghost: return "ghost";
    case EnemyKind::FleaMan: return "flea_man";
    case EnemyKind::FleaArmor: return "flea_armor";
    case EnemyKind::FleaArmorPiece: return "flea_armor_piece";
    case EnemyKind::Dhuron: return "dhuron";
    case EnemyKind::DhuronPiece: return "dhuron_piece";
    case EnemyKind::DhuronBolt: return "dhuron_bolt";
    case EnemyKind::Spellbook: return "spellbook";
    case EnemyKind::MagicTome: return "magic_tome";
    case EnemyKind::BookSpell: return "book_spell";
    case EnemyKind::BookPage: return "book_page";
    case EnemyKind::Thornweed: return "thornweed";
    case EnemyKind::Corpseweed: return "corpseweed";
    case EnemyKind::CorpseweedSpit: return "corpseweed_spit";
    case EnemyKind::Ectoplasm: return "ectoplasm";
    case EnemyKind::EctoplasmWisp: return "ectoplasm_wisp";
    case EnemyKind::LesserDemon: return "lesser_demon";
    case EnemyKind::DemonSpit: return "demon_spit";
    case EnemyKind::DemonBlast: return "demon_blast";
    case EnemyKind::DemonWall: return "demon_wall";
    case EnemyKind::Mudman: return "mudman";
    case EnemyKind::MudmanPiece: return "mudman_piece";
    case EnemyKind::OuijaTable: return "ouija_table";
    case EnemyKind::OuijaPiece: return "ouija_piece";
    case EnemyKind::Marionette: return "marionette";
    case EnemyKind::MarionettePiece: return "marionette_piece";
    case EnemyKind::StoneRose: return "stone_rose";
    case EnemyKind::RoseSeed: return "rose_seed";
    case EnemyKind::RoseSpore: return "rose_spore";
    case EnemyKind::RoseBurst: return "rose_burst";
    case EnemyKind::Ctulhu: return "ctulhu";
    case EnemyKind::CtulhuFireball: return "ctulhu_fireball";
    case EnemyKind::CtulhuShockwave: return "ctulhu_shockwave";
    case EnemyKind::Diplocephalus: return "diplocephalus";
    case EnemyKind::DiploFoot: return "diplocephalus_foot";
    case EnemyKind::DiploLeg: return "diplocephalus_leg";
    case EnemyKind::DiploTail: return "diplocephalus_tail";
    case EnemyKind::DiploFireball: return "diplocephalus_fireball";
    case EnemyKind::DiploDrool: return "diplocephalus_drool";
    case EnemyKind::PlateLord: return "plate_lord";
    case EnemyKind::PlateLordFoot: return "plate_lord_foot";
    case EnemyKind::PlateLordArm: return "plate_lord_arm";
    case EnemyKind::PlateLordPiece: return "plate_lord_piece";
    case EnemyKind::PlateLordChain: return "plate_lord_chain";
    case EnemyKind::PlateLordBall: return "plate_lord_ball";
    case EnemyKind::SluiceWraith: return "sluice_wraith";
    case EnemyKind::WraithHook: return "wraith_hook";
    case EnemyKind::GargoyleSpout: return "gargoyle_spout";
    case EnemyKind::SpoutJet: return "spout_jet";
    case EnemyKind::SiltLeech: return "silt_leech";
    case EnemyKind::Waterfall: return "waterfall";
    case EnemyKind::WaterSheet: return "water_sheet";
    case EnemyKind::ChannelBits: return "channel_bits";
    case EnemyKind::BossPrize: return "boss_prize";
    case EnemyKind::MedusaHead: return "medusa_head";
    case EnemyKind::SpearGuard: return "spear_guard";
    case EnemyKind::SpearGuardBlock: return "spear_guard_block";
    case EnemyKind::ThrownSpear: return "thrown_spear";
    case EnemyKind::BoneArcher: return "bone_archer";
    case EnemyKind::BoneArcherArrow: return "bone_archer_arrow";
    case EnemyKind::BoneArcherPiece: return "bone_archer_piece";
    case EnemyKind::BoneMusket: return "bone_musket";
    case EnemyKind::MusketShot: return "musket_shot";
    case EnemyKind::AxeKnightBlue: return "axe_knight_blue";
    case EnemyKind::AxeKnightReach: return "axe_knight_reach";
    case EnemyKind::FireFlash: return "fire_flash";
    case EnemyKind::SkeletonApe: return "skeleton_ape";
    case EnemyKind::ApePunch: return "ape_punch";
    case EnemyKind::ApeBarrel: return "ape_barrel";
    case EnemyKind::BarrelPiece: return "barrel_piece";
    case EnemyKind::SwordLord: return "sword_lord";
    case EnemyKind::SwordLordReach: return "sword_lord_reach";
    case EnemyKind::SwordLordPiece: return "sword_lord_piece";
    case EnemyKind::ArmorLord: return "armor_lord";
    case EnemyKind::ArmorLordReach: return "armor_lord_reach";
    case EnemyKind::ArmorLordFlame: return "armor_lord_flame";
    case EnemyKind::ArmorLordBurn: return "armor_lord_burn";
    case EnemyKind::Doppelganger: return "doppelganger";
    case EnemyKind::DopKnife: return "dop_knife";
    case EnemyKind::PhantomSkull: return "phantom_skull";
    case EnemyKind::PhantomSkullTrail: return "phantom_skull_trail";
    case EnemyKind::FlailGuard: return "flail_guard";
    case EnemyKind::FlailGuardFlail: return "flail_guard_flail";
    case EnemyKind::FlailGuardBone: return "flail_guard_bone";
    case EnemyKind::Harpy: return "harpy";
    case EnemyKind::HarpyKick: return "harpy_kick";
    case EnemyKind::HarpyDagger: return "harpy_dagger";
    case EnemyKind::HarpyFlame: return "harpy_flame";
    case EnemyKind::HarpyFeather: return "harpy_feather";
    case EnemyKind::SkullLord: return "skull_lord";
    case EnemyKind::SkullLordOutline: return "skull_lord_outline";
    case EnemyKind::SkullLordEye: return "skull_lord_eye";
    case EnemyKind::SkullLordShard: return "skull_lord_shard";
    case EnemyKind::CloakedKnight: return "cloaked_knight";
    case EnemyKind::CloakedKnightCloak: return "cloaked_knight_cloak";
    case EnemyKind::CloakedKnightSword: return "cloaked_knight_sword";
    case EnemyKind::CloakedKnightAura: return "cloaked_knight_aura";
    case EnemyKind::Karasuman: return "karasuman";
    case EnemyKind::KaraFeatherShot: return "karasuman_feather_shot";
    case EnemyKind::KaraOrb: return "karasuman_orb";
    case EnemyKind::KaraRaven: return "karasuman_raven";
    case EnemyKind::KaraFeather: return "karasuman_feather_piece";
    case EnemyKind::KaraRavenAbsorb: return "karasuman_raven_absorb";
    case EnemyKind::KaraDoor: return "karasuman_door";
    case EnemyKind::SpikePiece: return "spike_piece";
    case EnemyKind::SpikeDust: return "spike_dust";
    case EnemyKind::Toad: return "toad";
    case EnemyKind::ToadTongue: return "toad_tongue";
    case EnemyKind::Frog: return "frog";
    case EnemyKind::KillerFish: return "killer_fish";
    case EnemyKind::KillerFishPuff: return "killer_fish_puff";
    case EnemyKind::FishheadPost: return "fishhead_post";
    case EnemyKind::Fishhead: return "fishhead";
    case EnemyKind::FishheadFireball: return "fishhead_fireball";
    case EnemyKind::FishheadBubble: return "fishhead_bubble";
    case EnemyKind::FishheadFlame: return "fishhead_flame";
    case EnemyKind::FishheadPart: return "fishhead_part";
    case EnemyKind::FrozenShade: return "frozen_shade";
    case EnemyKind::FrozenShadeCrystal: return "frozen_shade_crystal";
    case EnemyKind::FrozenShadeIcicle: return "frozen_shade_icicle";
    case EnemyKind::FrozenShadeIcicleTip: return "frozen_shade_icicle_tip";
    case EnemyKind::Scylla: return "scylla";
    case EnemyKind::ScyllaWolf: return "scylla_wolf";
    case EnemyKind::ScyllaTentacle: return "scylla_tentacle";
    case EnemyKind::ScyllaBlade: return "scylla_blade";
    case EnemyKind::ScyllaJet: return "scylla_jet";
    case EnemyKind::ScyllaSkull: return "scylla_skull";
    case EnemyKind::ScyllaOrb: return "scylla_orb";
    case EnemyKind::ScyllaRock: return "scylla_rock";
    case EnemyKind::ScyllaDroplet: return "scylla_droplet";
    case EnemyKind::ScyllaFlame: return "scylla_flame";
    case EnemyKind::Wyrm: return "scylla_wyrm";
    case EnemyKind::WyrmJoint: return "scylla_wyrm_joint";
    case EnemyKind::WyrmHead: return "scylla_wyrm_head";
    case EnemyKind::ScyllaGate: return "scylla_gate";
    case EnemyKind::ScyllaDebris: return "scylla_debris";
    case EnemyKind::Succubus: return "succubus";
    case EnemyKind::SuccubusPetal: return "succubus_petal";
    case EnemyKind::SuccubusWings: return "succubus_wings";
    case EnemyKind::SuccubusClone: return "succubus_clone";
    case EnemyKind::SuccubusBall: return "succubus_ball";
    case EnemyKind::SuccubusSpike: return "succubus_spike";
    case EnemyKind::SuccubusSpikeTip: return "succubus_spike_tip";
    case EnemyKind::SuccubusBite: return "succubus_bite";
    case EnemyKind::BoneHalberd: return "bone_halberd";
    case EnemyKind::BoneHalberdAttack: return "bone_halberd_attack";
    case EnemyKind::ChapelPiece: return "chapel_piece";
    case EnemyKind::ChapelPart: return "chapel_part";
    case EnemyKind::CornerGuard: return "corner_guard";
    case EnemyKind::CornerGuardAttack: return "corner_guard_attack";
    case EnemyKind::BonePillar: return "bone_pillar_skull";
    case EnemyKind::BonePillarBall: return "bone_pillar_ball";
    case EnemyKind::BonePillarFire: return "bone_pillar_fire";
    case EnemyKind::BonePillarPart: return "bone_pillar_part";
    case EnemyKind::WingedGuard: return "winged_guard";
    case EnemyKind::WingedGuardPart: return "winged_guard_part";
    case EnemyKind::BlackCrow: return "black_crow";
    case EnemyKind::BlueRaven: return "blue_crow";
    case EnemyKind::HuntingGirl: return "hunting_girl";
    case EnemyKind::HuntingGirlBlade: return "hunting_girl_blade";
    case EnemyKind::SpectralSword: return "spectral_sword";
    case EnemyKind::SpectralWeapon: return "spectral_sword_weapon";
    case EnemyKind::SpectralAura: return "spectral_sword_aura";
    case EnemyKind::ConfessionalGhost: return "confessional_ghost";
    case EnemyKind::ConfessionalBlade: return "confessional_blade";
    case EnemyKind::ConfessionalChip: return "confessional_chip";
    case EnemyKind::Hippogryph: return "hippogryph";
    case EnemyKind::HipPart: return "hippogryph_part";
    case EnemyKind::HipFire: return "hippogryph_fire";
    case EnemyKind::HipSpark: return "hippogryph_spark";
    case EnemyKind::HipEgg: return "hippogryph_egg";
    case EnemyKind::HipFeather: return "hippogryph_feather";
    case EnemyKind::HipGate: return "hippogryph_gate";
    case EnemyKind::FleaRider: return "flea_rider";
    case EnemyKind::FleaRiderPiece: return "flea_rider_piece";
    case EnemyKind::Gremlin: return "gremlin";
    case EnemyKind::GremlinGlow: return "gremlin_glow";
    case EnemyKind::GremlinFire: return "gremlin_fire";
    case EnemyKind::SalemWitch: return "salem_witch";
    case EnemyKind::SalemWitchFx: return "salem_witch_fx";
    case EnemyKind::SalemWitchCurse: return "salem_witch_curse";
    case EnemyKind::SalemWitchBolt: return "salem_witch_bolt";
    case EnemyKind::VenusWeed: return "venus_weed";
    case EnemyKind::VenusFlower: return "venus_weed_flower";
    case EnemyKind::VenusTendril: return "venus_weed_tendril";
    case EnemyKind::VenusDart: return "venus_weed_dart";
    case EnemyKind::VenusFlash: return "venus_weed_flash";
    case EnemyKind::FireBurst: return "fire_burst";
    case EnemyKind::Slime: return "slime";
    case EnemyKind::LargeSlime: return "large_slime";
    case EnemyKind::SlimeEnd: return "slime_end";
    case EnemyKind::Wereskeleton: return "wereskeleton";
    case EnemyKind::WereskeletonBone: return "wereskeleton_bone";
    case EnemyKind::WereskeletonWhip: return "wereskeleton_whip";
    case EnemyKind::WereskeletonPiece: return "wereskeleton_piece";
    case EnemyKind::GraveKeeper: return "grave_keeper";
    case EnemyKind::GraveKeeperBlow: return "grave_keeper_blow";
    case EnemyKind::BoneArk: return "bone_ark";
    case EnemyKind::BoneArkBearer: return "bone_ark_skeleton";
    case EnemyKind::BoneArkSkull: return "bone_ark_skull";
    case EnemyKind::BoneArkShot: return "bone_ark_shot";
    case EnemyKind::BoneArkPiece: return "bone_ark_piece";
    case EnemyKind::Lossoth: return "lossoth";
    case EnemyKind::LossothLantern: return "lossoth_lantern";
    case EnemyKind::LossothFireball: return "lossoth_fire";
    case EnemyKind::LossothFire: return "lossoth_floor_fire";
    case EnemyKind::LossothEmber: return "lossoth_ember";
    case EnemyKind::DiscusLord: return "discus_lord";
    case EnemyKind::Discus: return "discus";
    case EnemyKind::DiscusTrail: return "discus_trail";
    case EnemyKind::DiscusPiece: return "discus_piece";
    case EnemyKind::HellfireBeast: return "hellfire_beast";
    case EnemyKind::HellfirePunch: return "hellfire_beast_punch";
    case EnemyKind::HellfireBolt: return "hellfire_beast_bolt";
    case EnemyKind::HellfirePillar: return "hellfire_beast_pillar";
    case EnemyKind::HellfirePiece: return "hellfire_beast_piece";
    case EnemyKind::HellfireLight: return "hellfire_beast_light";
    case EnemyKind::Cerberus: return "cerberus";
    case EnemyKind::CerberusFire: return "cerberus_fire";
    case EnemyKind::CerberusBeam: return "cerberus_beam";
    case EnemyKind::CerberusBlaze: return "cerberus_blaze";
    case EnemyKind::CerberusPuff: return "cerberus_puff";
    case EnemyKind::LairGate: return "lair_gate";
    case EnemyKind::Granfaloon: return "granfaloon";
    case EnemyKind::GranfaloonShell: return "granfaloon_shell";
    case EnemyKind::GranfaloonBack: return "granfaloon_back";
    case EnemyKind::GranfaloonPiece: return "granfaloon_piece";
    case EnemyKind::GranfaloonDebris: return "granfaloon_debris";
    case EnemyKind::GranfaloonTentacle: return "granfaloon_tentacle";
    case EnemyKind::GranfaloonHead: return "granfaloon_head";
    case EnemyKind::GranfaloonBeam: return "granfaloon_beam";
    case EnemyKind::GranfaloonGlow: return "granfaloon_glow";
    case EnemyKind::GranfaloonMuzzle: return "granfaloon_muzzle";
    case EnemyKind::GranfaloonDart: return "granfaloon_dart";
    case EnemyKind::GranfaloonLaser: return "granfaloon_laser";
    case EnemyKind::GranfaloonZombie: return "granfaloon_zombie";
    case EnemyKind::GranfaloonFaller: return "granfaloon_faller";
    case EnemyKind::GranfaloonFlame: return "granfaloon_flame";
    case EnemyKind::CryptGate: return "crypt_gate";
    case EnemyKind::CryptDust: return "crypt_dust";
    case EnemyKind::ValhallaKnight: return "valhalla_knight";
    case EnemyKind::ValhallaPart: return "valhalla_knight_part";
    case EnemyKind::ValhallaPiece: return "valhalla_knight_piece";
    case EnemyKind::BladeSoldier: return "blade_soldier";
    case EnemyKind::BladeSoldierBlade: return "blade_soldier_blade";
    case EnemyKind::BladeMaster: return "blade_master";
    case EnemyKind::BladeMasterBlade: return "blade_master_blade";
    case EnemyKind::BladeMasterPiece: return "blade_master_piece";
    case EnemyKind::BladeMasterFire: return "blade_master_fire";
    case EnemyKind::Paranthropus: return "paranthropus";
    case EnemyKind::ParanthropusClub: return "paranthropus_club";
    case EnemyKind::ParanthropusBone: return "paranthropus_bone";
    case EnemyKind::ParanthropusSkull: return "paranthropus_skull";
    case EnemyKind::Armory: return "haunted_armory";
    case EnemyKind::ArmoryWeapon: return "poltergeist";
    case EnemyKind::ArmoryAura: return "haunted_armory_aura";
    case EnemyKind::Olrox: return "olrox";
    case EnemyKind::OlroxBat: return "olrox_bat";
    case EnemyKind::OlroxRift: return "olrox_rift";
    case EnemyKind::OlroxSkull: return "olrox_skull";
    case EnemyKind::OlroxBolt: return "olrox_bolt";
    case EnemyKind::OlroxPillar: return "olrox_pillar";
    case EnemyKind::OlroxShadow: return "olrox_shadow";
    case EnemyKind::OlroxBurst: return "olrox_burst";
    case EnemyKind::OlroxFurniture: return "olrox_furniture";
    case EnemyKind::OlroxGate: return "olrox_gate";
    case EnemyKind::OlroxMorph: return "olrox_morph";
    case EnemyKind::OlroxDemon: return "olrox_demon";
    case EnemyKind::OlroxDemonPart: return "olrox_demon_part";
    case EnemyKind::OlroxHand: return "olrox_hand";
    case EnemyKind::OlroxBeam: return "olrox_beam";
    case EnemyKind::OlroxFire: return "olrox_fire";
    case EnemyKind::OlroxDrool: return "olrox_drool";
    case EnemyKind::ArenaMaster: return "arena_master";
    case EnemyKind::ArenaPortal: return "arena_portal";
    case EnemyKind::ArenaSmoke: return "arena_smoke";
    case EnemyKind::Minotaur: return "minotaur";
    case EnemyKind::MinotaurAxe: return "minotaur_axe";
    case EnemyKind::MinotaurBreath: return "minotaur_breath";
    case EnemyKind::MinotaurPuff: return "minotaur_puff";
    case EnemyKind::Werewolf: return "werewolf";
    case EnemyKind::WerewolfReach: return "werewolf_reach";
    case EnemyKind::WerewolfWave: return "werewolf_wave";
    case EnemyKind::WerewolfShadow: return "werewolf_shadow";
    case EnemyKind::WerewolfBlast: return "werewolf_blast";
    case EnemyKind::WerewolfPyre: return "werewolf_pyre";
    case EnemyKind::WerewolfFlame: return "werewolf_flame";
    case EnemyKind::Richter: return "richter";
    case EnemyKind::RicArm: return "richter_arm";
    case EnemyKind::RicFx: return "richter_fx";
    case EnemyKind::ShaftOrb: return "shaft_orb";
  }
  return "?";
}

bool enemy_kind_from_name(const std::string& name, EnemyKind& out) {
  static constexpr EnemyKind kBehaviours[] = {EnemyKind::Dummy, EnemyKind::Walker, EnemyKind::Zombie,
                                              EnemyKind::Bat, EnemyKind::Warg, EnemyKind::BoneScimitar,
                                              EnemyKind::Merman, EnemyKind::Merman2, EnemyKind::Skeleton,
                                              EnemyKind::BloodSkeleton, EnemyKind::BloodyZombie,
                                              EnemyKind::AxeKnight, EnemyKind::Spittlebone, EnemyKind::GlobeTable,
                                              EnemyKind::Container, EnemyKind::Ornament, EnemyKind::Cloche,
                                              EnemyKind::TwinGround, EnemyKind::TwinFlyer, EnemyKind::Owl,
                                              EnemyKind::OwlKnight, EnemyKind::Gurkha, EnemyKind::Hammer,
                                              EnemyKind::Blade, EnemyKind::Slinger,
                                              EnemyKind::Skelerang, EnemyKind::Ghost, EnemyKind::FleaMan, EnemyKind::FleaArmor, EnemyKind::Dhuron,
                                              EnemyKind::Spellbook, EnemyKind::MagicTome,
                                              EnemyKind::Thornweed, EnemyKind::Corpseweed, EnemyKind::Ectoplasm,
                                              EnemyKind::LesserDemon, EnemyKind::Mudman,
                                              EnemyKind::OuijaTable, EnemyKind::Marionette, EnemyKind::StoneRose,
                                              EnemyKind::Ctulhu, EnemyKind::Diplocephalus,
                                              EnemyKind::PlateLord, EnemyKind::SluiceWraith,
                                              EnemyKind::GargoyleSpout, EnemyKind::SiltLeech,
                                              EnemyKind::Waterfall, EnemyKind::WaterSheet, EnemyKind::MedusaHead,
                                              EnemyKind::SpearGuard, EnemyKind::BoneArcher,
                                              EnemyKind::BoneMusket, EnemyKind::AxeKnightBlue,
                                              EnemyKind::SkeletonApe, EnemyKind::SwordLord,
                                              EnemyKind::ArmorLord, EnemyKind::Doppelganger,
                                              EnemyKind::PhantomSkull, EnemyKind::FlailGuard, EnemyKind::FlailGuardFlail,
                                              EnemyKind::Harpy, EnemyKind::HarpyKick, EnemyKind::HarpyDagger, EnemyKind::HarpyFlame,
                                              EnemyKind::SkullLord, EnemyKind::CloakedKnight, EnemyKind::CloakedKnightSword,
                                              EnemyKind::Karasuman, EnemyKind::KaraFeatherShot, EnemyKind::KaraOrb,
                                              EnemyKind::KaraRaven, EnemyKind::Toad, EnemyKind::Frog, EnemyKind::KillerFish,
                                              EnemyKind::FishheadPost, EnemyKind::Fishhead, EnemyKind::FishheadFireball,
                                              EnemyKind::FishheadFlame, EnemyKind::FrozenShade,
                                              EnemyKind::FrozenShadeCrystal, EnemyKind::FrozenShadeIcicle,
                                              EnemyKind::Scylla, EnemyKind::ScyllaWolf, EnemyKind::ScyllaBlade,
                                              EnemyKind::ScyllaSkull, EnemyKind::ScyllaOrb, EnemyKind::ScyllaRock,
                                              EnemyKind::Wyrm,
                                              EnemyKind::Succubus, EnemyKind::SuccubusPetal, EnemyKind::SuccubusClone,
                                              EnemyKind::SuccubusBall, EnemyKind::SuccubusSpikeTip, EnemyKind::SuccubusBite,
                                              EnemyKind::BoneHalberd, EnemyKind::BoneHalberdAttack,
                                              EnemyKind::CornerGuard, EnemyKind::CornerGuardAttack,
                                              EnemyKind::BonePillar, EnemyKind::BonePillarBall,
                                              EnemyKind::BonePillarFire, EnemyKind::WingedGuard,
                                              EnemyKind::BlackCrow, EnemyKind::BlueRaven,
                                              EnemyKind::HuntingGirl, EnemyKind::SpectralSword,
                                              EnemyKind::SpectralWeapon, EnemyKind::ConfessionalBlade,
                                              EnemyKind::Hippogryph, EnemyKind::HipEgg, EnemyKind::HipFire,
                                              EnemyKind::FleaRider,
                                              EnemyKind::Richter, EnemyKind::RicArm, EnemyKind::ShaftOrb,
                                              EnemyKind::Gremlin, EnemyKind::GremlinFire, EnemyKind::SalemWitch,
                                              EnemyKind::SalemWitchCurse, EnemyKind::SalemWitchBolt, EnemyKind::VenusWeed,
                                              EnemyKind::VenusFlower, EnemyKind::VenusTendril, EnemyKind::VenusDart,
                                              EnemyKind::Slime, EnemyKind::LargeSlime, EnemyKind::Wereskeleton,
                                              EnemyKind::WereskeletonBone, EnemyKind::GraveKeeper, EnemyKind::GraveKeeperBlow,
                                              EnemyKind::BoneArk, EnemyKind::BoneArkBearer, EnemyKind::BoneArkShot,
                                              EnemyKind::Lossoth, EnemyKind::LossothFireball, EnemyKind::DiscusLord, EnemyKind::Discus,
                                              EnemyKind::HellfireBeast, EnemyKind::HellfirePunch, EnemyKind::HellfireBolt,
                                              EnemyKind::HellfirePillar,
                                              EnemyKind::Cerberus, EnemyKind::CerberusFire, EnemyKind::CerberusBeam,
                                              EnemyKind::Granfaloon, EnemyKind::GranfaloonShell, EnemyKind::GranfaloonLaser,
                                              EnemyKind::GranfaloonZombie, EnemyKind::ValhallaKnight, EnemyKind::ValhallaPart,
                                              EnemyKind::BladeSoldier, EnemyKind::BladeSoldierBlade, EnemyKind::BladeMaster,
                                              EnemyKind::BladeMasterBlade, EnemyKind::Paranthropus, EnemyKind::ParanthropusClub,
                                              EnemyKind::ParanthropusBone, EnemyKind::Armory, EnemyKind::ArmoryWeapon,
                                              EnemyKind::Olrox, EnemyKind::OlroxBat, EnemyKind::OlroxSkull,
                                              EnemyKind::OlroxBolt, EnemyKind::OlroxPillar, EnemyKind::OlroxDemon,
                                              EnemyKind::OlroxDemonPart, EnemyKind::OlroxHand, EnemyKind::OlroxBeam,
                                              EnemyKind::OlroxFire,
                                              EnemyKind::Minotaur, EnemyKind::MinotaurAxe, EnemyKind::MinotaurBreath,
                                              EnemyKind::Werewolf, EnemyKind::WerewolfReach, EnemyKind::WerewolfWave,
                                              EnemyKind::WerewolfBlast};
  for (EnemyKind k : kBehaviours)
    if (name == enemy_kind_name(k)) { out = k; return true; }
  return false;
}

// A definition's name as a title, for those that nothing gives one: its words
// apart, each with a capital ("silt_leech": "Silt Leech").
static std::string title_of(std::string name) {
  bool first = true;
  for (char& c : name) {
    if (c == '_') c = ' ';
    else if (first && c >= 'a' && c <= 'z') c = char(c - 32);
    first = c == ' ';
  }
  return name;
}

EnemyDefs builtin_enemy_defs() {
  EnemyDefs d;
  auto add = [&](const char* name, EnemyKind k, int hp, int atk, int w, int h) {
    EnemyDef e;
    e.name = name;
    e.title = title_of(name);
    e.behavior = k;
    e.hp = hp;
    e.attack = atk;
    e.half_w = w;
    e.half_h = h;
    d[name] = e;
  };
  add("dummy", EnemyKind::Dummy, 0, 1, 8, 16);  // hurts (1) on contact; can't be beaten
  d["dummy"].flags = 0;
  add("walker", EnemyKind::Walker, 30, 5, 7, 12);
  // STAND-IN numbers (close to the original's) for when no pack defines them;
  // the vanilla ones come from your disc through the pack.
  add("zombie", EnemyKind::Zombie, 1, 14, 10, 16);
  add("bat", EnemyKind::Bat, 1, 16, 8, 8);
  add("warg", EnemyKind::Warg, 32, 20, 0, 0);
  d["warg"].bite_attack = 28;
  add("bone_scimitar", EnemyKind::BoneScimitar, 18, 5, 8, 18);
  add("merman", EnemyKind::Merman, 10, 13, 5, 17);
  d["merman"].shot_attack = 20;
  add("merman2", EnemyKind::Merman2, 10, 14, 4, 21);
  d["merman2"].shot_attack = 24;
  add("skeleton", EnemyKind::Skeleton, 9, 2, 6, 18);
  add("slinger", EnemyKind::Slinger, 12, 8, 6, 18);
  add("skelerang", EnemyKind::Skelerang, 18, 8, 5, 21);
  add("ghost", EnemyKind::Ghost, 10, 8, 6, 6);
  add("flea_man", EnemyKind::FleaMan, 12, 8, 6, 9);
  add("flea_armor", EnemyKind::FleaArmor, 18, 18, 8, 16);
  add("dhuron", EnemyKind::Dhuron, 32, 20, 7, 21);
  add("spellbook", EnemyKind::Spellbook, 20, 12, 8, 8);
  d["spellbook"].shot_attack = 14;
  add("magic_tome", EnemyKind::MagicTome, 30, 16, 8, 8);
  add("thornweed", EnemyKind::Thornweed, 10, 7, 4, 4);
  add("corpseweed_root", EnemyKind::Thornweed, 10, 7, 4, 4);
  add("corpseweed", EnemyKind::Corpseweed, 34, 15, 5, 8);
  d["corpseweed"].shot_attack = 16;
  add("ectoplasm", EnemyKind::Ectoplasm, 10, 12, 8, 8);
  add("phantom_skull", EnemyKind::PhantomSkull, 15, 12, 8, 8);
  add("flail_guard", EnemyKind::FlailGuard, 40, 15, 6, 20);
  add("flail_guard_flail", EnemyKind::FlailGuardFlail, 0, 20, 6, 6);
  add("harpy", EnemyKind::Harpy, 26, 18, 8, 14);
  add("harpy_kick", EnemyKind::HarpyKick, 0, 18, 0, 0);
  add("harpy_dagger", EnemyKind::HarpyDagger, 1, 15, 3, 3);
  add("harpy_flame", EnemyKind::HarpyFlame, 1, 16, 4, 4);
  add("skull_lord", EnemyKind::SkullLord, 30, 18, 12, 12);
  add("cloaked_knight", EnemyKind::CloakedKnight, 32, 15, 6, 12);
  add("cloaked_knight_sword", EnemyKind::CloakedKnightSword, 0, 18, 4, 4);
  add("karasuman", EnemyKind::Karasuman, 500, 30, 4, 19);
  d["karasuman"].flags = eflag::COUNTS_KILL;
  add("karasuman_feather", EnemyKind::KaraFeatherShot, 1, 20, 4, 4);
  add("karasuman_orb", EnemyKind::KaraOrb, 0, 25, 6, 6);
  add("karasuman_raven", EnemyKind::KaraRaven, 1, 22, 6, 6);
  add("toad", EnemyKind::Toad, 21, 13, 9, 10);
  add("frog", EnemyKind::Frog, 2, 8, 8, 7);
  add("killer_fish", EnemyKind::KillerFish, 32, 20, 20, 8);
  add("fishhead_post", EnemyKind::FishheadPost, 0, 0, 0, 0);
  add("fishhead", EnemyKind::Fishhead, 26, 12, 11, 12);
  add("fishhead_fireball", EnemyKind::FishheadFireball, 1, 15, 4, 4);
  add("fishhead_flame", EnemyKind::FishheadFlame, 0, 18, 20, 16);
  add("frozen_shade", EnemyKind::FrozenShade, 20, 12, 4, 20);
  add("bone_halberd", EnemyKind::BoneHalberd, 30, 12, 6, 22);
  add("bone_halberd_attack", EnemyKind::BoneHalberdAttack, 0, 14, 0, 0);
  add("corner_guard", EnemyKind::CornerGuard, 20, 10, 7, 22);
  add("corner_guard_attack", EnemyKind::CornerGuardAttack, 0, 12, 0, 0);
  add("bone_pillar_skull", EnemyKind::BonePillar, 30, 12, 10, 10);
  add("bone_pillar_ball", EnemyKind::BonePillarBall, 30, 12, 13, 13);
  add("bone_pillar_fire", EnemyKind::BonePillarFire, 0, 15, 0, 0);
  add("winged_guard", EnemyKind::WingedGuard, 15, 10, 8, 14);
  add("black_crow", EnemyKind::BlackCrow, 10, 8, 8, 8);
  add("blue_crow", EnemyKind::BlueRaven, 10, 8, 8, 8);
  add("hunting_girl", EnemyKind::HuntingGirl, 20, 10, 10, 10);
  add("spectral_sword", EnemyKind::SpectralSword, 60, 12, 8, 16);
  add("spectral_sword_weapon", EnemyKind::SpectralWeapon, 10, 10, 6, 6);
  add("confessional_blade", EnemyKind::ConfessionalBlade, 0, 10, 16, 4);
  add("hippogryph", EnemyKind::Hippogryph, 800, 20, 20, 8);
  d["hippogryph"].flags = eflag::COUNTS_KILL;
  add("hippogryph_egg", EnemyKind::HipEgg, 10, 15, 6, 6);
  add("hippogryph_fire", EnemyKind::HipFire, 0, 20, 12, 12);
  add("flea_rider", EnemyKind::FleaRider, 17, 18, 6, 10);
  add("gremlin", EnemyKind::Gremlin, 20, 15, 8, 8);
  add("gremlin_fire", EnemyKind::GremlinFire, 1, 10, 6, 6);
  add("salem_witch", EnemyKind::SalemWitch, 30, 18, 8, 16);
  add("salem_witch_curse", EnemyKind::SalemWitchCurse, 1, 18, 8, 8);
  add("salem_witch_bolt", EnemyKind::SalemWitchBolt, 1, 18, 4, 4);
  add("venus_weed", EnemyKind::VenusWeed, 10, 8, 6, 8);
  add("venus_weed_flower", EnemyKind::VenusFlower, 60, 20, 14, 14);
  add("venus_weed_tendril", EnemyKind::VenusTendril, 0, 18, 12, 7);
  add("venus_weed_dart", EnemyKind::VenusDart, 1, 16, 4, 4);
  add("slime", EnemyKind::Slime, 25, 16, 8, 8);
  add("large_slime", EnemyKind::LargeSlime, 60, 20, 20, 14);
  add("wereskeleton", EnemyKind::Wereskeleton, 30, 20, 12, 22);
  add("wereskeleton_bone", EnemyKind::WereskeletonBone, 1, 15, 4, 4);
  add("grave_keeper", EnemyKind::GraveKeeper, 50, 22, 8, 20);
  add("grave_keeper_blow", EnemyKind::GraveKeeperBlow, 0, 22, 8, 4);
  add("valhalla_knight", EnemyKind::ValhallaKnight, 150, 15, 17, 20);
  add("valhalla_knight_horse", EnemyKind::ValhallaPart, 0x7FFF, 20, 10, 11);
  add("valhalla_knight_lance", EnemyKind::ValhallaPart, 0, 35, 10, 3);
  add("blade_soldier", EnemyKind::BladeSoldier, 15, 15, 5, 18);
  add("blade_soldier_blade", EnemyKind::BladeSoldierBlade, 0, 20, 12, 7);
  add("blade_master", EnemyKind::BladeMaster, 60, 20, 8, 21);
  add("blade_master_blade", EnemyKind::BladeMasterBlade, 0, 25, 17, 18);
  add("haunted_armory", EnemyKind::Armory, 100, 15, 8, 16);
  add("poltergeist", EnemyKind::ArmoryWeapon, 10, 12, 4, 4);
  add("paranthropus", EnemyKind::Paranthropus, 100, 25, 18, 24);
  add("paranthropus_club", EnemyKind::ParanthropusClub, 0, 30, 6, 2);
  add("paranthropus_bone", EnemyKind::ParanthropusBone, 0, 20, 8, 8);
  add("olrox", EnemyKind::Olrox, 400, 20, 5, 28);
  add("olrox_bat", EnemyKind::OlroxBat, 1, 18, 4, 4);
  add("olrox_skull", EnemyKind::OlroxSkull, 1, 18, 4, 4);
  add("olrox_pillar", EnemyKind::OlroxPillar, 0, 30, 16, 0);
  add("olrox_bolt", EnemyKind::OlroxBolt, 0, 30, 0, 5);
  add("olrox_demon", EnemyKind::OlroxDemon, 600, 25, 8, 16);
  d["olrox_demon"].flags = eflag::COUNTS_KILL;
  add("olrox_demon_body", EnemyKind::OlroxDemonPart, 1, 25, 8, 8);
  add("olrox_demon_claw", EnemyKind::OlroxHand, 0, 35, 12, 6);
  add("olrox_demon_uppercut", EnemyKind::OlroxHand, 0, 40, 12, 6);
  add("olrox_fire", EnemyKind::OlroxFire, 1, 25, 5, 5);
  add("olrox_beam", EnemyKind::OlroxBeam, 0, 40, 8, 0x38);
  add("minotaur", EnemyKind::Minotaur, 300, 20, 12, 28);
  add("minotaur_axe", EnemyKind::MinotaurAxe, 0, 30, 12, 12);
  add("minotaur_breath", EnemyKind::MinotaurBreath, 0, 15, 8, 8);
  add("werewolf", EnemyKind::Werewolf, 260, 20, 10, 18);
  add("werewolf_reach", EnemyKind::WerewolfReach, 0, 28, 8, 8);
  add("werewolf_wave", EnemyKind::WerewolfWave, 0, 25, 8, 12);
  add("werewolf_blast", EnemyKind::WerewolfBlast, 0, 30, 20, 16);
  add("bone_ark", EnemyKind::BoneArk, 50, 20, 8, 8);
  add("bone_ark_skeleton", EnemyKind::BoneArkBearer, 25, 18, 8, 18);
  add("bone_ark_shot", EnemyKind::BoneArkShot, 0, 25, 8, 8);
  add("lossoth", EnemyKind::Lossoth, 60, 20, 8, 18);
  add("lossoth_fire", EnemyKind::LossothFireball, 1, 20, 4, 4);
  add("discus_lord", EnemyKind::DiscusLord, 100, 22, 14, 35);
  add("discus", EnemyKind::Discus, 0, 25, 10, 10);
  add("hellfire_beast", EnemyKind::HellfireBeast, 120, 25, 14, 35);
  add("hellfire_beast_punch", EnemyKind::HellfirePunch, 0, 25, 10, 4);
  add("hellfire_beast_bolt", EnemyKind::HellfireBolt, 0, 30, 0, 0);
  add("hellfire_beast_pillar", EnemyKind::HellfirePillar, 0, 30, 0, 0);
  add("cerberus", EnemyKind::Cerberus, 800, 20, 28, 20);
  d["cerberus"].flags = eflag::COUNTS_KILL;
  add("cerberus_fire", EnemyKind::CerberusFire, 1, 20, 8, 8);
  add("cerberus_beam", EnemyKind::CerberusBeam, 0, 20, 8, 8);
  add("granfaloon", EnemyKind::Granfaloon, 400, 30, 24, 24);
  d["granfaloon"].flags = eflag::COUNTS_KILL;
  add("granfaloon_shell", EnemyKind::GranfaloonShell, 40, 25, 24, 24);
  add("granfaloon_laser", EnemyKind::GranfaloonLaser, 0, 30, 4, 4);
  add("granfaloon_zombie", EnemyKind::GranfaloonZombie, 1, 15, 8, 18);
  add("richter", EnemyKind::Richter, 400, 25, 8, 20);
  d["richter"].flags = eflag::COUNTS_KILL;
  for (const char* n : {"richter_whip", "richter_flame_whip", "richter_blade_dash", "richter_high_jump", "richter_slide",
                        "richter_slide_kick", "richter_cross", "richter_holy_water", "richter_holy_flame", "richter_axe",
                        "richter_hydro_storm", "richter_crash_axe", "richter_cross_crash", "richter_great_cross",
                        "richter_bible_beam", "richter_agunea"})
    add(n, EnemyKind::RicArm, 0, 35, 8, 8);
  add("shaft_orb", EnemyKind::ShaftOrb, 10, 0, 6, 6);
  add("frozen_shade_crystal", EnemyKind::FrozenShadeCrystal, 0, 10, 0, 0);
  add("frozen_shade_icicle", EnemyKind::FrozenShadeIcicle, 1, 10, 4, 4);
  add("scylla", EnemyKind::Scylla, 200, 16, 4, 28);
  d["scylla"].flags = eflag::COUNTS_KILL;
  add("scylla_wolf", EnemyKind::ScyllaWolf, 0x7FFF, 18, 24, 20);
  add("scylla_blade", EnemyKind::ScyllaBlade, 0x7FFF, 20, 8, 8);
  d["scylla_blade"].hitbox_state = 1;
  add("scylla_skull", EnemyKind::ScyllaSkull, 4, 8, 4, 4);
  add("scylla_orb", EnemyKind::ScyllaOrb, 0, 18, 12, 12);
  add("scylla_rock", EnemyKind::ScyllaRock, 8, 12, 6, 6);
  add("scylla_wyrm", EnemyKind::Wyrm, 130, 14, 8, 8);
  add("succubus", EnemyKind::Succubus, 600, 25, 6, 20);
  d["succubus"].flags = eflag::COUNTS_KILL;
  add("succubus_petal", EnemyKind::SuccubusPetal, 0, 15, 3, 3);
  d["succubus_petal"].element = 0x100;  // the curse
  add("succubus_clone", EnemyKind::SuccubusClone, 0, 25, 6, 20);
  add("succubus_ball", EnemyKind::SuccubusBall, 0x7FFF, 25, 5, 5);
  d["succubus_ball"].hitbox_state = 1;
  add("succubus_spike_tip", EnemyKind::SuccubusSpikeTip, 0x7FFF, 28, 4, 4);
  d["succubus_spike_tip"].hitbox_state = 1;
  add("lesser_demon", EnemyKind::LesserDemon, 400, 20, 12, 22);
  d["lesser_demon"].bite_attack = 24;
  d["lesser_demon"].shot_attack = 22;
  d["lesser_demon"].big_shot_attack = 26;
  d["lesser_demon"].flags = eflag::COUNTS_KILL;
  add("mudman", EnemyKind::Mudman, 30, 16, 8, 18);
  d["mudman"].bite_attack = 16;
  d["magic_tome"].shot_attack = 18;
  d["dhuron"].bite_attack = 20;
  d["flea_armor"].bite_attack = 18;
  add("ouija_table", EnemyKind::OuijaTable, 20, 4, 7, 13);
  d["ouija_table"].shot_attack = 5;
  add("marionette", EnemyKind::Marionette, 20, 8, 3, 18);
  add("stone_rose", EnemyKind::StoneRose, 60, 12, 4, 4);
  d["stone_rose"].shot_attack = 5;
  d["stone_rose"].big_shot_attack = 6;
  add("ctulhu", EnemyKind::Ctulhu, 200, 24, 19, 38);
  d["ctulhu"].shot_attack = 38;
  d["ctulhu"].big_shot_attack = 48;
  add("diplocephalus", EnemyKind::Diplocephalus, 80, 6, 24, 12);
  d["diplocephalus"].shot_attack = 12;
  d["diplocephalus"].big_shot_attack = 6;
  d["diplocephalus"].part_attack = 6;
  // The Northern Channel's (original; its pack sets them too).
  add("sluice_wraith", EnemyKind::SluiceWraith, 48, 20, 8, 20);
  d["sluice_wraith"].shot_attack = 18;
  d["sluice_wraith"].shot_w = d["sluice_wraith"].shot_h = 5;
  d["sluice_wraith"].flags = eflag::DROP_B | eflag::COUNTS_KILL;
  add("gargoyle_spout", EnemyKind::GargoyleSpout, 0, 0, 8, 8);  // can't be beaten, only broken
  d["gargoyle_spout"].shot_attack = 15;
  d["gargoyle_spout"].shot_w = d["gargoyle_spout"].shot_h = 6;
  d["gargoyle_spout"].exp = 0;
  d["gargoyle_spout"].flags = 0;
  d["gargoyle_spout"].hitbox_state = 2;
  add("silt_leech", EnemyKind::SiltLeech, 8, 13, 8, 4);
  d["silt_leech"].flags = eflag::DROP_A | eflag::COUNTS_KILL;
  add("medusa_head", EnemyKind::MedusaHead, 12, 12, 8, 8);
  add("medusa_head_yellow", EnemyKind::MedusaHead, 12, 12, 8, 8);
  add("bone_archer", EnemyKind::BoneArcher, 16, 8, 8, 22);
  d["bone_archer"].shot_attack = 10;
  d["bone_archer"].shot_w = 8;
  d["bone_archer"].shot_h = 2;
  add("axe_knight_blue", EnemyKind::AxeKnightBlue, 32, 6, 8, 26);
  d["axe_knight_blue"].shot_attack = 8;
  add("sword_lord", EnemyKind::SwordLord, 60, 14, 16, 30);
  d["sword_lord"].part_attack = 20;  // its sword
  add("armor_lord", EnemyKind::ArmorLord, 80, 16, 16, 28);
  d["armor_lord"].part_attack = 20;  // its sword
  d["armor_lord"].shot_attack = 16;  // its fire
  add("skeleton_ape", EnemyKind::SkeletonApe, 40, 10, 12, 20);
  d["skeleton_ape"].shot_attack = 14;  // its barrel
  d["skeleton_ape"].shot_w = d["skeleton_ape"].shot_h = 10;
  d["skeleton_ape"].shot_hp = 10;
  d["skeleton_ape"].part_attack = 12;  // its punch
  add("bone_musket", EnemyKind::BoneMusket, 12, 8, 8, 15);
  d["bone_musket"].shot_attack = 12;
  add("spear_guard", EnemyKind::SpearGuard, 20, 10, 8, 22);
  d["spear_guard"].shot_attack = 14;
  d["spear_guard"].big_shot_attack = 18;
  d["spear_guard"].part_attack = 16;
  add("plate_lord", EnemyKind::PlateLord, 90, 18, 12, 20);
  d["plate_lord"].shot_attack = 35;
  d["plate_lord"].shot_w = d["plate_lord"].shot_h = 8;
  add("blood_skeleton", EnemyKind::BloodSkeleton, 9, 8, 6, 22);
  add("bloody_zombie", EnemyKind::BloodyZombie, 24, 10, 4, 22);
  add("axe_knight", EnemyKind::AxeKnight, 32, 6, 8, 26);
  add("spittlebone", EnemyKind::Spittlebone, 18, 7, 8, 8);
  // The furniture is the original's ENEMY_INTERACTABLE: 0x7FFF HP, so a
  // blow only touches it (no damage, no flash).
  add("globe_table", EnemyKind::GlobeTable, 0x7FFF, 0, 8, 12);
  for (const char* n : {"blue_flame_table", "life_max_tank", "relic_container"}) {
    add(n, EnemyKind::Container, 0x7FFF, 0, 8, 12);
    d[n].hitbox_state = 2;
    d[n].flags = eflag::KEEP_ALIVE;
  }
  add("subwpn_container", EnemyKind::Cloche, 0x7FFF, 0, 14, 32);
  d["subwpn_container"].hitbox_state = 2;
  d["subwpn_container"].flags = eflag::KEEP_ALIVE;
  add("red_eye_bust", EnemyKind::Ornament, 0, 0, 0, 0);
  d["red_eye_bust"].hitbox_state = 0;
  d["red_eye_bust"].flags = eflag::KEEP_ALIVE;
  d["globe_table"].hitbox_state = 2;
  d["globe_table"].flags = eflag::KEEP_ALIVE;
  d["spittlebone"].shot_attack = 5;
  d["axe_knight"].shot_attack = 8;
  // The twin bosses (twin_boss.h): STAND-IN numbers; a pack can give its own.
  add("twin_ground", EnemyKind::TwinGround, 200, 6, 16, 26);
  d["twin_ground"].bite_attack = 9;     // its weapon
  d["twin_ground"].shot_attack = 10;    // the shot from its weapon
  d["twin_ground"].shot_w = d["twin_ground"].shot_h = 4;
  add("owl", EnemyKind::Owl, 26, 20, 12, 10);  // the Owl Knight's owl
  add("owl_knight", EnemyKind::OwlKnight, 180, 17, 9, 25);
  d["owl_knight"].shot_attack = 25;  // his sword
  add("twin_flyer", EnemyKind::TwinFlyer, 200, 7, 15, 24);
  d["twin_flyer"].shot_attack = 8;
  d["twin_flyer"].shot_w = d["twin_flyer"].shot_h = 4;
  d["twin_flyer"].big_shot_attack = 12;
  for (const char* n : {"twin_ground", "twin_flyer"}) {
    d[n].level = 6;
    d[n].exp = 200;
    d[n].element = 33;
    d[n].shot_element = 33;
    d[n].big_shot_element = 33;
    d[n].flags = eflag::KEEP_ALIVE | eflag::COUNTS_KILL | eflag::BLOOD;
  }
  d["skeleton"].shot_attack = 8;
  d["slinger"].shot_attack = 10;
  d["skelerang"].shot_attack = 10;  // its boomerangs
  // The Doppelganger (doppelganger.h): STAND-IN numbers; your disc's come
  // from its enemy table. His punches, knife and wing smash are his part,
  // big shot, shot and bite.
  add("doppelganger10", EnemyKind::Doppelganger, 150, 10, 6, 18);
  d["doppelganger10"].part_attack = 12;
  d["doppelganger10"].big_shot_attack = 14;
  d["doppelganger10"].shot_attack = 10;
  d["doppelganger10"].shot_w = 8;
  d["doppelganger10"].shot_h = 5;
  d["doppelganger10"].bite_attack = 15;
  d["doppelganger10"].level = 10;
  d["doppelganger10"].exp = 400;
  d["doppelganger10"].flags = eflag::KEEP_ALIVE | 0x400000;  // FLAG_SUPPRESS_STUN
  return d;
}

bool add_enemy_defs(const Json& j, EnemyDefs& defs, std::string& error) {
  if (!j.is_object()) { error = "enemy definitions must be an object of name -> fields"; return false; }
  for (const auto& [name, v] : j.o) {
    if (!v.is_object()) { error = "enemy '" + name + "' must be an object"; return false; }
    EnemyDef d;
    const auto it = defs.find(name);
    if (it != defs.end()) d = it->second;  // a later pack changes only what it names
    d.name = name;
    if (v.has("behavior") && !enemy_kind_from_name(v["behavior"].as_string(), d.behavior)) {
      error = "enemy '" + name + "': unknown behavior '" + v["behavior"].as_string() + "'";
      return false;
    }
    if (!v.has("behavior") && it == defs.end()) { error = "enemy '" + name + "' needs a \"behavior\""; return false; }
    auto num = [&](const Json& obj, const char* key, int& out, double lo, double hi) {
      if (!obj.has(key)) return true;
      if (!obj[key].is_number() || obj[key].n < lo || obj[key].n > hi) {
        error = "enemy '" + name + "': \"" + key + "\" must be a number from " + std::to_string(int64_t(lo)) +
                " to " + std::to_string(int64_t(hi));
        return false;
      }
      out = int(int64_t(obj[key].n));
      return true;
    };
    int flags = int(d.flags);
    double flags_hi = 4294967295.0;
    if (!num(v, "hp", d.hp, 0, 32767) || !num(v, "attack", d.attack, 0, 9999) ||
        !num(v, "defense", d.defense, -999, 9999) || !num(v, "element", d.element, 0, 65535) ||
        !num(v, "level", d.level, 0, 99) || !num(v, "exp", d.exp, 0, 65535) ||
        !num(v, "bite_attack", d.bite_attack, 0, 9999) || !num(v, "bite_element", d.bite_element, -1, 65535) ||
        !num(v, "weak", d.weak, 0, 65535) ||
        !num(v, "strong", d.strong, 0, 65535) || !num(v, "immune", d.immune, 0, 65535) ||
        !num(v, "absorb", d.absorb, 0, 65535) || !num(v, "hitbox_state", d.hitbox_state, 0, 255) ||
        !num(v, "rare_item", d.rare_item, 0, 0x7FFF) || !num(v, "uncommon_item", d.uncommon_item, 0, 0x7FFF) ||
        !num(v, "rare_rate", d.rare_rate, 0, 255) || !num(v, "uncommon_rate", d.uncommon_rate, 0, 255) ||
        !num(v, "palette", d.palette, 0, 0x7FFF) || !num(v, "table_id", d.table_id, -1, 0x7FFF))
      return false;
    if (v.has("flags")) {
      if (!v["flags"].is_number() || v["flags"].n < 0 || v["flags"].n > flags_hi) {
        error = "enemy '" + name + "': \"flags\" must be a number";
        return false;
      }
      flags = int(uint32_t(int64_t(v["flags"].n)));
    }
    d.flags = uint32_t(flags);
    if (v.has("title") && v["title"].is_string()) d.title = v["title"].s;
    auto box = [&](const Json& h, int& w_out, int& h_out) {
      if (!h.is_array() || h.a.size() != 2 || !h.a[0].is_number() || !h.a[1].is_number() || h.a[0].n < 0 ||
          h.a[1].n < 0 || h.a[0].n > 255 || h.a[1].n > 255) {
        error = "enemy '" + name + "': \"hitbox\" must be [half-width, half-height]";
        return false;
      }
      w_out = int(h.a[0].n);
      h_out = int(h.a[1].n);
      return true;
    };
    if (v.has("hitbox") && !box(v["hitbox"], d.half_w, d.half_h)) return false;
    auto shot = [&](const char* key, int& atk, int& el, int& w, int& h, int* hp = nullptr) {
      if (!v.has(key)) return true;
      const Json& s = v[key];
      if (!s.is_object()) { error = "enemy '" + name + "': \"" + key + "\" must be an object"; return false; }
      if (!num(s, "attack", atk, 0, 9999) || !num(s, "element", el, 0, 65535)) return false;
      if (hp && s.has("hp") && !num(s, "hp", *hp, 0, 32767)) return false;
      return !s.has("hitbox") || box(s["hitbox"], w, h);
    };
    if (!shot("shot", d.shot_attack, d.shot_element, d.shot_w, d.shot_h, &d.shot_hp) ||
        !shot("big_shot", d.big_shot_attack, d.big_shot_element, d.big_shot_w, d.big_shot_h) ||
        !shot("part", d.part_attack, d.part_element, d.part_w, d.part_h))
      return false;
    defs[name] = d;
  }
  return true;
}

// ---------------------------------------------------------------------------
// The original's stage helpers (decomp: src/st/st_common.h,
// animate_entity.h), re-implemented.

namespace {

constexpr int OVL = 0x8000;
constexpr int ZCENTER = 0x94;  // the player's priority (g_zEntityCenter)

// Plays an enemy's animation (anim_pairs.h): e.pose is the next pair,
// e.pose_timer the frames left of this one.
int animate(Enemy& e, const uint8_t* frames) { return play_pairs(e.pose, e.pose_timer, e.frame, frames); }

// Shared by the explosion pieces and puffs. Their priority can come in the
// high byte of params, and params & 0xF0 asks for the dim translucent look.
void take_priority(Enemy& e) {
  if (e.params & 0xFF00) e.z = (e.params >> 8) & 0xFF;
}
bool wants_dim(const Enemy& e) { return (e.params & 0xF0) != 0; }
void look_dim(Enemy& e) {
  e.palette = 0x8000 | 0x195;
  e.blend = blend_mode::HALF;
}
// A piece that drifts `dy` a frame, shows its next picture every second
// frame and is gone after `life` frames.
void drift_and_flip(Enemy& e, fx dy, int life) {
  e.y += dy;
  if (++e.pose_timer % 2 == 0) ++e.frame;
  if (e.pose_timer > life) e.gone = true;
}
// A piece that drifts by its own speed while its animation plays, gone when
// the animation ends.
void drift_and_animate(Enemy& e, const uint8_t* frames) {
  e.y += e.vy;
  if (!animate(e, frames)) e.gone = true;
}

void set_step(Enemy& e, int step) { e.step = step; e.step_s = 0; e.pose = 0; e.pose_timer = 0; }
void set_sub(Enemy& e, int s) { e.step_s = s; e.pose = 0; e.pose_timer = 0; }

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
void set_py(Enemy& e, int y) { e.y = fx_from_int(y) | (e.y & 0xFFFF); }
void set_px(Enemy& e, int x) { e.x = fx_from_int(x) | (e.x & 0xFFFF); }

Collider col(const EnemyContext& c, int x, int y) {
  if (!c.room || x < 0 || y < 0 || x >= c.room->pixel_width() || y >= c.room->pixel_height()) return Collider{};
  return classify(*c.room, x, y);
}

constexpr uint32_t NOTHROUGH = fx_bits::SOLID | fx_bits::SINK;

int dist_x(const Enemy& e, const EnemyContext& c) { const int d = px(e) - c.player_x; return d < 0 ? -d : d; }
int dist_y(const Enemy& e, const EnemyContext& c) { const int d = py(e) - c.player_y; return d < 0 ? -d : d; }
// GetSideToPlayer: bit 0 the player is to the left, bit 1 above.
int side(const Enemy& e, const EnemyContext& c) { return (px(e) > c.player_x ? 1 : 0) | (py(e) > c.player_y ? 2 : 0); }
// The original's "facingLeft = (GetSideToPlayer() & 1) ^ 1": face the player.
void face_player(Enemy& e, const EnemyContext& c) { e.flip = !(side(e, c) & 1); }

void move(Enemy& e) { e.x += e.vx; e.y += e.vy; }
void fall(Enemy& e) { if (e.vy < FX(6)) e.vy += FX(0.25); }

// UnkCollisionFunc3: moves and falls, then four chained sensors look for a
// floor; on one it snaps to the surface and stops. 1: landed.
int collision3(Enemy& e, const EnemyContext& c, const int16_t* sensors) {
  move(e);
  fall(e);
  if (e.vy >= 0) {
    int x = px(e), y = py(e);
    for (int i = 0; i < 4; ++i) {
      x += sensors[i * 2];
      y += sensors[i * 2 + 1];
      const Collider k = col(c, x, y);
      if (k.effects & fx_bits::FLOOR_SLOPE) {
        if (i == 1) {
          if (k.effects & fx_bits::SOLID) {
            const Collider back = col(c, x, y - 8);
            if (!(back.effects & fx_bits::SOLID)) {
              set_py(e, py(e) + 4 + k.top);
              e.vx = e.vy = 0;
              e.on_ground = true;
              return 1;
            }
          }
          continue;
        }
      }
      if ((k.effects & NOTHROUGH) && i != 1) {
        if (k.effects & fx_bits::SINK) return 4;
        const Collider back = col(c, x, y - 8);
        if (!(back.effects & fx_bits::SOLID)) {
          set_py(e, py(e) + k.top);
          e.vx = e.vy = 0;
          e.on_ground = true;
          return 1;
        }
      }
    }
  }
  e.on_ground = false;
  return 0;
}

// UnkCollisionFunc2: walks along the floor (feet sensor at posX + s[0],
// posY + 3 + s[1]), then probes a wall and the floor ahead. 1: fine, 0: no
// floor under it, 0xFF: a wall (stopped), 0x80: no floor ahead (stopped),
// 0x61: a slope.
int collision2(Enemy& e, const EnemyContext& c, const int16_t* s) {
  e.x += e.vx;
  set_py(e, py(e) + 3);
  int x = px(e) + s[0], y = py(e) + s[1];
  Collider k = col(c, x, y);
  if (!(k.effects & fx_bits::SOLID)) return 0;
  set_py(e, py(e) + k.top);
  if (e.vx == 0) return 1;
  x += e.vx < 0 ? -s[2] : s[2];
  y += s[3] - 7;
  k = col(c, x, y);
  if (k.effects & fx_bits::SOLID) {
    if ((k.effects & fx_bits::FLOOR_SLOPE) || !(k.effects & fx_bits::SIDE)) return 0x61;
    e.x -= e.vx;
    e.vx = 0;
    return 0xFF;
  }
  y += 15;
  k = col(c, x, y);
  if (k.effects & fx_bits::SOLID) return (k.effects & fx_bits::FLOOR_SLOPE) ? 0x61 : 1;
  e.x -= e.vx;
  e.vx = 0;
  return 0x80;
}

// UnkCollisionFunc: a wall along chained sensors ahead (2), else 0.
int collision_wall(const Enemy& e, const EnemyContext& c, const int16_t* s, int count) {
  if (e.vx == 0) return 0;
  int x = px(e), y = py(e);
  for (int i = 0; i < count; ++i) {
    x += e.vx < 0 ? s[i * 2] : -s[i * 2];
    y += s[i * 2 + 1];
    const Collider k = col(c, x, y);
    if ((k.effects & fx_bits::SIDE) && (!(k.effects & fx_bits::FLOOR_SLOPE) || i)) return 2;
  }
  return 0;
}

// CheckFieldCollision: pushes out of a wall met along the sensors.
void field_collision(Enemy& e, const EnemyContext& c, const int16_t* s, int count) {
  if (e.vx == 0) return;
  int x = px(e), y = py(e);
  for (int i = 0; i < count; ++i) {
    x += e.vx < 0 ? s[i * 2] : -s[i * 2];
    y += s[i * 2 + 1];
    const Collider k = col(c, x, y);
    if ((k.effects & fx_bits::SIDE) && (!(k.effects & fx_bits::FLOOR_SLOPE) || i)) {
      set_px(e, px(e) + (e.vx < 0 ? k.right : k.left));
      break;
    }
  }
}

// A new entity at another's position, sharing its facing.
Enemy child(const Enemy& from, EnemyKind kind) {
  Enemy n;
  n.kind = kind;
  n.x = from.x;
  n.y = from.y;
  n.flip = from.flip;
  n.z = from.z;
  n.hitbox_state = 0;
  n.half_w = n.half_h = 0;
  n.flags = eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF;
  return n;
}
void spawn(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
// A small enemy beaten: an explosion (kind `explosion`) where it was, a
// sound from there, and gone.
void pop(Enemy& e, EnemyContext& c, int explosion, int sound) {
  Enemy boom = child(e, EnemyKind::Explosion);
  boom.params = explosion;
  spawn(c, boom);
  c.sfx_at(sound, px(e) - c.cam_x, py(e) - c.cam_y);
  e.gone = true;
}

// ---------------------------------------------------------------------------
// Explosions and puffs (decomp: e_collect.h EntityExplosion, e_misc.h,
// e_explosion_puff_opaque.h, no3/e_warg.c's transparent puff).

const GameTable<uint8_t> kExplodeSmall("enemy.explode_small", 18);
const GameTable<uint8_t> kExplodeFire("enemy.explode_fire", 26);
const GameTable<uint8_t> kExplodeMulti("enemy.explode_multi", 46);
const GameTable<uint8_t> kExplodeBig("enemy.explode_big", 50);
const uint8_t kExplode43[] = {1, 0x43, 0, 0};
const uint8_t* const kExplosions[] = {kExplodeSmall, kExplodeFire, kExplodeMulti, kExplodeBig, kExplode43};
constexpr fx kExplosionVy[] = {FX(-1.0), FX(-1.5), FX(-1.5), FX(-1.5), FX(-3.0)};

void update_explosion(Enemy& e) {
  if (e.step != 0) return drift_and_animate(e, kExplosions[e.params]);
  e.step = 1;
  e.anim_set = 2;
  e.blend = blend_mode::ADD;
  if (wants_dim(e)) look_dim(e);
  take_priority(e);
  e.params &= 15;
  if (e.params > 4) e.params = 0;  // five kinds: small, fire, several, big, one frame of 0x43
  e.vy = kExplosionVy[e.params];
}
// A piece flung off a body bursts: from here on it is a small explosion, and
// nothing of the piece is left on it. Its last picture above all: the
// explosion's set has another under the same number, which showed for a frame.
void burst_into_flame(Enemy& e) {
  e.kind = EnemyKind::Explosion;
  e.params = e.step = 0;
  e.frame = e.pose = e.pose_timer = 0;
  e.palette = 0;
  e.rotate = 0;
  update_explosion(e);
}

constexpr fx kVariantVy[] = {FX(4.0 / 128), FX(20.0 / 128), FX(36.0 / 128), FX(56.0 / 128), FX(112.0 / 128), FX(144.0 / 128)};
const GameTable<int> kVariantSize("enemy.variant_size", 8);
// By size (params & 3): the first picture and how long it lasts. The
// merman's bursts use the same.
constexpr int kVariantStart[] = {1, 9, 21, 43};
constexpr int kVariantLife[] = {16, 24, 42, 47};

// EntityExplosionVariants: params picks the start frame and life; `cycle`
// (ext.destructAnim.index) the rise speed and size.
void update_explosion_variant(Enemy& e) {
  const int size = e.params & 3;
  if (e.step != 0) return drift_and_flip(e, -e.vy, kVariantLife[size]);
  e.step = 1;
  e.anim_set = 2;
  look_dim(e);
  e.frame = kVariantStart[size];
  e.vy = kVariantVy[std::min(e.cycle, 5)];
}
void spawn_explosion_variants(EnemyContext& c, const Enemy& self, int count, int params, int dx, int dy, int index,
                              int gap) {
  for (int i = 0; i < count; ++i) {
    Enemy n = child(self, EnemyKind::ExplosionVariant);
    n.flip = false;
    n.x = fx_from_int(px(self) + dx + i * gap);
    n.y = fx_from_int(py(self) + dy);
    n.params = params;
    n.cycle = i + index;
    n.scale_x = n.scale_y = kVariantSize[(i + index) & 7];
    n.z = self.z + 1;
    n.flags = eflag::KEEP_ALIVE;
    spawn(c, n);
  }
}

const GameTable<int> kGreyPuffScale("enemy.grey_puff_scale", 8);
constexpr fx kGreyPuffVy[] = {FX(2.0 / 128), FX(18.0 / 128), FX(30.0 / 128), FX(48.0 / 128), FX(60.0 / 128), FX(96.0 / 128)};
void update_grey_puff(Enemy& e) {
  if (e.step != 0) return drift_and_flip(e, -e.vy, 36);
  const int kind = e.params & 7;
  e.step = 1;
  e.anim_set = 5;
  e.frame = 1;
  look_dim(e);
  if (e.scale_x == 0x100 && e.cycle == 0) e.scale_x = e.scale_y = kGreyPuffScale[kind];
  e.vy = kGreyPuffVy[std::min(kind, 5)];
}

void update_intense_explosion(Enemy& e) {
  if (e.step != 0) return drift_and_flip(e, -FX(0.25), 36);
  e.step = 1;
  e.anim_set = 5;
  e.frame = 1;
  if (wants_dim(e)) {
    look_dim(e);
  } else {
    e.palette = 0x8000 | 0x170;
    e.blend = blend_mode::ADD;
  }
  take_priority(e);
  e.z += 8;
}

const GameTable<uint8_t> kPuffOne("enemy.puff_one", 28);
const GameTable<uint8_t> kPuffTwo("enemy.puff_two", 30);

// EntityExplosionPuffOpaque: flames in four kinds, dressed and moving as the
// stage they burn in has them. 0 and 3 are DRA set 14's pictures (shifted
// texture pages), 1 and 2 the bursts of the Castle Entrance's set 9. The
// flames' colours lie at palette 0xD0 in both Entrances, but at 0x2E0 in the
// other stages, where 0xD0 holds colours of the scenery (green, in the
// Alchemy Laboratory).
//   0  drifts straight down; in the Laboratory and the Clock Tower up
//   2  flies out along `spin` (angle) at a speed (`cycle`), as
//      CreateExplosionPuff sends six of them
//   3  drifts up, stretched (the zombie's); in the Clock Tower it fades and
//      flies off ever faster, up and to a side (Karasuman burning away)
enum class FlameStage { Entrance, EntranceAgain, Laboratory, ClockTower, Elsewhere };
FlameStage flame_stage(const EnemyContext& c) {
  const std::string_view stage = c.room ? std::string_view(c.room->stage) : std::string_view();
  if (stage == "nz0") return FlameStage::Laboratory;
  if (stage == "nz1") return FlameStage::ClockTower;
  if (stage == "are") return FlameStage::Elsewhere;
  return stage == "np3" ? FlameStage::EntranceAgain : FlameStage::Entrance;
}

struct FlameLook { int set, palette, blend; const uint8_t* anim; };
FlameLook flame_look(FlameStage stage, int kind) {
  const bool entrance = stage == FlameStage::Entrance || stage == FlameStage::EntranceAgain;
  const int colours = entrance ? 0xD0 : 0x2E0;
  if (kind == 0) return {14, colours, blend_mode::ADD, kPuffOne};
  if (kind == 3) return {14, colours + (stage == FlameStage::EntranceAgain ? 0 : 4), blend_mode::ADD, kPuffOne};
  // (Only the Entrance has the bursts in a set of its own number 9. The
  // Laboratory's are the same pictures, which the importer doesn't cut there.)
  return {stage == FlameStage::Entrance ? OVL | 9 : ENTRANCE_BURSTS, colours + (kind == 2 ? 3 : 0),
          kind == 2 && !entrance ? blend_mode::ADD : blend_mode::NONE, kPuffTwo};
}

void update_puff_opaque(Enemy& e, EnemyContext& c) {
  const FlameStage stage = flame_stage(c);
  const FlameLook k = flame_look(stage, e.params & 3);
  if (e.step == 0) {
    e.anim_set = k.set;
    e.palette = k.palette;
    e.blend = k.blend;
    e.step = (e.params & 0xF) + 1;
    if (e.params & 0xFF00) e.z = (e.params & 0xFF00) >> 8;
    if (e.params & 0xF0) { e.palette = 0x8000 | 0x19F; e.blend = blend_mode::HALF; e.flip = true; }
    return;
  }
  switch (e.step) {
    case 1:
      if (stage == FlameStage::ClockTower) e.vy = -FX(0.875);
      move(e);
      if (stage != FlameStage::ClockTower) e.vy = stage == FlameStage::Laboratory ? -FX(1) : FX(1);
      if (!animate(e, k.anim)) e.gone = true;
      break;
    case 2:
      if (!animate(e, k.anim)) { e.gone = true; break; }
      if (e.step_s == 0) { e.opacity = 0x80; ++e.step_s; }
      else if (e.step_s == 1) { if (e.pose == 5) ++e.step_s; }
      else e.opacity -= 4;
      break;
    case 3:
      if (e.step_s == 0) {
        if (e.sub == 1) { if (e.cycle > 3) { e.cycle -= 3; e.spin -= 0x800; } }
        else if (e.sub == 2) e.spin += e.cycle * 0xC0;
        e.spin &= 0xFFF;
        e.rotate = e.spin;
        const int speed = e.cycle * 0x140 / 28;
        e.vx = speed * isin(e.spin);
        e.vy = -(speed * icos(e.spin));
        ++e.step_s;
      }
      if (e.pose > 12) { e.vx -= e.vx / 4; e.vy -= e.vy / 4; }
      move(e);
      if (!animate(e, k.anim)) e.gone = true;
      break;
    case 4:
      if (stage == FlameStage::ClockTower) {
        if (e.step_s == 0) {
          e.opacity = 0x80;
          e.flip = c.rnd() & 1;
          e.rotate = (c.rnd() & 0x1F) * 0x10;  // leaning up to 44 degrees to its side
          e.sub = c.rnd() * 0x10 + 0x4000;     // and what it gains a frame
          ++e.step_s;
          e.vx = (e.flip ? -1 : 1) * isin(e.rotate) * 0x18;  // 1.5 px a frame the way it leans
          e.vy = -icos(e.rotate) * 0x18;
        }
        move(e);
        --e.opacity;
        e.vx += fx(int64_t(e.flip ? -e.sub : e.sub) * isin(e.rotate) >> 12);
        e.vy += fx(int64_t(-e.sub) * icos(e.rotate) >> 12);
        if (!animate(e, k.anim)) e.gone = true;
        break;
      }
      if (e.step_s == 0) {
        e.flip = c.rnd() & 1;
        e.scale_x = 0xC0;
        e.vy = FX(-0.75);
        ++e.step_s;
      }
      move(e);
      if (!animate(e, k.anim)) e.gone = true;
      break;
  }
}
// Six opaque puffs (kind 2) burst out together, sharing one random style
// and one random heading within half a turn; each is one step further out
// (cycle 6 down to 1). (As the original's CreateExplosionPuff.)
void create_explosion_puff(EnemyContext& c, const Enemy& self) {
  Enemy puff = child(self, EnemyKind::PuffOpaque);
  puff.params = 2;
  puff.sub = c.rnd() & 3;                            // style
  puff.spin = ((c.rnd() & 0xF) << 8) - 0x800;        // heading
  // (Marble Gallery names no pictures for them: nothing is seen there.)
  if (c.room && c.room->stage == "no0") return;
  for (puff.cycle = 6; puff.cycle > 0; --puff.cycle) spawn(c, puff);
}

const GameTable<uint8_t> kPuffTrans("enemy.puff_trans", 28);
void update_puff_trans(Enemy& e) {
  if (e.step != 0) return drift_and_animate(e, kPuffTrans);
  e.step = 1;
  e.anim_set = 14;
  e.palette = 0xD0;
  e.blend = blend_mode::ADD;
  e.opacity = 0x60;
  take_priority(e);
  e.vy -= FX(1);  // a little rise on top of the speed it was given
}

// ---------------------------------------------------------------------------
// Zombie (decomp: src/st/e_zombie.h).

const uint8_t kZombieWalk[] = {8, 1, 8, 2, 0, 0};
const GameTable<uint8_t> kZombieRise("enemy.zombie_rise", 20);
const GameTable<uint8_t> kZombieSink("enemy.zombie_sink", 20);
const GameTable<int16_t> kZombieFloor("enemy.zombie_floor", 8);
const int16_t kZombieWalkSensors[] = {0, 20, 12, 0};

void update_zombie(Enemy& e, EnemyContext& c) {
  if (e.defeated && e.step < 4) {
    c.sfx_at(sfx::EXPLODE_SMALL, px(e) - c.cam_x, py(e) - c.cam_y);  // PlaySfxPositional
    e.hitbox_state = 0;
    Enemy p = child(e, EnemyKind::PuffOpaque);
    p.z = e.z + 1;
    p.y += fx_from_int(12);
    p.params = 3;
    spawn(c, p);
    e.gone = true;
    return;
  }
  switch (e.step) {
    case 0:
      e.anim_set = OVL | 7;
      e.palette = 0x2D3;
      e.z = ZCENTER - 0xC + 4;
      e.half_w = 8;
      e.half_h = 0;
      e.off_y = 0x10;
      if (c.timer & 1) ++e.palette;
      if (c.rnd() & 1) ++e.palette;
      e.frame = 0;
      e.step = 1;
      break;
    case 1:
      if (collision3(e, c, kZombieFloor) & 1) {
        face_player(e, c);
        ++e.step;
      }
      break;
    case 2:
      if (!animate(e, kZombieRise)) set_step(e, 3);
      if (!e.pose_timer) { e.off_y -= 2; e.half_h += 2; }
      break;
    case 3: {
      animate(e, kZombieWalk);
      const int r = collision2(e, c, kZombieWalkSensors);
      e.vx = e.flip ? FX(0.5) : FX(-0.5);
      if (r & 0xC0) {
        e.hitbox_state = 0;
        set_step(e, 4);
      }
      break;
    }
    case 4:
      if (!animate(e, kZombieSink)) e.gone = true;
      break;
  }
}

// ---------------------------------------------------------------------------
// Bat (decomp: src/st/e_bat.h).

const GameTable<uint8_t> kBatFly("enemy.bat_fly", 28);
const GameTable<uint8_t> kBatDrop("enemy.bat_drop", 26);

// A bat hangs (step 1) until Alucard is within 0x60 px across and down and
// not above it, drops (2) while its drop animation plays, then swoops (3)
// at him until level with him (within 0x20 px), and flies on level (4),
// bobbing between climbing and sinking 1 px a frame.
enum BatStep { BAT_START, BAT_HANG, BAT_DROP, BAT_SWOOP, BAT_LEVEL };

void update_bat(Enemy& e, EnemyContext& c) {
  if (e.defeated) return pop(e, c, 1, sfx::BAT_SCREECH_SWISH);
  const auto forward = [&e](fx v) { return e.flip ? v : -v; };
  if (e.step == BAT_SWOOP || e.step == BAT_LEVEL) {
    animate(e, kBatFly);
    move(e);
  }
  switch (e.step) {
    case BAT_START:
      e.anim_set = OVL | 5;
      e.palette = 0x2C8;
      // Stages other than the entrance keep the bat in a set of their own.
      if (const auto* in = c.init_for(0x40)) {
        e.anim_set = (*in)[0];
        e.palette = (*in)[3];
      }
      e.z = ZCENTER - 0xC;
      e.frame = 31;
      e.step = BAT_HANG;
      return;
    case BAT_HANG: {
      const bool below_and_near = dist_x(e, c) < 0x60 && dist_y(e, c) < 0x60 && !(side(e, c) & 2);
      if (below_and_near) e.step = BAT_DROP;
      return;
    }
    case BAT_DROP:
      if (animate(e, kBatDrop)) return;
      face_player(e, c);
      e.vx = forward(FX(0.25));
      e.vy = FX(0.875);
      e.pose = (c.rnd() & 3) * 3;  // the wings start at a random beat
      e.pose_timer = 0;
      e.step = BAT_SWOOP;
      return;
    case BAT_SWOOP:
      if (dist_y(e, c) >= 0x20) return;
      e.vx = forward(FX(1));
      e.ay = FX(0.03125);
      e.step = BAT_LEVEL;
      return;
    case BAT_LEVEL:
      if (e.vy < FX(-1) || e.vy > FX(1)) e.ay = -e.ay;
      e.vy += e.ay;
      return;
  }
}

// ---------------------------------------------------------------------------
// Bone Scimitar (decomp: src/st/e_bone_scimitar.h).

const GameTable<uint8_t> kSkelWalk("enemy.skel_walk", 14);
const GameTable<uint8_t> kSkelWalkBack("enemy.skel_walk_back", 14);
const GameTable<uint8_t> kSkelSwing("enemy.skel_swing", 26);
const GameTable<uint8_t> kSkelJump("enemy.skel_jump", 10);
const GameTable<uint8_t> kSkelLand("enemy.skel_land", 12);
const GameTable<int> kBoneRot("enemy.bone_rot", 7);
constexpr int kBoneTimer[] = {0x30, 0x20, 0x14, 0x0C, 0x18, 0x10, 0x14};
constexpr fx kBoneVx[] = {FX(.75), FX(1.75), FX(1.5), FX(1), FX(2), FX(1.75), FX(0.75)};
constexpr fx kBoneVy[] = {FX(-5), FX(-3), FX(-2), FX(-3), FX(-4), FX(-.875), FX(-4)};
const GameTable<int> kBoneX("enemy.bone_x", 7);
const GameTable<int> kBoneY("enemy.bone_y", 7);
const GameTable<std::array<int, 4>> kSkelWaits("enemy.skel_waits", 2);
const GameTable<int16_t> kSkelGround("enemy.skel_ground", 8);
const int16_t kSkelSpecial[] = {0, 20, 12, 0};
const GameTable<int16_t> kSkelMove("enemy.skel_move", 6);

void update_bone_scimitar(Enemy& e, EnemyContext& c) {
  enum { INIT, IDLE, TOWARD, AWAY, ATTACK, JUMP, SPECIAL, DESTROY };
  if (e.defeated) e.step = DESTROY;
  auto attack_check = [&]() {  // BoneScimitarAttackCheck
    const int r = collision2(e, c, kSkelSpecial);
    const int w = collision_wall(e, c, kSkelMove, 3);
    if (r == 0x80 || (w & 2)) { set_step(e, JUMP); return; }
    if (!e.attack_timer) {
      if (dist_x(e, c) < 64 && (e.flip ^ (side(e, c) & 1))) set_step(e, ATTACK);
    } else {
      --e.attack_timer;
    }
  };
  switch (e.step) {
    case INIT:
      e.anim_set = OVL | 2;
      e.frame = 1;
      e.palette = 0x2C5;
      if (const auto* in = c.init_for(0x69)) {  // this stage's set-up (NZ0: set 3, palette 0x204)
        e.anim_set = in->at(0);
        e.frame = in->at(1);
        e.palette = in->at(3);
      }
      e.z = ZCENTER - 0xC;
      if (e.params) {
        e.palette += e.params;
        e.flags &= ~(eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF | 0xC00u);
        e.anchor = px(e);
      }
      e.attack_timer = 80;
      e.backward = false;  // ext.skeleton.facingLeft: which way it walks
      e.cycle = 0;
      e.step = IDLE;
      break;
    case IDLE:
      if (collision3(e, c, kSkelGround)) {
        ++e.step;
        if (e.params) set_step(e, SPECIAL);
      }
      break;
    case TOWARD:
      if (!animate(e, kSkelWalk)) face_player(e, c);
      e.backward = e.flip;
      e.vx = e.backward ? FX(0.5) : FX(-0.5);
      if (dist_x(e, c) < 76) e.step = AWAY;
      attack_check();
      break;
    case AWAY:
      if (!animate(e, kSkelWalkBack)) face_player(e, c);
      e.backward = !e.flip;
      e.vx = e.backward ? FX(0.5) : FX(-0.5);
      if (dist_x(e, c) > 92) e.step = TOWARD;
      attack_check();
      break;
    case ATTACK: {
      const int r = animate(e, kSkelSwing);
      if (e.frame == 12) { e.half_w = 20; e.half_h = 17; e.off_back = -11; e.off_y = -14; }
      else { e.half_w = 8; e.half_h = 18; e.off_back = -1; e.off_y = 0; }
      if (e.pose == 7 && !e.pose_timer) c.sfx_at(sfx::BONE_SWORD_SWISH_B, px(e) - c.cam_x, py(e) - c.cam_y);
      if (!r) {
        set_step(e, AWAY);
        e.cycle = (e.cycle + 1) & 3;
        e.attack_timer = kSkelWaits[e.params & 1][e.cycle];
        if (e.params) set_step(e, SPECIAL);
      }
      break;
    }
    case JUMP:
      switch (e.step_s) {
        case 0:
          if (!(animate(e, kSkelJump) & 1)) {
            bool right = e.backward;
            if ((c.rnd() & 3) == 0) right = !right;
            e.vx = right ? FX(2) : FX(-2);
            e.vy = FX(-3);
            e.pose = e.pose_timer = 0;
            ++e.step_s;
          }
          break;
        case 1:
          if (collision3(e, c, kSkelGround)) ++e.step_s;
          field_collision(e, c, kSkelMove, 2);
          break;
        case 2:
          if (!animate(e, kSkelLand)) set_step(e, AWAY);
          break;
      }
      break;
    case SPECIAL: {
      face_player(e, c);
      collision2(e, c, kSkelSpecial);
      const bool toward = (e.vx < 0) ^ e.flip;
      if (toward) animate(e, kSkelWalk); else animate(e, kSkelWalkBack);
      if (e.step_s == 0) { e.vx = FX(0.5); if (px(e) - e.anchor > 32) ++e.step_s; }
      else { e.vx = FX(-0.5); if (px(e) - e.anchor < -32) --e.step_s; }
      if (e.attack_timer) { --e.attack_timer; return; }
      if (dist_x(e, c) < 48 && dist_y(e, c) < 32) set_step(e, ATTACK);
      break;
    }
    case DESTROY:
      c.sfx(sfx::SKELETON_DEATH_C);
      for (int i = 0; i < 7; ++i) {
        Enemy b = child(e, EnemyKind::BonePart);
        b.params = i | (e.params << 8);
        b.timer = kBoneTimer[i];
        set_px(b, px(e) + (e.flip ? -kBoneX[i] : kBoneX[i]));
        set_py(b, py(e) + kBoneY[i]);
        b.vx = kBoneVx[i];
        b.vy = kBoneVy[i];
        spawn(c, b);
      }
      if (e.params) {  // a guard drops its sword: Short sword (odd) or Red Rust
        spawn(c, make_drop(0x80 + ((e.params & 1) ? 0x13 : 0x1A), px(e), py(e), true, false));
      }
      e.gone = true;
      break;
  }
}

// ---------------------------------------------------------------------------
// Skeleton (decomp: src/st/e_skeleton.h): the bone thrower. It walks toward
// Alucard until within 76 px, backs off until past 92, lobs a bone whenever
// its attack timer runs out (the waits cycle through a table by its
// parameter), hops when a wall or gap is ahead, and breaks into six pieces
// when beaten. Its pictures, palette and first frame come from the stage's
// set-up for enemy 0x4B (the laboratory: set 6, palette 0x20C).

const GameTable<uint8_t> kBoneThrowerWalk("enemy.bone_thrower_walk", 14);
const GameTable<uint8_t> kBoneThrowerBack("enemy.bone_thrower_back", 14);
const GameTable<uint8_t> kBoneThrowerThrow("enemy.bone_thrower_throw", 14);
const GameTable<uint8_t> kBoneThrowerHop("enemy.bone_thrower_hop", 10);
const GameTable<uint8_t> kBoneThrowerLand("enemy.bone_thrower_land", 12);
const GameTable<std::array<int, 4>> kThrowerWaits("enemy.thrower_waits", 2);
const GameTable<int16_t> kThrowerGround("enemy.thrower_ground", 8);
const int16_t kThrowerSpecial[] = {0, 19, 8, 0};
const GameTable<int16_t> kThrowerMove("enemy.thrower_move", 6);
// Its pieces: which frame (15 + n), how long before each bursts, how fast
// each turns, where it starts and how it flies.
constexpr int kPieceLife[] = {0x30, 0x20, 0x14, 0x0C, 0x18, 0x10};
const GameTable<int> kPieceTurn("enemy.piece_turn", 6);
constexpr fx kPieceVx[] = {FX(.75), FX(1.75), FX(1.5), FX(1), FX(2), FX(1.75)};
constexpr fx kPieceVy[] = {FX(-5), FX(-3), FX(-2), FX(-3), FX(-4), FX(-.875)};
const GameTable<int> kPieceX("enemy.piece_x", 6);
const GameTable<int> kPieceY("enemy.piece_y", 6);
// The thrown bone's sideways speed by Alucard's distance in 32 px steps.
constexpr fx kBoneThrowVx[] = {FX(.125), FX(.5), FX(1), FX(1.5), FX(2), FX(2.5), FX(3), FX(3.5)};

void thrower_look(Enemy& e, const EnemyContext& c, int enemy_id, int fallback_frame) {
  const auto* in = c.init_for(enemy_id);
  e.anim_set = in ? in->at(0) : OVL | 6;
  e.palette = in ? in->at(3) : 0x20C;
  e.frame = in ? in->at(1) : fallback_frame;
}

namespace bone_thrower {

enum Step { START, LANDING, APPROACH, RETREAT, THROW, HOP, BREAK, CALLED = 0x10 };

void start(Enemy& e, const EnemyContext& c) {
  thrower_look(e, c, 0x4B, 1);
  e.z = ZCENTER - 0xC;
  e.attack_timer = 80;
  e.backward = false;
  e.cycle = 0;
  e.step = LANDING;
}

// It keeps 76 to 92 px from Alucard, always facing him: walking at him from
// further than 92, backing off from nearer than 76. Each step it also backs
// off a ledge edge, hops at a wall, and throws when its timer runs out.
void walk(Enemy& e, EnemyContext& c, bool approaching) {
  face_player(e, c);
  e.backward = approaching ? e.flip : !e.flip;
  animate(e, approaching ? kBoneThrowerWalk : kBoneThrowerBack);
  e.vx = e.backward ? FX(0.5) : FX(-0.5);
  const int gap = dist_x(e, c);
  if (approaching && gap < 76) e.step = RETREAT;
  if (!approaching && gap > 92) e.step = APPROACH;
  if ((collision2(e, c, kThrowerSpecial) & 0x60) == 0x60) e.x -= e.vx;
  if (collision_wall(e, c, kThrowerMove, 3) & 2) return set_step(e, HOP);
  if (--e.attack_timer <= 0) set_step(e, THROW);
}

// The bone, from its hand: the enemy table's hitbox for it (e.sub, else
// 4 x 4), one hit point, and a lob sized to Alucard's distance.
Enemy make_bone(const Enemy& e, const EnemyContext& c) {
  Enemy bone = child(e, EnemyKind::SkeletonBone);
  set_px(bone, px(e) + (e.flip ? 8 : -8));
  set_py(bone, py(e) - 16);
  bone.contact_damage = e.bite_damage;
  bone.element = e.cycle;
  bone.half_w = e.sub ? e.sub >> 8 : 4;
  bone.half_h = e.sub ? e.sub & 0xFF : 4;
  bone.hitbox_state = 3;
  bone.max_hp = bone.hp = 1;
  bone.flags = eflag::DESTROY_OFF;
  bone.params = std::min(7, dist_x(e, c) >> 5);
  return bone;
}

// The throw: the bone leaves when picture 10 comes up, if the thrower is on
// screen. Afterwards it backs off and waits the next of its four waits.
void throw_bone(Enemy& e, EnemyContext& c) {
  const int playing = animate(e, kBoneThrowerThrow);
  if (!playing) {
    set_step(e, RETREAT);
    e.cycle = (e.cycle + 1) & 3;
    e.attack_timer = kThrowerWaits[e.params & 1][e.cycle];
    return;
  }
  if (!(playing & 0x80) || e.frame != 10) return;
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if (sx < -16 || sx > 272 || sy < 0 || sy > 240) return;
  c.sfx_at(sfx::BONE_THROW, sx, sy);
  spawn(c, make_bone(e, c));
}

// The hop: crouch (its animation), leap 2 px a frame the way it was
// walking (one time in four the other way) and 3 up, land, recover.
void hop(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    if (animate(e, kBoneThrowerHop) & 1) return;
    const bool turn = (c.rnd() & 3) == 0;
    e.vx = (e.backward != turn) ? FX(2) : FX(-2);
    e.vy = FX(-3);
    e.pose = e.pose_timer = 0;
    e.step_s = 1;
  } else if (e.step_s == 1) {
    if (collision3(e, c, kThrowerGround)) e.step_s = 2;
    field_collision(e, c, kThrowerMove, 2);
  } else if (e.step_s == 2 && (animate(e, kBoneThrowerLand) & 1)) {
    e.step_s = 0;
    set_step(e, RETREAT);
  }
}

// Beaten: it falls into six pieces, each with its own place, flight and life.
void fall_apart(Enemy& e, EnemyContext& c) {
  c.sfx(sfx::SKELETON_DEATH_C);
  const int mirror = e.flip ? -1 : 1;
  for (int k = 0; k < 6; ++k) {
    Enemy piece = child(e, EnemyKind::SkeletonPiece);
    piece.params = k;
    piece.timer = kPieceLife[k];
    set_px(piece, px(e) + mirror * kPieceX[k]);
    set_py(piece, py(e) + kPieceY[k]);
    piece.vx = kPieceVx[k];
    piece.vy = kPieceVy[k];
    spawn(c, piece);
  }
  e.gone = true;
}

}  // namespace bone_thrower

void update_skeleton(Enemy& e, EnemyContext& c) {
  using namespace bone_thrower;
  // One the Lesser Demon called up (params 0x10) falls with it.
  if ((e.params & 0x10) && c.lib_fight && (*c.lib_fight & lib_fight::DEMON_DOWN)) e.defeated = true;
  if (e.defeated) e.step = BREAK;
  switch (e.step) {
    case START:
      start(e, c);
      if (e.params & 0x10) {  // hidden until its reveal
        e.hitbox_state = 0;
        e.frame = 0;
        e.step = CALLED;
      }
      return;
    case CALLED:
      if (lib_summon_reveal(e, c, kThrowerGround)) set_step(e, LANDING);
      return;
    case LANDING:
      if (collision3(e, c, kThrowerGround)) e.step = APPROACH;
      return;
    case APPROACH: return walk(e, c, true);
    case RETREAT: return walk(e, c, false);
    case THROW: return throw_bone(e, c);
    case HOP: return hop(e, c);
    case BREAK: return fall_apart(e, c);
  }
}

// ---------------------------------------------------------------------------
// Slinger (decomp: src/st/no0/e_slinger.c): Marble Gallery's rib thrower, a
// cousin of the skeleton above with its own rules in a few places:
//   - it hops only where the floor ends ahead (its ground check finds no
//     floor) AND a wall rises there; otherwise its timer runs down to a throw;
//   - its rib flies flat, 1.75 px a frame, turning, with no fall;
//   - beaten, it breaks into seven pieces (the seventh rises straight up)
//     and makes the other death rattle, from where it stood.
// Everything it reads is NO0.BIN's own (enemy.slinger_*). Its look comes
// from the stage's set-up for enemy 0xB2 (its rib: 0xB3).

const GameTable<uint8_t> kSlingerWalk("enemy.slinger_walk", 14);
const GameTable<uint8_t> kSlingerBack("enemy.slinger_back", 14);
const GameTable<uint8_t> kSlingerThrow("enemy.slinger_throw", 14);
const GameTable<uint8_t> kSlingerHop("enemy.slinger_hop", 10);
const GameTable<uint8_t> kSlingerLand("enemy.slinger_land", 12);
const GameTable<uint16_t> kSlingerPieceTurn("enemy.slinger_piece_turn", 7);
const GameTable<uint8_t> kSlingerPieceLife("enemy.slinger_piece_life", 7);
const GameTable<int32_t> kSlingerPieceVx("enemy.slinger_piece_vx", 7);
const GameTable<int32_t> kSlingerPieceVy("enemy.slinger_piece_vy", 7);
const GameTable<int16_t> kSlingerPieceX("enemy.slinger_piece_x", 7);
const GameTable<int16_t> kSlingerPieceY("enemy.slinger_piece_y", 7);
const GameTable<std::array<int, 4>> kSlingerWaits("enemy.slinger_waits", 2);
// Its feet: the first two pairs find the floor ahead; landing reads on
// through four pairs, into the wall sensors that follow on the disc.
const GameTable<int16_t> kSlingerFeet("enemy.slinger_feet", 8);
const GameTable<int16_t> kSlingerWall("enemy.slinger_wall", 6);

namespace rib_thrower {

enum Step { SETUP, DROP_IN, CLOSE_IN, BACK_OFF, THROW, HOP, BREAK };

void look(Enemy& e, const EnemyContext& c, int enemy_id) {
  const auto* in = c.init_for(enemy_id);
  e.anim_set = in ? in->at(0) : OVL | 10;
  e.palette = in ? in->at(3) : 0;
  e.frame = in ? in->at(1) : 1;
}

// One walking frame, closing in or backing off but always facing Alucard;
// then the hop-or-throw decision.
void stroll(Enemy& e, EnemyContext& c, bool closing) {
  face_player(e, c);
  e.backward = closing == e.flip;  // which way the feet go: right when true
  animate(e, closing ? kSlingerWalk : kSlingerBack);
  e.vx = e.backward ? FX(0.5) : FX(-0.5);
  const int gap = dist_x(e, c);
  if (closing && gap < 76) e.step = BACK_OFF;
  else if (!closing && gap > 92) e.step = CLOSE_IN;
  const bool no_floor = collision2(e, c, kSlingerFeet) == 0x80;
  const bool wall = (collision_wall(e, c, kSlingerWall, 3) & 2) != 0;
  if (no_floor && wall) return set_step(e, HOP);
  e.attack_timer = (e.attack_timer - 1) & 0xFF;
  if (e.attack_timer == 0) set_step(e, THROW);
}

void throw_rib(Enemy& e, EnemyContext& c) {
  const int playing = animate(e, kSlingerThrow);
  if (!playing) {
    set_step(e, BACK_OFF);
    e.cycle = (e.cycle + 1) & 3;
    e.attack_timer = kSlingerWaits[e.params & 1][e.cycle];
    return;
  }
  if (!(playing & 0x80) || e.frame != 10) return;
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if (sx < -16 || sx > 272 || sy < 0 || sy > 240) return;  // only while on screen
  c.sfx_at(sfx::BONE_THROW, sx, sy);
  Enemy rib = child(e, EnemyKind::SlingerRib);
  set_px(rib, px(e) + (e.flip ? -8 : 8));  // from behind its facing, as the original does
  set_py(rib, py(e) - 16);
  rib.contact_damage = e.bite_damage;
  rib.element = e.spin;
  rib.half_w = e.sub ? e.sub >> 8 : 4;
  rib.half_h = e.sub ? e.sub & 0xFF : 4;
  rib.hitbox_state = 3;
  rib.max_hp = rib.hp = 1;
  rib.flags = eflag::DESTROY_OFF;
  spawn(c, rib);
}

void hop(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0: {
      if (animate(e, kSlingerHop) & 1) return;
      const bool right = e.backward != ((c.rnd() & 3) == 0);
      e.vx = right ? FX(2) : FX(-2);
      e.vy = FX(-3);
      e.pose = e.pose_timer = 0;
      e.step_s = 1;
      return;
    }
    case 1:
      if (collision3(e, c, kSlingerFeet)) e.step_s = 2;
      field_collision(e, c, kSlingerWall, 2);
      return;
    default:
      if (animate(e, kSlingerLand) & 1) {
        e.step_s = 0;
        set_step(e, BACK_OFF);
      }
  }
}

void shatter(Enemy& e, EnemyContext& c) {
  c.sfx_at(sfx::SKELETON_DEATH_B, px(e) - c.cam_x, py(e) - c.cam_y);
  for (int k = 0; k < 7; ++k) {
    Enemy piece = child(e, EnemyKind::SlingerPiece);
    piece.params = k;
    piece.timer = kSlingerPieceLife[k];
    set_px(piece, px(e) + (e.flip ? -kSlingerPieceX[k] : kSlingerPieceX[k]));
    set_py(piece, py(e) + kSlingerPieceY[k]);
    piece.vx = fx(kSlingerPieceVx[k]);
    piece.vy = fx(kSlingerPieceVy[k]);
    spawn(c, piece);
  }
  e.gone = true;
}

}  // namespace rib_thrower

void update_slinger(Enemy& e, EnemyContext& c) {
  using namespace rib_thrower;
  if (e.defeated) e.step = BREAK;
  switch (e.step) {
    case SETUP:
      look(e, c, 0xB2);
      e.attack_timer = 80;
      e.backward = false;
      e.cycle = 0;
      e.step = DROP_IN;
      return;
    case DROP_IN:
      if (collision3(e, c, kSlingerFeet)) e.step = CLOSE_IN;
      return;
    case CLOSE_IN: return stroll(e, c, true);
    case BACK_OFF: return stroll(e, c, false);
    case THROW: return throw_rib(e, c);
    case HOP: return hop(e, c);
    case BREAK: return shatter(e, c);
  }
}

void update_slinger_rib(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    rib_thrower::look(e, c, 0xB3);
    e.y -= FX(0.0625);
    e.vx = e.flip ? FX(1.75) : FX(-1.75);
    e.vy = 0;
    e.step = 1;
    return;
  }
  if (e.defeated) {
    spawn(c, child(e, EnemyKind::Explosion));
    e.gone = true;
    return;
  }
  e.rotate += 0x80;  // 11.25 degrees a frame
  move(e);
  if (py(e) - c.cam_y > 240) e.gone = true;
}

void update_slinger_piece(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    rib_thrower::look(e, c, 0xB2);
    e.frame = 15 + e.params;
    if (e.flip) e.vx = -e.vx;
    e.step = 1;
    return;
  }
  if (--e.timer <= 0) {
    spawn(c, child(e, EnemyKind::Explosion));
    e.gone = true;
    return;
  }
  e.rotate += kSlingerPieceTurn[size_t(std::clamp(e.params, 0, 6))];
  fall(e);
  move(e);
}

// ---------------------------------------------------------------------------
// Blood skeleton (decomp: src/st/e_blood_skeleton.h). It wanders, stepping
// a few pixels at the start of each walking pose, turning toward Alucard
// now and then when he is level with it, and turning back at walls and
// ledges. Struck down it falls apart into a pile; 240 frames later (4 with
// a parameter) it shakes and puts itself back together, with no hit points
// left, so the next blow drops it again. It can't be beaten for good.

const GameTable<uint8_t> kBloodWalk("enemy.blood_walk", 20);
const GameTable<int> kBloodStride("enemy.blood_stride", 10);
const GameTable<uint8_t> kBloodFall("enemy.blood_fall", 26);
const GameTable<uint8_t> kBloodRise("enemy.blood_rise", 28);
const GameTable<uint8_t> kBloodRiseQuick("enemy.blood_rise_quick", 28);
const GameTable<int16_t> kBloodGround("enemy.blood_ground", 8);

// The original's CheckColliderOffsets: one bit per point (the first point
// the highest), set where the point ahead (by facing) is solid.
int solid_points(const Enemy& e, const EnemyContext& c, std::initializer_list<std::array<int, 2>> pts) {
  int r = 0;
  for (const auto& p : pts) {
    r <<= 1;
    const int x = px(e) + (e.flip ? p[0] : -p[0]);
    if (col(c, x, py(e) + p[1]).effects & fx_bits::SOLID) r |= 1;
  }
  return r;
}

void update_blood_skeleton(Enemy& e, EnemyContext& c) {
  enum { INIT, IDLE, WALK, COLLAPSE, REBUILD };
  if (e.defeated && e.step < COLLAPSE) {
    c.sfx_at(sfx::RED_SKEL_COLLAPSE, px(e) - c.cam_x, py(e) - c.cam_y);
    e.hitbox_state = 0;
    set_step(e, COLLAPSE);
  }
  switch (e.step) {
    case INIT: {
      const auto* in = c.init_for(0x46);
      e.anim_set = in ? in->at(0) : OVL | 2;
      e.palette = (in ? in->at(3) : 0x200) + e.params;
      e.frame = 1;
      e.z = ZCENTER - 0xC;
      e.flip = c.rnd() & 1;
      // The laboratory's stay when off screen.
      e.flags &= ~(eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF);
      if (e.sub) e.hitbox_state = 3;
      e.step = IDLE;
      break;
    }
    case IDLE:
      if (collision3(e, c, kBloodGround) & 1) { e.step_s = 0; ++e.step; }
      break;
    case WALK:
      if (!e.pose_timer) e.x += fx_from_int(e.flip ? kBloodStride[e.pose % 10] : -kBloodStride[e.pose % 10]);
      if (!animate(e, kBloodWalk) && dist_y(e, c) < 48 && (c.rnd() & 3) == 0) face_player(e, c);
      // The Catacombs' come out of coffins and wander, turning as they please.
      if (e.sub && --e.timer2 < 0) {
        static constexpr int kWander[4] = {64, 40, 96, 56};
        e.timer2 = kWander[c.rnd() & 3];
        e.flip = c.rnd() & 1;
      }
      // Floor ahead and no wall ahead: walk on; otherwise turn.
      if (solid_points(e, c, {{10, 28}, {10, 20}}) != 2) e.flip = !e.flip;
      break;
    case COLLAPSE:
      if (!animate(e, kBloodFall)) {
        e.defeated = false;
        e.timer = e.params ? 4 : 0xF0;
        set_step(e, REBUILD);
      }
      break;
    case REBUILD:
      switch (e.step_s) {
        case 0:  // the pile lies still, then starts to shake
          if (--e.timer <= 0) {
            e.rotate = 0;
            c.sfx_at(sfx::RED_SKEL_REBUILD, px(e) - c.cam_x, py(e) - c.cam_y);
            ++e.step_s;
          }
          break;
        case 1:  // rocking 1.4 degrees each way, a turn every third frame
          if (c.timer % 3 == 0) {
            ++e.timer;
            e.rotate = (e.timer & 1) ? 16 : -16;
          }
          if (e.timer > 8) { e.rotate = 0; ++e.step_s; }
          break;
        case 2:
          if (!animate(e, e.params ? kBloodRiseQuick : kBloodRise)) {
            e.hp = 0;
            e.hitbox_state = 3;
            set_step(e, WALK);
          }
          break;
      }
      break;
  }
}

// ---------------------------------------------------------------------------
// The Owl Knight and his owl (the second Castle Entrance; decomp:
// src/st/e_owl_knight.h as the reference). The room places the owl; the
// game puts the knight and his sword with it (one tag for the three). They
// work as a pair, leaving each other notes (Enemy::mail):
//   - The knight stands guard with the owl on his shoulder until Alucard is
//     within 104 px across and 128 up or down. The owl takes off; once it
//     hovers by him he raises his sword, sending it either to swoop at
//     Alucard or to climb and dive at him, and goes on the attack: he
//     paces, slashes, lunges and thrusts, by how far away Alucard is. If
//     Alucard gets far away the owl returns to his shoulder and he waits.
//   - Struck, the owl ruffles. The owl beaten: it falls; the knight runs to
//     it, grieves, and fights on enraged (faster, and lunging further) once
//     it has crumbled.
//   - The knight beaten: he bursts and fades; the owl lands by him and
//     mourns, then dives at Alucard again and again.
// Numbers are the original's; animations, hitboxes and the ground sensors
// are read from the disc (game_tables.h).

namespace owl {
// Notes to the owl
constexpr uint32_t TAKE_OFF = 1, SWOOP = 2, DIVE = 4, RETURN = 8, FOUND = 0x10, KNIGHT_DOWN = 0x20, KNIGHT_GONE = 0x40;
// Notes to the knight
constexpr uint32_t PERCHED = 1, READY = 2, OWL_DOWN = 8, ENRAGED = 0x10;
constexpr int OWL_ID = 0x16, KNIGHT_ID = 0x14;
}  // namespace owl

const GameTable<int16_t> kOwlGround("enemy.owl_ground", 8);
const GameTable<uint8_t> kOwlPerch("enemy.owl_perch", 10);
const GameTable<uint8_t> kOwlRuffle("enemy.owl_ruffle", 24);
const GameTable<uint8_t> kOwlMourn("enemy.owl_mourn", 14);
const GameTable<uint8_t> kOwlTakeOff("enemy.owl_take_off", 18);
const GameTable<uint8_t> kOwlGlide("enemy.owl_glide", 10);
const GameTable<uint8_t> kOwlBeat("enemy.owl_beat", 10);
const GameTable<uint8_t> kOwlSoar("enemy.owl_soar", 10);
const GameTable<int16_t> kKnightLand("enemy.owl_knight_ground", 8);
const int16_t kKnightFeet[] = {0, 31, 8, 0};
const GameTable<uint8_t> kKnightGuard("enemy.owl_knight_guard", 6);
const GameTable<uint8_t> kKnightSignal("enemy.owl_knight_signal", 14);
const GameTable<uint8_t> kKnightWait("enemy.owl_knight_wait", 12);
const GameTable<uint8_t> kKnightPace("enemy.owl_knight_pace", 20);
const GameTable<uint8_t> kKnightPaceBack("enemy.owl_knight_pace_back", 20);
const GameTable<uint8_t> kKnightRun("enemy.owl_knight_run", 12);
const GameTable<uint8_t> kKnightSlash("enemy.owl_knight_slash", 14);
const GameTable<uint8_t> kKnightStrafe("enemy.owl_knight_strafe", 20);
const GameTable<uint8_t> kKnightStrafeBack("enemy.owl_knight_strafe_back", 20);
const GameTable<uint8_t> kKnightLunge("enemy.owl_knight_lunge", 30);
const GameTable<uint8_t> kKnightRecover("enemy.owl_knight_recover", 20);
const GameTable<uint8_t> kKnightBigLunge("enemy.owl_knight_big_lunge", 24);
const GameTable<uint8_t> kKnightGriefStrike("enemy.owl_knight_grief_strike", 18);
const GameTable<uint8_t> kKnightThrust("enemy.owl_knight_thrust", 38);
const GameTable<uint8_t> kKnightCharge("enemy.owl_knight_charge", 24);
const GameTable<uint8_t> kKnightKneel("enemy.owl_knight_kneel", 10);
const GameTable<uint8_t> kKnightRise("enemy.owl_knight_rise", 10);
// Hitboxes by picture (offset x, offset y, half width, half height): the
// knight's body, and his sword's reach.
const GameTable<std::array<int, 4>> kOwlKnightBoxes("enemy.owl_knight_boxes", 8);
const GameTable<uint8_t> kOwlKnightBoxOf("enemy.owl_knight_box_of", 52);
const GameTable<int16_t> kOwlKnightPaceTimes("enemy.owl_knight_pace_times", 4);
const GameTable<std::array<int, 4>> kOwlSwordBoxes("enemy.owl_sword_boxes", 12);
const GameTable<uint8_t> kOwlSwordBoxOf("enemy.owl_sword_box_of", 52);

// The others of a pair: the live enemy of `kind` with the same tag.
Enemy* partner(EnemyContext& c, const Enemy& e, EnemyKind kind) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == kind && o.tag == e.tag && &o != &e) return &o;
  return nullptr;
}

// Headings in 256ths of a turn (0: right, 64: down), as the owl steers by.
int heading_to(int dx, int dy) { return (iatan2(dy, dx) >> 4) & 0xFF; }
int heading_of(fx vx, fx vy) { return heading_to(int(vx >> 4), int(vy >> 4)); }
// Turns `h` toward `target` by at most `step` (the shorter way round).
int steer(int h, int target, int step) {
  const int d = int(int8_t(uint8_t(target - h)));
  if (d > step) return (h + step) & 0xFF;
  if (d < -step) return (h - step) & 0xFF;
  return target & 0xFF;
}
// Flies along a heading at `speed` (in 1/16 px a frame).
void fly_heading(Enemy& e, int h, int speed) {
  e.vx = fx(isin(((h + 0x40) & 0xFF) << 4) * speed);
  e.vy = fx(isin((h & 0xFF) << 4) * speed);
}
// Flies straight at a point at `speed` (in 1/16 px a frame).
void aim_at(Enemy& e, int tx, int ty, int speed) {
  const int a = iatan2(ty - py(e), tx - px(e));
  e.vx = fx(icos(a) * speed);
  e.vy = fx(isin(a) * speed);
}

// ---------------------------------------------------------------------------
// Skelerang (decomp: src/st/e_skelerang.h): Marble Gallery's boomerang
// skeleton. It sits slumped until Alucard comes within 128 px on the side it
// faces (its parameter: 1 faces right), wakes, and throws its two boomerangs
// three times over, catching them each time; then it bounces three times
// and throws again while Alucard is within 144 px on that side, or slumps.
// Whenever its step number is odd and Alucard is within 80 px across and
// 32 up or down, it cowers, low, until he is 80 px across or 48 up or down
// away, then gets up.
// Each boomerang starts off one going up and one down, then steers (3/256
// of a turn a frame) at 3 px a frame toward where Alucard stood when it was
// thrown; once there, or after 48 frames, it steers back (4/256 a turn) to
// the skeleton, which catches it within 6 px. It hurts on touch and can't
// be struck. The skeleton keeps that spot in aux_x/aux_y (the original's
// extra entity); its boomerangs share its tag.
// Beaten upright, it flies apart in eight burning pieces; cowering, it just
// bursts. Its tables are NO0.BIN's (enemy.skelerang_*).

const GameTable<int16_t> kSkelerangFeet("enemy.skelerang_feet", 8);
const GameTable<std::array<int, 2>> kSkelerangBurst("enemy.skelerang_burst", 9);
const GameTable<uint8_t> kSkelerangWake("enemy.skelerang_wake", 20);
const GameTable<uint8_t> kSkelerangBounce("enemy.skelerang_bounce", 18);
const GameTable<uint8_t> kSkelerangThrow("enemy.skelerang_throw", 52);
const GameTable<uint8_t> kSkelerangCatch("enemy.skelerang_catch", 4);
const GameTable<uint8_t> kSkelerangDuck("enemy.skelerang_duck", 18);
const GameTable<uint8_t> kSkelerangRise("enemy.skelerang_rise", 18);
const GameTable<uint8_t> kSkelerangShiver("enemy.skelerang_shiver", 6);

namespace boomerang_skeleton {

// Step numbers: their oddness matters (it cowers from the odd ones).
enum Step {
  SETUP = 0, SETTLE = 1, SLUMPED = 3, THROWING = 4, WAKING = 5, AWAIT = 6, CATCHING = 7,
  COWERING = 8, BOUNCING = 9, BURST_LOW = 10, BURST = 12, PIECE = 14,
};
// The boomerang's steps.
enum Rang { RANG_SETUP, RANG_READY, RANG_OUT, RANG_HELD, RANG_BREAK };

constexpr int kFrameLow = 39;  // frames past this are its crouched ones

void look(Enemy& e, const EnemyContext& c, int enemy_id) {
  const auto* in = c.init_for(enemy_id);
  e.anim_set = in ? in->at(0) : OVL | 4;
  e.palette = in ? in->at(3) : 0;
  e.frame = in ? in->at(1) : 1;
}

bool facing_player(const Enemy& e, const EnemyContext& c) { return !(side(e, c) & 1) == e.flip; }

void boom_at(EnemyContext& c, const Enemy& e, int kind, int dx, int dy) {
  Enemy x = child(e, EnemyKind::Explosion);
  x.params = kind;
  set_px(x, px(e) + dx);
  set_py(x, py(e) + dy);
  spawn(c, x);
}

void break_apart(Enemy& e, EnemyContext& c) {
  for (int k = 0; k < 8; ++k) {
    Enemy p = child(e, EnemyKind::SkelerangPiece);
    p.anim_set = e.anim_set;
    p.palette = e.palette;
    p.frame = 44 + k;
    p.params = k;
    p.flags = eflag::DESTROY_OFF;
    const int across = c.rnd() & 3;
    p.vx = fx_from_int(!(side(e, c) & 1) ? -across : across);
    p.vy = fx_from_int(-2 - (c.rnd() & 3));
    p.timer = 16;
    spawn(c, p);
  }
  boom_at(c, e, 2, 0, 0);
  e.gone = true;
}

void set_box(Enemy& e) {
  const bool low = e.frame > kFrameLow;
  e.off_back = low ? -1 : 0;
  e.off_y = low ? 16 : 2;
  e.half_w = low ? 8 : 5;
  e.half_h = low ? 8 : 21;
}

}  // namespace boomerang_skeleton

void update_skelerang(Enemy& e, EnemyContext& c) {
  using namespace boomerang_skeleton;
  if ((e.step & 1) && dist_y(e, c) < 32 && dist_x(e, c) < 80) set_step(e, COWERING);
  if (e.defeated && e.step < BURST_LOW) {
    e.hitbox_state = 0;
    c.sfx_at(sfx::SKELETON_DEATH_C, px(e) - c.cam_x, py(e) - c.cam_y);
    if (c.everyone)
      for (Enemy& o : *c.everyone)
        if (o.kind == EnemyKind::SkelerangRang && o.tag == e.tag && !o.gone) o.step = RANG_BREAK;
    set_step(e, e.frame > kFrameLow ? BURST_LOW : BURST);
  }
  switch (e.step) {
    case SETUP:
      look(e, c, 0x0B);
      e.flip = e.params != 0;
      e.aux_x = e.x;
      e.aux_y = e.y;
      e.step = SETTLE;
      break;
    case SETTLE:
      if (collision3(e, c, kSkelerangFeet) & 1) set_step(e, SLUMPED);
      break;
    case SLUMPED:
      e.frame = 1;
      if (!((py(e) - c.cam_y) & 0x100) && dist_x(e, c) < 128 && facing_player(e, c)) set_step(e, WAKING);
      break;
    case WAKING:
      if (!animate(e, kSkelerangWake)) set_step(e, THROWING);
      break;
    case THROWING:
      if (!animate(e, kSkelerangThrow)) set_step(e, AWAIT);
      if (e.frame == 30) {  // the throw
        c.sfx_at(sfx::THROW_WEAPON_SWISHES, px(e) - c.cam_x, py(e) - c.cam_y);
        e.aux_x = fx_from_int(c.player_x);
        e.aux_y = fx_from_int(c.player_y);
        if (c.everyone)
          for (Enemy& o : *c.everyone)
            if (o.kind == EnemyKind::SkelerangRang && o.tag == e.tag && !o.gone) {
              o.x = fx_from_int(px(e));
              o.y = fx_from_int(py(e));
              o.frame = 43;
              ++o.step;
            }
      }
      break;
    case AWAIT: {
      int held = 0, rangs = 0;
      if (c.everyone)
        for (Enemy& o : *c.everyone)
          if (o.kind == EnemyKind::SkelerangRang && o.tag == e.tag && !o.gone) {
            ++rangs;
            held += o.step == RANG_HELD;
          }
      if (rangs == 2 && held == 2) {
        for (Enemy& o : *c.everyone)
          if (o.kind == EnemyKind::SkelerangRang && o.tag == e.tag && !o.gone) o.step = RANG_READY;
        set_step(e, CATCHING);
      }
      break;
    }
    case CATCHING:
      if (!animate(e, kSkelerangCatch)) {
        if (++e.cycle > 2) set_step(e, BOUNCING);
        else set_step(e, THROWING);
      }
      break;
    case BOUNCING:
      if (e.step_s == 0) {
        e.cycle = 0;
        e.step_s = 1;
      }
      if (!animate(e, kSkelerangBounce)) ++e.cycle;
      if (e.cycle == 3) {
        e.cycle = 0;
        const bool again = dist_x(e, c) < 144 && dist_y(e, c) < 144 && facing_player(e, c);
        set_step(e, again ? THROWING : SLUMPED);
      }
      break;
    case COWERING:
      if (e.step_s == 0) {
        if (!animate(e, kSkelerangDuck)) {
          e.pose = e.pose_timer = 0;
          e.step_s = 1;
        }
      } else if (e.step_s == 1) {
        animate(e, kSkelerangShiver);
        if (dist_x(e, c) > 80 || dist_y(e, c) > 48) {
          e.pose = e.pose_timer = 0;
          e.step_s = 2;
        }
      } else if (!animate(e, kSkelerangRise)) {
        set_step(e, BOUNCING);
      }
      break;
    case BURST_LOW:
      boom_at(c, e, 2, 0, 24);
      e.gone = true;
      return;
    case BURST:
      break_apart(e, c);
      return;
  }
  set_box(e);
}

void update_skelerang_piece(Enemy& e, EnemyContext& c) {
  move(e);
  e.vy += FX(0.1875);
  if (--e.timer > 0) return;
  const auto& at = kSkelerangBurst[size_t(std::clamp(e.params, 0, 8))];
  boomerang_skeleton::boom_at(c, e, 0, e.flip ? -at[0] : at[0], at[1]);
  e.gone = true;
}

void update_skelerang_rang(Enemy& e, EnemyContext& c) {
  using namespace boomerang_skeleton;
  Enemy* owner = partner(c, e, EnemyKind::Skelerang);
  if (!owner && e.step != RANG_BREAK) { e.gone = true; return; }
  switch (e.step) {
    case RANG_SETUP:
      look(e, c, 0x0C);
      e.frame = 0;
      e.hitbox_state = 0;
      e.step = RANG_READY;
      break;
    case RANG_READY:
      e.x = fx_from_int(px(*owner));
      e.y = fx_from_int(py(*owner));
      e.hitbox_state = 0;
      e.frame = 0;
      e.step_s = 0;
      e.timer = 48;
      e.turn = e.params ? 0 : 0x80;  // one sets off up, the other down
      break;
    case RANG_OUT: {
      e.hitbox_state = 1;
      move(e);
      e.rotate += 0x100;
      if (e.timer == 0) e.step_s = 1;
      else --e.timer;
      const int tx = e.step_s ? px(*owner) : fx_floor(owner->aux_x);
      const int ty = e.step_s ? py(*owner) : fx_floor(owner->aux_y);
      const int want = (heading_to(tx - px(e), ty - py(e)) + 0x40) & 0xFF;  // 0 up, as it steers
      e.turn = steer(e.turn, want, e.step_s + 3);
      e.vx = fx(isin(e.turn << 4) * 48);
      e.vy = fx(-icos(e.turn << 4) * 48);
      if (std::abs(tx - px(e)) < 6 && std::abs(ty - py(e)) < 6) {
        c.sfx_at(sfx::SKELERANG_CATCH, px(e) - c.cam_x, py(e) - c.cam_y);
        ++e.step_s;
      }
      if (e.step_s == 2) e.step = RANG_HELD;
      break;
    }
    case RANG_HELD:
      e.hitbox_state = 0;
      e.rotate = 0x200;
      break;
    case RANG_BREAK:
      boom_at(c, e, 1, 0, 0);
      e.gone = true;
      break;
  }
}

// ---------------------------------------------------------------------------
// Ghost (decomp: src/st/no0/e_ghost.c, EntityGhostEnemy): Marble Gallery's
// flaming ghost, made by the ghost spawner (Game::update_ghost_spawners).
// It fades in harmless, facing Alucard, then flickers after him: each frame
// it turns at most 16/4096 of a turn toward him and speeds up by 1/64 px a
// frame to 3/4 px; whenever its box meets something it is thrown back at
// that full speed. It turns to face him each time its flicker comes round.
// Beaten, it howls and bursts.

const GameTable<uint8_t> kGhostFadeIn("enemy.ghost_fade_in", 14);
const GameTable<uint8_t> kGhostFlicker("enemy.ghost_flicker", 6);

namespace ghost {
enum Step { SETUP, FACE, FADE_IN, CHASE };

// The angle `from` turned toward `to` by at most `most` (4096 a turn), the
// way the US game does it (angles kept unwrapped, as 16-bit numbers).
int turn_at_most(int from, int to, int most) {
  // Which way round is shorter decides the sign of the step; arriving
  // within one step snaps straight onto the target angle.
  const unsigned diff = unsigned(to - from) & 0xFFFF;
  const bool anticlockwise = (diff & 0x800) != 0;
  const unsigned left_to_go = anticlockwise ? (0x800 - diff) & 0x7FF : diff;
  const int step = anticlockwise ? -most : most;
  return left_to_go > unsigned(most) ? int(uint16_t(from + step)) : to;
}
}  // namespace ghost

void update_ghost(Enemy& e, EnemyContext& c) {
  using namespace ghost;
  if (e.defeated) {
    c.sfx_at(sfx::GHOST_ENEMY_HOWL, px(e) - c.cam_x, py(e) - c.cam_y);
    Enemy x = child(e, EnemyKind::Explosion);
    x.params = 1;
    spawn(c, x);
    e.gone = true;
    return;
  }
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(0x9C);
      e.anim_set = in ? in->at(0) : OVL | 6;
      e.palette = in ? in->at(3) : 0;
      e.frame = in ? in->at(1) : 1;
      e.off_back = 1;
      e.off_y = -1;
      e.hitbox_state = 0;
      [[fallthrough]];
    }
    case FACE:
      face_player(e, c);
      e.step = FADE_IN;
      break;
    case FADE_IN:
      if (!animate(e, kGhostFadeIn)) {
        e.hitbox_state = 7;
        set_step(e, CHASE);
      }
      break;
    case CHASE: {
      if (!animate(e, kGhostFlicker)) face_player(e, c);
      move(e);
      e.turn = turn_at_most(e.turn, iatan2(c.player_y - py(e), c.player_x - px(e)), 16);
      const int speed = e.timer;  // 16.16 px a frame
      e.vx = fx(int64_t(speed) * icos(e.turn) >> 12);
      e.vy = fx(int64_t(speed) * isin(e.turn) >> 12);
      e.timer = std::min(speed + FX(1.0 / 64), FX(0.75));
      if (e.hit_flags) e.timer = -FX(0.75);
      break;
    }
  }
}

// ---------------------------------------------------------------------------
// Flea Man (decomp: src/st/e_flea_man.h): a hopping imp. It stands, facing
// Alucard, until he is within 96 px across and 64 up or down; from then on,
// each time it lands it leaps again, picking one of five leaps (the stage's
// table) by his distance and a roll: near (under 80 px), mostly short hops
// at him with some high and some back; middle (to 127 px), mostly at him or
// away depending on whether they face the same way; far, a long leap.
// Struck when it lands, it leaps back. In the air its picture follows its
// rise and fall; it bumps its head on ceilings and stops at walls.
// Parameter 1: one drifting slowly far behind (priority 0), never landing.

const GameTable<int32_t> kFleaLeapVx("enemy.flea_leap_vx", 5);
const GameTable<int32_t> kFleaLeapVy("enemy.flea_leap_vy", 5);
const GameTable<uint8_t> kFleaStand("enemy.flea_stand", 10);
const GameTable<int16_t> kFleaFeet("enemy.flea_feet", 8);
const GameTable<int16_t> kFleaHead("enemy.flea_head", 6);
const GameTable<int16_t> kFleaSides("enemy.flea_sides", 4);

namespace flea {
enum Step { SETUP, WAIT, DRIFT, LEAP, AIRBORNE };
enum Leap { HOP_AT, HIGH, HOP_BACK, STRAIGHT_UP, LONG };

int choose_leap(const Enemy& e, EnemyContext& c) {
  if (e.hit_flags) return HOP_BACK;  // TODO(verify): the original reads its hitParams (1-3)
  const int roll = c.rnd() & 7;
  const int gap = dist_x(e, c);
  if (gap < 0x50) {
    if (roll < 2) return STRAIGHT_UP;
    if (roll == 2) return HOP_BACK;
    if (roll == 3) return HIGH;
    return HOP_AT;
  }
  if (gap < 0x80) {
    if (roll == 0) return STRAIGHT_UP;
    if (roll == 1) return HOP_BACK;
    if (roll == 2) return HOP_AT;
    return (e.flip != c.player_facing_left) ? HOP_AT : HIGH;
  }
  return LONG;
}

// Rising, its head meets a ceiling: pushed down out of it.
void bump_head(Enemy& e, const EnemyContext& c) {
  if (e.vy >= 0) return;
  int x = px(e), y = py(e);
  for (int i = 0; i < 3; ++i) {
    x += kFleaHead[size_t(i * 2)];
    y += kFleaHead[size_t(i * 2 + 1)];
    const Collider k = col(c, x, y);
    if (k.effects & fx_bits::SOLID) {
      set_py(e, py(e) + k.bottom);
      return;
    }
  }
}
}  // namespace flea

void update_flea_man(Enemy& e, EnemyContext& c) {
  using namespace flea;
  if (e.defeated) {
    c.sfx_at(sfx::SMALL_FLAME_IGNITE, px(e) - c.cam_x, py(e) - c.cam_y);
    Enemy x = child(e, EnemyKind::Explosion);
    x.params = 1;
    spawn(c, x);
    e.gone = true;
    return;
  }
  if (e.delay > 0) {  // the original's unk7C: frames it can't be touched
    --e.delay;
    e.hitbox_state = 0;
  } else {
    e.hitbox_state = 19;
  }
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(0x28);
      e.anim_set = in ? in->at(0) : OVL | 15;
      e.palette = in ? in->at(3) : 0;
      e.frame = 16;
      if (e.params & 1) {
        e.flip = true;
        e.vx = 0x140;
        e.vy = 0xA0;
        e.step = DRIFT;
      } else {
        e.step = WAIT;
      }
      break;
    }
    case WAIT:
      animate(e, kFleaStand);
      face_player(e, c);
      if (dist_x(e, c) < 0x60 && dist_y(e, c) < 0x40) e.step = LEAP;
      break;
    case DRIFT:
      e.z = 0;
      move(e);
      break;
    case LEAP: {
      face_player(e, c);
      const int leap = choose_leap(e, c);
      const fx vx = fx(kFleaLeapVx[size_t(leap)]);
      e.vx = e.flip ? -vx : vx;
      e.vy = fx(kFleaLeapVy[size_t(leap)]);
      if (leap == HIGH) c.sfx_at(sfx::BLIPS_C, px(e) - c.cam_x, py(e) - c.cam_y);
      else if (leap == HOP_AT || leap == HOP_BACK) c.sfx_at(sfx::BLIPS_D, px(e) - c.cam_x, py(e) - c.cam_y);
      e.step = AIRBORNE;
      break;
    }
    case AIRBORNE:
      e.frame = (e.vy > -FX(0.25) && e.vy < FX(0.25)) ? 19 : e.vy < 0 ? 20 : 18;
      if (collision3(e, c, kFleaFeet) & 1) e.step = LEAP;
      bump_head(e, c);
      field_collision(e, c, kFleaSides, 2);
      break;
  }
}

// ---------------------------------------------------------------------------
// Flea Armor (decomp: src/st/e_flea_armor.h): a flea man in a suit of armour.
// It drops to the floor, then stands bobbing and facing Alucard until he is
// within 112 px across. Then it springs forward and, once down, runs at him
// 2 px a frame, kicking up dust every 4 frames; now and then (1 in 32) it
// hops while running. Within 64 px of him, or at a wall (it turns) or a
// ledge, it leaps: either a low one at a quarter of the speed, or a high one.
// It stops at walls and ceilings; falling, it swings its weapon (the hitbox
// shows on picture 9). Beaten, the armour bursts into six pieces and the
// flea man inside goes on as a Flea Man.

const GameTable<uint8_t> kFleaArmorStand("enemy.flea_armor_stand", 10);
const GameTable<uint8_t> kFleaArmorRun("enemy.flea_armor_run", 8);
const GameTable<int16_t> kFleaArmorFeet("enemy.flea_armor_feet", 8);
const GameTable<int16_t> kFleaArmorWalk("enemy.flea_armor_walk", 4);
const GameTable<int32_t> kFleaArmorBurst("enemy.flea_armor_burst", 12);  // (vx, vy) of each piece
const GameTable<int16_t> kFleaArmorReachAt("enemy.flea_armor_reach_at", 4);  // (x, y): none, swinging
const GameTable<int16_t> kFleaArmorReachSize("enemy.flea_armor_reach_size", 4);

namespace flea_armor {
enum Step { SETUP, DROP, STAND, RUN, LEAP, BURST = 8 };
constexpr fx kRun = FX(2.0);
fx ahead(const Enemy& e, fx speed) { return e.flip ? speed : -speed; }

// Struck down: a Flea Man takes its place where it stood, its stats its own.
void shed(Enemy& e, EnemyContext& c) {
  c.sfx_at(sfx::FLEA_ARMOR_EXPLODE, px(e) - c.cam_x, py(e) - c.cam_y);
  for (int i = 0; i < 6; ++i) {
    Enemy p = child(e, EnemyKind::FleaArmorPiece);
    p.anim_set = e.anim_set;
    p.palette = e.palette;
    p.blend = e.blend;
    p.frame = 10 + i;
    const fx vx = fx(kFleaArmorBurst[size_t(i * 2)]);
    p.vx = e.flip ? vx : -vx;
    p.vy = fx(kFleaArmorBurst[size_t(i * 2 + 1)]);
    p.spin = i == 5;  // the original turns only the last piece it makes
    p.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
    p.hitbox_state = 0;
    p.step = 1;  // falling (so the camera's limits apply)
    spawn(c, p);
  }
  Enemy x = child(e, EnemyKind::Explosion);
  x.params = 1;
  spawn(c, x);

  Enemy m = e;
  if (c.defs) {
    const auto it = c.defs->find("flea_man");
    if (it != c.defs->end()) {
      m = make_enemy(it->second, 0, 0);
      m.x = e.x;
      m.y = e.y;
      m.flip = e.flip;
      m.object = e.object;
      m.z = e.z;
    }
  }
  m.kind = EnemyKind::FleaMan;
  m.defeated = false;
  m.blend = 0;
  m.vx = 0;
  m.step = 0;
  m.delay = 16;  // can't be touched for its first 16 frames
  m.reach = Rect{};
  e = m;
}
}  // namespace flea_armor

void update_flea_armor(Enemy& e, EnemyContext& c) {
  using namespace flea_armor;
  // In the Long Library it falls at once when the Lesser Demon's fight begins.
  if (c.lib_fight && (*c.lib_fight & lib_fight::ON)) e.defeated = true;
  if (e.defeated && e.step < BURST) return shed(e, c);
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(0x29);
      e.anim_set = in ? in->at(0) : OVL | 13;
      e.palette = in ? in->at(3) : 0;
      e.frame = in ? in->at(1) : 1;
      e.blend = blend_mode::ADD;
      e.step = DROP;
      break;
    }
    case DROP:
      if (collision3(e, c, kFleaArmorFeet) & 1) e.step = STAND;
      break;
    case STAND:
      animate(e, kFleaArmorStand);
      face_player(e, c);
      if (dist_x(e, c) < 112) {
        e.vx = ahead(e, kRun);
        e.vy = FX(-0.5);
        e.timer = 0;
        e.pose = e.pose_timer = 0;
        e.step = RUN;
      }
      break;
    case RUN:
      if (e.vy == 0 && e.timer) {
        animate(e, kFleaArmorRun);
        const int met = collision2(e, c, kFleaArmorWalk);
        if (++e.timer2 % 4 == 0) {
          spawn_explosion_variants(c, e, 1, 1, 0, 16, 3, e.flip ? -2 : 2);
          e.timer2 = 0;
        }
        bool leap = false;
        if ((c.rnd() & 0x1F) == 0) {
          e.timer = 0;
          e.vy = FX(-2.0);
        } else if (dist_x(e, c) < 64) {
          leap = true;
        }
        if (met & 0x80) {
          if (met & 0xF) e.flip = !e.flip;
          leap = true;
        }
        if (leap) {
          e.pose = e.pose_timer = 0;
          e.step_s = 0;
          e.step = LEAP;
        }
      } else if (collision3(e, c, kFleaArmorFeet) & 1) {
        e.vx = ahead(e, kRun);
        e.timer = 1;
      }
      break;
    case LEAP: {
      if (e.step_s == 0) {
        e.vx = ahead(e, kRun);
        if (c.rnd() & 1) {
          e.vy = FX(-3.5);
          e.vx /= 4;
          c.sfx_at(sfx::STOMP_HARD_E, px(e) - c.cam_x, py(e) - c.cam_y);
        } else {
          e.vy = FX(-7.0);
          c.sfx_at(sfx::STOMP_HARD_D, px(e) - c.cam_x, py(e) - c.cam_y);
        }
        e.sub = 0;  // the swing's sound not yet made
        e.step_s = 1;
      }
      // A wall 16 px ahead stops it going on; one 16 px above that, rising.
      const int fx_ = px(e) + (e.vx > 0 ? 16 : e.vx < 0 ? -16 : 0);
      if (col(c, fx_, py(e)).effects & fx_bits::SOLID) e.vx = 0;
      if (e.vy < 0 && (col(c, fx_, py(e) - 16).effects & fx_bits::SOLID)) e.vy = 0;
      if (collision3(e, c, kFleaArmorFeet) & 1) {
        e.step_s = 0;
        e.step = STAND;
        break;
      }
      if (e.vy < 0) e.frame = 7;
      if (e.vy > FX(-0.0625)) {
        e.frame = 8;
        if (!e.sub) {
          c.sfx_at(sfx::BONE_THROW, px(e) - c.cam_x, py(e) - c.cam_y);
          e.sub = 1;
        }
      }
      if (e.vy > FX(0.0625)) e.frame = 9;
      break;
    }
  }
  // Its weapon's hitbox follows the picture (out only on picture 9).
  const size_t k = e.frame == 9 ? 2 : 0;
  const int w = kFleaArmorReachSize[k], h = kFleaArmorReachSize[k + 1];
  if (w > 0 && h > 0 && (e.hitbox_state & 1)) {
    const int cx = px(e) + (e.flip ? -kFleaArmorReachAt[k] : kFleaArmorReachAt[k]);
    const int cy = py(e) + kFleaArmorReachAt[k + 1];
    e.reach = Rect{cx - w, cy - h, w * 2, h * 2};
  } else {
    e.reach = Rect{};
  }
}

void update_flea_armor_piece(Enemy& e) {
  move(e);
  if (e.spin) e.rotate += 0x100;  // 22.5 degrees a frame
  e.vy += FX(0.25);
}

// ---------------------------------------------------------------------------
// Dhuron (decomp: src/st/lib/e_dhuron.c): a headless swordsman. It drops to
// the floor and turns to face Alucard; once he is within 112 px across it
// strides (2.5 px a frame, pausing at the ends of each stride), toward him,
// or away when he is nearer than 80 px. At the end of each stride it turns
// to him again: under 64 px it slashes (lunging at 3 px a frame as the
// blade comes round). Over 80 px off, in the room's top 256 px, it may (1
// in 8) raise its sword and call lightning down into it: from then on its
// colours flicker, its blade does twice the damage and strikes with thunder
// instead of cutting, and its slashes become a flurry of up to eight that
// ends when he gets behind it or more than 96 px off. Beaten, it falls
// apart in seven pieces that burst a moment later (its head bounces).

const GameTable<int16_t> kDhuronFeet("enemy.dhuron_feet", 8);
const GameTable<int16_t> kDhuronWalk("enemy.dhuron_walk", 4);
const GameTable<uint8_t> kDhuronStride("enemy.dhuron_stride", 24);
const GameTable<uint8_t> kDhuronSlash("enemy.dhuron_slash", 32);
const GameTable<uint8_t> kDhuronSummon("enemy.dhuron_summon", 30);
const GameTable<uint8_t> kDhuronChargedRaise("enemy.dhuron_charged_raise", 16);
const GameTable<uint8_t> kDhuronChargedSwing("enemy.dhuron_charged_swing", 26);
const GameTable<uint8_t> kDhuronChargedEnd("enemy.dhuron_charged_end", 12);
const GameTable<int8_t> kDhuronBodyBoxes("enemy.dhuron_body_boxes", 24);   // (x, y, half w, half h)
const GameTable<uint8_t> kDhuronBodyBoxOf("enemy.dhuron_body_box_of", 28); // by picture
const GameTable<int8_t> kDhuronSwordBoxes("enemy.dhuron_sword_boxes", 24);
const GameTable<uint8_t> kDhuronSwordBoxOf("enemy.dhuron_sword_box_of", 28);
const GameTable<int16_t> kDhuronPieces("enemy.dhuron_pieces", 42);  // vx, vy (16.16, low half first), turn, life
const GameTable<uint8_t> kDhuronGlow("enemy.dhuron_glow", 18);

namespace dhuron {
enum Step { SETUP, DROP, WATCH, STRIDE, SLASH, SUMMON, FLURRY, DEAD = 8 };
constexpr int kId = 0x92;
// Notes it keeps: `cycle` the way it strides (1 right), `sub` its sword
// charged, `timer` a countdown.
void face(Enemy& e, const EnemyContext& c) { face_player(e, c); }
fx toward(const Enemy& e, fx speed) { return e.cycle ? speed : -speed; }

void look(Enemy& e, const EnemyContext& c) {
  const auto* in = c.init_for(kId);
  e.anim_set = in ? in->at(0) : OVL | 3;
  e.palette = in ? in->at(3) : 0;
}

void boxes(Enemy& e) {
  const int f = std::clamp(e.frame, 0, 27);
  const size_t b = size_t(kDhuronBodyBoxOf[size_t(f)]) * 4;
  e.off_back = kDhuronBodyBoxes[b];
  e.off_y = kDhuronBodyBoxes[b + 1];
  e.half_w = kDhuronBodyBoxes[b + 2];
  e.half_h = kDhuronBodyBoxes[b + 3];
  const size_t k = size_t(kDhuronSwordBoxOf[size_t(f)]) * 4;
  const int w = kDhuronSwordBoxes[k + 2], h = kDhuronSwordBoxes[k + 3];
  if (w > 0 && h > 0 && (e.hitbox_state & 1)) {
    const int cx = px(e) + (e.flip ? -kDhuronSwordBoxes[k] : kDhuronSwordBoxes[k]);
    const int cy = py(e) + kDhuronSwordBoxes[k + 1];
    e.reach = Rect{cx - w, cy - h, w * 2, h * 2};
  } else {
    e.reach = Rect{};
  }
}

void fall_apart(Enemy& e, EnemyContext& c) {
  e.hitbox_state = 0;
  for (int i = 0; i < 7; ++i) {
    Enemy p = child(e, EnemyKind::DhuronPiece);
    p.params = i;
    p.hitbox_state = 0;
    p.half_w = p.half_h = 0;
    p.flags = eflag::KEEP_ALIVE;
    spawn(c, p);
  }
  Enemy x = child(e, EnemyKind::Explosion);
  x.params = 3;
  spawn(c, x);
  c.sfx_at(sfx::SKELETON_DEATH_A, px(e) - c.cam_x, py(e) - c.cam_y);
  e.gone = true;
}
}  // namespace dhuron

namespace dhuron {
// One stride toward (or away from) Alucard; at its end, what next.
void stride(Enemy& e, EnemyContext& c) {
  if (!e.step_s) {
    face(e, c);
    const bool too_close = dist_x(e, c) < 0x50;
    e.cycle = too_close ? !e.flip : e.flip;  // backs off when he's too close
    e.step_s = 1;
  }
  const bool planted = e.frame == 1 || e.frame == 6;
  if (planted) e.vx = 0;
  collision2(e, c, kDhuronWalk);
  if (!animate(e, kDhuronStride)) {  // a stride done
    face(e, c);
    e.cycle = e.flip;
    const int gap = dist_x(e, c);
    const bool may_call = !e.sub && py(e) < 0x100 && gap > 0x50;
    if (may_call && (c.rnd() & 7) == 0) set_step(e, SUMMON);
    else if (gap < 0x40) set_step(e, e.sub ? FLURRY : SLASH);
  }
  e.vx = toward(e, FX(2.5));
}

// A slash: it stops, then lunges as the blade comes round.
void slash(Enemy& e, EnemyContext& c) {
  if (!e.step_s) { e.vx = 0; e.step_s = 1; }
  const bool done = !animate(e, kDhuronSlash);
  if (done) {
    set_step(e, STRIDE);
    e.pose = 6;  // back into its stride part way
  }
  collision2(e, c, kDhuronWalk);
  e.vx -= e.vx / 16;
  if (e.pose != 5) return;
  e.vx = toward(e, FX(3.0));
  if (e.pose_timer == 0) c.sfx_at(sfx::BONE_SWORD_SWISH_B, px(e) - c.cam_x, py(e) - c.cam_y);
}

// Charged: sword up, then swing after swing until he gets behind it, gets
// away, or eight are spent; then the sword comes down.
void flurry(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      if (animate(e, kDhuronChargedRaise)) break;
      e.timer = 8;
      set_sub(e, 1);
      break;
    case 1: {
      if (!animate(e, kDhuronChargedSwing)) {
        --e.timer;
        const bool he_is_behind = (side(e, c) & 1) == int(e.flip);
        if (he_is_behind || dist_x(e, c) > 0x60 || e.timer == 0) set_sub(e, 2);
      }
      if (e.pose == 6 && e.pose_timer == 0) c.sfx_at(sfx::BONE_SWORD_SWISH_B, px(e) - c.cam_x, py(e) - c.cam_y);
      break;
    }
    default:
      if (!animate(e, kDhuronChargedEnd)) set_step(e, STRIDE);
      break;
  }
}

// Sword raised, the lightning called down into it; 32 frames on, charged.
void summon(Enemy& e, EnemyContext& c) {
  if (e.step_s == 1) {
    if (--e.timer) return;
    e.sub = 1;
    e.bite_damage *= 2;  // its blade: thunder instead of a cut, twice as hard
    e.bite_element = (std::max(e.bite_element, 0) | 0x4000) & ~0x40;
    e.blend = blend_mode::ADD;
    set_step(e, STRIDE);
    return;
  }
  if (!animate(e, kDhuronSummon)) {
    e.timer = 0x20;
    e.step_s = 1;
  }
  if (e.pose != 10 || e.pose_timer) return;
  c.sfx_at(sfx::THUNDER_B, px(e) - c.cam_x, py(e) - c.cam_y);
  Enemy b = child(e, EnemyKind::DhuronBolt);
  b.z = e.z - 1;
  b.hitbox_state = 0;
  b.half_w = b.half_h = 0;
  b.flags = eflag::KEEP_ALIVE;
  b.anchor = e.object;
  spawn(c, b);
}
}  // namespace dhuron

void update_dhuron(Enemy& e, EnemyContext& c) {
  using namespace dhuron;
  if (e.defeated && e.step < DEAD) return fall_apart(e, c);
  if (e.step == SETUP) {
    look(e, c);
    e.frame = 1;
    e.step = DROP;
  } else if (e.step == DROP) {
    if (collision3(e, c, kDhuronFeet) & 1) set_step(e, WATCH);
  } else if (e.step == WATCH) {
    face(e, c);
    if (dist_x(e, c) < 0x70) set_step(e, STRIDE);
  } else if (e.step == STRIDE) {
    stride(e, c);
  } else if (e.step == SLASH) {
    slash(e, c);
  } else if (e.step == FLURRY) {
    flurry(e, c);
  } else if (e.step == SUMMON) {
    summon(e, c);
  }
  if (e.sub) e.palette = (c.timer & 2) ? 0x201 : 0x202;  // charged: flickering
  boxes(e);
}

void update_dhuron_piece(Enemy& e, EnemyContext& c) {
  const size_t k = size_t(std::clamp(e.params, 0, 6)) * 6;
  if (e.step == 0) {
    dhuron::look(e, c);
    e.frame = 0x1B + e.params;
    e.z += e.params;
    const fx vx = fx(uint16_t(kDhuronPieces[k]) | (int32_t(kDhuronPieces[k + 1]) << 16));
    e.vx = e.flip ? vx : -vx;
    e.vy = fx(uint16_t(kDhuronPieces[k + 2]) | (int32_t(kDhuronPieces[k + 3]) << 16));
    e.life = kDhuronPieces[k + 5];
    e.step = 1;
    return;
  }
  if (e.life <= 0) return burst_into_flame(e);
  move(e);
  e.vy += FX(2.5 / 16);
  e.rotate += kDhuronPieces[k + 4];
  if (--e.life <= 0) {  // it bursts: heard now, seen from the next frame on
    c.sfx_at(sfx::SMALL_FLAME_IGNITE, px(e) - c.cam_x, py(e) - c.cam_y);
    return;
  }
  if (e.params == 6) {  // the head bounces off the floor
    const Collider k2 = col(c, px(e), py(e) + 4);
    if (k2.effects) {
      c.sfx_at(sfx::SKULL_KNOCK_A, px(e) - c.cam_x, py(e) - c.cam_y);
      set_py(e, py(e) + k2.top);
      e.vy = -e.vy;
      e.vy -= e.vy / 4;
    }
  }
}

// The Dhuron's lightning: a strip of quads, one more a frame, from the
// screen's top down to just in front of its neck. Every 4 frames (2 when
// within 64 px) it aims again, turning a quarter (a half, when near) of the
// way there each frame; far off it also jinks by up to 0x180 either way. It
// gives up after 40 pieces. Arrived, the strip goes and a blue glow rises
// off the Dhuron's chest and fades.
void update_dhuron_bolt(Enemy& e, EnemyContext& c) {
  Enemy* owner = nullptr;
  if (c.everyone)
    for (Enemy& o : *c.everyone)
      if (!o.gone && o.kind == EnemyKind::Dhuron && o.object == e.anchor && o.step != dhuron::DEAD) { owner = &o; break; }
  if (!owner) { e.gone = true; return; }
  constexpr int kPieces = 40;
  switch (e.step) {
    case 0: {
      // The first edge: a point at the screen's top over it.
      const int x = px(e), y = c.cam_y;
      e.path = {x, y, x, y - 16};
      e.turn = 0xC00;  // straight down
      e.timer = 0;
      e.step = 1;
      break;
    }
    case 1: {
      const size_t n = e.path.size();
      const int ex = e.path[n - 4], ey = e.path[n - 3];
      int dx = px(*owner) + (owner->flip ? -7 : 7) - ex;
      int dy = py(*owner) - 0x30 - ey;
      if (std::abs(dx) < 8 && std::abs(dy) < 8) { e.step = 2; break; }
      const bool near = std::abs(dx) < 0x40 && std::abs(dy) < 0x40;
      if (!e.timer) {
        e.timer = near ? 2 : 4;
        e.spin = turn_between(e.turn, iatan2(-dy, dx)) / (near ? 2 : 4);
      }
      int a = e.turn + e.spin;
      if (!near) a += 0x180 - ((c.rnd() & 3) << 8);
      a &= 0xFFF;
      if (int(n / 4) >= kPieces) { e.step = 2; break; }
      e.turn = a;
      // The next edge: 12 px on along the heading, 16 px across it.
      const int nx = ex + (icos(a) * 12 >> 12), ny = ey - (isin(a) * 12 >> 12);
      const int b = a - 0x400;
      e.path.push_back(nx);
      e.path.push_back(ny);
      e.path.push_back(nx + (icos(b) * 16 >> 12));
      e.path.push_back(ny - (isin(b) * 16 >> 12));
      --e.timer;
      break;
    }
    case 2:
      e.path.clear();
      owner->sub = 1;  // it glows charged now; its blade is doubled when its own count runs out
      e.x = owner->x;
      e.y = fx_from_int(py(*owner) + 0x18);
      e.scale_y = 0x180;
      e.opacity = 0x80;
      e.blend = blend_mode::QUARTER;
      e.palette = 0x8000 | 0x15B;  // filled blue
      e.anim_set = OVL | 4;
      e.frame = 0;
      e.pose = e.pose_timer = 0;
      e.step = 3;
      break;
    case 3:
      if (!animate(e, kDhuronGlow)) e.step = 4;
      break;
    case 4:
      e.y -= FX(0.25);
      e.opacity -= 8;
      if (e.opacity <= 0) e.gone = true;
      break;
  }
}

// ---------------------------------------------------------------------------
// Spellbook and Magic Tome (decomp: src/st/lib/e_spellbook_magic_tome.c):
// flying books, drawn as two halves of six faces each, turned in 3D and seen
// in perspective (a screen distance of 0x200). A book sleeps until Alucard
// is near (the spellbook: 64 px either way; the tome: 104 across, 96 up or
// down), then flies at the camera out of the distance and wakes. The
// spellbook drifts after him for 512 frames, turning at most 0x10 a frame
// and speeding up to 0.75 px a frame (struck, it is knocked back that fast);
// the tome makes a 96 frame dash, 2 px a frame straight across or up and
// down, whichever way he is further off. Both tumble slowly on the way, then
// turn to face him over 32 frames, open, cast their spell (which blooms out
// of the pages and fades), close, and go again. Beaten, a book spins,
// bursting and shedding pages, for 128 frames, then falls open.
//
// Gameplay reads one thing from the 3D: the point in the middle of the
// spine's foot, on screen, which the hitbox (halfway to it) and the spell
// (at it) follow.

const GameTable<int16_t> kBookPoints("enemy.book_points", 68);        // (x, y, z, pad) each
const GameTable<uint32_t> kBookFaces("enemy.book_faces", 48);         // corners of the 12 faces
const GameTable<uint8_t> kBookUvs("enemy.book_uvs", 80);              // (u0, v0, u1, v1) each
const GameTable<uint32_t> kSpellbookFaceUvs("enemy.spellbook_face_uvs", 12);
const GameTable<uint32_t> kMagicTomeFaceUvs("enemy.magic_tome_face_uvs", 12);
const GameTable<int16_t> kBookSpells("enemy.book_spells", 24);        // per spell: turn, hit turn, reach, size, picture

namespace book {
// The book's state, in joint.trail.
enum Slot { RX, RY, RZ, DX, DY, DZ, OPEN, DEPTH, SPINE_X, SPINE_Y, SPINE_Z, HEADING, SPEED, COUNT, LEFT };
enum Step { SETUP, ASLEEP = 2, APPROACH, ROAM, CAST, DOWN = 8 };
constexpr uint32_t kPointsAt = 0x80182F44, kUvsAt = 0x8018308C;  // where the face tables point
constexpr int kScreen = 0x200;
int& at(Enemy& e, Slot k) { return e.joint.trail[size_t(k)]; }
int get(const Enemy& e, Slot k) { return e.joint.trail[size_t(k)]; }
bool is_tome(const Enemy& e) { return e.kind == EnemyKind::MagicTome; }

struct M3 { int m[3][3]; };
// The rotation for angles (x, y, z), 0x1000 a turn, in 4.12: the X turn
// applied last, as the PlayStation's RotMatrix builds it.
M3 rotation(int ax, int ay, int az) {
  const int sx = isin(ax), cx = icos(ax), sy = isin(ay), cy = icos(ay), sz = isin(az), cz = icos(az);
  M3 r{};
  r.m[0][0] = (cy * cz) >> 12;
  r.m[0][1] = (-cy * sz) >> 12;
  r.m[0][2] = sy;
  r.m[1][0] = ((cx * sz) >> 12) + ((((sx * sy) >> 12) * cz) >> 12);
  r.m[1][1] = ((cx * cz) >> 12) - ((((sx * sy) >> 12) * sz) >> 12);
  r.m[1][2] = (-sx * cy) >> 12;
  r.m[2][0] = ((sx * sz) >> 12) - ((((cx * sy) >> 12) * cz) >> 12);
  r.m[2][1] = ((sx * cz) >> 12) + ((((cx * sy) >> 12) * sz) >> 12);
  r.m[2][2] = (cx * cy) >> 12;
  return r;
}
// A model point, turned and pushed `depth` away, on screen (relative to the
// book's position); z its distance.
void project(const M3& r, int depth, int px_, int py_, int pz, int& sx, int& sy, int& z) {
  const int x = (r.m[0][0] * px_ + r.m[0][1] * py_ + r.m[0][2] * pz) >> 12;
  const int y = (r.m[1][0] * px_ + r.m[1][1] * py_ + r.m[1][2] * pz) >> 12;
  z = ((r.m[2][0] * px_ + r.m[2][1] * py_ + r.m[2][2] * pz) >> 12) + depth;
  const int d = std::max(z, 1);
  sx = x * kScreen / d;
  sy = y * kScreen / d;
}

// The faces on screen, for drawing (in e.path, 15 numbers a face: four
// corners, palette, shown, distance, then the picture's u0, v0, u1, v1),
// and the spine's foot for gameplay.
void pose(Enemy& e) {
  const int depth = get(e, DEPTH) + kScreen;
  const int open = get(e, OPEN);
  const uint32_t* face_uvs = is_tome(e) ? kMagicTomeFaceUvs.data() : kSpellbookFaceUvs.data();
  if (!kBookFaces.loaded() || !kBookPoints.loaded() || !kSpellbookFaceUvs.loaded() || !kMagicTomeFaceUvs.loaded()) return;  // no disc, no book
  e.path.assign(12 * 15, 0);
  for (int half = 0; half < 2; ++half) {
    const M3 r = rotation(get(e, RX), get(e, RY), get(e, RZ) - open / 2 + half * open);
    for (int f = 0; f < 6; ++f) {
      const int n = half * 6 + f;
      int* out = e.path.data() + n * 15;
      if (f == 5 && open == 0) continue;  // the inside page: shown only open
      int zsum = 0;
      for (int k = 0; k < 4; ++k) {
        const size_t p = (kBookFaces[size_t(n * 4 + k)] - kPointsAt) / 8 * 4;
        int z = 0;
        project(r, depth, kBookPoints[p], kBookPoints[p + 1], kBookPoints[p + 2], out[k * 2], out[k * 2 + 1], z);
        zsum += z;
      }
      // Facing away (the first three corners wound backwards): not drawn.
      const long long cross = (long long)(out[2] - out[0]) * (out[5] - out[1]) - (long long)(out[3] - out[1]) * (out[4] - out[0]);
      out[9] = cross >= 0;
      out[8] = (e.palette & 0x8000) ? e.palette : e.palette + (f > 1 ? 1 : 0);
      out[10] = zsum / 4;
      const size_t uv = (face_uvs[size_t(n)] - kUvsAt);
      for (int q = 0; q < 4; ++q) out[11 + q] = kBookUvs[uv + size_t(q)];
    }
  }
  const M3 r = rotation(get(e, RX), get(e, RY), get(e, RZ));
  int z = 0;
  project(r, depth, kBookPoints[64], kBookPoints[65], kBookPoints[66], at(e, SPINE_X), at(e, SPINE_Y), z);
  at(e, SPINE_Z) = (depth / 4 - z / 4) + 0x90;
  e.off_back = get(e, SPINE_X) / 2;
  e.off_y = get(e, SPINE_Y) / 2;
}

// Over `frames` frames, turns to (x, y, z) the short way round each axis.
void turn_to(Enemy& e, int x, int y, int z, int frames) {
  const int goal[3] = {x, y, z};
  for (int k = 0; k < 3; ++k) {
    int d = ((goal[k] - get(e, Slot(RX + k))) + 0x2000) % 0x1000;
    if (d > 0x800) d -= 0x1000;
    at(e, Slot(DX + k)) = d / frames;
  }
}
void tumble(Enemy& e) {
  for (int k = 0; k < 3; ++k) at(e, Slot(RX + k)) += get(e, Slot(DX + k));
}
void random_tumble(Enemy& e, EnemyContext& c) {
  for (int k = 0; k < 3; ++k) at(e, Slot(DX + k)) = (c.rnd() & 0x1F) - 0x10;
}
// Moves `value` toward `goal` by `step`; true once there.
bool ease(int& value, int goal, int step) {
  if (std::abs(value - goal) < step) { value = goal; return true; }
  value += value < goal ? step : -step;
  return false;
}
int angle_to_player(const Enemy& e, const EnemyContext& c) { return iatan2(c.player_y - py(e), c.player_x - px(e)); }

Enemy* spell_of(EnemyContext& c, const Enemy& b) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == EnemyKind::BookSpell && o.tag == b.tag) return &o;
  return nullptr;
}

void roam_spellbook(Enemy& e, EnemyContext& c) {
  if (!e.step_s) { at(e, LEFT) = 0x200; e.step_s = 1; }
  move(e);
  const int a = ghost::turn_at_most(get(e, HEADING), angle_to_player(e, c), 0x10);
  int speed = get(e, SPEED);
  e.vx = fx((int64_t(speed) * icos(a)) >> 12);
  e.vy = fx((int64_t(speed) * isin(a)) >> 12);
  at(e, HEADING) = a;
  speed = std::min(speed + 0x400, int(FX(0.75)));
  if (e.hit_flags & 3) speed = -int(FX(0.75));  // struck: knocked back
  at(e, SPEED) = speed;
  if (get(e, COUNT)) --at(e, COUNT);
  else { at(e, COUNT) = 0x40; random_tumble(e, c); }
  tumble(e);
  if (!--at(e, LEFT)) set_step(e, CAST);
}

void roam_tome(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) { at(e, LEFT) = 0x60; e.step_s = 1; }
  if (e.step_s == 1) {
    const int dx = c.player_x - px(e), dy = c.player_y - py(e);
    const bool across = std::abs(dx) > std::abs(dy);
    e.vx = across ? (dx > 0 ? FX(2.0) : -FX(2.0)) : 0;
    e.vy = across ? 0 : (dy > 0 ? FX(2.0) : -FX(2.0));
    random_tumble(e, c);
    at(e, COUNT) = 0x40;
    e.step_s = 2;
  }
  move(e);
  tumble(e);
  if (!--at(e, LEFT)) set_step(e, CAST);
}

void cast(Enemy& e, EnemyContext& c) {
  int& open = at(e, OPEN);
  switch (e.step_s) {
    case 0:  // turn to face him, its spine toward him
      turn_to(e, 0x280, angle_to_player(e, c) + 0x800, 0x440, 0x20);
      at(e, COUNT) = 0x20;
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      tumble(e);
      if (!--at(e, COUNT)) e.step_s = 2;
      break;
    case 2:
      if (ease(open, 0x300, is_tome(e) ? 0x10 : 0x20)) e.step_s = 3;
      break;
    case 3:
      if (Enemy* sp = spell_of(c, e)) sp->mail = 1;
      e.step_s = 4;
      break;
    case 4: {
      const Enemy* sp = spell_of(c, e);
      if (!sp || !sp->mail) e.step_s = 5;
      break;
    }
    default:
      if (ease(open, 0, 0x10)) set_step(e, ROAM);
      break;
  }
}

void go_down(Enemy& e, EnemyContext& c) {
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if ((c.rnd() & 0xF) == 0) {
    Enemy x = child(e, EnemyKind::Explosion);
    x.params = 1;
    x.x = fx_from_int(px(e) + get(e, SPINE_X) / 2 + (c.rnd() & 0x1F) - 0x10);
    x.y = fx_from_int(py(e) + get(e, SPINE_Y) / 2 + (c.rnd() & 0x1F) - 0x10);
    x.z = is_tome(e) ? 0xC0 : 0xD0;
    spawn(c, x);
  }
  if ((c.timer & 0xF) == 0) c.sfx_at(sfx::EXPLODE_B, sx, sy);
  if (e.step_s == 0) {
    at(e, DX) = at(e, DY) = at(e, DZ) = 0x40;
    at(e, COUNT) = 0x80;
    e.hitbox_state = 0;
    e.step_s = 1;
  }
  if (e.step_s == 1) {
    ease(at(e, OPEN), 0x200, 0x10);
    tumble(e);
    if (c.timer & 1) {  // a page flies out
      Enemy pg = child(e, EnemyKind::BookPage);
      const int a = iatan2(get(e, SPINE_Y), get(e, SPINE_X));
      const int side_ = (c.rnd() & 0x1F) - 0x10;
      pg.x = fx_from_int(px(e) + get(e, SPINE_X) / 2 + ((side_ * icos(a + 0x400)) >> 12));
      pg.y = fx_from_int(py(e) + get(e, SPINE_Y) / 2 + ((side_ * isin(a + 0x400)) >> 12));
      pg.rotate = a;
      pg.z = get(e, SPINE_Z);
      pg.hitbox_state = 0;
      pg.half_w = pg.half_h = 0;
      pg.flags = eflag::DESTROY_OFF;
      pg.flip = false;
      spawn(c, pg);
    }
    if ((get(e, COUNT) & 7) == 0) {
      if (is_tome(e)) c.sfx(sfx::SPELLBOOK_DEATH);
      else c.sfx_at(sfx::SPELLBOOK_DEATH, sx, sy);
    }
    if (!--at(e, COUNT)) {
      e.flags |= eflag::DESTROY_OFF;
      e.step_s = 2;
    }
  } else {
    move(e);
    ease(at(e, OPEN), 0x700, 8);
    e.vy += FX(0.0625);
  }
}
}  // namespace book

void update_book(Enemy& e, EnemyContext& c) {
  using namespace book;
  if (e.defeated && e.step < DOWN) set_step(e, DOWN);
  switch (e.step) {
    case SETUP: {
      e.hitbox_state = 0;
      e.palette = is_tome(e) ? 0x25E : 0x25A;
      e.anim_set = 0;
      e.frame = 0;
      e.flip = false;
      Enemy sp = child(e, EnemyKind::BookSpell);
      sp.params = is_tome(e) ? 2 : 0;
      sp.tag = e.tag;
      sp.flip = false;
      sp.contact_damage = e.bite_damage;
      sp.element = e.cycle;
      sp.flags = eflag::KEEP_ALIVE;
      spawn(c, sp);
      at(e, RX) = 0x400;
      at(e, DEPTH) = 0x300;
      set_step(e, ASLEEP);
      break;
    }
    case ASLEEP: {
      const bool near = is_tome(e) ? dist_x(e, c) < 0x68 && dist_y(e, c) < 0x60 : dist_x(e, c) < 0x40 && dist_y(e, c) < 0x40;
      if (near) set_step(e, APPROACH);
      break;
    }
    case APPROACH:
      at(e, DEPTH) -= 0x10;
      if (get(e, DEPTH) < 0) {
        at(e, DEPTH) = 0;
        e.hitbox_state = 3;
        set_step(e, ROAM);
      }
      break;
    case ROAM:
      if (is_tome(e)) roam_tome(e, c);
      else roam_spellbook(e, c);
      break;
    case CAST:
      cast(e, c);
      break;
    case DOWN:
      go_down(e, c);
      break;
  }
  pose(e);
}

// A book's spell: waits for its book's word, then blooms out from where the
// spine's foot is (turned to point the spell's way), growing 8 a frame to
// 0x120 times its size; once past half size it hurts, its hitbox out along
// it. Then it shrinks 4 a frame (faster when its book is beaten) and waits
// again. It goes with its book.
void update_book_spell(Enemy& e, EnemyContext& c) {
  const size_t k = size_t(std::clamp(e.params, 0, 2)) * 8;
  Enemy* owner = nullptr;
  if (c.everyone)
    for (Enemy& o : *c.everyone)
      if (!o.gone && (o.kind == EnemyKind::Spellbook || o.kind == EnemyKind::MagicTome) && o.tag == e.tag) { owner = &o; break; }
  switch (e.step) {
    case 0: {
      const auto* in = c.init_for(e.params == 2 ? 0xFC : 0xF8);
      e.anim_set = in ? in->at(0) : OVL | 2;
      e.palette = in ? in->at(3) : 0;
      e.half_w = e.half_h = kBookSpells[k + 5];
      e.frame = 0;
      e.step = 1;
      break;
    }
    case 1:
      e.hitbox_state = 0;
      if (!owner || owner->defeated) { e.gone = true; return; }
      if (e.mail) {
        c.sfx_at(sfx::MAGIC_TOME_ATTACK, px(e) - c.cam_x, py(e) - c.cam_y);
        set_step(e, 2);
      }
      break;
    case 2: {
      const int sx = owner ? owner->joint.trail[book::SPINE_X] : 0, sy = owner ? owner->joint.trail[book::SPINE_Y] : 0;
      if (e.step_s == 0) {
        if (owner) {
          e.x = fx_from_int(px(*owner) + sx / 2);
          e.y = fx_from_int(py(*owner) + sy / 2);
        }
        e.frame = kBookSpells[k + 6];
        e.rotate = (iatan2(sy, sx) + kBookSpells[k + 2]) & 0xFFFF;
        e.scale_x = e.scale_y = 0;
        e.step_s = 1;
      }
      if (owner) e.z = owner->joint.trail[book::SPINE_Z];
      if (e.step_s == 1) {
        e.scale_x = e.scale_y = e.scale_y + 8;
        if (e.scale_x >= 0x120) e.step_s = 2;
        if (e.scale_x > 0x80) {
          e.hitbox_state = 1;
          const int a = e.rotate - kBookSpells[k + 3];
          const int reach = kBookSpells[k + 4];
          e.off_back = int((int64_t(reach) * e.scale_x * icos(a)) >> 20);
          e.off_y = int((int64_t(reach) * e.scale_x * isin(a)) >> 20);
        }
        if (!owner || owner->defeated) { e.hitbox_state = 0; e.step_s = 2; }
      } else {
        e.hitbox_state = 0;
        e.scale_x = e.scale_y = e.scale_y - 4;
        if (!owner || owner->defeated) e.scale_x = e.scale_y = e.scale_y - 16;
        if (e.scale_x < 0) {
          e.frame = 0;
          e.mail = 0;
          set_step(e, 1);
        }
      }
      break;
    }
  }
}

void update_book_page(Enemy& e, EnemyContext& c) {
  if (e.step) {  // flying, falling
    move(e);
    e.vy += FX(0.125);
    return;
  }
  // Torn out: a random page picture, flung 2 px a frame within 0x100 of
  // the way the spine points.
  const auto* look = c.init_for(0xF8);
  e.anim_set = look ? look->at(0) : OVL | 2;
  e.palette = look ? look->at(3) : 0;
  e.frame = 1 + (c.rnd() & 0xF);
  const int heading = e.rotate + (c.rnd() << 1) - 0x100;
  constexpr fx kFling = FX(2.0);
  e.vx = fx((int64_t(kFling) * icos(heading)) >> 12);
  e.vy = fx((int64_t(kFling) * isin(heading)) >> 12);
  e.step = 1;
}

// ---------------------------------------------------------------------------
// Thornweed and Corpseweed (decomp: src/st/e_thornweed_corpseweed.h). The
// weed drops to the floor and waits for Alucard to come within 80 px
// across, then wakes and sways. A Corpseweed's weed (params 1) grows one
// 64 frames later: leaves spread from its foot, then a stalk climbs
// 112 px (the side it faces first), then its head swells out on top. The
// head turns toward where he was when it grew; 128 frames on, and every 32
// after while he is behind it, it charges for 32 frames and spits; struck,
// it sways for 32 frames. Beaten, the head drops and bursts, and the leaves
// and stalk wither into the floor; the weed fades over 128 frames and goes.

const GameTable<int16_t> kWeedFeet("enemy.thornweed_feet", 8);
const GameTable<uint8_t> kThornWake("enemy.thornweed_wake", 10);
const GameTable<uint8_t> kThornSway("enemy.thornweed_sway", 10);
const GameTable<uint8_t> kCorpseWake("enemy.corpseweed_wake", 10);
const GameTable<uint8_t> kCorpseSway("enemy.corpseweed_sway", 10);
const GameTable<uint8_t> kCorpseCharge("enemy.corpseweed_charge", 6);
const GameTable<uint8_t> kSpitFly("enemy.corpseweed_spit_fly", 6);
const GameTable<uint8_t> kSpitSplash("enemy.corpseweed_spit_splash", 10);
const GameTable<int8_t> kWeedBoxes("enemy.thornweed_boxes", 44);    // (x, y, half w, half h)
const GameTable<uint8_t> kWeedBoxOf("enemy.thornweed_box_of", 29);  // by picture

namespace weed {
enum Step { SETUP, DROP, WAIT, WAKE, SWAY, FADE = 6 };
enum HeadStep { H_LEAVES = 1, H_STALK, H_SWELL, H_READY, H_SPIT, H_DOWN };
// The head's quads, in path: leaves (x0..x3, y0..y3), stalk (likewise),
// then the leaves' and stalk's shade and the stalk's bottom v (two
// corners). Room px.
enum Quad { LX = 0, LY = 4, SX = 8, SY = 12, L_SHADE = 16, S_SHADE, V2, V3, QUAD_SIZE };

void look(Enemy& e, const EnemyContext& c, int id) {
  const auto* in = c.init_for(id);
  e.anim_set = in ? in->at(0) : OVL | 7;
  e.palette = in ? in->at(3) : 0;
}
void boxes(Enemy& e) {
  const size_t b = size_t(kWeedBoxOf[size_t(std::clamp(e.frame, 0, 28))]) * 4;
  e.off_back = kWeedBoxes[b];
  e.off_y = kWeedBoxes[b + 1];
  e.half_w = kWeedBoxes[b + 2];
  e.half_h = kWeedBoxes[b + 3];
}
Enemy* find(EnemyContext& c, const Enemy& e, EnemyKind kind) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == kind && o.tag == e.tag) return &o;
  return nullptr;
}
void burst(Enemy& e, EnemyContext& c, int dy, int params) {
  Enemy x = child(e, EnemyKind::Explosion);
  x.y = fx_from_int(py(e) + dy);
  x.params = params;
  spawn(c, x);
  c.sfx(sfx::SMALL_FLAME_IGNITE);
  e.gone = true;
}
}  // namespace weed

void update_thornweed(Enemy& e, EnemyContext& c) {
  using namespace weed;
  const bool corpse = e.params != 0;
  if (e.defeated && e.step < FADE) {
    if (!(corpse && e.sub)) return burst(e, c, -4, 0);
    set_step(e, FADE);
  }
  switch (e.step) {
    case SETUP:
      look(e, c, 0x9D);
      e.frame = corpse ? 9 : 1;
      e.step = DROP;
      break;
    case DROP:
      if (collision3(e, c, kWeedFeet) & 1) set_step(e, WAIT);
      break;
    case WAIT:
      if (dist_x(e, c) < 0x50) set_step(e, WAKE);
      break;
    case WAKE:
      if (!animate(e, corpse ? kCorpseWake : kThornWake)) {
        e.timer = 0x40;
        set_step(e, SWAY);
      }
      break;
    case SWAY:
      if (e.step_s == 0) {
        if (!corpse) {
          e.step_s = 1;
        } else if (!--e.timer) {
          e.step_s = 1;
          Enemy head = child(e, EnemyKind::Corpseweed);
          head.flip = (side(e, c) & 1) != 0;
          head.tag = e.tag;
          head.object = e.object;
          head.flags = eflag::KEEP_ALIVE;
          if (c.defs) {
            if (const auto it = c.defs->find("corpseweed"); it != c.defs->end()) {
              const EnemyDef& d = it->second;
              head.def_name = d.name;
              head.hp = head.max_hp = d.hp;
              head.contact_damage = d.attack;
              head.element = d.element;
              head.flags |= d.flags & (eflag::COUNTS_KILL | eflag::DROP_A | eflag::DROP_B | eflag::BLOOD);
              head.bite_damage = d.shot_attack;  // its spit
              head.cycle = d.shot_element;
            }
            // Its weed now counts as the Corpseweed's root.
            if (const auto it = c.defs->find("corpseweed_root"); it != c.defs->end()) {
              e.def_name = it->second.name;
              e.contact_damage = it->second.attack;
              e.element = it->second.element;
            }
          }
          spawn(c, head);
          e.sub = 1;
        }
      }
      animate(e, corpse ? kCorpseSway : kThornSway);
      break;
    case FADE:
      if (e.step_s == 0) {
        if (Enemy* head = find(c, e, EnemyKind::Corpseweed)) head->defeated = true;
        e.hitbox_state = 0;
        e.opacity = 0x80;
        e.step_s = 1;
      }
      if (--e.opacity <= 0) return burst(e, c, -0xC, 2);
      break;
  }
  boxes(e);
}

namespace weed {
// The leaves and stalk sway: the leaves 2 px across and 4 up and down, the
// stalk by `bob` across (8 at rest; swinging after a hit) and 4 up and down.
// The head rides the stalk's top.
void sway(Enemy& e) {
  int* q = e.path.data();
  if (e.attack_timer) {
    --e.attack_timer;
    e.alpha += (e.attack_timer & 0x10) ? 1 : -1;
  } else {
    e.alpha = 8;
  }
  if (e.joint.lit) {  // leaves grown
    e.joint.seq = int16_t(e.joint.seq + 0x100);
    e.joint.left = int16_t(e.joint.left + 0x200);
    const int dx = (icos(e.joint.seq) * 2) >> 12, dy = (isin(e.joint.left) * 4) >> 12;
    const int mid = (q[LX + 2] + q[LX + 3]) / 2;
    q[LX + 0] = mid - 0xC + dx;
    q[LX + 1] = mid + 0xC + dx;
    q[LY + 0] = q[LY + 2] - 0x28 + dy;
    q[LY + 1] = q[LY + 2] - 0x28 - dy;
  }
  if (e.joint.thrown) {  // stalk grown
    e.joint.goal = int16_t(e.joint.goal + 0x38);
    e.joint.spin = int16_t(e.joint.spin + 0x64);
    const int dx = (e.alpha * isin(e.joint.goal)) >> 12, dy = (isin(e.joint.spin) * 4) >> 12;
    const int mid = (q[SX + 2] + q[SX + 3]) / 2;
    q[SX + 0] = mid + (e.flip ? -0x14 : 0x14) + dx;
    q[SX + 1] = mid + (e.flip ? 0x14 : -0x14) + dx;
    q[SY + 0] = q[SY + 2] - 0x70 + dy;
    q[SY + 1] = q[SY + 2] - 0x70 - dy;
    e.x = fx_from_int(q[SX + 0] + (e.flip ? 0xC : -0xC));
    e.y = fx_from_int(q[SY + 0] + 0xC);
  }
}

void grow_stalk(Enemy& e) {
  int* q = e.path.data();
  const int x = px(e), dir = e.flip ? -1 : 1;  // the side it faces
  int& near_x = q[SX + 0];
  int& far_x = q[SX + 1];
  switch (e.step_s) {
    case 0:  // up 2 a frame, spreading
      q[SY + 0] -= 2;
      q[SY + 1] = q[SY + 0];
      if (std::abs(near_x - x) < 0xA) near_x += dir;
      far_x -= dir;
      if (std::abs(x - far_x) >= 0x10) e.step_s = 1;
      break;
    case 1: {  // the facing edge climbs; the other follows from 0x59 down
      int& lead = e.flip ? q[SY + 0] : q[SY + 1];
      int& lag = e.flip ? q[SY + 1] : q[SY + 0];
      --lead;
      const int h = q[SY + 2] - lead;
      if (h < 0x59) --lag;
      if (h >= 0x70) e.step_s = 2;
      break;
    }
    case 2: {  // the other edge catches up
      int& lag = e.flip ? q[SY + 1] : q[SY + 0];
      --lag;
      if (q[SY + 3] - lag >= 0x70) e.step_s = 3;
      break;
    }
    default: {  // both edges spread to 20 px
      int done = 0;
      if (std::abs(near_x - x) < 0x14) near_x += dir; else ++done;
      if (std::abs(x - far_x) < 0x14) far_x -= dir; else ++done;
      if (done == 2) {
        e.joint.thrown = true;
        e.hitbox_state = 3;
        set_step(e, H_SWELL);
      }
      break;
    }
  }
}

void wither(Enemy& e, EnemyContext& c) {
  int* q = e.path.data();
  if (e.step_s == 0) {
    e.joint.lit = e.joint.thrown = false;
    e.hitbox_state = 0;
    e.step_s = 1;
  }
  if (e.step_s == 1) {  // the head drops, turning, and bursts on the floor
    move(e);
    e.vy += FX(0.09375);
    e.rotate += 0x20;
    const Collider k = col(c, px(e), py(e) + 8);
    if (k.effects & fx_bits::SOLID) {
      c.sfx(sfx::QUICK_STUTTER_EXPLODE_B);
      set_py(e, py(e) + k.top);
      Enemy x = child(e, EnemyKind::Explosion);
      x.params = 1;
      spawn(c, x);
      e.frame = 0;
      if (Enemy* root = find(c, e, EnemyKind::Thornweed)) root->defeated = true;
      c.sfx_at(sfx::NOISE_SWEEP_DOWN_A, px(e) - c.cam_x, py(e) - c.cam_y);
      e.step_s = 2;
    }
    return;
  }
  ++e.timer;
  if (e.timer & 1) {  // the leaves, every other frame
    if (q[LX + 1] > q[LX + 0]) { ++q[LX + 0]; --q[LX + 1]; }
    if (q[LY + 0] < q[LY + 2]) ++q[LY + 0];
    if (q[LY + 1] < q[LY + 3]) ++q[LY + 1];
    q[L_SHADE] = std::max(0, q[L_SHADE] - 3);
  }
  int& a = e.flip ? q[SX + 1] : q[SX + 0];
  int& b = e.flip ? q[SX + 0] : q[SX + 1];
  if (a > b) { --a; ++b; }
  if (q[SY + 0] < q[SY + 2]) ++q[SY + 0];
  if (q[SY + 1] < q[SY + 3]) ++q[SY + 1];
  if (q[V2] > 0) --q[V2];  // sinking into the floor
  if (q[V3] > 0) --q[V3];
  q[S_SHADE] = std::max(0, q[S_SHADE] - 1);
}
}  // namespace weed

void update_corpseweed(Enemy& e, EnemyContext& c) {
  using namespace weed;
  if (!find(c, e, EnemyKind::Thornweed)) { e.gone = true; return; }
  if (e.defeated && e.step < H_DOWN) set_step(e, H_DOWN);
  int* q = nullptr;
  switch (e.step) {
    case SETUP: {
      look(e, c, 0x9F);
      e.frame = 0;
      e.off_back = 2;
      e.off_y = 9;
      e.scale_x = e.scale_y = 0;
      e.hitbox_state = 0;
      e.alpha = 8;
      const int x = px(e), y = py(e);
      e.path.assign(QUAD_SIZE, 0);
      q = e.path.data();
      for (int k = 0; k < 4; ++k) {
        q[LX + k] = q[SX + k] = x;
        q[LY + k] = q[SY + k] = y;
      }
      q[SX + 2] = x + (e.flip ? -0x14 : 0x14);
      q[SX + 3] = x + (e.flip ? 0x14 : -0x14);
      q[L_SHADE] = q[S_SHADE] = 0x80;
      q[V2] = q[V3] = 0x70;
      e.step = H_LEAVES;
      [[fallthrough]];
    }
    case H_LEAVES:
      q = e.path.data();
      if (e.step_s == 0) {  // spreading
        q[LX + 0] = --q[LX + 2];
        q[LX + 1] = ++q[LX + 3];
        if (q[LX + 1] - q[LX + 0] >= 0x18) e.step_s = 1;
      }
      if (e.step_s < 2) {  // and rising
        q[LY + 0] = --q[LY + 1];
        if (q[LY + 2] - q[LY + 0] >= 0x28) e.step_s = 2;
      } else {
        e.joint.lit = true;
        set_step(e, H_STALK);
      }
      break;
    case H_STALK:
      grow_stalk(e);
      break;
    case H_SWELL:
      e.frame = 0x13;
      if (e.scale_x < 0x100) {
        e.scale_x = e.scale_y = e.scale_y + 8;
      } else {
        set_step(e, H_READY);
      }
      break;
    case H_READY:
      if (e.step_s == 0) { e.timer = 0x80; e.step_s = 1; }
      e.frame = 0x13;
      if (!--e.timer) {
        if ((side(e, c) & 1) == int(e.flip)) set_step(e, H_SPIT);
        else e.timer = 0x20;
      }
      if (e.hit_flags & 2) e.attack_timer = 0x20;  // struck: it sways
      break;
    case H_SPIT:
      if (e.step_s == 0) { e.timer = 0x20; e.step_s = 1; }
      if (e.step_s == 1) {
        animate(e, kCorpseCharge);
        if (!--e.timer) set_sub(e, 2);
        break;
      }
      if (e.step_s == 2) {
        e.frame = 0x15;
        c.sfx_at(sfx::CORPSEWEED_ATTACK, px(e) - c.cam_x, py(e) - c.cam_y);
        Enemy s = child(e, EnemyKind::CorpseweedSpit);
        s.z = e.z + 1;
        s.x = fx_from_int(px(e) + (e.flip ? -4 : 4));
        s.y = fx_from_int(py(e) + 0xD);
        s.contact_damage = e.bite_damage;
        s.element = e.cycle;
        s.hp = s.max_hp = 1;
        s.flags = eflag::DESTROY_OFF;
        s.tag = 0;
        spawn(c, s);
        e.timer = 0x10;
        e.step_s = 3;
      }
      if (!--e.timer) set_step(e, H_READY);
      break;
    case H_DOWN:
      wither(e, c);
      break;
  }
  sway(e);
}

// The spit: thrown at 1/32 px a frame for each px Alucard is off across (up
// to 96), falling 1/8 px a frame faster each frame; it splashes where it
// lands (a fan of spray, fading) and goes when its splash is over. Struck,
// it bursts.
void update_corpseweed_spit(Enemy& e, EnemyContext& c) {
  if ((e.hit_flags && !(e.hit_flags & 0x80)) || e.defeated) {
    Enemy x = child(e, EnemyKind::Explosion);
    spawn(c, x);
    e.gone = true;
    return;
  }
  switch (e.step) {
    case 0: {
      weed::look(e, c, 0xA0);
      const int reach = std::min(dist_x(e, c), 0x60);
      e.vx = (e.flip ? -reach : reach) * FX(1.0 / 32);
      e.path.assign(10, 0);
      e.step = 1;
      break;
    }
    case 1: {
      animate(e, kSpitFly);
      move(e);
      e.vy += FX(0.125);
      const Collider k = col(c, px(e), py(e) + 1);
      if (k.effects & fx_bits::SOLID) {
        c.sfx(sfx::NOISE_SWEEP_DOWN_A);
        set_py(e, py(e) + k.top);
        set_step(e, 2);
      }
      break;
    }
    case 2: {
      if (!animate(e, kSpitSplash)) { e.gone = true; return; }
      int* q = e.path.data();  // the splash: x0..x3, y0..y3, shade
      const int x = px(e), y = py(e), dir = e.flip ? -1 : 1;
      if (e.step_s == 0) {
        q[4] = y - 4; q[5] = y - 0x20; q[6] = q[7] = y;
        q[0] = q[2] = x;
        q[1] = q[3] = x + 0x20 * dir;
        q[8] = 0x40;
        e.step_s = 1;
      } else {
        q[0] += dir; q[1] += 8 * dir; q[2] -= dir; q[3] += 6 * dir;
        q[4] -= 3; q[5] -= 0xA; q[6] += 1; q[7] -= 1;
        q[8] = std::max(0, q[8] - 7);
      }
      break;
    }
  }
  weed::boxes(e);
}

// ---------------------------------------------------------------------------
// Plays an animation of 16-bit (duration, picture) pairs (anim_pairs.h).
void play_frames(Enemy& e, const uint16_t* pairs) { play_frames16(e.pose, e.pose_timer, e.frame, pairs); }
void start_frames(Enemy& e, int which) {
  e.pose = 0;
  e.pose_timer = 0;
  e.death_x = which;
}

// ---------------------------------------------------------------------------
// Ectoplasm (decomp: src/st/lib/e_ectoplasm.c). A ghostly blob that circles
// the spot in the room where it was placed, whatever the camera does (kept to
// a spot on the screen, it went along with Alucard, out of his reach): an
// ellipse 56 by 32 px across and up (params 1: 64 by 24, the other way
// round and faster), bobbing 2 px as it goes and shedding a wisp every 8
// frames. When Alucard swings, it doubles its speed and its circle swells
// and shrinks back over the next 192 frames. Struck, it squashes for 32
// frames and turns back the way it came, twice as fast (the speed eases
// back down by one a frame). Beaten, it squashes, shrinks and falls,
// popping as it goes, until it drops off the bottom of the screen.
// Params 0x10: one the Lesser Demon called up. It fades in where it was
// made, its circle no wider than a bob up and down, and falls with the demon.

const GameTable<uint16_t> kEctoCircle("enemy.ectoplasm_circle", 10);
const GameTable<uint16_t> kEctoCircleWide("enemy.ectoplasm_circle_wide", 10);
const GameTable<uint16_t> kEctoWisp("enemy.ectoplasm_wisp", 26);
const GameTable<uint16_t> kEctoWispBright("enemy.ectoplasm_wisp_bright", 26);

namespace ecto {
enum Step { SETUP, CIRCLE, SWELL, SQUASH, FALL, HIDDEN = 0x20 };
void look(Enemy& e, const EnemyContext& c) {
  const auto* in = c.init_for(0x58);
  e.anim_set = in ? in->at(0) : OVL | 5;
  e.palette = in ? in->at(3) : 0;
}
// A pop near it as it falls, drawn just in front.
void pop_near(Enemy& e, EnemyContext& c) {
  Enemy x = child(e, EnemyKind::Explosion);
  set_px(x, px(e) + (c.rnd() & 0x1F) - 0x10);
  set_py(x, py(e) + (c.rnd() & 0x1F) - 0x10);
  x.z = e.z + 2;
  spawn(c, x);
}
// Its state, in path. Its home is in room px.
enum Slot { HOME_X, HOME_Y, TURN, BOB, SWELL_AT, AGE, RADIUS_X, RADIUS_Y, ANGLE, SPEED, TOP_SPEED, SHRINK, SLOT_COUNT };

void shed_wisp(Enemy& e, EnemyContext& c) {
  Enemy w = child(e, EnemyKind::EctoplasmWisp);
  w.params = e.params ? 1 : 0;
  w.tag = e.tag;
  w.z = e.z - 1;  // TODO(verify): which of the two draws in front
  spawn(c, w);
}

// The spot on its circle: its home, plus the ellipse at its turn and the bob.
void place(Enemy& e) {
  const int* s = e.path.data();
  const int across = ((icos(s[TURN]) * s[RADIUS_X]) >> 8) << 4;
  int up = -(((isin(s[TURN]) * s[RADIUS_Y]) >> 8) << 4);
  up -= (isin(s[BOB]) << 1) << 4;
  set_px(e, s[HOME_X] + (across >> 16));
  set_py(e, s[HOME_Y] + (up >> 16));
}

void ease_speed(int* s) {
  if (std::abs(s[SPEED]) <= s[TOP_SPEED]) return;
  s[SPEED] += s[SPEED] > 0 ? -1 : 1;
}

void swell(int* s) {
  const int a = s[SWELL_AT];
  const bool growing = a < 0x1000;
  const int d = growing ? isin(a) >> 4 : -(isin(a) >> 5);
  s[RADIUS_X] += d;
  s[RADIUS_Y] += d;
  s[SWELL_AT] += growing ? 0x20 : 0x40;
}

// Squashed by `size` (1.0 = 0x100): taller and a little narrower as the
// wobble's angle turns.
void squash(Enemy& e, int size, int angle) {
  e.scale_y = size + (isin(angle & 0x7FF) >> 4);
  e.scale_x = size - (isin(angle & 0x7FF) >> 6);
}

void struck(Enemy& e, EnemyContext& c) {
  int* s = e.path.data();
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if (e.defeated) {
    c.sfx_at(sfx::ECTOPLASM_DEATH, sx, sy);
    e.hitbox_state = 0;
    s[ANGLE] = 0;
    s[SHRINK] = 0x100;
    s[AGE] = 0;
    e.blend = 0x10;
    e.step = FALL;
    return;
  }
  if (e.step == SQUASH) return;
  c.sfx_at(sfx::ECTOPLASM_BOING, sx, sy);
  s[ANGLE] = 0;
  e.step_s = e.step;  // where it goes back to
  e.step = SQUASH;
}
}  // namespace ecto

void update_ectoplasm(Enemy& e, EnemyContext& c) {
  using namespace ecto;
  if ((e.params & 0x10) && c.lib_fight && (*c.lib_fight & lib_fight::DEMON_DOWN) && e.step < FALL) {
    e.hit_flags |= 3;
    e.defeated = true;
  }
  if (e.step != SETUP && e.step < FALL && ((e.hit_flags & 3) || e.defeated)) struck(e, c);
  int* s = e.path.data();
  switch (e.step) {
    case SETUP: {
      look(e, c);
      e.scale_x = e.scale_y = 0x100;
      e.path.assign(SLOT_COUNT, 0);
      s = e.path.data();
      s[HOME_X] = px(e);
      s[HOME_Y] = py(e);
      const bool wide = e.params != 0;  // the demon's (0x10) too
      s[RADIUS_X] = wide ? 0x4000 : 0x3800;
      s[RADIUS_Y] = wide ? 0x1800 : 0x2000;
      s[SPEED] = wide ? -10 : 8;
      s[TOP_SPEED] = wide ? 10 : 8;
      e.step = CIRCLE;
      if (e.params & 0x10) {
        s[RADIUS_X] = 0;
        e.hitbox_state = 0;
        e.frame = 0;
        e.step = HIDDEN;
        return;
      }
      break;
    }
    case HIDDEN:  // fading in where it was made (it circles, sheds and shows all the while)
      if (lib_summon_reveal(e, c, nullptr)) e.step = CIRCLE;
      break;
    case CIRCLE:
      s[TURN] += s[SPEED];
      s[BOB] += 0x40;
      if (c.attack_tapped) {
        s[SPEED] *= 2;
        s[SWELL_AT] = 0;
        e.step = SWELL;
      }
      ease_speed(s);
      break;
    case SWELL:
      s[TURN] += s[SPEED];
      s[BOB] += 0x40;
      swell(s);
      if (s[SWELL_AT] == 0x2000) {
        s[SPEED] /= 2;
        e.step = CIRCLE;
      }
      break;
    case SQUASH:
      squash(e, 0x100, s[ANGLE]);
      s[ANGLE] += 0x80;
      if (s[ANGLE] == 0x1000) {
        e.scale_x = e.scale_y = 0x100;
        e.step = e.step_s;
        s[SPEED] = -2 * s[SPEED];
      }
      break;
    case FALL:
      if (s[AGE] == 0x20) c.sfx_at(sfx::NOISE_SWEEP_DOWN_A, px(e) - c.cam_x, py(e) - c.cam_y);
      squash(e, s[SHRINK], s[ANGLE]);
      s[ANGLE] += 0x80;
      e.y += e.vy;
      e.vy += 0x400;
      s[SHRINK] = std::max(0x60, s[SHRINK] - 1);
      if ((s[AGE] & 1) == 0) pop_near(e, c);
      if (py(e) - c.cam_y > 0x100) { e.gone = true; return; }
      break;
  }
  play_frames(e, e.params ? kEctoCircleWide : kEctoCircle);
  if ((++s[AGE] & 7) == 0) shed_wisp(e, c);
  if (e.step != FALL) place(e);
}

// A wisp it sheds: set off up to 12 px from it, above, it rises a pixel a
// frame as it plays out; while its ectoplasm falls it flickers brighter.
namespace ecto {
// Set off from a spot on the upper half of a 12 px circle around it.
void start_wisp(Enemy& w, EnemyContext& c) {
  look(w, c);
  const int a = ((c.rnd() << 8) | c.rnd()) & 0x7FF;
  w.x += icos(a) * 12 * 16;
  w.y -= isin(a) * 12 * 16;
  w.vy = -FX(1);
  w.step = 1;
}
}  // namespace ecto

void update_ectoplasm_wisp(Enemy& e, EnemyContext& c) {
  const bool fresh = e.step == 0;
  if (fresh) ecto::start_wisp(e, c);
  if (!fresh && e.pose_timer < 0) { e.gone = true; return; }
  if (!fresh) e.y += e.vy;
  play_frames(e, e.params < 0x80 ? kEctoWisp : kEctoWispBright);
  const Enemy* source = weed::find(c, e, EnemyKind::Ectoplasm);
  const bool falling = source && source->step == ecto::FALL;
  if (falling) e.blend = (--e.cycle & 1) ? 0x10 : 0x30;
}

// ---------------------------------------------------------------------------
// Ouija Table (decomp: src/st/no0/e_ouija_table.c). It drops onto the floor,
// then sets its vase and beaker on top and a chair beside it. When
// Alucard comes within 80 px across and 64 up or down it wakes: walks at
// him half a pixel a frame, turning to him each time its stride loops, while
// the vase and beaker circle above it in opposite directions. Every 192
// frames (the first after 128) it sends one of them, by turns, flying at
// him; it slows down and comes back. Beaten, they drop and burn.

const GameTable<int16_t> kOuijaSlide("enemy.ouija_slide", 4);
const GameTable<int16_t> kOuijaFeet("enemy.ouija_feet", 8);
const GameTable<int16_t> kOuijaPieceFeet("enemy.ouija_piece_feet", 8);
const GameTable<uint8_t> kOuijaWalk("enemy.ouija_walk", 34);

namespace ouija {
enum TableStep { T_SETUP, T_SETTLE, T_DORMANT, T_WALK };
enum PieceStep { P_SETUP, P_WAIT, P_RETURN, P_ORBIT, P_FLY, P_FALL = 8, P_STILL = 16 };
constexpr uint32_t AWAKE = 1, SENT = 2;  // notes in a piece's mail

Enemy* piece(EnemyContext& c, const Enemy& table, int which) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == EnemyKind::OuijaPiece && o.tag == table.tag && o.params == which) return &o;
  return nullptr;
}

// A piece as the table sets it down: the vase and beaker (which hurt but
// can't be struck) wait for the table to wake; the chair stays as it is.
void dress_piece(Enemy& p, const Enemy& table, const EnemyContext& c) {
  static constexpr int kPictures[] = {10, 12, 14, 15};
  const auto* in = c.init_for(0xC2);
  p.anim_set = in ? in->at(0) : OVL | 2;
  p.palette = in ? in->at(3) : 0;
  p.frame = kPictures[p.params & 3];
  p.flags = 0;
  p.contact_damage = table.bite_damage;
  p.element = table.spin;
  p.half_w = table.sub ? table.sub >> 8 : 1;
  p.half_h = table.sub ? table.sub & 0xFF : 2;
  const bool chair = p.params >= 2;
  p.hitbox_state = chair ? 0 : 1;
  p.step = chair ? P_STILL : P_WAIT;
}

// Where a piece circles: an ellipse 18 px across and 8 up or down, centred
// 32 px above the table.
void orbit_point(const Enemy& table, const Enemy& p, int& x, int& y) {
  x = px(table) + (isin(p.turn) * 18 >> 12);
  y = py(table) - 32 + (icos(p.turn) * 8 >> 12);
}
}  // namespace ouija

void update_ouija_table(Enemy& e, EnemyContext& c) {
  using namespace ouija;
  if (e.defeated) {
    Enemy x = child(e, EnemyKind::Explosion);
    x.params = 1;
    spawn(c, x);
    c.sfx_at(sfx::OUIJA_TABLE_DEATH, px(e) - c.cam_x, py(e) - c.cam_y);
    e.gone = true;  // the pieces see it gone and fall
    return;
  }
  switch (e.step) {
    case T_SETUP: {
      const auto* in = c.init_for(0xC1);
      e.anim_set = in ? in->at(0) : OVL | 2;
      e.palette = in ? in->at(3) : 0;
      e.frame = 5;
      e.off_y = 2;
      e.step = T_SETTLE;
      break;
    }
    case T_SETTLE:
      if (collision3(e, c, kOuijaFeet) & 1) {
        // Vase, beaker and the chair: (dx, dy) from the table.
        const int spots[3][2] = {{-4, -16}, {2, -20}, {e.params ? 24 : -24, 0}};
        for (int k = 0; k < 3; ++k) {
          Enemy p = child(e, EnemyKind::OuijaPiece);
          p.params = k;
          p.tag = e.tag;
          p.object = e.object;
          set_px(p, px(e) + spots[k][0]);
          set_py(p, py(e) + spots[k][1]);
          if (k == 2) p.flip = e.params != 0;
          dress_piece(p, e, c);
          spawn(c, p);
        }
        e.step = T_DORMANT;
      }
      break;
    case T_DORMANT:
      if (dist_x(e, c) < 80 && dist_y(e, c) < 64) {
        face_player(e, c);
        for (int k = 0; k < 2; ++k)
          if (Enemy* p = piece(c, e, k)) p->mail |= AWAKE;
        set_step(e, T_WALK);
      }
      break;
    case T_WALK:
      if (e.step_s == 0) {
        e.timer = 128;
        e.step_s = 1;
      }
      if (!animate(e, kOuijaWalk)) face_player(e, c);
      collision2(e, c, kOuijaSlide);
      e.vx = e.flip ? FX(0.5) : -FX(0.5);
      if (--e.timer == 0) {
        e.timer = 192;
        if (Enemy* p = piece(c, e, e.cycle ? 0 : 1)) p->mail |= SENT;  // beaker first, then the vase
        e.cycle ^= 1;
      }
      break;
  }
}

namespace ouija {
// Thrown or not, a piece in the air heads somewhere: back to its orbit
// (P_RETURN, 1.5 px a frame toward its spot), round the orbit itself, or
// away at Alucard (4 px a frame, slowing by a 32nd each frame).
void aim(Enemy& p, int to_x, int to_y, int speed) {
  const int a = iatan2(to_y - py(p), to_x - px(p));
  p.vx = icos(a) * speed;
  p.vy = isin(a) * speed;
}

void circle(Enemy& p, const Enemy& table, EnemyContext& c) {
  int x, y;
  orbit_point(table, p, x, y);
  p.turn += p.params ? 48 : -48;  // the two go round opposite ways
  if (p.step == P_RETURN) {
    move(p);
    aim(p, x, y, 24);
    if (std::abs(x - px(p)) < 2 && std::abs(y - py(p)) < 2) p.step = P_ORBIT;
    return;
  }
  set_px(p, x);
  set_py(p, y);
  if (p.mail & SENT) {
    aim(p, c.player_x, c.player_y, 64);
    p.step = P_FLY;
  }
}

void fly(Enemy& p) {
  if ((p.mail & SENT) && p.hit_flags) {
    if (p.hit_flags & 0x80) p.mail &= ~SENT;  // it struck Alucard
    else p.vx = p.vy = 0;
  }
  move(p);
  p.vx -= p.vx / 32;
  p.vy -= p.vy / 32;
  const bool spent = std::abs(p.vx) < FX(0.5) && std::abs(p.vy) < FX(0.5);
  if (spent) {
    p.mail &= ~SENT;
    p.step = P_RETURN;
  }
}

// The table gone: it tumbles down, lands broken, and burns 32 frames later.
void tumble(Enemy& p, EnemyContext& c) {
  const int sx = px(p) - c.cam_x, sy = py(p) - c.cam_y;
  if (p.step_s == 2) {
    if (--p.timer) return;
    spawn(c, child(p, EnemyKind::Explosion));
    c.sfx_at(sfx::SMALL_FLAME_IGNITE, sx, sy);
    p.gone = true;
    return;
  }
  if (p.step_s == 0) {
    p.hitbox_state = 0;
    p.vx = p.vy = 0;
    p.step_s = 1;
  }
  p.rotate += 64;
  if (!(collision3(p, c, kOuijaPieceFeet) & 1)) return;
  p.rotate = 0;
  ++p.frame;
  p.timer = 32;
  c.sfx_at(sfx::SKULL_BONK, sx, sy);
  p.step_s = 2;
}
}  // namespace ouija

void update_ouija_piece(Enemy& e, EnemyContext& c) {
  using namespace ouija;
  if (e.step == P_STILL) return;  // the chair
  const Enemy* table = partner(c, e, EnemyKind::OuijaTable);
  if (!table && e.step < P_FALL) set_step(e, P_FALL);
  if (e.step == P_FALL) return tumble(e, c);
  if (e.step == P_WAIT) {
    if (e.mail & AWAKE) e.step = P_RETURN;
  } else if (e.step == P_FLY) {
    fly(e);
  } else {
    circle(e, *table, c);
  }
}

// ---------------------------------------------------------------------------
// Marionette (decomp: src/st/e_marionette.h). A puppet hanging on strings,
// facing as its parameter says, until Alucard is within 128 px across. Then
// it rattles up (from whichever slumped pose it was in) and keeps picking:
// bob toward him for a while (one of four spans); drop and slump against
// the floor (facing away from a wall beside it, or laughing when walled in
// on both sides) until he comes near or time passes; glide at him and stop;
// or lunge at him in an arc and maybe drift to a stop. Sometimes it hangs
// laughing until he comes within 64 px, then lunges or bobs. Beaten, it
// falls apart.

const GameTable<int16_t> kMarionetteSides("enemy.marionette_sides", 3);
const GameTable<int16_t> kMarionetteFeet("enemy.marionette_feet", 8);
const GameTable<int16_t> kMarionetteStrolls("enemy.marionette_strolls", 4);
const GameTable<uint8_t> kMarionetteBob("enemy.marionette_bob", 28);
const GameTable<uint8_t> kMarionetteRiseA("enemy.marionette_rise_a", 38);
const GameTable<uint8_t> kMarionetteRiseB("enemy.marionette_rise_b", 38);
const GameTable<uint8_t> kMarionetteRiseC("enemy.marionette_rise_c", 42);
const GameTable<uint8_t> kMarionetteDrift("enemy.marionette_drift", 18);
const GameTable<uint8_t> kMarionetteLaugh("enemy.marionette_laugh", 16);
const GameTable<uint8_t> kMarionetteLunge("enemy.marionette_lunge", 20);
const GameTable<uint8_t> kMarionetteGlide("enemy.marionette_glide", 12);
const GameTable<uint8_t> kMarionetteSettle("enemy.marionette_settle", 24);
const GameTable<uint8_t> kMarionetteSlumpA("enemy.marionette_slump_a", 38);
const GameTable<uint8_t> kMarionetteSlumpB("enemy.marionette_slump_b", 38);
const GameTable<uint8_t> kMarionetteSlumpC("enemy.marionette_slump_c", 42);

// A beaten enemy's picture comes apart: a piece for each of its parts,
// starting where the part lies (its middle). `set_up` gets the piece and
// the part's width and height. Without the picture's layout, 24 pieces that place
// themselves (the renderer leaves out those the picture lacks).
void break_into(Enemy& e, EnemyContext& c, EnemyKind kind, const std::function<void(Enemy&, int w, int h)>& set_up) {
  const auto* parts = c.parts_of(e.anim_set, e.frame);
  const int n = parts ? int(parts->size()) : 24;
  for (int k = 0; k < n; ++k) {
    Enemy p = child(e, kind);
    p.anim_set = e.anim_set;
    p.palette = e.palette;
    p.frame = e.frame;
    p.params = k;  // which part
    p.z = e.z + 2;
    int w = 0, h = 0;
    if (parts) {
      const auto& q = (*parts)[size_t(k)];
      w = q[2];
      h = q[3];
      const int dx = q[0] + w / 2;
      set_px(p, px(e) + (e.flip ? -dx : dx));
      set_py(p, py(e) + q[1] + h / 2);
      p.cycle = 1;  // in its place already
    }
    set_up(p, w, h);
    spawn(c, p);
  }
}

namespace marionette {
enum Step { SETUP, HANG, RISE = 3, BOB, SLUMP, GLIDE, LUNGE, LAUGH, DRIFT, FALL_APART };

// The animation a rise or slump plays, kept by number in e.cycle.
const uint8_t* anim_by(int n) {
  switch (n) {
    case 0: return kMarionetteRiseA;
    case 1: return kMarionetteRiseB;
    case 2: return kMarionetteRiseC;
    case 3: return kMarionetteSlumpA;
    case 4: return kMarionetteSlumpB;
    default: return kMarionetteSlumpC;
  }
}

// Moves, then settles on a floor below (1) or under a ceiling above (2), and
// stops at a wall ahead found by five probes down its side (4). The sides
// table: floor probe, ceiling probe, reach ahead.
int dangle(Enemy& e, const EnemyContext& c) {
  move(e);
  int hit = 0;
  const int x = px(e);
  const Collider below = col(c, x, py(e) + kMarionetteSides[0]);
  if (below.effects & fx_bits::SOLID) {
    set_py(e, py(e) + below.top);
    e.vy = 0;
    hit |= 1;
  }
  const int top = py(e) + kMarionetteSides[1];
  const Collider above = col(c, x, top);
  if (above.effects & fx_bits::SOLID) {
    set_py(e, py(e) + above.bottom);
    e.vy = 0;
    hit |= 2;
  }
  const int reach = e.vx > 0 ? kMarionetteSides[2] : -kMarionetteSides[2];
  for (int k = 0, y = top + 2; k < 5; ++k, y += 5) {
    const Collider side_k = col(c, px(e) + reach, y);
    if ((side_k.effects & fx_bits::BLOCK) && !(side_k.effects & fx_bits::FLOOR_SLOPE)) {
      set_px(e, px(e) + (e.vx > 0 ? side_k.left : side_k.right));
      e.vx = 0;
      hit |= 4;
      break;
    }
  }
  return hit;
}

// Its speed toward Alucard for a lunge: his distance (held to 32-160 px)
// times `per`.
fx lunge_speed(const Enemy& e, const EnemyContext& c, int per) {
  const fx v = fx(std::clamp(dist_x(e, c), 0x20, 0xA0) * per);
  return e.flip ? v : -v;
}

// The end of a glide or lunge: settle, then bob or slump.
void settle(Enemy& e, EnemyContext& c) {
  if (animate(e, kMarionetteSettle)) return;
  if (c.rnd() & 1) {
    set_step(e, BOB);
  } else {
    set_step(e, SLUMP);
    e.pose = 10;
  }
}

void fall_apart(Enemy& e, EnemyContext& c) {
  // The pieces are drawn in the stage's first palette, greys (the original
  // reads past the marionette's own set-up for it, to a 0).
  break_into(e, c, EnemyKind::MarionettePiece, [](Enemy& p, int w, int h) {
    p.palette = 0x8000;
    p.delay = w + h;  // the big ones bounce about for a while
  });
}
}  // namespace marionette

void update_marionette(Enemy& e, EnemyContext& c) {
  using namespace marionette;
  if (e.defeated && e.step < FALL_APART) {
    e.hitbox_state = 0;
    set_step(e, FALL_APART);
    c.sfx_at(sfx::MARIONETTE_YELL, px(e) - c.cam_x, py(e) - c.cam_y);
  }
  int hit = 0;
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(0x31);
      e.anim_set = in ? in->at(0) : OVL | 8;
      e.palette = in ? in->at(3) : 0;
      e.frame = 34;
      e.flip = e.params & 1;
      e.step = HANG;
      break;
    }
    case HANG:
      e.frame = 34;
      collision3(e, c, kMarionetteFeet);
      if (dist_x(e, c) < 0x80) set_step(e, RISE);
      break;
    case RISE:
      if (e.step_s == 0) {
        c.sfx_at(sfx::MARIONETTE_RATTLE, px(e) - c.cam_x, py(e) - c.cam_y);
        e.vx = e.vy = 0;
        if (e.frame == 8) e.cycle = 0;
        else if (e.frame == 25) e.cycle = 1;
        else if (e.frame == 34) e.cycle = 2;
        e.step_s = 1;
      }
      if (!animate(e, anim_by(e.cycle))) set_step(e, (c.rnd() & 1) ? BOB : LAUGH);
      dangle(e, c);
      e.vy += FX(0.5 / 16);
      if (e.pose == 10 && e.pose_timer == 0) e.vy = -FX(1);
      break;
    case BOB:
      if (e.step_s == 0) {
        e.timer = kMarionetteStrolls[size_t(c.rnd() & 3)];
        e.step_s = 1;
      }
      if (!animate(e, kMarionetteBob)) face_player(e, c);
      if (dangle(e, c) & 4) e.flip = !e.flip;
      e.vx = e.flip ? FX(0.5) : -FX(0.5);
      e.vy += 0x400;
      if (--e.timer == 0) {
        set_step(e, (c.rnd() & 1) ? GLIDE : SLUMP);
        if (dist_x(e, c) > 0x60) set_step(e, SLUMP);
      }
      break;
    case SLUMP:
      hit = dangle(e, c);
      e.vy += FX(1.0 / 16);
      if (e.step_s == 0) {
        if (hit & 1) e.step_s = 1;
      } else if (e.step_s == 1) {
        if (col(c, px(e), py(e) + 0x1C).effects & fx_bits::FLOOR_SLOPE) {
          set_step(e, LAUGH);
          break;
        }
        // A wall either side turns it away; walled in both sides, it laughs.
        const int y = py(e) + 0x18;
        const bool wall_right = col(c, px(e) + 0x18, y).effects & fx_bits::SOLID;
        const bool wall_left = col(c, px(e) - 0x18, y).effects & fx_bits::SOLID;
        if (wall_right) e.flip = false;
        if (wall_right && wall_left) {
          set_step(e, LAUGH);
          break;
        }
        if (wall_left) e.flip = true;
        e.cycle = 3 + (wall_right || wall_left) + (c.rnd() & 1);
        e.vx = 0;
        e.vy = e.pose > 0 ? 0 : -FX(1);
        e.step_s = 2;
        c.sfx_at(sfx::MARIONETTE_RATTLE, px(e) - c.cam_x, py(e) - c.cam_y);
        e.timer = 0x30;
      } else if (!animate(e, anim_by(e.cycle))) {
        if (dist_x(e, c) < 0x100) --e.timer;
        if (e.timer == 0 || dist_x(e, c) < 0x60) set_step(e, RISE);
      }
      break;
    case GLIDE:
      if (e.step_s == 0) {
        face_player(e, c);
        e.vy = 0;
        e.vx = e.flip ? FX(0.75) : -FX(0.75);
        e.step_s = 1;
        if (!(c.rnd() & 1)) set_step(e, LUNGE);
      } else if (e.step_s == 1) {
        if (dangle(e, c) & 4) e.vx = 0;
        if (!animate(e, kMarionetteLunge)) {
          set_sub(e, 2);
          e.vx = e.flip ? FX(1.125) : -FX(1.125);
          e.timer = 0x80;
        }
      } else if (e.step_s == 2) {
        animate(e, kMarionetteGlide);
        hit = dangle(e, c);
        if (hit & 4) e.vx = 0;
        if (--e.timer == 0 || (hit & 4)) {
          e.vx = e.vy = 0;
          set_sub(e, 3);
        }
      } else {
        settle(e, c);
      }
      break;
    case LUNGE:
      if (e.step_s == 0) {
        face_player(e, c);
        e.vx = lunge_speed(e, c, 0x200);
        e.vy = -FX(2);
        e.step_s = 1;
      } else if (e.step_s == 1) {
        if (!animate(e, kMarionetteLunge)) set_sub(e, 2);
        if (dangle(e, c) & 4) e.vx = 0;
        e.vy += FX(0.5 / 16);
        e.timer = 0x10;
      } else if (e.step_s == 2) {
        animate(e, kMarionetteGlide);
        hit = dangle(e, c);
        if (hit & 4) e.vx = 0;
        e.vy += FX(1.0 / 16);
        e.vx = lunge_speed(e, c, 0x280);
        if (e.timer && !--e.timer && !(c.rnd() & 1)) {
          set_step(e, DRIFT);
        } else if (hit & 1) {
          e.vx = e.vy = 0;
          set_sub(e, 3);
        }
      } else {
        settle(e, c);
      }
      break;
    case LAUGH:
      dangle(e, c);
      e.vy += FX(0.5 / 16);
      if (e.step_s == 0) {
        e.timer = 0x80;
        c.sfx_at(sfx::MARIONETTE_LAUGH, px(e) - c.cam_x, py(e) - c.cam_y);
        e.step_s = 1;
      } else if (e.step_s == 1) {
        animate(e, kMarionetteLaugh);
        // The laugh's last two pairs play once it is over: after its time,
        // or sooner (then a lunge) when Alucard comes close.
        if (--e.timer == 0) { set_sub(e, 2); e.pose = 5; }
        if (dist_x(e, c) < 0x40) { set_sub(e, 3); e.pose = 5; }
      } else if (!animate(e, kMarionetteLaugh)) {
        set_step(e, e.step_s == 2 ? BOB : GLIDE);
      }
      break;
    case DRIFT:
      dangle(e, c);
      e.vx -= e.vx / 24;
      e.vy -= e.vy / 24;
      if (!animate(e, kMarionetteDrift)) set_step(e, BOB);
      break;
    case FALL_APART:
      fall_apart(e, c);
      e.frame = 0;
      e.gone = true;
      break;
  }
  // A lower, smaller box in the crouched and slumped pictures.
  const int f = e.frame;
  const bool low = f == 0 || (f >= 8 && f <= 13) || (f >= 25 && f <= 31) || (f >= 34 && f <= 37);
  e.off_back = 1;
  e.off_y = low ? 16 : 5;
  e.half_w = 3;
  e.half_h = low ? 11 : 18;
}

// A piece of a beaten marionette: thrown up a little either way, it tumbles
// and falls. The big ones (width and height 48 or more together) bounce on
// the floor, half as high each time, for up to 256 frames; the others burn
// away after a short while.
constexpr int kBigPiece = 48;
void update_marionette_piece(Enemy& e, EnemyContext& c) {
  enum { START, BIG, SMALL };
  if (e.step == START) {
    if (!e.cycle) {  // the picture's layout isn't known: spread over the body
      e.x += fx_from_int(((e.params * 5) % 13) - 6);
      e.y += fx_from_int(((e.params * 7) % 29) - 14);
    }
    e.vx = ((c.rnd() & 31) << 12) - FX(1);
    e.vy = -((c.rnd() & 31) << 12);
    const bool big = e.delay >= kBigPiece;
    e.timer = big ? 0x100 : (c.rnd() & 15) * 4 + 8;
    e.step = big ? BIG : SMALL;
  }
  move(e);
  if (e.step == BIG) {
    const Collider k = col(c, px(e), py(e) + 4);
    if (k.effects & fx_bits::SOLID) {
      set_py(e, py(e) + k.top);
      if (e.vy < FX(0.25)) e.timer = 1;
      e.vy = -e.vy;
      e.vy -= e.vy / 2;
    }
  }
  e.rotate += e.vx > 0 ? -32 : 32;
  e.vy += 0x1800;
  if (--e.timer == 0) {
    spawn(c, child(e, EnemyKind::Explosion));
    e.gone = true;
  }
}

// ---------------------------------------------------------------------------
// Stone Rose (decomp: src/st/no0/e_stone_rose.c): a flower on a long stalk
// of stone, twelve parts: the root (part 0), ten stalk pieces and the
// flower (part 11). Each piece hangs 7 px from the one before along that
// one's angle, and each angle sways on its own wave, wider up the stalk.
// Only the flower can be beaten; the stalk pieces hurt by turns.
//
// The flower spits a bouncing seed every 32 frames. Struck, the whole stalk
// droops, then straightens. Struck while weak (30 HP or less) for the first
// time, it opens instead, and from then on sprays a wave of drifting seeds
// every 64 frames. Beaten, every part blows up, the flower first, the root
// last with a burst of explosions thrown out sideways.
//
// The parts keep: timer; cycle the spit count; turn the wave's phase;
// anchor the stalk's base angle; delay the wave's size; crawl the angle the
// next piece hangs along; aux_state the root's breathing step; turn_left
// the flower's recoil; held whether it has opened; death_x which animation
// plays.

const GameTable<std::array<int, 4>> kRoseVolleys("enemy.rose_volleys", 3);
const GameTable<uint16_t> kRoseSting("enemy.rose_sting", 6);
const GameTable<uint16_t> kRoseSpit("enemy.rose_spit", 20);
const GameTable<uint16_t> kRoseOpen("enemy.rose_open", 38);
const GameTable<uint16_t> kRoseSpray("enemy.rose_spray", 12);
const GameTable<uint16_t> kRoseSporeAnim("enemy.rose_spore", 6);
const GameTable<int16_t> kRoseSway("enemy.rose_sway", 16);

namespace stone_rose {
enum Step { SETUP, IDLE, SPIT, OPEN, SPRAY, DROOP, RECOVER, BLOW_UP, CRUMBLE, LAST_BLAST };
enum Anim { STING, SPITTING, OPENING, SPRAYING };
constexpr int FLOWER = 11, PARTS = 12;
constexpr int kBaseAngle = 0x480;

const uint16_t* anim(int n) {
  switch (n) {
    case STING: return kRoseSting;
    case SPITTING: return kRoseSpit;
    case OPENING: return kRoseOpen;
    default: return kRoseSpray;
  }
}

Enemy* part(EnemyContext& c, const Enemy& e, int n) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == EnemyKind::StoneRose && o.tag == e.tag && o.params == n) return &o;
  return nullptr;
}

// The original's C rand() (two of our rolls make its 16 bits).
// TODO(verify): the original draws these from its C library's generator,
// not from the game's Random().
int roll16(EnemyContext& c) { return c.rnd() | c.rnd() << 8; }

// A sprayed seed sent on its way: roughly level, away from where the flower
// faces (that is, toward Alucard), from a spot a little ahead of it, its
// wave starting at a random point.
void launch_spore(Enemy& s, EnemyContext& c) {
  const auto* in = c.init_for(0x57);
  s.anim_set = in ? in->at(0) : OVL | 12;
  s.palette = in ? in->at(3) : 0;
  s.z = ZCENTER + 0x10;
  s.timer = roll16(c) & 0x7FFF;
  const int heading = 0x700 + (roll16(c) & 0x1FF);  // 157.5 degrees and up to 45 more
  const int ahead = s.flip ? -1 : 1;
  s.vx = -ahead * icos(heading) * 16;
  s.vy = isin(heading) * 16;
  const int jx = (roll16(c) & 7) - 4, jy = (roll16(c) & 7) - 4;
  set_px(s, px(s) + 12 * ahead + jx);
  set_py(s, py(s) + jy);
  s.step = 1;
}

// A volley from the table of volleys: what kind, how many in all (row 0 a
// seed, row 1 the spray of six, row 2 the root's death burst).
void volley(Enemy& from, EnemyContext& c, int row, EnemyKind kind) {
  const int count = kRoseVolleys[size_t(row)][1] & 0xFF;
  for (int k = 0; k < count; ++k) {
    Enemy s = child(from, kind);
    s.params = k;
    s.hitbox_state = 3;
    s.max_hp = s.hp = 1;  // any hit breaks it
    s.flags = eflag::DESTROY_OFF;
    if (kind == EnemyKind::RoseSeed) {
      s.contact_damage = from.bite_damage;
      s.element = from.spin;
      s.half_w = from.sub ? from.sub >> 8 : 2;
      s.half_h = from.sub ? from.sub & 0xFF : 2;
    } else {
      s.contact_damage = from.attack_timer;
      s.element = from.timer2;
      s.half_w = from.death_y ? from.death_y >> 8 : 2;
      s.half_h = from.death_y ? from.death_y & 0xFF : 2;
      launch_spore(s, c);
    }
    spawn(c, s);
  }
}

// One batch of the root's death burst: explosions thrown out sideways (and
// up), a batch every few frames until the volley's count is out.
void burst(Enemy& root, EnemyContext& c) {
  const auto& v = kRoseVolleys[2];
  for (int k = 0; k < (v[2] & 0x7F); ++k) {
    Enemy b = child(root, EnemyKind::RoseBurst);
    b.params = 1;
    const int a = roll16(c) & 0x7FF;  // somewhere in the upper half
    b.ax = (icos(a) << 4) * 4;
    b.ay = -(isin(a) << 4) * 4;
    spawn(c, b);
  }
  root.cycle += v[2] & 0x7F;
}

// Struck: every part droops and straightens; the flower's first hit while
// weak opens it instead.
void react(Enemy& e, Enemy& flower, EnemyContext& c) {
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if (flower.defeated) {
    c.sfx_at(sfx::STONE_ROSE_DEATH, sx, sy);
    for (int n = 0; n < PARTS; ++n)
      if (Enemy* p = part(c, e, n)) {
        p->hitbox_state = 0;
        p->step = BLOW_UP;
        p->timer = 0xC0;
      }
    return;
  }
  if (flower.step == OPEN || flower.step == DROOP || flower.step == RECOVER) return;
  if (flower.hp >= 31 || e.params != FLOWER || e.held) {
    c.sfx_at(sfx::STONE_ROSE_PAIN, sx, sy);
    if (e.step != RECOVER && e.step != DROOP) e.step_s = e.step;
    e.step = DROOP;
    e.timer = 0x28;
    if (flower.hp > 30 && e.params == FLOWER) start_frames(e, STING);
  } else {
    e.held = true;
    start_frames(e, OPENING);
    e.step = OPEN;
  }
}
}  // namespace stone_rose

void update_stone_rose(Enemy& e, EnemyContext& c) {
  using namespace stone_rose;
  const int n = e.params;
  if (e.step < BLOW_UP) {
    // Nothing moves while the root is well off screen.
    if (const Enemy* root = part(c, e, 0)) {
      const int sx = px(*root) - c.cam_x, sy = py(*root) - c.cam_y;
      if (sx > 0x180 || sx < -0x80 || sy > 0x180 || sy < 0) return;
    }
  }
  Enemy* flower = n == FLOWER ? &e : part(c, e, FLOWER);
  if (flower && (flower->hit_flags & 0xF) && e.step < BLOW_UP) react(e, *flower, c);
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(0x55);
      e.anim_set = in ? in->at(0) : OVL | 12;
      e.palette = in ? in->at(3) : 0;
      e.frame = n == 0 ? 1 : n == FLOWER ? 2 : 9;
      e.z = ZCENTER - 0x20 + n * 2;
      e.flip = side(e, c) & 1;
      if (n == 0) {
        e.half_w = e.half_h = 12;
        e.off_back = -8;
        e.off_y = 8;
      }
      if (n == FLOWER) {
        e.half_w = 16;
        e.half_h = 8;
        e.off_back = 16;
        e.off_y = 0;
        e.flags &= ~eflag::KEEP_ALIVE;
      } else {
        e.hp = e.max_hp = 0x7FFF;
      }
      e.turn = n * 0x180;
      e.anchor = kBaseAngle;
      e.delay = n * 0x40 + 0x100;
      if (n < 3) e.delay = e.delay * (n + 1) / 4;
      e.step = IDLE;
      break;
    }
    case IDLE:
      ++e.cycle;
      e.turn += 0x30;
      if ((e.cycle & 0x1F) == 0x1F && n == FLOWER) {
        start_frames(e, SPITTING);
        c.sfx_at(sfx::SEED_SPIT, sx, sy);
        e.step = SPIT;
      }
      break;
    case SPIT:
      e.turn += 0x30;
      play_frames(e, anim(e.death_x));
      if (e.pose == 8 && e.pose_timer == 47) {
        c.sfx_at(sfx::STONE_ROSE_SEED, sx, sy);
        volley(e, c, 0, EnemyKind::RoseSeed);
      }
      if (e.pose_timer < 0) {
        e.step = IDLE;
        e.frame = 2;
      }
      break;
    case OPEN:
      e.turn += 0x100;
      e.turn_left += 0x180;
      // It shudders as it opens, the shudder fading after 64 frames.
      e.rotate = e.turn_left < 0x6000 ? isin(e.turn_left) >> 3 : 0;
      play_frames(e, anim(e.death_x));
      if (e.pose_timer < 0) {
        start_frames(e, SPRAYING);
        c.sfx_at(sfx::SEED_SPIT, sx, sy);
        ++e.step;
      }
      break;
    case SPRAY:
      e.half_w = 8;
      e.half_h = 28;
      e.off_back = 8;
      e.off_y = 0;
      e.turn += 0x30;
      play_frames(e, anim(e.death_x));
      if ((--e.cycle & 0x3F) == 0x1F) {
        c.sfx_at(sfx::STONE_ROSE_SEED, sx, sy);
        volley(e, c, 1, EnemyKind::RoseSpore);
      }
      break;
    case DROOP:
      if (n == FLOWER) play_frames(e, anim(e.death_x));
      e.anchor -= 8;
      e.turn += 0xC0;
      if (--e.timer == 0) {
        e.timer = 12;
        e.step = RECOVER;
      }
      break;
    case RECOVER:
      if (n == FLOWER) play_frames(e, anim(e.death_x));
      if (e.timer > 0) {
        --e.timer;
        break;
      }
      e.turn += 0x30;
      e.anchor += 0x10;
      if (e.anchor >= kBaseAngle) {
        e.anchor = kBaseAngle;
        e.step = e.step_s;
        if (n == FLOWER && (e.step == SPIT || e.step == IDLE)) {
          // Back to the end of its spit: one more seed.
          e.death_x = SPITTING;
          e.pose = 7;
          e.pose_timer = 1;
          e.step = SPIT;
        }
      }
      break;
    case BLOW_UP:
      // TODO(verify): every part plays this; one sound stands for the twelve.
      if (n == 0 && (c.timer & 7) == 0) c.sfx_at(sfx::EXPLODE_B, sx, sy);
      e.turn += 0x180;
      if (n == FLOWER && (e.timer & 1) == 0) {
        Enemy x = child(e, EnemyKind::Explosion);
        x.params = 1;
        x.z = e.z + 2;
        set_px(x, px(e) + (roll16(c) & 0x1F) - (e.flip ? 0x1F : 0xF));
        set_py(x, py(e) + (roll16(c) & 0x1F) - 0x10);
        spawn(c, x);
      }
      if (--e.timer == 0) {
        e.step = CRUMBLE;
        e.timer = (PARTS - n) * 2;
      }
      break;
    case CRUMBLE:
      if (--e.timer == 0) {
        if (n == FLOWER) c.sfx_at(sfx::STUTTER_EXPLODE_B, sx, sy);
        e.step = LAST_BLAST;
        if (n != 0) {
          Enemy x = child(e, EnemyKind::Explosion);
          x.params = 1;
          set_py(x, py(e) + 8);
          spawn(c, x);
          e.gone = true;
          return;
        }
        // The root: the first batch of its burst, and a flash (path: its
        // reach and brightness, for drawing).
        e.path = {0, 0x80};
        e.cycle = 0;
        burst(e, c);
        e.frame = 0;
        e.timer = 24;
        return;
      }
      break;
    case LAST_BLAST: {
      const auto& v = kRoseVolleys[2];
      const int every = v[3] & 0x7F;
      if (e.path.size() == 2) {
        e.path[0] += 4;
        if (e.path[1] > 8) e.path[1] -= 6;
      }
      if (--e.timer == 0) {
        e.gone = true;
      } else if (e.cycle < (v[1] & 0xFF) && every && (24 - e.timer) % every == 0) {
        burst(e, c);
      }
      return;
    }
  }
  if (e.step < BLOW_UP && n != 0 && n != FLOWER) e.hitbox_state = ((n ^ int(c.timer)) & 1) ? 0 : 3;
  e.crawl = e.anchor + (isin(e.turn) * e.delay >> 12);
  if ((c.timer & 7) == 0 || e.step >= BLOW_UP) e.aux_state = (e.aux_state + 1) & 0xF;
  // The root breathes; the lowest stalk pieces are drawn a little larger.
  static constexpr int kGrow[] = {0, 0x30, 0x20, 0x10, 8};
  const int grow = n == 0 ? kRoseSway[size_t(e.aux_state)] : n < 5 ? kGrow[n] : 0;
  e.scale_x = e.scale_y = 0x100 + grow;
  if (n != 0 && e.step < CRUMBLE) {
    if (const Enemy* below = part(c, e, n - 1)) {
      if (n == FLOWER) {
        e.x = below->x;
        e.y = below->y;
      } else {
        e.x = below->x + (icos(below->crawl) << 4) * 7;
        e.y = below->y - (isin(below->crawl) << 4) * 7;
      }
    }
  }
}

// The flower's seed: thrown 40 px out at 1.75 px a frame, it falls, bounces
// twice (at half its speed across), turns back at walls, and breaks on its
// third landing. It points the way it flies.
void update_rose_seed(Enemy& e, EnemyContext& c) {
  if (e.defeated) {
    c.sfx_at(sfx::SMALL_FLAME_IGNITE, px(e) - c.cam_x, py(e) - c.cam_y);
    spawn(c, child(e, EnemyKind::Explosion));
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    const auto* in = c.init_for(0x56);
    e.anim_set = in ? in->at(0) : OVL | 12;
    e.palette = in ? in->at(3) : 0;
    e.frame = 44;
    e.vx = e.flip ? -FX(1.75) : FX(1.75);
    set_px(e, px(e) + (e.flip ? -40 : 40));
    e.timer = 2;
    e.step = 1;
  } else {
    move(e);
    const Collider floor = col(c, px(e), py(e) + 4);
    if (floor.effects & fx_bits::SOLID) {
      if (e.timer == 0) {
        spawn(c, child(e, EnemyKind::Explosion));
        e.gone = true;
        return;
      }
      set_py(e, py(e) + floor.top);
      e.vx >>= 1;
      e.vy = -FX(2);
      --e.timer;
    }
    if (col(c, px(e) + (e.vx < 0 ? -6 : 8), py(e)).effects & fx_bits::SOLID) {
      e.vx = -e.vx;
      e.vy = 0;
    }
  }
  e.vy += FX(1.5 / 16);
  e.rotate = (iatan2(-e.vy, e.vx) + 0x600) & 0xFFF;
}

// One of the open flower's six seeds (set off by launch_spore): it drifts
// on in a gentle wave until it meets a wall, or is struck.
void update_rose_spore(Enemy& e, EnemyContext& c) {
  const bool walled = (col(c, px(e), py(e)).effects & fx_bits::SOLID) != 0;
  if (e.defeated || walled) {
    if (e.defeated) c.sfx_at(sfx::SMALL_FLAME_IGNITE, px(e) - c.cam_x, py(e) - c.cam_y);
    spawn(c, child(e, EnemyKind::Explosion));
    e.gone = true;
    return;
  }
  play_frames(e, kRoseSporeAnim);
  e.x += e.vx;
  e.y += e.vy + isin(e.timer) * 4;  // the wave: up to a quarter pixel a frame
  e.timer += 0x60;
}

// An explosion of the root's death burst, thrown out at up to 4 px a frame
// in a random direction above the level.
void update_rose_burst(Enemy& e) {
  // An explosion whose rise was replaced by the throw (ax, ay: set when the
  // root made it) and which also travels sideways.
  const bool fresh = e.step == 0;
  if (!fresh) e.x += e.ax;
  update_explosion(e);
  if (fresh) {
    e.vy = e.ay;
    e.z = ZCENTER + 0x20;
  }
}

// ---------------------------------------------------------------------------
// Ctulhu (decomp: src/st/e_ctulhu.h). A winged demon. Landed, it breathes
// and looks about (turning round halfway through each 64 frames); seeing
// Alucard within 72 px ahead it hops after him, otherwise it takes off,
// cruises 32 px up for 128 frames (turning at ledges) and lands. Hopping
// it keeps a count: every third hop it spits one fireball aimed at him
// (within 56 degrees up or down), the hop after that three in a fan, and
// every third fan (or at once past x 1024) an ice wave along the floor.
// It turns back 128 px short of the camera's limits. Alucard fallen, it
// lands and laughs until he is back. Beaten, its picture burns away from
// the feet up amid explosions.
//
// It keeps: timer; anchor the height it cruises at, then the burn line;
// cycle the hops left before it spits; turn the fans thrown; art the
// picture burning.

const GameTable<int16_t> kCtulhuCruise("enemy.ctulhu_cruise", 4);
const GameTable<int16_t> kCtulhuFeet("enemy.ctulhu_feet", 8);
const GameTable<uint8_t> kCtulhuShockwave("enemy.ctulhu_shockwave", 44);
const GameTable<uint8_t> kCtulhuBreathe("enemy.ctulhu_breathe", 14);
const GameTable<uint8_t> kCtulhuGloat("enemy.ctulhu_gloat", 16);
const GameTable<uint8_t> kCtulhuCackle("enemy.ctulhu_cackle", 6);
const GameTable<uint8_t> kCtulhuFlap("enemy.ctulhu_flap", 10);
const GameTable<uint8_t> kCtulhuSpitOne("enemy.ctulhu_spit_one", 32);
const GameTable<uint8_t> kCtulhuTakeOff("enemy.ctulhu_take_off", 14);
const GameTable<uint8_t> kCtulhuSpitThree("enemy.ctulhu_spit_three", 60);
const GameTable<uint8_t> kCtulhuFireballAnim("enemy.ctulhu_fireball", 12);
const GameTable<uint8_t> kCtulhuLand("enemy.ctulhu_land", 24);
const GameTable<int16_t> kCtulhuSpread("enemy.ctulhu_spread", 3);

namespace ctulhu {
enum Step { SETUP, SETTLE, WATCH, FLY, HOP = 5, FAN, SPIT, ICE_WAVE, GLOAT, BURN };

// Its shots: a fireball turned `angle` from straight ahead, or the ice wave.
void shoot(Enemy& e, EnemyContext& c, int angle, int dy, int z) {
  Enemy f = child(e, EnemyKind::CtulhuFireball);
  set_px(f, px(e) + (e.flip ? 0x10 : -0x10));
  set_py(f, py(e) + dy);
  f.rotate = angle;
  f.z = z;
  f.contact_damage = e.bite_damage;
  f.element = e.spin;
  f.half_w = e.sub ? e.sub >> 8 : 6;
  f.half_h = e.sub ? e.sub & 0xFF : 6;
  f.hitbox_state = 3;
  f.max_hp = f.hp = 1;
  f.flags = eflag::DESTROY_OFF;
  spawn(c, f);
}

void ice_wave(Enemy& e, EnemyContext& c) {
  Enemy w = child(e, EnemyKind::CtulhuShockwave);
  set_px(w, px(e) + (e.flip ? 0x20 : -0x20));
  w.z = e.z + 1;
  w.contact_damage = e.attack_timer;
  w.element = e.timer2;
  w.half_w = e.death_y ? e.death_y >> 8 : 13;
  w.half_h = e.death_y ? e.death_y & 0xFF : 44;
  w.off_back = 7;
  w.hitbox_state = 1;  // can't be struck
  w.flags = 0;
  spawn(c, w);
}

// Landing from a hop or a flight: down onto the floor with a thud.
bool touch_down(Enemy& e, EnemyContext& c) {
  e.frame = 6;
  if (!(collision3(e, c, kCtulhuFeet) & 1)) return false;
  c.sfx_at(sfx::EXPLODE_B, px(e) - c.cam_x, py(e) - c.cam_y);
  return true;
}

// After a hop lands: where to turn, and what comes next.
void after_hop(Enemy& e, EnemyContext& c) {
  if (dist_x(e, c) > 0x40) face_player(e, c);
  set_sub(e, 0);
  const int x = px(e);
  if (e.cycle == 1) {
    set_step(e, FAN);
    if (x > 0x400) {  // chased far enough: the ice wave, facing back
      e.flip = true;
      e.turn = 3;
    }
    if (++e.turn > 2) {
      e.turn = 0;
      set_step(e, ICE_WAVE);
    }
  } else if (e.flip && x > c.bound_right - 0x80) {
    e.flip = false;
  } else if (!e.flip && x < c.bound_left + 0x80) {
    e.flip = true;
  }
}

void hop(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.vx = e.flip ? FX(1.5) : -FX(1.5);
      e.vy = -FX(4);
      e.frame = 21;
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      move(e);
      e.vy += FX(3.0 / 16);
      if (e.vy > 0) {
        e.step_s = 2;
        if (e.cycle == 0) {  // the top of every third hop: a fireball
          e.cycle = 2;
          set_step(e, SPIT);
        } else {
          --e.cycle;
        }
      }
      break;
    case 2:
      if (touch_down(e, c)) set_sub(e, 3);
      break;
    default:
      if (!animate(e, kCtulhuLand)) after_hop(e, c);
      break;
  }
}

void fly(Enemy& e, EnemyContext& c) {
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  auto flap = [&] {
    animate(e, kCtulhuFlap);
    if (e.pose_timer == 0 && e.pose == 3) c.sfx_at(sfx::WING_FLAP_A, sx, sy);
  };
  switch (e.step_s) {
    case 0:
      if (!animate(e, kCtulhuTakeOff)) {
        e.anchor = py(e) - 0x20;
        set_sub(e, 1);
      }
      break;
    case 1:
      e.vx = 0;
      e.vy = -FX(4);
      e.frame = 21;
      e.step_s = 2;
      [[fallthrough]];
    case 2:  // the leap up, until it passes its height or starts to drop
      move(e);
      e.vy += FX(3.0 / 16);
      if (py(e) <= e.anchor || e.vy > 0) e.step_s = 3;
      break;
    case 3: {  // settling onto its height a pixel a frame
      flap();
      const int off = py(e) - e.anchor;
      if (off == 0) {
        e.timer = 0x80;
        e.vy = 0;
        e.step_s = 4;
      } else {
        set_py(e, py(e) + (off < 0 ? 1 : -1));
      }
      break;
    }
    case 4: {  // cruising, turning at a ledge, until time is up over a floor
      flap();
      const int under = collision2(e, c, kCtulhuCruise);
      if (under & 0x80) e.flip = !e.flip;
      e.vx = e.flip ? FX(0.75) : -FX(0.75);
      if (e.timer) --e.timer;
      else if (under == 1) set_sub(e, 5);
      break;
    }
    case 5:
      if (touch_down(e, c)) set_sub(e, 6);
      break;
    default:
      if (!animate(e, kCtulhuLand)) set_step(e, WATCH);
      break;
  }
}

// Beaten: its last picture (art) stays where it fell and burns away from a
// line rising from below its feet to above its head (anchor, 0x28 to -0x28
// from its position, 2 px every other frame), big explosions bursting along
// it, then a moment more and it is gone.
void burn(Enemy& e, EnemyContext& c) {
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if (e.step_s == 0) {
    if (e.frame > 8 && e.frame < 19) e.frame = 20;
    e.art = e.frame;
    e.frame = 0;
    const auto* in = c.init_for(0xE9);
    e.palette = in ? in->at(3) : 0;
    e.flash = 0;
    e.step_s = 1;
    return;
  }
  if (e.step_s == 1) {
    e.anchor = 0x28;
    e.timer = 0x10;
    e.step_s = 2;
  }
  if (e.step_s == 3) {
    if (--e.timer == 0) e.gone = true;
    return;
  }
  if ((c.timer & 7) == 0) c.sfx_at(sfx::FM_EXPLODE_B, sx, sy);
  const int across = c.rnd() & 0x3F;
  if ((c.timer & 0xF) == 0) {
    Enemy x = child(e, EnemyKind::Explosion);
    set_px(x, px(e) - 0x20 + across);
    set_py(x, py(e) + 0x28 + e.anchor - 0x30);
    x.params = 3;
    spawn(c, x);
  }
  if (--e.timer == 0) {
    e.timer = 2;
    e.anchor -= 2;
    if (e.anchor < -0x28) {
      e.timer = 0x40;
      e.step_s = 3;
    }
  }
}
}  // namespace ctulhu

void update_ctulhu(Enemy& e, EnemyContext& c) {
  using namespace ctulhu;
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if (c.player_dead && e.step < GLOAT) set_step(e, GLOAT);
  if (e.defeated && e.step < BURN) {
    e.hitbox_state = 0;
    c.sfx_at(sfx::CTULHU_DEATH, sx, sy);
    set_step(e, BURN);
  }
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(0xE9);
      e.anim_set = in ? in->at(0) : OVL | 14;
      e.palette = in ? in->at(3) : 0;
      e.frame = 1;
      e.step = SETTLE;
      [[fallthrough]];
    }
    case SETTLE:
      if (collision3(e, c, kCtulhuFeet) & 1) {
        face_player(e, c);
        set_step(e, WATCH);
      }
      break;
    case WATCH:
      if (e.step_s == 0) {
        e.timer = 0x40;
        e.step_s = 1;
      }
      animate(e, kCtulhuBreathe);
      if (e.timer == 0x20) e.flip = !e.flip;  // a look the other way
      if (e.flip == !(side(e, c) & 1) && dist_x(e, c) < 0x48) set_step(e, HOP);
      if (--e.timer == 0) set_step(e, FLY);
      break;
    case FLY:
      fly(e, c);
      break;
    case HOP:
      hop(e, c);
      break;
    case SPIT:
      if (!animate(e, kCtulhuSpitOne)) {
        set_step(e, HOP);
        e.step_s = 2;
      }
      if (e.pose == 8 && e.pose_timer == 0) {
        // Aimed at him, measured from straight ahead and held to 56 degrees.
        const int ahead = (c.player_x - px(e)) * (e.flip ? 1 : -1);
        const int up = iatan2(py(e) - c.player_y, ahead);
        const int angle = std::clamp(up > 0x800 ? up - 0x1000 : up, -0x280, 0x280);
        if (dist_y(e, c) < 0x60) {
          c.sfx_at(sfx::FM_EXPLODE_SWISHES, sx, sy);
          shoot(e, c, angle, -0x16, e.z + 1);
        }
      }
      break;
    case FAN:
      if (!animate(e, kCtulhuSpitThree)) set_step(e, HOP);
      if (dist_y(e, c) < 0x60 && e.frame == 0x24 && e.pose_timer == 0) {
        c.sfx_at(sfx::FM_EXPLODE_SWISHES, sx, sy);
        for (int k = 0; k < 3; ++k) shoot(e, c, kCtulhuSpread[size_t(k)], -0x14, e.z);
      }
      break;
    case ICE_WAVE:
      if (!animate(e, kCtulhuShockwave)) set_step(e, WATCH);
      if (dist_y(e, c) < 0x60 && e.pose == 9 && e.pose_timer == 0) {
        c.sfx_at(sfx::CTULHU_LAUGH, sx, sy);
        c.sfx_at(sfx::FM_THUNDER_EXPLODE, sx, sy);
        ice_wave(e, c);
      }
      break;
    case GLOAT:
      if (e.step_s == 0) {
        if (collision3(e, c, kCtulhuFeet) & 1) {
          c.sfx_at(sfx::CTULHU_LAUGH, sx, sy);
          e.step_s = 1;
        }
      } else if (e.step_s == 1) {
        if (!animate(e, kCtulhuGloat)) set_sub(e, 2);
      } else {
        if ((c.timer & 0xF) == 0) c.sfx_at(sfx::CTULHU_ROAR, sx, sy);
        animate(e, kCtulhuCackle);
        if (!c.player_dead) set_step(e, WATCH);
      }
      break;
    case BURN:
      burn(e, c);
      break;
  }
  // Crouched to throw (pictures 11-14) it is lower and squatter.
  const bool crouched = e.frame >= 11 && e.frame < 15;
  e.off_back = crouched ? -18 : -1;
  e.off_y = crouched ? 17 : 1;
  e.half_w = crouched ? 22 : 19;
  e.half_h = crouched ? 22 : 38;
}

// Ctulhu's fireball: 3 px a frame along its angle, turned to face its way.
// (A blinking glow round it: render_enemy_lights.cpp.)
void update_ctulhu_fireball(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    const auto* in = c.init_for(0xEA);
    e.anim_set = in ? in->at(0) : OVL | 14;
    e.palette = in ? in->at(3) : 0;
    const int heading = e.flip ? -e.rotate : e.rotate + 0x800;
    e.vx = icos(heading) * 48;
    e.vy = isin(heading) * 48;
    e.step = 1;
  }
  animate(e, kCtulhuFireballAnim);
  move(e);
  if (e.defeated) {
    Enemy x = child(e, EnemyKind::Explosion);
    x.params = 2;
    spawn(c, x);
    e.gone = true;
  }
}

// The ice wave: 4 px a frame along the floor, flickering, until it leaves
// the screen well behind. Ice stands up in its wake (render_enemy_lights.cpp).
// Broken, it slows, dims and stretches upward for 16 frames.
void update_ctulhu_shockwave(Enemy& e, EnemyContext& c) {
  const auto* in = c.init_for(0xEB);
  const int pal = in ? in->at(3) : 0;
  e.palette = pal + (c.timer & 1 ? 0 : 1);
  if (e.step == 0) {
    e.anim_set = in ? in->at(0) : OVL | 14;
    e.frame = 44;
    e.blend = blend_mode::ADD;
    e.step = 1;
  }
  if (e.step == 2) {
    move(e);
    e.opacity -= 8;
    e.scale_y += 24;
    e.vx -= e.vx / 8;
    e.frame = c.timer & 1 ? 0 : 44;
    if (e.opacity <= 0) e.gone = true;
    return;
  }
  ++e.timer;
  e.vx = e.flip ? FX(4) : -FX(4);
  move(e);
  e.scale_y = (c.timer & 1) ? 264 : 248;
  if (e.defeated) {
    e.opacity = 0x80;
    e.hitbox_state = 0;
    e.step = 2;
  }
  const int sx = px(e) - c.cam_x;
  if (e.vx > 0 ? sx > 384 : sx < -128) e.gone = true;
}

// Little dust clouds kicked up along the floor: `count` puffs from (dx, dy),
// `gap` apart.
void dust(EnemyContext& c, const Enemy& e, int count, int dx, int dy, int gap) {
  for (int i = 0; i < count; ++i) {
    Enemy p = child(e, EnemyKind::GreyPuff);
    set_px(p, px(e) + dx + i * gap);
    set_py(p, py(e) + dy);
    p.params = i;
    p.z = e.z + 1;
    spawn(c, p);
  }
}

// ---------------------------------------------------------------------------
// Diplocephalus (decomp: src/st/no0/e_diplocephalus.c and
// e_diplocephalus_tail.c). A skeletal beast on four feet with a second,
// fire-spitting head at the end of its tail. It bobs twice, then plods
// toward Alucard a pair of feet at a time, bobbing between strides; struck
// (on its body or its head), or with a wall or drop 64 px ahead, it hops
// backward a pair of feet at a time (up to eight hops, stopping at a wall
// or drop behind it), drooling as it settles. Its back can be stood on and
// carries Alucard along. The head sways with the body's movement, flinches
// when struck and now and then spits a fireball that shoots out, slows,
// then homes in on him. Beaten, its tail bursts piece by piece from the
// head, the body drops to the floor and bursts, its feet and legs fly off
// trailing fire, and the body burns away.
//
// Its parts share a tag and stand in this order (params): 0 the body, 1-4
// the feet, 5-8 the legs (leg n + 4 on foot n), 9-15 the tail from its root
// to the head. The body moves the feet itself. The parts face the opposite
// way to the body (flip = !body.flip) and it walks the way they face.
//
// The body keeps: timer (frames into a bob or hop); turn (bobs since it
// last strode, later bursts made); delay (hops back so far); cycle (struck
// since it last strode, later a frame count); turn_left (which pair of feet
// goes next); aux_state (the foot leading it); crawl (this frame's hits, its
// own and its head's); mail (the head's hits, left there by the head); aux_x
// (where it stood last frame, for carrying a rider).

const GameTable<int32_t> kDiploFeetVx("enemy.diplo_feet_vx", 4);
const GameTable<int32_t> kDiploLegVx("enemy.diplo_leg_vx", 4);
const GameTable<int32_t> kDiploFling("enemy.diplo_fling", 16);
const GameTable<int16_t> kDiploBursts("enemy.diplo_bursts", 3);
const GameTable<int16_t> kDiploAhead("enemy.diplo_ahead", 5);
const GameTable<int16_t> kDiploBehind("enemy.diplo_behind", 5);
const GameTable<int16_t> kDiploUnder("enemy.diplo_under", 5);
const GameTable<int16_t> kDiploFootFloor("enemy.diplo_foot_floor", 8);
const GameTable<int16_t> kDiploLegFloor("enemy.diplo_leg_floor", 8);
const GameTable<int16_t> kDiploBodyFloor("enemy.diplo_body_floor", 8);
const GameTable<uint8_t> kDiploFootFrames("enemy.diplo_foot_frames", 4);
const GameTable<uint8_t> kDiploWalk("enemy.diplo_walk", 22);
const GameTable<uint8_t> kDiploHop("enemy.diplo_hop", 10);
const GameTable<uint8_t> kDiploFrontLeg("enemy.diplo_front_leg", 6);
const GameTable<uint8_t> kDiploBackLeg("enemy.diplo_back_leg", 6);
const GameTable<uint8_t> kDiploHeadIdle("enemy.diplo_head_idle", 30);
const GameTable<uint8_t> kDiploHeadPain("enemy.diplo_head_pain", 16);
const GameTable<uint8_t> kDiploHeadDeath("enemy.diplo_head_death", 32);
const GameTable<uint8_t> kDiploHeadSpit("enemy.diplo_head_spit", 34);
const GameTable<uint8_t> kDiploRipple("enemy.diplo_ripple", 10);
const GameTable<uint8_t> kDiploFireball("enemy.diplo_fireball", 22);
const GameTable<uint8_t> kDiploFireballOut("enemy.diplo_fireball_out", 28);

namespace diplo {
enum Step { SETUP, PLACE, DROP, BOB, STRIDE, HOP = 6, HOP_STEP, DIE = 11, FALL, BREAK_UP, BURN };
enum PartStep { P_SETUP, P_DROP, P_PLANTED, P_LEAP, P_AIR, P_DOWN, P_FLUNG, P_FLYING };
enum TailStep { T_SETUP, T_SWAY, T_STILL = 3, T_RIPPLE, T_IDLE, T_PAIN, T_HEAD_DIE, T_DIE, T_FALLING, T_POP, T_SPIT };
constexpr int ROOT = 9, HEAD = 15;
constexpr int BODY_ID = 0x10, FOOT_ID = 0x11, TAIL_ID = 0x12, FIREBALL_ID = 0x13;

Enemy* slot(EnemyContext& c, int tag, int n) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.tag == tag && o.params == n && o.kind >= EnemyKind::Diplocephalus && o.kind <= EnemyKind::DiploTail)
      return &o;
  return nullptr;
}

// Which of two floor points (dx toward `ahead`, dy) are solid: bit 1 the
// first, bit 0 the second.
int probe(const Enemy& e, const EnemyContext& c, const int16_t* pts, bool ahead) {
  int bits = 0;
  for (int k = 0; k < 2; ++k) {
    const int x = px(e) + (ahead ? pts[k * 2] : -pts[k * 2]);
    const bool solid = (col(c, x, py(e) + pts[k * 2 + 1]).effects & fx_bits::SOLID) != 0;
    bits = (bits << 1) | (solid ? 1 : 0);
  }
  return bits;
}
// The way is clear: no floor at the first point, floor at the second.
bool clear(const Enemy& e, const EnemyContext& c, const int16_t* pts) { return probe(e, c, pts, !e.flip) == 1; }

void dress(Enemy& p, const EnemyContext& c, int id, int fallback_set) {
  const auto* in = c.init_for(id);
  p.anim_set = in ? in->at(0) : fallback_set;
  p.palette = in ? in->at(3) : 0;
}

void explode_at(EnemyContext& c, const Enemy& e, int params, int dx, int dy, int dz) {
  Enemy x = child(e, EnemyKind::Explosion);
  set_px(x, px(e) + dx);
  set_py(x, py(e) + dy);
  x.params = params;
  x.z = e.z + dz;
  spawn(c, x);
}
void shake(EnemyContext& c) { if (c.shake) *c.shake = true; }

// A flung foot or leg trails fire: a small explosion every sixth frame.
void trail(Enemy& p, EnemyContext& c) {
  if (p.cycle++ <= 4) return;
  p.cycle = 0;
  explode_at(c, p, 2, 0, 0, 0);
}

// A foot's lift: a stride forward (low) or a hop back (high, the other
// way), each with its own pull on the way up.
struct Lift { fx across, up, pull; };
constexpr Lift kStrideLift{FX(1), -0x2AAA4, -0x71D};
constexpr Lift kHopLift{-0x22AAA, -0x7FFFE, 0x26AAA};

void lift(Enemy& f, const Lift& how) {
  f.vx = f.flip ? how.across : -how.across;
  f.vy = how.up;
  f.ay = how.pull;
  f.timer = 0;
  f.frame -= 1;  // the raised picture
  f.step = P_AIR;
}

// The foot comes down: a stamp, its planted picture, and dust behind the
// near pair.
void stamp(Enemy& f, const Enemy& body, EnemyContext& c) {
  c.sfx_at(sfx::DIPLOCEPHALUS_STOMP, px(f) - c.cam_x, py(f) - c.cam_y);
  f.vx = 0;
  f.vy = 0;
  f.frame += 1;
  f.step = P_DOWN;
  if (f.params > 2) return;
  const int way = (f.flip != ((body.step & 1) != 0)) ? 1 : -1;
  dust(c, f, 6, 6 * way, 16, -4 * way);
}

// One foot's step, moved by the body: it lands, waits planted, lifts on a
// stride (or hop back), arcs through the air and stamps down, then counts
// the frames since (the body reads them).
void step_foot(Enemy& f, const Enemy& body, EnemyContext& c) {
  if (f.step == P_SETUP) {
    dress(f, c, FOOT_ID, OVL | 9);
    f.off_y = 4;
    f.frame = kDiploFootFrames[size_t(f.params - 1)];
    f.step = P_DROP;
  }
  if (f.step == P_DROP) {
    if (collision3(f, c, kDiploFootFloor) & 1) f.step = P_PLANTED;
  } else if (f.step == P_PLANTED) {
    if (body.step >= STRIDE) lift(f, kStrideLift);
  } else if (f.step == P_LEAP) {
    lift(f, kHopLift);
  } else if (f.step == P_AIR) {
    ++f.timer;
    f.vy += f.ay;
    if (collision3(f, c, kDiploFootFloor) & 1) stamp(f, body, c);
  } else if (f.step == P_DOWN) {
    ++f.timer;
  }
}

// The three drops of drool it leaves as it settles after hopping back.
void drool(const Enemy& e, EnemyContext& c) {
  for (int i = 0; i < 3; ++i) {
    Enemy d = child(e, EnemyKind::DiploDrool);
    const int out = 24 + i * 4 + (c.rnd() & 3);
    set_px(d, px(e) + (e.flip ? -out : out));
    set_py(d, py(e) + 4 + i * 2);
    d.flags = 0;
    spawn(c, d);
  }
}

// At the start: everything facing the same way, the feet spread under it.
void assemble(Enemy& e, EnemyContext& c) {
  e.turn = e.delay = e.cycle = e.turn_left = 0;
  e.flip = side(e, c) & 1;
  const int back = e.flip ? 1 : 0;
  for (int i = 0; i < 4; ++i) {
    if (Enemy* f = slot(c, e.tag, 1 + i)) {
      f->flip = !e.flip;
      f->z = e.z + (i < 2 ? 8 : -8);
      const int across = ((i + back) & 1) ? -18 : 18;
      const int pair = (back ^ (i >> 1)) ? 9 : -9;
      f->x = e.x + fx_from_int(across + pair);
      f->y = e.y + FX(14);
      step_foot(*f, e, c);
    }
    if (Enemy* l = slot(c, e.tag, 5 + i)) {
      l->flip = !e.flip;
      l->z = e.z + (i < 2 ? 4 : -4);
    }
  }
  if (Enemy* r = slot(c, e.tag, ROOT)) {
    r->flip = !e.flip;
    r->z = e.z;
  }
}

// Beaten and down: its feet and legs fly off, it bursts, the torso goes.
void break_up(Enemy& e, EnemyContext& c) {
  const int row = c.rnd() & 1;
  for (int n = 1; n <= 8; ++n)
    if (Enemy* p = slot(c, e.tag, n)) {
      p->step = P_FLUNG;
      p->delay = row;
    }
  for (size_t k = 0; k < 3; ++k) explode_at(c, e, 3, kDiploBursts[k], 0, 9);
  shake(c);
  c.sfx_at(sfx::STUTTER_EXPLODE_C, px(e) - c.cam_x, py(e) - c.cam_y);
  e.cycle = e.turn = 0;
  e.frame = 0;
}

void burn(Enemy& e, EnemyContext& c) {
  if (e.cycle++ < 6) return;
  e.cycle = 0;
  if (e.turn >= 24) {
    e.gone = true;
    return;
  }
  for (int k = 0; k < 2; ++k) {
    const int dx = int8_t((c.rnd() & 0x3F) - 0x20), dy = int8_t((c.rnd() & 0x1F) - 0xF);
    explode_at(c, e, 1, dx, dy, 2);
  }
  if (!(c.timer & 2)) explode_at(c, e, 2, 0, 0, 0);
  ++e.turn;
}
}  // namespace diplo

void update_diplocephalus(Enemy& e, EnemyContext& c) {
  using namespace diplo;
  e.crawl = e.hit_flags | e.mail;
  if (e.defeated && e.step < DIE) e.step = DIE;
  auto foot = [&](int n) { return slot(c, e.tag, n); };
  switch (e.step) {
    case SETUP: {
      dress(e, c, BODY_ID, OVL | 9);
      const auto* in = c.init_for(BODY_ID);
      e.frame = in ? in->at(1) : 1;
      e.step = PLACE;
      [[fallthrough]];
    }
    case PLACE:
      assemble(e, c);
      e.step = DROP;
      break;
    case DROP: {  // falling with its feet until all four stand
      if (Enemy* f = foot(1)) {
        e.vx = f->vx;
        e.vy = f->vy;
      }
      move(e);
      bool standing = true;
      for (int n = 1; n <= 4; ++n)
        if (Enemy* f = foot(n); f && f->step < P_PLANTED) standing = false;
      if (standing) {
        e.vy = 0;
        e.step = BOB;
      }
      for (int n = 1; n <= 4; ++n)
        if (Enemy* f = foot(n)) step_foot(*f, e, c);
      break;
    }
    case BOB:  // a dip and a rise over 32 frames, then (after two) a stride
      if (++e.timer == 1) {
        e.vy = 0x7ED0;
        ++e.turn;
      } else {
        e.vy -= FX(1.0 / 32);
      }
      if (e.timer == 32) {
        e.timer = 0;
        if (e.turn < 2) break;
        e.vy = 0;
        e.turn_left ^= 1;
        e.aux_state = 4 - 2 * e.turn_left;
        e.step = STRIDE;
        if (e.cycle || !clear(e, c, kDiploAhead)) {
          e.step = HOP;
          e.turn_left ^= 1;
        }
      }
      e.cycle |= e.crawl;
      animate(e, kDiploWalk);
      move(e);
      if (probe(e, c, kDiploUnder, true) & 1) set_py(e, py(e) - 1);
      break;
    case STRIDE: {  // the leading foot, then its partner, step forward
      Enemy* lead = foot(e.aux_state);
      Enemy* other = foot(e.aux_state - 1);
      if (!lead || !other) break;
      step_foot(*lead, e, c);
      if (lead->timer > 12) step_foot(*other, e, c);
      if (lead->step == P_DOWN && other->step == P_DOWN) {
        lead->step = other->step = P_PLANTED;
        if (c.shake) *c.shake = true;
        e.step = e.cycle ? HOP : BOB;
      }
      if (Enemy* pace = foot(e.aux_state - e.turn_left)) e.vx = pace->vx >> 1;
      e.vy = lead->timer >= 24 ? 0 : lead->vy >> 2;
      e.cycle |= e.crawl;
      animate(e, kDiploWalk);
      move(e);
      break;
    }
    case HOP:  // a crouch of four frames before each hop back
      if (++e.timer == 1) {
        e.pose = e.pose_timer = 0;
        e.vy = 0x1B200;
      } else {
        e.vy -= FX(1);
      }
      if (e.timer == 4) {
        e.turn_left ^= 1;
        e.aux_state = 2 * e.turn_left + 1;
        e.step = HOP_STEP;
        for (int n = 1; n <= 4; ++n)
          if (Enemy* f = foot(n)) f->step = P_LEAP;
        ++e.delay;
        e.timer = 0;
        const bool blocked = (e.delay & 1) && !clear(e, c, kDiploBehind);
        if (blocked || e.delay > 8) {  // done: settle and plod on
          e.step = BOB;
          e.cycle = e.delay = e.timer = e.turn = 0;
          e.vy = 0;
          for (int n = 1; n <= 4; ++n)
            if (Enemy* f = foot(n)) f->step = P_PLANTED;
          e.pose = e.pose_timer = 0;
          e.turn_left ^= 1;
          drool(e, c);
        }
      }
      animate(e, kDiploHop);
      move(e);
      break;
    case HOP_STEP: {
      Enemy* lead = foot(e.aux_state);
      Enemy* other = foot(e.aux_state + 1);
      if (!lead || !other) break;
      step_foot(*lead, e, c);
      if (lead->timer > 2) step_foot(*other, e, c);
      if (other->step == P_DOWN && lead->step == P_DOWN) {
        lead->step = other->step = P_LEAP;
        e.step = HOP;
      }
      if (Enemy* pace = foot(e.aux_state + e.turn_left)) e.vx = pace->vx >> 1;
      e.vy = lead->timer >= 6 ? 0 : lead->vy >> 3;
      animate(e, kDiploHop);
      move(e);
      break;
    }
    case DIE:
      if (Enemy* r = slot(c, e.tag, ROOT)) r->step = T_DIE;
      e.vx = 0;
      e.hitbox_state = 0;
      for (int n = 1; n <= ROOT; ++n)
        if (Enemy* p = slot(c, e.tag, n)) p->hitbox_state = 0;
      e.step = FALL;
      break;
    case FALL:  // held until its tail is gone, then down to the floor
      if (!slot(c, e.tag, ROOT) && (collision3(e, c, kDiploBodyFloor) & 1)) {
        if (c.shake) *c.shake = true;
        e.step = BREAK_UP;
      }
      break;
    case BREAK_UP:
      break_up(e, c);
      e.step = BURN;
      break;
    case BURN:
      burn(e, c);
      break;
  }
  // Standing, it stays midway between its first and last feet.
  if (e.step > DROP && e.step < DIE) {
    const Enemy* a = foot(1);
    const Enemy* b = foot(4);
    if (a && b) e.x = (a->x + b->x) / 2;
  }
}

// A foot: moved by the body until it dies, then flung off spinning, trailing
// fire, to burst where it lands.
void update_diplo_foot(Enemy& e, EnemyContext& c) {
  using namespace diplo;
  if (!slot(c, e.tag, 0)) return pop(e, c, 0, 0);
  if (e.step == P_FLUNG) {
    e.hitbox_state = 0;
    e.vy = kDiploFling[size_t(e.delay * 8 + e.params - 1)] - FX(8);
    e.ay = e.vy;
    e.cycle = 0;
    e.step = P_FLYING;
  } else if (e.step == P_FLYING) {
    const fx speed = kDiploFeetVx[size_t(e.params - 1)];
    e.vx = e.flip ? speed : -speed;
    e.rotate += (e.params & 1) ? 0x100 : -0x100;
    if (collision3(e, c, kDiploFootFloor) & 1) {
      explode_at(c, e, 3, 0, 0, 9);
      shake(c);
      e.gone = true;
      return;
    }
  }
  if (e.step == P_FLYING) trail(e, c);
}

// A leg: hung between the body and its foot (offset so the near and far
// pairs show), walking in place; flung off when it dies, bouncing lower each
// time until it bursts.
void update_diplo_leg(Enemy& e, EnemyContext& c) {
  using namespace diplo;
  Enemy* body = slot(c, e.tag, 0);
  if (!body) return pop(e, c, 0, 0);
  const int n = e.params - 4;
  switch (e.step) {
    case P_SETUP:
      dress(e, c, FOOT_ID, OVL | 9);
      e.frame = 8;
      e.anchor = e.flip ? 6 : -6;
      e.step = P_DROP;
      [[fallthrough]];
    case P_DROP:
      if (const Enemy* f = slot(c, e.tag, n)) {
        const int reach = e.anchor * 3;
        e.x = (body->x + fx_from_int(reach) + f->x) / 2 - fx_from_int(e.anchor);
        if (!(n & 1)) e.x -= fx_from_int(reach - e.anchor);
        e.y = (body->y + FX(12) + f->y) / 2 - FX(8);
        if (n & 1) e.y -= FX(4);
      }
      animate(e, n < 3 ? kDiploFrontLeg : kDiploBackLeg);
      break;
    case P_FLUNG:
      e.hitbox_state = 0;
      e.vy = kDiploFling[size_t(e.delay * 8 + n + 3)] - FX(8);
      e.ay = e.vy;
      e.cycle = 0;
      e.step = P_FLYING;
      break;
    case P_FLYING: {
      const fx speed = kDiploLegVx[size_t(n - 1)];
      e.vx = e.flip ? speed : -speed;
      e.rotate += (n & 1) ? 0x100 : -0x100;
      if (collision3(e, c, kDiploLegFloor) & 1) {
        e.ay /= 2;
        if (e.ay == 0) return pop(e, c, 0, sfx::EXPLODE_B);
        e.vy = e.ay;
      }
      break;
    }
  }
  if (e.step == P_FLYING) trail(e, c);
}

namespace diplo {
// The tail's curve from the body's movement: the root tips (within 22.5
// degrees) against the body's rise and fall, the head swings (between 67.5
// and 157.5 degrees) against its pace, both easing back; the pieces between
// share out the bend in two runs, each piece 8 px on from the one before.
void sway(Enemy& root, Enemy& head, const Enemy& body, EnemyContext& c) {
  auto ease = [](int a, int push, int rest, int lo, int hi) {
    if (push > 0) a += 0x10;
    if (push < 0) a -= 0x10;
    if (a > rest) a -= 8;
    if (a < rest) a += 8;
    return std::clamp(a, lo, hi);
  };
  root.anchor = ease(root.anchor, -root.aux_vy, 0, -0x100, 0x100);
  const fx pace = root.flip ? -root.aux_vx : root.aux_vx;
  head.anchor = ease(head.anchor, pace, 0x500, 0x300, 0x700);
  const int bend = int16_t(head.anchor - root.anchor);
  const int first = int16_t(bend - root.anchor) / 3, second = int16_t(head.anchor - bend) / 3;
  Enemy* at = &root;
  for (int n = ROOT; n < HEAD; ++n) {
    Enemy* next = n + 1 == HEAD ? &head : slot(c, root.tag, n + 1);
    if (!next) return;
    const int i = n - ROOT;
    const int angle = i <= 3 ? root.anchor + first * i : bend + second * (i - 4);
    at->anchor = angle;
    const fx along = fx(icos(angle) << 7), up = fx(isin(angle) << 7);
    next->x = at->x + (root.flip ? -along : along);
    next->y = at->y - up;
    at->rotate = -angle;
    at = next;
  }
  head.x += FX(1);
  head.y -= FX(2);
  root.aux_vy = body.vy;
  root.aux_vx = body.vx;
}

void spit(Enemy& head, EnemyContext& c) {
  Enemy f = child(head, EnemyKind::DiploFireball);
  set_px(f, px(head) + (head.flip ? 12 : -12));
  set_py(f, py(head) - 16);
  f.contact_damage = head.bite_damage;
  f.element = head.spin;
  f.half_w = head.sub >> 8;
  f.half_h = head.sub & 0xFF;
  f.hitbox_state = 3;
  f.max_hp = f.hp = 1;
  f.flags = eflag::DESTROY_OFF;
  spawn(c, f);
}
}  // namespace diplo

// A piece of the tail. The root places them all; a touch box passes back
// along the pieces a piece a frame, and every 32 frames one of the first
// four ripples. The head flinches when it or the body is struck, and spits
// a fireball at random (1 in 128 a frame).
void update_diplo_tail(Enemy& e, EnemyContext& c) {
  using namespace diplo;
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  Enemy* body = slot(c, e.tag, 0);
  if (e.params == HEAD) {
    if (body) body->mail = e.hit_flags;
  } else if (e.hitbox_state) {
    e.hitbox_state = 0;
    if (Enemy* prev = slot(c, e.tag, e.params == ROOT ? HEAD - 1 : e.params - 1)) prev->hitbox_state = 1;
  }
  if (e.params == ROOT && !body && e.step < T_DIE) e.step = T_DIE;
  switch (e.step) {
    case T_SETUP: {  // the root sets up the whole tail
      const auto* in = c.init_for(TAIL_ID);
      for (int n = ROOT; n <= HEAD; ++n) {
        Enemy* p = n == ROOT ? &e : slot(c, e.tag, n);
        if (!p) continue;
        dress(*p, c, TAIL_ID, OVL | 9);
        p->flip = e.flip;
        p->frame = n == ROOT ? (in ? in->at(1) : 0x16) : n == HEAD ? 23 : n == HEAD - 1 ? 22 : 19;
        p->hitbox_state = n == ROOT ? 1 : n == HEAD ? 3 : 0;
        p->anchor = n == HEAD ? 0x500 : 0;
        if (n == HEAD) {
          p->half_w = 8;
          p->half_h = 13;
          p->off_y = -8;
          p->z = e.z;
          p->step = T_IDLE;
        }
      }
      e.timer = e.turn = 0;
      e.cycle = HEAD;
      e.step = T_SWAY;
      [[fallthrough]];
    }
    case T_SWAY: {
      if (!body) break;
      e.x = body->x + (e.flip ? -FX(29) : FX(29));
      e.y = body->y;
      if (Enemy* head = slot(c, e.tag, HEAD)) sway(e, *head, *body, c);
      if (++e.timer > 0x20) {
        if (Enemy* p = slot(c, e.tag, ROOT + 1 + e.turn)) {
          p->pose = p->pose_timer = 0;
          p->step = T_RIPPLE;
        }
        e.timer = 0;
        ++e.turn;
      }
      if (e.turn > 3) e.turn = 0;
      break;
    }
    case T_RIPPLE:
      if (!animate(e, kDiploRipple)) {
        e.pose = e.pose_timer = 0;
        e.step = T_STILL;
      }
      break;
    case T_IDLE:
      animate(e, kDiploHeadIdle);
      if (body && body->crawl) {
        c.sfx_at(sfx::DIPLOCEPHALUS_PAIN, sx, sy);
        e.pose = e.pose_timer = 0;
        e.step = T_PAIN;
      } else if ((c.rnd() & 0x7F) == 0) {
        e.pose = e.pose_timer = 0;
        e.delay = 1;
        e.step = T_SPIT;
      }
      break;
    case T_PAIN:
      if (!animate(e, kDiploHeadPain)) {
        e.pose = e.pose_timer = 0;
        e.step = T_IDLE;
      }
      break;
    case T_SPIT:
      if (!animate(e, kDiploHeadSpit)) {
        e.pose = e.pose_timer = 0;
        e.step = T_IDLE;
        break;
      }
      if (e.pose == 8 && e.delay) {
        c.sfx_at(sfx::DIPLOCEPHALUS_ATTACK, sx, sy);
        c.sfx_at(sfx::FM_EXPLODE_SWISHES, sx, sy);
        spit(e, c);
        e.delay = 0;
      }
      break;
    case T_HEAD_DIE:
      if (!animate(e, kDiploHeadDeath)) {
        explode_at(c, e, 3, 0, 0, 9);
        if (c.shake) *c.shake = true;
        pop(e, c, 0, 0);
      }
      break;
    case T_DIE:  // the root starts the tail's end: the head first
      e.turn = 1;
      e.timer = 0;
      for (int n = ROOT; n <= HEAD; ++n)
        if (Enemy* p = n == ROOT ? &e : slot(c, e.tag, n)) p->hitbox_state = 0;
      if (Enemy* head = slot(c, e.tag, HEAD)) head->step = T_HEAD_DIE;
      c.sfx_at(sfx::DIPLOCEPHALUS_DEATH, sx, sy);
      c.sfx_at(sfx::STUTTER_EXPLODE_B, sx, sy);
      e.step = T_FALLING;
      break;
    case T_FALLING:  // then each piece back to the root, 8 frames apart
      if (e.cycle != HEAD || !slot(c, e.tag, HEAD)) {
        if (e.timer++ > 6) {
          ++e.turn;
          e.timer = 0;
          --e.cycle;
          if (Enemy* p = e.cycle == ROOT ? &e : slot(c, e.tag, e.cycle)) p->step = T_POP;
        }
      }
      break;
    case T_POP:
      e.y += FX(0.25);
      pop(e, c, 0, sfx::EXPLODE_FAST_A);
      break;
  }
}

// The head's fireball: thrown out at 6 px a frame and growing, it slows by
// an eighth a frame (moving twice), then turns toward Alucard (16 a frame)
// gathering speed up to 3 px a frame and flies on. Struck, it slows to half
// and puffs out, rising.
// A spot of light is left behind every other frame (in path, room px, the
// newest last), going out in 13.
void update_diplo_fireball(Enemy& e, EnemyContext& c) {
  using namespace diplo;
  if (e.defeated && e.step < 4) {
    c.sfx_at(sfx::EXPLODE_FAST_A, px(e) - c.cam_x, py(e) - c.cam_y);
    e.hitbox_state = 0;
    set_step(e, 4);
  }
  constexpr int TOP_SPEED = 48 << 12;
  switch (e.step) {
    case 0:
      dress(e, c, FIREBALL_ID, OVL | 13);
      e.scale_x = e.scale_y = 0x60;
      e.vx = e.flip ? FX(6) : -FX(6);
      e.vy = 0;
      e.step = 1;
      [[fallthrough]];
    case 1:
      move(e);
      animate(e, kDiploFireball);
      e.rotate += 0x40;
      e.scale_x = std::min(e.scale_x + 16, 0x100);
      e.scale_y = e.scale_x;
      move(e);
      e.vx -= e.vx / 8;
      if (std::abs(e.vx) < FX(0.25)) {
        e.anchor = e.flip ? 0 : 0x800;
        e.timer = 0;
        e.step = 2;
      }
      break;
    case 2: {
      const int toward = iatan2(c.player_y - py(e), c.player_x - px(e));
      e.anchor = ghost::turn_at_most(e.anchor, toward, 16);
      e.timer += 3 << 10;
      if (e.timer > TOP_SPEED) {
        e.timer = TOP_SPEED;
        e.step = 3;
      }
      e.vx = fx(int64_t(e.timer) * icos(e.anchor) >> 12);
      e.vy = fx(int64_t(e.timer) * isin(e.anchor) >> 12);
      animate(e, kDiploFireball);
      move(e);
      break;
    }
    case 3:
      animate(e, kDiploFireball);
      move(e);
      break;
    default:
      if (e.step_s == 0) {
        e.vx >>= 1;
        e.vy >>= 1;
        e.scale_x = e.scale_y = 0x100;
        e.rotate = 0;
        e.path.clear();
        e.palette = 0x8000 | 0x2C0;
        e.step_s = 1;
      }
      move(e);
      e.y -= FX(1);
      if (!animate(e, kDiploFireballOut)) e.gone = true;
      break;
  }
  if (e.step < 4 && ++e.cycle & 1) {
    constexpr size_t SPOTS = 7;
    e.path.insert(e.path.end(), {px(e), py(e)});
    if (e.path.size() > SPOTS * 2) e.path.erase(e.path.begin(), e.path.begin() + 2);
  }
}

// A drop of drool: falls (gaining 1/64 px a frame) as a streak up to 8 px
// long; on the floor it fizzles once and its streak drains into it.
// It keeps anchor (the streak's top) and timer (where it was last frame).
void update_diplo_drool(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.anchor = e.timer = py(e);
    e.step = 1;
    return;
  }
  if (col(c, px(e), py(e)).effects & fx_bits::SOLID) {
    e.anchor += 2;
    if (e.step_s == 0) {
      spawn_explosion_variants(c, e, 1, 2, 0, 0, 3, 0);
      e.step_s = 1;
    }
  } else {
    e.vy += FX(1.0 / 64);
    e.y += e.vy;
    if (e.timer - e.anchor > 8) e.anchor = e.timer - 8;
  }
  e.timer = py(e);
  if (e.timer < e.anchor) e.gone = true;
}

// ---------------------------------------------------------------------------
// Plate Lord (decomp: src/st/e_plate_lord.h, e_plate_lord_2.h). An armoured
// knight on two jointed legs with a ball and chain. Standing, it sways on
// its planted leg; with Alucard level with it (within 64 px up or down)
// and within 128 px (256 once roused) it turns to face him, or steps toward
// him (or back, within 96 px) a leg at a time for 64 frames, within its
// stretch of floor. Then it braces, whirls the ball overhead faster and
// faster, and at full speed swings it over and down; the ball slams into
// the floor, bounces once, and is dragged back. Struck while walking it
// rocks back. Beaten, it drops the ball (which flies up and bounces away),
// sinks to the floor and bursts.
//
// Its parts share a tag, in this order: the body; the two feet (which 0
// and 1, the second leading at first); the arm; the helm (piece 0); the
// chain; the shoulder, the gauntlet's two plates (pieces 1-3); the ball.
// Each foot carries its leg: the hip angle (anchor), knee angle (cycle) and
// the knee (aux_x, aux_y). Angles: 0 straight down, a 0x1000 turn.
//
// The body keeps: timer; turn_left (which leg it stands on: 0 the second
// foot's, 1 the first's); turn (the arm's sway, back or forth); crawl (set
// when the ball has fallen, as it dies); delay (frames it can't be rocked
// back again); params (which stretch of floor it keeps to).
// The arm keeps: anchor (the shoulder), cycle (the forearm), turn and
// turn_left (the upper arm's tilt and turn), attack_timer (the gauntlet's
// plates), sub and spin (the whirl's angle and speed), timer2 (the whirl's
// build-up); its joint.trail the points its forearm and mace hand are drawn
// between. The chain keeps its ten links (joint.trail, 1/256 px), anchor
// (the angle it lies at when slammed or dragged), cycle (bounces), and the
// whirl's tilt and turn (sub, spin, timer, timer2, attack_timer).

const GameTable<int16_t> kPlateLegs("enemy.plate_lord_legs", 8);
const GameTable<int16_t> kPlateFloor("enemy.plate_lord_floor", 4);

namespace plate {
enum Step { SETUP, STAND_UP, IDLE, ROUSED, TURN, ADVANCE, RETREAT, ROCK, WIND_UP = 9, SWING = 11, RECOVER = 14, DIE = 16 };
enum ChainStep { C_SETUP, C_HANG, C_SLACK = 3, C_BRACE = 8, C_WHIRL, C_ARC = 11, C_SLAM, C_BOUNCE, C_DRAG, C_FLY = 16,
                 C_RISE, C_DROP, C_LIE };
constexpr int BALL_ID = 0x62, BODY_ID = 0x61;

// The parts by kind (and, for the feet and pieces, which: kept in delay).
Enemy* part(EnemyContext& c, int tag, EnemyKind kind, int which = 0) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.tag == tag && o.kind == kind &&
        (kind == EnemyKind::PlateLord || kind == EnemyKind::PlateLordArm || kind == EnemyKind::PlateLordChain ||
         kind == EnemyKind::PlateLordBall || o.delay == which))
      return &o;
  return nullptr;
}

// ratan2: the angle of (x, y) in -0x7FF..0x800.
int angle_of(int y, int x) {
  const int a = iatan2(y, x);
  return a > 0x800 ? a - 0x1000 : a;
}
int root(int64_t v) {
  if (v <= 0) return 0;
  int64_t r = int64_t(std::sqrt(double(v)));
  while (r * r > v) --r;
  while ((r + 1) * (r + 1) <= v) ++r;
  return int(r);
}
// Moves v toward target by step; true once there.
bool ease(int& v, int target, int step) {
  if (std::abs(v - target) < step) {
    v = target;
    return true;
  }
  v += v > target ? -step : step;
  return false;
}

struct Point { fx x, y; };
// `len` px from p along `angle` (0 straight down; mirrored when flip).
Point reach(Point p, int len, int angle, bool flip) {
  if (flip) angle = -angle;
  return {p.x - fx(len * isin(angle) * 16), p.y + fx(len * icos(angle) * 16)};
}

// A part's pictures and colours, from the stage's set-up: his own for all
// but the ball, which has its own.
void dress(Enemy& e, const EnemyContext& c) {
  if (e.step != 0) return;
  const auto* in = c.init_for(e.kind == EnemyKind::PlateLordBall ? 0x62 : 0x61);
  if (!in) return;
  e.anim_set = in->at(0);
  e.palette = in->at(3);
}

// A leg's lengths and widths: [thigh, thigh width, shin + 4, shin width].
int leg(int which, int k) { return kPlateLegs[size_t(which * 4 + k)]; }

// The body set from the leg it stands on (foot, knee, hip).
void stand_on(Enemy& body, Enemy& f) {
  const Point knee = reach({f.x, f.y}, 4 - leg(f.delay, 2), f.cycle, body.flip);
  f.aux_x = knee.x;
  f.aux_y = knee.y;
  const Point hip = reach(knee, -leg(f.delay, 0), f.anchor, body.flip);
  body.x = hip.x;
  body.y = hip.y;
}
// A lifted foot set from the body (hip, knee, foot).
void swing_from(const Enemy& body, Enemy& f) {
  const Point knee = reach({body.x, body.y}, leg(f.delay, 0), f.anchor, body.flip);
  f.aux_x = knee.x;
  f.aux_y = knee.y;
  const Point foot = reach(knee, leg(f.delay, 2) - 4, f.cycle, body.flip);
  f.x = foot.x;
  f.y = foot.y;
}
// The leg bent to join hip and foot where they are (knee out front or
// back); true when the foot is out of its reach.
bool bend(const Enemy& body, Enemy& f, bool back) {
  const int thigh = leg(f.delay, 0), shin = leg(f.delay, 2) - 4;
  fx dx = f.x - body.x, dy = f.y - body.y;
  if (body.flip) dx = -dx;
  int hip = angle_of(-dx, dy);
  int span = root(int64_t(dx / 256) * (dx / 256) + int64_t(dy / 256) * (dy / 256));
  const int most = (thigh + shin) * 256;
  const bool far = span > most;
  if (far) span = most;
  const int t = thigh * 256;
  const int along = int(int64_t(span) * t / (t + shin * 256));
  const int across = root(int64_t(t) * t - int64_t(along) * along);
  hip += back ? -angle_of(across, along) : angle_of(across, along);
  f.anchor = hip;
  const Point knee = reach({body.x, body.y}, thigh, hip, body.flip);
  f.aux_x = knee.x;
  f.aux_y = knee.y;
  dx = f.x - knee.x;
  if (body.flip) dx = -dx;
  f.cycle = angle_of(-dx, f.y - knee.y);
  return far;
}

// 3 x 3 rotations (4096 = 1), applied in the order given.
struct Turn {
  int m[3][3] = {{4096, 0, 0}, {0, 4096, 0}, {0, 0, 4096}};
  void then(const int r[3][3]) {
    int o[3][3];
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) o[i][j] = int((int64_t(r[i][0]) * m[0][j] + int64_t(r[i][1]) * m[1][j] + int64_t(r[i][2]) * m[2][j]) >> 12);
    std::memcpy(m, o, sizeof o);
  }
  Turn& about_x(int a) { const int s = isin(a), k = icos(a); const int r[3][3] = {{4096, 0, 0}, {0, k, -s}, {0, s, k}}; then(r); return *this; }
  Turn& about_y(int a) { const int s = isin(a), k = icos(a); const int r[3][3] = {{k, 0, s}, {0, 4096, 0}, {-s, 0, k}}; then(r); return *this; }
  Turn& about_z(int a) { const int s = isin(a), k = icos(a); const int r[3][3] = {{k, -s, 0}, {s, k, 0}, {0, 0, 4096}}; then(r); return *this; }
  // The point (0, down, 0) turned, set 0x400 away and seen from a screen
  // 0x400 away, about (ox, oy). Returns its depth (0x100 at the middle).
  int show(int down, int ox, int oy, int& x, int& y) const {
    const int64_t px_ = int64_t(m[0][1]) * down >> 12, py_ = int64_t(m[1][1]) * down >> 12;
    const int64_t pz = (int64_t(m[2][1]) * down >> 12) + 0x400;
    const int64_t z = std::max<int64_t>(pz, 1);
    x = ox + int(px_ * 0x400 / z);
    y = oy + int(py_ * 0x400 / z);
    return int(z / 4);
  }
};

// The chain's links: 24.8 fixed point, (x, y) pairs in joint.trail.
int link_x(const Enemy& ch, int i) { return ch.joint.trail[size_t(i * 2)]; }
int link_y(const Enemy& ch, int i) { return ch.joint.trail[size_t(i * 2 + 1)]; }
void set_link(Enemy& ch, int i, int x, int y) {
  ch.joint.trail[size_t(i * 2)] = x;
  ch.joint.trail[size_t(i * 2 + 1)] = y;
}
// A whole-pixel position, keeping the link's fraction.
void set_link_px(Enemy& ch, int i, int x, int y) {
  set_link(ch, i, x * 256 + (link_x(ch, i) & 0xFF), y * 256 + (link_y(ch, i) & 0xFF));
}

// Each link hangs from the one before (the first from the hand), pulled
// down by `g` and kept within 8 px.
void hang(Enemy& ch, int g) {
  int x = ch.x >> 8, y = ch.y >> 8;
  for (int i = 0; i < 10; ++i) {
    int dx = link_x(ch, i) - x, dy = link_y(ch, i) - y + g;
    if (int64_t(dx) * dx + int64_t(dy) * dy > 0x400000) {
      const int a = angle_of(-dx, dy);
      dx = -((isin(a) * 8) >> 4);
      dy = (icos(a) * 8) >> 4;
    }
    x += dx;
    y += dy;
    set_link(ch, i, x, y);
  }
}
// Each link drawn halfway toward the middle of its neighbours (the last's
// far neighbour the ball), then pulled down by `g`.
void smooth(Enemy& ch, const Enemy& ball, int g) {
  int x = ch.x >> 8, y = ch.y >> 8;
  for (int i = 0; i < 10; ++i) {
    const bool last = i == 9;
    const int nx = last ? ball.x >> 8 : link_x(ch, i + 1), ny = last ? ball.y >> 8 : link_y(ch, i + 1);
    const int mx = (nx + x) / 2, my = (ny + y) / 2;
    x = (link_x(ch, i) - mx) / 2 + mx;
    y = (link_y(ch, i) - my) / 2 + my + (last ? 0 : g);
    set_link(ch, i, x, y);
  }
}
// Laid out straight from the hand along its angle, 8 px apart.
void straighten(Enemy& ch) {
  int x = px(ch), y = py(ch);
  for (int i = 0; i < 10; ++i) {
    x -= (isin(ch.anchor) * 8) >> 12;
    y += (icos(ch.anchor) * 8) >> 12;
    set_link_px(ch, i, x, y);
  }
}
// Links lifted out of the floor.
void rest_on_floor(Enemy& ch, const EnemyContext& c) {
  for (int i = 0; i < 10; ++i) {
    const int x = link_x(ch, i) >> 8, y = link_y(ch, i) >> 8;
    const Collider k = col(c, x, y + 3);
    if (k.effects & fx_bits::SOLID) set_link_px(ch, i, x, y + k.top);
  }
}
// The ball at the last link, resting on the floor.
void ball_on_end(const Enemy& ch, Enemy& ball, const EnemyContext& c) {
  const int x = link_x(ch, 9) >> 8, y = link_y(ch, 9) >> 8;
  set_px(ball, x);
  set_py(ball, y);
  const Collider k = col(c, x, y + 10);
  if (k.effects & fx_bits::SOLID) set_py(ball, y + k.top);
}
// Dragging the ball back: the angle the chain must lie at to reach it from
// the hand (80 px long), or 0 when it already does.
int drag_angle(const Enemy& ch, const Enemy& arm, const Enemy& ball) {
  const int dy = py(arm) - 6 - py(ch);
  int dx = px(ball) - px(ch);
  const int room = root(0x50 * 0x50 - dy * dy);
  if (room >= std::abs(dx)) return 0;
  dx = dx > 0 ? room : -room;
  return angle_of(-dx, dy);
}
}  // namespace plate

void update_plate_lord(Enemy& e, EnemyContext& c) {
  using namespace plate;
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  Enemy* f0 = part(c, e.tag, EnemyKind::PlateLordFoot, 0);
  Enemy* f1 = part(c, e.tag, EnemyKind::PlateLordFoot, 1);
  Enemy* arm = part(c, e.tag, EnemyKind::PlateLordArm);
  Enemy* chain = part(c, e.tag, EnemyKind::PlateLordChain);
  if (!arm || !chain) return;
  // Its feet burst before it does; past that it needs neither.
  if ((!f0 || !f1) && !(e.step == DIE && e.step_s == 5)) return;
  // The leg it stands on, and the other.
  auto planted = [&] { return e.turn_left ? f0 : f1; };
  auto lifted = [&] { return e.turn_left ? f1 : f0; };
  auto pose_legs = [&] {
    stand_on(e, *planted());
    swing_from(e, *lifted());
  };
  if (e.delay) {
    --e.delay;
  } else if ((e.step == ADVANCE || e.step == RETREAT) && (e.hit_flags & 3)) {
    c.sfx_at(sfx::PLATE_LORD_PAIN, sx, sy);
    e.step = ROCK;
    e.step_s = 0;
  }
  if (e.defeated && e.step < DIE) {
    e.crawl = (e.step == ADVANCE || e.step == RETREAT) ? 0 : 1;
    e.step = DIE;
    e.step_s = 0;
    c.sfx_at(sfx::PLATE_LORD_DEATH, sx, sy);
  }
  // Facing away from Alucard (the original's facingLeft equal to the side
  // he is on).
  auto facing_away = [&] { return e.flip == ((side(e, c) & 1) != 0); };
  // Its walk: a step of 64 frames, then a turn or an attack.
  auto walk_done = [&] {
    if (e.timer) {
      --e.timer;
      return;
    }
    e.step_s = 0;
    e.step = facing_away() ? TURN : WIND_UP;
  };
  // Shifting its weight before a step: the lifted foot comes back under it
  // until both stand, swapping legs if the planted one is up.
  auto settle = [&](int pull) {
    Enemy* a = planted();
    Enemy* b = lifted();
    if (b->turn) {
      if (a->turn) return true;
      e.turn_left ^= 1;
    }
    if (e.turn_left == 1) {
      ease(a->anchor, 0x200, 8);
      ease(a->cycle, 0x100, 8);
    }
    ease(b->anchor, 0, pull);
    ease(b->cycle, 0, pull);
    stand_on(e, *a);
    swing_from(e, *b);
    return false;
  };
  // One stride: the planted leg (`lead`) swings the body on, the other
  // foot slides by `step` while its distance from the body (`sign` 1 foot
  // minus body, -1 the other way round, mirrored facing right) is beyond
  // `edge` (`over`: above it, else below); done when all three are.
  auto stride = [&](int lead, int hip, int knee, int turn_by, int sign, bool over, int edge, fx step, bool back,
                    int sound) {
    e.turn_left = lead;
    Enemy* a = planted();
    Enemy* b = lifted();
    const fx was = e.x;
    int done = ease(a->anchor, hip, turn_by) + ease(a->cycle, knee, turn_by);
    stand_on(e, *a);
    b->x += e.x - was;
    int gap = sign * (px(*b) - px(e));
    if (e.flip) gap = -gap;
    if (over ? gap > edge : gap < edge) b->x += e.flip ? step : -step;
    else ++done;
    bend(e, *b, back);
    if (done < 3) return false;
    c.sfx_at(sound, sx, sy);
    return true;
  };
  // Its stretch of floor: past an end it walks the other way.
  auto past = [&](bool toward_far_end) {
    const int x = px(e);
    const int lo = kPlateFloor[size_t(e.params * 2)], hi = kPlateFloor[size_t(e.params * 2 + 1)];
    return toward_far_end ? x > hi : x < lo;
  };
  auto sway_arm = [&](int step, int lo, int hi) {
    if (e.turn) {
      arm->attack_timer -= step;
      if (arm->attack_timer < lo) e.turn = 0;
    } else {
      arm->attack_timer += step;
      if (arm->attack_timer > hi) e.turn = 1;
    }
  };

  switch (e.step) {
    case SETUP:
      face_player(e, c);
      e.frame = 3;
      e.z = 0xB0;
      e.half_w = 12;
      e.half_h = 20;
      e.off_y = 20;
      e.turn_left = 0;
      f1->anchor = -0x100;
      f1->cycle = -0xE0;
      f0->anchor = 0x1C0;
      f0->cycle = -0x40;
      [[fallthrough]];
    case STAND_UP:
      pose_legs();
      e.step = IDLE;
      break;
    case IDLE:
    case ROUSED: {
      const int below = py(*planted()) - py(e);
      if (e.step_s == 0) {  // swaying: up to 46 px over its foot, back to 43
        if (below < 0x2E) e.y -= FX(0.125);
        else e.step_s = 1;
      } else {
        if (below > 0x2B) e.y += FX(0.125);
        else e.step_s = 0;
      }
      bend(e, *f0, false);
      bend(e, *f1, true);
      const int range = e.step == IDLE ? 0x80 : 0x100;
      if (dist_y(e, c) < 0x40 && dist_x(e, c) < range) {
        e.timer = 0x80;
        e.step_s = 0;
        e.step = dist_x(e, c) < 0x60 ? RETREAT : ADVANCE;
        if (facing_away()) e.step = TURN;
      }
      break;
    }
    case ADVANCE:
    case RETREAT: {
      const bool on = e.step == ADVANCE;
      ease(arm->anchor, on ? 0x7C0 : 0x800, 0x20);
      if (on) sway_arm(4, 0x200, 0x240);
      else sway_arm(8, 0x180, 0x200);
      // Facing right the far end lies ahead; walking back, behind.
      if (past(e.flip == on)) {
        e.step_s = 1;
        e.step = on ? RETREAT : ADVANCE;
        break;
      }
      if (e.step_s == 0) {
        e.timer = 0x40;
        e.step_s = 1;
      }
      if (e.step_s == 1) {
        if (settle(0x10)) e.step_s = 2;
      } else if (on) {
        if (e.step_s == 2) {
          if (stride(1, 0xE0, -0x100, 0x18, 1, true, 6, FX(2), true, sfx::STOMP_HARD_B)) {
            e.turn_left ^= 1;
            e.step_s = 3;
          }
        } else if (stride(0, -0x140, -0x80, 0x10, -1, false, 0x16, FX(1.5), false, sfx::DIPLOCEPHALUS_STOMP)) {
          e.turn_left ^= 1;
          e.step_s = 2;
        }
      } else {
        if (e.step_s == 2) {
          if (stride(0, 0, 0, 0x20, -1, true, 0x10, -FX(0.75), false, sfx::DIPLOCEPHALUS_STOMP)) e.step_s = 3;
        } else if (stride(1, 0x1C0, 0x180, 0x18, 1, false, 12, -FX(1), true, sfx::DIPLOCEPHALUS_STOMP)) {
          e.step_s = 2;
        }
      }
      walk_done();
      break;
    }
    case ROCK:  // struck: pushed back, then forward again
      if (e.step_s == 0) {
        e.vx = e.flip ? -FX(0.75) : FX(0.75);
        e.vy = FX(0.5);
        e.delay = 0x50;
        e.step_s = 1;
      }
      e.x += e.vx;
      e.y += e.vy;
      e.vy -= e.vy >> 8;
      e.vx += e.flip ? FX(0.125) : -FX(0.125);
      if (std::abs(e.vx) == FX(0.75)) {
        e.step_s = 0;
        e.step = RETREAT;
      }
      bend(e, *planted(), false);
      bend(e, *lifted(), false);
      ease(arm->anchor, 0x8C0, 0x30);
      break;
    case WIND_UP:
      if (e.step_s == 0) {  // both feet down first
        Enemy* a = planted();
        Enemy* b = lifted();
        if (b->turn) {
          if (a->turn) {
            chain->step = C_BRACE;
            e.turn_left = 0;
            e.step_s = 1;
          } else {
            e.turn_left ^= 1;
          }
        } else {
          ease(b->anchor, 0, 0xC);
          ease(b->cycle, 0, 0xC);
          if (e.turn_left == 1) {
            ease(a->anchor, 0x200, 8);
            ease(a->cycle, 0x100, 8);
          }
        }
      } else if (e.step_s == 1) {  // the arm raised overhead
        const int up = ease(arm->cycle, 0x880, 0x3C) + ease(arm->turn_left, 0x900, 0x48) + ease(arm->turn, 0x280, 0x20);
        ease(arm->attack_timer, 0x300, 0x20);
        if (up == 3) e.step_s = 2;
      } else if (e.step_s == 2) {  // the whirl starts
        arm->sub = 0xC00;
        arm->timer2 = 0xC0;
        arm->step = 9;
        chain->step = C_WHIRL;
        e.step_s = 3;
      } else {  // whirling; faster still, it leans into a lunge
        sway_arm(2, 0x2F0, 0x310);
        if (arm->spin > 0xE8) {
          Enemy* a = planted();
          Enemy* b = lifted();
          ease(a->anchor, 0x80, 0x18);
          ease(a->cycle, 0, 0x18);
          stand_on(e, *a);
          ease(b->anchor, 0x340, 0x10);
          ease(b->cycle, 0x40, 0x10);
          swing_from(e, *b);
        }
      }
      pose_legs();
      break;
    case SWING: {  // the arm brought over and down (started by the chain)
      Enemy* a = f1;
      Enemy* b = f0;
      if (e.step_s == 0) {
        if (arm->turn_left < 0x500) arm->turn = std::max(0, arm->turn - 0x40);
        arm->turn_left -= 0xA0;
        if (arm->turn_left < 0x580) {
          arm->frame = 18;
          arm->cycle -= 0xE8;
        }
        if (arm->cycle < 0x380) e.step_s = 1;
        ease(a->anchor, -0x280, 0x40);
        ease(a->cycle, -0x280, 0x40);
        const fx was = e.x;
        stand_on(e, *a);
        const fx moved = e.x - was;
        if (b->turn) {  // the back foot drags, kicking up dust once
          if (!e.timer) {
            ++e.timer;
            dust(c, *b, 3, e.flip ? 12 : -12, 4, e.flip ? -4 : 4);
          }
          b->x += moved;
          bend(e, *b, false);
        } else {
          swing_from(e, *b);
          e.timer = 0;
        }
        ease(arm->anchor, 0x600, 0x30);
      } else {
        stand_on(e, *a);
        swing_from(e, *b);
      }
      break;
    }
    case RECOVER: {  // the ball back in hand: standing up, the arm raised again
      ease(f1->anchor, 0, 0x20);
      ease(f1->cycle, -0x40, 0x20);
      ease(f0->anchor, 0x100, 0x10);
      ease(f0->cycle, 0, 0x10);
      ease(arm->anchor, 0x7C0, 0x20);
      stand_on(e, *f1);
      swing_from(e, *f0);
      if (e.step_s == 0) {
        int up = ease(arm->turn, 0x600, 0x40) ? 1 : 0;
        if (up && arm->frame != 2) {
          arm->frame = 2;
          arm->turn = 0x400;
          up = 0;
        }
        up += ease(arm->turn_left, 0x600, 0x20);
        if (up == 2) {
          arm->turn = 0x200;
          arm->turn_left = -0x200;
          e.step_s = 1;
        }
      } else {
        const int set = ease(arm->cycle, 0x180, 0x20) + ease(arm->turn, 0x100, 8) + ease(arm->turn_left, -0x1C0, 0x10);
        ease(arm->attack_timer, 0x180, 0x10);
        if (set == 3) {
          e.step = ROUSED;
          e.step_s = 0;
          face_player(e, c);
          chain->step = C_SLACK;
        }
      }
      break;
    }
    case TURN:
      if (e.step_s == 0) {
        e.flip = !e.flip;
        Enemy* a = planted();
        a->x += (e.flip != (e.turn_left != 0)) ? -FX(32) : FX(32);
        e.timer = 0x10;
        e.step_s = 1;
      } else if (--e.timer == 0) {
        e.step_s = 0;
        e.step = ROUSED;
      }
      pose_legs();
      break;
    case DIE:
      if (e.step_s == 0) {
        e.hitbox_state = 0;
        if (c.everyone)
          for (Enemy& o : *c.everyone)
            if (o.tag == e.tag && o.kind >= EnemyKind::PlateLordFoot && o.kind <= EnemyKind::PlateLordBall) o.hitbox_state = 0;
        arm->step = 3;
        chain->step = C_DROP;
        e.step_s = 3;
        // (the original's arm settling runs once here before it falls)
        int down = ease(arm->cycle, 0x800, 0xA0) + ease(arm->turn_left, 0x800, 0xA0) + ease(arm->turn, 0, 0x80);
        pose_legs();
        if (down == 3) {
          chain->step = C_FLY;
          e.step_s = 2;
        }
      } else if (e.step_s == 2) {
        if (e.crawl) e.step_s = 3;
        pose_legs();
      } else if (e.step_s == 3) {  // sinking to the floor
        e.y += e.vy;
        e.vy += 0x400;
        if (col(c, px(e), py(e) + 0x10).effects & fx_bits::SOLID) e.step_s = 4;
        bend(e, *planted(), false);
        bend(e, *lifted(), false);
      } else if (e.step_s == 4) {
        f0->step = f1->step = DIE;
        e.timer = 0x30;
        c.sfx_at(sfx::FM_STUTTER_EXPLODE, sx, sy);
        e.step_s = 5;
      } else {
        if (--e.timer == 0) {
          if (c.everyone)
            for (Enemy& o : *c.everyone)
              if (o.tag == e.tag && o.kind >= EnemyKind::PlateLord && o.kind < EnemyKind::PlateLordBall) o.gone = true;
          e.gone = true;
          return;
        }
        if (!(e.timer & 3)) {
          Enemy x = child(e, EnemyKind::Explosion);
          set_px(x, px(e) + (c.rnd() & 0x1F) - 0x10);
          set_py(x, py(e) + (c.rnd() & 0x1F) - 0x10);
          x.params = 1;
          x.z = e.z + 8;
          spawn(c, x);
        }
      }
      break;
  }
  // Where its legs are drawn from.
  if (!f0 || !f1) return;
  f0->death_x = f1->death_x = px(e);
  f0->death_y = f1->death_y = py(e);
}

// A foot: it rests on the floor where the body puts it, or bursts.
void update_plate_lord_foot(Enemy& e, EnemyContext& c) {
  using namespace plate;
  const Enemy* body = part(c, e.tag, EnemyKind::PlateLord);
  if (body) e.flip = body->flip;
  if (e.step == 0) {
    e.frame = e.delay ? 13 : 16;
    e.z = e.delay ? 0xB1 : 0xAE;
    e.half_w = 4;
    e.half_h = 8;
    e.step = 1;
    return;
  }
  if (e.step == 1) {
    const Collider k = col(c, px(e), py(e) + 4);
    e.turn = (k.effects & fx_bits::SOLID) ? 1 : 0;
    if (e.turn) set_py(e, py(e) + k.top);
  } else if (e.step == plate::DIE) {
    Enemy x = child(e, EnemyKind::Explosion);
    x.params = 1;
    x.z = e.z + 4;
    spawn(c, x);
    e.gone = true;
  }
}

// The arm: hung from the shoulder; it places the shoulder plate, the
// gauntlet's plates and the chain's end, and whirls with the ball.
void update_plate_lord_arm(Enemy& e, EnemyContext& c) {
  using namespace plate;
  const Enemy* body = part(c, e.tag, EnemyKind::PlateLord);
  if (!body) return;
  e.flip = body->flip;
  e.rotate = (e.anchor - 0x800) / 2;
  if (e.step == 0) {
    e.frame = 2;
    e.anchor = 0x780;
    e.z = 0xB1;
    e.half_w = e.half_h = 12;
    e.cycle = 0x180;
    e.turn = 0x100;
    e.turn_left = -0x1C0;
    e.attack_timer = 0x200;
    e.step = 1;
    return;
  }
  const bool whirl = e.step == 9;
  const fx wobble = whirl ? fx(icos(e.sub) * 0x10) : 0;  // the whirl tugs it about
  Point at = reach({body->x, body->y}, 0x10, e.anchor, e.flip);
  e.x = at.x + (e.flip ? -wobble : wobble);
  e.y = at.y;
  for (int k = 0; k < 2; ++k)
    if (Enemy* plate_k = part(c, e.tag, EnemyKind::PlateLordPiece, 2 + k)) {
      const Point p = reach({e.x, e.y}, k ? 0x12 : 8, e.attack_timer, e.flip);
      plate_k->x = p.x;
      plate_k->y = p.y;
      plate_k->rotate = e.attack_timer - 0x200;
    }
  // The elbow: above and ahead of the arm's picture, or below and behind it
  // with the arm swung down.
  const bool raised = e.frame == 2;
  int ex = px(e) + (raised ? 12 : -10) * (e.flip ? -1 : 1), ey = py(e) + (raised ? -6 : 6);
  fx elbow_x = fx_from_int(ex);
  if (whirl) elbow_x += e.flip ? -fx(icos(e.sub) << 5) : fx(icos(e.sub) << 5);
  if (Enemy* shoulder = part(c, e.tag, EnemyKind::PlateLordPiece, 1)) {
    shoulder->x = elbow_x;
    shoulder->y = fx_from_int(ey);
  }
  const Point fore = reach({elbow_x, fx_from_int(ey)}, -3, e.turn_left, e.flip);
  Turn t;
  t.about_x(e.turn).about_z(e.turn_left + (whirl ? icos(e.sub) >> 5 : 0));
  if (e.flip) t.about_y(0x800);
  int hx = 0, hy = 0;
  t.show(20, fx_floor(fore.x), fx_floor(fore.y), hx, hy);
  // The mace hand, from the forearm's end to the chain.
  const Point grip = reach({fx_from_int(hx), fx_from_int(hy)}, -5, e.cycle, e.flip);
  Enemy* chain = part(c, e.tag, EnemyKind::PlateLordChain);
  if (chain) {
    const Point end = reach(grip, 0x1A, e.cycle, e.flip);
    chain->x = end.x;
    chain->y = end.y;
    chain->rotate = e.cycle - 0x600;
    if (whirl) {
      const fx pull = fx(icos(e.sub) * 0xD0);
      chain->x += e.flip ? -pull : pull;
      e.sub += e.spin;
      e.timer2 += 2;
      e.spin = (e.timer2 << 7) >> 8;
    }
  }
  auto& tr = e.joint.trail;
  tr[0] = fx_floor(fore.x);
  tr[1] = fx_floor(fore.y);
  tr[2] = hx;
  tr[3] = hy;
  tr[4] = fx_floor(grip.x);
  tr[5] = fx_floor(grip.y);
  tr[6] = chain ? px(*chain) : hx;
  tr[7] = chain ? py(*chain) : hy;
}

// The helm, shoulder and gauntlet plates: their pictures by what the body
// and arm are doing (the arm places the others; the helm sits on the arm).
void update_plate_lord_piece(Enemy& e, EnemyContext& c) {
  using namespace plate;
  const Enemy* body = part(c, e.tag, EnemyKind::PlateLord);
  if (!body) return;
  e.flip = body->flip;
  const Enemy* before = e.delay == 0 ? part(c, e.tag, EnemyKind::PlateLordArm)
                                     : part(c, e.tag, EnemyKind::PlateLordPiece, e.delay - 1);
  const bool swung_down = before && before->frame == 18;
  switch (e.delay) {
    case 0: {
      if (e.step == 0) {
        e.z = 0xB2;
        e.half_w = e.half_h = 4;
        e.step = 1;
        e.frame = 1;
        break;
      }
      e.frame = swung_down ? 17 : 1;
      e.anchor = swung_down ? 0x600 : 0x800;
      if (before) {
        const Point p = reach({before->x, before->y}, 0xE, e.anchor, e.flip);
        e.x = p.x;
        e.y = p.y;
      }
      break;
    }
    case 1:
      e.step = 2;
      e.frame = body->step == SWING ? 19 : 4;
      e.z = body->step == SWING ? 0xB5 : 0xB3;
      break;
    case 2:
      e.step = 3;
      e.z = 0xAD;
      e.frame = swung_down ? 0 : 9;
      break;
    default:
      e.step = 4;
      e.z = 0xAE;
      e.frame = body->step == WIND_UP ? 24 : 10;
      if (swung_down) e.frame = 0;
      break;
  }
}

// The chain: ten links from the hand to the ball, hanging, whirled,
// swung, slammed and dragged back.
void update_plate_lord_chain(Enemy& e, EnemyContext& c) {
  using namespace plate;
  Enemy* body = part(c, e.tag, EnemyKind::PlateLord);
  Enemy* arm = part(c, e.tag, EnemyKind::PlateLordArm);
  Enemy* ball = part(c, e.tag, EnemyKind::PlateLordBall);
  if (!body || !arm || !ball) return;
  e.flip = body->flip;
  ball->contact_damage = 1;  // hanging, it barely hurts
  const int full = ball->bite_damage;
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  switch (e.step) {
    case C_SETUP:
      e.frame = 7;
      e.z = 0xB4;
      for (int i = 0; i < 10; ++i) set_link(e, i, px(e) * 256, (c.cam_y + 0x80) * 256);
      e.step = C_HANG;
      break;
    case C_HANG:
    case C_SLACK:
      hang(e, 0x100);
      smooth(e, *ball, 0x100);
      rest_on_floor(e, c);
      ball_on_end(e, *ball, c);
      return;
    case C_BRACE:
      rest_on_floor(e, c);
      hang(e, 0x800);
      smooth(e, *ball, 0x200);
      rest_on_floor(e, c);
      ball_on_end(e, *ball, c);
      return;
    case C_SLAM: {  // straight out, falling over until the ball strikes
      straighten(e);
      rest_on_floor(e, c);
      const int x = link_x(e, 9) >> 8;
      int y = link_y(e, 9) >> 8;
      const Collider k = col(c, x, y + 10);
      if (k.effects & fx_bits::SOLID) {
        y += k.top;
        ball->vy = -FX(4);
        ball->vx = e.flip ? -FX(0.375) : FX(0.375);
        e.cycle = 0;
        c.sfx_at(sfx::PLATE_LORD_BALL_IMPACT, sx, sy);
        if (c.shake) *c.shake = true;
        e.step = C_BOUNCE;
      } else {
        e.anchor += e.flip ? 0x80 : -0x80;
      }
      set_px(*ball, x);
      set_py(*ball, y);
      ball->contact_damage = full;
      return;
    }
    case C_BOUNCE: {  // one bounce, then the arm drags it back
      move(*ball);
      ball->vy += FX(0.25);
      const Collider k = col(c, px(*ball), py(*ball) + 10);
      if (k.effects & fx_bits::SOLID) {
        c.sfx_at(sfx::PLATE_LORD_BALL_IMPACT, sx, sy);
        set_py(*ball, py(*ball) + k.top);
        if (!e.cycle) {
          ball->vy = -ball->vy / 2;
          ++e.cycle;
        } else {
          body->step = RECOVER;
          body->step_s = 0;
          e.step = C_DRAG;
          e.cycle = 0;
        }
      }
      smooth(e, *ball, e.cycle ? 0x180 : 0);
      rest_on_floor(e, c);
      return;
    }
    case C_DRAG: {
      if (const int a = drag_angle(e, *arm, *ball)) {
        e.anchor = a;
        straighten(e);
      }
      hang(e, 0x180);
      smooth(e, *ball, 0x100);
      rest_on_floor(e, c);
      ball_on_end(e, *ball, c);
      if (!(c.timer & uint32_t(e.cycle))) {  // dust, ever less often
        ++e.cycle;
        spawn(c, make_intense_explosion(px(*ball), py(*ball) + 10, 0x10, ball->z + 2));
      }
      return;
    }
    case C_FLY:  // dying: the ball flung up
      ball->vy = -FX(12);
      e.step = C_RISE;
      [[fallthrough]];
    case C_RISE:
      ball->y += ball->vy;
      ball->vy += FX(0.125);
      if (py(e) - py(*ball) > 0x38) {
        body->crawl = 1;
        e.step = C_DROP;
      }
      smooth(e, *ball, 0);
      smooth(e, *ball, 0);
      hang(e, -0x400);
      ball_on_end(e, *ball, c);
      break;
    case C_DROP:
      ball->vy = 0;
      ball->step = plate::DIE;
      e.step = C_LIE;
      [[fallthrough]];
    case C_LIE:
      smooth(e, *ball, 0x200);
      hang(e, 0);
      rest_on_floor(e, c);
      break;
    case C_WHIRL: {
      if (e.step_s == 0) {
        e.sub = 0;          // the circle's tilt
        e.spin = 0xC00;     // its turn
        e.timer = 0;        // its wobble
        e.timer2 = 0x10;
        e.step_s = 1;
      }
      if (!e.turn) {
        if (arm->sub & 0xF000) {  // a full turn: a whoosh
          c.sfx_at(sfx::WHIP_TWIRL_SWISH, sx, sy);
          e.turn = 1;
          arm->sub &= 0xFFF;
        }
      } else {
        e.turn = 0;
      }
      ball->contact_damage = std::min(full, arm->spin * full >> 8);
      break;
    }
    case C_ARC:
      break;
  }
  if (e.step != C_WHIRL && e.step != C_ARC) return;
  // Whirling or swinging: the links seen turning about the hand in depth.
  int tilt = 0, fade = 0x1000, lag = 0x60, turn = 0;
  if (e.step == C_WHIRL) {
    tilt = std::min(arm->spin * 8 + 0x100, 0x400);
    fade = std::min(arm->spin << 5, 0x1000);
    turn = arm->sub;
    lag = std::max(0, (0x1000 - arm->spin * 0xD) >> 4);
    if (arm->spin > 0xA0) {
      e.timer += e.timer2;
      if (e.timer > 0x100 || e.timer < -0x100) e.timer2 = -e.timer2;
    }
    const int at = turn & 0xFFF;
    if (at > 0xD00 && at < 0xF00 && arm->spin > 0x100) {  // let fly
      arm->sub = -(0x1000 - (arm->sub & 0xFFF));
      e.attack_timer = arm->sub;
      c.sfx_at(sfx::WEAPON_SWISH_C, sx, sy);
      c.sfx_at(sfx::PLATE_LORD_ATTACK, sx, sy);
      body->step = SWING;
      body->step_s = 0;
      e.step = C_ARC;
      e.step_s = 0;
    }
  } else {
    e.timer = 0;
    arm->timer2 = 0;
    arm->spin = 0xF0;
    arm->sub = std::min(arm->sub, 0xE00);
    e.attack_timer = arm->sub;
    turn = std::min(e.attack_timer, 0x800);
    ball->contact_damage = full;
  }
  int r = e.step == C_WHIRL ? tilt : 0x400, along = turn, arc = e.attack_timer;
  int x = px(e), y = py(e), depth = 0x100;
  for (int i = 0; i < 10; ++i) {
    if (e.step == C_WHIRL) {
      r = r * fade >> 12;
      along -= lag;
    } else {
      r = 0x400;
      arc -= lag;
      along = std::min(arc, 0x800);
    }
    Turn t;
    t.about_z(r).about_y(-along).about_x(-0x100).about_z(e.timer);
    if (!e.flip) t.about_y(0x800);
    depth = t.show(i * 8, px(e), py(e), x, y);
    set_link_px(e, i, x, y);
  }
  set_px(*ball, x);
  set_py(*ball, y);
  ball->z = e.z + 0x10 + (depth - 0x100);
  if (e.step == C_ARC && along == 0x800) {  // over: slam it down
    arm->step = 3;
    e.anchor = e.flip ? -0x400 : 0x400;
    e.step = C_SLAM;
  }
}

// The ball: carried by the chain; dying, it falls and bounces (three times
// below where it started) and stops hurting.
void update_plate_lord_ball(Enemy& e, EnemyContext& c) {
  using namespace plate;
  if (const Enemy* body = part(c, e.tag, EnemyKind::PlateLord)) e.flip = body->flip;
  if (e.step == 0) {
    e.frame = 22;
    e.z = 0xB7;
    e.anchor = py(e);
    e.step = 1;
  } else if (e.step == plate::DIE) {
    e.y += e.vy;
    e.vy += FX(0.375);
    if (py(e) >= e.anchor) {
      const Collider k = col(c, px(e), py(e) + 10);
      if (k.effects & fx_bits::SOLID) {
        e.vy = -e.vy / 2;
        set_py(e, py(e) + k.top);
        ++e.cycle;
      }
      if (e.cycle > 3) e.step = plate::DIE + 1;
    }
  } else if (e.step == plate::DIE + 1) {
    e.hitbox_state = 0;
    e.flags |= eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
  }
}

void update_owl(Enemy& e, EnemyContext& c) {
  enum { INIT, PERCH, RUFFLE, TAKE_OFF, HOVER, SWOOP, RETURN, DIVE, MOURN, FALLEN, CRUMBLE };
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  Enemy* knight = partner(c, e, EnemyKind::OwlKnight);
  auto tell_knight = [&](uint32_t note) { if (knight) knight->mail |= note; };
  if (e.step > PERCH && e.step < MOURN + 1 && (c.timer & 0xF) == 0) c.sfx_at(sfx::WING_FLAP_A, sx, sy);
  if ((e.mail & owl::KNIGHT_DOWN) && !e.defeated) {
    e.mail &= ~owl::KNIGHT_DOWN;
    set_step(e, MOURN);
  }
  if (e.defeated && e.step < FALLEN) {
    e.hitbox_state = 0;
    e.frame = 12;
    e.vx = e.vy = 0;
    c.sfx_at(sfx::OWL_DEATH, sx, sy);
    set_step(e, FALLEN);
    tell_knight(owl::OWL_DOWN);
  }
  // A point a little ahead of the knight: where it hovers, and its perch.
  auto by_knight = [&](int ahead, int above, int& tx, int& ty) {
    tx = knight ? px(*knight) + (knight->flip ? -ahead : ahead) : px(e);
    ty = knight ? py(*knight) - above : py(e);
  };
  switch (e.step) {
    case INIT: {
      const auto* in = c.init_for(owl::OWL_ID);
      e.anim_set = in ? in->at(0) : OVL | 8;
      e.palette = in ? in->at(3) : 0x2CB;
      e.frame = in ? in->at(1) : 1;
      e.step = PERCH;
      break;
    }
    case PERCH:
      animate(e, kOwlPerch);
      if (knight) {
        set_px(e, px(*knight) + (e.flip ? -10 : 10));
        set_py(e, py(*knight) - (knight->frame == 0x10 ? 0x21 : 0x20));
        if (knight->hit_flags) set_step(e, RUFFLE);
      }
      if (e.mail & owl::TAKE_OFF) {
        e.mail &= ~owl::TAKE_OFF;
        set_step(e, TAKE_OFF);
      }
      break;
    case RUFFLE:
      if (!animate(e, kOwlRuffle)) set_step(e, PERCH);
      break;
    case TAKE_OFF:
      if (!animate(e, kOwlTakeOff)) {
        tell_knight(owl::READY);
        set_step(e, HOVER);
      }
      move(e);
      if (e.pose == 6) e.vy -= FX(12.0 / 128);
      if (e.pose >= 7) e.vy += FX(8.0 / 128);
      break;
    case HOVER: {
      // Circles about a point above and ahead of the knight, steering a
      // little each frame; close to it, it slows to a hover.
      move(e);
      face_player(e, c);
      animate(e, kOwlGlide);
      int tx, ty;
      by_knight(0x20, 0x40, tx, ty);
      const int dx = tx - px(e), dy = ty - py(e);
      if (e.step_s == 0) {
        e.turn = heading_of(e.vx, e.vy);
        e.step_s = 1;
      } else if (e.step_s == 1) {
        e.turn = steer(e.turn, heading_to(dx, dy), 6);
        fly_heading(e, e.turn, 0x20);
        e.flip = e.vx > 0;
        if (std::abs(dx) < 0x10 && std::abs(dy) < 0x10) { e.timer = 0x20; e.step_s = 2; }
      } else {
        fly_heading(e, e.turn, std::max(e.timer, 0));
        e.timer = std::max(e.timer - 1, 0);
        if (std::abs(dx) > 0x28 || std::abs(dy) > 0x28) e.step_s = 1;
      }
      if (e.mail & owl::RETURN) set_step(e, RETURN);
      if (e.mail & owl::SWOOP) { e.mail &= ~owl::SWOOP; set_step(e, SWOOP); }
      if (e.mail & owl::DIVE) { e.mail &= ~owl::DIVE; set_step(e, DIVE); }
      break;
    }
    case SWOOP:
      // Straight at Alucard (a little above his middle) at 3 px a frame,
      // pulling up for the second half, then back to hovering.
      animate(e, kOwlSoar);
      move(e);
      if (e.step_s == 0) {
        face_player(e, c);
        aim_at(e, c.player_x, c.player_y - 0x10, 0x30);
        e.timer = 0x60;
        c.sfx_at(sfx::WEAPON_SWISH_C, sx, sy);
        e.step_s = 1;
      } else if (e.step_s == 1) {
        if (e.timer < 0x30) e.vy -= FX(0.09375);
        if (--e.timer == 0) e.step_s = 2;
      } else if (e.mail & owl::RETURN) {
        set_step(e, RETURN);
      } else {
        tell_knight(owl::READY);
        set_step(e, HOVER);
      }
      break;
    case DIVE:
      switch (e.step_s) {
        case 0:  // climbs to near the top of the screen
          if (!animate(e, kOwlGlide)) face_player(e, c);
          move(e);
          e.vy = FX(-1.5);
          e.vx = e.flip ? FX(16.0 / 128) : FX(-16.0 / 128);
          if (sy < 0x30) {
            c.sfx_at(sfx::WEAPON_SWISH_C, sx, sy);
            e.step_s = 1;
          }
          break;
        case 1:  // dives at Alucard at 4 px a frame
          face_player(e, c);
          aim_at(e, c.player_x, c.player_y, 0x40);
          e.frame = 4;
          e.pose = e.pose_timer = 0;
          c.sfx_at(sfx::WEAPON_SWISH_C, sx, sy);
          e.step_s = 2;
          break;
        case 2:
          move(e);
          if (sy > 0x90) e.step_s = 3;
          break;
        case 3:  // beats its wings to pull up
          animate(e, kOwlBeat);
          move(e);
          e.vy -= FX(28.0 / 128);
          if (e.vy < FX(-2)) { e.pose = e.pose_timer = 0; e.step_s = 4; }
          break;
        default:
          animate(e, kOwlGlide);
          move(e);
          if (sy < 0x60) {
            if (e.mail & owl::KNIGHT_GONE) {
              set_step(e, DIVE);  // alone, it dives again and again
            } else if (e.mail & owl::RETURN) {
              set_step(e, RETURN);
            } else {
              tell_knight(owl::READY);
              set_step(e, HOVER);
            }
          }
          break;
      }
      break;
    case RETURN:
      // Above the knight first, then down onto his shoulder.
      switch (e.step_s) {
        case 0: {
          const int tx = knight ? px(*knight) : px(e), ty = knight ? py(*knight) - 0x40 : py(e);
          aim_at(e, tx, ty, 0x28);
          e.flip = e.vx > 0;
          e.step_s = 1;
          break;
        }
        case 1:
          animate(e, kOwlSoar);
          move(e);
          if (!knight || std::abs(px(*knight) - px(e)) < 8) { e.turn = 0xC0; e.step_s = 2; }  // starting straight up
          break;
        default: {
          animate(e, kOwlGlide);
          move(e);
          int tx, ty;
          by_knight(10, 0x20, tx, ty);
          e.turn = steer(e.turn, heading_to(tx - px(e), ty - py(e)), 4);
          fly_heading(e, e.turn, 0x10);
          e.flip = tx > px(e);
          if (std::abs(tx - px(e)) < 6 && std::abs(ty - py(e)) < 6) {
            e.vx = e.vy = 0;
            e.flip = knight ? knight->flip : e.flip;
            e.mail = 0;
            if (knight) knight->mail = owl::PERCHED;
            set_step(e, PERCH);
          }
          break;
        }
      }
      break;
    case MOURN:
      // Flies down beside the fallen knight, lands, and grieves.
      if (e.step_s == 0) {
        const int tx = knight ? px(*knight) + (knight->flip ? 0x20 : -0x20) : px(e);
        const int ty = knight ? py(*knight) + 26 : py(e);
        aim_at(e, tx, ty, 0x30);
        e.flip = e.vx > 0;
        c.sfx_at(sfx::WEAPON_SWISH_C, sx, sy);
        e.step_s = 1;
      } else if (e.step_s == 1) {
        move(e);
        animate(e, kOwlGlide);
        if (!knight || py(*knight) - py(e) <= 0x40) {
          const Collider k = col(c, px(e), py(e) + 0x10);
          if (k.effects & fx_bits::SOLID) {
            set_py(e, py(e) + k.top);
            e.flip = knight && px(*knight) > px(e);
            e.vx = e.vy = 0;
            e.step_s = 2;
          }
        }
      } else {
        animate(e, kOwlMourn);
        if ((c.timer & 7) == 7) c.sfx_at(sfx::BONE_SWORD_SWISH_B, sx, sy);
        if (e.mail & owl::KNIGHT_GONE) set_step(e, DIVE);
      }
      break;
    case FALLEN:
      if (e.step_s == 0) {
        if (collision3(e, c, kOwlGround) & 1) {
          c.sfx_at(sfx::STOMP_HARD_B, sx, sy);
          e.frame = 0xD;
          e.flip = knight && px(e) > px(*knight);
          e.step_s = 1;
        } else {
          e.vy -= FX(0.125);  // falls at half the usual pull
        }
      } else if (e.mail & (owl::FOUND | owl::KNIGHT_GONE)) {
        e.timer = 0x80;
        e.step = CRUMBLE;
      }
      break;
    case CRUMBLE:
      if (--e.timer == 0 || !knight) {
        c.sfx_at(sfx::QUICK_STUTTER_EXPLODE_B, sx, sy);
        Enemy x = child(e, EnemyKind::Explosion);
        x.params = 2;
        spawn(c, x);
        tell_knight(owl::ENRAGED);
        e.gone = true;
      }
      break;
  }
}

void update_owl_knight(Enemy& e, EnemyContext& c) {
  enum { INIT, LAND, GUARD, SIGNAL, SLASH, RECOVER, WAIT, BIG_LUNGE, LUNGE, STRAFE = 10, PACE, CHOOSE, GRIEF,
         THRUST = 15, CHARGE, DYING, FADING };
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  Enemy* bird = partner(c, e, EnemyKind::Owl);
  auto tell_owl = [&](uint32_t note) { if (bird) bird->mail |= note; };
  const bool enraged = (e.mail & owl::ENRAGED) != 0;
  auto brake = [&](int div) {
    e.vx -= e.vx / div;
    if (std::abs(e.vx) < FX(0.5)) e.vx = 0;
  };
  // A burst of speed the way he faces, with dust kicked up from his feet.
  auto lunge = [&](fx speed, int dust_ahead, int gap) {
    e.vx = e.flip ? speed : -speed;
    dust(c, e, 5, e.flip ? dust_ahead : -dust_ahead, 32, e.flip ? -gap : gap);
  };
  // Whether pair `n` has just shown its last frame.
  auto at_pose = [&](int n) { return e.pose_timer == 0 && e.pose == n; };
  if ((e.mail & owl::OWL_DOWN) && !e.defeated) {
    e.mail &= ~owl::OWL_DOWN;
    set_step(e, GRIEF);
  }
  if (e.defeated && e.step < DYING) {
    tell_owl(owl::KNIGHT_DOWN);
    e.hitbox_state = 0;
    e.timer = 0x60;
    c.sfx_at(sfx::OWL_KNIGHT_DEATH, sx, sy);
    set_step(e, DYING);
  }
  switch (e.step) {
    case INIT: {
      const auto* in = c.init_for(owl::KNIGHT_ID);
      e.anim_set = in ? in->at(0) : OVL | 8;
      e.palette = in ? in->at(3) : 0x2CB;
      e.frame = in ? in->at(1) : 16;
      e.z -= 2;
      face_player(e, c);
      if (bird) bird->flip = e.flip;
      e.step = LAND;
      break;
    }
    case LAND:
      if (collision3(e, c, kKnightLand) & 1) set_step(e, GUARD);
      break;
    case GUARD:
      animate(e, kKnightGuard);
      face_player(e, c);
      if (bird) bird->flip = e.flip;
      if (e.step_s == 0) {
        if (dist_x(e, c) < 0x68 && dist_y(e, c) < 0x80) { tell_owl(owl::TAKE_OFF); e.step_s = 1; }
      } else if (e.mail & owl::READY) {
        e.mail &= ~owl::READY;
        set_step(e, SIGNAL);
      }
      break;
    case SIGNAL:
      // Raises his sword: the owl swoops if it is far from Alucard, dives if near.
      if (!animate(e, kKnightSignal)) set_step(e, CHOOSE);
      if (e.step_s == 0 && e.pose == 4) {
        const int far = bird ? std::abs(px(*bird) - c.player_x) : 0;
        tell_owl(far > 0x50 ? owl::SWOOP : owl::DIVE);
        c.sfx_at(sfx::OWL_KNIGHT_TAUNT, sx, sy);
        e.step_s = 1;
      }
      break;
    case CHOOSE:
      face_player(e, c);
      set_step(e, dist_x(e, c) < 0x40 ? SLASH : PACE);
      break;
    case SLASH:
      if (e.step_s == 0) { c.sfx_at(sfx::WEAPON_SWISH_A, sx, sy); e.step_s = 1; }
      if (!animate(e, kKnightSlash)) {
        face_player(e, c);
        set_step(e, dist_x(e, c) > 0x50 ? STRAFE : LUNGE);
      }
      break;
    case RECOVER:
      if (e.step_s == 0) { c.sfx_at(sfx::WEAPON_SWISH_A, sx, sy); e.step_s = 1; }
      if (!animate(e, kKnightRecover)) {
        face_player(e, c);
        if (dist_x(e, c) > 0x90) {
          tell_owl(owl::RETURN);
          set_step(e, WAIT);
        } else if (e.mail & owl::READY) {
          e.mail &= ~owl::READY;
          set_step(e, SIGNAL);
        } else {
          set_step(e, PACE);
        }
      }
      break;
    case WAIT:  // for the owl to come back to his shoulder
      animate(e, kKnightWait);
      face_player(e, c);
      if (e.mail & owl::PERCHED) {
        e.mail &= ~owl::PERCHED;
        set_step(e, GUARD);
      }
      break;
    case LUNGE:
      if (e.step_s == 0) { face_player(e, c); e.vx = 0; e.step_s = 1; }
      if (!animate(e, kKnightLunge)) set_step(e, (dist_x(e, c) > 0x48 && !enraged) ? RECOVER : STRAFE);
      collision2(e, c, kKnightFeet);
      e.vx -= e.vx / 16;
      if (std::abs(e.vx) < FX(0.5)) e.vx = 0;
      if (at_pose(7)) {
        c.sfx_at(sfx::WHIP_TWIRL_SWISH, sx, sy);
        c.sfx_at(sfx::SCRAPE_B, sx, sy);
        lunge(enraged ? FX(5) : FX(3), 12, 4);
      }
      break;
    case BIG_LUNGE:
      if (!animate(e, kKnightBigLunge)) set_step(e, STRAFE);
      collision2(e, c, kKnightFeet);
      brake(8);
      if (at_pose(5)) {
        c.sfx_at(sfx::WHIP_TWIRL_SWISH, sx, sy);
        c.sfx_at(sfx::OWL_KNIGHT_ATTACK, sx, sy);
        lunge(FX(6), 16, 6);
      }
      break;
    case STRAFE:
    case PACE: {
      // Steps toward or away from Alucard for a while (sideways steps when
      // strafing), then picks an attack by distance.
      const bool strafe = e.step == STRAFE;
      if (e.step_s == 0) {
        e.timer = kOwlKnightPaceTimes[size_t(c.rnd() & 3)];
        face_player(e, c);
        e.sub = 1;  // 1: backing off
        if (strafe && enraged) { e.sub = 0; e.timer /= 4; }
        e.step_s = 1;
      }
      const int r = strafe ? animate(e, e.sub ? kKnightStrafeBack : kKnightStrafe)
                           : animate(e, e.sub ? kKnightPaceBack : kKnightPace);
      if (!r) face_player(e, c);
      collision2(e, c, kKnightFeet);
      e.vx = (e.flip != (e.sub != 0)) ? FX(0.5) : FX(-0.5);
      if (e.sub) e.vx -= e.vx / 16;
      const int d = dist_x(e, c);
      int back = e.sub;
      if (strafe) {
        if (d > 0x80) back = 0;
      } else {
        if (d > 0x70) back = 0;
        if (d < 0x40) back = 1;
      }
      if (back != e.sub) e.pose = 9 - e.pose;  // the same step, the other way
      e.sub = back;
      if (--e.timer == 0) {
        if (strafe) {
          if (enraged) set_step(e, d > 0x70 ? STRAFE : d < 0x48 ? BIG_LUNGE : LUNGE);
          else set_step(e, d > 0x48 ? RECOVER : LUNGE);
        } else {
          face_player(e, c);
          if (d > 0xA0) {
            tell_owl(owl::RETURN);
            set_step(e, WAIT);
          } else if (d < 0x40) {
            set_step(e, THRUST);
          } else if (e.mail & owl::READY) {
            e.mail &= ~owl::READY;
            set_step(e, SIGNAL);
          } else {
            e.timer = 0x20;
          }
        }
      }
      break;
    }
    case THRUST:
      if (!animate(e, kKnightThrust)) set_step(e, STRAFE);
      if (at_pose(5)) c.sfx_at(sfx::WEAPON_SWISH_A, sx, sy);
      collision2(e, c, kKnightFeet);
      e.vx -= e.vx / 16;
      if (std::abs(e.vx) < FX(0.5)) e.vx = 0;
      if (at_pose(11)) {
        c.sfx_at(sfx::OWL_KNIGHT_ATTACK, sx, sy);
        lunge(FX(3), 12, 4);
      }
      break;
    case GRIEF:
      // Runs to the fallen owl, striking at Alucard if he is in the way;
      // there, kneels a long while, then rises enraged.
      switch (e.step_s) {
        case 0:
        case 1: {
          const bool right = bird && px(*bird) > px(e);
          e.vx = right ? FX(1.5) : FX(-1.5);
          e.flip = right;
          e.timer = 0x200;
          e.step_s = 2;
          break;
        }
        case 2: {
          animate(e, kKnightRun);
          if (collision2(e, c, kKnightFeet) & 0x80) e.timer = 1;
          if (e.flip == !(side(e, c) & 1) && dist_x(e, c) < 0x28) {
            e.pose = e.pose_timer = 0;
            e.vx = 0;
            e.step_s = 3;
          }
          --e.timer;
          if (!bird || std::abs(px(*bird) - px(e)) < 12 || e.timer <= 0) {
            tell_owl(owl::FOUND);
            e.timer = 0x100;
            set_sub(e, 4);
          }
          break;
        }
        case 3:
          if (!animate(e, kKnightGriefStrike)) { e.pose = e.pose_timer = 0; e.step_s = 1; }
          collision2(e, c, kKnightFeet);
          brake(8);
          if (e.pose == 5 && e.pose_timer == 0) e.vx = e.flip ? FX(6) : FX(-6);
          break;
        case 4:
          animate(e, kKnightKneel);
          if (at_pose(2)) c.sfx_at(sfx::OWL_KNIGHT_REACT, sx, sy);
          if (--e.timer == 0) set_sub(e, 5);
          break;
        default:
          if (!animate(e, kKnightRise)) { face_player(e, c); set_step(e, CHARGE); }
          break;
      }
      break;
    case CHARGE:
      // Walks up to Alucard, then lunges at 8 px a frame.
      if (e.step_s == 0) {
        if (!animate(e, kKnightPace)) face_player(e, c);
        e.vx = e.flip ? FX(0.5) : FX(-0.5);
        collision2(e, c, kKnightFeet);
        if (dist_x(e, c) < 0x50) set_sub(e, 1);
      } else {
        if (!animate(e, kKnightCharge)) set_step(e, STRAFE);
        collision2(e, c, kKnightFeet);
        brake(8);
        if (at_pose(5)) {
          c.sfx_at(sfx::WHIP_TWIRL_SWISH, sx, sy);
          c.sfx_at(sfx::OWL_KNIGHT_ATTACK, sx, sy);
          lunge(FX(8), 32, 6);
        }
      }
      break;
    case DYING:
      if (c.timer % 8 == 0) {
        c.sfx_at(sfx::EXPLODE_SMALL, sx, sy);
        Enemy x = child(e, EnemyKind::IntenseExplosion);
        set_px(x, px(e) + (c.rnd() & 0x1F) - 16);
        set_py(x, py(e) + (c.rnd() & 0x1F) - 16);
        spawn(c, x);
      }
      animate(e, kKnightKneel);
      if (--e.timer == 0) {
        c.sfx_at(sfx::NOISE_SWEEP_DOWN_A, sx, sy);
        set_step(e, FADING);
      }
      break;
    case FADING:
      // He melts away (OwlKnightDeathAnim): his kneeling picture, cut at
      // where he stood, loses a row from its top every 4 frames, while a
      // band of the 10 rows above the cut, added on and shaded from dim to
      // bright, rides down with it, its top following every 6 frames. When
      // the picture is gone the band fades. The renderer draws it from:
      //   art          the picture (the frame shown as he began to melt)
      //   death_x, _y  where he was
      //   timer2       rows melted; anchor: how far the band's top has come
      //   alpha, pal2  the band's shade at its top and bottom (128 = as is)
      // TODO(verify): the original cuts its window (40 x 48 from 13 px behind
      // him and 16 above) straight from the texture page holding his kneeling
      // picture; here the frame he showed is drawn into that window.
      switch (e.step_s) {
        case 0:
          e.art = e.frame;
          e.frame = 0;
          e.death_x = px(e);
          e.death_y = py(e);
          e.timer2 = e.anchor = 0;
          e.alpha = e.pal2 = 0x80;
          e.step_s = 1;
          break;
        case 1:
          e.alpha = 32;
          e.pal2 = 160;
          e.step_s = 2;
          break;
        case 2:
          if (c.timer % 6 == 0) ++e.anchor;
          if (c.timer % 4 == 0) ++e.timer2;
          if (e.timer2 > 38) e.step_s = 3;
          break;
        default: {
          // The band dims 6 a frame to a floor of 16; done once both ends are there.
          bool lit = false;
          for (int* shade : {&e.alpha, &e.pal2}) {
            *shade -= 6;
            if (*shade < 16) *shade = 16; else lit = true;
          }
          if (!lit) {
            tell_owl(owl::KNIGHT_GONE);
            e.gone = true;
            return;
          }
          break;
        }
      }
      break;
  }
  if (!e.defeated) {
    const int at = std::max(e.frame - 0xF, 0);
    const int i = std::max(int(kOwlKnightBoxOf[size_t(std::min(at, 51))]) - 7, 0);
    const auto& b = kOwlKnightBoxes[size_t(std::min(i, 7))];
    e.off_back = b[0];
    e.off_y = b[1];
    e.half_w = b[2];
    e.half_h = b[3];
  }
}

// The knight's sword: his reach, as a hitbox following his picture.
void update_owl_sword(Enemy& e, EnemyContext& c) {
  const Enemy* knight = partner(c, e, EnemyKind::OwlKnight);
  if (!knight || knight->defeated) { e.gone = true; return; }
  e.flip = knight->flip;
  e.x = knight->x;
  e.y = knight->y;
  const int at = std::max(knight->frame - 0xF, 0);
  const int i = std::max(int(kOwlSwordBoxOf[size_t(std::min(at, 51))]) - 4, 0);
  const auto& b = kOwlSwordBoxes[size_t(std::min(i, 11))];
  e.off_back = b[0];
  e.off_y = b[1];
  e.half_w = b[2];
  e.half_h = b[3];
}

// ---------------------------------------------------------------------------
// Bloody zombie (decomp: src/st/e_bloody_zombie.h). It ambles at 0.375 px a
// frame, turning every 128 frames; when Alucard is within 128 px with his
// back to it, it chases at 0.75 and slashes once within 40 px. A hit while
// it walks or chases makes it flinch and bleed; beaten, it sprays blood
// for a while, crumples and bursts. Blood drips from its knife now and then.
// Its pictures, palette and first frame: the stage's set-up for enemy 0x0D.

const GameTable<int16_t> kBloodyGround("enemy.bloody_ground", 8);
const int16_t kBloodyMove[] = {0, 28, 8, 0};
const GameTable<uint8_t> kBloodyWalk("enemy.bloody_walk", 16);
const GameTable<uint8_t> kBloodyChase("enemy.bloody_chase", 16);
const GameTable<uint8_t> kBloodySlash("enemy.bloody_slash", 34);
const GameTable<uint8_t> kBloodyFlinch("enemy.bloody_flinch", 20);
// Dying: the flinch, held, then it crumples (frames 23-29) and twitches
// between 30 and 31 (twelve times each).
const GameTable<uint8_t> kBloodyDie("enemy.bloody_die", 70);

void bleed(Enemy& e, EnemyContext& c, EnemyKind kind, int dx, int dy, bool right) {
  Enemy b = child(e, kind);
  set_px(b, px(e) + dx);
  set_py(b, py(e) + dy);
  b.flip = right;
  b.anim_set = -1;
  b.z = e.z + (kind == EnemyKind::BloodSplatter ? 2 : 1);
  spawn(c, b);
}

void update_bloody_zombie(Enemy& e, EnemyContext& c) {
  enum { INIT, WALK, LAND, CHASE, SLASH, FLINCH = 6, DYING = 8, BURST };
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if ((e.hit_flags & 0xF) && (e.step & 1)) {  // hit while walking or chasing
    c.sfx_at(sfx::BLOODY_ZOMBIE_PAIN, sx, sy);
    c.sfx_at(sfx::BLOODY_ZOMBIE_BODY_HIT, sx, sy);
    set_step(e, FLINCH);
  }
  if (e.defeated && e.step < DYING) {
    c.sfx_at(sfx::BLOODY_ZOMBIE_DEATH, sx, sy);
    e.hitbox_state = 0;
    set_step(e, DYING);
  }
  auto drip = [&](int ahead) {  // now and then, a drop from the knife
    if ((c.rnd() & 0x3F) == 0) bleed(e, c, EnemyKind::BloodDrip, e.flip ? ahead : -ahead, 12, e.flip);
  };
  switch (e.step) {
    case INIT: {
      const auto* in = c.init_for(0x0D);
      e.anim_set = in ? in->at(0) : OVL | 5;
      e.palette = in ? in->at(3) : 0x209;
      e.frame = in ? in->at(1) : 1;
      e.z = ZCENTER - 0xC;
      set_step(e, LAND);
      break;
    }
    case LAND:
      if (collision3(e, c, kBloodyGround) & 1) set_step(e, WALK);
      break;
    case WALK: {
      if (!e.step_s) { e.timer = 128; ++e.step_s; }
      animate(e, kBloodyWalk);
      collision2(e, c, kBloodyMove);
      e.vx = e.flip ? FX(0.375) : FX(-0.375);
      if (--e.timer == 0) { e.timer = 128; e.flip = !e.flip; }
      drip(16);
      // Alucard within 128 px and facing away from it: chase.
      const int side_x = side(e, c) & 1;  // 1: Alucard is to the left
      if (c.player_facing_left == (side_x != 0) && dist_x(e, c) < 128) {
        e.flip = !side_x;
        set_step(e, CHASE);
      }
      break;
    }
    case CHASE:
      if (!animate(e, kBloodyChase)) face_player(e, c);
      collision2(e, c, kBloodyMove);
      e.vx = e.flip ? FX(0.75) : FX(-0.75);
      drip(18);
      if (dist_x(e, c) < 40) set_step(e, SLASH);
      break;
    case SLASH: {
      const int r = animate(e, kBloodySlash);
      if ((r & 0x80) && e.pose == 10) c.sfx_at(sfx::WEAPON_SWISH_B, sx, sy);
      if (!r) set_step(e, WALK);
      break;
    }
    case FLINCH:
      if (!e.step_s) {
        bleed(e, c, EnemyKind::BloodSplatter, 0, 0, !(side(e, c) & 1));
        ++e.step_s;
      }
      if (!animate(e, kBloodyFlinch)) { set_step(e, WALK); ++e.step_s; }
      break;
    case DYING:
      // While it reels, a splatter every 8 frames to alternating sides;
      // once it crumples, a spurt every 4.
      if (e.pose < 13) {
        if (c.timer % 8 == 0) {
          c.sfx_at(sfx::BLOODY_ZOMBIE_SPLATTER, sx, sy);
          bleed(e, c, EnemyKind::BloodSplatter, e.flip ? -4 : 4, 4, e.backward);
          e.backward = !e.backward;
        }
        e.timer = 0;
      } else {
        if (!e.timer) c.sfx_at(sfx::BLOODY_ZOMBIE_SPLATTER, sx, sy);
        ++e.timer;
        if (c.timer % 4 == 0) {
          bleed(e, c, EnemyKind::BloodSpurt, e.flip ? -8 : 8, 0, e.backward);
          e.backward = !e.backward;
        }
      }
      if (!animate(e, kBloodyDie)) {
        Enemy x = child(e, EnemyKind::Explosion);
        x.params = 2;
        set_py(x, py(e) + 16);
        set_px(x, px(e) + (e.flip ? -8 : 8));  // over where it crumpled, behind its feet
        spawn(c, x);
        e.timer = 64;
        e.frame = 0;
        c.sfx_at(sfx::STUTTER_EXPLODE_LOW, sx, sy);
        ++e.step;
      }
      break;
    case BURST:
      if (--e.timer <= 0) e.gone = true;
      break;
  }
  // Its hitbox: the outstretched knife on frames 11 and 12, the body otherwise.
  if (e.frame == 11 || e.frame == 12) { e.half_w = 18; e.half_h = 12; e.off_back = -12; e.off_y = -12; }
  else { e.half_w = 4; e.half_h = 22; e.off_back = 1; e.off_y = 4; }
}

// A drop of blood: falls (3/32 px a frame faster each frame) as a short red
// streak, and runs out on the floor. A splatter: two clouds of blood that
// swell, turn and dim as they drift its way (drawn from their age: render.cpp).
// A spurt: one drop thrown up at 2 px a frame, drifting 1/4 px, gone when it
// falls as fast as it rose.
void update_blood(Enemy& e, EnemyContext& c) {
  if (e.kind == EnemyKind::BloodDrip) {
    if (e.step == 0) { e.timer = 0; e.step = 1; }
    if (col(c, px(e), py(e)).effects & fx_bits::SOLID) {
      e.timer += 2;  // the streak shortens into the floor
      if (e.timer > 8) e.gone = true;
    } else {
      e.vy += FX(0.09375);
      e.y += e.vy;
    }
    return;
  }
  if (e.kind == EnemyKind::BloodSpurt) {
    if (e.step == 0) {
      e.vx = e.flip ? FX(0.25) : FX(-0.25);
      e.vy = FX(-2);
      e.step = 1;
      return;
    }
    move(e);
    e.vy += FX(0.125);
    if (e.vy > FX(2)) e.gone = true;
    return;
  }
  if (++e.timer > 2 + 32) e.gone = true;  // two frames to appear
}

// ---------------------------------------------------------------------------
// Axe knight (decomp: src/st/entity_axe_knight.h; NZ0 uses its own sprite
// bank for the death pieces). It steps toward Alucard at 0.1875 px a frame
// (swaying with its stride) until within 96 px, then backs off until past
// 80. Its throw timer starts at 512 and falls 3 a frame; when it runs out it
// throws standing or ducking (half each) and the timer goes back to 256.
// The axe flies at 2 px a frame, and after 64 frames slows by 1/8 a frame
// for 32 frames, coming back like a boomerang. Beaten, it bursts every 8
// frames, slumps, and its armour comes apart into the pieces of its last
// picture, which bounce on the floor and blow up.

const int16_t kKnightMove[] = {0, 32, 8, 0};
const GameTable<int16_t> kKnightGround("enemy.knight_ground", 8);
const GameTable<uint8_t> kKnightWalk("enemy.knight_walk", 14);
const GameTable<uint8_t> kKnightDuck("enemy.knight_duck", 18);
const GameTable<uint8_t> kKnightStand("enemy.knight_stand", 22);
const GameTable<uint8_t> kKnightDie("enemy.knight_die", 10);
// Hitbox by picture (offset x, offset y, half width, half height).
const GameTable<std::array<int, 4>> kKnightBoxes("enemy.knight_boxes", 4);
const GameTable<uint8_t> kKnightBoxOf("enemy.knight_box_of", 48);
const GameTable<std::array<int, 2>> kKnightBursts("enemy.knight_bursts", 8);

// An axe knight's armour (both kinds): update_knight_piece.
void knight_pieces(Enemy& e, EnemyContext& c) {
  break_into(e, c, EnemyKind::KnightPiece, [](Enemy& p, int, int h) {
    p.vy = FX(-1);
    p.timer = 0x100;
    p.delay = h ? h / 3 : 4;  // how far below its middle it meets the floor
  });
}

void update_axe_knight(Enemy& e, EnemyContext& c) {
  enum { INIT, IDLE, TOWARD, AWAY, STAND_THROW, DUCK_THROW, DYING = 8 };
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if (e.defeated && e.step != DYING) {
    c.sfx_at(sfx::AXE_KNIGHT_DEATH, sx, sy);
    create_explosion_puff(c, e);
    e.hitbox_state = 0;
    e.z -= 0x10;
    e.timer = 65;
    set_step(e, DYING);
  }
  auto throw_timer = [&]() {
    if (e.attack_timer > 0) { e.attack_timer -= 3; return; }
    set_step(e, (c.rnd() & 1) ? DUCK_THROW : STAND_THROW);  // the table alternates over Random() & 7
    e.attack_timer = 0x100;
  };
  auto walk = [&](bool toward, fx sway) {
    const fx base = FX(0.1875);
    if (!e.step_s) { e.vx = (e.flip == toward) ? base : -base; ++e.step_s; }
    const int r = animate(e, kKnightWalk);
    if (!e.pose_timer) face_player(e, c);
    if (!r) {
      e.vx = (e.flip == toward) ? base : -base;
      if (toward && dist_x(e, c) < 96) set_step(e, AWAY);
      if (!toward && dist_x(e, c) > 80) set_step(e, TOWARD);
    }
    // The stride: a push on poses 1 and 4, held back otherwise.
    const bool push = e.pose == 1 || e.pose == 4;
    const fx s = (push == toward) == e.flip ? sway : -sway;
    e.vx += s;
    if (collision2(e, c, kKnightMove) & 0x60) { e.x -= e.vx; e.vx = 0; }
    throw_timer();
  };
  auto throw_axe = [&](int params, int dy) {
    c.sfx_at(sfx::AXE_KNIGHT_ATTACK, sx, sy);
    Enemy a = child(e, EnemyKind::KnightAxe);
    a.params = params;
    set_py(a, py(e) + dy);
    set_px(a, px(e) + (e.flip ? 8 : -8));
    a.contact_damage = e.bite_damage;
    a.element = e.cycle;
    a.half_w = e.sub ? e.sub >> 8 : 8;
    a.half_h = e.sub ? e.sub & 0xFF : 8;
    a.hitbox_state = 3;
    a.max_hp = a.hp = 1;
    a.flags = eflag::DESTROY_OFF;
    spawn(c, a);
  };
  switch (e.step) {
    case INIT: {
      const auto* in = c.init_for(0xF6);
      e.anim_set = in ? in->at(0) : OVL | 4;
      e.palette = (in ? in->at(3) : 0x207) + (e.params ? 2 : 0);
      e.frame = in ? in->at(1) : 1;
      e.z = ZCENTER - 0xC;
      face_player(e, c);
      e.attack_timer = 512;
      e.step = IDLE;
      [[fallthrough]];
    }
    case IDLE:
      if (collision3(e, c, kKnightGround) & 1) { face_player(e, c); set_step(e, TOWARD); }
      break;
    case TOWARD:
      walk(true, 0x300);
      break;
    case AWAY:
      walk(false, 0x200);
      break;
    case STAND_THROW:
    case DUCK_THROW: {
      const bool duck = e.step == DUCK_THROW;
      const int r = animate(e, duck ? kKnightDuck : kKnightStand);
      if (!r) set_step(e, dist_x(e, c) > 88 ? TOWARD : AWAY);
      else if ((r & 0x80) && e.pose == (duck ? 6 : 7)) throw_axe(duck ? 1 : 0, duck ? 12 : -12);
      break;
    }
    case DYING:
      if (e.step_s == 0 && e.timer > 0) {  // (once apart, the timer waits for the pieces)
        const int t = --e.timer;
        if (!(t & 7)) {
          Enemy x = child(e, EnemyKind::Explosion);
          x.params = 2;
          set_px(x, px(e) + kKnightBursts[(t >> 3) & 7][0]);
          set_py(x, py(e) + kKnightBursts[(t >> 3) & 7][1]);
          spawn(c, x);
        }
      }
      if (!animate(e, kKnightDie)) {
        if (e.step_s == 0) {
          // The armour comes apart: each part of the last picture a piece.
          c.sfx_at(sfx::FM_EXPLODE_B, sx, sy);
          knight_pieces(e, c);
          e.step_s = 1;
          e.frame = 0;
          e.timer = 0;
        } else {
          e.frame = 0;
          if (++e.timer > 0x100) e.gone = true;
        }
      }
      break;
  }
  const auto& box = kKnightBoxes[kKnightBoxOf[std::min<int>(e.frame, 47)]];
  e.off_back = box[0];
  e.off_y = box[1];
  e.half_w = box[2];
  e.half_h = box[3];
}

void update_knight_axe(Enemy& e, EnemyContext& c) {
  if (e.defeated) {
    c.sfx_at(sfx::AXE_KNIGHT_WEAPON_BREAK, px(e) - c.cam_x, py(e) - c.cam_y);
    spawn(c, child(e, EnemyKind::Explosion));
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    if (!e.anim_set) {  // the thrower may have set its own (the Outer Wall's)
      const auto* in = c.init_for(0x18F);
      e.anim_set = in ? in->at(0) : OVL | 4;
      e.palette = in ? in->at(3) : 0x205;
      e.frame = in ? in->at(1) : 47;
    }
    // params 2: lobbed up (1 px across, 4 up), falling at 1/8 a frame.
    const fx speed = e.params == 2 ? FX(1) : FX(2);
    e.vx = e.flip ? speed : -speed;
    e.vy = e.params == 2 ? FX(-4) : 0;
    e.timer = -0x40;
    e.step = e.params == 2 ? 2 : 1;
    return;
  }
  e.rotate = (e.rotate + (e.params ? 0x80 : -0x80)) & 0xFFF;
  if (e.step == 2) {
    e.vy += FX(0.125);
    move(e);
    return;
  }
  if (e.timer >= 0 && e.timer < 0x20) e.vx += e.flip ? -FX(0.125) : FX(0.125);
  ++e.timer;
  move(e);
}

// A piece of the knight's armour: it falls, bounces off the floor losing
// half its speed, and after 256 frames (or once it stops bouncing) blows up.
void update_knight_piece(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    if (!e.cycle) {  // the picture's layout isn't known: spread over the body
      e.x += fx_from_int(((e.params * 7) % 17) - 8);
      e.y += fx_from_int(((e.params * 5) % 23) - 22);
    }
    e.step = 1;
  }
  const Collider k = col(c, px(e), py(e) + e.delay);
  if (k.effects & fx_bits::SOLID) {
    set_py(e, py(e) + k.top);
    if (e.vy < FX(0.25)) e.timer = 1;
    e.vy = -e.vy;
    e.vy -= e.vy / 2;
  }
  e.vy += 0x1800;
  e.y += e.vy;
  if (--e.timer <= 0) {
    Enemy x = child(e, EnemyKind::Explosion);
    spawn(c, x);
    c.sfx_at(sfx::EXPLODE_B, px(e) - c.cam_x, py(e) - c.cam_y);
    e.gone = true;
  }
}

// ---------------------------------------------------------------------------
// Crawling round surfaces (the original's UnkCollisionFunc4). The state's low
// two bits say which surface the crawler clings to: 0 a floor below, 1 a
// ceiling above, 2 a wall to the right, 3 a wall to the left. Each frame it
// moves, presses 3 px into its surface and settles onto it; a wall ahead
// turns it onto that wall (0x40), running off an edge turns it round the
// edge (0x80), its speed carried along the new surface. Bits 2-5 tell the
// surface's slope (floor slopes 4/8/0xC by steepness, 0x10 high side left,
// 0x20 a sloped ceiling).
int crawl(fx& x, fx& y, fx& vx, fx& vy, const EnemyContext& c, int state) {
  x += vx;
  y += vy;
  int surface = state & 3, turned = 0;
  uint32_t effects = 0;
  const bool horizontal = surface < 2;   // on a floor or ceiling: travelling sideways
  const int into = (surface == 0 || surface == 2) ? 3 : -3;
  if (horizontal) y += fx_from_int(into); else x += fx_from_int(into);
  const Collider k = col(c, fx_floor(x), fx_floor(y));
  if (k.effects) {
    effects = k.effects;
    // Settle onto the surface, then look 4 px back out for a wall across the way.
    switch (surface) {
      case 0: y += fx_from_int(k.top); break;
      case 1: y += fx_from_int(k.bottom); break;
      case 2: x += fx_from_int(k.left); break;
      default: x += fx_from_int(k.right); break;
    }
    const int bx = fx_floor(x) + (horizontal ? 0 : -into * 4 / 3), by = fx_floor(y) + (horizontal ? -into * 4 / 3 : 0);
    const Collider ahead = col(c, bx, by);
    if (ahead.effects & (horizontal ? fx_bits::SIDE : fx_bits::SOLID)) {
      turned = 0x40;  // onto the wall (or floor or ceiling) in the way
      if (horizontal) {
        const fx speed = vx > 0 ? vx : -vx;
        surface = vx > 0 ? 2 : 3;
        vy = surface == 0 ? -speed : (state & 3) == 0 ? -speed : speed;
        vx = 0;
      } else {
        const fx speed = vy > 0 ? vy : -vy;
        surface = vy > 0 ? 0 : 1;
        vx = (state & 3) == 2 ? -speed : speed;
        vy = 0;
      }
    }
  } else {
    turned = 0x80;  // ran off the edge: round it
    if (horizontal) {
      x -= vx;
      const fx speed = vx > 0 ? vx : -vx;
      surface = vx > 0 ? 3 : 2;
      vy = (state & 3) == 0 ? speed : -speed;
      vx = 0;
    } else {
      y -= vy;
      const fx speed = vy > 0 ? vy : -vy;
      surface = vy > 0 ? 1 : 0;
      vx = (state & 3) == 2 ? speed : -speed;
      vy = 0;
    }
  }
  int slope = 0;
  if (effects & fx_bits::FLOOR_SLOPE) slope = 4;
  if (effects & fx_bits::GENTLE) slope = 8;
  if (effects & fx_bits::GENTLER) slope = 0xC;
  if (effects & fx_bits::CEIL_SLOPE) slope |= 0x20;
  if (effects & fx_bits::RISES_LEFT) slope |= 0x10;
  return surface | slope | turned;
}

// ---------------------------------------------------------------------------
// Spittlebone (decomp: st/nz0/e_spittle_bone.c). It lands, then crawls at
// 1 px a frame round floors, walls and ceilings; a guide point 16 px ahead
// crawls the same way and, whenever its surface changes, the body turns
// toward that surface's angle over 32 frames. Clinging to a flat ceiling it
// spits now and then (1 in 32 a frame): the drop leaves its mouth, swelling as
// it falls, and splashes into nine droplets. Beaten, it breaks into six pieces.
// (The original's drop hangs at the mouth for 17 frames while it swells, if
// the body is quite upside down, and only then falls; the owner's wish, Dec
// 29: it falls from the moment it is there.)

const GameTable<int16_t> kSpittleGround("enemy.spittle_ground", 8);
constexpr int kSurfaceAngle[] = {0x000, 0x800, 0xC00, 0x400};
const GameTable<int> kSlopeAngle("enemy.slope_angle", 16);
const GameTable<uint8_t> kSpittleCrawl("enemy.spittle_crawl", 14);
const GameTable<uint8_t> kSpitFall("enemy.spit_fall", 8);
constexpr fx kSpittlePieceVx[] = {FX(5.0 / 8), FX(-5.0 / 8), FX(-1.0 / 8), 0, FX(9.0 / 8), FX(-9.0 / 8)};
constexpr int kSpittlePieceLife[] = {0x20, 0x20, 0x28, 0x30, 0x30, 0x30};
constexpr fx kAcidVx[] = {0, 0x2000, 0x4000, 0x6000, 0x8000, -0x2000, -0x4000, -0x6000, -0x8000};
constexpr fx kAcidVy[] = {-0x24000, -0x23000, -0x22000, -0x20000, -0x1C000, -0x23000, -0x22000, -0x20000, -0x1C000};

void spittle_look(Enemy& e, const EnemyContext& c, int id, int frame) {
  const auto* in = c.init_for(id);
  e.anim_set = in ? in->at(0) : OVL | 7;
  e.palette = in ? in->at(3) : 0x20D;
  e.frame = in ? in->at(1) : frame;
}

void update_spittlebone(Enemy& e, EnemyContext& c) {
  if (e.defeated && e.step < 3) e.step = 3;
  switch (e.step) {
    case 0:
      spittle_look(e, c, 0x51, 52);
      e.z = ZCENTER - 0xC;
      e.flip = e.params != 0;
      e.rotate = 0;
      e.step = 1;
      break;
    case 1:
      if (collision3(e, c, kSpittleGround) & 1) {
        e.crawl = 0;
        e.vx = e.flip ? FX(1) : -FX(1);
        e.vy = 0;
        e.aux_x = e.x + fx_from_int(e.flip ? 16 : -16);
        e.aux_y = e.y;
        e.aux_vx = e.vx;
        e.aux_vy = 0;
        e.aux_state = 0;
        e.step = 2;
      }
      break;
    case 2: {
      animate(e, kSpittleCrawl);
      e.crawl = crawl(e.x, e.y, e.vx, e.vy, c, e.crawl);
      // The guide point: when its surface changes, the body turns toward it.
      const int before = e.aux_state & 0x3F;
      e.aux_state = crawl(e.aux_x, e.aux_y, e.aux_vx, e.aux_vy, c, e.aux_state);
      const int now = e.aux_state & 0x3F;
      if (now != before) {
        int target = (now & 0x3C) ? kSlopeAngle[(now & 0x3C) >> 2] : kSurfaceAngle[now & 3];
        if (e.flip) target = -target;
        int d = ((target - e.rotate) & 0xFFF);
        if (d > 0x800) d -= 0x1000;
        e.turn = d / 0x20;
        e.turn_left = 0x20;
        e.anchor = target;
      }
      if (e.turn_left) {
        e.rotate += e.turn;
        if (--e.turn_left == 0) e.rotate = e.anchor;
      }
      if ((e.crawl & 0x3F) == 1 && (c.rnd() & 0x1F) == 0) {  // on a flat ceiling: spit
        Enemy s = child(e, EnemyKind::Spit);
        const bool hanging = (e.rotate & 0xFFF) == 0x800;  // quite upside down: from the mouth itself
        set_px(s, px(e) + (!hanging ? 0 : e.flip ? -3 : 3));
        set_py(s, py(e) + (hanging ? 27 : 24));
        s.vx = s.vy = 0;
        s.contact_damage = e.bite_damage;
        s.element = e.cycle;
        s.half_w = e.sub ? e.sub >> 8 : 4;
        s.half_h = e.sub ? e.sub & 0xFF : 4;
        s.hitbox_state = 1;
        s.flags = eflag::DESTROY_OFF;
        spawn(c, s);
      }
      // The hitbox turns with the body: 16 px out from its feet.
      e.off_back = (isin(e.rotate) * 16) >> 12;
      e.off_y = (icos(e.rotate) * -16) >> 12;
      break;
    }
    case 3:
      for (int i = 0; i < 6; ++i) {
        Enemy p = child(e, EnemyKind::SpittlePiece);
        spittle_look(p, c, 0x51, 52);
        p.frame = 0x3A + i;
        p.rotate = e.rotate;
        p.vx = kSpittlePieceVx[i];
        p.vy = FX(-3) - ((c.rnd() & 3) << 15);
        p.timer = kSpittlePieceLife[i];
        p.step = 1;
        spawn(c, p);
      }
      {
        Enemy x = child(e, EnemyKind::Explosion);
        x.params = 1;
        set_px(x, px(e) + ((isin(e.rotate) * -16) >> 12));
        set_py(x, py(e) + ((icos(e.rotate) * -16) >> 12));
        spawn(c, x);
      }
      c.sfx_at(sfx::SKELETON_DEATH_C, px(e) - c.cam_x, py(e) - c.cam_y);
      e.gone = true;
      break;
  }
}

// Rubble from the secret wall (decomp: st/nz0/e_left_secret_room_wall.c,
// EntitySecretWallDebris): a big piece (frame 1 or 2 of the stage's set 1)
// flies out at a random angle, turning, and on landing breaks into two
// small ones (frame 3), which bounce, losing a third of their speed, and
// burst once they hardly bounce.
namespace debris {

// Sends a piece flying: a random speed of 16-47 at a random angle. A big
// piece goes up and out (0xC00 on, in steps of 16) showing frame 1 or 2; a
// small one (params set) shows frame 3 and rolls a new speed and a new
// angle from 0x900 on. The big piece's rolls are made for small ones too
// and then replaced, as the original does, which keeps the random numbers
// in step.
void launch(Enemy& e, EnemyContext& c) {
  const bool small = e.params != 0;
  int speed = (c.rnd() & 0x1F) + 16;
  int angle = 0xC00 + (c.rnd() & 0x3F) * 16;
  const int big_frame = (c.rnd() & 1) ? 1 : 2;
  if (small) {
    speed = (c.rnd() & 0x1F) + 16;
    angle = 0x900 + c.rnd() * 6;
  }
  e.anim_set = OVL | 1;
  e.palette = 0;
  e.frame = small ? 3 : big_frame;
  e.vx = speed * icos(angle);
  e.vy = speed * isin(angle);
  e.flip = e.vx < 0;
  e.step = 1;
}

// A big piece hitting the ground cracks into two small ones.
void crack(Enemy& e, EnemyContext& c) {
  c.sfx_at(sfx::WALL_DEBRIS_B, px(e) - c.cam_x, py(e) - c.cam_y);
  Enemy small = child(e, EnemyKind::WallDebris);
  small.params = 1;
  spawn(c, small);
  spawn(c, small);
  e.gone = true;
}

}  // namespace debris

void update_wall_debris(Enemy& e, EnemyContext& c) {
  if (e.step == 0) debris::launch(e, c);
  const bool small = e.params != 0;
  move(e);
  e.rotate += small ? 0x40 : 0x20;  // small pieces spin twice as fast
  e.vy += FX(0.125);
  const Collider ground = col(c, px(e), py(e) + 6);
  if (!(ground.effects & fx_bits::SOLID)) return;
  set_py(e, py(e) + ground.top);
  if (!small) return debris::crack(e, c);
  if (e.vy >= FX(0.5)) {  // still bouncing: back up with two thirds of the speed
    e.vy = -e.vy * 2 / 3;
    return;
  }
  spawn(c, make_intense_explosion(px(e), py(e), 16, e.z));
  e.gone = true;
}

void update_spittle_piece(Enemy& e, EnemyContext& c) {
  move(e);
  e.vy += FX(0.15625);
  if (--e.timer <= 0) {
    spawn(c, child(e, EnemyKind::Explosion));
    e.gone = true;
  }
}

void update_spit(Enemy& e, EnemyContext& c) {
  constexpr int kWide = 0x100, kTall = 0x140, kSwells = 8;  // full size after 8 frames
  switch (e.step) {
    case 0:
      spittle_look(e, c, 0x52, 64);
      e.scale_x = e.scale_y = 0;
      e.timer = 0;
      e.step = 2;
      [[fallthrough]];
    case 2:
      if (e.timer < kSwells) {
        ++e.timer;
        e.scale_x = kWide * e.timer / kSwells;
        e.scale_y = kTall * e.timer / kSwells;
      }
      animate(e, kSpitFall);
      move(e);
      e.vy += FX(0.0625);
      if (col(c, px(e), py(e)).effects) {
        c.sfx_at(sfx::SPITTLEBONE_ACID_SPLAT, px(e) - c.cam_x, py(e) - c.cam_y);
        Enemy v = child(e, EnemyKind::ExplosionVariant);
        v.params = 1;
        spawn(c, v);
        for (int i = 0; i < 9; ++i) {
          Enemy d = child(e, EnemyKind::AcidDrop);
          d.vx = kAcidVx[i];
          d.vy = kAcidVy[i];
          d.anim_set = -1;
          d.timer = 0x30;
          spawn(c, d);
        }
        e.frame = 0;
        e.hitbox_state = 0;
        e.timer = 0x30;
        e.step = 3;
      }
      break;
    case 3:  // the drop flattens away
      e.scale_y = std::max(0, e.scale_y - 0x14);
      if (--e.timer <= 0) e.gone = true;
      break;
  }
}

void update_acid_drop(Enemy& e, EnemyContext& c) {
  e.x += e.vx;
  e.y += e.vy;
  e.vy += 0x1800;
  if (e.vy > 0 && col(c, px(e), py(e) + 16).effects) e.hit_flags = 0, e.frame = -1;  // hidden on the floor
  if (--e.timer <= 0) e.gone = true;
}

// ---------------------------------------------------------------------------
// A table with a globe (decomp: st/nz0/e_nz0_room2.c, EntityTableWithGlobe):
// the globe glints (frames 1-2); a hit shatters it (frames 3-13, glass
// breaking) and drops one of the stage's room items, chosen by the table's
// parameter (0, 1, 2, 6 or 10 of the table). `item` < 0: already taken.
constexpr int kGlobeItem[] = {0, 1, 2, 6, 10};
const uint8_t kGlobeGlint[] = {2, 1, 2, 2, 0, 0};
const GameTable<uint8_t> kGlobeBreak("enemy.globe_break", 24);

void update_globe_table(Enemy& e, EnemyContext& c) {
  switch (e.step) {
    case 0: {
      const auto* in = c.init_for(5);  // set 8 shares its set-up with the breakables
      e.anim_set = OVL | 8;
      for (const auto& s : c.einit ? *c.einit : std::vector<std::array<int, 5>>{})
        if (s[0] == (OVL | 8)) { e.palette = s[3]; break; }
      if (!e.palette) e.palette = 0x219;
      (void)in;
      e.z = 0x6A;
      e.half_w = 8;
      e.half_h = 12;
      e.off_back = 0;
      e.off_y = -10;
      e.hitbox_state = 2;
      e.step = 1;
      [[fallthrough]];
    }
    case 1:
      animate(e, kGlobeGlint);
      if (e.hit_flags) {  // touched (it takes no damage)
        c.sfx_at(sfx::GLASS_BREAK_E, px(e) - c.cam_x, py(e) - c.cam_y);
        e.hitbox_state = 0;
        const int k = kGlobeItem[std::clamp(e.params, 0, 4)];
        if (e.item >= 0 && c.prizes && size_t(k) < c.prizes->size()) {
          Enemy d = make_drop((*c.prizes)[size_t(k)], px(e), py(e), true, false);
          d.object = e.object;
          spawn(c, d);
        }
        set_step(e, 2);
      }
      break;
    case 2:
      animate(e, kGlobeBreak);
      break;
  }
}

// ---------------------------------------------------------------------------
// The laboratory's breakable furniture (decomp: st/nz0/e_blue_flame_table.c,
// e_life_max_tank.c). Each loops its picture until hit, then breaks:
//   blue flame table: flame frames 10-17; broken, frame 18, and the room
//     item its parameter picks (entry 7, 8, ...).
//   life-max tank: bubbling frames 1-8; it cracks (frames 9-20, glass
//     breaking), then drops entry 3 or 0 with a burst.
//   relic jar: its glint (frames 1-3) with a shine over the glass; broken,
//     frame 4 and, by its parameter, a relic orb (relic 0x12 or 6) or a
//     room item (entry 7 or 8), with a burst and breaking glass.
// `def_name` tells them apart; `item` < 0: its room item was already taken.
constexpr int kContainerPrize[] = {7, 8, 0x12, 6};
const GameTable<uint8_t> kFlameTable("enemy.flame_table", 18);
const GameTable<uint8_t> kTankBubble("enemy.tank_bubble", 18);
const GameTable<uint8_t> kTankBreak("enemy.tank_break", 26);
const GameTable<uint8_t> kJarGlint("enemy.jar_glint", 36);
const GameTable<uint8_t> kJarShine("enemy.jar_shine", 18);

void stage_look(Enemy& e, const EnemyContext& c, int set) {
  e.anim_set = OVL | set;
  if (c.einit)
    for (const auto& s : *c.einit)
      if (s[0] == (OVL | set)) { e.palette = s[3]; break; }
}

void update_container(Enemy& e, EnemyContext& c) {
  const bool tank = e.def_name == "life_max_tank", jar = e.def_name == "relic_container";
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  auto drop_item = [&](int index) {
    if (e.item < 0 || !c.prizes || index < 0 || size_t(index) >= c.prizes->size()) return;
    Enemy d = make_drop((*c.prizes)[size_t(index)], px(e), py(e), true, false);
    d.object = e.object;
    spawn(c, d);
  };
  auto burst = [&]() {
    Enemy x = child(e, EnemyKind::Explosion);
    x.params = 2;
    set_py(x, py(e) - 8);
    spawn(c, x);
  };
  switch (e.step) {
    case 0:
      stage_look(e, c, tank ? 9 : 10);
      e.z = 0x6A;
      e.half_w = 8;
      e.half_h = tank || jar ? 12 : 16;
      e.off_back = 0;
      e.off_y = -10;
      e.hitbox_state = 2;
      if (jar) {  // the shine over its glass
        Enemy s = child(e, EnemyKind::JarShine);
        stage_look(s, c, 10);
        s.blend = blend_mode::ADD;
        s.z = e.z + 1;
        s.flags = eflag::KEEP_ALIVE;
        s.anchor = e.object;
        spawn(c, s);
      }
      e.step = 1;
      [[fallthrough]];
    case 1:
      animate(e, tank ? kTankBubble : jar ? kJarGlint : kFlameTable);
      if (e.hit_flags) {  // touched (it takes no damage)
        c.sfx_at(tank ? sfx::GLASS_BREAK_A : jar ? sfx::GLASS_BREAK_E : sfx::CANDLE_HIT, sx, sy);
        e.hitbox_state = 0;
        set_step(e, 2);
      }
      break;
    case 2:
      if (tank) {
        if (animate(e, kTankBreak)) break;
        drop_item(e.params == 0 ? 3 : 0);
        burst();
      } else if (jar) {
        const int prize = kContainerPrize[std::clamp(e.params, 0, 3)];
        if (e.params > 1) {
          if (!((c.relics_found >> prize) & 1)) {  // a relic orb, unless it's already had
            Enemy r;
            r.kind = EnemyKind::Dummy;
            r.def_name = "relic_orb";
            r.x = e.x;
            r.y = e.y;
            r.params = prize;
            r.hitbox_state = 1;
            r.half_w = r.half_h = 8;
            r.max_hp = 0;
            r.flags = eflag::KEEP_ALIVE;
            r.anim_set = -1;
            r.vy = FX(0.25);
            r.ay = -FX(1.0 / 128);
            spawn(c, r);
          }
        } else {
          drop_item(prize);
        }
        burst();
        c.sfx_at(sfx::GLASS_BREAK_E, sx, sy);
      } else {
        drop_item(kContainerPrize[std::clamp(e.params, 0, 3)]);
      }
      e.step = 3;
      [[fallthrough]];
    case 3:
      e.frame = tank ? 20 : jar ? 4 : 18;
      break;
  }
}

void update_jar_shine(Enemy& e, EnemyContext& c) {
  (void)c;
  animate(e, kJarShine);
}

void update_ornament(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {  // the red-eyed bust: the stage's set 1, frame 7
    stage_look(e, c, 1);
    e.frame = 7;
    e.z = 0x70;
    e.hitbox_state = 0;
    e.step = 1;
  }
}

// ---------------------------------------------------------------------------
// The sub-weapon cloches (decomp: st/e_subweapon_container.h): a glass bell
// of liquid (the stage's set 12, palette by its parameter) with a sub-weapon
// floating inside, bubbles rising every 16 frames. A hit shatters it: nine
// glass pieces, 96 burning drops of the liquid, and the sub-weapon drops
// free (the game lets go of the held prize, Game::update_entities).
const GameTable<int> kClocheItem("enemy.cloche_item", 9);
const GameTable<std::array<int, 4>> kGlassPiece("enemy.glass_piece", 9);
constexpr fx kBubbleRise[] = {FX(-1), FX(-1), FX(-0.5), FX(-0.25)};

void update_cloche(Enemy& e, EnemyContext& c) {
  switch (e.step) {
    case 0: {
      stage_look(e, c, 12);
      e.palette += e.params;
      e.blend = blend_mode::HALF;
      e.frame = 1;
      e.z = 0x70;
      e.half_w = 14;
      e.half_h = 32;
      e.off_back = 0;
      e.off_y = -0x38;
      e.hitbox_state = 2;
      // Its sub-weapon, 72 px up, floating until the glass breaks.
      Enemy w = make_drop(kClocheItem[std::clamp(e.params, 0, 8)], px(e), py(e) - 72, false, false);
      w.held = true;
      w.anchor = e.object;
      w.z = e.z - 2;
      spawn(c, w);
      e.step = 1;
      break;
    }
    case 1:
      if (!(c.timer & 0xF)) {
        Enemy b = child(e, EnemyKind::ClocheBubble);
        stage_look(b, c, 12);
        const int dx = (c.rnd() & 0x18) - 12;
        set_px(b, px(e) + dx);
        set_py(b, py(e) - 30);
        b.params = c.rnd() & 3;
        if (!b.params && std::abs(dx) > 8) b.params = 1;
        b.z = e.z - 1;
        spawn(c, b);
      }
      if (e.hit_flags) e.step = 2;  // touched (it takes no damage)
      break;
    case 2:
      c.sfx(sfx::SUBWEAPON_CONTAINER_BREAK);
      for (const auto& g : kGlassPiece) {
        Enemy p = child(e, EnemyKind::ClocheGlass);
        stage_look(p, c, 12);
        p.palette += e.params;
        set_px(p, px(e) + g[0]);
        set_py(p, py(e) + g[1]);
        p.vx = g[0] * 0x1000 - (c.rnd() * 0x100 - FX(0.5));
        p.vy = -(c.rnd() & 0x1F) * 0x1000;
        p.frame = g[2];
        p.flip = g[3] != 0;
        p.timer = 120;
        spawn(c, p);
      }
      for (int i = 0; i < 0x60; ++i) {
        Enemy d = child(e, EnemyKind::BurningDrop);
        const int rx = (c.rnd() & 0x1F) - 16, ry = -(c.rnd() & 0x3F) - 16;
        set_px(d, px(e) + rx);
        set_py(d, py(e) + ry);
        const int a = int(std::atan2(double(ry), double(rx)) * 2048.0 / 3.14159265358979);
        d.vx = icos(a) * 0x10;
        d.vy = isin(a) * 0x10;
        d.anim_set = 2;
        d.palette = 0x8000 | 0x16D;
        d.blend = blend_mode::QUARTER;
        d.frame = 1;
        d.z = e.z + 1;
        spawn(c, d);
      }
      c.sfx_at(sfx::GLASS_BREAK_E, px(e) - c.cam_x, py(e) - c.cam_y);
      e.hitbox_state = 0;
      e.frame = 2;
      e.step = 3;
      break;
    default:
      break;
  }
}

void update_cloche_piece(Enemy& e, EnemyContext& c) {
  if (e.kind == EnemyKind::ClocheBubble) {
    if (e.step == 0) { e.frame = e.params + 8; e.scale_x = e.scale_y = 0x100; e.vy = kBubbleRise[e.params & 3]; e.step = 1; }
    move(e);
    e.vy -= 0x400;
    e.scale_x = e.scale_y = e.scale_y - 8;
    if (e.scale_x <= 0) e.gone = true;
    return;
  }
  if (e.kind == EnemyKind::ClocheGlass) {
    move(e);
    e.vy += FX(0.125);
    e.rotate += ((e.vx != 0) == e.flip ? 16 : -16);
    if (--e.timer <= 0 || py(e) - c.cam_y > 300) e.gone = true;
    return;
  }
  // A burning drop: falls, and on landing spreads flat and shrinks away.
  if (e.step == 0) {
    move(e);
    e.vy += FX(0.125);
    if (col(c, px(e), py(e) + 8).effects & fx_bits::SOLID) {
      e.scale_y = 0x100;
      e.vx *= 8;
      e.vy = FX(0.25);
      e.step = 1;
    }
    if (py(e) - c.cam_y > 300) e.gone = true;
  } else {
    move(e);
    e.scale_y -= 8;
    if (e.scale_y <= 0) e.gone = true;
  }
}

void update_skeleton_bone(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    thrower_look(e, c, 0x4C, 21);
    e.y -= FX(0.0625);
    const fx v = kBoneThrowVx[std::clamp(e.params, 0, 7)];
    e.vx = e.flip ? v : -v;
    e.vy = FX(-4.5);
    e.step = 1;
    return;
  }
  if (e.defeated) {
    spawn(c, child(e, EnemyKind::Explosion));
    e.gone = true;
    return;
  }
  e.rotate += 0x80;   // 11.25 degrees a frame
  e.vy += 0x2400;
  move(e);
  if (py(e) - c.cam_y > 240) e.gone = true;
}

void update_skeleton_piece(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    thrower_look(e, c, 0x4B, 1);
    e.frame = e.params + 15;
    if (e.flip) e.vx = -e.vx;
    e.step = 1;
    return;
  }
  if (--e.timer > 0) {
    e.rotate += kPieceTurn[e.params % 6];
    fall(e);
    move(e);
    return;
  }
  Enemy x = child(e, EnemyKind::Explosion);
  spawn(c, x);
  e.gone = true;
}

void update_bone_part(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    const auto* in = c.init_for(0x69);  // the scimitar's set and palette in this stage
    e.anim_set = in ? in->at(0) : OVL | 2;
    e.palette = (in ? in->at(3) : 0x2C5) + ((e.params & 0xF00) >> 8);
    e.frame = (e.params & 0xFF) + 16;
    if (e.flip) e.vx = -e.vx;
    e.step = 1;
    e.flags = eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF;
    return;
  }
  if (--e.timer) {
    e.rotate += kBoneRot[(e.params & 0xFF) % 7];
    fall(e);
    move(e);
    return;
  }
  burst_into_flame(e);
}

// ---------------------------------------------------------------------------
// Warg (decomp: src/st/no3/e_warg.c).

const GameTable<uint8_t> kWargPace("enemy.warg_pace", 13);
const GameTable<uint8_t> kWargPaceBack("enemy.warg_pace_back", 13);
const uint8_t kWargIdle[] = {26, 7, 26, 8, 2, 9, 0};
const GameTable<uint8_t> kWargTurn("enemy.warg_turn", 22);
const GameTable<uint8_t> kWargBite("enemy.warg_bite", 24);
const uint8_t kWargGrowl[] = {1, 10, 1, 11, 0};
const uint8_t kWargWatch[] = {1, 12, 1, 13, 0};
const GameTable<uint8_t> kWargDie("enemy.warg_die", 40);
const uint8_t kWargHurt[] = {4, 40, 20, 42, 255, 0};
const uint8_t kWargRecover[] = {4, 40, 1, 14, 255, 0};
const int16_t kWargWalk[] = {0, 40, 48, 0};
const GameTable<int16_t> kWargFloor("enemy.warg_floor", 8);
constexpr fx kWargFwd[] = {FX(6.0 / 7), FX(3.0 / 7), FX(2.0 / 7), FX(6.0 / 7), FX(3.0 / 7), FX(2.0 / 7)};
constexpr fx kWargBack[] = {FX(2.0 / 7), FX(3.0 / 7), FX(6.0 / 7), FX(2.0 / 7), FX(3.0 / 7), FX(6.0 / 7)};
// Per frame: body (offX, offY, half w, half h), then the jaws (the same).
const GameTable<std::array<int16_t, 8>> kWargBoxes("enemy.warg_boxes", 61);
int warg_box_index(int frame) {
  const int i = frame >= 0x60 ? frame - 0x30 : frame - 1;
  return i >= 0 && i < int(kWargBoxes.size()) ? i : -1;
}

namespace warg {

enum Step { START = 0, FALL_IN = 1, SLEEP = 2, PACE = 3, TURN = 5, ATTACK = 6, WATCH = 7, FALL_DOWN = 8, HURT = 10,
            DYING = 11 };

// Its attack timer runs down every frame of pacing, watching, turning and
// hurting, twice as fast with Alucard within 0x60 px; at zero it attacks.
void wind_down(Enemy& e, const EnemyContext& c) {
  if (!e.attack_timer) return;
  e.attack_timer = dist_x(e, c) < 0x60 ? std::max(0, e.attack_timer - 2) : e.attack_timer - 1;
}

// It turns round when its facing equals side(): the original's test reads
// that way (facingLeft == GetSideToPlayer() & 1, which C groups as
// facingLeft == side), so with Alucard above or below it never turns.
bool should_turn(const Enemy& e, const EnemyContext& c) { return int(e.flip) == side(e, c); }

// The attack starts with a growl: standing, for 0x20 frames.
void growl(Enemy& e, EnemyContext& c) {
  e.vx = 0;
  e.attack_timer = 0x100;
  set_step(e, ATTACK);
  c.sfx(sfx::WARG_GROWL);
  e.timer = 0x20;
}

// What it does after a turn, an attack or a hurt: face Alucard, else attack
// if its timer has run out, else pace back to its post when more than 16 px
// away, else watch.
void choose_next(Enemy& e, EnemyContext& c) {
  if (should_turn(e, c)) return set_step(e, TURN);
  if (!e.attack_timer) return growl(e, c);
  const int to_post = e.anchor - px(e);
  if (std::abs(to_post) > 16) {
    set_step(e, PACE);
    e.backward = (to_post > 16) != e.flip;  // backing towards the post if it faces away from it
  } else {
    set_step(e, WATCH);
  }
  e.timer = 0;
  e.delay = 32;
}

// While pacing and watching, once its delay is over it turns to face
// Alucard or attacks when its timer runs out. True if it did either.
bool reacts(Enemy& e, EnemyContext& c) {
  if (e.delay) {
    --e.delay;
    return true;
  }
  if (should_turn(e, c)) {
    set_step(e, TURN);
    return true;
  }
  if (e.attack_timer) return false;
  growl(e, c);
  return true;
}

// Pacing about its post. Each stride's speed depends on the pose it starts
// (a slow-fast rhythm, forward and backward each with their own); a stride
// carries it the way it faces, or the other way when backing. Straying more
// than 16 px from the post it pauses 0x10 frames and reverses its step.
void pace(Enemy& e, EnemyContext& c) {
  wind_down(e, c);
  const int to_post = e.anchor - px(e);
  if (e.timer) {
    --e.timer;
    e.pose_timer = 0;
    return;
  }
  const bool backing = e.backward;
  if (animate(e, backing ? kWargPaceBack : kWargPace) != 1) {  // a new stride (or the cycle restarting)
    const int stride = (e.pose + 5) % 6;
    const fx speed = backing ? kWargBack[stride] : kWargFwd[stride];
    const bool rightward = e.flip != backing;
    e.vx = rightward ? speed : -speed;
    if (rightward ? to_post < -0x10 : to_post > 0x10) {
      e.backward = !backing;
      e.pose = 7 - e.pose;  // the same point of the stride, played the other way
      e.timer = 0x10;
    }
  }
  collision2(e, c, kWargWalk);
  if (reacts(e, c)) return;
  if (std::abs(to_post) < 0x10) {
    e.vx = 0;
    set_step(e, WATCH);
  }
}

// After the growl, the bite: on pose 7 it lunges 6 px a frame (with the
// lunge's own attack), braking by 0.375 a frame; standing still its bite
// does its normal damage.
void attack(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    animate(e, kWargGrowl);
    if (!--e.timer) set_sub(e, 1);
    return;
  }
  const int playing = animate(e, kWargBite);
  if (e.vx == 0) e.bite_damage = e.contact_damage;
  else e.vx += e.vx < 0 ? FX(0.375) : -FX(0.375);
  if ((playing & 0x80) && e.pose == 7) {
    e.vx = e.flip ? FX(6.0) : FX(-6.0);
    c.sfx(sfx::WARG_ATTACK);
    e.bite_damage = e.alpha;  // entry 0xB0 of the enemy table
  }
  collision2(e, c, kWargWalk);
  if (!playing) choose_next(e, c);
}

// Hurt: knocked back 2 px a frame, slowing by 1/8, dust kicked up at both
// feet while it slides; then it recovers.
void hurt(Enemy& e, EnemyContext& c) {
  wind_down(e, c);
  if (e.step_s == 0) {
    set_sub(e, 1);
    c.sfx(sfx::WARG_PAIN);
    e.vx = e.flip ? FX(-2.0) : FX(2.0);
    return;
  }
  if (e.step_s == 2) {
    if (!animate(e, kWargRecover)) choose_next(e, c);
    return;
  }
  collision2(e, c, kWargWalk);
  if (e.vx) {
    e.vx += e.flip ? FX(0.125) : -FX(0.125);
    const int gap = e.flip ? -4 : 4;
    for (const int foot : {e.flip ? -0x20 : -2, e.flip ? 2 : 0x20})
      spawn_explosion_variants(c, e, 1, 1, foot, 0x26, (c.rnd() & 3) + 1, gap);
  }
  if (!animate(e, kWargHurt)) set_sub(e, 2);
}

// Beaten: it stops where it stands (turned the right way if caught mid-turn).
void start_dying(Enemy& e, EnemyContext& c) {
  if (e.frame >= 0x2B && e.frame <= 0x30) e.flip = !e.flip;
  e.vx = e.vy = 0;
  e.death_x = px(e);
  e.death_y = py(e);
  c.sfx(sfx::STUTTER_EXPLODE_A);
  set_step(e, DYING);
  e.timer = 0;
}

// Dying: a translucent puff every other frame somewhere over its body, and
// once it lies on the floor it fades out, howling halfway.
void die(Enemy& e, EnemyContext& c) {
  if (++e.timer & 1) {
    Enemy puff = child(e, EnemyKind::PuffTrans);
    puff.params = ((ZCENTER - (c.rnd() & 7) - 8) << 8) + 1;
    puff.x = fx_from_int(e.death_x + ((c.rnd() & 0xF) - (e.flip ? 8 : 7)) * 8);
    puff.y = fx_from_int(e.death_y + ((c.rnd() & 7) - 2) * 8);
    puff.flags = eflag::KEEP_ALIVE;
    spawn(c, puff);
  }
  if (e.step_s == 0) {
    if (collision3(e, c, kWargFloor) & 1) {
      e.opacity = 0x80;
      set_sub(e, 1);
    }
    return;
  }
  // It darkens until it is a black shape; the shape then thins to nothing
  // over as many frames again (step_s 2, drawn by render_enemy_lights.cpp).
  animate(e, kWargDie);
  e.opacity -= 2;
  if (e.step_s == 1 && e.opacity == 0x40) c.sfx(sfx::WARG_DEATH_HOWL);
  if (e.opacity > 0) return;
  if (e.step_s == 2) {
    e.gone = true;
    return;
  }
  e.opacity = 0x80;
  e.step_s = 2;
}

// The hit box and jaws follow the picture shown.
void fit_boxes(Enemy& e) {
  const int i = e.frame ? warg_box_index(e.frame) : -1;
  if (i < 0) return;
  const auto& box = kWargBoxes[size_t(i)];
  e.off_back = box[0];
  e.off_y = box[1];
  e.half_w = box[2];
  e.half_h = box[3];
}

}  // namespace warg

void update_warg(Enemy& e, EnemyContext& c) {
  using namespace warg;
  if (e.defeated) {
    if (e.step != DYING) start_dying(e, c);
  } else if (e.hit_flags & 0xF) {
    if (e.attack_timer >= 0x10) e.attack_timer /= 2;  // hits make it attack sooner
    if (e.step == SLEEP || e.step == PACE || e.step == WATCH) set_step(e, HURT);
  }
  switch (e.step) {
    case START:  // placed 0x20 px further from Alucard than its spot, facing him
      e.anim_set = OVL | 6;
      e.frame = 7;
      e.palette = 0x2D0;
      e.z = ZCENTER - 0xC;
      e.flip = !(side(e, c) & 1);
      set_px(e, px(e) + (e.flip ? -0x20 : 0x20));
      e.attack_timer = 0x40;
      e.step = FALL_IN;
      break;
    case FALL_IN:  // until it stands on the floor, which becomes its post
      animate(e, kWargIdle);
      if (collision3(e, c, kWargFloor) & 1) {
        set_step(e, SLEEP);
        e.anchor = px(e);
      }
      break;
    case SLEEP:  // until Alucard is within 0x80 px or it is hit
      animate(e, kWargIdle);
      if (dist_x(e, c) < 0x80 || e.hit_flags) set_step(e, WATCH);
      break;
    case PACE: pace(e, c); break;
    case TURN:
      wind_down(e, c);
      if (!animate(e, kWargTurn)) {
        e.flip = !e.flip;
        e.frame = 0xE;
        choose_next(e, c);
      }
      break;
    case ATTACK: attack(e, c); break;
    case WATCH:
      ++e.timer;
      wind_down(e, c);
      animate(e, kWargWatch);
      reacts(e, c);
      break;
    case FALL_DOWN:
      if (!animate(e, kWargDie)) choose_next(e, c);
      break;
    case HURT: hurt(e, c); break;
    case DYING: die(e, c); break;
  }
  fit_boxes(e);
}

// ---------------------------------------------------------------------------
// Mermen (decomp: src/st/e_merman.h, e_merman2.h).

// CheckMermanEnteringWater: true when not over a floor at posY + y_off; on
// touching water (first time) a splash.
bool merman_entering_water(Enemy& e, EnemyContext& c, int y_off) {
  const Collider k = col(c, px(e), py(e) + y_off);
  const bool res = !(k.effects & fx_bits::SOLID);
  if ((k.effects & fx_bits::WATER) && !e.underwater) {
    Enemy s = child(e, EnemyKind::WaterSplash);
    s.y += fx_from_int(y_off);
    s.z = e.z;
    spawn(c, s);
    c.sfx(sfx::WATER_SPLASH_JUMP);
    e.underwater = true;
  }
  return res;
}

constexpr fx kSwimV[4][2] = {{FX(0.5), FX(-0.5)}, {FX(-0.5), FX(-0.5)}, {FX(0.5), FX(0.5)}, {FX(-0.5), FX(0.5)}};
constexpr int kWalkTimes[] = {0x40, 0x30, 0x50, 0x40};

const GameTable<int16_t> kMer1Floor("enemy.mer1_floor", 8);
const GameTable<int16_t> kMer1Lunge("enemy.mer1_lunge", 8);
const GameTable<int16_t> kMer1Dying("enemy.mer1_dying", 8);
const int16_t kMer1Walk[] = {0, 21, 8, 0};
const GameTable<uint8_t> kMer1WalkAnim("enemy.mer1_walk_anim", 9);
const GameTable<uint8_t> kMer1Spit("enemy.mer1_spit", 14);
const GameTable<uint8_t> kMer1Leap("enemy.mer1_leap", 17);
const GameTable<uint8_t> kMer1Swim("enemy.mer1_swim", 9);
const GameTable<uint8_t> kMer1Land("enemy.mer1_land", 14);
const GameTable<uint8_t> kMer1Spin("enemy.mer1_spin", 17);
const GameTable<uint8_t> kMer1Ball("enemy.mer1_ball", 17);
const GameTable<uint8_t> kMer1Bubble("enemy.mer1_bubble", 8);
constexpr fx kMer1BubbleVx[] = {0, FX(-5.0 / 8), FX(-1.25), FX(-5.0 / 8), 0, FX(5.0 / 8), FX(1.25), FX(5.0 / 8), 0};

// UnkCollisionFunc5 as the lunge uses it: falls with the sensors' floor
// check, without the slope cases.
void lunge_collision(Enemy& e, EnemyContext& c) { collision3(e, c, kMer1Lunge); }

void update_merman(Enemy& e, EnemyContext& c) {
  enum { INIT, SWIM_UP, SWIM = 3, JUMP, WALK, SPIT, LUNGE, FALLING, DYING };
  if (e.underwater) e.palette = e.pal2;
  if (e.ignore_col && e.step < FALLING) set_step(e, FALLING);
  if (e.defeated && e.step < DYING) {
    c.sfx_at(sfx::MERMAN_DEATH, px(e) - c.cam_x, py(e) - c.cam_y);  // PlaySfxPositional
    e.hitbox_state = 0;
    if (e.step == LUNGE) {
      Enemy x = child(e, EnemyKind::Explosion);
      x.params = 2;
      spawn(c, x);
      e.gone = true;
      return;
    }
    set_step(e, DYING);
  }
  switch (e.step) {
    case INIT:
      e.anim_set = OVL | 4;
      e.frame = 1;
      e.pal2 = 0x2B9;
      e.z = 0xA9;
      e.vy = FX(-1);
      e.palette = e.pal2;
      e.half_w = 5;
      e.half_h = 17;
      e.underwater = true;
      e.step = SWIM_UP;
      break;
    case SWIM_UP:
      if (!e.step_s) { e.half_w = 18; e.half_h = 4; ++e.step_s; }
      animate(e, kMer1Swim);
      move(e);
      if (!(col(c, px(e), py(e) - 24).effects & fx_bits::WATER)) set_step(e, SWIM);
      break;
    case SWIM: {
      if (!e.step_s) {
        e.half_w = 5;
        e.half_h = 17;
        const int r = c.rnd() & 3;
        e.vx = kSwimV[r][0];
        e.vy = kSwimV[r][1];
        ++e.step_s;
      }
      if (!animate(e, kMer1Swim)) face_player(e, c);
      move(e);
      if (!(col(c, px(e), py(e) - 24).effects & fx_bits::WATER)) e.vy = FX(0.5);
      if (py(e) - 24 > c.water_bottom) set_py(e, c.water_bottom - 24);
      if (e.timer2++ > 32) {
        e.timer2 = 0;
        e.step_s = 0;
        if (dist_x(e, c) >= 48 && !(c.rnd() & 1)) set_step(e, JUMP);
      }
      break;
    }
    case JUMP:
      switch (e.step_s) {
        case 0:
          e.vx = 0;
          e.vy = FX(-8.5);
          ++e.step_s;
          break;
        case 1:
          move(e);
          if (py(e) - 20 < c.water_top) {
            c.sfx(sfx::WATER_SPLASH_JUMP);
            Enemy s = child(e, EnemyKind::WaterSplash);
            s.y -= fx_from_int(20);
            s.z = e.z;
            spawn(c, s);
            e.underwater = false;
            ++e.step_s;
          }
          break;
        case 2:
          animate(e, kMer1Leap);
          if (!e.underwater) {
            if (collision3(e, c, kMer1Floor) & 1) { e.pose_timer = e.pose = 0; ++e.step_s; }
          } else {
            e.flags |= eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
            move(e);
            e.vy += FX(0.25);
          }
          ++e.timer;
          if (e.vy < 0) {
            if (e.pal2 > 0x2B2 && !(e.timer % 4)) --e.pal2;
            e.palette = e.pal2;
            Enemy b = child(e, EnemyKind::JumpBubble);
            b.anim_set = OVL | 4;
            b.palette = 0x2B2;
            b.z = e.z + 4;
            set_px(b, px(e) + (c.rnd() & 3) * 4 - 6);
            b.vx = kMer1BubbleVx[(e.pose - 1 + 9) % 9];
            spawn(c, b);
          } else {
            e.palette = 0x2B2;
            if (e.vy > 0) merman_entering_water(e, c, 0x15);
          }
          break;
        case 3:
          if (animate(e, kMer1Land)) break;
          set_step(e, WALK);
          break;
      }
      break;
    case WALK:
      if (e.step_s == 0) {
        face_player(e, c);
        e.vx = e.flip ? FX(0.375) : FX(-0.375);
        e.timer2 = kWalkTimes[c.rnd() & 3];
        ++e.step_s;
      } else {
        animate(e, kMer1WalkAnim);
        const int r = collision2(e, c, kMer1Walk);
        if (r == 0xFF) e.flip = !e.flip;
        e.vx = e.flip ? FX(0.375) : FX(-0.375);
        if (r & 0x80) e.x += e.vx;
        if (!--e.timer2) {
          if (c.rnd() & 1) set_step(e, SPIT);
          else set_step(e, LUNGE);
        }
        if (merman_entering_water(e, c, 0x15)) e.ignore_col = true;
      }
      break;
    case SPIT:
      if (e.step_s == 0) {
        face_player(e, c);
        ++e.step_s;
      } else {
        if (!animate(e, kMer1Spit)) set_step(e, WALK);
        if (e.pose == 4 && !e.pose_timer) {
          c.sfx_at(sfx::FIREBALL_SHOT_C, px(e) - c.cam_x, py(e) - c.cam_y);  // PlaySfxPositional
          Enemy f = child(e, EnemyKind::Fireball);
          set_px(f, px(e) + (e.flip ? 12 : -12));
          set_py(f, py(e) - 10);
          f.contact_damage = e.bite_damage;
          f.element = e.cycle;
          f.half_w = e.sub ? e.sub >> 8 : 6;
          f.half_h = e.sub ? e.sub & 0xFF : 3;
          f.hitbox_state = 3;
          f.max_hp = f.hp = 1;
          f.flags = eflag::DESTROY_OFF;
          spawn(c, f);
        }
      }
      break;
    case LUNGE:
      switch (e.step_s) {
        case 0:
          if (!animate(e, kMer1Land)) ++e.step_s;
          break;
        case 1:
          e.vx = e.flip ? FX(2.5) : FX(-2.5);
          e.vy = FX(-2);
          e.timer2 = 64;
          e.frame = 12;
          e.half_w = 18;
          e.half_h = 4;
          ++e.step_s;
          break;
        case 2: {
          const int x = px(e) + (e.flip ? 24 : -24);
          if (col(c, x, py(e) + 8).effects & fx_bits::SOLID) e.vx = 0;
          lunge_collision(e, c);
          if (e.flip) e.vx -= FX(0.03125); else e.vx += FX(0.03125);
          if (!--e.timer2) {
            e.vx = 0;
            e.vy = FX(2);
            set_py(e, py(e) - 9);
            collision3(e, c, kMer1Floor);
            e.pose = 2;
            e.pose_timer = 0;
            e.half_w = 5;
            e.half_h = 17;
            ++e.step_s;
          }
          merman_entering_water(e, c, 11);
          if (e.underwater) e.ignore_col = true;
          break;
        }
        case 3:
          collision3(e, c, kMer1Floor);
          if (!animate(e, kMer1Land)) { e.vy = 0; set_step(e, WALK); }
          merman_entering_water(e, c, 11);
          if (e.underwater) e.ignore_col = true;
          break;
      }
      break;
    case FALLING:
      if (!e.step_s) { e.flags |= eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF; ++e.step_s; }
      move(e);
      e.vy += FX(0.25);
      if (!merman_entering_water(e, c, 21) && !e.underwater) { e.ignore_col = false; set_step(e, WALK); }
      break;
    case DYING:
      switch (e.step_s) {
        case 0:
          e.pal2 = 0x2BC;
          e.vy = 0;
          ++e.step_s;
          [[fallthrough]];
        case 1:
          if (collision3(e, c, kMer1Dying) & 1) {
            e.vx = (side(e, c) & 1) ? FX(0.5) : FX(-0.5);
            ++e.step_s;
          }
          [[fallthrough]];
        case 2:
          animate(e, kMer1Spin);
          move(e);
          e.palette = e.pal2;
          if (!(c.timer % 8)) {
            ++e.pal2;
            if (e.pal2 == 0x2C0) {
              c.sfx_at(sfx::FM_EXPLODE_B, px(e) - c.cam_x, py(e) - c.cam_y);  // PlaySfxPositional
              Enemy b = child(e, EnemyKind::MermanBurst);
              b.params = 2;
              spawn(c, b);
            }
          }
          if (e.pal2 > 0x2C4) e.gone = true;
          break;
      }
      break;
  }
}

void update_fireball(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.anim_set = OVL | 4;
    e.palette = 0x2B2;
    e.frame = 0;
    e.vx = e.flip ? FX(1.5) : FX(-1.5);
    e.scale_x = e.scale_y = 0x80;
    Enemy p = child(e, EnemyKind::GreyPuff);
    p.params = 4;
    p.cycle = 1;  // its own scale
    p.scale_x = p.scale_y = 192;
    p.z = e.z + 8;
    spawn(c, p);
    e.step = 1;
    return;
  }
  animate(e, kMer1Ball);
  move(e);
  if (e.scale_x < 0x100) { e.scale_x += 8; e.scale_y = e.scale_x; }
  if (e.defeated) {
    Enemy x = child(e, EnemyKind::Explosion);
    spawn(c, x);
    e.gone = true;
  }
}

const GameTable<uint8_t> kMer2Walk("enemy.mer2_walk", 9);
const GameTable<uint8_t> kMer2Spit("enemy.mer2_spit", 22);
const GameTable<uint8_t> kMer2Stand("enemy.mer2_stand", 8);
const uint8_t kMer2Swim[] = {11, 15, 11, 16, 0};
const GameTable<uint8_t> kMer2Blast("enemy.mer2_blast", 9);
const GameTable<uint8_t> kMer2Flame("enemy.mer2_flame", 8);
const GameTable<uint8_t> kMer2Bubble("enemy.mer2_bubble", 8);
const GameTable<int16_t> kMer2Floor("enemy.mer2_floor", 8);
const GameTable<int16_t> kMer2Dying("enemy.mer2_dying", 8);
const int16_t kMer2WalkSensors[] = {0, 27, 8, 0};

void update_merman2(Enemy& e, EnemyContext& c) {
  enum { INIT, SWIM_UP, SWIM = 3, JUMP, WALK, SPIT, FALLING, DYING };
  if (e.ignore_col && e.step < FALLING) set_step(e, FALLING);
  if (e.defeated && e.step < DYING) {
    c.sfx_at(sfx::MERMAN_DEATH, px(e) - c.cam_x, py(e) - c.cam_y);  // PlaySfxPositional
    e.rotate = 0;
    e.hitbox_state = 0;
    set_step(e, DYING);
  }
  auto stop_spin = [&]() { e.rotate = 0; };
  switch (e.step) {
    case INIT:
      e.anim_set = OVL | 3;
      e.frame = 1;
      e.palette = 0x28C + (e.params ? 1 : 0);
      e.off_y = 8;
      e.z = 0xA9;
      e.vy = FX(-1);
      e.underwater = true;
      e.step = SWIM_UP;
      break;
    case SWIM_UP:
      animate(e, kMer2Swim);
      move(e);
      if (!(col(c, px(e), py(e) - 24).effects & fx_bits::WATER)) set_step(e, SWIM);
      break;
    case SWIM: {
      if (!e.step_s) {
        const int r = c.rnd() & 3;
        e.vx = kSwimV[r][0];
        e.vy = kSwimV[r][1];
        ++e.step_s;
      }
      if (!animate(e, kMer2Swim)) face_player(e, c);
      move(e);
      if (!(col(c, px(e), py(e) - 24).effects & fx_bits::WATER)) e.vy = FX(0.5);
      if (py(e) - 24 > c.water_bottom) set_py(e, c.water_bottom - 24);
      if (e.timer++ > 32) {
        e.timer = 0;
        e.step_s = 0;
        if (dist_x(e, c) >= 48 && !(c.rnd() & 1)) set_step(e, JUMP);
      }
      break;
    }
    case JUMP:
      switch (e.step_s) {
        case 0:
          // Until it starts to fall it is drawn tinted blue, staying where the
          // leap began (path) while under water (render_enemy_lights.cpp).
          e.path = {px(e), py(e)};
          e.vx = 0;
          e.vy = FX(-8.5);
          e.frame = 17;
          ++e.step_s;
          break;
        case 1:
          move(e);
          if (py(e) - 24 < c.water_top) {
            c.sfx(sfx::WATER_SPLASH_JUMP);
            Enemy s = child(e, EnemyKind::WaterSplash);
            s.y -= fx_from_int(24);
            s.z = e.z;
            spawn(c, s);
            e.underwater = false;
            e.rotate = 0;
            ++e.step_s;
          }
          break;
        case 2:
          if (e.vy > -0xC000) {
            e.frame = 18;
            e.rotate -= 0x80;  // ROT(11.25)
            e.half_h = 8;
          }
          if (e.vy < 0) {
            Enemy b = child(e, EnemyKind::JumpBubble);
            b.anim_set = OVL | 3;
            b.palette = 0x28C;
            b.z = e.z + 1;
            b.sub = 1;
            set_px(b, px(e) + (c.rnd() & 3) * 4 - 6);
            spawn(c, b);
          }
          if (e.vy > 0) merman_entering_water(e, c, 0x1B);
          if (!e.underwater) {
            if (collision3(e, c, kMer2Floor) & 1) {
              stop_spin();
              e.half_h = 21;
              set_step(e, WALK);
            }
          } else {
            e.flags |= eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
            move(e);
            e.vy += FX(0.25);
          }
          break;
      }
      break;
    case WALK:
      switch (e.step_s) {
        case 0:
          if (!animate(e, kMer2Stand)) { e.pose = e.pose_timer = 0; ++e.step_s; }
          break;
        case 1:
          face_player(e, c);
          e.timer = kWalkTimes[c.rnd() & 3];
          ++e.step_s;
          break;
        case 2: {
          animate(e, kMer2Walk);
          const int r = collision2(e, c, kMer2WalkSensors);
          if (r == 0xFF) e.flip = !e.flip;
          e.vx = e.flip ? FX(0.375) : FX(-0.375);
          if (r & 0x80) e.x += e.vx;
          if (e.params & 1) e.vx *= 2;
          if (!(e.params & 1)) {
            const int sx = px(e) - c.cam_x;
            if (sx & 0xFF00) break;  // only decides while on screen
            if (!--e.timer) {
              if (c.rnd() & 1) set_step(e, SPIT);
              else --e.step_s;
            }
          }
          if (merman_entering_water(e, c, 0x1B)) e.ignore_col = true;
          break;
        }
      }
      break;
    case SPIT:
      switch (e.step_s) {
        case 0:
          face_player(e, c);
          ++e.step_s;
          break;
        case 1:
          if (!animate(e, kMer2Spit)) {
            c.sfx_at(sfx::FIREBALL_SHOT_C, px(e) - c.cam_x, py(e) - c.cam_y);  // PlaySfxPositional
            Enemy w = child(e, EnemyKind::WaterBlast);
            set_py(w, py(e) - 12);
            w.contact_damage = e.bite_damage;
            w.element = e.cycle;
            w.half_w = e.sub ? e.sub >> 8 : 6;
            w.half_h = e.sub ? e.sub & 0xFF : 3;
            w.hitbox_state = 3;
            w.max_hp = w.hp = 1;
            w.flags = eflag::DESTROY_OFF;
            spawn(c, w);
            for (int i = 0; i < 3; ++i) {
              Enemy f = child(e, EnemyKind::FlameSpit);
              set_px(f, px(e) + (e.flip ? 8 + i * 8 : -(8 + i * 8)));
              set_py(f, py(e) - 12);
              f.params = i == 0;
              spawn(c, f);
            }
            e.rotate = 0;
            e.spin = 1;
            e.vx = e.flip ? FX(-6) : FX(6);
            e.vy = FX(-0.0625);
            set_py(e, py(e) - 1);
            ++e.step_s;
          }
          break;
        case 2: {
          if (e.spin < 0x100 && (c.timer % 2)) e.spin *= 2;
          if (e.vx) { if (e.flip) e.vx += FX(0.1875); else e.vx -= FX(0.1875); }
          const int x = px(e) + (e.flip ? -20 : 20);
          if (col(c, x, py(e) + 8).effects & fx_bits::SOLID) e.vx = 0;
          e.rotate += e.spin;
          e.vy -= FX(0.125);
          if (collision3(e, c, kMer2Floor) & 1) {
            e.vx = e.flip ? FX(-2.5) : FX(2.5);
            e.spin = 4;
            set_py(e, py(e) + 10);
            ++e.step_s;
          }
          merman_entering_water(e, c, 0x1B);
          if (e.underwater) e.ignore_col = true;
          break;
        }
        case 3: {
          const int x = px(e) + (e.flip ? -20 : 20);
          if (col(c, x, py(e) + 8).effects & fx_bits::SOLID) e.vx = 0;
          move(e);
          e.rotate += 0xC0;  // ROT(16.875)
          if (e.rotate > 0x1000) {
            set_py(e, py(e) - 10);
            stop_spin();
            set_step(e, WALK);
          }
          if (merman_entering_water(e, c, 0x1B)) e.ignore_col = true;
          break;
        }
      }
      break;
    case FALLING:
      if (!e.step_s) { e.flags |= eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF; ++e.step_s; }
      move(e);
      e.vy += FX(0.25);
      if (!merman_entering_water(e, c, 0x1B) && !e.underwater) { e.ignore_col = false; set_step(e, WALK); }
      break;
    case DYING:
      // The original draws the dying merman as a quad cut from its picture
      // in palettes 0x292-0x29F (one step every 10 frames), shedding a
      // melting piece each step; here its frame 14 in those palettes.
      switch (e.step_s) {
        case 0:
          e.flags |= eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
          e.frame = 14;
          e.vx = (side(e, c) & 1) ? FX(2) : FX(-2);
          e.vy = FX(-1);
          e.pal2 = 0x292 + (e.params & 1);
          e.palette = 0x8000 | e.pal2;
          ++e.step_s;
          break;
        case 1:
          collision3(e, c, kMer2Dying);
          e.vy -= FX(0.1875);
          if (!(c.timer % 10)) {
            e.pal2 += 2;
            if (e.pal2 > 0x29F) {
              e.frame = 0;
              ++e.step_s;
            } else {
              Enemy d = child(e, EnemyKind::DeadMerman);
              d.params = e.pal2;
              d.z = e.z;
              spawn(c, d);
            }
          }
          e.palette = 0x8000 | e.pal2;
          merman_entering_water(e, c, 0x1B);
          break;
        case 2:
          c.sfx_at(sfx::FM_EXPLODE_B, px(e) - c.cam_x, py(e) - c.cam_y);  // PlaySfxPositional
          create_explosion_puff(c, e);
          e.gone = true;
          break;
      }
      break;
  }
}

void update_water_blast(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.anim_set = OVL | 3;
    e.palette = 0x28C;
    e.frame = 0;
    e.vx = e.flip ? FX(2) : FX(-2);
    e.step = 1;
    return;
  }
  animate(e, kMer2Blast);
  move(e);
  if (e.defeated) {
    spawn(c, child(e, EnemyKind::Explosion));
    e.gone = true;
  }
}

void update_flame_spit(Enemy& e) {
  // (The first flame's light is drawn from its start: path, room px.)
  if (e.step == 0 && e.params) e.path = {px(e), py(e)};
  if (e.step == 0) {
    e.anim_set = OVL | 3;
    e.palette = 0x28C;
    e.z += 4;
    e.frame = 0;
    e.step = 1;
  }
  if (!(++e.timer % 4)) set_py(e, py(e) + 1);
  if (!animate(e, kMer2Flame)) e.gone = true;
}

void update_jump_bubble(Enemy& e) {
  if (e.step == 0) { e.frame = 0; e.step = 1; e.flags = eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF; }
  move(e);
  e.vy += e.sub ? FX(0.15625) : FX(5.0 / 32);
  if (!animate(e, e.sub ? kMer2Bubble : kMer1Bubble)) e.gone = true;
}

// EntityMermanWaterSplash: four drops thrown up (here SplashDrop entities)
// and seven columns of spray.
const GameTable<std::array<fx, 2>> kSplashDropV("enemy.splash_drop_v", 5);
const GameTable<int> kSplashDropX("enemy.splash_drop_x", 6);
constexpr int kHighSplashDelay[] = {1, 3, 6, 8, 11, 13, 16};
const GameTable<int> kHighSplashX("enemy.high_splash_x", 8);
const GameTable<fx> kHighSplashVx("enemy.high_splash_vx", 7);

void update_water_splash(Enemy& e, EnemyContext& c) {
  for (int i = 0; i < 4; ++i) {
    Enemy d = child(e, EnemyKind::SplashDrop);
    set_px(d, px(e) + kSplashDropX[i]);
    set_py(d, py(e) - 12);
    d.vx = kSplashDropV[i][0];
    d.vy = kSplashDropV[i][1];
    d.sub = i % 2;   // drops that veer out once they start falling
    d.z = e.z + 2;
    spawn(c, d);
  }
  for (int i = 0; i < 7; ++i) {
    Enemy h = child(e, EnemyKind::HighSplash);
    h.params = kHighSplashDelay[i];
    set_px(h, px(e) + kHighSplashX[i]);
    h.vx = kHighSplashVx[i];
    h.z = e.z + 1;
    spawn(c, h);
  }
  e.gone = true;
}

void update_splash_drop(Enemy& e) {
  // Each drop: 2x2, blue (64, 64, 160), see-through; it falls under 1/8
  // gravity, veering 1/4 px a frame outward once it starts to fall.
  e.x += e.vx;
  e.y += e.vy;
  e.vy += 0x2000;
  if (e.vy > 0 && e.sub && !e.backward) {
    e.vx += px(e) > e.anchor ? 0x4000 : -0x4000;
    e.backward = true;
  }
  if (e.step == 0) { e.anchor = px(e); e.step = 1; }
  if (++e.timer > 120) e.gone = true;
}

const GameTable<uint8_t> kHighSplash("enemy.high_splash", 14);
void update_high_splash(Enemy& e) {
  switch (e.step) {
    case 0:
      e.anim_set = 2;
      e.vy = FX(-5);
      e.palette = 0x8000 | 0x18;
      e.blend = blend_mode::ADD;
      e.opacity = 0xA0;
      e.scale_x = 0x100;
      e.scale_y = 0x1A0;
      e.timer = e.params;
      e.timer2 = 0x11;
      e.step = 1;
      e.flags = eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF;
      break;
    case 1:
      --e.timer2;
      if (!--e.timer) e.step = 2;
      break;
    case 2:
      animate(e, kHighSplash);
      move(e);
      e.vy += FX(0.25);
      e.scale_x += 6;
      e.scale_y -= 4;
      if (!--e.timer2) { e.vy = 0; e.step = 3; }
      break;
    case 3:
      if (!animate(e, kHighSplash)) {
        move(e);
        e.vy += FX(0.25);
        e.scale_x += 6;
        e.scale_y -= 4;
      }
      if (++e.cycle > 120) e.gone = true;
      break;
  }
}

// The merman's bursts: the explosion variants' pictures and lives, in the
// merman's palette, at the plain explosions' speeds.
void update_merman_burst(Enemy& e) {
  const int size = e.params & 3;
  if (e.step != 0) return drift_and_flip(e, e.vy, kVariantLife[size]);
  e.step = 1;
  e.anim_set = 2;
  e.palette = 0x8000 | 0x2BB;
  e.frame = kVariantStart[size];
  e.vy = kExplosionVy[size];
}

void update_dead_merman(Enemy& e) {
  if (e.step == 0) {
    e.anim_set = OVL | 3;
    e.palette = e.params + 0xE;
    e.frame = 13;
    e.timer = 0x20;
    e.vy = FX(0.0625);
    e.opacity = 0x80;
    e.step = 1;
    return;
  }
  move(e);
  e.vy += FX(0.0625);
  e.opacity -= 2;
  if (!--e.timer) e.gone = true;
}

// ---------------------------------------------------------------------------
// Dropped prizes and items (decomp: src/st/e_collect.h).

// The prize's animation by item (g_SubweaponAnimPrizeDrop): frames of DRA
// set 3.
const uint8_t kPrize0[] = {1, 0x0E, 0, 0};
const GameTable<uint8_t> kPrize1("enemy.prize1", 44);
const GameTable<uint8_t> kPrize2("enemy.prize2", 16);
const uint8_t kPrize3[] = {1, 0x1A, 0, 0};
const uint8_t kPrize4[] = {1, 0x1B, 0, 0};
const uint8_t kPrize5[] = {1, 0x1C, 0, 0};
const uint8_t kPrize6[] = {1, 0x1D, 0, 0};
const uint8_t kPrize7[] = {1, 0x1E, 0, 0};
const uint8_t kPrize8[] = {1, 0x1F, 0, 0};
const uint8_t kPrize9[] = {1, 0x20, 0, 0};
const uint8_t kPrize10[] = {1, 0x21, 0, 0};
const GameTable<uint8_t> kPrize11("enemy.prize11", 18);
const GameTable<uint8_t> kPrize12("enemy.prize12", 14);
const uint8_t kPrize13[] = {1, 0x13, 0, 0};
const GameTable<uint8_t> kPrize14("enemy.prize14", 18);
const GameTable<uint8_t> kPrize15("enemy.prize15", 18);
const GameTable<uint8_t> kPrize16("enemy.prize16", 18);
const GameTable<uint8_t> kPrize17("enemy.prize17", 18);
const GameTable<uint8_t> kPrize18("enemy.prize18", 18);
const GameTable<uint8_t> kPrize19("enemy.prize19", 18);
const GameTable<uint8_t> kPrize20("enemy.prize20", 18);
const GameTable<uint8_t> kPrize21("enemy.prize21", 18);
const GameTable<uint8_t> kPrize22("enemy.prize22", 18);
const uint8_t kPrize23[] = {1, 0x8F, 0, 0};
const uint8_t* const kPrizeAnims[24] = {kPrize0,  kPrize1,  kPrize2,  kPrize3,  kPrize4,  kPrize5,
                                        kPrize6,  kPrize7,  kPrize8,  kPrize9,  kPrize10, kPrize11,
                                        kPrize12, kPrize13, kPrize14, kPrize15, kPrize16, kPrize17,
                                        kPrize18, kPrize19, kPrize20, kPrize21, kPrize22, kPrize23};
const int16_t kPrizeSensors[] = {-6, 4, 0, -8};

// PrizeDropFall: the small heart's swaying descent.
void prize_fall(Enemy& e) {
  if (e.vy >= 0) {
    e.ax += e.ay;  // fallSpeed += gravity
    e.vx = e.ax;
    if (e.vx == FX(1) || e.vx == FX(-1)) e.ay = -e.ay;
  }
  if (e.vy < FX(0.25)) e.vy += FX(0.125);
}
void prize_fall2(Enemy& e, EnemyContext& c, bool heavy) {
  if (e.vx < 0 && (col(c, px(e), py(e) - 7).effects & NOTHROUGH)) e.vy = 0;
  const Collider k = col(c, px(e), py(e) + 7);
  if (heavy) {
    if (!(k.effects & NOTHROUGH)) { move(e); fall(e); return; }
    e.vx = e.vy = 0;
    if (k.effects & fx_bits::SINK) { e.y += FX(0.125); return; }
    set_py(e, py(e) + k.top);
    return;
  }
  if (!(k.effects & NOTHROUGH)) { move(e); prize_fall(e); }
}

constexpr int kExchangeOpens = 16;  // frames the exchange's light takes to open, and to close

void update_prize_drop(Enemy& e, EnemyContext& c) {
  int item = e.item & 0x7FFF;
  if (e.held) {  // floating in its cloche: bobbing, out of reach
    if (e.step == 0) {
      e.anim_set = 3;
      e.z = e.z ? e.z : ZCENTER - 0x14;
      e.half_w = 8;
      e.half_h = 12;
      e.flags = eflag::KEEP_ALIVE;
      e.step = 1;
    }
    e.hitbox_state = 0;
    animate(e, kPrizeAnims[item < 24 ? item : 0]);
    // A count of its own, not `rotate`: that would turn its picture, and leave
    // it lying at a slant once the glass is broken.
    e.vy = isin(e.cycle) * 2;
    e.cycle = (e.cycle + 0x20) & 0xFFF;
    move(e);
    return;
  }
  if (e.step) animate(e, kPrizeAnims[item < 24 ? item : 0]);
  e.palette = 0;
  if (e.immune_for[2] >= 0x18 && !(c.timer & 2) && e.item != 1) e.palette = 0x8000 | 0x15F;  // PAL_FILL_WHITE
  switch (e.step) {
    case 0:
      e.anim_set = 3;
      e.z = ZCENTER - 0x14;
      if (item > 23) item = e.item = 0;
      e.half_w = (!item || item == 2) ? 4 : 8;
      e.half_h = 12;
      e.hitbox_state = 1;
      e.flags = eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF;
      e.step = 1;
      break;
    case 1:
      if (col(c, px(e), py(e)).effects & (fx_bits::BLOCK | fx_bits::SINK)) { e.gone = true; break; }
      ++e.step;
      if (!item) { e.ax = FX(-1); e.ay = 0x800; }
      break;
    case 2: {
      if (e.vy < 0 && (col(c, px(e), py(e) - 7).effects & NOTHROUGH)) e.vy = 0;
      move(e);
      const Collider k = col(c, px(e), py(e) + 7);
      if (item) {
        if ((k.effects & NOTHROUGH) && e.vy > 0) {
          e.vx = e.vy = 0;
          set_py(e, py(e) + k.top);
          e.life = 0xF0;
          ++e.step;
        } else {
          fall(e);
        }
        field_collision(e, c, kPrizeSensors, 2);
      } else if (k.effects & NOTHROUGH) {
        set_py(e, py(e) + k.top);
        e.life = 0x60;
        ++e.step;
      } else {
        prize_fall(e);
      }
      break;
    }
    case 3:
      prize_fall2(e, c, item != 0);
      if (!(e.item & 0x8000) && !--e.life) {
        e.life = item ? 80 : 64;
        ++e.step;
      }
      break;
    case 4:
      prize_fall2(e, c, item != 0);
      if (--e.life) { if (e.life & 2) e.frame = 0; }
      else e.gone = true;
      break;
    case 7:
      // A sub-weapon thrown back out in exchange: unseen but for a point of
      // light until it lands, then the light opens over it and fades.
      if (e.step_s == 0) {
        move(e);
        const Collider k = col(c, px(e), py(e) + 7);
        if ((k.effects & NOTHROUGH) && e.vy > 0) {
          e.vx = e.vy = 0;
          set_py(e, py(e) + k.top);
          e.timer2 = 0;
          e.step_s = 1;
        } else {
          fall(e);
        }
        field_collision(e, c, kPrizeSensors, 2);
        e.frame = 0;
        if (e.timer2) --e.timer2;
        else e.alpha = 2;
        break;
      }
      prize_fall2(e, c, item != 0);
      ++e.timer2;
      if (e.timer2 <= kExchangeOpens) {
        e.frame = 0;
        e.alpha = e.timer2 * 2;
      } else {
        e.alpha = (kExchangeOpens * 2 - e.timer2) * 2;
        e.pal2 -= 8;
      }
      if (e.timer2 == kExchangeOpens * 2) {
        e.alpha = 0;
        e.life = 208;
        e.step = 3;
        e.step_s = 0;
      }
      break;
  }
}

void update_equip_drop(Enemy& e, EnemyContext& c) {
  switch (e.step) {
    case 0:
      e.half_w = 8;
      e.half_h = 12;
      e.hitbox_state = 1;
      e.z = ZCENTER - 0x14;
      e.timer = 0;
      e.flags = eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF;
      if (e.item & 0x8000) e.flags = eflag::KEEP_ALIVE;
      e.step = 1;
      break;
    case 1:
      if (col(c, px(e), py(e)).effects & (fx_bits::BLOCK | fx_bits::SINK)) { e.gone = true; break; }
      e.timer = 128;  // blinks bright for its first 128 frames
      ++e.step;
      break;
    case 2: {
      if (e.vy < 0 && (col(c, px(e), py(e) - 7).effects & NOTHROUGH)) e.vy = 0;
      move(e);
      const Collider k = col(c, px(e), py(e) + 7);
      if ((k.effects & NOTHROUGH) && e.vy > 0) {
        e.vx = e.vy = 0;
        set_py(e, py(e) + k.top);
        e.life = 240;
        ++e.step;
      } else {
        fall(e);
      }
      field_collision(e, c, kPrizeSensors, 2);
      break;
    }
    case 3:
      prize_fall2(e, c, true);
      if (!(e.item & 0x8000) && !--e.life) { e.life = 80; ++e.step; }
      break;
    case 4:
      prize_fall2(e, c, true);
      if (!--e.life) e.gone = true;
      break;
  }
  if (e.timer) --e.timer;
}

// The test walker.
bool solid_floor(const Room& room, int x, int y) {
  const uint32_t f = classify(room, x, y).effects;
  return (f & fx_bits::SOLID) || (f & fx_bits::FROM_ABOVE) || (f & fx_bits::FLOOR_SLOPE);
}
bool wall_at(const Room& room, int x, int y) { return classify(room, x, y).effects & fx_bits::SIDE; }

void update_test_enemy(Enemy& e, const Room& room) {
  if (e.stagger > 0) {
    --e.stagger;
    if (e.vx < 0) { e.vx += enemy_tuning::KNOCK_DECEL; if (e.vx > 0) e.vx = 0; }
    else { e.vx -= enemy_tuning::KNOCK_DECEL; if (e.vx < 0) e.vx = 0; }
  } else if (e.kind == EnemyKind::Walker && e.on_ground) {
    e.vx = e.flip ? enemy_tuning::WALK_SPEED : -enemy_tuning::WALK_SPEED;
    const int ahead = fx_floor(e.x) + (e.flip ? e.half_w : -e.half_w - 1);
    const int feet = fx_floor(e.y) + e.half_h;
    if (wall_at(room, ahead, feet - 4) || !solid_floor(room, ahead, feet + 1)) {
      e.flip = !e.flip;
      e.vx = -e.vx;
    }
  } else {
    e.vx = 0;
  }
  if (e.vx != 0) {
    const fx nx = e.x + e.vx;
    const int edge = fx_floor(nx) + (e.vx < 0 ? -e.half_w : e.half_w - 1);
    const int top = fx_floor(e.y) - e.half_h + 2, feet = fx_floor(e.y) + e.half_h - 3;
    if (wall_at(room, edge, top) || wall_at(room, edge, feet) || wall_at(room, edge, fx_floor(e.y))) e.vx = 0;
    else e.x = nx;
  }
  e.vy += enemy_tuning::GRAVITY;
  if (e.vy > enemy_tuning::MAX_FALL) e.vy = enemy_tuning::MAX_FALL;
  const fx ny = e.y + e.vy;
  const int feet = fx_floor(ny) + e.half_h;
  e.on_ground = false;
  if (e.vy >= 0 && solid_floor(room, fx_floor(e.x), feet)) {
    int top = feet;
    for (int i = 0; i < 16 && solid_floor(room, fx_floor(e.x), top - 1); ++i) --top;
    e.y = fx_from_int(top - e.half_h);
    e.vy = 0;
    e.on_ground = true;
  } else {
    e.y = ny;
  }
}

}  // namespace

// What must leave the view for an enemy to be let go: itself, but for an
// Ectoplasm on its circle the spot it keeps to, which is what brings it back.
// Going by the blob, one whose circle dips out of the window would be gone
// for as long as its spot stays inside.
std::array<int, 2> leaving_point(const Enemy& e) {
  const bool circles = e.kind == EnemyKind::Ectoplasm && e.step != ecto::SETUP && e.step != ecto::FALL &&
                       e.path.size() == ecto::SLOT_COUNT;
  if (circles) return {e.path[ecto::HOME_X], e.path[ecto::HOME_Y]};
  return {px(e), py(e)};
}

// ---------------------------------------------------------------------------

const GameTable<int> kGold("enemy.gold", 10);
int prize::gold(int item) {
  return item >= GOLD_1 && item <= GOLD_10 ? kGold[item - GOLD_1] : 0;
}

Rect Enemy::bite_box() const {
  if (kind == EnemyKind::Doppelganger || kind == EnemyKind::FleaArmor || kind == EnemyKind::Dhuron ||
      kind == EnemyKind::LesserDemon || kind == EnemyKind::Mudman)
    return defeated ? Rect{} : reach;
  if (kind != EnemyKind::Warg || defeated || !frame) return Rect{};
  const int i = warg_box_index(frame);
  if (i < 0 || kWargBoxes[i][6] <= 0 || kWargBoxes[i][7] <= 0) return Rect{};
  const int cx = fx_floor(x) + (flip ? -kWargBoxes[i][4] : kWargBoxes[i][4]);
  const int cy = fx_floor(y) + kWargBoxes[i][5];
  return Rect{cx - kWargBoxes[i][6], cy - kWargBoxes[i][7], kWargBoxes[i][6] * 2, kWargBoxes[i][7] * 2};
}

void Enemy::take_hit(bool from_right, int damage) {
  ++hits;
  if (max_hp > 0) {
    hp -= damage;
    if (hp <= 0) { hp = 0; defeated = true; }
  }
  if (kind == EnemyKind::Walker && !defeated) {
    stagger = enemy_tuning::STAGGER_FRAMES;
    vx = from_right ? -enemy_tuning::KNOCKBACK : enemy_tuning::KNOCKBACK;
  }
}

// ---------------------------------------------------------------------------
// The Sluice Wraith (the Northern Channel's own; docs/NORTHERN_CHANNEL.md):
// a drowned gatekeeper of water and chains. It floats, passing through walls
// and floors, bobbing gently. Once Alucard is within about a screen it
// drifts toward a point beside him, out at its hook's range, at a third of
// his walking pace. Every three seconds or so, with him in reach, it stops,
// rattles its chain for half a second and throws its hook at where he is;
// it waits until the hook has reeled back. Struck, it is pushed back from
// him for a moment instead of flinching in place. Beaten, it bursts with a
// splash.

namespace {
// What the Northern Channel's enemies leave behind them, only to be seen: a
// picture that plays where it is (the wraith's collapse), or a piece that
// flies, falls and bounces on the floor before it blinks out. `params` says
// which; its pictures are its maker's own set.
namespace bits {
enum What { COLLAPSE, HOOK, LINK, RUBBLE, SCRAP };
constexpr int kCollapseFrame = 19, kCollapseLength = 8, kCollapseHold = 5;
constexpr int kLife = 70;

Enemy piece(const Enemy& from, int what, int dx, int dy, fx vx, fx vy) {
  static constexpr int kFirst[] = {kCollapseFrame, 17, 18, 41, 25};
  Enemy p = child(from, EnemyKind::ChannelBits);
  p.flags |= eflag::NOT_AN_ENEMY;
  p.params = what;
  p.def_name = from.def_name;
  p.palette = from.palette;
  p.x += fx_from_int(dx);
  p.y += fx_from_int(dy);
  p.vx = vx;
  p.vy = vy;
  p.frame = kFirst[what] + (what == RUBBLE || what == SCRAP ? (dx & 3) : 0);
  p.timer = what == COLLAPSE ? kCollapseLength * kCollapseHold : kLife;
  return p;
}
}  // namespace bits

void update_channel_bits(Enemy& e, EnemyContext& c) {
  using namespace bits;
  if (--e.timer <= 0) { e.gone = true; return; }
  if (e.params == COLLAPSE) {
    e.frame = kCollapseFrame + kCollapseLength - 1 - e.timer / kCollapseHold;
    return;
  }
  const bool in_water = col(c, px(e), py(e)).effects & fx_bits::WATER;
  move(e);
  e.vy = in_water ? std::min<fx>(e.vy + FX(0.0625), FX(1)) : std::min<fx>(e.vy + FX(0.25), FX(6));
  if (in_water) e.vx -= e.vx / 16;
  const Collider under = col(c, px(e), py(e) + 3);
  if (e.vy > 0 && (under.effects & fx_bits::SOLID)) {
    set_py(e, py(e) + under.top);
    if (e.vy > FX(1)) {  // bounces, lower each time
      if (e.params <= LINK && e.step < 1) c.sfx_at(sfx::MARIONETTE_RATTLE, px(e) - c.cam_x, py(e) - c.cam_y);
      e.vy = -e.vy / 3;
      e.vx = e.vx / 2;
      ++e.step;
    } else {
      e.vx = e.vy = 0;
    }
  }
}
}  // namespace

namespace wraith {
enum Step { SETUP, DRIFT, WIND_UP, THROWN };
constexpr int kSight = 256, kSightY = 160;   // px: it notices Alucard this close
constexpr int kKeep = 96;                    // px across it keeps from him
constexpr fx kSpeed = FX(0.5);               // a third of Alucard's walk
constexpr int kEvery = 180, kWindUp = 30;    // frames between throws, the wind-up
constexpr int kReach = 128;                  // px the hook flies
constexpr fx kHookOut = FX(4), kHookBack = FX(6);

fx toward(int from, int to, fx most) {
  const fx d = fx_from_int(to - from) / 24;  // eases in as it arrives
  return std::clamp(d, -most, most);
}

// Its pictures (a pack's set named after its definition; tools/nch_art.py):
// which frame each step shows. Only what is drawn.
enum Frames { DRIFT_F = 1, FLARE_F = 7, WIND_F = 9, THROW_F = 13, FLINCH_F = 15, HOOK_F = 17 };
void look(Enemy& e) {
  const int t = int(e.age);
  if (e.timer2 > 0) { e.frame = FLINCH_F + (t / 4) % 2; return; }
  switch (e.step) {
    case WIND_UP: e.frame = WIND_F + std::min(3, (kWindUp - e.timer) / 8); break;
    case THROWN:
      if (e.timer > kReach / 4 * 2 + 24 - 16) { e.frame = THROW_F + (t / 8) % 2; break; }
      [[fallthrough]];
    default:
      // Drifts, the hem rippling; every few seconds the glow flares.
      e.frame = (t + fx_floor(e.x) * 5) % 240 < 12 ? FLARE_F + (t / 6) % 2 : DRIFT_F + (t / 8) % 6;
      break;
  }
}
}  // namespace wraith

void update_sluice_wraith(Enemy& e, EnemyContext& c) {
  using namespace wraith;
  if (e.defeated) {
    // The water it is made of falls in on itself, and the chains drop.
    c.sfx_at(sfx::WATER_SPLASH_JUMP, px(e) - c.cam_x, py(e) - c.cam_y);
    c.sfx_at(sfx::MARIONETTE_RATTLE, px(e) - c.cam_x, py(e) - c.cam_y);
    spawn(c, bits::piece(e, bits::COLLAPSE, 0, 0, 0, 0));
    for (int k = 0; k < 7; ++k)
      spawn(c, bits::piece(e, k == 0 ? bits::HOOK : bits::LINK, (k * 5) % 17 - 8, k * 5 - 18,
                           FX(0.375) * (k % 5 - 2), -FX(0.5) * (k % 4)));
    e.gone = true;
    return;
  }
  // Pushed back from Alucard when struck.
  if (e.hit_flags & 0xF) e.timer2 = 12;
  const bool sees = dist_x(e, c) < kSight && dist_y(e, c) < kSightY;
  ++e.cycle;
  const fx bob = (e.cycle >> 4) & 1 ? FX(0.125) : -FX(0.125);
  switch (e.step) {
    case SETUP:
      e.attack_timer = kEvery / 2;
      e.ignore_col = true;
      set_step(e, DRIFT);
      [[fallthrough]];
    case DRIFT: {
      face_player(e, c);
      if (e.timer2 > 0) {
        --e.timer2;
        e.vx = px(e) > c.player_x ? FX(1) : -FX(1);
        e.vy = 0;
      } else if (sees) {
        const int goal_x = c.player_x + (px(e) > c.player_x ? kKeep : -kKeep);
        e.vx = toward(px(e), goal_x, kSpeed);
        e.vy = toward(py(e), c.player_y - 8, kSpeed);
      } else {
        e.vx = 0;
        e.vy = 0;
      }
      e.vy += bob;
      move(e);
      if (e.attack_timer > 0) --e.attack_timer;
      if (e.attack_timer == 0 && sees && dist_x(e, c) <= kReach && dist_y(e, c) < 64 && !c.player_dead) {
        c.sfx_at(sfx::MARIONETTE_RATTLE, px(e) - c.cam_x, py(e) - c.cam_y);
        e.timer = kWindUp;
        set_step(e, WIND_UP);
      }
      break;
    }
    case WIND_UP:
      face_player(e, c);
      if (--e.timer > 0) break;
      {
        Enemy hook = child(e, EnemyKind::WraithHook);
        set_py(hook, py(e) - 10);
        const int angle = iatan2(c.player_y - (py(e) - 10), c.player_x - px(e));
        hook.vx = fx(int64_t(kHookOut) * icos(angle) >> 12);
        hook.vy = fx(int64_t(kHookOut) * isin(angle) >> 12);
        hook.aux_x = e.x;
        hook.aux_y = hook.y;
        hook.contact_damage = e.bite_damage;
        hook.element = e.spin;
        hook.half_w = e.sub ? e.sub >> 8 : 5;
        hook.half_h = e.sub ? e.sub & 0xFF : 5;
        hook.hitbox_state = 3;
        hook.flags = eflag::NOT_AN_ENEMY;
        hook.tag = e.tag;
        hook.def_name = e.def_name;  // drawn from the wraith's pictures
        hook.palette = e.palette;
        hook.frame = HOOK_F;
        spawn(c, hook);
        c.sfx_at(sfx::THROW_WEAPON_SWISHES, px(e) - c.cam_x, py(e) - c.cam_y);
      }
      e.timer = kReach / 4 * 2 + 24;  // out and back, then a breath
      set_step(e, THROWN);
      break;
    case THROWN:
      if (--e.timer > 0) break;
      e.attack_timer = kEvery;
      set_step(e, DRIFT);
      break;
  }
  look(e);
}

// The hook: out in a straight line until it has flown its reach, caught
// Alucard (the game pulls him toward the wraith: Game::player_takes_hit's
// knockback reversed) or been struck; then it reels back to where it was
// thrown from and is gone. Its chain runs from there to it.
void update_wraith_hook(Enemy& e, EnemyContext&) {
  using namespace wraith;
  if (e.step == 0) {
    if (e.hit_flags) {  // caught him (0x80) or struck: reel in
      e.hitbox_state = 0;
      e.step = 1;
    } else {
      move(e);
      const int dx = fx_floor(e.x - e.aux_x), dy = fx_floor(e.y - e.aux_y);
      if (dx * dx + dy * dy >= kReach * kReach) e.step = 1;
      return;
    }
  }
  const int dx = fx_floor(e.aux_x - e.x), dy = fx_floor(e.aux_y - e.y);
  const int left = std::abs(dx) + std::abs(dy);
  if (left <= 6) { e.gone = true; return; }
  const int angle = iatan2(dy, dx);
  e.x += fx(int64_t(kHookBack) * icos(angle) >> 12);
  e.y += fx(int64_t(kHookBack) * isin(angle) >> 12);
}

namespace {

// ---------------------------------------------------------------------------
// Gargoyle Spout (the Northern Channel's; original, see
// docs/NORTHERN_CHANNEL.md). A stone head set in a ceiling or wall. Its
// spawn's params: bits 0-1 which way it spouts (0 down, 1 left, 2 right),
// the rest a delay in frames before its first jet, so a room's spouts can
// run out of step. It runs on a fixed beat: quiet, a thickening trickle as
// a warning, then the jet. It can't be beaten: every hit that does damage
// counts, it cracks at half and goes silent for good at kBreakAt.

namespace spout {
enum Step { SETUP, QUIET, WARN, JET, BROKEN };
enum Facing { DOWN = 0, LEFT = 1, RIGHT = 2 };
constexpr int kQuiet = 90, kWarn = 30, kJet = 90;  // frames: 2 s between jets (the last half a warning), 1.5 s on
constexpr int kBreakAt = 10, kCrackAt = 5;
constexpr int kLongest = 512;                       // px a jet can reach
constexpr int kHeartChance = 64;                    // out of 256: a heart when it breaks

// The jet's length from the mouth to the first wall, or floor or water, in its way.
int reach(const EnemyContext& c, int dir_x, int dir_y, int mouth_x, int mouth_y) {
  if (!c.room) return 0;
  int n = 0;
  while (n < kLongest && !(col(c, mouth_x + dir_x * n, mouth_y + dir_y * n).effects & (dir_y ? fx_bits::SOLID | fx_bits::WATER : fx_bits::SIDE)))
    n += 4;
  return n;
}

// Its pictures (a pack's set named after its definition; tools/nch_art.py):
// facing sideways from frame 1, down from 21; cracked 10 further on. Its
// jet draws from the waterfall's pictures. Only what is drawn.
enum Frames { QUIET_F = 1, WARN_F = 5, JET_F = 7, CRACKED = 10, BROKEN_F = 19, DOWN_SET = 20 };
void look(Enemy& e) {
  const int t = int(e.age);
  const int base = ((e.params & 3) == DOWN ? DOWN_SET : 0);
  const int cracked = e.aux_state >= kCrackAt ? CRACKED : 0;
  switch (e.step) {
    case QUIET: e.frame = base + cracked + QUIET_F + (t / 12) % 4; break;
    case WARN: e.frame = base + cracked + WARN_F + (t / 4) % 2; break;
    case JET: e.frame = base + cracked + JET_F + (t / 3) % 2; break;
    case BROKEN: e.frame = base + BROKEN_F; break;
    default: break;
  }
}
}  // namespace spout

void update_gargoyle_spout(Enemy& e, EnemyContext& c) {
  using namespace spout;
  const int facing = e.params & 3;
  const int dir_x = facing == LEFT ? -1 : facing == RIGHT ? 1 : 0, dir_y = facing == DOWN ? 1 : 0;
  // aux_state counts the hits that did damage.
  if (e.step != BROKEN && (e.hit_flags & 3)) {
    ++e.aux_state;
    c.sfx_at(e.aux_state >= kBreakAt ? sfx::WALL_DEBRIS_A : sfx::STONE_MOVE_A, px(e) - c.cam_x, py(e) - c.cam_y);
    if (e.aux_state >= kBreakAt) {
      // Silent for good: its jet stops and it can't be struck again.
      if (e.step == JET) c.sfx(Mixer::HUSH_OWN);
      if (c.everyone)
        for (Enemy& j : *c.everyone)
          if (j.kind == EnemyKind::SpoutJet && j.aux_x == e.x && j.aux_y == e.y) j.gone = true;
      e.hitbox_state = 0;
      Enemy puff = child(e, EnemyKind::Explosion);
      puff.params = 1;
      spawn(c, puff);
      for (int k = 0; k < 6; ++k)  // the face crumbles
        spawn(c, bits::piece(e, bits::RUBBLE, k * 3 - 8, k * 7 % 11 - 5,
                             FX(0.25) * (k - 3) + dir_x * FX(1), -FX(0.5) * (k % 3 + 1)));
      if (c.rnd() < kHeartChance) spawn(c, make_drop(prize::SMALL_HEART, px(e), py(e)));
      set_step(e, BROKEN);
      return;
    }
  }
  const int mouth_x = px(e) + dir_x * (e.half_w + 1), mouth_y = py(e) + dir_y * (e.half_h + 1);
  switch (e.step) {
    case SETUP:
      e.hitbox_state = 2;  // takes hits, no touch damage
      e.flip = facing == RIGHT;
      e.timer = kQuiet + (e.params >> 2);
      e.anchor = reach(c, dir_x, dir_y, mouth_x, mouth_y);
      set_step(e, QUIET);
      break;
    case QUIET:
      if (--e.timer <= kWarn) set_step(e, WARN);
      break;
    case WARN:
      if (--e.timer > 0) break;
      {
        // One box from the mouth along the jet, its width the def's shot size.
        const int len = std::max(e.anchor, 8);
        const int thick = e.sub ? (e.sub & 0xFF) : 6;
        Enemy jet = child(e, EnemyKind::SpoutJet);
        jet.flags = eflag::NOT_AN_ENEMY;
        jet.params = facing;
        jet.flip = facing == RIGHT;
        jet.x = fx_from_int(mouth_x + dir_x * len / 2);
        jet.y = fx_from_int(mouth_y + dir_y * len / 2);
        jet.half_w = dir_x ? len / 2 : thick;
        jet.half_h = dir_x ? thick : len / 2;
        jet.contact_damage = e.bite_damage;
        jet.element = e.spin;
        jet.hitbox_state = 1;
        jet.timer = kJet;
        jet.aux_x = e.x;  // whose jet it is
        jet.aux_y = e.y;
        jet.def_name = "nch_waterfall";  // drawn from the waterfall's pictures, when a pack has them
        jet.palette = 0x6008;            // in colours of its own
        spawn(c, jet);
        c.sfx_at(sfx::CHANNEL_JET, px(e) - c.cam_x, py(e) - c.cam_y);
      }
      e.timer = kJet;
      set_step(e, JET);
      break;
    case JET:
      if (--e.timer > 0) break;
      e.timer = kQuiet;
      set_step(e, QUIET);
      break;
    case BROKEN:
      break;
  }
  look(e);
}

// The jet lasts its time and is gone. The game pushes Alucard along it
// (Game's blow: the knockback goes the way the water runs).
void update_spout_jet(Enemy& e) {
  ++e.frame;  // its pictures' clock
  if (--e.timer <= 0) e.gone = true;
}

// ---------------------------------------------------------------------------
// Silt Leech (the Northern Channel's; original, see
// docs/NORTHERN_CHANNEL.md). Out of water it clings under a ledge or
// ceiling and lets go when Alucard passes beneath, then wriggles toward
// him on the ground for a while and burrows away. In water it swims in
// darts at him: a push, a glide that slows, a pause to turn, again.

namespace leech {
enum Step { SETUP, HANG, DROP, CRAWL, BURROW, SWIM };
constexpr int kUnder = 20;                 // px across: Alucard is beneath it
constexpr int kBelow = 176;                // px down it looks
constexpr int kCrawlFor = 200, kBurrow = 24;
constexpr fx kCrawl = FX(0.75);
constexpr int kDartEvery = 48;             // frames between darts
constexpr fx kDart = FX(2.5);
const int16_t kFloor[] = {0, 4, 0, 0, 0, 0, 0, 0};
const int16_t kWalk[] = {0, 4, 8, -8};  // the floor ahead probed 3 px down: ledges are thin

bool wet(const EnemyContext& c, int x, int y) { return col(c, x, y).effects & fx_bits::WATER; }

// Its pictures (a pack's set named after its definition; tools/nch_art.py
// draws them): which frames each step shows. Only what is drawn: nothing
// here changes how it moves or hits.
enum Frames { HANG_F = 1, MOUTH_F = 5, CURL_F = 7, CRAWL_F = 9, BURROW_F = 15, SWIM_F = 19, DART_F = 23 };
void look(Enemy& e) {
  const int t = int(e.age);
  switch (e.step) {
    case HANG:
      // Sways; every few seconds its mouth works for a moment.
      e.frame = (t + fx_floor(e.x) * 3) % 200 < 16 ? MOUTH_F + (t / 4) % 2 : HANG_F + (t / 10) % 4;
      break;
    case DROP: e.frame = CURL_F + (t / 6) % 2; break;
    case CRAWL: e.frame = CRAWL_F + (t / 6) % 6; break;
    case BURROW: e.frame = BURROW_F + std::min(3, (kBurrow - e.timer) / 6); break;
    case SWIM: e.frame = e.timer > kDartEvery - 10 ? DART_F + (t / 4) % 2 : SWIM_F + (t / 8) % 4; break;
    default: break;
  }
}
}  // namespace leech

void update_silt_leech(Enemy& e, EnemyContext& c) {
  using namespace leech;
  if (e.defeated) {
    for (int k = 0; k < 5; ++k)  // it bursts
      spawn(c, bits::piece(e, bits::SCRAP, k * 4 - 8, -(k % 2) * 3, FX(0.5) * (k - 2), -FX(1) - FX(0.5) * (k % 3)));
    pop(e, c, 1, sfx::EXPLODE_SMALL);
    return;
  }
  switch (e.step) {
    case SETUP:
      if (wet(c, px(e), py(e))) {
        e.timer = kDartEvery / 2;
        set_step(e, SWIM);
        break;
      }
      // Up against what is over it: the underside of the ledge.
      for (int up = 0; up < 16; ++up)
        if (col(c, px(e), py(e) - e.half_h - 1).effects & (fx_bits::SOLID | fx_bits::SIDE)) break;
        else set_py(e, py(e) - 1);
      set_step(e, HANG);
      break;
    case HANG: {
      const int below = c.player_y - py(e);
      if (dist_x(e, c) < kUnder && below > 0 && below < kBelow && !c.player_dead) {
        e.vx = 0;
        e.vy = 0;
        set_step(e, DROP);
      }
      break;
    }
    case DROP:
      if (collision3(e, c, kFloor) & 1) {
        face_player(e, c);
        e.timer = kCrawlFor;
        set_step(e, CRAWL);
      } else if (wet(c, px(e), py(e))) {  // into the water: it swims from here
        e.vy /= 2;
        e.timer = kDartEvery / 2;
        set_step(e, SWIM);
      }
      break;
    case CRAWL: {
      if (std::abs(c.player_x - px(e)) > 4) face_player(e, c);
      e.vx = e.flip ? kCrawl : -kCrawl;
      if (collision2(e, c, kWalk) == 0) {  // walked off: falls again
        e.vy = 0;
        set_step(e, DROP);
        break;
      }
      if (--e.timer <= 0) {
        e.hitbox_state = 0;
        e.timer = kBurrow;
        set_step(e, BURROW);
      }
      break;
    }
    case BURROW:
      // Sinks out of sight into the silt.
      if (e.half_h > 0 && (e.timer & 3) == 0) { --e.half_h; set_py(e, py(e) + 1); }
      if (--e.timer <= 0) e.gone = true;
      break;
    case SWIM: {
      if (--e.timer <= 0) {
        face_player(e, c);
        const int angle = iatan2(c.player_y - py(e), c.player_x - px(e));
        e.vx = fx(int64_t(kDart) * icos(angle) >> 12);
        e.vy = fx(int64_t(kDart) * isin(angle) >> 12);
        e.timer = kDartEvery;
        // Silent: the bubbling sounded like Alucard being hurt by the water.
      }
      // Glides to a stop; never leaves the water, nor goes through walls.
      e.vx -= e.vx / 16;
      e.vy -= e.vy / 16;
      const int nx = fx_floor(e.x + e.vx), ny = fx_floor(e.y + e.vy);
      const uint32_t block = fx_bits::SOLID | fx_bits::SIDE;
      if (!wet(c, nx, py(e)) || (col(c, nx + (e.vx < 0 ? -e.half_w : e.half_w), py(e)).effects & block)) e.vx = 0;
      if (!wet(c, px(e), ny) || (col(c, px(e), ny + (e.vy < 0 ? -e.half_h : e.half_h)).effects & block)) e.vy = 0;
      move(e);
      break;
    }
  }
  look(e);
}

// ---------------------------------------------------------------------------
// Waterfall (scenery; the Northern Channel's). Its spawn is its top-left
// corner; params: bits 0-7 its width and 8-15 its height in tiles, bit 16 in
// front of everything (else behind the room's tiles). It never touches
// anything; it only counts frames for its pictures (render.cpp).
// A water sheet is the same for a body of water: it lies over Alucard and
// the enemies in it (render_channel.cpp), bit 16 meaning it has no surface
// (it fills its room to the roof). What makes it water is the room's tiles.

void update_waterfall(Enemy& e) {
  if (e.step == 0) {
    e.hitbox_state = 0;
    e.half_w = e.half_h = 0;
    e.flags = eflag::NOT_AN_ENEMY;
    e.z = e.kind == EnemyKind::WaterSheet ? 0xB0 : (e.params & 0x10000) ? 0xC0 : 0x10;
    e.step = 1;
  }
  ++e.timer;
}

// Medusa Head (decomp: st/e_medusa_head.h, EntityMedusaHeadBlue): made by
// the stage's spawners (Game::update_medusa_spawners), which place it at
// Alucard's height just off one side of the screen, flying across at 1.125
// px a frame. It starts rising or sinking at up to 2.5 px a frame and its
// climb or fall eases by 5/32 px a frame, turning round each time it gets
// back to 2.5: a wave. Its picture shows the wings' downstroke when it is
// sinking. Params 1: the yellow head (its own set-up; its touch is stone).
const GameTable<uint8_t> kMedusaFlap("no1.medusa_flap", 6);

namespace medusa {
constexpr fx kTop = FX(2.5);
constexpr fx kEase = FX(5.0 / 32);
}  // namespace medusa

void update_medusa_head(Enemy& e, EnemyContext& c) {
  using namespace medusa;
  if (e.defeated) return pop(e, c, 0, 0);
  if (e.step == 0) {
    const auto* in = c.init_for(e.params ? 0x130 : 0x12F);
    e.anim_set = in ? in->at(0) : OVL | 15;
    e.palette = in ? in->at(3) : 0;
    e.frame = in ? in->at(1) : 0;
    e.vy = kTop - (((c.rnd() & 0xF) * kTop) >> 3);
    e.aux_y = e.vy > 0 ? -kEase : kEase;
    e.step = 1;
    return;
  }
  if (kMedusaFlap.loaded()) animate(e, kMedusaFlap);
  if (e.vy > 0) e.frame += 2;
  e.vy += e.aux_y;
  if (std::abs(e.vy) >= kTop) e.aux_y = -e.aux_y;
  move(e);
}

// ---------------------------------------------------------------------------
// Spear Guard (decomp: st/e_spear_guard.h, EntitySpearGuard and its block and
// thrown spear). It drops to the floor and paces back and forth (turning
// every 176 frames) until Alucard is level with it (within 32 px up or
// down), then keeps its distance: closing in from beyond 100 px, backing off
// inside it until he is past 120. Every so often (a wait from
// spear_guard.waits) it attacks, in the order spear_guard.steps gives: a
// quick jab that carries it forward at 4 px a frame, or a long lunge at 8;
// one with a spare spear (params 1) may throw instead when he is over 80 px
// off. When he throws a sub-weapon from over 72 px away it may spin its
// spear to bat it away. Within 24 px it plants its feet and jabs high or
// low at him. Its walk is a lurch: each loop of the walk it speeds up for
// two pictures and slows after. Beaten, it fades over 64 frames while
// sixteen small explosions go off about it.
//
// The spear is a separate hitbox following the guard's picture
// (spear_guard.box_offsets and box_sizes by frame), hurting like the guard
// or harder while it jabs or lunges; struck while the guard spins, it clangs.

const GameTable<uint8_t> kSpearSteps("spear_guard.steps", 8);
const GameTable<uint8_t> kSpearWaits("spear_guard.waits", 4);
const GameTable<uint8_t> kSpearRecover("spear_guard.recover", 4);
const GameTable<uint8_t> kSpearBlastAt("spear_guard.blast_times", 16);
const GameTable<int16_t> kSpearBlasts("spear_guard.blasts", 32);
const GameTable<uint16_t> kSpearLurchPose("spear_guard.lurch_pose", 4);
const GameTable<int32_t> kSpearLurch("spear_guard.lurch", 4);
const GameTable<uint8_t> kSpearPace("spear_guard.pace", 10);
const GameTable<uint8_t> kSpearPaceUp("spear_guard.pace_high", 8);
const GameTable<uint8_t> kSpearStalk("spear_guard.stalk", 8);
const GameTable<uint8_t> kSpearClose("spear_guard.close", 8);
const GameTable<uint8_t> kSpearJab("spear_guard.jab", 10);
const GameTable<uint8_t> kSpearSpin("spear_guard.spin", 32);
const GameTable<uint8_t> kSpearLunge("spear_guard.lunge", 22);
const GameTable<uint8_t> kSpearThrow("spear_guard.throw", 20);
const GameTable<uint8_t> kSpearDie("spear_guard.die", 16);
const GameTable<uint8_t> kSpearPokeLow("spear_guard.poke_low", 26);
const GameTable<uint8_t> kSpearPokeHigh("spear_guard.poke_high", 30);
const GameTable<uint8_t> kTrappedJab("no4.trapped_guard_jab", 20);
const GameTable<int16_t> kSpearBoxAt("spear_guard.box_offsets", 86);
const GameTable<int16_t> kSpearBoxSize("spear_guard.box_sizes", 86);

namespace spear {
enum Step { SETUP, DROP, PACE, PACE_HIGH, CLOSE_IN, BACK_OFF, JAB, STANCE, POKE, SPIN, LUNGE, THROW, DYING };
constexpr int16_t kFeet[] = {0, 24, 8, 0};
constexpr int16_t kLand[] = {0, 24, 0, 4, 8, -4, -16, 0};
constexpr int kPaceTurn = 0xB0;

const uint8_t* walk_anim(int which) {
  switch (which) {
    case 0: return kSpearPace;
    case 1: return kSpearPaceUp;
    case 2: return kSpearStalk;
    default: return kSpearClose;
  }
}

// Along the floor; on a slope or into a wall, back to where it was.
void slide(Enemy& e, EnemyContext& c) {
  if ((collision2(e, c, kFeet) & 0x60) == 0x60) e.x -= e.vx;
}

// The spear's attack this frame: packed for the block to read.
void arm(Enemy& e, int attack, int element) { e.mail = uint32_t(attack & 0xFFFF) | uint32_t(element & 0xFFFF) << 16; }

// A step of the lurching walk: the animation, then the speed (`e.turn` is
// the way it walks, 1 right), then along the floor, backing off a slope.
void lurch(Enemy& e, EnemyContext& c, int which) {
  const int r = animate(e, walk_anim(which));
  if ((r & 0x80) && e.step == STANCE && e.pose != 3) {
    if (e.turn != int(e.flip)) e.vx = -e.vx;
    e.turn = e.flip;
  }
  const fx push = kSpearLurch.loaded() ? kSpearLurch[size_t(which)] : 0;
  const int until = kSpearLurchPose.loaded() ? kSpearLurchPose[size_t(which)] : 2;
  if (e.pose >= until) {
    if (e.vx != 0) e.vx += e.turn ? push : -push;
  } else {
    e.vx += e.turn ? -push : push;
  }
  slide(e, c);
}
// What it does next while keeping its distance: against a sub-weapon from
// afar, maybe a spin; otherwise, when its wait runs out, the next attack in
// its cycle (or, with a spare spear and Alucard far off, maybe a throw).
int next_attack(Enemy& e, EnemyContext& c) {
  const int far = dist_x(e, c);
  if (c.player_special) return far > 0x48 && (c.rnd() & 1) ? SPIN : -1;
  e.timer -= 1;
  if (e.timer != 0) return -1;
  int pick = kSpearSteps[size_t(e.crawl & 7)];
  e.crawl += 1;
  e.timer = kSpearWaits[size_t(c.rnd() & 3)];
  const bool spare = e.params != 0;
  if (spare && far > 0x50 && (c.rnd() & 1)) pick = THROW;
  e.vx = 0;
  return pick;
}

void ease(Enemy& e, fx by) {
  if (e.vx > 0) e.vx -= by;
  else if (e.vx < 0) e.vx += by;
}

// The four in the caverns' alcove (decomp: st/no4/482B8.c): they stand
// where they are, turned to Alucard, jabbing one after another; when the
// alcove floods they turn about in a panic, and drown.
void trapped(Enemy& e, EnemyContext& c) {
  enum { STAND = 1, TURN, JABBING, PANIC };
  if (e.step && e.step < PANIC && c.alcove_water > 1) {
    set_step(e, PANIC);
    e.frame = 31;
    e.timer = 0;
  }
  switch (e.step) {
    case SETUP: {
      if (c.alcove_water > 2) { e.gone = true; return; }
      const auto* in = c.init_for(0x5D);
      e.anim_set = in ? in->at(0) : OVL | 12;
      e.palette = (in ? in->at(3) : 0) + 2;
      e.frame = 5;
      e.off_y = 4;
      e.timer = (e.params & 0xFF) * 8;
      e.step = STAND;
      break;
    }
    case STAND:
      if (--e.timer < 0) set_step(e, TURN);
      break;
    case TURN:
      face_player(e, c);
      set_step(e, JABBING);
      break;
    case JABBING: {
      const int r = animate(e, kTrappedJab);
      arm(e, e.bite_damage, e.cycle);
      if (!r) set_step(e, TURN);
      else if ((r & 0x80) && e.frame == 45) c.sfx_at(sfx::WEAPON_SWISH_B, px(e) - c.cam_x, py(e) - c.cam_y);
      break;
    }
    case PANIC:
      if (e.timer) { --e.timer; break; }
      e.flip = !e.flip;
      e.timer = (c.rnd() & 7) + 4;
      break;
  }
}
}  // namespace spear

void update_spear_guard(Enemy& e, EnemyContext& c) {
  using namespace spear;
  if (!kSpearPace.loaded()) return;
  if (e.step && !e.attack_timer) arm(e, e.contact_damage, e.element);
  const bool caged = (e.params & TRAPPED_GUARD) != 0;
  if (e.step < DYING && (e.defeated || (caged && e.step && c.alcove_water > 2))) {
    set_step(e, DYING);
    e.hitbox_state = 0;
    e.timer = 0x40;
    e.opacity = 0x7F;
    e.mail = 0xFFFFFFFFu;  // the spear goes
  }
  if (caged && e.step < DYING) return trapped(e, c);
  const auto sound = [&](int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); };
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(0x5D);
      e.anim_set = in ? in->at(0) : OVL | 12;
      e.palette = (in ? in->at(3) : 0) + (e.params & 3);
      e.frame = in ? in->at(1) : 1;
      e.timer2 = kPaceTurn;
      e.timer = 0x40;
      e.off_y = 4;
      e.step = DROP;
      break;
    }
    case DROP:
      if (collision3(e, c, kLand) & 1) set_step(e, PACE);
      break;
    case PACE:
    case PACE_HIGH:
      e.flip = e.turn;
      lurch(e, c, e.step == PACE ? 0 : 1);
      if (dist_y(e, c) < 0x20) {
        set_step(e, CLOSE_IN);
        sound(sfx::SPEAR_GUARD_MOVE);
        e.vx = 0;
      } else if (dist_x(e, c) < 0x18) {
        set_step(e, STANCE);
        e.vx = 0;
      } else if (!--e.timer2) {
        e.timer2 = kPaceTurn;
        e.turn ^= 1;
        e.vx = -e.vx;
      }
      break;
    case CLOSE_IN:
    case BACK_OFF: {
      const int d = dist_x(e, c);
      if (e.step == CLOSE_IN && d < 0x64) { e.step = BACK_OFF; e.vx = 0; }
      if (e.step == BACK_OFF && d > 0x78) { e.step = CLOSE_IN; e.vx = 0; }
      face_player(e, c);
      e.turn = e.step == CLOSE_IN ? e.flip : !e.flip;
      lurch(e, c, 2);
      if (const int next = next_attack(e, c); next >= 0) set_step(e, next);
      if (dist_y(e, c) > 64) set_step(e, PACE_HIGH);
      break;
    }
    case JAB: {
      const int r = animate(e, kSpearJab);
      if (!r) {
        set_step(e, CLOSE_IN);
        sound(sfx::SPEAR_GUARD_MOVE);
      } else if ((r & 0x80) && e.frame == 7) {
        sound(sfx::WEAPON_SWISH_B);
        e.vx = e.flip ? FX(4) : FX(-4);
      }
      if (e.vx) {
        arm(e, e.bite_damage, e.cycle);
        ease(e, FX(0.25));
      }
      slide(e, c);
      break;
    }
    case STANCE:
      face_player(e, c);
      lurch(e, c, 3);
      if (!--e.timer) {
        set_step(e, POKE);
        e.aux_state = side(e, c);
        e.vx = 0;
      }
      if (dist_x(e, c) > 0x48) {
        set_step(e, PACE_HIGH);
        e.vx = 0;
      }
      break;
    case POKE: {
      const int r = animate(e, (e.aux_state & 2) ? kSpearPokeHigh : kSpearPokeLow);
      arm(e, e.bite_damage, e.cycle);
      if (!r) {
        set_step(e, STANCE);
        e.timer = kSpearRecover[size_t(c.rnd() & 3)];
      } else if ((r & 0x80) && (e.frame == 0x2D || e.frame == 0x26)) {
        sound(sfx::WEAPON_SWISH_B);
      }
      break;
    }
    case SPIN:
      if ((c.timer & 0x1F) == 0) sound(sfx::WEAPON_SWISH_A);
      e.anchor = 1;  // the spear can be struck
      if (!animate(e, kSpearSpin)) {
        e.anchor = 0;
        set_step(e, BACK_OFF);
      }
      break;
    case LUNGE: {
      const int r = animate(e, kSpearLunge);
      if (!r) {
        set_step(e, CLOSE_IN);
        sound(sfx::SPEAR_GUARD_MOVE);
      } else if (r & 0x80) {
        const int at = e.pose - 6;
        if (at == 3) sound(sfx::SPEAR_GUARD_ATTACK);
        if (at == 0) {
          e.vx = e.flip ? FX(8) : FX(-8);
          arm(e, e.alpha, e.spin);
          e.anchor = 1;
          e.attack_timer = 1;
        }
        if (at == 4) {
          e.attack_timer = 0;
          arm(e, 3, e.element);
          e.anchor = 0;
        }
      }
      ease(e, FX(0.5));
      slide(e, c);
      break;
    }
    case THROW: {
      const int r = animate(e, kSpearThrow);
      if (!r) {
        set_step(e, CLOSE_IN);
        sound(sfx::SPEAR_GUARD_MOVE);
      } else if ((r & 0x80) && e.pose == 7) {
        e.vx = e.flip ? FX(8) : FX(-8);
        sound(sfx::WEAPON_SCRAPE_ECHO);
        Enemy s = child(e, EnemyKind::ThrownSpear);
        s.flip = e.flip;
        s.tag = e.tag;
        s.contact_damage = e.death_x;
        s.element = e.death_y;
        s.half_w = e.pal2 >> 8;
        s.half_h = e.pal2 & 0xFF;
        s.flags = eflag::DESTROY_OFF;
        spawn(c, s);
      }
      ease(e, FX(1));
      slide(e, c);
      break;
    }
    case DYING:
      animate(e, kSpearDie);
      e.opacity = std::max(0, e.opacity - 2);
      if (!--e.timer) e.gone = true;
      for (int i = 0; i < 16; ++i) {
        if (e.timer != kSpearBlastAt[size_t(i)]) continue;
        if (i == 14) sound(sfx::SPEAR_GUARD_DEATH);
        else if (!(i & 1)) sound(sfx::EXPLODE_FAST_B);
        diplo::explode_at(c, e, 2, kSpearBlasts[size_t(i * 2)], kSpearBlasts[size_t(i * 2 + 1)], -1);
      }
      break;
  }
}

void update_spear_block(Enemy& e, EnemyContext& c) {
  const Enemy* g = partner(c, e, EnemyKind::SpearGuard);
  if (!g || g->defeated || g->mail == 0xFFFFFFFFu) { e.gone = true; return; }
  if (e.step == 0) {
    e.step = 1;
    e.anim_set = g->anim_set;  // no picture of its own: the guard's show it
    e.frame = 0;
  }
  if (e.hit_flags && !(e.hit_flags & 0x80)) c.sfx_at(sfx::METAL_CLANG_E, px(e) - c.cam_x, py(e) - c.cam_y);
  int at = g->frame - 3;
  if (at < 0 || at > 0x2A) at = 0;
  if (kSpearBoxAt.loaded() && kSpearBoxSize.loaded()) {
    e.off_back = kSpearBoxAt[size_t(at * 2)];
    e.off_y = kSpearBoxAt[size_t(at * 2 + 1)];
    e.half_w = kSpearBoxSize[size_t(at * 2)];
    e.half_h = kSpearBoxSize[size_t(at * 2 + 1)];
  }
  e.flip = g->flip;
  e.x = fx_from_int(px(*g));
  e.y = fx_from_int(py(*g));
  e.contact_damage = int(g->mail & 0xFFFF);
  e.element = int(g->mail >> 16);
  e.hitbox_state = g->anchor ? 3 : 1;
}

void update_thrown_spear(Enemy& e, EnemyContext& c) {
  switch (e.step) {
    case 0: {
      const auto* in = c.init_for(0x60);
      e.anim_set = in ? in->at(0) : OVL | 12;
      e.palette = in ? in->at(3) : 0;
      e.frame = 0;
      e.hitbox_state = 0;
      e.step = 1;
      break;
    }
    case 1: {
      const Enemy* g = partner(c, e, EnemyKind::SpearGuard);
      if (!g || g->defeated) { e.gone = true; return; }
      e.step = 2;
      break;
    }
    case 2: {
      const Enemy* g = partner(c, e, EnemyKind::SpearGuard);
      if (!g) { e.gone = true; return; }
      e.x = fx_from_int(px(*g) + (e.flip ? 0x28 : -0x28));
      e.y = fx_from_int(py(*g) - 0x10);
      e.vx = e.flip ? FX(6) : FX(-6);
      e.frame = 0x36;
      e.hitbox_state = 1;
      e.step = 3;
      break;
    }
    case 3:
      e.vy += FX(1.0 / 64);
      e.rotate = iatan2(int(-e.vy >> 4), int(e.vx >> 4)) & 0xFFFF;
      if (!e.flip) e.rotate = 0x800 - e.rotate;
      move(e);
      break;
  }
}

// ---------------------------------------------------------------------------
// Bone Archer (decomp: st/e_bone_archer.h, EntityBoneArcher and its arrow).
// It waits, turned to Alucard, until he is within 128 px; then it kneels
// and every 64 frames shoots, in turn, a crouching shot, a kneeling shot
// and a standing one (rising first if it was down; it crouches again
// after); if he comes within 96 px it stands and backs off at 0.75 px a
// frame until he is past 128, closes in again inside 64, hopping up onto a
// ledge it walks into, and keeps shooting by the same turn every 64 frames
// (at the edge of its floor, a double shot instead). Its box is tall when
// it stands, low and wide when it kneels. Beaten, it bursts into eight
// bones flung up and back.
//
// The arrow flies at 4 px a frame. Into Alucard, it stays stuck in him for
// 32 frames; struck, it snaps into two halves that tumble away.

const GameTable<uint8_t> kArcherWalk("bone_archer.walk", 10);
const GameTable<uint8_t> kArcherRise("bone_archer.rise", 8);
const GameTable<uint8_t> kArcherKneel("bone_archer.kneel", 8);
const GameTable<uint8_t> kArcherShotLow("bone_archer.shot_low", 44);
const GameTable<uint8_t> kArcherShotKneel("bone_archer.shot_kneel", 36);
const GameTable<uint8_t> kArcherShotTwice("bone_archer.shot_twice", 68);
const GameTable<uint8_t> kArcherShotHigh("bone_archer.shot_high", 44);
// Per shot (crouching, kneeling, standing, twice), 12 bytes: the frame each
// arrow leaves on (two for the double), and the arrow's offset (s16 x, y).
const GameTable<uint8_t> kArcherShots("bone_archer.shots", 48);
const GameTable<int32_t> kArcherBoneVx("bone_archer.bone_vx", 8);
const GameTable<int32_t> kArcherBoneVy("bone_archer.bone_vy", 8);
const GameTable<uint8_t> kArcherBoneLife("bone_archer.bone_life", 8);

namespace archer {
enum Step { SETUP, LAND, WAIT, AIM, ADVANCE, RETREAT, HOP, SHOOT_LOW, SHOOT_KNEEL, SHOOT_HIGH, SHOOT_TWICE, BREAK, UNUSED, RISE, KNEEL };
constexpr int16_t kLand[] = {0, 16, 0, 4, 8, -4, -16, 0};
constexpr int16_t kFeet[] = {0, 16, 12, 0};
constexpr int16_t kWall[] = {-12, 16, 0, -16};
constexpr int kShotWait = 0x40;

const uint8_t* shot_anim(int which) {
  switch (which) {
    case 0: return kArcherShotLow;
    case 1: return kArcherShotKneel;
    case 2: return kArcherShotHigh;
    default: return kArcherShotTwice;
  }
}
int shot_byte(int which, int k) { return kArcherShots[size_t(which * 12 + k)]; }
int shot_word(int which, int k) { return int16_t(shot_byte(which, k) | shot_byte(which, k + 1) << 8); }

// Standing pictures (11-14, and the standing shot's from 33) have the tall box.
bool standing(const Enemy& e) { return (e.frame > 10 && e.frame < 15) || e.frame > 32; }
void fit_box(Enemy& e) {
  if (standing(e)) { e.off_back = 4; e.off_y = -7; e.half_w = 8; e.half_h = 22; }
  else { e.off_back = 0; e.off_y = 1; e.half_w = 17; e.half_h = 14; }
}

// The next shot in its turn (crouching, kneeling, standing).
int next_shot(Enemy& e) {
  const int s = SHOOT_LOW + e.crawl;
  e.crawl = e.crawl >= 2 ? 0 : e.crawl + 1;
  return s;
}

void loose(Enemy& e, EnemyContext& c, int which) {
  c.sfx_at(sfx::ARROW_SHOT_C, px(e) - c.cam_x, py(e) - c.cam_y);
  Enemy a = child(e, EnemyKind::BoneArcherArrow);
  a.anim_set = e.anim_set;
  a.palette = e.palette;
  a.hitbox_state = 3;
  a.x += fx_from_int(shot_word(which, 6));  // the same offset either way it faces, as the original
  a.y += fx_from_int(shot_word(which, 8));
  a.contact_damage = e.bite_damage;
  a.element = e.spin;
  a.half_w = e.sub >> 8;
  a.half_h = e.sub & 0xFF;
  a.max_hp = a.hp = 1;
  a.flags = eflag::DESTROY_OFF;
  spawn(c, a);
}
}  // namespace archer

void update_bone_archer(Enemy& e, EnemyContext& c) {
  using namespace archer;
  if (!kArcherWalk.loaded()) return;
  if (e.defeated && e.step != BREAK) { e.hitbox_state = 0; set_step(e, BREAK); }
  const auto sound = [&](int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); };
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(0x6C);
      e.anim_set = in ? in->at(0) : OVL | 7;
      e.palette = in ? in->at(3) : 0;
      e.frame = in ? in->at(1) : 1;
      face_player(e, c);
      e.step = LAND;
      break;
    }
    case LAND:
      if (collision3(e, c, kLand) & 1) e.step = WAIT;
      break;
    case WAIT:
      face_player(e, c);
      if (dist_x(e, c) < 0x80) set_step(e, AIM);
      break;
    case AIM:
      if (!e.step_s) { e.timer = kShotWait; e.step_s = 1; }
      e.frame = 1;
      face_player(e, c);
      if (dist_x(e, c) < 0x60) set_step(e, RISE);
      if (!--e.timer) set_step(e, next_shot(e));
      break;
    case RISE:
      if (!animate(e, kArcherRise)) set_step(e, RETREAT);
      break;
    case KNEEL:
      if (!animate(e, kArcherKneel)) set_step(e, AIM);
      break;
    case ADVANCE:
    case RETREAT: {
      if (!e.step_s) { e.timer2 = kShotWait; e.step_s = 1; }
      if (!animate(e, kArcherWalk)) face_player(e, c);
      const int ground = collision2(e, c, kFeet);
      e.vx = (e.flip ? FX(0.75) : FX(-0.75)) * (e.step == RETREAT ? -1 : 1);
      int then = 0;
      if (e.step == ADVANCE) {
        if (dist_x(e, c) < 0x40) set_step(e, RETREAT);
        if ((ground & 0x80) && (collision_wall(e, c, kWall, 2) & 2)) set_step(e, HOP);
      } else {
        if (dist_x(e, c) > 0x80) set_step(e, ADVANCE);
        if (ground & 0x80) {  // at the edge: kneel and shoot twice
          e.frame = 1;
          e.timer2 = 1;
          then = SHOOT_TWICE;
        }
      }
      if (!--e.timer2) {
        const int turn = next_shot(e);  // the turn moves on even for the double shot
        set_step(e, then ? then : turn);
      }
      break;
    }
    case HOP:
      if (!e.step_s) {
        e.vx = e.flip ? FX(1) : FX(-1);
        e.vy = FX(-4);
        e.step_s = 1;
        e.frame = 14;
      }
      if (collision3(e, c, kLand) & 1) set_step(e, ADVANCE);
      break;
    case SHOOT_LOW:
    case SHOOT_KNEEL:
    case SHOOT_HIGH:
    case SHOOT_TWICE: {
      const int which = e.step - SHOOT_LOW;
      if (e.step_s == 0) {
        // The standing shot rises first from a kneel; the others kneel
        // first from standing.
        const bool up = e.half_h == 22;
        e.step_s = e.step == SHOOT_HIGH ? (up ? 3 : 2) : (up ? 1 : 3);
        break;
      }
      if (e.step_s == 1) { if (!animate(e, kArcherKneel)) set_sub(e, 3); break; }
      if (e.step_s == 2) { if (!animate(e, kArcherRise)) set_sub(e, 3); break; }
      static constexpr int kCreakPose[4] = {5, 1, 4, 2};
      if (!e.pose_timer && e.pose == kCreakPose[which]) sound(sfx::BONE_CREAK);
      if (!animate(e, shot_anim(which))) {
        face_player(e, c);
        e.timer = kShotWait;
        set_step(e, e.step == SHOOT_HIGH ? KNEEL : AIM);
      } else if (!e.pose_timer) {
        if (e.frame == shot_byte(which, 4)) loose(e, c, which);
        else if (e.frame == shot_byte(which, 5)) loose(e, c, 0);  // the double's second arrow
      }
      break;
    }
    case BREAK: {
      const bool right = side(e, c) & 1;
      for (int i = 0; i < 8; ++i) {
        Enemy b = child(e, EnemyKind::BoneArcherPiece);
        b.anim_set = e.anim_set;
        b.palette = e.palette;
        b.params = i + 1;
        b.vx = right ? kArcherBoneVx[size_t(i)] : -kArcherBoneVx[size_t(i)];
        b.vy = kArcherBoneVy[size_t(i)];
        b.timer = kArcherBoneLife[size_t(i)];
        spawn(c, b);
      }
      sound(sfx::SKELETON_DEATH_B);
      Enemy x = child(e, EnemyKind::Explosion);
      x.params = 2;
      spawn(c, x);
      e.gone = true;
      return;
    }
  }
  fit_box(e);
}

void update_archer_piece(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.hitbox_state = 0;
    e.frame = e.params + 24;
    e.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
    e.step = 1;
    return;
  }
  move(e);
  e.vy += FX(0.25);
  if (!--e.timer) {
    Enemy x = child(e, EnemyKind::Explosion);
    x.params = 0;
    spawn(c, x);
    e.gone = true;
  }
}

void update_archer_arrow(Enemy& e, EnemyContext& c) {
  switch (e.step) {
    case 0:
      e.frame = 22;
      e.vx = e.flip ? FX(4) : FX(-4);
      if (e.params) {  // a snapped half
        e.hitbox_state = 0;
        e.frame += e.params;
        e.vx = e.params == 1 ? FX(-0.5) : FX(0.5);
        if (e.flip) e.vx = -e.vx;
        e.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
        e.step = 3;
        break;
      }
      e.step = 1;
      [[fallthrough]];
    case 1:
      move(e);
      if (e.defeated) {
        for (int i = 0; i < 2; ++i) {
          Enemy h = child(e, EnemyKind::BoneArcherArrow);
          h.anim_set = e.anim_set;
          h.palette = e.palette;
          h.params = i + 1;
          spawn(c, h);
        }
        e.gone = true;
        return;
      }
      if (e.hit_flags & 0x80) {  // into Alucard: it stays in him a while
        e.death_x = c.player_x - px(e);
        e.death_y = c.player_y - py(e);
        e.timer = 0x20;
        e.hitbox_state = 0;
        e.step = 2;
      }
      break;
    case 2:
      set_px(e, c.player_x - e.death_x);
      set_py(e, c.player_y - e.death_y);
      if (!--e.timer) e.gone = true;
      break;
    case 3:
      move(e);
      e.vy += FX(0.125);
      e.rotate += e.params == 1 ? -32 : 32;  // 2.8125 degrees a frame
      break;
  }
}

// ---------------------------------------------------------------------------
// Bone Musket (decomp: st/e_bone_musket.h, EntityBoneMusket and its shot).
// The room places one; landing, it calls up two more behind it (20 and 40
// px back). When Alucard comes within 192 px the file starts: the first
// fires, the second waits and the third reloads. Each in turn raises its
// musket and fires twice, tells the next in the file to go, falls back
// 40 px, reloads, steps up 20 px and waits for its turn; told to go, it
// steps up another 20 and fires. A beaten one bursts and, while it lies
// there, keeps telling the next to go, so the file never stalls.
//
// The shot is a flash at the muzzle and a grey line 32 px ahead of it out
// to Alucard (or to the screen's edge if he is behind it). Held up into
// the line the first frame, his shield stops it; otherwise the next frame
// the line runs to the screen's edge and hits whatever it crosses.

const GameTable<uint8_t> kMusketFire("bone_musket.fire", 24);
const GameTable<uint8_t> kMusketFireAgain("bone_musket.fire_again", 22);
const GameTable<uint8_t> kMusketReload("bone_musket.reload", 68);
const GameTable<uint8_t> kMusketLower("bone_musket.lower", 8);
const GameTable<uint8_t> kMusketWalk("bone_musket.walk", 12);
const GameTable<uint8_t> kMusketRaise("bone_musket.raise", 8);
const GameTable<uint8_t> kMusketFlash("bone_musket.flash", 10);
const GameTable<int16_t> kMusketSpacing("bone_musket.spacing", 3);
// Where each of the file starts when Alucard comes near: step, sub-step.
const GameTable<uint8_t> kMusketRoles("bone_musket.roles", 6);
// Boxes (offset x, y, half width, height): standing, from picture 24 and
// from picture 27.
const GameTable<int16_t> kMusketBoxes("bone_musket.boxes", 12);

namespace musket {
enum Step { SETUP, LAND, READY, FIRE, FALL_BACK, RELOAD, STEP_UP, WAIT, BURST, DOWN };
constexpr int16_t kLand[] = {0, 16, 0, 4, 8, -4, -16, 0};
constexpr int16_t kFeet[] = {0, 16, 12, 0};
constexpr int kNear = 0xC0, kBack = 0x28, kUp = 0x14;

int place(const Enemy& e) { return e.params & 0xFF; }

// The one after it in the file (the last's next is the first); nullptr
// once it is gone.
Enemy* next_in_file(EnemyContext& c, const Enemy& e) {
  if (!c.everyone) return nullptr;
  const int want = (place(e) + 1) % 3;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == EnemyKind::BoneMusket && o.tag == e.tag && place(o) == want && &o != &e) return &o;
  return nullptr;
}

void fire(Enemy& e, EnemyContext& c) {
  Enemy s = child(e, EnemyKind::MusketShot);
  s.anim_set = e.anim_set;
  s.palette = e.palette - place(e);
  s.contact_damage = e.bite_damage;
  s.element = e.spin;
  spawn(c, s);
}

// Walks (backward when `back`) at `speed` until `far` px from where the
// walk began, then stands exactly there. Returns true on arriving.
bool pace(Enemy& e, EnemyContext& c, bool back, fx speed, int far) {
  const int ahead = e.flip ? 1 : -1;
  const int dir = back ? -ahead : ahead;
  if (!e.step_s) {
    e.vx = speed * dir;
    e.anchor = px(e);
    e.step_s = 1;
  }
  collision2(e, c, kFeet);
  animate(e, kMusketWalk);
  if ((px(e) - e.anchor) * dir <= far) return false;
  set_px(e, e.anchor + far * dir);
  return true;
}
}  // namespace musket

void update_bone_musket(Enemy& e, EnemyContext& c) {
  using namespace musket;
  if (!kMusketFire.loaded()) return;
  if (e.defeated && e.step < BURST) set_step(e, BURST);
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(0x66);
      if (in) { e.anim_set = in->at(0); e.palette = in->at(3); }
      if (e.params & 0x100) { e.flip = true; e.params &= 0xFF; }
      e.palette += e.params;
      e.frame = e.params == 1 ? 26 : 1;
      e.step = LAND;
      [[fallthrough]];
    }
    case LAND:
      if (collision3(e, c, kLand) & 1) {
        if (place(e) == 0) {
          for (int i = 1; i < 3; ++i) {
            Enemy m = e;
            m.step = m.step_s = 0;
            m.pose = m.pose_timer = 0;
            m.params = i | (e.flip ? 0x100 : 0);
            m.palette = e.palette;
            m.object = -1;
            set_px(m, px(e) + (e.flip ? -1 : 1) * kMusketSpacing[size_t(i)]);
            spawn(c, m);
          }
        }
        set_step(e, READY);
      }
      break;
    case READY:
      if (place(e) == 0 && dist_x(e, c) < kNear && c.everyone) {
        for (Enemy& o : *c.everyone) {
          if (o.gone || o.kind != EnemyKind::BoneMusket || o.tag != e.tag) continue;
          const int i = place(o);
          o.step = kMusketRoles[size_t(i * 2)];
          o.step_s = kMusketRoles[size_t(i * 2 + 1)];
        }
      }
      break;
    case FIRE:
      if (e.step_s == 0) {
        if (!animate(e, kMusketRaise)) { e.aux_state = 0; set_sub(e, 1); }
      } else if (e.step_s == 1 || e.step_s == 2) {
        const bool first = e.step_s == 1;
        const bool going = animate(e, first ? kMusketFire : kMusketFireAgain);
        if (!going) {
          if (!first)
            if (Enemy* n = next_in_file(c, e)) n->mail = 1;
          set_sub(e, first ? 2 : 3);
        }
        if (e.pose == (first ? 6 : 4) && !e.pose_timer) fire(e, c);
      } else if (!animate(e, kMusketLower)) {
        set_step(e, FALL_BACK);
      }
      break;
    case FALL_BACK:
      if (pace(e, c, true, FX(0.5), kBack)) set_step(e, RELOAD);
      break;
    case RELOAD:
      if (e.step_s == 0) {
        if (!animate(e, kMusketRaise)) set_sub(e, 1);
      } else if (e.step_s == 1) {
        if (!animate(e, kMusketReload)) set_sub(e, 2);
        if (!e.pose_timer && e.pose == 0x1C) c.sfx_at(sfx::BONE_MUSKET_RELOAD, px(e) - c.cam_x, py(e) - c.cam_y);
      } else if (!animate(e, kMusketLower)) {
        set_step(e, STEP_UP);
        e.aux_state = 0;
      }
      break;
    case STEP_UP:
      if (pace(e, c, false, FX(0.875), kUp)) set_step(e, e.aux_state ? FIRE : WAIT);
      break;
    case WAIT:
      if (e.mail) {
        e.mail = 0;
        set_step(e, STEP_UP);
        e.aux_state = 1;
      }
      break;
    case BURST: {
      c.sfx_at(sfx::QUICK_STUTTER_EXPLODE_A, px(e) - c.cam_x, py(e) - c.cam_y);
      Enemy x = child(e, EnemyKind::Explosion);
      x.params = 2;
      spawn(c, x);
      e.frame = 0;
      e.hitbox_state = 0;
      set_step(e, DOWN);
      break;
    }
    case DOWN: {
      Enemy* n = next_in_file(c, e);
      if (!n || n->defeated) { e.gone = true; return; }
      n->mail = 1;
      break;
    }
  }
  const int box = e.frame > 26 ? 2 : e.frame > 23 ? 1 : 0;
  e.off_back = kMusketBoxes[size_t(box * 4)];
  e.off_y = kMusketBoxes[size_t(box * 4 + 1)];
  e.half_w = kMusketBoxes[size_t(box * 4 + 2)];
  e.half_h = kMusketBoxes[size_t(box * 4 + 3)];
}

// The shot's line: death_x and death_y its ends across, alpha its height
// (room px), aux_state 1 while it shows.
void update_musket_shot(Enemy& e, EnemyContext& c) {
  const int ahead = e.flip ? 1 : -1;
  const auto reach = [&](bool past_him) {
    const int edge = e.flip ? c.view_right : c.view_left;
    const bool in_front = (c.player_x - e.death_x) * ahead > 0;
    e.death_y = past_him || !in_front ? edge : c.player_x;
    e.half_w = std::abs(e.death_y - e.death_x) / 2;
    e.off_back = -e.half_w - 0x20;
  };
  switch (e.step) {
    case 0:
      set_px(e, std::clamp(px(e), c.view_left - 0x60, c.view_right + 0x60));
      e.off_y = -8;
      e.half_h = 1;
      e.death_x = px(e) + 0x20 * ahead;
      e.alpha = py(e) - 9;
      e.aux_state = 0;
      e.flags = 0;
      c.sfx_at(sfx::BONE_MUSKET_SHOT, px(e) - c.cam_x, py(e) - c.cam_y);
      reach(false);
      e.hitbox_state = 0;  // this frame it only feels for the shield
      e.step = 1;
      break;
    case 1:
      e.aux_state = 1;
      if (c.meets_guard(e.body())) {
        e.hitbox_state = 0;
      } else {
        reach(true);
        e.hitbox_state = 1;
      }
      e.step = 2;
      break;
    case 2:
      e.aux_state = 0;
      e.hitbox_state = 0;
      break;
  }
  if (!animate(e, kMusketFlash)) e.gone = true;
}

// ---------------------------------------------------------------------------
// The Outer Wall's axe knight (decomp: st/e_blue_axe_knight.h,
// EntityAxeKnightBlue). Like the Castle Entrance's it steps toward Alucard
// (0.3125 px a frame, swaying with its stride) until within 96 px and backs
// off (0.375) until past 80, but its attacks differ. Level with him (within
// 32 px up or down) its timer falls 3 a frame; run out, it throws standing
// (4 in 8), ducking (3 in 8), or charges (1 in 8): it holds still 32
// frames, then rushes at 2.5 px a frame swinging for up to 64 frames or
// until within 32 px of him, and ends with a slice as it slows by 1/4 a
// frame. Not level with him, its timer falls 1 a frame and it lobs an axe up
// in an arc. It draws helmeted until its hit points fall under 8; then it
// shows its other pictures (23 on) and a burst marks the lost helm. Its axe
// in hand is a hitbox of its own following the picture. Beaten, it bursts
// every 8 frames and slumps; then by a coin toss either its armour falls to
// pieces as the Castle Entrance's does, or it goes up in a flash of fire,
// a swelling glow and a run of explosions.

const int16_t kBlueKnightMove[] = {0, 32, 8, 0};
const GameTable<int16_t> kBlueKnightGround("axe_knight_blue.ground", 8);
const GameTable<int16_t> kBlueKnightBursts("axe_knight_blue.bursts", 16);
const GameTable<uint8_t> kBlueKnightWalkHelm("axe_knight_blue.walk_helm", 14);
const GameTable<uint8_t> kBlueKnightStandHelm("axe_knight_blue.stand_helm", 22);
const GameTable<uint8_t> kBlueKnightDuckHelm("axe_knight_blue.duck_helm", 18);
const GameTable<uint8_t> kBlueKnightSwingHelm("axe_knight_blue.swing_helm", 10);
const GameTable<uint8_t> kBlueKnightSliceHelm("axe_knight_blue.slice_helm", 16);
const GameTable<uint8_t> kBlueKnightWalk("axe_knight_blue.walk", 14);
const GameTable<uint8_t> kBlueKnightDuck("axe_knight_blue.duck", 18);
const GameTable<uint8_t> kBlueKnightSlice("axe_knight_blue.slice", 16);
const GameTable<uint8_t> kBlueKnightStand("axe_knight_blue.stand", 22);
const GameTable<uint8_t> kBlueKnightSwing("axe_knight_blue.swing", 10);
const GameTable<uint8_t> kBlueKnightDie("axe_knight_blue.die", 10);
// Boxes (offset x, y, half width, height) and which one each picture has:
// the body's, then its axe in hand's.
const GameTable<int8_t> kBlueKnightBoxes("axe_knight_blue.boxes", 16);
const GameTable<uint8_t> kBlueKnightBoxOf("axe_knight_blue.box_of", 48);
const GameTable<int8_t> kBlueKnightAxeBoxes("axe_knight_blue.axe_boxes", 56);
const GameTable<uint8_t> kBlueKnightAxeBoxOf("axe_knight_blue.axe_box_of", 56);
// The attack drawn when level with Alucard: Random() & 7 picks one.
const GameTable<uint8_t> kBlueKnightAttacks("axe_knight_blue.attacks", 8);
const GameTable<uint8_t> kFireFlash("no1.fire_flash", 14);

namespace blue_knight {
enum Step { INIT, IDLE, TOWARD, AWAY, STAND_THROW, DUCK_THROW, CHARGE, LOB, DYING };
// Death sub-steps: the armour falling apart, or the fiery end.
enum { PIECES = 0, PIECES_WAIT = 1, FLASH = 16, GLOW, GLOW_SWELL, GLOW_BURN, GLOW_FADE, ENDED };

bool helmed(const Enemy& e) { return e.aux_state != 0; }
const uint8_t* pick(const Enemy& e, const uint8_t* with_helm, const uint8_t* without) {
  return helmed(e) ? with_helm : without;
}

void throw_axe(Enemy& e, EnemyContext& c, int params, int dx, int dy) {
  c.sfx_at(sfx::AXE_KNIGHT_ATTACK, px(e) - c.cam_x, py(e) - c.cam_y);
  c.sfx_at(sfx::WHIP_TWIRL_SWISH, px(e) - c.cam_x, py(e) - c.cam_y);
  Enemy a = child(e, EnemyKind::KnightAxe);
  const auto* in = c.init_for(0x07);
  a.anim_set = in ? in->at(0) : e.anim_set;
  a.palette = in ? in->at(3) : e.palette;
  a.frame = in ? in->at(1) : 47;
  a.params = params;
  set_px(a, px(e) + (e.flip ? dx : -dx));
  set_py(a, py(e) + dy);
  a.contact_damage = e.bite_damage;
  a.element = e.cycle;
  a.half_w = e.sub ? e.sub >> 8 : 8;
  a.half_h = e.sub ? e.sub & 0xFF : 8;
  a.hitbox_state = 3;
  a.max_hp = a.hp = 1;
  a.flags = eflag::DESTROY_OFF;
  spawn(c, a);
}

// Its throw timer, every frame it walks.
void ready(Enemy& e, EnemyContext& c) {
  if (dist_y(e, c) < 0x20) {
    if (e.attack_timer > 0) { e.attack_timer -= 3; return; }
    set_step(e, kBlueKnightAttacks[size_t(c.rnd() & 7)]);
  } else {
    if (e.attack_timer > 0) { --e.attack_timer; return; }
    set_step(e, LOB);
  }
  e.attack_timer = 0x100;
}

void stride(Enemy& e, EnemyContext& c, bool toward) {
  const fx pace = toward ? FX(0.3125) : FX(0.375);
  const fx sway = toward ? FX(3.0 / 128) : FX(1.0 / 64);
  const int out = (e.flip == toward) ? 1 : -1;  // +1: moving right
  if (!e.step_s) { e.vx = pace * out; e.step_s = 1; }
  if (!animate(e, pick(e, kBlueKnightWalkHelm, kBlueKnightWalk))) {
    face_player(e, c);
    const int again = (e.flip == toward) ? 1 : -1;
    e.vx = pace * again;
    if (toward && dist_x(e, c) < 96) set_step(e, AWAY);
    if (!toward && dist_x(e, c) > 80) set_step(e, TOWARD);
  }
  // Poses 1 and 4 push on in its stride; the others hold it back.
  const bool push = e.pose == 1 || e.pose == 4;
  const int ahead = e.flip ? 1 : -1;
  e.vx += (push == toward ? sway : -sway) * ahead;
  if (collision2(e, c, kBlueKnightMove) & 0x60) { e.x -= e.vx; e.vx = 0; }
  ready(e, c);
}

void after_attack(Enemy& e, EnemyContext& c) {
  set_step(e, dist_x(e, c) > 88 ? TOWARD : AWAY);
}

void push_back_off_walls(Enemy& e, EnemyContext& c) {
  if (collision2(e, c, kBlueKnightMove) & 0x60) { e.x -= e.vx; e.vx = 0; }
}

void burst_at(Enemy& e, EnemyContext& c, EnemyKind kind, int params, int dx, int dy) {
  Enemy x = child(e, kind);
  x.params = params;
  set_px(x, px(e) + dx);
  set_py(x, py(e) + dy);
  spawn(c, x);
}

// After it slumps: true when it is all over.
bool finish(Enemy& e, EnemyContext& c) {
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  switch (e.step_s) {
    case PIECES:
      c.sfx_at(sfx::FM_EXPLODE_B, sx, sy);
      knight_pieces(e, c);
      e.timer2 = 0;
      e.step_s = PIECES_WAIT;
      return false;
    case PIECES_WAIT:
      return ++e.timer2 > 0x100;  // the pieces have all gone by then
    case FLASH: {
      Enemy f = child(e, EnemyKind::FireFlash);
      spawn(c, f);
      c.sfx_at(sfx::FAST_STUTTER_EXPLODE, sx, sy);
      e.step_s = GLOW;
      return false;
    }
    case GLOW:
      e.alpha = 0;    // the glow's size
      e.pal2 = 0x80;  // and shade (0x80 as is)
      e.spin = 1;     // shown, added in
      e.timer2 = 0;
      c.sfx_at(sfx::NOISE_SWEEP_DOWN_A, sx, sy);
      e.step_s = GLOW_SWELL;
      return false;
    case GLOW_SWELL:
      if (e.timer2 > 6) { e.alpha += 0xE; e.pal2 = uint8_t(e.pal2 - 4); }
      if (++e.timer2 > 0xA) e.step_s = GLOW_BURN;
      return false;
    case GLOW_BURN:
      ++e.alpha;
      e.pal2 = uint8_t(e.pal2 - 4);
      if (c.timer % 5 == 0)
        burst_at(e, c, EnemyKind::IntenseExplosion, 0, (c.rnd() & 0x1F) - 0x10, (c.rnd() & 0x1F) - 0x10);
      if (++e.timer2 > 0x26) {
        e.timer2 = 0;
        c.sfx_at(sfx::FAST_STUTTER_EXPLODE, sx, sy);
        e.step_s = GLOW_FADE;
        e.spin = 2;  // now laid on at a quarter of its strength
        e.alpha = 8;
        e.pal2 = 0x40;
      }
      return false;
    case GLOW_FADE:
      if (c.timer % 8 == 0) burst_at(e, c, EnemyKind::Explosion, 1, (c.rnd() & 0xF) - 8, c.rnd() & 0x1F);
      e.alpha += 0x10;
      e.pal2 = uint8_t(e.pal2 - 3);
      if (++e.timer2 > 0x14) { e.step_s = ENDED; return true; }
      return false;
  }
  return true;
}
}  // namespace blue_knight

void update_blue_axe_knight(Enemy& e, EnemyContext& c) {
  using namespace blue_knight;
  if (!kBlueKnightWalk.loaded()) return;
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  // Hurt enough, the helm comes off: its other pictures from then on.
  if (e.hp < 8 && helmed(e)) {
    e.frame += 23;
    e.aux_state = 0;
    // TODO(verify): the original means two bursts here but makes them in
    // one slot, so only the second (level with it) is seen.
    burst_at(e, c, EnemyKind::Explosion, 2, e.flip ? 12 : -12, 0);
  }
  if (e.defeated && e.step != DYING) {
    c.sfx_at(sfx::AXE_KNIGHT_DEATH, sx, sy);
    e.hitbox_state = 0;
    e.z -= 0x10;
    e.timer = 65;
    set_step(e, DYING);
    if (c.rnd() & 1) { e.step_s = FLASH; e.timer = 0; }
  }
  switch (e.step) {
    case INIT: {
      const auto* in = c.init_for(0x06);
      e.anim_set = in ? in->at(0) : OVL | 3;
      e.palette = (in ? in->at(3) : 0x200) + (e.params ? 2 : 0);
      e.frame = in ? in->at(1) : 1;
      e.z = ZCENTER - 0xC;
      face_player(e, c);
      e.aux_state = 1;
      e.attack_timer = 512;
      e.step = IDLE;
      break;
    }
    case IDLE:
      if (collision3(e, c, kBlueKnightGround) & 1) { face_player(e, c); set_step(e, TOWARD); }
      break;
    case TOWARD:
    case AWAY:
      stride(e, c, e.step == TOWARD);
      break;
    case STAND_THROW:
    case LOB: {
      const int r = animate(e, pick(e, kBlueKnightStandHelm, kBlueKnightStand));
      if (!r) after_attack(e, c);
      else if ((r & 0x80) && e.pose == 7) {
        if (e.step == LOB) throw_axe(e, c, 2, 16, -40);
        else throw_axe(e, c, 0, 8, -12);
      }
      break;
    }
    case DUCK_THROW: {
      const int r = animate(e, pick(e, kBlueKnightDuckHelm, kBlueKnightDuck));
      if (!r) after_attack(e, c);
      else if ((r & 0x80) && e.pose == 6) throw_axe(e, c, 1, 8, 12);
      break;
    }
    case CHARGE:
      switch (e.step_s) {
        case 0:  // gather itself
          e.timer = 0x20;
          e.frame = 4;
          e.step_s = 1;
          break;
        case 1:
          if (e.timer) { --e.timer; break; }
          e.timer = 0x40;
          e.vx = e.flip ? FX(2.5) : FX(-2.5);
          e.step_s = 2;
          break;
        case 2:  // the rush
          animate(e, pick(e, kBlueKnightSwingHelm, kBlueKnightSwing));
          if (!e.timer || dist_x(e, c) < 0x20) {
            c.sfx_at(sfx::AXE_KNIGHT_ATTACK, sx, sy);
            e.pose = e.pose_timer = 0;
            e.step_s = 3;
          } else {
            --e.timer;
          }
          push_back_off_walls(e, c);
          break;
        case 3:  // the slice, slowing
          if (!animate(e, pick(e, kBlueKnightSliceHelm, kBlueKnightSlice))) {
            face_player(e, c);
            after_attack(e, c);
          } else if (e.vx) {
            e.vx += e.vx < 0 ? FX(0.25) : -FX(0.25);
            push_back_off_walls(e, c);
          }
          break;
      }
      break;
    case DYING:
      if (e.timer) {
        const int t = --e.timer;
        // Every 8 frames a burst at the next of its spots. (The first, at
        // t 64, reads past the original's eight spots and lands far off
        // screen; none is made for it.)
        if (!(t & 7) && (t >> 3) < 8)
          burst_at(e, c, EnemyKind::Explosion, 2, kBlueKnightBursts[size_t((t >> 3) * 2)],
                   kBlueKnightBursts[size_t((t >> 3) * 2 + 1)]);
      }
      if (!animate(e, kBlueKnightDie)) {
        if (finish(e, c)) { e.gone = true; return; }
        if (e.step_s < FLASH) e.frame = 0;
      }
      break;
  }
  const int b = kBlueKnightBoxOf[size_t(std::clamp(e.frame, 0, 47))];
  e.off_back = kBlueKnightBoxes[size_t(b * 4)];
  e.off_y = kBlueKnightBoxes[size_t(b * 4 + 1)];
  e.half_w = kBlueKnightBoxes[size_t(b * 4 + 2)];
  e.half_h = kBlueKnightBoxes[size_t(b * 4 + 3)];
}

// The knight's axe in hand: where the knight's picture holds it.
void update_axe_reach(Enemy& e, EnemyContext& c) {
  const Enemy* k = partner(c, e, EnemyKind::AxeKnightBlue);
  if (!k) { e.gone = true; return; }
  e.step = 1;
  e.flip = k->flip;
  e.x = k->x;
  e.y = k->y;
  e.max_hp = e.hp = 0;  // never struck down
  const int b = kBlueKnightAxeBoxOf[size_t(std::clamp(k->frame, 0, 55))];
  e.off_back = kBlueKnightAxeBoxes[size_t(b * 4)];
  e.off_y = kBlueKnightAxeBoxes[size_t(b * 4 + 1)];
  e.half_w = kBlueKnightAxeBoxes[size_t(b * 4 + 2)];
  e.half_h = kBlueKnightAxeBoxes[size_t(b * 4 + 3)];
}

// A flash of fire (the original's InitializeUnkEntity): DRA set 8 drawn a
// little over 1.6 times its size, a shade under full, playing once.
void update_fire_flash(Enemy& e) {
  if (e.step == 0) {
    e.hitbox_state = 0;
    e.z += 16;
    e.opacity = 0xF0;
    e.scale_x = e.scale_y = 0x1A0;
    e.anim_set = 8;
    e.frame = 1;
    e.palette = 0x8000 | 0x160;
    e.step = 1;
    return;
  }
  move(e);
  if (!animate(e, kFireFlash)) e.gone = true;
}

// ---------------------------------------------------------------------------
// Skeleton Ape (decomp: st/e_skeleton_ape.h). It lands, gets up, and walks
// at Alucard at 1/4 px a frame; within 34 px ahead it punches, within 28
// px behind it kicks back. One placed with a barrel (params 1) carries it
// overhead until he is within 96 px across and 80 up or down, then hurls
// it; params 2 hurls at once. The barrel rolls out at 2 px a frame,
// bouncing (each landing halves its rise), sheds sparks every 8 frames, and
// bursts into four staves at a wall or on its third landing (the first,
// for an ape that hurls at once), or when struck. Beaten, the ape shakes,
// crumbles with a burst at each picture from its 29th, and blows up.

const GameTable<int16_t> kApeBurstX("skeleton_ape.burst_x", 8);
const GameTable<int16_t> kApeBurstY("skeleton_ape.burst_y", 8);
const GameTable<uint8_t> kApeWalk("skeleton_ape.walk", 24);
const GameTable<uint8_t> kApePunch("skeleton_ape.punch", 18);
const GameTable<uint8_t> kApeKick("skeleton_ape.kick", 8);
const GameTable<uint8_t> kApeCarry("skeleton_ape.carry", 22);
const GameTable<uint8_t> kApeThrow("skeleton_ape.throw", 14);
const GameTable<uint8_t> kApeDie("skeleton_ape.die", 36);
const GameTable<uint8_t> kApeGetUp("skeleton_ape.get_up", 20);
// The punch's box by picture (9 to 13): offsets, then half sizes.
const GameTable<int16_t> kApePunchOffsets("skeleton_ape.punch_offsets", 10);
const GameTable<int16_t> kApePunchSizes("skeleton_ape.punch_sizes", 10);
const GameTable<uint8_t> kBarrelRoll("skeleton_ape.barrel_roll", 8);
const GameTable<int16_t> kBarrelSparks("skeleton_ape.barrel_sparks", 8);
const GameTable<int32_t> kStaveVx("skeleton_ape.stave_vx", 4);
const GameTable<int32_t> kStaveVy("skeleton_ape.stave_vy", 4);
const GameTable<uint16_t> kStaveFrame("skeleton_ape.stave_frame", 4);
const GameTable<int16_t> kStaveLife("skeleton_ape.stave_life", 4);

namespace ape {
enum Step { INIT, LAND, WALK, UNUSED, PUNCH, KICK, HURL, DIE };
constexpr int16_t kLand[] = {0, 24, 0, 4, 8, -4, -16, 0};
constexpr int16_t kFeet[] = {0, 24, 8, 0};
constexpr int16_t kBarrelLand[] = {0, 16, 0, 4, 8, -4, -16, 0};
// Each stave's feet: its picture's depth below its middle.
constexpr int16_t kStaveFeet[4][8] = {{0, 4, 0, 4, 8, -4, -16, 0}, {0, 12, 0, 4, 8, -4, -16, 0},
                                      {0, 8, 0, 4, 8, -4, -16, 0}, {0, 16, 0, 4, 8, -4, -16, 0}};

Enemy* barrel_of(EnemyContext& c, const Enemy& e) {
  Enemy* b = partner(c, e, EnemyKind::ApeBarrel);
  return b && b->step < 4 ? b : nullptr;  // a bursting one is let go
}

// Overhead, 10 px toward its back... as the original holds it.
void hold(Enemy& b, const Enemy& ape) {
  set_py(b, py(ape) - 28);
  set_px(b, px(ape) + (b.flip ? -10 : 10));
}

bool wall_ahead(const Enemy& e, EnemyContext& c, int dy) {
  const int x = px(e) + (e.flip ? 16 : -16);
  return col(c, x, py(e) + dy).effects & fx_bits::SIDE;
}
}  // namespace ape

void update_skeleton_ape(Enemy& e, EnemyContext& c) {
  using namespace ape;
  if (!kApeWalk.loaded()) return;
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if (e.defeated && e.step != DIE) { e.timer = 0; e.step = DIE; }
  switch (e.step) {
    case INIT: {
      const auto* in = c.init_for(0x53);
      if (in) { e.anim_set = in->at(0); e.palette = in->at(3); e.frame = in->at(1); }
      face_player(e, c);
      Enemy punch = child(e, EnemyKind::ApePunch);
      punch.tag = e.tag;
      punch.contact_damage = e.alpha;
      punch.element = e.spin;
      punch.flags = 0;
      spawn(c, punch);
      if (e.params) {
        Enemy b = child(e, EnemyKind::ApeBarrel);
        b.tag = e.tag;
        b.anim_set = e.anim_set;
        b.palette = e.palette;
        const auto* bin = c.init_for(0x54);
        if (bin) { b.anim_set = bin->at(0); b.palette = bin->at(3); }
        b.frame = bin ? bin->at(1) : 0x28;
        b.z = e.z - 1;
        b.contact_damage = e.bite_damage;
        b.element = e.cycle;
        b.half_w = e.sub >> 8;
        b.half_h = e.sub & 0xFF;
        b.max_hp = b.hp = std::max(1, e.death_x);
        b.hitbox_state = 3;
        b.flags = 0;
        if (e.params == 2) { b.params = 1; e.hitbox_state = 0; }
        spawn(c, b);
        e.frame = 0xF;
      }
      e.step = LAND;
      break;
    }
    case LAND:
      if (e.step_s) {
        if (!animate(e, kApeGetUp)) set_step(e, WALK);
      } else if (collision3(e, c, kLand) & 1) {
        if (e.params) set_step(e, WALK);
        else { e.step_s = 1; e.pose = e.pose_timer = 0; }
      }
      break;
    case WALK: {
      const int d = dist_x(e, c);
      if (e.params) {
        animate(e, kApeCarry);
        Enemy* b = barrel_of(c, e);
        if (!b) { e.params = 0; break; }
        if ((d < 0x60 && dist_y(e, c) < 0x50) || e.params == 2) {
          set_step(e, HURL);
          b->step = 2;
          b->timer = 4;
          if (e.params == 2) e.hitbox_state = 3;
          return;
        }
      } else {
        animate(e, kApeWalk);
        const bool facing_him = e.flip != bool(side(e, c) & 1);
        if (facing_him ? d < 0x22 : d < 0x1C) { set_step(e, facing_him ? PUNCH : KICK); break; }
      }
      e.vx = e.flip ? FX(0.25) : FX(-0.25);
      if ((collision2(e, c, kFeet) & 0x60) == 0x60) e.x -= e.vx;
      break;
    }
    case PUNCH: {
      const int r = animate(e, kApePunch);
      if (!r) set_step(e, WALK);
      else if ((r & 0x80) && e.pose == 3) c.sfx_at(sfx::WEAPON_STAB_A, sx, sy);
      break;
    }
    case KICK: {
      const int r = animate(e, kApeKick);
      if (!r) set_step(e, WALK);
      else if ((r & 0x80) && e.pose == 2) c.sfx_at(sfx::BONE_THROW, sx, sy);
      break;
    }
    case HURL:
      if (!animate(e, kApeThrow)) { set_step(e, WALK); e.params = 0; }
      break;
    case DIE: {
      const int r = animate(e, kApeDie);
      if (!r) return pop(e, c, 2, sfx::FM_THUNDER_EXPLODE);
      if ((r & 0x80) && e.frame > 28 && e.timer < 8) {
        c.sfx_at(sfx::EXPLODE_B, sx, sy);
        Enemy x = child(e, EnemyKind::Explosion);
        set_py(x, py(e) + kApeBurstY[size_t(e.timer)]);
        set_px(x, px(e) + (e.flip ? -1 : 1) * kApeBurstX[size_t(e.timer)]);
        spawn(c, x);
        ++e.timer;
      }
      break;
    }
  }
}

void update_ape_punch(Enemy& e, EnemyContext& c) {
  const Enemy* ape = partner(c, e, EnemyKind::SkeletonApe);
  if (!ape) { e.gone = true; return; }
  e.step = 1;
  int k = ape->frame - 9;
  if (k < 0 || k > 4) k = 0;
  e.off_back = kApePunchOffsets[size_t(k * 2)];
  e.off_y = kApePunchOffsets[size_t(k * 2 + 1)];
  e.half_w = kApePunchSizes[size_t(k * 2)];
  e.half_h = kApePunchSizes[size_t(k * 2 + 1)];
  e.flip = ape->flip;
  e.hitbox_state = ape->defeated ? 0 : ape->hitbox_state & 1;
  e.max_hp = e.hp = 0;
  e.x = ape->x;
  e.y = ape->y;
}

void update_ape_barrel(Enemy& e, EnemyContext& c) {
  using namespace ape;
  Enemy* ape = partner(c, e, EnemyKind::SkeletonApe);
  if (e.defeated && e.step != 4) set_step(e, 4);
  if (e.step < 3) {
    if (ape && ape->step == DIE) set_step(e, 4);
    else if (!ape) { e.gone = true; return; }
  }
  switch (e.step) {
    case 0:
      e.flip = ape->flip;
      hold(e, *ape);
      e.step = 1;
      break;
    case 1:
      hold(e, *ape);
      break;
    case 2:
      if (e.timer) { --e.timer; hold(e, *ape); return; }
      e.vy = FX(-4);
      e.vx = e.flip ? FX(2) : FX(-2);
      e.attack_timer = e.params ? 3 : 0;  // landings so far
      e.timer = 0;
      e.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
      e.step = 3;
      break;
    case 3: {
      animate(e, kBarrelRoll);
      e.rotate -= 64;
      fx fall = e.vy;
      if ((collision3(e, c, kBarrelLand) & 1) && fall > 0) {
        fall /= 2;
        if (fall < FX(0.5)) fall = 0;
        e.vy = -fall;
        if (++e.attack_timer >= 3) { set_step(e, 4); return; }
      }
      e.vx = e.flip ? FX(2) : FX(-2);
      if (!(e.timer & 7)) {
        Enemy x = child(e, EnemyKind::Explosion);
        const int r = c.rnd() & 7;
        set_px(x, px(e) + kBarrelSparks[size_t(r)]);
        set_py(x, py(e) + kBarrelSparks[size_t((r - 4) & 7)]);
        spawn(c, x);
      }
      ++e.timer;
      if (!e.params && wall_ahead(e, c, 8)) set_step(e, 4);
      break;
    }
    case 4:
      if (e.step_s) return pop(e, c, 3, sfx::FM_EXPLODE_A);
      e.hitbox_state = 0;
      for (int i = 0; i < 4; ++i) {
        Enemy s = child(e, EnemyKind::BarrelPiece);
        s.anim_set = e.anim_set;
        s.palette = e.palette;
        s.params = i;
        s.flip = e.flip;
        s.vx = e.vx;
        spawn(c, s);
      }
      e.step_s = 1;
      break;
  }
}

void update_barrel_piece(Enemy& e, EnemyContext& c) {
  using namespace ape;
  const int i = std::clamp(e.params, 0, 3);
  if (e.step == 0) {
    e.hitbox_state = 0;
    e.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
    e.aux_vx = (e.flip ? -kStaveVx[size_t(i)] : kStaveVx[size_t(i)]) + e.vx;
    e.vy = kStaveVy[size_t(i)];
    e.frame = kStaveFrame[size_t(i)];
    e.timer = kStaveLife[size_t(i)];
    e.step = 1;
    return;
  }
  e.vx = e.aux_vx;
  fx fall = e.vy;
  if (collision3(e, c, kStaveFeet[i]) & 1) {
    if (fall <= 0) return pop(e, c, 0, sfx::EXPLODE_B);
    fall /= 2;
    e.aux_vx /= 2;
    if (fall < 0x4000) { fall = 0; e.aux_vx = 0; }
    e.vy = -fall;
    e.vx = e.aux_vx;
  }
  if (wall_ahead(e, c, 0) || !--e.timer) return pop(e, c, 0, sfx::EXPLODE_B);
}

// ---------------------------------------------------------------------------
// Sword Lord (decomp: st/e_sword_lord.h). Its pictures face the other way
// from most, so it faces Alucard with `flip` set when he is to its left.
// It stands until he is within 96 px, then paces at 1 px a frame, backing
// off inside 64 px and closing past 96 (turning back at a wall), and after
// a wait of 64, 80, 112 or 144 frames (by chance) attacks: half the time a
// sweep, lunging 4 px a frame as the blade comes round and kicking up dust
// where it lands; otherwise a stab, which lunges 4 px a frame, stamps and
// strikes up dust twice. Its sword is a hitbox of its own following the
// picture. Beaten, it reels amid bright bursts, kneels, and comes apart
// into six pieces as a glow swells about it: the two highest burst where
// they hit anything, the others fade there. Then it blows up.

const GameTable<uint8_t> kLordWaits("sword_lord.waits", 4);
const GameTable<uint8_t> kLordPace("sword_lord.pace", 14);
const GameTable<uint8_t> kLordSweep("sword_lord.sweep", 38);
const GameTable<uint8_t> kLordStab("sword_lord.stab", 44);
const GameTable<uint8_t> kLordReel("sword_lord.reel", 14);
const GameTable<uint8_t> kLordKneel("sword_lord.kneel", 10);
const GameTable<uint8_t> kLordStand("sword_lord.stand", 12);
// Each piece's fall (added to its speed each frame) and the point, from
// its middle, that feels for what it lands on.
const GameTable<int32_t> kLordPieceFall("sword_lord.piece_fall", 6);
const GameTable<int16_t> kLordPieceFeel("sword_lord.piece_feel", 12);
// The sword's boxes (offset x, y, half width, height) and which by picture.
const GameTable<int8_t> kLordSwordBoxes("sword_lord.sword_boxes", 84);
const GameTable<uint8_t> kLordSwordBoxOf("sword_lord.sword_box_of", 30);

namespace lord {
enum Step { INIT, LAND, STAND, PACE, SWEEP, STAB, FALL };
constexpr int16_t kFeet[] = {0, 30, 24, 0};
constexpr int16_t kLand[] = {0, 30, 0, 4, 24, -4, -48, 0};

void face(Enemy& e, EnemyContext& c) { e.flip = side(e, c) & 1; }
fx back_off(const Enemy& e) { return e.flip ? FX(1) : FX(-1); }  // away from him

void wall_stop(Enemy& e, EnemyContext& c) {
  if (collision2(e, c, kFeet) & 0x60) { e.x -= e.vx; e.vx = 0; }
}

void resume(Enemy& e, EnemyContext& c) {
  e.pose = e.pose_timer = 0;
  e.delay = kLordWaits[size_t(c.rnd() & 3)];
  e.vx = back_off(e);
  e.anchor = 0;  // dust not yet raised
  e.step_s = 0;
  e.step = PACE;
}

void dust(Enemy& e, EnemyContext& c, int count, int params, int dx, int index) {
  spawn_explosion_variants(c, e, count, params, dx, 30, index, e.flip ? 4 : -4);
}

// The glow it shatters in: a 64 px picture scaled up from nothing (scale
// in 4096ths in aux_state, size in alpha, shade in pal2, stage in timer2).
void glow(Enemy& e, EnemyContext& c) {
  int& scale = e.aux_state;
  switch (e.timer2) {
    case 0:
      scale = 0;
      e.pal2 = 0x80;
      c.sfx_at(sfx::NOISE_SWEEP_DOWN_A, px(e) - c.cam_x, py(e) - c.cam_y);
      e.timer2 = 1;
      [[fallthrough]];
    case 1:
      scale += 0x300;
      if (scale > 0x1800) { e.pal2 = 0x28; e.timer2 = 2; }
      break;
    case 2:
      scale += 0x180;
      if (scale > 0x2000) { e.pal2 = 0x40; e.timer2 = 3; }
      break;
    case 3:
      scale += 0x40;
      if (scale > 0x2800) e.timer2 = 4;
      [[fallthrough]];
    case 4:
      scale += 0x40;
      if (--e.pal2 <= 0) { e.pal2 = 0; e.timer2 = 5; }
      break;
  }
  e.alpha = 0x40 * scale >> 12;
}

void shed(Enemy& e, EnemyContext& c, int piece) {
  Enemy p = child(e, EnemyKind::SwordLordPiece);
  p.anim_set = e.anim_set;
  p.palette = e.palette;
  p.params = piece;
  p.z = e.z;
  spawn(c, p);
}
}  // namespace lord

void update_sword_lord(Enemy& e, EnemyContext& c) {
  using namespace lord;
  if (!kLordPace.loaded()) return;
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if (e.defeated && e.step < FALL) {
    c.sfx_at(sfx::SWORD_LORD_DEATH, sx, sy);
    e.hitbox_state = 0;
    e.pose = e.pose_timer = 0;
    e.step_s = 0;
    e.step = FALL;
    e.z -= 1;
    e.timer2 = 0;
  }
  switch (e.step) {
    case INIT: {
      const auto* in = c.init_for(0x09);
      if (in) { e.anim_set = in->at(0); e.palette = in->at(3); e.frame = in->at(1); }
      face(e, c);
      Enemy sword = child(e, EnemyKind::SwordLordReach);
      sword.tag = e.tag;
      sword.contact_damage = e.alpha;
      sword.element = e.spin;
      sword.flags = 0;
      spawn(c, sword);
      e.step = LAND;
      break;
    }
    case LAND:
      if (collision3(e, c, kLand) & 1) e.step = STAND;
      break;
    case STAND:
      animate(e, kLordStand);
      face(e, c);
      if (dist_x(e, c) < 0x60) {
        e.pose = e.pose_timer = 0;
        e.delay = kLordWaits[size_t(c.rnd() & 3)];
        e.step = PACE;
        e.vx = back_off(e);
      }
      break;
    case PACE: {
      animate(e, kLordPace);
      if (collision2(e, c, kFeet) & 0x60) { e.x -= e.vx; e.vx = -e.vx; }
      const int d = dist_x(e, c);
      if (d > 0x60) e.vx = -back_off(e);
      if (d < 0x40) e.vx = back_off(e);
      if (e.timer++ > e.delay) {
        e.pose = e.pose_timer = 0;
        e.timer = 0;
        e.vx = 0;
        if (c.rnd() % 2) {
          e.step = SWEEP;
        } else {
          e.anchor = 1;  // the stab's dust waits for its lunge
          e.step = STAB;
        }
      }
      break;
    }
    case SWEEP:
      wall_stop(e, c);
      if (!animate(e, kLordSweep)) { resume(e, c); break; }
      if (e.frame == 9 && !e.step_s) {
        c.sfx_at(sfx::SWORD_LORD_SWIPE_ATTACK, sx, sy);
        c.sfx_at(sfx::WHIP_TWIRL_SWISH, sx, sy);
        e.vx = -back_off(e) * 4;
        e.step_s = 1;
      }
      if (e.frame == 13) {
        e.vx = 0;
        if (!e.anchor) {
          dust(e, c, 4, 1, -16, 1);
          dust(e, c, 4, 1, 16, 1);
          e.anchor = 1;
        }
      }
      break;
    case STAB:
      wall_stop(e, c);
      e.step_s ^= 1;
      if (!animate(e, kLordStab)) { resume(e, c); break; }
      if (e.frame == 19 && e.step_s) {
        if (!e.pose_timer) c.sfx_at(sfx::STOMP_HARD_E, sx, sy);
        dust(e, c, 2, 1, e.flip ? 8 : -8, 0);
      }
      if (e.frame == 18) {
        e.vx = -back_off(e) * 4;
        e.anchor = 0;
      }
      if (e.frame == 17) {
        e.vx = 0;
        if (!e.anchor) {
          dust(e, c, 5, 3, -16, 0);
          dust(e, c, 5, 3, 16, 0);
          c.sfx_at(sfx::SWORD_LORD_STAB_ATTACK, sx, sy);
          c.sfx_at(sfx::WEAPON_SWISH_B, sx, sy);
          c.sfx_at(sfx::STOMP_HARD_D, sx, sy);
          e.anchor = 1;
        }
      }
      break;
    case FALL:
      switch (e.step_s) {
        case 0:
          if ((c.rnd() & 7) == 0) {
            Enemy x = child(e, EnemyKind::IntenseExplosion);
            set_px(x, px(e) + 0x20 - (c.rnd() & 0x2F));
            set_py(x, py(e) + 0x20 - (c.rnd() & 0x3F));
            spawn(c, x);
          }
          if (!animate(e, kLordReel)) {
            Enemy x = child(e, EnemyKind::Explosion);
            x.params = 3;
            spawn(c, x);
            c.sfx_at(sfx::FAST_STUTTER_EXPLODE, sx, sy);
            e.pose = e.pose_timer = 0;
            e.step_s = 1;
          }
          break;
        case 1:
        case 2:
          if (e.step_s == 1 && e.frame == 29) { shed(e, c, 0); e.step_s = 2; }
          if (!e.pose_timer && e.pose == 1) c.sfx_at(sfx::ANIME_SWORD_B, sx, sy);
          if (!animate(e, kLordKneel)) {
            for (int i = 1; i < 6; ++i) shed(e, c, i);
            e.frame = 0;
            e.timer = 0x30;
            e.step_s = 3;
          }
          break;
        case 3:
          if (!--e.timer) {
            c.sfx_at(sfx::SWORD_LORD_EXPLODE, sx, sy);
            e.gone = true;
            return;
          }
          break;
      }
      if (e.step_s) glow(e, c);
      break;
  }
}

void update_sword_reach(Enemy& e, EnemyContext& c) {
  const Enemy* lord = partner(c, e, EnemyKind::SwordLord);
  if (!lord) { e.gone = true; return; }
  e.step = 1;
  int f = lord->frame;
  if (f > 29 || f < 0) f = 0;
  const int b = kLordSwordBoxOf[size_t(f)];
  e.off_back = kLordSwordBoxes[size_t(b * 4)];
  e.off_y = kLordSwordBoxes[size_t(b * 4 + 1)];
  e.half_w = kLordSwordBoxes[size_t(b * 4 + 2)];
  e.half_h = kLordSwordBoxes[size_t(b * 4 + 3)];
  e.flip = lord->flip;
  e.x = lord->x;
  e.y = lord->y;
  e.max_hp = e.hp = 0;
  e.hitbox_state = lord->step >= lord::FALL ? 0 : 1;
}

void update_sword_piece(Enemy& e, EnemyContext& c) {
  const int i = std::clamp(e.params, 0, 5);
  const auto feel = [&] {
    return std::pair{px(e) + (e.flip ? 1 : -1) * kLordPieceFeel[size_t(i * 2)],
                     py(e) + kLordPieceFeel[size_t(i * 2 + 1)]};
  };
  const auto burst = [&](int x, int y) {
    Enemy b = child(e, EnemyKind::Explosion);
    b.params = 2;
    set_px(b, x);
    set_py(b, y);
    spawn(c, b);
  };
  switch (e.step) {
    case 0:
      e.hitbox_state = 0;
      e.frame = i + 30;
      e.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
      e.z -= 1;
      e.step = 1;
      break;
    case 1: {
      move(e);
      e.vy += kLordPieceFall[size_t(i)];
      const auto [x, y] = feel();
      if (!col(c, x, y).effects) break;
      if (i < 2) { burst(x, y); e.gone = true; return; }
      e.opacity = 0xA0;
      e.step = 2;
      break;
    }
    case 2: {
      const auto [x, y] = feel();
      if (c.rnd() & 0xF) burst(x, y);
      e.opacity -= 4;
      if (e.opacity <= 0) e.gone = true;
      break;
    }
  }
}

// ---------------------------------------------------------------------------
// Armor Lord (decomp: st/e_armor_lord.h, without GUARDIAN). It stands until
// Alucard comes within 160 px, then paces at a quarter px a frame, backing
// off inside 80 px and closing past 112, turning to him each step. After a
// wait of 32, 24, 48 or 40 frames (by chance) it attacks, picked from an
// eight-way table: an overhead slash that lunges 4 px a frame and shakes the
// screen; a sword thrust along the floor that sends a wave of fire columns
// creeping ahead; or a kneel behind a hail of fireballs from the blade. When
// Alucard starts an attack it may (one time in two) raise a glowing shield,
// which nothing gets through while it builds. Its sword and fireballs are a
// hitbox of their own following the picture. In the Outer Wall it never
// steps past x 144 of its room, and once beaten it does not come back.

const GameTable<uint8_t> kArmorAttacks("armor_lord.attacks", 8);
const GameTable<int16_t> kArmorWaits("armor_lord.waits", 4);
const GameTable<uint8_t> kArmorWalk("armor_lord.walk", 10);
const GameTable<uint8_t> kArmorCharge("armor_lord.charge", 24);
const GameTable<uint8_t> kArmorFireball("armor_lord.fireball", 6);
const GameTable<uint8_t> kArmorRise("armor_lord.rise", 8);
const GameTable<uint8_t> kArmorSlice("armor_lord.slice", 24);
const GameTable<uint8_t> kArmorFlame("armor_lord.flame", 26);
const GameTable<uint8_t> kArmorShield("armor_lord.shield", 10);
const GameTable<uint8_t> kArmorDeath("armor_lord.death", 6);
// The sword's box by picture (pictures 5-30; the rest none): half sizes,
// then offsets (x back from where it faces, y down).
const GameTable<int16_t> kArmorReachSize("armor_lord.reach_sizes", 54);
const GameTable<int16_t> kArmorReachOff("armor_lord.reach_offsets", 54);

namespace armor {
enum Step { INIT, LAND, WAIT, WALK, FIREBALLS, SLASH, FIRE, SHIELD, DIE, FADE };
constexpr int16_t kLand[] = {0, 40, 0, 4, 8, -4, -16, 0};
constexpr int16_t kFeet[] = {0, 40, 8, 0};
constexpr int kFloor = 40;      // px from its middle down to its feet
constexpr int kStageEdge = 0x90;

void face(Enemy& e, EnemyContext& c) { face_player(e, c); }

// The shield it raises (stage in step_s, frames in timer2): up from the
// third picture of the anim, firm when the anim ends, gone 17 frames later.
// Nothing can hurt it from the moment it starts to build.
// Returns false once the shield is gone.
bool shield(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.hitbox_state = 1;
      e.timer2 = 0;
      c.sfx_at(sfx::MAGIC_NOISE_SWEEP, px(e) - c.cam_x, py(e) - c.cam_y);
      e.step_s = 1;
      break;
    case 1:
      if (e.timer2++ > 8) { e.timer2 = 0; e.step_s = 2; }
      break;
    case 3:
      if (e.timer2++ > 15) return false;
      break;
  }
  return true;
}

// The box it is struck on: by picture, nearer or farther ahead and a
// little lower while it kneels.
void body_box(Enemy& e) {
  e.half_h = 0x1C;
  e.off_y = 0xC;
  e.off_back = 0;
  switch (e.frame) {
    case 5: case 16: case 17: case 29: e.off_back = 0x10; break;
    case 12: case 13: case 21: case 25: e.off_back = -2; e.half_h = 0x1A; break;
    case 4: case 6: case 7: case 30: e.off_back = 7; break;
  }
}
}  // namespace armor

void update_armor_lord(Enemy& e, EnemyContext& c) {
  using namespace armor;
  if (!kArmorWalk.loaded()) return;
  const int sx = px(e) - c.cam_x, sy = py(e) - c.cam_y;
  if (e.defeated && e.step < DIE) {
    c.sfx_at(sfx::ARMOR_LORD_DEATH, sx, sy);
    e.hitbox_state = 0;
    e.z -= 4;
    set_step(e, DIE);
  }
  switch (e.step) {
    case INIT: {
      const auto* in = c.init_for(0x22);
      if (in) { e.anim_set = in->at(0); e.palette = in->at(3); e.frame = in->at(1); }
      Enemy sword = child(e, EnemyKind::ArmorLordReach);
      sword.tag = e.tag;
      sword.contact_damage = e.alpha;
      sword.element = e.spin;
      sword.flags = 0;
      spawn(c, sword);
      face(e, c);
      e.step = LAND;
      break;
    }
    case LAND:
      if (collision3(e, c, kLand) & 1) e.step = WAIT;
      break;
    case WAIT:
      if (dist_x(e, c) < 0xA0) set_step(e, WALK);
      break;
    case WALK: {
      if (!e.step_s) {
        face(e, c);
        e.anchor = e.flip;  // the way it walks
        e.timer = kArmorWaits[size_t(c.rnd() & 3)];
        e.step_s = 1;
      }
      if (!animate(e, kArmorWalk)) face(e, c);
      collision2(e, c, kFeet);
      e.vx = e.anchor ? FX(0.25) : FX(-0.25);
      const int d = dist_x(e, c);
      if (d < 0x50) e.anchor = !e.flip;
      if (d > 0x70) e.anchor = e.flip;
      if (!--e.timer) {
        face(e, c);
        set_step(e, kArmorAttacks[size_t(c.rnd() & 7)]);
      }
      // As Alucard strikes, a chance (once a strike) at the shield.
      if (c.player_striking) {
        if (!e.delay && (c.rnd() & 1)) {
          face(e, c);
          set_step(e, SHIELD);
        }
        e.delay = 1;
      } else {
        e.delay = 0;
      }
      break;
    }
    case FIREBALLS:
      switch (e.step_s) {
        case 0:
          if (!animate(e, kArmorCharge)) {
            e.pose = e.pose_timer = 0;
            e.attack_timer = 0x80;
            e.step_s = 1;
          }
          break;
        case 1:
          animate(e, kArmorFireball);
          if (!--e.attack_timer) {
            e.pose = e.pose_timer = 0;
            e.step_s = 2;
          }
          if (e.attack_timer % 7 == 0) c.sfx_at(sfx::WEAPON_SWISH_A, sx, sy);
          break;
        case 2:
          if (!animate(e, kArmorRise)) set_step(e, WALK);
          break;
      }
      break;
    case SLASH:
      if (!e.step_s) {
        e.vx = e.vy = 0;
        e.step_s = 1;
      }
      if (!e.pose_timer && e.frame == 0x14) {
        c.sfx_at(sfx::WHIP_TWIRL_SWISH, sx, sy);
        c.sfx_at(sfx::ARMOR_LORD_ATTACK, sx, sy);
        if (c.shake) *c.shake = true;
      }
      if (!e.pose_timer && e.pose == 5) e.vx = e.flip ? FX(4) : FX(-4);  // the lunge
      collision2(e, c, kFeet);
      e.vx -= e.vx / 8;
      if (!animate(e, kArmorSlice)) set_step(e, WALK);
      break;
    case FIRE:
      if (e.pose > 5 && !e.step_s) {
        c.sfx_at(sfx::FIREBALL_SHOT_A, sx, sy);
        c.sfx_at(sfx::ARMOR_LORD_FIRE_ATTACK, sx, sy);
        // The first column: from under it to 32 px ahead, on its floor.
        Enemy f = child(e, EnemyKind::ArmorLordFlame);
        f.death_x = px(e);
        set_px(f, px(e) + (e.flip ? 0x20 : -0x20));
        set_py(f, py(e) + kFloor);
        f.params = 5;  // columns still to come after it
        f.step = 1;
        f.contact_damage = e.bite_damage;
        f.element = e.cycle;
        f.hitbox_state = 0;
        f.flags = 0;
        f.z = e.z + 2;
        spawn(c, f);
        e.step_s = 1;
      }
      if (!animate(e, kArmorFlame)) set_step(e, WALK);
      break;
    case SHIELD:
      if (!animate(e, kArmorShield)) {
        e.hitbox_state = 3;
        e.step_s = 3;
      }
      if (e.pose > 1 && !shield(e, c)) set_step(e, WALK);
      break;
    case DIE:
      if (!animate(e, kArmorDeath)) {
        set_step(e, FADE);
        e.opacity = 0x80;
      }
      if (c.timer % 8 == 0) {
        c.sfx_at(sfx::EXPLODE_FAST_B, sx, sy);
        const int dx = (c.rnd() & 0x1F) - 0x10;
        const int dy = (c.rnd() & 0x3F) - 0x10;
        blue_knight::burst_at(e, c, EnemyKind::IntenseExplosion, 0, dx, dy);
      }
      break;
    case FADE:
      // It fades out, then burns away where it stood: a ring of flame turns
      // about a light that narrows to a line and shoots up, then leaves
      // sparks (render_armor_lord.cpp draws it all from timer2).
      if (e.opacity > 0) {
        e.opacity -= 2;
        if (!e.opacity) { e.frame = 0; c.sfx_at(sfx::FIREBALL_SHOT_A, sx, sy); }
      } else if (++e.timer2 > ARMOR_BURN_LENGTH) {
        e.gone = true;
        return;
      }
      break;
  }
  if (e.step < DIE) body_box(e);
  if (c.room && c.room->stage == "no1" && px(e) > kStageEdge) set_px(e, kStageEdge);
}

// Its sword (and fireballs): the box for the picture the lord shows; struck
// (and so blocking) only behind the raised shield's picture.
void update_armor_reach(Enemy& e, EnemyContext& c) {
  const Enemy* lord = partner(c, e, EnemyKind::ArmorLord);
  if (!lord || lord->step >= armor::DIE) { e.gone = true; return; }
  // The blue flash of its swing (pictures only): as the thrust along the
  // floor or the overhead slash lands, near twice its size, gone in 3 frames.
  constexpr int THRUST = 0x10, SLASHED = 0x15;
  e.anim_set = lord->anim_set;
  e.palette = lord->palette;
  if (e.step > 1) {  // lit for the picture it holds in delay
    e.opacity -= 0x20;
    if (!--e.timer) e.frame = 0;
    if (lord->frame != e.delay) e.step = 1;
  } else {
    e.step = 1;
    if ((lord->frame == THRUST && lord->step == armor::FIRE) || lord->frame == SLASHED) {
      const bool thrust = lord->frame == THRUST;
      e.step = 2;
      e.delay = lord->frame;
      e.frame = thrust ? 0x20 : 0x21;
      e.scale_x = e.scale_y = thrust ? 0x1C8 : 0x1B8;
      e.blend = blend_mode::ADD;
      e.opacity = 0x60;
      e.timer = 3;
    }
  }
  e.flip = lord->flip;
  e.x = lord->x;
  e.y = lord->y;
  e.max_hp = e.hp = 0;
  const int f = lord->frame;
  e.hitbox_state = f == 30 ? 3 : 1;
  const size_t i = f < 5 || f > 30 ? 0 : size_t(f - 4);
  e.half_w = kArmorReachSize[i * 2];
  e.half_h = kArmorReachSize[i * 2 + 1];
  e.off_back = kArmorReachOff[i * 2];
  e.off_y = kArmorReachOff[i * 2 + 1];
}

// One column of the fire wave. Its leading edge (x) creeps on a px a frame
// from its back edge (death_x) as it rises 2 px a frame (height in alpha,
// up from its floor at y). At 16 px high it lights the next column (params
// more to come) 8 px back from its edge; at 46 it dies down a px a frame.
// Off the floor's end it dies down at once and lights no more. While
// Alucard is within 16 px behind its edge it burns him (a short-lived box,
// then a pause of 6 frames before the next). A column that reached its full
// height leaves an ember (spin; cycle: which picture) that dims out after it.
void update_armor_flame(Enemy& e, EnemyContext& c) {
  const int dir = e.flip ? 1 : -1;
  const int floor_y = py(e);
  if (e.timer) --e.timer;  // until it can burn again
  switch (e.step) {
    case 1: {
      e.alpha += 2;
      set_px(e, px(e) + dir);
      if (!(col(c, px(e), floor_y + 1).effects & fx_bits::SOLID)) {
        e.params = 0;
        e.step = 2;
        break;
      }
      if (e.alpha == 16 && e.params) {
        Enemy n = e;
        n.step = 1;
        n.timer = 0;
        n.alpha = 0;
        n.death_x = px(e) - dir * 8;
        set_px(n, n.death_x + dir * 16);
        n.params = e.params - 1;
        spawn(c, n);
      }
      if (e.alpha >= 46) {
        e.step = 2;
        e.spin = 1;
        e.cycle = c.rnd() & 1;
      }
      break;
    }
    case 2:
      ++e.timer2;
      if (--e.alpha >= 2) break;
      e.step = 3;
      [[fallthrough]];
    case 3:  // only its ember is left
      if (!e.spin || ++e.timer2 > ARMOR_EMBER_LENGTH) e.gone = true;
      return;
  }
  const int dx = (c.player_x - px(e)) * -dir;
  if (dx > 0 && dx < 0x10 && !e.timer) {
    Enemy b = child(e, EnemyKind::ArmorLordBurn);
    const int top = floor_y - e.alpha;
    set_py(b, top);
    b.half_w = 8;
    b.off_back = 8;
    b.half_h = e.alpha / 2;
    b.off_y = b.half_h + 8;
    b.contact_damage = e.contact_damage;
    b.element = e.element;
    b.hitbox_state = 1;
    b.max_hp = b.hp = 0;
    b.flags = 0;
    spawn(c, b);
    e.timer = 6;
  }
}

void update_armor_burn(Enemy& e, EnemyContext&) {
  if (++e.step > 5) e.gone = true;
}

// ---------------------------------------------------------------------------
// The Clock Tower's enemies (decomp: src/st/nz1/e_phantom_skull.c,
// e_flail_guard.c, and the shared src/st/e_harpy.h, e_skull_lord.h,
// e_cloaked_knight.h). Their animations and tables are nz1.* game tables;
// a weapon that is an enemy of its own in the original's table (the harpy's
// dagger, flame and kick, the flail, the knight's sword) takes its numbers
// from its own definition.

namespace ct {
// Takes its pictures and palette from the stage's set-up for an enemy id.
void look(Enemy& e, const EnemyContext& c, int id) {
  const auto* in = c.init_for(id);
  if (!in) return;
  e.anim_set = in->at(0);
  e.frame = in->at(1);
  e.palette = in->at(3);
}
// A weapon or shot with the stats of the definition `name`, where `at` is,
// in its pictures, sharing its tag.
Enemy armed(const EnemyContext& c, const Enemy& at, EnemyKind kind, const char* name) {
  Enemy n = child(at, kind);
  if (c.defs) {
    if (const auto d = c.defs->find(name); d != c.defs->end()) {
      n = make_enemy(d->second, px(at), py(at));
      n.kind = kind;
      n.x = at.x;
      n.y = at.y;
      n.flip = at.flip;
      n.z = at.z;
    }
  }
  n.tag = at.tag;
  n.anim_set = at.anim_set;
  n.palette = at.palette;
  return n;
}
// A picture-only piece (no hitbox) where `at` is, in its pictures.
Enemy piece(const Enemy& at, EnemyKind kind) {
  Enemy n = child(at, kind);
  n.tag = at.tag;
  n.anim_set = at.anim_set;
  n.palette = at.palette;
  return n;
}
void boom(EnemyContext& c, const Enemy& at, int kind, int dx = 0, int dy = 0, int z = -1) {
  Enemy x = child(at, EnemyKind::Explosion);
  x.params = kind;
  set_px(x, px(at) + dx);
  set_py(x, py(at) + dy);
  if (z >= 0) x.z = z;
  spawn(c, x);
}
void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }
// Which way face_player() would turn it (the original's facingLeft).
bool toward_player(const Enemy& e, const EnemyContext& c) { return !(side(e, c) & 1); }
// The original's angle from one point to another: -0x800..0x7FF.
int signed_angle(int dy, int dx) { return ((iatan2(dy, dx) + 0x800) & 0xFFF) - 0x800; }
// Moves `v` toward `target` by `step`, landing on it once it is closer
// than that; true once there.
bool approach(int& v, int target, int step) {
  if (std::abs(v - target) < step) { v = target; return true; }
  v += v > target ? -step : step;
  return false;
}
// The picture's animation from its start (the original's SetSubStep).
void restart(Enemy& e, int step_s) { e.step_s = step_s; e.pose = e.pose_timer = 0; }
}  // namespace ct

// ---------------------------------------------------------------------------
// A broken spike (e_spikes.h, the parts and the dust). The piece is the
// stage's set 1 frame 14, thrown off away from the wall the spike grew from
// with a little random spread, turning, falling at 0.15625 px a frame more
// each frame; it bounces off floors (half the speed back, spinning four
// times as fast) and walls, and is gone once a bounce leaves it slower than
// 0.1875 px a frame or it leaves the screen.
namespace spike {
enum : int { RIGHT = 1, LEFT = 2, CEILING = 4, FLOOR = 8, HANGING = 16 };  // the way the spike pointed
void throw_off(Enemy& e, EnemyContext& c) {
  const int side = (e.params >> 8) & 0xFF, way = e.params & 0xFF;
  e.anim_set = OVL | 1;
  e.palette = 0;
  e.frame = e.art ? e.art : 14;  // the Catacombs' set has it elsewhere
  e.z = 0xA0;
  e.flags |= eflag::DESTROY_OFF;
  e.vx = e.vy = 0;
  e.rotate = 0;
  int spin = 0;
  if (side & 1) { e.vx += FX(0.5); e.rotate += 16; spin += 8; }
  if (side & 2) { e.vx -= FX(0.5); e.rotate -= 16; spin -= 8; }
  if (way & LEFT) { e.vx -= FX(0.75); e.rotate -= 0x400; spin += 0x40; }
  if (way & RIGHT) { e.vx += FX(0.75); e.rotate += 0x400; spin -= 0x40; }
  if (way & CEILING) { e.vy += FX(0.75); e.rotate -= 0x800; }
  if (way & FLOOR) e.vy -= FX(2.5);
  if (way & HANGING) {  // Olrox's Quarters' all hang: their pieces drop as they are
    e.anim_set = OVL | 2;
    e.vy += FX(0.75);
  }
  e.vx += fx(c.rnd() & 3) * 0x2000 - FX(0.1875);
  e.vy += fx(c.rnd() & 3) * 0x2000 - FX(0.1875);
  spin += (c.rnd() & 3) * 16 - 24;
  e.spin = spin;
  e.step = 1;
}
}  // namespace spike

void update_spike_piece(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    spike::throw_off(e, c);
    return;
  }
  e.x += e.vx;
  e.y += e.vy;
  e.vy += FX(0.15625);
  e.rotate += e.spin;
  const Collider at = col(c, px(e), py(e));
  if (!at.effects) return;
  if (at.effects & fx_bits::SOLID) {
    e.vy = -e.vy / 2;
    e.spin *= 4;
  }
  if (at.effects & fx_bits::SIDE) e.vx = -e.vx;
  if (std::abs(e.vy) < FX(0.1875)) e.gone = true;
}

// The dust: DRA's set 8, frames 1-6 (two frames each, the last four) in
// palette 0x161, drifting toward Alucard at 40/16 px a frame.
void update_spike_dust(Enemy& e, EnemyContext& c) {
  constexpr int kLife = 14;  // frames 1-5 two each, then frame 6 for four
  if (e.step != 0) {
    e.x += e.vx;
    e.y += e.vy;
    const int age = kLife - --e.timer;
    e.frame = age >= 10 ? 6 : 1 + age / 2;
    if (e.timer <= 0) e.gone = true;
    return;
  }
  e.step = 1;
  e.timer = kLife;
  e.frame = 1;
  e.anim_set = 8;
  e.palette = 0x8000 | (e.art_pal ? e.art_pal : 0x161);
  e.z = 0xA0;
  const int toward = heading_to(c.player_x - px(e), c.player_y - py(e));
  fly_heading(e, toward, 40);
}

// ---------------------------------------------------------------------------
// Phantom Skull (e_phantom_skull.c). A glowing skull that lunges: it picks
// a heading at Alucard (a little to one side or the other) and one of four
// accelerations, speeds up to 24/16 px a frame and back down to nothing,
// shedding a fading copy of itself every 6 frames, then turns to him and
// chatters before the next lunge. Struck, it heads straight away from him
// and speeds off. Beaten, it howls and bursts.

const GameTable<uint8_t> kSkullChatter("nz1.phantom_skull_chatter", 36);
const GameTable<int16_t> kSkullPush("nz1.phantom_skull_push", 4);

namespace phantom {
enum Step { SETUP, AIM, LUNGE, CHATTER };
constexpr int ID = 0x043;
constexpr int TOP_SPEED = 24 << 12;  // its speed is in 1/4096ths
// Its heading at Alucard, as the original keeps it (a quarter turn on).
int heading_at_player(const Enemy& e, const EnemyContext& c) {
  return (heading_to(c.player_x - px(e), c.player_y - py(e)) + 0x40) & 0xFF;
}
}  // namespace phantom

// e.turn: heading; e.timer: speed and e.delay its change (1/4096 px);
// e.sub: slowing down; e.cycle: frames since the last copy.
namespace phantom {
// Picks its next lunge: a heading near Alucard's and how hard it pushes.
void take_aim(Enemy& e, EnemyContext& c) {
  face_player(e, c);
  const int skew = (c.rnd() & 3) * 0x10 - 0x15;
  e.turn = (heading_at_player(e, c) + skew) & 0xFF;
  e.delay = kSkullPush[size_t(c.rnd() & 3)];
  e.sub = 0;
}
// Travels a frame at its speed, then gains or sheds speed; true once it
// has slowed to a stop.
bool travel(Enemy& e) {
  move(e);
  const int whole = e.timer >> 12;
  e.vx = fx(isin(e.turn << 4) * whole);
  e.vy = fx(isin(((e.turn - 0x40) & 0xFF) << 4) * whole);
  if (!e.sub) {
    e.timer += e.delay;
    if (e.timer > TOP_SPEED) {  // past the top: held there, and easing off from the next frame
      e.timer = TOP_SPEED;
      e.sub = 1;
    }
    return false;
  }
  e.timer -= e.delay;
  if (e.timer >= 0) return false;
  e.timer = 0;
  e.sub = 0;
  return true;
}
}  // namespace phantom

void update_phantom_skull(Enemy& e, EnemyContext& c) {
  using namespace phantom;
  if (e.defeated) {
    ct::noise(c, e, sfx::GHOST_ENEMY_HOWL);
    ct::boom(c, e, 2);
    e.gone = true;
    return;
  }
  if (e.hit_flags & 0x1F) {  // struck: off directly away from him
    e.turn = (heading_at_player(e, c) + 0x80) & 0xFF;
    e.delay = 0x1800;
    e.sub = 0;
    e.step = LUNGE;
  }
  if (e.step == SETUP) {
    ct::look(e, c, ID);
    e.blend |= 0x30;
    e.step = AIM;
  } else if (e.step == AIM) {
    take_aim(e, c);
    e.step = LUNGE;
  } else if (e.step == LUNGE) {
    if (travel(e)) {
      face_player(e, c);
      e.step = CHATTER;
    }
    if (++e.cycle > 5) {
      e.cycle = 0;
      spawn(c, ct::piece(e, EnemyKind::PhantomSkullTrail));
    }
  } else {
    const bool looped = !animate(e, kSkullChatter);
    if (e.pose_timer == 0 && e.pose % 4 == 0) ct::noise(c, e, sfx::SKULL_BONK);
    if (looped) e.step = AIM;
  }
}

void update_phantom_trail(Enemy& e, EnemyContext&) {
  if (e.step == 0) {
    e.frame = 0x12;
    e.blend |= 0x30;
    e.opacity = 0x40;
    e.step = 1;
    return;
  }
  e.opacity -= 2;
  if (e.opacity < 5) e.gone = true;
}

// ---------------------------------------------------------------------------
// Flail Guard (e_flail_guard.c). A skeleton with a ball and chain. Once
// Alucard is within 80 px across it shuffles 4 px a step, four strides one
// way, then whirls the flail overhead and slams it down ahead of it, and
// shuffles back the other way. Beaten, it clatters apart into eight bones
// that fly up and each burst after a while.

const GameTable<int32_t> kGuardFling("nz1.flail_guard_fling", 16);
const GameTable<uint8_t> kGuardFuse("nz1.flail_guard_fuse", 8);
const GameTable<uint8_t> kGuardShuffle("nz1.flail_guard_shuffle", 12);
const GameTable<uint8_t> kGuardSwing("nz1.flail_guard_swing", 13);
const GameTable<int16_t> kGuardBoneBurst("nz1.flail_guard_bone_burst", 16);
const GameTable<int16_t> kGuardFeet("nz1.flail_guard_feet", 8);
const GameTable<int16_t> kGuardHold("nz1.flail_guard_hold", 4);

namespace guard {
enum Step { SETUP, WAIT, SHUFFLE, SWING, BREAK };
constexpr int ID = 0x044;
}  // namespace guard

// e.anchor: which way it shuffles (1: back from where it faces); e.timer:
// strides taken.
void update_flail_guard(Enemy& e, EnemyContext& c) {
  using namespace guard;
  if (e.defeated && e.step < BREAK) {
    ct::noise(c, e, sfx::SKELETON_DEATH_A);
    e.step = BREAK;
  }
  switch (e.step) {
    case SETUP: {
      ct::look(e, c, ID);
      e.off_y = 2;
      face_player(e, c);
      e.off_back = 4;
      e.blend |= 0x10;
      spawn(c, ct::armed(c, e, EnemyKind::FlailGuardFlail, "flail_guard_flail"));
      e.step = WAIT;
      break;
    }
    case WAIT:
      collision3(e, c, kGuardFeet);
      if (dist_x(e, c) < 0x50) {
        e.anchor = e.flip;
        e.timer = 0;
        e.step = SHUFFLE;
      }
      break;
    case SHUFFLE:
      if (!animate(e, kGuardShuffle)) ++e.timer;
      if (e.pose_timer == 0) set_px(e, px(e) + (e.anchor ? -4 : 4));
      if (e.timer >= 4) {
        e.timer = 0;
        e.pose = e.pose_timer = 0;
        e.anchor ^= 1;
        e.step = SWING;
      }
      break;
    case SWING:
      if (!animate(e, kGuardSwing)) {
        e.pose = e.pose_timer = 0;
        e.step = SHUFFLE;
      }
      if (e.pose_timer == 0 && e.pose == 1) ct::noise(c, e, sfx::BONE_THROW);
      if (e.pose_timer == 0 && e.pose == 3) ct::noise(c, e, sfx::FAST_SWORD_SWISHES);
      break;
    case BREAK: {
      const bool left = ct::toward_player(e, c);
      for (int i = 0; i < 8; ++i) {
        Enemy b = ct::piece(e, EnemyKind::FlailGuardBone);
        b.params = i;
        const fx across = kGuardFling[size_t(i * 2)];
        b.vx = left ? -across : across;
        b.vy = -kGuardFling[size_t(i * 2 + 1)];
        b.timer = kGuardFuse[size_t(i)];
        spawn(c, b);
      }
      ct::boom(c, e, 3);
      e.gone = true;  // its flail goes with it
      break;
    }
  }
}

void update_flail_guard_bone(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.frame = e.params + 8;
    e.step = 1;
    return;
  }
  move(e);
  e.vy += FX(0.25);
  if (e.timer-- > 0) return;
  const size_t at = size_t(std::clamp(e.frame - 8, 0, 7) * 2);
  const int dx = kGuardBoneBurst[at];
  ct::boom(c, e, 1, e.flip ? -dx : dx, kGuardBoneBurst[at + 1]);
  c.sfx(sfx::EXPLODE_B);
  e.gone = true;
}

// The flail follows the guard's picture: held behind its back (pictures 2
// to 4) it swings on a 16 px chain; whirled overhead (7) it is wound back;
// slammed down (6) it sweeps a 20 px arc out ahead. It hurts by a quarter,
// an eighth, a half or all of its attack as it goes.
// e.turn: the chain's angle and e.anchor its swing; e.delay how that
// changes; e.attack_timer the full attack. path: the chain's root and
// reach (x, y, dx, dy), empty while it is hidden.
namespace guard {
struct Chain { int root_x, root_y, len; bool reach_out; };
// Where the chain hangs from for the guard's picture, and how long it is.
Chain chain_for(const Enemy& g) {
  const int ahead = g.flip ? 1 : -1;
  if (g.frame == 6) return {px(g) + 64 * ahead, py(g), 20, g.flip};
  return {px(g) - 51 * ahead, py(g) + kGuardHold[size_t(g.frame - 2)], 16, !g.flip};
}
// Held: the swing gathers pace, and once it has swung past the bottom it
// rocks back and forth.
void rock(Enemy& e) {
  e.turn += e.anchor;
  e.anchor += e.delay;
  if (e.anchor > 0) e.step_s |= 1;
  const bool far = e.anchor < -0x70 || e.anchor > 0x70;
  if (e.step_s && far) e.delay = -e.delay;
}
}  // namespace guard

void update_guard_flail(Enemy& e, EnemyContext& c) {
  using namespace guard;
  const Enemy* g = partner(c, e, EnemyKind::FlailGuard);
  if (!g) { e.gone = true; return; }
  if (e.step == 0) {
    e.step = 1;
    e.attack_timer = e.contact_damage;
    e.contact_damage /= 4;
    e.delay = 8;
    e.turn = 0x100;
  }
  e.path.clear();
  const int pose = g->frame;
  const bool slam = pose == 6, held = pose >= 2 && pose <= 4;
  if (!slam && !held) {
    e.frame = 0;
    e.hitbox_state = 0;
    if (pose == 5) e.anchor = 0x200;
    if (pose == 7) {  // wound back for the slam
      e.contact_damage = e.attack_timer / 2;
      e.turn = 0x360;
      e.anchor = -0x110;
      e.delay = 8;
      e.step_s = 0;
    }
    return;
  }
  if (slam) e.turn += g->flip ? e.anchor : -e.anchor;
  const Chain ch = chain_for(*g);
  int dx = (icos(e.turn) * ch.len) >> 12;
  if (ch.reach_out) dx = -dx;
  const int dy = (isin(e.turn) * ch.len) >> 12;
  if (slam) {
    e.anchor -= 8;
    e.contact_damage = e.attack_timer;
  } else {
    rock(e);
    e.contact_damage = e.attack_timer / 8;
  }
  e.frame = 17;
  e.hitbox_state = 1;
  set_px(e, ch.root_x + dx);
  set_py(e, ch.root_y + dy);
  e.path = {ch.root_x, ch.root_y, dx, dy};
}

// ---------------------------------------------------------------------------
// Harpy (e_harpy.h). It bobs in the air until Alucard comes within 112 px
// across and 64 up or down, then shows off: a flourish, a full turn, and a
// dagger flung at him. From then on it circles a point 96 px from him,
// every so often (64, 32, 128 or 192 frames) either swooping at him feet
// first or, when he is further off up or down than across, darting ahead
// and spitting three flames. Struck, it is knocked back in a burst of
// feathers. Beaten, it shrieks, turns over and falls, bursting into flame.

const GameTable<uint8_t> kHarpyCircle("nz1.harpy_circle", 12);
const GameTable<uint8_t> kHarpyDart("nz1.harpy_dart", 12);
const GameTable<uint8_t> kHarpyHover("nz1.harpy_hover", 12);
const GameTable<uint8_t> kHarpyFlourish("nz1.harpy_flourish", 18);
const GameTable<uint8_t> kHarpyThrow("nz1.harpy_throw", 12);
const GameTable<uint8_t> kHarpyKick("nz1.harpy_kick", 20);
const GameTable<uint8_t> kHarpyHurt("nz1.harpy_hurt", 12);
const GameTable<uint8_t> kHarpyFall("nz1.harpy_fall", 10);
const GameTable<uint8_t> kHarpyFlame("nz1.harpy_flame", 10);
const GameTable<int8_t> kHarpyKickBoxes("nz1.harpy_kick_boxes", 24);
const GameTable<uint8_t> kHarpyKickBoxOf("nz1.harpy_kick_box_of", 16);
const GameTable<int16_t> kHarpyWaits("nz1.harpy_waits", 4);

namespace harpy {
enum Step { SETUP, HOVER = 2, SHOW_OFF = 4, CIRCLE, SWOOP = 7, FLAMES = 11, HURT, FALL = 14 };
constexpr int ID = 0x0EF;
void flap(Enemy& e, EnemyContext& c) {
  if (e.pose == 1 && e.pose_timer == 0) ct::noise(c, e, sfx::HARPY_WING_FLAP);
}
void feather(Enemy& e, EnemyContext& c, int dx, int dy) {
  Enemy f = ct::piece(e, EnemyKind::HarpyFeather);
  set_px(f, px(e) + dx);
  set_py(f, py(e) + dy);
  f.z = e.z + 1;
  spawn(c, f);
}
}  // namespace harpy

// e.turn: its bob's angle; e.timer: frames to its next attack; e.delay:
// frames before it picks a new spot on its circle, e.anchor that spot's
// angle, e.timer2 its speed; e.cycle: wingbeats; aux_x/aux_y: where it
// swoops to (room px).
void update_harpy(Enemy& e, EnemyContext& c) {
  using namespace harpy;
  if ((e.step & 1) && (e.hit_flags & 3)) set_step(e, HURT);
  if (e.defeated && e.step != FALL) {
    ct::noise(c, e, sfx::HARPY_DEATH);
    set_step(e, FALL);
  }
  switch (e.step) {
    case SETUP:
      ct::look(e, c, ID);
      e.z = 0x9C;
      e.timer = 0x80;
      spawn(c, ct::armed(c, e, EnemyKind::HarpyKick, "harpy_kick"));
      set_step(e, HOVER);
      [[fallthrough]];
    case HOVER:
      face_player(e, c);
      animate(e, kHarpyHover);
      flap(e, c);
      move(e);
      e.turn = (e.turn + 0x20) & 0xFFF;
      e.vx = fx(icos(e.turn) * 2);
      e.vy = fx(isin(e.turn) * 8);
      if (dist_x(e, c) < 0x70 && dist_y(e, c) < 0x40) set_step(e, SHOW_OFF);
      break;
    case SHOW_OFF:
      if (e.step_s == 0) {
        if (!animate(e, kHarpyFlourish)) {
          e.frame = 8;
          e.rotate = 0;
          ++e.step_s;
        }
        flap(e, c);
      } else if (e.step_s == 1) {
        e.rotate += 0x100;
        if (e.rotate > 0x1000) {
          e.rotate = 0;
          e.frame = 10;
          ct::restart(e, 2);
        }
      } else {
        if (!animate(e, kHarpyThrow)) set_step(e, CIRCLE);
        if (e.pose_timer == 0 && e.pose == 3) {
          ct::noise(c, e, sfx::GUARD_TINK);
          Enemy d = ct::armed(c, e, EnemyKind::HarpyDagger, "harpy_dagger");
          set_px(d, px(e) + (e.flip ? 0x10 : -0x10));
          set_py(d, py(e) + 0x20);
          int dx = c.player_x - px(d);
          const int dy = c.player_y - py(d);
          if (!e.flip) dx = -dx;
          d.rotate = std::clamp(ct::signed_angle(-dy, dx), -0x300, 0x100);
          d.z = e.z;
          spawn(c, d);
        }
      }
      break;
    case CIRCLE: {
      if (e.step_s == 0) {
        e.timer2 = 0;
        e.delay = 0;
        ++e.step_s;
      }
      face_player(e, c);
      animate(e, kHarpyCircle);
      flap(e, c);
      move(e);
      if (!e.delay) {
        e.delay = 64;
        e.timer2 = 0;
        e.anchor = (c.rnd() & 0x3F) * 0x10;
      } else {
        --e.delay;
      }
      const int a = e.anchor + 0x200;
      const int dx = c.player_x - px(e) + ((icos(a) * 0x60) >> 12);
      const int dy = c.player_y - py(e) - ((isin(a) * 0x60) >> 12);
      if (std::abs(dx) < 6) e.delay = 0;
      const int toward = iatan2(dy, dx);
      e.vx = fx((int64_t(e.timer2) * icos(toward)) >> 12);
      e.vy = fx((int64_t(e.timer2) * isin(toward)) >> 12);
      e.turn = (e.turn + 0x20) & 0xFFF;
      e.vy += isin(e.turn) * 8;
      e.timer2 = std::min(e.timer2 + FX(3.0 / 64), FX(1.25));
      if (!--e.timer) {
        e.timer = kHarpyWaits[size_t(c.rnd() & 3)];
        set_step(e, dist_x(e, c) < dist_y(e, c) ? FLAMES : SWOOP);
      }
      break;
    }
    case FLAMES:
      if (e.step_s == 0) {
        face_player(e, c);
        e.cycle = 0;
        ++e.step_s;
      }
      if (e.step_s == 1) {
        e.vx = e.flip ? FX(1.25) : -FX(1.25);
        move(e);
        flap(e, c);
        if (!animate(e, kHarpyDart)) ++e.cycle;
        if (e.cycle > 2) ++e.step_s;
      } else {
        ct::noise(c, e, sfx::FM_EXPLODE_SWISHES);
        for (int i = 0; i < 3; ++i) {
          Enemy f = ct::armed(c, e, EnemyKind::HarpyFlame, "harpy_flame");
          f.params = i;
          f.z = e.z - 1;
          spawn(c, f);
        }
        set_step(e, CIRCLE);
      }
      break;
    case SWOOP:
      if (e.step_s == 0) {
        face_player(e, c);
        const int tx = c.player_x + (e.flip ? 0x20 : -0x20), ty = c.player_y;
        e.aux_x = tx;
        e.aux_y = ty;
        const int a = iatan2(ty - py(e), tx - px(e));
        e.vx = fx(icos(a) * 48);
        e.vy = fx(isin(a) * 48);
        e.frame = 1;
        ++e.step_s;
      }
      move(e);
      if (e.step_s == 1) {
        if (std::abs(int(e.aux_x) - px(e)) < 24 && std::abs(int(e.aux_y) - py(e)) < 24) ct::restart(e, 2);
      } else {
        e.vx -= e.vx / 32;
        e.vy -= e.vy / 32;
        if (e.pose == 3 && e.pose_timer == 0) ct::noise(c, e, sfx::AXE_KNIGHT_WEAPON_BREAK);
        if (!animate(e, kHarpyKick)) set_step(e, CIRCLE);
      }
      break;
    case HURT:
      if (e.step_s == 0) {
        e.vx = ct::toward_player(e, c) ? FX(2) : -FX(2);
        ct::noise(c, e, sfx::HARPY_ATTACK);
        ++e.step_s;
      }
      move(e);
      e.vx -= e.vx / 32;
      e.vy -= e.vy / 32;
      if (e.pose < 4 && (c.timer & 1)) feather(e, c, e.flip ? 0x10 : -0x10, -8);
      if (!animate(e, kHarpyHurt)) set_step(e, CIRCLE);
      break;
    case FALL:
      if (e.step_s == 0) {
        e.hitbox_state = 0;
        e.flags |= eflag::DESTROY_OFF;
        ++e.step_s;
      }
      if (e.step_s == 1) {
        if (!animate(e, kHarpyFall)) {
          e.flags |= eflag::DESTROY_BARELY_OFF;
          ++e.step_s;
        }
        e.rotate += 0x10;
        if (c.timer & 1) feather(e, c, 0, 0);
      } else {
        move(e);
        e.vy += FX(1.0 / 16);
        e.rotate += 0x20;
        if (!(c.timer & 3)) {
          const int dx = (c.rnd() & 0x1F) - 0x10;
          const int dy = (c.rnd() & 0x1F) - 0x10;
          ct::boom(c, e, 1, dx, dy, e.z + 1);
        }
      }
      break;
  }
}

// Its feet: a hitbox that follows its pictures.
void update_harpy_kick(Enemy& e, EnemyContext& c) {
  const Enemy* h = partner(c, e, EnemyKind::Harpy);
  if (!h || h->step == harpy::FALL) { e.gone = true; return; }
  e.step = 1;
  e.flip = h->flip;
  e.x = h->x;
  e.y = h->y;
  const int f = h->frame > 13 || h->frame < 0 ? 0 : h->frame;
  const size_t b = size_t(kHarpyKickBoxOf[size_t(f)]) * 4;
  e.off_back = kHarpyKickBoxes[b];
  e.off_y = kHarpyKickBoxes[b + 1];
  e.half_w = kHarpyKickBoxes[b + 2];
  e.half_h = kHarpyKickBoxes[b + 3];
  e.frame = 0;
}

// The dagger: flies spinning along the angle it was thrown at (rotate);
// struck down, it bounces back up and falls away.
void update_harpy_dagger(Enemy& e, EnemyContext&) {
  if (e.defeated && e.step != 2) set_step(e, 2);
  switch (e.step) {
    case 0: {
      e.frame = 18;
      const int a = e.flip ? -e.rotate : 0x800 + e.rotate;
      e.flip = false;
      e.vx = fx(icos(a) * 48);
      e.vy = fx(isin(a) * 48);
      e.step = 1;
      [[fallthrough]];
    }
    case 1:
      move(e);
      e.rotate += 0x80;
      break;
    case 2:
      if (e.step_s == 0) {
        e.vx = -e.vx;
        e.vy = -FX(4);
        e.hitbox_state = 0;
        e.flags |= eflag::DESTROY_BARELY_OFF;
        ++e.step_s;
      }
      move(e);
      e.vy += FX(3.0 / 16);
      e.rotate -= 0xC0;
      break;
  }
}

// A flame: one of a fan of three (params 0..2), flying out and leaving a
// fading copy of itself every frame (params picture << 8).
void update_harpy_flame(Enemy& e, EnemyContext& c) {
  if (e.defeated) {
    ct::boom(c, e, 0);
    e.gone = true;
    return;
  }
  switch (e.step) {
    case 0: {
      e.scale_x = e.scale_y = 0x200;
      if (e.params & 0xFF00) {
        e.frame = e.params >> 8;
        e.hitbox_state = 0;
        e.opacity = 0x40;
        e.blend = 0x30;
        e.step = 2;
        return;
      }
      e.frame = 0x13;
      int a = e.params * 0x180 - 0x180;
      a = e.flip ? -a : a + 0x800;
      e.rotate = a + 0x800;
      e.flip = false;
      e.step = 1;
      [[fallthrough]];
    }
    case 1: {
      const int a = e.rotate - 0x800;
      e.vx = fx(icos(a) * 56);
      e.vy = fx(isin(a) * 56);
      move(e);
      animate(e, kHarpyFlame);
      Enemy copy = ct::piece(e, EnemyKind::HarpyFlame);
      copy.params = e.frame << 8;
      copy.rotate = e.rotate;
      spawn(c, copy);
      break;
    }
    case 2:
      e.opacity -= 8;
      if (e.opacity <= 0) e.gone = true;
      break;
  }
}

void update_harpy_feather(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.frame = 0x18;
    e.flip = c.rnd() & 1;
    const int speed = (c.rnd() & 0x1F) + 0x10;
    const int a = c.rnd() * 6 + 0x900;
    e.vx = fx(speed * icos(a));
    e.vy = fx(speed * isin(a));
    e.step = 1;
  }
  move(e);
  e.rotate += 0x20;
  e.vy += FX(1.0 / 8);
}

// ---------------------------------------------------------------------------
// Skull Lord (e_skull_lord.h). A giant skull with a flickering outline and
// a red eye that follows Alucard. Once he is within 128 px up or down it
// drifts after him, rising or sinking to his height and turning when he
// gets more than 32 px behind it, then coasting to a stop and setting off
// again. Struck, it reels; touching him, it bounces back up. Its colours
// cycle through five palettes every four frames. Beaten, it bursts into
// two dozen shards and fades.

const GameTable<uint8_t> kLordOutline("nz1.skull_lord_outline", 10);

namespace skull {
enum Step { SETUP, WAIT, DRIFT, BOUNCE, BREAK };
constexpr int ID = 0x105;
}  // namespace skull

// e.timer: frames left of this drift or bounce; e.cycle: frames left
// reeling, e.sub its wobble (and whether it is turning); e.alpha: its
// palette's step; e.pal2: its first palette.
void update_skull_lord(Enemy& e, EnemyContext& c) {
  using namespace skull;
  if (e.defeated && e.step != BREAK) {
    ct::noise(c, e, sfx::SKULL_LORD_DEATH);
    set_step(e, BREAK);
  }
  switch (e.step) {
    case SETUP: {
      ct::look(e, c, ID);
      e.pal2 = e.palette;
      e.off_back = 4;
      Enemy outline = ct::piece(e, EnemyKind::SkullLordOutline);
      outline.z = e.z - 4;
      spawn(c, outline);
      Enemy eye = ct::piece(e, EnemyKind::SkullLordEye);
      eye.z = e.z - 2;
      spawn(c, eye);
      e.step = WAIT;
      break;
    }
    case WAIT:
      e.step_s = 0;
      if (dist_y(e, c) < 0x80) set_step(e, DRIFT);
      break;
    case DRIFT:
      if (e.step_s == 0) {
        e.vy = 0;
        e.timer = (c.rnd() & 7) * 0x10 + 0x10;
        e.cycle = 0;
        ++e.step_s;
      }
      if (e.step_s == 1) {
        move(e);
        const int above = py(e) - c.player_y;
        if (e.hit_flags & 3) {
          e.vx >>= 1;
          e.vy >>= 1;
          e.cycle = 0x40;
        }
        if (e.cycle) {
          --e.cycle;
          e.sub ^= 1;
        }
        e.vy = above > 0 ? std::max(e.vy - 0x400, -FX(0.5)) : std::min(e.vy + 0x400, FX(0.5));
        if (e.flip != bool(e.sub)) e.vx = std::min(e.vx + FX(3.0 / 64), FX(1.25));
        else e.vx = std::max(e.vx - FX(3.0 / 64), -FX(1.25));
        if (ct::toward_player(e, c) != e.flip) {
          e.sub = 1;
          if (dist_x(e, c) > 0x20) e.flip = !e.flip;
        } else {
          e.sub = 0;
        }
        if (!--e.timer) ++e.step_s;
      } else {
        move(e);
        e.vx -= e.vx / 16;
        e.vy -= e.vy / 16;
        if (std::abs(e.vx) < FX(0.125)) e.step_s = 0;
      }
      // Its jaw: shut a while (a knock as it shuts), open a moment.
      if (e.pose_timer == 0) {
        if (e.pose == 0) {
          ct::noise(c, e, sfx::SKULL_KNOCK_B);
          e.frame = 1;
          e.pose_timer = (c.rnd() & 0x7F) | 7;
          e.pose = 1;
        } else {
          e.frame = 2;
          e.pose_timer = (c.rnd() & 0xF) | 3;
          e.pose = 0;
        }
      } else {
        --e.pose_timer;
      }
      if (e.hit_flags & 0x80) set_step(e, BOUNCE);
      break;
    case BOUNCE:
      if (e.step_s == 0) {
        e.vx = (side(e, c) & 1) ? FX(0.75) : -FX(0.75);
        e.vy = -FX(2);
        e.frame = 1;
        e.timer = 0x60;
        ++e.step_s;
      }
      move(e);
      e.vx -= e.vx >> 5;
      e.vy -= e.vy >> 5;
      if (!--e.timer) set_step(e, DRIFT);
      break;
    case BREAK:
      switch (e.step_s) {
        case 0:
          e.hitbox_state = 0;
          e.timer = 0x10;
          ++e.step_s;
          [[fallthrough]];
        case 1:
          if (!--e.timer) ++e.step_s;
          break;
        case 2:
          e.frame = 3;
          for (int i = 0; i < 24; ++i) {
            Enemy s = ct::piece(e, EnemyKind::SkullLordShard);
            const int a = (c.rnd() & 0x7F) * 16;
            const int r = (c.rnd() & 0x1F) + 8;
            s.anchor = a;
            set_px(s, px(e) + ((r * icos(a)) >> 12));
            set_py(s, py(e) - ((r * isin(a)) >> 12));
            s.z = (c.rnd() & 1) ? e.z + 1 : e.z - 1;
            spawn(c, s);
          }
          ct::noise(c, e, sfx::SKELETON_DEATH_B);
          e.opacity = 0xC0;
          ++e.step_s;
          break;
        case 3:
          e.opacity -= 4;
          if (e.opacity <= 0) {
            e.frame = 0;
            e.opacity = -1;
            e.timer = 0x100;
            ct::noise(c, e, sfx::NOISE_SWEEP_DOWN_A);
            ++e.step_s;
          }
          break;
        case 4:
          if (!--e.timer) { e.gone = true; return; }
          break;
      }
      break;
  }
  e.palette = e.pal2 + e.alpha;
  e.blend = e.flash ? 0 : 0x30;
  if ((c.timer & 3) == 0 && ++e.alpha > 4) e.alpha = 0;
}

// Its outline: stretched over it, shimmering 3 px side to side and
// swelling up and down, leaving a fading copy every 16 frames (params: a
// copy's picture). When the skull breaks it brightens, then shrinks away.
// e.timer: its age; e.cycle: its brightness (the copies take it).
void update_skull_outline(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.hitbox_state = 0;
    e.blend = 0x70;
    if (e.params) {
      e.frame = e.params;
      e.step = 2;
      return;
    }
    e.scale_x = e.scale_y = 480;
    e.cycle = 0x80;
    e.step = 1;
  }
  if (e.step == 2) {
    e.opacity -= 4;
    if (e.opacity <= 0) e.gone = true;
    return;
  }
  animate(e, kLordOutline);
  const Enemy* s = partner(c, e, EnemyKind::SkullLord);
  if (!s) { e.gone = true; return; }
  e.flip = s->flip;
  set_px(e, px(*s) + ((++e.timer & 2) ? 3 : -3));
  set_py(e, py(*s));
  int shade = e.cycle;
  if (e.step_s == 0) {
    e.scale_y = ((icos(e.timer) * 64) >> 12) + 480;
    shade = 0x80;
    if (s->defeated) {
      e.scale_x = e.scale_y = 480;
      e.cycle = 0x80;
      ++e.step_s;
    }
  } else if (e.step_s == 1) {
    shade = e.cycle;
    e.cycle += 2;
    if (e.cycle > 0xF0) ++e.step_s;
  } else {
    bool done = --e.cycle == 0;
    e.scale_x -= 8;
    e.scale_y -= 8;
    if (e.scale_x < 0 || e.scale_y < 0) done = true;
    if (done) { e.gone = true; return; }
  }
  if ((e.timer & 0xF) == 0) {
    Enemy copy = ct::piece(e, EnemyKind::SkullLordOutline);
    copy.params = e.frame;
    copy.scale_x = e.scale_x;
    copy.scale_y = e.scale_y;
    copy.opacity = shade;
    spawn(c, copy);
  }
}

// Its eye: in the socket (lower when the jaw is shut), looking toward
// Alucard; its red pupil is drawn over it at death_x, death_y (room px). It
// bursts when the skull is beaten.
void update_skull_eye(Enemy& e, EnemyContext& c) {
  if (e.step == 2) {
    ct::boom(c, e, 2, 0, 0, e.z);
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    e.palette = 0x1CF;
    e.frame = 4;
    e.step = 1;
  }
  const Enemy* s = partner(c, e, EnemyKind::SkullLord);
  if (!s) { e.gone = true; return; }
  e.flip = s->flip;
  const bool shut = s->frame == 1;
  set_px(e, px(*s) + (e.flip ? 1 : -1) * (shut ? 2 : 1));
  set_py(e, py(*s) - (shut ? 5 : 9));
  if (s->defeated) e.step = 2;
  const int a = iatan2(c.player_y - py(e), c.player_x - px(e));
  const int look = (icos(a) * 4) >> 12;
  set_px(e, px(e) + look / 2);
  e.death_x = px(e) + look;
  e.death_y = py(e) + (isin(a) >> 12);
}

void update_skull_shard(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.flags |= eflag::DESTROY_OFF;
    const int r = c.rnd() & 3;
    e.frame = std::min(r, 2) + 9;
    const int speed = (c.rnd() & 0xF) + 2;
    e.vx = fx(speed * icos(e.anchor));
    const int up = 0x20 - (c.rnd() & 0x1F);
    e.vy = fx(-up * isin(e.anchor));
    e.blend = 0x30;
    e.step = 1;
    return;
  }
  move(e);
  e.vy += FX(1.0 / 8);
  e.rotate += e.vx > 0 ? 0x80 : -0x80;
}

// ---------------------------------------------------------------------------
// Cloaked Knight (e_cloaked_knight.h). An empty suit of armour in a cloak,
// floating, its sword circling it 32 px out. Once Alucard is within 80 px
// across it darts to spots 96 px from him (above him, on one side or the
// other), one to four times, its sword's circle spinning faster the further
// it has to go. Then it stops, spins the sword up to full speed and slows
// it until the sword points at him, raises it a quarter turn and thrusts it
// out to 160 px. Struck mid-dart it is knocked back. It sheds a swelling
// glow every 16 frames. Beaten, it bursts and its sword falls.

const GameTable<uint8_t> kKnightCloak("nz1.cloaked_knight_cloak", 10);

namespace knight {
enum Step { SETUP, WAIT = 2, DART, STRIKE, KNOCKED, BREAK };
constexpr int ID = 0x10F;
}  // namespace knight

// e.spin: its sword's angle round it, e.turn how fast that turns, e.anchor
// the circle's radius; e.delay: the spin it wants for this dart; e.cycle:
// darts left; e.timer: frames left; e.sub: thrusting (its glow swells
// faster); death_x, death_y: the spot it darts to (room px).
void update_cloaked_knight(Enemy& e, EnemyContext& c) {
  using namespace knight;
  if (e.defeated && e.step != BREAK) set_step(e, BREAK);
  Enemy* sword = nullptr;
  if (c.everyone)
    for (Enemy& o : *c.everyone)
      if (!o.gone && o.kind == EnemyKind::CloakedKnightSword && o.tag == e.tag && o.params == 0) sword = &o;
  switch (e.step) {
    case SETUP: {
      ct::look(e, c, ID);
      e.frame = 1;
      e.off_y = 11;
      Enemy cloak = ct::piece(e, EnemyKind::CloakedKnightCloak);
      cloak.z = e.z - 1;
      spawn(c, cloak);
      Enemy s = ct::armed(c, e, EnemyKind::CloakedKnightSword, "cloaked_knight_sword");
      s.z = e.z + 1;
      spawn(c, s);
      set_step(e, WAIT);
      break;
    }
    case WAIT:
      if (dist_x(e, c) < 0x50) {
        e.anchor = 0x20;
        set_step(e, DART);
      }
      break;
    case DART:
      if (e.step_s == 0) {
        e.cycle = (c.rnd() & 3) + 1;
        ++e.step_s;
      }
      if (e.step_s == 1) {
        const int a = c.rnd() * 4 + 0x200;
        const int ox = (icos(a) * 0x60) >> 12;
        const int oy = (isin(a) * -0x60) >> 12;
        e.death_x = c.player_x + ox;
        e.death_y = c.player_y + oy;
        const int d = int(isqrt(ox * ox + oy * oy));
        e.delay = ox < 0 ? -d : d;
        e.timer = 0x80;
        ++e.step_s;
      }
      if (e.step_s == 2) {
        if (ct::approach(e.turn, e.delay, 4)) ++e.step_s;
      } else if (e.step_s == 3) {
        move(e);
        if (!--e.timer) e.step_s = 1;
        const int dx = e.death_x - px(e), dy = e.death_y - py(e);
        int d = std::min(int(isqrt(dx * dx + dy * dy)) * 2, 48);
        const int a = iatan2(dy, dx);
        e.vx = fx(d * icos(a));
        e.vy = fx(d * isin(a));
        if (d < 6) {
          e.step_s = 1;
          if (!--e.cycle) set_step(e, STRIKE);
        }
        if (dx < 0) d = -d;
        ct::approach(e.turn, d, 4);
        if (e.hit_flags & 3) set_step(e, KNOCKED);
      }
      break;
    case STRIKE:
      switch (e.step_s) {
        case 0:
          e.sub = 1;
          e.vx = e.vy = 0;
          if (ct::approach(e.turn, 0x80, 4)) ++e.step_s;
          if (!(c.timer & 7)) ct::noise(c, e, sfx::WEAPON_SWISH_A);
          if (sword) sword->rotate = (sword->rotate + 0x100) & 0xFFF;
          break;
        case 1: {
          const int off = (iatan2(c.player_y - py(e), c.player_x - px(e)) & 0xFFF) - (e.spin & 0xFFF);
          if (std::abs(off) < 0x20) e.turn = 0;
          if (!(c.timer & 7)) ct::noise(c, e, sfx::WEAPON_SWISH_A);
          if (ct::approach(e.turn, 0, 1)) {
            e.timer = 32;
            ++e.step_s;
          }
          if (sword) sword->rotate = (sword->rotate + 0x100) & 0xFFF;
          break;
        }
        case 2:
          if (sword) ct::approach(sword->rotate, (e.spin - 0x400) & 0xFFF, 0xC0);
          if (!--e.timer) {
            ct::noise(c, e, sfx::WEAPON_SCRAPE_ECHO);
            ct::noise(c, e, sfx::CLOAKED_KNIGHT_ATTACK);
            ++e.step_s;
          }
          break;
        case 3:
          e.anchor += 8;
          if (e.anchor > 0xA0) {
            e.sub = 0;
            ++e.step_s;
          }
          break;
        case 4:
          if (ct::approach(e.anchor, 0x20, 1)) set_step(e, DART);
          break;
      }
      break;
    case KNOCKED:
      if (e.step_s == 0) {
        e.vx = e.flip ? FX(2) : -FX(2);
        e.vy = 0;
        e.timer = 24;
        e.frame = 2;
        ct::noise(c, e, sfx::UNK_CLOAKED_KNIGHT_71F);
        ++e.step_s;
      }
      move(e);
      e.vx -= e.vx / 32;
      e.vy -= e.vy / 32;
      if (!--e.timer) {
        e.frame = 1;
        set_step(e, DART);
      }
      break;
    case BREAK:
      e.hitbox_state = 0;
      ct::noise(c, e, sfx::CLOAKED_KNIGHT_DEATH);
      ct::noise(c, e, sfx::FM_THUNDER_EXPLODE);
      ct::boom(c, e, 2);
      e.gone = true;
      return;
  }
  // The sword's place on its circle, and a glow now and then.
  e.spin += e.turn;
  if (sword) {
    const int64_t r = e.anchor;
    sword->aux_x = e.x + fx(r * icos(e.spin) * 16);
    sword->aux_y = e.y + fx(r * isin(e.spin) * 16);
    ct::approach(sword->rotate, (e.spin - 0x400) & 0xFFF, 0x10);
  }
  if (!(c.timer & 0xF) && e.step != KNOCKED) {
    Enemy glow = ct::piece(e, EnemyKind::CloakedKnightAura);
    glow.z = e.z + 1;
    spawn(c, glow);
  }
}

// The cloak: hangs from the knight and swings against the way it moves.
void update_knight_cloak(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.hitbox_state = 0;
    e.step = 1;
  }
  animate(e, kKnightCloak);
  const Enemy* k = partner(c, e, EnemyKind::CloakedKnight);
  if (!k) { e.gone = true; return; }
  set_px(e, px(*k));
  set_py(e, py(*k));
  const int along = int16_t(ct::signed_angle(k->vx, -k->vy) - e.rotate);
  const int ix = k->vx >> 16, iy = k->vy >> 16;
  const int speed = int(isqrt(ix * ix + iy * iy));
  e.rotate += int16_t((along * speed) >> 4);
  ct::approach(e.rotate, 0, 0x20);
}

// A glow: the knight's picture, swelling and fading as it follows him
// (twice as fast while he thrusts).
void update_knight_aura(Enemy& e, EnemyContext& c) {
  const Enemy* k = partner(c, e, EnemyKind::CloakedKnight);
  if (e.step == 0) {
    e.step = 1;
    e.frame = 1;
    ++e.palette;
    e.blend = 0x30;
    e.opacity = 0x80;
    e.scale_x = 0x100;
  }
  if (!k) { e.gone = true; return; }
  e.x = k->x;
  e.y = k->y;
  e.scale_x += 6 * (k->sub ? 2 : 1);
  e.scale_y = e.scale_x;
  e.opacity -= 4;
  e.gone = e.opacity < 32;
}

// The sword (params 0): idle by him until he wakes, then homes in on its
// spot on his circle (aux_x, aux_y), up to 3.5 px a frame, and stays on it;
// with him gone it falls away spinning. Its blade (params 1) is a second
// hitbox 24 px along it.
void update_knight_sword(Enemy& e, EnemyContext& c) {
  const Enemy* k = partner(c, e, EnemyKind::CloakedKnight);
  if (e.params == 0 && (!k || k->defeated) && e.step != 4) {
    e.hitbox_state = 0;
    set_step(e, 4);
  }
  switch (e.step) {
    case 0:
      e.frame = 7;
      if (e.params == 0) {
        Enemy blade = e;
        blade.params = 1;
        blade.step = 0;
        spawn(c, blade);
        e.step = 1;
      } else {
        e.frame = 0;
        e.step = 8;
      }
      break;
    case 1:
      if (!k) { e.gone = true; return; }
      if (k->step > knight::WAIT) ++e.step;
      break;
    case 2: {
      move(e);
      const int dx = fx_floor(e.aux_x) - px(e), dy = fx_floor(e.aux_y) - py(e);
      const int d = std::min(int(isqrt(dx * dx + dy * dy)), 0x38);
      if (d < 4) set_step(e, 3);
      const int a = iatan2(dy, dx);
      e.vx = fx(d * icos(a));
      e.vy = fx(d * isin(a));
      break;
    }
    case 3:
      set_px(e, fx_floor(e.aux_x));
      set_py(e, fx_floor(e.aux_y));
      break;
    case 4:
      e.flags |= eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
      move(e);
      e.vy += FX(1.0 / 8);
      e.rotate += 0x80;
      break;
    case 8: {
      const Enemy* s = nullptr;
      if (c.everyone)
        for (const Enemy& o : *c.everyone)
          if (!o.gone && o.kind == EnemyKind::CloakedKnightSword && o.tag == e.tag && o.params == 0) s = &o;
      if (!s) { e.gone = true; return; }
      e.hitbox_state = s->hitbox_state;
      set_px(e, px(*s));
      set_py(e, py(*s));
      const int r = s->rotate + 0x400;
      e.off_back = (icos(r) * 24) >> 12;
      e.off_y = (isin(r) * 24) >> 12;
      break;
    }
  }
}

}  // namespace

void Enemy::update(EnemyContext& c) {
  ++age;
  switch (kind) {
    case EnemyKind::Dummy:
    case EnemyKind::Walker:
      if (c.room) update_test_enemy(*this, *c.room);
      if (defeated) gone = true;
      break;
    case EnemyKind::Zombie: update_zombie(*this, c); break;
    case EnemyKind::Bat: update_bat(*this, c); break;
    case EnemyKind::Warg: update_warg(*this, c); break;
    case EnemyKind::BoneScimitar: update_bone_scimitar(*this, c); break;
    case EnemyKind::Merman: update_merman(*this, c); break;
    case EnemyKind::Merman2: update_merman2(*this, c); break;
    case EnemyKind::Fireball: update_fireball(*this, c); break;
    case EnemyKind::WaterBlast: update_water_blast(*this, c); break;
    case EnemyKind::FlameSpit: update_flame_spit(*this); break;
    case EnemyKind::Explosion: update_explosion(*this); break;
    case EnemyKind::ExplosionVariant: update_explosion_variant(*this); break;
    case EnemyKind::GreyPuff: update_grey_puff(*this); break;
    case EnemyKind::IntenseExplosion: update_intense_explosion(*this); break;
    case EnemyKind::PuffOpaque: update_puff_opaque(*this, c); break;
    case EnemyKind::PuffTrans: update_puff_trans(*this); break;
    case EnemyKind::BonePart: update_bone_part(*this, c); break;
    case EnemyKind::Skeleton: update_skeleton(*this, c); break;
    case EnemyKind::BloodSkeleton: update_blood_skeleton(*this, c); break;
    case EnemyKind::BloodyZombie: update_bloody_zombie(*this, c); break;
    case EnemyKind::Owl: update_owl(*this, c); break;
    case EnemyKind::OwlKnight: update_owl_knight(*this, c); break;
    case EnemyKind::OwlKnightSword: update_owl_sword(*this, c); break;
    case EnemyKind::AxeKnight: update_axe_knight(*this, c); break;
    case EnemyKind::KnightAxe: update_knight_axe(*this, c); break;
    case EnemyKind::KnightPiece: update_knight_piece(*this, c); break;
    case EnemyKind::Spittlebone: update_spittlebone(*this, c); break;
    case EnemyKind::GlobeTable: update_globe_table(*this, c); break;
    case EnemyKind::Container: update_container(*this, c); break;
    case EnemyKind::Cloche: update_cloche(*this, c); break;
    case EnemyKind::ClocheGlass: case EnemyKind::ClocheBubble: case EnemyKind::BurningDrop:
      update_cloche_piece(*this, c); break;
    case EnemyKind::JarShine: update_jar_shine(*this, c); break;
    case EnemyKind::Ornament: update_ornament(*this, c); break;
    case EnemyKind::Spit: update_spit(*this, c); break;
    case EnemyKind::SpittlePiece: update_spittle_piece(*this, c); break;
    case EnemyKind::WallDebris: update_wall_debris(*this, c); break;
    case EnemyKind::AcidDrop: update_acid_drop(*this, c); break;
    case EnemyKind::BloodDrip: case EnemyKind::BloodSplatter: case EnemyKind::BloodSpurt: update_blood(*this, c); break;
    case EnemyKind::SkeletonBone: update_skeleton_bone(*this, c); break;
    case EnemyKind::SkeletonPiece: update_skeleton_piece(*this, c); break;
    case EnemyKind::Slinger: update_slinger(*this, c); break;
    case EnemyKind::SlingerRib: update_slinger_rib(*this, c); break;
    case EnemyKind::SlingerPiece: update_slinger_piece(*this, c); break;
    case EnemyKind::Skelerang: update_skelerang(*this, c); break;
    case EnemyKind::SkelerangRang: update_skelerang_rang(*this, c); break;
    case EnemyKind::SkelerangPiece: update_skelerang_piece(*this, c); break;
    case EnemyKind::Ghost: update_ghost(*this, c); break;
    case EnemyKind::FleaMan: update_flea_man(*this, c); break;
    case EnemyKind::FleaArmor: update_flea_armor(*this, c); break;
    case EnemyKind::FleaArmorPiece: update_flea_armor_piece(*this); break;
    case EnemyKind::Dhuron: update_dhuron(*this, c); break;
    case EnemyKind::DhuronPiece: update_dhuron_piece(*this, c); break;
    case EnemyKind::DhuronBolt: update_dhuron_bolt(*this, c); break;
    case EnemyKind::Spellbook:
    case EnemyKind::MagicTome: update_book(*this, c); break;
    case EnemyKind::BookSpell: update_book_spell(*this, c); break;
    case EnemyKind::BookPage: update_book_page(*this, c); break;
    case EnemyKind::Thornweed: update_thornweed(*this, c); break;
    case EnemyKind::Corpseweed: update_corpseweed(*this, c); break;
    case EnemyKind::CorpseweedSpit: update_corpseweed_spit(*this, c); break;
    case EnemyKind::Ectoplasm: update_ectoplasm(*this, c); break;
    case EnemyKind::EctoplasmWisp: update_ectoplasm_wisp(*this, c); break;
    case EnemyKind::PhantomSkull: update_phantom_skull(*this, c); break;
    case EnemyKind::PhantomSkullTrail: update_phantom_trail(*this, c); break;
    case EnemyKind::FlailGuard: update_flail_guard(*this, c); break;
    case EnemyKind::FlailGuardFlail: update_guard_flail(*this, c); break;
    case EnemyKind::FlailGuardBone: update_flail_guard_bone(*this, c); break;
    case EnemyKind::Harpy: update_harpy(*this, c); break;
    case EnemyKind::HarpyKick: update_harpy_kick(*this, c); break;
    case EnemyKind::HarpyDagger: update_harpy_dagger(*this, c); break;
    case EnemyKind::HarpyFlame: update_harpy_flame(*this, c); break;
    case EnemyKind::HarpyFeather: update_harpy_feather(*this, c); break;
    case EnemyKind::SkullLord: update_skull_lord(*this, c); break;
    case EnemyKind::SkullLordOutline: update_skull_outline(*this, c); break;
    case EnemyKind::SkullLordEye: update_skull_eye(*this, c); break;
    case EnemyKind::SkullLordShard: update_skull_shard(*this, c); break;
    case EnemyKind::CloakedKnight: update_cloaked_knight(*this, c); break;
    case EnemyKind::CloakedKnightCloak: update_knight_cloak(*this, c); break;
    case EnemyKind::CloakedKnightSword: update_knight_sword(*this, c); break;
    case EnemyKind::CloakedKnightAura: update_knight_aura(*this, c); break;
    case EnemyKind::Karasuman: case EnemyKind::KaraFeatherShot: case EnemyKind::KaraOrb: case EnemyKind::KaraRaven:
    case EnemyKind::KaraFeather: case EnemyKind::KaraRavenAbsorb: case EnemyKind::KaraDoor:
      update_karasuman_entity(*this, c); break;
    case EnemyKind::Succubus: case EnemyKind::SuccubusPetal: case EnemyKind::SuccubusWings:
    case EnemyKind::SuccubusClone: case EnemyKind::SuccubusBall: case EnemyKind::SuccubusSpike:
    case EnemyKind::SuccubusSpikeTip:
      update_succubus_entity(*this, c); break;
    case EnemyKind::Scylla: case EnemyKind::ScyllaWolf: case EnemyKind::ScyllaTentacle: case EnemyKind::ScyllaBlade:
    case EnemyKind::ScyllaJet: case EnemyKind::ScyllaSkull: case EnemyKind::ScyllaOrb: case EnemyKind::ScyllaRock:
    case EnemyKind::ScyllaDroplet: case EnemyKind::ScyllaFlame: case EnemyKind::Wyrm: case EnemyKind::WyrmJoint:
    case EnemyKind::WyrmHead: case EnemyKind::ScyllaGate: case EnemyKind::ScyllaDebris:
      update_scylla_entity(*this, c); break;
    case EnemyKind::SpikePiece: update_spike_piece(*this, c); break;
    case EnemyKind::SpikeDust: update_spike_dust(*this, c); break;
    case EnemyKind::Toad: case EnemyKind::ToadTongue: case EnemyKind::Frog: case EnemyKind::KillerFish:
    case EnemyKind::KillerFishPuff: case EnemyKind::FishheadPost: case EnemyKind::Fishhead:
    case EnemyKind::FishheadFireball: case EnemyKind::FishheadBubble: case EnemyKind::FishheadFlame:
    case EnemyKind::FishheadPart:
      update_caverns_entity(*this, c); break;
    case EnemyKind::BoneHalberd: case EnemyKind::BoneHalberdAttack: case EnemyKind::ChapelPiece:
    case EnemyKind::ChapelPart: case EnemyKind::CornerGuard: case EnemyKind::CornerGuardAttack:
    case EnemyKind::BonePillar: case EnemyKind::BonePillarBall: case EnemyKind::BonePillarFire:
    case EnemyKind::BonePillarPart: case EnemyKind::WingedGuard: case EnemyKind::WingedGuardPart:
    case EnemyKind::BlackCrow: case EnemyKind::BlueRaven: case EnemyKind::HuntingGirl:
    case EnemyKind::HuntingGirlBlade: case EnemyKind::SpectralSword: case EnemyKind::SpectralWeapon:
    case EnemyKind::SpectralAura: case EnemyKind::ConfessionalGhost: case EnemyKind::ConfessionalBlade:
    case EnemyKind::ConfessionalChip:
      update_chapel_entity(*this, c); break;
    case EnemyKind::Hippogryph: case EnemyKind::HipPart: case EnemyKind::HipFire: case EnemyKind::HipSpark:
    case EnemyKind::HipEgg: case EnemyKind::HipFeather: case EnemyKind::HipGate:
      update_hippogryph_entity(*this, c); break;
    case EnemyKind::Richter: case EnemyKind::RicArm: case EnemyKind::RicFx: case EnemyKind::ShaftOrb:
      update_richter_entity(*this, c); break;
    case EnemyKind::Gremlin: case EnemyKind::GremlinGlow: case EnemyKind::GremlinFire: case EnemyKind::SalemWitch:
    case EnemyKind::SalemWitchFx: case EnemyKind::SalemWitchCurse: case EnemyKind::SalemWitchBolt: case EnemyKind::VenusWeed:
    case EnemyKind::VenusFlower: case EnemyKind::VenusTendril: case EnemyKind::VenusDart: case EnemyKind::VenusFlash:
      update_mine_entity(*this, c); break;
    case EnemyKind::FireBurst: case EnemyKind::Slime: case EnemyKind::LargeSlime: case EnemyKind::SlimeEnd:
    case EnemyKind::Wereskeleton: case EnemyKind::WereskeletonBone: case EnemyKind::WereskeletonWhip:
    case EnemyKind::WereskeletonPiece: case EnemyKind::GraveKeeper: case EnemyKind::GraveKeeperBlow:
      update_catacombs_entity(*this, c); break;
    case EnemyKind::BoneArk: case EnemyKind::BoneArkBearer: case EnemyKind::BoneArkSkull: case EnemyKind::BoneArkShot:
    case EnemyKind::BoneArkPiece: case EnemyKind::Lossoth: case EnemyKind::LossothLantern: case EnemyKind::LossothFireball:
    case EnemyKind::LossothFire: case EnemyKind::LossothEmber: case EnemyKind::DiscusLord: case EnemyKind::Discus:
    case EnemyKind::DiscusTrail: case EnemyKind::DiscusPiece: case EnemyKind::HellfireBeast: case EnemyKind::HellfirePunch:
    case EnemyKind::HellfireBolt: case EnemyKind::HellfirePillar: case EnemyKind::HellfirePiece: case EnemyKind::HellfireLight:
      update_catacombs_beast(*this, c); break;
    case EnemyKind::Cerberus: case EnemyKind::CerberusFire: case EnemyKind::CerberusBeam: case EnemyKind::CerberusBlaze:
    case EnemyKind::CerberusPuff: case EnemyKind::LairGate:
      update_cerberus_entity(*this, c); break;
    case EnemyKind::Granfaloon: case EnemyKind::GranfaloonShell: case EnemyKind::GranfaloonBack: case EnemyKind::GranfaloonPiece:
    case EnemyKind::GranfaloonDebris: case EnemyKind::GranfaloonTentacle: case EnemyKind::GranfaloonHead: case EnemyKind::GranfaloonBeam:
    case EnemyKind::GranfaloonGlow: case EnemyKind::GranfaloonMuzzle: case EnemyKind::GranfaloonDart: case EnemyKind::GranfaloonLaser:
    case EnemyKind::GranfaloonZombie: case EnemyKind::GranfaloonFaller: case EnemyKind::GranfaloonFlame: case EnemyKind::CryptGate:
    case EnemyKind::CryptDust:
      update_granfaloon_entity(*this, c); break;
    case EnemyKind::ValhallaKnight: case EnemyKind::ValhallaPart: case EnemyKind::ValhallaPiece: case EnemyKind::BladeSoldier:
    case EnemyKind::BladeSoldierBlade: case EnemyKind::BladeMaster: case EnemyKind::BladeMasterBlade: case EnemyKind::BladeMasterPiece:
    case EnemyKind::BladeMasterFire: case EnemyKind::Paranthropus: case EnemyKind::ParanthropusClub: case EnemyKind::ParanthropusBone:
    case EnemyKind::ParanthropusSkull:
    case EnemyKind::Armory: case EnemyKind::ArmoryWeapon: case EnemyKind::ArmoryAura:
      update_colosseum_entity(*this, c); break;
    case EnemyKind::Olrox: case EnemyKind::OlroxBat: case EnemyKind::OlroxRift: case EnemyKind::OlroxSkull:
    case EnemyKind::OlroxBolt: case EnemyKind::OlroxPillar: case EnemyKind::OlroxShadow: case EnemyKind::OlroxBurst:
    case EnemyKind::OlroxFurniture: case EnemyKind::OlroxGate: case EnemyKind::OlroxMorph: case EnemyKind::OlroxDemon:
    case EnemyKind::OlroxDemonPart: case EnemyKind::OlroxHand: case EnemyKind::OlroxBeam: case EnemyKind::OlroxFire:
    case EnemyKind::OlroxDrool:
      update_olrox_entity(*this, c); break;
    case EnemyKind::ArenaMaster: case EnemyKind::ArenaPortal: case EnemyKind::ArenaSmoke: case EnemyKind::Minotaur:
    case EnemyKind::MinotaurAxe: case EnemyKind::MinotaurBreath: case EnemyKind::MinotaurPuff: case EnemyKind::Werewolf:
    case EnemyKind::WerewolfReach: case EnemyKind::WerewolfWave: case EnemyKind::WerewolfShadow:
    case EnemyKind::WerewolfBlast: case EnemyKind::WerewolfPyre: case EnemyKind::WerewolfFlame:
      update_arena_entity(*this, c); break;
    case EnemyKind::FleaRider: case EnemyKind::FleaRiderPiece:
      update_keep_entity(*this, c); break;
    case EnemyKind::FrozenShade: case EnemyKind::FrozenShadeCrystal: case EnemyKind::FrozenShadeIcicle:
    case EnemyKind::FrozenShadeIcicleTip:
      update_frozen_shade_entity(*this, c); break;
    case EnemyKind::LesserDemon: case EnemyKind::DemonSpit: case EnemyKind::DemonBlast: case EnemyKind::DemonWall:
    case EnemyKind::Mudman: case EnemyKind::MudmanPiece:
      update_lib_fight_entity(*this, c); break;
    case EnemyKind::OuijaTable: update_ouija_table(*this, c); break;
    case EnemyKind::OuijaPiece: update_ouija_piece(*this, c); break;
    case EnemyKind::Marionette: update_marionette(*this, c); break;
    case EnemyKind::MarionettePiece: update_marionette_piece(*this, c); break;
    case EnemyKind::StoneRose: update_stone_rose(*this, c); break;
    case EnemyKind::RoseSeed: update_rose_seed(*this, c); break;
    case EnemyKind::RoseSpore: update_rose_spore(*this, c); break;
    case EnemyKind::RoseBurst: update_rose_burst(*this); break;
    case EnemyKind::Ctulhu: update_ctulhu(*this, c); break;
    case EnemyKind::CtulhuFireball: update_ctulhu_fireball(*this, c); break;
    case EnemyKind::CtulhuShockwave: update_ctulhu_shockwave(*this, c); break;
    case EnemyKind::Diplocephalus: update_diplocephalus(*this, c); break;
    case EnemyKind::DiploFoot: update_diplo_foot(*this, c); break;
    case EnemyKind::DiploLeg: update_diplo_leg(*this, c); break;
    case EnemyKind::DiploTail: update_diplo_tail(*this, c); break;
    case EnemyKind::DiploFireball: update_diplo_fireball(*this, c); break;
    case EnemyKind::DiploDrool: update_diplo_drool(*this, c); break;
    case EnemyKind::PlateLord: plate::dress(*this, c); update_plate_lord(*this, c); break;
    case EnemyKind::PlateLordFoot: plate::dress(*this, c); update_plate_lord_foot(*this, c); break;
    case EnemyKind::PlateLordArm: plate::dress(*this, c); update_plate_lord_arm(*this, c); break;
    case EnemyKind::PlateLordPiece: plate::dress(*this, c); update_plate_lord_piece(*this, c); break;
    case EnemyKind::PlateLordChain: plate::dress(*this, c); update_plate_lord_chain(*this, c); break;
    case EnemyKind::PlateLordBall: plate::dress(*this, c); update_plate_lord_ball(*this, c); break;
    case EnemyKind::SluiceWraith: update_sluice_wraith(*this, c); break;
    case EnemyKind::WraithHook: update_wraith_hook(*this, c); break;
    case EnemyKind::GargoyleSpout: update_gargoyle_spout(*this, c); break;
    case EnemyKind::SpoutJet: update_spout_jet(*this); break;
    case EnemyKind::SiltLeech: update_silt_leech(*this, c); break;
    case EnemyKind::Waterfall: case EnemyKind::WaterSheet: update_waterfall(*this); break;
    case EnemyKind::ChannelBits: update_channel_bits(*this, c); break;
    case EnemyKind::BossPrize: update_boss_prize(*this, c); break;
    case EnemyKind::MedusaHead: update_medusa_head(*this, c); break;
    case EnemyKind::SpearGuard: update_spear_guard(*this, c); break;
    case EnemyKind::SpearGuardBlock: update_spear_block(*this, c); break;
    case EnemyKind::ThrownSpear: update_thrown_spear(*this, c); break;
    case EnemyKind::BoneArcher: update_bone_archer(*this, c); break;
    case EnemyKind::BoneArcherArrow: update_archer_arrow(*this, c); break;
    case EnemyKind::BoneArcherPiece: update_archer_piece(*this, c); break;
    case EnemyKind::BoneMusket: update_bone_musket(*this, c); break;
    case EnemyKind::MusketShot: update_musket_shot(*this, c); break;
    case EnemyKind::AxeKnightBlue: update_blue_axe_knight(*this, c); break;
    case EnemyKind::AxeKnightReach: update_axe_reach(*this, c); break;
    case EnemyKind::FireFlash: update_fire_flash(*this); break;
    case EnemyKind::SkeletonApe: update_skeleton_ape(*this, c); break;
    case EnemyKind::ApePunch: update_ape_punch(*this, c); break;
    case EnemyKind::ApeBarrel: update_ape_barrel(*this, c); break;
    case EnemyKind::BarrelPiece: update_barrel_piece(*this, c); break;
    case EnemyKind::SwordLord: update_sword_lord(*this, c); break;
    case EnemyKind::SwordLordReach: update_sword_reach(*this, c); break;
    case EnemyKind::SwordLordPiece: update_sword_piece(*this, c); break;
    case EnemyKind::ArmorLord: update_armor_lord(*this, c); break;
    case EnemyKind::ArmorLordReach: update_armor_reach(*this, c); break;
    case EnemyKind::ArmorLordFlame: update_armor_flame(*this, c); break;
    case EnemyKind::ArmorLordBurn: update_armor_burn(*this, c); break;
    case EnemyKind::JumpBubble: update_jump_bubble(*this); break;
    case EnemyKind::WaterSplash: update_water_splash(*this, c); break;
    case EnemyKind::HighSplash: update_high_splash(*this); break;
    case EnemyKind::SplashDrop: update_splash_drop(*this); break;
    case EnemyKind::MermanBurst: update_merman_burst(*this); break;
    case EnemyKind::DeadMerman: update_dead_merman(*this); break;
    case EnemyKind::PrizeDrop: update_prize_drop(*this, c); break;
    case EnemyKind::EquipDrop: update_equip_drop(*this, c); break;
    case EnemyKind::TwinGround: case EnemyKind::TwinFlyer: case EnemyKind::TwinWeapon:
    case EnemyKind::TwinGroundShot: case EnemyKind::TwinFlyerShot: case EnemyKind::TwinFlyerBigShot:
    case EnemyKind::TwinTrail:
      update_twin_entity(*this, c); break;
    case EnemyKind::Gurkha: case EnemyKind::Hammer: case EnemyKind::Blade: case EnemyKind::GiantPart:
    case EnemyKind::GiantWeapon:
      update_giant_entity(*this, c); break;
    case EnemyKind::Doppelganger: case EnemyKind::DopKnife:
      update_dop_entity(*this, c); break;
  }
  hit_flags = 0;
}

void Enemy::update(const Room& room, int player_x, int player_y, uint32_t random) {
  EnemyContext c;
  c.room = &room;
  c.player_x = player_x;
  c.player_y = player_y;
  uint32_t r = random;
  c.random = [&r]() { r = r * 0x01010101u + 1; return int(r >> 24); };
  update(c);
}

int enemy_land(Enemy& e, const EnemyContext& c, const int16_t* sensors) { return collision3(e, c, sensors); }
int enemy_crawl(fx& x, fx& y, fx& vx, fx& vy, const EnemyContext& c, int state) { return crawl(x, y, vx, vy, c, state); }
int enemy_walk(Enemy& e, const EnemyContext& c, const int16_t* sensors) { return collision2(e, c, sensors); }
PuffLook enemy_puff_look(int size) { return {kVariantSize[size_t(size & 7)], kVariantVy[std::clamp(size, 0, 5)]}; }
void enemy_puffs(EnemyContext& c, const Enemy& from, int count, int params, int dx, int dy, int index, int gap) {
  spawn_explosion_variants(c, from, count, params, dx, dy, index, gap);
}

Enemy make_enemy(const EnemyDef& def, int feet_x, int feet_y) {
  Enemy e;
  e.kind = def.behavior;
  e.def_name = def.name;
  e.half_w = def.half_w;
  e.half_h = def.half_h;
  e.hp = e.max_hp = def.hp;
  e.contact_damage = def.attack;
  e.element = def.element;
  e.hitbox_state = def.hitbox_state;
  e.flags = def.flags;
  if (def.palette) e.palette = def.palette;
  e.x = fx_from_int(feet_x);
  e.y = fx_from_int(feet_y);
  switch (def.behavior) {
    case EnemyKind::Dummy:
    case EnemyKind::Walker:
      e.y = fx_from_int(feet_y - e.half_h);  // the test enemies stand on the point
      e.hitbox_state = 3;
      break;
    case EnemyKind::Warg:
      e.alpha = def.bite_attack;    // the lunge's attack
      e.bite_damage = def.attack;   // the jaws otherwise hit like the body
      break;
    case EnemyKind::Merman:
    case EnemyKind::Merman2:
    case EnemyKind::Skeleton:
    case EnemyKind::AxeKnight:
    case EnemyKind::AxeKnightBlue:
    case EnemyKind::Spittlebone:
      e.bite_damage = def.shot_attack;
      e.cycle = def.shot_element;
      e.sub = (def.shot_w << 8) | def.shot_h;
      break;
    case EnemyKind::StoneRose:
    case EnemyKind::Ctulhu:
      e.attack_timer = def.big_shot_attack;           // the sprayed seeds
      e.timer2 = def.big_shot_element;
      e.death_y = (def.big_shot_w << 8) | def.big_shot_h;
      [[fallthrough]];
    case EnemyKind::SluiceWraith:                     // its hook
    case EnemyKind::GargoyleSpout:                    // its jet
    case EnemyKind::OuijaTable:                       // its vase and beaker
    case EnemyKind::Slinger:
      e.bite_damage = def.shot_attack;                // the rib
      e.spin = def.shot_element;
      e.sub = (def.shot_w << 8) | def.shot_h;
      break;
    case EnemyKind::SwordLord:
      e.alpha = def.part_attack;                      // its sword
      e.spin = def.part_element;
      break;
    case EnemyKind::ArmorLord:
      e.alpha = def.part_attack;                      // its sword
      e.spin = def.part_element;
      e.bite_damage = def.shot_attack;                // its fire
      e.cycle = def.shot_element;
      break;
    case EnemyKind::SkeletonApe:
      e.bite_damage = def.shot_attack;                // the barrel
      e.cycle = def.shot_element;
      e.sub = (def.shot_w << 8) | def.shot_h;
      e.death_x = def.shot_hp;
      e.alpha = def.part_attack;                      // the punch
      e.spin = def.part_element;
      break;
    case EnemyKind::BoneMusket:                       // its shot
    case EnemyKind::BoneArcher:
      e.bite_damage = def.shot_attack;                // the arrow
      e.spin = def.shot_element;
      e.sub = (def.shot_w << 8) | def.shot_h;
      break;
    case EnemyKind::SpearGuard:
      e.bite_damage = def.shot_attack;                // the jab
      e.cycle = def.shot_element;
      e.alpha = def.big_shot_attack;                  // the lunge
      e.spin = def.big_shot_element;
      e.death_x = def.part_attack;                    // the thrown spear
      e.death_y = def.part_element;
      e.pal2 = (def.part_w << 8) | def.part_h;
      break;
    case EnemyKind::OwlKnight:
      e.bite_damage = def.shot_attack;                // his sword
      e.cycle = def.shot_element;
      break;
    case EnemyKind::Gurkha:
    case EnemyKind::Hammer:
    case EnemyKind::Blade:
      e.bite_damage = def.shot_attack;                // the weapon
      e.cycle = def.shot_element;
      e.alpha = def.big_shot_attack;                  // Blade's kick
      e.spin = def.big_shot_element;
      break;
    case EnemyKind::Spellbook:
    case EnemyKind::MagicTome:
      e.bite_damage = def.shot_attack;                // its spell
      e.cycle = def.shot_element;
      break;
    case EnemyKind::FleaArmor:
    case EnemyKind::Dhuron:
    case EnemyKind::Mudman:
      e.bite_damage = def.bite_attack;                // its weapon (the Mudman's arm)
      e.bite_element = def.bite_element;
      break;
    case EnemyKind::LesserDemon:
      e.bite_damage = def.bite_attack;                // the punch
      e.bite_element = def.bite_element;
      e.alpha = def.shot_attack;                      // the spit
      e.spin = def.shot_element;
      e.death_x = (def.shot_w << 8) | def.shot_h;
      e.attack_timer = def.big_shot_attack;           // the blast
      e.timer2 = def.big_shot_element;
      e.death_y = (def.big_shot_w << 8) | def.big_shot_h;
      break;
    case EnemyKind::TwinGround:
      e.bite_damage = def.bite_attack;                // the weapon
      e.alpha = def.shot_attack;                      // the weapon's shot
      e.spin = def.shot_element;
      e.cycle = (def.shot_w << 8) | def.shot_h;
      e.z = 0x94 - 4;
      break;
    case EnemyKind::TwinFlyer:
      e.bite_damage = def.shot_attack;                // the small shot
      e.spin = def.shot_element;
      e.sub = (def.shot_w << 8) | def.shot_h;
      e.attack_timer = def.big_shot_attack;           // the big one
      e.pal2 = def.big_shot_element;
      e.timer2 = (def.big_shot_w << 8) | def.big_shot_h;
      e.z = 0x94 - 2;
      break;
    default:
      break;
  }
  return e;
}

Enemy make_enemy(EnemyKind kind, int feet_x, int feet_y) {
  const EnemyDefs defs = builtin_enemy_defs();
  for (const auto& [name, d] : defs)
    if (d.behavior == kind) return make_enemy(d, feet_x, feet_y);
  Enemy e;
  e.kind = kind;
  e.x = fx_from_int(feet_x);
  e.y = fx_from_int(feet_y);
  return e;
}

Enemy make_drop(int item, int x, int y, bool persistent, bool pop) {
  Enemy d;
  d.kind = item >= 0x80 ? EnemyKind::EquipDrop : EnemyKind::PrizeDrop;
  d.item = (item >= 0x80 ? item - 0x80 : item) | (persistent ? 0x8000 : 0);
  d.x = fx_from_int(x);
  d.y = fx_from_int(y);
  d.vy = pop ? FX(-3.5) : 0;
  d.hitbox_state = 1;
  d.max_hp = 0;
  d.half_w = d.half_h = 0;
  d.immune_for[2] = 0x10;  // the player can't touch it for 16 frames (unk6D)
  return d;
}

void throw_back_drop(Enemy& d, int item, int y, bool facing_left) {
  d.item = item;
  set_py(d, y);
  d.step = 7;
  d.step_s = 0;
  d.frame = 0;
  d.timer2 = 5;
  d.pal2 = 0x80;
  d.alpha = 0;
  d.vx = facing_left ? FX(2) : FX(-2);
  d.vy = FX(-2.5);
}

Enemy make_water_splash(int x, int surface_y, int z) {
  Enemy e = make_explosion(x, surface_y, 0, z);
  e.kind = EnemyKind::WaterSplash;
  return e;
}

Enemy make_intense_explosion(int x, int y, int params, int z) {
  Enemy e = make_explosion(x, y, params, z);
  e.kind = EnemyKind::IntenseExplosion;
  return e;
}

Enemy make_explosion(int x, int y, int params, int z) {
  Enemy e;
  e.kind = EnemyKind::Explosion;
  e.x = fx_from_int(x);
  e.y = fx_from_int(y);
  e.params = params;
  e.z = z;
  e.hitbox_state = 0;
  e.half_w = e.half_h = 0;
  e.flags = eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF;
  return e;
}


std::vector<Enemy> make_diplocephalus(const EnemyDef& def, int x, int y, int tag) {
  std::vector<Enemy> out;
  Enemy body = make_enemy(def, x, y);
  body.kind = EnemyKind::Diplocephalus;
  body.tag = tag;
  body.params = 0;
  out.push_back(body);
  for (int n = 1; n <= diplo::HEAD; ++n) {
    Enemy p;
    p.kind = n <= 4 ? EnemyKind::DiploFoot : n <= 8 ? EnemyKind::DiploLeg : EnemyKind::DiploTail;
    p.def_name = def.name;
    p.x = body.x;
    p.y = body.y;
    p.z = body.z;
    p.tag = tag;
    p.params = n;
    p.flags = eflag::KEEP_ALIVE | eflag::NOT_AN_ENEMY;
    p.hp = p.max_hp = 0;  // struck, the parts take no harm
    p.hitbox_state = 0;
    p.half_w = p.half_h = 0;
    if (p.kind == EnemyKind::DiploFoot) {
      p.contact_damage = def.big_shot_attack;
      p.element = def.big_shot_element;
      p.half_w = def.big_shot_w;
      p.half_h = def.big_shot_h;
      p.hitbox_state = 3;
    } else if (p.kind == EnemyKind::DiploTail) {
      p.contact_damage = def.part_attack;
      p.element = def.part_element;
      p.half_w = def.part_w;
      p.half_h = def.part_h;
      p.z = body.z - (n - diplo::ROOT);
      p.step = n == diplo::ROOT ? diplo::T_SETUP : diplo::T_STILL;
      p.bite_damage = def.shot_attack;  // the head's fireball
      p.spin = def.shot_element;
      p.sub = (def.shot_w << 8) | def.shot_h;
    }
    out.push_back(p);
  }
  return out;
}

bool diplocephalus_rideable(const Enemy& e) {
  return e.kind == EnemyKind::Diplocephalus && !e.gone && e.step > diplo::PLACE && e.step < diplo::BREAK_UP;
}


std::vector<Enemy> make_plate_lord(const EnemyDef& def, int x, int y, int tag, int params) {
  std::vector<Enemy> out;
  Enemy body = make_enemy(def, x, y);
  body.kind = EnemyKind::PlateLord;
  body.tag = tag;
  body.params = params;
  body.z = 0xB0;
  out.push_back(body);
  // Its parts in the original's order: two feet, the arm, the helm, the
  // chain, the shoulder and gauntlet plates, the ball. They have its
  // stats but can't be harmed (the ball has its own).
  const struct { EnemyKind kind; int which; } kParts[] = {
      {EnemyKind::PlateLordFoot, 0}, {EnemyKind::PlateLordFoot, 1}, {EnemyKind::PlateLordArm, 0},
      {EnemyKind::PlateLordPiece, 0}, {EnemyKind::PlateLordChain, 0}, {EnemyKind::PlateLordPiece, 1},
      {EnemyKind::PlateLordPiece, 2}, {EnemyKind::PlateLordPiece, 3}, {EnemyKind::PlateLordBall, 0}};
  for (const auto& k : kParts) {
    Enemy p = body;
    p.kind = k.kind;
    p.delay = k.which;
    p.params = 0;
    p.hp = p.max_hp = 0;
    p.half_w = p.half_h = 0;
    p.flags = eflag::KEEP_ALIVE | eflag::NOT_AN_ENEMY;
    if (k.kind == EnemyKind::PlateLordBall) {
      p.bite_damage = def.shot_attack;
      p.contact_damage = 1;
      p.element = def.shot_element;
      p.half_w = def.shot_w;
      p.half_h = def.shot_h;
      p.hitbox_state = 1;
    } else if (k.kind == EnemyKind::PlateLordChain) {
      p.hitbox_state = 0;
    }
    out.push_back(p);
  }
  return out;
}

}  // namespace rq
