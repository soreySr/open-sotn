// Importing Alucard (animation timing, hitboxes, frames, and the pictures
// of his frames, the bat's and the wolf's pieces) and the hand equipment
// with each weapon's attack data, into the disc pack's player/ folder:
// alucard.anim, alucard.sprites (RQSP) and weapons.txt. Where things are
// comes from content/importer/player.json.
#include <algorithm>
#include <array>
#include <map>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>

#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/json.h"

#include "requiem/weapons.h"

namespace rq {
namespace {
namespace fs = std::filesystem;

uint32_t num(const Json& v) {
  if (v.is_number()) return uint32_t(v.n);
  return uint32_t(std::stoul(v.as_string("0"), nullptr, 0));
}
int s8(const Memory& m, uint32_t a) { return int8_t(m.u8(a)); }
int s16(const Memory& m, uint32_t a) { return int16_t(m.u16(a)); }

// A colour at full strength (Alucard's pictures don't keep the blend bit).
uint32_t solid_argb(uint16_t c) {
  if (c == 0) return 0;
  const uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
  return 0xFF000000u | (r * 255 / 31) << 16 | (g * 255 / 31) << 8 | (b * 255 / 31);
}

struct Picture { int w = 0, h = 0; std::vector<uint32_t> px; };  // w 0: none

// Animation steps: (duration, pose). 0xFFFD splices in a shared run;
// 0, 0xFFFF and 0xFFFE (loop, end, chain) close the animation.
constexpr int kSplice = 0xFFFD, kLoop = 0, kEnd = 0xFFFF, kChain = 0xFFFE;
bool closes(int d) { return d == kLoop || d == kEnd || d == kChain; }

std::vector<std::pair<int, int>> read_anim(const Memory& dra, uint32_t at, uint32_t shared) {
  std::vector<std::pair<int, int>> out;
  for (int n = 0; n < 512 && dra.has(at, 4); ++n, at += 4) {
    const int d = dra.u16(at), pose = dra.u16(at + 2);
    if (d == kSplice) {
      for (uint32_t run = dra.u32(shared + 4 * uint32_t(pose & 0xFF)); dra.has(run, 4) && dra.u16(run) != kEnd; run += 4)
        out.push_back({dra.u16(run), dra.u16(run + 2)});
      continue;
    }
    out.push_back({d, pose});
    if (closes(d)) break;
  }
  return out;
}

// A sprite from the sheet: width, height, offset x, y, then 4-bit indices
// (left pixel in the low half of each byte).
std::optional<std::vector<uint32_t>> sprite_pixels(const Memory& arc, uint32_t sp, const uint16_t* palette) {
  const int w = arc.u8(sp), h = arc.u8(sp + 1);
  if (!arc.has(sp + 4, size_t((w * h + 1) / 2))) return std::nullopt;
  std::vector<uint32_t> out;
  out.reserve(size_t(w * h));
  for (int i = 0; i < w * h; ++i) {
    const uint8_t b = arc.u8(sp + 4 + uint32_t(i / 2));
    const uint32_t entry = (i & 1) ? b >> 4 : b & 15;
    // Which of the sixteen colours it is goes along in the top byte (0xF0 +
    // the number): his colours change as he plays (cloaks, his eyes' glow).
    out.push_back(entry ? (solid_argb(palette[entry]) & 0xFFFFFFu) | (0xF0u | entry) << 24 : 0);
  }
  return out;
}

void write_pictures(std::vector<uint8_t>& b, const std::vector<Picture>& pics) {
  auto u16 = [&](int v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); };
  auto u32 = [&](uint32_t v) { for (int k = 0; k < 4; ++k) b.push_back(uint8_t(v >> (8 * k))); };
  u32(uint32_t(pics.size()));
  for (const Picture& p : pics) {
    u16(p.w);
    u16(p.h);
    for (uint32_t c : p.px) u32(c);
  }
}

// --- Weapons ------------------------------------------------------------------

struct WeaponRecord {
  int first = 0, sound = 0, sound_pose = 0, palette = 0;
  std::vector<std::vector<int>> poses, frames;  // 7 variants: hitbox and picture per pose
  std::vector<std::array<int, 4>> boxes;
  bool shield = false;
  std::vector<std::pair<bool, std::vector<std::array<int, 3>>>> anims;  // shields: (hold, steps)
};

// An item's name: characters stored 0x20 lower, 0 for a space, ending at
// 0xFF or two 0s.
std::string item_name(const Memory& dra, uint32_t at) {
  std::string s;
  while (dra.has(at) && s.size() < 40) {
    const uint8_t c = dra.u8(at++);
    if (c == 0xFF || (c == 0 && (!dra.has(at) || dra.u8(at) == 0))) break;
    s += c == 0 ? ' ' : char(c + 0x20);
  }
  const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// A weapon file's attack records, found by their shape: 16 bytes each
// (frames address, hitbox address, palette, sound, first player animation,
// sound pose, 0), the same frames address in each. The frames address
// leads to seven pose lists (u16: picture in the low 9 bits, hitbox above;
// 0xFFFF ends a list); each record's hitboxes run up to the nearest of the
// lists, the frames address or another record's hitboxes.
std::vector<WeaponRecord> weapon_records(const Memory& blk) {
  const uint32_t base = blk.base, size = uint32_t(blk.bytes->size());
  auto in = [&](uint32_t p) { return p >= base && p < base + size; };
  for (uint32_t o = 0; o + 48 < size; o += 4) {
    auto rec = [&](uint32_t at) {
      return std::array<int64_t, 7>{blk.u32(base + at), blk.u32(base + at + 4), blk.u16(base + at + 8),
                                    blk.u16(base + at + 10), blk.u8(base + at + 12), blk.u8(base + at + 13),
                                    s16(blk, base + at + 14)};
    };
    const auto r0 = rec(o);
    if (r0[6] != 0 || !in(uint32_t(r0[0])) || !in(uint32_t(r0[1])) || r0[4] < 0x20) continue;
    std::vector<std::array<int64_t, 7>> recs;
    for (uint32_t k = 0; k < 16 && o + 16 * (k + 1) <= size; ++k) {
      const auto r = rec(o + 16 * k);
      if (r[6] != 0 || !in(uint32_t(r[0])) || !in(uint32_t(r[1])) || r[4] < 0x20) break;  // (records may name different lists)
      recs.push_back(r);
    }
    if (recs.empty()) continue;
    // Each record names a list of seven frame lists (one per variant); the
    // two-handed swords' file has several.
    struct Lists { std::vector<uint32_t> groups; std::vector<std::vector<int>> poses, pics; int most = 0; };
    std::map<uint32_t, Lists> lists;
    auto read_lists = [&](uint32_t frames, Lists& l) {
      for (uint32_t v = 0; v < 7; ++v) l.groups.push_back(blk.has(frames + 4 * v, 4) ? blk.u32(frames + 4 * v) : 0);
      if (!std::all_of(l.groups.begin(), l.groups.end(), in)) return false;
      for (uint32_t g : l.groups) {
        std::vector<int> box, pic;
        bool ended = false;
        for (uint32_t p = g; box.size() < 64 && blk.has(p, 2); p += 2) {
          const int w = blk.u16(p);
          if (w == 0xFFFF) { ended = true; break; }
          box.push_back(w >> 9);
          pic.push_back(w & 0x1FF);
          l.most = std::max(l.most, w >> 9);
        }
        if (!ended) return false;
        l.poses.push_back(box);
        l.pics.push_back(pic);
      }
      return true;
    };
    std::set<uint32_t> tables, stops;
    size_t good = 0;
    for (; good < recs.size(); ++good) {
      const uint32_t frames = uint32_t(recs[good][0]);
      if (!lists.count(frames)) {
        Lists l;
        if (!read_lists(frames, l)) break;
        for (uint32_t g : l.groups) stops.insert(g);
        lists[frames] = std::move(l);
      }
      stops.insert(frames);
      tables.insert(uint32_t(recs[good][1]));
    }
    if (!good) continue;
    recs.resize(good);
    std::vector<WeaponRecord> out;
    bool ok = true;
    for (const auto& r : recs) {
      const uint32_t b = uint32_t(r[1]);
      const Lists& l = lists[uint32_t(r[0])];
      uint32_t end = 0;
      auto consider = [&](uint32_t a) { if (a > b && (!end || a < end)) end = a; };
      for (uint32_t g : stops) consider(g);
      for (uint32_t t : tables) consider(t);
      const int count = end ? int((end - b) / 4) : 0;
      if (count <= 0 || count > 128 || l.most >= count) { ok = false; break; }
      WeaponRecord w;
      w.first = int(r[4]);
      w.sound = int(r[3]);
      w.sound_pose = int(r[5]);
      w.palette = int(r[2]);
      w.poses = l.poses;
      w.frames = l.pics;
      for (int k = 0; k < count; ++k)
        w.boxes.push_back({s8(blk, b + 4 * uint32_t(k)), s8(blk, b + 4 * uint32_t(k) + 1), s8(blk, b + 4 * uint32_t(k) + 2),
                           s8(blk, b + 4 * uint32_t(k) + 3)});
      out.push_back(std::move(w));
    }
    if (ok && !out.empty()) return out;
  }
  return {};
}

// A shield file: its program plays its own animations, a table of
// fourteen addresses (hold by the player's pose 0-9, raise 10-11, lower
// 12-13), each a list of (duration, picture | hitbox << 9) ending at 0
// (loop) or 0xFFFF (hold); its hitboxes sit just before the table.
std::vector<WeaponRecord> shield_records(const Memory& blk, int count_anims) {
  const uint32_t base = blk.base, size = uint32_t(blk.bytes->size());
  auto in = [&](uint32_t p) { return p >= base && p < base + size; };
  auto word = [&](int64_t o) -> uint32_t { return o >= 0 && o + 4 <= int64_t(size) ? blk.u32(base + uint32_t(o)) : 0; };
  auto anim_at = [&](uint32_t p) -> std::optional<std::pair<bool, std::vector<std::array<int, 3>>>> {
    std::vector<std::array<int, 3>> steps;
    for (uint32_t o = p - base; steps.size() < 40 && o + 4 <= size; o += 4) {
      const int d = blk.u16(base + o), pose = blk.u16(base + o + 2);
      if (d == 0 || d == 0xFFFF) return std::pair{d == 0xFFFF, steps};
      if (d > 255) return std::nullopt;
      steps.push_back({d, pose & 0x1FF, pose >> 9});
    }
    return std::nullopt;
  };
  for (int64_t o = 4; o < int64_t(size) - 4 * count_anims - 4; o += 4) {
    std::vector<uint32_t> ptrs;
    bool good = true;
    for (int k = 0; k < count_anims; ++k) {
      const uint32_t p = word(o + 4 * k);
      if (!in(p) || p % 4) good = false;
      ptrs.push_back(p);
    }
    if (!good || in(word(o - 4)) || in(word(o + 4 * count_anims))) continue;
    std::vector<std::pair<bool, std::vector<std::array<int, 3>>>> anims;
    for (uint32_t p : ptrs) {
      auto a = anim_at(p);
      if (!a || a->second.empty()) { good = false; break; }
      anims.push_back(*a);
    }
    if (!good) continue;
    int count = 0;
    for (const auto& a : anims)
      for (const auto& st : a.second) count = std::max(count, st[2] + 1);
    const int64_t start = o - 4 * count;
    if (start < 0) continue;
    WeaponRecord w;
    w.shield = true;
    w.poses.assign(7, {});
    w.frames.assign(7, {});
    w.anims = anims;
    for (int k = 0; k < count; ++k) {
      const uint32_t a = base + uint32_t(start) + 4 * uint32_t(k);
      w.boxes.push_back({s8(blk, a), s8(blk, a + 1), s8(blk, a + 2), s8(blk, a + 3)});
    }
    if (w.boxes[0] != std::array<int, 4>{0, 0, 0, 0}) continue;
    if (std::any_of(w.boxes.begin(), w.boxes.end(), [](const auto& b) { return b[2] < 0 || b[3] < 0; })) continue;
    return {w};
  }
  return {};
}

std::string join(const std::vector<int>& v) {
  std::string s;
  for (size_t i = 0; i < v.size(); ++i) s += (i ? " " : "") + std::to_string(v[i]);
  return s;
}

}  // namespace

bool import_player(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  Json cfg, rooms_cfg;
  for (auto [file, json] : {std::pair{"player.json", &cfg}, std::pair{"rooms.json", &rooms_cfg}}) {
    std::ifstream f(fs::path(content_dir) / "importer" / file, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (!f || !parse_json(ss.str(), *json, error)) { error = std::string("importer/") + file + ": " + error; return false; }
  }
  std::vector<uint8_t> dra_bytes, arc_bytes, f_game, weapons;
  if (!disc.read_file("DRA.BIN", dra_bytes, error) || !disc.read_file("BIN/ARC_F.BIN", arc_bytes, error) ||
      !disc.read_file("BIN/F_GAME.BIN", f_game, error) || !disc.read_file("BIN/WEAPON0.BIN", weapons, error))
    return false;
  const Memory dra{&dra_bytes, kDraBase}, arc{&arc_bytes, num(cfg["arc_base"])};
  const fs::path out = fs::path(pack_dir) / "player";
  std::error_code ec;
  fs::create_directories(out, ec);

  uint16_t palette[16];
  for (int k = 0; k < 16; ++k) {
    const size_t o = num(cfg["player_palette"]) + size_t(k) * 2;
    palette[k] = uint16_t(f_game[o] | f_game[o + 1] << 8);
  }
  std::vector<std::vector<uint16_t>> game_palettes;
  for (int k = 0; k < cfg["game_palette_count"].as_int(); ++k) {
    std::vector<uint16_t> p;
    for (int c = 0; c < 16; ++c) p.push_back(dra.u16(num(cfg["game_palettes"]) + 32 * uint32_t(k) + 2 * uint32_t(c)));
    game_palettes.push_back(p);
  }

  // Animations, and the hitboxes and frames they use.
  std::vector<std::vector<std::pair<int, int>>> anims;
  for (int i = 0; i < cfg["anim_count"].as_int(); ++i) {
    const uint32_t p = dra.u32(num(cfg["anims"]) + 4 * uint32_t(i));
    anims.push_back(dra.has(p, 4) ? read_anim(dra, p, num(cfg["shared_runs"])) : std::vector<std::pair<int, int>>{});
  }
  int boxes_used = 0, frames_used = 0;
  for (const auto& a : anims)
    for (const auto& [d, pose] : a)
      if (!closes(d)) {
        boxes_used = std::max(boxes_used, (pose >> 9) & 0x7F);
        frames_used = std::max(frames_used, pose & 0x1FF);
      }
  std::ostringstream text;
  text << "# Alucard's animation data, read from your disc (numbers only).\n"
       << "# anim N duration:pose ... (hex)   hitbox N x y w h   frame N x y w h\n"
       << "# batframe N x y w h   wolfpart N x y w h raised (several per wolf frame)\n";
  char buf[64];
  for (size_t i = 0; i < anims.size(); ++i) {
    if (anims[i].empty()) continue;
    std::snprintf(buf, sizeof buf, "anim %zx", i);
    text << buf;
    for (const auto& [d, pose] : anims[i]) {
      std::snprintf(buf, sizeof buf, " %x:%x", d, pose);
      text << buf;
    }
    text << "\n";
  }
  for (int i = 0; i <= boxes_used; ++i) {
    const uint32_t a = num(cfg["hitboxes"]) + 4 * uint32_t(i);
    text << "hitbox " << i << " " << s8(dra, a) << " " << s8(dra, a + 1) << " " << s8(dra, a + 2) << " " << s8(dra, a + 3)
         << "\n";
  }
  // Frames: the sprite (in the sheet after ARC_F.BIN's 8-word header) and
  // the pivot; the box is the pivot plus the sprite's offset, its size.
  const uint32_t sheet = arc.base + 32;
  std::vector<Picture> pictures;
  for (int i = 0; i <= frames_used; ++i) {
    pictures.push_back({});
    const uint32_t p = dra.u32(num(cfg["frames"]) + 4 * uint32_t(i));
    if (!dra.has(p, 6)) continue;
    const int sprite = dra.u16(p) & 0x7FFF;
    const uint32_t sp = arc.has(sheet + 4 * uint32_t(sprite), 4) ? arc.u32(sheet + 4 * uint32_t(sprite)) : 0;
    if (!arc.has(sp, 4)) continue;
    const int w = arc.u8(sp), h = arc.u8(sp + 1);
    text << "frame " << i << " " << s16(dra, p + 2) + arc.u8(sp + 2) << " " << s16(dra, p + 4) + arc.u8(sp + 3) << " " << w
         << " " << h << "\n";
    const auto px = sprite_pixels(arc, sp, palette);
    if (px && std::any_of(px->begin(), px->end(), [](uint32_t c) { return c != 0; })) pictures.back() = {w, h, *px};
  }
  // The bat: the same, from the second sprite sheet (the address in the
  // second word of ARC_F.BIN's header); only frames flagged 0x8000.
  const uint32_t bat_sheet = arc.u32(arc.base + 4);
  std::vector<Picture> bat;
  for (int i = 0; i < cfg["bat_frame_count"].as_int(); ++i) {
    bat.push_back({});
    const uint32_t p = dra.u32(num(cfg["bat_frames"]) + 4 * uint32_t(i));
    if (!dra.has(p, 6) || !(dra.u16(p) & 0x8000)) continue;
    const int sprite = dra.u16(p) & 0x7FFF;
    const uint32_t sp = arc.has(bat_sheet + 4 * uint32_t(sprite), 4) ? arc.u32(bat_sheet + 4 * uint32_t(sprite)) : 0;
    if (!arc.has(sp, 4)) continue;
    const int w = arc.u8(sp), h = arc.u8(sp + 1);
    text << "batframe " << i << " " << s16(dra, p + 2) + arc.u8(sp + 2) << " " << s16(dra, p + 4) + arc.u8(sp + 3) << " "
         << w << " " << h << "\n";
    const auto px = sprite_pixels(arc, sp, palette);
    if (px && std::any_of(px->begin(), px->end(), [](uint32_t c) { return c != 0; })) bat.back() = {w, h, *px};
  }
  // The wolf: rectangles cut from F_GAME.BIN's video memory, each a picture
  // of its own (same rectangle layout as the animation sets; the texture
  // page offset by the wolf's base; palettes from DRA.BIN's copy).
  Vram vram;
  place_game_graphics(vram, dra, f_game, num(rooms_cfg["dra"]["game_block_x"]));
  std::vector<Picture> wolf;
  const int wolf_pal = int(num(cfg["wolf_palette"])) - 0x100, base_area = int(num(cfg["wolf_texture_base"]));
  for (int i = 0; i < cfg["wolf_frame_count"].as_int(); ++i) {
    const uint32_t ptr = dra.u32(num(cfg["wolf_frames"]) + 4 * uint32_t(i));
    if (!dra.has(ptr, 2)) continue;
    const int count = dra.u16(ptr);
    for (int k = 0; k < count; ++k) {
      const uint32_t q = ptr + 2 + 22 * uint32_t(k);
      const int flags = s16(dra, q);
      int px = s16(dra, q + 2), py = s16(dra, q + 4), w = s16(dra, q + 6), h = s16(dra, q + 8);
      const int clut = s16(dra, q + 10), area = s16(dra, q + 12) + base_area;
      int left = s16(dra, q + 14), top = s16(dra, q + 16), right = s16(dra, q + 18), bottom = s16(dra, q + 20);
      const int page = area >> 2, du = (area & 1) ? 128 : 0, dv = (area & 2) ? 128 : 0;
      if (flags & 4) { --w; --right; if (flags & 2) ++px; }
      if (flags & 8) { --h; --bottom; if (flags & 1) ++py; }
      if (flags & 0x10) { --w; ++left; if (!(flags & 2)) ++px; }
      if (flags & 0x20) { --h; ++top; if (!(flags & 1)) ++py; }
      if (w <= 0 || h <= 0) continue;
      const int pal_index = wolf_pal + clut;
      if (pal_index < 0 || pal_index >= int(game_palettes.size())) continue;
      const auto& pal = game_palettes[size_t(pal_index)];
      Picture pic{w, h, {}};
      for (int yy = 0; yy < h; ++yy)
        for (int xx = 0; xx < w; ++xx) {
          const int u = (flags & 2) ? right - 1 - xx : left + xx, v = (flags & 1) ? bottom - 1 - yy : top + yy;
          pic.px.push_back(solid_argb(pal[size_t(vram.texel4(page, (u + du) & 0xFF, (v + dv) & 0xFF))]));
        }
      text << "wolfpart " << i << " " << px << " " << py << " " << w << " " << h << " " << ((flags & 0x100) ? 1 : 0) << "\n";
      wolf.push_back(std::move(pic));
    }
  }
  {
    std::ofstream f(out / "alucard.anim", std::ios::binary | std::ios::trunc);
    if (!(f << text.str())) { error = "cannot write alucard.anim"; return false; }
  }
  {
    std::vector<uint8_t> b{'R', 'Q', 'S', 'P'};
    write_pictures(b, pictures);
    if (std::any_of(bat.begin(), bat.end(), [](const Picture&) { return true; })) {
      b.insert(b.end(), {'B', 'A', 'T', ' '});
      write_pictures(b, bat);
    }
    if (!wolf.empty()) {
      b.insert(b.end(), {'W', 'O', 'L', 'F'});
      write_pictures(b, wolf);
    }
    std::ofstream f(out / "alucard.sprites", std::ios::binary | std::ios::trunc);
    if (!f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()))) {
      error = "cannot write alucard.sprites";
      return false;
    }
  }

