// The small words that pop up by Alucard; see status_words.h.
#include "requiem/status_words.h"

#include <algorithm>
#include <array>

#include "render.h"
#include "requiem/framebuffer.h"
#include "requiem/game_tables.h"
#include "requiem/sprites.h"
#include "requiem/standin.h"
#include "requiem/trig.h"

namespace rq {
namespace {

// A row: left, top, right, bottom on the page, then two u16 (low byte
// first): the palette and the layout.
const GameTable<std::array<uint8_t, 8>> kWords("hero.words", status_word::COUNT);
const GameTable<uint8_t> kBuffWords("hero.buff_words", 16);

enum Layout { ALONE = 1, UP_AFTER = 2, RESIST_BEFORE = 3 };

struct Look {
  int u, v, w, h, palette, layout;
};
Look look_of(int which) {
  const auto& r = kWords[size_t(which)];
  return {r[0], r[1], r[2] - r[0], r[3] - r[1], r[4] | r[5] << 8, r[6] | r[7] << 8};
}

constexpr int kBelowHim = 32, kLowest = 0xE0, kLowestPlace = 0xD8;
constexpr int kHeldFor = 56, kRestsFor = 96, kSpeckLife = 12;
constexpr int kRightEnd = 0x180, kLeftEnd = -128, kTopLine = 32;
constexpr int kHalfHigh = 4, kSwellStep = 0x80, kStretch = 5;
constexpr int kLineHalf = 30, kShortHalf = 12;

// A little taller, a little lower, and back: once, over 32 frames.
void breathe(StatusWords::Word& w) {
  w.half_h = kHalfHigh + ((2 * isin(w.swell)) >> 12);
  w.swell = std::min(w.swell + kSwellStep, 0x1000);
}

// Faster every frame, ever longer and thinner.
void shoot(StatusWords::Word& w, int way) {
  w.vx += way * FX(1);
  w.x += w.vx;
  w.half_w += kStretch;
  if (w.half_h > 1) --w.half_h;
}

void open_by_him(StatusWords::Word& w, fx x, fx y) {
  const Look l = look_of(w.which);
  w.natural = w.half_w = l.w / 2;
  w.y = y + fx_from_int(kBelowHim);
  if (w.y > fx_from_int(kLowest)) w.y = fx_from_int(kLowestPlace);
  // The second piece of a word hangs on one side: the word makes room for it.
  const int aside = l.layout == UP_AFTER ? -6 : l.layout == RESIST_BEFORE ? 32 : 0;
  w.x = x + fx_from_int(aside);
  w.home = fx_from_int(l.layout == RESIST_BEFORE ? 0xB0 : 0x78);
  w.timer = kHeldFor;
  w.phase = StatusWords::Phase::Held;
}

}  // namespace

void StatusWords::say(int which) {
  if (!kWords.loaded() || which < 0 || which >= status_word::COUNT) return;
  Word w;
  w.which = which;
  words.push_back(std::move(w));
}

void StatusWords::update(fx his_x, fx his_y, bool on_ground, int margin) {
  clink = false;
  const fx right = fx_from_int(kRightEnd + margin), left = fx_from_int(kLeftEnd - margin);
  std::erase_if(words, [&](Word& w) {
    bool drops = false;
    switch (w.phase) {
      case Phase::Waiting:
        if (on_ground || stood) w.phase = Phase::Opening;
        return false;
      case Phase::Opening: open_by_him(w, his_x, his_y); break;
      case Phase::Held:
        breathe(w);
        if (--w.timer == 0) { w.vx = FX(6); w.phase = Phase::Leaving; }
        break;
      case Phase::Leaving:
        shoot(w, 1);
        if (w.x > right) {
          if (w.which == status_word::GUARD) return true;
          w.x = right;
          w.y = fx_from_int(kTopLine);
          w.vx = -FX(10);
          w.half_w = kLineHalf;
          w.phase = Phase::Returning;
        }
        break;
      case Phase::Returning:
        drops = true;
        w.x += w.vx;
        if (w.half_w > kShortHalf) w.half_w -= kStretch;
        if (w.x <= w.home) {
          w.x = w.home;
          w.half_w = w.natural;
          w.swell = 0;
          w.timer = kRestsFor;
          w.phase = Phase::Resting;
          clink = true;
        }
        break;
      case Phase::Resting:
        breathe(w);
        if (--w.timer == 0) { w.vx = -FX(6); w.phase = Phase::Going; }
        break;
      case Phase::Going:
        drops = true;
        shoot(w, -1);
        if (w.x < left) return true;
        break;
    }
    std::erase_if(w.specks, [](Speck& s) { ++s.y; return --s.left == 0; });
    if (drops) w.specks.push_back({fx_floor(w.x), fx_floor(w.y), kSpeckLife});
    return false;
  });
  stood = on_ground;
}

void StatusWords::show(FxList& out) const {
  constexpr const char* kPages = "fxpages";
  constexpr int kPage = 1;  // texture page 0x1A
  for (const Word& w : words) {
    if (!w.shown()) continue;
    const Look l = look_of(w.which);
    const int x = fx_floor(w.x), y = fx_floor(w.y), grown = 2 * (w.half_w - w.natural);
    const auto piece = [&](const Look& p, int from, int to) {
      const int top = y - w.half_h, bottom = y + w.half_h;
      out.quad({kPages, kPage, p.u, p.v, p.w, p.h, l.palette}, {from, to, from, to}, {top, top, bottom, bottom}, grey(0x80), 0, 2)
          .screen = true;
    };
    for (const Speck& s : w.specks) out.box(s.x, s.y, 1, 1, grey(0x80), 0, 2).screen = true;
    if (l.layout == UP_AFTER) {
      const Look up = look_of(status_word::PART_UP);
      piece(up, x + w.half_w, x + w.half_w + up.w + grown);
    } else if (l.layout == RESIST_BEFORE) {
      const Look resist = look_of(status_word::PART_RESIST);
      const int end = x - w.half_w - 3;
      piece(resist, end - resist.w - grown, end);
    }
    piece(l, x - w.half_w, x + w.half_w);
  }
}

int word_for_buff(int buff) {
  return kBuffWords.loaded() && buff >= 0 && size_t(buff) < kBuffWords.size() ? kBuffWords[size_t(buff)] : -1;
}

const char* status_word_name(int which) {
  static constexpr const char* kNames[status_word::COUNT] = {
      "GUARD", "POISON", "CURSE", "STONE", "", "UP", "RESIST", "", "DEF", "ATT", "LCK", "INT", "STR",
      "FIR", "ICE", "THUN", "CURSE", "HOLY", "STONE", "DARK", ""};
  return which >= 0 && which < status_word::COUNT ? kNames[which] : "";
}

void draw_status_words(Framebuffer& fb, const StatusWords& words, const SpriteBank* bank, int screen_x) {
  if (words.words.empty()) return;
  FxList list;
  words.show(list);
  const SpriteSet* page = bank ? bank->find("fxpages") : nullptr;
  if (page && page->has_frame(1)) {
    draw_fx(fb, list, bank, 2, 2, 0, 0, screen_x);
    return;
  }
  size_t at = 0;
  for (const StatusWords::Word& w : words.words) {  // as show() lists them: specks, second piece, word
    if (!w.shown()) continue;
    for (size_t k = 0; k < w.specks.size(); ++k) ++at;
    const int layout = look_of(w.which).layout;
    const int second = layout == UP_AFTER ? status_word::PART_UP : status_word::PART_RESIST;
    const auto box = [&](const FxPrim& p, int which) {
      const int from = std::min(p.x[0], p.x[1]), to = std::max(p.x[0], p.x[1]);
      draw_standin(fb, from + screen_x, p.y[0], to - from, p.y[2] - p.y[0], Standin::Effect, status_word_name(which));
    };
    if (layout != ALONE) box(list.prims[at++], second);
    box(list.prims[at++], w.which);
  }
}

}  // namespace rq
