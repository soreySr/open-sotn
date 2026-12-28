// The file menu's renaming, copying and erasing of save files; see save.h.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "requiem/save.h"

namespace rq {

namespace fs = std::filesystem;

namespace {

bool read_whole(const std::string& path, std::string& text, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  std::ostringstream s;
  if (f) s << f.rdbuf();
  if (!f || f.bad()) { error = "cannot read " + path; return false; }
  text = s.str();
  return true;
}

// Written beside the file and then put in its place, so that a failure
// half way leaves the old file whole.
bool replace_whole(const std::string& path, const std::string& text, std::string& error) {
  const std::string tmp = path + ".tmp";
  std::error_code ec;
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << text;
    f.close();
    if (!f) { error = "cannot write " + tmp; fs::remove(tmp, ec); return false; }
  }
  fs::rename(tmp, path, ec);
  if (!ec) return true;
  error = "cannot replace " + path + ": " + ec.message();
  std::error_code ignored;
  fs::remove(tmp, ignored);
  return false;
}

// The save's text with another name on its name line, all else untouched.
std::string with_name(const std::string& text, const std::string& name) {
  const std::string line = "name " + name;
  size_t at = 0;
  while (at < text.size()) {
    const size_t end = std::min(text.find('\n', at), text.size());
    if (text.compare(at, 5, "name ") == 0 || text.substr(at, end - at) == "name") {
      const size_t stop = end > at && text[end - 1] == '\r' ? end - 1 : end;
      return text.substr(0, at) + line + text.substr(stop);
    }
    at = end + 1;
  }
  return text + (text.empty() || text.back() == '\n' ? "" : "\n") + line + "\n";
}

}  // namespace

bool SaveStore::rename(int slot, const std::string& name, std::string& error) {
  if (!has(slot)) { error = "no file there"; return false; }
  const std::string kept = name.substr(0, size_t(kNameLength));
  if (!dir_.empty()) {
    std::string text;
    if (!read_whole(path(slot), text, error) || !replace_whole(path(slot), with_name(text, kept), error)) return false;
  }
  slots_[size_t(slot)]->name = kept;
  return true;
}

bool SaveStore::copy(int from, int to, std::string& error) {
  if (!has(from)) { error = "no file there"; return false; }
  if (to < 0 || to >= kSaveSlots || to == from) { error = "no such place"; return false; }
  if (unreadable(to)) { error = "that block is used by something else"; return false; }
  if (!dir_.empty()) {
    std::string text;
    if (!read_whole(path(from), text, error) || !replace_whole(path(to), text, error)) return false;
  }
  slots_[size_t(to)] = slots_[size_t(from)];
  return true;
}

bool SaveStore::erase(int slot, std::string& error) {
  if (!has(slot)) { error = "no file there"; return false; }
  if (!dir_.empty()) {
    std::error_code ec;
    fs::remove(path(slot), ec);  // (gone already: no error)
    if (ec) { error = "cannot erase " + path(slot) + ": " + ec.message(); return false; }
  }
  slots_[size_t(slot)].reset();
  return true;
}

}  // namespace rq
