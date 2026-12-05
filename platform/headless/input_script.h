#pragma once
#include <string>
#include <vector>
#include "requiem/input.h"

namespace rq {

// Input script format, one instruction per line:
//
//   # comment
//   30 NONE              hold nothing for 30 frames
//   40 RIGHT             hold right for 40 frames
//   12 RIGHT+JUMP        hold right and jump for 12 frames
//
// Buttons: LEFT RIGHT UP DOWN JUMP ATTACK BACKDASH BAT MIST WOLF START, combined with '+'.
bool load_input_script(const std::string& path, std::vector<InputFrame>& out, std::string& error);
bool parse_input_script(const std::string& text, std::vector<InputFrame>& out, std::string& error);

}  // namespace rq
