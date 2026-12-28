#include "requiem/content_pack.h"

#include <algorithm>

namespace rq {
namespace {

bool fail(std::string& error, const std::string& what) {
  error = what;
  return false;
}

bool is_int(const Json& v) { return v.is_number() && double(int(v.n)) == v.n; }

// [a, b] of integers.
bool int_pair(const Json& v, int& a, int& b) {
  if (!v.is_array() || v.a.size() != 2 || !is_int(v.a[0]) || !is_int(v.a[1])) return false;
  a = int(v.a[0].n);
  b = int(v.a[1].n);
  return true;
}

// Text that goes on one line of the room text format.
bool one_line(const std::string& s) { return s.find('\n') == std::string::npos && s.find('\r') == std::string::npos; }

std::string hex(int v, int digits) {
  static const char* d = "0123456789abcdef";
  std::string s(size_t(digits), '0');
  for (int k = digits - 1; k >= 0; --k, v >>= 4) s[size_t(k)] = d[v & 15];
  return s;
}

bool rows(const Json& v, const char* what, std::string& out, std::string& error) {
  if (!v.is_array()) return fail(error, std::string("\"") + what + "\" must be a list of strings");
  for (const Json& r : v.a) {
    if (!r.is_string() || !one_line(r.s)) return fail(error, std::string("\"") + what + "\" must be a list of strings");
    out += r.s;
    out += '\n';
  }
  return true;
}

}  // namespace

bool valid_content_id(const std::string& id) {
  if (id.empty() || id.size() > 64) return false;
  for (char c : id)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
      return false;
  return true;
}

bool pack_info_from_json(const Json& j, PackInfo& out, std::string& error) {
  if (!j.is_object()) return fail(error, "pack.json must hold an object");
  if (!is_int(j["format"]) || int(j["format"].n) != PACK_FORMAT)
    return fail(error, "pack.json: \"format\" must be " + std::to_string(PACK_FORMAT));
  PackInfo p;
  p.id = j["id"].as_string();
  if (!valid_content_id(p.id)) return fail(error, "pack.json: \"id\" must be letters, digits, '_' or '-'");
  p.name = j["name"].as_string(p.id);
  if (j.has("after")) {
    if (!j["after"].is_array()) return fail(error, "pack.json: \"after\" must be a list of pack ids");
    for (const Json& a : j["after"].a) {
      if (!a.is_string()) return fail(error, "pack.json: \"after\" must be a list of pack ids");
      p.after.push_back(a.s);
    }
  }
  p.json = j;
  out = std::move(p);
  return true;
}

bool order_packs(std::vector<PackInfo>& packs, std::string& error) {
  std::sort(packs.begin(), packs.end(), [](const PackInfo& a, const PackInfo& b) { return a.id < b.id; });
  for (size_t i = 1; i < packs.size(); ++i)
    if (packs[i].id == packs[i - 1].id) return fail(error, "two packs have the id '" + packs[i].id + "'");
  std::vector<PackInfo> ordered;
  std::vector<bool> placed(packs.size(), false);
  auto done = [&](const std::string& id) {
    for (const PackInfo& p : ordered) if (p.id == id) return true;
    return false;
  };
  while (ordered.size() < packs.size()) {
    bool progress = false;
    for (size_t i = 0; i < packs.size(); ++i) {  // lowest id that is ready
      if (placed[i]) continue;
      bool ready = true;
      for (size_t k = 0; k < packs.size(); ++k)  // lower layers go first
        if (!placed[k] && packs[k].layer < packs[i].layer) ready = false;
      for (const std::string& a : packs[i].after)  // only packs of the same layer can be waited for
        for (const PackInfo& q : packs)
          if (q.id == a && q.layer == packs[i].layer && !done(a)) ready = false;
      if (!ready) continue;
      placed[i] = true;
      ordered.push_back(packs[i]);
      progress = true;
      break;
    }
    if (!progress) {
      std::string stuck;
      for (size_t i = 0; i < packs.size(); ++i) if (!placed[i]) stuck += (stuck.empty() ? "" : ", ") + packs[i].id;
      return fail(error, "packs wait for each other: " + stuck);
    }
  }
  packs = std::move(ordered);
  return true;
}

bool room_json_to_text(const Json& j, std::string& out, std::string& error) {
  if (!j.is_object()) return fail(error, "a room must be an object");
  std::string t;
  const std::string id = j["id"].as_string();
  if (!valid_content_id(id)) return fail(error, "\"id\" must be letters, digits, '_' or '-'");
  const std::string name = j["name"].as_string(id);
  if (!one_line(name)) return fail(error, "\"name\" must be one line");
  t += "name " + name + "\n";
  int a = 0, b = 0;
  const bool grid = j.has("grid");
  if (grid == j.has("codes")) return fail(error, "a room needs either \"grid\" or \"codes\" (not both)");
  if (!grid) {
    if (!int_pair(j["size"], a, b) || a <= 0 || b <= 0 || a > 4096 || b > 4096)
      return fail(error, "\"size\" must be [width, height] in tiles");
    t += "size " + std::to_string(a) + " " + std::to_string(b) + "\n";
    if (!int_pair(j["spawn"], a, b)) return fail(error, "\"spawn\" must be [x, y] in tiles");
    t += "spawn " + std::to_string(a) + " " + std::to_string(b) + "\n";
  } else if (j.has("size") || j.has("spawn")) {
    return fail(error, "a \"grid\" room takes its size from the grid and its spawn from 'P'");
  }
  if (j.has("map")) {
    if (!int_pair(j["map"], a, b)) return fail(error, "\"map\" must be [x, y] in map squares");
    t += "map " + std::to_string(a) + " " + std::to_string(b) + "\n";
  }
  if (j.has("layer_z")) {
    if (!int_pair(j["layer_z"], a, b) || a < 0 || b < 0) return fail(error, "\"layer_z\" must be [fg, bg]");
    t += "layer_z " + std::to_string(a) + " " + std::to_string(b) + "\n";
  }
  if (j.has("gfx_bank")) {
    if (!j["gfx_bank"].is_number() || j["gfx_bank"].as_int() < 0) return fail(error, "\"gfx_bank\" must be a bank number");
    t += "gfx_bank " + std::to_string(j["gfx_bank"].as_int()) + "\n";
  }
  if (j.has("colour_program")) {
    if (!j["colour_program"].is_number() || j["colour_program"].as_int() < 0)
      return fail(error, "\"colour_program\" must be a program number");
    t += "colour_program " + std::to_string(j["colour_program"].as_int()) + "\n";
  }
  if (j["lightning"].as_bool()) t += "lightning\n";
  if (j.has("backdrop")) {
    const std::string b = j["backdrop"].as_string();
    if (b != "sky" && b != "wall" && b != "arches") return fail(error, "\"backdrop\" must be sky, wall or arches");
    t += "backdrop " + b + "\n";
  }
  if (j["save_room"].as_bool()) t += "save_room\n";
  if (j["loading_room"].as_bool()) t += "loading_room\n";
  if (j["hide_on_map"].as_bool()) t += "hide_on_map\n";
  if (j.has("exit_right")) {
    const std::string e = j["exit_right"].as_string();
    if (!valid_content_id(e)) return fail(error, "\"exit_right\" must be a room id");
    t += "exit right " + e + "\n";
  }
  if (j.has("enemies")) {
    if (!j["enemies"].is_array()) return fail(error, "\"enemies\" must be a list");
    for (const Json& e : j["enemies"].a) {
      const std::string kind = e["kind"].as_string();
      if (!valid_content_id(kind) || !is_int(e["x"]) || !is_int(e["y"]))
        return fail(error, "each enemy needs \"kind\", \"x\" and \"y\"");
      if (e.has("params") && !is_int(e["params"])) return fail(error, "an enemy's \"params\" must be a number");
      t += "enemy " + kind + " " + std::to_string(int(e["x"].n)) + " " + std::to_string(int(e["y"].n));
      if (e.has("params")) t += " " + std::to_string(int(e["params"].n));
      t += "\n";
    }
  }
  if (j.has("objects")) {
    if (!j["objects"].is_array()) return fail(error, "\"objects\" must be a list");
    for (const Json& o : j["objects"].a) {
      const std::string kind = o["name"].as_string();
      if (!valid_content_id(kind) || !is_int(o["x"]) || !is_int(o["y"]))
        return fail(error, "each object needs \"name\", \"x\" and \"y\"");
      const Json& p = o["params"];
      if (o.has("params") && !is_int(p)) return fail(error, "an object's \"params\" must be a number");
      t += "object " + kind + " " + std::to_string(int(o["x"].n)) + " " + std::to_string(int(o["y"].n)) + " " +
           std::to_string(p.as_int(0));
      if (o.has("slot") || o.has("mode")) {
        if ((o.has("slot") && !is_int(o["slot"])) || (o.has("mode") && !is_int(o["mode"])))
          return fail(error, "an object's \"slot\" and \"mode\" must be numbers");
        t += " " + std::to_string(o["slot"].as_int(-1)) + " " + std::to_string(o["mode"].as_int(0));
      }
      t += "\n";
    }
  }
  if (j.has("swaps")) {
    if (!j["swaps"].is_array()) return fail(error, "\"swaps\" must be a list");
    for (const Json& s : j["swaps"].a) {
      const std::string sn = s["name"].as_string();
      if (!valid_content_id(sn) || !is_int(s["x"]) || !is_int(s["y"]) || !is_int(s["code"]) || !is_int(s["picture"]) ||
          s["x"].n < 0 || s["y"].n < 0 || s["code"].n < 0 || s["code"].n > 255 || s["picture"].n < 0 ||
          s["picture"].n > 65535)
        return fail(error, "each swap needs \"name\", \"x\", \"y\", \"code\" (0-255) and \"picture\" (0-65535)");
      t += "swap " + sn + " " + std::to_string(int(s["x"].n)) + " " + std::to_string(int(s["y"].n)) + " " +
           hex(int(s["code"].n), 2) + " " + hex(int(s["picture"].n), 4) + "\n";
    }
  }
  if (grid) {
    t += "---\n";
    if (!rows(j["grid"], "grid", t, error)) return false;
    if (j.has("fg") || j.has("bg")) return fail(error, "a \"grid\" room has no tile pictures (use \"codes\")");
  } else {
    t += "---codes\n";
    if (!rows(j["codes"], "codes", t, error)) return false;
    if (j.has("fg")) {
      const Json& fg = j["fg"];
      if (fg.has("flags") && !is_int(fg["flags"])) return fail(error, "\"fg\".\"flags\" must be a number");
      t += "---fg " + std::to_string(fg["flags"].as_int(0)) + "\n";
      if (!rows(fg["rows"], "fg.rows", t, error)) return false;
    }
    if (j.has("bg")) {
      const Json& bg = j["bg"];
      for (const char* k : {"width", "height"})
        if (!is_int(bg[k]) || bg[k].n <= 0 || bg[k].n > 4096) return fail(error, std::string("\"bg\" needs \"") + k + "\"");
      for (const char* k : {"scroll", "flags"})
        if (bg.has(k) && (!is_int(bg[k]) || bg[k].n < 0)) return fail(error, std::string("\"bg\".\"") + k + "\" must be a number");
      t += "---bg " + std::to_string(int(bg["width"].n)) + " " + std::to_string(int(bg["height"].n)) + " " +
           std::to_string(bg["scroll"].as_int(0)) + " " + std::to_string(bg["flags"].as_int(0)) + "\n";
      if (!rows(bg["rows"], "bg.rows", t, error)) return false;
    }
  }
  out = std::move(t);
  return true;
}

bool room_from_json(const Json& j, Room& out, std::string& error) {
  std::string text;
  if (!room_json_to_text(j, text, error)) return false;
  Room r;
  if (!parse_room_text(text, r, error)) return false;
  r.id = j["id"].as_string();
  r.stage = j.has("stage") ? j["stage"].as_string() : r.id.substr(0, r.id.find('_'));
  if (!valid_content_id(r.stage)) return fail(error, "\"stage\" must be letters, digits, '_' or '-'");
  out = std::move(r);
  return true;
}

}  // namespace rq
