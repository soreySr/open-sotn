#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "requiem/bg_blocks.h"
#include "requiem/camera_shake.h"
#include "requiem/break_pieces.h"
#include "requiem/castle_bridge.h"
#include "requiem/opening_run.h"
#include "requiem/castle_door.h"
#include "requiem/content_pack.h"
#include "requiem/intro_wildlife.h"
#include "requiem/marble_sky.h"
#include "requiem/chapel_sky.h"
#include "requiem/lightning_sprites.h"
#include "requiem/pickups.h"
#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/ending.h"
#include "requiem/front_end.h"
#include "requiem/game_over.h"
#include "requiem/menu_graphics.h"
#include "requiem/save.h"
#include "requiem/palette_anims.h"
#include "requiem/stage_colours.h"
#include "requiem/water_effects.h"
#include "requiem/catacombs_scenery.h"
#include "requiem/cavern_scenery.h"
#include "requiem/enemy_book.h"
#include "requiem/save_coffin.h"
#include "requiem/hit_numbers.h"
#include "requiem/hud.h"
#include "requiem/mist_cloud.h"
#include "requiem/after_images.h"
#include "requiem/hero_lights.h"
#include "requiem/library_card.h"
#include "requiem/transform_fx.h"
#include "requiem/red_door.h"
#include "requiem/warp_room.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/twin_boss.h"
#include "requiem/hippogryph.h"
#include "requiem/lair_fight.h"
#include "requiem/richter.h"
#include "requiem/richter_scene.h"
#include "requiem/karasuman.h"
#include "requiem/succubus.h"
#include "requiem/scylla.h"
#include "requiem/lesser_demon.h"
#include "requiem/librarian.h"
#include "requiem/doppelganger.h"
#include "requiem/subweapons.h"
#include "requiem/hand_commands.h"
#include "requiem/hand_items.h"
#include "requiem/familiar.h"
#include "requiem/hand_shots.h"
#include "requiem/shield.h"
#include "requiem/shield_fx.h"
#include "requiem/castle_map.h"
#include "requiem/stage_map.h"
#include "requiem/cutscene.h"
#include "requiem/death_encounter.h"
#include "requiem/clock_meeting.h"
#include "requiem/arena_scene.h"
#include "requiem/chapel_meeting.h"
#include "requiem/hip_meeting.h"
#include "requiem/maria_scene.h"
#include "requiem/input.h"
#include "requiem/menu.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/status.h"
#include "requiem/status_words.h"
#include "requiem/player.h"
#include "requiem/room.h"
#include "requiem/room_edges.h"
#include "requiem/scenery.h"

namespace rq {

constexpr int TICKS_PER_SECOND = 60;

// The whole game, independent of any OS, window or GPU. A platform layer calls
// step() exactly 60 times per second of game time and render() whenever it
// wants a picture. Same inputs in, same state out, on every machine.
// Effects the player sets off. Neither can hit anything yet (no enemies).
//
// Fireball: a simple stand-in; its real speed and size aren't modelled yet.
//
// Sonar (Echo of Bat), following the original: a fan-shaped wave that starts
// 16 px in front of the bat's face and spreads over 128 px (16 segments of
// 8 px, each taller than the last), riding along with the bat rather than
// travelling on its own, with no wall collision. It shimmers as each segment
// bobs on its own phase, fades in by 10/256 per frame to its peak, then fades
// out the same way. Force of Echo raises the peak (longer and brighter) and
// gives it a 40x12 hitbox centred 64 px ahead.
struct Effect {
  enum Kind : uint8_t { Fireball, Sonar, Zzz } kind;
  int x, y;           // px (fireball only; the sonar follows the player)
  int vx;             // px/frame (the sonar's; the fireball keeps fx_x / fx_vx)
  int age = 0;
  // The bat's fireball (the original's EntityBatFireball): 3.5 px a frame,
  // growing from a quarter size to 1.5 wide and full height, its 8 frames
  // (DRA set 9) one a frame, gone when it hits something.
  int32_t fx_x = 0, fx_vx = 0;
  int scale_x = 0x40, scale_y = 0x40, frame = 1;
  int attack = 0, element = 0, stun = 0, invincible = 0;
  Rect box() const { return Rect{x - 4, y - 8, 8, 16}; }
  int strength = 0;   // sonar: 0..peak, in 1/256ths
  int peak = 0;
  bool fading = false;
  bool facing_left = false;
  // A Zzz drifting up from Alucard asleep in a chair (the original's
  // EntityPlayerSleepZ): its 4 pictures (DRA set 17) 8 frames each.
  int32_t fx_y = 0, fx_vy = 0;
};

class Game {
 public:
  Game();

  bool load_room(const std::string& path, std::string& error);
  const std::array<int, 4>& camera_area() const { return cam_bounds_; }  // room px: left, top, right, bottom
  const CameraShake& camera_shake() const { return shake_; }
  void set_room(const Room& room);  // for tests and generated content
  void reset();

  // A set of joined rooms (one stage). Rooms with a map position are linked
  // by where they sit on the castle map: when the player's centre leaves the
  // current room, the room on the far side is entered and the player keeps
  // moving with the same state and speed. With no room there, the player is
  // held at the edge (or, below the room, put back at the spawn point).
  void set_world(std::vector<Room> rooms, int start_index);
  // Loads every *.room file in a folder, sorted by name; returns how many.
  int load_world_dir(const std::string& dir, std::string& error);
  // Loads content packs (docs/CONTENT_PACKS.md): every folder holding a
  // pack.json inside the given folders, in load order. Returns how many rooms
  // the world has (0 on error) and starts in the last pack's "start" room.
  int load_packs(const std::vector<std::string>& dirs, std::string& error);
  // The packs the last load_packs used, in load order.
  const std::vector<std::string>& loaded_packs() const { return loaded_packs_; }
  // Stand-ins only: later loads keep every table, timing and hitbox but no
  // pictures, so everything draws as its stand-in (docs/ASSET_IDS.md). Set
  // before loading. For checking that the engine plays with no art.
  void set_standins(bool on) { standins_ = on; }
  bool standins() const { return standins_; }
  // Sound, music and menu pictures the packs named, for the platform to load.
  const PackMedia& pack_media() const { return pack_media_; }
  void enter_room(int index);  // jump straight to a room's spawn point, in a fresh game
  // The room browser and the restart key: to a room's spawn point with
  // everything the game remembers kept (the map, items, what is open), as a
  // loaded save has it. restart_room: the room he is in.
  void jump_to_room(int index);
  void restart_room();

  // Alucard's animation data from your disc (import_player.cpp). Without
  // it, built-in copies of the movement-relevant timing are used.
  bool load_player_anims(const std::string& path, std::string& error);
  bool has_player_anims() const { return player_anims_ != nullptr; }
  // Hand equipment and weapon data from your disc (import_player.cpp);
  // without it the stand-in sword is swung. Loaded from weapons.txt beside
  // the animation data when there is one.
  bool load_weapons(const std::string& path, std::string& error);
  // The castle map's blueprint and colours (import_menus.cpp); without
  // it Select does nothing, though squares are still marked explored.
  bool load_castle_map(const std::string& path, std::string& error);
  const CastleMap& castle_map() const { return castle_map_; }
  const CastleMapData* castle_map_data() const { return castle_map_data_.get(); }
  const std::vector<uint8_t>& map_picture() const { return map_picture_; }  // as last opened
  const MapSpan& map_span() const { return map_span_; }
  int map_at() const { return map_at_; }
  bool own_map() const;  // the room's stage has a map page of its own
  bool off_map() const;  // the room has no square on any map
  void take_shop_deal(const ShopDeal& d);  // a purchase or sale at the librarian's
  const MapScreen& map_screen() const { return map_screen_; }
  bool has_weapons() const { return weapons_ != nullptr; }
  const WeaponData* weapons() const { return weapons_.get(); }
  // What the player's hands hold (status().equipment has all seven slots).
  Equipment equipment() const { return Equipment{status_.equipment[slot::HAND_1], status_.equipment[slot::HAND_2]}; }
  void equip_right_hand(int item);

