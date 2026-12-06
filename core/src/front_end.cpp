// The title screen and the file menu; see front_end.h.
#include "requiem/front_end.h"

#include <algorithm>
#include <cstdio>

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
constexpr uint16_t kDirs = BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT;
constexpr uint16_t kDecide = BTN_JUMP | BTN_START;
constexpr uint16_t kBack = BTN_BACKDASH;
// The name entry's letter grid, as the original's: 8 x 4, two blanks last.
constexpr const char* kLetters = "abcdefghijklmnopqrstuvwxyz&!-.'  ";
const char* const kMenuItems[3] = {"new file", "load file", "options"};
constexpr int kMenuX[3] = {32, 80, 128}, kMenuY[3] = {96, 136, 176};

// Block positions in a card window (the original's: 3 across, rows going up).
int block_x(int slot) { return kCardX + 8 + (slot % kSlotsPerCard % 3) * 24 + (slot / kSlotsPerCard) * kCardGap; }
int block_y(int slot) { return 144 - (slot % kSlotsPerCard / 3) * 16; }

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

int FrontEnd::music() const {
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
    case Screen::Title: return step_title(pressed, sounds);
    case Screen::Menu: return step_menu(pressed, sounds);
    case Screen::Grid: return step_grid(pressed, sounds);
    case Screen::Name: return step_name(pressed, sounds);
    case Screen::Options: return step_options(pressed, sounds);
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
        cursor_ = 0;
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
  if (pressed & BTN_UP) { cursor_ = (cursor_ + 2) % 3; sound(sounds, sfx::UI_MP_FULL); }
  if (pressed & BTN_DOWN) { cursor_ = (cursor_ + 1) % 3; sound(sounds, sfx::UI_MP_FULL); }
  if (pressed & kDecide) {
    if (cursor_ == 1 && !(saves_ && saves_->any())) {
      sound(sounds, sfx::UI_ERROR);
    } else {
      sound(sounds, sfx::UI_CONFIRM);
      if (cursor_ == 2) {
        go(Screen::Options);
        cursor_ = 0;
      } else {
        load_ = cursor_ == 1;
        // The first empty block for a new file, the first save for loading.
        grid_ = 0;
        for (int i = 0; i < kSaveSlots; ++i)
          if (saves_ && saves_->has(i) == load_) { grid_ = i; break; }
        go(Screen::Grid);
      }
    }
  } else if (pressed & kBack) {
    leaving_ = true;  // back to the title
    pending_ = Action::None;
  }
  return Action::None;
}

