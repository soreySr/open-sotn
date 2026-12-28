// What all five familiars share (familiar.h): poses, targets, their place
// beside him, spoken lines and the places in the castle where one of them
// has something to say or do.
#include "requiem/familiar.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "requiem/player.h"
#include "requiem/room.h"
#include "requiem/status.h"
#include "requiem/trig.h"

namespace rq {
namespace {

// Each line's record: where it is, its length in frames, its channel and
// volume, what follows. From music id 0x472 on.
const GameTable<std::array<uint32_t, 4>> kLines("fam.lines", 150);
constexpr int kFirstLine = 0x472;
const GameTable<std::array<uint32_t, 4>> kSong("fam.song", 1);  // where it is, its length in frames, channel and volume

// Where a familiar speaks up: -, -, whose (1 bat ... 5 sword), the room on
// the map, the camera, a flag or relic that rules it out, how long he stays,
// what it is, once.
struct Event { int next, count, whose, room_x, room_y, camera_x, camera_y, unless, wait, kind, what, once; };
}  // namespace
template <> struct detail::TableEntry<Event> : detail::IntFields<Event, 12> {};
namespace {
const GameTable<Event> kEvents("fam.events", 47);

bool still_due(const FamiliarContext& c, const Event& e) {
  if (c.camera_x != e.camera_x || c.camera_y != e.camera_y) return false;
  if (e.unless == -1) return true;
  const int n = e.unless & 0xFFFF;
  if ((e.unless & int(0x80000000u)) && c.flag(n)) return false;
  return !((e.unless & 0x40000000) && c.found(n));
}

}  // namespace

namespace heading {

int to(int from_x, int from_y, int to_x, int to_y) { return iatan2(from_y - to_y, to_x - from_x); }

int turn(int now, int wanted, int most) {
  const int apart = wanted - now, by = std::min(most, std::abs(apart));
  const bool straight = std::abs(apart) < 0x800;  // else the other way is shorter
  return (now + ((apart > 0) == straight ? by : -by)) & 0xFFF;
}

int length(int dx, int dy) { return int(std::sqrt(double(dx * dx + dy * dy))); }

}  // namespace heading

void FamiliarVoice::say(int id) {
  line = id;
  fade = kFade;
  const int n = id - kFirstLine;
  left = n >= 0 && n < int(kLines.size()) ? int(kLines[size_t(n)][1]) : 0;
}

bool FamiliarSong::begin() {
  const int length = kSong.loaded() ? int(kSong[0][1]) : 0;
  if (length <= 0) return false;
  in = kFade;
  left = length;
  out = 0;
  return true;
}

void FamiliarSong::cut() {
  if (in) stop();
  else if (left) { left = 0; out = kFade; }
}

int FamiliarContext::level(int which) const { return status ? status->familiars[size_t(which)].level : 1; }

int FamiliarPoses::start(int anim) const {
  if (anim < 0 || anim >= int(anims_.size()) || !anims_.loaded()) return 0;
  return int(anims_[size_t(anim)] - first_) / 4;
}

FamiliarAnim::Result FamiliarAnim::step(const FamiliarPoses& p) {
  if (timer < 0) return ENDED;
  int at = p.start(anim) + pose;
  if (timer > 0 && --timer > 0) return RUNNING;
  Result r = RUNNING;
  const bool fresh = pose == 0 && !started_;
  started_ = true;
  if (!fresh) {
    ++pose;
    ++at;
    const int time = p.time(at);
    if (time == FamiliarPoses::kStop) {
      --pose;
      timer = -1;
      return ENDED;
    }
    if (time == FamiliarPoses::kNext) {
      anim = p.link(at);
      pose = 0;
      r = CHAINED;
    } else if (time == 0) {
      pose = p.link(at);
    }
  }
  timer = p.time(p.start(anim) + pose);
  return r;
}

std::unique_ptr<Familiar> Familiar::make(int kind) {
  switch (kind) {
    case BAT: return make_bat_familiar();
    case GHOST: return make_ghost_familiar();
    case FAERIE: return make_faerie_familiar();
    case SWORD: return make_sword_familiar();
    case DEMON: return make_demon_familiar();
    default: return nullptr;
  }
}

bool Familiar::resting(const FamiliarContext& c) { return c.room->save_room; }

// Beside the open end of a save room; with a way out at both, the nearer.
int Familiar::rest_x(const FamiliarContext& c) const {
  const Room& r = *c.room;
  const int row = 8 * r.width;
  const bool open_left = row < int(r.codes.size()) && r.codes[size_t(row)] == 0;
  const bool open_right = row < int(r.codes.size()) && r.codes[size_t(row + r.width - 1)] == 0;
  const bool far = open_left == open_right ? px() - c.origin_x > 128 : open_right;
  return c.origin_x + (far ? 192 : 64);
}

FamiliarContext::Spot Familiar::perch(const FamiliarContext& c, int gap, int height) const {
  if (resting(c)) return {rest_x(c), c.origin_y + 160};
  const Player& p = *c.player;
  return {fx_floor(p.x) + (p.facing_left ? gap : -gap), fx_floor(p.y) - height};
}

void Familiar::face_like_him(const FamiliarContext& c, int place_x, int slack) {
  const bool he_faces_right = !c.player->facing_left;
  const int ahead = right ? place_x - px() : px() - place_x;
  if (resting(c)) right = fx_floor(c.player->x) >= px();
  else if (right != he_faces_right) { if (ahead <= 0) right = he_faces_right; }
  else if (ahead < -slack) right = !he_faces_right;
}

void Familiar::arrive(FamiliarContext& c, Arrival how) {
  how_ = how;
  right = !c.player->facing_left;
  if (how == CALLED) {
    x = fx_from_int(c.origin_x + 128);
    y = fx_from_int(c.origin_y - 32);
    return;
  }
  x = fx_from_int(c.origin_x + 192);  // (its side of a save room open at both ends)
  const FamiliarContext::Spot at = perch(c, gap(), height());
  x = fx_from_int(at.x);
  y = fx_from_int(at.y);
}

FamiliarContext::Spot Familiar::wander(FamiliarContext& c, FamiliarContext::Spot at) {
  if (sway_ < 0) sway_ = c.random() % 0x1000;
  if (resting(c)) return at;
  at.x += icos(sway_ / 2) * 8 >> 12;
  at.y -= isin(sway_) * 4 >> 12;
  sway_ = (sway_ + 0x10) & 0xFFF;
  return at;
}

int Familiar::approach(FamiliarContext::Spot to, fx speed, int turn) {
  const int far = distance(to);
  facing_ = heading::turn(facing_, heading::to(px(), py(), to.x, to.y), turn);
  vx = fx((int64_t(icos(facing_)) * speed) >> 12);
  vy = -fx((int64_t(isin(facing_)) * speed) >> 12);
  move();
  return far;
}

int Familiar::approach(FamiliarContext::Spot to, const Pace* pace, int paces) {
  const int far = distance(to);
  const Pace* p = std::find_if(pace, pace + paces, [&](const Pace& q) { return far < q.within; });
  if (p != pace + paces) {
    approach(to, p->speed, turn_);
    turn_ = p->turn;
  } else {
    facing_ = heading::turn(facing_, heading::to(px(), py(), to.x, to.y), turn_);
    turn_ = 0x80;
    vx = fx_from_int(to.x - px()) / 4;
    vy = fx_from_int(to.y - py()) / 4;
    move();
  }
  return far;
}

const FamiliarTarget* Familiar::find(const FamiliarContext& c, uint32_t id) {
  for (const FamiliarTarget& t : c.targets)
    if (id && t.id == id) return &t;
  return nullptr;
}

uint32_t Familiar::next_target(FamiliarContext& c, const Pick& may, const Pick& again) {
  uint32_t after = 0, first = 0;  // of those gone for before, in turn
  for (const FamiliarTarget& t : c.targets) {
    if (!may(t)) continue;
    if (std::find(met_.begin(), met_.end(), t.id) == met_.end()) {
      met_.push_back(t.id);
      return t.id;
    }
    if (!again(t)) continue;
    if (!first || t.id < first) first = t.id;
    if (t.id > last_target_ && (!after || t.id < after)) after = t.id;
  }
  return last_target_ = after ? after : first;
}

void Familiar::strike(const HitStats& stats, int half_w, int half_h, int dx, int dy) {
  const int cx = px() + (right ? dx : -dx), cy = py() + dy;
  blows.push_back({Rect{cx - half_w, cy - half_h, 2 * half_w, 2 * half_h}, stats, px()});
}

void Familiar::watch_events(FamiliarContext& c) {
  if (!watching_) {  // the ones in this room
    watching_ = true;
    const int whose = int(c.whose) + 1;
    for (size_t i = 0; i < kEvents.size(); ++i) {
      const Event& e = kEvents[i];
      if (e.whose == whose && e.room_x == c.room->map_x && e.room_y == c.room->map_y && c.room->has_map)
        watches_.push_back({int(i), e.wait});
    }
  }
  for (size_t i = 0; i < watches_.size();) {
    const Event& e = kEvents[size_t(watches_[i].row)];
    if (!still_due(c, e) || watches_[i].wait-- > 0) { ++i; continue; }
    watches_[i].wait = e.wait;
    on_event(c, e.what);
    if (e.once) watches_.erase(watches_.begin() + long(i));
    else ++i;
  }
}

void Familiar::update(FamiliarContext& c) {
  look.clear();
  blows.clear();
  act(c);
  watch_events(c);
}

uint32_t Familiar::hash() const {
  uint32_t h = 2166136261u;
  for (const uint32_t v : {uint32_t(x), uint32_t(y), uint32_t(vx), uint32_t(vy), uint32_t(step) | uint32_t(timer) << 8,
                           uint32_t(anim.anim) | uint32_t(anim.pose) << 8 | uint32_t(anim.timer) << 16, target, uint32_t(right)})
    h = (h ^ v) * 16777619u;
  return h;
}

}  // namespace rq
