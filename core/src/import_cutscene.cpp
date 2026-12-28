// Importing each stage's cutscenes: the scripts (text, pace, portraits,
// voice cues, flags traded with the actors), the event lists they start,
// the portraits, the speakers' names and palettes, the dialogue box's sweep
// table, each spoken line's length and the actors' animations, into the
// disc pack's sprites/<stage>_cutscene.bin (RQCS, version 4) and
// <stage>_portraits.isprites. No BIOS is needed: the dialogue uses the menu
// font. Where things are comes from content/importer/cutscene.json.
//
// RQCS (little-endian): "RQCS", u32 version 4; u32 segment count, per
// segment u32 address, u32 length, bytes; u16 script count, per script u32
// address; u16 portrait count, per portrait u32 address, u16 frame; u16
// speaker count, per speaker u16 portrait palette, u16 text palette, u8 name
// length, name bytes (menu font codes); u16 sweep count, u16 speeds; u16
// line count, per line u16 sound ID, u16 frames, u8 volume; u16 actor
// animation count, per animation u16 length, bytes; u16 variable count,
// per variable u8 name length, name, u32 address (version 3); u8 the box's
// style, 0 swept, 1 compact or 2 open (version 4).
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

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

using Bytes = std::vector<uint8_t>;

// An address as a script stores it: four bytes giving 20 bits, the first
// byte's eight and a nibble from each of the others.
uint32_t script_address(const uint8_t* b) { return uint32_t(b[0]) << 12 | (b[1] & 15u) << 8 | (b[2] & 15u) << 4 | (b[3] & 15u); }
// A sound ID as a script stores it: a byte, then a nibble.
int script_sound(const uint8_t* b) { return b[0] << 4 | (b[1] & 15); }

template <typename T>
void add_once(std::vector<T>& v, T x) {
  if (std::find(v.begin(), v.end(), x) == v.end()) v.push_back(x);
}

struct Writer {
  Bytes b;
  void u8(uint32_t v) { b.push_back(uint8_t(v)); }
  void u16(uint32_t v) { u8(v); u8(v >> 8); }
  void u32(uint32_t v) { u16(v & 0xFFFF); u16(v >> 16); }
  void raw(const Bytes& d) { b.insert(b.end(), d.begin(), d.end()); }
};

}  // namespace