FrontEnd::Action FrontEnd::step_grid(uint16_t pressed, std::vector<int>& sounds) {
  const int card = grid_ / kSlotsPerCard, block = grid_ % kSlotsPerCard;
  int col = block % 3, row = block / 3, c = card;
  const int before = grid_;
  if (pressed & BTN_UP) row = (row + 1) % 5;
  if (pressed & BTN_DOWN) row = (row + 4) % 5;
  if (pressed & BTN_RIGHT) { if (++col > 2) { col = 0; c ^= 1; } }
  if (pressed & BTN_LEFT) { if (--col < 0) { col = 2; c ^= 1; } }
  grid_ = c * kSlotsPerCard + row * 3 + col;
  if (grid_ != before) sound(sounds, sfx::UI_MOVE);
  const bool used = saves_ && saves_->has(grid_);
  if (pressed & kDecide) {
    if (used != load_) {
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
  if (pressed & BTN_START) return finish_name(sounds);
  if (pressed & BTN_JUMP) put_char(kLetters[letter_], sounds);
  if (pressed & kBack) {
    if (name_.find_first_not_of(' ') == std::string::npos) {
      go(Screen::Grid);  // nothing typed: back to the cards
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
  // Rows: music, sound, aspect ratio, and importing the disc again.
  if (pressed & BTN_UP) { cursor_ = (cursor_ + 3) % 4; sound(sounds, sfx::UI_MP_FULL); }
  if (pressed & BTN_DOWN) { cursor_ = (cursor_ + 1) % 4; sound(sounds, sfx::UI_MP_FULL); }
  const int d = (pressed & BTN_RIGHT) ? 1 : (pressed & BTN_LEFT) ? -1 : 0;
  Action a = Action::None;
  if (cursor_ == 3 && (pressed & kDecide)) {  // the app shows its import screen
    if (saves_ && settings_) saves_->save_settings(*settings_);
    sound(sounds, sfx::UI_CONFIRM);
    return Action::ImportDisc;
  }
  if (d && settings_) {
    FrontSettings before = *settings_;
    if (cursor_ == 0) settings_->music = std::clamp(settings_->music + d, 0, 10);
    if (cursor_ == 1) settings_->sound = std::clamp(settings_->sound + d, 0, 10);
    if (cursor_ == 2) settings_->widescreen = !settings_->widescreen;
    if (before.music != settings_->music || before.sound != settings_->sound ||
        before.widescreen != settings_->widescreen) {
      sound(sounds, sfx::UI_MOVE);
      a = Action::SettingsChanged;
    }
  }
  if (pressed & (kBack | kDecide)) {
    if (saves_) saves_->save_settings(*settings_);
    sound(sounds, sfx::UI_CONFIRM);
    go(Screen::Menu);
    cursor_ = 2;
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

  void image(const char* name, int x, int y, const MenuDraw& d = {}) const {
    if (const MenuImage* img = g ? g->find(name) : nullptr) draw_menu_image(fb, *img, ox + x, y, d);
  }
  // The 16 x 16 font (lowercase and a few marks); digits and ':' from the
  // menu's 8 x 8 digits, doubled.
  void text16(const std::string& s, int x, int y, const std::vector<uint16_t>* colours, int shade = 128) const {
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
  // The game's 8 x 8 menu font (the pause menu's), for the summary's figures.
  void text8(const std::string& s, int x, int y) const {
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
  if (screen_ == Screen::Title) {
    if (g && g->loaded()) draw_title(fb, *g, ox);
    else {
      draw_text_shadowed(fb, ox + 150, 100, "REQUIEM", rgb(200, 30, 40), 4);
      if ((timer_ & 0x30) != 0) draw_text(fb, ox + 190, 168, "PRESS START BUTTON", rgb(230, 200, 120));
    }
    return;
  }
  draw_menus(fb, g, bank, ox);
}

void FrontEnd::draw_title(Framebuffer& fb, const MenuGraphics& g, int ox) const {
  Pen P{fb, &g, nullptr, ox};
  MenuDraw d;
  d.shade = fade_;
  P.image("title_bg", 0, 0, d);
  P.image("title_logo", 0, 24, d);
  // The shimmer over the logo, mixed half and half where its colour says so.
  MenuDraw s = d;
  s.blend = true;
  const std::string shine = "title_shine" + std::to_string(shine_pic_);
  P.image(shine.c_str(), 257, 96, s);
  if (step_ == 1 && (timer_ & 0x30) != 0) {  // "press start button", hidden 16 frames in 64
    P.image("title_press0", 112, 168, d);
    P.image("title_press1", 240, 168, d);
    P.image("title_press2", 368, 168, d);
  }
  for (int i = 0; i < 4; ++i) P.image(("title_line" + std::to_string(i)).c_str(), 12 + 128 * i, 214, d);
}

void FrontEnd::draw_menus(Framebuffer& fb, const MenuGraphics* g, const SpriteBank* bank, int ox) const {
  Pen P{fb, g, bank, ox};
  const bool art = g && g->loaded();
  if (art) P.image("menu_bg", 0, 0);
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
      const bool any = saves_ && saves_->any();
      for (int i = 0; i < 3; ++i) {
        const bool greyed = i == 1 && !any;
        P.text16(kMenuItems[i], kMenuX[i], kMenuY[i], i == cursor_ && !greyed ? hi : font, greyed ? 60 : 128);
      }
      break;
    }
    case Screen::Grid: {
      P.text16(load_ ? "load file" : "new file", load_ ? 120 : 128, 24, font);
      P.image("card_window0", kCardX, kCardY);
      P.image("card_window1", kCardX + kCardGap, kCardY);
      for (int i = 0; i < kSaveSlots; ++i) {
        MenuDraw d;
        if (i == grid_) {  // the selected block pulses
          const int t = int(timer_ % 32);
          d.shade = 96 + (t < 16 ? t : 32 - t) * 4;
        }
        const SaveData* s = saves_ ? saves_->get(i) : nullptr;
        if (s) {
          d.sy = int((timer_ / 10) % 3) * 16;
          d.h = 16;
          P.image(("icon" + std::to_string(std::clamp(s->icon, 0, 15))).c_str(), block_x(i), block_y(i), d);
        } else {
          P.image("block_free", block_x(i), block_y(i), d);
        }
        if (i == grid_ && !art) fb.fill_rect(ox + block_x(i), block_y(i) + 15, 16, 1, rgb(240, 200, 80));
        if (!art && !s) fb.fill_rect(ox + block_x(i) + 4, block_y(i) + 4, 8, 8, rgb(60, 70, 110));
      }
      P.image("summary_window", kSummaryX, kSummaryY);
      if (const SaveData* s = saves_ ? saves_->get(grid_) : nullptr) {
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
      } else if (!load_) {
        P.text16("new game", kSummaryX + 24, kSummaryY + 32, font);
      }
      break;
    }
    case Screen::Name: {
      P.text16("your name?", 112, 24, font);
      P.image("name_window", 112, 48);
      P.text16(name_, 128, 72 - 8, font);
      if ((timer_ & 16) == 0) P.image("text_cursor", 128 + name_pos_ * 16, 72 - 8);
      P.image("grid_window0", 48, 96);
      P.image("grid_window1", 176, 96);
      P.image("grid_window2", 304, 96);
      for (int i = 0; i < 32; ++i)
        P.text16(std::string(1, kLetters[i]), 0x48 + (i % 8) * 0x20, 0x70 + (i / 8) * 0x18, font);
      MenuDraw c;
      const std::vector<uint16_t>* cur = g ? g->palette("cursor" + std::to_string((timer_ / 6) % 4)) : nullptr;
      c.colours = cur;
      P.image("letter_cursor", (letter_ % 8) * 0x20 + 0x40, (letter_ / 8) * 0x18 + 0x68, c);
      if (!art) fb.fill_rect(ox + (letter_ % 8) * 0x20 + 0x44, (letter_ / 8) * 0x18 + 0x86, 24, 2, rgb(240, 200, 80));
      break;
    }
    case Screen::Options: {
      P.text16("options", 136, 24, font);
      P.text16("volume", 56, 64, font);
      const char* rows[2] = {"music", "sound"};
      for (int r = 0; r < 2; ++r) {
        const int y = 92 + r * 28;
        P.text16(rows[r], 80, y, cursor_ == r ? hi : font);
        const int level = settings_ ? (r == 0 ? settings_->music : settings_->sound) : 10;
        for (int k = 0; k < 10; ++k) {  // the bar: ten blocks
          const int x = ox + 184 + k * 12;
          fb.fill_rect(x, y + 3, 10, 10, rgb(8, 8, 8));
          fb.fill_rect(x + 1, y + 4, 8, 8, k < level ? rgb(248, 208, 24) : rgb(40, 40, 48));
        }
      }
      P.text16("aspect ratio", 56, 160, cursor_ == 2 ? hi : font);
      P.text16(settings_ && !settings_->widescreen ? "4:3" : "16:9", 264, 184, cursor_ == 2 ? hi : font);
      P.text16("import disc", 56, 212, cursor_ == 3 ? hi : font);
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
