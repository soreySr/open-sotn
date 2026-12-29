// Headless runner: plays the game with scripted input, no window needed.
//
//   requiem_headless --room test_hall.txt --script tests/scripts/tour.txt \
//                    --dump-every 20 --out out/ --sheet out/sheet.png
//
// Prints the final state and a state hash. --check-determinism runs the
// script twice and fails if any frame's state hash differs.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "input_script.h"
#include "play/play.h"
#include "png_writer.h"
#include "requiem/font.h"
#include "requiem/widen.h"
#include "requiem/game_tables.h"
#include "requiem/font.h"
#include "requiem/game.h"
#include "requiem/breakable_list.h"
#include "requiem/map_check.h"

using namespace rq;
namespace fs = std::filesystem;

namespace {

struct Options {
  std::string content_dir = REQUIEM_CONTENT_DIR;
  std::string room = "test_hall.txt";
  std::string script;
  int kill = -1;          // --kill: beat every enemy in the room at this frame
  bool entities = false;  // --entities: list what is alive at each dumped frame
  bool place = false;      // --place: Alucard put here (room px) once the room is entered
  int place_x = 0, place_y = 0;
  int frames = -1;        // default: length of script, or 120
  int dump_every = 0;     // 0 = no frame dumps
  int scale = 2;          // PNG upscale for individual frames
  std::string out_dir = "out";
  std::string sheet;      // optional contact sheet path
  int sheet_cols = 4;
  bool check_determinism = false;
  std::string check_map;  // a folder for its save file
  bool list_breakables = false;
  bool list_bars = false;
  play::PlayOptions play;          // --play: the test player
  bool trace = false;
  std::string csv;        // optional per-frame trace in raw 16.16 units
  std::string world;      // optional folder of joined .room files
  std::vector<std::string> packs;  // optional folders of content packs
  std::string disc_cache;          // optional: the importer's output (docs/ASSET_IDS.md)
  std::string mods;                // optional: a folder of mod packs
  bool layers = false;
  bool standins = false;
  std::string tables;              // optional: a tables.json to load first           // load no pictures: everything draws as its stand-in             // load the usual layers (stand-ins, disc cache, examples, mods)
  bool room_set = false;
  bool debug_info = false;         // --debug-info: hit boxes and Alucard's figures over the pictures
  bool relics = false;             // --relics: the relics tests move about with (Relics::for_testing)
  Aspect aspect = DEFAULT_ASPECT;  // --aspect W:H, or original (256 x 240)
  bool tap = false;       // --tap-to-start: the title as with no controller
  std::string clouds;     // --clouds FILE: the clouds as widened before and now
  std::string front_end;  // --front-end DIR: start at the title screen, saves in DIR
  bool logo = false;      // --logo: with --front-end, the logo's film first
  std::string ending;     // --ending worst|bad|freed: start with that ending
  std::string menu;       // --menu FILE: the front end's pictures (menu.rqmn)
};

void usage() {
  std::puts(
      "requiem_headless [options]\n"
      "  --content DIR         content directory (default: source tree content/)\n"
      "  --room FILE           room file inside content/rooms (default test_hall.txt)\n"
      "  --script FILE         input script\n"
      "  --frames N            frames to simulate (default: script length or 120)\n"
      "  --kill N              beat every enemy in the room at frame N\n"
      "  --entities            list the room's entities at each dumped frame\n"
      "  --relics              start with the relics to move about: bat, wolf, mist, Gravity\n"
      "                        Boots, Leap Stone, Cube of Zoe (a new game has none)\n"
      "  --debug-info          the debug info over the pictures (hit boxes, Alucard's figures)\n"
      "  --place X,Y           put Alucard at room pixel X,Y after entering the room\n"
      "  --dump-every N        save every Nth frame as PNG\n"
      "  --scale N             PNG upscale factor (default 2)\n"
      "  --out DIR             output directory for PNGs (default out)\n"
      "  --sheet FILE          also save a contact sheet of dumped frames\n"
      "  --sheet-cols N        contact sheet columns (default 4)\n"
      "  --trace               print the status line every frame\n"
      "  --world DIR           load every .room file in DIR as joined rooms; --room then\n"
      "                        names the starting room by file name (e.g. no3_00)\n"
      "  --packs DIR           load the content packs in DIR (repeatable); --room, if\n"
      "                        given, names the starting room by id\n"
      "  --disc-cache DIR      the importer's output from your disc; loads the usual pack\n"
      "                        layers (stand-ins, disc cache, example packs, mods)\n"
      "  --mods DIR            a folder of mod packs, loaded last (implies the layers)\n"
      "  --layers              load the usual layers even without a disc cache\n"
      "  --standins            load no pictures (tables, timing and hitboxes only)\n"
      "  --tables FILE         load the game's number tables from FILE (the importer's tables.json)\n"
      "  --csv FILE            write a per-frame trace (raw 16.16 values) for comparison\n"
      "  --aspect W:H          picture shape (default 16:9); 'original' for 256 x 240\n"
      "  --check-map DIR       stand Alucard in every map square of every room, save, load everywhere (DIR: for the save)\n"
      "  --play DIR            the test player: every room, everything in it and the route from a\n"
      "                        new game; the report goes to DIR (outside the source folder)\n"
      "  --play-quick DIR      the same, shorter: fewer places, one picture shape\n"
      "  --play-only NAME      (with --play) just this stage or room, without the route\n"
      "  --play-route          (with --play) just the route\n"
      "  --workers N           (with --play) how many processes (default: one for each processor)\n"
      "  --clouds FILE         a picture of the Castle Entrance's still backgrounds, the clouds, as widened\n"
      "                        before and now, at 16:9 and an iPhone's shape (it shows the disc's art)\n"
      "  --list-bars           list which rooms have black bars above and below, and which fill the picture\n"
      "  --list-breakables     list the breakables of every room that are more than a candle, and what each gives\n"
      "  --check-determinism   run twice, compare state hashes every frame\n"
      "  --front-end DIR       start at the title screen and file menu, saves in DIR\n"
      "  --logo                (with --front-end) the maker's logo before the title, as the app does\n"
      "  --tap-to-start        (with --front-end) the title as on a touch screen\n"
      "  --ending KIND         play an ending: worst (Alucard alone), bad (with Maria) or\n"
      "                        freed (the film, then the throne room)\n"
      "  --menu FILE           the front end's pictures (menu.rqmn from the importer)");
}

bool parse_args(int argc, char** argv, Options& o) {
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto next = [&]() -> const char* {
      if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); }
      return argv[++i];
    };
    if (a == "--content") o.content_dir = next();
    else if (a == "--room") { o.room = next(); o.room_set = true; }
    else if (a == "--script") o.script = next();
    else if (a == "--frames") o.frames = std::atoi(next());
    else if (a == "--dump-every") o.dump_every = std::atoi(next());
    else if (a == "--scale") o.scale = std::atoi(next());
    else if (a == "--out") o.out_dir = next();
    else if (a == "--sheet") o.sheet = next();
    else if (a == "--sheet-cols") o.sheet_cols = std::atoi(next());
    else if (a == "--trace") o.trace = true;
    else if (a == "--kill") o.kill = std::atoi(next());
    else if (a == "--entities") o.entities = true;
    else if (a == "--relics") o.relics = true;
    else if (a == "--debug-info") o.debug_info = true;
    else if (a == "--place") {
      if (std::sscanf(next(), "%d,%d", &o.place_x, &o.place_y) != 2) { std::fprintf(stderr, "--place wants X,Y\n"); return false; }
      o.place = true;
    }
    else if (a == "--aspect") {
      const std::string v = next();
      const size_t c = v.find(':');
      if (v == "original") o.aspect = Aspect{0, 0};
      else if (c != std::string::npos) o.aspect = Aspect{std::atoi(v.substr(0, c).c_str()), std::atoi(v.substr(c + 1).c_str())};
      else { std::fprintf(stderr, "--aspect wants W:H or original\n"); return false; }
    }
    else if (a == "--csv") o.csv = next();
    else if (a == "--ending") {
      o.ending = next();
      if (o.ending != "worst" && o.ending != "bad" && o.ending != "freed") { std::fprintf(stderr, "--ending wants worst, bad or freed\n"); return false; }
    }
    else if (a == "--world") o.world = next();
    else if (a == "--packs") o.packs.push_back(next());
    else if (a == "--disc-cache") { o.disc_cache = next(); o.layers = true; }
    else if (a == "--mods") { o.mods = next(); o.layers = true; }
    else if (a == "--layers") o.layers = true;
    else if (a == "--standins") o.standins = true;
    else if (a == "--tables") o.tables = next();
    else if (a == "--check-determinism") o.check_determinism = true;
    else if (a == "--check-map") o.check_map = next();
    else if (a == "--play") o.play.out = next();
    else if (a == "--play-quick") { o.play.out = next(); o.play.speed.quick = true; }
    else if (a == "--play-only") { o.play.only = next(); o.play.route = false; }
    else if (a == "--play-route") o.play.rooms = false;
    else if (a == "--workers") o.play.workers = std::atoi(next());
    else if (a == "--clouds") o.clouds = next();
    else if (a == "--list-breakables") o.list_breakables = true;
    else if (a == "--list-bars") o.list_bars = true;
    else if (a == "--front-end") o.front_end = next();
    else if (a == "--tap-to-start") o.tap = true;
    else if (a == "--logo") o.logo = true;
    else if (a == "--menu") o.menu = next();
    else if (a == "-h" || a == "--help") { usage(); std::exit(0); }
    else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); usage(); return false; }
  }
  return true;
}

