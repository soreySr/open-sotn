// The game over screen, and the game's way into and out of it; see
// game_over.h.
#include "requiem/game_over.h"

#include <algorithm>

#include "requiem/font.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/sound.h"
#include "requiem/sprites.h"

namespace rq {

namespace {
// How long the song lasts (1/60 s), from the disc's music table.
const GameTable<int> kSongFrames("game.game_over_song", 1);
constexpr int kWordsY = 96, kWordsH = 32;
constexpr int kGone = 256;  // a column whose top is past this has left the screen
}  // namespace

GameOver::GameOver(int music, int volume, uint32_t seed)
    : old_music_(music), old_volume_(volume), seed_(seed ? seed : 1) {
  for (Drip& d : drips_) d.wait = 1 + int(rand() & 31);
}

uint32_t GameOver::rand() {
  seed_ ^= seed_ << 13;
  seed_ ^= seed_ >> 17;
  seed_ ^= seed_ << 5;
  return seed_ >> 8;
}

int GameOver::frames_of(Phase p) {
  switch (p) {
    case Phase::Hush: return kHushFrames;
    case Phase::Melt: return kMeltFrames;
    case Phase::Kindle: return kKindleFrames;
    case Phase::Flash: return kStages * kStageFrames;
    case Phase::Stand: return kStandFrames;
    case Phase::Darken: return kDarkenFrames;
    default: return 0;
  }
}

// The columns: each waits a little, then its foot sinks a pixel a frame. Its
// head clings for ten of its frames, about every other one, and otherwise
// comes down a little faster than the foot, so the column shortens.
void GameOver::run_down() {
  for (Drip& d : drips_) {
    if (d.top > kGone) continue;
    if (d.wait > 0) { --d.wait; continue; }
    ++d.bottom;
    const bool clings = d.clinging < 10 && rand() % 2;
    if (clings) ++d.clinging;
    else d.top += rand() % 4 ? 1 : 2;
  }
}

bool GameOver::step(bool start) {
  if (phase_ == Phase::Over) return true;
  if (phase_ > Phase::Hush) {
    ++elapsed_;
    run_down();
  }
  if (cut_ > 0) --cut_;
  if (phase_ == Phase::Stand && start) {
    cut_ = kHushFrames;
    enter(Phase::Listen);
    return false;
  }
  if (phase_ == Phase::Listen) {  // until the song has ended
    if (cut_ >= 0 ? cut_ == 0 : elapsed_ >= kSongFrames[0]) enter(Phase::Darken);
    return false;
  }
  if (--left_ > 0) return false;
  enter(Phase(int(phase_) + 1));
  return phase_ == Phase::Over;
}

int GameOver::music() const {
  if (phase_ == Phase::Hush) return old_music_;
  return phase_ < Phase::Darken ? MU_LAND_OF_BENEDICTION : 0;
}

int GameOver::volume(int full) const {
  if (phase_ == Phase::Hush) return old_volume_ * left_ / kHushFrames;
  return cut_ >= 0 ? full * cut_ / kHushFrames : full;
}

// How bright the background is, and the words once they stand still (128: as it is).
int GameOver::brightness() const {
  if (phase_ == Phase::Darken) return left_;
  return phase_ == Phase::Over ? 0 : 128;
}

void GameOver::draw(Framebuffer& fb, const MenuGraphics* g, bool cover) const {
  if (phase_ == Phase::Hush) return;
  const int w = fb.width(), light = brightness();
  const bool melting = shows_game();
  const Framebuffer last = melting ? fb : Framebuffer(1, 1);
  fb.clear(rgb(0, 0, 0));
  MenuDraw as;
  as.shade = light;
  int words_y = kWordsY;
  const MenuImage* bg = g ? g->find("gameover_bg") : nullptr;
  if (!bg) {
    fb.fill_rect(0, 0, w, fb.height(), rgb(uint8_t(32 * light / 128), uint8_t(8 * light / 128), uint8_t(12 * light / 128)));
  } else if (cover && w > ORIGINAL_SCREEN_W) {
    // Zoomed about the middle; the words keep their size, and their place on it.
    Framebuffer whole(ORIGINAL_SCREEN_W, SCREEN_H);
    whole.clear(rgb(0, 0, 0));
    draw_menu_image(whole, *bg, 0, 0, as);
    const int seen = SCREEN_H * ORIGINAL_SCREEN_W / w, first = (SCREEN_H - seen) / 2;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < w; ++x) fb.put(x, y, whole.get(x * ORIGINAL_SCREEN_W / w, first + y * seen / fb.height()));
    const int middle = kWordsY + kWordsH / 2;
    words_y = SCREEN_H / 2 + (middle - SCREEN_H / 2) * w / ORIGINAL_SCREEN_W - kWordsH / 2;
  } else {
    draw_menu_image(fb, *bg, (w - ORIGINAL_SCREEN_W) / 2, 0, as);
  }
  if (phase_ >= Phase::Kindle) draw_words(fb, g, words_y);
  if (!melting) return;
  for (int x = 0; x < std::min(w, MAX_VIEW_W); ++x) {
    const Drip& d = drips_[size_t(x)];
    for (int y = d.top; y < std::min(d.bottom, fb.height()); ++y)
      fb.put(x, y, last.get(x, (y - d.top) * SCREEN_H / (d.bottom - d.top)));
  }
}

