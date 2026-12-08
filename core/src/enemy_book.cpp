// Loading the librarian's enemy list data (enemy_book.h).
#include "requiem/enemy_book.h"

#include <fstream>
#include <iterator>
#include <sstream>

#include "requiem/json.h"

namespace rq {

bool load_enemy_book(const std::string& path, EnemyBook& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  Json j;
  if (!parse_json(ss.str(), j, error)) { error = path + ": " + error; return false; }
  if (!j.has("entries") || !j["entries"].is_array()) { error = path + ": needs \"entries\""; return false; }
  std::vector<EnemyBook::Entry> list;
  for (const Json& e : j["entries"].a) {
    EnemyBook::Entry r;
    if (e.is_object() && e.has("name")) {
      r.present = true;
      r.name = e["name"].as_string();
      auto get = [&](const char* k, int& v) { if (e.has(k) && e[k].is_number()) v = e[k].as_int(); };
      get("table_id", r.table_id);
      get("level", r.level);
      get("hp", r.hp);
      get("exp", r.exp);
      get("strong", r.strong);
      get("immune", r.immune);
      get("weak", r.weak);
      get("absorb", r.absorb);
      get("rare_item", r.rare_item);
      get("uncommon_item", r.uncommon_item);
    }
    list.push_back(std::move(r));
  }
  out.entries = std::move(list);
  return true;
}

bool load_enemy_pictures(const std::string& path, EnemyBook& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  auto u16 = [&](size_t at) { return int(b[at]) | int(b[at + 1]) << 8; };
  if (b.size() < 10 || b[0] != 'R' || b[1] != 'Q' || b[2] != 'E' || b[3] != 'P') { error = path + ": not RQEP"; return false; }
  const int w = u16(4), h = u16(6), n = u16(8);
  const size_t each = size_t(w) * size_t(h) * 2;
  if (w <= 0 || h <= 0 || b.size() < 10 + each * size_t(n)) { error = path + ": too short"; return false; }
  out.pic_w = w;
  out.pic_h = h;
  out.pictures.assign(size_t(n), {});
  for (int i = 0; i < n; ++i) {
    std::vector<uint16_t>& p = out.pictures[size_t(i)];
    p.resize(size_t(w) * size_t(h));
    for (size_t k = 0; k < p.size(); ++k) p[k] = uint16_t(u16(10 + each * size_t(i) + k * 2));
  }
  return true;
}

}  // namespace rq
