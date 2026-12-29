// The corridors between areas (loading rooms) and the warp rooms: no music is ever heard there
// (the owner, Dec 29 2026). The game is played through the doors with the
// real mixer behind it, fed as the app feeds it, and what comes out of the
// speakers is listened to. Made-up rooms and songs (a steady tone each).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "requiem/game.h"
#include "requiem/song_feed.h"
#include "requiem/sound.h"

using namespace rq;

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

constexpr int kWallSong = 0x311, kMineSong = 0x322;

static Room room_of(const char* id, const char* stage, int map_x, int map_y, bool corridor) {
  Room r;
  std::string err, text = "---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(16, y == 0 || y >= 12 ? '#' : '.');
    if (y == 11) row[8] = 'P';
    text += row + "\n";
  }
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.id = id;
  r.stage = stage;
  r.has_map = true;
  r.map_x = map_x;
  r.map_y = map_y;
  r.loading_room = corridor;
  return r;
}

// The Outer Wall, its corridor, the Mine's end of it, and the Mine.
static void two_areas(Game& g) {
  Game::StageData wall, mine;
  wall.music = kWallSong;
  mine.music = kMineSong;
  wall.teleports.push_back(StageTeleport{12, 5, 12, 5, "chi_01", 40, 160});
  mine.teleports.push_back(StageTeleport{19, 9, 19, 9, "no1_01", 216, 160});
  g.set_stage_data("no1", wall);
  g.set_stage_data("chi", mine);
  g.set_world({room_of("no1_00", "no1", 10, 5, false), room_of("no1_01", "no1", 11, 5, true),
               room_of("chi_01", "chi", 20, 9, true), room_of("chi_00", "chi", 21, 9, false)}, 0);
}

// The Outer Wall, the corridor to its warp room, and the warp room.
static void warp_room(Game& g) {
  Game::StageData wall, warps;
  wall.music = kWallSong;
  warps.music = kMineSong;  // (whatever the stage's own list may say)
  wall.teleports.push_back(StageTeleport{11, 5, 11, 5, "wrp_00", 40, 160});
  warps.teleports.push_back(StageTeleport{10, 5, 10, 5, "no1_00", 216, 160});
  g.set_stage_data("no1", wall);
  g.set_stage_data("wrp", warps);
  std::vector<Room> rooms{room_of("no1_00", "no1", 10, 5, false), room_of("wrp_00", "wrp", 11, 5, true), room_of("wrp_01", "wrp", 12, 5, false)};
  rooms[2].objects.push_back({"warp", 128, 144, 2});
  g.set_world(rooms, 0);
}
static bool silent(const Room& r) { return r.loading_room || r.stage == "wrp"; }

// The app's end: a frame of the game, the song it asks for, its volume, and
// a sixtieth of a second of sound. `slow` ms is how long a song takes to read.
struct Speakers {
  std::atomic<int> slow{0};
  Mixer mixer;
  SongFeed songs{[this](int id) {
    std::this_thread::sleep_for(std::chrono::milliseconds(slow.load()));
    SongFeed::Song s;
    s.ok = s.loops = true;
    s.first.rate = 44100;
    s.first.volume = 1;
    s.first.pcm.assign(4000, int16_t(id == kWallSong ? 8000 : 16000));
    return s;
  }};
  std::vector<int16_t> out = std::vector<int16_t>(735 * 2);
  int hear(int song, float gain, int frames = 735) {
    songs.update(mixer, song);
    mixer.music_gain = gain;
    mixer.mix(out.data(), frames);
    int loud = 0;
    for (int k = 0; k < 2 * frames; ++k) loud = std::max(loud, std::abs(int(out[size_t(k)])));
    return loud;
  }
  int hear(const Game& g) { return hear(g.music_id(), float(g.music_volume()) / 128.0f); }
};

