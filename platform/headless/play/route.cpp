// See route.h.
#include "route.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <utility>

#include "planner.h"
#include "requiem/collision.h"
#include "requiem/pickups.h"
#include "requiem/save.h"

namespace rq::play {

namespace {

// The rooms' own objects that start a fight which must be won to go on.
const std::set<std::string>& bosses() {
  static const std::set<std::string> b{"boss_fight_manager", "slogra", "lib_id_41", "boss_door_trigger", "dop_arena", "hippogryph",
                                       "richter", "succubus", "cerberus_fight", "olrox", "scylla", "scylla_wyrm", "rbo3door",
                                       "granfaloon", "minotaur", "werewolf", "arena_fight"};
  return b;
}

// Everything that opens a way, as one string: to see that something changed.
std::string signature(const Game& g) {
  const CastleFlags& f = g.castle_flags();
  std::string s = std::to_string(g.relics().found) + "|";
  for (const int v : {int(f.cavern), int(f.heart), int(f.weights), f.jewel_steps, int(f.jewel_open), int(f.stairway), int(f.trapdoor),
                      int(f.lab_wall), int(f.lab_floor), int(f.lab_cannon), int(f.lab_twins), int(f.np3_twins), int(f.no4_open),
                      int(f.cen_open), int(f.no1_lift), int(f.no1_wall), int(f.lib_shelf), int(f.lib_demon), int(f.nz1_lower_wall),
                      int(f.nz1_upper_wall), int(f.nz1_statue_walls), int(f.nz1_karasuman), int(f.ferry_gate), f.no4_water,
                      int(f.no4_floor), int(f.no4_wall), int(f.scylla), int(f.scylla_wyrm), f.no4_bridge, int(f.met_maria_cen),
                      int(f.inverted_open)})
    s += std::to_string(v) + ",";
  s += std::to_string(f.upper) + "|" + std::to_string(f.warps) + "|";
  for (int e = 0; e < 32; ++e) s += g.status().recorded(e) ? '1' : '0';
  s += "|";
  for (const int e : g.status().equipment) s += std::to_string(e) + ",";
  return s + (g.robbed() ? "r" : "");
}

// Those that change where the planner finds he can get to.
constexpr uint32_t kMoves = 1u << 0 | 1u << 7 | 1u << 8 | 1u << 12 | 1u << 13;

struct Port {
  int room = 0, x = 0, y = 0;
  std::string tried;          // the signature it was last looked at under
  bool left_over = true;      // something there he couldn't get to
  int times = 0;
  std::string looked_close;   // and under which it was gone over closely
};

// The relics that open ways: having another of the rest is no reason to go
// over the whole castle again.
uint32_t movers(const Game& g) {
  uint32_t m = 0;
  for (const int n : {0, 2, 3, 7, 8, 12, 13, 14, 16, 17}) m |= 1u << n;
  return g.relics().found & m;
}

struct Route {
  Game& g;
  const Speed& speed;
  const Tell& tell;
  std::ofstream notes;
  RouteResult done;
  std::vector<Port> ports;
  std::set<int> rooms;
  std::set<std::string> poked, went;   // things tried, ways taken
  std::set<std::string> given;         // items and relics had
  std::set<int> events;
  // By area: how often something changed while he was in it. A lever opens
  // ways where it stands, or next door.
  std::map<std::string, int> changed_in;
  std::string castle_was;
  struct Failed { std::string when; int times = 0; };
  std::map<std::string, Failed> failed;  // ways out that came to nothing, and under which relics
  std::map<std::string, double> spent;   // real seconds, by room: where the time goes
  double searching = 0;
  std::chrono::steady_clock::time_point end;
  int most_places;

  void story(const std::string& t) {
    const uint32_t s = done.frames / 60;
    char at[32];
    std::snprintf(at, sizeof at, "%3u:%02u  ", s / 60, s % 60);
    tell({Finding::Story, "route", g.room().id, px(g), py(g), 1, at + t});
    if (notes) notes << at << t << "\n" << std::flush;
  }
  void note(const std::string& t) { if (notes) notes << "        " << t << "\n" << std::flush; }
  // What he can do now, and what has been done in that room's area.
  std::string ways(int room) const {
    const auto c = changed_in.find(g.world_room(room).stage);
    std::string s = std::to_string(movers(g)) + "/" + std::to_string(c == changed_in.end() ? 0 : c->second);
    for (const int i : {item::SPIKE_BREAKER, item::HOLY_GLASSES, item::GOLD_RING, item::SILVER_RING})
      s += std::find(g.status().equipment.begin(), g.status().equipment.end(), i) != g.status().equipment.end() ? '1' : '0';
    return s;
  }
  Search plan(const SearchOptions& o, const Search::Goal& goal = {}) {
    const auto t = std::chrono::steady_clock::now();
    Search s(g.room(), g.relics(), g.player(), o, goal);
    searching += std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
    return s;
  }
  bool time_up() const { return std::chrono::steady_clock::now() > end; }
  bool over() const { return done.finished || time_up(); }
  bool out_of_time = false;  // before the last of it, which gets some more

  std::string relic_name(int n) const {
    return n >= 0 && size_t(n) < g.items().relics.size() && !g.items().relics[size_t(n)].name.empty() ? g.items().relics[size_t(n)].name : "relic " + std::to_string(n);
  }
  std::string where() const { return area_of(g.room().stage) + " " + g.room().id; }
  static std::string area_of(const std::string& s);

  void step(uint16_t held = 0) {
    keep_alive(g);
    if (const auto c = route_crashes().find(g.room().id); c != route_crashes().end() && !boss_here()) g.clear_enemies();
    g.step(InputFrame{held});
    note_sounds(g);
    if (++done.frames % 60 == 1 || g.room_changes() != changes_seen) {
      if (g.room_changes() != changes_seen && trail.size() < 300)
        trail += " > " + g.room().id + " " + std::to_string(px(g)) + "," + std::to_string(py(g)) + " " + player_state_name(g.player().state) + (rq::play::held(g) ? " held" : "");
      changes_seen = g.room_changes();
      entered_room();
    }
    if (trying) return;  // (nothing of a trial has happened to him)
    look();
    if (done.frames % 30 == 0) {
      // (Not what he wears or carries: ways() knows what matters of that.)
      const CastleFlags& f = g.castle_flags();
      std::string now = std::to_string(f.bits()) + "|" + std::to_string(f.upper) + "|" + std::to_string(f.warps) + "|";
      for (int e = 0; e < 32; ++e) now += g.status().recorded(e) ? '1' : '0';
      if (now != castle_was && !castle_was.empty()) ++changed_in[g.room().stage];
      castle_was = now;
    }
  }
  bool trying = false;  // everything is his and open for a moment, to see what a way takes
  uint32_t changes_seen = ~0u;
  std::string trail;  // the rooms he passed through since this was last emptied, and how he came into each
  // What has changed: relics had, bosses beaten.
  uint32_t seen_relics = 0;
  void look() {
    if (g.pillar().active() && g.pillar().up && !done.finished) {
      done.finished = true;
      story("The light takes him up to the reversed castle, in " + where());
    }
    if (const uint32_t now = g.relics().found & ~seen_relics) {
      seen_relics = g.relics().found;
      for (int n = 0; n < 32; ++n)
        if (now >> n & 1) { ++done.relics; story("Took the " + relic_name(n) + " in " + where()); }
    }
    for (int e = 0; e < 32; ++e)
      if (g.status().recorded(e) && events.insert(e).second) story("Event " + std::to_string(e) + " of the time attack is behind him, in " + where());
    wear();
  }
  // What opens ways when worn, put on as soon as it is his.
  void wear() {
    Status& s = g.mutable_status();
    const auto put = [&](int item, int to) {
      if (!s.body_count[size_t(item)] || s.equipment[size_t(to)] == item) return;
      const int off = s.equipment[size_t(to)];
      --s.body_count[size_t(item)];
      s.equipment[size_t(to)] = item;
      if (off != item::NO_ARMOR && off != item::EMPTY_HEAD && off != item::NO_ACCESSORY) ++s.body_count[size_t(off)];
      s.make_all(g.items());
      story("Puts on the " + (g.items().body_item(item).name.empty() ? "item " + std::to_string(item) : g.items().body_item(item).name));
    };
    put(item::SPIKE_BREAKER, slot::BODY);
    put(item::HOLY_GLASSES, slot::HEAD);
    put(item::GOLD_RING, slot::OTHER_1);
    put(item::SILVER_RING, slot::OTHER_2);
  }

