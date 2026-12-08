// Importing each stage's own data tables (water areas, prizes placed in
// rooms, entity set-ups and breakable types) into the disc pack's
// art/<stage>.stage.json. Where they are, and how to recognise them, comes
// from content/importer/stage_data.json; the stages from rooms.json.
#include <cctype>
#include <cstdio>
#include <cstring>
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

bool load_config(const std::string& content_dir, const char* file, Json& out, std::string& error) {
  std::ifstream f(fs::path(content_dir) / "importer" / file, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  if (!f || !parse_json(ss.str(), out, error)) { error = std::string("importer/") + file + ": " + error; return false; }
  return true;
}

// Little-endian readers by file offset.
int u16_at(const std::vector<uint8_t>& b, size_t o) { return b[o] | b[o + 1] << 8; }
int s16_at(const std::vector<uint8_t>& b, size_t o) { return int16_t(u16_at(b, o)); }
uint32_t u32_at(const std::vector<uint8_t>& b, size_t o) { return uint32_t(u16_at(b, o)) | uint32_t(u16_at(b, o + 2)) << 16; }

// Where a byte string first appears, or npos.
size_t find(const std::vector<uint8_t>& hay, const std::vector<uint8_t>& needle) {
  if (needle.empty() || needle.size() > hay.size()) return std::string::npos;
  for (size_t i = 0; i + needle.size() <= hay.size(); ++i)
    if (std::memcmp(hay.data() + i, needle.data(), needle.size()) == 0) return i;
  return std::string::npos;
}

std::vector<uint8_t> halves(const std::vector<int>& v) {
  std::vector<uint8_t> b;
  for (int x : v) { b.push_back(uint8_t(x)); b.push_back(uint8_t(x >> 8)); }
  return b;
}

JsonOut ints(const std::vector<int>& v) {
  JsonOut a = JsonOut::array();
  for (int x : v) a.list.push_back(JsonOut::of(x));
  return a;
}

}  // namespace

