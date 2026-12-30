// The numbers of blows and cures; see hit_numbers.h.
#include "requiem/hit_numbers.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "render.h"
#include "requiem/font.h"
#include "requiem/framebuffer.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq {
namespace {

// --- the figures, on texture page 0x1A ---
constexpr const char* kPages = "fxpages";
constexpr int kPage = 1;
constexpr int kFiguresU = 32, kFiguresV = 64, kFigureStep = 8, kFigureH = 9;
constexpr int kNarrow = 6;  // of the 8 px, for the numbers on others
FxList::Page figure(int digit, int width, int palette) {  // they run 1, 2 ... 9, 0
  return {kPages, kPage, kFiguresU + (digit + 9) % 10 * kFigureStep, kFiguresV, width, kFigureH, palette};
}
constexpr FxList::Page kCritical{kPages, kPage, 32, 74, 34, 8, 0}, kGuard{kPages, kPage, 67, 74, 22, 8, 0};

// The burst's three pictures, side by side on the same page.
constexpr int kBurstU = 128, kBurstV = 96, kBurstColours = 0x199, kBurstBeat = 2;

// Colours: each has a second one right after it, which the numbers on others
// flicker with.
constexpr int kGuardColours = 0x1B0, kRed = 0x1B2, kBlue = 0x1B4, kViolet = 0x1B6, kGreen = 0x1B8;

int colours_of(HitNumbers::Blow b) {
  switch (b) {
    case HitNumbers::Blow::Critical: return kViolet;
    case HitNumbers::Blow::Absorbed: return kBlue;
    case HitNumbers::Blow::Guarded: return kGuardColours;
    default: return kRed;
  }
}
int colours_of(const HitNumbers::Taken& n) { return n.cure ? kGreen : n.amount ? kRed : kBlue; }

// What the specks are, and the engine's own figures when there are no pictures.
FxColour flat(int colours) {
  constexpr int LIT = 0xFF, DIM = 0x40;
  return {colours == kBlue || colours == kGreen ? DIM : LIT, colours == kGreen || colours == kGuardColours ? LIT : DIM,
          colours == kBlue || colours == kViolet || colours == kGuardColours ? LIT : DIM};
}

// --- on others ---
constexpr int kAbove = 16, kWordAbove = 24;  // of the spot: the figures, "CRITICAL!!"
constexpr int kFigureApart = 4;
constexpr int kSmear = 23, kTall = 10, kFoot = 5;
constexpr int kSwellFrames = 4, kFading = 5;

int risen(const HitNumbers::Dealt& n) { return n.at.y - n.age / 2; }

// --- his own ---
constexpr int kOverHim = 16;
constexpr int kLoop = 8;              // px from its way, once round
constexpr int kFlightFrames = 16, kFlightHalf = 2;
constexpr int kTaller = 2;            // half its height over half its width
constexpr int kFiguresLap = 3;
constexpr int kPull = 2;              // px a frame, each way
constexpr int kSpeckLife = 12;
// Where it flies, from the health display's corner.
constexpr int kPlaceX = 11, kPlaceY = 51;

// Up to where it comes apart: so many frames each, in which half its width
// grows or shrinks by one a frame, and it rises with it or not.
struct Beat { int frames, grows; bool rises, flies; };
constexpr Beat kBeats[] = {
    {8, 1, true, false},  {4, -1, false, false}, {4, 1, true, false}, {4, -1, false, false}, {24, 0, false, false},
    {kFlightFrames, -1, false, true},
    {5, 1, false, false}, {3, -1, false, false}, {1, 0, false, false}, {3, 1, false, false}, {3, -1, false, false},
    {21, 0, false, false}};
constexpr int all_beats() {
  int n = 0;
  for (const Beat& b : kBeats) n += b.frames;
  return n;
}
static_assert(HitNumbers::LANDS == 8 + 4 + 4 + 4 + 24 + kFlightFrames);
static_assert(HitNumbers::TAKEN_FRAMES == all_beats() + 12);

// The frame of its flight, 1 to 16; 0: it isn't flying.
int flight_frame(int age) {
  const int k = age - (HitNumbers::LANDS - kFlightFrames);
  return k >= 1 && k <= kFlightFrames ? k : 0;
}

std::vector<int> digits_from_right(int n) {
  std::vector<int> d;
  do d.push_back(n % 10); while (n /= 10);
  return d;
}

bool has_figures(const SpriteBank* bank) {
  const SpriteSet* page = bank ? bank->find(kPages) : nullptr;
  if (!page || !page->has_frame(kPage)) return false;
  for (int c = kGuardColours; c <= kGreen; ++c)
    if (!bank->palettes.find(c)) return false;
  return true;
}

void write_plain(Framebuffer& fb, int x, int y, const std::string& text, int colours) {
  const FxColour c = flat(colours);
  draw_text_shadowed(fb, x - text_width(text) / 2, y - 2, text, rgb(uint8_t(c.r), uint8_t(c.g), uint8_t(c.b)));
}

}  // namespace