  // His talk is clicked through, his menu closed.
  uint16_t by_the_librarian(int k) const {
    const LibrarianScene& l = g.librarian();
    if (k % 24 >= 2) return 0;
    return l.menu || l.shop.step() != LibrarianShop::S_NONE ? BTN_BACKDASH : l.locked || g.dialogue().active ? BTN_JUMP : 0;
  }
  bool settle(int most = 3000) {
    int free = 0;
    for (int k = 0; k < most && free < 4; ++k) {
      uint16_t b = g.librarian().here && !free && k > 40 ? by_the_librarian(k) : skip_talk(g, k);
      // (A scene may wait for him to come further in: the arena's does.)
      if (!g.librarian().here && !free && k % 1000 > 700) b |= px(g) < g.room().pixel_width() / 2 ? BTN_RIGHT : BTN_LEFT;
      step(b);
      if ((g.ending() && g.ending()->kind != Ending::Kind::Freed) || g.game_over() || g.front_end_active()) return false;
      free = held(g) ? 0 : free + 1;
    }
    if (free < 4 && most >= 3000 && stuck_in.insert(g.room().id).second) {
      const std::string by = held_by(g);
      story("HELD: he comes into " + where() + " and the game doesn't let him go: " + by);
      tell({Finding::Fault, "route", g.room().id, px(g), py(g), 1, "the game doesn't let him go again (" + std::to_string(most / 60) + " s, with Start pressed to skip): " + by});
    }
    return free >= 4;
  }
  std::set<std::string> stuck_in{};

  bool deep = false;     // a search for one thing over the whole of a great room
  std::set<std::string> dug{};
  bool closely = false;  // a second, slower look at rooms with something left over
  // (Where something moves, or he left his plan with nothing in the way, the
  // room's own workings are played ahead with him.)
  SearchOptions options() const {
    SearchOptions o;
    o.in = &g;
    o.most = most_places;
    if (closely) {
      o.most *= 3;
      o.step = 5;
      o.fine = true;
      o.tight = g.relics().has(0);
    }
    if (strays.count(g.room().id) || (closely && !g.room().solids.empty())) {
      const bool tight = o.tight;
      o = SearchOptions{};
      o.in = &g;
      o.moving = true;
      o.tight = tight;
      o.most = closely ? 24000 : 12000;
    } else if (deep) o.most = std::max(o.most, 200000);
    return o;
  }

  // Closest that shoots back; a while of plain sword work.
  void fight(int frames) {
    for (int k = 0; k < frames && !held(g); ++k) {
      const Enemy* near = nullptr;
      int how = 1000;
      for (const Enemy& e : g.enemies()) {
        if (e.gone || e.max_hp <= 0 || e.max_hp >= 0x7FFF || e.is_drop() || !e.can_be_hit()) continue;
        const int d = std::abs(fx_floor(e.x) - px(g)) + std::abs(fx_floor(e.y) - py(g));
        if (d < how) { how = d; near = &e; }
      }
      if (!near) return;
      const int dx = fx_floor(near->x) - px(g), dy = fx_floor(near->y) - py(g);
      uint16_t b = 0;
      if (std::abs(dx) > 26) b = dx < 0 ? BTN_LEFT : BTN_RIGHT;
      else if (g.player().facing_left != (dx < 0)) b = dx < 0 ? BTN_LEFT : BTN_RIGHT;
      else if (k % 14 < 3) b = BTN_ATTACK;
      // (Not out of the room.)
      if (px(g) < 40) b &= uint16_t(~BTN_LEFT);
      if (px(g) > g.room().pixel_width() - 40) b &= uint16_t(~BTN_RIGHT);
      if (dy < -40 && k % 50 < 20) b |= BTN_JUMP;
      if (dy > 24 && k % 14 < 3) b |= BTN_DOWN;
      step(b);
    }
  }

  std::map<std::string, std::pair<int, std::string>> strays{};  // by room: how often he left his plan, and the first time

  // To a place, with real buttons. He starts from wherever he stands; put off
  // his way (an enemy, a lift, a door) he thinks again.
  enum class Got { There, Away, No };
  std::pair<int, int> left_at{};  // where he last left a room on the way to somewhere, and as what
  PlayerState left_as = PlayerState::Stand;
  Got go(const Search::Goal& goal, int tries = 40, bool clear = false) {
    const int room = g.room_index();
    const uint32_t changes = g.room_changes();
    int lost = 0;  // plans in a row that found nothing
    const auto himself = [&] {
      const PlayerState s = g.player().state;
      return s == PlayerState::Stand || s == PlayerState::Walk || s == PlayerState::Crouch || s == PlayerState::Jump ||
             s == PlayerState::Fall || s == PlayerState::Bat || s == PlayerState::Mist;
    };
    for (int n = 0; n < tries && !time_up(); ++n) {
      if (held(g) && !settle()) return Got::No;
      if (!himself()) {  // struck: back on his feet, and at whoever did it
        for (int k = 0; k < 300 && !himself(); ++k) step(k % 8 < 4 ? BTN_LEFT : BTN_RIGHT);
        fight(120);
        if (held(g)) continue;
      }
      for (int k = 0; k < 40 && himself() && (g.player().swing.active || g.player().hit_pending || g.player().state == PlayerState::Crouch); ++k) step();
      if (!himself()) continue;
      if (g.room_changes() != changes || g.room_index() != room) return Got::Away;
      if (goal(g.player())) return Got::There;
      Search s = plan(options(), goal);
      if (s.goal() < 0 && !closely && lost < 2) {
        SearchOptions closer = options();
        closer.fine = true;
        s = plan(closer, goal);
      }
      if (s.goal() < 0) {
        if (getenv("DBG")) note("  no plan from " + std::to_string(px(g)) + "," + std::to_string(py(g)) + " " + player_state_name(g.player().state) + " " + std::to_string(g.player().sub) + " places " + std::to_string(s.places()));
        // (Again only where something moves that may carry him.)
        if (++lost > (g.room().solids.empty() ? 0 : 1)) return Got::No;
        for (int k = 0; k < 40; ++k) step();  // (something may be passing)
        continue;
      }
      lost = 0;
      // Three goes among the enemies as they are; after that they are beaten
      // and can't touch him on his way: it's the way that is being tried.
      const bool alone = clear || n >= 3;
      if (alone && !boss_here()) {
        if (n == (clear ? 0 : 3)) { ++done.cleared; note("(enemies out of the way in " + g.room().id + ")"); }
        g.beat_everything();
      }
      const std::vector<uint16_t> pads = s.pads(s.goal());
      const std::vector<std::pair<int, int>> path = s.path(s.goal());
      bool off = false;
      for (size_t k = 0; k < pads.size() && !off; ++k) {
        if (alone) g.mutable_player().invincible_timer = std::max<int>(g.player().invincible_timer, 4);
        const std::pair<int, int> was{px(g), py(g)};
        step(pads[k]);
        if (g.room_changes() != changes || g.in_room_transition()) {
          left_at = was;
          left_as = g.player().state;
          arrive(pads[k]);
          return Got::Away;
        }
        if (held(g)) off = true;
        off |= std::abs(path[k].first - px(g)) > 5 || std::abs(path[k].second - py(g)) > 5;
        // (Off it with nothing in his way to put him there: his plan and the game don't agree.)
        if (off && alone && !held(g) && !boss_here()) {
          auto& [times, first] = strays[g.room().id];
          if (!times++)
            first = std::to_string(px(g)) + "," + std::to_string(py(g)) + ", meant " + std::to_string(path[k].first) + "," + std::to_string(path[k].second) + ", " + player_state_name(g.player().state);
        }
      }
      if (!off) {
        if (goal(g.player())) return Got::There;
      }
      if (n % 3 == 2) fight(150);
      if (n % 12 == 11) { g.beat_everything(); ++done.blows; }
      for (int k = 0; k < 30 && !(g.player().contact.ground || g.player().state == PlayerState::Bat); ++k) step();
    }
    return Got::No;
  }
  // Into the next room with the buttons he crossed over with. Up through its
  // floor he comes still rising: he sees to it at once that he lands beside
  // the hole, or he drops back down it.
  void arrive(uint16_t with) {
    for (int k = 0; k < 200 && g.in_room_transition(); ++k) step(with);
    const bool floats = g.player().state == PlayerState::Bat || g.player().state == PlayerState::Mist;
    if (!g.player().contact.ground && (g.player().vy < 0 || floats) && !held(g)) {
      const uint32_t changes = g.room_changes();
      const auto lands = [](const Player& p) { return p.contact.ground && (p.state == PlayerState::Stand || p.state == PlayerState::Walk || p.state == PlayerState::Crouch); };
      Search s = plan(options(), lands);
      if (s.goal() < 0) {
        SearchOptions closer = options();
        closer.fine = true;
        s = plan(closer, lands);
      }
      if (s.goal() >= 0)
        for (const uint16_t pad : s.pads(s.goal())) {
          g.mutable_player().invincible_timer = std::max<int>(g.player().invincible_timer, 4);
          step(pad);
          if (g.room_changes() != changes || held(g)) break;
        }
    }
    settle();
    // Not left hanging in the hole: back down it, if that's where he falls.
    for (int k = 0; k < 200 && !g.player().contact.ground && (g.player().state == PlayerState::Jump || g.player().state == PlayerState::Fall) && !held(g); ++k) step();
    settle();
  }