bool import_stage_data(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  Json cfg, rooms_cfg;
  if (!load_config(content_dir, "stage_data.json", cfg, error) || !load_config(content_dir, "rooms.json", rooms_cfg, error))
    return false;
  const fs::path art = fs::path(pack_dir) / "art";
  std::error_code ec;
  fs::create_directories(art, ec);

  for (const Json& st : rooms_cfg["stages"].a) {
    const std::string stage = st.as_string();
    std::string upper = stage;
    for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
    std::vector<uint8_t> ovl;
    if (!disc.read_file(stage_folder(upper) + upper + ".BIN", ovl, error)) return false;

    // Water areas: from the first entry, while entries have a surface above
    // the bottom, splash palettes 0-7 and some width.
    JsonOut water = JsonOut::array();
    {
      std::vector<int> first;
      for (const Json& v : cfg["water_first"].a) first.push_back(v.as_int());
      const size_t at = find(ovl, halves(first));
      for (size_t o = at; at != std::string::npos && o + 16 <= ovl.size() && water.list.size() < size_t(cfg["water_max"].as_int());
           o += 16) {
        std::vector<int> e;
        for (size_t k = 0; k < 8; ++k) e.push_back(s16_at(ovl, o + 2 * k));
        if (!(0 <= e[3] && e[3] < e[4] && e[4] <= 0x1000 && 0 <= e[5] && e[5] <= 7 && 0 <= e[6] && e[6] <= 7 && e[1] > 0)) break;
        water.list.push_back(ints(e));
      }
    }

    // Prizes placed in rooms: recognised by their heart and life vessels,
    // or at a known place.
    std::vector<int> prizes;
    {
      const int count = cfg["prize_count"].as_int();
      for (size_t k = 0; ovl.size() >= 20 && k < ovl.size() - 20 && prizes.empty(); k += 2) {
        bool match = true;
        for (const Json& m : cfg["prize_match"].a)
          match = match && u16_at(ovl, k + 2 * size_t(m.a[0].as_int())) == m.a[1].as_int();
        if (match)
          for (int i = 0; i < count; ++i) prizes.push_back(u16_at(ovl, k + 2 * size_t(i)));
      }
      if (prizes.empty() && cfg["prize_tables"].has(stage)) {
        const Json& t = cfg["prize_tables"][stage];
        const size_t o = num(t.a[0]) - kStageBase;
        for (int i = 0; i < t.a[1].as_int() && o + 2 * size_t(i) + 2 <= ovl.size(); ++i) prizes.push_back(u16_at(ovl, o + 2 * size_t(i)));
      }
    }

    // Entity set-ups: from the three entries for animation set 3, while
    // entries look like set-ups.
    JsonOut einit = JsonOut::array();
    {
      std::vector<int> head;
      for (int k = 0; k < cfg["einit_first_count"].as_int(); ++k)
        for (int v : {cfg["einit_first_set"].as_int(), 0, 0, 0, k, 0}) head.push_back(v);
      const bool listed = cfg["einit_tables"].has(stage);
      const size_t at = listed ? size_t(num(cfg["einit_tables"][stage].a[0]) - kStageBase) : find(ovl, halves(head));
      const size_t count = listed ? size_t(cfg["einit_tables"][stage].a[1].as_int()) : SIZE_MAX;
      for (size_t o = at; at != std::string::npos && o + 12 <= ovl.size() && einit.list.size() < count; o += 12) {
        const int set = u16_at(ovl, o), frame = u16_at(ovl, o + 2), unk5a = u16_at(ovl, o + 4), pal = u16_at(ovl, o + 6),
                  enemy = u16_at(ovl, o + 8), pad = u16_at(ovl, o + 10);
        if (listed) {  // a table of known length: every entry as it is
          einit.list.push_back(ints({set, frame, unk5a, pal, enemy}));
          continue;
        }
        const bool set_ok = set < 32 || ((set & 0x8000) && (set & 0x7FFF) < 48);
        if (pad || frame >= 0x100 || unk5a >= 0x100 || pal >= 0x400 || enemy >= 0x1A0 || !set_ok) break;
        einit.list.push_back(ints({set, frame, unk5a, pal, enemy}));
      }
    }

    // Breakable types.
    JsonOut breakables = JsonOut::array();
    if (cfg["breakable_data"].has(stage)) {
      const uint32_t start = num(cfg["breakable_data"][stage]);
      const size_t o = start - kStageBase;
      size_t p = o;
      bool found = true;
      while (p + 4 <= ovl.size() && u32_at(ovl, p) != start) {
        p += 4;
        if (p - o > 0x100) { found = false; break; }
      }
      if (found && p + 72 <= ovl.size()) {
        for (size_t k = 0; k < 8; ++k) {
          const uint32_t ptr = u32_at(ovl, p + 4 * k);
          if (!ptr) break;
          JsonOut anim = JsonOut::array();
          for (size_t a = ptr - kStageBase; a + 2 <= ovl.size() && ovl[a] && anim.list.size() < 32; a += 2)
            anim.list.push_back(ints({ovl[a], ovl[a + 1]}));
          JsonOut b = JsonOut::record();
          b.add("anim", std::move(anim))
              .add("hitbox_h", JsonOut::of(ovl[p + 32 + k]))
              .add("explosion", JsonOut::of(ovl[p + 40 + k]))
              .add("set", JsonOut::of(u16_at(ovl, p + 48 + 2 * k)))
              .add("blend", JsonOut::of(ovl[p + 64 + k]));
          breakables.list.push_back(std::move(b));
        }
      }
    }

    JsonOut all = JsonOut::record();
    const size_t nw = water.list.size(), np = prizes.size(), ne = einit.list.size(), nb = breakables.list.size();
    all.add("water", std::move(water))
        .add("prize_drops", ints(prizes))
        .add("einit", std::move(einit))
        .add("breakables", std::move(breakables));
    std::string text;
    json_emit(text, all, 0, 1);
    std::ofstream f(art / (stage + ".stage.json"), std::ios::binary | std::ios::trunc);
    f << text;
    if (!f) { error = "cannot write " + stage + ".stage.json"; return false; }
    std::printf("%s.stage.json: %zu water areas, %zu prizes, %zu set-ups, %zu breakable types\n", stage.c_str(), nw, np, ne, nb);
  }
  return true;
}

}  // namespace rq
