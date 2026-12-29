#pragma once
// The front end: the title screen, then Requiem's own file menu in the
// original's style (decomp src/st/sel: title.c, select.c, utils.c).
//
// - Logo (320 px wide): the maker's short film from your disc (movie.h;
//   LOGO15XA.STR), as the game starts and again after an ending's credits
//   (show_logo). Start, Cross or Circle ends it; without it, the title.
// - Title (512 px wide, as the original's): the background and logo fade in
//   over 16 frames; "press start button" blinks (hidden 16 frames in 64);
//   the logo's shimmer runs the original's little state machine. No music.
//   Start plays the original's slam and fades out over 16 frames. Shown
//   4:3 as on a television; with "fit to screen" its background is zoomed
//   to cover the picture. Touch only: "tap to start", and a tap starts.
// - The menus (384 px wide, as the original's) play "Prayer" and are
//   lettered in the name-entry screen's 16 x 16 font (lowercase, & ! - . '
//   ? and space; digits from the menu's 8 x 8 digits, doubled). The main
//   menu offers new file, load file, rename, copy and erase file (greyed
//   while there are no saves) and options.
// - New file / load file: the original's memory-card screen, two cards of
//   15 blocks (3 x 5), the selected block pulsing, a save's icon animating
//   (three frames, 10 frames each), the summary window for the selected
//   save: with "Clear" once its game has been finished, or "Replay" for a file
//   made after one that was. New file takes an empty block, then the name entry: the original's
//   8 x 4 letter grid and 8-letter field (blank: "alucard"); a random icon
//   of the 16 is given to the save. Load file takes a block with a save.
// - Rename, copy and erase file (front_end_files.cpp): the same cards. Rename
//   opens the name entry (a blank name, or Select, changes nothing). Copy asks
//   where to, the chosen save's summary above, and asks again before it goes
//   over another file. Erase always asks first. Each says how it went.
// - Options: music and sound volume (0-10) and the aspect ratio (fit to
//   screen, 16:9, 4:3).
//
// What the cursor is on has a glowing gold frame in all of these menus, and
// what it isn't on is dimmer: the blocks by half, as the original's. The place
// in the name being typed has only the original's own blinking cursor.
//
// Buttons as the original's US release: Cross (BTN_JUMP) or Start decide,
// Triangle (BTN_BACKDASH) goes back; R1/L1 (BTN_BAT/BTN_MIST) move the name
// field's cursor; on the cards either of them, L2 or R2 goes to the other
// card. A keyboard can also type the name (type_char).
#include <cstdint>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/menu_graphics.h"
#include "requiem/movie.h"
#include "requiem/save.h"

namespace rq {

struct SpriteBank;

class FrontEnd {
 public:
  enum class Screen : uint8_t { Title, Menu, Grid, Name, Options, Logo, Files };
  // The main menu's rows.
  enum Row : int { NEW_FILE, LOAD_FILE, RENAME_FILE, COPY_FILE, ERASE_FILE, OPTIONS, ROWS };
  // Where renaming, copying or erasing has got to (Screen::Files).
  enum class FileStep : uint8_t { Pick, Where, AskOver, AskErase, Done, Failed };
  enum class Action : uint8_t { None, NewGame, LoadGame, SettingsChanged };
  static constexpr int kTitleWidth = 512, kMenuWidth = 384;
  static constexpr int kLogoWidth = 320;
  static constexpr int MU_PRAYER = 0x332, kLogoSound = 0x602;  // (ending.json, "films")

  FrontEnd(SaveStore* saves, FrontSettings* settings, uint32_t seed = 1);

  // One frame. Sounds started go into `sounds` (effect ids).
  Action step(uint16_t held, std::vector<int>& sounds);
  // A key typed on a keyboard while the name is being entered: a letter or
  // one of the font's marks, '\b' to rub out, '\n' to finish.
  void type_char(char c, std::vector<int>& sounds);