  static Search::Goal at(int x, int y, int rx, int ry, bool feet = false) {
    return [=](const Player& p) {
      return std::abs(fx_floor(p.x) - x) <= rx && std::abs(fx_floor(p.y) - y) <= ry &&
             (!feet || (p.contact.ground && (p.state == PlayerState::Stand || p.state == PlayerState::Walk)));
    };
  }

  // Set down too low, where only the bat or the mist had room, himself he hangs
  // in the floor and can't stir. (No one gets there by turning back.)
  bool in_the_floor() const {
    if (g.player().state == PlayerState::Stuck) return true;
    const int x = std::clamp(px(g), 0, g.room().pixel_width() - 1);
    const uint32_t e = classify(g.room(), x, py(g) + 14).effects;
    return himself_again() && (e & fx_bits::SOLID) && !(e & (fx_bits::FROM_ABOVE | fx_bits::FROM_BELOW));
  }
  bool himself_again() const {
    const PlayerState s = g.player().state;
    return s == PlayerState::Stand || s == PlayerState::Walk || s == PlayerState::Fall || s == PlayerState::Jump;
  }

  bool to_port(const Port& p) {
    // (He may have come in low, as bat or mist, right at the edge: himself he
    // needs more room there, or he is out again.)
    const int in = p.x < g.world_room(p.room).pixel_width() / 2 ? 1 : -1;
    for (const auto& [dx, dy] : {std::pair<int, int>{0, 0}, {0, -17}, {10, 0}, {10, -17}, {24, -17}}) {
      put_in(g, p.room, p.x + in * dx, p.y + dy);
      if (settle() && g.room_index() == p.room && !in_the_floor()) return true;
      if (over()) return false;
    }
    // (No better place for him there: as he came.)
    put_in(g, p.room, p.x, p.y);
    return settle() && g.room_index() == p.room;
  }

  int add_port(const std::string& how) {
    const int room = g.room_index(), x = px(g), y = py(g);
    if (rooms.insert(room).second) note("into " + where() + how);
    for (size_t k = 0; k < ports.size(); ++k)
      if (ports[k].room == room && std::abs(ports[k].x - x) < 56 && std::abs(ports[k].y - y) < 56) return int(k);
    ports.push_back({room, x, y});
    return int(ports.size()) - 1;
  }

  bool boss_here() const {
    for (const Room::Object& o : g.room().objects)
      if (bosses().count(o.name)) return true;
    return false;
  }
  // (He may be thrown out of the room by a blow: back in then.)
  void boss(const Port& port) {
    const auto inside = [&] { return g.room_index() == port.room || to_port(port); };
    const std::string before = signature(g);
    const auto alive = [&] {
      return std::any_of(g.enemies().begin(), g.enemies().end(), [](const Enemy& e) {
        return !e.gone && !e.defeated && e.max_hp >= 100 && e.max_hp < 0x7FFF && !e.is_drop();
      });
    };
    // It may wait for him to come to the middle, or have something to say first.
    const int middle = g.room().pixel_width() / 2;
    for (int k = 0; k < 2400 && !alive() && g.room_index() == port.room; ++k) {
      if (held(g)) { step(skip_talk(g, k)); continue; }
      const int off = k < 1200 ? middle - px(g) : 0;
      step(std::abs(off) < 8 ? 0 : off < 0 ? BTN_LEFT : BTN_RIGHT);
    }
    if (!alive()) { note("no boss comes in " + g.room().id); return; }
    // (Seen from the door, its fight may not be on yet: the Lesser Demon can't
    // be struck, and its end doesn't count, until he is well inside.)
    if (g.lib_demon().active && !(g.lib_demon().flags & lib_fight::ON)) {
      const auto on = [&] { return (g.lib_demon().flags & lib_fight::ON) != 0; };
      if (go(at(lib_fight::LOCK_X, lib_fight::LOCK_Y, 0x60, 0x40), 6) != Got::There && !on()) {
        if (!inside()) return;
        note("sets him down inside for the fight in " + g.room().id);
        put_in(g, port.room, lib_fight::DEMON_X + 0x60, lib_fight::DEMON_Y);
      }
      for (int k = 0; k < 600 && !on() && g.room_index() == port.room; ++k) step();
    }
    const bool richter = g.room().stage == "bo6";
    story("Meets the boss of " + where());
    if (!richter)
      for (int k = 0; k < 24 && alive() && signature(g) == before; ++k) { fight(150); step(); settle(600); if (signature(g) == before && !inside()) return; }
    if (richter) {
      // Not him: the orb over him, that only the glasses show.
      for (int k = 0; k < 6000 && g.richter().end == RichterFight::End::None; ++k) {
        for (const Enemy& e : g.enemies()) {
          Enemy& m = const_cast<Enemy&>(e);
          if (k == 1500 && e.kind == EnemyKind::Richter) m.hp = m.max_hp / 2;
          if (k == 3000 && e.kind == EnemyKind::ShaftOrb && e.params == 0) { m.hp = 0; ++done.blows; }
        }
        step(uint16_t(g.dialogue().active && k % 40 > 36 ? BTN_START : 0));
      }
      story("Richter's fight: the test player gave the orb its killing blow");
    } else if (alive() && signature(g) == before) {
      story("The boss was not beaten in a minute of plain sword work: the test player gave the killing blow");
      for (int k = 0; k < 3000 && alive(); ++k) {
        if (signature(g) == before && !inside()) return;
        if (k % 50 == 0) { g.beat_everything(); ++done.blows; }
        step();
      }
    } else story("Beat the boss with the sword");
    // Its end may take a while, and the gates stay shut until then.
    // (Olrox gets up again in his other shape.)
    int up = 0;
    for (int k = 0; k < 3600 && signature(g) == before && g.room_index() == port.room; ++k) {
      if (alive() && !richter) {
        if (++up == 60) note("the boss of " + g.room().id + " is up again");
        if (up > 600 && up % 50 == 0) { g.beat_everything(); ++done.blows; }
      }
      step(skip_talk(g, k));
    }
    for (int k = 0; k < 900 && !richter; ++k) step(skip_talk(g, k));
    // What comes after: a talk, a gate that opens, the throne room.
    for (int k = 0; k < 300; ++k) step();
    settle(12000);
    for (int k = 0; k < 200; ++k) step();
    settle(12000);
  }