  // Alucard's status (level, experience, HP, stats, equipment, inventory),
  // as the original's g_Status; the menu shows and changes it.
  const Status& status() const { return status_; }
  const HudState& health_display() const { return hud_; }
  const RichterFight& richter() const { return ric_; }
  const RichterScene& richter_scene() const { return richter_scene_; }
  const LibraryCard& pillar() const { return card_; }  // the light he is carried off in
  Status& mutable_status() { return status_; }
  // Item data from your disc (import_items.cpp: names, stats, icons,
  // the menu's text, the experience table); built-in basics without it.
  const ItemDb& items() const { return items_; }
  bool load_items(const std::string& path, std::string& error);
  // Indexed animation sets and palettes (import_sprites.cpp,
  // import_items.cpp): every *.isprites and *.palettes in a folder.
  bool load_sprite_sets(const std::string& dir, std::string& error);
  // Lays another pack's animation sets and palettes over the loaded ones.
  bool add_sprite_sets(const std::string& dir, std::string& error);
  // The stage whose animation sets and colours a stage draws with.
  const std::string& sprite_look(const std::string& stage) const {
    const auto it = stage_look_.find(stage);
    return it == stage_look_.end() ? stage : it->second;
  }
  const SpriteBank* sprite_bank() const { return sprites_.get(); }
  // The stage's own tables (import_stage_data.cpp): water areas and
  // the items placed in rooms.
  struct StageData {
    std::vector<std::array<int, 8>> water;  // left, width, aspect, top, bottom, palettes x2, current
    std::vector<int> prize_drops;
    // From the pack's stage entry: the stage's music (0: none named) and
    // the squares that lead to other stages.
    int music = 0;
    std::vector<StageTeleport> teleports;
    bool own_map = false;  // its squares are off the castle's map: a page of its own (stage_map.h)
    bool joins_map = false;  // or drawn on the castle's map, this many squares on
    int map_dx = 0, map_dy = 0;
    std::vector<std::array<int, 5>> einit;  // the entity set-ups (EnemyContext::einit)
    // Breakable types (the parameter's top four bits), from the stage's table.
    struct BreakableType {
      std::vector<std::array<int, 2>> anim;  // [frames, picture]
      int hitbox_h = 8, explosion = 0, set = 3, blend = 0;
      int palette = -1;  // its own palette (-1: the one its set's entity set-up gives)
      int hitbox_y = 0;  // its hitbox's offset down from its place
      // A lamp drawn with it (the Long Library's hanging lamps): animation,
      // set, blend and the picture it shows once the breakable is gone.
      std::vector<std::array<int, 2>> lamp_anim;
      int lamp_set = 0, lamp_blend = 0, lamp_remains = 0;
      int remains = 0;  // the picture left once broken (0: none)
      int drop = -2;    // the stage's prize it gives, once (-1: the one its parameters name; -2: none;
                        // -3: its parameters' item as a candle's, but without needing the Cube of Zoe)
      int sound = -1;   // as it breaks (-1: the plain candle's; 0: none)
      bool sound_placed = false;  // heard from where it is on the screen
      bool smoky = false;         // its explosion is dull smoke
      FallsApart falls = FallsApart::No;  // into pieces (break_pieces.h)...
      int burst = 0;                      // ...with this sound as each meets the floor
      std::string name;           // what it is, for the list of them (breakable_list.h)
    };
    std::vector<BreakableType> breakables;
    PartLayouts part_layouts;  // where the parts of some sets' pictures lie (EnemyContext::layouts)
  };
  void set_stage_data(const std::string& stage, StageData d) { stage_data_[stage] = std::move(d); }
  const StageData* stage_data(const std::string& stage) const {
    const auto it = stage_data_.find(stage);
    return it == stage_data_.end() ? nullptr : &it->second;
  }
  // The prize (index in its stage's prize_drops) a placed item, a breakable or
  // a candle table of that stage gives; -1: none of its own.
  int prize_of(const std::string& stage, const Room::Object& o) const;
  // Whether the room's stage has already given that prize, wherever it lay:
  // the original keeps one flag for each. `broken_out`: out of a breakable.
  bool prize_given(int which, bool broken_out = false) const;

  // The pause menu (START): while it is open the game stands still.
  const PauseMenu& menu() const { return menu_; }
  bool paused() const { return menu_.active() || map_screen_.active(); }
  // The music held where it is: the pause menu (the map only lowers it).
  bool music_held() const { return menu_.active(); }
  // The picture's size. Its width follows the aspect ratio (default 16:9,
  // framebuffer.h); render() always draws this size, the 384-wide menu
  // included (centred, or squeezed if the view is narrower). Changing it
  // mid-game is fine: the camera and spawn windows follow next frame.
  void set_aspect(Aspect a) { set_view_width(view_width_for(a)); }
  void set_view_width(int w);
  // The window's (or the picture area's) shape, width over height, for the
  // options' "fit to screen": the picture is then as wide as that allows
  // (a narrower room in its middle, black at its sides). Platforms tell it
  // whenever it changes.
  void set_screen_shape(double width_over_height);
  // What of the picture's left, top and right a phone hides (hud.h): the
  // health display and the names of what he finds and strikes keep clear of it. Platforms tell it
  // whenever it changes.
  void set_safe_margins(SafeMargins m) {
    margins_ = {std::clamp(m.left, 0, view_w_ / 4), std::clamp(m.top, 0, SCREEN_H / 4), std::clamp(m.right, 0, view_w_ / 4)};
  }
  int view_width() const { return view_w_; }
  int view_height() const { return SCREEN_H; }
  int screen_width() const { return view_w_; }  // older name for view_width()
  // The text box in the top right corner (money and items picked up, and
  // `enemy`: a name the Faerie Scroll gives), with the frames it has left.
  struct Notice { std::string text; int timer = 0; bool enemy = false; };
  const Notice& notice() const { return notice_; }
  const std::string& message_text() const { return message_box_.text; }  // the message box's words, empty when there is none
  int room_index() const { return room_index_; }
  int room_count() const { return int(world_.size()); }
  const Room& world_room(int i) const { return world_[size_t(i)]; }
  // Works out ahead, beside the game, how the rooms' still backgrounds go on
  // in a wide picture (widen.h); without it, each as its room is first shown.
  void prepare_backgrounds() const;
  uint32_t room_changes() const { return room_changes_; }

  void step(const InputFrame& input);
  // Debug/test: hit the player from one side (a normal enemy hit).
  void hit_player(bool from_right) { player_.hit(from_right); }
  void render(Framebuffer& fb) const;

  // Hash of everything that affects future frames; used for determinism and
  // replay checks.
  uint64_t state_hash(std::vector<std::pair<const char*, uint64_t>>* parts = nullptr) const;
  std::string status_line() const;

