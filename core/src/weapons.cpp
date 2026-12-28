#include "requiem/weapons.h"

namespace rq {
namespace {

// Splits one line into words (spaces and tabs).
std::vector<std::string_view> words(std::string_view line) {
  std::vector<std::string_view> w;
  size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    const size_t s = i;
    while (i < line.size() && line[i] != ' ' && line[i] != '\t') ++i;
    if (i > s) w.push_back(line.substr(s, i - s));
  }
  return w;
}

bool number(std::string_view s, int base, int& out) {
  bool neg = false;
  if (!s.empty() && s[0] == '-') { neg = true; s.remove_prefix(1); }
  if (s.empty()) return false;
  long v = 0;
  for (char c : s) {
    const int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 99;
    if (d >= base) return false;
    v = v * base + d;
    if (v > 0xFFFFFF) return false;
  }
  out = int(neg ? -v : v);
  return true;
}

}  // namespace

bool parse_weapon_text(std::string_view text, WeaponData& out, std::string& error) {
  WeaponData data;
  int line_no = 0;
  while (!text.empty()) {
    const size_t nl = text.find('\n');
    std::string_view line = text.substr(0, nl);
    text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
    ++line_no;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    const auto w = words(line);
    if (w.empty() || w[0][0] == '#') continue;
    auto bad = [&](const char* what) {
      error = "line " + std::to_string(line_no) + ": " + what;
      return false;
    };
    auto weapon_at = [&](int n) -> WeaponData::Weapon* {
      if (n < 0 || n > 0x7FF) return nullptr;  // weapon file * 8 + record
      if (int(data.weapons.size()) <= n) data.weapons.resize(size_t(n) + 1);
      return &data.weapons[size_t(n)];
    };
    if (w[0] == "equip") {
      int v[12];
      if (w.size() < 14) return bad("expected 'equip' with 12 numbers and a name");
      for (int k = 0; k < 12; ++k)
        if (!number(w[size_t(k) + 1], 10, v[k])) return bad("bad number in 'equip'");
      if (v[0] < 0 || v[0] > 1023) return bad("item id out of range");
      if (int(data.equips.size()) <= v[0]) data.equips.resize(size_t(v[0]) + 1);
      WeaponData::Equip& e = data.equips[size_t(v[0])];
      e.attack = v[1]; e.defense = v[2]; e.element = v[3]; e.category = v[4]; e.weapon = v[5];
      e.kind = v[6]; e.player_anim = v[7]; e.lock = v[8]; e.invincibility = v[9]; e.stun = v[10]; e.mp = v[11];
      const size_t start = size_t(w[13].data() - line.data());
      e.name = std::string(line.substr(start));
      continue;
    }
    if (w[0] == "weapon") {
      int n, first, sound, pose;
      if (w.size() != 5 || !number(w[1], 10, n) || !number(w[2], 16, first) || !number(w[3], 16, sound) ||
          !number(w[4], 10, pose))
        return bad("expected 'weapon N FIRST_ANIM SOUND SOUND_POSE'");
      WeaponData::Weapon* wp = weapon_at(n);
      if (!wp) return bad("weapon number out of range");
      wp->present = true;
      wp->first_anim = first;
      wp->sound = sound;
      wp->sound_pose = pose;
      continue;
    }
    if (w[0] == "wposes") {
      int n, variant;
      if (w.size() < 3 || !number(w[1], 10, n) || !number(w[2], 10, variant) || variant < 0 || variant > 6)
        return bad("expected 'wposes N VARIANT HITBOX...'");
      WeaponData::Weapon* wp = weapon_at(n);
      if (!wp) return bad("weapon number out of range");
      wp->poses[variant].clear();
      for (size_t k = 3; k < w.size(); ++k) {
        int b;
        if (!number(w[k], 10, b) || b < 0 || b > 255) return bad("bad hitbox index");
        wp->poses[variant].push_back(uint8_t(b));
      }
      continue;
    }
    if (w[0] == "wframes") {
      int n, variant;
      if (w.size() < 3 || !number(w[1], 10, n) || !number(w[2], 10, variant) || variant < 0 || variant > 6)
        return bad("expected 'wframes N VARIANT FRAME...'");
      WeaponData::Weapon* wp = weapon_at(n);
      if (!wp) return bad("weapon number out of range");
      wp->frames[variant].clear();
      for (size_t k = 3; k < w.size(); ++k) {
        int f;
        if (!number(w[k], 10, f) || f < 0 || f > 511) return bad("bad frame");
        wp->frames[variant].push_back(uint16_t(f));
      }
      continue;
    }
    if (w[0] == "wpal") {
      int n, pal;
      if (w.size() != 3 || !number(w[1], 10, n) || !number(w[2], 10, pal)) return bad("expected 'wpal N PALETTE'");
      WeaponData::Weapon* wp = weapon_at(n);
      if (!wp) return bad("weapon number out of range");
      wp->palette = pal;
      continue;
    }
    if (w[0] == "epal") {
      int id, clut;
      if (w.size() != 3 || !number(w[1], 10, id) || !number(w[2], 10, clut) || id < 0 || id > 1023)
        return bad("expected 'epal ID CLUT'");
      if (int(data.equips.size()) <= id) data.equips.resize(size_t(id) + 1);
      data.equips[size_t(id)].clut = clut;
      continue;
    }
    if (w[0] == "euse") {
      int v[11];
      if (w.size() != 12) return bad("expected 'euse' with 11 numbers");
      for (int k = 0; k < 11; ++k)
        if (!number(w[size_t(k) + 1], 10, v[k])) return bad("bad number in 'euse'");
      if (v[0] < 0 || v[0] > 1023) return bad("item id out of range");
      if (int(data.equips.size()) <= v[0]) data.equips.resize(size_t(v[0]) + 1);
      WeaponData::Equip& e = data.equips[size_t(v[0])];
      e.effect = v[1]; e.param = v[2]; e.limit = v[3]; e.back_forward = v[4]; e.quarter_circle = v[5];
      e.used_up = v[6] != 0; e.hitbox_state = v[7]; e.hit_effect = v[8];
      e.pair_sub = uint32_t(v[9]); e.pair_main = uint32_t(v[10]);
      continue;
    }
    if (w[0] == "wanim") {
      int n, index, hold;
      if (w.size() < 7 || (w.size() - 4) % 3 != 0 || !number(w[1], 10, n) || !number(w[2], 10, index) ||
          !number(w[3], 10, hold) || index < 0 || index > 63)
        return bad("expected 'wanim N INDEX HOLD (DURATION FRAME HITBOX)...'");
      WeaponData::Weapon* wp = weapon_at(n);
      if (!wp) return bad("weapon number out of range");
      if (int(wp->anims.size()) <= index) wp->anims.resize(size_t(index) + 1);
      WeaponData::Weapon::Anim& a = wp->anims[size_t(index)];
      a.hold = hold != 0;
      a.steps.clear();
      for (size_t k = 4; k + 2 < w.size(); k += 3) {
        WeaponData::Weapon::Step st;
        if (!number(w[k], 10, st.duration) || !number(w[k + 1], 10, st.frame) || !number(w[k + 2], 10, st.box) ||
            st.duration <= 0 || st.duration > 255 || st.frame < 0 || st.frame > 511 || st.box < 0 || st.box > 127)
          return bad("bad step in 'wanim'");
        a.steps.push_back(st);
      }
      continue;
    }
    if (w[0] == "wbox") {
      int n, v[4];
      if (w.size() != 6 || !number(w[1], 10, n)) return bad("expected 'wbox N X Y W H'");
      for (int k = 0; k < 4; ++k)
        if (!number(w[size_t(k) + 2], 10, v[k])) return bad("expected 'wbox N X Y W H'");
      WeaponData::Weapon* wp = weapon_at(n);
      if (!wp) return bad("weapon number out of range");
      wp->boxes.push_back({v[0], v[1], v[2], v[3]});
      continue;
    }
    return bad("unknown line");
  }
  // Every pose must name a box the weapon has.
  for (size_t n = 0; n < data.weapons.size(); ++n)
    for (const auto& list : data.weapons[n].poses)
      for (uint8_t b : list)
        if (b >= data.weapons[n].boxes.size()) {
          error = "weapon " + std::to_string(n) + " names hitbox " + std::to_string(b) + ", which it lacks";
          return false;
        }
  for (size_t n = 0; n < data.weapons.size(); ++n)
    for (const auto& a : data.weapons[n].anims)
      for (const auto& st : a.steps)
        if (size_t(st.box) >= data.weapons[n].boxes.size()) {
          error = "weapon " + std::to_string(n) + "'s animation names hitbox " + std::to_string(st.box) + ", which it lacks";
          return false;
        }
  out = std::move(data);
  return true;
}

}  // namespace rq