  // Everything one can do to a thing: stand by it, strike it, press up and
  // down, push it. True: the castle has changed by it.
  bool poke(const Room::Object& o, const std::string& key) {
    if (!poked.insert(key).second) return false;
    const std::string before = signature(g);
    const int room = g.room_index();
    const auto changed = [&] { return signature(g) != before || g.room_index() != room; };
    // (A wall's own spot may lie behind it, or above its middle.)
    const bool wall = o.name.find("wall") != std::string::npos || o.name.find("floor") != std::string::npos;
    if (go(at(o.x, o.y, 14, 30, true), 4) != Got::There && go(at(o.x, o.y, 28, 48), 4) != Got::There &&
        (!wall || changed() || go(at(o.x, o.y + 16, 48, 56, true), 4) != Got::There)) {
      if (wall && !changed()) note("did not get up to the " + o.name + ", is at " + std::to_string(px(g)) + "," + std::to_string(py(g)));
      return changed();
    }
    int x0 = px(g), y0 = py(g);
    const auto carried = [&] { return std::abs(px(g) - x0) + std::abs(py(g) - y0) > 24; };
    const auto ride = [&](uint16_t b) {
      for (int k = 0; k < 1800 && carried() && !changed(); ++k) {
        const int x = px(g), y = py(g);
        for (int n = 0; n < 8; ++n) step(b);
        if (x == px(g) && y == py(g)) break;
      }
    };
    for (int k = 0; k < 60 && !changed(); ++k) step();
    ride(0);
    // On top of what it is made of, if that is something to stand on.
    for (const Room::Solid& s : std::vector<Room::Solid>(g.room().solids)) {
      const int sx = (s.x0 + s.x1) / 2;
      if (changed() || std::abs(sx - o.x) > 72 || std::abs(s.y0 - o.y) > 72 || (std::abs(sx - px(g)) < 8 && std::abs(s.y0 - 25 - py(g)) < 6)) continue;
      if (go(at(sx, s.y0 - 25, std::max(4, (s.x1 - s.x0) / 2), 6, true), 4) != Got::There) continue;
      x0 = px(g);
      y0 = py(g);
      for (int k = 0; k < 150 && !changed(); ++k) step();
      ride(0);
    }
    for (const uint16_t b : {uint16_t(BTN_UP), uint16_t(BTN_DOWN)}) {
      for (int k = 0; k < 50 && !changed(); ++k) step(b);
      ride(b);
    }
    // (A wall takes many blows, and may go in layers.)
    for (int k = 0; k < (wall ? 60 : 6) && !changed(); ++k) {
      const uint16_t face = o.x < px(g) ? BTN_LEFT : BTN_RIGHT;
      step(face);
      for (int n = 0; wall && n < 12 && std::abs(o.x - px(g)) > 24; ++n) step(face);
      // (Down first: with both at once he strikes standing, and a wall's low half stays.)
      const uint16_t low = k % 8 > 3 ? BTN_DOWN : 0;
      for (int n = 0; low && n < 12 && !changed(); ++n) step(low);
      for (int n = 0; n < 24 && !changed(); ++n) step(uint16_t((n < 2 ? BTN_ATTACK : 0) | low));
    }
    if (wall && !changed()) note("struck the " + o.name + " in vain, is at " + std::to_string(px(g)) + "," + std::to_string(py(g)) + " " + player_state_name(g.player().state));
    for (int k = 0; k < 120 && !changed(); ++k) step(o.x < px(g) ? BTN_LEFT : BTN_RIGHT);
    for (int k = 0; k < 60 && !changed(); ++k) step();
    settle(4000);
    if (carried() && g.room_index() == room) add_port(" (carried there)");
    if (g.room_index() != room) add_port(" (by the " + o.name + ")");
    if (signature(g) != before) { story("Something changed by the \"" + o.name + "\" in " + where()); return true; }
    return false;
  }

  // On against a door until he is in the next room, or past it in this one
  // (a sealed door may stand in the middle of its room).
  bool through(const Room::Object& o, bool to_left) {
    const int room = g.room_index();
    for (int k = 0; k < 600 && g.room_index() == room; ++k) {
      if (!held(g) && (to_left ? o.x - px(g) : px(g) - o.x) > 40) return true;
      step(to_left ? BTN_LEFT : BTN_RIGHT);
    }
    return g.room_index() != room;
  }

  // Whether the shop opened at all.
  bool library() {
    int desk = 0;
    const std::string here = g.room().id;
    for (const Room::Object& o : g.room().objects) if (o.name == "librarian_chair") desk = o.x;
    const int had = g.status().gold;
    g.mutable_status().gold = std::max(had, 200000);
    for (int k = 0; k < 6000 && g.librarian().shop.lines().empty() && g.room().id == here; ++k) {
      const bool talk = held(g) || g.librarian().locked;
      step(talk ? (k % 24 < 2 ? BTN_JUMP : 0) : px(g) < desk ? BTN_RIGHT : BTN_LEFT);
    }
    int bought = 0;
    for (const ShopLine& l : std::vector<ShopLine>(g.librarian().shop.lines()))
      if (l.category == shop::RELIC && !g.relics().has(LibrarianShop::relic_of(l.id))) {
        g.take_shop_deal({l, 1, false});
        ++bought;
      }
    g.mutable_status().gold = had;
    if (bought) { ++done.helps; story("HELP: bought the librarian's relic with gold the test player was given"); }
    else note(g.librarian().shop.lines().empty() ? "the librarian's shop did not open" : "the librarian's shop had no relic to sell");
    const bool opened = !g.librarian().shop.lines().empty();
    settle(6000);
    return opened;
  }