  uint32_t frame() const { return frame_; }
  const Player& player() const { return player_; }
  Player& mutable_player() { return player_; }  // tests and probes
  const TransformFx& transform_fx() const { return transform_fx_; }
  const HeroLights& hero_lights() const { return hero_lights_; }
  const AfterImages& after_images() const { return after_images_; }
  const HeroEffects& hero_effects() const { return hero_effects_; }
  const StatusWords& status_words() const { return words_; }
  const BreakPieces& break_pieces() const { return pieces_; }
  const std::vector<RedDoor>& red_doors() const { return red_doors_; }
  const DeathEncounter& death_encounter() const { return death_; }
  // The Alchemy Laboratory's meeting (maria_scene.h).
  const MariaScene& maria_scene() const { return maria_; }
  const ClockMeeting& clock_meeting() const { return clock_meeting_; }
  const HipMeeting& hip_meeting() const { return hip_meeting_; }
  const ChapelMeeting& chapel_meeting() const { return chapel_meeting_; }
  // The cutscene script running (cutscene.h), and the flags it shares with the scene.
  const Dialogue& dialogue() const { return dialogue_; }
  // The castle's doors, switches, weights and breakable rocks (castle_mechanisms.h),
  // and what they have opened (kept across rooms; a save will keep it too).
  const Mechanisms& mechanisms() const { return mechanisms_; }
  // The room's twin boss fight (twin_boss.h), when one is on.
  const TwinBossFight& twin_fight() const { return twin_; }
  const DopFight& dop_fight() const { return dop_; }
  // Thrown sub-weapons (subweapons.h) and their table from your disc.
  const Subweapons& subweapons() const { return subs_; }
  const HandShots& hand_shots() const { return hands_; }
  const Familiar* familiar() const { return familiar_.get(); }
  bool familiar_talks() const { return familiar_voice_.active(); }
  // Food lying about and a drink taking effect (hand_items.h).
  const HandItems& hand_items() const { return hand_items_; }
  // The shield held up, or knocked away (shield.h).
  const ShieldState& shield() const { return shield_; }
  const ShieldFx& shield_fx() const { return shield_fx_; }
  uint32_t blocks() const { return blocks_; }  // blows stopped by the shield so far
  const SubweaponTable& subweapon_table() const { return subweapon_table_; }
  void set_subweapon_table(const SubweaponTable& t) { subweapon_table_ = t; }
  // A checking aid: one killing blow to everything that can be beaten.
  void beat_everything();
  Status& status_mut() { return status_; }
  const CastleFlags& castle_flags() const { return castle_flags_; }
  const LibDemonFight& lib_demon() const { return lib_demon_; }
  // Puts the player at a room position, falling, at rest (tests and debugging).
  void place_player(int x, int y) { player_.x = fx_from_int(x); player_.y = fx_from_int(y); player_.vx = player_.vy = 0; player_.state = PlayerState::Fall; }
  void set_castle_flags(const CastleFlags& f) { castle_flags_ = f; }
  uint32_t cutscene_flags() const { return cutscene_flags_; }
  // Death's swirling sky (death_sky_swirl): turning, in place of the room's
  // background layer, until the encounter's fade takes it away.
  bool sky_swirl_active() const { return sky_swirl_; }
  int sky_swirl_angle() const { return sky_angle_; }
  bool lightning_idle() const { return lightning_idle_; }
  // The stages' converted cutscene scripts (<stage>_cutscene.bin beside the sprite sets).
  bool has_cutscenes(const std::string& stage) const { return cutscenes_.count(stage) != 0; }
  const CutsceneData* cutscene(const std::string& stage) const { const auto c = cutscenes_.find(stage); return c == cutscenes_.end() ? nullptr : &c->second; }
  void set_cutscene(const std::string& stage, CutsceneData d) { cutscenes_[stage] = std::move(d); }  // tests
  const std::vector<RoomForeground>& room_foregrounds() const { return room_fgs_; }
  // How the water of this room holds and carries him where he is, as the
  // next frame would: for whoever plays him ahead.
  void soak(Player& p) const;
  // The room's lifts, gears and gates as they are now, to be played ahead
  // beside him; nothing of the game itself moves by it.
  struct Works {
    Mechanisms works;
    CastleFlags flags;
    uint32_t frame = 0, seed = 1;
  };
  Works works() const { return {mechanisms_, castle_flags_, frame_, 1}; }
  static void work(Works& w, Room& room, Player& p, uint16_t pressed);
  // The Clock Tower's wall gears all turned the right way (its secret door
  // opens): no flag of the castle's keeps that, so tests set it here.
  void turn_gears() { mechanisms_.ct_gears = 0xF; }
  bool robbed() const { return robbed_; }
  // An announcement on show: the game stands still until it has gone.
  bool frozen_for_announcement() const { return !announcements_.empty(); }
  // Marking the castle robbed (a save, or a test) also calls off an encounter under way.
  void set_robbed(bool r) {
    robbed_ = r;
    if (r) { death_ = DeathEncounter{}; dialogue_ = Dialogue{}; cutscene_flags_ = 0; sky_swirl_ = false; }
  }
  const Room& room() const { return room_; }
  const std::vector<Effect>& effects() const { return effects_; }

  // Enemies in the current room. A room's own enemies (Room::enemies) appear
  // whenever it is entered or reset; spawn_enemy() adds one by hand.
  const std::vector<Enemy>& enemies() const { return enemies_; }
  void spawn_enemy(EnemyKind kind, int feet_x, int feet_y) { enemies_.push_back(make_enemy(kind, feet_x, feet_y)); }
  void spawn_drop(int item, int x, int y) { enemies_.push_back(make_drop(item, x, y, true, false)); }
  void add_entity(const Enemy& e) { enemies_.push_back(e); }
  // Enemy definitions by name (the test enemies built in, the rest from packs'
  // "enemy_defs"). Rooms and spawners name these.
  const EnemyDefs& enemy_defs() const { return enemy_defs_; }
  void set_enemy_defs(EnemyDefs d) { enemy_defs_ = std::move(d); }
  void clear_enemies() { enemies_.clear(); }
  uint32_t hits_landed() const { return hits_landed_; }

  // Health (combat.h): the player's stats, and death. At 0 HP Alucard
  // falls and dissolves (player_death.cpp), the screen fades out for
  // DEATH_FADE frames, and the room restarts with full HP.
  // The HUD's numbers (from status()).
  PlayerStats stats() const {
    return PlayerStats{status_.hp, status_.hp_max, status_.mp, status_.mp_max, status_.hearts, status_.hearts_max,
                       status_.gold};
  }
  void set_stats(const PlayerStats& s) {
    status_.hp = s.hp; status_.hp_max = s.max_hp; status_.mp = s.mp; status_.mp_max = s.max_mp;
    status_.hearts = s.hearts; status_.hearts_max = s.max_hearts; status_.gold = s.gold;
  }
  bool dying() const { return dying_ > 0; }
  // The numbers of blows and cures (hit_numbers.h).
  const HitNumbers& hit_numbers() const { return hit_numbers_; }
  // Hearts, money and equipment lying about (candles' and enemies' drops,
  // and the items rooms place): the drop entities among enemies().
  int drops() const { int n = 0; for (const Enemy& e : enemies_) n += e.is_drop(); return n; }

  // Sound effects started since the last call, by the game's own effect IDs
  // (sound.h plays them). Output only: not part of the simulated state.
  std::vector<int> take_sound_events() {
    std::vector<int> e;
    e.swap(sound_events_);
    for (int& id : e) id &= 0xFFFF;
    return e;
  }
  // The same with each effect's volume and pan, as the original's
  // PlaySfxVolPan: effect id in the low 16 bits, then the volume (1-127;
  // 0 the effect's own), then the pan + 9 (1-17 for -8 left .. 8 right; 0 centre).
  std::vector<int> take_sound_events_with_levels() { std::vector<int> e; e.swap(sound_events_); return e; }
  // The music that should be playing (the decomp's MU_ IDs; 0: none).
  // The Castle Entrance plays "Dracula's Castle", except that on the first
  // visit the hallway with the special lightning (bg_lightning with
  // parameter 1) plays the quiet intro wind until the player gets past
  // x 0x300 there, as the original's lightning object does.
  int music_id() const;
  // The stage whose own sound bank its effects play from: the room's, or the
  // one a pack's stage draws like ("sprites_like": it borrows its enemies).
  const std::string& sound_stage() const {
    const auto it = stage_look_.find(room_.stage);
    return it == stage_look_.end() ? room_.stage : it->second;
  }
  // The tune kept as notes that plays beside it (Mixer::play_sequence); 0 none.
  int tune_id() const;
  // How loud the music stream plays, 0-128 (a scene fading the music out).
  int music_volume() const;
  static constexpr int kSceneFadeFrames = 64;  // TODO(verify): the length of the original's fade
  enum Music : int { MU_LIBRARIAN = 0x202, MU_CONFESSIONAL_BELLS = 0x204, MU_DRACULAS_CASTLE = 0x30F, SE_INTRO_WIND = 0x32A, SE_INTRO_WIND_QUIET = 0x32C };
  // The effects the engine plays, by the decomp's names (sfx_ids.h).
  enum Sfx : int {
    SFX_WEAPON_SWISH = sfx::WEAPON_SWISH_A, SFX_EXPLODE_SMALL = sfx::EXPLODE_SMALL,
    SFX_BAT_DEATH = sfx::BAT_SCREECH_SWISH, SFX_SKELETON_DEATH = sfx::SKELETON_DEATH_C,
    SFX_MERMAN_DEATH = sfx::MERMAN_DEATH, SFX_CANDLE_HIT = sfx::CANDLE_HIT, SFX_DOOR_SLAM = sfx::START_SLAM_B,
    SFX_LAND_SOFT = sfx::STOMP_SOFT_A, SFX_THUNDER = sfx::THUNDER_B, SFX_HEART_PICKUP = sfx::HEART_PICKUP,
    SFX_GOLD_PICKUP = sfx::GOLD_PICKUP, SFX_SHUTTING_WINDOW = sfx::SHUTTING_WINDOW,
    SFX_BRANCH_SNAP = sfx::TREE_BRANCH_SNAP, SFX_GATE_RISE = sfx::CASTLE_GATE_RISE,
    SFX_ITEM_PICKUP = sfx::ITEM_PICKUP, SFX_LEVEL_UP = sfx::LEVEL_UP,
    SFX_METAL_CLANG = sfx::METAL_CLANG_E, SFX_WEAPON_HIT = sfx::WEAPON_HIT_A, SFX_WEAPON_STAB = sfx::WEAPON_STAB_B,
    SFX_UI_CONFIRM = sfx::UI_CONFIRM, SFX_WATER_SPLASH = sfx::WATER_SPLASH_JUMP,
    SFX_WATER_WADE = sfx::WATER_SPLASH_MOVE, SFX_SCRAPE = sfx::RAPID_SCRAPE_3X, SFX_TRANSFORM = sfx::TRANSFORM,
    SFX_TRANSFORM_LOW = sfx::TRANSFORM_LOW, SFX_BAT_SCREECH = sfx::BAT_SCREECH, SFX_WOLF_BARK = sfx::ALU_WOLF_BARK,
    // Alucard's pain voices (g_SfxPainGrunts): a big hit's yell ... grunts.
    VO_PAIN_A = sfx::VO_ALU_PAIN_A, VO_PAIN_B = sfx::VO_ALU_PAIN_B, VO_PAIN_C = sfx::VO_ALU_PAIN_C,
    VO_PAIN_D = sfx::VO_ALU_PAIN_D, VO_PAIN_E = sfx::VO_ALU_PAIN_E, VO_SILENCE = sfx::VO_ALU_SILENCE,
    VO_PAIN_YELL = sfx::VO_ALU_YELL, VO_DEATH = sfx::VO_ALU_DEATH, VO_ATTACK_A = sfx::VO_ALU_ATTACK_A,
    VO_ATTACK_B = sfx::VO_ALU_ATTACK_B,
  };

