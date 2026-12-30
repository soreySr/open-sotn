// Whether what the engine asks for is in the imported content (check.h):
// number tables, animation sets, effects, songs, scripts, and what enemies
// and rooms give. The lists come from the engine itself: its tables announce
// themselves, the effects' numbers and the sets asked for by a fixed name are
// read out of its source, and the rest is noted as the other checks play.
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <utility>

#include "check.h"
#include "requiem/game_tables.h"
#include "requiem/sound.h"

namespace rq::play {

namespace fs = std::filesystem;

namespace {

std::string read(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}
fs::path source() { return fs::path(REQUIEM_CONTENT_DIR).parent_path() / "core"; }

std::string hex(int v) {
  char t[16];
  std::snprintf(t, sizeof t, "0x%X", unsigned(v));
  return t;
}

bool good_item(const Game& g, int id) {
  if (id < 0) return false;
  if (id < 0x80) return id < 0x80;
  const int hand = id - 0x80;
  if (hand < item::NUM_HAND) return !g.items().hand_item(hand).name.empty();
  return hand - item::NUM_HAND < item::NUM_BODY && !g.items().body_item(hand - item::NUM_HAND).name.empty();
}

}  // namespace

void check_content(Game& g, const Tell& tell) {
  const auto fault = [&](const char* what, const std::string& text) { tell({Finding::Fault, what, "", 0, 0, 1, text}); };
  int there = 0;
  std::vector<std::string> missing;
  for (const GameTableBase* t : game_tables())
    if (t->loaded()) ++there;
    else missing.push_back(t->id());
  if (!there) {
    tell({Finding::Missed, "tables", "", 0, 0, int(missing.size()), "no disc has been imported: the engine's own stand-in numbers are in use"});
  } else {
    for (const std::string& id : missing) fault("tables", "the number table " + id + " isn't in the import");
    tell({Finding::Done, "tables", "", 0, 0, there, ""});
  }
  if (!there) return;

  const std::pair<bool, const char*> parts[] = {
      {g.has_player_anims(), "Alucard's animations"}, {g.has_weapons(), "the weapons"}, {g.items().loaded, "the items' names and numbers"},
      {g.subweapon_table().spells_loaded, "the spells' table"}, {g.castle_map_data() != nullptr, "the castle map's drawing"},
      {g.sprite_bank() && !g.sprite_bank()->empty(), "the animation sets"}, {!g.pack_media().sounds.empty(), "the sound effects"},
      {!g.pack_media().music.empty(), "the music"}, {!g.pack_media().menu.empty(), "the title screen's pictures"}};
  int whole = 0;
  for (const auto& [ok, name] : parts)
    if (ok) ++whole;
    else fault("content", std::string(name) + " aren't in the import");
  tell({Finding::Done, "content", "", 0, 0, whole, ""});

  // Scripts of the talks the rooms hold.
  std::set<std::string> talks;
  for (int k = 0; k < g.room_count(); ++k)
    for (const Room::Object& o : g.world_room(k).objects)
      if (o.name == "cutscene" || o.name == "cutscene_dialogue" || o.name == "succubus_cutscene") talks.insert(g.world_room(k).stage);
  for (const std::string& s : talks)
    if (!g.has_cutscenes(s == "np3" ? "no3" : s)) tell({Finding::Look, "scripts", s, 0, 0, 1, "the stage has a scene, but no script for it is in the import"});
  tell({Finding::Done, "scripts", "", 0, 0, int(talks.size()), ""});

  // What enemies and rooms give.
  int gifts = 0;
  for (const auto& [name, d] : g.enemy_defs()) {
    if (d.rare_rate && !good_item(g, d.rare_item)) fault("drops", name + "'s rare drop " + hex(d.rare_item) + " is no item");
    if (d.uncommon_rate && !good_item(g, d.uncommon_item)) fault("drops", name + "'s uncommon drop " + hex(d.uncommon_item) + " is no item");
    gifts += (d.rare_rate != 0) + (d.uncommon_rate != 0);
  }
  std::set<std::string> stages;
  for (int k = 0; k < g.room_count(); ++k) stages.insert(g.world_room(k).stage);
  for (const std::string& s : stages) {
    const Game::StageData* d = g.stage_data(s);
    if (!d) continue;
    for (int id : d->prize_drops) { ++gifts; if (!good_item(g, id)) fault("drops", "stage " + s + " gives " + hex(id) + ", which is no item"); }
    for (const StageTeleport& t : d->teleports)
      // (The throne room's third room is the reversed castle's way there.)
      if (find_room(g, t.room) < 0 && !(s == "cen" && t.room == "bo6_02")) fault("doors", "stage " + s + " leads to room " + t.room + ", which isn't in the import");
  }
  tell({Finding::Done, "drops", "", 0, 0, gifts, ""});

  // The effects the engine can ask for, by the list in its source.
  SoundLibrary lib;
  std::string error;
  if (!g.pack_media().sounds.empty() && load_sound_library(g.pack_media().sounds, lib, error)) {
    const std::string text = read(source() / "include/requiem/sfx_ids.h");
    static const std::regex one(R"(([A-Z][A-Z0-9_]+)\s*=\s*(0x[0-9A-Fa-f]+))");
    int heard = 0;
    for (std::sregex_iterator it(text.begin(), text.end(), one), end; it != end; ++it) {
      const int id = int(std::stoul((*it)[2].str(), nullptr, 16));
      if (id >= 0x600 && id < 0x900 && !lib.effects.count(id)) fault("sounds", "the effect " + (*it)[1].str() + " (" + hex(id) + ") isn't in the import's list");
      else ++heard;
    }
    tell({Finding::Done, "sounds", "", 0, 0, heard, ""});
  } else fault("sounds", "the sound effects can't be read: " + error);

  // The animation sets asked for by a fixed name.
  std::set<std::string> names;
  static const std::regex asked_for(R"rx(sprite_bank(?:->|\.)find\("([a-z0-9_]+)"\))rx");
  std::error_code ec;
  for (const auto& f : fs::directory_iterator(source() / "src", ec)) {
    if (f.path().extension() != ".cpp") continue;
    const std::string text = read(f.path());
    for (std::sregex_iterator it(text.begin(), text.end(), asked_for), end; it != end; ++it) names.insert((*it)[1].str());
  }
  int sets = 0;
  if (const SpriteBank* bank = g.sprite_bank())
    for (const std::string& n : names)
      if (bank->find(n)) ++sets;
      else fault("pictures", "the animation set " + n + " isn't in the import");
  tell({Finding::Done, "pictures", "", 0, 0, sets, ""});
}

void check_asked(Game& g, const Asked& a, const Tell& tell) {
  // Drawn or played by the room as a whole (catacombs_scenery.h, chapel_sky.h,
  // hippogryph.h, cavern_scenery.h, render_keep_sky.cpp and others), not one
  // by one. The last two do nothing to see in the original either way: the
  // Clock Tower's bridge piece draws nothing, and the dream's sky is part of
  // render_dream.cpp's picture.
  static const std::set<std::string> elsewhere{"lava_glow", "lava_shadow", "spike_room_darkness", "spike_room_light", "spike_room_backdrop",
                                               "background_sky_land", "play_boss_music",
      "water_tint", "water_surface", "clouds", "bg_lightning", "ow_rain_ends", "transp_water", "tower_exit", "spikes", "purple_brick_bg",
      "far_falls", "cavern_window", "bg_column_parallax", "background_bushes", "warp", "keep_clouds", "waterfall_roar", "background_trees", "lava",
      "room_exit", "distant_shelves", "cavern_background_lossoth", "succubus_prize", "stained_glass_background", "stained_glass", "pouring_water",
      "pour_spray", "pour_bubbles", "near_fall", "great_fall_spray", "great_fall_mist", "great_fall_lip", "great_fall_bubbles", "great_fall",
      "front_falls", "dist_bg_trees", "dark_passage", "current_foam", "clock_tower_3d", "cavern_background_discus_lord", "castle_warp_trigger",
      "bg_shadow", "bg_furniture", "bg_bookcase", "background_pine_trees", "3d_house_spawner", "bridge_background_piece", "dream_sky"};
  std::set<std::string> unknown = g.unknown_objects();
  unknown.insert(a.unknown.begin(), a.unknown.end());
  for (const std::string& u : unknown) {
    const size_t c = u.find(':');
    const std::string id = u.substr(0, c), name = u.substr(c + 1);
    if (elsewhere.count(name)) continue;
    int x = 0, y = 0;
    if (const int k = find_room(g, id); k >= 0)
      for (const Room::Object& o : g.world_room(k).objects)
        if (o.name == name) { x = o.x; y = o.y; break; }
    tell({name.compare(0, 5, "type_") == 0 || name.compare(0, 2, "0x") == 0 ? Finding::Fault : Finding::Look, "objects", id, x, y, 1, "nothing in the engine brings the room's \"" + name + "\" to life"});
  }
  SoundLibrary lib;
  std::string error;
  if (!g.pack_media().sounds.empty() && load_sound_library(g.pack_media().sounds, lib, error)) {
    add_own_sounds(g.pack_media().effects, lib);
    int good = 0;
    for (const auto& [stage, id] : a.sounds) {
      if (id < 0x100 || id >= 0xF000) continue;  // a command to the mixer
      Mixer m;
      if (m.play(lib, id, stage)) ++good;
      else tell({Finding::Fault, "sounds", stage, 0, 0, 1, "the effect " + hex(id) + " was asked for and can't be played from the import"});
    }
    tell({Finding::Done, "sounds", "", 0, 0, good, ""});
  }
  MusicLibrary songs;
  if (!g.pack_media().music.empty() && load_music_library(g.pack_media().music, songs, error)) {
    int good = 0;
    for (const auto& [stage, id] : a.music) {
      if (id == 0x2FF) continue;  // the original's own number for none
      bool ok;
      if (id >= 0x300) {
        MusicTrack first, loop;
        ok = load_music(songs, id, first, loop);
      } else ok = lib.sequences.count(id) != 0;
      if (ok) ++good;
      else tell({Finding::Fault, "music", stage, 0, 0, 1, "the song " + hex(id) + " isn't in the import"});
    }
    tell({Finding::Done, "music", "", 0, 0, good, ""});
  }
  if (const SpriteMisses* m = SpriteMisses::noting; m && g.sprite_bank() && !g.sprite_bank()->empty()) {
    const SpriteBank& bank = *g.sprite_bank();
    // (Copies of a set by graphics bank, the player's own set, which is kept
    // another way, and pictures that only some stages have: the drawing looks
    // whether they are there.)
    static const std::regex by_bank(R"(_b\d+$|^dra0$|_chain$|_sky_strip$|_water$)");
    for (const std::string& n : m->sets) {
      if (std::regex_search(n, by_bank) || g.enemy_defs().count(n) || n.empty()) continue;  // (the usual set does as well)
      if (bank.sets.count(n)) continue;
      tell({Finding::Look, "pictures", "", 0, 0, 1, "the animation set " + n + " was asked for and isn't in the import"});
    }
    std::map<const void*, std::string> names;
    for (const auto& [n, s] : bank.sets) names[&s] = n;
    for (const auto& [set, frame] : m->frames)
      // (A picture that is there but empty is one the original leaves empty.)
      if (names.count(set) && size_t(frame) >= static_cast<const SpriteSet*>(set)->frames.size()) tell({Finding::Look, "pictures", "", 0, 0, 1, "picture " + std::to_string(frame) + " of the set " + names[set] + " was asked for and isn't in the import"});
  }
}

}  // namespace rq::play