  void explore(size_t which) {
    const Port port = ports[which];
    ports[which].tried = ways(port.room);
    ++ports[which].times;
    ports[which].left_over = false;
    if (const auto c = route_crashes().find(g.world_room(port.room).id); c != route_crashes().end() && c->second > 1) { note("not into " + c->first + ": it crashed twice there"); return; }
    // (Before anything else: his talk takes hold of him at the door.)
    for (const Room::Object& o : g.world_room(port.room).objects)
      if (o.name == "librarian_chair" && !poked.count(o.name) && std::abs(port.y - 135) < 60) {
        // (In by the door again: by the desk, where he was let go, no one speaks to him.)
        put_in(g, port.room, g.world_room(port.room).pixel_width() - 12, 135);
        if (library()) poked.insert(o.name);
        break;
      }
    if (!to_port(port)) {
      const std::string to = g.room().id + " " + std::to_string(px(g)) + "," + std::to_string(py(g));
      note("could not be put back into " + g.world_room(port.room).id + " at " + std::to_string(port.x) + "," + std::to_string(port.y) + ", is in " + to);
      if (g.room_index() != port.room) add_port(" (taken there)");
      return;
    }
    if (boss_here()) { boss(port); if (g.room_index() != port.room) { add_port(" (after the fight)"); return; } }
    const Room r = g.world_room(port.room);
    const std::string start = signature(g);
    Search all = plan(options());

    // What lies there.
    for (size_t i = 0; i < r.objects.size() && !over(); ++i) {
      const Room::Object& o = r.objects[i];
      const std::string key = r.id + ":" + std::to_string(i);
      const bool relic = o.name == "relic_orb", item = o.name == "persistent_item_drop";
      const bool holds = (o.name == "breakable" || o.name == "candle_table") && g.prize_of(r.stage, o) >= 0;
      if (!(relic || item || holds) || given.count(key) || (relic && g.relics().has(o.params))) continue;
      if (all.near(o.x, o.y, holds ? 30 : 16, holds ? 40 : 60) < 0) {
        ports[which].left_over = true;
        // A relic in a room too great to be looked through whole: straight for it, once with what he has.
        if (!relic || !all.cut_short() || !dug.insert(key + "/" + std::to_string(g.relics().found) + "/" + std::to_string(which)).second) continue;
        deep = true;
        if (!to_port(port)) { deep = false; return; }
        const bool there = go(at(o.x, o.y - 8, 8, 20), 6, true) == Got::There;
        deep = false;
        if (!there) { if (!to_port(port)) return; continue; }
        note("a long way to the relic in " + r.id);
      }
      if (g.room_index() != port.room && !to_port(port)) return;
      if (holds) {
        if (go(at(o.x, o.y, 26, 24)) == Got::There || go(at(o.x, o.y, 30, 40)) == Got::There)
          for (int k = 0; k < 5; ++k) {
            step(o.x < px(g) ? BTN_LEFT : BTN_RIGHT);
            for (int n = 0; k % 2 && n < 12; ++n) step(BTN_DOWN);
            for (int n = 0; n < 26; ++n) step(uint16_t((n < 2 ? BTN_ATTACK : 0) | (k % 2 ? BTN_DOWN : 0)));
          }
      }
      const auto mine = [&] { return relic ? g.relics().has(o.params) : g.make_save().taken.count(key) != 0; };
      for (int n = 0; n < 4 && !mine() && g.room_index() == port.room; ++n) {
        int x = o.x, y = o.y;
        for (const Enemy& e : g.enemies()) if (e.object == int(i) && !e.gone) { x = fx_floor(e.x); y = fx_floor(e.y); }
        const Got got = go(at(x, y - 8, 8, 20), 6, n > 0);
        if (got == Got::No && n < 3) { if (!to_port(port)) return; continue; }
        if (got != Got::There) break;
        for (int k = 0; k < 30 && !mine(); ++k) step();
        settle();
      }
      if (mine()) {
        given.insert(key);
        if (!relic) note("took what lies in " + r.id + " at " + std::to_string(o.x) + "," + std::to_string(o.y));
      } else ports[which].left_over = true;
      if (g.room_index() != port.room) { add_port(""); if (!to_port(port)) return; }
    }

    // What can be worked. Once for each set of relics he comes with.
    const auto workable = [](const Room::Object& o) {
      static const std::set<std::string> not_these{"breakable", "relic_orb", "persistent_item_drop", "lock_camera", "stage_name_popup", "red_door",
                                                   "clouds", "bg_lightning", "sky_strip", "background_block", "room_foreground", "marble_bg_block",
                                                   "librarian_chair", "alucard_water_effect", "alu_water_effect"};
      return !not_these.count(o.name) && !bosses().count(o.name) && o.name.find("spawner") == std::string::npos &&
             o.name.compare(0, 3, "bg_") != 0 && o.name.compare(0, 4, "back") != 0;
    };
    for (size_t i = 0; i < r.objects.size() && !over(); ++i) {
      const Room::Object& o = r.objects[i];
      if (o.mode == 0x8000 || !workable(o) || g.enemy_defs().count(o.name)) continue;
      const bool wall = o.name.find("wall") != std::string::npos;  // (one's own spot may lie behind it)
      if (all.near(o.x, o.y, 30, 50) < 0 && !(wall && all.near(o.x, o.y + 16, 48, 56) >= 0)) continue;
      const std::string key = r.id + ":" + std::to_string(i) + "/" + std::to_string(movers(g));
      if (poked.count(key)) continue;
      if (!to_port(port)) return;
      if (poke(o, key)) ports[which].left_over = true;  // and look again
    }
    if (r.save_room && poked.insert(r.id + ":coffin").second && to_port(port)) {
      if (go(at(SaveCoffin::kCentreX, SaveCoffin::kRoomY, 12, 30, true)) == Got::There) {
        for (int k = 0; k < 1200 && g.room_index() == port.room; ++k) step(k % 40 < 3 && g.save_coffin().step() == SaveCoffin::Idle ? BTN_UP : 0);
        settle();
        if (g.room_index() != port.room) { story("The coffin in " + r.id + " takes him to " + where()); add_port(""); }
      }
    }
    // The doors between areas swing open when he walks against them, and take
    // him through.
    for (size_t i = 0; i < r.objects.size() && !over(); ++i) {
      const Room::Object& o = r.objects[i];
      if ((o.name != "red_door" && o.name != "sealed_door") || o.mode == 0x8000) continue;
      const bool left = o.x < r.pixel_width() / 2;
      const std::string way = r.id + (left ? "L" : "R") + std::to_string(o.y / 256);
      if (went.count(way) || went.count(way + "/door")) continue;
      if (all.near(o.x, o.y, 40, 50) < 0) { ports[which].left_over = true; continue; }
      if (!poked.insert(way + "/" + ways(port.room)).second) { ports[which].left_over = true; continue; }
      if (!to_port(port)) continue;
      Got got = go(at(o.x + (left ? 24 : -24), o.y, 14, 40, true), 12);
      if (got == Got::No && to_port(port)) got = go(at(o.x + (left ? 24 : -24), o.y, 14, 40, true), 12, true);
      bool past = got == Got::There && through(o, left);
      // (One in the middle of a room: from its other side.)
      if (!past && g.room_index() == port.room && to_port(port) && go(at(o.x + (left ? -24 : 24), o.y, 14, 40, true), 8, true) == Got::There)
        past = through(o, !left);
      settle();
      if (!past && g.room_index() == port.room) { note("the " + o.name + " of " + r.id + " stays shut"); ports[which].left_over = true; continue; }
      // (Past it in the same room is not yet out of it.)
      went.insert(g.room_index() == port.room ? way + "/door" : way);
      add_port(" through the door of " + r.id);
    }
    if (signature(g) != start) {
      ports[which].left_over = true;
      if (!to_port(port)) return;
      all = plan(options());
    }

    // The ways out.
    note("from " + r.id + " " + std::to_string(port.x) + "," + std::to_string(port.y) + ": " + std::to_string(all.places()) + " places, " + std::to_string(all.exits().size()) + " ways out" + (all.cut_short() ? " (search cut short)" : "") + (all.places() < 2 ? std::string(" (he is ") + player_state_name(g.player().state) + " at " + std::to_string(px(g)) + "," + std::to_string(py(g)) + (held(g) ? ", held)" : ")") : ""));
    for (const Exit& e : all.exits()) {
      if (over()) return;
      Opening o{e.dir_x, e.dir_y, 0, 0};
      const int along = e.dir_x ? e.y : e.x;
      o.from = o.to = along;
      const std::string way = r.id + (e.dir_x < 0 ? "L" : e.dir_x > 0 ? "R" : e.dir_y < 0 ? "T" : "B") + std::to_string(along / 256);
      if (!leads_on(g, r, o) || went.count(way)) continue;
      // From two places it came to nothing, and nothing has changed since.
      const std::string when = ways(port.room) + (closely ? "c" : "");
      if (const auto f = failed.find(way); f != failed.end() && f->second.when == when && f->second.times > 1) { ports[which].left_over = true; continue; }
      if (!to_port(port)) return;
      const Exit want = e;
      const int w = r.pixel_width(), h = r.pixel_height();
      const auto over_it = [=](const Player& p) {
        const int x = fx_floor(p.x), y = fx_floor(p.y);
        if (want.dir_x < 0) return x < 0 && y / 256 == along / 256;
        if (want.dir_x > 0) return x >= w && y / 256 == along / 256;
        if (want.dir_y < 0) return y < 4 && x / 256 == along / 256;
        return y >= h - 28 && x / 256 == along / 256;
      };
      // Over it as himself, the bat or the mist, not while he is still changing:
      // turning back in the hole he only falls down it again. And come back to
      // where he was, he tries it another way: elsewhere along it, or in another shape.
      struct Tried { int along; PlayerState as; };
      std::vector<Tried> tried;
      Got got = Got::No;
      trail.clear();
      for (int attempt = 0; attempt < 4 && !over(); ++attempt) {
        if (attempt && !to_port(port)) return;
        Tried how{};
        const auto steady = [&, tried](const Player& p) {
          if (!over_it(p) || p.state == PlayerState::UnmorphBat || p.state == PlayerState::UnmorphMist) return false;
          const int at_it = want.dir_x ? fx_floor(p.y) : fx_floor(p.x);
          return std::none_of(tried.begin(), tried.end(), [&](const Tried& t) { return t.as == p.state && std::abs(t.along - at_it) < 12; });
        };
        got = Got::No;
        // Up through a hole with speed left, to come out of it in the next room.
        // As much as he can: it takes about 3 px a frame to get over the edge there.
        if (want.dir_y < 0)
          for (const fx fast : {FX(4), FX(3), FX(2)}) {
            got = go([=](const Player& p) { return steady(p) && p.vy < -fast; }, 12);
            if (got != Got::No) break;
            if (!to_port(port)) return;
          }
        if (got == Got::No) got = go(steady, attempt ? 12 : 40);
        if (got == Got::No && attempt) break;
        // Fallen where there is no way on from: again from the door.
        for (int again = 0; again < 2 && got == Got::No && !over(); ++again) {
          if (!to_port(port)) return;
          got = go(again ? Search::Goal(over_it) : Search::Goal(steady), 12, true);
        }
        const uint32_t changes = g.room_changes();
        how = {want.dir_x ? py(g) : px(g), g.player().state};
        if (got == Got::There)  // over the edge: the next frame sees it
          for (int k = 0; k < 30 && !g.in_room_transition() && g.room_changes() == changes; ++k)
            step(want.dir_x < 0 ? BTN_LEFT : want.dir_x > 0 ? BTN_RIGHT : want.dir_y < 0 ? BTN_JUMP : 0);
        if (got == Got::There) arrive(want.dir_y < 0 ? BTN_JUMP : 0);
        else if (got == Got::Away) how = {want.dir_x ? left_at.second : left_at.first, left_as};
        if (got == Got::No || g.room_index() != port.room) break;
        tried.push_back(how);
      }
      if (got == Got::No || g.room_index() == port.room) note("could not get out of " + way + " (" + (got == Got::No ? "no way" : got == Got::There ? "at the edge" : "away") + ") from " + std::to_string(port.x) + "," + std::to_string(port.y) + ", is at " + std::to_string(px(g)) + "," + std::to_string(py(g)) + (got == Got::Away ? "; went" + trail : ""));
      if (got == Got::No || g.room_index() == port.room) {
        ports[which].left_over = true;
        Failed& f = failed[way];
        if (f.when != when) f = {when, 0};
        ++f.times;
        continue;
      }
      went.insert(way);
      add_port(" from " + r.id);
    }
    if (trapdoor_waits(r)) ports[which].left_over = true;  // (its hole may not be in the room's own tiles)
    for (Opening o : openings(r)) {
      const std::string way = r.id + (o.dir_x < 0 ? "L" : o.dir_x > 0 ? "R" : o.dir_y < 0 ? "T" : "B") + std::to_string(o.from / 256);
      if (leads_on(g, r, o) && Reach::known().trim(port.room, o) && !went.count(way)) ports[which].left_over = true;
    }
  }