  // Background lightning in outdoor rooms (Room::lightning), following the
  // original: a flicker of lit, dark, lit, dark, lit, dark (4, 2, 2, 2, 2, 2
  // frames), then a random wait of 64-191 frames before the next. The first
  // flash comes as the room is entered.
  // Candles and other scenery the room places (see scenery.h).
  const std::vector<Prop>& props() const { return props_; }
  const StageNameBanner& stage_name() const { return stage_name_; }
  // Which of the room's objects are alive right now. Following the original,
  // an object appears when it comes within 64 px of the screen's left or top
  // edge, or within 320 px right of the camera / 288 px below it, as the
  // view scrolls; objects sharing a slot replace or wait for each other
  // (Room::Object). Candles vanish again once they leave that window, and
  // come back when scrolled to again.
  bool object_alive(int i) const { return i >= 0 && size_t(i) < object_slot_.size() && object_slot_[size_t(i)] >= 0; }
  const std::vector<int>& object_slots() const { return object_slot_; }
  // "room:name" of every object met so far that nothing here brings to life
  // (for the checks: play_check, docs/HANDOFF.md).
  const std::set<std::string>& unknown_objects() const { return unknown_objects_; }
  void set_candle_sprites(std::unique_ptr<ObjectSprites> s) { candle_sprites_ = std::move(s); }
  // Background blocks and the objects that place them (see bg_blocks.h).
  const BgBlocks& bg_blocks() const { return bg_blocks_; }
  // The approach's drawbridge, while its room object is alive (castle_bridge.h).
  const CastleBridge& castle_bridge() const { return bridge_; }
  // The scripted opening run, while its room object is alive (opening_run.h).
  const OpeningRun& opening_run() const { return run_; }
  const DoorPush& door_push() const { return door_; }
  const CastleDoor& castle_door() const { return castle_door_; }
  const IntroWildlife& wildlife() const { return wildlife_; }
  const LightningSprites& sky_flashes() const { return sky_flashes_; }
  bool opening_finished() const { return opening_done_; }
  // The stage's own animation set, which the blocks draw from (see scenery.h).
  void set_stage_sprites(std::unique_ptr<StageSprites> s) { stage_sprites_ = std::move(s); }
  bool has_stage_sprites() const { return stage_sprites() != nullptr; }
  bool lightning_lit() const { return lightning_.lit; }
  uint32_t lightning_flashes() const { return lightning_.flashes; }

  // The original's CASTLE_TURNED_ON (the castle's music has started; the
  // zombies' spawners wait for it).
  bool castle_turned_on() const { return castle_music_; }
  void set_castle_turned_on(bool on) { castle_music_ = on; }
  int hall_shade() const { return hall_shade_; }  // the first hallway's palette state; -1 lit

  const Relics& relics() const { return relics_; }
  // The sub-weapon in reserve, within reach: 0 for none, or without the Twin Emblem switched on.
  int reserve() const { return relics_.twin_emblem ? status_.second_subweapon : 0; }
  Relics& mutable_relics() { return relics_; }
  const MistCloud& mist_cloud() const { return mist_; }
  void set_relics(const Relics& r) { relics_ = r; }

  // The front end (front_end.h): the title screen, the file menu and the
  // options, before a game starts. The app opens it; tests and the headless
  // runner start straight in the game. `saves_dir` holds the save files and
  // settings (save.h); `seed` picks the new files' icons.
  void open_front_end(const std::string& saves_dir, uint32_t seed = 1);
  // Plays the maker's logo before the title, if your disc gave it. The app asks
  // for it as it starts; an ending does when its credits are over.
  void show_logo();
  bool front_end_active() const { return front_ != nullptr; }
  const FrontEnd* front_end() const { return front_.get(); }
  // The game over screen, while it is on (game_over.h).
  const GameOver* game_over() const { return over_.get(); }
  // The endings after Richter's death (ending.h). When one is over the title
  // screen opens (in a test run, with none to open, the room starts over).
  // Freed is only its film; the throne room follows.
  void start_ending(Ending::Kind kind);
  const Ending* ending() const { return ending_.get(); }
  // Whether the picture is one of the original's wider modes, squeezed on a
  // television to the shape of the game's own (the front end, the credits).
  bool squeezed() const { return front_ || (ending_ && ending_->canvas_width() != ORIGINAL_SCREEN_W); }
  // (Or the logo before it, which a tap ends as it starts the title.)
  bool on_title_screen() const {
    return front_ && (front_->screen() == FrontEnd::Screen::Title || front_->screen() == FrontEnd::Screen::Logo);
  }
  // Touch only, no controller: the title asks for a tap (front_end.h).
  void set_tap_to_start(bool on) { tap_to_start_ = on; if (front_) front_->set_tap_to_start(on); }
  // The front end's pictures from your disc (import_menus.cpp); without
  // them it draws plain stand-ins.
  bool load_menu_graphics(const std::string& path, std::string& error);
  // A key typed on a keyboard (the name entry): see FrontEnd::type_char.
  void type_text(char c);
  const FrontSettings& front_settings() const { return front_settings_; }
  int sound_volume() const { return 128 * front_settings_.sound / 10; }  // 0-128
  // Saves (save.h): the file this game belongs to (-1: none, e.g. tests),
  // the game as a save, and writing it to its file (save rooms will call
  // this). Loading one puts the game back as it was saved.
  int save_slot() const { return save_slot_; }
  int save_mark() const { return save_mark_; }  // SaveData::Mark bits
  SaveData make_save() const;
  void apply_save(const SaveData& s);
  bool save_game(std::string& error);
  SaveStore& saves() { return saves_; }
  // The save rooms' coffin (save_coffin.h); its shapes and texture from your
  // disc (import_extras.cpp), a plain stand-in without them.
  bool load_save_coffin(const std::string& path, std::string& error);
  const SaveCoffin& save_coffin() const { return coffin_; }
  // The shared palette effects (palette_anims.h) from your disc; the
  // ones the original runs all game start at once.
  bool load_palette_effects(const std::string& path, std::string& error);
  const PaletteEffects& palette_effects() const { return palette_fx_; }
  // The colours that move by themselves in the stage he is in.
  const StageColours& stage_colours() const { return stage_colours_; }
  const EnemyBook& enemy_book() const { return enemy_book_; }

  // Draw the room from its collision codes even when it has artwork.
  bool show_collision() const { return show_collision_; }
  void set_show_collision(bool on) { show_collision_ = on; }

  // The debug info over the game: hit boxes, Alucard's figures, and what the
  // front end reports of its frames (frame_times.h). The pause menu's
  // "Debug Info" setting itself, so a key and the menu always agree.
  bool debug_overlay() const { return menu_.settings.debug_info; }
  void set_debug_overlay(bool on) { menu_.settings.debug_info = on; }
  void set_frame_report(std::vector<std::string> lines) { frame_report_ = std::move(lines); }

