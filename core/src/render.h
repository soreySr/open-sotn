#pragma once
#include <array>
#include <map>
#include <vector>
#include "requiem/stage_colours.h"
#include "requiem/bg_blocks.h"
#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/scenery.h"
#include "requiem/save_coffin.h"
#include "requiem/castle_bridge.h"
#include "requiem/castle_door.h"
#include "requiem/intro_wildlife.h"
#include "requiem/lightning_sprites.h"
#include "requiem/player.h"
#include "requiem/room.h"
#include "requiem/sprites.h"

#include <string>

namespace rq {

void render_world(Framebuffer& fb, const Room& room, const Player& player, int cam_x, int cam_y,
                  bool show_collision = false, const std::vector<Enemy>* enemies = nullptr,
                  bool lightning_lit = false, const std::vector<Prop>* props = nullptr,
                  const ObjectSprites* candle_sprites = nullptr,
                  const std::vector<int>* object_slots = nullptr,  // by object: alive if >= 0
                  const std::vector<BgBlock>* blocks = nullptr, const StageSprites* stage_sprites = nullptr,
                  const CastleBridge* bridge = nullptr, bool hide_player = false,
                  const CastleDoor* castle_door = nullptr,
                  const std::vector<Critter>* critters = nullptr,
                  const std::vector<SkyFlash>* sky_flashes = nullptr);

// Where scenery's 256-wide screen sits in the picture (px from the picture's
// left edge; Game::scenery_offset): the original's screen centred in the
// picture. Scenery the original places on its own screen (parallax rows,
// the background layer's scroll, background blocks, the intro's owls) is
// worked out from cam_x + this (Game::scenery_x) and drawn shifted by it, so
// it moves only when the picture does; the room and everything in it is
// drawn from render_world's cam_x, the picture's left edge. 0 at the
// original's width.
void set_screen_offset(int x);

// The Long Library's backdrops (render_library_bg.cpp): the colour behind
// a room that has them, and those whose priority is in [z0, z1).
uint32_t library_backdrop_colour(const Room& room, uint32_t sky);
struct Mechanism;
void draw_lib_shelf(Framebuffer& fb, const Mechanism& m, int sx, int sy);  // the turning bookcase (library_shelf.h)
// The Lesser Demon's fight's effects for an entity (render_lesser_demon.cpp):
// those behind it (front false) or in front of it.
void draw_lib_fight_extras(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y, bool front);
void draw_library_backdrop(Framebuffer& fb, const Room& room, int cam_x, int cam_y, const std::vector<int>* slots,
                           int z0, int z1);

struct ItemDb;
// The swinging weapon's picture this frame (its own animation set and
// palettes), at a room position; null or no set: none.
struct WeaponPicture {
  const SpriteSet* set = nullptr;    // drawn just behind the player
  const SpriteSet* front = nullptr;  // and in front of him
  int frame = 0;
  int x = 0, y = 0;
  SpriteDraw draw;
};
void set_weapon_picture(const WeaponPicture* w);
// The shield's picture: held (drawn like the weapon's), or knocked away
// (`flying`: in front of everything around the player).
void set_shield_picture(const WeaponPicture* w, bool flying);
// The first hallway's palette state for the frames drawn next (ShadeTiles;
// -1: the ordinary pictures).
void set_hall_shade(int state);
void set_group_shades(const std::array<int, 8>& states);  // the same by tile group
// Death's room: the swirling sky's turn (-1: none; it then replaces
// background layer 0), and the glare added at priority 0x50 (0-240).
void set_background_effects(int sky_angle, int glare);
// The castle's mechanisms (castle_mechanisms.h) to draw among the room's
// layers by priority, with the stage's set 1, the room's tile pictures
// (the falling stairway piece) and the camera's y (their chains).
class Mechanisms;
struct StageSprites;
struct Tileset;
void set_mechanisms(const Mechanisms* m, const StageSprites* set1, const Tileset* tiles, int cam_y);
// The view through the Outer Wall's spyglass, over the finished picture
// (after render_world, which places the original's screen in it).
void draw_spyglass_view(Framebuffer& fb);
// The Outer Wall's own polygons (render_outer_wall.cpp); `ox`: the original
// screen's left edge in the picture.
// The Northern Channel's water and what its enemies leave (render_channel.cpp).
struct Enemy;
void draw_water_sheet(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
void draw_channel_bits(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
void draw_spyglass_scene(Framebuffer& fb, const Mechanisms& ms, int ox);
bool draw_outer_wall_fog(Framebuffer& fb, const Mechanisms& ms, int ox, int cam_x, int cam_y);  // false without its picture
void draw_lift_rope(Framebuffer& fb, int x, int top, int bottom);
// What lies behind the open sky, by the weather; `sky` when there is none.
uint32_t outer_wall_sky_colour(const Mechanisms* ms, uint32_t sky);
// The colours that move by themselves, for the tiles of `tiles`.
void set_stage_colours(const StageColours* colours, const Tileset* tiles);
// The Castle Keep's lifts, lamps and switch (render_keep.cpp); false: nothing
// of its own, draw its frame the ordinary way.
struct Mechanism;
bool draw_keep_part(Framebuffer& fb, const Mechanism& m, int sx, int sy, int cam_y);
// A grate of the Outer Wall lift, centred on (x, y): its upper part `raised` px up, its lower one `sunk` px down.
void draw_lift_grate(Framebuffer& fb, int x, int y, int raised, int sunk);
void draw_lift_notice(Framebuffer& fb, int frames_left, int ox);
void draw_wall_stone(Framebuffer& fb, int x, int y, int size, int turn);
// Marble Gallery room 8's view outside (marble_sky.h), drawn by priority.
class MarbleSky;
void set_marble_sky(const MarbleSky* sky);
struct ChapelSky;
void set_chapel_sky(const ChapelSky* sky);  // render_chapel.cpp
// For the shade under the chapel's long staircase: the room, and where the
// original's own screen (its camera) sits in the picture.
void set_stair_shade(const Room* room, int screen_x);  // render_chapel.cpp
uint32_t room_sky_ticks();                  // frames since the room began (ChapelSky::ticks)
// What stands behind the Castle Keep's open side (render_keep_sky.cpp): the
// colour behind a room that has it, and its moon, clouds and clock tower, by
// priority in [z0, z1). cam_x: the original's camera.
uint32_t keep_sky_colour(const Room& room, const std::vector<int>* alive, uint32_t sky);
void draw_keep_sky(Framebuffer& fb, const Room& room, const std::vector<int>* alive, int cam_x, int cam_y, int z0, int z1);
// The room's twin boss fight (twin_boss.h): its sealing blocks are drawn with the mechanisms.
struct TwinBossFight;
void set_twin_fight(const TwinBossFight* t);
// The Doppelganger's room (doppelganger.h): its blocks and door drawn with the
// mechanisms, him with the enemies, and its light and flash over the
// finished picture (draw_dop_overlay, after render_world). The camera is
// the view's left and top the world is drawn with.
struct DopFight;
void set_dop_fight(const DopFight* f, int cam_x, int cam_y);
void draw_dop_overlay(Framebuffer& fb);
void draw_dop_room(Framebuffer& fb, int cam_x, int cam_y, int z0, int z1);  // its parts with priority in [z0, z1)
void draw_dop(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);       // him, or his knife
// Alucard's double: `pl` in Alucard's pictures and a palette of its own, seen
// through its own change of form. False (nothing drawn) without the pictures.
struct TransformFx;
struct HeroLights;
struct HeroEffects;
bool draw_hero_double(Framebuffer& fb, const Player& pl, const TransformFx* change, int palette, int cx, int cy, const HeroLights* lights = nullptr);
// Him struck down (render_hero_death.cpp), from `own`, a square picture with
// him in his pose at its middle: tilted (4096 a turn, clockwise), each
// colour's light (128: as it is), added in if he glows, and how many of each
// 256 dots have gone. And a statue in pieces, `frames` after it broke.
struct StruckDown { int turn = 0, r = 128, g = 128, b = 128, dots_gone = 0; bool glows = false; };
void draw_struck_down(Framebuffer& fb, const Framebuffer& own, int sx, int sy, const StruckDown& how);
void draw_crumbling(Framebuffer& fb, const Framebuffer& own, int sx, int sy, int beats);
// Thrown sub-weapons (subweapons.h), over the world.
class Subweapons;
void draw_subweapons(Framebuffer& fb, const Subweapons& subs, const SpriteBank& bank, int cam_x, int cam_y);
// What Alucard throws and casts (fx_draw.h): the pieces of some layers, and
// the list render_world draws round him (behind and in front) for the frame.
class FxList;
void draw_fx(Framebuffer& fb, const FxList& list, const SpriteBank* bank, int from_layer, int to_layer, int cam_x,
             int cam_y, int screen_x);
void set_hand_fx(const FxList* list, int screen_x);
// Hide the player for the frame being drawn (the mist form's cloud stands in).
void set_player_hidden(bool hidden);
// What is seen of him while a sword's dash hides him (Player::Shadow); null: nothing.
void set_player_shadow(const Player::Shadow* shadow);
// The room's foreground pieces and the shared sets they draw from, for the
// frame being drawn: render_world draws those behind the player (after the
// foreground tiles); draw_room_foregrounds(front = true) the rest after it.
void set_room_foregrounds(const std::vector<RoomForeground>* pieces, const std::map<int, ObjectSprites>* sets);
void draw_room_foregrounds(Framebuffer& fb, int cam_x, int cam_y, bool front);
// The transformation effect to draw the player through, for the frame being
// drawn (null: none).
struct TransformFx;
struct AfterImages;
void set_transform_fx(const TransformFx* fx);
void set_hero_lights(const HeroLights* lights);
// The copies he leaves behind him (after_images.h), and drawing a set of
// them: `who` has the pictures, `palette` the colours of one with none of its own.
void set_after_images(const AfterImages* images);
const HeroEffects* set_hero_effects(const HeroEffects* effects);  // returns the last
// The bat's picture as it is now at a shape he left behind in a wing smash,
// lit and shrunk, added in.
void draw_bat_shape(Framebuffer& fb, const Player& who, int palette, const HeroEffects::Shape& at, int cam_x, int cam_y);
// One of the Talisman's ghosts of him.
void draw_hero_ghost(Framebuffer& fb, const Player& who, const HeroEffects::Ghost& g, int cam_x, int cam_y);
void draw_hero_imprint(Framebuffer& fb, const Player& who, const HeroEffects::Imprint& im, int cam_x, int cam_y);
// The pieces of the stone he has broken out of.
void draw_statue_pieces(Framebuffer& fb, const HeroEffects& fx, const Player& who, int cam_x, int cam_y);
// What flies off him (hero_effects.h): the part behind him, or in front.
void draw_hero_effects(Framebuffer& fb, const HeroEffects& fx, const Player& who, bool front, int cam_x, int cam_y);
void draw_after_images(Framebuffer& fb, const AfterImages& images, const Player& who, int palette, int cam_x, int cam_y);
class WaterEffects;
// The Underground Caverns' water scenery (cavern_scenery.h, drawn in
// render_caverns.cpp), by priority in [z0, z1).
struct CavernScenery;
struct ScyllaFight;
void set_cavern_scenery(const CavernScenery* c, int player_x, int room_width, const ScyllaFight* flood = nullptr);
// Scylla's fight's own drawing (render_scylla.cpp): true if it was all of e.
bool draw_scylla_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
// The Royal Chapel's (render_chapel.cpp): true if it was all of e.
bool draw_chapel_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
// The Abandoned Mine's (render_mine.cpp): true if it was all of e.
void draw_enemy(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);  // render.cpp
// What breakables fall apart into (break_pieces.h): iron braziers' pieces, or the rest.
struct BreakPieces;
void set_break_pieces(const BreakPieces* p);
void draw_break_pieces(Framebuffer& fb, bool iron, int cam_x, int cam_y);
bool draw_mine_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
// Granfaloon's fight (render_granfaloon.cpp): true when that is all of it.
bool draw_granfaloon_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
// Olrox's (render_olrox_fight.cpp), the same way.
bool draw_olrox_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
// The arena's (render_arena.cpp), and Richter in the talk before its fight.
bool draw_arena_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
struct ArenaScene;
void set_arena_scene(const ArenaScene* m);
void draw_arena_scene(Framebuffer& fb, const ArenaScene& m, const SpriteBank* bank, int cam_x, int cam_y);
// Granfaloon's parts' glow: their palette 0x201 shows as one of the four after it.
void granfaloon_glow(const Enemy& e, SpriteDraw& d);
void draw_lair_gate_top(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
// The fire behind Cerberus's room, among its entities (none: nothing).
void draw_cerberus_blaze(Framebuffer& fb, const std::vector<Enemy>& all);
// The pictures an entity draws from (null: none), and a quad textured from
// any picture (corners 0 1 / 2 3, room px; see-through texels skipped).
struct SpriteSet;
const SpriteSet* sprite_set_of(const Enemy& e);
// Colours scaled by shade / 0x80; `add`: added in.
void draw_picture_quad(Framebuffer& fb, const Framebuffer* pic, const int (&x)[4], const int (&y)[4],
                       const int (&u)[4], const int (&v)[4], uint32_t flat, int cam_x, int cam_y, int shade = 0x80,
                       bool add = false);
// A picture of one of the stage's own sets that is only ever stretched over a
// shape (the importer's `stretched_sets`), in a palette; `flat` without it.
void draw_stretched_picture(Framebuffer& fb, int set_number, int frame, int palette, const int (&x)[4], const int (&y)[4],
                            uint32_t flat, int cam_x, int cam_y);
// What a spent flame leaves: single dots added in, `lost` less bright than at
// first. Three numbers each: x, y and one that isn't for drawing.
void draw_embers(Framebuffer& fb, const std::vector<int>& at, int lost, int cam_x, int cam_y);
// What the chapel's draw over their pictures (the Hunting Girl's spirit and streaks).
void draw_chapel_bell(Framebuffer& fb, const Mechanism& m, int cam_x, int cam_y);
void draw_chapel_scenery(Framebuffer& fb, const Mechanism& m, const Room* room, int cam_x, int cam_y);
void draw_chapel_shortcut(Framebuffer& fb, const Mechanism& m, int sx, int sy);
void draw_chapel_after(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
constexpr int CURTAIN_Z = 0x9F;  // the confessional's curtains: one above its blades' (decomp: st/dai/e_confessional.c)
void draw_confessional_curtains(Framebuffer& fb, const std::vector<const Enemy*>& order, int cam_x, int cam_y);
// A quad (corners 0 1 / 2 3, room px) of one of the stage's cut pictures
// (`<stage>_<name>`), see-through texels skipped; `flat` without it.
void draw_stage_quad(Framebuffer& fb, const char* name, int palette, const int (&x)[4], const int (&y)[4],
                     const int (&u)[4], const int (&v)[4], uint32_t flat, int cam_x, int cam_y);
// The Succubus's dream (succubus.h): its sky and houses at priority z, with
// the original's screen `ox` px into the picture; and the talks' white and
// dark over everything.
struct DreamScene;
// A street of such houses (`rows`: x, y, kind; -1 ends) standing the two ways
// `looks` says: those of priority z.
void draw_house_row(Framebuffer& fb, const int16_t* rows, size_t count, const int16_t* looks, int cam_x, int cam_y, int ox,
                    int z);
void draw_dream_backdrop(Framebuffer& fb, int cam_x, int cam_y, int ox, int z);
void draw_dream_veil(Framebuffer& fb, const DreamScene& s);
// One frame of a stage picture (<stage>_<name>) in a palette; null without it.
const Framebuffer* stage_picture_piece(const char* name, int palette, int piece);
// One of the shared effect pictures (extras.json, "effects"); null without it.
const Framebuffer* effect_picture_piece(int piece);
// The Armor Lord's fire wave, its shield, and the fire it ends in
// (render_armor_lord.cpp).
// The small lights and shapes some enemies are drawn with as polygons
// (render_enemy_lights.cpp): what lies behind the enemy, the trail over it,
// and what is drawn in place of its picture (false: draw that as usual).
void draw_enemy_wake(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
void draw_fireball_trail(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
bool draw_enemy_shape(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
// The lights before a boss's Life Max Up (render_boss_prize.cpp).
void draw_boss_prize(Framebuffer& fb, const Enemy& e, const SpriteBank* bank, int cam_x, int cam_y);
void draw_armor_lord_fire(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
// The warp rooms (warp_room.h, render_warp.cpp): the glow and the light over
// it behind the room's tiles, the rocks before them, the white over it all;
// and whether he stands behind the tiles, between glow and light.
struct WarpRoom;
void set_warp_room(const WarpRoom* w);
bool hero_behind_tiles();
void draw_warp_glow(Framebuffer& fb, int cam_x, int cam_y);
void draw_warp_light(Framebuffer& fb, int cam_x, int cam_y);
void draw_warp_rocks(Framebuffer& fb, int cam_x, int cam_y);
void draw_warp_veil(Framebuffer& fb, int cam_x, int room_w);
// The Catacombs' scenery (catacombs_scenery.h, render_catacombs.cpp), by
// priority in [z0, z1); whether he is drawn over its dark; and what of its
// mechanisms isn't simply a picture of set 1 (true if it was all of m).
struct CatacombsScenery;
void set_catacombs(const CatacombsScenery* c, const Room* room, const Mechanisms* mechs, const Player* hero,
                   const std::vector<Enemy>* others);
void draw_catacombs(Framebuffer& fb, int cam_x, int cam_y, int z0, int z1);
bool hero_over_the_dark();
// Olrox's Quarters' and the Colosseum's moving parts and scenery with
// priority in [z0, z1), and what lies beyond their rooms (render_olrox.cpp).
void draw_quarters(Framebuffer& fb, const Mechanisms* mechs, int cam_x, int cam_y, int z0, int z1);
bool draw_quarters_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);        // all of it: true
void draw_quarters_after(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);          // what lies over it
uint32_t quarters_sky(const Mechanisms* mechs, const Room& room, uint32_t sky);
bool draw_catacombs_part(Framebuffer& fb, const Mechanism& m, int sx, int sy);
// Its creatures: true if it was all of e.
// The Catacombs' larger creatures (render_beasts.cpp).
bool draw_beast(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
void draw_beast_after(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
bool draw_catacombs_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
// Alucard alone, his middle at (x, y).
void draw_hero(Framebuffer& fb, const Player& p, int x, int y);
bool cavern_backdrop();  // its cave gaps show the backdrop colour
void draw_cavern_scenery(Framebuffer& fb, int cam_x, int cam_y, int z0, int z1);
void draw_chapel_sky(Framebuffer& fb, int cam_x);  // render_chapel.cpp
// The chapel's halls of stained glass (render_chapel_glass.cpp): the grey
// behind them (else `sky`), and what of them has its priority in [z0, z1).
// cam_x: the original's camera; alive: the room's live objects (null: all).
uint32_t chapel_hall_backdrop(const Room& room, const std::vector<int>* alive, uint32_t sky);
void draw_chapel_halls(Framebuffer& fb, const Room& room, const std::vector<int>* alive, int cam_x, int cam_y, int z0, int z1);
// A puff of spray 18 px wide from `foot` up to `top` (screen px).
void draw_spray_puff(Framebuffer& fb, int x, int top, int foot, int lit_top, int lit_foot);
void set_water_effects(const WaterEffects* fx);
// What render_world draws entities from: the indexed animation sets (null:
// placeholders), the stage whose overlay sets "0x8000 | n" means, and the
// item data (equipment drops draw their icons).
// gfx_bank: the room's graphics bank (Room::gfx_bank), for the overlay sets
// cut again for it; -1 for none.
void set_enemy_sprites(const SpriteBank* bank, const std::string& stage, const ItemDb* items, int gfx_bank = -1,
                       const std::string& own_stage = {});
// An entity: its frame from its animation set, as the original draws it
// (palette, flip, blend, scale, rotation); a plain box without the sets.
void draw_enemy(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
// A red door as a plain stand-in (red_door.h): a slab while closed, a flat
// leaf narrowing to edge-on as it swings. Drawn in front of the player.
struct RedDoor;
// The Death encounter's actors (death_encounter.h): Death, his scythe, its
// after-images and his glow from the stage's set 8 (a plain marker without
// it), the stolen items on their icons, and the fade to black.
struct DeathEncounter;
void draw_death_encounter(Framebuffer& fb, const DeathEncounter& d, const SpriteBank* bank, const ItemDb* items,
                          const std::string& stage, int cam_x, int cam_y);
// A cutscene's box, portrait, speaker's name and text (cutscene.h), with
// the original's screen `ox` pixels into the picture.
struct Dialogue;
struct CutsceneData;
// The endings after Richter's death (ending.h); `his`: Alucard's pictures.
struct Ending;
class Movie;
// A film's picture (movie.h) in the middle, black around it; -1: none yet.
void draw_film(Framebuffer& fb, const Movie& film, int picture);
void draw_ending(Framebuffer& fb, const Ending& e, const SpriteBank* bank, const PlayerAnimData* his);
void draw_dialogue(Framebuffer& fb, const Dialogue& d, const CutsceneData& data, const SpriteBank* bank,
                   const std::string& stage, int ox);
void draw_red_door(Framebuffer& fb, const RedDoor& d, int cam_x, int cam_y);
// The Master Librarian in his chair, and his shop's card (librarian.h).
struct LibrarianScene;
void draw_librarian(Framebuffer& fb, const LibrarianScene& l, const SpriteBank* bank, const std::string& stage,
                    int cam_x, int cam_y);
void draw_librarian_card(Framebuffer& fb, const LibrarianScene& l, const SpriteBank* bank, int ox);
// The shop's list, description and panel (librarian_shop.h).
void draw_librarian_shop(Framebuffer& fb, const LibrarianScene& l, const SpriteBank* bank, const struct ItemDb& db,
                         const struct Status& st, int ox);
// The librarian's Tactics, Enemy list and Sound test (librarian_lists.h).
void draw_librarian_lists(Framebuffer& fb, const LibrarianScene& l, const SpriteBank* bank, const struct ItemDb& db,
                          const struct EnemyBook& book, const struct Status& st, int ox);
// The laboratory meeting's visitor (maria_scene.h) from the stage's set 15,
// her screen position moved `ox` pixels into the picture.
struct MariaScene;
void draw_maria_scene(Framebuffer& fb, const MariaScene& m, const SpriteBank* bank, const std::string& stage, int ox);
// The room's red doors, drawn behind the player by render_world.
void set_red_doors(const std::vector<RedDoor>* doors);
// Maria in the clock room (clock_meeting.h), drawn just behind Alucard; null: not there.
struct ClockMeeting;
void set_clock_meeting(const ClockMeeting* m, int ox);
void draw_clock_meeting(Framebuffer& fb, const ClockMeeting& m, const SpriteBank* bank, int ox);
// Richter's fight and the scenes round it (render_richter.cpp): null when
// there is none; true if an entity was drawn in full; the lights over the
// room, the throne room's actors, the scenes' white over the picture.
struct RichterFight;
struct RichterScene;
void set_richter_fight(const RichterFight* f, const RichterScene* s, uint32_t frame);
bool draw_richter_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y);
void draw_richter_lights(Framebuffer& fb, int cam_x, int cam_y);
void draw_richter_actors(Framebuffer& fb, int cam_x, int cam_y);
void draw_richter_veil(Framebuffer& fb);
struct HipMeeting;
void set_hip_meeting(const HipMeeting* m);
// (ox: where the original's screen starts in the picture.)
void draw_hip_meeting(Framebuffer& fb, const HipMeeting& m, const SpriteBank* bank, int cam_x, int cam_y, int ox);
struct ChapelMeeting;
void set_chapel_meeting(const ChapelMeeting* m);
void draw_chapel_meeting(Framebuffer& fb, const ChapelMeeting& m, const SpriteBank* bank, int cam_x, int cam_y);
// The save coffin's picture this frame (save_coffin.h), or null.
void set_save_coffin(const SaveCoffin::Picture* pic, const SaveCoffinData* data);
// What the set_ functions above are given belongs to the Game being drawn, for
// that picture only: Game::render holds one of these, so that nothing of it is
// left for the next picture (the ending's) or the next Game to read.
struct LentForOnePicture {
  LentForOnePicture() = default;
  LentForOnePicture(const LentForOnePicture&) = delete;
  LentForOnePicture& operator=(const LentForOnePicture&) = delete;
  ~LentForOnePicture();
};
// The sword swing's arc while it can hit: a generic streak of light along
// the attack box (the weapon's own graphics come later, from your disc).
void draw_swing(Framebuffer& fb, const Player& pl, int cam_x, int cam_y);

}  // namespace rq
