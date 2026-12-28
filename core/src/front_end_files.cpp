// The file menu's renaming, copying and erasing: the steps (front_end.h); what
// is done to the files is save_files.cpp's, the drawing front_end.cpp's. In the
// original: select.c's NameChange, FileCopy and FileDelete.
#include "requiem/front_end.h"
#include "requiem/input.h"
#include "requiem/sfx_ids.h"

namespace rq {

namespace {
constexpr uint16_t kYes = BTN_JUMP | BTN_START, kNo = BTN_BACKDASH;
}

// The cards, to pick a file from: on the first there is.
void FrontEnd::open_files(Row task) {
  task_ = task;
  load_ = false;
  source_ = -1;
  file_step_ = FileStep::Pick;
  if (!saves_ || !saves_->has(grid_))
    for (int i = kSaveSlots; i-- > 0;)
      if (saves_ && saves_->has(i)) grid_ = i;
  go(Screen::Files);
}

void FrontEnd::file_result(bool ok) { file_step_ = ok ? FileStep::Done : FileStep::Failed; }

void FrontEnd::step_files(uint16_t pressed, std::vector<int>& sounds) {
  const auto to_menu = [this] {
    go(Screen::Menu);
    cursor_ = task_;
  };
  const auto copy_it = [&] {
    std::string error;
    sound(sounds, sfx::UI_CONFIRM);
    file_result(saves_->copy(source_, grid_, error));
  };
  switch (file_step_) {
    case FileStep::Pick:
      if (pressed & kNo) { to_menu(); break; }
      move_on_cards(pressed, sounds);
      if (!(pressed & kYes)) break;
      if (!saves_ || !saves_->has(grid_)) { sound(sounds, sfx::UI_ERROR); break; }
      sound(sounds, sfx::UI_CONFIRM);
      if (task_ == RENAME_FILE) {
        name_ = std::string(kNameLength, ' ');
        name_pos_ = letter_ = 0;
        go(Screen::Name);
      } else if (task_ == COPY_FILE) {
        source_ = grid_;
        file_step_ = FileStep::Where;
      } else {
        file_step_ = FileStep::AskErase;
      }
      break;
    case FileStep::Where:
      if (pressed & kNo) { source_ = -1; file_step_ = FileStep::Pick; break; }
      move_on_cards(pressed, sounds);
      if (!(pressed & kYes)) break;
      if (grid_ == source_ || saves_->unreadable(grid_)) {
        sound(sounds, sfx::UI_ERROR);
      } else if (saves_->has(grid_)) {
        sound(sounds, sfx::UI_CONFIRM);
        file_step_ = FileStep::AskOver;
      } else {
        copy_it();
      }
      break;
    case FileStep::AskOver:
      if (pressed & kNo) file_step_ = FileStep::Where;
      else if (pressed & kYes) copy_it();
      break;
    case FileStep::AskErase:
      if (pressed & kNo) {
        file_step_ = FileStep::Pick;
      } else if (pressed & kYes) {
        std::string error;
        sound(sounds, sfx::UI_CONFIRM);
        file_result(saves_->erase(grid_, error));
        if (offered_ >= 0 && !saves_->has(offered_)) offered_ = -1;
      }
      break;
    case FileStep::Done:
    case FileStep::Failed:
      if (!(pressed & kYes)) break;
      sound(sounds, sfx::UI_CONFIRM);
      source_ = -1;
      file_step_ = FileStep::Pick;  // another one, while there are any
      if (!any_save()) to_menu();
      break;
  }
}

void FrontEnd::leave_name() { go(task_ == RENAME_FILE ? Screen::Files : Screen::Grid); }

// A name left blank changes nothing.
void FrontEnd::finish_rename(std::vector<int>& sounds) {
  std::string name = name_;
  while (!name.empty() && name.back() == ' ') name.pop_back();
  if (name.empty()) { leave_name(); return; }
  std::string error;
  sound(sounds, sfx::UI_CONFIRM);
  file_result(saves_->rename(grid_, name, error));
  go(Screen::Files);
}

}  // namespace rq