 private:
  void step_front_end(uint16_t held);
  void step_ending(uint16_t held);
  bool write_save_here(std::string& error);
  void draw_save_box(Framebuffer& fb) const;
  std::unique_ptr<SaveCoffinData> coffin_data_;
  std::map<int, PaletteProgram> palette_programs_;
  PaletteEffects palette_fx_;
  std::map<std::string, StageColourSet> stage_colour_sets_;
  StageColours stage_colours_;
  EnemyBook enemy_book_;  // the librarian's enemy list (enemy_book.h)
  SaveCoffin coffin_;
  mutable SaveCoffin::Picture coffin_pic_;
  SaveCoffin::Frame coffin_frame_;
  std::unique_ptr<FrontEnd> front_;
  std::unique_ptr<Ending> ending_;  // while one plays
  CreditsText credits_;
  std::string films_[3];  // the films in the pack (movie.h): after Richter's death, once he is freed, the logo; "" none
  void enter_throne_room(bool from_black);
  MenuGraphics menu_gfx_;
  SaveStore saves_;
  FrontSettings front_settings_;
  int save_slot_ = -1, save_icon_ = 0, save_mark_ = 0;
  std::string save_name_;
  int start_room_ = 0;  // where a new game starts (the packs' start room)
  void update_camera(bool snap = false);
  void spawn_room_enemies();
  void start_room_scenery();
  void spawn_objects(bool entering);
  void step_room(uint16_t pressed);  // the parts of step(): what the room does,
  void step_rest(bool is_bat, bool sitting);  // and the frame's end
  // What a room just entered looks like once its objects have had their
  // first frame, drawn until they have it (game_first_look.cpp).
  struct FirstLook;
  struct FirstLookParts;
  std::shared_ptr<FirstLook> first_look_;
  struct FirstLookShown {
    explicit FirstLookShown(const Game& game);
    ~FirstLookShown();
    FirstLookShown(const FirstLookShown&) = delete;
    Game& g;
    void trade();
  };
  void take_first_look(int frames_ahead);  // how many frames from now that first frame comes
  void leave_first_look();                 // a frame of play begins
  bool looking_ahead_ = false;             // while it is being made: no blows, no experience
  void spawn_object(int i);
  void despawn_object(int i);
  void update_lightning();
  uint32_t next_random();
  void resolve_combat();
  void check_room_exit();
  bool climb_out_of_corridor();
  int find_room_at(int wx, int wy) const;  // world px; -1 if none
  void place_ape(int x, int y, int params, int object);  // a Skeleton Ape at the caverns' wooden bridge
  bool walled_off(int next, int wx, int wy) const;  // a whole cracked wall fills the way in
  int inner_exit(int px, int py) const;  // a room_exit object he is stepping through: its edge, else 0
  int inner_right(int px, int py) const; // and on the right: the room's width, or a tower exit's x
  static bool tower_exit_right(int params);