  // Hand equipment: 0x34 bytes an item, from the names' and descriptions'
  // addresses on; the table ends where they stop being addresses in DRA.BIN.
  // Past the named items come the special moves' records (config
  // "move_records": the first and last), which have no names: "(move N)".
  struct Item { int id, attack, defense, element, category, weapon, palette, kind, anim, record, lock, invincible, mp, stun;
                std::string name; int extra[10]; };
  std::vector<Item> items;
  const uint32_t table = num(cfg["equipment"]), size = num(cfg["equipment_size"]);
  const int first_move = cfg["move_records"].a[0].as_int(), last_move = cfg["move_records"].a[1].as_int();
  bool named = true;
  for (int i = 0; i <= last_move; ++i) {
    const uint32_t e = table + uint32_t(i) * size;
    if (!dra.has(e, size)) break;
    const uint32_t name_at = dra.u32(e), desc_at = dra.u32(e + 4);
    if (i < first_move && !named) continue;
    if (!dra.has(name_at) || !dra.has(desc_at)) { named = false; continue; }
    Item it{i, s16(dra, e + 8), s16(dra, e + 10), dra.u16(e + 12), dra.u8(e + 14), dra.u8(e + 15), dra.u8(e + 16),
            dra.u8(e + 17), dra.u8(e + 18), dra.u8(e + 20) & 0x7F, dra.u8(e + 21), dra.u8(e + 26), dra.u16(e + 36),
            dra.u16(e + 38), item_name(dra, name_at),
            {dra.u8(e + 19), dra.u8(e + 20), dra.u8(e + 22), dra.u8(e + 23), dra.u8(e + 24), dra.u8(e + 25),
             dra.u16(e + 40), dra.u16(e + 42), int(dra.u32(e + 28)), int(dra.u32(e + 32))}};
    if (i >= first_move) it.name = "(move " + std::to_string(i) + ")";
    else if (it.name.empty()) { named = false; continue; }
    if (it.weapon == 0xFF) it.weapon = -1;
    // The two-handed swords' moves use the second half of their file's records.
    if (const std::string key = std::to_string(i); cfg.has("second_records") && cfg["second_records"].has(key))
      it.record += cfg["second_records"][key].as_int();
    items.push_back(it);
  }
  const uint32_t block_size = num(cfg["weapon_block"]);
  std::set<int> files_used, shields;
  for (const Item& it : items)
    if (it.weapon >= 0) {
      files_used.insert(it.weapon);
      if (it.kind == 128) shields.insert(it.weapon);
    }
  std::map<int, std::vector<WeaponRecord>> files;
  std::vector<std::vector<uint8_t>> blocks;
  blocks.reserve(files_used.size());
  for (int n : files_used) {
    if ((size_t(n) + 1) * block_size > weapons.size()) { files[n] = {}; continue; }
    blocks.emplace_back(weapons.begin() + long(size_t(n) * block_size), weapons.begin() + long((size_t(n) + 1) * block_size));
    const Memory blk{&blocks.back(), num(cfg["weapon_base"])};
    files[n] = shields.count(n) ? shield_records(blk, cfg["shield_anims"].as_int()) : weapon_records(blk);
  }
  std::ostringstream w;
  w << "# Hand equipment and weapon attack data, read from your disc (numbers only).\n"
    << "# equip ID ATTACK DEFENSE ELEMENT CATEGORY WEAPON KIND ANIM LOCK INVINCIBLE STUN MP NAME\n"
    << "#   (WEAPON: weapon file * 16 + the item's record in it; -1 none)\n"
    << "# weapon N FIRST_ANIM SOUND SOUND_POSE (hex)   wposes N VARIANT HITBOX...   wbox N X Y W H\n"
    << "# wframes N VARIANT FRAME... (the weapon's picture per pose)   wpal N PALETTE (added to the\n"
    << "#   weapon's palettes)   epal ID CLUT (which set of weapon palettes an item loads)\n"
    << "# euse ID EFFECT PARAM LIMIT BACK_FORWARD QUARTER_CIRCLE USED_UP HITBOX_STATE HIT_EFFECT PAIR_SUB PAIR_MAIN\n"
    << "#   (how it is used: what it throws, how many at once, its special moves' records, the pairs it belongs to)\n"
    << "# wanim N INDEX HOLD (DURATION FRAME HITBOX)... (shields' own animations; HOLD 1 stops on\n"
    << "#   the last step, 0 loops)\n";
  for (const Item& it : items) {
    int wid = -1;
    if (it.weapon >= 0) {
      const auto& recs = files[it.weapon];
      wid = it.weapon * WeaponData::PER_FILE + (!recs.empty() && size_t(it.record) < recs.size() ? it.record : 0);
    }
    w << "equip " << it.id << " " << it.attack << " " << it.defense << " " << it.element << " " << it.category << " " << wid
      << " " << it.kind << " " << it.anim << " " << it.lock << " " << it.invincible << " " << it.stun << " " << it.mp << " "
      << it.name << "\n";
    if (wid >= 0) w << "epal " << it.id << " " << it.palette << "\n";
    w << "euse " << it.id;
    for (int x : it.extra) w << " " << x;
    w << "\n";
  }
  for (const auto& [n, recs] : files)
    for (size_t r = 0; r < recs.size(); ++r) {
      const WeaponRecord& x = recs[r];
      const int wid = n * WeaponData::PER_FILE + int(r);
      std::snprintf(buf, sizeof buf, "weapon %d %x %x %d\n", wid, x.first, x.sound, x.sound_pose);
      w << buf;
      for (size_t v = 0; v < x.poses.size(); ++v)
        if (!(x.poses[v].empty() && x.shield)) w << "wposes " << wid << " " << v << " " << join(x.poses[v]) << "\n";
      for (size_t v = 0; v < x.frames.size(); ++v)
        if (!(x.frames[v].empty() && x.shield)) w << "wframes " << wid << " " << v << " " << join(x.frames[v]) << "\n";
      w << "wpal " << wid << " " << x.palette << "\n";
      for (size_t i = 0; i < x.anims.size(); ++i) {
        w << "wanim " << wid << " " << i << " " << (x.anims[i].first ? 1 : 0) << " ";
        for (size_t s = 0; s < x.anims[i].second.size(); ++s) {
          const auto& st = x.anims[i].second[s];
          w << (s ? " " : "") << st[0] << " " << st[1] << " " << st[2];
        }
        w << "\n";
      }
      for (const auto& b : x.boxes) w << "wbox " << wid << " " << b[0] << " " << b[1] << " " << b[2] << " " << b[3] << "\n";
    }
  std::ofstream f(out / "weapons.txt", std::ios::binary | std::ios::trunc);
  if (!(f << w.str())) { error = "cannot write weapons.txt"; return false; }
  return true;
}

}  // namespace rq
