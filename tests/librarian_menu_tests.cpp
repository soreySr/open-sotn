// The librarian's menu: each entry stands in the middle of the card, with the
// menu font's letters and with the boxes that stand in for them, and still does
// once the card has folded to a screen's title. Made-up labels and a made-up font.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "render.h"
#include "requiem/game_tables.h"
#include "requiem/librarian.h"
#include "requiem/sprites.h"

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

constexpr int kViews[] = {256, 320, 400, 480};
constexpr int kLeft = LibrarianScene::kCardX - LibrarianScene::kCardHalfW;

// Six labels of our own, long and short, one with a space; each has a first
// byte that would set it well to one side.
static const char* const kNames[6] = {"Wares", "Fights", "Old beasts", "Tune", "Go", "A stone"};
static void labels() {
  std::vector<long long> at, text;
  for (int i = 0; i < 6; ++i) {
    at.push_back(0x80181000 + (long long)text.size());
    text.push_back(i % 2 ? 9 : 0);
    for (const char* c = kNames[i]; *c; ++c) text.push_back(*c);
    text.push_back(0);
  }
  text.resize(68, 0);
  for (GameTableBase* t : game_tables()) {
    if (t->id() == std::string("librarian.labels")) CHECK(t->set(at), "the labels");
    if (t->id() == std::string("librarian.label_text")) CHECK(t->set(text), "their text");
  }
}

// A font whose letters are bars of 2 to 6 px, not all from the left of their picture.
static SpriteBank font() {
  SpriteBank bank;
  std::array<uint16_t, 16> white;
  white.fill(0x7FFF);
  white[0] = 0;
  bank.palettes.palettes[0] = white;
  bank.palettes.palettes[1] = white;
  SpriteSet menu;
  menu.frames.resize(96);
  for (int c = 1; c < 96; ++c) {
    SpriteSet::Part p;
    p.w = p.h = 8;
    p.palette = 1;
    p.index.assign(64, 0);
    const int wide = 2 + c % 5, from = c % 3;
    for (int y = 0; y < 7; ++y)
      for (int x = from; x < std::min(8, from + wide); ++x) p.index[size_t(y * 8 + x)] = 1;
    menu.frames[size_t(c)] = {p};
  }
  bank.sets["menu"] = menu;
  return bank;
}

// The first and last bright columns in some rows of the picture.
struct Ink { int left = 9999, right = -1; };
static Ink ink(const Framebuffer& fb, int x0, int x1, int y0, int y1) {
  Ink k;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x)
      if (red(fb.get(x, y)) > 200 && green(fb.get(x, y)) > 200) { k.left = std::min(k.left, x); k.right = std::max(k.right, x); }
  return k;
}
static bool centred(const Ink& k, int x0, int x1) {
  const int before = k.left - x0, after = x1 - 1 - k.right;
  return k.right >= k.left && std::abs(before - after) <= 1;
}

static LibrarianScene scene(const std::vector<int>& entries) {
  LibrarianScene l;
  l.menu = true;
  l.entries = entries;
  l.rows_h = int(entries.size()) * 8 + 4;
  l.m_step = 4;  // choosing
  l.m_t = 64;
  l.m_angle = 0x1000;
  return l;
}

static void test_menu(const char* what, const SpriteBank* bank, const std::vector<int>& entries) {
  for (const int view : kViews) {
    const int ox = (view - 256) / 2, x0 = kLeft + ox, x1 = x0 + 2 * LibrarianScene::kCardHalfW;
    LibrarianScene l = scene(entries);
    Framebuffer fb(view, 240);
    fb.clear(0);
    draw_librarian_card(fb, l, bank, ox);
    for (size_t i = 0; i < entries.size(); ++i) {
      const int y = LibrarianScene::kCardY - l.rows_h + 8 + int(i) * 16;
      const Ink k = ink(fb, x0, x1, y - 2, y + 10);
      CHECK(centred(k, x0, x1), "%s, view %d: \"%s\" goes %d to %d on the card's %d to %d", what, view,
            kNames[entries[i]], k.left, k.right, x0, x1 - 1);
    }
  }
}

// Each entry folded aside as its screen's title: in the middle of what is left of the card.
static void test_title(const char* what, const SpriteBank* bank, const std::vector<int>& entries) {
  for (size_t i = 0; i < entries.size(); ++i) {
    LibrarianScene l = scene(entries);
    l.m_sel = int(i);
    int cx[4], cy[4], u[4], v[4];
    l.m_step = 5;  // a screen is up
    l.m_t = 24;
    CHECK(l.title(cx, cy, u, v), "a title");
    Framebuffer fb(256, 240);
    fb.clear(0);
    draw_librarian_card(fb, l, bank, 0);
    const Ink k = ink(fb, cx[0] + 1, cx[1], cy[0] + 1, cy[2]);
    CHECK(std::abs((k.left - cx[0]) - (cx[1] - k.right)) <= 2 && k.right > k.left,
          "%s: \"%s\" as the title goes %d to %d on %d to %d", what, kNames[entries[i]], k.left, k.right, cx[0], cx[1]);
  }
}

int main() {
  labels();
  const SpriteBank bank = font();
  // (A card's face is kept by its entries, so each picture set has its own order of them.)
  test_menu("letters", &bank, {0, 5, 2, 3, 4});
  test_menu("boxes", nullptr, {5, 0, 2, 3, 4});
  test_title("letters", &bank, {0, 5, 2, 3, 4});
  test_title("boxes", nullptr, {5, 0, 2, 3, 4});
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("librarian menu tests ok\n");
  return g_failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
