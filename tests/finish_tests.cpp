// Checks of what a finished file opens and what is kept toward it, with
// made-up rooms, numbers and films: the six times that used to be lost, the
// mark on the save, the time attack's window, the librarian's sound test, the
// file names that change a new game, and the logo before the title.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/import_gfx.h"
#include "requiem/input.h"
#include "requiem/librarian.h"
#include "requiem/menu.h"
#include "requiem/movie.h"
#include "requiem/save.h"

using namespace rq;
namespace fs = std::filesystem;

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

static void run(Game& g, int frames, uint16_t held = 0) {
  for (int k = 0; k < frames; ++k) g.step(InputFrame{held});
}
static void press(Game& g, uint16_t b) { run(g, 2, b); run(g, 2); }

static GameTableBase* table(const char* id) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) return t;
  std::printf("no table %s\n", id);
  std::exit(1);
}

static fs::path scratch(const char* name) {
  const fs::path d = fs::temp_directory_path() / (std::string("requiem_finish_tests_") + name);
  fs::remove_all(d);
  fs::create_directories(d);
  return d;
}

static Room hall(const char* id = "t_00", const char* stage = "", int wide = 80, int high = 48) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < high; ++y) {
    std::string row(size_t(wide), y >= high - 2 ? '#' : '.');
    if (y == high - 3) row[8] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.id = id;
  r.stage = stage;
  return r;
}

static Room with(Room r, const char* object, int x, int y, int params = 0) {
  Room::Object o;
  o.name = object;
  o.x = x;
  o.y = y;
  o.params = params;
  r.objects.push_back(o);
  return r;
}

static uint32_t bits(int event) { return 1u << event; }

// ---- the six times ----

static bool kept(const Game& g, int event) { return g.status().recorded(event) && (g.status().bosses_met & bits(event)); }

// Beats the room's bosses once they have had a while; how many frames that
// took (-1: the event was never kept).
static int beaten(Game& g, int event, int wait) {
  run(g, wait);
  CHECK(!g.status().recorded(event), "event %d isn't kept while the fight is on", event);
  for (int k = 0; k < 3000; ++k) {
    if (k % 50 == 0) g.beat_everything();
    g.step(InputFrame{});
    if (!g.status().recorded(event)) continue;
    CHECK(std::abs(g.status().time_attack[size_t(event)] - int(g.status().frames)) <= 1, "event %d is kept at the play time", event);
    return k;
  }
  return -1;
}

// A cutscene file (RQCS 1) that only brings the librarian's guide in and lets
// him walk up to the desk.
static void write_guide_script(const fs::path& to) {
  std::vector<uint8_t> code(0x40, 0);
  const auto put = [&](size_t at, std::initializer_list<int> b) { for (int v : b) code[at++] = uint8_t(v); };
  put(0, {12, 0x80, 0, 2, 0, 17, 6, 16, 31, 0});                          // its events at 0x80180020, flag 6, wait for flag 31
  put(0x20, {0, 1, 0, 0, librarian::GUIDE_ID, 0, 0, 0, 0, 0xFF, 0xFF});  // the guide on the first frame
  std::ofstream f(to, std::ios::binary);
  const auto u = [&](uint32_t v, int bytes) { for (int k = 0; k < bytes; ++k) f.put(char(v >> (8 * k))); };
  f << "RQCS";
  u(1, 4); u(1, 4);
  u(0x80180000, 4); u(uint32_t(code.size()), 4);
  f.write(reinterpret_cast<const char*>(code.data()), long(code.size()));
  u(1, 2); u(0x80180000, 4);
  for (int k = 0; k < 4; ++k) u(0, 2);  // no portraits, speakers, sweep or lines
}