// The words: lighting up they are added in at a quarter, flashing in full
// (only pixels with the blend bit are; the others always cover), then drawn
// as they are.
void GameOver::draw_words(Framebuffer& fb, const MenuGraphics* g, int y) const {
  const int ox = (fb.width() - ORIGINAL_SCREEN_W) / 2;
  const bool kindling = phase_ == Phase::Kindle, flashing = phase_ == Phase::Flash;
  const int light = kindling ? 2 * (kKindleFrames - left_) : brightness();
  const MenuImage* words = g ? g->find("gameover_words") : nullptr;
  if (!words) {
    const uint8_t v = uint8_t(220 * light / 128 / (kindling ? 4 : 1));
    draw_text(fb, (fb.width() - text_width("GAME OVER") * 3) / 2, y + 6, "GAME OVER", rgb(v, v, v), 3);
    return;
  }
  const int stage = kindling ? 0 : flashing ? std::min(kStages - 1, (kStages * kStageFrames - left_) / kStageFrames) : kStages - 1;
  for (int v = 0; v < kWordsH; ++v)
    for (int u = 0; u < words->w; ++u) {
      const size_t at = size_t(stage * kWordsH + v) * size_t(words->w) + size_t(u);
      if (at >= words->index.size() || words->index[at] >= words->colours.size()) continue;
      const uint16_t c = words->colours[words->index[at]];
      const int x = ox + u;
      if (!c || x < 0 || x >= fb.width() || y + v < 0 || y + v >= fb.height()) continue;
      const bool adds = (kindling || flashing) && (c & 0x8000);
      const uint32_t ink = psx_rgb(c), under = adds ? fb.get(x, y + v) : 0;
      auto mix = [&](int from, int onto) {
        const int lit = from * light / 128;
        return uint8_t(std::min(255, onto + (adds && kindling ? lit / 4 : lit)));
      };
      fb.put(x, y + v, rgb(mix(red(ink), adds ? red(under) : 0), mix(green(ink), adds ? green(under) : 0),
                           mix(blue(ink), adds ? blue(under) : 0)));
    }
}

uint64_t GameOver::hash() const {
  uint64_t h = uint64_t(phase_) | uint64_t(left_) << 8 | uint64_t(uint32_t(cut_)) << 32;
  return (h ^ uint64_t(elapsed_) << 20) * 1099511628211ull ^ seed_;
}

// He is gone, in a game begun at the title screen.
void Game::start_game_over() {
  const int music = music_id(), volume = music_volume();
  over_ = std::make_unique<GameOver>(music, volume, frame_ | 1u);
  play_sfx(Mixer::RELEASE_LOOP);
  play_sfx(Mixer::FADE_OUT_SLOW);
  roar_ = hum_ = 0;
  stop_rain();
}

// The game itself stands still behind it. Afterwards: the title screen,
// its menu ready to load the file he was playing.
void Game::step_game_over(uint16_t held) {
  const bool start = held & ~raw_prev_ & BTN_START;
  prev_held_ = raw_prev_ = held;
  ++frame_;
  if (!over_->step(start)) return;
  over_.reset();
  // What a new start in a room doesn't clear by itself, since play never
  // broke off in the middle of it before.
  announcements_.clear();
  relic_msg_ = RelicMessage{};
  hero_lights_ = HeroLights{};
  mist_ = MistCloud{};
  shake_ = CameraShake{};
  red_tint_ = 0;
  const int slot = save_slot_;
  open_front_end(saves_.dir(), frame_ | 1u);
  front_->offer(slot);
}

}  // namespace rq