InputFrame input_at(const std::vector<InputFrame>& script, int f) {
  return f < int(script.size()) ? script[size_t(f)] : InputFrame{};
}

// Each different still background of the Castle Entrance (the way in through
// the trees is its first room): the old widening on the left, the new on the
// right; the room as played, then its background alone.
bool clouds_preview(Game& game, const std::string& file) {
  constexpr int kShapes[] = {426, 522};  // 16:9, and an iPhone's whole screen
  constexpr int kGap = 8, kLabel = 12;
  std::vector<int> rooms;
  for (int i = 0; i < game.room_count(); ++i) {
    const Room& r = game.world_room(i);
    if (r.stage != "no3" || r.bg.empty()) continue;
    const bool still = still_background(r, kShapes[1]);
    std::printf("%s: background %d x %d, scroll mode %d%s\n", r.id.c_str(), r.bg_width * 16, r.bg_height * 16, r.bg_scroll_mode, still ? ", still" : "");
    if (still && std::none_of(rooms.begin(), rooms.end(), [&](int k) { return game.world_room(k).bg == r.bg; })) rooms.push_back(i);
  }
  if (rooms.empty()) { std::fprintf(stderr, "error: no still background in the Castle Entrance: is the disc imported?\n"); return false; }
  const int row = SCREEN_H + kLabel + kGap;
  Framebuffer sheet(2 * kShapes[1] + 3 * kGap, int(rooms.size() * std::size(kShapes)) * 2 * row + kGap);
  sheet.clear(rgb(60, 60, 60));
  game.set_debug_overlay(false);
  int y = kGap;
  for (const int room : rooms)
    for (const int w : kShapes) {
      game.set_view_width(w);
      game.enter_room(room);
      for (int f = 0; f < 30; ++f) game.step(InputFrame{0});
      const Room& r = game.world_room(room);
      for (const bool alone : {false, true}) {
        for (const bool old : {true, false}) {
          set_old_widening(old);
          Framebuffer fb(w, SCREEN_H);
          if (alone) draw_still_background(fb, r); else game.render(fb);
          const int x = old ? kGap : 2 * kGap + kShapes[1];
          draw_text(sheet, x, y + 2, r.id + (alone ? " BACKGROUND ALONE, " : ", ") + std::to_string(w) + " WIDE: " + (old ? "BEFORE" : "NOW"), rgb(255, 255, 255));
          sheet.blit(fb, x, y + kLabel);
        }
        y += row;
      }
    }
  set_old_widening(false);
  if (const fs::path parent = fs::path(file).parent_path(); !parent.empty()) fs::create_directories(parent);
  if (!write_png(file, sheet, 2)) { std::fprintf(stderr, "error: cannot write %s\n", file.c_str()); return false; }
  std::printf("the picture is %s\n", file.c_str());
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  Options o;
  if (!parse_args(argc, argv, o)) return 2;

  std::vector<InputFrame> script;
  std::string err;
  if (!o.script.empty() && !load_input_script(o.script, script, err)) {
    std::fprintf(stderr, "error: %s\n", err.c_str());
    return 1;
  }
  const int frames = o.frames >= 0 ? o.frames : (script.empty() ? 120 : int(script.size()));
  const std::string room_path = (fs::path(o.content_dir) / "rooms" / o.room).string();
  if (o.layers && o.packs.empty())
    o.packs = existing_layer_dirs(make_asset_layers(o.content_dir, o.disc_cache, o.mods));

  // Loads the run's content into a fresh game (used twice by the determinism
  // check: once for each run, so a run that changes rooms starts over in the
  // same room).
  if (!o.tables.empty() && !load_game_tables(o.tables, err)) {
    std::fprintf(stderr, "error: %s\n", err.c_str());
    return 1;
  }
  auto setup = [&](Game& game) -> bool {
    game.set_aspect(o.aspect);
    game.set_standins(o.standins);
    if (o.relics) game.set_relics(Relics::for_testing());
    game.set_debug_overlay(o.debug_info);
    if (!o.packs.empty()) {
      if (game.load_packs(o.packs, err) <= 0) { std::fprintf(stderr, "error: %s\n", err.c_str()); return false; }
      if (o.room_set) {
        int start = -1;
        for (int i = 0; i < game.room_count(); ++i)
          if (game.world_room(i).id == fs::path(o.room).stem().string()) start = i;
        if (start < 0) { std::fprintf(stderr, "error: no room '%s' in the packs\n", o.room.c_str()); return false; }
        game.enter_room(start);
      }
    } else if (!o.world.empty()) {
      if (game.load_world_dir(o.world, err) <= 0) { std::fprintf(stderr, "error: %s\n", err.c_str()); return false; }
      int start = -1;
      for (int i = 0; i < game.room_count(); ++i)
        if (game.world_room(i).id == fs::path(o.room).stem().string()) start = i;
      if (start < 0) { std::fprintf(stderr, "error: no room '%s' in %s\n", o.room.c_str(), o.world.c_str()); return false; }
      game.enter_room(start);
    } else if (!game.load_room(room_path, err)) {
      std::fprintf(stderr, "error: %s\n", err.c_str());
      return false;
    }
    if (!o.front_end.empty()) {
      const std::string menu = !o.menu.empty() ? o.menu : game.pack_media().menu;
      if (!menu.empty() && !game.load_menu_graphics(menu, err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return false;
      }
      game.set_tap_to_start(o.tap);
      game.open_front_end(o.front_end, 12345);
      if (o.logo) game.show_logo();
    }
    if (o.place) game.place_player(o.place_x, o.place_y);
    if (!o.ending.empty()) game.start_ending(o.ending == "bad" ? Ending::Kind::Bad : o.ending == "freed" ? Ending::Kind::Freed : Ending::Kind::Worst);
    return true;
  };
  if (!o.play.out.empty()) {
    const int faults = play::play(setup, o.play, err);
    if (faults < 0) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 2; }
    std::printf("%d faults; the report is %s\n", faults, (fs::path(o.play.out) / "report.txt").string().c_str());
    return faults ? 1 : 0;
  }
  Game game;
  if (!setup(game)) return 1;

  if (!o.clouds.empty()) return clouds_preview(game, o.clouds) ? 0 : 1;

  if (o.list_bars) {
    int without = 0;
    for (int i = 0; i < game.room_count(); ++i) {
      const Room& r = game.world_room(i);
      const RoomEnds e = filled_ends(r);
      without += e.top && e.bottom;
      std::printf("%s\n", bars_line(r).c_str());
    }
    std::printf("%d rooms, %d without any bar\n", game.room_count(), without);
    return 0;
  }

  if (o.list_breakables) {
    const BreakableList list = list_breakables(game);
    int trouble = 0;
    for (const std::string& line : breakable_lines(list)) std::printf("%s\n", line.c_str());
    for (const BreakableList::Spot& s : list.spots) trouble += !s.trouble.empty();
    std::printf("%zu breakables, %d with something missing (<-)\n", list.spots.size(), trouble);
    return 0;
  }

  if (!o.check_map.empty()) {
    const MapCheck c = check_map(game, o.check_map);
    for (const std::string& n : c.notes) std::printf("note: %s\n", n.c_str());
    for (const std::string& f : c.faults) std::printf("FAULT: %s\n", f.c_str());
    std::printf("map %s: %d rooms (%d off the map), %d castle squares, %d on pages of their own, loaded in %d rooms\n",
                c.ok() ? "OK" : "FAILED", c.rooms, c.hidden, c.squares, c.page_squares, c.loads);
    return c.ok() ? 0 : 1;
  }

  if (o.check_determinism) {
    std::vector<uint64_t> hashes;
    hashes.reserve(size_t(frames));
    for (int f = 0; f < frames; ++f) { game.step(input_at(script, f)); hashes.push_back(game.state_hash()); }
    Game again;
    if (!setup(again)) return 1;
    for (int f = 0; f < frames; ++f) {
      again.step(input_at(script, f));
      if (again.state_hash() != hashes[size_t(f)]) {
        std::fprintf(stderr, "DETERMINISM FAILURE at frame %d\n", f + 1);
        return 1;
      }
    }
    std::printf("determinism OK over %d frames, final hash %016llx\n", frames,
                (unsigned long long)hashes.back());
    return 0;
  }

  Framebuffer fb(game.view_width(), SCREEN_H);
  std::vector<std::pair<int, Framebuffer>> dumped;
  if (o.dump_every > 0) fs::create_directories(o.out_dir);

  auto dump = [&](int f) {
    game.render(fb);  // the menu comes centred (or squeezed) in the same picture
    char name[64];
    std::snprintf(name, sizeof name, "frame_%05d.png", f);
    write_png((fs::path(o.out_dir) / name).string(), fb, o.scale);
    if (!o.sheet.empty()) dumped.emplace_back(f, fb);
  };

  FILE* csv = nullptr;
  if (!o.csv.empty()) {
    if (auto parent = fs::path(o.csv).parent_path(); !parent.empty()) fs::create_directories(parent);
    csv = std::fopen(o.csv.c_str(), "w");
    if (!csv) { std::fprintf(stderr, "cannot write %s\n", o.csv.c_str()); return 1; }
    std::fprintf(csv, "frame,buttons,x,y,vx,vy,facing_left,state,sub,ground,ceiling,wall_r,wall_l,room\n");
  }

  if (o.dump_every > 0) dump(0);
  for (int f = 1; f <= frames; ++f) {
    const InputFrame in = input_at(script, f - 1);
    if (f == o.kill) game.beat_everything();
    game.step(in);
    if (o.trace) std::printf("%s\n", game.status_line().c_str());
    if (csv) {
      const Player& p = game.player();
      std::fprintf(csv, "%d,%u,%d,%d,%d,%d,%d,%s,%d,%d,%d,%d,%d,%s\n", f, unsigned(in.held), p.x, p.y, p.vx, p.vy,
                   int(p.facing_left), player_state_name(p.state), p.sub, int(p.contact.ground), int(p.contact.ceiling),
                   int(p.contact.wall_right), int(p.contact.wall_left),
                   game.room().id.empty() ? game.room().name.c_str() : game.room().id.c_str());
    }
    if (o.dump_every > 0 && (f % o.dump_every == 0 || f == frames)) {
      dump(f);
      if (o.entities)
        for (const Enemy& e : game.enemies())
          if (!e.gone)
            std::printf("%d %s%s%s x%d y%d step%d.%d frame%d set%x pal%x hp%d obj%d\n", f, enemy_kind_name(e.kind),
                        e.def_name.empty() ? "" : "/", e.def_name.c_str(), fx_floor(e.x), fx_floor(e.y), e.step, e.step_s,
                        e.frame, unsigned(e.anim_set), unsigned(e.palette), e.hp, e.object);
    }
  }

  if (csv) std::fclose(csv);

  if (!o.sheet.empty() && !dumped.empty()) {
    const int gap = 4, label_h = 9, cols = o.sheet_cols > 0 ? o.sheet_cols : 4;
    const int rows = (int(dumped.size()) + cols - 1) / cols;
    const int fw = fb.width();
    Framebuffer sheet(cols * (fw + gap) + gap, rows * (SCREEN_H + label_h + gap) + gap);
    sheet.clear(rgb(16, 16, 20));
    for (size_t i = 0; i < dumped.size(); ++i) {
      const int cx = gap + int(i % size_t(cols)) * (fw + gap);
      const int cy = gap + int(i / size_t(cols)) * (SCREEN_H + label_h + gap);
      draw_text(sheet, cx, cy + 1, "FRAME " + std::to_string(dumped[i].first), rgb(200, 200, 210));
      sheet.blit(dumped[i].second, cx, cy + label_h);
    }
    if (auto parent = fs::path(o.sheet).parent_path(); !parent.empty()) fs::create_directories(parent);
    write_png(o.sheet, sheet, 1);
    std::printf("contact sheet: %s (%zu frames)\n", o.sheet.c_str(), dumped.size());
  }

  std::printf("%s\nhash %016llx\n", game.status_line().c_str(), (unsigned long long)game.state_hash());
  return 0;
}