void HitNumbers::strike(Blow kind, int amount, Spot room) {
  if (dealt.size() < MOST_DEALT) dealt.push_back({kind, std::clamp(amount, 0, 9999), room, 0});
}

void HitNumbers::burst(Spot room) {
  if (bursts.size() >= MOST_BURSTS) return;
  const auto up_to_7 = [this] { return int((scatter = scatter * 1664525u + 1013904223u) >> 29); };
  const int right = up_to_7(), down = up_to_7();
  bursts.push_back({{room.x - BURST_SIZE / 2 + right, room.y - BURST_SIZE / 2 + 3 + down}, 0});
}

void HitNumbers::take(int amount, bool cure, Spot picture) {
  if (taken.size() < MOST_TAKEN) taken.push_back({std::clamp(amount, 0, 9999), cure, picture, 0, {}});
}

void HitNumbers::update(Spot display, Spot view, bool still) {
  if (!still) {
    std::erase_if(dealt, [](Dealt& n) { return ++n.age >= DEALT_FRAMES; });
    std::erase_if(bursts, [](Burst& b) { return ++b.age >= BURST_FRAMES; });
  }
  std::erase_if(taken, [&](Taken& n) {
    if (++n.age >= TAKEN_FRAMES) return true;
    std::erase_if(n.specks, [](Speck& s) { ++s.y; return --s.left == 0; });
    if (flight_frame(n.age)) {  // left behind where it flies by: in the room
      const Pose p = pose(n, display);
      n.specks.push_back({p.x + view.x, p.y + kOverHim + view.y, kSpeckLife});
    }
    return false;
  });
}

HitNumbers::Pose HitNumbers::pose(const Taken& n, Spot display) {
  Pose p;
  int up = 0, half = 0, left = n.age, flown = 0;
  for (const Beat& b : kBeats) {
    const int k = std::min(left, b.frames);
    left -= k;
    half += b.grows * k;
    if (b.flies) { half = std::max(half, kFlightHalf); flown = k; }
    if (b.rises) up += k;
  }
  p.half_w = half;
  p.half_h = half + kTaller;
  const Spot start{n.from.x, n.from.y - up};
  if (flown) {
    const Spot place{display.x + kPlaceX, display.y + kPlaceY};
    const int to_go = kFlightFrames - flown, turn = flown * (0x1000 / kFlightFrames);
    p.x = place.x + (start.x - place.x) * to_go / kFlightFrames + (icos(turn) * kLoop >> 12);
    p.y = place.y + (start.y - place.y) * to_go / kFlightFrames - (isin(turn) * kLoop >> 12);
  } else {
    p.x = start.x;
    p.y = start.y;
  }
  p.y -= kOverHim;
  // Pulled apart, it gets flatter in two frames of every four.
  p.pulled = left * kPull;
  p.half_h -= left / 4 * 2 + (left % 4 == 3);
  return p;
}

void HitNumbers::show_bursts(FxList& out) const {
  for (const Burst& b : bursts) {
    const auto [x, y] = b.corner;
    const int cell = b.age / kBurstBeat;
    out.quad({kPages, kPage, kBurstU + cell * BURST_SIZE, kBurstV, BURST_SIZE, BURST_SIZE, kBurstColours},
             {x, x + BURST_SIZE, x, x + BURST_SIZE}, {y, y, y + BURST_SIZE, y + BURST_SIZE}, grey(0x80), blend_mode::NONE);
  }
}

void HitNumbers::show_dealt(FxList& out) const {
  for (const Dealt& n : dealt) {
    if (n.age < 1) continue;
    const int y = risen(n), colours = colours_of(n.kind) + (n.age & 1);
    const int blend = n.age >= DEALT_FRAMES - kFading ? blend_mode::HALF : blend_mode::NONE;
    const int swell = n.age <= kSwellFrames ? n.age : std::max(0, 2 * kSwellFrames - n.age);
    const auto swelling = [&](FxList::Page page, int x, int middle, int half_w) {
      page.palette = colours;
      out.patch(page, x, middle, half_w + swell, kFoot + swell, 0, grey(0x80), blend);
    };
    if (n.kind == Blow::Guarded) {
      swelling(kGuard, n.at.x, y - kAbove, kGuard.w / 2);
      continue;
    }
    // (The first of the figures lies on top of the next.)
    const std::vector<int> digits = digits_from_right(n.amount);
    int x = n.at.x + kFigureApart * int(digits.size()) / 2 - kFigureApart;
    for (const int d : digits) {
      const FxList::Page page = figure(d, kNarrow, colours);
      if (n.kind == Blow::Critical) {
        swelling(page, x, y - kAbove, kNarrow / 2);
      } else {
        const int half = std::max(kNarrow / 2, kSmear - n.age), bottom = y - kAbove + kFoot, top = bottom - std::min(kTall, n.age);
        out.quad(page, {x - half, x + half, x - kNarrow / 2, x + kNarrow / 2}, {top, top, bottom, bottom}, grey(0x80), blend);
      }
      x -= kFigureApart;
    }
    if (n.kind == Blow::Critical) swelling(kCritical, n.at.x, y - kWordAbove, kCritical.w / 2);
  }
}

