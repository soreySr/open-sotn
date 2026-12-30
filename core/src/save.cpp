// Save files; see save.h.
#include "requiem/save.h"
#include "requiem/subweapons.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace rq {

namespace fs = std::filesystem;

namespace {

template <class Seq>
std::string join(const Seq& v) {
  std::string s;
  for (const auto& x : v) s += (s.empty() ? "" : " ") + std::to_string(int(x));
  return s;
}

template <class Seq>
bool split(const std::string& text, Seq& out) {
  std::istringstream in(text);
  for (auto& x : out) {
    long v;
    if (!(in >> v)) return false;
    x = static_cast<std::remove_reference_t<decltype(x)>>(v);
  }
  return true;
}

uint32_t relic_bits(const Relics& r) {
  uint32_t on = 0;
  for (int n = 0; n < 32; ++n)
    if (const bool* b = r.by_number(n); b && *b) on |= 1u << n;
  return on;
}

}  // namespace

std::string save_to_text(const SaveData& s) {
  std::ostringstream o;
  const Status& st = s.status;
  o << "requiem_save " << s.version << "\n";
  o << "name " << s.name << "\n";
  o << "icon " << s.icon << "\n";
  if (s.mark) o << "mark " << s.mark << "\n";
  o << "level " << st.level << "\nexp " << st.exp << "\n";
  o << "hp " << st.hp << " " << st.hp_max << "\nmp " << st.mp << " " << st.mp_max << "\n";
  o << "hearts " << st.hearts << " " << st.hearts_max << "\ngold " << st.gold << "\n";
  o << "stats " << join(st.stats_base) << "\n";
  o << "equipment " << join(st.equipment) << "\n";
  o << "hand_count " << join(st.hand_count) << "\nhand_order " << join(st.hand_order) << "\n";
  o << "body_count " << join(st.body_count) << "\nbody_order " << join(st.body_order) << "\n";
  o << "subweapon " << st.subweapon << "\nkills " << st.kills << "\nrooms " << st.rooms << "\n";
  if (st.second_subweapon) o << "second_subweapon " << st.second_subweapon << "\n";
  o << "frames " << st.frames << "\n";
  o << "spells " << st.spells;
  for (int id : st.spell_order) o << " " << id;  // in the order they were learnt
  o << "\n";
  if (st.blood_drunk) o << "blood_drunk " << st.blood_drunk << "\n";
  if (s.relics.any_card()) {  // each familiar's experience and times called
    o << "familiars";
    for (const auto& f : st.familiars) o << " " << f.exp << " " << f.calls;
    o << "\n";
  }
  o << "enemies_struck " << join(st.enemies_struck) << "\nrare_drops_seen " << join(st.rare_drops_seen) << "\n";
  o << "bosses_met " << st.bosses_met << "\ntactics_bought " << st.tactics_bought << "\n";
  o << "time_attack " << join(st.time_attack) << "\n";
  o << "relics_found " << s.relics.found << "\nrelics_on " << relic_bits(s.relics) << "\n";
  const CastleFlags& c = s.castle;
  o << "castle " << c.cavern << " " << c.heart << " " << c.weights << " " << c.jewel_steps << " " << c.jewel_open
    << " " << c.stairway << " " << c.lab_name << " " << c.lab_wall << " " << c.lab_floor << " " << c.lab_cannon << " " << c.lab_twins << " " << c.met_maria << " " << c.np3_twins << " " << c.no4_open << " " << c.cen_open << " " << c.no0_name << " " << c.no1_name << " " << c.no1_lift << " " << c.no1_wall << " " << c.no1_birds << " " << c.no1_weather << " " << c.lib_shelf << " " << c.lib_demon << " " << c.met_librarian << " " << int(c.librarian_drops) << " " << c.bought_map << " " << c.nz1_lower_wall << " " << c.nz1_upper_wall << " " << int(c.nz1_statue_walls) << " " << c.nz1_karasuman << " " << c.nz1_name << " " << c.no4_name << " " << c.met_ferryman_1 << " " << c.met_ferryman_2 << " " << c.ferry_gate << " " << c.no4_water << " " << c.no4_floor << " " << c.no4_wall << " " << c.no4_bridge << " " << c.scylla << " " << c.scylla_wyrm << "\n";
  o << "center " << c.met_maria_cen << "\n";
  if (c.dream_name || c.succubus_talk) o << "dream " << c.dream_name << " " << c.succubus_talk << "\n";
  if (c.upper) o << "upper " << c.upper << "\n";
  if (c.warps) o << "warps " << int(c.warps) << "\n";
  o << "map_squares " << s.map.squares << "\nmap ";
  static const char* hex = "0123456789abcdef";
  for (uint8_t b : s.map.bits) o << hex[b >> 4] << hex[b & 15];
  o << "\n";
  for (const auto& [stage, seen] : s.map.pages) {  // stages with a map page of their own
    if (seen.empty()) continue;
    o << "map_page " << stage;
    for (const auto& [x, y] : seen) o << " " << x << " " << y;
    o << "\n";
  }
  if (!s.taken.empty()) {
    o << "taken";
    for (const std::string& t : s.taken) o << " " << t;
    o << "\n";
  }
  o << "robbed " << s.robbed << "\ncastle_turned_on " << s.castle_turned_on << "\nopening_done " << s.opening_done
    << "\n";
  if (s.cloak_lining) o << "cloak_lining 1\n";
  if (s.cloak_colours != std::array<int, 6>{}) o << "cloak_colours " << join(s.cloak_colours) << "\n";
  if (!s.buttons.usual()) o << "buttons " << join(s.buttons.button) << "\n";
  if (s.window_color != SaveData{}.window_color) o << "window_color " << join(s.window_color) << "\n";
  if (s.mono) o << "mono 1\n";
  if (s.debug_info) o << "debug_info 1\n";
  if (s.equip_order != SaveData{}.equip_order) o << "equip_order " << join(s.equip_order) << "\n";
  if (!s.room.empty()) o << "room " << s.room << " " << s.x << " " << s.y << " " << s.facing_left << "\n";
  return o.str();
}

