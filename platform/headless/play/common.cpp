// See check.h.
#include <algorithm>
#include <cstdlib>

#include "check.h"
#include "planner.h"
#include "requiem/collision.h"
#include "requiem/save.h"

namespace rq::play {

std::string to_line(const Finding& f) {
  std::string t = f.text;
  std::replace(t.begin(), t.end(), '\t', ' ');
  std::replace(t.begin(), t.end(), '\n', ' ');
  return std::string(1, char(f.kind)) + "\t" + f.what + "\t" + f.room + "\t" + std::to_string(f.x) + "\t" +
         std::to_string(f.y) + "\t" + std::to_string(f.count) + "\t" + t;
}

bool from_line(const std::string& line, Finding& f) {
  std::vector<std::string> part;
  size_t at = 0;
  while (part.size() < 6) {
    const size_t tab = line.find('\t', at);
    if (tab == std::string::npos) return false;
    part.push_back(line.substr(at, tab - at));
    at = tab + 1;
  }
  if (part[0].size() != 1) return false;
  f.kind = Finding::Kind(part[0][0]);
  f.what = part[1];
  f.room = part[2];
  f.x = std::atoi(part[3].c_str());
  f.y = std::atoi(part[4].c_str());
  f.count = std::atoi(part[5].c_str());
  f.text = line.substr(at);
  return true;
}

void open_everything(Game& g) {
  CastleFlags f;
  f.cavern = f.heart = f.weights = f.jewel_open = f.stairway = f.lab_wall = f.lab_floor = f.lab_cannon = f.lab_twins = true;
  f.met_maria = f.met_maria_cen = f.np3_twins = f.no4_open = f.cen_open = f.no1_lift = f.no1_wall = true;
  f.jewel_steps = 15;
  f.lib_shelf = f.lib_demon = f.met_librarian = true;
  f.nz1_lower_wall = f.nz1_upper_wall = f.nz1_karasuman = true;
  f.nz1_statue_walls = 0xFF;
  f.met_ferryman_1 = f.met_ferryman_2 = f.ferry_gate = f.no4_floor = f.no4_wall = f.scylla = f.scylla_wyrm = true;
  f.no4_water = 3;
  f.no4_bridge = 3;
  f.succubus_talk = f.inverted_open = true;
  f.upper = ~uint64_t(0);
  f.warps = 0x1F;
  g.set_castle_flags(f);
  g.set_robbed(true);
  g.set_castle_turned_on(true);
  for (int e = 0; e < 32; ++e) g.mutable_status().record(e);
  Relics r;
  for (int n = 0; n < 30; ++n) r.obtain(n);
  g.set_relics(r);
}

void keep_alive(Game& g) {
  Status& s = g.mutable_status();
  s.hp_max = std::max(s.hp_max, 9999);
  s.hp = s.hp_max;
  s.mp = s.mp_max = std::max(s.mp_max, 999);
  s.poison = s.curse = 0;
}

bool held(const Game& g) {
  // (The librarian's talk goes on while Alucard walks up to the desk.)
  return g.in_room_transition() || (g.dialogue().active && !g.librarian().here) || g.frozen_for_announcement() || g.death_encounter().active ||
         g.maria_scene().active() || g.clock_meeting().active() || g.hip_meeting().active() || g.chapel_meeting().active() ||
         g.richter_scene().active() || g.pillar().active() || g.opening_run().active || g.door_push().active ||
         g.librarian().steering() || g.ending() || g.game_over() || g.paused() ||
         std::any_of(g.red_doors().begin(), g.red_doors().end(), [](const RedDoor& d) { return d.controls_player(); });
}

std::string held_by(const Game& g) {
  std::string t;
  const auto add = [&](bool on, const std::string& what) { if (on) t += (t.empty() ? "" : ", ") + what; };
  const Dialogue& d = g.dialogue();
  const auto script = [&] {
    const CutsceneData* cs = g.cutscene(g.room().stage == "np3" ? "no3" : g.room().stage);
    const int op = cs ? cs->byte(d.pc) : -1, arg = cs ? cs->byte(d.pc + 1) : -1;
    return "a talk (step " + std::to_string(d.step) + ", order " + std::to_string(op) + (op >= 16 && op <= 24 ? " of " + std::to_string(arg) : "") + ", " + (d.skip ? "being skipped" : "not skipped") +
           ", wait " + std::to_string(d.char_timer) + ", voice " + std::to_string(d.voice_left) + (d.has_events ? ", events at " + std::to_string(d.ev_timer) : ", no events") + ")";
  };
  add(d.active, d.active ? script() : "");
  add(g.in_room_transition(), "the way between two rooms");
  add(g.frozen_for_announcement(), "an announcement");
  add(g.death_encounter().active, "Death's scene");
  const MariaScene& m = g.maria_scene();
  add(m.active(), "the Laboratory's meeting (walker " + std::to_string(m.walker) + "." + std::to_string(m.walker_step) + ", Maria " + std::to_string(m.here) + "." + std::to_string(m.step) + " at " + std::to_string(fx_floor(m.x)) + ")");
  add(g.clock_meeting().active(), "the clock room's meeting");
  add(g.hip_meeting().active(), "the Hippogryph's meeting");
  add(g.chapel_meeting().active(), "the Chapel's meeting");
  add(g.richter_scene().active(), "Richter's scene");
  add(g.pillar().active(), "the light he is carried off in");
  add(g.opening_run().active, "the opening run");
  add(g.door_push().active, "a great door");
  add(g.librarian().steering(), "the librarian's guide");
  add(g.paused(), "the pause menu");
  add(std::any_of(g.red_doors().begin(), g.red_doors().end(), [](const RedDoor& r) { return r.controls_player(); }), "a door");
  char flags[24];
  std::snprintf(flags, sizeof flags, "0x%X", unsigned(g.cutscene_flags()));
  return (t.empty() ? "nothing known" : t) + "; flags " + flags + ", he is " + player_state_name(g.player().state) + " at " + std::to_string(px(g)) + "," + std::to_string(py(g));
}

// (Start skips a talk, but by the librarian it opens the pause menu.)
uint16_t skip_talk(const Game& g, int k) {
  return uint16_t(k % 40 > 36 && (g.paused() || (g.dialogue().active && !g.librarian().here)) ? BTN_START : 0);
}

bool wait_free(Game& g, int most) {
  int free = 0;
  for (int k = 0; k < most && free < 4; ++k) {
    keep_alive(g);
    g.step(InputFrame{skip_talk(g, k)});
    note_sounds(g);
    if (g.ending() || g.game_over() || g.front_end_active()) return false;
    free = held(g) ? 0 : free + 1;
  }
  return free >= 4;
}

int find_room(const Game& g, const std::string& id) {
  for (int k = 0; k < g.room_count(); ++k)
    if (g.world_room(k).id == id) return k;
  return -1;
}

void put_in(Game& g, int room, int x, int y) {
  if (g.world_room(room).save_room) {  // (a game loaded there starts in the coffin, and has saved already)
    g.jump_to_room(room);
    g.place_player(x, y);
    return;
  }
  SaveData s = g.make_save();
  s.room = g.world_room(room).id;
  s.x = x;
  s.y = y;
  g.apply_save(s);
}

void open_gear_door(Game& g) {
  const Room& r = g.room();
  if (std::none_of(r.objects.begin(), r.objects.end(), [](const Room::Object& o) { return o.name == "secret_area_door"; })) return;
  g.turn_gears();
  const int x = px(g), y = py(g);
  for (int k = 0; k < 60; ++k) { keep_alive(g); g.clear_enemies(); g.step(InputFrame{}); }
  g.place_player(x, y);
}

static SaveData g_fresh;
static bool g_has_fresh = false;

void start_fresh(Game& g) {
  g_fresh = g.make_save();
  g_has_fresh = true;
}

bool set_down(Game& g, int room, int x, int y, bool all_open) {
  if (g_has_fresh) {  // nothing kept from what was tried before
    SaveData s = g_fresh;
    s.room = g.world_room(room).id;
    s.x = x;
    s.y = y;
    g.apply_save(s);
  } else g.enter_room(room);
  if (all_open) open_everything(g);
  // In again, as a loaded game: the camera is with him from the start, and
  // the room's objects stand as they would.
  put_in(g, room, x, y);
  if (all_open) open_gear_door(g);
  keep_alive(g);
  g.step(InputFrame{});
  return g.room_index() == room || g.in_room_transition();
}

std::vector<Opening> openings(const Room& r) {
  std::vector<Opening> out;
  const int w = r.pixel_width(), h = r.pixel_height();
  const auto free = [&](int x, int y) { return !(classify(r, x, y).effects & fx_bits::BLOCK); };
  const auto along = [&](int length, int need, auto open, int dx, int dy) {
    int from = -1;
    for (int k = 0; k <= length; k += 16) {
      const bool o = k < length && open(k + 8);
      if (o && from < 0) from = k;
      if (!o && from >= 0) {
        // Split by map squares: each may lead somewhere else.
        for (int a = from; a < k;) {
          const int b = std::min(k, (a / 256 + 1) * 256);
          if (b - a >= need) out.push_back({dx, dy, a, b});
          a = b;
        }
        from = -1;
      }
    }
  };
  along(h, 48, [&](int y) { return free(4, y) && free(20, y); }, -1, 0);
  along(h, 48, [&](int y) { return free(w - 4, y) && free(w - 20, y); }, 1, 0);
  along(w, 32, [&](int x) { return free(x, 4) && free(x, 20); }, 0, -1);
  along(w, 32, [&](int x) { return free(x, h - 4) && free(x, h - 20); }, 0, 1);
  return out;
}

bool leads_on(const Game& g, const Room& r, const Opening& o) {
  if (!r.has_map) return o.dir_x > 0 && !r.exit_right.empty();
  const int mid = (o.from + o.to) / 2;
  const int wx = r.map_x * 256 + (o.dir_x < 0 ? -1 : o.dir_x > 0 ? r.pixel_width() : mid);
  const int wy = r.map_y * 256 + (o.dir_y < 0 ? -1 : o.dir_y > 0 ? r.pixel_height() : mid);
  for (int k = 0; k < g.room_count(); ++k) {
    const Room& n = g.world_room(k);
    if (!n.has_map || n.stage != r.stage || n.id == r.id) continue;
    if (wx >= n.map_x * 256 && wy >= n.map_y * 256 && wx < n.map_x * 256 + n.pixel_width() && wy < n.map_y * 256 + n.pixel_height())
      return true;
  }
  if (const Game::StageData* d = g.stage_data(r.stage)) {
    const auto square = [](int v) { return v >= 0 ? v / 256 : -((255 - v) / 256); };
    for (const StageTeleport& t : d->teleports)
      if (!t.boss && square(wx) >= t.left && square(wx) <= t.right && square(wy) >= t.top && square(wy) <= t.bottom)
        return find_room(g, t.room) >= 0;
  }
  return o.dir_x > 0 && !r.exit_right.empty();
}

Reach& Reach::known() {
  static Reach r;
  return r;
}

void Reach::find(const Game& g) {
  rooms_.assign(size_t(g.room_count()), {});
  steps_.clear();
  std::vector<int> line;
  const auto add = [&](int k, int cx, int cy, int before, const std::string& why) {
    Map& m = rooms_[size_t(k)];
    m.had[size_t(cy * m.w + cx)] = 1;
    m.step[size_t(cy * m.w + cx)] = int(steps_.size());
    line.push_back(int(steps_.size()));
    steps_.push_back({k, cx, cy, before, why});
  };
  const auto reach = [&](int k, int x, int y, int slack, int before, const std::string& why) {  // room px; the nearest cell that fits
    Map& m = rooms_[size_t(k)];
    int bx = -1, by = 0, how = slack + 1;
    for (int cy = std::max(0, (y - slack) / CELL); cy <= (y + slack) / CELL && cy < m.h; ++cy)
      for (int cx = std::max(0, (x - slack) / CELL); cx <= (x + slack) / CELL && cx < m.w; ++cx) {
        const int d = std::abs(cx * CELL + 4 - x) + std::abs(cy * CELL + 4 - y);
        if (m.fits[size_t(cy * m.w + cx)] && d < how) { how = d; bx = cx; by = cy; }
      }
    if (bx < 0 || m.had[size_t(by * m.w + bx)]) return;
    add(k, bx, by, before, why);
  };
  for (int k = 0; k < g.room_count(); ++k) {
    const Room& r = g.world_room(k);
    Map& m = rooms_[size_t(k)];
    m.w = r.pixel_width() / CELL;
    m.h = r.pixel_height() / CELL;
    m.fits.resize(size_t(m.w * m.h));
    m.had.resize(m.fits.size());
    m.step.assign(m.fits.size(), -1);
    for (int y = 0; y < m.h; ++y)
      for (int x = 0; x < m.w; ++x)  // (at the edges, the part of him that is inside)
        m.fits[size_t(y * m.w + x)] = body_fits(r, std::clamp(x * CELL + 4, 6, r.pixel_width() - 7), std::clamp(y * CELL + 4, 20, r.pixel_height() - 21), true);
  }
  if (g.room_index() >= 0 && g.room_index() < g.room_count()) reach(g.room_index(), px(g), py(g), 32, -1, "the start");
  for (int k = 0; k < g.room_count(); ++k) {
    const Room& r = g.world_room(k);
    if (r.save_room) reach(k, 128, 152, 48, -1, "its save point");
    if (!r.has_map) reach(k, r.spawn_tx * 16 + 8, r.spawn_ty * 16 + 8, 32, -1, "its first spot");
    for (const Room::Object& o : r.objects)
      if (o.name == "relic_orb" || o.name == "persistent_item_drop" || o.name == "breakable" || o.name == "warp" || o.name == "red_door") reach(k, o.x, o.y, 40, -1, "the " + o.name + " at " + std::to_string(o.x) + "," + std::to_string(o.y));
    if (const Game::StageData* d = g.stage_data(r.stage); d && r.has_map)
      for (const StageTeleport& t : d->teleports)
        if (const int to = find_room(g, t.room); to >= 0) reach(to, t.x, t.y, 48, -1, "the way in from " + r.stage);
  }
  while (!line.empty()) {
    const int at = line.back();
    line.pop_back();
    const Step a = steps_[size_t(at)];
    const Room& r = g.world_room(a.room);
    Map& m = rooms_[size_t(a.room)];
    constexpr int DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
    for (int n = 0; n < 4; ++n) {
      const int x = a.x + DX[n], y = a.y + DY[n];
      if (x >= 0 && y >= 0 && x < m.w && y < m.h) {
        if (m.fits[size_t(y * m.w + x)] && !m.had[size_t(y * m.w + x)]) add(a.room, x, y, at, "");
        continue;
      }
      if (!r.has_map) continue;
      const int wx = r.map_x * 256 + x * CELL + 4, wy = r.map_y * 256 + y * CELL + 4;
      for (int k = 0; k < g.room_count(); ++k) {
        const Room& to = g.world_room(k);
        if (k == a.room || !to.has_map || to.stage != r.stage) continue;
        const int tx = wx - to.map_x * 256, ty = wy - to.map_y * 256;
        if (tx >= 0 && ty >= 0 && tx < to.pixel_width() && ty < to.pixel_height()) { reach(k, tx, ty, 16, at, ""); break; }
      }
    }
  }
}

bool Reach::here(int room, int x, int y) const {
  if (rooms_.empty()) return true;
  const Map& m = rooms_[size_t(room)];
  const int cx = std::clamp(x / CELL, 0, m.w - 1), cy = std::clamp(y / CELL, 0, m.h - 1);
  return m.w && m.had[size_t(cy * m.w + cx)];
}

std::string Reach::how(const Game& g, int room, int x, int y) const {
  if (rooms_.empty() || !here(room, x, y)) return "";
  const Map& m = rooms_[size_t(room)];
  std::string t;
  int k = m.step[size_t(std::clamp(y / CELL, 0, m.h - 1) * m.w + std::clamp(x / CELL, 0, m.w - 1))], most = 6;
  for (; k >= 0; k = steps_[size_t(k)].before) {
    const Step& s = steps_[size_t(k)];
    if (s.before < 0) return t + (t.empty() ? "" : "; ") + "from " + s.why + (s.room == room ? "" : " in " + g.world_room(s.room).id);
    const Step& b = steps_[size_t(s.before)];
    if (b.room == s.room) continue;
    if (most-- == 0) return t + " and on";
    t += (t.empty() ? "through " : ", ") + g.world_room(b.room).id + " at " + std::to_string(b.x * CELL + 4) + "," + std::to_string(b.y * CELL + 4);
  }
  return t;
}

bool Reach::trim(int room, Opening& o) const {
  if (rooms_.empty()) return true;
  const Map& m = rooms_[size_t(room)];
  int from = -1, to = -1;
  for (int k = o.from + CELL / 2; k < o.to; k += CELL)
    if (here(room, o.dir_x ? (o.dir_x < 0 ? 0 : m.w * CELL - 1) : k, o.dir_x ? k : (o.dir_y < 0 ? 0 : m.h * CELL - 1))) {
      if (from < 0) from = k;
      to = k;
    }
  if (from < 0) return false;
  // (By where his middle can be: his body reaches further.)
  o.from = std::max(o.from, from - (o.dir_x ? 24 : 8));
  o.to = std::min(o.to, to + (o.dir_x ? 24 : 8));
  return true;
}

Asked& asked() {
  static Asked a;
  return a;
}

void note_sounds(Game& g) {
  for (int id : g.take_sound_events()) asked().sounds.insert({g.sound_stage(), id});
  if (const int m = g.music_id()) asked().music.insert({g.room().stage, m});
}

}  // namespace rq::play
