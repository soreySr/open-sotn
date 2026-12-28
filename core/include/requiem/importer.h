#pragma once
// Importing the player's own disc into the disc cache (docs/ASSET_IDS.md):
// recognising the disc, and the manifest that says what a cache holds.
#include <cstdint>
#include <string>

#include "requiem/disc_image.h"

namespace rq {

// Where a stage's program lives on the disc, by its upper-case name: the
// boss areas (BO0-BO7, RBO0-RBO8, MAR) under BOSS/, the rest under ST/.
inline std::string stage_folder(const std::string& upper) {
  const bool boss = upper.rfind("BO", 0) == 0 || upper.rfind("RBO", 0) == 0 || upper == "MAR";
  return (boss ? "BOSS/" : "ST/") + upper + "/";
}

// Bumped whenever the importer's output changes; a cache made by another
// version is imported again.
constexpr int IMPORTER_VERSION = 56;

// The release the importer knows how to read.
constexpr const char* SUPPORTED_SERIAL = "SLUS-00067";

struct DiscId {
  std::string serial;        // from SYSTEM.CNF, e.g. "SLUS-00067"
  std::string fingerprint;   // of the boot program, SYSTEM.CNF and DRA.BIN
  bool supported = false;    // the release and revision the importer reads
  std::string problem;       // for people, when not supported
};

// Progress for a progress screen: what is being done, and how far along
// the whole import is (0 to 1).
using ImportProgress = void (*)(void* user, const char* what, float done);

// Copies each song and spoken line, still compressed, into
// `pack_dir`/music (xa_NNN.rqxa, music.txt), as content/importer/music.json
// says; reports progress from `from` to `to`.
bool import_music(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir,
                  ImportProgress progress, void* user, float from, float to, std::string& error);

// Reads the disc's serial and fingerprint and judges whether it can be
// imported. False only when the disc can't be read at all.
bool identify_disc(DiscImage& disc, DiscId& out, std::string& error);

// What a disc cache holds: <cache>/manifest.json.
struct CacheManifest {
  int importer = 0;
  std::string serial, fingerprint;
  std::string source;  // the .cue it was imported from, to import again from when the importer changes
};

bool read_manifest(const std::string& cache_dir, CacheManifest& out);
bool write_manifest(const std::string& cache_dir, const CacheManifest& m, std::string& error);
// True when the cache was made by this importer version (from any disc
// the player chose; re-importing a different disc is their choice).
bool cache_is_current(const std::string& cache_dir);

// Reads the game's number tables from the disc at the places the table map
// gives (content/importer/game_tables.json) into a tables file
// ({"id": [numbers...]}, as importer.cpp writes).
bool import_tables(DiscImage& disc, const std::string& map_path, const std::string& out_file, std::string& error);

// Reads the stages' rooms and tile pictures (content/importer/rooms.json says
// which stages and where things are) into `pack_dir`: rooms/<id>.json and
// art/<stage>.*. Gives the pack.json "stages" object and the start room.
bool import_rooms(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& stages_json,
                  std::string& start, std::string& error);

// Reads the animation sets and colour tables content/importer/sprites.json
// names into `pack_dir`/sprites (RQIX, RQPL).
bool import_sprite_sets(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir,
                        std::string& error);

// Reads Alucard's animations and pictures and the hand equipment with each
// weapon's attack data into `pack_dir`/player (alucard.anim, alucard.sprites,
// weapons.txt), as content/importer/player.json says.
bool import_player(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Reads each weapon file's pictures (behind and in front of Alucard) and the
// items' weapon palettes into `pack_dir`/sprites, using the weapon data
// import_player wrote (call it after import_player).
bool import_weapon_pictures(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir,
                            std::string& error);

// Reads the item tables, relics, the menu's text, the level tables, the
// item icons and their palettes, the menu font and Alucard's portrait into
// `pack_dir`/sprites (items.json, items.isprites, items.palettes,
// menu.isprites), as content/importer/items.json says.
bool import_items(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Reads the HUD's pictures and layout, the sub-weapon icons, the MP gauge,
// the announcement text and the mist cloud into `pack_dir`/sprites
// (hud.isprites, hud.palettes, hud.txt), as content/importer/hud.json says.
bool import_hud(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Reads the title screen's and the file menus' pictures into
// `pack_dir`/menu/menu.rqmn and the castle map into `pack_dir`/map/castle.rqmap,
// as content/importer/menu.json and map.json say.
bool import_menus(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Reads the save coffin (objects/save_coffin.txt), the red doors' pictures
// (sprites/red_door.isprites) and the sub-weapons' and spells' stats and
// pictures (sprites/subweapons.txt, .isprites), as content/importer/extras.json says.
bool import_extras(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Reads the familiars' poses, picture sheets and colours (sprites/fam_*.isprites,
// familiars.palettes), as content/importer/familiars.json says.
bool import_familiars(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Reads the stats of the enemies the engine has a behaviour for into
// `pack_dir`/enemies.json, as content/importer/enemies.json says.
bool import_enemies(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Reads each stage's water areas, room prizes, entity set-ups and breakable
// types into `pack_dir`/art/<stage>.stage.json, as content/importer/stage_data.json says.
bool import_stage_data(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Reads the endings' scenery, palettes and credits into `pack_dir`/sprites
// (sel*, credits.txt), as content/importer/ending.json says.
bool import_ending(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);
// Copies the endings' two films (movie.h) into `pack_dir`/sprites, and their
// sound into `pack_dir`/music, which import_music must have filled already.
// A film the disc doesn't have is left out: the ending goes on without it.
bool import_movies(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Reads each stage's cutscene scripts, tables and portraits into
// `pack_dir`/sprites (<stage>_cutscene.bin, <stage>_portraits.isprites), as
// content/importer/cutscene.json says. No BIOS needed.
bool import_cutscenes(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Reads every sound bank (decoded to WAV, with bank.txt), the effect table
// and the effects' note scripts, and the console's echo setting, into
// `pack_dir`/audio, as
// content/importer/sounds.json says.
bool import_sounds(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error);

// Imports the disc at `cue_path` into `cache_dir`: checks the disc, writes
// <cache>/packs/disc/ (pack.json and what it names), and writes the
// manifest last, so a cache is only ever current once complete.
// `content_dir` is the engine's content folder (for the importer's maps).
bool import_disc(const std::string& cue_path, const std::string& content_dir, const std::string& cache_dir,
                 ImportProgress progress, void* user, std::string& error);

// FNV-1a, 64 bits, as 16 hex digits: enough to tell revisions apart.
std::string fingerprint_of(const std::vector<std::vector<uint8_t>>& parts);

}  // namespace rq