void HitNumbers::show_taken(FxList& out, Spot display, Spot view) const {
  for (const Taken& n : taken) {
    const int colours = colours_of(n);
    for (const Speck& s : n.specks) out.box(s.x - view.x, s.y - view.y, 1, 1, flat(colours), blend_mode::NONE);
    const Pose p = pose(n, display);
    if (p.half_w <= 0 || p.half_h <= 0) continue;
    const std::vector<int> digits = digits_from_right(n.amount);
    const int apart = 2 * p.half_w - kFiguresLap, last = p.x + p.half_w * (int(digits.size()) - 1);
    for (size_t k = digits.size(); k-- > 0;) {  // (the last of the figures lies on top)
      const int x = last - apart * int(k), top = x - p.pulled, bottom = x + p.pulled;
      out.quad(figure(digits[k], kFigureStep, colours), {top - p.half_w, top + p.half_w, bottom - p.half_w, bottom + p.half_w},
               {p.y - p.half_h, p.y - p.half_h, p.y + p.half_h, p.y + p.half_h}, grey(0x80), blend_mode::NONE);
    }
  }
}

void draw_bursts(Framebuffer& fb, const HitNumbers& numbers, const SpriteBank* bank, HitNumbers::Spot off) {
  if (numbers.bursts.empty()) return;
  const SpriteSet* page = bank ? bank->find(kPages) : nullptr;
  FxList list;
  if (page && page->has_frame(kPage) && bank->palettes.find(kBurstColours)) {
    numbers.show_bursts(list);
  } else {  // stand-in: a small light, shrinking
    for (const HitNumbers::Burst& b : numbers.bursts) {
      const int size = HitNumbers::BURST_FRAMES + 2 - b.age, in = (HitNumbers::BURST_SIZE - size) / 2;
      list.box(b.corner.x + in, b.corner.y + in, size, size, {200, 200, 160}, blend_mode::ADD);
    }
  }
  draw_fx(fb, list, bank, 1, 1, off.x, off.y, 0);
}

void draw_dealt_numbers(Framebuffer& fb, const HitNumbers& numbers, const SpriteBank* bank, HitNumbers::Spot off) {
  if (numbers.dealt.empty()) return;
  if (has_figures(bank)) {
    FxList list;
    numbers.show_dealt(list);
    draw_fx(fb, list, bank, 1, 1, off.x, off.y, 0);
    return;
  }
  for (const HitNumbers::Dealt& n : numbers.dealt) {
    if (n.age < 1) continue;
    const int x = n.at.x - off.x, y = risen(n) - off.y, colours = colours_of(n.kind);
    if (n.kind == HitNumbers::Blow::Critical) write_plain(fb, x, y - kWordAbove, "CRITICAL!!", colours);
    write_plain(fb, x, y - kAbove, n.kind == HitNumbers::Blow::Guarded ? "GUARD" : std::to_string(n.amount), colours);
  }
}

void draw_taken_numbers(Framebuffer& fb, const HitNumbers& numbers, const SpriteBank* bank, HitNumbers::Spot display,
                        HitNumbers::Spot view, HitNumbers::Spot off) {
  if (numbers.taken.empty()) return;
  FxList list;
  if (has_figures(bank)) {
    numbers.show_taken(list, display, view);
  } else {
    for (const HitNumbers::Taken& n : numbers.taken) {
      const HitNumbers::Pose p = HitNumbers::pose(n, display);
      for (const HitNumbers::Speck& s : n.specks) list.box(s.x - view.x, s.y - view.y, 1, 1, flat(colours_of(n)), blend_mode::NONE);
      if (n.age > 0) write_plain(fb, p.x - off.x, p.y - off.y, std::to_string(n.amount), colours_of(n));
    }
  }
  draw_fx(fb, list, bank, 1, 1, off.x, off.y, 0);
}

}  // namespace rq
