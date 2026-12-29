// The camera and the doors, room by room (check.h). Alucard is carried
// through every place his body fits and that hangs together with a way in or
// something to reach, at four pixels a frame, with the room's own locks,
// lifts and doors at work, and the picture is watched all the way.
#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>

#include "check.h"
#include "planner.h"
#include "requiem/collision.h"

namespace rq::play {

namespace {

constexpr int PACE = 4;

struct Grid {
  int cell, w, h;
  std::vector<uint8_t> fits, seen;
  Grid(const Room& r, int c) : cell(c), w(r.pixel_width() / c), h(r.pixel_height() / c), fits(size_t(w * h)), seen(size_t(w * h)) {
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) fits[size_t(y * w + x)] = body_fits(r, px(x), px(y), true);
  }
  int px(int n) const { return n * cell + cell / 2; }
  bool ok(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h && fits[size_t(y * w + x)]; }
};

// Where he can come from, and what lies in the room for him.
std::vector<std::pair<int, int>> starts(const Room& r) {
  std::vector<std::pair<int, int>> s;
  s.push_back({r.spawn_tx * 16 + 8, r.spawn_ty * 16 + 8});
  for (const Opening& o : openings(r)) {
    const int along = o.dir_x ? std::max(o.to - 24, o.from + 24) : (o.from + o.to) / 2;
    if (o.dir_x) s.push_back({o.dir_x < 0 ? 24 : r.pixel_width() - 24, along});
    else s.push_back({along, o.dir_y < 0 ? 40 : r.pixel_height() - 56});
  }
  for (const Room::Object& o : r.objects)
    if (o.name == "relic_orb" || o.name == "persistent_item_drop") s.push_back({o.x, o.y});
  return s;
}

// Watches the picture, a frame at a time.
struct Watch {
  const Tell& tell;
  std::string shape;
  int off = 0;               // frames he has been out of the picture
  int vx = 0, vy = 0;
  bool primed = false;
  std::array<int, 4> area{};  // the locks' area, and frames since it changed
  int since = 999;
  int hx = 0, hy = 0;  // where he was
  std::set<std::string> said;
  int faults = 0;

  void say(Finding::Kind k, const Game& g, const std::string& text) {
    // One of each kind for each place of a screen's quarter.
    const std::string key = text.substr(0, 24) + std::to_string(px(g) / 128) + "," + std::to_string(py(g) / 128);
    if (!said.insert(key).second) return;
    if (k == Finding::Fault) ++faults;
    tell({k, "camera", g.room().id, px(g), py(g), 1, text + " (" + shape + " picture)"});
  }

  void frame(const Game& g) {
    if (held(g) || g.save_coffin().step() > SaveCoffin::Idle) { primed = false; off = 0; return; }
    const int x = px(g) - g.view_x(), y = py(g) - g.camera_y();
    const Room& r = g.room();
    const bool out = x < 0 || x >= g.view_width() || y < -8 || y >= SCREEN_H + 8;
    off = out ? off + 1 : 0;
    if (off == 12) say(Finding::Fault, g, "Alucard is out of the picture and the camera doesn't come after him");
    const int over = r.pixel_width() - g.view_width();
    if (over >= 0 && (g.view_x() < 0 || g.view_x() > over)) say(Finding::Fault, g, "the picture shows beyond the room's side");
    if (g.camera_y() < 0 || g.camera_y() > std::max(0, r.pixel_height() - SCREEN_H) + 16)
      say(Finding::Fault, g, "the picture shows beyond the room's top or bottom");
    since = g.camera_area() == area ? since + 1 : 0;
    area = g.camera_area();
    // (A lock moves the view a little way, then sets it: worth a look only.)
    // Nor is it a jump when he was moved that far himself.
    const int by_x = std::abs(g.view_x() - vx) - std::abs(px(g) - hx), by_y = std::abs(g.camera_y() - vy) - std::abs(py(g) - hy);
    hx = px(g);
    hy = py(g);
    // (The original's own: the Lesser Demon's arena in lib_00 takes hold at once.)
    if (primed && (by_x > 24 || by_y > 24) && !(since < 20 && r.id == "lib_00"))
      say(since < 20 ? Finding::Look : Finding::Fault, g, std::string(since < 20 ? "at a camera lock " : "") + "the picture jumps " + std::to_string(std::max(std::abs(g.view_x() - vx), std::abs(g.camera_y() - vy))) + " px in one frame");
    vx = g.view_x();
    vy = g.camera_y();
    primed = true;
  }
};

struct Tour {
  Game& g;
  Grid& grid;
  Watch& watch;
  int room;
  bool all_open;
  int budget;
  int left_by = 0;
  int visited = 0;