// Walks until the room changes; what is heard is checked at every frame.
// Then stays `stay` frames more.
struct Walk {
  Game& g;
  Speakers& s;
  int pause = 0;  // ms a frame, for songs to be read meanwhile
  void frame(uint16_t held, const char* when) {
    const int room = g.room_index();
    const int before = heard;
    g.step(InputFrame{held});
    // The room is being changed: that takes as long as it takes, and the
    // speakers go on with what they were told last.
    if (g.room_index() != room && silent(g.room())) {
      s.mixer.mix(s.out.data(), 735);
      const int meanwhile = *std::max_element(s.out.begin(), s.out.end());
      CHECK(!meanwhile, "%s: while the room is being loaded (%d, before it %d)", when, meanwhile, before);
    }
    heard = s.hear(g);
    if (pause) std::this_thread::sleep_for(std::chrono::milliseconds(pause));
    if (silent(g.room()))
      CHECK(!heard && !g.music_id() && !g.tune_id(), "%s: heard in %s (%d, song %x)", when, g.room().id.c_str(), heard, g.music_id());
  }
  void through(uint16_t held, int to, const char* when) {
    int f = 0;
    for (; f < 400 && g.room_index() != to; ++f) frame(held, when);
    CHECK(g.room_index() == to, "%s: he gets to %d (in %s)", when, to, g.room().id.c_str());
  }
  void stay(int frames, const char* when) { for (int f = 0; f < frames; ++f) frame(0, when); }
  void until_heard(int level, const char* when) {
    for (int f = 0; f < 600 && heard != level; ++f) {
      frame(0, when);
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(heard == level, "%s: the area's own music, in full (%d)", when, heard);
  }
  int heard = 0;
};

static void test_through_the_doors() {
  for (const int slow : {0, 5, 40}) {  // songs read at once, in a few frames, in many
    Game g;
    two_areas(g);
    Speakers s;
    s.slow = slow;
    Walk w{g, s, 2};
    w.until_heard(8000, "at the start");
    w.through(BTN_RIGHT, 1, "in from the left");
    w.stay(60, "in from the left, standing");
    w.through(BTN_RIGHT, 2, "across");
    w.stay(60, "across, standing");
    w.through(BTN_RIGHT, 3, "out on the right");
    CHECK(g.music_id() == kMineSong && g.music_volume() == 128, "the next area's at once (%x, %d)", g.music_id(), g.music_volume());
    w.until_heard(16000, "out on the right");
    w.through(BTN_LEFT, 2, "in from the right");
    w.stay(60, "in from the right, standing");
    w.through(BTN_RIGHT, 3, "turned back");
    w.until_heard(16000, "turned back");
    // Without stopping anywhere, all the way back.
    w.through(BTN_LEFT, 2, "straight through");
    w.through(BTN_LEFT, 1, "straight through");
    w.through(BTN_LEFT, 0, "straight through");
    w.until_heard(8000, "straight through");
    // In and out before the area's song has been read.
    w.through(BTN_RIGHT, 1, "back and forth");
    for (int k = 0; k < 3; ++k) {
      w.through(BTN_LEFT, 0, "back and forth");
      w.through(BTN_RIGHT, 1, "back and forth");
    }
    w.stay(60, "back and forth, standing");
    w.through(BTN_LEFT, 0, "back and forth");
    w.until_heard(8000, "back and forth");
  }
}

static void test_to_the_warp_room_and_back() {
  for (const int slow : {0, 5, 40}) {
    Game g;
    warp_room(g);
    Speakers s;
    s.slow = slow;
    Walk w{g, s, 2};
    w.until_heard(8000, "at the start");
    w.through(BTN_RIGHT, 1, "to the warp room");
    w.stay(60, "in its corridor");
    w.through(BTN_RIGHT, 2, "into the warp room");
    w.stay(120, "in the warp room");
    w.through(BTN_LEFT, 1, "out of it");
    w.through(BTN_LEFT, 0, "out of it");
    w.until_heard(8000, "back in the area");
  }
}

// On the way in it falls evenly with the picture, whatever the options say.
static void test_fades_with_the_picture() {
  Game g;
  two_areas(g);
  int last = g.music_volume(), falls = 0;
  CHECK(last == 128, "%d", last);
  for (int f = 0; f < 400 && g.room_index() == 0; ++f) {
    g.step(InputFrame{BTN_RIGHT});
    if (g.room_index()) break;
    const int now = g.music_volume();
    CHECK(g.music_id() == kWallSong && now <= last && last - now <= 20, "step by step (%d after %d)", now, last);
    falls += now < last;
    last = now;
  }
  CHECK(falls == 7 && last == 0, "all of it, before the room changes (%d steps, %d left)", falls, last);
}

// Asked for silence, there is silence at once, whatever is still being read.
static void test_silence_waits_for_nothing() {
  Speakers s;
  int heard = 0;
  for (int f = 0; f < 600 && !heard; ++f) {
    heard = s.hear(kWallSong, 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  CHECK(heard == 8000, "a song (%d)", heard);
  CHECK(s.hear(0, 1) == 0, "and none, though the volume is up");
  s.slow = 20;
  s.hear(kMineSong, 1);  // begun to be read ...
  for (int f = 0; f < 40; ++f) {  // ... and no longer wanted, read or not
    CHECK(s.hear(0, 1) == 0, "dropped (frame %d)", f);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  // One song for another: the first goes on until the next is there.
  s.slow = 0;
  for (heard = 0; heard != 8000;) heard = s.hear(kWallSong, 1);
  s.slow = 20;
  CHECK(s.hear(kMineSong, 1) == 8000, "no gap");
  for (int f = 0; f < 600 && heard != 16000; ++f) {
    heard = s.hear(kMineSong, 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  CHECK(heard == 16000, "and then the next (%d)", heard);
}

int main() {
  test_through_the_doors();
  test_to_the_warp_room_and_back();
  test_fades_with_the_picture();
  test_silence_waits_for_nothing();
  if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
  std::puts("all quiet door tests passed");
  return 0;
}
