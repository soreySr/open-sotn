// See map_check.h.
#include "requiem/map_check.h"

#include <algorithm>
#include <set>
#include <utility>

#include "requiem/collision.h"
#include "requiem/game.h"
#include "requiem/save.h"

namespace rq {

namespace {

using Square = std::pair<int, int>;

std::string at(const Room& r, Square s) {
  return r.id + " square " + std::to_string(s.first) + "," + std::to_string(s.second);
}

// Room for Alucard standing or hanging with his middle at x, y.
bool open_space(const Room& r, int x, int y) {
  for (int dy = -20; dy <= 20; dy += 10)
    for (int dx = -6; dx <= 6; dx += 6) {
      if (y + dy < 0 || y + dy >= r.pixel_height() || x + dx < 0 || x + dx >= r.pixel_width()) return false;
      if (classify(r, x + dx, y + dy).effects & fx_bits::BLOCK) return false;
    }
  return true;
}

// Everything marked on the castle's map.
std::set<Square> marked(const CastleMap& m) {
  std::set<Square> s;
  for (int y = 0; y < CastleMap::kSize; ++y)
    for (int x = 0; x < CastleMap::kSize; ++x)
      if (m.explored(x, y)) s.insert({x, y});
  return s;
}

bool drawn(const CastleMapData& d, Square s) {
  for (int k = 0; k < 25; ++k)
    if (d.pixel(s.first * 4 + k % 5, s.second * 4 + k / 5)) return true;
  return false;
}

}  // namespace

MapCheck check_map(Game& game, const std::string& save_dir) {
  MapCheck out;
  CastleMap all;
  std::set<Square> castle;
  for (int i = 0; i < game.room_count(); ++i) {
    const Room r = game.world_room(i);
    ++out.rooms;
    if (!r.has_map) { ++out.hidden; continue; }
    bool off = false;
    for (int sy = 0; sy < r.pixel_height() / 256; ++sy)
      for (int sx = 0; sx < r.pixel_width() / 256; ++sx) {
        const Square here{r.map_x + sx, r.map_y + sy};
        // The middle first, then the rest of the square.
        std::vector<Square> places;
        for (int y = 24; y < 256; y += 16)
          for (int x = 8; x < 256; x += 16)
            if (open_space(r, sx * 256 + x, sy * 256 + y)) places.push_back({x, y});
        std::sort(places.begin(), places.end(), [](Square a, Square b) {
          const auto far = [](Square p) { return std::abs(p.first - 128) + std::abs(p.second - 128); };
          return std::pair(far(a), a) < std::pair(far(b), b);
        });
        bool seen = places.empty();
        if (seen) out.notes.push_back(at(r, here) + ": no open space");
        for (size_t k = 0; k < places.size() && k < 8 && !seen && !off; ++k) {
          game.enter_room(i);
          game.place_player(sx * 256 + places[k].first, sy * 256 + places[k].second);
          game.step(InputFrame{});
          off = game.off_map();
          const int px = fx_floor(game.player().x), py = fx_floor(game.player().y);
          if (px < 0 || py < 0 || px / 256 != sx || py / 256 != sy) continue;  // moved out by the room itself
          const CastleMap& m = game.castle_map();
          const std::set<Square> on = marked(m);
          size_t pages = 0;
          for (const auto& [stage, squares] : m.pages) pages += squares.size();
          if (off) {
            if (!on.empty() || pages) out.faults.push_back(at(r, here) + ": marked, though off the map");
            break;
          }
          const auto page = m.pages.find(r.stage);
          if (game.own_map()) {
            if (page == m.pages.end() || !page->second.count(here) || pages != 1 || !on.empty()) {
              out.faults.push_back(at(r, here) + ": not marked alone on its stage's page");
              break;
            }
            all.pages[r.stage].insert(here);
          } else {
            if (on != std::set<Square>{here} || pages || m.squares != 1) {
              out.faults.push_back(at(r, here) + ": not marked alone on the castle's map");
              break;
            }
            all.explore(here.first, here.second);
            castle.insert(here);
          }
          seen = true;
          const auto* d = game.castle_map_data();
          if (d && !game.own_map() && !drawn(*d, here)) out.notes.push_back(at(r, here) + ": nothing drawn there");
        }
        if (!seen && !off) out.faults.push_back(at(r, here) + ": could not be marked");
      }
    out.hidden += off;
  }
  out.squares = int(castle.size());
  for (const auto& [stage, squares] : all.pages) out.page_squares += int(squares.size());

  // Saved, read back from the file and loaded, in every room.
  if (!game.room_count()) return out;
  game.enter_room(0);
  SaveData data = game.make_save();
  data.map = all;
  for (int i = 0; i < game.room_count(); ++i) {
    const Room& r = game.world_room(i);
    data.room = r.id;
    data.x = r.spawn_tx * 16 + 8;
    data.y = r.spawn_ty * 16 + 8;
    if (r.save_room) { data.x = SaveCoffin::kLoadX; data.y = SaveCoffin::kLoadY; }
    std::string error;
    if (SaveStore store(save_dir); !store.write(0, data, error)) {
      out.faults.push_back("cannot save: " + error);
      return out;
    }
    SaveStore later(save_dir);
    later.scan();
    if (!later.get(0)) {
      out.faults.push_back(r.id + ": its save cannot be read back");
      continue;
    }
    game.apply_save(*later.get(0));
    for (int f = 0; f < 3; ++f) game.step(InputFrame{});
    const CastleMap& m = game.castle_map();
    bool whole = game.room().stage == r.stage && m.squares == int(marked(m).size()) &&
                 game.status().rooms == m.squares;
    for (const Square& s : castle) whole &= m.explored(s.first, s.second);
    for (const auto& [stage, squares] : all.pages) {
      const auto page = m.pages.find(stage);
      whole &= page != m.pages.end() &&
               std::includes(page->second.begin(), page->second.end(), squares.begin(), squares.end());
    }
    if (!whole) out.faults.push_back(r.id + ": loaded there, the map is not what was saved");
    ++out.loads;
  }
  return out;
}

}  // namespace rq
