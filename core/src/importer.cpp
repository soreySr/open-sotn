#include "requiem/importer.h"

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "requiem/json.h"

namespace rq {
namespace {

// The fingerprint of the supported release: what identify_disc computes
// for an unmodified US disc. A fact about that disc, not data from it.
constexpr const char* kSupportedFingerprint = "f68770cf65388bd6";

// "BOOT = cdrom:\SLUS_000.67;1" -> "SLUS_000.67" and "SLUS-00067".
bool boot_file(const std::string& cnf, std::string& file, std::string& serial) {
  const size_t at = cnf.find("cdrom:");
  if (at == std::string::npos) return false;
  size_t a = at + 6;
  while (a < cnf.size() && (cnf[a] == '\\' || cnf[a] == '/')) ++a;
  size_t b = a;
  while (b < cnf.size() && cnf[b] != ';' && !std::isspace(static_cast<unsigned char>(cnf[b]))) ++b;
  file = cnf.substr(a, b - a);
  std::string s;
  for (char c : file)
    if (std::isalnum(static_cast<unsigned char>(c))) s += char(std::toupper(static_cast<unsigned char>(c)));
  if (s.size() < 5) return false;
  serial = s.substr(0, 4) + "-" + s.substr(4);
  return true;
}

}  // namespace

std::string fingerprint_of(const std::vector<std::vector<uint8_t>>& parts) {
  uint64_t h = 1469598103934665603ull;
  for (const auto& p : parts) {
    for (uint8_t b : p) { h ^= b; h *= 1099511628211ull; }
    h ^= 0xFF; h *= 1099511628211ull;  // keeps the parts apart
  }
  char buf[17];
  std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(h));
  return buf;
}

bool identify_disc(DiscImage& disc, DiscId& out, std::string& error) {
  out = DiscId{};
  std::vector<uint8_t> cnf, boot, dra;
  if (!disc.read_file("SYSTEM.CNF", cnf, error)) {
    error = "this is not a PlayStation game disc (no SYSTEM.CNF)";
    return false;
  }
  std::string file;
  if (!boot_file(std::string(cnf.begin(), cnf.end()), file, out.serial)) {
    error = "this disc's SYSTEM.CNF names no program to start";
    return false;
  }
  if (!disc.read_file(file, boot, error)) return false;
  if (out.serial != SUPPORTED_SERIAL) {
    out.problem = "This disc is " + out.serial + ". Requiem reads the North American release, " +
                  SUPPORTED_SERIAL + ".";
    return true;
  }
  if (!disc.read_file("DRA.BIN", dra, error)) return false;
  out.fingerprint = fingerprint_of({cnf, boot, dra});
  if (out.fingerprint != kSupportedFingerprint) {
    out.problem = "This " + out.serial + " disc differs from the release Requiem knows (fingerprint " +
                  out.fingerprint + "): it may be another revision or a modified copy.";
    return true;
  }
  out.supported = true;
  return true;
}