  // One frame with him at x, y. False: the game took him elsewhere.
  bool at(int x, int y) {
    if (--budget < 0) return false;
    keep_alive(g);
    g.clear_enemies();
    g.place_player(x, y);
    g.step(InputFrame{});
    note_sounds(g);
    if (g.room_index() != room || g.in_room_transition()) return false;
    watch.frame(g);
    return true;
  }
  bool carry(int x0, int y0, int x1, int y1) {
    const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0)) / PACE;
    for (int k = 1; k <= n; ++k) {
      if (!at(x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n)) return false;
      if (held(g) && !wait_free(g)) return false;
      if (g.room_index() != room) return false;
    }
    return true;
  }
  // Through everything that hangs together with cell x, y, there and back.
  void walk(int x, int y) {
    struct Step { int x, y, dir; };
    std::vector<Step> way{{x, y, 0}};
    grid.seen[size_t(y * grid.w + x)] = 1;
    set_down(g, room, grid.px(x), grid.px(y), all_open);
    watch.primed = false;
    constexpr int DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1};
    while (!way.empty() && budget > 0) {
      Step& s = way.back();
      int nx, ny;
      bool back = false;
      if (s.dir < 4) {
        nx = s.x + DX[s.dir];
        ny = s.y + DY[s.dir];
        ++s.dir;
        if (!grid.ok(nx, ny) || grid.seen[size_t(ny * grid.w + nx)]) continue;
        // (What stands in the way just now: a shut door, a fight's walls.)
        if (!body_fits(g.room(), grid.px(nx), grid.px(ny), true)) continue;
        grid.seen[size_t(ny * grid.w + nx)] = 1;
      } else {
        way.pop_back();
        if (way.empty()) break;
        nx = way.back().x;
        ny = way.back().y;
        back = true;
      }
      ++visited;
      const Step from = back ? Step{fx_floor(g.player().x) / grid.cell, fx_floor(g.player().y) / grid.cell, 0} : way.back();
      if (!carry(grid.px(from.x), grid.px(from.y), grid.px(nx), grid.px(ny))) {
        ++left_by;
        set_down(g, room, grid.px(nx), grid.px(ny), all_open);
        watch.primed = false;
        watch.off = 0;
      }
      if (!back) way.push_back({nx, ny, 0});
    }
  }
};

}  // namespace

void check_camera(Game& g, int room, const Speed& speed, const Tell& tell) {
  start_fresh(g);
  const Room r = g.world_room(room);
  struct Shape { Aspect a; const char* name; };
  std::vector<Shape> shapes{{DEFAULT_ASPECT, "wide"}};
  if (!speed.quick) {
    shapes.push_back({Aspect{0, 0}, "original"});
    shapes.push_back({Aspect{4, 3}, "4:3"});
    shapes.push_back({Aspect{21, 9}, "21:9"});
  }
  int places = 0, faults = 0;
  for (const Shape& s : shapes)
    for (const bool all_open : {false, true}) {
      g.set_aspect(s.a);
      Grid grid(r, speed.quick ? 32 : 16);
      Watch watch{tell, s.name};
      Tour tour{g, grid, watch, room, all_open, speed.quick ? 40000 : 200000};
      for (const auto& [sx, sy] : starts(r)) {
        // The nearest cell he fits in.
        int bx = -1, by = 0, how = 1 << 30;
        for (int y = 0; y < grid.h; ++y)
          for (int x = 0; x < grid.w; ++x) {
            const int d = std::abs(grid.px(x) - sx) + std::abs(grid.px(y) - sy);
            if (grid.ok(x, y) && d < how) { how = d; bx = x; by = y; }
          }
        if (bx < 0 || how > 64 || grid.seen[size_t(by * grid.w + bx)]) continue;
        tour.walk(bx, by);
      }
      if (tour.budget <= 0) tell({Finding::Missed, "camera", r.id, 0, 0, 1, std::string("the walk was stopped before the end (") + s.name + " picture)"});
      places += tour.visited;
      faults += watch.faults;
    }
  g.set_aspect(DEFAULT_ASPECT);
  if (!faults) tell({Finding::Done, "camera", r.id, 0, 0, places, ""});
}