  Room room_;
  std::vector<Room> world_;
  int room_index_ = -1;
  uint32_t room_changes_ = 0;
  Player player_;
  Relics relics_;
  std::vector<Effect> effects_;
  std::vector<Enemy> enemies_;
  std::vector<Prop> props_;
  std::vector<int> slot_owner_;    // by slot: the object living there, or -1
  std::vector<int> object_slot_;   // by object: its slot while alive, or -1
  std::set<std::string> unknown_objects_;
  std::vector<uint8_t> in_view_;   // by object: inside the spawn window last frame
  std::unique_ptr<ObjectSprites> candle_sprites_;
  std::map<int, ObjectSprites> shared_sets_;   // DRA animation sets 6 and 12 (room foregrounds)
  std::vector<RoomForeground> room_fgs_;      // the room's foreground pieces
  BgBlocks bg_blocks_;
  CastleBridge bridge_;
  OpeningRun run_;
  DoorPush door_;
  std::vector<RedDoor> red_doors_;  // the red doors between areas (red_door.h)
  DeathEncounter death_;  // Death taking the gear (death_encounter.h)
  MariaScene maria_;      // the laboratory's meeting (maria_scene.h)
  HipMeeting hip_meeting_;      // Maria after the Hippogryph (hip_meeting.h)
  ChapelMeeting chapel_meeting_;  // Maria in the Silver Ring's room (chapel_meeting.h)
  void update_chapel_meeting();
  ArenaScene arena_scene_;      // Richter before the arena's fight, and after (arena_scene.h)
  bool arena_talk_heard_ = false;  // he has sent his servants already (forgotten with the game)
  ClockMeeting clock_meeting_;  // the first meeting, in the clock room (clock_meeting.h)
  void update_maria_scene();
  Dialogue dialogue_;     // a cutscene script running (cutscene.h)
  uint32_t cutscene_flags_ = 0;  // the original's g_CutsceneFlags
  std::map<std::string, CutsceneData> cutscenes_;  // by stage
  SpriteGlyphs glyphs_;   // the dialogue's letters (pointers into sprites_)
  Mechanisms mechanisms_;     // the room's doors, switches and the like
  TwinBossFight twin_;        // the room's twin boss fight (twin_boss.h)
  LibDemonFight lib_demon_;   // the Long Library's Lesser Demon fight (lesser_demon.h)
  void update_lib_demon_fight();
  KarasumanFight kara_;       // the Clock Tower's Karasuman fight (karasuman.h)
  void update_kara_fight();
  HippogryphFight hip_;       // the Hippogryph's fight in the chapel's gallery (hippogryph.h)
  bool hip_prize_out_ = false;  // its Life Max Up is lying there
  void update_hip_fight();
  LairFight lair_;            // Cerberus's or Granfaloon's fight (lair_fight.h)
  bool place_lair(const Room::Object& o, int i);  // one of its room's objects; false: not one
  bool place_arena(const Room::Object& o, int i);
  void update_arena();
  bool place_olrox(const Room::Object& o, int i);
  void update_lair();
  // Richter's fight (richter.h), and the talks round it and in the throne
  // room (richter_scene.h).
  RichterFight ric_;
  RichterScene richter_scene_;
  int richter_talks_ = 0;     // the talks started this visit, a bit each
  bool scene_safe_ = false;   // a scene keeps everything from hurting him
  void start_richter_fight(const Room::Object& o, int i);
  bool start_scene_talk(int script);
  void update_richter();
  void finish_richter_scene();
  void check_throne_trigger();
  void check_way_up();
  void finish_game();
  // The Succubus's nightmare (succubus.h): the fight and the talks' staging,
  // while he is in her stage; waking_: on his way back to the save room.
  DreamFight dream_;
  DreamScene dream_scene_;
  bool waking_ = false;
  bool in_dream() const { return room_.stage == dream::STAGE; }
  int room_named(const std::string& id) const;  // its place in the world, -1: not there
  void enter_dream_stage();
  void start_bedroom_coffin();
  void place_succubus(const Room::Object& o);
  void start_dream_talk(int script);
  void update_dream();
  void step_dream_hold();
  void step_curse();
  void leave_through_black(const char* room, int x, int y);
  ScyllaFight scylla_;        // Scylla's rooms (scylla.h), while he is in them
  bool scylla_stage() const { return room_.stage == "bo3"; }
  bool place_scylla(const Room::Object& o, int index);
  void update_scylla();
  void break_spikes();
  void uncover(const Mechanisms::Find& found);
  LibrarianScene librarian_;  // the Master Librarian and his shop (librarian.h)
  void update_librarian();
  uint16_t raw_held_ = 0;                   // the pad as held this frame (the shop's menu reads it)
  std::array<int, 16> shop_held_for_{};    // frames each button has been held (the shop's repeats)
public:
  const LibrarianScene& librarian() const { return librarian_; }
private:
  DopFight dop_;              // the Doppelganger's room (doppelganger.h)
  int threw_timer_ = 0;       // frames since a sub-weapon left Alucard's hand, counting down from 4
  void start_dop_fight(int object);
  void update_dop_fight();
  void start_twin_fight();
  bool* stage_name_flag();  // the current stage's name banner flag
  int stage_name_state();   // whether it has been shown (1), not yet (0), or the stage has no banner (-1)
  void mark_stage_name_shown();
  void take_saved_state(const SaveData& s);
  const SaveData* loading_ = nullptr;  // the save being loaded, while its room is entered
  void set_clock_inputs();
  void chamber_scene_done();
  void update_chamber_scene();  // Maria's chamber in the Center (center_chamber.cpp)
  void start_ferry_talk(int boat);  // castle_mechanisms.h: the clock room
  void start_twin_meeting(int object);  // the first meeting (np3), from the ground boss's object
  SubweaponTable subweapon_table_;
  Subweapons subs_;           // thrown sub-weapons, the stopwatch's time stop
  // Attacks and spells (game_hands.cpp).
  HandShots hands_;           // everything else that leaves his hands
  HandCommands commands_;     // the directions put in for moves and spells
  struct Launch {             // what this frame's press sets off once he obeys
    enum Kind : uint8_t { None, Sub, Item, Fumble } kind = None;
    int what = 0, hand = 0;
    bool pair = false;
  } launch_;
  int last_attack_ = 0;       // the last item or move used
  int cast_timer_ = 0;        // a spell was just cast (bosses see it), counting down from 4
  int flash_ = 0;             // frames left of a spell's flash over the screen
  FxColour flash_colour_;
  uint32_t enemy_serials_ = 0;
  int heart_cost(int sub) const;
  HitStats sub_stats(int sub);
  HitStats spell_stats(int spell);
  HitStats item_stats(int item, int hand);
  HandContext hand_context(uint16_t held, uint16_t pressed);
  void settle_hands(HandContext& c);
  bool both_hands(int item) const;
  bool within_limit(int item, int hand) const;
  int pair_attack(int& hand) const;
  void spend_hand_item(int hand);
  int choose_attack(int hand);
  bool cast_spell(uint16_t pressed);
  bool decide_attack(uint16_t held, uint16_t pressed);
  void swap_subweapons();
  void launch_attack(uint16_t held, uint16_t pressed);
  void update_hands(uint16_t held, uint16_t pressed);
  void hands_hit();
  void bless(int which, HandContext& c);
  // The Alucard Shield's power: whether the guard strikes in earnest, what a
  // touch gives him, and its cost.
  bool shield_strikes() const;
  void shield_struck();
  void step_shield_power();
  // What the other shields answer a stopped blow with (game_shields.cpp).
  void shield_keeps_him_safe();
  void step_shield_gifts();
  void draw_shield_fx(FxList& out) const;
  // The familiar that is out (game_familiar.cpp).
  std::unique_ptr<Familiar> familiar_;
  int familiar_kind_ = Familiar::NONE;   // whose it is, and in which room it was placed
  uint32_t familiar_room_ = 0;
  FamiliarVoice familiar_voice_;
  FamiliarSong familiar_song_;
  bool familiar_holds_ = false;          // it keeps everything else still
  bool familiar_busy_ = false;           // it is speaking to him: no pausing
  PlayerState state_seen_ = PlayerState::Stand;  // his state in the frame before
  int sub_seen_ = 0;
  uint16_t hurt_by_ = 0;                 // the element of the last blow, until it has seen it
  FamiliarContext familiar_context();
  void call_familiar(Familiar::Arrival how);
  void settle_familiar();
  void update_familiar();
  void familiar_hits();
  bool led_by_scene() const;
  bool castle_flag(int n) const;
  void shoot_fireball(fx x, int y);
  HandItems hand_items_;      // food tossed, a drink taking effect
  bool start_drink(int item);  // false: another is still at work
  void finish_drink(int item);
  void eat_and_drink();
  // Health back, in green, with its light and (`loud`) its sound.
  void heal(int amount, bool loud);
  void heal_shown(int amount);
  void untouchable(int frames);  // and no blinking shows it
  int healing_mail_ = 0;         // frames walked in it
  void step_equipment();
  void update_cloak_colours();
  // The rim round his picture: unseen, but dark to red and back while Dark
  // Metamorphosis is on.
  void update_red_rim();
  int rim_shown_ = -1;            // whether it is red now (-1: not set yet)
  std::vector<int> cloak_shown_;  // the cloak, lining and colours his palette was last given
  static constexpr int kRedColours = 0x166;  // the palette of a blow that didn't move him
  int struck_colours_ = kRedColours;         // the palette he is in while red_tint_ lasts
  int red_tint_ = 0;             // frames of it left
  LibraryCard card_;             // carrying him off to the library
  bool use_library_card();
  void step_library_card();
  void gas_hits();
  void step_armor();             // the Axe Lord armor put on or taken off
  void armor_hits();
  void draw_armor(FxList& out) const;
  bool armor_aloud_ = false;     // put on in the menu, not come in wearing it
  HitStats armor_axe_;           // what the present stroke does
  HitStats gas_;                 // what his mist does, with the Gas Cloud
  bool gas_ready_ = false;
  ShieldState shield_;
  ShieldFx shield_fx_;           // its lightning and fire (drawing only)
  // A cutscene that stops the music: from then until the scene gives the
  // castle's music back, only its spoken lines and effects are heard. The
  // song playing as it stopped fades out over kSceneFadeFrames.
  bool scene_quiet() const;
  // The rooms with no music at any time while he is there: the loading rooms
  // (the corridors between areas) and the warp rooms. The song fades out with
  // the picture as he leaves for one, so it is gone before the room is there;
  // coming out starts the area's own. (The original fades it over 16 frames
  // once inside, SET_UNK_80; the owner wants none heard, Dec 29.)
  static bool quiet_room(const Room& r) { return r.loading_room || r.stage == "wrp"; }
  // How much of the music is left on the way out to one, 0-128.
  int music_leaving() const;
  bool was_scene_quiet_ = false;
  int last_music_ = 0, fading_music_ = 0, music_fade_ = 0;
  uint32_t blocks_ = 0;
  bool shield_picture(struct WeaponPicture& out) const;
  int using_hand_ = -1;       // the hand whose item this frame's press uses (-1: none)
  uint32_t shot_ids_ = 0;
  CastleFlags castle_flags_;  // what they have opened
  std::string flags_stage_;   // the stage the trapdoor flag belongs to
  bool sky_swirl_ = false;  // EntityDeathSkySwirl alive (it hides background layer 0)
  int sky_angle_ = 0;       // its turn, 4096 a revolution
  // A bg_lightning with parameter 0x100 (Death's room) only holds the sky's
  // colour; the encounter's end starts a fresh one that flashes.
  bool lightning_idle_ = false;
  bool start_tap_ = false;  // Start pressed this frame (skips a cutscene); input, not state
  bool robbed_ = false;   // the original's IVE_BEEN_ROBBED: the encounter is over for good
  CastleDoor castle_door_;
  IntroWildlife wildlife_;
  MarbleSky marble_sky_;
  ChapelSky chapel_sky_;  // the Royal Chapel's and the Hippogryph's sky (display only)
  struct GhostSpawner { int object = -1, params = 0, timer = 1; };
  struct MedusaSpawner { int object = -1, params = 0, timer = 0; };
  std::vector<MedusaSpawner> medusa_spawners_;  // the Outer Wall's Medusa Head spawners (update_medusa_spawners)
  std::vector<GhostSpawner> guard_spawners_;  // the Royal Chapel's Winged Guard spawners (update_guard_spawners)
  std::vector<GhostSpawner> ghost_spawners_;  // Marble Gallery's ghost spawners (update_ghost_spawners)  // Marble Gallery room 8's view outside (marble_sky.h)
  LightningSprites sky_flashes_;
  bool opening_done_ = false;  // kept across room changes like the original's castle flag; reset() clears it
  bool snap_camera_ = false;
  void link_to_room(int index);
  std::unique_ptr<StageSprites> stage_sprites_;  // set by tests; the fallback
  // Each stage's own scenery set (<stage>_ovl1*.sprites), by stage.
  std::map<std::string, std::unique_ptr<StageSprites>> stage_sprite_sets_;
  // The current room's stage's set (NP3 uses the Castle Entrance's).
  const StageSprites* stage_sprites() const {
    for (const std::string& s : {room_.stage, std::string(room_.stage == "np3" ? "no3" : "")}) {
      const auto it = stage_sprite_sets_.find(s);
      if (!s.empty() && it != stage_sprite_sets_.end()) return it->second.get();
    }
    return stage_sprites_.get();
  }
  uint32_t hits_landed_ = 0;
  Status status_;
  ItemDb items_ = builtin_item_db();
  std::unique_ptr<SpriteBank> sprites_;
  std::map<std::string, StageData> stage_data_;
  std::vector<std::string> more_sprite_dirs_;          // later packs' sprite_sets
  std::map<std::string, std::string> stage_look_;      // stage -> stage it draws like
  StageNameBanner stage_name_;  // the area name banner (scenery.h)
  CameraShake shake_;  // only the picture moves, not the game: not hashed
  void draw_stage_name(Framebuffer& fb) const;
  PauseMenu menu_;
  Notice notice_;
  // The relic orb (the original's EntityRelicOrb): floating, its sparkles,
  // and once taken the "Obtained" box: two bars that open out from the
  // middle of the screen, then the line of text, about 115 frames in all.
  struct RelicSparkle { int x = 0, y = 0, life = 0; };
  std::vector<RelicSparkle> relic_sparkles_;
  struct RelicMessage { std::string text; int step = 0, timer = 0; };
  RelicMessage relic_msg_;
  // A message box (the original's E_MESSAGE_BOX): a dark box w+8 by h+8
  // about (x, y) on the original's screen, a blue and a green edge sweeping
  // across it over 8 frames, then its text for `frames` frames. `passage`:
  // the news of the Castle Entrance's open trapdoor (Game::tell_of_passage).
  struct MessageBox { std::string text; int w = 0, h = 0, x = 0, y = 0, frames = 0, step = 0, timer = 0; bool passage = false; };
  MessageBox message_box_;
  void open_message_box(int which);
  void tell_of_passage();
  void update_message_box();
  void draw_message_box(Framebuffer& fb) const;
  void update_relic_orbs();
  void draw_relic_message(Framebuffer& fb) const;
  // The status display and the "Level up" style announcements, from your
  // disc's pictures when the disc has been imported (hud.txt beside
  // the sprite sets); plain shapes otherwise. Drawing only: not hashed.
  HudLayout hud_layout_;
  HudState hud_;
  SafeMargins margins_;  // (of the screen, no part of the game's state)
  std::vector<Announcement> announcements_;
  MistCloud mist_;  // the mist form's cloud (drawing only)
  HeroLights hero_lights_;    // coloured light on him (drawing only)
  AfterImages after_images_;  // the fading copies behind him (drawing only)
  HeroEffects hero_effects_;  // dust, blood, flames... that fly off him (drawing only)
  StatusWords words_;         // GUARD, POISON... by him (drawing only)
  BreakPieces pieces_;        // of broken candelabra and braziers (drawing only)
  void step_words();
  void step_lights();
  int magic_ring_ = -1;       // his MP is not full: a ring of light and a chime are due when it is (-1: not known yet)
  bool time_held_ = false;    // the stopwatch held time last frame
  void watch_magic();
  void heart_rises();         // a heart given to him, not picked up
  void give_hearts(int n);
  TransformFx transform_fx_;  // the ripple and flash between forms (drawing only)
  uint16_t raw_prev_ = 0;               // the pad as it was last frame (menu presses)
  uint16_t pressed_now_ = 0;            // buttons pressed this frame (input, not state)
  std::array<int, 16> held_for_{};      // frames each button has been held (menu repeat)
  // Rooms' placed items and relics taken this game (room id + object), and
  // objects beaten in the current room (the original's
  // PreventEntityFromRespawning, until the room is left).
  std::set<std::string> taken_;
  std::vector<uint8_t> beaten_;
  int ferry_talk_ = -1;        // the Ferryman's talk playing (the boat's parameter), -1 none
  int water_index_ = -1;      // the room's first water area (alu_water_effect), -1 none
  int water_count_ = 0;       // and how many it has
  WaterEffects water_fx_;     // what he throws up in it
  WarpRoom warp_;             // the warp rooms' dais
  void update_warp_room(uint16_t pressed);
  CatacombsScenery crypt_;    // the Catacombs' lava, cavern and dark spike room
  CavernScenery cavern_;      // the Underground Caverns' falls and pools
  int roar_ = 0;              // the great fall's sound as last set (volume << 8 | pan + 8), 0 off
  void update_roar();
  // The Outer Wall's rain and lift, and the moving colours (game_scenery.cpp).
  bool rain_heard_ = false;
  int hum_ = 0;                     // the lift's hum as last set (as roar_), 0 off
  bool lift_seen_running_ = false;  // its lever has come near, and been thrown
  bool room_colours_on_ = false;    // the room's objects have started theirs
  std::string colours_stage_;
  void enter_room_colours();
  void scenery_comes_near(const Room::Object& o);
  void stop_rain();
  void stop_hum();
  void update_scenery_sounds();
  const PaletteTable& stage_palettes() const;
  int water_pain_ = 0;        // deep water: frames before the next pain voice
  bool water_hurts_ = false;  // its sounds play: they stop as he leaves it (sound only)
  bool bat_screech_ = false;
  int pending_damage_ = -1;   // damage of an enemy's hit about to land; -1: none queued
  int pending_element_ = 0;
  int dying_ = 0;            // frames until coming back, at most; 0: alive
  int flung_damage_ = 0;     // what the blow took that flung him (Player::crash_hurts)
  void strike_down(Player::DeathBy by, bool from_right);
  std::unique_ptr<GameOver> over_;
  void start_game_over();
  void step_game_over(uint16_t held);
  void crash_hurts_him();
  HitNumbers hit_numbers_;
  void number_by_him(int amount, bool cure = false);
  HitNumbers::Spot display_corner() const;  // the health display's, in the picture
  std::vector<int> sound_events_;
  bool castle_music_ = false;  // the original's CASTLE_TURNED_ON
  bool quiet_wind_ = false;    // the first hallway has turned the wind down
  // The first hallway's lights (bg_lightning, parameter 1): its palettes
  // are dark until CASTLE_TURNED_ON, then fade up over 15 steps of 8
  // frames. hall_fade_: frames into the fade (0: not fading). hall_shade_:
  // the ShadeTiles state to draw (-1: lit, the ordinary pictures).
  int hall_fade_ = 0;
  int hall_shade_ = -1;
  void play_sfx(int id) { if (sound_events_.size() < 64) sound_events_.push_back(id); }
  void play_sfx(int id, int volume, int pan) {
    if (sound_events_.size() < 64) sound_events_.push_back(id | std::clamp(volume, 1, 127) << 16 | (pan + 9) << 24);
  }
  // PlaySfxPositional: louder and centred the nearer the middle of the screen.
  void play_sfx_at(int id, int screen_x, int screen_y) {
    int vol = 0, pan = 0;
    if (positional_level(screen_x, screen_y, vol, pan)) play_sfx(id, vol, pan);
  }
  void break_prop(Prop& p);
  // The original's HitDetection for one entity hit by one of the player's
  // attacks (attacker: 0 the weapon, 1 shots, 2 the body).
  // `by`: the box that struck it (empty: it is struck wherever it is).
  // 1: struck, 2: bounced off, 0: nothing.
  int hit_enemy(Enemy& e, int attacker, int attack, int element, int crit, int stun, int invincible,
                 int hit_effect, bool from_right, const Rect& by = {});
  void defeat_enemy(Enemy& e);
  void keep_room_for_more();  // in enemies_, for a frame
  bool boss_prize_waiting() const;
  void spread_hit(const Enemy& body, const Enemy& struck, int attacker);
  void collect_drop(Enemy& d);
  void update_entities();
  void show_struck(int element, bool dead);
  void hear_struck(int element);
  void player_takes_hit(int amount, int element, bool from_right, bool queue_only = false);
  void update_water();
  static WaterEffects::Wader wader(const Player& p);
  WaterReading water_round(const WaterEffects::Wader& w) const;
  static void wet(Player& p, const WaterReading& at);
  void splash_water(std::vector<WaterMark>& marks);  // others' splashes; empties the list
  bool water_tile(int x, int y) const;
  void step_menu(uint16_t held);
  void show_notice(const std::string& text, bool enemy = false) { notice_ = {text, 0x130, enemy}; }
  int rand8() { return int(next_random() >> 8) & 0xFF; }  // the original's rand() & 0xFF
  bool corner_taken() const;  // the box named above waits (game.cpp)
  Rect draw_notice(Framebuffer& fb) const;
  bool weapon_picture(struct WeaponPicture& out) const;
  struct BladeGlow { uint32_t swing = 0; int up = 0, down = 0; } blade_glow_;  // a two-handed sword's light
  void step_blade_glow();
  int blade_glow(uint16_t& colour) const;
  // The Gurthang, swung while Dark Metamorphosis is on: twice its attack.
  struct BloodSwing { uint32_t swing = 0; bool doubled = false; } blood_swing_;
  bool holds_gurthang() const;
  struct Sparkle { int x = 0, y = 0, life = 0, delay = 0; bool left = false, green = false; };
  std::vector<Sparkle> sparkles_;  // the sword's sparks (display only)
  void update_sparkles();
  std::map<int, std::array<int, 2>> weapon_draw_;  // weapon file -> blend, palette offset
  // The red door holding the player's buttons, if one is (walking him through).
  const RedDoor* red_door_control() const {
    for (const RedDoor& d : red_doors_) if (d.controls_player()) return &d;
    return nullptr;
  }
  // `bar` rows at the top are black by the end (room_edges.h): the display
  // stands on them, and `over` gets which of their pixels are its own.
  void draw_health(Framebuffer& fb, int bar, std::vector<uint8_t>& over) const;
  bool numbers_show() const;  // those of blows and cures: not while he fades away
  void draw_his_numbers(Framebuffer& fb) const;
  struct Lightning {
    int step = -1;      // place in the flicker; -1 waiting
    int timer = 0;      // frames left in this step (or of the wait)
    bool lit = false;
    uint32_t flashes = 0;
  } lightning_;
  // The room transition (see in_room_transition()).
  struct Transition {
    enum Phase : uint8_t { NONE, FADE_OUT, BLACK, FADE_IN } phase = NONE;
    int fade = 0;     // 0..0xFF
    int timer = 0;    // frames left in BLACK
    int target = -1;  // the room being entered
    int dx = 0, dy = 0;  // map offset from the old room to the new one (px)
    int dir_y = 0;       // -1 out through the top, 1 through the bottom, 0 left or right
    bool link = false;   // a hand-picked link (Room::exit_right): start at the new room's spawn point
    bool white = false;     // through white, not black: a warp room's way out (warp_room.h)
    bool teleport = false;  // into another stage (StageTeleport): Alucard at tx, ty there
    int tx = 0, ty = 0;
  } transition_;
  // The way into another stage through the map square at world pixel
  // (wx, wy), from the current stage's teleports; nullptr if none.
  const StageTeleport* teleport_at(int wx, int wy, bool boss = false) const;
  std::string entrance_now(const std::string& room) const;
  void enter_teleport(int next, int x, int y);
  // The pictures that follow him about, when he is moved from one room to
  // another: kept beside him, or (into another stage) gone.
  void bring_followers(fx dx, fx dy);
  void leave_followers();
  void step_room_transition();
  void enter_linked_room(int next, int dx, int dy, int dir_y);
  int view_w_ = view_width_for(DEFAULT_ASPECT);
  double screen_shape_ = 0;  // set_screen_shape (0: not told)
  bool settings_read_ = false;
  bool tap_to_start_ = false;
  bool confession_bells_ = false;  // the chapel's confessional: its bells in place of the stage's music
  bool loaded_quiet_ = false;  // loaded in a save room: no stage music until he leaves  // the options' shape applies (open_front_end)
  void apply_shape();
  uint32_t rng_ = 0x2545F491u;
  uint16_t prev_held_ = 0;
  uint16_t pad_tapped_ = 0;  // buttons that went down this frame (enemies that react to a press)
  uint32_t frame_ = 0;
  int cam_x_ = 0, cam_y_ = 0;

