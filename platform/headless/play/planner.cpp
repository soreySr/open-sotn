// See planner.h.
#include "planner.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <unordered_map>

#include "requiem/collision.h"
#include "requiem/input.h"

namespace rq::play {

bool body_fits(const Room& r, int x, int y, bool grates) {
  for (int dy = -20; dy <= 20; dy += 10)
    for (int dx = -6; dx <= 6; dx += 6) {
      if (x + dx < 0 || y + dy < 0 || x + dx >= r.pixel_width() || y + dy >= r.pixel_height()) return false;
      const uint32_t e = classify(r, x + dx, y + dy).effects;
      if ((e & fx_bits::BLOCK) && !(grates && (e & fx_bits::MIST_ONLY))) return false;
    }
  return true;
}

namespace {

constexpr uint16_t L = BTN_LEFT, R = BTN_RIGHT, U = BTN_UP, D = BTN_DOWN, J = BTN_JUMP;

// What can be tried from a place. The first eighteen hold their buttons for
// one step; the others are short tunes of presses.
enum Act : int {
  Held = 0,                    // [none, left, right] x [no jump, jump held, jump let go and pressed]
  Fly = 9,                     // the eight directions, as bat or mist
  Drop = 17,                   // down and jump, through a ledge
  HighJump = 18, HighLeft, HighRight,
  ToBat, ToMist, FromBat, FromMist,
  CrawlLeft, CrawlRight,       // taps that shuffle him along under a low ceiling
  LeapLeft, LeapRight,         // run off the edge, and jump at the last moment that he still can
  LeapTwiceLeft, LeapTwiceRight,  // ... and once more from the top of that
  Wait,                        // for what moves near him to have moved on
  MistLeft, MistRight,         // the short mist, all of it one way: through a grate
  ACTS,
};
constexpr uint16_t kDirs[3] = {0, L, R};
constexpr uint16_t kFly[8] = {L, R, U, D, L | U, R | U, L | D, R | D};

bool on_feet(const Player& p) {
  return p.contact.ground && (p.state == PlayerState::Stand || p.state == PlayerState::Walk || p.state == PlayerState::Crouch);
}
bool in_air(const Player& p) { return p.state == PlayerState::Jump || p.state == PlayerState::Fall || p.state == PlayerState::HighJump; }

}  // namespace

uint64_t Search::key(const Player& p) const {
  const bool feet = on_feet(p), form = p.state == PlayerState::Bat || p.state == PlayerState::Mist;
  const int grain = feet ? 6 : form && opt_.tight ? 3 : opt_.fine || form ? CELL : 14;
  const int x = fx_floor(p.x) / grain, y = fx_floor(p.y) / (feet ? CELL : grain);
  uint64_t k = uint64_t(x + 64) << 20 | uint64_t(y + 64);
  int kind = 0;
  if (on_feet(p)) kind = p.state == PlayerState::Crouch ? 1 : 0;
  else if (p.state == PlayerState::Bat) kind = 2;
  else if (p.state == PlayerState::Mist) kind = 3;
  else {
    const int vy = fx_floor(p.vy);
    const int rise = opt_.fine ? std::clamp((vy + 8) / 2, 0, 7) : vy < -3 ? 0 : vy < 0 ? 1 : vy < 3 ? 2 : 3;
    kind = 8 + rise * 8 + (p.air_move_used ? 4 : 0) + ((p.prev_held & J) ? 2 : 0) + (p.state == PlayerState::HighJump ? 1 : 0);
    const int side = !opt_.fine ? 0 : p.vx < 0 ? 1 : p.vx > 0 ? 2 : 0;
    kind = kind * 3 + side;
  }
  k = k << 12 | uint64_t(kind);
  if (opt_.moving)
    for (size_t n = 0; n < room_.solids.size(); ++n) {
      const Room::Solid& o = room_.solids[n];
      const Room::Solid& was = n < before_.size() ? before_[n] : o;
      const int way = (o.y0 > was.y0) - (o.y0 < was.y0) + 3 * ((o.x0 > was.x0) - (o.x0 < was.x0)) + 4;
      if (std::abs((o.x0 + o.x1) / 2 - fx_floor(p.x)) < 128 && std::abs((o.y0 + o.y1) / 2 - fx_floor(p.y)) < 128)
        k = (k ^ (uint64_t(way) << 40 | uint64_t(uint32_t(o.x0 / 12)) << 16 | uint32_t(o.y0 / 12 & 0xFFFF))) * 0x9E3779B97F4A7C15ull;
    }
  return k;
}

// One act played out. False: it leads nowhere worth going on from (he is
// hurt, or stuck); the way there still counts.
bool Search::play(int node, int act, Player& out, int& frames, std::vector<std::pair<int, int>>* path,
                  std::vector<uint16_t>* pads) {
  const Player& from = nodes_[size_t(node)].p;
  if (opt_.moving) {
    if (room_.codes != tiles_) room_.codes = tiles_;
    now_ = works_[size_t(node)];
    now_.works.write_solids(room_);
    before_ = room_.solids;
  }
  out = from;
  frames = 0;
  uint16_t prev = from.prev_held;
  bool alive = true;
  const auto tick = [&](uint16_t held) {
    out.purse.left = 1 << 20;
    out.order = {};
    out.effect_cues = 0;
    if (opt_.in) opt_.in->soak(out);
    out.update(held, uint16_t(held & ~prev), room_, relics_);
    if (const int at = out.spike_in_him(room_); at >= 0 && !out.spike_proof) out.hit(at > fx_floor(out.x), damage::spikes_kind(room_.stage));
    if (opt_.moving && frames % 2 == 0) before_ = room_.solids;  // (half a pixel a frame shows in two)
    if (opt_.moving) Game::work(now_, room_, out, uint16_t(held & ~prev));
    prev = held;
    ++frames;
    const int x = fx_floor(out.x), y = fx_floor(out.y);
    if (path) path->push_back({x, y});
    if (pads) pads->push_back(held);
    if (out.state == PlayerState::Hit || out.state == PlayerState::Dying || out.hit_pending) alive = opt_.through_spikes;
    return alive && frames < (act == Wait ? 1200 : 250) && x >= 0 && y >= 4 && x < room_.pixel_width() && y < room_.pixel_height() - 4;
  };
  const auto hold = [&](uint16_t held, int n) {
    for (int k = 0; k < n; ++k)
      if (!tick(held)) return false;
    return true;
  };
  if (act < Fly) {
    const uint16_t dir = kDirs[act % 3];
    const int jump = act / 3;
    if (jump == 2 && !hold(dir, 1)) return alive;
    hold(uint16_t(dir | (jump ? J : 0)), opt_.step - (jump == 2));
  } else if (act < Drop) {
    hold(kFly[act - Fly], opt_.tight ? 3 : opt_.step);
  } else if (act == Drop) {
    if (hold(D, 6) && hold(D | J, 4)) hold(0, 4);
  } else if (act <= HighRight) {
    const uint16_t dir = act == HighLeft ? L : act == HighRight ? R : 0;
    if (hold(0, 2) && hold(D, 3) && hold(0, 1) && hold(U, 2) && hold(U | J, 3))
      for (int k = 0; k < 90 && out.state == PlayerState::HighJump; ++k)
        if (!tick(dir)) break;
  } else if (act == MistLeft || act == MistRight) {
    const uint16_t dir = act == MistLeft ? L : R;
    if (hold(dir, 2) && hold(uint16_t(dir | BTN_MIST), 2))
      for (int k = 0; k < 200 && !(on_feet(out) || in_air(out) || out.state == PlayerState::Stuck); ++k)
        if (!tick(dir)) break;
  } else if (act == Wait) {
    // (Half a pixel a frame: which way they go is known after two.)
    if (!hold(0, 4)) return alive;
    const uint64_t was = key(out);
    while (key(out) == was)
      if (!tick(0)) break;
  } else if (act >= LeapLeft) {
    const uint16_t dir = act == LeapLeft || act == LeapTwiceLeft ? L : R;
    const bool twice = act >= LeapTwiceLeft;
    if (!hold(dir, 1)) return alive;
    // Off it, and at the last frame that a jump is still his.
    for (int still = 0; on_feet(out);) {
      const fx was = out.x;
      if (!tick(dir)) return alive;
      still = out.x == was ? still + 1 : 0;
      if (still > 3 || frames > 120) return false;  // no edge that way
    }
    if (out.state != PlayerState::Fall && !tick(dir)) return alive;  // (the frame that sees it)
    while (out.state == PlayerState::Fall && out.ledge_jump_timer > 2)
      if (!tick(dir)) return alive;
    if (out.state != PlayerState::Fall || !out.ledge_jump_timer) return alive;
    if (!hold(uint16_t(dir | J), 2)) return alive;
    for (bool again = false; frames < 240 && !on_feet(out);) {
      if (twice && !again && out.vy > -FX(0.5)) {
        again = true;
        if (!hold(dir, 1)) break;
      }
      if (!tick(uint16_t(dir | J))) break;
    }
  } else if (act >= CrawlLeft) {
    for (int k = 0; k < 4; ++k)
      if (!hold(act == CrawlLeft ? L : R, 2) || !hold(0, 14)) break;
  } else {
    const uint16_t b = act == ToBat || act == FromBat ? BTN_BAT : BTN_MIST;
    if (hold(0, 1) && hold(b, 2))
      for (int k = 0; k < 90; ++k) {
        const bool done = act == ToBat    ? out.state == PlayerState::Bat && out.sub != sub::BAT_ENTER
                          : act == ToMist ? out.state == PlayerState::Mist && out.sub != sub::MIST_START
                                          : on_feet(out) || in_air(out);
        if (done || !tick(0)) break;
      }
  }
  return alive;
}

Search::Search(const Room& room, const Relics& relics, const Player& from, const SearchOptions& o, const Goal& goal)
    : room_(room), relics_(relics), opt_(o) {
  cw_ = room.pixel_width() / CELL;
  ch_ = room.pixel_height() / CELL;
  cells_.assign(size_t(std::max(cw_ * ch_, 1)), 0);
  std::unordered_map<uint64_t, int> seen;
  // By cost, a bucket for each frame.
  std::map<uint32_t, std::vector<int>> line;
  const auto mark = [&](int x, int y) {
    if (x >= 0 && y >= 0 && x / CELL < cw_ && y / CELL < ch_) cells_[size_t(y / CELL * cw_ + x / CELL)] = 1;
  };
  nodes_.push_back({from, -1, 0, 0, 0});
  nodes_[0].p.hit_pending = false;
  opt_.moving = opt_.moving && opt_.in;
  if (opt_.moving) { works_.push_back(opt_.in->works()); tiles_ = room_.codes; }
  mark(fx_floor(from.x), fx_floor(from.y));
  seen[key(from)] = 0;
  line[0].push_back(0);
  if (goal && goal(from)) { goal_ = 0; return; }
  const bool flies = relics_.soul_of_bat;
  // Somewhere to land close below: turning back anywhere else only drops him.
  const auto floor_near = [&](const Player& p) {
    for (int dy = 24; dy <= 56; dy += 8)
      if (classify(room_, fx_floor(p.x), fx_floor(p.y) + dy).effects & (fx_bits::SOLID | fx_bits::FROM_ABOVE)) return true;
    return false;
  };
  const auto grate_near = [&](const Player& p) {
    for (int dy = -20; dy <= 20; dy += 10)
      for (int dx = -20; dx <= 20; dx += 10)
        if (classify(room_, fx_floor(p.x) + dx, fx_floor(p.y) + dy).effects & fx_bits::MIST_ONLY) return true;
    return false;
  };
  std::vector<std::pair<int, int>> way;
  while (!line.empty()) {
    auto first = line.begin();
    if (first->second.empty()) { line.erase(first); continue; }
    const int at = first->second.back();
    first->second.pop_back();
    const Player here = nodes_[size_t(at)].p;
    const uint32_t cost = nodes_[size_t(at)].cost;
    for (int act = 0; act < ACTS; ++act) {
      const bool feet = on_feet(here), air = in_air(here);
      const bool bat = here.state == PlayerState::Bat, mist = here.state == PlayerState::Mist;
      const bool other = !feet && !air && !bat && !mist;
      if (act < Fly && (bat || mist)) continue;
      if (other && act != 0) continue;  // whatever he is doing, let it end
      if (act >= Fly && act < Drop && !bat && !mist) continue;
      if (act == Drop && !(feet && here.contact.on_platform)) continue;
      if (act >= HighJump && act <= HighRight && !(feet && relics_.gravity_boots)) continue;
      if (act == ToBat && !((feet || air) && relics_.soul_of_bat)) continue;
      if (act == ToMist && !((feet || air || bat) && relics_.form_of_mist)) continue;
      if ((act == MistLeft || act == MistRight) && !((feet || air) && relics_.form_of_mist && !relics_.power_of_mist && grate_near(here))) continue;
      if (act == FromBat && !(bat && floor_near(here))) continue;
      if (act == FromMist && !(mist && (relics_.soul_of_bat || floor_near(here)))) continue;
      // Once he can fly, whatever he could jump to he can fly to.
      // (Looked at closely, both: from a low place he may have no room to change.)
      if (flies && !opt_.fine && act >= 3 && act < Fly && !here.deep_water) continue;
      if ((act == CrawlLeft || act == CrawlRight) && !(feet && here.low_ceiling)) continue;
      if (act == Wait && !(opt_.moving && feet)) continue;
      if (act >= LeapLeft && act < Wait && (!feet || here.low_ceiling || (flies && !opt_.fine))) continue;
      if (act >= LeapTwiceLeft && act < Wait && !relics_.leap_stone) continue;
      if (act >= 6 && act < Fly && feet) continue;       // (a held jump button is let go by standing first)
      if (act >= 6 && act < Fly && air && (here.air_move_used || !relics_.leap_stone)) continue;
      Player next;
      int frames = 0;
      way.clear();
      const bool good = play(at, act, next, frames, &way, nullptr);
      for (const auto& [x, y] : way) mark(x, y);
      if (!good) continue;
      const int x = fx_floor(next.x), y = fx_floor(next.y);
      const int w = room_.pixel_width(), h = room_.pixel_height();
      const bool out_x = x < 0 || x >= w, floats = next.state == PlayerState::Bat || next.state == PlayerState::Mist, out_y = y < 4 || y >= h - (next.contact.ground || floats ? 28 : 4);
      if (!out_x && !out_y) {
        const auto [was, fresh] = seen.insert({key(next), int(nodes_.size())});
        if (!fresh) { joins_.push_back({at, was->second}); continue; }
      }
      nodes_.push_back({next, at, uint8_t(act), uint8_t(std::min(frames, 255)), cost + uint32_t(frames)});
      const int me = int(nodes_.size()) - 1;
      if (opt_.moving) works_.push_back(now_);
      if (out_x || out_y) {
        Exit e{x < 0 ? -1 : x >= w ? 1 : 0, out_x ? 0 : y < 4 ? -1 : 1, x, y, me};
        const bool known = std::any_of(exits_.begin(), exits_.end(), [&](const Exit& o) {
          return o.dir_x == e.dir_x && o.dir_y == e.dir_y &&
                 (e.dir_x ? o.y / 256 == e.y / 256 && std::abs(o.y - e.y) < 48 : o.x / 256 == e.x / 256 && std::abs(o.x - e.x) < 48);
        });
        if (!known) exits_.push_back(e);
      }
      if (goal && goal(next)) { goal_ = me; return; }
      if (out_x || out_y) continue;
      line[cost + uint32_t(frames)].push_back(me);
      if (int(nodes_.size()) >= opt_.most) { cut_ = true; return; }
    }
  }
}

std::vector<uint8_t> Search::leads_out() const {
  std::vector<std::vector<int>> back(nodes_.size());
  for (const auto& [a, b] : joins_) back[size_t(b)].push_back(a);
  std::vector<uint8_t> out(nodes_.size(), 0);
  std::vector<int> line;
  for (size_t k = 0; k < nodes_.size(); ++k) {
    const int x = fx_floor(nodes_[k].p.x), y = fx_floor(nodes_[k].p.y);
    if (x < 0 || x >= room_.pixel_width() || y < 4 || y >= room_.pixel_height() - 28) { out[k] = 1; line.push_back(int(k)); }
  }
  while (!line.empty()) {
    const int k = line.back();
    line.pop_back();
    const auto add = [&](int p) { if (p >= 0 && !out[size_t(p)]) { out[size_t(p)] = 1; line.push_back(p); } };
    add(nodes_[size_t(k)].parent);
    for (int p : back[size_t(k)]) add(p);
  }
  return out;
}

bool Search::reached(int x, int y) const {
  if (x < 0 || y < 0 || x / CELL >= cw_ || y / CELL >= ch_) return false;
  return cells_[size_t(y / CELL * cw_ + x / CELL)] != 0;
}

int Search::near(int x, int y, int rx, int ry, bool standing) const {
  int best = -1, how = 1 << 30;
  for (size_t k = 0; k < nodes_.size(); ++k) {
    const Player& p = nodes_[k].p;
    const int dx = std::abs(fx_floor(p.x) - x), dy = std::abs(fx_floor(p.y) - y);
    if (dx > rx || dy > ry || (standing && !on_feet(p))) continue;
    const int score = int(nodes_[k].cost) + (dx + dy) * 4;
    if (score < how) { how = score; best = int(k); }
  }
  return best;
}

std::vector<uint16_t> Search::pads(int end) const {
  std::vector<int> way;
  for (int n = end; n > 0; n = nodes_[size_t(n)].parent) way.push_back(n);
  std::vector<uint16_t> out;
  for (size_t k = way.size(); k-- > 0;) {
    const Node& n = nodes_[size_t(way[k])];
    Player p;
    int frames;
    const_cast<Search*>(this)->play(n.parent, n.act, p, frames, nullptr, &out);
  }
  return out;
}

std::vector<std::pair<int, int>> Search::path(int end) const {
  std::vector<int> way;
  for (int n = end; n > 0; n = nodes_[size_t(n)].parent) way.push_back(n);
  std::vector<std::pair<int, int>> out;
  for (size_t k = way.size(); k-- > 0;) {
    const Node& n = nodes_[size_t(way[k])];
    Player p;
    int frames;
    const_cast<Search*>(this)->play(n.parent, n.act, p, frames, &out, nullptr);
  }
  return out;
}

std::string Search::leaps(int end) const {
  std::vector<int> way;
  for (int n = end; n >= 0; n = nodes_[size_t(n)].parent) way.push_back(n);
  std::string t;
  for (size_t k = way.size(); k-- > 1;) {
    const Node& from = nodes_[size_t(way[k])];
    const Node& to = nodes_[size_t(way[k - 1])];
    Player p;
    int frames;
    std::vector<std::pair<int, int>> by;
    const_cast<Search*>(this)->play(way[k], to.act, p, frames, &by, nullptr);
    int x = fx_floor(from.p.x), y = fx_floor(from.p.y);
    for (const auto& [a, b] : by) {
      if (std::abs(a - x) > 10 || std::abs(b - y) > 12)
        t += (t.empty() ? "" : "; ") + std::to_string(x) + "," + std::to_string(y) + " to " + std::to_string(a) + "," + std::to_string(b) + " between " + player_state_name(from.p.state) + " and " + player_state_name(to.p.state);
      x = a;
      y = b;
    }
  }
  return t;
}

}  // namespace rq::play
