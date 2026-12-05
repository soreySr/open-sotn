
#include "requiem/game_tables.h"

#include <fstream>
#include <sstream>

#include "requiem/json.h"

namespace rq {
namespace {

std::vector<GameTableBase*>& registry() {
  static std::vector<GameTableBase*> r;  // filled during static initialisation
  return r;
}

}  // namespace

GameTableBase::GameTableBase(const char* id, size_t count, size_t ints_per_entry)
    : id_(id), count_(count), per_(ints_per_entry) {
  registry().push_back(this);
}

bool GameTableBase::set(const std::vector<long long>& ints) {
  if (ints.empty()) {
    clear();
    loaded_ = false;
    return true;
  }
  if (ints.size() != count_ * per_) return false;
  fill(ints);
  loaded_ = true;
  return true;
}

const std::vector<GameTableBase*>& game_tables() { return registry(); }

void clear_game_tables() {
  for (GameTableBase* t : registry()) t->set({});
}

bool load_game_tables(const std::string& path, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  Json j;
  if (!parse_json(ss.str(), j, error)) { error = path + ": " + error; return false; }
  if (!j.is_object()) { error = path + ": must be an object of tables"; return false; }
  for (GameTableBase* t : registry()) {
    if (!j.has(t->id())) continue;
    const Json& v = j[t->id()];
    if (!v.is_array()) { error = path + ": " + t->id() + " must be a list of numbers"; return false; }
    std::vector<long long> ints;
    ints.reserve(v.a.size());
    for (const Json& n : v.a) {
      if (!n.is_number()) { error = path + ": " + t->id() + " must be a list of numbers"; return false; }
      ints.push_back((long long)n.n);
    }
    if (!t->set(ints)) {
      error = path + ": " + t->id() + " has " + std::to_string(ints.size()) + " numbers, expected " +
              std::to_string(t->ints());
      return false;
    }
  }
  return true;
}

}  // namespace rq