// Whether the hole goes on past the edge at x, in the room that lies there
// (true where another stage or a boss's room does: its own table says where).
static bool goes_on(const Game& g, const Room& r, const Opening& o, int x) {
  const int wx = r.map_x * 256 + x, wy = r.map_y * 256 + (o.dir_y < 0 ? -1 : r.pixel_height());
  for (int k = 0; k < g.room_count(); ++k) {
    const Room& n = g.world_room(k);
    if (!n.has_map || n.stage != r.stage || n.id == r.id) continue;
    const int nx = wx - n.map_x * 256, ny = wy - n.map_y * 256;
    if (nx < 0 || ny < 0 || nx >= n.pixel_width() || ny >= n.pixel_height()) continue;
    for (int dx = -8; dx <= 8; dx += 8)
      if (classify(n, nx + dx, o.dir_y < 0 ? n.pixel_height() - 8 : 8).effects & fx_bits::BLOCK) return false;
    return true;
  }
  return true;
}

// Where on a side opening he would come out free in the room beyond; -1:
// the other room has solid rock all along it. Where that room isn't known
// (another stage's), `along` as it was.
static int free_beyond(const Game& g, const Room& r, const Opening& o, int along) {
  const int wx = r.map_x * 256 + (o.dir_x < 0 ? -1 : r.pixel_width());
  bool known = false;
  int best = -1;
  for (int y = o.from + 24; y <= std::max(o.from + 24, o.to - 24); y += 4) {
    const int wy = r.map_y * 256 + y;
    for (int k = 0; k < g.room_count(); ++k) {
      const Room& n = g.world_room(k);
      if (!n.has_map || n.stage != r.stage || n.id == r.id) continue;
      const int nx = wx - n.map_x * 256, ny = wy - n.map_y * 256;
      if (nx < 0 || ny < 0 || nx >= n.pixel_width() || ny >= n.pixel_height()) continue;
      known = true;
      if (body_fits(n, std::clamp(nx, 8, n.pixel_width() - 9), std::clamp(ny, 24, n.pixel_height() - 25), true) &&
          (best < 0 || std::abs(y - along) < std::abs(best - along)))
        best = y;
    }
  }
  return known ? best : along;
}

Walks::Walks(Game& g, int room) {
  const Room r = g.world_room(room);
  Relics all;
  for (int n = 0; n < 30; ++n) all.obtain(n);
  const auto from_here = [&] {
    wait_free(g, 300);
    for (int k = 0; k < 60 && g.room_index() == room && !g.player().contact.ground; ++k) { keep_alive(g); g.clear_enemies(); g.step(InputFrame{}); }
    if (g.room_index() != room || !g.player().contact.ground) return;
    if (std::any_of(from_.begin(), from_.end(), [&](const Search& s) { return s.near(px(g), py(g), 12, 12) >= 0; })) return;
    SearchOptions opt;
    opt.most = 60000;
    opt.in = &g;
    from_.emplace_back(g.room(), all, g.player(), opt);
    cut_ |= from_.back().cut_short();
  };
  for (Opening o : openings(r)) {
    if (o.dir_y || !leads_on(g, r, o) || !Reach::known().trim(room, o)) continue;
    if (!set_down(g, room, o.dir_x < 0 ? 24 : r.pixel_width() - 24, std::max(o.to - 26, o.from + 24), true)) continue;
    from_here();
  }
  if (from_.empty() && set_down(g, room, r.spawn_tx * 16 + 8, r.spawn_ty * 16 + 8, true)) from_here();
}

Walks::Answer Walks::near(int x, int y, int rx, int ry) const {
  for (const Search& s : from_) if (s.near(x, y, rx, ry) >= 0) return Yes;
  return from_.empty() || cut_ ? Unsure : No;
}

Walks::Answer Walks::leaves(int dir_x, int dir_y, int from, int to) const {
  for (const Search& s : from_)
    for (const Exit& e : s.exits())
      if (const int at = e.dir_x ? e.y : e.x; e.dir_x == dir_x && e.dir_y == dir_y && at >= from - 8 && at <= to + 8) return Yes;
  return from_.empty() || cut_ ? Unsure : No;
}

