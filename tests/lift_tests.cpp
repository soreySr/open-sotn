// The Outer Wall's lift as it is seen: the grates across its three ways in,
// shut, sliding apart and together, and the light that runs along its notice,
// on the letters alone. Made-up rooms, pictures and colours.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"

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

constexpr int kWide = 48, kHigh = 48, kDoorX = 344, kCageX = 372;  // tiles; px
constexpr int kDoorY[3] = {600, 376, 152};                         // lowest first
constexpr uint32_t kWall = 0xFF204060;

static void table(const char* id, std::vector<long long> v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) { t->set(v); return; }
  std::printf("no table %s\n", id);
  std::exit(1);
}

struct Bytes {
  std::ofstream f;
  Bytes(const fs::path& p, const char* tag) : f(p, std::ios::binary) { f.write(tag, 4); }
  void u16(int v) { f.put(char(v)).put(char(v >> 8)); }
  void u32(uint32_t v) { u16(int(v & 0xFFFF)), u16(int(v >> 16)); }
};

// Pictures of one rectangle each, frame 0 empty.
template <typename Fn>
static void picture(const fs::path& to, int frames, int w, int h, Fn&& index) {
  Bytes b(to, "RQIX");
  b.u16(frames + 1), b.u16(0), b.u16(0);
  for (int k = 0; k < frames; ++k) {
    b.u16(1), b.u16(0), b.u16(0), b.u16(w), b.u16(h), b.u16(0);
    for (int i = 0; i < w * h; ++i) b.f.put(char(index(i % w, i / w)));
  }
}

// The grate's rows go round fifteen reds, so each row says which it is.
static uint32_t grate_row(int v) { return rgb(uint8_t((1 + v % 15) * 255 / 31), 0, 0); }
// The notice's letters: a bar six px wide every sixteen; round each, two px
// of the shadow's black, which takes nothing away.
static int letter(int u, int v) { return v < 4 || v >= 20 ? 0 : u % 16 < 6 ? 1 : u % 16 < 8 ? 2 : 0; }

static void write_pack(const fs::path& dir, bool pictures) {
  fs::remove_all(dir);
  for (const char* d : {"rooms", "art", "sprites"}) fs::create_directories(dir / "pack" / d);
  std::ofstream(dir / "pack" / "pack.json")
      << R"({"format": 1, "id": "t", "start": "no1_00", "sprite_sets": "sprites", "stages": {"no1": {"tiles": "art/t.tiles"}}})";
  {
    Bytes t(dir / "pack" / "art" / "t.tiles", "RQTS");
    t.u32(1);
    for (int k = 0; k < 256; ++k) t.u32(kWall);
  }
  {
    Bytes p(dir / "pack" / "sprites" / "no1.palettes", "RQPL");
    p.u16(3), p.u16(0);
    for (int n : {0x209, 0x19C, 0x19F}) {
      p.u16(n);
      for (int c = 0; c < 16; ++c)
        p.u16(n == 0x209 ? (c ? 0x8000 | c : 0) : c == 1 ? (n == 0x19C ? 0x8421 : 0x8C63) : c ? 0x8000 : 0);
    }
  }
  const fs::path s = dir / "pack" / "sprites";
  picture(s / "no1_ovl1.isprites", 0, 0, 0, [](int, int) { return 0; });
  if (pictures) {
    picture(s / "no1_lift_grate.isprites", 1, 13, 48, [](int, int v) { return 1 + v % 15; });
    picture(s / "no1_notice.isprites", 2, 128, 24, letter);
  }
  std::ofstream r(dir / "pack" / "rooms" / "no1_00.json");
  r << "{\"id\": \"no1_00\", \"stage\": \"no1\", \"name\": \"r\", \"size\": [" << kWide << ", " << kHigh
    << "], \"spawn\": [4, 40], \"map\": [10, 10], \"objects\": [";
  int slot = 0;
  for (int f = 0; f < 3; ++f)
    r << "{\"name\": \"ow_lift_door\", \"x\": " << kDoorX << ", \"y\": " << kDoorY[f] << ", \"params\": " << f << ", \"slot\": " << ++slot << ", \"mode\": 0}, ";
  r << "{\"name\": \"ow_lift\", \"x\": " << kCageX << ", \"y\": " << kDoorY[0] << ", \"params\": 0, \"slot\": " << ++slot << ", \"mode\": 0}, "
    << "{\"name\": \"ow_lift_lever\", \"x\": 200, \"y\": 560, \"params\": 0, \"slot\": " << ++slot << ", \"mode\": 0}], \"swaps\": [";
  for (int f = 0; f < 3; ++f)
    for (int open = 0; open < 2; ++open)
      for (int k = 0; k < 3; ++k)
        r << (f + open + k ? ", " : "") << "{\"name\": \"lift_door_" << f << (open ? "_open" : "_shut") << "\", \"x\": 21, \"y\": " << kDoorY[f] / 16 - 1 + k
          << ", \"code\": " << (open ? 0 : 1) << ", \"picture\": 1}";
  const auto floor = [](int y) { for (int d : kDoorY) if (y == d / 16 + 2) return true; return y >= kHigh - 8; };
  r << "], \"codes\": [";
  for (int y = 0; y < kHigh; ++y) {
    r << (y ? ", \"" : "\"");
    for (int x = 0; x < kWide; ++x) r << (floor(y) ? "01" : "00");
    r << "\"";
  }
  r << "], \"fg\": {\"flags\": 0, \"rows\": [";
  for (int y = 0; y < kHigh; ++y) {
    r << (y ? ", \"" : "\"");
    for (int x = 0; x < kWide; ++x) r << "0001";
    r << "\"";
  }
  r << "]}}";
}

