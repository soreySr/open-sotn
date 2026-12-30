#pragma once
// Content packs: folders of rooms and the files they draw from, described in
// JSON so people and tools (including AI generators) can write them. Packs
// load in order; a later pack adds rooms, replaces rooms with the same id, or
// removes them, and can swap a stage's tile pictures. Rooms that touch on the
// castle map join, so a new room placed beside an existing doorway is
// reachable without changing the original room. Format: docs/CONTENT_PACKS.md.
#include <map>
#include <string>
#include <vector>

#include "requiem/json.h"
#include "requiem/room.h"
#include "requiem/sound.h"

namespace rq {

constexpr int PACK_FORMAT = 1;

// Files one stage's rooms draw from, as full paths ("" = none).
// A map square (or block of squares) where the game changes stage, as the
// original's room-teleport table gives it (import_rooms.cpp): leaving
// a room into those squares enters `room` (another stage's room covering
// them) with Alucard placed at x, y in it.
struct StageTeleport {
  int left = 0, top = 0, right = 0, bottom = 0;  // map squares, inclusive
  std::string room;
  int x = 0, y = 0;  // room pixels
  // A boss room's way in: taken before the stage's own rooms, and only
  // until its time-attack event (`until`, 0-31; -1 always) is recorded.
  bool boss = false;
  int until = -1;
};

struct StageFiles {
  std::string tiles, lit_tiles, hall_tiles, pages;
  // Its colour programs and the tiles they move (stage_colours.h).
  std::string colours, moving_tiles;
  // The stage's music (the original's stage table; 0: none named) and its
  // ways to other stages.
  int music = 0;
  std::vector<StageTeleport> teleports;
  // The stage's animation set: <sprite_dir>/<sprite_prefix>[_pXX][_tN].sprites
  std::string sprite_dir, sprite_prefix;
  // The stage's tables (import_stage_data.cpp): <stage>.stage.json.
  std::string data;
  // A pack's own stage may draw its enemies with another stage's animation
  // sets and colours ("sprites_like": "no3": the mermen it borrows), and
  // they are heard from its sound bank.
  std::string look;
  // A pack's own stage off the edge of the castle's map ("own_map": true) has
  // a map page of its own (stage_map.h).
  bool own_map = false;
  // Or, with "map_shift": [x, y], it is drawn on the castle's map all the
  // same, its squares moved by so many.
  bool joins_map = false;
  int map_dx = 0, map_dy = 0;
};

// What pack.json says about a pack.
struct PackInfo {
  std::string id, name, dir;
  std::vector<std::string> after;  // packs this one loads after
  int layer = 0;                   // which pack folder it came from (lower loads first)
  Json json;                       // the whole pack.json
};

// Files a pack names that the platform loads itself rather than the game:
// sound effects, music and the title screen's pictures. Later packs replace
// what earlier ones set ("" = no pack named one), but for the music: every
// pack's songs are kept, a later pack's laid over the earlier ones'.
struct PackMedia {
  std::string sounds;  // folder: sfx.txt, scripts.txt and the bank folders
  std::vector<std::string> music;  // folders, in load order: music.txt and the songs
  std::vector<OwnSound> effects;   // the packs' own sound effects, in load order
  std::string menu;    // file: the front end's pictures (.rqmn)
};

// Where packs are found (docs/ASSET_IDS.md). Each is a folder holding pack
// folders; they load in this order, so a later layer's packs override an
// earlier layer's. "" or a missing folder = that layer is empty.
struct AssetLayers {
  std::string standin;     // ships with the engine: simple shapes for every asset
  std::string disc_cache;  // the importer's output from the player's own disc
  std::string examples;    // the engine's example packs (content/packs)
  std::string mods;        // the player's own and downloaded packs
};

// The usual layers: <content>/standin, <disc cache>/packs, <content>/packs
// and the mods folder. The engine's example packs build on the disc's
// content, so they're left out when neither stand-ins nor a disc cache are
// there (the game then starts in its built-in test room).
AssetLayers make_asset_layers(const std::string& content_dir, const std::string& disc_cache_dir,
                              const std::string& mods_dir);

// The layers' folders that exist, in load order, for Game::load_packs.
std::vector<std::string> existing_layer_dirs(const AssetLayers& layers);

// The packs folder inside a disc cache: <cache>/packs.
std::string disc_cache_packs(const std::string& cache_dir);

bool pack_info_from_json(const Json& j, PackInfo& out, std::string& error);

// Puts packs in load order: by layer first (every pack of a lower layer
// loads before any of a higher one), then within a layer each after the
// packs it names in "after" (names of packs that aren't there or are in
// another layer are ignored: an earlier layer's are loaded already, and a
// later layer's always load after), otherwise by id. Fails on a
// cycle or a repeated id.
bool order_packs(std::vector<PackInfo>& packs, std::string& error);

// A room from its JSON description. Goes through the room text format
// (room.h), so both accept and check the same things.
bool room_from_json(const Json& j, Room& out, std::string& error);
bool room_json_to_text(const Json& j, std::string& out, std::string& error);

// Ids (packs, rooms, stages): letters, digits, '_' and '-', 1 to 64 long.
bool valid_content_id(const std::string& id);

}  // namespace rq