bool save_from_text(const std::string& text, SaveData& out, std::string& error) {
  SaveData s;
  std::istringstream in(text);
  std::string line;
  bool header = false, center_met = false;
  int dream_name = 0, dream_talk = 0;
  uint64_t upper = 0;
  int warps = 0;
  int line_no = 0;
  while (std::getline(in, line)) {
    ++line_no;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    const size_t sp = line.find(' ');
    const std::string key = line.substr(0, sp), val = sp == std::string::npos ? "" : line.substr(sp + 1);
    std::istringstream v(val);
    Status& st = s.status;
    bool ok = true;
    if (key == "requiem_save") { header = true; ok = bool(v >> s.version); }
    else if (key == "name") s.name = val.substr(0, kNameLength);
    else if (key == "icon") ok = bool(v >> s.icon) && s.icon >= 0 && s.icon < 16;
    else if (key == "mark") { ok = bool(v >> s.mark); s.mark &= SaveData::kCleared | SaveData::kReplay; }
    else if (key == "level") ok = bool(v >> st.level);
    else if (key == "exp") ok = bool(v >> st.exp);
    else if (key == "hp") ok = bool(v >> st.hp >> st.hp_max);
    else if (key == "mp") ok = bool(v >> st.mp >> st.mp_max);
    else if (key == "hearts") ok = bool(v >> st.hearts >> st.hearts_max);
    else if (key == "gold") ok = bool(v >> st.gold);
    else if (key == "spells") {
      uint32_t known = 0;
      ok = bool(v >> known);
      st.spells = 0;
      st.spell_order.clear();
      for (int id; v >> id;)
        if (id >= 0 && id < 8 && (known >> id & 1)) st.learn_spell(id);
      for (int id = 0; id < 8; ++id)
        if (known >> id & 1) st.learn_spell(id);  // older saves kept no order
    }
    else if (key == "familiars") {
      for (auto& f : st.familiars) {
        int points = 0;
        ok = ok && bool(v >> points >> f.calls);
        f.set_exp(points);
      }
    }
    else if (key == "cloak_lining") ok = bool(v >> s.cloak_lining);
    else if (key == "cloak_colours") {
      ok = split(val, s.cloak_colours);
      for (int& c : s.cloak_colours) c = std::clamp(c, 0, 31);
    }
    else if (key == "buttons") {
      // (a set-up that leaves something without a button is not taken)
      if (!split(val, s.buttons.button) || !s.buttons.complete()) s.buttons = {};
    }
    else if (key == "window_color") {
      if (!split(val, s.window_color)) s.window_color = SaveData{}.window_color;
      for (int& c : s.window_color) c = std::clamp(c, 0, 15);
    }
    else if (key == "mono") s.mono = val == "1";
    else if (key == "debug_info") s.debug_info = val == "1";
    else if (key == "equip_order") {  // (each kind of item once, or as the game starts)
      const auto usual = SaveData{}.equip_order;
      if (!split(val, s.equip_order) || !std::is_permutation(usual.begin(), usual.end(), s.equip_order.begin())) s.equip_order = usual;
    }
    else if (key == "blood_drunk") ok = bool(v >> st.blood_drunk);
    else if (key == "enemies_struck") ok = split(val, st.enemies_struck);
    else if (key == "rare_drops_seen") ok = split(val, st.rare_drops_seen);
    else if (key == "bosses_met") ok = bool(v >> st.bosses_met);
    else if (key == "tactics_bought") ok = bool(v >> st.tactics_bought);
    else if (key == "stats") ok = split(val, st.stats_base);
    else if (key == "equipment") ok = split(val, st.equipment);
    else if (key == "hand_count") ok = split(val, st.hand_count);
    else if (key == "hand_order") ok = split(val, st.hand_order);
    else if (key == "body_count") ok = split(val, st.body_count);
    else if (key == "body_order") ok = split(val, st.body_order);
    else if (key == "subweapon") ok = bool(v >> st.subweapon);
    else if (key == "second_subweapon") {
      if (!(v >> st.second_subweapon) || st.second_subweapon < 0 || st.second_subweapon > subweapon::AGUNEA) st.second_subweapon = 0;
    }
    else if (key == "kills") ok = bool(v >> st.kills);
    else if (key == "rooms") ok = bool(v >> st.rooms);
    else if (key == "frames") ok = bool(v >> st.frames);
    else if (key == "time_attack") ok = split(val, st.time_attack);
    else if (key == "relics_found") ok = bool(v >> s.relics.found);
    else if (key == "relics_on") {
      uint32_t on = 0;
      ok = bool(v >> on);
      for (int n = 0; ok && n < 32; ++n)
        if (bool* b = s.relics.by_number(n)) *b = (on >> n) & 1;
    } else if (key == "castle") {
      int a, b, c, d, e, f, g = 0, w = 0, fl = 0, cn = 0, tw = 0, mm = 0, nt = 0, n4 = 0, cn0 = 0, nn = 0, n1 = 0, nl = 0, nw = 0, nb = 0, nwx = 0, ls = 0, ld = 0, ml = 0, lp = 0;
      ok = bool(v >> a >> b >> c >> d >> e >> f);
      // Older saves stop after the stairway or the laboratory's name.
      if (ok && !(v >> g)) g = 0;
      if (ok && !(v >> w >> fl)) w = fl = 0;
      if (ok && !(v >> cn)) cn = 0;
      if (ok && !(v >> tw)) tw = 0;
      if (ok && !(v >> mm)) mm = 0;
      if (ok && !(v >> nt)) nt = 0;
      if (ok && !(v >> n4)) n4 = 0;
      if (ok && !(v >> cn0)) cn0 = 0;
      if (ok && !(v >> nn)) nn = 0;
      if (ok && !(v >> n1)) n1 = 0;
      if (ok && !(v >> nl)) nl = 0;
      if (ok && !(v >> nw)) nw = 0;
      if (ok && !(v >> nb)) nb = 0;
      if (ok && !(v >> nwx)) nwx = 0;
      if (ok && !(v >> ls)) ls = 0;
      if (ok && !(v >> ld)) ld = 0;
      if (ok && !(v >> ml >> lp)) ml = lp = 0;
      int bm = 0, lw = 0, uw = 0, sw = 0, ka = 0, zn = 0, uc = 0;
      if (ok && !(v >> bm)) bm = 0;
      if (ok && !(v >> lw >> uw >> sw)) lw = uw = sw = 0;
      if (ok && !(v >> ka)) ka = 0;
      if (ok && !(v >> zn)) zn = 0;
      if (ok && !(v >> uc)) uc = 0;
      int f1 = 0, f2 = 0, fg = 0;
      if (ok && !(v >> f1 >> f2 >> fg)) f1 = f2 = fg = 0;
      int wt = 0, cf = 0, cw = 0, wb = 0;
      if (ok && !(v >> wt >> cf >> cw >> wb)) wt = cf = cw = wb = 0;
      int sc = 0, sy = 0;
      if (ok && !(v >> sc >> sy)) sc = sy = 0;
      if (ok) {
        s.castle = CastleFlags{a != 0, b != 0, c != 0, d, e != 0, f != 0, false, g != 0, w != 0, fl != 0, cn != 0};
        s.castle.lab_twins = tw != 0;
        s.castle.met_maria = mm != 0;
        s.castle.np3_twins = nt != 0;
        s.castle.no4_open = n4 != 0;
        s.castle.cen_open = cn0 != 0;
        s.castle.no0_name = nn != 0;
        s.castle.no1_name = n1 != 0;
        s.castle.no1_lift = nl != 0;
        s.castle.no1_wall = nw != 0;
        s.castle.no1_birds = std::clamp(nb, 0, 8);
        s.castle.no1_weather = nwx & 0x83;
        s.castle.lib_shelf = ls != 0;
        s.castle.lib_demon = ld != 0;
        s.castle.met_librarian = ml != 0;
        s.castle.librarian_drops = uint8_t(lp & 0xF);
        s.castle.bought_map = bm != 0;
        s.castle.nz1_lower_wall = lw != 0;
        s.castle.nz1_upper_wall = uw != 0;
        s.castle.nz1_statue_walls = uint8_t(sw & 0xF);
        s.castle.nz1_karasuman = ka != 0;
        s.castle.nz1_name = zn != 0;
        s.castle.no4_name = uc != 0;
        s.castle.met_ferryman_1 = f1 != 0;
        s.castle.met_ferryman_2 = f2 != 0;
        s.castle.ferry_gate = fg != 0;
        s.castle.no4_water = std::clamp(wt, 0, 3);
        s.castle.no4_floor = cf != 0;
        s.castle.no4_wall = cw != 0;
        s.castle.no4_bridge = std::clamp(wb, 0, 3);
        s.castle.scylla = sc != 0;
        s.castle.scylla_wyrm = sy != 0;
      }
    } else if (key == "center") {
      int mc = 0;
      ok = bool(v >> mc);
      center_met = mc != 0;
    } else if (key == "dream") {
      ok = bool(v >> dream_name >> dream_talk);
    } else if (key == "upper") {
      ok = bool(v >> upper);
    } else if (key == "warps") {
      ok = bool(v >> warps);
    } else if (key == "map_squares") ok = bool(v >> s.map.squares);
    else if (key == "map") {
      ok = val.size() == s.map.bits.size() * 2;
      for (size_t i = 0; ok && i < s.map.bits.size(); ++i) {
        unsigned b = 0;
        ok = std::sscanf(val.c_str() + i * 2, "%2x", &b) == 1;
        s.map.bits[i] = uint8_t(b);
      }
    } else if (key == "map_page") {
      std::string stage;
      ok = bool(v >> stage);
      for (int x = 0, y = 0; ok && v >> x;) {
        ok = bool(v >> y);
        if (ok) s.map.pages[stage].insert({x, y});
      }
    } else if (key == "taken") {
      for (std::string t; v >> t;) s.taken.insert(t);
    } else if (key == "robbed") ok = bool(v >> s.robbed);
    else if (key == "castle_turned_on") ok = bool(v >> s.castle_turned_on);
    else if (key == "opening_done") ok = bool(v >> s.opening_done);
    else if (key == "room") ok = bool(v >> s.room >> s.x >> s.y >> s.facing_left);
    // Unknown keys are left for later versions.
    if (!ok) { error = "line " + std::to_string(line_no) + ": bad '" + key + "'"; return false; }
  }
  s.castle.met_maria_cen = center_met;  // lines of their own, whichever order the lines come in
  s.castle.dream_name = dream_name != 0;
  s.castle.succubus_talk = dream_talk != 0;
  s.castle.upper = upper;
  s.castle.warps = uint8_t(warps & 0x1F);
  s.castle.inverted_open = s.castle.has(UpperFlag::InvertedOpen);
  s.map.recount();  // (the figure always goes by the squares themselves)
  if (!header) { error = "not a Requiem save"; return false; }
  out = std::move(s);
  return true;
}