static void lost_times() {
  {  // Slogra and Gaibon, the second of them down
    Game g;
    g.set_world({with(hall("nz0_90", "nz0", 64, 32), "boss_fight_manager", 512, 300)}, 0);
    g.place_player(700, 440);
    CHECK(beaten(g, time_event::SLOGRA_GAIBON, 200) >= 0 && kept(g, time_event::SLOGRA_GAIBON) && g.castle_flags().lab_twins, "Slogra and Gaibon");
  }
  {  // Karasuman
    Game g;
    g.set_world({with(hall("nz1_90", "nz1", 16, 16), "boss_door_trigger", 128, 128)}, 0);
    CHECK(beaten(g, time_event::KARASUMAN, 200) >= 0 && kept(g, time_event::KARASUMAN) && g.castle_flags().nz1_karasuman, "Karasuman");
  }
  {  // the Lesser Demon
    Game g;
    g.set_world({with(hall("lib_90", "lib", 80, 45), "lib_id_41", 512, 640)}, 0);
    g.place_player(560, 640);
    CHECK(beaten(g, time_event::LESSER_DEMON, 200) >= 0 && kept(g, time_event::LESSER_DEMON) && g.castle_flags().lib_demon, "the Lesser Demon");
  }
  {  // the Hippogryph: as it falls, well before its prize
    Game g;
    g.set_world({with(hall("bo5_90", "bo5", 32, 14), "hippogryph", 256, 150)}, 0);
    g.place_player(200, 150);
    CHECK(beaten(g, time_event::HIPPOGRYPH, 200) >= 0 && kept(g, time_event::HIPPOGRYPH) && !g.castle_flags().has(UpperFlag::Hippogryph), "the Hippogryph");
  }
  {  // Death, once he has gone with the gear
    // His animations, made up: one picture for two frames, then the end; and
    // how long each stolen piece hangs in the air.
    std::vector<GameTableBase*> his;
    for (GameTableBase* t : game_tables())
      if (std::string(t->id()).rfind("death_encounter.", 0) == 0) his.push_back(t);
    for (GameTableBase* t : his) {
      const bool hold = std::string(t->id()) == "death_encounter.item_hold";
      std::vector<long long> v(t->ints(), hold ? 40 : 0);
      if (!hold) { v[0] = 2; v[1] = 1; }
      CHECK(t->set(v), "%s", t->id());
    }
    Game g;
    g.set_room(with(hall("t_90", "", 16, 14), "cutscene", 128, 64));
    int f = 0;
    for (; f < 4000 && !g.robbed(); ++f) {
      CHECK(!g.status().recorded(time_event::MET_DEATH), "not before");
      g.step(InputFrame{});
    }
    CHECK(g.robbed() && kept(g, time_event::MET_DEATH), "meeting Death (%d)", f);
    for (GameTableBase* t : his) t->set({});
  }
  {  // the librarian, the first time he stands at the desk
    const fs::path dir = scratch("guide");
    write_guide_script(dir / "lib_cutscene.bin");
    std::string err;
    CHECK(write_index_set((dir / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}}), "a pack has pictures");
    Game g;
    g.set_world({with(hall("lib_91", "lib", 16, 12), "librarian_chair", 40, 140)}, 0);
    CHECK(g.load_sprite_sets(dir.string(), err), "%s", err.c_str());
    g.place_player(246, 140);
    int f = 0;
    for (; f < 1000 && !g.castle_flags().met_librarian; ++f) {
      CHECK(!g.status().recorded(time_event::MET_LIBRARIAN), "not before");
      g.step(InputFrame{});
    }
    CHECK(g.castle_flags().met_librarian && kept(g, time_event::MET_LIBRARIAN), "meeting the librarian (%d)", f);
    const int first = g.status().time_attack[time_event::MET_LIBRARIAN];
    run(g, 100);
    CHECK(g.status().time_attack[time_event::MET_LIBRARIAN] == first, "only the first time counts");
    fs::remove_all(dir);
  }
}

// ---- the mark on the save ----

