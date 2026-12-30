#pragma once
// Enemies and the short-lived things they leave behind (explosions, puffs,
// splashes, flying bones, shots, dropped items).
//
// The Castle Entrance's enemies are re-implemented from the decompilation
// (sotn-decomp: src/st/e_zombie.h, e_bat.h, e_bone_scimitar.h, e_merman.h,
// e_merman2.h, src/st/no3/e_warg.c) with our own code: each has the
// original's steps, timings, sensors and animations, picks frames from its
// animation set on your disc (import_sprites.cpp), and keeps its
// hitbox the way the original does (per pose for the warg and the sword
// skeleton). Positions are room pixels (the original uses the screen).
//
// Facing: sets are drawn facing left, and the original's facingLeft flag
// (here `flip`) turns an enemy to face right. So `flip` true = facing right.
//
// The test enemies (dummy, walker) are original shapes for checking the
// combat code.
#include <algorithm>
#include <cstdlib>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "requiem/combat.h"
#include "requiem/fixed.h"

namespace rq {

struct Room;
struct TwinLink;
struct DopFight;
struct ScyllaFight;
struct DreamFight;
struct RichterFight;
struct LairFight;

enum class EnemyKind : uint16_t {
  Dummy,   // stands still; for testing hits
  Walker,  // paces back and forth, turning at walls and ledges
  Zombie,  // the floor zombie: drops in, rises, shuffles, sinks at a wall or ledge
  Bat,     // hangs until the player is near below, drops, dives, flies on in a wave
  Warg,    // paces near where it landed, turns to face the player, growls and lunges
  BoneScimitar,  // sword skeleton: keeps its distance, slashes, hops walls and gaps
  Merman,   // swims, leaps out onto the floor, walks, spits a fireball or lunges
  Merman2,  // swims, leaps out spinning, walks, breathes a water blast and slides back
  Skeleton, // bone thrower: keeps its distance, lobs bones on a timer, hops walls and gaps
  BloodSkeleton,  // walks back and forth; struck down it collapses, then rebuilds itself
  BloodyZombie,   // ambles, chases Alucard when his back is turned, slashes; bleeds when hit
  AxeKnight,      // steps toward and away, throws axes standing or ducking; falls to pieces
  Spittlebone,    // crawls round floors, walls and ceilings; spits acid from the ceiling
  GlobeTable,     // a table with a globe: one hit breaks it and drops the room's item
  Container,      // the laboratory's flame tables, relic jars and life-max tank: a hit breaks them for their prize
  Ornament,       // a still picture the room places (the red-eyed busts)
  Cloche,         // a glass cloche of liquid holding a sub-weapon: a hit shatters it
  TwinGround,     // a twin boss fight's ground fighter (twin_boss.h)
  TwinFlyer,      // a twin boss fight's flyer: swoops, strafes, carries its partner
  // Things enemies make (no behaviour of their own in packs):
  Fireball,        // the merman's fireball (hurts on contact; a hit destroys it)
  WaterBlast,      // merman 2's breath (hurts on contact)
  FlameSpit,       // merman 2's harmless flames
  SkeletonBone,    // the skeleton's thrown bone (hurts on contact; a hit destroys it)
  KnightAxe,       // the axe knight's axe (flies out and comes back; a hit breaks it)
  Spit,            // the spittlebone's acid drop (hurts; splashes where it lands)
  TwinWeapon,      // the ground twin's weapon: its reach while held, then thrown away
  TwinGroundShot,  // the ground twin's shot from its weapon
  TwinFlyerShot,   // the flyer's small shot
  TwinFlyerBigShot,// the flyer's big shot (enraged), leaving a fading trail
  TwinTrail,       // a fading copy of the big shot (no hitbox)
  Explosion,       // the shared explosion (animation set 2 of DRA.BIN)
  ExplosionVariant,// small explosions (the warg's dust)
  GreyPuff,        // dust puff (DRA set 5)
  IntenseExplosion,// the doors' and the stairway's bright puff (DRA set 5, added)
  PuffOpaque,      // explosion puffs (the zombie's, merman 2's)
  PuffTrans,       // the warg's death puffs
  BonePart,        // the sword skeleton's bones flying apart
  SkeletonPiece,   // the skeleton's pieces flying apart
  BloodDrip,       // a drop of blood falling from the bloody zombie's knife
  BloodSplatter,   // blood sprayed when the bloody zombie is hit or dies
  KnightPiece,     // a piece of the axe knight's armour bouncing on the floor
  SpittlePiece,    // a piece of a beaten spittlebone
  WallDebris,      // rubble from the laboratory's secret wall: bounces, then crumbles
  JarShine,        // the shine on a relic jar's glass (drawn added)
  ClocheGlass,     // a piece of a shattered cloche
  ClocheBubble,    // a bubble rising in a cloche's liquid
  BurningDrop,     // a drop of a cloche's liquid, burning as it falls
  AcidDrop,        // a drop of the spit's splash
  JumpBubble,      // drops shed by a merman leaping out of the water
  WaterSplash,     // the splash where a merman breaks the surface
  HighSplash,      // a column of spray in that splash
  SplashDrop,      // a drop of water flying from the splash
  MermanBurst,     // the merman's death burst
  DeadMerman,      // merman 2's melting pieces
  PrizeDrop,       // hearts, money, sub-weapons, vessels (DRA set 3)
  EquipDrop,       // equipment and other items (drawn with the item's icon)
  // (added later; kept at the end so the others keep their numbers)
  Owl,             // the Owl Knight's owl: perches on him, swoops and dives at Alucard
  OwlKnight,       // paces, slashes, lunges and thrusts; works with his owl
  OwlKnightSword,  // the Owl Knight's reach: a hitbox following his picture
  Gurkha,          // a giant brother (giant_brothers.h): strides, hops, swings or throws his kukri
  Hammer,          // a giant brother: strides, hops, brings his hammer down two-handed
  Blade,           // a giant brother: strides, hops, slashes with two swords, kicks
  GiantPart,       // one limb of a giant brother's body: struck, the brother takes the hit
  GiantWeapon,     // a giant brother's weapon, held in a hand (or thrown)
  Slinger,         // Marble Gallery's rib thrower: keeps its distance, throws ribs flat, hops a ledge's wall
  SlingerRib,      // the slinger's rib (hurts on contact; a hit destroys it)
  SlingerPiece,    // the slinger's pieces flying apart
  Skelerang,       // Marble Gallery's boomerang skeleton: wakes, throws two boomerangs thrice, cowers up close
  SkelerangRang,   // one of its boomerangs (hurts on touch; can't be struck)
  SkelerangPiece,  // a burning piece of a beaten skelerang
  Ghost,           // Marble Gallery's flaming ghost: fades in, flickers after Alucard (made by the ghost spawner)
  FleaMan,         // a hopping imp: waits, then leaps at, over or away from Alucard
  OuijaTable,      // a haunted table: wakes when Alucard comes near, walks at him, sends its vase and beaker flying
  OuijaPiece,      // the table's vase or beaker circling it (or the chair beside it)
  Marionette,      // a puppet on strings: bobs, rises, swoops at Alucard, laughs and slumps
  MarionettePiece, // a piece of a beaten marionette falling apart
  StoneRose,       // one of the twelve parts of a stone rose (root, ten stem pieces, the flower)
  RoseSeed,        // the stone rose's bouncing seed
  RoseSpore,       // one of the seeds it sprays once opened, drifting in a wave
  RoseBurst,       // an explosion thrown out sideways when a stone rose dies
  Ctulhu,          // a winged demon: breathes, looks about, hops after Alucard spitting fireballs, flies, sends an ice wave
  CtulhuFireball,  // its fireball (hurts on contact; a hit destroys it)
  CtulhuShockwave, // its ice wave racing along the floor (can't be struck)
  Diplocephalus,   // a skeletal beast on four feet: plods at Alucard, hops back when struck, a fire-spitting head on its tail
  DiploFoot,       // one of its feet (the body steps them; they fly off when it dies)
  DiploLeg,        // one of its legs, between the body and a foot
  DiploTail,       // one of the seven pieces of its tail (the last its head)
  DiploFireball,   // the head's fireball: shoots out, slows, then homes on Alucard
  DiploDrool,      // a drop of drool falling from its jaws
  PlateLord,       // an armoured knight on jointed legs: steps at Alucard, whirls and slams a ball and chain
  PlateLordFoot,   // one of its feet (its leg is drawn from it)
  PlateLordArm,    // its arm, from shoulder to mace hand
  PlateLordPiece,  // its helm, shoulder plate or gauntlet plates
  PlateLordChain,  // its chain (ten links)
  PlateLordBall,   // the ball on the chain
  // The Northern Channel's own (an original stage; docs/NORTHERN_CHANNEL.md).
  SluiceWraith,    // floats through walls after Alucard, keeps its distance, throws a chain hook
  WraithHook,      // its hook: flies out, pulls Alucard toward the wraith if it catches him, reels back
  GargoyleSpout,   // a stone head in a wall or ceiling: jets water on a rhythm; breaks after 10 hits
  SpoutJet,        // its jet: from the mouth to the next wall, hurts and pushes along it
  SiltLeech,       // hangs under ledges and drops on Alucard, wriggles after him; darts about in water
  Waterfall,       // scenery: falling water, behind the room's tiles or in front of everything
  // The Outer Wall's (decomp st/no1).
  MedusaHead,      // flies across the screen in a wave (params 1: the yellow one, whose touch turns to stone)
  SpearGuard,      // a skeleton with a spear: paces, keeps its distance, jabs, lunges, spins to block, throws the spear
  SpearGuardBlock, // the spear guard's spear: its reach, following his picture (struck only while he spins)
  ThrownSpear,     // the spear guard's thrown spear: flies out, dipping (params 1: the guard has a spare)
  BoneArcher,      // a skeleton archer: keeps its distance, hops ledges, shoots crouching, kneeling or standing
  BoneArcherArrow, // its arrow: flies straight; sticks in Alucard a moment; struck, it snaps in two (params 1, 2: the halves)
  BoneArcherPiece, // a piece of a beaten bone archer, flung up, bursting when it lands
  BoneMusket,      // one of a file of three musketeers taking turns to fire, fall back and reload (params 0 leads)
  MusketShot,      // a musket's shot: a flash at the muzzle and a line straight out to Alucard or the screen's edge
  AxeKnightBlue,   // the Outer Wall's axe knight: also charges and lobs axes up at a ledge; loses its helm when hurt
  AxeKnightReach,  // its axe in hand: a hitbox following its picture (can't be struck)
  FireFlash,       // a flash of fire (DRA set 8, scaled up), as an axe knight bursts
  SkeletonApe,     // walks at Alucard, punches ahead or kicks behind; (params 1, 2) carries a barrel to hurl
  ApePunch,        // the ape's reach: a hitbox following its punch
  ApeBarrel,       // its barrel: carried overhead, then hurled rolling and bouncing; bursts into staves
  BarrelPiece,     // a stave of a burst barrel, bouncing until it breaks
  SwordLord,       // a giant armoured swordsman: keeps 64-96 px off, sweeps or lunges and stabs; shatters in a glow
  SwordLordReach,  // its sword: a hitbox following its picture
  SwordLordPiece,  // a piece of a beaten sword lord's armour, falling, bursting or fading where it lands
  ArmorLord,       // a giant knight: paces 80-112 px off, then slashes overhead, sends fire along the floor, or
                   // kneels behind a hail of fireballs; may raise a shield as Alucard swings. Beaten, it stays beaten
  ArmorLordReach,  // its sword (and its fireballs): a hitbox following its picture
  ArmorLordFlame,  // a column of its fire wave, rising as it creeps along the floor and lighting the next
  ArmorLordBurn,   // where a flame column caught Alucard: a short-lived hitbox
  // The Doppelganger's room (decomp boss/bo4; doppelganger.h).
  Doppelganger,    // Alucard's double: a second Player driven by its own mind (his fists are his bite box)
  DopKnife,        // his thrown knife: flies straight; glances off a wall or Alucard and falls away
  // The Long Library's (decomp st/lib).
  FleaArmor,       // a flea man in armour: hops, runs at Alucard, leaps; beaten, its armour bursts and the flea man inside carries on
  FleaArmorPiece,  // a piece of its burst armour, flung up and falling
  Dhuron,          // a headless swordsman: strides at Alucard and slashes; calls lightning into its sword (thunder, double damage)
  DhuronPiece,     // a piece of a beaten Dhuron, flung up and bursting (its head bounces)
  DhuronBolt,      // the lightning it calls: zigzags down from the screen's top to its neck, then a glow rising off it
  Spellbook,       // a flying book (drawn in 3D): drifts after Alucard, turns to him, opens and casts its spell
  MagicTome,       // the same, darting straight across or up and down at him
  BookSpell,       // a book's spell: blooms out of its pages and fades (params 0 the spellbook's, 2 the tome's)
  BookPage,        // a page torn from a beaten book, flung out and falling
  Thornweed,       // a weed: wakes as Alucard comes near and sways (params 1: a Corpseweed grows out of it)
  Corpseweed,      // the Corpseweed: leaves and a stalk grow, its head sways atop it and spits at him
  CorpseweedSpit,  // its spit: lobbed at him, splashing where it lands
  Ectoplasm,       // a blob circling its spot in the room; swells away when he swings
  EctoplasmWisp,   // a wisp it sheds, rising as it fades
  // The Lesser Demon's fight (lesser_demon.h).
  LesserDemon,     // walks, hops, flies; punches, blasts, spits poison and calls up minions (its punch is its bite box)
  DemonSpit,       // its spit: falls slanting, splashes, and a column of poison rises where it landed
  DemonBlast,      // its blast: flies straight with lightning crackling round it
  DemonWall,       // a stone piece that drops to seal the arena (and bursts when the fight is over)
  Mudman,          // rises out of a mound of mud, shambles at Alucard and swings an arm; slumps back at a wall
  MudmanPiece,     // a clod of a beaten Mudman, flung up and falling
  // The Clock Tower's (enemy.cpp).
  PhantomSkull,       // lunges at Alucard and back to a stop, chattering, leaving fading copies
  PhantomSkullTrail,  // one of those copies
  FlailGuard,         // shuffles back and forth, slamming down its flail
  FlailGuardFlail,    // the flail: follows its pictures on a chain
  FlailGuardBone,     // a bone of a beaten Flail Guard, flung up and bursting
  Harpy,              // circles him, swoops feet first and spits flames
  HarpyKick,          // its feet: a hitbox following its pictures
  HarpyDagger,        // the dagger it throws when it first sees him
  HarpyFlame,         // one of its three flames (or a fading copy of one)
  HarpyFeather,       // a feather shed when it is struck or falls
  SkullLord,          // a giant drifting skull
  SkullLordOutline,   // its shimmering outline (and the copies it leaves)
  SkullLordEye,       // its eye, following Alucard
  SkullLordShard,     // a shard of a beaten Skull Lord
  CloakedKnight,      // darts round Alucard with its sword circling it, and thrusts it out
  CloakedKnightCloak, // its cloak, swinging as it moves
  CloakedKnightSword, // its sword (params 1: the blade's second hitbox)
  CloakedKnightAura,  // a glow it sheds
  // Karasuman's fight (karasuman.h).
  Karasuman,          // the boss
  KaraFeatherShot,    // a feather he fans out
  KaraOrb,            // an orb that homes in on Alucard
  KaraRaven,          // a raven he sends out (params 1: one he gathers)
  KaraFeather,        // a loose feather
  KaraRavenAbsorb,    // as he burns: a raven scattering (params 1: his dark shape)
  KaraDoor,           // a door sealing the arena
  // A spike the Spike Breaker broke (e_spikes.h): a piece of it thrown off
  // (params: low byte the way it pointed, high byte 1 or 2 the side it
  // flies to), and the puff of dust it leaves.
  SpikePiece, SpikeDust,
  // The Underground Caverns (caverns_enemies.cpp).
  Toad, ToadTongue, Frog, KillerFish, KillerFishPuff,
  FishheadPost, Fishhead, FishheadFireball, FishheadBubble, FishheadFlame, FishheadPart,
  FrozenShade, FrozenShadeCrystal, FrozenShadeIcicle, FrozenShadeIcicleTip,
  // Scylla's and the Wyrm's fights (scylla.h).
  Scylla,          // the boss
  ScyllaWolf,      // the wolf's head on her
  ScyllaTentacle,  // one of her five tentacles
  ScyllaBlade,     // the blade of water she throws
  ScyllaJet,       // a jet of water feeding it
  ScyllaSkull,     // a skull of bubbles
  ScyllaOrb,       // the wolf's orb of water, following Alucard
  ScyllaRock,      // a rock its howl brings down
  ScyllaDroplet,   // a drop of a burst orb or skull
  ScyllaFlame,     // a flame of her end (params 0: a joint's puff)
  Wyrm, WyrmJoint, WyrmHead,  // a Wyrm's root in the wall, a piece of its body, its head
  ScyllaGate,      // a gate that shuts Alucard in
  ScyllaDebris,    // a chip off the Wyrm's wall
  BloodSpurt,  // a drop of blood thrown up as the bloody zombie crumples
  // The Succubus's fight (succubus.h).
  Succubus,          // the boss
  SuccubusPetal,     // a petal that curses
  SuccubusWings,     // her wings folding over Alucard as she holds him
  SuccubusClone,     // one of her six false selves
  SuccubusBall,      // the pink orb they throw
  SuccubusSpike,     // a spike stretching from her wings
  SuccubusSpikeTip,  // its tip, the part that hurts
  SuccubusBite,      // never in the room: the numbers of her bite
  // The Royal Chapel (chapel_enemies.cpp).
  BoneHalberd,        // jabs, spins its halberd, lunges, hops over gaps
  BoneHalberdAttack,  // its halberd's reach, following its picture
  ChapelPiece,        // a piece of a beaten chapel enemy, spinning as it falls, then bursting
  ChapelPart,         // one part (params) of a beaten enemy's last picture, tossed off
  CornerGuard,        // keeps to a staircase: slashes up it, lunges down it
  CornerGuardAttack,  // its sword's reach
  BonePillar,         // one of a pillar's two dragon skulls (params 1: the upper)
  BonePillarBall,     // the spiked ball some pillars carry
  BonePillarFire,     // a skull's breath of fire, then its sparks
  BonePillarPart,     // a piece of a beaten skull
  WingedGuard,        // a skeleton on bat's wings flying across
  WingedGuardPart,    // one of its eight pieces
  BlackCrow,          // perches, dives at Alucard, climbs back
  BlueRaven,          // comes to his height, then darts at him
  HuntingGirl,        // the Hunting Girl: a ghost girl with a long sword, and her spirit behind her
  HuntingGirlBlade,   // a point along her sword (params 1-3: a quarter, half, three quarters out)
  SpectralSword,      // the Spectral Sword: a haunted blade in a ring of swords
  SpectralWeapon,     // one sword of its ring (params 0: of the twelve small, 1: of the four large)
  SpectralAura,       // a glow swelling off it
  ConfessionalGhost,  // the confessional's ghost, priest or penitent, that comes as Alucard sits
  ConfessionalBlade,  // a blade thrust out through the confessional's screen (params 0-4)
  ConfessionalChip,   // a splinter of the screen it breaks out through
  // The Hippogryph's fight (hippogryph.h).
  Hippogryph,         // the boss
  HipPart,            // the second box that takes hits for it, shaped by its pose
  HipFire,            // a puff of its fire breath (params 0/1 upper/lower, 2/3 their twins; 3 burns)
  HipSpark,           // a spark off a puff
  HipEgg,             // an egg it lays, that hatches into a bird
  HipFeather,         // a loose feather (params 1: one that sways)
  HipGate,            // a gargoyle gate (params 0/1 the left/right tongue, 2 a block below)
  // The Castle Keep's (keep_enemies.cpp).
  FleaRider,          // a bird ridden by a flea man, wheeling round Alucard
  FleaRiderPiece,     // a piece of a beaten one
  // Richter's fight (richter.h).
  Richter,            // the boss
  RicArm,             // anything of his that hurts (params: ric::Arm)
  RicFx,              // his dust and fire, the orb's shards (params: ric::Fx)
  ShaftOrb,           // the orb that rules him, seen through the Holy Glasses (params 1: Shaft's shade)
  // The Abandoned Mine's (mine_enemies.cpp).
  Gremlin,            // bounces about dropping flames (params: which way it starts)
  GremlinGlow,        // its glow (params 0) and its spoon's fire (1)
  GremlinFire,        // a flame it dropped
  SalemWitch,         // a witch on a broom
  SalemWitchFx,       // her lights and shadows (params: witch::Fx)
  SalemWitchCurse,    // the character she throws
  SalemWitchBolt,     // one of her three bolts (params 0-2)
  VenusWeed,          // the root, dressed as a Thornweed
  VenusFlower,        // the woman in the flower
  VenusTendril,       // one of ten (params 0-9)
  VenusDart,          // a thorn (params 0-4)
  VenusFlash,         // the light over the plant as she attacks
  // The Catacombs' (catacombs_enemies.cpp).
  FireBurst,          // one of the six flames a coffin or one of its beasts goes up in
  Slime,              // a slime: two ends that crawl by turns, a skin stretched between
  LargeSlime,         // the large one, that also leaps
  SlimeEnd,           // the large one's other end, a body of its own
  Wereskeleton,       // stalks, whips, rains bones, charges on all fours
  WereskeletonBone,   // a bone it throws
  WereskeletonWhip,   // the tip of its whip
  WereskeletonPiece,  // a piece of a beaten one, flaming
  GraveKeeper,        // crouches till he is near, then fights with fists and feet
  GraveKeeperBlow,    // his fist or foot
  BoneArk,            // two skeletons bear an ark a skull rises from and fires
  BoneArkBearer,
  BoneArkSkull,
  BoneArkShot,
  BoneArkPiece,
  Lossoth,            // throws fire from his lantern, or spills it along the floor
  LossothLantern,
  LossothFireball,    // (and, with the same numbers, LossothFire)
  LossothFire,
  LossothEmber,
  DiscusLord,         // strikes with a blade on a chain, and throws it
  Discus,
  DiscusTrail,
  DiscusPiece,
  HellfireBeast,      // punches, and calls down lightning and fire
  HellfirePunch,
  HellfireBolt,
  HellfirePillar,
  HellfirePiece,
  HellfireLight,
  // Cerberus's fight (cerberus.cpp, lair_fight.h).
  Cerberus,
  CerberusFire,       // a fireball (params: which head's)
  CerberusBeam,       // a burst of its beams (params: which head's)
  CerberusBlaze,      // the fire behind the room, and the fight's course
  CerberusPuff,       // a puff of flame (params 0: the backdrop's)
  LairGate,           // a gate at an end of the room (params 1: the right)
  // Granfaloon's (granfaloon.cpp).
  Granfaloon,         // the core of the ball
  GranfaloonShell,    // the bodies about it (params: which of nine)
  GranfaloonBack,     // the bodies behind a shell
  GranfaloonPiece,    // half a broken shell
  GranfaloonDebris,
  GranfaloonTentacle, // params: which of eight
  GranfaloonHead,
  GranfaloonBeam,     // a tentacle's beam, with its light, mouth and darts
  GranfaloonGlow,
  GranfaloonMuzzle,
  GranfaloonDart,
  GranfaloonLaser,    // the core's homing laser
  GranfaloonZombie,   // one of the dead that gets up and walks
  GranfaloonFaller,   // and one that only falls
  GranfaloonFlame,    // params: which of seven kinds
  CryptGate,          // a gate of its room (params 0 the right, 1 the left)
  CryptDust,
  // The Colosseum's and Olrox's Quarters' (colosseum_enemies.cpp).
  ValhallaKnight,     // a rider who charges up and down
  ValhallaPart,       // his horse (params 0) and his lance (1)
  ValhallaPiece,
  BladeSoldier,       // paces, then shoots forward behind its blade
  BladeSoldierBlade,
  BladeMaster,        // answers what Alucard does
  BladeMasterBlade,
  BladeMasterPiece,   // his head (params 0) and body (1)
  BladeMasterFire,
  Paranthropus,       // a giant skeleton with a great bone
  ParanthropusClub,
  ParanthropusBone,   // the bone, thrown
  ParanthropusSkull,  // what is left of it
  Armory,             // Olrox's Spectral Sword: a haunted sword with fifteen weapons
  ArmoryWeapon,
  ArmoryAura,
  // Olrox's (olrox.cpp, olrox_demon.cpp).
  Olrox,              // the host himself
  OlroxBat,
  OlroxRift,          // what lets the skulls out
  OlroxSkull,
  OlroxBolt,
  OlroxPillar,        // of fire
  OlroxShadow,        // where he was a moment ago
  OlroxBurst,         // params: which of three, 0x10 the pale kind
  OlroxFurniture,     // params: what of the table and round it
  OlroxGate,          // params 1: the right one
  OlroxMorph,         // the change
  OlroxDemon,         // what comes of it: the body, that thinks for all of him
  OlroxDemonPart,     // a box about him
  OlroxHand,          // params 1: the near one
  OlroxBeam,
  OlroxFire,
  OlroxDrool,
  // The Colosseum's two champions (arena.cpp).
  ArenaMaster,        // tells the two what to do next (never seen)
  ArenaPortal,        // what they come through
  ArenaSmoke,         // inside it
  Minotaur,
  MinotaurAxe,        // its reach, and the axe itself when it is thrown
  MinotaurBreath,
  MinotaurPuff,       // what it goes up in
  Werewolf,
  WerewolfReach,
  WerewolfWave,
  WerewolfShadow,
  WerewolfBlast,      // where he comes down; params 1: the small ones beside it
  WerewolfPyre,
  WerewolfFlame,      // of the pyre
  // More of the Northern Channel's (at the end: the kinds' numbers are in the state hash).
  WaterSheet,         // scenery: a body of water, see-through, over whoever is in it
  ChannelBits,        // what its enemies leave: the wraith's collapse, its chain, a spout's rubble, a leech's scraps
  BossPrize,          // the lights that gather before a boss's Life Max Up (boss_prize.h)
};
// The names behaviours go by in packs ("behavior" in an enemy definition).
const char* enemy_kind_name(EnemyKind k);
bool enemy_kind_from_name(const std::string& name, EnemyKind& out);

namespace enemy_tuning {
constexpr fx GRAVITY      = FX(22.0 / 128);
constexpr fx MAX_FALL     = FX(7.0);
constexpr fx WALK_SPEED   = FX(0.5);
constexpr fx KNOCKBACK    = FX(2.0);     // the test enemies are pushed away when hit
constexpr fx KNOCK_DECEL  = FX(0.125);
constexpr int STAGGER_FRAMES = 16;
constexpr int FLASH_FRAMES   = 15;       // the original's hit flash (flags & 0xF)
}  // namespace enemy_tuning

// The original's entity flags (decomp include/game.h) that the engine uses.
namespace eflag {
constexpr uint32_t BLOOD = 0x10;               // cut hits draw blood
constexpr uint32_t DROP_A = 0x400, DROP_B = 0x800;  // may drop something (chance by which)
constexpr uint32_t COUNTS_KILL = 0x1000;
constexpr uint32_t NOT_AN_ENEMY = 0x01000000;
constexpr uint32_t KEEP_ALIVE = 0x04000000;    // stays when off screen
constexpr uint32_t DESTROY_BARELY_OFF = 0x40000000;
constexpr uint32_t DESTROY_OFF = 0x80000000u;
}  // namespace eflag

// An enemy's stats, from a pack's enemy definitions (docs/CONTENT_PACKS.md):
// the vanilla ones come from your disc (import_enemies.cpp), others
// can reuse a behaviour with their own numbers.
struct EnemyDef {
  std::string name;
  EnemyKind behavior = EnemyKind::Dummy;
  int hp = 0;          // 0: can't be defeated
  int attack = 0;      // damage on contact, before the player's defence
  int defense = 0;
  int element = 0;     // its attack's element bits
  int half_w = 8, half_h = 16;  // the hitbox, as in the original's table
  int level = 0, exp = 0;
  int bite_attack = 0;  // a second attack's damage (the warg's lunge)
  int bite_element = -1;  // and its element (-1: the body's)
  int weak = 0, strong = 0, immune = 0, absorb = 0;  // element bits
  int hitbox_state = 3;
  int table_id = -1;   // the original's enemy table entry (the librarian's list counts it when struck)
  int palette = 0;     // a pack's own enemy: the colours its pictures start in (0: the behaviour's own)
  int rare_item = 0, uncommon_item = 0;  // drop ids (under 0x80 prizes, from 0x80 items)
  int rare_rate = 0, uncommon_rate = 0;  // out of 256
  uint32_t flags = eflag::DROP_B | eflag::COUNTS_KILL | eflag::DESTROY_OFF;
  std::string title;
  // A shot it fires (the mermen's): attack, element and hitbox.
  int shot_attack = 0, shot_element = 0, shot_w = 6, shot_h = 3;
  int shot_hp = 1;  // when it can be struck down (the skeleton ape's barrel)
  // A second, bigger shot (the twin flyer's when enraged).
  int big_shot_attack = 0, big_shot_element = 0, big_shot_w = 10, big_shot_h = 10;
  // A part of its body with its own stats (Diplocephalus's tail).
  int part_attack = 0, part_element = 0, part_w = 4, part_h = 4;
};
using EnemyDefs = std::map<std::string, EnemyDef>;
// The test enemies (dummy, walker), and STAND-IN numbers for the Castle
// Entrance's enemies for when no pack defines them.
EnemyDefs builtin_enemy_defs();
// Adds or replaces definitions from a pack's JSON object of name -> fields.
struct Json;
bool add_enemy_defs(const Json& j, EnemyDefs& defs, std::string& error);

struct Enemy;
// What an enemy sees of the world each frame, and where it puts what it
// makes (new entities, sound effects).
// The volume (1-127) and pan (-8..8) the original's PlaySfxPositional gives
// a sound made at a screen position; false when it is too far off to hear.
inline bool positional_level(int screen_x, int screen_y, int& vol, int& pan) {
  // Measured from the middle of the screen (128, 128). The pan grows a step
  // per 32 px beyond the middle 32 px, up to 8 either side. The volume
  // drops half a step per px of distance across beyond 96 px (less what is
  // left of that margin), plus distance up or down beyond 112 px.
  const int across = screen_x - 128;
  const int far_x = std::abs(across), far_y = std::abs(screen_y - 128);
  const int steps = std::clamp((far_x - 32) >> 5, 0, 8);
  pan = across < 0 ? -steps : steps;
  const int quiet = (far_x - 96) + std::max(far_y - 112, 0);
  vol = 127 - (std::max(quiet, 0) >> 1);
  return vol > 0;
}

// The pan (-8..8) the stage water effects give a sound at a screen x:
// (x - 120) / 16.
inline int water_pan(int screen_x) { return std::clamp((screen_x - 120) >> 4, -8, 8); }

// Where the parts of some sets' pictures lie: by animation set (0x8000 | the
// stage's own), then picture, [x, y, width, height] a part, from the
// entity's point. A beaten enemy's pieces start there.
using PartLayouts = std::map<int, std::vector<std::vector<std::array<int, 4>>>>;

// An animation set by itself: the Castle Entrance's bursts of flame (its set
// 9), wherever they burn.
constexpr int ENTRANCE_BURSTS = 0x4009;

struct EnemyContext {
  const Room* room = nullptr;
  int player_x = 0, player_y = 0;   // room px
  int cam_x = 0, cam_y = 0;
  uint32_t timer = 0;               // the game's frame counter (g_Timer)
  std::function<int()> random;      // the original's Random(): 0..255
  std::vector<Enemy>* spawned = nullptr;
  std::vector<int>* sounds = nullptr;
  // The stage's water (the original's g_WaterXTbl entry the mermen use):
  // surface and bottom, room y.
  int water_top = 440, water_bottom = 512;
  bool player_facing_left = false;  // which way Alucard faces (the bloody zombie checks)
  bool player_dead = false;         // Alucard has fallen (the original's PLAYER_STATUS_DEAD)
  bool player_special = false;      // Alucard is throwing a sub-weapon (the original's SUBWPN status)
  bool player_striking = false;     // Alucard's attack began in the last 4 frames (the original's status 0x400)
  bool attack_tapped = false;       // the attack button went down this frame (the original's PAD_SQUARE tap)
  uint32_t* lib_fight = nullptr;    // the Lesser Demon's fight's flags (lesser_demon.h), when one is on
  DreamFight* dream = nullptr;      // the Succubus's dream (succubus.h), while he is in it
  uint32_t* kara_fight = nullptr;   // Karasuman's fight's flags (karasuman.h), when one is on
  LairFight* lair = nullptr;        // Cerberus's or Granfaloon's fight (lair_fight.h), in its room
  bool player_grounded = false;     // Alucard stands on something
  uint32_t* hip_fight = nullptr;    // the Hippogryph's fight's flags (hippogryph.h), in its room
  RichterFight* ric = nullptr;      // Richter's fight (richter.h), in his room
  std::vector<std::string>* tile_swaps = nullptr;  // room tile swaps an entity asks for (applied after the frame)
  // The visible screen's edges across (room px; wider than the original's
  // 256 in a wide view), and the shield's box while he holds one up.
  int view_left = 0, view_right = 0;
  Rect guard{};
  bool* guard_met = nullptr;        // set by what turns away at the shield by itself
  bool meets_guard(const Rect& box) const {
    const bool met = overlaps(box, guard);
    if (met && guard_met) *guard_met = true;
    return met;
  }
  // The camera's limits across (the original's g_Tilemap.x and width): the
  // room, or the area a camera lock holds it to.
  int bound_left = 0, bound_right = 0;
  // The stage's entity set-ups (the original's EInit table, from
  // import_stage_data.cpp): animation set, first frame, unk5A,
  // palette, enemy id. An enemy takes its pictures and palette from the
  // entry with its enemy id, so it draws right in every stage; without the
  // table it keeps the Castle Entrance's numbers.
  const std::vector<std::array<int, 5>>* einit = nullptr;
  const PartLayouts* layouts = nullptr;
  // The parts of a set's picture, or nullptr when they aren't known.
  const std::vector<std::array<int, 4>>* parts_of(int set, int frame) const {
    if (!layouts) return nullptr;
    const auto it = layouts->find(set);
    if (it == layouts->end() || frame < 0 || size_t(frame) >= it->second.size()) return nullptr;
    return &it->second[size_t(frame)];
  }
  const std::vector<int>* prizes = nullptr;  // the stage's room items (PrizeDrops)
  uint32_t relics_found = 0;                 // Relics::found (a relic jar doesn't release one already had)
  TwinLink* twin = nullptr;                  // a twin boss fight's shared state (twin_boss.h), when one is on
  DopFight* dop = nullptr;                   // the Doppelganger's fight (doppelganger.h), when one is on
  ScyllaFight* scylla = nullptr;             // Scylla's rooms' state (scylla.h), in her stage
  bool player_attacking = false;             // his attack is under way (the original's step_s & 0x40)
  bool player_jumping = false;               // he is in the air (Player_Jump)
  fx player_vx = 0;                          // his speed across
  bool player_walking = false;               // he is walking (the original's Player_Walk)
  bool player_crouching = false;             // Alucard is ducking (the original's PLAYER_STATUS_CROUCH)
  bool player_bat = false, player_wolf = false;  // Alucard is a bat, a wolf (PLAYER_STATUS_BAT_FORM, _WOLF_FORM)
  bool player_sitting = false;               // he sits in a chair
  int player_seat = -1;                      // the x (room px) of the chair he has just sat down in, or -1
  bool player_threw = false;                 // a sub-weapon left his hand in the last 4 frames (ALU_T_USE_SUBWPN)
  bool player_casting = false;               // he is casting a spell (ALU_T_USE_SPELL)
  bool* shake = nullptr;                     // set to shake the camera (the hammer's blow)
  int alcove_water = 0;                      // the caverns' alcove flooding (CastleFlags::no4_water)
  std::vector<Enemy>* everyone = nullptr;    // all the room's enemies (partners find each other by tag)
  // The enemy definitions in play (an enemy that becomes another takes its stats).
  const std::map<std::string, EnemyDef>* defs = nullptr;
  // The entry for an enemy id, or nullptr.
  const std::array<int, 5>* init_for(int enemy_id) const {
    if (!einit) return nullptr;
    for (const auto& e : *einit)
      if (e[4] == enemy_id) return &e;
    return nullptr;
  }
  int rnd() const { return random ? random() & 0xFF : 0; }
  void sfx(int id) const { if (sounds && id) sounds->push_back(id); }
  // An effect by where it is on screen (the original's PlaySfxPositional:
  // quieter away from the middle, panned to its side). Encoded as for
  // Game::take_sound_events_with_levels().
  void sfx_at(int id, int screen_x, int screen_y) const {
    if (!sounds || !id) return;
    int vol = 0, pan = 0;
    if (positional_level(screen_x, screen_y, vol, pan)) sounds->push_back(id | vol << 16 | (pan + 9) << 24);
  }
};

// How long an Armor Lord burns once it has faded, and the ember its fire
// wave's columns leave dims, in frames.
constexpr int ARMOR_BURN_LENGTH = 246, ARMOR_EMBER_LENGTH = 72;

struct Enemy {
  EnemyKind kind = EnemyKind::Dummy;
  std::string def_name;   // which definition it came from (drops, experience)
  bool named = false;     // the Faerie Scroll has given its name
  fx x = 0, y = 0;        // position (room px)
  fx vx = 0, vy = 0;
  bool flip = false;      // the original's facingLeft: true = facing right
  bool facing_left() const { return !flip; }
  bool on_ground = false;
  // The hitbox: half sizes, and the centre's offset (x toward where it faces
  // away from when unflipped, as the original's hitboxOffX; y down).
  int half_w = 8, half_h = 16;
  int off_back = 0, off_y = 0;
  int hitbox_state = 3;   // 1 touches the player, 2 takes hits; 0 none
  int flash = 0;          // the original's hit flash (flags & 0xF)
  int struck_element = 0;  // what the last blow was made of (drawing only)
  int flash_kind = 0;     // which palettes it flickers between (by element)
  int hit_effect = 0;     // palette to go back to
  int stun = 0;           // frames frozen by the weapon that hit it
  int stagger = 0;        // the test walker's knockback
  // Per attacker, the frames before it can hit again: 0 the right hand's
  // swing, 1 the bat's fireball, 2 a touch, 3 nothing now, 4 the shield, 5
  // the left hand's swing, 6-9 what weapons throw off, 10-13 the sub-weapons
  // and spells, by turns (subweapons.h, hand_shots.h).
  std::array<int, 18> immune_for{};  // (14-17: a familiar's)
  uint32_t serial = 0;    // names it for what aims at it (0: not named yet)
  uint32_t last_swing = 0;
  uint32_t hits = 0;
  int hit_flags = 0;      // the original's hitFlags this frame (1-3 by damage)
  int hp = 0, max_hp = 0; // max_hp 0: can't be defeated (the dummy)
  int contact_damage = 0; // attack value against the player
  int element = 0;        // its attack's element
  int bite_damage = 0;    // attack of its second box (the warg's jaws)
  int bite_element = -1;  // that box's element (-1: the body's)
  bool defeated = false;  // the original's FLAG_DEAD: runs its death next update
  bool gone = false;      // removed at the end of the frame
  bool loose = false;     // part of a death: the stopwatch doesn't hold it (stopped_time.h)
  uint32_t age = 0;
  uint32_t flags = 0;     // the original's entity flags (eflag)
  int params = 0;         // the room object's or spawner's parameters
  int object = -1;        // the room object it came from (-1: none)
  int z = 0x88;           // draw priority (the player is 0x94)
  bool smoky = false;     // an explosion drawn as dull smoke (for the picture only: not hashed)
  // The original's state: step, sub-step, animation (pose index and timer
  // in AnimateEntity), the frame shown and how it's drawn.
  int step = 0, step_s = 0;
  int pose = 0, pose_timer = 0;
  int anim_set = 0;       // 0x8000 | n: the stage's set n; n: DRA.BIN's set n; or ENTRANCE_BURSTS
  int frame = 0;          // animCurFrame (0: nothing)
  // The twin bosses' pictures (twin_boss.h): their `frame` holds a twin_pose
  // the behaviour reads, so the set's frame shown is kept apart, with the
  // animation playing it (art_anim -1: a held frame) and the base palette.
  int art = 0, art_anim = -1, art_pose = 0, art_timer = 0, art_pal = 0;
  int palette = 0;
  int blend = 0;          // blend_mode
  int opacity = -1;       // ENTITY_OPACITY shade (-1 off)
  int scale_x = 0x100, scale_y = 0x100, rotate = 0;
  // Behaviour scratch (the original's ext fields).
  int timer = 0, timer2 = 0, sub = 0, anchor = 0, attack_timer = 0, delay = 0, cycle = 0;
  // A second point an enemy carries along (the spittlebone's guide point
  // crawling ahead of it): position, speed and its own crawl state.
  fx aux_x = 0, aux_y = 0, aux_vx = 0, aux_vy = 0;
  int aux_state = 0, crawl = 0, turn = 0, turn_left = 0;
  bool held = false;      // a prize drop still floating in its cloche (no pickup, no falling)
  int alpha = 0, death_x = 0, death_y = 0, spin = 0, pal2 = 0;
  bool underwater = false, ignore_col = false, backward = false;
  fx ax = 0, ay = 0;      // extra velocities (the bat's wave, the puffs' drift)
  int item = 0;           // drops: what it is; shots: unused
  int tag = 0;            // enemies that work together share a tag (the owl and its knight)
  uint32_t mail = 0;      // notes left for it by its partner (the original's ext.owl.unk80)
  int life = 0;           // drops: frames before it vanishes
  std::vector<int> path;  // a drawn trail's points, room px (x, y pairs: the Dhuron's lightning bolt)
  // A giant brother's limb (giant_brothers.h): where it hangs from and how
  // it turns. The brother himself keeps his pose sequence here too.
  struct Joint {
    int slot = 0;         // its place in the body (0 the brother himself)
    int parent = 0;       // slot of the joint it hangs from
    int length = 0;       // px from that joint's point to its own
    int angle = 0;        // 0x1000 a full turn; 0 hangs straight down
    int spin = 0;         // turn a frame, toward `goal`
    int goal = 0;
    int ground = 0;       // a lower leg's floor: 0 none, 1 flat, 2 / 4 rising ahead / behind
    int seq = 0, left = 0;  // the pose sequence's entry and its frames left
    bool placed = false;  // already put in place this frame
    bool thrown = false;  // a weapon flying free (the kukri, a sword)
    bool lit = false;     // a sword's trail shown; a foot kicking
    std::array<int, 28> trail{};  // a sword's last seven edges (x0, y0, x1, y1), screen px, oldest first
  } joint;

