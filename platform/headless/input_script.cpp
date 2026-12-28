#include "input_script.h"

#include <fstream>
#include <sstream>

namespace rq {

bool parse_input_script(const std::string& text, std::vector<InputFrame>& out, std::string& error) {
  std::istringstream in(text);
  std::string line;
  int line_no = 0;
  while (std::getline(in, line)) {
    ++line_no;
    if (auto hash = line.find('#'); hash != std::string::npos) line.erase(hash);
    std::istringstream ls(line);
    int count = 0;
    std::string buttons;
    if (!(ls >> count)) continue;  // blank line
    if (!(ls >> buttons)) buttons = "NONE";
    if (count <= 0) { error = "line " + std::to_string(line_no) + ": frame count must be positive"; return false; }

    uint16_t held = 0;
    std::istringstream bs(buttons);
    std::string b;
    while (std::getline(bs, b, '+')) {
      if (b == "NONE") continue;
      else if (b == "LEFT") held |= BTN_LEFT;
      else if (b == "RIGHT") held |= BTN_RIGHT;
      else if (b == "UP") held |= BTN_UP;
      else if (b == "DOWN") held |= BTN_DOWN;
      else if (b == "JUMP") held |= BTN_JUMP;
      else if (b == "ATTACK") held |= BTN_ATTACK;
      else if (b == "ATTACK2") held |= BTN_ATTACK2;
      else if (b == "START") held |= BTN_START;
      else if (b == "SELECT") held |= BTN_SELECT;
      else if (b == "BACKDASH") held |= BTN_BACKDASH;
      else if (b == "BAT") held |= BTN_BAT;
      else if (b == "MIST") held |= BTN_MIST;
      else if (b == "WOLF") held |= BTN_WOLF;
      else if (b == "L2") held |= BTN_L2;
      else { error = "line " + std::to_string(line_no) + ": unknown button '" + b + "'"; return false; }
    }
    out.insert(out.end(), size_t(count), InputFrame{held});
  }
  return true;
}

bool load_input_script(const std::string& path, std::vector<InputFrame>& out, std::string& error) {
  std::ifstream f(path);
  if (!f) { error = "cannot open " + path; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  if (!parse_input_script(ss.str(), out, error)) { error = path + ": " + error; return false; }
  return true;
}

}  // namespace rq