struct Play {
  Game g;
  Framebuffer fb{ORIGINAL_SCREEN_W, SCREEN_H};
  Play(const fs::path& dir, bool running) {
    std::string error;
    g.set_view_width(ORIGINAL_SCREEN_W);
    CHECK(g.load_packs({dir.string()}, error) > 0, "%s", error.c_str());
    CastleFlags f;
    f.no1_lift = running;
    g.set_castle_flags(f);
    g.jump_to_room(0);
    g.set_castle_flags(f);
  }
  // He stands left of the shaft at a floor's height for a few frames.
  void stand(int x, int y, int frames) {
    for (int k = 0; k < frames; ++k) g.place_player(x, y), g.step(InputFrame{0});
  }
  const Mechanism* find(Mechanism::Kind kind, int floor = 0) const {
    for (const Mechanism& m : g.mechanisms().list)
      if (m.kind == kind && (kind != Mechanism::Kind::OwLiftDoor || m.floor == floor)) return &m;
    return nullptr;
  }
  uint32_t at(int x, int y) { return fb.get(x - g.camera_x(), y - g.camera_y()); }
};

// What should show in column u, row v of a grate's place (px from its corner).
static uint32_t grate_at(int u, int v, int raised, int sunk) {
  const int meet = 34 - (2 * u + 1) * 14 / 26;
  if (v < meet - raised) return grate_row(v + raised);
  if (v >= meet + sunk) return grate_row(v - sunk);
  return kWall;
}
static int wrong(Play& p, int floor, int raised, int sunk) {
  p.g.render(p.fb);
  int n = 0;
  for (int v = 0; v < 48; ++v)
    for (int u = -1; u < 14; ++u) {
      const uint32_t want = u < 0 || u > 12 ? kWall : grate_at(u, v, raised, sunk);
      n += (p.at(kDoorX - 12 + u, kDoorY[floor] - 24 + v) & 0xFFFFFF) != (want & 0xFFFFFF);
    }
  return n;
}

static void test_shut(const fs::path& dir) {
  write_pack(dir, true);
  for (int floor = 0; floor < 3; ++floor) {
    Play p(dir, false);
    p.stand(260, kDoorY[floor], 200);
    CHECK(p.find(Mechanism::Kind::OwLiftDoor, floor), "door %d", floor);
    CHECK(wrong(p, floor, 0, 0) == 0, "floor %d: a whole grate (%d px off)", floor, wrong(p, floor, 0, 0));
    CHECK(p.g.room().code(21, kDoorY[floor] / 16) != 0, "and it stops him");
  }
}