static void marks() {
  SaveData s, back;
  std::string err;
  s.name = "me";
  s.status.new_game();
  s.status.frames = 5000;
  s.status.record(time_event::MET_DEATH);
  const std::string plain = save_to_text(s);
  CHECK(plain.find("mark") == std::string::npos && save_from_text(plain, back, err) && !back.mark, "a file from before loads, unmarked: %s", err.c_str());
  s.mark = SaveData::kReplay;
  CHECK(save_from_text(save_to_text(s), back, err) && back.mark == SaveData::kReplay && back.status.time_attack == s.status.time_attack,
        "the mark and the times are kept: %s", err.c_str());
  CHECK(save_from_text(plain + "mark 255\n", back, err) && back.mark == 3 && !save_from_text(plain + "mark x\n", back, err), "only marks there are");

  const fs::path dir = scratch("marks");
  SaveStore store(dir.string());
  s.mark = 0;
  CHECK(store.write(3, s, err) && !store.any_marked(), "%s", err.c_str());
  CHECK(!store.mark_cleared(4, err) && !store.any_marked(), "no such file");
  CHECK(store.mark_cleared(3, err) && store.any_marked(), "%s", err.c_str());
  SaveStore again(dir.string());
  again.scan();
  CHECK(again.get(3) && again.get(3)->mark == SaveData::kCleared, "it is on the disk");
  SaveData same = *again.get(3);
  same.mark = 0;
  CHECK(save_to_text(same) == plain, "and nothing else has changed");
  fs::remove_all(dir);
  // None of the endings there are now finishes a file, as in the original.
  CHECK(!Ending::finishes(Ending::Kind::Worst) && !Ending::finishes(Ending::Kind::Bad) && !Ending::finishes(Ending::Kind::Freed), "they don't");
}

// ---- the names, and which files are marked, through the title screen ----

// Types a name for a new file in the first free block.
static void new_file(Game& g, const fs::path& saves, const char* name) {
  g.open_front_end(saves.string(), 7);
  run(g, 20);
  press(g, BTN_START);
  run(g, 40);
  if (g.front_end()->cursor() == 1) press(g, BTN_UP);
  press(g, BTN_JUMP);
  press(g, BTN_JUMP);
  CHECK(g.front_end()->screen() == FrontEnd::Screen::Name, "at the name");
  for (const char* c = name; *c; ++c) g.type_text(*c);
  press(g, BTN_START);
  run(g, 40);
  CHECK(!g.front_end_active(), "in the game");
}

static void names() {
  const fs::path dir = scratch("names");
  Game g;
  g.set_world({hall("t_90"), hall("t_91")}, 0);
  std::string err;
  const auto file = [&](int slot) { SaveStore s(dir.string()); s.scan(); return s.get(slot) ? *s.get(slot) : SaveData{}; };

  new_file(g, dir, "axearmor");
  Status usual;
  usual.new_game();
  CHECK(g.save_slot() == 0 && !g.save_mark() && !g.status().body_count[item::AXE_LORD_ARMOR] && g.status().stats_base == usual.stats_base,
        "the armor's name does nothing before a file is finished");
  new_file(g, dir, "X-X!V''Q");
  const Status& s = g.status();
  CHECK(s.stats_base == (std::array<int, 4>{1, 0, 0, 99}) && s.hp == 25 && s.hp_max == 25 && s.mp == 1 && s.mp_max == 1 && s.hearts == 5 &&
            s.hearts_max == 5 && s.equipment[slot::OTHER_2] == item::LAPIS_LAZULI && s.equipment[slot::HAND_1] == item::ALUCARD_SWORD,
        "all luck from the start (%d HP, %d luck)", s.hp_max, s.stats_base[stat::LCK]);
  CHECK(file(1).status.stats_base[stat::LCK] == 99 && file(1).status.equipment[slot::OTHER_2] == item::LAPIS_LAZULI, "and so in its file");
  new_file(g, dir, "x-x!v''");
  CHECK(g.status().stats_base == usual.stats_base && g.save_slot() == 2, "not with a letter missing");

  CHECK(g.saves().mark_cleared(2, err), "%s", err.c_str());
  new_file(g, dir, "axearmor");
  CHECK(g.save_mark() == SaveData::kReplay && g.status().body_count[item::AXE_LORD_ARMOR] == 1 && file(3).mark == SaveData::kReplay &&
            file(3).status.body_count[item::AXE_LORD_ARMOR] == 1,
        "once there is a finished file a new one is marked too, and the name gives the armor");
  new_file(g, dir, "plain");
  CHECK(g.save_mark() == SaveData::kReplay && !g.status().body_count[item::AXE_LORD_ARMOR], "any other name doesn't");
  g.apply_save(file(2));
  CHECK(g.save_mark() == SaveData::kCleared && g.make_save().mark == SaveData::kCleared, "a loaded file brings its own mark");
  g.apply_save(file(0));
  CHECK(!g.save_mark(), "or none");
  g.jump_to_room(1);
  g.apply_save(file(2));
  g.jump_to_room(0);
  CHECK(g.save_mark() == SaveData::kCleared, "changing rooms keeps it");

  // The file menu says so: something more is drawn for a marked file.
  Framebuffer a, b;
  SaveStore one(dir.string());
  one.scan();
  FrontSettings settings;
  const auto picture = [&](Framebuffer& fb) {
    FrontEnd f(&one, &settings, 1);
    std::vector<int> sounds;
    const auto hit = [&](uint16_t k) { f.step(k, sounds); f.step(0, sounds); };
    for (int k = 0; k < 20; ++k) f.step(0, sounds);
    hit(BTN_START);
    for (int k = 0; k < 40; ++k) f.step(0, sounds);
    hit(BTN_DOWN);
    hit(BTN_JUMP);
    fb.resize(f.canvas_width(), SCREEN_H);
    f.draw(fb, nullptr, nullptr);
  };
  picture(a);
  SaveData first = *one.get(0);
  first.mark = SaveData::kCleared;
  one.put(0, first);
  picture(b);
  int differ = 0;
  for (int y = 0; y < SCREEN_H; ++y)
    for (int x = 0; x < a.width(); ++x) differ += a.get(x, y) != b.get(x, y);
  CHECK(differ > 20 && differ < 400, "the word by the file (%d px)", differ);
  fs::remove_all(dir);
}