std::vector<std::pair<int, int>> Walks::places(int x, int y, int rx, int ry, size_t most) const {
  std::vector<std::pair<int, int>> all;
  std::set<std::pair<int, int>> had;
  for (const Search& s : from_)
    for (int k = 0; k < s.places(); ++k) {
      const int ax = fx_floor(s.place(k).x), ay = fx_floor(s.place(k).y);
      if (std::abs(ax - x) <= rx && std::abs(ay - y) <= ry && had.insert({ax / 8, ay / 8}).second) all.push_back({ax, ay});
    }
  std::vector<std::pair<int, int>> some;  // spread over them all
  for (size_t k = 0; k < all.size() && some.size() < most; k += std::max<size_t>(1, all.size() / most)) some.push_back(all[k]);
  return some;
}

// Whether he drops out of the room there: from the nearest free place above
// the hole that hangs together with it, pressing down and jump all the while.
static bool falls_out(Game& g, int room, const Room& r, int along) {
  const int h = r.pixel_height();
  int y = h - 28;
  while (y > 40 && Reach::known().here(room, along, y - 8) && body_fits(r, along, std::clamp(y - 8, 24, h - 25), true)) y -= 8;
  if (!set_down(g, room, along, std::min(y, h - 60), true)) return false;
  wait_free(g, 300);
  if (g.room_index() != room) return false;
  g.place_player(along, std::min(y, h - 60));
  int low = 0;
  for (int k = 0; k < 400 && low < 30; ++k) {
    keep_alive(g);
    g.clear_enemies();
    g.step(InputFrame{uint16_t(BTN_DOWN | (k % 16 < 4 ? BTN_JUMP : 0))});
    note_sounds(g);
    if (g.room_index() != room) return false;
    low = py(g) > h - 24 ? low + 1 : 0;
  }
  return low >= 30;
}