static void test_slides(const fs::path& dir) {
  write_pack(dir, true);
  table("no1.lift_floors", {kDoorY[0], kDoorY[1], kDoorY[2], 0});
  table("no1.lift_shut", {2, 0x41, 0});
  table("no1.lift_open", {2, 0x40, 0});
  Play p(dir, true);
  bool opening = false;
  for (int k = 0; k < 200; ++k) {
    p.stand(260, kDoorY[0], 1);
    const Mechanism* d = p.find(Mechanism::Kind::OwLiftDoor, 0);
    if (!d) continue;
    if (d->raised == 5 && d->sunk == 5) opening = wrong(p, 0, 5, 5) == 0;
  }
  CHECK(opening, "both parts on their way, a pixel a frame");
  CHECK(wrong(p, 0, 20, 14) == 0, "open where the cage stands, a corner of each part left (%d)", wrong(p, 0, 20, 14));
  CHECK(p.g.room().code(21, kDoorY[0] / 16) == 0, "and he can pass");
  // He waits by the middle floor's grate: the cage comes, that one opens,
  // the lowest shuts behind it.
  bool came = false;
  for (int k = 0; k < 900 && !came; ++k) {
    p.stand(kDoorX - 20, kDoorY[1], 1);
    const Mechanism* d = p.find(Mechanism::Kind::OwLiftDoor, 1);
    came = d && d->raised == 20;
    if (d && !d->open) CHECK(d->raised == 0, "it stays shut till then");
  }
  CHECK(came, "the cage came");
  p.stand(260, kDoorY[1], 60);
  CHECK(wrong(p, 1, 20, 14) == 0, "open here");
  const Mechanism* low = p.find(Mechanism::Kind::OwLiftDoor, 0);
  CHECK(!low || (low->raised == 0 && low->sunk == 0), "shut there");
}

static void test_plain(const fs::path& dir) {
  write_pack(dir, false);
  Play p(dir, false);
  p.stand(260, kDoorY[0], 200);
  p.g.render(p.fb);
  int seen = 0;
  for (int v = 0; v < 48; ++v) seen += p.at(kDoorX - 12, kDoorY[0] - 24 + v) != kWall;
  CHECK(seen == 48, "without the picture, bars (%d)", seen);
}

// The notice: between its letters the wall is never touched.
static void test_notice(const fs::path& dir) {
  write_pack(dir, true);
  Play p(dir, false);
  p.stand(260, kDoorY[0], 200);
  Mechanism* lever = nullptr;
  for (Mechanism& m : const_cast<Mechanisms&>(p.g.mechanisms()).list)
    if (m.kind == Mechanism::Kind::OwLiftHandle) lever = &m;
  CHECK(lever, "the lever");
  if (!lever) return;
  p.g.render(p.fb);
  const Framebuffer bare = p.fb;
  bool coloured = false;
  for (int t = 1; t < 0x1E0; ++t) {
    lever->timer = 0x1E0 - t;
    p.g.render(p.fb);
    int spilt = 0;
    for (int v = 0; v < 24; ++v)
      for (int u = 0; u < 128; ++u) {
        const uint32_t c = p.fb.get(0x40 + u, 0xA0 + v);
        const uint32_t was = bare.get(0x40 + u, 0xA0 + v);
        if (letter(u, v) != 1) spilt += c != was;
        else coloured |= std::abs((red(c) - red(was)) - (blue(c) - blue(was))) > 12;
      }
    CHECK(spilt == 0, "frame %d: %d px beside the letters", t, spilt);
    if (spilt) return;
  }
  CHECK(coloured, "the letters take its colours");
}

int main() {
  const fs::path dir = fs::temp_directory_path() / "requiem_lift_tests";
  test_shut(dir / "a");
  test_slides(dir / "b");
  test_plain(dir / "c");
  test_notice(dir / "d");
  fs::remove_all(dir);
  if (!g_failures) std::printf("lift: all passed\n");
  return g_failures != 0;
}