// ---- the time attack's window ----

static void time_attack() {
  Status s;
  s.new_game();
  for (const auto& [event, frames] : std::vector<std::pair<int, int>>{{23, 7200}, {6, 60 * 3725}, {25, 7259}, {1, 60 * 36000}, {24, 7199}})
    s.time_attack[size_t(event)] = frames;
  const auto lines = PauseMenu::time_lines(s);
  CHECK(lines.size() == 27 && lines[0].event == 24 && lines[1].event == 23 && lines[2].event == 25 && lines[3].event == 6 && lines[4].event == 1 &&
            lines[5].event == -1 && lines[26].event == -1,
        "in the order he came to them, two in one second as they are numbered, the rest without a name");
  CHECK(lines[0].seconds == 119 && lines[1].seconds == 120 && lines[2].seconds == 120 && lines[3].seconds == 3725, "to the second");

  const ItemDb db = builtin_item_db();
  Relics relics;
  std::vector<int> sounds;
  for (const bool finished : {false, true}) {
    PauseMenu m;
    m.finished = finished;
    m.open();
    const auto hit = [&](uint16_t b) {
      m.update(b, b, s, db, relics, sounds);
      for (int k = 0; k < 20; ++k) m.update(0, 0, s, db, relics, sounds);
    };
    const auto look = [&](Framebuffer& fb) { m.draw(fb, nullptr, s, db, relics, 0x3F); };
    for (int k = 0; k < 40; ++k) m.update(0, 0, s, db, relics, sounds);
    CHECK(m.step() == PauseMenu::OPENED, "open");
    m.cursor_main = 3;
    hit(BTN_JUMP);
    CHECK(m.step() == PauseMenu::SYSTEM, "at the settings");
    hit(BTN_UP);  // round to the last row
    CHECK(m.cursor_settings == 5, "the last row (%d)", m.cursor_settings);
    sounds.clear();
    hit(BTN_JUMP);
    if (!finished) {
      CHECK(m.step() == PauseMenu::SYSTEM && sounds.size() == 1, "shut before the game is finished");
      continue;
    }
    CHECK(m.step() == PauseMenu::SYSTEM_TIME_ATTACK, "the time attack opens (%d)", int(m.step()));
    Framebuffer top(MENU_SCREEN_W, SCREEN_H), down(MENU_SCREEN_W, SCREEN_H), back(MENU_SCREEN_W, SCREEN_H);
    look(top);
    // Each of the twelve lines has its number; the five with a time fill the right side too.
    const auto lit = [](const Framebuffer& fb, int x0, int x1, int y) {
      int n = 0;
      for (int yy = y; yy < y + 8; ++yy)
        for (int x = x0; x < x1; ++x) n += red(fb.get(x, yy)) > 200 && green(fb.get(x, yy)) > 200;
      return n;
    };
    for (int k = 0; k < PauseMenu::kTimeRows; ++k) {
      const int y = 32 + 8 + k * 12;
      CHECK(lit(top, 24 + 8, 24 + 24, y) > 3 && (lit(top, 24 + 268, 24 + 332, y) > 20) == (k < 5) && lit(top, 24 + 29, 24 + 260, y) > 5, "line %d", k + 1);
    }
    CHECK(!lit(top, 24 + 332, 24 + 339, 40), "inside the window");
    hit(BTN_UP);
    CHECK(m.cursor_time == 0, "it stops at the top");
    for (int k = 0; k < 40; ++k) hit(BTN_DOWN);
    CHECK(m.cursor_time == 15, "and at the 27th (%d)", m.cursor_time);
    look(down);
    CHECK(lit(down, 24 + 8, 24 + 24, 40 + 11 * 12) > 3 && !lit(down, 24 + 268, 24 + 332, 40 + 11 * 12), "whose line has no time");
    hit(BTN_BACKDASH);
    CHECK(m.step() == PauseMenu::SYSTEM, "back to the settings");
  }
  {  // in the game, from the file's mark
    Game g;
    g.set_room(hall());
    run(g, 30);
    for (const int mark : {0, int(SaveData::kReplay)}) {
      SaveData save = g.make_save();
      save.mark = mark;
      g.apply_save(save);
      run(g, 5);
      press(g, BTN_START);
      run(g, 40);
      CHECK(g.menu().active() && g.menu().finished == (mark != 0), "the menu knows (%d)", mark);
      press(g, BTN_START);
      run(g, 60);
    }
  }
}

