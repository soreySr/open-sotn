#pragma once
// The first-run screen: before the title screen, when there is no imported
// disc, it asks the player for their own disc dump (.cue with its .bin
// files), shows the import's progress, and explains anything that goes
// wrong (a different release, a missing .bin). It draws with the engine's
// own plain font: nothing from the disc is there yet.
//
// The app does the platform's part: a file dialog (or a .cue dropped on the
// window) when step() asks for one, and running import_disc on a worker
// thread, passing its progress here.
#include <cstdint>
#include <string>

#include "requiem/framebuffer.h"

namespace rq {

class ImportScreen {
 public:
  enum class State : uint8_t { Welcome, Choosing, Importing, Failed, Done };
  enum class Action : uint8_t { None, ChooseFile, Back, PlayStandins };

  // `can_go_back`: a disc is already imported (opened from the options), so
  // the player may leave without importing.
  explicit ImportScreen(bool can_go_back) : can_go_back_(can_go_back) {}

  // On a touch screen with no keyboard (iPhone, iPad) the screen says to tap
  // instead of pressing Enter; the app turns a tap into Start.
  void set_touch(bool touch) { touch_ = touch; }

  // One frame of input (buttons held). Decide (Jump or Start) asks for a
  // file; Back (backdash) leaves when allowed; Select plays on stand-ins on
  // a first run.
  Action step(uint16_t held);

  void choosing() { state_ = State::Choosing; }        // the file dialog is open
  void cancelled() { state_ = message_.empty() ? State::Welcome : State::Failed; }
  void started(const std::string& cue);                 // importing that file
  void progress(const std::string& what, float done);   // 0 to 1
  void failed(const std::string& why);
  void finished() { state_ = State::Done; done_ = 1.0f; }

  State state() const { return state_; }
  void render(Framebuffer& fb) const;

 private:
  State state_ = State::Welcome;
  bool can_go_back_;
  bool touch_ = false;
  uint16_t prev_ = 0xFFFF;  // nothing counts as pressed on the first frame
  uint32_t timer_ = 0;
  std::string file_, what_, message_;
  float done_ = 0.0f;
};

}  // namespace rq