void check_doors(Game& g, int room, const Speed&, const Tell& tell) {
  start_fresh(g);
  const Room r = g.world_room(room);
  const int w = r.pixel_width(), h = r.pixel_height();
  // Over an edge at `along`; how it went.
  const auto cross = [&](int dx, int dy, int along) {
    const int here = g.room_index();
    const Room& now = g.room();
    const int rw = now.pixel_width(), rh = now.pixel_height();
    const uint32_t before = g.room_changes();
    // On foot, if that takes him there...
    if (dx) {
      keep_alive(g);
      g.place_player(dx < 0 ? 28 : rw - 28, along);
      for (int k = 0; k < 200 && !g.in_room_transition() && g.room_index() == here && g.room_changes() == before; ++k) {
        keep_alive(g);
        g.clear_enemies();
        g.step(InputFrame{uint16_t(dx < 0 ? BTN_LEFT : BTN_RIGHT)});
        note_sounds(g);
      }
    }
    // ... and carried over it if not.
    for (int k = 0; k < 90 && !g.in_room_transition() && g.room_index() == here && g.room_changes() == before; ++k) {
      keep_alive(g);
      g.clear_enemies();
      const int out = k * 2 - 24;
      if (dx) g.place_player(dx < 0 ? -out : rw + out, along);
      else g.place_player(along, dy < 0 ? 20 - k : rh - 56 + k * 2);
      g.step(InputFrame{uint16_t(dx < 0 ? BTN_LEFT : dx > 0 ? BTN_RIGHT : 0)});
      note_sounds(g);
    }
    for (int k = 0; k < 60 && g.in_room_transition(); ++k) g.step(InputFrame{});
    return g.room_changes() != before;
  };
  const auto fits_near = [&](int x, int y) {
    for (int dy = 0; dy <= 24; dy += 4)
      for (int dx = 0; dx <= 16; dx += 4)
        for (const int sx : {-1, 1})
          for (const int sy : {-1, 1}) {
            const int ax = std::clamp(x + dx * sx, 8, g.room().pixel_width() - 9);
            const int ay = std::clamp(y + dy * sy, 24, g.room().pixel_height() - 25);
            if (body_fits(g.room(), ax, ay, true)) return true;
          }
    return false;
  };
  // Where the nearest place is that he would fit.
  const auto free_spot = [&](int x, int y) {
    int best = 1 << 30, bx = 0, by = 0;
    for (int ay = 24; ay < g.room().pixel_height() - 24; ay += 8)
      for (int ax = 8; ax < g.room().pixel_width() - 8; ax += 8)
        if (const int d = std::abs(ax - x) + std::abs(ay - y); d < best && body_fits(g.room(), ax, ay, true)) { best = d; bx = ax; by = ay; }
    return best == 1 << 30 ? std::string("no free place in it") : "free from " + std::to_string(bx) + "," + std::to_string(by);
  };
  // A fault only where he gets to by himself.
  std::unique_ptr<Walks> walks;
  const auto gone_by = [&](const Opening& o) {
    if (!walks) walks = std::make_unique<Walks>(g, room);
    return walks->leaves(o.dir_x, o.dir_y, o.from, o.to);
  };
  const auto fault = [&](const Opening& o, int x, int y, const std::string& text) {
    const Walks::Answer a = gone_by(o);
    // A corridor between areas is left by its doors; what is open above its
    // ceiling is emptiness, though the check has set him down there. And the
    // clock room of the first meeting is only ever seen with its floor shut.
    const bool by_door = std::any_of(r.objects.begin(), r.objects.end(), [&](const Room::Object& n) {
      return (n.name == "red_door" || n.name == "sealed_door") && std::abs(n.x - x) < 64 && std::abs(n.y - y) < 64;
    });
    if ((r.loading_room && !by_door) || (r.stage == "mar" && o.dir_y > 0)) {
      tell({Finding::Look, "doors", r.id, x, y, 1, text + (r.loading_room ? " (not by the corridor's doors)" : " (with everything opened, as it never is there)")});
      return;
    }
    tell({a == Walks::Yes ? Finding::Fault : Finding::Look, "doors", r.id, x, y, 1,
          text + (a == Walks::Yes ? "" : a == Walks::No ? " (but he finds no way to it)" : " (not known whether he gets to it)")});
  };
  int good = 0;
  for (Opening o : openings(r)) {
    if (o.dir_y < 0 && !leads_on(g, r, o)) continue;  // open sky
    if (!Reach::known().trim(room, o)) continue;      // emptiness behind the walls
    int along = o.dir_x ? std::min(o.to - 24, o.from + 200) : (o.from + o.to) / 2;
    if (o.dir_y) {
      // Where the hole goes on beyond the edge.
      int best = -1;
      for (int x = o.from + 8; x < o.to; x += 8)
        if (goes_on(g, r, o, x) && (best < 0 || std::abs(x - along) < std::abs(best - along))) best = x;
      if (best < 0 && leads_on(g, r, o)) {
        // (The disc's own rooms: a hole in the picture's edge that leads nowhere.)
        tell({Finding::Look, "doors", r.id, along, o.dir_y < 0 ? 4 : h - 4, 1, std::string("the hole in the ") + (o.dir_y < 0 ? "ceiling" : "floor") + " meets solid rock in the next room"});
        continue;
      }
      if (best >= 0) along = best;
    }
    // (A wall in the next room may open yet: he goes and sees.)
    if (const int free = o.dir_x ? free_beyond(g, r, o, along) : -1; free >= 0) along = free;
    const int ex = o.dir_x < 0 ? 4 : o.dir_x > 0 ? w - 4 : along, ey = o.dir_y < 0 ? 8 : o.dir_y > 0 ? h - 8 : along;
    const std::string side = o.dir_x < 0 ? "left" : o.dir_x > 0 ? "right" : o.dir_y < 0 ? "top" : "bottom";
    if (!leads_on(g, r, o)) {
      // At the foot of a wall of nothing, or the edge of the world?
      bool floor = o.dir_y > 0;
      for (int y = o.from; o.dir_x && y < std::min(o.to + 32, h); y += 8)
        floor |= (classify(r, ex, y).effects & (fx_bits::SOLID | fx_bits::FROM_ABOVE)) != 0;
      if (o.dir_y > 0) floor = falls_out(g, room, r, along);
      static const std::set<std::string> ends{"annex_hall", "bo6_00", "dre_00", "no3_18"};  // (scenes lead on from these)
      if (floor && !(o.dir_x && ends.count(r.id)))
        if (!o.dir_y) tell({Finding::Look, "doors", r.id, ex, ey, 1, "the way out at the " + side + " leads nowhere"});
        else if (gone_by(o) != Walks::No) fault(o, ex, ey, "he falls out of the room through its floor");
      continue;
    }
    set_down(g, room, o.dir_x ? std::clamp(ex, 24, w - 24) : along, o.dir_y < 0 ? 40 : o.dir_y > 0 ? h - 60 : along, true);
    wait_free(g, 300);
    if (g.room_index() != room) { tell({Finding::Missed, "doors", r.id, ex, ey, 1, "he was taken away before he could try the way out at the " + side}); continue; }
    if (!cross(o.dir_x, o.dir_y, along)) {
      fault(o, ex, ey, "the way out at the " + side + " doesn't take him anywhere (he is " + player_state_name(g.player().state) + " at " + std::to_string(px(g)) + "," + std::to_string(py(g)) + (held(g) ? ", held by a scene)" : ")"));
      continue;
    }
    const int there = g.room_index();
    const std::string name = g.room().id;
    const int nx = px(g), ny = py(g);
    bool fits = fits_near(nx, ny);
    for (int k = 0; k < 4 && !fits && g.room_index() == there; ++k) {  // (what has been opened there may take a frame to stand open)
      keep_alive(g);
      g.place_player(nx, ny);
      g.step(InputFrame{});
      fits = fits_near(nx, ny);
    }
    if (!fits) {
      // High up over no floor, it is how the disc's rooms meet.
      bool on_foot = o.dir_y != 0;
      for (int y = o.from; o.dir_x && y < std::min(o.to + 32, h); y += 8)
        on_foot |= (classify(r, ex, y).effects & (fx_bits::SOLID | fx_bits::FROM_ABOVE)) != 0;
      const std::string text = "through the way out at the " + side + " he arrives inside a wall of " + name + " (" + std::to_string(nx) + "," + std::to_string(ny) + "; " + free_spot(nx, ny) + ")";
      if (on_foot) fault(o, ex, ey, text);
      else tell({Finding::Look, "doors", r.id, ex, ey, 1, text});
      continue;
    }
    const uint32_t changes = g.room_changes();
    bool bad = false;
    for (int k = 0; k < 60 && !bad; ++k) {
      keep_alive(g);
      g.clear_enemies();
      g.step(InputFrame{});
      if (g.in_room_transition() || held(g)) break;
      if (o.dir_x && g.room_changes() != changes) {
        tell({Finding::Fault, "doors", r.id, ex, ey, 1, "through the way out at the " + side + " he is sent straight on out of " + name});
        bad = true;
      }
      const int sx = px(g) - g.view_x(), sy = py(g) - g.camera_y();
      if (k > 30 && (sx < 0 || sx >= g.view_width() || sy < -8 || sy >= SCREEN_H + 8)) {
        tell({Finding::Fault, "doors", r.id, ex, ey, 1, "through the way out at the " + side + " he is out of the picture in " + name});
        bad = true;
      }
    }
    if (bad) continue;
    // And back by the edge he came in by.
    if (o.dir_x && g.room_index() == there && !g.world_room(there).loading_room && !r.loading_room) {
      if (wait_free(g, 600) && g.room_index() == there) {
        // (Another stage's room may be bigger than the square he came to: back by the nearer edge.)
        const bool edge = o.dir_x > 0 ? nx < 128 : nx > g.room().pixel_width() - 128;
        if (edge && cross(-o.dir_x, 0, ny)) {
          // (Out of a boss's room the way leads to where the boss's room
          // stands once it is over; and in from the forest there is no return.)
          const std::string& s = r.stage;
          if (g.room_index() != room && s.compare(0, 2, "bo") != 0 && s != "mar" && r.id != "no3_19")
            tell({Finding::Look, "doors", r.id, ex, ey, 1, "from " + name + " the way back leads to " + g.room().id + " instead"});
        } else if (edge) {
          tell({Finding::Fault, "doors", r.id, ex, ey, 1, "there is no way back from " + name});
        }
      }
    }
    ++good;
  }
  if (good) tell({Finding::Done, "doors", r.id, 0, 0, good, ""});
}