// ---- the librarian's sound test ----

static void sound_test() {
  using namespace librarian;
  // As the disc has them: how many, then which; made up but for that.
  CHECK(table("librarian.menus")->set({2, BUY, EXIT, 0, 0, 0, 0, 0, 5, BUY, SELL_GEM, TACTICS, ENEMY_LIST, EXIT, 0, 0,
                                       6, BUY, SELL_GEM, TACTICS, ENEMY_LIST, SOUND_TEST, EXIT, 0}),
        "the menus' table");
  for (const bool finished : {false, true}) {
    LibrarianScene l;
    l.here = l.menu = true;
    l.finished = finished;
    Status st;
    l.lists_status = &st;
    uint32_t flags = F_MENU;
    uint8_t prizes = 0;
    const auto hit = [&](uint16_t b, int then = 2) {
      l.update({}, flags, prizes, false, false, false, b, b);
      for (int k = 0; k < then; ++k) l.update({}, flags, prizes, false, false, false, 0, 0);
    };
    hit(0, 80);
    const std::vector<int> want = finished ? std::vector<int>{BUY, SELL_GEM, ENEMY_LIST, SOUND_TEST, EXIT} : std::vector<int>{BUY, SELL_GEM, ENEMY_LIST, EXIT};
    CHECK(l.entries == want && l.rows_h == int(want.size()) * 8 + 4, "his menu, %s", finished ? "finished" : "not yet");
    for (int k = 0; k < 3; ++k) hit(BTN_DOWN);
    hit(BTN_JUMP, 60);
    CHECK((l.lists.screen() == LibrarianLists::SOUNDS) == finished && l.lists.active() == finished, "the fourth row");
    if (!finished) continue;
    CHECK(l.music == 0, "it starts in silence");
    hit(BTN_BACKDASH, 80);
    CHECK(!l.lists.active() && l.music < 0 && (flags & F_MENU), "and leads back to the menu");
  }
  table("librarian.menus")->set({});
}

// ---- the logo ----

