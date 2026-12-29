#pragma once
// Save files and the front end's settings. The original kept 15 blocks on
// each of two memory cards; Requiem keeps the same 30 places ("slots",
// card * 15 + block) as files in a folder the platform chooses
// (slot_00.sav .. slot_29.sav), plus settings.txt.
//
// A save holds what the game needs to carry on: the name and icon picked at
// the start, Alucard's status (level, stats, equipment, inventory, play
// time), the relics, what the castle's mechanisms have opened, the castle
// map's explored squares, whether Death has taken the gear, and where the
// game was saved (empty for a file made from the menu and not yet saved in
// a save room: it starts a new game). Text, one "key value" a line.
#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "requiem/button_setup.h"
#include "requiem/castle_map.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/player.h"
#include "requiem/status.h"

namespace rq {

constexpr int kSaveSlots = 30, kSlotsPerCard = 15, kNameLength = 8;

struct SaveData {
  int version = 1;
  std::string name;      // up to 8 letters, as typed
  int icon = 0;          // the memory card icon (0-15)
  // The original's endGameFlags: kCleared once this file's game has been
  // finished, kReplay on a file made while there was such a file. Either opens
  // the time attack, the librarian's sound test and his whole stock.
  enum Mark : int { kCleared = 1, kReplay = 2 };
  int mark = 0;
  Status status;
  Relics relics;
  CastleFlags castle;    // the trapdoor flag isn't kept (the original forgets it with the stage)
  CastleMap map;
  std::set<std::string> taken;  // placed items gone for good ("room:object"); older saves have none
  bool robbed = false;
  bool castle_turned_on = false;
  bool opening_done = false;
  bool cloak_lining = false;            // the Reverse Cloak's lining shown
  std::array<int, 6> cloak_colours{};   // Joseph's Cloak (MenuSettings)
  ButtonSetup buttons;                  // which button does what; older saves have none
  // The pause menu's other System settings (MenuSettings); likewise.
  std::array<int, 3> window_color{{0, 0, 8}};
  bool mono = false, debug_info = false;
  std::array<int, 11> equip_order{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}};
  // Where it was saved: a room id ("no3_05") and Alucard's position there.
  std::string room;
  int x = 0, y = 0;
  bool facing_left = false;
};

std::string save_to_text(const SaveData& s);
bool save_from_text(const std::string& text, SaveData& out, std::string& error);

// The settings the front end's options change.
struct FrontSettings {
  int music = 10, sound = 10;  // 0-10
  // The picture's shape: fit to the window (as wide as it is), 16:9 or 4:3.
  enum Shape : int { Fit = 0, Wide = 1, Classic = 2 };
  int shape = Fit;
};

class SaveStore {
 public:
  SaveStore() = default;
  explicit SaveStore(std::string dir) : dir_(std::move(dir)) {}
  const std::string& dir() const { return dir_; }
  bool usable() const { return !dir_.empty(); }
  // Rereads the folder: which slots hold a save.
  void scan();
  bool has(int slot) const { return slot >= 0 && slot < kSaveSlots && slots_[size_t(slot)].has_value(); }
  bool any() const;
  // Whether any file has been finished (or came after one that was).
  bool any_marked() const;
  // Marks a file as finished, as it was last saved: what has been done since
  // is not kept, as in the original. False if there is no such file.
  bool mark_cleared(int slot, std::string& error);
  const SaveData* get(int slot) const { return has(slot) ? &*slots_[size_t(slot)] : nullptr; }
  bool write(int slot, const SaveData& s, std::string& error);
  // A block whose file is there but can't be read (damaged, or not ours):
  // nothing is written over it.
  bool unreadable(int slot) const { return slot >= 0 && slot < kSaveSlots && unreadable_[size_t(slot)]; }
  // The file menu's work on whole files (save_files.cpp). Each leaves
  // everything as it was when it fails. The files' text is carried over as
  // it stands, so lines a later version wrote aren't lost.
  bool rename(int slot, const std::string& name, std::string& error);
  bool copy(int from, int to, std::string& error);  // over what is there: the menu asks first
  bool erase(int slot, std::string& error);         // for good: likewise
  FrontSettings load_settings() const;
  bool save_settings(const FrontSettings& s) const;
  // For tests: a slot's save without touching the disk.
  void put(int slot, const SaveData& s) { if (slot >= 0 && slot < kSaveSlots) slots_[size_t(slot)] = s; }

 private:
  std::string path(int slot) const;
  std::string dir_;
  std::array<std::optional<SaveData>, kSaveSlots> slots_{};
  std::array<bool, kSaveSlots> unreadable_{};
};

}  // namespace rq