 public:
  // The original's camera: the left edge of its 256-wide screen. Every rule
  // the original ties to the screen uses this, so they keep their timing in
  // a wider picture.
  int camera_x() const { return cam_x_; }
  int camera_y() const { return cam_y_; }
  // The left edge of the picture actually drawn: the original's screen with
  // the extra width added around it, kept inside the room (or centred on a
  // room narrower than the picture, with black either side).
  int view_x() const;
  // How far the original's screen sits from the picture's left edge.
  int view_offset() const { return cam_x_ - view_x(); }
  // The camera that scenery scrolls by: parallax rows, the background
  // layer, background blocks, owls, lightning. The original's screen centred
  // in the picture, so it moves exactly when the picture moves and stands
  // still when the picture is held at a room's edge, whatever its width; at
  // the original's width it is the original's camera. Game rules (spawn
  // windows, enemies, sound) keep using camera_x().
  int scenery_x() const { return view_x() + view_extra() / 2; }
  // Where scenery's screen sits from the picture's left edge.
  int scenery_offset() const { return scenery_x() - view_x(); }
  // Extra width beyond the original's 256 (0 at the original's width): the
  // spawn windows and off-screen limits grow by this on each side, so
  // nothing pops in at the wider edges.
  int view_extra() const { return view_w_ - ORIGINAL_SCREEN_W; }