bool import_tables(DiscImage& disc, const std::string& map_path, const std::string& out_file, std::string& error) {
  std::ifstream mf(map_path, std::ios::binary);
  if (!mf) { error = "cannot open the table map " + map_path; return false; }
  std::stringstream ss;
  ss << mf.rdbuf();
  Json map;
  if (!parse_json(ss.str(), map, error) || !map["tables"].is_object()) {
    error = map_path + ": not a table map";
    return false;
  }
  struct Kind { int bytes; bool is_signed; };
  const std::map<std::string, Kind> kinds = {{"u8", {1, false}},  {"s8", {1, true}},  {"u16", {2, false}},
                                             {"s16", {2, true}},  {"u32", {4, false}}, {"s32", {4, true}}};
  std::map<std::string, std::vector<uint8_t>> files;  // each disc file read once
  std::ostringstream out;
  out << "{\n";
  bool first = true;
  for (const auto& [id, t] : map["tables"].o) {
    const std::string file = t["file"].as_string();
    const auto kind = kinds.find(t["type"].as_string());
    const long long offset = (long long)t["offset"].n, count = (long long)t["count"].n;
    if (kind == kinds.end() || offset < 0 || count <= 0) { error = id + ": bad map entry"; return false; }
    if (!files.count(file) && !disc.read_file(file, files[file], error)) return false;
    const std::vector<uint8_t>& data = files[file];
    const long long end = offset + count * kind->second.bytes;
    if (end > (long long)data.size()) { error = id + ": past the end of " + file; return false; }
    out << (first ? "" : ",\n") << " \"" << id << "\": [";
    first = false;
    for (long long k = 0; k < count; ++k) {
      const uint8_t* p = data.data() + offset + k * kind->second.bytes;
      uint32_t u = 0;
      for (int b = 0; b < kind->second.bytes; ++b) u |= uint32_t(p[b]) << (8 * b);
      long long v = u;
      if (kind->second.is_signed) {
        const int bits = 8 * kind->second.bytes;
        if (u >> (bits - 1)) v = (long long)u - (1ll << bits);
      }
      out << (k ? ", " : "") << v;
    }
    out << "]";
  }
  out << "\n}\n";
  std::ofstream f(out_file, std::ios::binary | std::ios::trunc);
  if (!f || !(f << out.str())) { error = "cannot write " + out_file; return false; }
  return true;
}

bool import_disc(const std::string& cue_path, const std::string& content_dir, const std::string& cache_dir,
                 ImportProgress progress, void* user, std::string& error) {
  namespace fs = std::filesystem;
  auto report = [&](const char* what, float done) { if (progress) progress(user, what, done); };
  report("Reading the disc", 0.0f);
  DiscImage disc;
  if (!disc.open(cue_path, error)) return false;
  DiscId id;
  if (!identify_disc(disc, id, error)) return false;
  if (!id.supported) { error = id.problem; return false; }

  // A fresh pack folder; the old manifest goes first so a half-made cache
  // is never taken for a finished one.
  std::error_code ec;
  fs::remove(fs::path(cache_dir) / "manifest.json", ec);
  const fs::path pack = fs::path(cache_dir) / "packs" / "disc";
  fs::create_directories(pack, ec);
  if (ec) { error = "cannot make " + pack.string() + ": " + ec.message(); return false; }

  report("Game tables", 0.1f);
  if (!import_tables(disc, (fs::path(content_dir) / "importer" / "game_tables.json").string(),
                     (pack / "tables.json").string(), error))
    return false;

  report("Rooms and tiles", 0.2f);
  std::string stages, start;
  if (!import_rooms(disc, content_dir, pack.string(), stages, start, error)) return false;

  // (pack.json names the sprites folder and the rest once all are written,
  // below: the engine takes the sprites folder as a whole.)
  report("Animation sets", 0.4f);
  if (!import_sprite_sets(disc, content_dir, pack.string(), error)) return false;

  report("Alucard and the weapons", 0.5f);
  if (!import_player(disc, content_dir, pack.string(), error)) return false;
  if (!import_weapon_pictures(disc, content_dir, pack.string(), error)) return false;

  report("Items, the menu and the HUD", 0.6f);
  if (!import_items(disc, content_dir, pack.string(), error)) return false;
  if (!import_hud(disc, content_dir, pack.string(), error)) return false;

  report("The title screen, menus and map", 0.65f);
  if (!import_menus(disc, content_dir, pack.string(), error)) return false;
  if (!import_extras(disc, content_dir, pack.string(), error)) return false;
  if (!import_familiars(disc, content_dir, pack.string(), error)) return false;

  report("Enemies and stage data", 0.7f);
  if (!import_enemies(disc, content_dir, pack.string(), error)) return false;
  if (!import_stage_data(disc, content_dir, pack.string(), error)) return false;

  report("Cutscenes", 0.75f);
  if (!import_cutscenes(disc, content_dir, pack.string(), error)) return false;
  if (!import_ending(disc, content_dir, pack.string(), error)) return false;

  report("Sound effects", 0.8f);
  if (!import_sounds(disc, content_dir, pack.string(), error)) return false;

  report("Music", 0.85f);
  if (!import_music(disc, content_dir, pack.string(), progress, user, 0.85f, 0.98f, error)) return false;
  report("The films", 0.98f);
  if (!import_movies(disc, content_dir, pack.string(), error)) return false;

  // The pack names what has been imported.
  {
    std::ofstream pj(pack / "pack.json", std::ios::binary | std::ios::trunc);
    pj << "{\n  \"format\": 1,\n  \"id\": \"disc\",\n  \"name\": \"Your disc (" << id.serial
       << ")\",\n  \"start\": \"" << start << "\",\n  \"stages\": " << stages
       << ",\n  \"enemy_defs\": \"enemies.json\""
       << ",\n  \"enemy_book\": \"enemy_book.json\""
       << ",\n  \"enemy_pictures\": \"enemy_pictures.bin\""
       << ",\n  \"candle_sprites\": \"objects/dra3.sprites\""
       << ",\n  \"castle_map\": \"map/castle.rqmap\""
       << ",\n  \"save_coffin\": \"objects/save_coffin.txt\""
       << ",\n  \"palette_anims\": \"objects/palette_anims.txt\""
       << ",\n  \"player_anims\": \"player/alucard.anim\""
       << ",\n  \"sprite_sets\": \"sprites\""
       << ",\n  \"items\": \"sprites/items.json\""
       << ",\n  \"menu\": \"menu/menu.rqmn\""
       << ",\n  \"sounds\": \"audio\""
       << ",\n  \"music\": \"music\""
       << ",\n  \"tables\": \"tables.json\"\n}\n";
    if (!pj) { error = "cannot write " + (pack / "pack.json").string(); return false; }
  }
  report("Done", 1.0f);
  CacheManifest m;
  m.importer = IMPORTER_VERSION;
  m.serial = id.serial;
  m.fingerprint = id.fingerprint;
  m.source = fs::absolute(cue_path).string();
  return write_manifest(cache_dir, m, error);
}

