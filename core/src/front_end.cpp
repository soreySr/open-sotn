// The title screen and the file menu; see front_end.h.
#include "requiem/front_end.h"

#include <algorithm>
#include <cstdio>

#include "render.h"
#include "requiem/font.h"
#include "requiem/input.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"

namespace rq {

namespace {

constexpr int kFadeTitle = 8;   // brightness a frame (0-128)
constexpr int kFadeMenu = 16;   // mask a frame (0-255)
constexpr int kCardX = 24, kCardY = 56, kCardGap = 256;
constexpr int kSummaryX = 104, kSummaryY = 88;
constexpr int kCrossPicture = 0xE9, kTrianglePicture = 0xEB;  // in the menu font
constexpr uint16_t kDirs = BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT;
constexpr uint16_t kDecide = BTN_JUMP | BTN_START;
constexpr uint16_t kBack = BTN_BACKDASH;
// The name entry's letter grid, as the original's: 8 x 4, two blanks last.
constexpr const char* kLetters = "abcdefghijklmnopqrstuvwxyz&!-.'  ";
// The name being typed and its blinking cursor: the first letter's corner, on
// the line of the name's window (the window's own corner is 112, 48).
constexpr int kNameX = 128, kNameY = 72;
const char* const kMenuItems[FrontEnd::ROWS] = {"new file", "load file", "rename file", "copy file", "erase file", "options"};
constexpr int kMenuX = 32, kMenuY = 92, kMenuRight = 24, kMenuDown = 22;  // each row a step right and down

// Block positions in a card window (the original's: 3 across, rows going up).
int block_x(int slot) { return kCardX + 8 + (slot % kSlotsPerCard % 3) * 24 + (slot / kSlotsPerCard) * kCardGap; }
int block_y(int slot) { return 144 - (slot % kSlotsPerCard / 3) * 16; }

// How bright what isn't chosen is (128 as it is): the cards' blocks as the
// original's, the menus' rows less dimmed, so that they still read well.
constexpr int kOtherBlock = 64, kOtherRow = 88, kGreyedRow = 44;
// The chosen block swings between these over 32 frames, as the original's.
int chosen_block_shade(uint32_t timer) {
  const int t = int(timer % 32);
  return 128 + (t < 16 ? 15 - t : t - 16) * 8;
}

}  // namespace

FrontEnd::FrontEnd(SaveStore* saves, FrontSettings* settings, uint32_t seed)
    : saves_(saves), settings_(settings), seed_(seed ? seed : 1) {
  go(Screen::Title);
}

uint32_t FrontEnd::rand() {
  seed_ ^= seed_ << 13;
  seed_ ^= seed_ >> 17;
  seed_ ^= seed_ << 5;
  return seed_;
}

int FrontEnd::glyph_of(char c) {
  if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  if (c >= 'a' && c <= 'z') return c - 'a';
  switch (c) {
    case '&': return 26;
    case '!': return 27;
    case '-': return 28;
    case '.': return 29;
    case '\'': return 30;
    case '?': return 31;
    default: return 38;  // space
  }
}

void FrontEnd::go(Screen s) {
  screen_ = s;
  timer_ = 0;
  step_ = 0;
  switch (s) {
    case Screen::Title:
      fade_ = 0;
      shine_state_ = shine_count_ = shine_pic_ = 0;
      break;
    case Screen::Menu:
      if (fade_ == 0) step_ = 1;  // coming back from a sub-screen: no fade
      break;
    default:
      step_ = 1;
      break;
  }
}

void FrontEnd::show_logo(Movie film) {
  if (!film.pictures()) return;
  logo_ = std::move(film);
  go(Screen::Logo);
}

int FrontEnd::music() const {
  if (screen_ == Screen::Logo) return kLogoSound;
  return screen_ == Screen::Title ? 0 : MU_PRAYER;
}

FrontEnd::Action FrontEnd::step(uint16_t held, std::vector<int>& sounds) {
  uint16_t pressed = held & ~prev_held_;
  for (int b = 0; b < 16; ++b) {
    if (!(held & (1 << b))) { repeat_[b] = 0; continue; }
    const int t = ++repeat_[b];
    if ((1 << b) & kDirs && t >= 16 && (t - 16) % 4 == 0) pressed |= uint16_t(1 << b);
  }
  prev_held_ = held;
  ++timer_;
  if (leaving_) {  // fading out of the menus: into the game, or back to the title
    if (screen_ == Screen::Title) leaving_ = false;
    fade_ = std::min(255, fade_ + kFadeMenu);
    if (fade_ < 255) return Action::None;
    leaving_ = false;
    const Action a = pending_;
    pending_ = Action::None;
    if (a == Action::None) go(Screen::Title);
    return a;
  }
  switch (screen_) {
    case Screen::Logo:
      if (int(timer_) >= logo_.length() || (pressed & (BTN_START | BTN_JUMP | BTN_ATTACK2))) {
        logo_ = Movie{};
        go(Screen::Title);
      }
      break;
    case Screen::Title: return step_title(pressed, sounds);
    case Screen::Menu: return step_menu(pressed, sounds);
    case Screen::Grid: return step_grid(pressed, sounds);
    case Screen::Name: return step_name(pressed, sounds);
    case Screen::Options: return step_options(pressed, sounds);
    case Screen::Files: step_files(pressed, sounds); return Action::None;
  }
  return Action::None;
}

// The logo's shimmer (the original's AnimateTitleLogo for its large
// sprite): now and then it brightens through three pictures and back.
void FrontEnd::step_shine() {
  if (shine_state_ == 0) {
    if ((rand() & 127) == 0) { shine_state_ = 1; shine_count_ = 6; shine_pic_ = 1; }
    return;
  }
  if (--shine_count_ > 0) return;
  switch (shine_state_) {
    case 1: shine_state_ = 2; shine_count_ = 6 + int(rand() & 7); shine_pic_ = 2; break;
    case 2: shine_state_ = 3; shine_count_ = 5; shine_pic_ = 3; break;
    case 3: shine_state_ = 4; shine_count_ = 5; shine_pic_ = 2; break;
    case 4: shine_state_ = 5; shine_count_ = 6; shine_pic_ = 1; break;
    case 5: shine_state_ = 6; shine_count_ = 6; shine_pic_ = 0; break;
    case 6:
      if ((rand() & 3) != 0) { shine_state_ = 1; shine_count_ = 6; shine_pic_ = 1; }
      else { shine_state_ = 7; shine_count_ = 6; }
      break;
    default: shine_state_ = 0; break;
  }
}

FrontEnd::Action FrontEnd::step_title(uint16_t pressed, std::vector<int>& sounds) {
  step_shine();
  switch (step_) {
    case 0:  // fading in
      fade_ = std::min(128, fade_ + kFadeTitle);
      if (fade_ == 128) step_ = 1;
      break;
    case 1:
      if (pressed & (BTN_START | BTN_JUMP)) {
        sound(sounds, sfx::START_SLAM_B);
        step_ = 2;
      }
      break;
    case 2:  // fading out, then the menu
      fade_ = std::max(0, fade_ - kFadeTitle);
      if (fade_ == 0) {
        fade_ = 255;
        cursor_ = offered_ >= 0 ? 1 : 0;
        go(Screen::Menu);
      }
      break;
  }
  return Action::None;
}

FrontEnd::Action FrontEnd::step_menu(uint16_t pressed, std::vector<int>& sounds) {
  switch (step_) {
    case 0:  // the black mask lifting
      fade_ = std::max(0, fade_ - kFadeMenu);
      if (fade_ == 0) step_ = 1;
      return Action::None;
    default: break;
  }
  if (pressed & BTN_UP) { cursor_ = (cursor_ + ROWS - 1) % ROWS; sound(sounds, sfx::UI_MP_FULL); }
  if (pressed & BTN_DOWN) { cursor_ = (cursor_ + 1) % ROWS; sound(sounds, sfx::UI_MP_FULL); }
  if (pressed & kDecide) {
    if (cursor_ >= LOAD_FILE && cursor_ <= ERASE_FILE && !any_save()) {
      sound(sounds, sfx::UI_ERROR);
    } else {
      sound(sounds, sfx::UI_CONFIRM);
      if (cursor_ == OPTIONS) {
        go(Screen::Options);
        cursor_ = 0;
      } else if (cursor_ >= RENAME_FILE) {
        open_files(Row(cursor_));
      } else {
        load_ = cursor_ == LOAD_FILE;
        task_ = Row(cursor_);
        // The first empty block for a new file, the first save for loading.
        grid_ = 0;
        for (int i = 0; i < kSaveSlots; ++i)
          if (saves_ && saves_->has(i) == load_) { grid_ = i; break; }
        if (load_ && offered_ >= 0) grid_ = offered_;
        go(Screen::Grid);
      }
    }
  } else if (pressed & kBack) {
    leaving_ = true;  // back to the title
    pending_ = Action::None;
  }
  return Action::None;
}

// The cards' cursor: up and down go round a card, left and right across both,
// and a shoulder button goes to the same block of the other card.
void FrontEnd::move_on_cards(uint16_t pressed, std::vector<int>& sounds) {
  const int card = grid_ / kSlotsPerCard, block = grid_ % kSlotsPerCard;
  int col = block % 3, row = block / 3, c = card;
  const int before = grid_;
  if (pressed & BTN_UP) row = (row + 1) % 5;
  if (pressed & BTN_DOWN) row = (row + 4) % 5;
  if (pressed & BTN_RIGHT) { if (++col > 2) { col = 0; c ^= 1; } }
  if (pressed & BTN_LEFT) { if (--col < 0) { col = 2; c ^= 1; } }
  grid_ = c * kSlotsPerCard + row * 3 + col;
  if (grid_ != before) sound(sounds, sfx::UI_MOVE);
  if (pressed & (BTN_MIST | BTN_BAT | BTN_WOLF | BTN_L2)) {
    grid_ = (grid_ + kSlotsPerCard) % kSaveSlots;
    sound(sounds, sfx::UI_MP_FULL);
  }
}

FrontEnd::Action FrontEnd::step_grid(uint16_t pressed, std::vector<int>& sounds) {
  move_on_cards(pressed, sounds);
  const bool used = saves_ && saves_->has(grid_);
  if (pressed & kDecide) {
    if (used != load_ || (saves_ && saves_->unreadable(grid_))) {
      sound(sounds, sfx::UI_ERROR);  // a new file needs an empty block; loading needs a save
    } else if (load_) {
      sound(sounds, sfx::UI_CONFIRM);
      slot_ = grid_;
      leaving_ = true;
      pending_ = Action::LoadGame;
    } else {
      sound(sounds, sfx::UI_CONFIRM);
      name_ = std::string(kNameLength, ' ');
      name_pos_ = 0;
      letter_ = 0;
      go(Screen::Name);
    }
  } else if (pressed & kBack) {
    go(Screen::Menu);
    cursor_ = load_ ? 1 : 0;
  }
  return Action::None;
}

void FrontEnd::put_char(char c, std::vector<int>& sounds) {
  name_[size_t(name_pos_)] = c;
  if (name_pos_ < kNameLength - 1) ++name_pos_;
  sound(sounds, sfx::UI_NAME_ENTRY);
}

FrontEnd::Action FrontEnd::finish_name(std::vector<int>& sounds) {
  if (task_ == RENAME_FILE) { finish_rename(sounds); return Action::None; }
  std::string n = name_;
  while (!n.empty() && n.back() == ' ') n.pop_back();
  if (n.find_first_not_of(' ') == std::string::npos) n = "alucard";  // the original's default
  chosen_name_ = n;
  slot_ = grid_;
  icon_ = int(rand() % 16);
  sound(sounds, sfx::UI_CONFIRM);
  leaving_ = true;
  pending_ = Action::NewGame;
  return Action::None;
}

FrontEnd::Action FrontEnd::step_name(uint16_t pressed, std::vector<int>& sounds) {
  int col = letter_ % 8, row = letter_ / 8;
  const int before = letter_;
  if (pressed & BTN_RIGHT) col = (col + 1) % 8;
  if (pressed & BTN_LEFT) col = (col + 7) % 8;
  if (pressed & BTN_DOWN) row = (row + 1) % 4;
  if (pressed & BTN_UP) row = (row + 3) % 4;
  letter_ = row * 8 + col;
  if (letter_ != before) sound(sounds, sfx::UI_MOVE);
  if (pressed & BTN_BAT) { name_pos_ = std::min(kNameLength - 1, name_pos_ + 1); sound(sounds, sfx::UI_MP_FULL); }
  if (pressed & BTN_MIST) { name_pos_ = std::max(0, name_pos_ - 1); sound(sounds, sfx::UI_MP_FULL); }
  if (pressed & BTN_SELECT) { leave_name(); return Action::None; }
  if (pressed & BTN_START) return finish_name(sounds);
  if (pressed & BTN_JUMP) put_char(kLetters[letter_], sounds);
  if (pressed & kBack) {
    if (name_.find_first_not_of(' ') == std::string::npos) {
      leave_name();  // nothing typed: back to the cards
    } else {
      if (name_[size_t(name_pos_)] == ' ' && name_pos_ > 0) --name_pos_;
      name_[size_t(name_pos_)] = ' ';
    }
  }
  return Action::None;
}

void FrontEnd::type_char(char c, std::vector<int>& sounds) {
  if (screen_ != Screen::Name || leaving_) return;
  if (c == '\b') {
    if (name_[size_t(name_pos_)] == ' ' && name_pos_ > 0) --name_pos_;
    name_[size_t(name_pos_)] = ' ';
    return;
  }
  if (c == '\n' || c == '\r') { finish_name(sounds); return; }
  if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  if (c == ' ' || glyph_of(c) != 38) put_char(c, sounds);
}

FrontEnd::Action FrontEnd::step_options(uint16_t pressed, std::vector<int>& sounds) {
  // Rows: music, sound and aspect ratio. (The disc is imported at start,
  // before the title screen, whenever it hasn't been.)
  if (pressed & BTN_UP) { cursor_ = (cursor_ + 2) % 3; sound(sounds, sfx::UI_MP_FULL); }
  if (pressed & BTN_DOWN) { cursor_ = (cursor_ + 1) % 3; sound(sounds, sfx::UI_MP_FULL); }
  const int d = (pressed & BTN_RIGHT) ? 1 : (pressed & BTN_LEFT) ? -1 : 0;
  Action a = Action::None;
  if (d && settings_) {
    FrontSettings before = *settings_;
    if (cursor_ == 0) settings_->music = std::clamp(settings_->music + d, 0, 10);
    if (cursor_ == 1) settings_->sound = std::clamp(settings_->sound + d, 0, 10);
    if (cursor_ == 2) settings_->shape = (settings_->shape + d + 3) % 3;
    if (before.music != settings_->music || before.sound != settings_->sound || before.shape != settings_->shape) {
      sound(sounds, sfx::UI_MOVE);
      a = Action::SettingsChanged;
    }
  }
  if (pressed & (kBack | kDecide)) {
    if (saves_) saves_->save_settings(*settings_);
    sound(sounds, sfx::UI_CONFIRM);
    go(Screen::Menu);
    cursor_ = OPTIONS;
  }
  return a;
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

namespace {

struct Pen {
  Framebuffer& fb;
  const MenuGraphics* g;
  const SpriteBank* bank;
  int ox;
  int down = 0;  // everything this much lower

  void image(const char* name, int x, int y, const MenuDraw& d = {}) const {
    if (const MenuImage* img = g ? g->find(name) : nullptr) draw_menu_image(fb, *img, ox + x, y + down, d);
  }
  // The 16 x 16 font (lowercase and a few marks); digits and ':' from the
  // menu's 8 x 8 digits, doubled.
  void text16(const std::string& s, int x, int y, const std::vector<uint16_t>* colours, int shade = 128) const {
    y += down;
    const MenuImage* font = g ? g->find("font16") : nullptr;
    const MenuImage* digits = g ? g->find("digits8") : nullptr;
    if (!font) {
      draw_text_shadowed(fb, ox + x, y + 4, s, shade < 128 ? rgb(110, 110, 110) : rgb(235, 235, 235), 2);
      return;
    }
    for (char c : s) {
      if (c >= '0' && c <= '9' && digits) {
        MenuDraw d;
        d.sx = (c - '0') * 8; d.w = 8; d.h = 8; d.scale = 2; d.shade = shade; d.colours = colours;
        draw_menu_image(fb, *digits, ox + x, y, d);
      } else if (c == ':') {
        const auto& cols = colours ? *colours : font->colours;
        const uint32_t edge = psx_rgb(cols.size() > 1 ? cols[1] : 0x8000);
        const uint32_t fill = psx_rgb(cols.size() > 5 ? cols[5] : 0x7FFF);
        for (int dot : {4, 10}) {
          fb.fill_rect(ox + x + 5, y + dot - 1, 6, 6, edge);
          fb.fill_rect(ox + x + 6, y + dot, 4, 4, fill);
        }
      } else {
        const int k = FrontEnd::glyph_of(c);
        MenuDraw d;
        d.sx = (k % 8) * 16; d.sy = (k / 8) * 16; d.w = 16; d.h = 16; d.shade = shade; d.colours = colours;
        draw_menu_image(fb, *font, ox + x, y, d);
      }
      x += 16;
    }
  }
  // What the cursor is on, in every menu here: a frame two pixels thick that
  // glows between gold and near white. Ours, not the original's: it shows
  // whatever the colours of the pictures are.
  void frame(int x, int y, int w, int h, uint32_t timer) const {
    const int t = int(timer % 32), k = t < 16 ? t : 32 - t;
    const uint32_t gold = rgb(uint8_t(240 + k / 2), uint8_t(196 + k * 3), uint8_t(64 + k * 9));
    x += ox;
    y += down;
    const uint32_t dark = rgb(8, 8, 8);  // a thin dark line round it, for a pale background
    fb.fill_rect(x - 1, y - 1, w + 2, 1, dark);
    fb.fill_rect(x - 1, y + h, w + 2, 1, dark);
    fb.fill_rect(x - 1, y, 1, h, dark);
    fb.fill_rect(x + w, y, 1, h, dark);
    fb.fill_rect(x, y, w, 2, gold);
    fb.fill_rect(x, y + h - 2, w, 2, gold);
    fb.fill_rect(x, y + 2, 2, h - 4, gold);
    fb.fill_rect(x + w - 2, y + 2, 2, h - 4, gold);
  }
  // The same with what is behind darkened, to be written on.
  void plate(int x, int y, int w, int h, uint32_t timer) const {
    for (int yy = std::max(0, y + down); yy < std::min(fb.height(), y + down + h); ++yy)
      for (int xx = std::max(0, ox + x); xx < std::min(fb.width(), ox + x + w); ++xx) {
        const uint32_t p = fb.get(xx, yy);
        fb.put(xx, yy, rgb(uint8_t(red(p) / 4), uint8_t(green(p) / 4), uint8_t(blue(p) / 4)));
      }
    frame(x, y, w, h, timer);
  }
  // The game's 8 x 8 menu font (the pause menu's), for the summary's figures.
  void text8(const std::string& s, int x, int y) const {
    y += down;
    const SpriteSet* menu = bank ? bank->find("menu") : nullptr;
    const auto* pal = bank ? bank->palettes.find(0x196) : nullptr;
    for (char c : s) {
      const int ch = c - 0x20;
      if (menu && pal && ch >= 0 && ch < int(menu->frames.size()) && !menu->frames[size_t(ch)].empty()) {
        const SpriteSet::Part& p = menu->frames[size_t(ch)][0];
        for (int yy = 0; yy < p.h; ++yy)
          for (int xx = 0; xx < p.w; ++xx) {
            const uint16_t col = (*pal)[p.index[size_t(yy * p.w + xx)] & 15];
            if (col) fb.put(ox + x + xx, y + yy, psx_rgb(col));
          }
      } else {
        draw_text(fb, ox + x + 1, y + 1, std::string(1, c), rgb(230, 230, 230));
      }
      x += 8;
    }
  }
};

}  // namespace

void FrontEnd::draw(Framebuffer& fb, const MenuGraphics* g, const SpriteBank* bank) const {
  fb.clear(rgb(0, 0, 0));
  const int ox = (fb.width() - canvas_width()) / 2;
  if (screen_ == Screen::Logo) {
    draw_film(fb, logo_, logo_.picture_at(int(timer_)));
    return;
  }
  if (screen_ == Screen::Title) {
    if (g && g->loaded()) draw_title(fb, *g, ox);
    else {
      draw_text_shadowed(fb, ox + 150, 100, "REQUIEM", rgb(200, 30, 40), 4);
      if ((timer_ & 0x30) != 0)
        draw_text(fb, ox + (tap_ ? 210 : 190), 168, tap_ ? "TAP TO START" : "PRESS START BUTTON", rgb(230, 200, 120));
    }
    return;
  }
  draw_menus(fb, g, bank, ox);
}

// "tap to start" in the letters of "press start button": the three
// pictures side by side, cut into letters where a column is empty (two
// letters touching are parted at their thinnest column).
namespace {
struct TitleLetter { int pic, sx, w; };
std::vector<TitleLetter> title_letters(const MenuGraphics& g) {
  std::vector<TitleLetter> out;
  for (int k = 0; k < 3; ++k) {
    const MenuImage* m = g.find("title_press" + std::to_string(k));
    if (!m) return {};
    auto ink = [&](int x) {
      int n = 0;
      for (int y = 0; y < m->h; ++y) {
        const uint8_t i = m->index[size_t(y * m->w + x)];
        n += i != 0 && i < m->colours.size() && m->colours[i] != 0;
      }
      return n;
    };
    for (int x = 0; x < m->w;) {
      if (!ink(x)) { ++x; continue; }
      int e = x;
      while (e < m->w && ink(e)) ++e;
      if (e - x > 24) {  // two letters touching
        int cut = x + (e - x) / 3;
        for (int c = cut; c < x + (e - x) * 2 / 3; ++c)
          if (ink(c) < ink(cut)) cut = c;
        out.push_back({k, x, cut - x});
        out.push_back({k, cut, e - cut});
      } else {
        out.push_back({k, x, e - x});
      }
      x = e;
    }
  }
  return out;
}
}  // namespace

// The title, as the original's 512 x 240 screen is seen on a television:
// 4:3 (640 of our 2-to-1 front-end pixels). Its background fills that much
// of the picture, or with "fit to screen" is zoomed to cover all of it; the
// logo and the words over it keep the 4:3 shape, centred.
void FrontEnd::draw_title(Framebuffer& fb, const MenuGraphics& g, int) const {
  // The background alone, and the whole screen as the original draws it
  // (the logo's shimmer mixes with what is under it); what differs is
  // the words over the background.
  Framebuffer bg(kTitleWidth, SCREEN_H);
  bg.clear(rgb(0, 0, 0));
  MenuDraw d;
  d.shade = fade_;
  if (const MenuImage* img = g.find("title_bg")) draw_menu_image(bg, *img, 0, 0, d);
  // (The shimmer only where the words are: over the bare background it
  // would show the background at the words' scale.)
  Framebuffer fg = bg, plain = bg;
  draw_title_words(fg, g, true);
  draw_title_words(plain, g, false);
  for (int y = 0; y < SCREEN_H; ++y)
    for (int x = 0; x < kTitleWidth; ++x)
      if (plain.get(x, y) == bg.get(x, y)) fg.put(x, y, 0);
  const int W = fb.width(), H = fb.height(), tv = kTitleWidth * 5 / 4;
  // Where a 512 x 240 layer goes: its left, top, width and height.
  struct Place { int x, y, w, h; };
  auto contain = [&] {
    const int w = std::min(W, tv), h = H * w / tv;
    return Place{(W - w) / 2, (H - h) / 2, w, h};
  };
  auto cover = [&] {
    const int w = std::max(W, tv), h = H * w / tv;
    return Place{(W - w) / 2, (H - h) / 2, w, h};
  };
  auto spread = [&](const Framebuffer& src, Place at, bool see_through) {
    for (int y = std::max(0, at.y); y < std::min(H, at.y + at.h); ++y)
      for (int x = std::max(0, at.x); x < std::min(W, at.x + at.w); ++x) {
        const uint32_t c = src.get((x - at.x) * kTitleWidth / at.w, (y - at.y) * SCREEN_H / at.h);
        if (!see_through || (c >> 24)) fb.put(x, y, c);
      }
  };
  spread(bg, cover_ ? cover() : contain(), false);
  spread(fg, contain(), true);
}

void FrontEnd::draw_title_words(Framebuffer& fb, const MenuGraphics& g, bool shimmer) const {
  Pen P{fb, &g, nullptr, 0};
  MenuDraw d;
  d.shade = fade_;
  P.image("title_logo", 0, 24, d);
  // The shimmer over the logo, mixed half and half where its colour says so.
  MenuDraw s = d;
  s.blend = true;
  const std::string shine = "title_shine" + std::to_string(shine_pic_);
  if (shimmer) P.image(shine.c_str(), 257, 96, s);
  if (step_ == 1 && (timer_ & 0x30) != 0) {  // "press start button", hidden 16 frames in 64
    const std::vector<TitleLetter> letters = tap_ ? title_letters(g) : std::vector<TitleLetter>{};
    if (letters.size() == 16) {
      // P R E S S  S T A R T  B U T T O N
      const int pick[] = {6, 7, 0, -1, 6, 14, -1, 3, 6, 7, 8, 9};
      const int gap = 1, space = 11;
      int w = 0;
      for (int k : pick) w += k < 0 ? space : letters[size_t(k)].w + gap;
      int x = 112 + 192 - w / 2;  // centred where "press start button" is
      for (int k : pick) {
        if (k < 0) { x += space; continue; }
        const TitleLetter& L = letters[size_t(k)];
        MenuDraw ld = d;
        ld.sx = L.sx;
        ld.w = L.w;
        P.image(("title_press" + std::to_string(L.pic)).c_str(), x, 168, ld);
        x += L.w + gap;
      }
    } else if (tap_) {
      P.text16("tap to start", 160, 168, g.palette("font"));
    } else {
      P.image("title_press0", 112, 168, d);
      P.image("title_press1", 240, 168, d);
      P.image("title_press2", 368, 168, d);
    }
  }
  for (int i = 0; i < 4; ++i) P.image(("title_line" + std::to_string(i)).c_str(), 12 + 128 * i, 214, d);
}

void FrontEnd::draw_summary(Framebuffer& fb, const MenuGraphics* g, const SpriteBank* bank, int ox, int slot, int down) const {
  const Pen P{fb, g, bank, ox, down};
  const std::vector<uint16_t>* font = g ? g->palette("font") : nullptr;
  P.image("summary_window", kSummaryX, kSummaryY);
  if (const SaveData* s = saves_ ? saves_->get(slot) : nullptr) {
    P.text16(s->name, kSummaryX + 24, kSummaryY + 10, font);
    char line[48];
    const uint32_t secs = s->status.frames / 60;
    std::snprintf(line, sizeof line, "LEVEL %d", s->status.level);
    P.text8(line, kSummaryX + 16, kSummaryY + 34);
    std::snprintf(line, sizeof line, "TIME %02u:%02u:%02u", secs / 3600, secs / 60 % 60, secs % 60);
    P.text8(line, kSummaryX + 16, kSummaryY + 46);
    std::snprintf(line, sizeof line, "GOLD %d", s->status.gold);
    P.text8(line, kSummaryX + 16, kSummaryY + 58);
    // Rooms explored as the original's percentage (942 rooms make 100%).
    const int tenths = s->map.squares * 1000 / 942;
    std::snprintf(line, sizeof line, "%d.%d%%", tenths / 10, tenths % 10);
    P.text8(line, kSummaryX + 112, kSummaryY + 34);
    if (s->mark) P.text8(s->mark & SaveData::kCleared ? "Clear" : "Replay", kSummaryX + 112, kSummaryY + 58);
  } else if (saves_ && saves_->unreadable(slot)) {
    P.text16("used", kSummaryX + 56, kSummaryY + 32, font);
  } else if (screen_ == Screen::Files) {
    P.text16("no data", kSummaryX + 32, kSummaryY + 32, font);
  } else if (!load_) {
    P.text16("new game", kSummaryX + 24, kSummaryY + 32, font);
  }
}

// What renaming, copying or erasing asks and answers, over the cards.
void FrontEnd::draw_file_words(Framebuffer& fb, const MenuGraphics* g, const SpriteBank* bank, int ox) const {
  const Pen P{fb, g, bank, ox};
  const auto middle = [](const std::string& s, int wide) { return kMenuWidth / 2 - int(s.size()) * wide / 2; };
  const std::string title = kMenuItems[task_];
  P.text16(title, middle(title, 16), 8, g ? g->palette("font") : nullptr);
  const char *ask = "", *yes = nullptr, *no = nullptr;
  switch (file_step_) {
    case FileStep::Pick:
      ask = task_ == RENAME_FILE ? "Which file gets a new name?" : task_ == COPY_FILE ? "Which file is to be copied?"
                                                                                     : "Which file is to be erased?";
      break;
    case FileStep::Where: ask = "Where does the copy go?"; break;
    case FileStep::AskOver: ask = "There is a file here. Replace it?"; yes = "Yes"; no = "No"; break;
    case FileStep::AskErase: ask = "Erase this file for good?"; yes = "Yes"; no = "No"; break;
    case FileStep::Done:
      ask = task_ == RENAME_FILE ? "The name is changed." : task_ == COPY_FILE ? "The file is copied." : "The file is erased.";
      yes = "OK";
      break;
    case FileStep::Failed: ask = "That didn't work. Nothing is changed."; yes = "OK"; break;
  }
  P.text8(ask, middle(ask, 8), 27);
  if (!yes) return;
  // The buttons that answer: their pictures from the menu font.
  int x = no ? 136 : 172;
  const auto answer = [&](int picture, const char* plain, const char* word) {
    const SpriteSet* menu = bank ? bank->find("menu") : nullptr;
    const bool art = menu && menu->has_frame(picture);
    if (art) draw_sprite(fb, bank->palettes, *menu, picture, ox + x, 38, SpriteDraw{});
    else P.text8(plain, x, 38);
    P.text8(word, x + (art ? 12 : int(std::string(plain).size()) * 8 + 4), 38);
    x += 72;
  };
  answer(kCrossPicture, "X", yes);
  if (no) answer(kTrianglePicture, "TR", no);
}

void FrontEnd::draw_menus(Framebuffer& fb, const MenuGraphics* g, const SpriteBank* bank, int ox) const {
  Pen P{fb, g, bank, ox};
  const bool art = g && g->loaded();
  const MenuImage* menu_bg = art ? g->find("menu_bg") : nullptr;
  if (menu_bg && cover_ && fb.width() > kMenuWidth) {
    // Fitting the screen: the background zoomed to cover the whole picture
    // (centred, its top and bottom cut); the menus stay as they are.
    Framebuffer bg(kMenuWidth, SCREEN_H);
    bg.clear(rgb(0, 0, 0));
    draw_menu_image(bg, *menu_bg, 0, 0);
    const int W = fb.width(), H = fb.height();
    const int shown_h = SCREEN_H * kMenuWidth / W, top = (SCREEN_H - shown_h) / 2;
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) fb.put(x, y, bg.get(x * kMenuWidth / W, top + y * shown_h / H));
  } else if (art) {
    P.image("menu_bg", 0, 0);
  }
  else fb.fill_rect(ox, 0, kMenuWidth, fb.height(), rgb(10, 14, 40));

  // The glowing palettes: 0x203 swings between its two sets, 0x204 (the
  // letter cursor) steps through its four. TODO(verify): their speeds.
  std::vector<uint16_t> glow;
  const std::vector<uint16_t>* font = g ? g->palette("font") : nullptr;
  if (g && g->palette("glow_a") && g->palette("glow_b")) {
    const int t = int(timer_ % 64);
    glow = mix_palette(*g->palette("glow_a"), *g->palette("glow_b"), (t < 32 ? t : 64 - t) * 8);
  }
  const std::vector<uint16_t>* hi = glow.empty() ? nullptr : &glow;

  switch (screen_) {
    case Screen::Menu: {
      P.image("header", 216, 16);
      P.text16("select", 240, 32, font);
      P.text16("your", 256, 48, font);
      P.text16("destiny", 232, 64, font);
      const bool any = any_save();
      for (int i = 0; i < ROWS; ++i) {
        const bool greyed = i >= LOAD_FILE && i <= ERASE_FILE && !any;
        const int x = kMenuX + i * kMenuRight, y = kMenuY + i * kMenuDown;
        if (i == cursor_) P.plate(x - 8, y - 3, int(std::string(kMenuItems[i]).size()) * 16 + 16, kMenuDown, timer_);
        P.text16(kMenuItems[i], x, y, i == cursor_ && !greyed ? hi : font, greyed ? kGreyedRow : i == cursor_ ? 128 : kOtherRow);
      }
      break;
    }
    case Screen::Files:
    case Screen::Grid: {
      if (screen_ == Screen::Files) draw_file_words(fb, g, bank, ox);
      else P.text16(load_ ? "load file" : "new file", load_ ? 120 : 128, 24, font);
      P.image("card_window0", kCardX, kCardY);
      P.image("card_window1", kCardX + kCardGap, kCardY);
      for (int i = 0; i < kSaveSlots; ++i) {
        MenuDraw d;
        d.shade = i == grid_ ? chosen_block_shade(timer_) : kOtherBlock;
        const SaveData* s = saves_ ? saves_->get(i) : nullptr;
        if (s) {
          d.sy = int((timer_ / 10) % 3) * 16;
          d.h = 16;
          P.image(("icon" + std::to_string(std::clamp(s->icon, 0, 15))).c_str(), block_x(i), block_y(i), d);
        } else {
          P.image(saves_ && saves_->unreadable(i) ? "block_used" : "block_free", block_x(i), block_y(i), d);
        }
        if (!art && !s) fb.fill_rect(ox + block_x(i) + 4, block_y(i) + 4, 8, 8, rgb(60, 70, 110));
      }
      P.frame(block_x(grid_) - 2, block_y(grid_) - 2, 20, 20, timer_);  // over its neighbours' edges
      const bool above = screen_ == Screen::Files && source_ >= 0;  // the one being copied, over where to
      if (above) draw_summary(fb, g, bank, ox, source_, -40);
      draw_summary(fb, g, bank, ox, grid_, above ? 56 : 0);
      break;
    }
    case Screen::Name: {
      P.text16("your name?", 112, 24, font);
      P.image("name_window", 112, 48);
      P.text16(name_, kNameX, kNameY, font);
      if ((timer_ & 16) == 0) P.image("text_cursor", kNameX + name_pos_ * 16, kNameY);
      P.image("grid_window0", 48, 96);
      P.image("grid_window1", 176, 96);
      P.image("grid_window2", 304, 96);
      P.plate((letter_ % 8) * 0x20 + 0x44, (letter_ / 8) * 0x18 + 0x6D, 24, 22, timer_);
      for (int i = 0; i < 32; ++i)
        P.text16(std::string(1, kLetters[i]), 0x48 + (i % 8) * 0x20, 0x70 + (i / 8) * 0x18, font, i == letter_ ? 128 : kOtherRow);
      MenuDraw c;
      const std::vector<uint16_t>* cur = g ? g->palette("cursor" + std::to_string((timer_ / 6) % 4)) : nullptr;
      c.colours = cur;
      P.image("letter_cursor", (letter_ % 8) * 0x20 + 0x40, (letter_ / 8) * 0x18 + 0x68, c);
      break;
    }
    case Screen::Options: {
      P.text16("options", 136, 24, font);
      P.text16("volume", 56, 64, font);
      const char* rows[2] = {"music", "sound"};
      if (cursor_ == 2) P.plate(48, 155, 320, 50, timer_);
      else P.plate(72, 92 + cursor_ * 28 - 3, 240, 22, timer_);
      const auto lit = [&](int row) { return cursor_ == row ? 128 : kOtherRow; };
      for (int r = 0; r < 2; ++r) {
        const int y = 92 + r * 28;
        P.text16(rows[r], 80, y, cursor_ == r ? hi : font, lit(r));
        const int level = settings_ ? (r == 0 ? settings_->music : settings_->sound) : 10;
        for (int k = 0; k < 10; ++k) {  // the bar: ten blocks
          const int x = ox + 184 + k * 12;
          fb.fill_rect(x, y + 3, 10, 10, rgb(8, 8, 8));
          fb.fill_rect(x + 1, y + 4, 8, 8, k < level ? rgb(248, 208, 24) : rgb(40, 40, 48));
        }
      }
      P.text16("aspect ratio", 56, 160, cursor_ == 2 ? hi : font, lit(2));
      const int shape = settings_ ? settings_->shape : FrontSettings::Fit;
      P.text16(shape == FrontSettings::Classic ? "4:3" : shape == FrontSettings::Wide ? "16:9" : "fit to screen",
               shape == FrontSettings::Fit ? 152 : 264, 184, cursor_ == 2 ? hi : font, lit(2));
      break;
    }
    default: break;
  }
  // The black mask fading the menu in and out.
  if (fade_ > 0) {
    for (int y = 0; y < fb.height(); ++y)
      for (int x = ox; x < ox + kMenuWidth; ++x) {
        const uint32_t p = fb.get(x, y);
        const int k = 255 - fade_;
        fb.put(x, y, rgb(uint8_t(red(p) * k / 255), uint8_t(green(p) * k / 255), uint8_t(blue(p) * k / 255)));
      }
  }
}

}  // namespace rq
