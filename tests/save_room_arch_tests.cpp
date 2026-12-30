// The save rooms' ornament hangs in front of their arch. Both come in one
// shared picture (animation set 12), whose first part lies on top, as in every
// other picture of the original's; the arch used to be laid over the ornament.
// With made-up pictures, loaded the way the disc's are.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/room.h"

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

constexpr uint32_t kOrnament = 0xFFFF0000u, kArch = 0xFF00FF00u, kOther = 0xFF0000FFu;

struct Piece { int x, y, w, h; uint32_t colour; bool holes; };

// A set as the importer writes it (RQOB). A piece with holes is see-through
// in every other column.
static void write_set(const fs::path& path, const std::vector<std::vector<Piece>>& frames) {
  std::ofstream f(path, std::ios::binary);
  const auto put = [&f](uint32_t v, int bytes) { for (int k = 0; k < bytes; ++k) f.put(char(v >> (8 * k))); };
  f.write("RQOB", 4);
  put(uint32_t(frames.size()), 4);
  for (const auto& frame : frames) {
    put(uint32_t(frame.size()), 2);
    for (const Piece& p : frame) {
      for (int v : {p.x, p.y, p.w, p.h}) put(uint32_t(v), 2);
      for (int k = 0; k < p.w * p.h; ++k) put(p.holes && k % p.w % 2 ? 0 : p.colour, 4);
    }
  }
}

// One room with these pieces in it, shown.
struct Shown {
  Framebuffer fb;
  int left = 0, top = 0;  // where the room's corner is in the picture
  uint32_t at(int x, int y) const { return fb.get(x + left, y + top) | 0xFF000000u; }
};
static Shown show(const fs::path& dir, const std::string& objects, int view) {
  {
    std::ofstream f(dir / "rooms" / "sav_00.room");
    f << "name Save\nsize 16 16\nspawn 3 11\n" << objects << "---codes\n";
    for (int y = 0; y < 16; ++y) {
      for (int x = 0; x < 16; ++x) f << (x == 0 || x == 15 || y == 0 || y >= 12 ? "03" : "00");
      f << "\n";
    }
  }
  Shown s;
  Game g;
  g.set_view_width(view);
  std::string error;
  CHECK(g.load_world_dir((dir / "rooms").string(), error) == 1, "the room loads: %s", error.c_str());
  for (int k = 0; k < 3; ++k) g.step(InputFrame{0});
  g.render(s.fb);
  s.left = (s.fb.width() - 256) / 2;
  // (Up and down, from the last row of the arch, clear of his health.)
  while (s.top > -40 && s.at(186, 47) != kArch) --s.top;
  CHECK(s.at(186, 48) != kArch, "the arch ends where it should");
  return s;
}

int main() {
  const fs::path dir = fs::temp_directory_path() /
                       ("requiem_arch_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(dir / "rooms");
  fs::create_directories(dir / "objects");
  // The ornament (32 x 40 px) first, then the arch's halves behind its upper part.
  const std::vector<Piece> hung = {{-16, -20, 32, 40, kOrnament, true}, {-64, -28, 64, 28, kArch, false}, {0, -28, 64, 28, kArch, false}};
  const std::vector<Piece> arch(hung.begin() + 1, hung.end()), other = {{-16, -20, 32, 40, kOther, false}};
  const fs::path set6 = dir / "objects" / "dra6.sprites", set12 = dir / "objects" / "dra12.sprites";
  write_set(set6, {{}, hung, hung});

  for (const int view : {256, 342, 520}) {
    // In one picture, of either set: the save rooms' and the corridors'.
    write_set(set12, {{}, {}, hung, hung});
    for (const int kind : {0, 1, 3, 4}) {
      const Shown s = show(dir, "object room_foreground 128 48 " + std::to_string(kind) + "\n", view);
      int covered = 0, wrong = 0;
      for (int y = 28; y < 68; ++y)
        for (int x = 112; x < 144; ++x) {
          const uint32_t c = s.at(x, y);
          const bool metal = (x - 112) % 2 == 0;
          covered += metal && c == kArch;
          wrong += metal ? c != kOrnament : (y < 48) != (c == kArch);
        }
      CHECK(!covered, "view %d, kind %d: the arch covers %d px of the ornament", view, kind, covered);
      CHECK(!wrong, "view %d, kind %d: %d px not as they should be", view, kind, wrong);
      CHECK(s.at(70, 30) == kArch && s.at(186, 30) == kArch, "view %d, kind %d: the arch at both sides", view, kind);
    }
    // In two at one priority: the object with the lower slot is on top,
    // whichever the room lists first.
    write_set(set12, {{}, {}, arch, other});
    const std::string a = "object room_foreground 128 48 1 ", o = "object room_foreground 128 48 4 ";
    for (const bool other_first : {false, true})
      for (const bool other_on_top : {false, true}) {
        const std::string arch_line = a + (other_on_top ? "9 0\n" : "5 0\n"), other_line = o + (other_on_top ? "5 0\n" : "9 0\n");
        const Shown s = show(dir, other_first ? other_line + arch_line : arch_line + other_line, view);
        CHECK(s.at(128, 40) == (other_on_top ? kOther : kArch), "view %d: listed %s, meant %s", view,
              other_first ? "first" : "last", other_on_top ? "on top" : "behind");
        CHECK(s.at(128, 55) == kOther, "view %d: below the arch it always shows", view);
      }
  }
  std::error_code ec;
  fs::remove_all(dir, ec);
  std::printf(g_failures ? "%d failures\n" : "all passed\n", g_failures);
  return g_failures ? 1 : 0;
}