  // How close to a way out he can get by himself, from wherever he has come
  // into its room, and what is there: for whoever reads the report.
  std::string how_near(int room, const Opening& o) {
    const Room& r = g.world_room(room);
    return how_near(room, o.dir_x < 0 ? 0 : o.dir_x > 0 ? r.pixel_width() : (o.from + o.to) / 2,
                    o.dir_y < 0 ? 0 : o.dir_y > 0 ? r.pixel_height() : std::max(o.from + 20, o.to - 24),
                    "the way out's " + std::to_string(o.from) + "-" + std::to_string(o.to));
  }
  // What it would take: the fewest relics with which the planner gets him over
  // that edge from where he has come in, or else from another way in.
  std::string what_it_takes(int room, const Opening& o, bool as_he_is = false) {
    const Room& r = g.world_room(room);
    return what_it_takes(room, [&r, o](const Player& p) {
      const int x = fx_floor(p.x), y = fx_floor(p.y);
      if (o.dir_x < 0) return x < 0 && y >= o.from - 24 && y <= o.to + 24;
      if (o.dir_x > 0) return x >= r.pixel_width() && y >= o.from - 24 && y <= o.to + 24;
      if (o.dir_y < 0) return y < 4 && x >= o.from - 16 && x <= o.to + 16;
      return y >= r.pixel_height() - 28 && x >= o.from - 16 && x <= o.to + 16;
    }, &o, as_he_is);
  }
  // (as_he_is: only whether what he has now would do; empty if not.)
  std::string what_it_takes(int room, const Search::Goal& over_it, const Opening* o, bool as_he_is = false) {
    const Room& r = g.world_room(room);
    const Relics now = g.relics();
    struct Kit { const char* name; std::vector<int> relics; };
    static const Kit kits[] = {{"what he has", {}}, {"the Leap Stone", {13}}, {"the Leap Stone and the Gravity Boots", {12, 13}}, {"the Soul of Bat", {0}},
                               {"the Form of Mist", {7}}, {"the Form of Mist and the Power of Mist", {7, 8}}, {"the bat, the mist, the Leap Stone and the Gravity Boots", {0, 7, 8, 12, 13}}};
    std::vector<Port> in;
    for (const Port& p : ports) if (p.room == room) in.push_back(p);
    const size_t his = in.size();
    for (Opening w : openings(r)) {
      if (o && w.dir_x == o->dir_x && w.dir_y == o->dir_y && w.from == o->from) continue;
      if (!Reach::known().trim(room, w)) continue;  // emptiness behind the walls
      const int mid = (w.from + w.to) / 2;
      if (w.dir_y >= 0) in.push_back({room, w.dir_x < 0 ? 12 : w.dir_x > 0 ? r.pixel_width() - 12 : mid, w.dir_x ? std::max(w.from + 20, w.to - 24) : r.pixel_height() - 40});
      else in.push_back({room, mid, 24});
    }
    std::string t;
    bool cut = false;
    for (int part = 0; part < 2 && t.empty(); ++part)
      for (const Kit& kit : kits) {
        Relics with = now;
        for (const int n : kit.relics) with.obtain(n);
        for (size_t k = part ? his : 0; k < (part ? in.size() : his) && t.empty(); ++k) {
          put_in(g, room, in[k].x, in[k].y);
          if (!settle() || g.room_index() != room) continue;
          SearchOptions so;
          so.in = &g;
          so.moving = !g.room().solids.empty();
          so.most = so.moving ? 16000 : 40000;
          Search s(g.room(), with, g.player(), so, over_it);
          cut |= s.cut_short();
          if (s.goal() >= 0) t = std::string("with ") + kit.name + ", from " + std::to_string(in[k].x) + "," + std::to_string(in[k].y) + (part ? " (another way in, " + Reach::known().how(g, room, in[k].x, in[k].y) + ")" : "");
        }
        if (!t.empty() || as_he_is) break;
      }
    if (as_he_is) return t;
    // Still nothing: with everything in the castle that opens standing open.
    // Then it's something he comes to elsewhere, and not the room's own walls.
    if (t.empty()) {
      const SaveData mine = g.make_save();
      trying = true;
      open_everything(g);
      const int ox = !o ? 0 : o->dir_x < 0 ? 0 : o->dir_x > 0 ? r.pixel_width() - 1 : (o->from + o->to) / 2;
      const int oy = !o ? 0 : o->dir_y < 0 ? 0 : o->dir_y > 0 ? r.pixel_height() - 1 : std::max(o->from + 20, o->to - 24);
      int best = 1 << 30;
      std::string in_the_way;
      for (size_t k = 0; k < in.size() && t.empty(); ++k) {
        put_in(g, room, in[k].x, in[k].y);
        if (!settle() || g.room_index() != room) continue;
        if (o) {  // (what stands by the way out is only there, and open, once it has been in the picture)
          const int x = px(g), y = py(g);
          g.place_player(std::clamp(ox, 40, std::max(40, r.pixel_width() - 40)), std::clamp(oy, 40, std::max(40, r.pixel_height() - 40)));
          for (int n = 0; n < 40 && g.room_index() == room; ++n) g.step(InputFrame{});
          if (g.room_index() != room) { put_in(g, room, in[k].x, in[k].y); if (!settle() || g.room_index() != room) continue; }
          else { g.place_player(x, y); settle(); }
        }
        SearchOptions so;
        so.in = &g;
        so.moving = !g.room().solids.empty();
        so.most = so.moving ? 16000 : 40000;
        const Search s(g.room(), g.relics(), g.player(), so, over_it);
        cut |= s.cut_short();
        for (int n = 0; o && n < s.places(); ++n) {
          const int x = fx_floor(s.place(n).x), y = fx_floor(s.place(n).y), d = std::abs(x - ox) + std::abs(y - oy);
          if (d >= best) continue;
          best = d;
          in_the_way = "; then he gets as near as " + std::to_string(x) + "," + std::to_string(y) + ", and between there and the way out " + between(g.room(), x, y, ox, oy);
        }
        if (s.goal() >= 0) t = "every relic, and something that opens elsewhere, from " + std::to_string(in[k].x) + "," + std::to_string(in[k].y) + (k >= his ? " (another way in)" : "");
      }
      g.apply_save(mine);
      g.set_relics(now);
      g.step(InputFrame{});
      trying = false;
      if (t.empty() && !cut) return "what it takes: nothing found, even with every relic and all that opens standing open" + in_the_way;
    }
    if (t.empty()) t = cut ? "nothing found, but not everything was looked at" : "not even with all of them, as the room stands now";
    return "what it takes: " + t;
  }
  // What stands in a straight line, at his middle, his head and his feet.
  static std::string between(const Room& r, int x, int y, int ox, int oy) {
    std::string t;
    for (const auto& [name, dy] : {std::pair<const char*, int>{"at his middle", 0}, {"at his head", -20}, {"at his feet", 22}}) {
      const int n = std::max({1, std::abs(ox - x), std::abs(oy - y)});
      int from = -1;
      for (int k = 0; k <= n + 1; ++k) {
        const bool shut = k <= n && (classify(r, x + (ox - x) * k / n, y + dy + (oy - y) * k / n).effects & fx_bits::BLOCK);
        if (shut && from < 0) from = k;
        if (shut || from < 0) continue;
        t += (t.empty() ? "it is shut " : ", ") + std::string(name) + " from " + std::to_string(x + (ox - x) * from / n) + "," + std::to_string(y + dy + (oy - y) * from / n) + " for " + std::to_string(k - from);
        from = -1;
      }
    }
    return t.empty() ? "nothing is shut" : t;
  }
  std::string how_near(int room, int ox, int oy, const std::string& what) {
    const Room& r = g.world_room(room);
    int best = 1 << 30, bx = 0, by = 0, places = 0;
    std::string from;
    for (const Port& p : std::vector<Port>(ports)) {
      if (p.room != room || !to_port(p)) continue;
      const Search s = plan(options());
      places += s.places();
      from += (from.empty() ? "" : " and ") + std::to_string(p.x) + "," + std::to_string(p.y);
      for (int k = 0; k < s.places(); ++k) {
        const int x = fx_floor(s.place(k).x), y = fx_floor(s.place(k).y), d = std::abs(x - ox) + std::abs(y - oy);
        if (d < best) { best = d; bx = x; by = y; }
      }
    }
    std::string t = "from " + from + " he gets as near as " + std::to_string(bx) + "," + std::to_string(by) + " of " + what +
                    " (" + std::to_string(places) + " places)";
    std::string things;
    for (const Room::Object& n : r.objects)
      if (n.mode != 0x8000 && n.name != "breakable" && std::abs(n.x - bx) < 100 && std::abs(n.y - by) < 100) things += (things.empty() ? "" : ", ") + n.name;
    if (!things.empty()) t += ", by " + things;
    return t;
  }