  Rect body() const {
    if (half_w <= 0 || half_h <= 0) return Rect{};
    const int cx = fx_floor(x) + (flip ? -off_back : off_back);
    return Rect{cx - half_w, fx_floor(y) + off_y - half_h, half_w * 2, half_h * 2};
  }
  bool hurts_on_contact() const {
    return (hitbox_state & 1) && stagger == 0 && !body().empty() && !defeated && contact_damage > 0;
  }
  bool can_be_hit() const { return (hitbox_state & 2) && !defeated && !body().empty(); }
  bool is_merman() const { return kind == EnemyKind::Merman || kind == EnemyKind::Merman2; }
  bool is_effect() const { return kind >= EnemyKind::Explosion && kind <= EnemyKind::DeadMerman; }
  bool is_drop() const { return kind == EnemyKind::PrizeDrop || kind == EnemyKind::EquipDrop; }
  bool dying() const { return defeated && !gone; }
  // A second box (the warg's jaws): hurts on contact for bite_damage and,
  // like the body, takes hits. Empty when there is none.
  Rect bite_box() const;
  Rect reach{};           // the Doppelganger's fists or wing smash while they're out (his bite box)

  void update(EnemyContext& ctx);
  // A hit from the given side for `damage` HP (the test enemies' and the
  // generic part: the game applies the original's rules around it).
  void take_hit(bool from_right, int damage = 0);
  // Back-compat for tests: update with just the room and the player.
  void update(const Room& room, int player_x = 0, int player_y = 0, uint32_t random = 0);
};

// The point that must be out of the view (room px) for an enemy to be let go.
std::array<int, 2> leaving_point(const Enemy& e);

// The original's UnkCollisionFunc3 (for behaviours outside enemy.cpp):
// moves and falls, then four chained sensors look for a floor and it snaps
// to one. 1: landed.
int enemy_land(Enemy& e, const EnemyContext& c, const int16_t* sensors);
// The original's UnkCollisionFunc2: walks along the floor, then probes a
// wall and the floor ahead (1 fine, 0 no floor, 0xFF a wall, 0x80 no floor
// ahead, 0x61 a slope).
int enemy_walk(Enemy& e, const EnemyContext& c, const int16_t* sensors);
// A point crawling round the room's surfaces (the original's
// UnkCollisionFunc4): state & 3 is the surface it holds to (0 floor,
// 1 ceiling, 2 a wall to its left, 3 to its right). Returns the new state.
int enemy_crawl(fx& x, fx& y, fx& vx, fx& vy, const EnemyContext& c, int state);
// Small rising puffs of dust (the original's EntityExplosionVariantsSpawner):
// `count` of them from (dx, dy) off `from`, `gap` px apart, sizes from `index`.
void enemy_puffs(EnemyContext& c, const Enemy& from, int count, int params, int dx, int dy, int index, int gap);
// How one of a size (0-5) looks: its scale (0x100 as is) and how fast it rises.
struct PuffLook { int scale = 0; fx rise = 0; };
PuffLook enemy_puff_look(int size);
// The Underground Caverns' own creatures (caverns_enemies.cpp).
void update_caverns_entity(Enemy& e, EnemyContext& c);
// The Royal Chapel's (chapel_enemies.cpp).
void update_chapel_entity(Enemy& e, EnemyContext& c);
bool is_chapel_enemy(EnemyKind k);  // placed by rooms as objects
// The Castle Keep's (keep_enemies.cpp).
void update_keep_entity(Enemy& e, EnemyContext& c);
bool is_keep_enemy(EnemyKind k);    // placed by rooms as objects
// The Abandoned Mine's (mine_enemies.cpp).
void update_mine_entity(Enemy& e, EnemyContext& c);
bool is_mine_enemy(EnemyKind k);    // placed by rooms as objects
// The Catacombs' (catacombs_enemies.cpp).
void update_catacombs_entity(Enemy& e, EnemyContext& c);
bool is_catacombs_enemy(EnemyKind k);  // placed by rooms as objects
// The larger ones (catacombs_beasts.cpp).
void update_catacombs_beast(Enemy& e, EnemyContext& c);
bool is_catacombs_beast(EnemyKind k);
// The Colosseum's and Olrox's Quarters' (colosseum_enemies.cpp).
void update_colosseum_entity(Enemy& e, EnemyContext& c);
bool is_colosseum_enemy(EnemyKind k);  // placed by rooms as objects
// Where a Paranthropus holds its skull, that Alucard can stand on (room px).
bool paranthropus_skull(const Enemy& e, int& x, int& y);
struct LightShaft { int turn = 0, height = 0, half = 0; bool sings = false; };
std::vector<LightShaft> hellfire_shafts(int age);
// Six flames that burst from a spot and slow as they burn out.
std::vector<Enemy> make_fire_burst(int x, int y, const std::function<int()>& random);

// A new enemy whose feet (or, for the original's enemies, whose position)
// rest on the given point (room pixels).
Enemy make_enemy(EnemyKind kind, int feet_x, int feet_y);
Enemy make_enemy(const EnemyDef& def, int feet_x, int feet_y);

// A Diplocephalus and its fifteen parts (feet, legs, tail), sharing `tag`:
// the body first, then the parts in the order they update.
std::vector<Enemy> make_diplocephalus(const EnemyDef& def, int x, int y, int tag);
// Its back can be stood on (the original's torso entity) while it stands.
bool diplocephalus_rideable(const Enemy& e);

// A Plate Lord and its nine parts, sharing `tag`, in the order they update.
std::vector<Enemy> make_plate_lord(const EnemyDef& def, int x, int y, int tag, int params);

// Hearts, money and other prizes (item < 0x80), or equipment (item - 0x80:
// a hand item, or from 169 on armour and accessories), dropping from (x, y)
// as the original's prize and equipment drops do: `pop` throws it up first
// (an enemy's drop); a broken candle's just falls. `persistent`: stays until
// picked up (the guards' swords).
Enemy make_drop(int item, int x, int y, bool persistent = false, bool pop = true);
// Turns a picked-up drop into `item`, thrown back out behind Alucard (the
// sub-weapon he gives up for a new one).
void throw_back_drop(Enemy& d, int item, int y, bool facing_left);
// The shared explosion at a point (params as the original's E_EXPLOSION).
constexpr int APE_BARREL_BURST = 4;   // the step a Skeleton Ape's barrel bursts in
constexpr int TRAPPED_GUARD = 0x100;  // a Spear Guard's params: one of the four in the caverns' alcove
Enemy make_explosion(int x, int y, int params, int z = 0x88);
// The original's EntityIntenseExplosion: DRA set 5 rising 0.25 px a frame,
// a frame every 2, gone after 36; palette 0x170 added, or with any of
// params' bits 0xF0 palette 0x195 mixed half; priority params >> 8 (if any)
// plus 8.
Enemy make_intense_explosion(int x, int y, int params, int z = 0x88);
// The splash where something breaks the water's surface (the merman's, and
// Alucard's going in: EntitySplashWater): spray columns and drops.
Enemy make_water_splash(int x, int surface_y, int z = 0x94);

// Original numbers some callers need.
namespace zombie {
constexpr int SPAWN_ABOVE = 48;  // zombies drop in this far above the spawner
}
namespace merman {
// The spawner (the original's for its one room): every 64 frames, when the
// player is below y 256, a merman of either kind rises at y 496 within 128
// px of the player across (not outside x 64-704); at most 10.
constexpr int SPAWN_EVERY = 64, SPAWN_BELOW = 256, SPAWN_Y = 496, SPAWN_MIN_X = 0x40, SPAWN_MAX_X = 0x2C0;
constexpr int MAX_ALIVE = 10;
}  // namespace merman

// Prize drop items (the original's ITEMDROP_ ids under 0x80).
namespace prize {
constexpr int SMALL_HEART = 0, BIG_HEART = 1, GOLD_1 = 2, GOLD_10 = 11, HEART_VESSEL = 12, DUMMY = 13;
constexpr int SUBWEAPON_FIRST = 14, SUBWEAPON_LAST = 22, LIFE_VESSEL = 23;
int gold(int item);  // money an item gives (0 if not money)
}  // namespace prize

}  // namespace rq
