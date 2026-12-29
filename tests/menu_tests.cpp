// Checks of the file menu's renaming, copying and erasing (save_files.cpp,
// front_end_files.cpp), the pause menu's button settings (button_setup.h) and
// the Relics page's lamps (menu.h). Made-up saves in a temporary folder and
// made-up pictures; no game data.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "requiem/button_setup.h"
#include "requiem/framebuffer.h"
#include "requiem/front_end.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/menu.h"
#include "requiem/save.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"

using namespace rq;
namespace fs = std::filesystem;
using Screen = FrontEnd::Screen;
using FileStep = FrontEnd::FileStep;

static int g_failures = 0;
#define CHECK(cond, ...)                                          \
  do {                                                            \
    if (!(cond)) {                                                \
      ++g_failures;                                               \
      std::printf("FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); \
      std::printf(__VA_ARGS__);                                   \
      std::printf("\n");                                          \
    }                                                             \
  } while (0)

// A folder of its own, gone again afterwards.
struct Folder {
  fs::path at;
  explicit Folder(const char* name) : at(fs::temp_directory_path() / name) {
    fs::remove_all(at);
    fs::create_directories(at);
  }
  ~Folder() { fs::remove_all(at); }
  fs::path file(int slot) const {
    char n[24];
    std::snprintf(n, sizeof n, "slot_%02d.sav", slot);
    return at / n;
  }
  std::string text(int slot) const {
    std::ifstream f(file(slot), std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
  }
  void put(int slot, const std::string& text) const { std::ofstream(file(slot), std::ios::binary) << text; }
  int files() const {
    int n = 0;
    for (const auto& e : fs::directory_iterator(at)) n += e.is_regular_file();
    return n;
  }
};

static SaveData made_up(const char* name, int gold) {
  SaveData s;
  s.name = name;
  s.status.gold = gold;
  s.map.explore(3, 4);
  s.room = "t_hall";
  return s;
}

// --- which button does what -------------------------------------------------

static void test_button_setup() {
  using B = ButtonSetup;
  B b;
  CHECK(b.usual() && b.complete(), "as the game starts");
  const uint16_t all = BTN_ATTACK | BTN_ATTACK2 | BTN_JUMP | BTN_BACKDASH | BTN_WOLF | BTN_MIST | BTN_BAT;
  for (int bit = 0; bit < 13; ++bit) CHECK(b.apply(uint16_t(1 << bit)) == 1 << bit, "button %d as it was", bit);
  CHECK(b.apply(BTN_L2) == 0 && b.apply(all | BTN_L2 | BTN_LEFT) == (all | BTN_LEFT), "L2 does nothing");
  std::swap(b.button[B::JUMP], b.button[B::RIGHT_HAND]);  // jump with Square, strike with Cross
  CHECK(!b.usual() && b.complete(), "two changed places");
  CHECK(b.apply(BTN_ATTACK) == BTN_JUMP && b.apply(BTN_JUMP | BTN_UP | BTN_START) == (BTN_ATTACK | BTN_UP | BTN_START),
        "each does the other's; directions and Start are left alone");
  b.button[B::MIST] = B::L2;
  CHECK(b.complete() && b.apply(BTN_L2) == BTN_MIST && b.apply(BTN_MIST) == 0, "mist on L2, L1 free");
  b.button[B::BAT] = B::L2;
  CHECK(!b.complete(), "two on one button");
}

static void test_buttons_in_a_save() {
  SaveData s = made_up("maria", 5), r;
  std::string err;
  CHECK(save_to_text(s).find("buttons") == std::string::npos, "nothing written while nothing is changed");
  CHECK(save_from_text(save_to_text(s), r, err) && r.buttons.usual(), "an older save: the usual buttons");
  s.buttons.button = {{2, 1, 0, 3, 7, 5, 6}};
  CHECK(save_from_text(save_to_text(s), r, err) && r.buttons.button == s.buttons.button, "kept");
  for (const char* bad : {"buttons 1 1 2 3 4 5 6\n", "buttons 0 1 2\n", "buttons 0 1 2 3 4 5 99\n", "buttons what\n"})
    CHECK(save_from_text(save_to_text(made_up("a", 7)) + bad, r, err) && r.buttons.usual() && r.status.gold == 7,
          "a spoilt line costs only the settings: %s", bad);
}

// The System page's other settings: in the save, and out of it again.
static void test_settings_in_a_save() {
  SaveData s = made_up("maria", 5), r;
  std::string err;
  const std::string plain = save_to_text(s);
  for (const char* key : {"window_color", "mono", "equip_order"})
    CHECK(plain.find(key) == std::string::npos, "%s isn't written while it is as the game starts", key);
  CHECK(save_from_text(plain, r, err) && r.window_color == MenuSettings{}.window_color && !r.mono &&
        r.equip_order == MenuSettings{}.equip_order, "an older save has the usual ones");
  s.window_color = {{15, 0, 3}};
  s.mono = true;
  s.equip_order = {{4, 0, 1, 2, 3, 10, 9, 8, 7, 6, 5}};
  CHECK(save_from_text(save_to_text(s), r, err) && r.window_color == s.window_color && r.mono && r.equip_order == s.equip_order,
        "kept");
  s.window_color = {{0, 0, 0}};
  CHECK(save_from_text(save_to_text(s), r, err) && r.window_color == s.window_color, "black too");
  for (const char* bad : {"equip_order 0 0 1 2 3 4 5 6 7 8 9\n", "equip_order 1 2\n", "equip_order 0 1 2 3 4 5 6 7 8 9 99\n",
                          "window_color 1\n", "mono x\n"})
    CHECK(save_from_text(plain + bad, r, err) && r.equip_order == MenuSettings{}.equip_order &&
          r.window_color == MenuSettings{}.window_color && !r.mono && r.status.gold == 5, "a spoilt line costs only itself: %s", bad);
  CHECK(save_from_text(plain + "window_color 99 -3 5\n", r, err) && r.window_color == (std::array<int, 3>{{15, 0, 5}}), "in range");
}

// --- the files --------------------------------------------------------------

static void test_store() {
  const Folder dir("requiem_test_store");
  std::string err;
  // With a line from some later version, and Windows line ends in the second.
  dir.put(0, save_to_text(made_up("alucard", 100)) + "from_the_future 1 2 3\n");
  std::string dos;
  for (char c : save_to_text(made_up("maria", 200))) dos += c == '\n' ? std::string("\r\n") : std::string(1, c);
  dir.put(1, dos);
  dir.put(7, "somebody else's file\n");
  SaveStore st(dir.at.string());
  st.scan();
  CHECK(st.has(0) && st.has(1) && !st.has(7) && st.unreadable(7) && !st.unreadable(0) && !st.unreadable(2), "read");

  const std::string before = dir.text(0);
  CHECK(st.rename(0, "richter", err) && st.get(0)->name == "richter" && st.get(0)->status.gold == 100, "%s", err.c_str());
  std::string wanted = before;
  wanted.replace(wanted.find("name alucard"), 12, "name richter");
  CHECK(dir.text(0) == wanted, "only the name's line is another");
  CHECK(st.rename(1, "annette!x", err) && st.get(1)->name == "annette!", "eight letters");
  CHECK(dir.text(1).find("name annette!\r\n") != std::string::npos, "its line ends kept");
  CHECK(!st.rename(2, "x", err) && !st.rename(7, "x", err) && !st.rename(-1, "x", err), "nothing there to rename");

  CHECK(st.copy(0, 20, err) && dir.text(20) == dir.text(0) && st.get(20)->name == "richter", "to the other card: %s", err.c_str());
  CHECK(dir.text(0) == wanted, "the first is untouched");
  CHECK(st.copy(1, 20, err) && dir.text(20) == dir.text(1) && st.get(20)->status.gold == 200, "over another");
  CHECK(!st.copy(0, 7, err) && dir.text(7) == "somebody else's file\n", "never over a file it can't read");
  CHECK(!st.copy(0, 0, err) && !st.copy(5, 6, err) && !st.copy(0, 30, err) && !st.copy(0, -1, err), "no such copy");

  CHECK(st.erase(20, err) && !st.has(20) && !fs::exists(dir.file(20)), "erased");
  CHECK(!st.erase(20, err) && !st.erase(7, err) && fs::exists(dir.file(7)), "nothing there to erase");
  CHECK(dir.files() == 3, "the others stand, and nothing is left lying about (%d)", dir.files());
  SaveStore again(dir.at.string());
  again.scan();
  CHECK(again.get(0)->name == "richter" && again.get(1)->name == "annette!" && !again.has(20), "as read afresh");

  // Failing: something in the way of the file being written.
  fs::create_directories(dir.at / "slot_00.sav.tmp" / "in the way");
  const std::string kept = dir.text(0);
  CHECK(!st.rename(0, "dracula", err) && !err.empty() && st.get(0)->name == "richter" && dir.text(0) == kept,
        "a rename that fails changes nothing");
  fs::create_directories(dir.at / "slot_03.sav.tmp" / "in the way");
  CHECK(!st.copy(0, 3, err) && !st.has(3) && !fs::exists(dir.file(3)), "nor a copy");
  fs::remove(dir.file(1));
  CHECK(!st.copy(1, 4, err) && !st.has(4), "the file went away meanwhile");
}

// --- the menu over them -----------------------------------------------------

struct Desk {
  Folder dir;
  SaveStore store;
  FrontSettings settings;
  std::vector<int> sounds;
  std::unique_ptr<FrontEnd> front;
  Desk(const char* folder, const std::vector<std::pair<int, SaveData>>& saves) : dir(folder), store(dir.at.string()) {
    std::string err;
    for (const auto& [slot, s] : saves) store.write(slot, s, err);
    store.scan();
    front = std::make_unique<FrontEnd>(&store, &settings, 5);
    wait(20);
    press(BTN_START);
    wait(40);
    CHECK(front->screen() == Screen::Menu, "the menu");
  }
  void wait(int n) { while (n--) front->step(0, sounds); }
  void press(uint16_t b) {
    sounds.clear();
    front->step(b, sounds);
    front->step(0, sounds);
  }
  bool heard(int id) const { return std::find(sounds.begin(), sounds.end(), id) != sounds.end(); }
  void choose(int row) {
    while (front->cursor() != row) press(BTN_DOWN);
    press(BTN_JUMP);
  }
  void type(const char* s) { for (; *s; ++s) front->type_char(*s, sounds); }
};

static void test_rename_from_the_menu() {
  Desk d("requiem_test_rename", {{4, made_up("alucard", 10)}});
  FrontEnd& f = *d.front;
  d.choose(FrontEnd::RENAME_FILE);
  CHECK(f.screen() == Screen::Files && f.file_step() == FileStep::Pick && f.grid_cursor() == 4, "on the file there is (%d)",
        f.grid_cursor());
  d.press(BTN_RIGHT);
  d.press(BTN_JUMP);
  CHECK(d.heard(sfx::UI_ERROR) && f.screen() == Screen::Files, "an empty block has no name");
  d.press(BTN_LEFT);
  d.press(BTN_JUMP);
  CHECK(f.screen() == Screen::Name && f.name_field() == "        ", "the name entry, blank");
  d.press(BTN_START);
  CHECK(f.screen() == Screen::Files && f.file_step() == FileStep::Pick && d.store.get(4)->name == "alucard",
        "left blank: nothing changed");
  d.press(BTN_JUMP);
  d.type("trevor");
  d.press(BTN_SELECT);
  CHECK(f.screen() == Screen::Files && d.store.get(4)->name == "alucard", "Select leaves it");
  d.press(BTN_JUMP);
  CHECK(f.name_field() == "        ", "blank again");
  d.press(BTN_BACKDASH);
  CHECK(f.screen() == Screen::Files, "and so does going back from a blank name");
  d.press(BTN_JUMP);
  d.type("trevor");
  d.press(BTN_START);
  CHECK(f.screen() == Screen::Files && f.file_step() == FileStep::Done && d.store.get(4)->name == "trevor", "renamed");
  CHECK(d.dir.text(4).find("name trevor\n") != std::string::npos && d.dir.files() == 1, "in the file too");
  d.press(BTN_BACKDASH);
  CHECK(f.file_step() == FileStep::Done, "it waits to be read");
  d.press(BTN_JUMP);
  CHECK(f.file_step() == FileStep::Pick, "and then another");
  d.press(BTN_BACKDASH);
  CHECK(f.screen() == Screen::Menu && f.cursor() == FrontEnd::RENAME_FILE, "back in the menu, on its row");
  // A new file's name entry still makes a new file.
  d.choose(FrontEnd::NEW_FILE);
  CHECK(f.screen() == Screen::Grid && f.grid_cursor() == 0, "new file");
  d.press(BTN_JUMP);
  d.type("sypha");
  d.press(BTN_SELECT);
  CHECK(f.screen() == Screen::Grid, "Select goes back to the cards");
  d.press(BTN_JUMP);
  d.type("sypha");
  FrontEnd::Action a = FrontEnd::Action::None;
  f.step(BTN_START, d.sounds);
  for (int k = 0; k < 30 && a == FrontEnd::Action::None; ++k) a = f.step(0, d.sounds);
  CHECK(a == FrontEnd::Action::NewGame && f.slot() == 0 && f.name() == "sypha" && d.store.get(4)->name == "trevor",
        "a new game, and the old file as it was");
}

static void test_copy_from_the_menu() {
  Desk d("requiem_test_copy", {{0, made_up("one", 1)}, {2, made_up("two", 2)}});
  FrontEnd& f = *d.front;
  d.choose(FrontEnd::COPY_FILE);
  d.press(BTN_JUMP);
  CHECK(f.file_step() == FileStep::Where && f.source() == 0, "the first one: where to?");
  d.press(BTN_JUMP);
  CHECK(d.heard(sfx::UI_ERROR) && f.file_step() == FileStep::Where, "not onto itself");
  d.press(BTN_RIGHT);
  d.press(BTN_JUMP);
  CHECK(f.file_step() == FileStep::Done && d.store.get(1)->name == "one" && d.dir.text(1) == d.dir.text(0), "to an empty block");
  d.press(BTN_JUMP);
  CHECK(f.file_step() == FileStep::Pick && f.source() == -1, "again");
  // Over another file: asked first.
  d.press(BTN_JUMP);
  d.press(BTN_RIGHT);
  const std::string two = d.dir.text(2);
  d.press(BTN_JUMP);
  CHECK(f.file_step() == FileStep::AskOver && d.dir.text(2) == two, "it asks (%d)", f.grid_cursor());
  d.press(BTN_BACKDASH);
  CHECK(f.file_step() == FileStep::Where && d.dir.text(2) == two && d.store.get(2)->name == "two", "no: nothing happened");
  d.press(BTN_RIGHT);
  d.press(BTN_LEFT);
  CHECK(f.grid_cursor() == 2, "still choosing where");
  d.press(BTN_JUMP);
  d.press(BTN_JUMP);
  CHECK(f.file_step() == FileStep::Done && d.dir.text(2) == d.dir.text(1) && d.store.get(2)->status.gold == 1, "yes: replaced");
  d.press(BTN_JUMP);
  d.press(BTN_JUMP);
  d.press(BTN_BACKDASH);
  CHECK(f.file_step() == FileStep::Pick && f.source() == -1 && f.screen() == Screen::Files, "back from where to which");
  CHECK(d.dir.files() == 3, "three files (%d)", d.dir.files());
  // A block with something it can't read is left alone, by a new file too.
  d.dir.put(3, "not a save\n");
  d.store.scan();
  d.press(BTN_JUMP);
  while (f.grid_cursor() != 5) d.press(BTN_UP);
  while (f.grid_cursor() != 3) d.press(BTN_LEFT);
  d.press(BTN_JUMP);
  CHECK(d.heard(sfx::UI_ERROR) && f.file_step() == FileStep::Where && d.dir.text(3) == "not a save\n", "used by something else");
  d.press(BTN_BACKDASH);
  d.press(BTN_BACKDASH);
  d.choose(FrontEnd::NEW_FILE);
  while (f.grid_cursor() != 3) d.press(BTN_LEFT);
  d.press(BTN_JUMP);
  CHECK(d.heard(sfx::UI_ERROR) && f.screen() == Screen::Grid, "nor does a new file go over it");
}

// A shoulder button goes to the other card and back, on every one of its screens.
static void test_shoulders_on_the_cards() {
  Desk d("requiem_test_shoulders", {{7, made_up("one", 1)}, {22, made_up("two", 2)}});
  FrontEnd& f = *d.front;
  const auto crosses = [&](const char* where) {
    const int from = f.grid_cursor(), to = (from + 15) % 30;
    for (uint16_t b : {BTN_MIST, BTN_BAT, BTN_WOLF, BTN_L2}) {
      d.press(b);
      CHECK(f.grid_cursor() == to && d.heard(sfx::UI_MP_FULL), "%s: across with %d (%d)", where, b, f.grid_cursor());
      d.press(b);
      CHECK(f.grid_cursor() == from, "%s: and back (%d)", where, f.grid_cursor());
    }
  };
  d.choose(FrontEnd::NEW_FILE);
  crosses("new file");
  d.press(BTN_BACKDASH);
  d.choose(FrontEnd::LOAD_FILE);
  crosses("load file");
  // Held, it goes across once.
  for (int k = 0; k < 60; ++k) f.step(BTN_BAT, d.sounds);
  f.step(0, d.sounds);
  CHECK(f.grid_cursor() == 22, "once (%d)", f.grid_cursor());
  d.press(BTN_BACKDASH);
  d.choose(FrontEnd::ERASE_FILE);
  crosses("which to erase");
  const int asked = f.grid_cursor();
  d.press(BTN_JUMP);
  d.press(BTN_BAT);
  CHECK(f.file_step() == FileStep::AskErase && f.grid_cursor() == asked, "not once it has asked");
  d.press(BTN_BACKDASH);
  d.press(BTN_BACKDASH);
  d.choose(FrontEnd::COPY_FILE);
  d.press(BTN_JUMP);
  crosses("where the copy goes");
}

static void test_failed_copy_from_the_menu() {
  Desk d("requiem_test_copy_fails", {{0, made_up("one", 1)}});
  fs::create_directories(d.dir.at / "slot_01.sav.tmp" / "in the way");
  d.choose(FrontEnd::COPY_FILE);
  d.press(BTN_JUMP);
  d.press(BTN_RIGHT);
  d.press(BTN_JUMP);
  CHECK(d.front->file_step() == FileStep::Failed && !d.store.has(1) && d.store.has(0), "it says so");
  d.press(BTN_JUMP);
  CHECK(d.front->file_step() == FileStep::Pick, "and goes on");
}

static void test_erase_from_the_menu() {
  Desk d("requiem_test_erase", {{1, made_up("one", 1)}, {16, made_up("two", 2)}});
  FrontEnd& f = *d.front;
  d.choose(FrontEnd::ERASE_FILE);
  CHECK(f.grid_cursor() == 1, "on the first");
  d.press(BTN_JUMP);
  CHECK(f.file_step() == FileStep::AskErase && d.dir.files() == 2, "it asks, and nothing is gone yet");
  d.wait(300);
  for (uint16_t b : {BTN_LEFT, BTN_RIGHT, BTN_UP, BTN_DOWN, BTN_ATTACK, BTN_SELECT}) d.press(b);
  CHECK(f.file_step() == FileStep::AskErase && f.grid_cursor() == 1 && d.dir.files() == 2, "waiting for a yes, on the same file");
  d.press(BTN_BACKDASH);
  CHECK(f.file_step() == FileStep::Pick && d.store.has(1) && d.dir.files() == 2, "no: it stays");
  // One long press picks it, and doesn't answer as well.
  for (int k = 0; k < 60; ++k) f.step(BTN_JUMP, d.sounds);
  f.step(0, d.sounds);
  CHECK(f.file_step() == FileStep::AskErase && d.dir.files() == 2, "holding the button isn't a yes");
  d.press(BTN_JUMP);
  CHECK(f.file_step() == FileStep::Done && !d.store.has(1) && !fs::exists(d.dir.file(1)) && fs::exists(d.dir.file(16)),
        "yes: that one, and only that one");
  d.press(BTN_JUMP);
  CHECK(f.screen() == Screen::Files && f.file_step() == FileStep::Pick, "there is another");
  while (f.grid_cursor() != 16) d.press(BTN_RIGHT);
  d.press(BTN_JUMP);
  d.press(BTN_JUMP);
  CHECK(d.dir.files() == 0, "the last");
  d.press(BTN_JUMP);
  CHECK(f.screen() == Screen::Menu && f.cursor() == FrontEnd::ERASE_FILE, "none left: the menu");
  for (int row : {FrontEnd::LOAD_FILE, FrontEnd::RENAME_FILE, FrontEnd::COPY_FILE, FrontEnd::ERASE_FILE}) {
    d.choose(row);
    CHECK(d.heard(sfx::UI_ERROR) && f.screen() == Screen::Menu, "row %d is greyed", row);
  }
}

// Every screen of it draws, on stand-ins, inside the picture.
static void test_files_drawn() {
  Desk d("requiem_test_drawn", {{0, made_up("one", 1)}, {1, made_up("two", 2)}});
  Framebuffer fb(384, 240), other(384, 240);
  const auto differs = [&] {
    d.front->draw(fb, nullptr, nullptr);
    int n = 0;
    for (int y = 0; y < 240; ++y)
      for (int x = 0; x < 384; ++x) n += fb.get(x, y) != other.get(x, y);
    other = fb;
    return n > 50;
  };
  CHECK(differs(), "the menu");
  d.choose(FrontEnd::COPY_FILE);
  CHECK(differs(), "which file");
  d.press(BTN_JUMP);
  CHECK(differs(), "where to");
  d.press(BTN_RIGHT);
  CHECK(differs(), "another block");
  d.press(BTN_JUMP);
  CHECK(differs(), "the question");
  d.press(BTN_JUMP);
  CHECK(differs(), "the answer");
}

// The name being typed, new or changed: each letter's row of 16 px starts 24 px
// down its window (48), its blinking cursor on the same row, and with the
// cursor's blink off nothing marks the place: no gold line.
static void test_the_name_on_its_line() {
  MenuGraphics g;
  const auto block = [](int w, int h, uint16_t c) {
    MenuImage m;
    m.w = w; m.h = h; m.colours = {0, c};
    m.index.assign(size_t(w * h), 1);
    return m;
  };
  g.images["menu_bg"] = block(384, 240, 0x7C00);     // blue
  g.images["font16"] = block(128, 80, 0x03E0);       // green
  g.images["text_cursor"] = block(15, 15, 0x001F);   // red
  Framebuffer fb(384, 240);
  for (const bool rename : {false, true}) {
    Desk d("requiem_test_name_line", {{0, made_up("one", 1)}});
    d.choose(rename ? FrontEnd::RENAME_FILE : FrontEnd::NEW_FILE);
    if (!rename) d.press(BTN_RIGHT);
    d.press(BTN_JUMP);
    CHECK(d.front->screen() == Screen::Name, "the name entry");
    d.press(BTN_JUMP);  // one letter; the cursor is on the second
    bool on = false, off = false;
    for (int t = 0; t < 64; ++t) {
      d.wait(1);
      d.front->draw(fb, &g, nullptr);
      int first = 999, last = -1, cursor_first = 999, cursor_last = -1, others = 0;
      for (int y = 40; y < 100; ++y)
        for (int x = 112; x < 272; ++x) {
          const uint32_t p = fb.get(x, y);
          const bool green_px = green(p) > 200 && red(p) < 50, red_px = red(p) > 200 && green(p) < 50;
          if (green_px && x < 144) { first = std::min(first, y); last = std::max(last, y); }
          if (red_px) { cursor_first = std::min(cursor_first, y); cursor_last = std::max(cursor_last, y); }
          if (!green_px && !red_px && blue(p) < 200) ++others;
        }
      CHECK(first == 72 && last == 87, "frame %d: the letter's rows are %d to %d", t, first, last);
      CHECK(others == 0, "frame %d: %d px of something else by the name", t, others);
      if (cursor_last >= 0) CHECK(cursor_first == 72 && cursor_last == 86, "frame %d: the cursor's rows are %d to %d", t, cursor_first, cursor_last);
      (cursor_last >= 0 ? on : off) = true;
    }
    CHECK(on && off, "the cursor blinks");
  }
}

// --- which one the cursor is on ----------------------------------------------

struct Box { int x, y, w, h; };
struct Colour { int r = 0, g = 0, b = 0; };
static int apart(Colour p, Colour q) { return std::abs(p.r - q.r) + std::abs(p.g - q.g) + std::abs(p.b - q.b); }
// The colour of a box's outline, two pixels thick, or of what is inside it.
static Colour colour_of(const Framebuffer& fb, Box b, bool inside = false) {
  Colour sum;
  int n = 0;
  for (int y = 0; y < b.h; ++y)
    for (int x = 0; x < b.w; ++x) {
      const bool edge = x < 2 || y < 2 || x >= b.w - 2 || y >= b.h - 2;
      if (edge == inside) continue;
      const uint32_t p = fb.get(b.x + x, b.y + y);
      sum.r += red(p); sum.g += green(p); sum.b += blue(p);
      ++n;
    }
  return {sum.r / n, sum.g / n, sum.b / n};
}

// Made-up pictures with the worst colours for it: one pale font whose glowing
// sets are the font's own colours, and a background nearly as pale.
static MenuGraphics pale_pictures() {
  MenuGraphics g;
  const auto grey = [](int v) { return uint16_t(v | v << 5 | v << 10); };
  const std::vector<uint16_t> colours = {0, grey(24)};
  const auto flat = [&](int w, int h, uint16_t c) {
    MenuImage m;
    m.w = w; m.h = h; m.colours = {0, c};
    m.index.assign(size_t(w * h), 1);
    return m;
  };
  g.images["menu_bg"] = flat(384, 240, grey(18));
  g.images["font16"] = flat(128, 80, grey(24));
  g.images["digits8"] = flat(80, 8, grey(24));
  g.images["block_free"] = flat(16, 16, grey(14));
  for (int i = 0; i < 16; ++i) g.images["icon" + std::to_string(i)] = flat(16, 48, grey(14));
  for (const char* p : {"font", "glow_a", "glow_b"}) g.palettes[p] = colours;
  return g;
}

// On every row, block and letter, at every moment of the glow: the chosen one
// stands out from all the others.
static void test_the_chosen_one_shows() {
  const MenuGraphics pale = pale_pictures();
  Framebuffer fb(384, 240);
  for (const MenuGraphics* g : {static_cast<const MenuGraphics*>(nullptr), &pale}) {
    const char* art = g ? "pale pictures" : "stand-ins";
    const auto check = [&](Desk& d, const std::vector<Box>& boxes, int chosen, const char* where) {
      int least = 999;
      for (int t = 0; t < 32; ++t) {
        d.wait(1);
        d.front->draw(fb, g, nullptr);
        const Colour on = colour_of(fb, boxes[size_t(chosen)]);
        for (int i = 0; i < int(boxes.size()); ++i)
          if (i != chosen) least = std::min(least, apart(on, colour_of(fb, boxes[size_t(i)])));
      }
      CHECK(least >= 150, "%s, %s, number %d: only %d apart from another", art, where, chosen, least);
    };
    const int widths[] = {8, 9, 11, 9, 10, 7};  // letters in each row's words
    std::vector<Box> rows, blocks, letters;
    for (int i = 0; i < FrontEnd::ROWS; ++i) rows.push_back({24 + i * 24, 89 + i * 22, widths[i] * 16 + 16, 22});
    for (int i = 0; i < kSaveSlots; ++i) blocks.push_back({30 + i % 15 % 3 * 24 + i / 15 * 256, 142 - i % 15 / 3 * 16, 20, 20});
    for (int i = 0; i < 32; ++i) letters.push_back({68 + i % 8 * 32, 109 + i / 8 * 24, 24, 22});
    const std::vector<Box> settings = {{72, 89, 240, 22}, {72, 117, 240, 22}, {48, 155, 320, 50}};
    for (bool saves : {false, true}) {  // without any, four rows are greyed: the cursor still shows on them
      Desk d("requiem_test_chosen", saves ? std::vector<std::pair<int, SaveData>>{{0, made_up("one", 1)}, {4, made_up("two", 2)}}
                                          : std::vector<std::pair<int, SaveData>>{});
      for (int i = 0; i < FrontEnd::ROWS; ++i) {
        check(d, rows, d.front->cursor(), saves ? "the menu" : "the menu without files");
        d.press(BTN_DOWN);
      }
      d.choose(FrontEnd::OPTIONS);
      for (int i = 0; i < 3; ++i) { check(d, settings, i, "options"); d.press(BTN_DOWN); }
      d.press(BTN_BACKDASH);
      d.choose(FrontEnd::NEW_FILE);
      for (int i = 0; i < 15; ++i) {  // three across, then up a row
        check(d, blocks, d.front->grid_cursor(), "the cards");
        d.press(i % 6 == 5 ? BTN_UP : BTN_RIGHT);
      }
      while (d.store.has(d.front->grid_cursor())) d.press(BTN_RIGHT);
      d.press(BTN_JUMP);
      CHECK(d.front->screen() == Screen::Name, "the name entry");
      for (int i = 0; i < 32; ++i) {
        check(d, letters, i, "the letters");
        d.press(BTN_RIGHT);
        if (i % 8 == 7) d.press(BTN_DOWN);
      }
      if (!saves) continue;
      d.press(BTN_BACKDASH);
      d.press(BTN_BACKDASH);
      for (int row : {FrontEnd::RENAME_FILE, FrontEnd::COPY_FILE, FrontEnd::ERASE_FILE}) {
        d.choose(row);
        check(d, blocks, d.front->grid_cursor(), "which file");
        if (row != FrontEnd::RENAME_FILE) {
          d.press(BTN_JUMP);
          check(d, blocks, d.front->grid_cursor(), "after the first question");
          d.press(BTN_BACKDASH);
        }
        d.press(BTN_BACKDASH);
      }
    }
  }
  // The blocks' own brightness, as the original's: the chosen one as it is or
  // up to twice as bright, the others half.
  Desk d("requiem_test_shades", {});
  d.choose(FrontEnd::NEW_FILE);
  for (int t = 0; t < 64; ++t) {
    d.wait(1);
    d.front->draw(fb, &pale, nullptr);
    const int on = colour_of(fb, {30, 142, 20, 20}, true).g, off = colour_of(fb, {54, 142, 20, 20}, true).g;
    CHECK(on >= 110 && on >= off * 19 / 10, "frame %d: %d against %d", t, on, off);
  }
}

// --- the pause menu ---------------------------------------------------------

static GameTableBase* table(const char* id) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) return t;
  std::printf("no table %s\n", id);
  std::exit(1);
}

static Room hall() {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 14; ++y) {
    std::string row(30, y >= 12 ? '#' : '.');
    if (y == 11) row[8] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  return r;
}

static void tap(Game& g, uint16_t b) { g.step(InputFrame{b}); g.step(InputFrame{0}); }
static void idle(Game& g, int n) { while (n--) g.step(InputFrame{0}); }

static void open_page(Game& g, int row, PauseMenu::Step page) {
  tap(g, BTN_START);
  idle(g, 20);
  while (g.menu().cursor_main != row) tap(g, BTN_DOWN);
  tap(g, BTN_JUMP);
  CHECK(g.menu().step() == page, "the page (%d)", int(g.menu().step()));
}
static bool jumps_with(Game& g, InputFrame in) {
  idle(g, 90);
  const auto y = g.player().y;
  for (int k = 0; k < 8; ++k) g.step(in);
  return g.player().y < y - fx_from_int(8);
}

static void test_choosing_buttons() {
  using B = ButtonSetup;
  Game g;
  g.set_room(hall());
  idle(g, 30);
  CHECK(jumps_with(g, InputFrame{BTN_JUMP}) && !jumps_with(g, InputFrame{BTN_ATTACK}), "Cross jumps");
  idle(g, 90);
  open_page(g, 3, PauseMenu::SYSTEM);
  tap(g, BTN_JUMP);
  CHECK(g.menu().step() == PauseMenu::SYSTEM_BUTTONS, "the button settings");
  const auto setup = [&]() -> const B& { return g.menu().settings.buttons; };
  tap(g, BTN_LEFT);
  CHECK(setup().button[B::RIGHT_HAND] == B::L2, "left of the first is the last");
  tap(g, BTN_RIGHT);
  tap(g, BTN_RIGHT);
  tap(g, BTN_RIGHT);
  CHECK(setup().button[B::RIGHT_HAND] == B::CROSS && !setup().complete(), "the right hand on Cross, where jump is");
  for (uint16_t b : {BTN_JUMP, BTN_BACKDASH, BTN_START}) {
    g.take_sound_events();
    tap(g, b);
    bool error = false;
    for (int id : g.take_sound_events()) error |= id == sfx::UI_ERROR;
    CHECK(error && g.menu().step() == PauseMenu::SYSTEM_BUTTONS, "two on one button: it can't be left (%d)", b);
  }
  tap(g, BTN_DOWN);
  tap(g, BTN_DOWN);
  tap(g, BTN_RIGHT);  // jump on past the triangle ...
  CHECK(g.menu().cursor_buttons == B::JUMP && setup().button[B::JUMP] == B::TRIANGLE, "the third row");
  for (int k = 0; k < 3; ++k) tap(g, BTN_LEFT);
  CHECK(setup().button[B::JUMP] == B::SQUARE && setup().complete(), "... and to Square");
  Framebuffer fb;
  g.render(fb);
  tap(g, BTN_JUMP);  // in the menu Cross still decides
  CHECK(g.menu().step() == PauseMenu::SYSTEM, "left");
  tap(g, BTN_START);
  idle(g, 60);
  CHECK(!g.paused(), "back in the game");
  CHECK(jumps_with(g, InputFrame{BTN_ATTACK}), "Square jumps now");
  idle(g, 90);
  CHECK(!jumps_with(g, InputFrame{BTN_JUMP}), "and Cross doesn't");
  CHECK(jumps_with(g, InputFrame{0, BTN_JUMP}), "the touch screen's jump button still jumps");
  idle(g, 90);
  CHECK(!jumps_with(g, InputFrame{0, BTN_ATTACK}), "and its sword is a sword");
  idle(g, 90);
  // Held as the menu closes, a button isn't pressed anew.
  tap(g, BTN_START);
  idle(g, 20);
  tap(g, BTN_BACKDASH);
  const auto y = g.player().y;
  for (int k = 0; k < 60; ++k) g.step(InputFrame{BTN_ATTACK});
  CHECK(!g.paused() && g.player().y == y, "no jump out of the menu");
  // Restarting the room keeps them; so does a save, and a load brings them back.
  g.restart_room();
  CHECK(setup().button[B::JUMP] == B::SQUARE, "a restart keeps them");
  const SaveData s = g.make_save();
  CHECK(s.buttons.button == setup().button, "in the save");
  Game other;
  other.set_room(hall());
  other.apply_save(s);
  CHECK(other.menu().settings.buttons.button == s.buttons.button, "and back out of it");
}

static void test_new_file_has_usual_buttons() {
  const Folder dir("requiem_test_new_buttons");
  SaveStore st(dir.at.string());
  SaveData s = made_up("one", 1);
  s.room.clear();
  s.buttons.button = {{2, 1, 0, 3, 4, 5, 6}};
  std::string err;
  st.write(0, s, err);
  Game g;
  g.set_room(hall());
  const auto start = [&](int row) {
    g.open_front_end(dir.at.string(), 3);
    idle(g, 20);
    tap(g, BTN_START);
    idle(g, 40);
    while (g.front_end()->cursor() != row) tap(g, BTN_DOWN);
    tap(g, BTN_JUMP);
    tap(g, BTN_JUMP);
    if (row == FrontEnd::NEW_FILE) tap(g, BTN_START);
    idle(g, 30);
    CHECK(!g.front_end_active(), "playing");
  };
  start(FrontEnd::LOAD_FILE);
  CHECK(g.menu().settings.buttons.button == s.buttons.button, "the file's own");
  start(FrontEnd::NEW_FILE);
  CHECK(g.save_slot() == 1 && g.menu().settings.buttons.usual(), "a new file starts with the usual ones");
  start(FrontEnd::LOAD_FILE);
  CHECK(g.save_slot() == 0 && g.menu().settings.buttons.button == s.buttons.button, "and the first still has its own");
}

// Two sittings: the settings chosen in the menu itself, the game saved, the
// program ended; started again and the file loaded.
static void test_settings_across_sittings() {
  const Folder dir("requiem_test_sittings");
  const auto front = [&](Game& g, int row) {
    g.open_front_end(dir.at.string(), 3);
    idle(g, 20);
    tap(g, BTN_START);
    idle(g, 40);
    while (g.front_end()->cursor() != row) tap(g, BTN_DOWN);
    tap(g, BTN_JUMP);
    tap(g, BTN_JUMP);
    if (row == FrontEnd::NEW_FILE) tap(g, BTN_START);
    idle(g, 60);
    CHECK(!g.front_end_active(), "playing");
  };
  MenuSettings chosen;
  {
    Game g;
    g.set_room(hall());
    front(g, FrontEnd::NEW_FILE);
    open_page(g, 3, PauseMenu::SYSTEM);
    const auto page = [&](int row, PauseMenu::Step step) {
      while (g.menu().cursor_settings != row) tap(g, BTN_DOWN);
      tap(g, BTN_JUMP);
      CHECK(g.menu().step() == step, "row %d", row);
    };
    page(3, PauseMenu::SYSTEM_WINDOW_COLOR);
    for (int k = 0; k < 5; ++k) tap(g, BTN_RIGHT);
    tap(g, BTN_JUMP);
    page(4, PauseMenu::SYSTEM_SOUND);
    tap(g, BTN_DOWN);
    tap(g, BTN_JUMP);
    page(0, PauseMenu::SYSTEM_BUTTONS);
    tap(g, BTN_LEFT);
    tap(g, BTN_JUMP);
    tap(g, BTN_BACKDASH);
    while (g.menu().cursor_main != 0) tap(g, BTN_UP);
    tap(g, BTN_JUMP);
    tap(g, BTN_ATTACK);
    CHECK(g.menu().step() == PauseMenu::EQUIP_SORT_STEP, "sorting (%d)", int(g.menu().step()));
    for (int k = 0; k < 4; ++k) tap(g, BTN_DOWN);
    tap(g, BTN_JUMP);
    tap(g, BTN_START);
    idle(g, 60);
    chosen = g.menu().settings;
    CHECK(chosen.window_color[0] == 5 && chosen.mono && chosen.equip_order[0] == 4 &&
          chosen.buttons.button[ButtonSetup::RIGHT_HAND] == ButtonSetup::L2, "all four chosen");
    std::string err;
    CHECK(g.save_game(err), "%s", err.c_str());
  }
  const auto same = [&](const MenuSettings& m) {
    return m.window_color == chosen.window_color && m.mono == chosen.mono && m.equip_order == chosen.equip_order &&
           m.buttons.button == chosen.buttons.button;
  };
  Game g;
  g.set_room(hall());
  CHECK(!same(g.menu().settings), "a fresh start of the program");
  front(g, FrontEnd::LOAD_FILE);
  CHECK(same(g.menu().settings), "as they were left");
  front(g, FrontEnd::NEW_FILE);
  CHECK(g.menu().settings.window_color == MenuSettings{}.window_color && !g.menu().settings.mono &&
        g.menu().settings.equip_order == MenuSettings{}.equip_order && g.menu().settings.buttons.usual(),
        "a new file starts with the usual ones");
}

// The Relics page with made-up lamps: a flat ON and a flat OFF, in colours
// that name the step of the pulse.
static void test_relic_lamps() {
  SpriteBank bank;
  SpriteSet& menu = bank.sets["menu"];
  menu.frames.resize(260);
  for (int on : {1, 0}) {
    SpriteSet::Part p;
    p.x = p.y = 0;
    p.w = 47;
    p.h = 15;
    p.palette = 0x1C8;
    p.index.assign(47 * 15, uint8_t(on ? 1 : 2));
    menu.frames[size_t(on ? 258 : 259)] = {p};
  }
  for (int k = 0; k < 7; ++k) {
    std::array<uint16_t, 16> c{};
    c[1] = uint16_t(16 + k * 2);         // ON: red, brighter by the step
    c[2] = uint16_t((16 + k * 2) << 5);  // OFF: green
    bank.palettes.palettes[0x1C8 + k] = c;
  }
  Status s;
  s.new_game();
  ItemDb db;
  Relics relics;
  relics.obtain(0);
  relics.obtain(1);
  *relics.by_number(0) = true;
  *relics.by_number(1) = false;
  PauseMenu m;
  std::vector<int> sounds;
  const auto step = [&](uint16_t b = 0) { m.update(b, b, s, db, relics, sounds); };
  m.open();
  for (int k = 0; k < 20; ++k) step();
  while (m.cursor_main != 2) step(BTN_DOWN);
  step(BTN_JUMP);
  for (int k = 0; k < 20; ++k) step();
  CHECK(m.step() == PauseMenu::RELIC, "the Relics page");
  Framebuffer fb(384, 240);
  const auto draw = [&] { m.draw(fb, &bank, s, db, relics, 0); };
  // A place's lamp: 12 in for the wider screen, 8 in, 34 down, 19 a line.
  const auto lamp = [&](int slot, int scroll) { return fb.get(12 + slot % 2 * 0xB0 + 8 + 20, 34 + slot / 2 * 19 + scroll + 6); };
  const auto is_red = [](uint32_t c) { return red(c) > 0 && green(c) == 0; };
  const auto is_green = [](uint32_t c) { return green(c) > 0 && red(c) == 0; };
  draw();
  CHECK(is_red(lamp(0, 0)), "lit");
  CHECK(is_green(lamp(1, 0)), "found and off");
  CHECK(is_green(lamp(2, 0)) && is_green(lamp(7, 0)), "a place with nothing in it has its lamp too");
  CHECK(green(lamp(1, 0)) == green(psx_rgb(16 << 5)) / 2, "away from the cursor it is half as bright");
  // The pulse: seven steps up and down in 72 frames, each for six (the top and
  // the bottom one too), and only under the cursor.
  std::vector<int> steps;
  for (int k = 0; k < 144; ++k) {
    const int at = (red(lamp(0, 0)) >> 3) - 16;
    if (steps.empty() || steps.back() != at) steps.push_back(at);
    step();
    draw();
    CHECK(green(lamp(1, 0)) == green(psx_rgb(16 << 5)) / 2, "the others keep still");
  }
  int rises = 0, top = 0, bottom = 99;
  for (size_t k = 0; k + 1 < steps.size(); ++k) {
    rises += steps[k + 1] > steps[k];
    CHECK(std::abs(steps[k + 1] - steps[k]) == 2, "one step at a time (%d to %d)", steps[k], steps[k + 1]);
    top = std::max(top, steps[k]);
    bottom = std::min(bottom, steps[k]);
  }
  CHECK(top == 12 && bottom == 0 && steps.size() >= 24 && steps.size() <= 25 && rises == 12, "two pulses (%zu steps, %d up)",
        steps.size(), rises);
  // Switching it.
  step(BTN_JUMP);
  draw();
  CHECK(is_green(lamp(0, 0)) && !*relics.by_number(0), "switched off");
  // Down to the last line: the page has moved 111 of its 120 pixels (13 lines
  // of 14), and the last line stands whole in the window.
  for (int k = 0; k < 13; ++k) step(BTN_DOWN);
  for (int k = 0; k < 60; ++k) step();
  draw();
  CHECK(m.cursor_relic == 26, "the last line (%d)", m.cursor_relic);
  CHECK(is_green(lamp(26, -111)) && green(lamp(26, -111)) >= green(psx_rgb(16 << 5)), "its lamp, bright");
  const int y = 34 + 13 * 19 - 111;
  CHECK(y + 16 < 194 && fb.get(12 + 8 + 100, y - 1) == rgb(0xC0, 0, 0) && fb.get(12 + 8 + 100, y - 2) != rgb(0xC0, 0, 0),
        "the cursor's bar at %d", y);
}

int main() {
  std::vector<long long> curve;
  for (int k = 0; k < 16; ++k) curve.push_back(k * 8);
  CHECK(table("menu.open_curve")->set(curve), "a made-up curve");
  test_button_setup();
  test_buttons_in_a_save();
  test_settings_in_a_save();
  test_store();
  test_rename_from_the_menu();
  test_copy_from_the_menu();
  test_shoulders_on_the_cards();
  test_failed_copy_from_the_menu();
  test_erase_from_the_menu();
  test_files_drawn();
  test_the_name_on_its_line();
  test_the_chosen_one_shows();
  test_choosing_buttons();
  test_new_file_has_usual_buttons();
  test_settings_across_sittings();
  test_relic_lamps();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("menu tests passed\n");
  return 0;
}