  // The entrance's trapdoor while it is still floor: it opens with the Soul of Bat.
  bool trapdoor_waits(const Room& r) const {
    const Mechanisms& m = g.mechanisms();
    return !m.trapdoor_open && !g.castle_flags().trapdoor && !(m.trapdoor_for_bat && g.relics().has(0)) &&
           std::any_of(r.objects.begin(), r.objects.end(), [](const Room::Object& o) { return o.name == "trapdoor"; });
  }

  // The room beyond an opening, by the map; -1: another area's, or not known.
  int beyond(int room, const Opening& o) const {
    const Room& r = g.world_room(room);
    const int mid = (o.from + o.to) / 2;
    const int x = r.map_x * 256 + (o.dir_x < 0 ? -1 : o.dir_x > 0 ? r.pixel_width() : mid);
    const int y = r.map_y * 256 + (o.dir_y < 0 ? -1 : o.dir_y > 0 ? r.pixel_height() : mid);
    for (int k = 0; k < g.room_count(); ++k) {
      const Room& n = g.world_room(k);
      if (k == room || !n.has_map || n.stage != r.stage) continue;
      const int nx = x - n.map_x * 256, ny = y - n.map_y * 256;
      if (nx >= 0 && ny >= 0 && nx < n.pixel_width() && ny < n.pixel_height()) return k;
    }
    return -1;
  }
  // Whether a slow look at a room can bring anything new: a room not seen
  // yet, or something still lying there.
  bool worth_a_closer_look(const Port& p) const {
    const Room& r = g.world_room(p.room);
    for (Opening o : openings(r)) {
      const std::string way = r.id + (o.dir_x < 0 ? "L" : o.dir_x > 0 ? "R" : o.dir_y < 0 ? "T" : "B") + std::to_string(o.from / 256);
      if (went.count(way) || !leads_on(g, r, o) || !Reach::known().trim(p.room, o)) continue;
      if (const int n = beyond(p.room, o); n < 0 || !rooms.count(n)) return true;
    }
    for (size_t i = 0; i < r.objects.size(); ++i) {
      const Room::Object& o = r.objects[i];
      if (o.name == "relic_orb" ? !g.relics().has(o.params) : o.name == "persistent_item_drop" && !given.count(r.id + ":" + std::to_string(i))) return true;
      if ((o.name == "red_door" || o.name == "sealed_door") && o.mode != 0x8000 &&
          !went.count(r.id + (o.x < r.pixel_width() / 2 ? "L" : "R") + std::to_string(o.y / 256)) &&
          !went.count(r.id + (o.x < r.pixel_width() / 2 ? "L" : "R") + std::to_string(o.y / 256) + "/door")) return true;
    }
    return false;
  }

  // Stuck: over the nearest edge he couldn't get to, into a room he hasn't
  // seen; or failing that, onto a relic he couldn't reach.
  std::set<std::string> helped;
  std::set<std::string> weighed{};
  bool help() {
    if (done.helps >= 60) return false;
    // First where what he has would do, and only the test player is at a loss:
    // so the relics come to him in their order, and a place that wants one he
    // hasn't got yet is left for when nothing else is to be done.
    for (const bool easy : {true, false})
    for (const Port& p : std::vector<Port>(ports)) {
      const Room r = g.world_room(p.room);
      std::vector<Opening> outs = openings(r);
      // (Two in the same wall of a map square count as one way: the lower one, by the floor, first.)
      std::stable_sort(outs.begin(), outs.end(), [](const Opening& a, const Opening& b) { return a.dir_x && a.dir_x == b.dir_x && a.from / 256 == b.from / 256 && a.to > b.to; });
      for (Opening o : outs) {
        const std::string way = r.id + (o.dir_x < 0 ? "L" : o.dir_x > 0 ? "R" : o.dir_y < 0 ? "T" : "B") + std::to_string(o.from / 256);
        if (went.count(way) || !leads_on(g, r, o) || !Reach::known().trim(p.room, o) || helped.count(way)) continue;
        if (easy && !(o.dir_y > 0 && trapdoor_waits(r))) {
          const std::string as = way + "/" + std::to_string(g.relics().found) + "/" + ways(p.room);
          if (over()) return false;
          if (!weighed.insert(as).second || what_it_takes(p.room, o, true).empty()) continue;
        }
        helped.insert(way);
        if (o.dir_y > 0 && trapdoor_waits(r)) { helped.erase(way); continue; }  // not a way yet: he is not put through it
        if (!to_port(p)) continue;
        const std::string near = how_near(p.room, o) + "; " + what_it_takes(p.room, o);
        if (!to_port(p)) continue;
        const int along = o.dir_x ? std::min(o.to - 24, o.from + 200) : (o.from + o.to) / 2;
        if (o.dir_x < 0) open_gear_door(g);
        const uint32_t changes = g.room_changes();
        for (int k = 0; k < 60 && g.room_changes() == changes && !g.in_room_transition(); ++k) {
          if (o.dir_x) g.place_player(o.dir_x < 0 ? 24 - k * 2 : r.pixel_width() - 24 + k * 2, along);
          else g.place_player(along, o.dir_y < 0 ? 20 - k : r.pixel_height() - 56 + k * 2);
          step(o.dir_x < 0 ? BTN_LEFT : o.dir_x > 0 ? BTN_RIGHT : 0);
        }
        if (o.dir_y < 0) {  // as if he had come up with a jump, not left hanging in the hole
          for (int k = 0; k < 200 && g.in_room_transition(); ++k) step(BTN_JUMP);
          g.mutable_player().vy = -phys::JUMP_VELOCITY;
          arrive(BTN_JUMP);
        } else settle();
        if (g.room_index() == p.room || rooms.count(g.room_index())) continue;
        const std::string side = o.dir_x < 0 ? "left" : o.dir_x > 0 ? "right" : o.dir_y < 0 ? "top" : "bottom";
        ++done.helps;
        story("HELP: found no way by himself out of " + r.id + " at the " + side + "; set down in " + where());
        note(near);
        tell({Finding::Look, "route", r.id, o.dir_x < 0 ? 4 : o.dir_x > 0 ? r.pixel_width() - 4 : along, o.dir_x ? along : o.dir_y < 0 ? 4 : r.pixel_height() - 4, 1,
              "the test player found no way of its own out at the " + side + " with the relics it had: " + near});
        add_port(" (helped)");
        return true;
      }
      // The doors between areas that he couldn't get to.
      for (const Room::Object& o : r.objects) {
        if ((o.name != "red_door" && o.name != "sealed_door") || o.mode == 0x8000) continue;
        const bool left = o.x < r.pixel_width() / 2;
        const std::string way = r.id + (left ? "L" : "R") + std::to_string(o.y / 256);
        if (went.count(way) || went.count(way + "/door") || helped.count(way + "door")) continue;
        const auto at_it = [&o](const Player& q) { return std::abs(fx_floor(q.x) - o.x) < 40 && std::abs(fx_floor(q.y) - o.y) < 50; };
        if (easy && (!weighed.insert(way + "door/" + std::to_string(g.relics().found) + "/" + ways(p.room)).second || what_it_takes(p.room, at_it, nullptr, true).empty())) continue;
        helped.insert(way + "door");
        if (!to_port(p)) continue;
        std::string near = how_near(p.room, o.x, o.y, "the door at " + std::to_string(o.x) + "," + std::to_string(o.y));
        near += "; " + what_it_takes(p.room, at_it, nullptr);
        if (!to_port(p)) continue;
        g.place_player(o.x + (left ? 28 : -28), o.y);
        const bool past = through(o, left);
        settle();
        if (past && g.room_index() == p.room) { went.insert(way + "/door"); add_port(" (helped past a door)"); ++done.helps; story("HELP: found no way by himself to the door in " + r.id + "; set down before it, and past it"); note(near); return true; }
        if (g.room_index() == p.room) { note("the " + o.name + " of " + r.id + " stays shut even from close by"); continue; }
        went.insert(way);
        if (rooms.count(g.room_index())) continue;
        ++done.helps;
        story("HELP: found no way by himself to the door in " + r.id + "; set down before it, and through it into " + where());
        note(near);
        tell({Finding::Look, "route", r.id, o.x, o.y, 1, "the test player found no way of its own to this door with the relics it had: " + near});
        add_port(" (helped)");
        return true;
      }
    }
    for (const Port& p : std::vector<Port>(ports)) {
      const Room r = g.world_room(p.room);
      for (size_t i = 0; i < r.objects.size(); ++i) {
        const Room::Object& o = r.objects[i];
        const std::string key = r.id + ":" + std::to_string(i);
        if (!(o.name == "relic_orb" ? !g.relics().has(o.params) : o.name == "persistent_item_drop" && !given.count(key)) || !helped.insert(key).second) continue;
        const std::string takes = o.name == "relic_orb" ? what_it_takes(p.room, at(o.x, o.y - 8, 8, 20), nullptr) : "";
        if (!to_port(p)) continue;
        const uint32_t before = g.relics().found;
        g.place_player(o.x, o.y - 8);
        for (int k = 0; k < 60; ++k) {
          for (const Enemy& e : g.enemies()) if (e.object == int(i) && !e.gone) g.place_player(fx_floor(e.x), fx_floor(e.y) - 4);
          step();
        }
        settle();
        if (g.make_save().taken.count(key)) given.insert(key);
        if (o.name != "relic_orb") continue;  // (an item: nothing hangs on it by itself)
        if (g.relics().found == before) continue;
        ++done.helps;
        story("HELP: could not reach the " + relic_name(o.params) + " in " + r.id + "; it was put into his hands");
        note(takes);
        tell({Finding::Look, "route", r.id, o.x, o.y, 1, "the test player could not reach the " + relic_name(o.params) + " with the relics it had: " + takes});
        return true;
      }
    }
    return false;
  }