bool read_manifest(const std::string& cache_dir, CacheManifest& out) {
  out = CacheManifest{};
  std::ifstream f(std::filesystem::path(cache_dir) / "manifest.json", std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  Json j;
  std::string err;
  if (!parse_json(ss.str(), j, err) || !j.is_object()) return false;
  out.importer = j["importer"].as_int();
  out.serial = j["serial"].as_string();
  out.fingerprint = j["fingerprint"].as_string();
  out.source = j["source"].as_string();
  return true;
}

bool write_manifest(const std::string& cache_dir, const CacheManifest& m, std::string& error) {
  // A JSON string; other bytes (a path's UTF-8) as they are.
  auto json_escape = [](const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
      if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
      else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
      else o += char(c);
    }
    return o;
  };
  std::error_code ec;
  std::filesystem::create_directories(cache_dir, ec);
  std::ofstream f(std::filesystem::path(cache_dir) / "manifest.json", std::ios::binary | std::ios::trunc);
  if (!f) { error = "cannot write " + cache_dir + "/manifest.json"; return false; }
  f << "{\n  \"importer\": " << m.importer << ",\n  \"serial\": \"" << json_escape(m.serial)
    << "\",\n  \"fingerprint\": \"" << json_escape(m.fingerprint) << "\"";
  if (!m.source.empty()) f << ",\n  \"source\": \"" << json_escape(m.source) << "\"";
  f << "\n}\n";
  return bool(f);
}

bool cache_is_current(const std::string& cache_dir) {
  CacheManifest m;
  return read_manifest(cache_dir, m) && m.importer == IMPORTER_VERSION;
}

}  // namespace rq
