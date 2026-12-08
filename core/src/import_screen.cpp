#include "requiem/import_screen.h"

#include <algorithm>
#include <cctype>
#include <vector>

#include "requiem/font.h"
#include "requiem/importer.h"
#include "requiem/input.h"

namespace rq {
namespace {

constexpr uint16_t kDecide = BTN_JUMP | BTN_START, kBack = BTN_BACKDASH;
constexpr uint32_t kBackground = rgb(12, 10, 20), kText = rgb(220, 214, 200), kDim = rgb(130, 124, 140),
                   kAccent = rgb(200, 40, 50), kGood = rgb(240, 200, 80);

// Splits text into lines of at most `chars` characters, at spaces where it can.
std::vector<std::string> wrap(const std::string& text, size_t chars) {
  std::vector<std::string> lines;
  std::string line;
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find(' ', at);
    if (end == std::string::npos) end = text.size();
    std::string word = text.substr(at, end - at);
    at = end + 1;
    while (word.size() > chars) {  // a long path: cut it
      if (!line.empty()) { lines.push_back(line); line.clear(); }
      lines.push_back(word.substr(0, chars));
      word = word.substr(chars);
    }
    if (!line.empty() && line.size() + 1 + word.size() > chars) { lines.push_back(line); line.clear(); }
    line += (line.empty() ? "" : " ") + word;
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

// The plain font draws letters as capitals and knows few marks: others
// (commas among them) become spaces, so the screen's own text avoids them.
std::string printable(const std::string& s) {
  std::string out;
  for (char c : s) {
    const char u = char(std::toupper(static_cast<unsigned char>(c)));
    out += (std::isalnum(static_cast<unsigned char>(u)) || std::string(":.-/+#()").find(u) != std::string::npos) ? u : ' ';
  }
  return out;
}

void centred(Framebuffer& fb, int y, const std::string& text, uint32_t colour, int scale = 1) {
  const std::string t = printable(text);
  draw_text_shadowed(fb, (fb.width() - text_width(t, scale)) / 2, y, t, colour, scale);
}

int paragraph(Framebuffer& fb, int y, const std::string& text, uint32_t colour) {
  const size_t chars = size_t(std::max(16, (fb.width() - 24) / 4));
  for (const std::string& line : wrap(text, chars)) {
    centred(fb, y, line, colour);
    y += 9;
  }
  return y;
}

}  // namespace

ImportScreen::Action ImportScreen::step(uint16_t held) {
  const uint16_t pressed = held & uint16_t(~prev_);
  prev_ = held;
  ++timer_;
  if (state_ != State::Welcome && state_ != State::Failed) return Action::None;
  if (pressed & kDecide) return Action::ChooseFile;
  if ((pressed & kBack) && can_go_back_) return Action::Back;
  if ((pressed & BTN_SELECT) && !can_go_back_) return Action::PlayStandins;
  return Action::None;
}

void ImportScreen::started(const std::string& cue) {
  state_ = State::Importing;
  const size_t slash = cue.find_last_of("/\\");
  file_ = slash == std::string::npos ? cue : cue.substr(slash + 1);
  what_.clear();
  message_.clear();
  done_ = 0.0f;
}

void ImportScreen::progress(const std::string& what, float done) {
  what_ = what;
  done_ = std::clamp(done, 0.0f, 1.0f);
}

void ImportScreen::failed(const std::string& why) {
  state_ = State::Failed;
  message_ = why;
}

void ImportScreen::render(Framebuffer& fb) const {
  fb.clear(kBackground);
  centred(fb, 24, "Requiem", kText, 3);
  fb.fill_rect(fb.width() / 2 - 60, 46, 120, 1, kAccent);
  int y = 62;
  const bool blink = (timer_ / 30) % 2 == 0;
  switch (state_) {
    case State::Welcome:
    case State::Choosing:
    case State::Failed: {
      if (state_ == State::Failed) {
        centred(fb, y, "The disc could not be imported", kAccent);
        y = paragraph(fb, y + 12, message_, kText) + 10;
      } else {
        y = paragraph(fb, y, "Requiem plays from your own copy of the game.", kText);
        y = paragraph(fb, y + 4,
                      std::string("Choose the .cue file of your disc dump (with its .bin files beside it). The US release (") +
                          SUPPORTED_SERIAL + ") is read once. After that the game starts straight away.",
                      kDim) + 10;
      }
      if (touch_) {
        if (state_ == State::Choosing) {
          centred(fb, y, "Choose the .cue and .bin files", kGood);
        } else {
          if (blink) centred(fb, y, "Tap the screen to choose your disc", kGood);
          centred(fb, y + 12, "Select the .cue and its .bin files together", kDim);
        }
        y = 206;
        if (can_go_back_) centred(fb, y, "Backdash button: back", kDim);
        else centred(fb, y, "Map: play with plain shapes instead", kDim);
        break;
      }
      if (state_ == State::Choosing) {
        centred(fb, y, "Choose the .cue file in the window that opened", kGood);
      } else {
        if (blink) centred(fb, y, "Press Enter to choose the .cue file", kGood);
        centred(fb, y + 12, "or drop it on this window", kDim);
      }
      y = 206;
      if (can_go_back_) centred(fb, y, "C: back", kDim);
      else centred(fb, y, "Tab: play with plain shapes instead", kDim);
      centred(fb, y + 12, "Esc: quit", kDim);
      break;
    }
    case State::Importing:
    case State::Done: {
      centred(fb, y, state_ == State::Done ? "Done" : "Importing your disc", kText);
      centred(fb, y + 12, file_, kDim);
      const int w = std::min(300, fb.width() - 40), x = (fb.width() - w) / 2, by = 110;
      fb.fill_rect(x - 1, by - 1, w + 2, 12, kDim);
      fb.fill_rect(x, by, w, 10, rgb(0, 0, 0));
      fb.fill_rect(x, by, int(float(w) * done_), 10, kAccent);
      centred(fb, by + 18, what_, kText);
      centred(fb, by + 40, "This happens once.", kDim);
      break;
    }
  }
}

}  // namespace rq
