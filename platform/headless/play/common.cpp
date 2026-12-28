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
  return g.in_room_transition() || g.dialogue().active || g.frozen_for_announcement() || g.death_encounter().active ||
         g.maria_scene().active() || g.clock_meeting().active() || g.hip_meeting().active() || g.chapel_meeting().active() ||
         g.richter_scene().active() || g.pillar().active() || g.opening_run().active || g.door_push().active ||
         g.librarian().steering() || g.ending() || g.game_over() || g.paused() ||
         std::any_of(g.red_doors().begin(), g.red_doors().end(), [](const RedDoor& d) { return d.controls_player(); });
}

bool wait_free(Game& g, int most) {
  int free = 0;
  for (int k = 0; k < most && free < 4; ++k) {
    keep_alive(g);
    g.step(InputFrame{uint16_t(g.dialogue().active && k % 40 > 36 ? BTN_START : 0)});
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

bool set_down(Game& g, int room, int x, int y, bool all_open) {
  g.enter_room(room);
  if (all_open) open_everything(g);
  // In again, as a loaded game: the camera is with him from the start, and
  // the room's objects stand as they would.
  put_in(g, room, x, y);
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
      if (square(wx) >= t.left && square(wx) <= t.right && square(wy) >= t.top && square(wy) <= t.bottom)
        return find_room(g, t.room) >= 0;
  }
  return o.dir_x > 0 && !r.exit_right.empty();
}

Asked& asked() {
  static Asked a;
  return a;
}

void note_sounds(Game& g) {
  for (int id : g.take_sound_events()) asked().sounds.insert({g.room().stage, id});
  if (const int m = g.music_id()) asked().music.insert({g.room().stage, m});
}

}  // namespace rq::play