  void look_over(size_t which) {
    const std::string id = g.world_room(ports[which].room).id;
    const auto t = std::chrono::steady_clock::now();
    explore(which);
    spent[id] += std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
  }

  // The end: up to the throne, through Richter's fight, and into the light.
  // Last of all, so that the rest of the castle has been seen by then.
  void finale() {
    if (done.finished || g.castle_flags().has(UpperFlag::SavedRichter)) return;
    int throne = -1;
    for (int k = 0; k < g.room_count() && throne < 0; ++k)
      for (const Room::Object& o : g.world_room(k).objects)
        if (o.name == "richter_fight_trigger") throne = k;
    if (throne < 0) {  // (straight in, from wherever he came to it)
      for (size_t k = 0; k < ports.size(); ++k)
        if (g.world_room(ports[k].room).stage == "bo6") { look_over(k); break; }
      return;
    }
    if (!rooms.count(throne)) { story(std::string("The throne room's stairs were never reached") + (out_of_time ? ": the time for looking about was up" : "")); return; }
    if (std::find(g.status().equipment.begin(), g.status().equipment.end(), item::HOLY_GLASSES) == g.status().equipment.end()) story("He goes to the throne without the Holy Glasses");
    const auto before_it = [](const Player& p) { const int x = fx_floor(p.x), y = fx_floor(p.y); return x >= 964 && x < 1030 && y >= 768 && y < 1024; };
    const auto in_the_fight = [&] { return g.world_room(g.room_index()).stage == "bo6"; };
    std::string from;
    for (const bool slow : {false, true}) {
      closely = slow;
      for (const Port& p : std::vector<Port>(ports)) {
        if (p.room != throne || in_the_fight() || over()) continue;
        if (to_port(p) && go(before_it, 8, true) != Got::No) {
          for (int k = 0; k < 400 && !in_the_fight() && !(k > 60 && !g.in_room_transition()); ++k) step();
          from = std::to_string(p.x) + "," + std::to_string(p.y);
        }
      }
      if (in_the_fight()) break;
    }
    closely = false;
    if (!in_the_fight()) {
      put_in(g, throne, 1060, RichterScene::kThroneY);
      for (int k = 0; k < 400 && !in_the_fight(); ++k) step(g.in_room_transition() ? 0 : BTN_LEFT);
      if (!in_the_fight()) { story("The throne room lets nobody in"); return; }
      ++done.helps;
      story("HELP: found no way by himself up to the throne; set down before it");
    } else story("Up to the throne by himself, from " + from);
    settle(6000);
    look_over(size_t(add_port(" (the throne)")));
    // Into the light: looking up where Richter sat.
    if (done.finished || g.room_index() != throne) return;
    if (go(at(RichterScene::kThroneX, RichterScene::kThroneY, 3, 3, true), 12, true) == Got::There)
      for (int k = 0; k < 600 && !done.finished; ++k) step(k % 60 < 40 ? BTN_UP : 0);
  }

  void run(int from) {
    if (from >= 0) g.enter_room(from);
    seen_relics = g.relics().found;
    settle(6000);
    add_port(" (the start)");
    story("A new game, in " + where());
    // (Richter waits until the rest of the castle has been seen: finale().)
    const auto later = [&](const Port& p) { return g.world_room(p.room).stage == "bo6"; };
    while (!over()) {
      int next = -1;
      for (size_t k = 0; k < ports.size() && next < 0; ++k) if (!ports[k].times && !later(ports[k])) next = int(k);
      for (size_t k = 0; k < ports.size() && next < 0; ++k)
        if (ports[k].left_over && !later(ports[k]) && ports[k].tried != ways(ports[k].room) && ports[k].times < 40) next = int(k);
      if (next < 0) {
        for (size_t k = 0; k < ports.size() && next < 0; ++k)
          if (ports[k].left_over && !later(ports[k]) && ports[k].looked_close != std::to_string(movers(g) & kMoves) && worth_a_closer_look(ports[k])) next = int(k);
        if (next < 0) {
          if (!help()) break;
          continue;
        }
        ports[size_t(next)].looked_close = std::to_string(movers(g) & kMoves);
        closely = true;
        const size_t went_by = went.size() + given.size();
        look_over(size_t(next));
        closely = false;
        if (went.size() + given.size() != went_by) note("(found by a closer look)");
        continue;
      }
      look_over(size_t(next));
    }
    out_of_time = time_up();
    end = std::max(end, std::chrono::steady_clock::now()) + std::chrono::minutes(speed.quick ? 2 : 8);
    finale();
    done.rooms = int(rooms.size());
  }
};

std::string Route::area_of(const std::string& s) { return s.empty() ? "room" : area_name(s); }

}  // namespace

std::map<std::string, int>& route_crashes() {
  static std::map<std::string, int> rooms;
  return rooms;
}

RouteResult play_route(Game& g, const Speed& s, const std::string& notes, const Tell& tell, int from_room) {
  Route r{g, s, tell, {}, {}, {}, {}, {}, {}, {}, {}};
  r.most_places = s.quick ? 15000 : 40000;
  if (!notes.empty()) r.notes.open(notes + ".txt");
  r.end = std::chrono::steady_clock::now() + std::chrono::minutes(s.quick ? 11 : 60);
  r.run(from_room >= 0 ? from_room : g.room_index());
  const RouteResult& d = r.done;
  if (!r.strays.empty()) {
    std::string t = "off his plan with nothing in the way:";
    for (const auto& [id, how] : r.strays) t += " " + id + " " + std::to_string(how.first) + " (first at " + how.second + ")";
    r.note(t);
  }
  {
    std::vector<std::pair<double, std::string>> most;
    double all = 0;
    for (const auto& [id, t] : r.spent) { most.push_back({t, id}); all += t; }
    std::sort(most.rbegin(), most.rend());
    std::string t = "real time: " + std::to_string(int(all)) + " s looking about, " + std::to_string(int(r.searching)) + " s of it working ways out; most in";
    for (size_t k = 0; k < most.size() && k < 12; ++k) t += " " + most[k].second + " " + std::to_string(int(most[k].first));
    r.note(t);
  }
  const uint32_t sec = d.frames / 60;
  r.story((d.finished ? "Reached the way into the reversed castle: " : r.time_up() ? "Time was up before the end: " : "Did not reach the way into the reversed castle: ") +
          std::to_string(d.rooms) + " rooms, " + std::to_string(d.relics) + " relics, " + std::to_string(d.helps) + " times helped, " +
          std::to_string(d.blows) + " killing blows given, enemies cleared off his way " + std::to_string(d.cleared) + " times, " + std::to_string(sec / 60) + " minutes of play. His health never ran out: the test player kept it full.");
  return d;
}

}  // namespace rq::play