  Screen screen() const { return screen_; }
  // No controller, only the touch screen: the title says "tap to start"
  // (its own letters, taken from "press start button").
  void set_tap_to_start(bool on) { tap_ = on; }
  // "Fit to screen": the title's background zoomed to cover the whole
  // picture (else the whole of it is shown, bars at the sides).
  void set_cover_title(bool on) { cover_ = on; }
  // After a game over: the menu opens on load file, and that on this block.
  void offer(int slot) { offered_ = saves_ && saves_->has(slot) ? slot : -1; }
  // Plays the logo before the title (nothing if it holds no pictures).
  void show_logo(Movie film);
  int music() const;                 // 0, MU_PRAYER or the logo's own sound
  int canvas_width() const { return screen_ == Screen::Title ? kTitleWidth : screen_ == Screen::Logo ? kLogoWidth : kMenuWidth; }
  // Draws the screen into fb, its picture centred across the width.
  void draw(Framebuffer& fb, const MenuGraphics* g, const SpriteBank* bank) const;

  // After NewGame / LoadGame: the slot, and for a new game the name and icon.
  int slot() const { return slot_; }
  const std::string& name() const { return chosen_name_; }
  int icon() const { return icon_; }
  // Read by tests.
  int cursor() const { return cursor_; }
  int grid_cursor() const { return grid_; }
  bool loading() const { return load_; }
  Row task() const { return task_; }
  FileStep file_step() const { return file_step_; }
  int source() const { return source_; }
  const std::string& name_field() const { return name_; }

  // The text font's characters, in the font picture's order (a-z, & ! - . ' ?).
  static int glyph_of(char c);

 private:
  uint32_t rand();
  void go(Screen s);
  void sound(std::vector<int>& sounds, int id) { sounds.push_back(id); }
  Action step_title(uint16_t pressed, std::vector<int>& sounds);
  Action step_menu(uint16_t pressed, std::vector<int>& sounds);
  Action step_grid(uint16_t pressed, std::vector<int>& sounds);
  Action step_name(uint16_t pressed, std::vector<int>& sounds);
  Action step_options(uint16_t pressed, std::vector<int>& sounds);
  bool any_save() const { return saves_ && saves_->any(); }
  void move_on_cards(uint16_t pressed, std::vector<int>& sounds);
  // Renaming, copying and erasing (front_end_files.cpp).
  void open_files(Row task);
  void step_files(uint16_t pressed, std::vector<int>& sounds);
  void file_result(bool ok);
  void leave_name();  // out of the name entry, nothing done
  void finish_rename(std::vector<int>& sounds);
  void put_char(char c, std::vector<int>& sounds);
  Action finish_name(std::vector<int>& sounds);
  void step_shine();

  void draw_title(Framebuffer& fb, const MenuGraphics& g, int ox) const;
  void draw_title_words(Framebuffer& fb, const MenuGraphics& g, bool shimmer) const;
  void draw_menus(Framebuffer& fb, const MenuGraphics* g, const SpriteBank* bank, int ox) const;
  // The summary window for a block, `down` pixels below its usual place.
  void draw_summary(Framebuffer& fb, const MenuGraphics* g, const SpriteBank* bank, int ox, int slot, int down) const;
  void draw_file_words(Framebuffer& fb, const MenuGraphics* g, const SpriteBank* bank, int ox) const;

  SaveStore* saves_;
  FrontSettings* settings_;
  uint32_t seed_;
  Screen screen_ = Screen::Title;
  uint32_t timer_ = 0;     // frames on this screen
  int step_ = 0;           // a screen's own steps (fading in, idle, fading out)
  int fade_ = 0;           // title: brightness 0-128; menus: black mask 0-255
  int cursor_ = 0;         // main menu / options row
  int grid_ = 0;           // the selected block (card * 15 + block)
  bool load_ = false;      // the grid is for loading
  Row task_ = NEW_FILE;    // RENAME_FILE, COPY_FILE or ERASE_FILE while one goes on
  FileStep file_step_ = FileStep::Pick;
  int source_ = -1;        // the block being copied
  bool tap_ = false, cover_ = false;
  std::string name_ = std::string(kNameLength, ' ');
  int name_pos_ = 0, letter_ = 0;  // field position, grid letter (row * 8 + column)
  int slot_ = -1, icon_ = 0;
  int offered_ = -1;       // the save last played, after a game over
  std::string chosen_name_;
  Action pending_ = Action::None;  // after the fade-out
  bool leaving_ = false;           // fading out of the menus
  uint16_t prev_held_ = 0;
  int repeat_[16]{};
  // The logo's shimmer: its state, frames left, and the picture (0-3).
  int shine_state_ = 0, shine_count_ = 0, shine_pic_ = 0;
  Movie logo_;
};

}  // namespace rq