std::string SaveStore::path(int slot) const {
  char name[32];
  std::snprintf(name, sizeof name, "slot_%02d.sav", slot);
  return (fs::path(dir_) / name).string();
}

void SaveStore::scan() {
  for (auto& s : slots_) s.reset();
  unreadable_.fill(false);
  if (dir_.empty()) return;
  for (int i = 0; i < kSaveSlots; ++i) {
    std::ifstream f(path(i));
    if (!f) continue;
    std::stringstream text;
    text << f.rdbuf();
    SaveData s;
    std::string err;
    if (save_from_text(text.str(), s, err)) slots_[size_t(i)] = std::move(s);
    else unreadable_[size_t(i)] = true;
  }
}

bool SaveStore::any() const {
  for (const auto& s : slots_)
    if (s) return true;
  return false;
}

bool SaveStore::any_marked() const {
  return std::any_of(slots_.begin(), slots_.end(), [](const auto& s) { return s && s->mark; });
}

bool SaveStore::mark_cleared(int slot, std::string& error) {
  const SaveData* kept = get(slot);
  if (!kept) { error = "no save file"; return false; }
  SaveData s = *kept;
  s.mark |= SaveData::kCleared;
  return write(slot, s, error);
}

bool SaveStore::write(int slot, const SaveData& s, std::string& error) {
  if (slot < 0 || slot >= kSaveSlots) { error = "no such slot"; return false; }
  slots_[size_t(slot)] = s;
  if (dir_.empty()) return true;  // kept in memory only
  std::error_code ec;
  fs::create_directories(dir_, ec);
  const std::string p = path(slot), tmp = p + ".tmp";
  {
    std::ofstream f(tmp, std::ios::trunc);
    if (!f) { error = "cannot write " + tmp; return false; }
    f << save_to_text(s);
    if (!f) { error = "cannot write " + tmp; return false; }
  }
  fs::rename(tmp, p, ec);  // replaces the old file in one step
  if (ec) { error = "cannot replace " + p + ": " + ec.message(); return false; }
  return true;
}

FrontSettings SaveStore::load_settings() const {
  FrontSettings s;
  if (dir_.empty()) return s;
  std::ifstream f((fs::path(dir_) / "settings.txt").string());
  std::string key, value;
  while (f >> key >> value) {
    if (key == "music") s.music = std::clamp(std::atoi(value.c_str()), 0, 10);
    else if (key == "sound") s.sound = std::clamp(std::atoi(value.c_str()), 0, 10);
    else if (key == "aspect") s.shape = value == "4:3" ? FrontSettings::Classic : value == "16:9" ? FrontSettings::Wide : FrontSettings::Fit;
  }
  return s;
}

bool SaveStore::save_settings(const FrontSettings& s) const {
  if (dir_.empty()) return false;
  std::error_code ec;
  fs::create_directories(dir_, ec);
  std::ofstream f((fs::path(dir_) / "settings.txt").string(), std::ios::trunc);
  f << "music " << s.music << "\nsound " << s.sound << "\naspect "
    << (s.shape == FrontSettings::Classic ? "4:3" : s.shape == FrontSettings::Wide ? "16:9" : "fit") << "\n";
  return bool(f);
}

}  // namespace rq