void check_traps(Game& g, int room, const Speed& speed, const Tell& tell) {
  start_fresh(g);
  const Room r = g.world_room(room);
  std::vector<Opening> ways;
  for (Opening o : openings(r))
    if (leads_on(g, r, o) && Reach::known().trim(room, o)) ways.push_back(o);
  if (ways.empty()) return;
  Relics all;
  for (int n = 0; n < 30; ++n) all.obtain(n);
  int good = 0;
  for (const bool with : {false, true}) {
    const Relics rel = with ? all : Relics{};
    std::set<std::pair<int, int>> looked;
    for (const Opening& o : ways) {
      if (o.dir_y) continue;  // (from the doors he walks in by)
      const int y = std::max(o.to - 26, o.from + 24);
      if (!set_down(g, room, o.dir_x < 0 ? 24 : r.pixel_width() - 24, y, true)) continue;
      wait_free(g, 300);
      if (g.room_index() != room) continue;
      for (int k = 0; k < 60 && !g.player().contact.ground; ++k) { keep_alive(g); g.clear_enemies(); g.step(InputFrame{}); }
      if (g.room_index() != room) continue;
      SearchOptions opt;
      opt.most = speed.quick ? 6000 : 20000;
      opt.in = &g;
      const Search s(g.room(), rel, g.player(), opt);
      const std::vector<uint8_t> out = s.leads_out();
      const int step = speed.quick ? 128 : 64;
      for (int k = 0; k < s.places(); ++k) {
        const Player p = s.place(k);
        if (!p.contact.ground || !(p.state == PlayerState::Stand || p.state == PlayerState::Walk || p.state == PlayerState::Crouch)) continue;
        const int x = fx_floor(p.x), at = fx_floor(p.y);
        if (!looked.insert({x / step, at / 32}).second) continue;
        const auto away = [&](const Player& q) {
          const int qx = fx_floor(q.x), qy = fx_floor(q.y);
          for (const Room::Object& n : r.objects)  // (a door between areas opens for him)
            if ((n.name == "red_door" || n.name == "sealed_door") && std::abs(n.x - qx) < 40 && std::abs(n.y - qy) < 48) return true;
          return qx < 0 || qx >= r.pixel_width() || qy < 4 || qy >= r.pixel_height() - 28;
        };
        if (!out[size_t(k)]) {
          // Not by the first look: a closer one from there.
          SearchOptions close = opt;
          close.fine = true;
          Search again(g.room(), rel, p, close, away);
          if (again.goal() < 0 && !again.cut_short() && with) {
            close.tight = true;
            close.most *= 6;
            again = Search(g.room(), rel, p, close, away);
          }
          if (again.goal() < 0 && !again.cut_short() && with) {  // and with the room's own workings going on
            SearchOptions going = opt;
            going.moving = true;
            going.most = 20000;
            Search third(g.room(), rel, p, going, away);
            if (third.goal() >= 0 || third.cut_short()) again = third;
          }
          if (again.goal() < 0) {
            if (again.cut_short()) continue;
            // How far he does get, and what is there.
            int x0 = x, x1 = x, y0 = at, y1 = at;
            for (int n = 0; n < again.places(); ++n) {
              const int qx = fx_floor(again.place(n).x), qy = fx_floor(again.place(n).y);
              x0 = std::min(x0, qx); x1 = std::max(x1, qx); y0 = std::min(y0, qy); y1 = std::max(y1, qy);
            }
            std::string by;
            // And how he came there: the last of his way in.
            {
              const std::vector<std::pair<int, int>> way = s.path(k);
              for (size_t n = way.size() > 160 ? way.size() - 160 : 0; n < way.size(); n += 8) by += (by.empty() ? ", in by " : " ") + std::to_string(way[n].first) + "," + std::to_string(way[n].second);
            }
            if (const std::string far = s.leaps(k); !far.empty()) by += ", moved in one frame from " + far;
            for (const Room::Object& n : r.objects)
              if (n.mode != 0x8000 && n.x > x0 - 48 && n.x < x1 + 48 && n.y > y0 - 48 && n.y < y1 + 48 && by.size() < 500) by += ", by " + n.name;
            tell({with ? Finding::Fault : Finding::Look, "traps", r.id, x, at, 1,
                  with ? "he can get here and can't get away again, even with every relic (he is " + std::string(player_state_name(p.state)) + ", " + std::to_string(again.places()) + " places from here, " + std::to_string(x0) + "-" + std::to_string(x1) + " across and " + std::to_string(y0) + "-" + std::to_string(y1) + " down" + by + ")" : "he can get here and can't get away again without a relic"});
            continue;
          }
        }
        ++good;
      }
    }
  }
  if (good) tell({Finding::Done, "places he can leave again", r.id, 0, 0, good, ""});
}

}  // namespace rq::play