// A film of our own: one flat grey picture (version 2 of the format, 48 x 32)
// every ten sectors.
static std::vector<uint8_t> film(int pictures) {
  std::string b;
  for (int block = 0; block < 6 * 6; ++block) b += block % 6 < 2 ? "000000000010" : "000110010010";  // no colour; light 100
  b += "0111111111";
  b.resize((b.size() + 15) / 16 * 16, '0');
  std::vector<uint8_t> data{0, 0, 0x00, 0x38, 8, 0, 2, 0};
  for (size_t at = 0; at < b.size(); at += 16) {
    const int w = std::stoi(b.substr(at, 16), nullptr, 2);
    data.push_back(uint8_t(w));
    data.push_back(uint8_t(w >> 8));
  }
  std::vector<uint8_t> f{'R', 'Q', 'M', 'V'};
  const auto u = [&](uint32_t v) { for (int k = 0; k < 4; ++k) f.push_back(uint8_t(v >> (8 * k))); };
  for (int v : {1, 48, 32, pictures * 10, pictures}) u(uint32_t(v));
  for (int n = 1; n <= pictures; ++n) {
    u(uint32_t(n * 10));
    u(uint32_t(data.size()));
    f.insert(f.end(), data.begin(), data.end());
  }
  return f;
}

static void logo() {
  const fs::path dir = scratch("logo"), pack = dir / "sprites";
  fs::create_directories(pack);
  std::string err;
  const std::vector<uint8_t> bytes = film(20);
  std::ofstream(pack / "logo.rqmv", std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), long(bytes.size()));
  CHECK(write_index_set((pack / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}}), "a pack has pictures");
  Game g, bare;
  for (Game* p : {&g, &bare}) p->set_world({hall("t_90")}, 0);
  CHECK(g.load_sprite_sets(pack.string(), err), "%s", err.c_str());
  g.show_logo();
  CHECK(!g.front_end_active(), "nothing without a title to come after it");
  bare.open_front_end((dir / "saves").string());
  bare.show_logo();
  CHECK(bare.front_end()->screen() == FrontEnd::Screen::Title, "without your disc, the title at once");

  const auto on = [&] { return g.front_end_active() && g.front_end()->screen() == FrontEnd::Screen::Logo; };
  g.open_front_end((dir / "saves").string());
  g.show_logo();
  CHECK(on() && g.music_id() == FrontEnd::kLogoSound && g.on_title_screen() && g.squeezed(), "it is on, with its own sound");
  Framebuffer fb;
  int frames = 0, seen = 0;
  for (; frames < 400 && on(); ++frames) {
    g.render(fb);
    CHECK(fb.width() == g.view_width() * 320 / 256, "320 wide (%d)", fb.width());
    const uint32_t c = fb.get(fb.width() / 2, SCREEN_H / 2);
    seen += red(c) > 140 && red(c) < 160;
    CHECK(!(fb.get(4, 4) & 0xFFFFFF), "black around it");
    g.step(InputFrame{});
  }
  CHECK(frames == 80 && seen > 70 && g.front_end()->screen() == FrontEnd::Screen::Title && !g.music_id(), "then the title (%d, %d)", frames, seen);
  g.render(fb);
  run(g, 20);
  press(g, BTN_START);
  run(g, 40);
  CHECK(g.front_end()->screen() == FrontEnd::Screen::Menu, "which works as ever");
  for (const uint16_t b : {BTN_START, BTN_JUMP, BTN_ATTACK2}) {
    g.open_front_end((dir / "saves").string());
    CHECK(!on(), "only when asked for: not after a game over");
    g.show_logo();
    run(g, 30);
    CHECK(on(), "still on");
    press(g, b);
    CHECK(!on() && g.front_end()->screen() == FrontEnd::Screen::Title, "a button ends it");
    run(g, 60);
    CHECK(g.front_end()->screen() == FrontEnd::Screen::Title, "and only that");
  }
  // And again once an ending's credits are over.
  g.start_ending(Ending::Kind::Worst);
  for (int i = 0; i < 9000 && g.ending(); ++i) g.step(InputFrame{});
  CHECK(on(), "after the credits");
  fs::remove_all(dir);
}

int main() {
  lost_times();
  marks();
  names();
  time_attack();
  sound_test();
  logo();
  if (g_failures) { std::printf("%d failure(s)\n", g_failures); return 1; }
  std::printf("all finish tests passed\n");
  return 0;
}