bool import_cutscenes(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  Json cfg;
  {
    std::ifstream f(fs::path(content_dir) / "importer" / "cutscene.json", std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (!f || !parse_json(ss.str(), cfg, error)) { error = "importer/cutscene.json: " + error; return false; }
  }
  std::vector<uint8_t> dra_bytes;
  if (!disc.read_file("DRA.BIN", dra_bytes, error)) return false;
  const Memory dra{&dra_bytes, kDraBase};
  const fs::path out = fs::path(pack_dir) / "sprites";
  std::error_code ec;
  fs::create_directories(out, ec);

  std::vector<int> operands, event_sizes;
  for (const Json& v : cfg["operands"].a) operands.push_back(v.as_int());
  for (const Json& v : cfg["event_sizes"].a) event_sizes.push_back(v.as_int());
  const uint32_t script_base = num(cfg["script_base"]);
  const int op_end = cfg["op_end"].as_int(), op_sound = cfg["op_play_sound"].as_int(),
            op_events = cfg["op_set_events"].as_int(), op_portrait = cfg["op_load_portrait"].as_int(),
            op_sound2 = cfg["op_sound_2"].as_int(), op_switch = cfg["op_switch"].as_int();

  for (const auto& [stage, t] : cfg["stages"].o) {
    std::string upper = stage;
    for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
    Bytes ovl;
    if (!disc.read_file(stage_folder(upper) + upper + ".BIN", ovl, error)) return false;
    const Memory prog{&ovl, kStageBase};
    auto fail = [&](const char* what, size_t at) {
      char b[96];
      std::snprintf(b, sizeof b, "%s cutscene: %s at %#zx", stage.c_str(), what, at);
      error = b;
      return false;
    };
    auto slice = [&](uint32_t addr, size_t end) { return Bytes(ovl.begin() + (addr - kStageBase), ovl.begin() + long(end)); };

    std::vector<std::pair<uint32_t, Bytes>> segments;
    std::vector<uint32_t> scripts, portraits;
    std::vector<int> sounds;
    // A script with jump tables (SCRIPT_SWITCH: a variable's address, then
    // one address per value it can take) is walked up to its stage's
    // script_end instead of its end opcode, its tables `switch_cases` long.
    const size_t script_end = t.has("script_end") ? num(t["script_end"]) : 0;
    // switch_cases "auto": a table is as long as its entries lead into the
    // script (letters and opcodes never look like such an address).
    const bool count_cases = t["switch_cases"].is_string();
    const int switch_cases = t.has("switch_cases") && !count_cases ? t["switch_cases"].as_int() : 0;
    const auto cases_at = [&](size_t table, size_t from) {
      if (!count_cases) return switch_cases;
      int n = 0;
      for (; table + 4 * size_t(n + 1) <= ovl.size(); ++n) {
        const uint32_t to = script_base + script_address(ovl.data() + table + 4 * size_t(n));
        if (to < kStageBase + from || to >= kStageBase + script_end) break;
      }
      return n;
    };
    for (const Json& s : t["scripts"].a) {
      const uint32_t addr = kStageBase + num(s);
      std::vector<uint32_t> events;
      size_t o = addr - kStageBase;
      for (;;) {  // the script, up to its end opcode
        if (o >= ovl.size()) return fail("script runs off the file", o);
        const int op = ovl[o];
        if (op >= 0x20) { ++o; continue; }  // text
        if (size_t(op) >= operands.size()) return fail("unknown opcode", o);
        const int n = operands[size_t(op)] + (op == op_switch ? 4 * cases_at(o + 5, addr - kStageBase) : 0);
        if (o + 1 + size_t(n) > ovl.size()) return fail("script runs off the file", o);
        const uint8_t* args = ovl.data() + o + 1;
        if (op == op_events) events.push_back(script_base + script_address(args));
        else if (op == op_portrait) add_once(portraits, script_base + script_address(args));
        else if (op == op_sound || op == op_sound2) add_once(sounds, script_sound(args));
        o += 1 + size_t(n);
        if (script_end ? o >= script_end : op == op_end) break;
      }
      scripts.push_back(addr);
      segments.push_back({addr, slice(addr, o)});
      for (uint32_t e : events) {  // each event list, up to 0xFF 0xFF
        if (!prog.has(e)) return fail("event list outside the file", e);
        size_t p = e - kStageBase;
        for (;;) {
          if (p + 3 > ovl.size()) return fail("event list runs off the file", p);
          if (ovl[p] == 0xFF && ovl[p + 1] == 0xFF) { p += 2; break; }
          const int kind = ovl[p + 2];
          if (size_t(kind) >= event_sizes.size()) return fail("unknown event", p);
          p += 3 + size_t(event_sizes[size_t(kind)]);
        }
        segments.push_back({e, slice(e, p)});
      }
    }

    // Portraits: 48 x 72, one byte a pixel; frame n + 1 is portrait n.
    const int pw = cfg["portrait_w"].as_int(), ph = cfg["portrait_h"].as_int();
    std::vector<IndexFrame> frames(1);
    for (uint32_t p : portraits) {
      if (!prog.has(p, size_t(pw * ph))) return fail("portrait outside the file", p);
      frames.push_back({{0, 0, pw, ph, 0, Bytes(prog.at(p), prog.at(p) + pw * ph)}});
    }
    if (!write_index_set((out / (stage + "_portraits.isprites")).string(), frames)) {
      error = "cannot write " + stage + "_portraits.isprites";
      return false;
    }

    auto table = [&](const Json& spec) {
      std::vector<uint32_t> v;
      const size_t o = num(spec.a[0]);
      for (int i = 0; i < spec.a[1].as_int() && o + 2 * size_t(i) + 2 <= ovl.size(); ++i)
        v.push_back(uint32_t(ovl[o + 2 * size_t(i)] | ovl[o + 2 * size_t(i) + 1] << 8));
      return v;
    };
    // A name in the menu font's codes, 0xFF ending it.
    auto name_at = [&](uint32_t c) {
      Bytes name;
      for (; prog.has(c) && prog.u8(c) != 0xFF && name.size() < 32; ++c) name.push_back(prog.u8(c));
      return name;
    };
    std::vector<uint32_t> portrait_pals, text_pals, sweep;
    std::vector<Bytes> names;
    int speakers = 0;
    if (t.has("speakers")) {
      // Speakers the stage's code sets up itself: palettes as its code
      // gives them, each name where its text is.
      for (const Json& sp : t["speakers"].a) {
        portrait_pals.push_back(num(sp["portrait_palette"]));
        text_pals.push_back(num(sp["text_palette"]));
        names.push_back(name_at(kStageBase + num(sp["name"])));
      }
      speakers = int(names.size());
    } else {
      portrait_pals = table(t["portrait_palettes"]);
      text_pals = table(t["text_palettes"]);
      speakers = t["portrait_palettes"].a[1].as_int();
      for (int i = 0; i < t["names"].a[1].as_int(); ++i) {  // a table of pointers to the names
        const uint32_t at = kStageBase + num(t["names"].a[0]) + 4 * uint32_t(i);
        names.push_back(name_at(prog.has(at, 4) ? prog.u32(at) : 0));
      }
      if (int(portrait_pals.size()) < speakers || int(text_pals.size()) < speakers || int(names.size()) < speakers)
        return fail("speaker tables are short", num(t["names"].a[0]));
    }
    if (t.has("sweep")) sweep = table(t["sweep"]);
    const int style = t["style"].as_string("") == "compact" ? 1 : t["style"].as_string("") == "open" ? 2 : 0;

    // Spoken lines: each one's length from the streamed-audio table.
    struct Line { int sound, frames, volume; };
    std::vector<Line> lines;
    const int first_sound = int(num(cfg["xa_first_sound"]));
    for (int s : sounds) {
      if (s < first_sound) continue;
      const uint32_t e = num(cfg["xa_table"]) + 16 * uint32_t(s - first_sound);
      if (!dra.has(e, 16)) return fail("spoken line outside DRA.BIN", size_t(s));
      lines.push_back({s, std::max(0, int32_t(dra.u32(e + 4))), dra.u8(e + 10)});
    }

    // The actors' animations.
    std::vector<Bytes> anims;
    if (t.has("actor_anims")) {
      size_t off = num(t["actor_anims"].a[0]);
      for (int k = 0; k < t["actor_anims"].a[1].as_int(); ++k) {
        size_t o = off;
        for (;;) {
          if (o >= ovl.size()) return fail("actor animation runs off the file", off);
          const int frames_n = ovl[o];
          o += 2;
          if (frames_n == 0 || frames_n == 0xFF) break;
          if (o - off > 256) return fail("actor animation has no end", off);
        }
        anims.push_back(Bytes(ovl.begin() + long(off), ovl.begin() + long(std::min(o, ovl.size()))));
        off = (o + 3) & ~size_t(3);
      }
    }

    // The variables its switches read, by name (the game sets their values).
    std::vector<std::pair<std::string, uint32_t>> vars;
    if (t.has("vars"))
      for (const auto& [name, off] : t["vars"].o) vars.push_back({name, kStageBase + num(off)});

    Writer w;
    w.raw({'R', 'Q', 'C', 'S'});
    w.u32(4);
    w.u32(uint32_t(segments.size()));
    for (const auto& [addr, data] : segments) { w.u32(addr); w.u32(uint32_t(data.size())); w.raw(data); }
    w.u16(uint32_t(scripts.size()));
    for (uint32_t a : scripts) w.u32(a);
    w.u16(uint32_t(portraits.size()));
    for (size_t i = 0; i < portraits.size(); ++i) { w.u32(portraits[i]); w.u16(uint32_t(i + 1)); }
    w.u16(uint32_t(speakers));
    for (size_t i = 0; i < size_t(speakers); ++i) {
      w.u16(portrait_pals[i]);
      w.u16(text_pals[i]);
      w.u8(uint32_t(names[i].size()));
      w.raw(names[i]);
    }
    w.u16(uint32_t(sweep.size()));
    for (uint32_t s : sweep) w.u16(s);
    w.u16(uint32_t(lines.size()));
    for (const Line& l : lines) { w.u16(uint32_t(l.sound)); w.u16(uint32_t(l.frames)); w.u8(uint32_t(l.volume)); }
    w.u16(uint32_t(anims.size()));
    for (const Bytes& a : anims) { w.u16(uint32_t(a.size())); w.raw(a); }
    w.u16(uint32_t(vars.size()));
    for (const auto& [name, a] : vars) {
      w.u8(uint32_t(name.size()));
      w.raw(Bytes(name.begin(), name.end()));
      w.u32(a);
    }
    w.u8(uint32_t(style));
    std::ofstream f(out / (stage + "_cutscene.bin"), std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(w.b.data()), std::streamsize(w.b.size()));
    if (!f) { error = "cannot write " + stage + "_cutscene.bin"; return false; }
    std::printf("%s_cutscene.bin: %zu script(s), %zu segments, %zu portraits, %zu spoken lines, %zu actor animations\n",
                stage.c_str(), scripts.size(), segments.size(), portraits.size(), lines.size(), anims.size());
  }
  return true;
}

}  // namespace rq