  // Moving between rooms, as the original's RunMainEngine (Engine_3): the
  // game stands still while the screen fades to black, the next room is
  // set up behind the black, then it fades back in, and play goes on.
  // `transition_fade()` is the black over the picture (0 none .. 0xFF).
  bool in_room_transition() const { return transition_.phase != Transition::NONE; }
  int transition_fade() const { return transition_.fade; }

 private:
  std::vector<std::string> frame_report_;  // (shown only, no part of the game's state)
  bool show_collision_ = false;
  std::vector<std::unique_ptr<Tileset>> tilesets_;  // rooms point into these
  std::vector<std::unique_ptr<ScenePages>> scene_pages_;  // and these
  std::vector<std::unique_ptr<ShadeTiles>> shade_tiles_;  // and these
  std::unique_ptr<PlayerAnimData> player_anims_;
  std::vector<std::string> loaded_packs_;
  PackMedia pack_media_;
  bool standins_ = false;
  int tags_ = 0;
  int cam_dy_ = 0;  // the camera nudged by a mechanism this frame (px down)
  // The camera locks in the room, and the area the camera keeps to (left,
  // top, right, bottom; the room's unless a lock has set it).
  struct CameraLock {
    int object, x, y, params;
    int side;                    // the side of it he was last on while touching it; -1: not touching
    std::array<int, 4> to;       // the area it is panning the camera's to,
    int pan = 0, moving = 0;     // frames left of that, and which of the four still move (a bit each)
  };
  std::vector<CameraLock> camera_locks_;
  std::array<int, 4> cam_bounds_{0, 0, 0, 0};
  RoomEnds room_ends_;        // where its tiles leave no need of a black bar (room_edges.h)
  void settle_camera();       // on entering a room: the locks in reach have their say behind the black
  bool camera_keeps_up() const;
  void apply_camera_locks();  // Enemy::tag for the next pair of partners
  std::unique_ptr<SpriteBank> glyph_bank_;  // stand-ins only: the sets, for the letters' widths
  std::unique_ptr<WeaponData> weapons_;
  std::unique_ptr<CastleMapData> castle_map_data_;
  CastleMap castle_map_;
  MapScreen map_screen_;
  std::vector<uint8_t> map_picture_;  // rebuilt when the map opens
  StagePage stage_page_;              // from the squares of the room he is in to the picture's
  MapSpan map_span_;                  // what the picture shows
  int map_at_ = 0;                    // where it stands on the screen: its left edge
  void open_map_screen();
  void place_map();
  void step_map_screen(uint16_t pressed, uint16_t held);
  void draw_map_screen(Framebuffer& fb) const;
  void explore_map();
  EnemyDefs enemy_defs_ = builtin_enemy_defs();
  // Guard skeletons (bone_scimitar placed with parameters) beaten this game,
  // by their parameter bits: they don't come back (the original's flag).
  int beaten_guards_ = 0;
  bool armor_lord_beaten_ = false;  // the Outer Wall's Armor Lord, once beaten, is gone for good (until the stage reloads)
  // The original's floor-zombie spawner (src/st/e_zombie.h): while one of the
  // room's zombie_spawner objects is in its spawn window, every 32-95 frames
  // a zombie drops in 96-159 px to one side of the screen's centre, sides
  // alternating, never within 128 px of the room's ends; at most 8 at once.
  struct ZombieSpawner { int object = -1; int y = 0; int delay = 0; int side = 0; };
  ZombieSpawner zombie_spawner_;
  int merman_spawner_ = -1;  // the room's merman_spawner object in its window (-1: none)
  void update_merman_spawner();
  void update_ghost_spawners();
  void update_guard_spawners();
  void update_medusa_spawners();
  void update_zombie_spawner();
  // Loads each stage's files and points the rooms at them; the animation set
  // of `sprite_stage` becomes the stage sprites. Missing files are skipped.
  void install_stage_files(std::vector<Room>& rooms, const std::map<std::string, StageFiles>& stages,
                           const std::string& sprite_stage, const std::string& candle_file,
                           const std::string& anim_file, const std::string& sprite_sets = "",
                           const std::string& items_file = "");
};

}  // namespace rq
