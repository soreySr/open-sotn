// Importing each stage's own data tables (water areas, prizes placed in
// rooms, entity set-ups and breakable types) into the disc pack's
// art/<stage>.stage.json. Where they are, and how to recognise them, comes
// from content/importer/stage_data.json; the stages from rooms.json.
#include <algorithm>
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
      const bool listed = cfg["water_tables"].has(stage);  // a table not found by its first entry
      const Json& known = cfg["water_tables"][stage];  // where, or [where, how many rows]
      const bool counted = listed && known.is_array();
      const size_t at = listed ? size_t(num(counted ? known.a[0] : known) - kStageBase) : find(ovl, halves(first));
      const size_t most = size_t(counted ? known.a[1].as_int() : cfg["water_max"].as_int());
      for (size_t o = at; at != std::string::npos && o + 16 <= ovl.size() && water.list.size() < most;
           o += 16) {
        std::vector<int> e;
        for (size_t k = 0; k < 8; ++k) e.push_back(s16_at(ovl, o + 2 * k));
        if (!counted && !(0 <= e[3] && e[3] < e[4] && e[4] <= 0x1000 && 0 <= e[5] && e[5] <= 7 && 0 <= e[6] && e[6] <= 7 && e[1] > 0)) break;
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
      // The table's layout: how many types, and where each column starts
      // after the pointers (most stages: eight types; see breakable_layouts).
      const Json* lay = cfg["breakable_layouts"].has(stage) ? &cfg["breakable_layouts"][stage] : nullptr;
      auto at = [&](const char* key, int fallback) { return lay && lay->has(key) ? (*lay)[key].as_int() : fallback; };
      const size_t types = size_t(at("types", 8));
      const int col_h = at("hitbox_h", 32), col_x = at("explosion", 40), col_set = at("set", 48),
                col_blend = at("blend", 64), col_pal = at("palette", -1), col_y = at("hitbox_y", -1);
      const size_t end = size_t(std::max({col_h, col_x, col_set + 16, col_blend, col_pal, col_y}) + int(types) * 2);
      if (found && p + end <= ovl.size()) {
        auto anim_of = [&](size_t k) {
          JsonOut anim = JsonOut::array();
          const uint32_t ptr = u32_at(ovl, p + 4 * k);
          for (size_t a = ptr - kStageBase; a + 2 <= ovl.size() && ovl[a] && anim.list.size() < 32; a += 2)
            anim.list.push_back(ints({ovl[a], ovl[a + 1]}));
          return anim;
        };
        const Json* extras = cfg["breakable_extras"].has(stage) ? &cfg["breakable_extras"][stage] : nullptr;
        for (size_t k = 0; k < types; ++k) {
          if (!u32_at(ovl, p + 4 * k)) break;
          JsonOut b = JsonOut::record();
          b.add("anim", anim_of(k))
              .add("hitbox_h", JsonOut::of(ovl[p + size_t(col_h) + k]))
              .add("explosion", JsonOut::of(ovl[p + size_t(col_x) + k]))
              .add("set", JsonOut::of(u16_at(ovl, p + size_t(col_set) + 2 * k)))
              .add("blend", JsonOut::of(ovl[p + size_t(col_blend) + k]));
          if (col_pal >= 0) b.add("palette", JsonOut::of(u16_at(ovl, p + size_t(col_pal) + 2 * k)));
          if (col_y >= 0) b.add("hitbox_y", JsonOut::of(int(int16_t(u16_at(ovl, p + size_t(col_y) + 2 * k)))));
          // What the stage's code adds for some types (breakable_extras):
          // its sound and pieces, a lamp drawn with it, what it leaves and drops.
          const std::string key = std::to_string(k);
          static const Json kNothing;
          const Json& own = extras && extras->has(key) ? (*extras)[key] : kNothing;
          const Json& all = extras && extras->has("all") ? (*extras)["all"] : kNothing;
          auto extra = [&](const char* what) { return own.has(what) ? &own[what] : all.has(what) ? &all[what] : nullptr; };
          if (const Json* v = extra("name")) b.add("name", JsonOut::of(v->as_string()));
          if (const Json* v = extra("sound")) b.add("sound", JsonOut::of(int(num(*v))));
          if (const Json* v = extra("sound_placed")) b.add("sound_placed", JsonOut::of(v->as_bool()));
          if (const Json* v = extra("smoky")) b.add("smoky", JsonOut::of(v->as_bool()));
          if (const Json* v = extra("falls")) b.add("falls", JsonOut::of(v->as_string()));
          if (const Json* v = extra("burst")) b.add("burst", JsonOut::of(int(num(*v))));
          if (extras && extras->has(key)) {
            const Json& x = own;
            if (x.has("lamp")) {
              const Json& l = x["lamp"];
              b.add("lamp", JsonOut::record()
                                .add("anim", anim_of(size_t(l["anim_of"].as_int())))
                                .add("set", JsonOut::of(int(num(l["set"]))))
                                .add("blend", JsonOut::of(int(num(l["blend"]))))
                                .add("remains", JsonOut::of(l["remains"].as_int())));
            }
            if (x.has("remains")) b.add("remains", JsonOut::of(x["remains"].as_int()));
            if (x.has("drop")) b.add("drop", JsonOut::of(x["drop"].as_int()));
          }
          breakables.list.push_back(std::move(b));
        }
      }
    }

    // Where the parts of some sets' pictures lie (a beaten enemy falls apart
    // into them): part_layouts, the stage's sets by number. Per picture,
    // [x, y, width, height] a part.
    JsonOut layouts = JsonOut::record();
    if (cfg["part_layouts"].has(stage)) {
      const size_t sets = u32_at(ovl, num(cfg["sprite_sets_at"])) - size_t(kStageBase);
      for (const Json& n : cfg["part_layouts"][stage].a) {
        const size_t entry = sets + 4 * size_t(n.as_int());
        if (entry + 4 > ovl.size()) continue;
        const size_t list = u32_at(ovl, entry) - size_t(kStageBase);
        JsonOut frames = JsonOut::array();
        for (size_t k = 0; k < 256 && list + 4 * k + 4 <= ovl.size(); ++k) {
          const uint32_t ptr = u32_at(ovl, list + 4 * k);
          const size_t at = ptr - size_t(kStageBase);
          if (ptr && (ptr < kStageBase || at + 2 > ovl.size())) break;
          JsonOut parts = JsonOut::array();
          const int count = ptr ? u16_at(ovl, at) : 0;
          for (int i = 0; i < count && count <= 32 && at + 2 + 22 * size_t(i + 1) <= ovl.size(); ++i) {
            const size_t p = at + 2 + 22 * size_t(i);
            parts.list.push_back(ints({s16_at(ovl, p + 2), s16_at(ovl, p + 4), s16_at(ovl, p + 6), s16_at(ovl, p + 8)}));
          }
          frames.list.push_back(std::move(parts));
        }
        layouts.add(std::to_string(n.as_int()), std::move(frames));
      }
    }

    JsonOut all = JsonOut::record();
    const size_t nw = water.list.size(), np = prizes.size(), ne = einit.list.size(), nb = breakables.list.size();
    all.add("water", std::move(water))
        .add("prize_drops", ints(prizes))
        .add("einit", std::move(einit))
        .add("breakables", std::move(breakables))
        .add("part_layouts", std::move(layouts));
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
