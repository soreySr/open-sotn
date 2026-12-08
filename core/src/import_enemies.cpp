// Importing enemy stats from the enemy table into the disc pack's
// enemies.json (docs/CONTENT_PACKS.md, "Enemies"), for the enemies the
// engine has a behaviour for. Which ones, and where the table is, come from
// content/importer/enemies.json.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "import_json_out.h"
#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/json.h"

namespace rq {
namespace {
namespace fs = std::filesystem;

uint32_t num(const Json& v) {
  if (v.is_number()) return uint32_t(v.n);
  return uint32_t(std::stoul(v.as_string("0"), nullptr, 0));
}

// An enemy's name: characters stored 0x20 lower, 0 for a space, ending at
// 0xFF or two 0s; spaces trimmed.
std::string enemy_name(const Memory& dra, uint32_t at) {
  std::string s;
  while (dra.has(at) && s.size() < 40) {
    const uint8_t c = dra.u8(at++);
    if (c == 0xFF || (c == 0 && dra.has(at) && dra.u8(at) == 0)) break;
    s += c == 0 ? ' ' : char(c + 0x20);
  }
  const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

}  // namespace

bool import_enemies(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  Json cfg;
  {
    std::ifstream f(fs::path(content_dir) / "importer" / "enemies.json", std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (!f || !parse_json(ss.str(), cfg, error)) { error = "importer/enemies.json: " + error; return false; }
  }
  std::vector<uint8_t> dra_bytes;
  if (!disc.read_file("DRA.BIN", dra_bytes, error)) return false;
  const Memory dra{&dra_bytes, kDraBase};
  const uint32_t table = num(cfg["table"]), size = num(cfg["entry_size"]);
  auto entry = [&](const Json& id) { return table + num(id) * size; };
  auto u16 = [&](uint32_t a) { return static_cast<long long>(dra.u16(a)); };
  auto s16 = [&](uint32_t a) { return static_cast<long long>(int16_t(dra.u16(a))); };
  auto box = [&](uint32_t e) {
    JsonOut b = JsonOut::array();
    b.list.push_back(JsonOut::of(dra.u8(e + 34)));
    b.list.push_back(JsonOut::of(dra.u8(e + 35)));
    return b;
  };

  JsonOut all = JsonOut::record();
  for (const auto& [name, def] : cfg["enemies"].o) {  // by name
    const uint32_t e = entry(def["id"]);
    for (const char* k : {"id", "bite", "shot", "big_shot", "part"})
      if (def.has(k) && !dra.has(entry(def[k]), size)) { error = "enemy table entry for " + name + " is outside DRA.BIN"; return false; }
    JsonOut d = JsonOut::record();
    d.add("behavior", JsonOut::of(def["behavior"].as_string()))
        .add("title", JsonOut::of(enemy_name(dra, dra.u32(e))))
        .add("hp", JsonOut::of(s16(e + 4)))
        .add("attack", JsonOut::of(s16(e + 6)))
        .add("element", JsonOut::of(u16(e + 8)))
        .add("defense", JsonOut::of(s16(e + 10)))
        .add("hitbox_state", JsonOut::of(u16(e + 12)))
        .add("weak", JsonOut::of(u16(e + 14)))
        .add("strong", JsonOut::of(u16(e + 16)))
        .add("immune", JsonOut::of(u16(e + 18)))
        .add("absorb", JsonOut::of(u16(e + 20)))
        .add("level", JsonOut::of(u16(e + 22)))
        .add("exp", JsonOut::of(u16(e + 24)))
        .add("rare_item", JsonOut::of(u16(e + 26)))
        .add("uncommon_item", JsonOut::of(u16(e + 28)))
        .add("rare_rate", JsonOut::of(u16(e + 30)))
        .add("uncommon_rate", JsonOut::of(u16(e + 32)))
        .add("hitbox", box(e))
        .add("flags", JsonOut::of(static_cast<long long>(dra.u32(e + 36))));
    if (def.has("bite")) {
      d.add("bite_attack", JsonOut::of(s16(entry(def["bite"]) + 6)));
      d.add("bite_element", JsonOut::of(u16(entry(def["bite"]) + 8)));
    }
    for (const char* k : {"shot", "big_shot", "part"}) {
      if (!def.has(k)) continue;
      const uint32_t s = entry(def[k]);
      JsonOut shot = JsonOut::record();
      shot.add("hp", JsonOut::of(s16(s + 4))).add("attack", JsonOut::of(s16(s + 6))).add("element", JsonOut::of(u16(s + 8))).add("hitbox", box(s));
      d.add(k, std::move(shot));
    }
    all.add(name, std::move(d));
  }
  std::string text;
  json_emit(text, all, 0, 2);
  text += "\n";
  std::ofstream f(fs::path(pack_dir) / "enemies.json", std::ios::binary | std::ios::trunc);
  f << text;
  if (!f) { error = "cannot write enemies.json"; return false; }
  std::printf("enemies.json: %zu enemies\n", all.fields.size());
  return true;
}

}  // namespace rq
