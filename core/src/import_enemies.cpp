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
        .add("table_id", JsonOut::of(static_cast<long long>(num(def["id"]))))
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

  // The librarian's enemy list (enemy_book.h): its entries in order, each
  // an enemy table entry, written whole (the list shows every enemy, not
  // only the ones the engine has a behaviour for).
  if (!cfg.has("book")) return true;
  const Json& book = cfg["book"];
  std::vector<uint8_t> list_file;
  if (!disc.read_file(book["file"].as_string(), list_file, error)) return false;
  const uint32_t at = num(book["offset"]), count = num(book["count"]);
  if (size_t(at) + size_t(count) * 2 > list_file.size()) { error = "importer/enemies.json: the book's list is outside its file"; return false; }
  JsonOut entries = JsonOut::array();
  size_t named = 0;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t id = uint32_t(list_file[at + 2 * i]) | uint32_t(list_file[at + 2 * i + 1]) << 8;
    const uint32_t e = table + id * size;
    if (id == 0xFFFF || !dra.has(e, size)) {  // none: an empty record
      entries.list.push_back(JsonOut::record());
      continue;
    }
    JsonOut d = JsonOut::record();
    d.add("table_id", JsonOut::of(static_cast<long long>(id)))
        .add("name", JsonOut::of(enemy_name(dra, dra.u32(e))))
        .add("level", JsonOut::of(u16(e + 22)))
        .add("hp", JsonOut::of(s16(e + 4)))
        .add("exp", JsonOut::of(u16(e + 24)))
        .add("strong", JsonOut::of(u16(e + 16)))
        .add("immune", JsonOut::of(u16(e + 18)))
        .add("weak", JsonOut::of(u16(e + 14)))
        .add("absorb", JsonOut::of(u16(e + 20)))
        .add("rare_item", JsonOut::of(u16(e + 26)))
        .add("uncommon_item", JsonOut::of(u16(e + 28)));
    entries.list.push_back(std::move(d));
    ++named;
  }
  JsonOut top = JsonOut::record();
  top.add("entries", std::move(entries));
  std::string bt;
  json_emit(bt, top, 0, 2);
  bt += "\n";
  std::ofstream bf(fs::path(pack_dir) / "enemy_book.json", std::ios::binary | std::ios::trunc);
  bf << bt;
  if (!bf) { error = "cannot write enemy_book.json"; return false; }
  std::printf("enemy_book.json: %zu entries\n", named);

  // The pictures, as they are (16-bit colour), in our own small container.
  if (!book.has("pictures")) return true;
  const Json& pics = book["pictures"];
  std::vector<uint8_t> raw;
  if (!disc.read_file(pics["file"].as_string(), raw, error)) return false;
  const uint32_t stride = num(pics["stride"]), w = num(pics["width"]), h = num(pics["height"]);
  if (stride == 0 || w * h * 2 > stride) { error = "importer/enemies.json: bad picture size"; return false; }
  const uint32_t n = uint32_t(raw.size() / stride);
  std::ofstream pf(fs::path(pack_dir) / "enemy_pictures.bin", std::ios::binary | std::ios::trunc);
  auto u16out = [&](uint32_t v) { const char b2[2] = {char(v & 0xFF), char(v >> 8 & 0xFF)}; pf.write(b2, 2); };
  pf.write("RQEP", 4);
  u16out(w);
  u16out(h);
  u16out(n);
  for (uint32_t i = 0; i < n; ++i) pf.write(reinterpret_cast<const char*>(&raw[size_t(i) * stride]), std::streamsize(w * h * 2));
  if (!pf) { error = "cannot write enemy_pictures.bin"; return false; }
  std::printf("enemy_pictures.bin: %u pictures\n", n);
  return true;
}

}  // namespace rq
