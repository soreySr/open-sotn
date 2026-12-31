// All player character sprites and animations are allowed to be imported for the
//test purpose of this project

#include "requiem/game_tables.h"
#include "requiem/widen.h"
#include "requiem/boss_prize.h"
#include "requiem/sound.h"
#include "requiem/standin.h"
#include "requiem/stopped_time.h"
#include "requiem/game.h"
#include "requiem/giant_brothers.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "render.h"
#include "render_quad.h"
#include "requiem/collision.h"
#include "requiem/font.h"
#include "requiem/loose_stones.h"
#include "requiem/menu.h"

namespace rq {

constexpr int SUCCUBUS_PRIZE = 10;  // the caverns' item left in her room, by the stage's prize table

Game::Game() {
  // A minimal built-in room so the game can run before any content loads.
  std::string err;
  parse_room_text(
      "name Empty\n---\n"
      "################\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n#..............#\n#..............#\n#..............#\n"
      "#P.............#\n################\n################\n",
      room_, err);
  reset();
}

void Game::set_room(const Room& room) {
  room_ = room;
  world_.clear();
  room_index_ = -1;
  reset();
}

void Game::set_world(std::vector<Room> rooms, int start_index) {
  world_ = std::move(rooms);
  room_index_ = -1;
  start_room_ = start_index;
  if (world_.empty()) return;
  enter_room(start_index);
}

void Game::prepare_backgrounds() const { rq::prepare_backgrounds(world_, view_w_); }

void Game::enter_room(int index) {
  if (world_.empty()) return;
  const int n = int(world_.size());
  index = ((index % n) + n) % n;
  room_index_ = index;
  room_ = world_[size_t(index)];
  ++room_changes_;
  reset();
}

void Game::jump_to_room(int index) {
  if (world_.empty() || front_ || over_ || ending_) return;
  SaveData now = make_save();  // (names no room: he starts at the spawn point)
  if (now.status.hp <= 0) now.status.hp = now.status.hp_max;
  loading_ = &now;
  enter_room(index);
  loading_ = nullptr;
}

void Game::restart_room() {
  if (!world_.empty()) { jump_to_room(room_index_); return; }
  if (front_ || over_ || ending_) return;
  SaveData now = make_save();
  if (now.status.hp <= 0) now.status.hp = now.status.hp_max;
  loading_ = &now;
  reset();
  loading_ = nullptr;
}

int Game::find_room_at(int wx, int wy) const {
  for (size_t i = 0; i < world_.size(); ++i) {
    const Room& r = world_[i];
    if (!r.has_map || int(i) == room_index_ || r.stage != room_.stage) continue;
    const int x0 = r.map_x * 256, y0 = r.map_y * 256;
    if (wx >= x0 && wx < x0 + r.pixel_width() && wy >= y0 && wy < y0 + r.pixel_height()) return int(i);
  }
  return -1;
}

// The Clock Tower's rooms 3 and 9 cover a first screen that belongs, at one
// height, to the room beside them (e_secrets.c, EntityRoomExit): stepping
// left into it near the exit there leaves the room as its own edge would.
// The edge's x at the player's place: the exit's screen, else 0.
int Game::inner_exit(int px, int py) const {
  for (const RedDoor& d : red_doors_)
    if (d.inner && d.step == RedDoor::PassThrough) return d.wall_x();
  for (const Room::Object& o : room_.objects) {
    if (o.name == "room_exit" && px >= 0 && px < 256 && std::abs(px - o.x) < 16 && std::abs(py - o.y) < 32) return 256;
    if (o.name == "tower_exit" && !tower_exit_right(o.params) && px <= o.x + 16 && std::abs(py - o.y) < 48) return o.x;
  }
  return 0;
}

// The Royal Chapel's towers and the halls between them overlap on the map
// (e_tower_exit.c): a tower exit marks where, at its height, the room really
// ends, and passing it leaves the room as an edge there would. Which way each
// faces, by its parameter (bit set: the room ends to its right).
bool Game::tower_exit_right(int params) {
  constexpr uint32_t kFacesRight = 0b110'1010'1101'0101;
  return params >= 0 && params < 15 && ((kFacesRight >> params) & 1);
}
int Game::inner_right(int px, int py) const {
  int edge = room_.pixel_width();
  for (const Room::Object& o : room_.objects)
    if (o.name == "tower_exit" && tower_exit_right(o.params) && px >= o.x - 16 && std::abs(py - o.y) < 48)
      edge = std::min(edge, int(o.x));
  return edge;
}

// Whether a cracked wall of the Clock Tower's, the caverns' or the mine's (or
// the wall its demon's switch opens), still whole, fills the
// place (world px) he would come out at in the room beside. It only breaks
// from its own side; without this he'd arrive inside it and be squeezed out
// of the level. TODO(verify): what the original does with him there.
bool Game::walled_off(int next, int wx, int wy) const {
  const Room& r = world_[size_t(next)];
  if (r.stage != "nz1" && r.stage != "no4" && r.stage != "chi" && r.stage != "cat" && r.stage != "no2" &&
      r.stage != "are")
    return false;
  const auto open = [&](const Room::Object& o) {
    if (r.stage == "no2") return castle_flags_.has(UpperFlag::OlroxWall);
    if (r.stage == "are") return castle_flags_.has(UpperFlag::ColosseumCeiling);
    if (r.stage == "cat")
      return castle_flags_.has(o.name == "secret_wall_left" ? UpperFlag::CryptWall0 : o.params ? UpperFlag::CryptWall2 : UpperFlag::CryptWall1);
    if (r.stage == "chi") return castle_flags_.has(o.name == "breakable_wall" ? UpperFlag::MineWall : UpperFlag::MineSwitch);
    if (r.stage == "no4") return castle_flags_.no4_wall;
    return o.params ? castle_flags_.nz1_upper_wall : castle_flags_.nz1_lower_wall;
  };
  const int x = wx - r.map_x * 256, y = wy - r.map_y * 256;
  for (const Room::Object& o : r.objects)
    if ((o.name == "breakable_wall" || o.name == "demon_switch_wall" || o.name == "secret_wall_left" ||
         o.name == "secret_wall" || o.name == "breakable_ceiling_secret") && std::abs(x - o.x) <= 24 && std::abs(y - o.y) < 32 && !open(o))
      return true;
  return false;
}

// A Skeleton Ape as something calls for one (params 1 carrying a barrel, 2
// dropping in and hurling it at once).
void Game::place_ape(int x, int y, int params, int object) {
  const auto def = enemy_defs_.find("skeleton_ape");
  if (def == enemy_defs_.end()) return;
  Enemy e = make_enemy(def->second, x, y);
  e.params = params;
  e.object = object;
  e.tag = ++tags_;
  enemies_.push_back(e);
}

// The Castle Keep's hidden stairway (e_secret_stairs.c, its trapdoor's last
// step): once it is down, climbing through the hole in the lower corridor's
// ceiling leaves the corridor as a room's top edge would, though the room
// itself goes on above. The corridor's camera lock would otherwise hold the
// view down there while he walks on over it.
bool Game::climb_out_of_corridor() {
  constexpr int LEFT = 0x550, RIGHT = 0x5D5, EDGE = 0x304, BESIDE = 0x300;
  if (room_.stage != "top" || player_.state == PlayerState::Dying) return false;
  const int px = fx_floor(player_.x), py = fx_floor(player_.y);
  if (px <= LEFT || px >= RIGHT || py >= EDGE) return false;
  if (std::none_of(mechanisms_.list.begin(), mechanisms_.list.end(), [](const Mechanism& m) {
        return m.kind == Mechanism::Kind::KpTrapdoor && !m.gone && m.step == 3;
      }))
    return false;
  const int ox = room_.map_x * 256, oy = room_.map_y * 256;
  const int above = room_.has_map ? find_room_at(ox + px, oy + BESIDE - 1) : -1;
  if (above < 0 && cam_bounds_[1] < BESIDE - 5) return false;  // nowhere else to go, and the view is free already
  const int next = above >= 0 ? above : room_index_;
  transition_ = Transition{};
  transition_.phase = Transition::FADE_OUT;
  transition_.target = next;
  transition_.dir_y = -1;
  if (above >= 0) {
    const Room& r = world_[size_t(above)];
    transition_.dx = r.map_x * 256 - ox;
    transition_.dy = r.map_y * 256 - oy;
  }
  return true;
}

// Room edges, following the original: the player leaves through the left or
// right edge when the body centre passes it, through the top when it is
// within 4 px of it, and through the bottom 28 px above it (on the ground, or
// as a bat or mist) or 4 px above it (in the air otherwise). With no room on
// the far side, the player is held just inside instead.
void Game::check_room_exit() {
  if (climb_out_of_corridor()) return;
  const int px = fx_floor(player_.x), py = fx_floor(player_.y);
  const int w = room_.pixel_width(), h = room_.pixel_height();
  const bool floats = player_.state == PlayerState::Bat || player_.state == PlayerState::Mist;
  const int bottom_margin = (player_.contact.ground || floats) ? 48 : 24;
  const int bottom_exit = h - bottom_margin + 20;

  int dir_x = 0, dir_y = 0;
  // The room's left edge: its own, or an exit standing inside it.
  const int edge = inner_exit(px, py), right = inner_right(px, py);
  if (px < edge) dir_x = -1;
  else if (px >= right) dir_x = 1;
  else if (py < 4) dir_y = -1;
  else if (py >= bottom_exit) dir_y = 1;
  if (!dir_x && !dir_y) return;
  if (player_.state == PlayerState::Dying) {  // the dead stay in their room
    player_.x = fx_from_int(std::clamp(px, edge, right - 1));
    player_.y = fx_from_int(std::clamp(py, 4, bottom_exit - 1));
    return;
  }
  // (Nothing beyond an exit inside the room: he walks on through this one.)
  if (edge > 0 && find_room_at(room_.map_x * 256 + edge - 1, room_.map_y * 256 + py) < 0) return;
  if (right < w && find_room_at(room_.map_x * 256 + right, room_.map_y * 256 + py) < 0) return;

  // Found a way on: the game stands still while the screen fades out
  // (step_room_transition), and the room changes behind the black.
  auto start = [&](int next, int dx, int dy, bool link) {
    transition_ = Transition{};
    transition_.phase = Transition::FADE_OUT;
    transition_.target = next;
    transition_.dx = dx;
    transition_.dy = dy;
    transition_.link = link;
    transition_.dir_y = dir_y;
  };
  if (room_.has_map) {
    const int ox = room_.map_x * 256, oy = room_.map_y * 256;
    // The square just beyond the edge, level with (or in line with) the player.
    const int wx = ox + (dir_x < 0 ? edge - 1 : dir_x > 0 ? right : px);
    const int wy = oy + (dir_y < 0 ? -1 : dir_y > 0 ? h : py);
    // A boss's room comes first while the boss is unbeaten (the original's
    // FindBossTeleport).
    if (const StageTeleport* tp = teleport_at(wx, wy, true)) {
      for (size_t k = 0; k < world_.size(); ++k)
        if (world_[k].id == tp->room) {
          start(int(k), 0, 0, false);
          transition_.teleport = true;
          transition_.tx = tp->x;
          transition_.ty = tp->y;
          return;
        }
    }
    const int next = find_room_at(wx, wy);
    if (next >= 0 && !walled_off(next, ox + px, oy + py)) {
      const Room& r = world_[size_t(next)];
      start(next, r.map_x * 256 - ox, r.map_y * 256 - oy, false);
      return;
    }
  }
  // A square that leads to another stage (the original's room teleports):
  // the new stage's room covers it, and the table says where Alucard stands.
  if (room_.has_map) {
    const int wx = room_.map_x * 256 + (dir_x < 0 ? -1 : dir_x > 0 ? w : px);
    const int wy = room_.map_y * 256 + (dir_y < 0 ? -1 : dir_y > 0 ? h : py);
    if (const StageTeleport* tp = teleport_at(wx, wy)) {
      const std::string to = entrance_now(tp->room);
      for (size_t k = 0; k < world_.size(); ++k)
        if (world_[k].id == to) {
          start(int(k), 0, 0, false);
          transition_.teleport = true;
          transition_.tx = tp->x;
          transition_.ty = tp->y;
          return;
        }
    }
  }
  if (dir_x > 0 && !room_.exit_right.empty()) {  // a hand-picked link (Room::exit_right)
    for (size_t k = 0; k < world_.size(); ++k)
      if (world_[k].id == room_.exit_right) { start(int(k), 0, 0, true); return; }
  }
  // Nothing beyond: he stops there. Thrown at it by a blow he must lose his
  // speed too, or each frame carries him out again, off the floor he should
  // land on, and he never gets up.
  // Flung level by a heavy blow, he crashes into it as into a wall.
  if (player_.flung() && dir_x) player_.edge_met = true;
  else if (player_.state == PlayerState::Hit && dir_x && (player_.vx < 0) == (dir_x < 0)) player_.vx = 0;
  if (dir_x < 0) player_.x = fx_from_int(edge);
  if (dir_x > 0) player_.x = fx_from_int(w - 1);
  if (dir_y < 0) player_.y = fx_from_int(4);
  if (dir_y > 0) player_.y = fx_from_int(h - bottom_margin + 19);
}

// The Castle Entrance is two stages: no3 until he has first gone on from it,
// np3 whenever he comes back. The original's ways in name the right one. An
// added stage's names no3's rooms: it leads to the same rooms of the one he
// came from.
std::string Game::entrance_now(const std::string& room) const {
  if (room.compare(0, 4, "no3_") != 0 || room_.stage == "no3" || !castle_flags_.has(UpperFlag::LaterEntrance)) return room;
  const std::string later = "np3_" + room.substr(4);
  return std::any_of(world_.begin(), world_.end(), [&](const Room& r) { return r.id == later; }) ? later : room;
}

const StageTeleport* Game::teleport_at(int wx, int wy, bool boss) const {
  const auto sd = stage_data_.find(room_.stage);
  if (sd == stage_data_.end()) return nullptr;
  // Map squares, rounding down for the squares left of and above the map.
  const int sx = wx >= 0 ? wx / 256 : -((255 - wx) / 256);
  const int sy = wy >= 0 ? wy / 256 : -((255 - wy) / 256);
  for (const StageTeleport& t : sd->second.teleports) {
    if (t.boss != boss || (boss && status_.recorded(t.until))) continue;
    if (sx >= t.left && sx <= t.right && sy >= t.top && sy <= t.bottom) return &t;
  }
  return nullptr;
}

// The original moves what is marked for it as far as it moved him (Engine_3:
// FLAG_UNK_20000, DRAW_UNK_100), or its copies of him would show where he
// left the last room: on the other side of the picture.
void Game::bring_followers(fx dx, fx dy) {
  const int px = fx_floor(player_.x) - fx_floor(player_.x - dx), py = fx_floor(player_.y) - fx_floor(player_.y - dy);
  after_images_.shift(px, py);
  hero_effects_.shift(dx, dy);
  mist_.shift(dx, dy);
  player_.wolf_body.shift_trails(px, py);
  player_.shadow = Player::Shadow{};  // (the weapon that sends it stays behind)
}
void Game::leave_followers() {
  after_images_.clear();
  hero_effects_.clear();
  for (WolfBody::Trail& t : player_.wolf_body.trails) t = WolfBody::Trail{};
  player_.shadow = Player::Shadow{};
}

// Into another stage (the original's stage change through a room
// teleport): Alucard keeps his state, speed and facing and is placed where
// the teleport says; the camera starts over around him.
void Game::enter_teleport(int next, int x, int y) {
  words_.clear();  // (nothing of his is carried into another stage)
  hit_numbers_.clear();
  room_ = world_[size_t(next)];
  room_index_ = next;
  ++room_changes_;
  effects_.clear();
  mist_.shift(fx_from_int(x) - player_.x, fx_from_int(y) - player_.y);  // (he is still in it)
  leave_followers();
  player_.x = fx_from_int(x);
  player_.y = fx_from_int(y);
  spawn_room_enemies();
  start_room_scenery();
  snap_camera_ = true;
}

// Into the room on the far side of the edge the player crossed: the player
// keeps the same state and speed, moved by the rooms' offset on the map, and
// the camera with them.
void Game::enter_linked_room(int next, int dx, int dy, int dir_y) {
  // Up or down, the original also moves the player clear of the edge they
  // came in by (func_800F0CD8), going by the edge crossed and not by the map
  // offset (a room beside this one can sit higher or lower): through the top, they land 48 px further up
  // the new room than the map offset alone puts them, above its bottom exit;
  // through the bottom, they land the bottom margin further down, below its
  // top exit. Without this they would cross straight back.
  int extra_y = 0;
  if (dir_y < 0) extra_y = -48;
  else if (dir_y > 0) {
    const bool floats = player_.state == PlayerState::Bat || player_.state == PlayerState::Mist;
    extra_y = (player_.contact.ground || floats) ? 48 : 24;
  }
  player_.x -= fx_from_int(dx);
  player_.y -= fx_from_int(dy - extra_y);
  bring_followers(fx_from_int(-dx), fx_from_int(extra_y - dy));
  cam_x_ -= dx;
  cam_y_ -= dy - extra_y;
  hit_numbers_.clear();  // (nor in the original does a number go along)
  room_ = world_[size_t(next)];
  room_index_ = next;
  ++room_changes_;
  effects_.clear();
  spawn_room_enemies();
  start_room_scenery();
  // A loading room (an empty one-screen room leading to another area,
  // here through a hand-picked link): the original loads the next area
  // as soon as it is entered, so go straight on, still behind the black.
  if (!room_.exit_right.empty() && room_.objects.empty() && room_.pixel_width() <= 256)
    for (size_t k = 0; k < world_.size(); ++k)
      if (world_[k].id == room_.exit_right) { link_to_room(int(k)); break; }
}

// The original's room change (RunMainEngine, Engine_3): SetFadeMode
// (FADE_TO_BLACK), wait for the fade; set up the new room (LoadRoomLayer,
// InitRoomEntities) and place the player; wait for its graphics, then
// SetFadeMode(FADE_FROM_BLACK) and wait again; back to play. Nothing else
// moves meanwhile. The fade runs UpdateFade twice a frame there, 0x20 a frame
// each way (8 frames out, 8 in), as the area-load fade the pack already used.
// ASSUMED: 2 black frames between (the menu steps OPENING and EXIT_BEGIN,
// with the graphics already loaded); confirm against a recording.
namespace transition {
constexpr int FADE_STEP = 0x20;
constexpr int BLACK_FRAMES = 2;
}  // namespace transition

void Game::step_room_transition() {
  Transition& t = transition_;
  switch (t.phase) {
    case Transition::NONE:
      return;
    case Transition::FADE_OUT:
      t.fade = std::min(0xFF, t.fade + transition::FADE_STEP);
      if (t.fade < 0xFF) return;
      if (t.teleport) enter_teleport(t.target, t.tx, t.ty);
      else if (t.link) link_to_room(t.target);
      else enter_linked_room(t.target, t.dx, t.dy, t.dir_y);
      update_camera(snap_camera_);
      snap_camera_ = false;
      bg_blocks_.update(scenery_x(), view_extra());  // makers place what's already on screen
      spawn_objects(true);
      settle_camera();
      settle_familiar();
      take_first_look(1 + transition::BLACK_FRAMES + (t.white ? 1 : (0xFF + transition::FADE_STEP - 1) / transition::FADE_STEP));
      t.phase = Transition::BLACK;
      t.timer = transition::BLACK_FRAMES;
      return;
    case Transition::BLACK:
      if (--t.timer <= 0) t.phase = Transition::FADE_IN;
      return;
    case Transition::FADE_IN:
      t.fade = t.white ? 0 : std::max(0, t.fade - transition::FADE_STEP);
      if (t.fade == 0) t = Transition{};
      return;
  }
}

void Game::update_zombie_spawner() {
  ZombieSpawner& z = zombie_spawner_;
  if (z.object < 0) return;
  // The original's spawner waits for the castle flag CASTLE_TURNED_ON (set
  // as the castle's music starts).
  if (!castle_music_) return;
  if (--z.delay > 0) return;
  z.delay = int(next_random() & 0x3F) + 32;
  const auto def = enemy_defs_.find("zombie");
  if (def == enemy_defs_.end()) return;
  int alive = 0;
  for (const Enemy& e : enemies_) alive += e.kind == EnemyKind::Zombie;
  if (alive >= 8) return;
  const int offset = int(next_random() & 0x3F) + 96;
  // 96-159 px from the original screen's centre; in a wider picture, as far
  // again beyond that side's extra width, so they still drop in at the edge.
  const int vx = view_x();
  const int x = cam_x_ + 128 + (z.side ? offset + (vx + view_w_ - cam_x_ - ORIGINAL_SCREEN_W) : -offset - (cam_x_ - vx));
  z.side ^= 1;
  if (x < 128 || x > room_.pixel_width() - 128) return;
  enemies_.push_back(make_enemy(def->second, x, z.y - zombie::SPAWN_ABOVE));
}

void Game::update_merman_spawner() {
  if (merman_spawner_ < 0 || frame_ % merman::SPAWN_EVERY != 0) return;
  if (fx_floor(player_.y) < merman::SPAWN_BELOW) return;
  int alive = 0;
  for (const Enemy& e : enemies_) alive += e.is_merman();
  if (alive >= merman::MAX_ALIVE) return;
  const int x = fx_floor(player_.x) + int(next_random() & 0xFF) - 0x80;
  if (x < merman::SPAWN_MIN_X || x > merman::SPAWN_MAX_X) return;
  const bool second = next_random() & 1;
  const auto def = enemy_defs_.find(second ? "merman2" : "merman");
  if (def == enemy_defs_.end()) return;
  Enemy e = make_enemy(def->second, x, merman::SPAWN_Y);
  if (second) e.params = int(next_random() & 1);
  enemies_.push_back(e);
}

// Marble Gallery's ghost spawner (decomp: st/no0/e_ghost.c,
// EntityGhostEnemySpawner): first on the frame after it appears, then every
// 48-95 frames, a ghost 48-111 px to Alucard's left or right and up to 64 px
// above or below him, at priority 170, while there are fewer than four
// (ASSUMED: the original's four slots, 160-163, are the ghosts' alone here).
// Parameter 1: only while Alucard is inside the stage's area for it
// (no0.ghost_area: left, right, top, bottom, room px).
const GameTable<int16_t> kGhostArea("no0.ghost_area", 4);
void Game::update_ghost_spawners() {
  for (GhostSpawner& s : ghost_spawners_) {
    if (--s.timer > 0) continue;
    s.timer = (rand8() & 47) + 48;
    const int x = fx_floor(player_.x), y = fx_floor(player_.y);
    if (s.params && kGhostArea.loaded() &&
        (x < kGhostArea[0] || x > kGhostArea[1] || y < kGhostArea[2] || y > kGhostArea[3]))
      continue;
    if (std::count_if(enemies_.begin(), enemies_.end(),
                      [](const Enemy& e) { return e.kind == EnemyKind::Ghost && !e.gone; }) >= 4)
      continue;
    const auto def = enemy_defs_.find("ghost");
    if (def == enemy_defs_.end()) continue;
    const int across = (rand8() & 63) + 48;
    const int gx = (rand8() & 1) ? x + across : x - across;
    const int gy = y + (rand8() & 127) - 64;
    Enemy g = make_enemy(def->second, gx, gy);
    g.z = 170;
    enemies_.push_back(g);
  }
}

// The Royal Chapel's Winged Guard spawners (decomp: st/dai/e_winged_guard.c,
// EntityWingedGuardSpawner, the ghosts' spawner over again): every 192 to
// 239 frames, while Alucard is inside the spawner's area (dai.guard_areas,
// by parameter; parameter 0 anywhere), a guard flies in from just off one
// side of the screen at random, near his height. At most four at once.
const GameTable<int16_t> kGuardAreas("dai.guard_areas", 8);
void Game::update_guard_spawners() {
  for (GhostSpawner& s : guard_spawners_) {
    if (--s.timer > 0) continue;
    s.timer = (rand8() & 47) + 192;
    const int x = fx_floor(player_.x), y = fx_floor(player_.y);
    if (s.params) {
      const size_t at = size_t(std::clamp(s.params - 1, 0, 1)) * 4;
      if (!kGuardAreas.loaded() || x < kGuardAreas[at] || x > kGuardAreas[at + 1] || y < kGuardAreas[at + 2] ||
          y > kGuardAreas[at + 3])
        continue;
    }
    if (std::count_if(enemies_.begin(), enemies_.end(),
                      [](const Enemy& e) { return e.kind == EnemyKind::WingedGuard && !e.gone; }) >= 4)
      continue;
    const auto def = enemy_defs_.find("winged_guard");
    if (def == enemy_defs_.end()) continue;
    const int gx = (rand8() & 1) ? cam_x_ + view_w_ + 32 : cam_x_ - 32;
    const int gy = y + (rand8() & 127) - 64;
    Enemy g = make_enemy(def->second, gx, gy);
    g.z = 176;
    enemies_.push_back(g);
  }
}

// The Medusa Head spawners (decomp: st/e_medusa_head.h,
// EntityMedusaHeadSpawner). Each row of the stage's table (no1.medusa_spawners or nz1's,
// by the spawner's parameter): the camera's lowest and highest y for it,
// frames between heads, how many heads may be about at once, the chance
// in 16 that a head is yellow, and their draw priority. While the camera is in its range and Alucard
// is between 32 and 192 px down the screen, it counts down and then sends a
// head: at Alucard's height, from the left if he is near the screen's left
// edge, else (if he isn't near the right) usually from behind him and one
// time in four from in front. Spawners share the heads' count.
const GameTable<int16_t> kMedusaSpawnersNo1("no1.medusa_spawners", 48);
const GameTable<int16_t> kMedusaSpawnersNz1("nz1.medusa_spawners", 48);  // the Clock Tower's own copy
void Game::update_medusa_spawners() {
  const GameTable<int16_t>& kMedusaSpawners = room_.stage == "nz1" ? kMedusaSpawnersNz1 : kMedusaSpawnersNo1;
  if (!kMedusaSpawners.loaded()) return;
  for (MedusaSpawner& s : medusa_spawners_) {
    const int row = std::clamp(s.params & 0xFF, 0, 7) * 6;
    const int sy = fx_floor(player_.y) - cam_y_;
    if (cam_y_ < kMedusaSpawners[row] || cam_y_ > kMedusaSpawners[row + 1] || sy < 0x20 || sy > 0xC0) continue;
    if (s.timer) { --s.timer; continue; }
    const auto heads = std::count_if(enemies_.begin(), enemies_.end(),
                                     [](const Enemy& e) { return e.kind == EnemyKind::MedusaHead && !e.gone; });
    if (heads >= kMedusaSpawners[row + 3]) { ++s.timer; continue; }
    const bool yellow = int(rand8() & 0xF) < kMedusaSpawners[row + 4];
    const auto def = enemy_defs_.find(yellow ? "medusa_head_yellow" : "medusa_head");
    if (def == enemy_defs_.end()) continue;
    // Which side: 1 from the left (flying right), 0 from the right.
    const int sx = fx_floor(player_.x) - cam_x_;
    int side = 0;
    if (sx < 0x50) side = 1;
    else if (sx < 0xB1) side = (rand8() & 3) == 0 ? (player_.facing_left ? 1 : 0) : (player_.facing_left ? 0 : 1);
    // Just off the picture's edge (the original's -16 and 272 on its 256 screen).
    const int x = side ? view_x() - 16 : view_x() + view_w_ + 16;
    Enemy h = make_enemy(def->second, x, fx_floor(player_.y));
    h.vx = side ? FX(1.125) : FX(-1.125);
    h.flip = side == 1;
    h.params = yellow ? 1 : 0;
    // The row's last number: how near they pass (0: as any enemy). One row's go by in front of him.
    if (kMedusaSpawners[row + 5]) h.z = kMedusaSpawners[row + 5];
    enemies_.push_back(h);
    s.timer = kMedusaSpawners[row + 2];
  }
}

void Game::spawn_room_enemies() {
  enemies_.clear();
  for (const Room::EnemySpawn& sp : room_.enemies) {
    const auto it = enemy_defs_.find(sp.kind);
    if (it == enemy_defs_.end()) continue;
    enemies_.push_back(make_enemy(it->second, sp.x, sp.y));
    enemies_.back().params = sp.params;
  }
}

namespace {

// The hit flash (the stage's UNK_Invincibility0): two palettes by the
// element that hit, alternating each frame for 15 frames.
const GameTable<int> kHitPalettes("game.hit_palettes", 22);
// Elements to flash kinds (g_testCollElementLookup / g_testColliFrames).
const GameTable<int> kFlashElements("game.flash_elements", 10);
const GameTable<int> kFlashKinds("game.flash_kinds", 10);
// The chance an enemy with drops drops anything, by its flags (out of 256
// before luck: g_testCollLuckCutoff).
constexpr int kLuckCutoff[] = {0, 0x40, 0x20, 0x10};
// Prizes when neither of an enemy's own items drops (g_testCollPrizeTable).
constexpr int kPrizeTable[32] = {3, 0, 2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 0,
                                 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 6, 7, 0x80 + 0x46};
// Money texts for the corner box (GOLD_COLLECT_TEXT).
const char* const kGoldTexts[] = {"$1", "$25", "$50", "$100", "$250", "$400", "$700", "$1000", "$2000", "$5000"};

int isqrt_int(int v) {
  int r = 0;
  while ((r + 1) * (r + 1) <= v) ++r;
  return r;
}

}  // namespace

void Game::equip_right_hand(int item) {
  status_.equipment[slot::HAND_1] = item;
  status_.make_all(items_);
  player_.weapon_item = item;
}

bool Game::load_items(const std::string& path, std::string& error) {
  ItemDb db;
  if (!load_item_db(path, db, error)) return false;
  items_ = std::move(db);
  status_.make_all(items_);
  return true;
}

bool Game::add_sprite_sets(const std::string& dir, std::string& error) {
  SpriteBank more;
  std::string err;
  load_sprite_dir(dir, more, err);
  if (!err.empty()) { error = err; return false; }
  if (!sprites_) sprites_ = std::make_unique<SpriteBank>();
  for (auto& [name, set] : more.sets) sprites_->sets[name] = std::move(set);
  for (const auto& [n, p] : more.shared.palettes) sprites_->shared.palettes[n] = p;
  for (const auto& [stage, table] : more.stage_palettes)
    for (const auto& [n, p] : table.palettes) sprites_->stage_palettes[stage].palettes[n] = p;
  // Rebuild the colours in use with the new ones.
  const std::string now = sprites_->stage;
  sprites_->stage.clear();
  sprites_->palettes = sprites_->shared;
  if (!sprites_->stage_palettes.empty())
    sprites_->select_stage(sprites_->stage_palettes.count(now) ? now : sprites_->stage_palettes.begin()->first);
  return true;
}

bool Game::load_sprite_sets(const std::string& dir, std::string& error) {
  auto bank = std::make_unique<SpriteBank>();
  if (load_sprite_dir(dir, *bank, error) <= 0) return false;
  sprites_ = std::move(bank);
  glyphs_.font = sprites_->find("dialogue_font");
  {
    std::string sub_err;
    if (!load_subweapon_table(dir + "/subweapons.txt", subweapon_table_, sub_err)) subweapon_table_ = SubweaponTable{};
  }
  glyphs_.menu = sprites_->find("menu");
  // The stages' cutscene scripts (import_cutscene.cpp).
  cutscenes_.clear();
  {
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
      const std::string name = entry.path().filename().string();
      const std::string tail = "_cutscene.bin";
      if (name.size() <= tail.size() || name.compare(name.size() - tail.size(), tail.size(), tail) != 0) continue;
      CutsceneData data;
      std::string cs_err;
      if (load_cutscene_data(entry.path().string(), data, cs_err)) cutscenes_[name.substr(0, name.size() - tail.size())] = std::move(data);
    }
  }
  {
    std::string credits_err;
    if (!load_credits(dir + "/credits.txt", credits_, credits_err)) credits_ = CreditsText{};
    // The films stay on the disk until one is wanted.
    const char* const names[3] = {"end_ws", "tyk_ws", "logo"};
    for (int k = 0; k < 3; ++k) {
      films_[k] = dir + "/" + names[k] + ".rqmv";
      std::error_code ec;
      if (!std::filesystem::exists(films_[k], ec)) films_[k].clear();
    }
  }
  {
    std::string hud_err;
    if (!load_hud_layout(dir + "/hud.txt", hud_layout_, hud_err)) hud_layout_ = HudLayout{};
  }
  // How each weapon file's pictures are drawn (import_sprites.cpp).
  weapon_draw_.clear();
  std::ifstream f(dir + "/weapon_sprites.txt");
  std::string line;
  while (std::getline(f, line)) {
    std::istringstream in(line);
    std::string word;
    int file = 0, unk5a = 0, blend = 0, offset = 0;
    if (in >> word && word == "wset" && in >> file >> unk5a >> blend >> offset)
      weapon_draw_[file] = {blend, offset};
  }
  return true;
}

// Alucard's sword (weapon file 43) throws 16 sparks off its edge as the
// swing reaches its fourth pose (w_043's EntityWeaponAttack): each at a
// random spot within 24 px across and 8 down of the swing's hitbox, waiting
// 0-3 frames, then showing for 9 (2 px, the last two 1 px), drifting 2 px
// a frame back and 1 px up every other frame. TODO: the other weapons'
// effects.
void Game::update_sparkles() {
  const bool swinging = player_.swing.active && player_.swing.data && !player_.swing.failed;
  if (!swinging) { sparkles_.clear(); return; }
  const WeaponData::Equip* e = weapons_ ? weapons_->equip(player_.swing.item) : nullptr;
  const WeaponData::Weapon* w = e ? weapons_->weapon(e->weapon) : nullptr;
  for (Sparkle& k : sparkles_) {
    if (k.delay) { --k.delay; continue; }
    if (!k.life) continue;
    --k.life;
    if (k.life & 1) --k.y;
    k.x += k.left ? 2 : -2;
  }
  if (!w || e->weapon / WeaponData::PER_FILE != 43 || player_.anim.pose != 3 || player_.anim.timer != 1 || !sparkles_.empty()) return;
  const int variant = int(player_.anim.anim) - w->first_anim;
  if (variant < 0 || variant > 6 || player_.anim.pose >= int(w->poses[size_t(variant)].size())) return;
  const WeaponData::Box& b = w->boxes[w->poses[size_t(variant)][size_t(player_.anim.pose)]];
  const int cx = fx_floor(player_.x) + (player_.facing_left ? -b.x : b.x), cy = fx_floor(player_.y) + b.y;
  const bool green = e->weapon % WeaponData::PER_FILE == 2;
  for (int i = 0; i < 16; ++i) {
    Sparkle k;
    k.x = cx + int(next_random() % 48) - 24;
    k.y = cy + int(next_random() & 7);
    k.life = 9;
    k.delay = int(next_random() & 3);
    k.left = player_.facing_left;
    k.green = green;
    sparkles_.push_back(k);
  }
}

namespace {
constexpr int TWO_HANDED = 51, KATANAS = 53;  // weapon files
constexpr int kAlucardSpell = 214;  // the Alucard Shield's numbers beside the Shield Rod
const GameTable<int32_t> kBladeGlow("weapon.wave_glow", 64);
}  // namespace

// Three of the two-handed swords light up once as they are swung: one of
// their colours rises to full, stays while the arms are at pose 4 and sinks
// again. Drawing only.
void Game::step_blade_glow() {
  if (!player_.swing.active) { blade_glow_ = BladeGlow{}; return; }
  if (blade_glow_.swing != player_.swing.id) { blade_glow_ = BladeGlow{}; blade_glow_.swing = player_.swing.id; }
  if (blade_glow_.up < 32) blade_glow_.up += 2;
  else if (player_.anim.pose != 4) blade_glow_.down += 2;
}

// The palette it changes and the colour now (-1: none).
int Game::blade_glow(uint16_t& colour) const {
  const WeaponData::Equip* e = weapons_ && player_.swing.active && player_.swing.data ? weapons_->equip(player_.swing.item) : nullptr;
  if (!e || e->weapon / WeaponData::PER_FILE != TWO_HANDED || !(e->weapon & 3) || !kBladeGlow.loaded()) return -1;
  const int which = (e->weapon & 3) - 1;
  int v[3];
  for (int i = 0; i < 3; ++i) {
    const int low = kBladeGlow[size_t(which * 8 + i)], high = kBladeGlow[size_t(which * 8 + 4 + i)];
    v[i] = blade_glow_.down ? std::max(low, high - blade_glow_.down) : std::min(high, low + blade_glow_.up);
  }
  colour = uint16_t(v[0] | v[1] << 5 | v[2] << 10 | (v[0] || v[1] || v[2] ? 0x8000 : 0));
  return 0x2000 + TWO_HANDED * 0x100 + e->clut * 0x20 + 2 + which * 2;
}

// The swing going on is the Gurthang's, plain or its move.
constexpr int GURTHANG_FILE = 54;
bool Game::holds_gurthang() const {
  const WeaponData::Equip* e = weapons_ && player_.swing.data && !player_.swing.failed ? weapons_->equip(player_.swing.item) : nullptr;
  return e && e->weapon / WeaponData::PER_FILE == GURTHANG_FILE;
}

// The weapon's picture for the current pose of a swing (the original's
// EntityWeaponAttack: the file's frame for this variant and pose, its blend,
// palette 0x110 + the record's + the item's palette set).
bool Game::weapon_picture(WeaponPicture& out) const {
  if (!sprites_ || !weapons_ || !player_.swing.active || !player_.swing.data || player_.swing.failed) return false;
  const WeaponData::Equip* e = weapons_->equip(player_.swing.item);
  const WeaponData::Weapon* w = e ? weapons_->weapon(e->weapon) : nullptr;
  if (w && status_.metamorphosis > 0 && holds_gurthang()) {  // it grows with blood
    const WeaponData::Weapon* fed = weapons_->weapon(GURTHANG_FILE * WeaponData::PER_FILE + 2);
    if (fed) w = fed;
  }
  if (!w) return false;
  const int variant = int(player_.anim.anim) - w->first_anim;
  if (variant < 0 || variant > 6) return false;
  const auto& frames = w->frames[size_t(variant)];
  const int pose = player_.anim.pose;
  if (pose < 0 || pose >= int(frames.size()) || !frames[size_t(pose)]) return false;
  const int file = e->weapon / WeaponData::PER_FILE;
  char name[24];
  std::snprintf(name, sizeof name, "weapon%02d", file);
  out.set = sprites_->find(name);
  if (!out.set) return false;
  std::snprintf(name, sizeof name, "weapon%02d_front", file);
  out.front = sprites_->find(name);
  const auto d = weapon_draw_.find(file);
  out.frame = frames[size_t(pose)];
  out.x = fx_floor(player_.x);
  out.y = fx_floor(player_.y);
  out.draw = SpriteDraw{};
  out.draw.flip = player_.facing_left;
  out.draw.blend = d != weapon_draw_.end() ? d->second[0] : 0;
  out.draw.palette = 0x2000 + file * 0x100 + e->clut * 0x20 + (d != weapon_draw_.end() ? d->second[1] : 0) +
                     w->palette;
  const int record = e->weapon % WeaponData::PER_FILE;
  if (file == KATANAS && record < 4) out.draw.blend = blend_mode::QUARTER;
  if (file == TWO_HANDED) {  // the four of them, then their moves
    static constexpr int kBlend[4] = {blend_mode::NONE, blend_mode::ADD, blend_mode::ADD, blend_mode::HALF};
    out.draw.blend = kBlend[record & 3];
    if (record >= 4) out.draw.palette += (record & 3) * 2;
  }
  return true;
}

// The shield's picture: held, from its weapon file's frames like a swing's
// (palette 0x2000 + file * 0x100 + the item's set * 0x20); knocked away, at
// its own place, spinning about its middle. The original's shield picks
// palette 0x110 or 0x128 by the hand holding it: each hand's own copy of
// the same palettes, which here are stored once per file (hence no 0x18
// offset, unlike the file's wset line says for swings).
bool Game::shield_picture(WeaponPicture& out) const {
  if (!sprites_ || !weapons_ || !shield_.visible()) return false;
  const WeaponData::Equip* e = weapons_->equip(shield_.item);
  if (!e || e->weapon < 0) return false;
  const int file = e->weapon / WeaponData::PER_FILE;
  char name[24];
  std::snprintf(name, sizeof name, "weapon%02d", file);
  out.set = sprites_->find(name);
  std::snprintf(name, sizeof name, "weapon%02d_front", file);
  out.front = sprites_->find(name);
  if (!out.set && !out.front) return false;
  const auto d = weapon_draw_.find(file);
  out.frame = shield_.frame;
  out.draw = SpriteDraw{};
  out.draw.flip = shield_.facing_left;
  out.draw.blend = d != weapon_draw_.end() ? d->second[0] : 0;
  out.draw.palette = 0x2000 + file * 0x100 + e->clut * 0x20;
  if (shield_.item == item::FIRE_SHIELD) out.draw.palette += fire_shield_colour(uint32_t(frame_));
  if (shield_.flying()) {
    out.x = fx_floor(shield_.x);
    out.y = fx_floor(shield_.y);
    out.draw.rotate = shield_.angle;
    // About the picture's middle: the held frame sits about 12 px in
    // front of and 7 above his centre. TODO(verify): the original's pivot.
    out.draw.pivot_x = 12;
    out.draw.pivot_y = -7;
  } else {
    out.x = fx_floor(player_.x);
    out.y = fx_floor(player_.y);
  }
  return true;
}

// A hit from one of the player's attacks, following the original's
// HitDetection: the damage (DealDamage), its sound, the flash, the stun and
// how long this attacker can't hit again; at 0 HP the enemy is beaten.
int Game::hit_enemy(Enemy& struck, int attacker, int attack, int element, int crit, int stun, int invincible,
                     int hit_effect, bool from_right, const Rect& by) {
  // A giant brother's limb passes the hit to him (the original's parent).
  Enemy* owner = &struck;
  if (struck.kind == EnemyKind::GiantPart) {
    owner = nullptr;
    for (Enemy& o : enemies_)
      if (!o.gone && o.tag == struck.tag && is_giant(o.kind)) owner = &o;
    if (!owner || owner->defeated) return 0;
  }
  // So does the Hippogryph's second box to it.
  if (struck.kind == EnemyKind::HipPart) {
    owner = nullptr;
    for (Enemy& o : enemies_)
      if (!o.gone && o.tag == struck.tag && o.kind == EnemyKind::Hippogryph) owner = &o;
    if (!owner || owner->defeated) return 0;
  }
  // And whatever is hit of the demon Olrox turns into, but for his hands.
  if (struck.kind == EnemyKind::OlroxDemonPart) {
    owner = nullptr;
    for (Enemy& o : enemies_)
      if (!o.gone && o.tag == struck.tag && o.kind == EnemyKind::OlroxDemon) owner = &o;
    if (!owner || owner->defeated) return 0;
  }
  // And the Valhalla Knight's horse to him.
  if (struck.kind == EnemyKind::ValhallaPart) {
    owner = nullptr;
    for (Enemy& o : enemies_)
      if (!o.gone && o.tag == struck.tag && o.kind == EnemyKind::ValhallaKnight) owner = &o;
    if (!owner || owner->defeated) return 0;
  }
  // So does the wolf's head to Scylla, and any part of a Wyrm to its root.
  if (scylla_part(struck)) {
    owner = nullptr;
    for (Enemy& o : enemies_)
      if (!o.gone && o.tag == struck.tag && scylla_body(o)) owner = &o;
    if (!owner || owner->defeated) return 0;
  }
  Enemy& e = *owner;
  ++hits_landed_;
  // Where the blow met its mark: half way between the middles of the two
  // boxes. A burst of light shows there, whatever comes of the blow.
  const auto middle = [](const Rect& r) { return HitNumbers::Spot{r.x + r.w / 2, r.y + r.h / 2}; };
  const Rect body = struck.body();
  const HitNumbers::Spot on = body.empty() ? HitNumbers::Spot{fx_floor(struck.x), fx_floor(struck.y)} : middle(body);
  const HitNumbers::Spot from = by.empty() ? on : middle(by);
  const HitNumbers::Spot met{(on.x + from.x) / 2, (on.y + from.y) / 2};
  if (attack > 0 && e.hp > 0) hit_numbers_.burst(met);
  // 0x7FFF HP (the furniture, a summon fading in): no damage and no flash,
  // only the touch and this attacker's wait (HitDetection's no-damage path).
  if (e.hp == 0x7FFF) {
    if (!(e.hit_flags & 0xF)) e.hit_flags |= 0x10;
    e.immune_for[size_t(attacker)] = invincible;
    return 1;
  }
  const auto def_it = enemy_defs_.find(e.def_name);
  EnemyDef fallback;
  fallback.defense = 0;
  const EnemyDef& def = def_it != enemy_defs_.end() ? def_it->second : fallback;
  // Struck once, it is in the librarian's enemy list.
  if (const int entry = LibrarianLists::book_entry_of(def.table_id); entry >= 0 && entry < 19 * 8)
    status_.enemies_struck[size_t(entry >> 3)] |= uint8_t(1 << (entry & 7));
  // The Faerie Scroll tells the name of whatever is struck, once.
  if (relics_.faerie_scroll && !e.named && !def.title.empty()) {
    e.named = true;
    show_notice(def.title, true);
  }
  struct Rng { Game* g; } rng{this};
  bool critical = false;
  const int result = deal_damage(status_, def, attack, element, crit,
                                 [](void* p) { return static_cast<Rng*>(p)->g->rand8(); }, &rng, &critical);
  // The Spirit Orb shows what the blow takes, and only that (the owner's
  // rule): nothing on one that is immune or drinks the blow, where the
  // original has "GUARD" and a blue number, nor on a shield, a weapon or a
  // limb that has no HP to lose. The original shows none on what its flags keep
  // alive off the screen; we set that flag on some things ourselves, so it
  // only counts where the enemy's own entry in the table has it as well.
  const bool harmed = !(result & 0x8000) && e.max_hp > 0 && e.hp > 0;
  if (relics_.spirit_orb && attack > 0 && harmed && !(e.flags & def.flags & eflag::KEEP_ALIVE))
    hit_numbers_.strike(critical ? HitNumbers::Blow::Critical : HitNumbers::Blow::Plain, result & 0x3FFF, met);
  int flash_kind = 0;
  if (result == 0xC000) {  // immune: a clang, no damage
    if (e.flags & eflag::BLOOD) play_sfx(SFX_METAL_CLANG);
    if (!(e.hit_flags & 0xF)) e.hit_flags |= 0x10;
    return 2;
  }
  if (result & 0x8000) {  // absorbed: heals
    e.hp = std::min(e.max_hp, e.hp + (result & 0x3FFF));
    flash_kind = 9;
  } else {
    const int dmg = result & 0x3FFF;
    if (e.flags & eflag::BLOOD) play_sfx(hit_effect & 0x80 ? SFX_WEAPON_STAB : SFX_WEAPON_HIT);
    e.hit_flags |= e.hp < dmg * 2 ? 3 : e.hp < dmg * 4 ? 2 : 1;
    e.hp -= dmg;
    for (int i = 0; i < 10; ++i)
      if (element & kFlashElements[i]) { flash_kind = kFlashKinds[i]; break; }
  }
  e.take_hit(from_right, 0);  // the test enemies' knockback (theirs only)
  if (e.hp <= 0 && e.max_hp > 0) {
    e.hp = 0;
    defeat_enemy(e);
    if (!e.hit_effect) e.hit_effect = e.palette;
  } else {
    e.immune_for[size_t(attacker)] = invincible;
    if (!(e.flags & 0x400000)) e.stun = stun;  // FLAG_SUPPRESS_STUN
    if (!e.hit_effect && !e.flash) e.hit_effect = e.palette;
  }
  e.flash_kind = flash_kind;
  e.struck_element = element;
  e.flash = enemy_tuning::FLASH_FRAMES;
  if (is_giant(e.kind) || scylla_body(e)) spread_hit(e, struck, attacker);
  // The Hippogryph and its second box wait out the same attacker together.
  if (&e != &struck) struck.immune_for[size_t(attacker)] = e.immune_for[size_t(attacker)];
  if (e.kind == EnemyKind::Hippogryph)
    for (Enemy& p : enemies_)
      if (!p.gone && p.kind == EnemyKind::HipPart && p.tag == e.tag) p.immune_for[size_t(attacker)] = e.immune_for[size_t(attacker)];
  if (e.kind == EnemyKind::OlroxDemon)
    for (Enemy& p : enemies_)
      if (!p.gone && p.kind == EnemyKind::OlroxDemonPart && p.tag == e.tag) p.immune_for[size_t(attacker)] = e.immune_for[size_t(attacker)];
  if (e.kind == EnemyKind::ValhallaKnight)
    for (Enemy& p : enemies_)
      if (!p.gone && p.kind == EnemyKind::ValhallaPart && p.tag == e.tag) p.immune_for[size_t(attacker)] = e.immune_for[size_t(attacker)];
  return 1;
}

// Beaten, struck or broken things put others in the room (a drop, a burst)
// while the list they stand in is being gone through, and whoever does it goes
// on writing to the one he struck: so that the list doesn't move in memory
// under it, there is room in it for all that one frame can bring.
void Game::keep_room_for_more() {
  constexpr size_t MORE = 512;
  if (enemies_.capacity() - enemies_.size() < MORE) enemies_.reserve(enemies_.size() + 2 * MORE);
}

// A boss's Life Max Up lies there, or its lights are still gathering.
bool Game::boss_prize_waiting() const {
  return std::any_of(enemies_.begin(), enemies_.end(), [](const Enemy& d) {
    return !d.gone && (d.kind == EnemyKind::BossPrize || d.kind == EnemyKind::PrizeDrop) && (d.item & 0x7FFF) == prize::LIFE_VESSEL;
  });
}

void Game::beat_everything() {
  keep_room_for_more();
  for (size_t k = 0; k < enemies_.size(); ++k) {
    Enemy& e = enemies_[k];
    if (e.gone || e.defeated || e.max_hp <= 0 || e.hp == 0x7FFF || e.is_drop()) continue;
    e.hp = 1;
    hit_enemy(e, 0, 9999, 0, 0, 0, 6, 0, player_.x > e.x);
  }
}

// All of a giant brother takes a hit together: every limb flashes, is
// stunned, and can't be hit by that attacker again for as long as he can't
// (limbs checked later this frame wait one frame more, as their count goes
// down this frame).
void Game::spread_hit(const Enemy& body, const Enemy& struck, int attacker) {
  bool after = false;
  for (Enemy& p : enemies_) {
    if (&p == &struck) after = true;
    if (p.gone || p.tag != body.tag || (p.kind != EnemyKind::GiantPart && !scylla_part(p))) continue;
    if (body.defeated && scylla_part(p)) p.defeated = true;
    if (!body.defeated) {
      p.immune_for[size_t(attacker)] = body.immune_for[size_t(attacker)] + (after && &p != &struck ? 1 : 0);
      p.stun = body.stun;
    }
    if (!p.hit_effect && !p.flash) p.hit_effect = p.palette;
    p.flash_kind = body.flash_kind;
    p.flash = body.flash;
  }
}

// At 0 HP: experience (and a level, perhaps), the kill count, a drop.
void Game::defeat_enemy(Enemy& e) {
  e.defeated = true;
  e.flags |= 0x100000;  // FLAG_UNK_100000: runs even while stunned
  // A blood skeleton only falls apart: it is back when the room is entered again.
  if (e.kind != EnemyKind::BloodSkeleton && e.object >= 0 && size_t(e.object) < beaten_.size())
    beaten_[size_t(e.object)] = 1;
  const auto def_it = enemy_defs_.find(e.def_name);
  if (def_it == enemy_defs_.end()) return;
  const EnemyDef& def = def_it->second;
  const bool grows = def.exp && status_.level < 99;
  status_.add_exp(items_, def.exp, def.level);
  if (const int f = relics_.familiar(); f >= 0 && grows) status_.familiars[size_t(f)].learn(def.exp);
  if (e.flags & eflag::COUNTS_KILL) ++status_.kills;
  if (e.kind == EnemyKind::BoneScimitar) beaten_guards_ |= e.params;
  if (e.kind == EnemyKind::ArmorLord) armor_lord_beaten_ = true;
  // A drop: the chance by the enemy's flags, raised by luck, then its rare
  // item, its uncommon one or a prize (func_800FF460, func_800FF494).
  const int which = int((e.flags & (eflag::DROP_A | eflag::DROP_B)) >> 10);
  const int cutoff = kLuckCutoff[which];
  const int chance = cutoff ? cutoff + cutoff * status_.stats_total[stat::LCK] / 128 : 0;
  if (which && rand8() < chance) {
    const int rings = status_.worn(item::RING_OF_ARCANA);  // each counts the rare chances again
    int r = rand8();
    r -= (status_.stats_total[stat::LCK] + (rand8() & 0x1F)) / 20;
    r -= def.rare_rate * rings;
    int item;
    if (r < def.rare_rate) {
      item = def.rare_item;
      // Its rare drop, seen: the enemy list shows it from now on.
      if (const int entry = LibrarianLists::book_entry_of(def.table_id); entry >= 0 && entry < 19 * 8)
        status_.rare_drops_seen[size_t(entry >> 3)] |= uint8_t(1 << (entry & 7));
    } else {
      r -= def.rare_rate + def.uncommon_rate * rings;
      r -= (status_.stats_total[stat::LCK] + (rand8() & 0x1F)) / 20;
      if (r < def.uncommon_rate) {
        item = def.uncommon_item;
      } else {
        int k = rand8() % 28;
        if (!def.rare_rate) ++k;
        if (!def.uncommon_rate) ++k;
        item = kPrizeTable[std::min(k + rings, 31)];
      }
    }
    enemies_.push_back(make_drop(item, fx_floor(e.x), fx_floor(e.y)));
  }
}

// Marble Gallery's background decorations (spawn_object, "marble_bg_block").
const GameTable<uint16_t> kBgBlockSets("no0.bg_block_sets", 19);
const GameTable<uint8_t> kBgBlockAnims("no0.bg_block_anims", 52);
const GameTable<uint16_t> kBgBlockZ("no0.bg_block_z", 19);
const GameTable<uint16_t> kBgBlockBlend("no0.bg_block_blend", 19);
const GameTable<uint32_t> kBgBlockFacing("no0.bg_block_facing", 19);
// The Outer Wall's weathers to pick from (rain, clear, fog), by chance.
const GameTable<uint8_t> kNo1Weathers("game.no1_weathers", 16);
const GameTable<uint8_t> kCandleTable("lib.candle_table", 16);
const GameTable<uint8_t> kCandleTableGlow("lib.candle_table_glow", 18);
constexpr int kCandleTablePrize = 1;  // the one every candle table holds (e_candle_table.c)
const GameTable<uint32_t> kBgBlockAnimPtrs("no0.bg_block_anim_ptrs", 19);

const GameTable<int> kSubweapons("game.subweapons", 9);
// Picking up a heart, money, a vessel, a sub-weapon or a piece of equipment.
void Game::collect_drop(Enemy& d) {
  const int item = d.item & 0x7FFF;
  d.gone = true;
  if (d.object >= 0 && size_t(d.object) < room_.objects.size())
    taken_.insert(room_.id + ":" + std::to_string(d.object));
  if (d.kind == EnemyKind::EquipDrop) {
    const bool hand = item < item::NUM_HAND;
    status_.add_item(items_, hand ? item : item - item::NUM_HAND, hand);
    play_sfx(SFX_ITEM_PICKUP);
    show_notice(hand ? items_.hand_item(item).name : items_.body_item(item - item::NUM_HAND).name);
    return;
  }
  if (item == prize::SMALL_HEART || item == prize::BIG_HEART) {
    play_sfx(SFX_HEART_PICKUP);
    status_.add_hearts(item == prize::SMALL_HEART ? 1 : 5);
  } else if (const int g = prize::gold(item)) {
    play_sfx(SFX_GOLD_PICKUP);
    status_.gold = std::min(status_.gold + g, 999999);
    show_notice(kGoldTexts[item - prize::GOLD_1]);
  } else if (item == prize::HEART_VESSEL) {
    play_sfx(SFX_HEART_PICKUP);
    const int before = status_.hearts_max;
    status_.hearts_max = std::min(9999, status_.hearts_max + 5);
    status_.hearts += status_.hearts_max - before;
    ++status_.pending_heart_up;
  } else if (item == prize::LIFE_VESSEL) {
    play_sfx(SFX_HEART_PICKUP);
    status_.hp_max = std::min(9999, status_.hp_max + 5);
    status_.hp = status_.hp_max;
    ++status_.pending_hp_up;
  } else if (item >= prize::SUBWEAPON_FIRST && item <= prize::SUBWEAPON_LAST) {
    // The one carried is thrown back out behind him in its place, out of
    // reach a while (a big heart if it was the same one).
    play_sfx(SFX_ITEM_PICKUP);
    const int had = status_.subweapon, now = kSubweapons[item - prize::SUBWEAPON_FIRST];
    int& second = status_.second_subweapon;
    // With the Twin Emblem the new one comes to his hand and the one there
    // goes into the reserve, if that is empty. Switched off, the reserve is
    // out of the way; but should he pick up the one in it, the two change
    // places, so that he still has both.
    const bool twin = relics_.twin_emblem;
    if (had && had != now && second == (twin ? 0 : now)) {
      second = had;
      status_.subweapon = now;
      return;
    }
    const bool same = had && (had == now || (twin && second == now));
    if (!same) status_.subweapon = now;
    int out = same ? prize::BIG_HEART : 0;
    for (int k = 0; !out && had && k < int(kSubweapons.size()); ++k)
      if (kSubweapons[size_t(k)] == had) out = prize::SUBWEAPON_FIRST + k;
    if (out) {
      d.gone = false;
      d.object = -1;  // no longer the room's own item
      throw_back_drop(d, out, fx_floor(player_.y) + 12, player_.facing_left);
      d.immune_for[2] = same ? 0x10 : 0x60;
    }
  }
}

// The Twin Emblem: the sub-weapon in his hand and the one in reserve change
// places. Without the relic, or with nothing in reserve, nothing happens.
void Game::swap_subweapons() {
  if (!reserve()) return;
  std::swap(status_.subweapon, status_.second_subweapon);
  play_sfx(sfx::UI_MOVE);
}

int Game::prize_of(const std::string& stage, const Room::Object& o) const {
  if (o.name == "persistent_item_drop") return o.params;
  if (o.name == "candle_table") return o.params & 0x600 ? -1 : kCandleTablePrize;
  if (o.name != "breakable") return -1;
  const StageData* d = stage_data(stage);
  const size_t type = size_t(o.params >> 12);
  if (!d || type >= d->breakables.size()) return -1;
  const int drop = d->breakables[type].drop;
  return drop == -1 ? o.params & 0x1FF : std::max(drop, -1);
}

bool Game::prize_given(int which, bool broken_out) const {
  for (const Room& r : world_) {
    if (r.stage != room_.stage) continue;
    for (size_t k = 0; k < r.objects.size(); ++k)
      if (prize_of(r.stage, r.objects[k]) == which && !(broken_out && r.objects[k].name == "persistent_item_drop") &&
          taken_.count(r.id + ":" + std::to_string(k)))
        return true;
  }
  return false;
}

// A candle or another of the stage's breakables breaks: its explosion, its
// sound, the pieces it falls into, and what it held. Most hold what their
// parameters name, let go only with the Cube of Zoe (the original's
// ReplaceBreakableWithItemDrop); an urn, a jug and some busts hold a prize of
// the stage's own, given to anyone until it has been picked up.
void Game::break_prop(Prop& p) {
  if (p.broken) return;
  p.smash();
  const bool placed = p.object >= 0 && size_t(p.object) < room_.objects.size();
  const Room::Object* o = placed ? &room_.objects[size_t(p.object)] : nullptr;
  const StageData* stage = stage_data(room_.stage);
  const size_t type = o && o->name == "breakable" ? size_t(o->params >> 12) : SIZE_MAX;
  const StageData::BreakableType* kind = stage && type < stage->breakables.size() ? &stage->breakables[type] : nullptr;
  int sound = kind && kind->sound >= 0 ? kind->sound : int(SFX_CANDLE_HIT);
  if (o && o->name == "candle_table") sound = 0;  // the Long Library's break without one
  if (sound && kind && kind->sound_placed) play_sfx_at(sound, p.x - cam_x_, p.y - cam_y_);
  else if (sound) play_sfx(sound);
  if (p.object >= 0 && size_t(p.object) < beaten_.size()) beaten_[size_t(p.object)] = 1;
  enemies_.push_back(make_explosion(p.x, p.y + p.explosion_dy, p.explosion));
  enemies_.back().smoky = kind && kind->smoky;
  if (kind) pieces_.fall(kind->falls, p.x, p.y, p.x > fx_floor(player_.x), kind->burst);
  if (p.drop != -2 && p.drop != -3) {
    const int which = p.drop >= 0 ? p.drop : o ? o->params & 0x1FF : -1;
    if (!stage || which < 0 || size_t(which) >= stage->prize_drops.size() || prize_given(which)) return;
    Enemy d = make_drop(stage->prize_drops[size_t(which)], p.x, p.y, true, false);
    d.object = p.object;
    enemies_.push_back(d);
    return;
  }
  if ((!relics_.cube_of_zoe && p.drop != -3) || !o) return;
  const int item = o->params & 0xFFF;
  if (item == prize::DUMMY) return;
  enemies_.push_back(make_drop(item, p.x, p.y, false, false));
}

// How a blow shows on him: the colour he turns, the light that runs over him
// and what flies off, by its element.
void Game::show_struck(int element, bool dead) {
  struct Look { int element, colours, frames; };
  static constexpr Look kLooks[] = {
      {ELEMENT_CURSE, 0x165, 6},    {ELEMENT_POISON, 0x164, 6}, {ELEMENT_FIRE, 0x160, 16}, {ELEMENT_THUNDER, 0x102, 24},
      {ELEMENT_ICE, 0x169, 12},     {ELEMENT_CUT, 0x166, 16},   {ELEMENT_DARK, 0x164, 16}, {ELEMENT_HOLY, 0x168, 8},
  };
  const bool strong = element & ELEMENT_STRONG;
  red_tint_ = dead ? 0 : 6;  // (dying he has colours of his own)
  struck_colours_ = kRedColours;
  for (const Look& l : kLooks)
    if (!dead && (element & l.element)) {
      struck_colours_ = l.colours;
      red_tint_ = strong && (l.element & (ELEMENT_FIRE | ELEMENT_CUT)) ? 10 : l.frames;
      break;
    }
  hero_lights_.struck(element, dead);
  if (dead || !player_.armored()) hero_effects_.struck(player_, element, strong, dead);  // (the armor is only knocked over)
}

// And what is heard of it under his cry: fire bursts, a blade goes in. The
// lightning's crackle and the ice are their pictures' own (hero_effects.h).
void Game::hear_struck(int element) {
  if (player_.armored() || (element & (ELEMENT_CURSE | ELEMENT_POISON))) return;
  if (element & ELEMENT_FIRE) play_sfx(sfx::FM_EXPLODE_SWISHES);
  else if (!(element & (ELEMENT_THUNDER | ELEMENT_ICE)) && (element & ELEMENT_CUT)) play_sfx(SFX_WEAPON_STAB);
}

// A heart that he is given and doesn't pick up is seen and heard.
void Game::heart_rises() {
  hero_effects_.raise_heart(player_);
  play_sfx(SFX_HEART_PICKUP);
}

void Game::give_hearts(int n) {
  if (status_.hearts >= status_.hearts_max) return;
  status_.add_hearts(n);
  heart_rises();
}

// The player's hit: its damage by Alucard's defence and resistances
// (HandleDamage), how hard it hits, his voice; at 0 HP, death.
void Game::player_takes_hit(int amount, int element, bool from_right, bool) {
  if (dying_ || scene_safe_ || player_.hit_pending || player_.invincible_timer > 0 || player_.state == PlayerState::Hit) return;
  const bool stone = player_.state == PlayerState::Stone;
  const PlayerDamage d = handle_player_damage(status_, amount, element, stone, status_.worn(item::TALISMAN) ? (rand8() & 1) << 8 | rand8() : 0x7FFFFFFF);
  if (d.counted) hud_.hold();
  if (d.heart) heart_rises();
  if (d.healed) {
    heal_shown(d.healed);
    untouchable(12);
    return;
  }
  if (d.immune) {
    hero_lights_.shimmer(hero_light::GUARD_A);
    hero_lights_.shimmer(hero_light::GUARD_B);
    number_by_him(0);
    hero_effects_.cue(player_, maker::WORD, status_word::GUARD);
    untouchable(12);
    return;
  }
  if (d.dodged) {  // (in the armor too: he stays on his feet, and nothing shows)
    hero_effects_.cue(player_, maker::TURNED_AWAY);
    hero_lights_.shimmer(hero_light::DODGE);
    red_tint_ = 6;
    struck_colours_ = kRedColours;
    untouchable(12);
    return;
  }
  hurt_by_ = uint16_t(element);
  // In the Axe Lord armor everything that hurts knocks him over.
  const bool knocked = player_.armored() && !d.dead;
  if (!knocked && (d.stone || d.struck_stone)) {
    number_by_him(d.taken);
    if (d.struck_stone) {
      if (d.dead) { strike_down(Player::DeathBy::Stone, from_right); return; }
      player_.stone_struck = true;  // counts as a wriggle
      return;
    }
    // GetStatusAilmentTimer: 8 wriggles, up to 4 fewer with CON.
    const int con = status_.stats_total[stat::CON];
    const int fewer = std::clamp((con + rand8() % 12 - 9) / 10, 0, 4);
    player_.petrify(8 - fewer, rand8() % 64, d.dead);
    hero_effects_.cue(player_, maker::WORD, status_word::STONE);
    return;
  }
  if (d.shrugged && !d.dead && !knocked) {
    red_tint_ = 6;
    struck_colours_ = kRedColours;
    untouchable(12);
    play_sfx(VO_PAIN_A);
    number_by_him(d.taken);
    return;
  }
  if ((element & (ELEMENT_CURSE | ELEMENT_POISON)) && !d.dead) {
    const int con = status_.stats_total[stat::CON];
    if (element & ELEMENT_CURSE) status_.curse = std::max(64, 0x400 - 4 * con);
    else status_.poison = std::max(256, 0xFFF - 16 * con);
    play_sfx(sfx::VO_ALU_WHAT);
    // (In the armor the original doesn't get this far: he is only knocked over.)
    if (!knocked) hero_effects_.cue(player_, maker::WORD, element & ELEMENT_CURSE ? status_word::CURSE : status_word::POISON);
  }
  if (d.dead) {
    strike_down(element & ELEMENT_FIRE      ? Player::DeathBy::Fire
                : element & ELEMENT_THUNDER ? Player::DeathBy::Thunder
                : element & ELEMENT_ICE     ? Player::DeathBy::Ice
                                            : Player::DeathBy::Blow, from_right);
  } else {
    player_.hit(from_right, d.kind);
    flung_damage_ = d.taken;
  }
  show_struck(element, d.dead);
  // The original: a hit while guarding knocks the shield out of his hand.
  if (shield_.up()) shield_.knock_away(player_);
  number_by_him(d.taken);
  // g_SfxPainGrunts: yell, silence, pain E ... pain A.
  static constexpr int kGrunts[] = {VO_PAIN_YELL, VO_SILENCE, VO_PAIN_E, VO_PAIN_D, VO_PAIN_C, VO_PAIN_B, VO_PAIN_A};
  // Which pair by damage kind (PlayerStepHit): 4 the first, 3, 7 and 16-18
  // the second, 2 the third; any other kind (5 among them) the yell alone.
  int base = 0, pick = 0;
  switch (knocked ? 1 : d.kind) {
    case 4: base = 1; pick = 1; break;
    case 3: case 7: case 16: case 17: case 18: base = 3; pick = 1; break;
    case 2: base = 5; pick = 1; break;
    default: break;
  }
  if (!d.dead) {
    play_sfx(kGrunts[base + (pick ? rand8() & 1 : 0)]);
    hear_struck(element);
  }
}

// At 0 HP: his death begins, and the count to his coming back.
void Game::strike_down(Player::DeathBy by, bool from_right) {
  dying_ = DEATH_LIMIT;
  red_tint_ = 0;
  player_.die(by, from_right);
  play_sfx(VO_DEATH);
}

// Hurled into something (Player::crash_hurts): half of what the blow took,
// less his defence.
void Game::crash_hurts_him() {
  const PlayerDamage d = handle_player_damage(status_, flung_damage_ / 2, 2, false,
                                              status_.worn(item::TALISMAN) ? (rand8() & 1) << 8 | rand8() : 0x7FFFFFFF);
  hud_.hold();  // (whatever came of it, even death: func_80113D7C)
  if (d.heart) heart_rises();
  number_by_him(d.taken);
  if (d.dead) { strike_down(Player::DeathBy::Blow, player_.hit_from_right); return; }
  red_tint_ = 4;
  struck_colours_ = kRedColours;
  play_sfx(rand8() & 1 ? VO_PAIN_C : VO_PAIN_D);
}

// Who hits whom this frame (the original's HitDetection, after every
// entity's update). The player's attacks hit what can be hit; what touches
// the player hurts him, or (drops) is picked up.
void Game::resolve_combat() {
  const Rect attack = player_.attack_box();
  const Rect hurt = player_.hurtbox();
  const int px = fx_floor(player_.x);
  // The swing's numbers: the hand's attack (with the equipment and stats),
  // its element, a critical chance, stun and the frames before it can hit
  // the same enemy again.
  const int hand = player_.swing.hand;
  // (A special move swings with a record of its own.)
  const int item_id = player_.swing.active && player_.swing.data && player_.swing.item >= 0 ? player_.swing.item
                                                                                            : status_.equipment[size_t(hand)];
  const bool own_record = item_id >= item::NUM_HAND;
  const ItemDb::Hand& weapon = items_.hand_item(own_record ? 0 : item_id);
  const int swing_slot = hand ? 5 : 0;
  int atk = own_record || item_id != status_.equipment[size_t(hand)] ? item_stats(item_id, hand).attack
                                                                     : status_.attack_hands[size_t(hand)] / (status_.poison > 0 ? 2 : 1);
  int element = weapon.element ? weapon.element : 0x20;
  int stun = weapon.stun, invincible = weapon.invincibility ? weapon.invincibility : 10;
  const WeaponData::Equip* we = weapons_ ? weapons_->equip(item_id) : nullptr;
  int hit_effect = weapon.hit_effect;
  if (we) {
    stun = we->stun;
    invincible = we->invincibility ? we->invincibility : invincible;
    if (own_record) { element = we->element ? we->element : 0x20; hit_effect = we->hit_effect; }
  }
  if (!player_.swing.data) { atk = std::max(atk, damage::SWORD); }
  if (blood_swing_.doubled && player_.swing.active && blood_swing_.swing == player_.swing.id) atk *= 2;
  const int crit = weapon.critical + isqrt_int(status_.stats_total[stat::LCK] * 2 + (rand8() & 15)) - 5;
  // The castle's breakable things and the trapdoor: hits and touches, as
  // the original's HitDetection gives them (read in their next update).
  mechanisms_.attack(attack, atk, invincible);
  // Thrown sub-weapons hit what can be hit, each piece on its own account,
  // an enemy once per its table's invincibility (subweapons.h).
  for (SubShot& s : subs_.shots) {
    if (!s.can_hit || s.box.empty()) continue;
    const SubweaponDef& d = subweapon_table_.defs[size_t(std::clamp(s.weapon, 0, 12))];
    for (Enemy& e : enemies_) {
      if (e.gone || e.defeated || !e.can_be_hit() || e.immune_for[size_t(s.slot)] || !overlaps(s.box, e.body())) continue;
      hit_enemy(e, s.slot, sub_stats(s.weapon).attack, d.element ? d.element : 0x20, 0, d.stun,
                d.invincible ? d.invincible : 16, d.hit_effect, fx_floor(s.x) > fx_floor(e.x), s.box);
      s.hit_something = true;
    }
    mechanisms_.attack(s.box, d.attack, d.invincible ? d.invincible : 16);
    for (Prop& p : props_) {
      const Rect box = p.hitbox();
      if (!box.empty() && overlaps(s.box, box)) { break_prop(p); s.hit_something = true; }
    }
  }
  hands_hit();
  familiar_hits();
  gas_hits();
  armor_hits();
  for (const Effect& f : effects_)
    if (f.kind == Effect::Fireball && f.age <= 1000) mechanisms_.attack(f.box(), f.attack, f.invincible);
  if (!dying_) mechanisms_.touch(hurt);
  // The laboratory's spikes hurt on contact (their attack and element).
  if (!dying_)
    for (const Hazard& hz : mechanisms_.hazards)
      if (overlaps(hurt, hz.box)) {
        player_takes_hit(hz.attack, hz.element, hz.box.x + hz.box.w / 2 > px, false);
        break;
      }
  // The room's own spikes strike as a foe does, unless the Spike Breaker breaks them.
  if (!player_.spike_proof)
    if (const int at = player_.spike_in_him(room_); at >= 0)
      player_takes_hit(damage::SPIKES, ELEMENT_CUT | damage::spikes_kind(room_.stage), at > px, false);
  // The shield held up (shield.h): its box breaks the shots it meets
  // (attacker slot 4) and leaves enemies as they are, unless its power is on;
  // and, Requiem's own rule, a blow landing more on the shield than on him is
  // stopped, with the clang and nothing more.
  const Rect guard = weapons_ && !dying_ ? shield_.hitbox(player_, *weapons_) : Rect{};
  const WeaponData::Equip* guard_equip = weapons_ && shield_.up() ? weapons_->equip(shield_.item) : nullptr;
  bool blocked_any = false;
  // Of an enemy's box: a shield stops it, and breaks it as it does.
  constexpr int MEETS_SHIELD = 4, BREAKS_ON_SHIELD = 8;
  auto block = [&](Enemy& e) {
    // Stopped at the shield: Alucard slides back a little on the ground, and
    // the enemy's touch doesn't count again for a moment.
    e.immune_for[2] = std::max(e.immune_for[2], shield_tuning::BLOCK_PAUSE);
    const bool enemy_right = fx_floor(e.x) > px;
    if (player_.contact.ground) player_.vx = enemy_right ? -shield_tuning::RECOIL : shield_tuning::RECOIL;
    if (!blocked_any) play_sfx(SFX_METAL_CLANG);
    blocked_any = true;
    ++blocks_;
    shield_.stop(e.hitbox_state & BREAKS_ON_SHIELD);
  };
  // A blow by box: stopped at the shield, or a hit (knocking the shield away).
  auto blow = [&](Enemy& e, const Rect& box, int damage, int element) {
    const BlockShare share = block_share(box, guard, hurt);
    if (share.blocked()) { block(e); return; }
    // The wraith's hook pulls him toward the wraith: knocked back the
    // other way (the wraith is where the hook was thrown from).
    // A spout's sideways jet pushes him the way its water runs.
    bool from_right = fx_floor(e.x) > px;
    if (e.kind == EnemyKind::WraithHook) from_right = fx_floor(e.aux_x) < px;
    if (e.kind == EnemyKind::SpoutJet && e.params) from_right = e.params == 1;
    if (share.body > 0) player_takes_hit(damage, element, from_right);
  };
  for (size_t k = 0; k < enemies_.size(); ++k) {
    Enemy& e = enemies_[k];
    if (e.gone || !e.hitbox_state || e.defeated) continue;
    const Rect body = e.body();
    if (body.empty()) continue;
    for (int& t : e.immune_for) if (t) --t;
    bool touched = false;
    if (!guard.empty() && e.can_be_hit() && !e.immune_for[4] && overlaps(guard, body)) {
      const bool projectile = e.kind == EnemyKind::Fireball || e.kind == EnemyKind::WaterBlast;
      const int kind_of_box = e.hitbox_state;
      const int wait = guard_equip && guard_equip->invincibility ? guard_equip->invincibility : 6;
      if (shield_strikes()) {
        const HitStats power = item_stats(kAlucardSpell, player_.guard_hand);
        if (hit_enemy(e, 4, power.attack, power.element, 0, guard_equip ? guard_equip->stun : 0, wait, 0, px > fx_floor(e.x), guard))
          shield_struck();
      } else if (breaks_on_shield(e.kind)) {
        hit_enemy(e, 4, 1, 0, 0, guard_equip ? guard_equip->stun : 0, wait, 0, px > fx_floor(e.x), guard);
      } else {
        e.immune_for[4] = wait;  // an enemy, or what it holds: nothing happens to it
      }
      if (projectile || (kind_of_box & MEETS_SHIELD)) shield_.stop(projectile || (kind_of_box & BREAKS_ON_SHIELD));
      if (projectile) {  // destroyed by the hit: blocked
        if (!blocked_any) play_sfx(SFX_METAL_CLANG);
        blocked_any = true;
        ++blocks_;
        continue;
      }
    }
    if (e.can_be_hit()) {
      if (overlaps(attack, body) && !e.immune_for[size_t(swing_slot)]) {
        const bool bleeds = (element & 0x40) && (e.flags & eflag::BLOOD);
        const int ex = fx_floor(e.x), ey = fx_floor(e.y);
        const int struck = hit_enemy(e, swing_slot, atk, element, crit, stun, invincible, hit_effect, px > ex, attack);
        if (struck == 1 && status_.metamorphosis > 0 && bleeds) {
          HandContext hc = hand_context(0, 0);
          hands_.blood(ex, ey, hc);
        }
        touched = true;
      }
      for (Effect& f : effects_) {
        if (touched || f.kind != Effect::Fireball || f.age > 1000 || e.immune_for[1]) continue;
        if (overlaps(f.box(), body)) {
          hit_enemy(e, 1, f.attack, f.element, 0, f.stun, f.invincible, 0, f.fx_vx < 0, f.box());
          f.age = 1001;
          touched = true;
        }
      }
    }
    if (touched || dying_ || !(e.hitbox_state & 1) || e.immune_for[2]) continue;
    if (e.is_drop()) {
      if (overlaps(hurt, body)) collect_drop(e);
      continue;
    }
    if (e.def_name == "relic_orb") {
      if (overlaps(hurt, body)) {
        relics_.obtain(e.params);
        // The US release plays no sound of its own here: the pick-up is
        // counted and announced with the level-up fanfare (func_800FE044).
        ++status_.pending_relics;
        const std::string name = e.params < int(items_.relics.size()) ? items_.relics[size_t(e.params)].name : "";
        relic_msg_ = RelicMessage{"Obtained " + (name.empty() ? "relic" : name), 7, 0};
        e.gone = true;
        if (e.object >= 0) beaten_[size_t(e.object)] = 1;
      }
      continue;
    }
    if (e.hurts_on_contact() && (overlaps(hurt, body) || overlaps(guard, body))) {
      if (overlaps(hurt, body)) e.hit_flags = 0x80;
      blow(e, body, e.contact_damage, e.element);
    }
    const Rect bite = e.bite_box();
    if (!bite.empty() && !e.immune_for[2] && (overlaps(hurt, bite) || overlaps(guard, bite)))
      blow(e, bite, e.bite_damage, e.bite_element < 0 ? e.element : e.bite_element);
  }
  for (Prop& p : props_) {
    const Rect box = p.hitbox();
    if (box.empty()) continue;
    if (overlaps(attack, box)) { break_prop(p); continue; }
    for (Effect& f : effects_) {
      if (f.kind == Effect::Fireball && f.age <= 1000 && overlaps(f.box(), box)) {
        break_prop(p);
        f.age = 1001;
        break;
      }
    }
  }
}

// Every entity's update for the frame (the stage's Update): off-camera ones
// go by their flags, a flashing one takes its flash palette, a stunned one
// waits (unless it is dying), then each runs its own behaviour.
void Game::update_entities() {
  EnemyContext c;
  c.room = &room_;
  c.player_x = fx_floor(player_.x);
  c.player_y = fx_floor(player_.y);
  c.player_facing_left = player_.facing_left;
  c.player_dead = status_.hp <= 0;
  c.player_special = player_.swing.active && player_.swing.item < 0;
  c.player_striking = player_.swing.active && player_.swing.timer < 4;
  c.attack_tapped = (pad_tapped_ & BTN_ATTACK) != 0;
  c.view_left = view_x();
  c.view_right = view_x() + view_w_;
  if (weapons_ && !dying_ && shield_.up()) c.guard = shield_.hitbox(player_, *weapons_);
  bool guard_met = false;
  c.guard_met = &guard_met;
  c.bound_left = cam_bounds_[2] > 0 ? cam_bounds_[0] : 0;
  c.bound_right = cam_bounds_[2] > 0 ? cam_bounds_[2] : room_.pixel_width();
  c.cam_x = cam_x_;
  c.cam_y = cam_y_;
  c.timer = frame_;
  c.random = [this] { return int(next_random() >> 24) & 0xFF; };
  std::vector<Enemy> spawned;
  c.spawned = &spawned;
  c.sounds = &sound_events_;
  const auto sd = stage_data_.find(room_.stage);
  if (sd != stage_data_.end() && !sd->second.einit.empty()) c.einit = &sd->second.einit;
  if (sd != stage_data_.end() && !sd->second.part_layouts.empty()) c.layouts = &sd->second.part_layouts;
  if (sd != stage_data_.end() && !sd->second.prize_drops.empty()) c.prizes = &sd->second.prize_drops;
  c.relics_found = relics_.found;
  c.twin = twin_.active ? &twin_.link : nullptr;
  c.lib_fight = lib_demon_.active ? &lib_demon_.flags : nullptr;
  c.kara_fight = kara_.active ? &kara_.flags : nullptr;
  c.hip_fight = hip_.active ? &hip_.flags : nullptr;
  c.lair = lair_.active ? &lair_ : nullptr;
  c.player_grounded = player_.contact.ground;
  c.player_attacking = player_.swing.active;
  c.player_jumping = player_.state == PlayerState::Jump;
  c.player_vx = player_.vx;
  if (ric_.active) {
    ric_.cues = &cutscene_flags_;
    ric_.glasses = status_.equipment[slot::HEAD] == item::HOLY_GLASSES;
    c.ric = &ric_;
  }
  if (dream_.active) {
    dream_.cues = &cutscene_flags_;
    dream_.cursed = status_.curse > 0;
    dream_.catchable = status_.hp > 0 && !dying_ && player_.invincible_timer == 0 && !player_.hit_pending && [&] {
      switch (player_.state) {
        case PlayerState::Crouch: case PlayerState::Mist: case PlayerState::UnmorphMist:
        case PlayerState::Stone: case PlayerState::Hit: case PlayerState::Grabbed: return false;
        default: return true;
      }
    }();
    c.dream = &dream_;
  }
  c.scylla = scylla_stage() ? &scylla_ : nullptr;
  std::vector<std::string> tile_swaps;
  c.tile_swaps = &tile_swaps;
  c.dop = dop_.active ? &dop_ : nullptr;
  c.player_walking = player_.state == PlayerState::Walk;
  c.player_crouching = player_.state == PlayerState::Crouch;
  c.player_bat = player_.state == PlayerState::Bat || player_.state == PlayerState::UnmorphBat;
  c.player_wolf = player_.state == PlayerState::Wolf || player_.state == PlayerState::UnmorphWolf;
  c.player_sitting = player_.state == PlayerState::Stand && player_.sub == sub::CHAIR_SIT;
  c.player_seat = -1;
  for (const Mechanism& m : mechanisms_.list)
    if (m.kind == Mechanism::Kind::Chair && m.step == 4) c.player_seat = fx_floor(m.x);
  c.player_threw = threw_timer_ > 0;
  c.player_casting = cast_timer_ > 0;
  c.everyone = &enemies_;
  c.alcove_water = castle_flags_.no4_water;
  c.defs = &enemy_defs_;
  bool shake = false;
  c.shake = &shake;
  if (water_index_ >= 0 && sd != stage_data_.end() && size_t(water_index_) < sd->second.water.size()) {
    c.water_top = sd->second.water[size_t(water_index_)][3];
    c.water_bottom = sd->second.water[size_t(water_index_)][4];
  } else if (sd == stage_data_.end() || sd->second.water.empty()) {
    // A pack's own stage: its water tiles. The surface is the highest one's
    // top, the bottom the room's (the mermen swim between them).
    for (int y = 8; y < room_.pixel_height(); y += 16) {
      bool found = false;
      for (int x = 8; x < room_.pixel_width() && !found; x += 16) found = water_tile(x, y);
      if (found) { c.water_top = y - 8; c.water_bottom = room_.pixel_height(); break; }
    }
  }
  // A spell, a talk (the original's pauseEnemies): all of them stand still,
  // the dying too. The stopwatch lets those die, and moves on a few others.
  const bool all_held = hands_.holds_world() || familiar_holds_ || mechanisms_.hold_enemies || chapel_meeting_.holding() ||
                        richter_scene_.guide == RichterScene::kThrone;
  const bool watch = subs_.time_stop > 0;
  StoppedTime stopped;
  if (watch && !all_held) stopped.look(enemies_, c.timer);
  for (Enemy& e : enemies_) {
    if (e.gone) continue;
    if (all_held && !e.is_drop() && !e.is_effect()) continue;
    if (e.step) {
      if (e.flags & eflag::DESTROY_OFF) {
        const auto [at_x, at_y] = leaving_point(e);
        const int sx = at_x - cam_x_, sy = at_y - cam_y_;
        // The original's limits around its screen, wider by the picture's
        // extra width like the spawn window (spawn_objects): otherwise an
        // enemy placed in the wider view's edge is removed the frame it
        // appears, and can't come back until its spot leaves the window.
        const int extra = view_extra();
        const bool out = (e.flags & eflag::DESTROY_BARELY_OFF)
                             ? (sx < -64 - extra || sx > 320 + extra || sy < -64 || sy > 288)
                             : (sx < -128 - extra || sx > 384 + extra || sy < -128 || sy > 352);
        if (out) { e.gone = true; continue; }
      }
      if (e.flash) {
        e.palette = kHitPalettes[size_t(e.flash_kind * 2 + (e.flash & 1))];
        if (--e.flash == 0) { e.palette = e.hit_effect; e.hit_effect = 0; }
      }
      if (e.stun) {
        --e.stun;
        if (!(e.flags & 0x100000)) continue;
      }
    }
    if (watch && !stopped.moves(e, enemies_)) continue;
    if (e.kind == EnemyKind::PrizeDrop && e.step == 0 && status_.subweapon) {
      // A sub-weapon he already carries comes out as a big heart (either of the two, with the Twin Emblem).
      const int sub = (e.item & 0x7FFF) - prize::SUBWEAPON_FIRST;
      if (sub >= 0 && sub <= prize::SUBWEAPON_LAST - prize::SUBWEAPON_FIRST &&
          (kSubweapons[size_t(sub)] == status_.subweapon || kSubweapons[size_t(sub)] == reserve()))
        e.item = prize::BIG_HEART;
    }
    const size_t made = spawned.size();
    if (e.def_name != "relic_orb") e.update(c);  // the orb floats by update_relic_orbs
    if (watch) StoppedTime::made_by(e, spawned, made);
    e.hit_flags = 0;
  }
  if (guard_met) shield_.stop(false);
  for (Enemy& n : spawned) enemies_.push_back(std::move(n));
  for (const std::string& t : tile_swaps) room_.apply_swap(t);
  if (shake) shake_.start(CameraShake::Small);  // Hammer's blow
  // A twin boss being carried hangs under the flyer.
  if (twin_.active && twin_.link.carrying)
    for (Enemy& e : enemies_)
      if (!e.gone && e.kind == EnemyKind::TwinGround) { e.x = twin_.link.carry_x; e.y = twin_.link.carry_y; }
  // A shattered cloche lets its sub-weapon go: it falls and can be picked up.
  for (const Enemy& cl : enemies_)
    if (cl.kind == EnemyKind::Cloche && cl.step >= 2)
      for (Enemy& d : enemies_)
        if (d.held && d.anchor == cl.object) {
          d.held = false;
          d.step = 0;
          d.vx = d.vy = 0;
        }
  // An entity that came from a room object frees its slot as it goes (it
  // comes back when its place scrolls into view again).
  for (const Enemy& e : enemies_)
    if (e.gone && e.object >= 0 && size_t(e.object) < object_slot_.size() && !e.is_drop()) despawn_object(e.object);
  std::erase_if(enemies_, [](const Enemy& e) { return e.gone; });
}

// The flag that keeps the current stage's name banner from showing again
// (nullptr: a stage whose banner isn't known).
bool* Game::stage_name_flag() {
  if (room_.stage == "nz0") return &castle_flags_.lab_name;
  if (room_.stage == "no0") return &castle_flags_.no0_name;
  if (room_.stage == "no1") return &castle_flags_.no1_name;
  if (room_.stage == "nz1") return &castle_flags_.nz1_name;
  if (room_.stage == "no4") return &castle_flags_.no4_name;
  if (in_dream()) return &castle_flags_.dream_name;
  return nullptr;
}
// The upper castle's stages, and the Long Library, keep theirs among CastleFlags::upper.
static bool upper_name_flag(const std::string& stage, UpperFlag& f) {
  if (stage == "dai") f = UpperFlag::ChapelName;
  else if (stage == "top") f = UpperFlag::KeepName;
  else if (stage == "chi") f = UpperFlag::MineName;
  else if (stage == "cat") f = UpperFlag::CatacombsName;
  else if (stage == "no2") f = UpperFlag::OlroxName;
  else if (stage == "are") f = UpperFlag::ColosseumName;
  else if (stage == "nch") f = UpperFlag::ChannelName;
  else if (stage == "lib") f = UpperFlag::LibraryName;
  else return false;
  return true;
}
int Game::stage_name_state() {
  UpperFlag f;
  if (upper_name_flag(room_.stage, f)) return castle_flags_.has(f) ? 1 : 0;
  const bool* shown = stage_name_flag();
  return shown ? int(*shown) : -1;
}
void Game::mark_stage_name_shown() {
  UpperFlag f;
  if (upper_name_flag(room_.stage, f)) castle_flags_.set(f);
  else if (bool* shown = stage_name_flag()) *shown = true;
}

// What Marble Gallery's clock room reads: the play time, the rings worn and
// the stopwatch.
// The Ferryman's talk as Alucard first boards his boat (st/no4
// cutscene.c, EntityCutscene): the left script for the boat with
// parameter 1, the right one for 0; once had, it is passed over and the
// boat rows at once (the cutscene's bit 7).
void Game::start_ferry_talk(int boat) {
  const bool met = boat ? castle_flags_.met_ferryman_1 : castle_flags_.met_ferryman_2;
  const auto cs = cutscenes_.find(room_.stage);
  if (met || dialogue_.active || cs == cutscenes_.end() || int(cs->second.scripts.size()) < 2) {
    cutscene_flags_ = 0x80;
    return;
  }
  cutscene_flags_ = 0;
  dialogue_.glyphs = &glyphs_;
  dialogue_.start(cs->second, boat ? 0 : 1, glyphs_.font == nullptr);
  ferry_talk_ = boat;
}

// Maria's chamber (center_chamber.cpp): what its platform asked for this
// frame. Its talk is the Center's only script; without the converted script
// there is nothing to say, so the glasses change hands at once.
void Game::update_chamber_scene() {
  constexpr uint32_t SET_OFF = 1, TALK_DONE = 2, HAND_OVER = 8;
  cutscene_flags_ |= mechanisms_.chamber_flags;
  if (mechanisms_.chamber_talk) {
    cutscene_flags_ = SET_OFF;
    const auto cs = cutscenes_.find("cen");
    if (cs != cutscenes_.end() && !cs->second.empty()) {
      dialogue_.glyphs = &glyphs_;
      dialogue_.start(cs->second, 0, glyphs_.font == nullptr);
    } else {
      cutscene_flags_ |= TALK_DONE | HAND_OVER;
      chamber_scene_done();
    }
  }
  if (mechanisms_.chamber_gift) {
    Enemy glasses = make_drop(0x80 + item::NUM_HAND + item::HOLY_GLASSES, fx_floor(player_.x), fx_floor(player_.y));
    collect_drop(glasses);
  }
  if (mechanisms_.chamber_bottom) cam_bounds_[3] = mechanisms_.chamber_bottom;
}

// The meeting is over: the castle remembers it, and the time it took.
void Game::chamber_scene_done() {
  constexpr int GLASSES_EVENT = 24;  // TIMEATTACK_EVENT_GET_HOLYGLASSES
  castle_flags_.met_maria_cen = true;
  status_.record(GLASSES_EVENT);
}

constexpr int kSoulOfBat = 0;  // the relic's number

void Game::set_clock_inputs() {
  auto ring = [](int id) { return id == item::GOLD_RING || id == item::SILVER_RING; };
  mechanisms_.play_frames = status_.frames;
  mechanisms_.rings = ring(status_.equipment[slot::OTHER_1]) && ring(status_.equipment[slot::OTHER_2]);
  mechanisms_.time_stopped = subs_.time_stop > 0;
  mechanisms_.merman_statue = relics_.merman_statue;
  mechanisms_.can_be_bat = relics_.has(kSoulOfBat);
  mechanisms_.cutscene_flags = cutscene_flags_;
  // (The push itself may be set up after the trapdoor: the game not yet begun tells.)
  mechanisms_.shoved_in = !opening_done_ && std::any_of(room_.objects.begin(), room_.objects.end(),
                                                         [](const Room::Object& o) { return o.name == "castle_door_transition"; });
}

uint32_t Game::next_random() {
  rng_ ^= rng_ << 13;
  rng_ ^= rng_ >> 17;
  rng_ ^= rng_ << 5;
  return rng_;
}

// Room 18's elevator button's own blood skeleton (Enemy::tag).
constexpr int kButtonSkeleton = 0x4000;

void Game::start_room_scenery() {
  stage_name_ = StageNameBanner{};  // the banner goes with its room
  notice_ = Notice{};  // and so does the box in the corner, whatever it names, with the time it had left
  enter_room_colours();
  // A save room sets its coffin's colours on the way in (func_801042C4).
  if (room_.save_room) palette_fx_.start(SaveCoffin::kRoomColours);
  else loaded_quiet_ = false;
  coffin_.reset();  // spent only until the room is entered again
  if (room_.id == dream::BEDROOM) start_bedroom_coffin();
  if (!message_box_.passage) message_box_ = MessageBox{};  // (that news isn't about the room: it goes with him)
  relic_sparkles_.clear();  // a relic's sparkles stay in its room
  zombie_spawner_ = ZombieSpawner{};
  merman_spawner_ = -1;
  ghost_spawners_.clear();
  guard_spawners_.clear();
  medusa_spawners_.clear();
  camera_locks_.clear();
  cam_bounds_ = {0, 0, room_.pixel_width(), room_.pixel_height()};
  clear_loose_stones(room_);
  room_ends_ = filled_ends(room_);  // as he finds it: no bar comes or goes while he is there
  water_index_ = -1;
  water_count_ = 0;
  water_fx_.clear();
  cavern_.enter(room_);
  crypt_.enter(room_, castle_flags_.has(UpperFlag::SpikesLit));
  warp_.enter(room_, fx_floor(player_.x));
  castle_flags_.warps |= warp_.opens();
  if (room_.stage == "np3") castle_flags_.set(UpperFlag::LaterEntrance);
  sky_flashes_.clear();
  wildlife_.clear();
  marble_sky_.clear();
  chapel_sky_ = ChapelSky{};
  if (room_.stage != "dai") confession_bells_ = false;
  if (room_.loading_room) play_sfx(Mixer::FADE_OUT);
  if (quiet_room(room_)) familiar_song_.stop();  // hers too
  if (room_.stage == "dai" || room_.stage == "bo5")
    for (const Room::Object& o : room_.objects) {
      if (o.name == "clouds" && !chapel_sky_.here) {
        chapel_sky_.here = true;
        chapel_sky_.anchor_x = o.x;
      }
      chapel_sky_.night |= o.name == "staircase";
    }
  castle_door_ = CastleDoor{};
  door_ = DoorPush{};
  run_ = OpeningRun{};
  bridge_ = CastleBridge{};
  props_.clear();
  red_doors_.clear();
  room_fgs_.clear();
  death_ = DeathEncounter{};
  clock_meeting_ = ClockMeeting{};
  hip_meeting_ = HipMeeting{};
  chapel_meeting_ = ChapelMeeting{};
  arena_scene_ = ArenaScene{};
  mechanisms_.arena_gates = 0;
  maria_ = MariaScene{};
  dialogue_ = Dialogue{};
  cutscene_flags_ = 0;
  ferry_talk_ = -1;
  sky_swirl_ = false;
  mechanisms_.clear();
  twin_ = TwinBossFight{};
  lib_demon_ = LibDemonFight{};
  kara_ = KarasumanFight{};
  hip_ = HippogryphFight{};
  lair_ = LairFight{};
  hip_prize_out_ = false;
  ric_ = RichterFight{};
  richter_scene_ = RichterScene{};
  richter_talks_ = 0;
  scene_safe_ = false;
  enter_dream_stage();
  librarian_ = LibrarianScene{};
  dop_ = DopFight{};
  room_.solids.clear();
  subs_.clear();
  hands_.clear();
  shield_fx_.clear();
  flash_ = 0;
  hand_items_.food.clear();
  // The trapdoor's flag lives in the stage's own code: forgotten once the stage is left.
  if (room_.stage != flags_stage_) {
    castle_flags_.trapdoor = castle_flags_.no1_rising = false;
    flags_stage_ = room_.stage;
    hud_.show_now();  // as the original's display is made anew with each stage (DrawHud)
    scylla_ = ScyllaFight{};
    mechanisms_.ct_gears = mechanisms_.ct_bridge = 0;
    mechanisms_.arena_lift_stop = 1;
    mechanisms_.arena_lift_y = 385;
    for (int& t : mechanisms_.ct_gear_turn) t = 0;
    // The Outer Wall's weather is picked again on every change of stage,
    // once it has been seen (dra/game_handlers.c, the stage loading step).
    if (castle_flags_.no1_weather & 0x80) castle_flags_.no1_weather = 0x80 + kNo1Weathers[size_t(rand8() & 0xF)];
  }
  if (scylla_stage()) {
    scylla_.boss_beaten = castle_flags_.scylla;
    scylla_.wyrm_beaten = castle_flags_.scylla_wyrm;
    scylla_.enter(room_);
  }
  sky_angle_ = 0;
  lightning_idle_ = false;
  for (const Room::Object& o : room_.objects)
    if (o.name == "bg_lightning" && (o.params & 0x100)) lightning_idle_ = true;
  const size_t n = room_.objects.size();
  slot_owner_.assign(256 + n, -1);  // the original's 256 slots, then one each for slotless objects
  object_slot_.assign(n, -1);
  in_view_.assign(n, 0);
  beaten_.assign(n, 0);
  pieces_.clear();
  bg_blocks_.clear();
  lightning_ = Lightning{};
  if (room_.lightning) lightning_.step = 0;  // the first flash right away
}

void Game::spawn_object(int i) {
  const Room::Object& o = room_.objects[size_t(i)];
  if (o.mode == 0x8000) return;
  int slot = (o.slot >= 0 && o.slot < 256) ? o.slot : 256 + i;
  int owner = slot_owner_[size_t(slot)];
  if (owner == i) return;
  // Candles far enough apart share a slot, since the original's window never
  // holds both. A wider picture's can: the second would be missing, so each
  // has a slot of its own unless the original's window has them both too.
  const auto candle = [](const Room::Object& c) { return c.name == "breakable" || c.name == "candle_table"; };
  const auto near = [&](const Room::Object& c) {
    return c.x >= cam_x_ - 0x40 && c.x <= cam_x_ + 0x140 && c.y >= cam_y_ - 0x40 && c.y <= cam_y_ + 0x120;
  };
  if (const Room::Object* other = owner >= 0 ? &room_.objects[size_t(owner)] : nullptr;
      other && candle(o) && candle(*other) && !(near(o) && near(*other))) {
    slot = 256 + i;
    owner = slot_owner_[size_t(slot)];
  }
  if (owner >= 0) {
    if (o.mode != 0xA000) return;  // wait for the slot to be free
    despawn_object(owner);
  }
  if (beaten_[size_t(i)]) return;  // broken or beaten: not again until the room is left
  slot_owner_[size_t(slot)] = i;
  object_slot_[size_t(i)] = slot;
  Prop p;
  if (o.name == "castle_bridge") bridge_ = CastleBridge{true};
  else if (o.name == "push_alucard") { run_ = OpeningRun{}; run_.active = true; }
  else if (o.name == "castle_door_transition") { door_ = DoorPush{}; door_.active = !opening_done_; }
  else if (o.name == "end_confessional_chime") confession_bells_ = false;  // and the stage's music from its start
  else if (o.name == "room_foreground") {
    RoomForeground fg;
    if (make_room_foreground(i, o.x, o.y, o.params, fg)) {
      fg.slot = o.slot;  // (kept in drawing order: the lowest slot last, on top)
      room_fgs_.insert(std::find_if(room_fgs_.begin(), room_fgs_.end(),
                                    [&fg](const RoomForeground& f) { return f.slot < fg.slot; }), fg);
    }
  }
  else if ((set_clock_inputs(), mechanisms_.spawn(o, i, room_, player_, cam_y_, castle_flags_))) {  // castle_mechanisms.h
    // The tables and chairs by the save room take the stage's colours for
    // their set (its EInit entry).
    if (o.name == "ow_furniture" && !mechanisms_.list.empty()) {
      Mechanism& m = mechanisms_.list.back();
      const auto sd = stage_data_.find(room_.stage);
      if (sd != stage_data_.end())
        for (const auto& in : sd->second.einit)
          if (in[0] == m.set) { m.palette = in[3]; break; }
    }
    // The confessional's chairs each bring the ghost across the screen from
    // them, at a screen place of its own: the priest's (176, 128) by the
    // left chair, the penitent's (64, 128) by the right; wicked half the time.
    const bool has_ghost = std::any_of(enemies_.begin(), enemies_.end(), [&](const Enemy& e) {
      return !e.gone && e.kind == EnemyKind::ConfessionalGhost && e.turn == o.x;
    });
    if (o.name == "chair" && room_.stage == "dai" && (o.params & 0x300) && !has_ghost) {
      Enemy g = make_enemy(EnemyKind::ConfessionalGhost, 0, 0);
      const bool left = o.params & 0x100;
      // The penitent's side brings the bells, which go on in the rooms beside
      // it until one stops them (end_confessional_chime).
      if (!left) confession_bells_ = true;
      g.x = fx_from_int(cam_x_ + (left ? 176 : 64));
      g.y = fx_from_int(cam_y_ + 128);
      g.params = (left ? 0 : 1) | ((rand8() & 1) ? 0x100 : 0);
      g.turn = o.x;
      g.path = {cam_x_, cam_y_};
      g.hitbox_state = 0;
      g.half_w = g.half_h = 0;
      g.flags = 0;
      g.tag = ++tags_;
      enemies_.push_back(g);
    }
    // Room 18's elevator button comes with its blood skeleton, at y 344 over it.
    if (o.name == "blood_skel_elev_button") {
      const auto def = enemy_defs_.find("blood_skeleton");
      if (def != enemy_defs_.end()) {
        Enemy e = make_enemy(def->second, o.x, 344);
        e.params = o.params;  // the button's own (0: a skeleton like the rest)
        e.tag = kButtonSkeleton;
        enemies_.push_back(e);
      }
    }
  }
  else if (o.name == "death_sky_swirl") {
    // Gone for good once the castle has been robbed (IVE_BEEN_ROBBED).
    if (!robbed_) { sky_swirl_ = true; sky_angle_ = 0; }
  }
  else if ((o.name == "unk4b" || o.name == "cutscene") && room_.stage == "nz0") {
    // The laboratory's meeting (E_UNK4B, EntityCutscene): once, and only
    // for Alucard. Its script brings in the walker and the visitor
    // (maria_scene.h); without the converted script there is no scene.
    const auto cs = cutscenes_.find("nz0");
    if (!castle_flags_.met_maria && !dialogue_.active && cs != cutscenes_.end() && !cs->second.empty()) {
      maria_ = MariaScene{};
      cutscene_flags_ = 0;
      dialogue_.glyphs = &glyphs_;
      dialogue_.start(cs->second, 0, glyphs_.font == nullptr);
    }
  }
  else if (o.name == "cutscene" && room_.stage == "mar") {
    // The clock room's meeting (clock_meeting.h). Without the converted
    // script there is nothing to say: it counts as had.
    const auto cs = cutscenes_.find("mar");
    if (cs == cutscenes_.end() || cs->second.empty()) status_.record(ClockMeeting::kEvent);
    else if (!status_.recorded(ClockMeeting::kEvent) && !dialogue_.active) {
      clock_meeting_ = ClockMeeting{};
      cutscene_flags_ = 0;
      dialogue_.glyphs = &glyphs_;
      dialogue_.start(cs->second, 0, glyphs_.font == nullptr);
    }
  }
  else if (o.name == "clock_lamp") {
    // The meeting's clock room's two lamps, as Marble Gallery's own.
    Enemy e;
    e.kind = EnemyKind::Ornament;
    e.def_name = "marble_bg_block";
    e.object = i;
    e.x = fx_from_int(o.x);
    e.y = fx_from_int(o.y);
    e.step = 1;
    e.hitbox_state = 0;
    e.half_w = e.half_h = 0;
    e.anim_set = 0x8001;
    e.z = 0x7F;
    e.blend = 0x30;
    e.frame = 47;
    enemies_.push_back(e);
  }
  else if (o.name == "cutscene_dialogue" && room_.stage == "dai") {
    // Maria in the Silver Ring's room (chapel_meeting.h), once. Without the
    // converted script there is no scene, and nothing is remembered.
    const auto cs = cutscenes_.find("dai");
    if (!castle_flags_.has(UpperFlag::MetMariaDai) && !dialogue_.active && cs != cutscenes_.end() && !cs->second.empty()) {
      chapel_meeting_ = ChapelMeeting{};
      chapel_meeting_.due = true;
      chapel_meeting_.due_x = o.x;
      chapel_meeting_.due_y = o.y;
    }
  }
  else if (o.name == "cutscene" && room_.stage == "cen") {}  // Maria's talk: her chamber's platform starts it
  else if (o.name == "cutscene" && room_.stage == "top") {
    // The throne room once Richter is free (richter_scene.h), once.
    if (castle_flags_.has(UpperFlag::SavedRichter) && !castle_flags_.inverted_open && !dialogue_.active && !start_scene_talk(0)) {
      cutscene_flags_ = 0xFF;  // no talk to wait for
      richter_scene_.spawn(RichterScene::kThrone, 0, 0);
    }
  }
  else if (o.name == "richter_fight_trigger") {}  // check_throne_trigger
  else if (o.name == "bo6_cutscene_dialogue") {}  // his talks start with the fight
  else if (o.name == "richter" && room_.stage == "bo6") start_richter_fight(o, i);
  else if (o.name == "cutscene") {
    // The room's cutscene (Death's, in the Castle Entrance): its script
    // brings the actors in; without the converted script, they come at once.
    if (!robbed_ && !death_.active && !dialogue_.active) {
      death_ = DeathEncounter{};
      cutscene_flags_ = 0;
      const auto cs = cutscenes_.find(room_.stage == "np3" ? "no3" : room_.stage);
      if (cs != cutscenes_.end() && !cs->second.empty()) {
        dialogue_.glyphs = &glyphs_;
        dialogue_.start(cs->second, 0, glyphs_.font == nullptr);
      } else {
        death_.start_unscripted(cam_x_, cam_y_);
      }
    }
  }
  else if (o.name == "red_door" || o.name == "sealed_door") {
    red_doors_.push_back(RedDoor::make(i, o.x, o.y, o.params, player_));
    red_doors_.back().sealed = o.name == "sealed_door";
    red_doors_.back().both_ways = red_doors_.back().sealed && room_.stage != "no2";
    // The one in Olrox's Quarters opens to anybody.
    red_doors_.back().unlocked = !red_doors_.back().sealed || relics_.jewel_of_open || room_.stage == "no2";
    if (red_doors_.back().sealed && !red_doors_.back().unlocked && red_doors_.back().step != RedDoor::Closed) {
      red_doors_.back().step = RedDoor::Closed;  // arriving through it without the jewel can't happen; keep it shut
      red_doors_.back().angle = RedDoor::kClosedAngle;
    }
    red_doors_.back().write_wall(room_);
  }
  else if (o.name == "flying_owl_leaves") wildlife_.spawn_owl(i, o.params, o.x, o.y, scenery_x(), cam_y_);
  else if (o.name == "sky_strip") marble_sky_.spawn_strip(view_extra());
  else if (o.name == "bg_drifter") marble_sky_.spawn_drifter(o.x - scenery_x(), o.y - cam_y_);
  else if (o.name == "boss_fight_manager") {
    // The room's twin boss fight, once a visit, until it has been won.
    if (!twin_.active && !castle_flags_.lab_twins) start_twin_fight();
  }
  else if (o.name == "slogra") {
    // The twins' first meeting (the second Castle Entrance), until it is over.
    if (!twin_.active && !castle_flags_.np3_twins) start_twin_meeting(i);
  }
  else if (o.name == "gaibon") {}  // comes with "slogra"
  else if (o.name == "librarian_chair") {
    // The Master Librarian (librarian.h); his talk starts at the door's trigger.
    librarian_.place_chair(o.x, o.y, true);
  }
  else if (o.name == "lib_shop_2c") {
    librarian_.walls.push_back({o.x, o.y});  // the chair's alcove's sides
  }
  else if (o.name == "lib_shop_2b") {}  // the door's trigger: part of the librarian's scene
  else if (scylla_stage() && place_scylla(o, i)) {}
  else if (o.name == "boss_door_trigger" && room_.stage == "nz1") {
    // Karasuman's fight (karasuman.h): him crouched in the middle of the
    // room, until he has been beaten.
    if (!kara_.active && !castle_flags_.nz1_karasuman) {
      kara_.start();
      const EnemyDefs builtin = builtin_enemy_defs();
      const auto it = enemy_defs_.find("karasuman");
      Enemy k = make_enemy(it != enemy_defs_.end() ? it->second : builtin.at("karasuman"), kara_fight::BOSS_X,
                           kara_fight::BOSS_Y);
      k.tag = ++tags_;
      enemies_.push_back(k);
    }
  }
  else if ((room_.stage == "bo7" || room_.stage == "bo1" || room_.stage == "bo0" || room_.stage == "bo2") && place_lair(o, i)) {}
  else if (room_.stage == "bo5" && (o.name == "hippogryph" || o.name == "rbo3door")) {
    // The Hippogryph's fight (hippogryph.h): the boss, until it has been
    // beaten, and the gargoyle gates at the gallery's ends, each a tongue
    // above and a block below.
    if (o.name == "rbo3door") {
      for (int part = 0; part < 2; ++part) {
        Enemy d;
        d.kind = EnemyKind::HipGate;
        d.params = (o.params & 1) | (part ? 2 : 0);
        const bool right = o.params & 1;
        d.x = fx_from_int(right ? (part ? 480 : 464) : 16);
        d.y = fx_from_int(part ? 160 : 32);
        d.hitbox_state = 0;
        d.half_w = d.half_h = 0;
        d.flags = 0;
        enemies_.push_back(d);
      }
    } else if (!hip_.active && !castle_flags_.has(UpperFlag::Hippogryph)) {
      hip_.start();
      const EnemyDefs builtin = builtin_enemy_defs();
      const auto it = enemy_defs_.find("hippogryph");
      Enemy k = make_enemy(it != enemy_defs_.end() ? it->second : builtin.at("hippogryph"), o.x, o.y);
      k.tag = ++tags_;
      k.object = i;
      enemies_.push_back(k);
    }
  }
  else if (o.name == "succubus") place_succubus(o);
  else if (o.name == "succubus_cutscene") {
    if (!dream_.talked && !dream_.over) start_dream_talk(0);
  }
  else if (o.name == "lib_id_41") {
    // The Lesser Demon's fight (lesser_demon.h): the demon in the middle of
    // the room and a camera lock over the arena, until it has been beaten.
    if (!lib_demon_.active && !castle_flags_.lib_demon) {
      lib_demon_.start();
      const EnemyDefs builtin = builtin_enemy_defs();
      const auto it = enemy_defs_.find("lesser_demon");
      enemies_.push_back(make_enemy(it != enemy_defs_.end() ? it->second : builtin.at("lesser_demon"), lib_fight::DEMON_X,
                                    lib_fight::DEMON_Y));
      camera_locks_.push_back({-1, lib_fight::LOCK_X, lib_fight::LOCK_Y, lib_fight::LOCK_PARAMS, -1, {}});
    }
  }
  else if (o.name == "lib_id_40") {
    // Its walls: four stone pieces hanging over each doorway.
    if (std::none_of(enemies_.begin(), enemies_.end(), [](const Enemy& e) { return e.kind == EnemyKind::DemonWall; })) {
      const int tag = ++tags_;
      for (int side = 0; side < 2; ++side)
        for (int n = 0; n < 4; ++n) {
          Enemy w;
          w.kind = EnemyKind::DemonWall;
          w.params = side << 8 | n;
          w.tag = tag;
          w.x = fx_from_int(o.x);
          w.y = fx_from_int(o.y);
          enemies_.push_back(w);
        }
    }
  }
  else if (o.name == "dop_entrance") {
    // The Doppelganger's room: walked in, sealed (until he is beaten).
    if (!dop_.enter_step && !status_.recorded(dop::DEFEAT_EVENT)) dop_.start_entrance(fx_floor(player_.x));
  }
  else if (o.name == "dop_door_shut") {
    // The same door in the Outer Wall's room 11: never opened (its copy of
    // the room's code waits on a flag nothing sets), so only shown shut.
    if (!dop_.active) {
      dop_.start(o.x, o.y, room_.pixel_width());
      dop_.step = 0;
    }
  }
  else if (o.name == "dop_blocks_idle") {}  // room 11's copy of the blocks: never set off
  else if (o.name == "dop_arena") {
    if (!dop_.step && !status_.recorded(dop::DEFEAT_EVENT)) start_dop_fight(i);
  }
  else if (const auto def = enemy_defs_.find(o.name);
           def != enemy_defs_.end() && def->second.behavior == EnemyKind::Skelerang) {
    // The skelerang comes with its two boomerangs, sharing its tag.
    const EnemyDef& d = def->second;
    Enemy sk = make_enemy(d, o.x, o.y);
    sk.object = i;
    sk.params = o.params;
    sk.tag = ++tags_;
    enemies_.push_back(sk);
    for (int k = 0; k < 2; ++k) {
      Enemy r;
      r.kind = EnemyKind::SkelerangRang;
      r.def_name = d.name;
      r.x = sk.x;
      r.y = sk.y;
      r.params = k;
      r.flip = o.params != 0;
      r.tag = sk.tag;
      r.object = i;
      r.contact_damage = d.shot_attack;
      r.element = d.shot_element;
      r.half_w = d.shot_w;
      r.half_h = d.shot_h;
      r.hitbox_state = 0;
      r.flags = 0;
      r.z = sk.z;
      enemies_.push_back(r);
    }
  }
  else if (const auto def = enemy_defs_.find(o.name);
           def != enemy_defs_.end() && def->second.behavior == EnemyKind::StoneRose) {
    // A stone rose's twelve parts, root first, sharing a tag: each stalk
    // piece hangs from the one before it, so they update in this order.
    const int tag = ++tags_;
    for (int n = 0; n < 12; ++n) {
      Enemy part = make_enemy(def->second, o.x, o.y);
      part.object = i;
      part.params = n;
      part.tag = tag;
      enemies_.push_back(part);
    }
  }
  else if (const auto def = enemy_defs_.find(o.name);
           def != enemy_defs_.end() && def->second.behavior == EnemyKind::Diplocephalus) {
    // Diplocephalus and its feet, legs and tail, sharing a tag.
    for (Enemy& part : make_diplocephalus(def->second, o.x, o.y, ++tags_)) {
      part.object = i;
      enemies_.push_back(part);
    }
  }
  else if (const auto def = enemy_defs_.find(o.name);
           def != enemy_defs_.end() && def->second.behavior == EnemyKind::PlateLord) {
    // Plate Lord and its legs, arm, armour, chain and ball, sharing a tag.
    for (Enemy& part : make_plate_lord(def->second, o.x, o.y, ++tags_, o.params)) {
      part.object = i;
      enemies_.push_back(part);
    }
  }
  else if (const auto def = enemy_defs_.find(o.name == "trapped_guard" ? "spear_guard" : o.name);
           def != enemy_defs_.end() && def->second.behavior == EnemyKind::SpearGuard) {
    // The spear guard comes with its spear's hitbox, sharing its tag.
    Enemy g = make_enemy(def->second, o.x, o.y);
    g.object = i;
    g.params = o.params | (o.name == "trapped_guard" ? TRAPPED_GUARD : 0);
    g.tag = ++tags_;
    Enemy spear;
    spear.kind = EnemyKind::SpearGuardBlock;
    spear.x = g.x;
    spear.y = g.y;
    spear.tag = g.tag;
    spear.object = i;
    spear.contact_damage = g.contact_damage;
    spear.element = g.element;
    spear.hitbox_state = 1;
    spear.half_w = spear.half_h = 0;
    spear.flags = g.flags & ~(eflag::DESTROY_OFF | eflag::COUNTS_KILL | eflag::DROP_A | eflag::DROP_B);
    enemies_.push_back(g);
    enemies_.push_back(spear);
  }
  else if (const auto def = enemy_defs_.find(o.name);
           def != enemy_defs_.end() && def->second.behavior == EnemyKind::AxeKnightBlue) {
    // The Outer Wall's axe knight comes with its axe's reach, sharing its tag.
    Enemy k = make_enemy(def->second, o.x, o.y);
    k.object = i;
    k.params = o.params;
    k.tag = ++tags_;
    Enemy axe;
    axe.kind = EnemyKind::AxeKnightReach;
    axe.x = k.x;
    axe.y = k.y;
    axe.tag = k.tag;
    axe.object = i;
    axe.contact_damage = k.bite_damage;
    axe.element = k.cycle;
    axe.hitbox_state = 1;
    axe.half_w = axe.half_h = 0;
    axe.flags = k.flags & ~(eflag::DESTROY_OFF | eflag::COUNTS_KILL | eflag::DROP_A | eflag::DROP_B);
    enemies_.push_back(k);
    enemies_.push_back(axe);
  }
  else if (const auto def = enemy_defs_.find(o.name);
           def != enemy_defs_.end() && def->second.behavior == EnemyKind::Owl) {
    // The owl comes with its knight and his sword: three that work together.
    const EnemyDefs builtin = builtin_enemy_defs();
    const auto kd = enemy_defs_.find("owl_knight");
    const EnemyDef& kdef = kd != enemy_defs_.end() ? kd->second : builtin.at("owl_knight");
    const int tag = ++tags_;
    Enemy owl = make_enemy(def->second, o.x, o.y);
    owl.object = i;
    owl.tag = tag;
    Enemy knight = make_enemy(kdef, o.x, o.y);
    knight.tag = tag;
    knight.object = i;
    Enemy sword;
    sword.kind = EnemyKind::OwlKnightSword;
    sword.x = knight.x;
    sword.y = knight.y;
    sword.tag = tag;
    sword.contact_damage = knight.bite_damage;
    sword.element = knight.cycle;
    sword.hitbox_state = 1;  // it hurts, but can't be struck
    sword.half_w = sword.half_h = 0;
    sword.flags = knight.flags & ~(eflag::DESTROY_OFF | eflag::COUNTS_KILL);
    enemies_.push_back(owl);
    enemies_.push_back(knight);
    enemies_.push_back(sword);
  }
  else if (const auto def = enemy_defs_.find(o.name);
           def != enemy_defs_.end() &&
           (def->second.behavior == EnemyKind::Bat || def->second.behavior == EnemyKind::Warg ||
            def->second.behavior == EnemyKind::BoneScimitar || def->second.behavior == EnemyKind::Merman ||
            def->second.behavior == EnemyKind::Merman2 || def->second.behavior == EnemyKind::Skeleton ||
            def->second.behavior == EnemyKind::Slinger || def->second.behavior == EnemyKind::FleaMan ||
            def->second.behavior == EnemyKind::OuijaTable || def->second.behavior == EnemyKind::Marionette ||
            def->second.behavior == EnemyKind::Ctulhu ||
            def->second.behavior == EnemyKind::BloodSkeleton || def->second.behavior == EnemyKind::BloodyZombie ||
            def->second.behavior == EnemyKind::AxeKnight || def->second.behavior == EnemyKind::Spittlebone ||
            def->second.behavior == EnemyKind::GlobeTable || def->second.behavior == EnemyKind::Container ||
            def->second.behavior == EnemyKind::Ornament || def->second.behavior == EnemyKind::Cloche ||
            def->second.behavior == EnemyKind::BoneArcher || def->second.behavior == EnemyKind::BoneMusket ||
            def->second.behavior == EnemyKind::SkeletonApe || def->second.behavior == EnemyKind::SwordLord ||
            def->second.behavior == EnemyKind::ArmorLord || def->second.behavior == EnemyKind::FleaArmor ||
            def->second.behavior == EnemyKind::Dhuron || def->second.behavior == EnemyKind::Spellbook ||
            def->second.behavior == EnemyKind::MagicTome || def->second.behavior == EnemyKind::Thornweed ||
            def->second.behavior == EnemyKind::Ectoplasm ||
            def->second.behavior == EnemyKind::PhantomSkull || def->second.behavior == EnemyKind::FlailGuard ||
            def->second.behavior == EnemyKind::Harpy || def->second.behavior == EnemyKind::SkullLord ||
            def->second.behavior == EnemyKind::CloakedKnight || def->second.behavior == EnemyKind::Toad ||
            def->second.behavior == EnemyKind::Frog || def->second.behavior == EnemyKind::KillerFish ||
            def->second.behavior == EnemyKind::FishheadPost || def->second.behavior == EnemyKind::FrozenShade ||
            is_giant(def->second.behavior) || is_chapel_enemy(def->second.behavior) ||
            is_keep_enemy(def->second.behavior) || is_mine_enemy(def->second.behavior) ||
            is_catacombs_enemy(def->second.behavior) || is_colosseum_enemy(def->second.behavior))) {
    // Enemies the room places as objects, at the object's spot. A beaten
    // guard skeleton stays beaten.
    if ((def->second.behavior != EnemyKind::BoneScimitar || !(o.params & beaten_guards_)) &&
        (def->second.behavior != EnemyKind::ArmorLord || !armor_lord_beaten_)) {
      Enemy e = make_enemy(def->second, o.x, o.y);
      e.object = i;
      e.params = o.params;
      // A globe table whose item was taken breaks without dropping it again.
      if ((e.kind == EnemyKind::GlobeTable || e.kind == EnemyKind::Container) &&
          taken_.count(room_.id + ":" + std::to_string(i)))
        e.item = -1;
      if (e.kind == EnemyKind::OuijaTable) e.tag = ++tags_;  // its vase and beaker find it by this
      if (e.kind == EnemyKind::BoneMusket) e.tag = ++tags_;  // its file of three find each other by this
      if (e.kind == EnemyKind::Spellbook || e.kind == EnemyKind::MagicTome) e.tag = ++tags_;  // its spell finds it by this
      if (e.kind == EnemyKind::Thornweed) e.tag = ++tags_;  // a Corpseweed's head finds its weed by this
      if (e.kind == EnemyKind::Ectoplasm) e.tag = ++tags_;  // its wisps find it by this
      if (e.kind == EnemyKind::FlailGuard || e.kind == EnemyKind::Harpy || e.kind == EnemyKind::SkullLord ||
          e.kind == EnemyKind::CloakedKnight)
        e.tag = ++tags_;  // its weapon and pieces find it by this
      if (e.kind == EnemyKind::SkeletonApe || e.kind == EnemyKind::SwordLord || e.kind == EnemyKind::ArmorLord)
        e.tag = ++tags_;  // its reach (and barrel) find it by this
      if (e.kind == EnemyKind::Toad || e.kind == EnemyKind::FishheadPost || e.kind == EnemyKind::FrozenShade ||
          is_chapel_enemy(e.kind) || is_mine_enemy(e.kind) || is_catacombs_enemy(e.kind) || is_colosseum_enemy(e.kind))
        e.tag = ++tags_;  // its tongue, or its heads, find it by this
      if (is_giant(e.kind)) {
        // A giant brother's limbs share his tag; his feet strike as Blade's
        // body does (the original's limbs all take Blade's attack).
        e.tag = ++tags_;
        const auto blade = enemy_defs_.find("blade");
        e.attack_timer = blade != enemy_defs_.end() ? blade->second.attack : e.contact_damage;
        e.pal2 = blade != enemy_defs_.end() ? blade->second.element : e.element;
      }
      enemies_.push_back(e);
    }
  }
  else if (o.name == "merman_spawner") { if (merman_spawner_ < 0) merman_spawner_ = i; }
  else if (o.name == "medusa_head_spawner") {
    if (std::none_of(medusa_spawners_.begin(), medusa_spawners_.end(), [i](const MedusaSpawner& s) { return s.object == i; }))
      medusa_spawners_.push_back({i, o.params, 0});
  }
  else if (o.name == "winged_guard_spawner") {
    if (std::none_of(guard_spawners_.begin(), guard_spawners_.end(), [i](const GhostSpawner& s) { return s.object == i; }))
      guard_spawners_.push_back({i, o.params, 1});
  }
  else if (o.name == "ghost_spawner") {
    if (std::none_of(ghost_spawners_.begin(), ghost_spawners_.end(), [i](const GhostSpawner& s) { return s.object == i; }))
      ghost_spawners_.push_back({i, o.params, 1});
  }
  else if (o.name == "marble_bg_block") {
    // Marble Gallery's decorations over the background (the original's
    // EntityBackgroundBlock, st/no0/e_room_bg.c): angel statues, the lamp
    // brazier, clock faces, window highlights, the red floor. The parameter
    // picks the set, priority, blend and facing from the stage's tables, and
    // the picture its animation holds.
    const size_t k = size_t(std::clamp(o.params, 0, 18));
    if (kBgBlockAnimPtrs.loaded()) {
      Enemy e;
      e.kind = EnemyKind::Ornament;
      e.def_name = "marble_bg_block";
      e.object = i;
      e.params = o.params;
      e.x = fx_from_int(o.x);
      e.y = fx_from_int(o.y);
      e.step = 1;  // nothing to do but be drawn
      e.hitbox_state = 0;
      e.half_w = e.half_h = 0;
      e.anim_set = kBgBlockSets[k];
      e.z = kBgBlockZ[k];
      e.blend = kBgBlockBlend[k];
      e.flip = kBgBlockFacing[k] != 0;
      const uint32_t at = kBgBlockAnimPtrs[k] - kBgBlockAnimPtrs[0] + 1;  // [0] points at the first animation
      e.frame = at < kBgBlockAnims.size() ? kBgBlockAnims[at] : 0;
      enemies_.push_back(e);
    }
  }
  else if (o.name == "lock_camera") {
    if (std::none_of(camera_locks_.begin(), camera_locks_.end(), [i](const CameraLock& c) { return c.object == i; }))
      camera_locks_.push_back({i, o.x, o.y, o.params, -1, {}});
  }
  else if (o.name == "bridge_ape") {
    // By the wooden bridge, once its block has been pushed (cavern_works.cpp).
    if (castle_flags_.no4_bridge) place_ape(o.x, o.y, o.params, i);
  }
  else if (o.name == "persistent_item_drop" || (o.name == "succubus_prize" && status_.recorded(dream::DEFEAT_EVENT))) {
    // An item the room places (the stage's PrizeDrops table), until taken.
    const auto sd = stage_data_.find(room_.stage);
    const int which = o.name == "succubus_prize" ? SUCCUBUS_PRIZE : o.params;
    if (!taken_.count(room_.id + ":" + std::to_string(i)) && !prize_given(which, true) && sd != stage_data_.end() && which >= 0 &&
        size_t(which) < sd->second.prize_drops.size()) {
      Enemy d = make_drop(sd->second.prize_drops[size_t(which)], o.x, o.y, true, false);
      d.object = i;
      d.immune_for[2] = 0;
      enemies_.push_back(d);
    }
  }
  else if (o.name == "relic_orb") {
    // The relic's own icon floating with sparkles (update_relic_orbs);
    // touched, it gives the relic and shows the "Obtained" box.
    if (!relics_.has(o.params)) {
      Enemy r;
      r.kind = EnemyKind::Dummy;
      r.def_name = "relic_orb";
      r.x = fx_from_int(o.x);
      r.y = fx_from_int(o.y);
      r.params = o.params;
      r.object = i;
      r.hitbox_state = 1;
      r.half_w = r.half_h = 8;
      r.max_hp = 0;
      r.flags = eflag::KEEP_ALIVE;
      r.anim_set = -1;
      // Its float: a quarter pixel a frame, turning about every 64 frames.
      r.vy = FX(0.25);
      r.ay = -FX(1.0 / 128);
      r.timer = 0;
      enemies_.push_back(r);
    }
  }
  else if (o.name == "stage_name_popup") {
    // Shown once: the stage's flag.
    if (stage_name_state() == 0 && !stage_name_.active()) stage_name_.start();
  }
  else if (o.name == "alu_water_effect" || o.name == "alucard_water_effect") {
    if (water_index_ < 0) {
      water_index_ = o.params & 0xFF;
      water_count_ = o.params >> 8;
    }
  }
  else if (o.name == "zombie_spawner") { if (zombie_spawner_.object < 0) zombie_spawner_ = ZombieSpawner{i, o.y, 1, 0}; }
  else if (o.name == "castle_door") { castle_door_ = CastleDoor{}; castle_door_.active = true; castle_door_.x = o.x; castle_door_.y = o.y; }
  else if (o.name == "candle_table") {
    // The Long Library's candle tables (decomp: st/lib/e_candle_table.c):
    // params 0 can be struck, dropping its prize 1 (once) and leaving the
    // bare table, its candles' glow playing on over it; 0x200 and 0x400
    // are pictures only.
    const auto sd = stage_data_.find(room_.stage);
    p = Prop{};
    p.kind = Prop::Kind::Breakable;
    p.object = i;
    p.x = o.x;
    p.y = o.y;
    p.set = 0x8008;
    if (sd != stage_data_.end())
      for (const auto& in : sd->second.einit)
        if (in[0] == p.set) { p.palette = in[3]; break; }  // its set-up (D_us_801808FC)
    auto pairs = [](const GameTable<uint8_t>& t) {
      std::vector<std::array<int, 2>> out;
      for (size_t k = 0; k + 1 < t.size() && t[k]; k += 2) out.push_back({t[k], t[k + 1]});
      return out;
    };
    if (o.params & 0x600) {
      p.frame = (o.params & 0x400) ? 0x11 : 0x12;
      p.broken = true;  // nothing to strike
      p.remains = p.frame;
    } else {
      p.anim = pairs(kCandleTable);
      p.frame = p.anim.empty() ? 1 : p.anim[0][1];
      p.hitbox_h = 12;
      p.hitbox_dy = -10;
      p.explosion = 2;
      p.explosion_dy = -8;
      p.remains = 8;
      p.drop = kCandleTablePrize;
      p.lamp_anim = pairs(kCandleTableGlow);
      p.lamp_set = p.set;
      p.lamp_palette = p.palette;
      p.lamp_blend = blend_mode::QUARTER;
      p.lamp_opacity = 0xC0;
      p.lamp_remains = -1;
      p.lamp_frame = p.lamp_anim.empty() ? 0 : p.lamp_anim[0][1];
    }
    props_.push_back(p);
  }
  else if (o.name == "breakable" && [&] {
    // A breakable type from the stage's table, drawn from its own set with
    // its palette or the one its stage set-up gives that set (type 0 is
    // DRA's candle unless the stage's table draws it from its own set).
    const auto sd = stage_data_.find(room_.stage);
    const size_t type = size_t(o.params >> 12);
    if (sd == stage_data_.end() || type >= sd->second.breakables.size()) return false;
    if (!(sd->second.breakables[type].set & 0x8000)) {
      // DRA's candle under another number, or, with no picture, one that is
      // struck but not seen (Prop::unseen).
      const std::vector<std::array<int, 2>>& anim = sd->second.breakables[type].anim;
      if (type == 0 || anim.empty()) return false;
      if (anim[0][1]) {
        p = Prop{};
        p.object = i;
        p.x = o.x;
        p.y = o.y;
        return true;
      }
    }
    {
      const StageData::BreakableType& t = sd->second.breakables[type];
      p = Prop{};
      p.kind = Prop::Kind::Breakable;
      p.object = i;
      p.x = o.x;
      p.y = o.y;
      p.anim = t.anim;
      p.set = t.set;
      p.blend = t.blend;
      p.hitbox_h = t.hitbox_h;
      p.hitbox_dy = t.hitbox_y;
      p.hitbox_up = standing_reach(room_, p, t.name);  // (the owner's own, not the original's)
      p.explosion = t.explosion;
      p.remains = t.remains;
      p.drop = t.drop;
      p.lamp_anim = t.lamp_anim;
      p.lamp_set = t.lamp_set;
      p.lamp_blend = t.lamp_blend;
      p.lamp_remains = t.lamp_remains;
      for (const auto& in : sd->second.einit)
        if (in[0] == t.set) { p.palette = in[3]; break; }
      if (t.palette >= 0) p.palette = t.palette;
      p.glow = room_.stage == "nz0" && type == 2;  // the wall torches' glow
      p.frame = p.anim.empty() ? 0 : p.anim[0][1];
    }
    return true;
  }()) props_.push_back(p);
  else if (make_prop(room_, i, p)) props_.push_back(p);
  else if (!bg_blocks_.spawn(room_, i, scenery_x(), cam_y_)) unknown_objects_.insert(room_.id + ":" + o.name);
}

// Sets up the room's twin boss fight: the blocks wait in the walls, the two
// bosses take their places (from the pack's "twin_ground" and "twin_flyer"
// definitions, or the stand-in numbers).
void Game::start_twin_fight() {
  twin_.start(room_.pixel_width());
  const EnemyDefs builtin = builtin_enemy_defs();
  auto def = [&](const char* name) -> const EnemyDef& {
    const auto it = enemy_defs_.find(name);
    return it != enemy_defs_.end() ? it->second : builtin.at(name);
  };
  const TwinArena& a = twin_.link.arena;
  enemies_.push_back(make_enemy(def("twin_ground"), a.ground_start_x, a.ground_start_y));
  enemies_.push_back(make_enemy(def("twin_flyer"), a.flyer_start_x, a.flyer_start_y));
}

// Sets up the twins' first meeting: the ground boss where its object stands,
// the flyer where the room's "gaibon" object is (or above it), and the
// arena from the room: the floor under the ground boss and the walls either
// side of it.
void Game::start_twin_meeting(int object) {
  const Room::Object& g = room_.objects[size_t(object)];
  TwinArena a;
  a.ground_start_x = g.x;
  a.ground_start_y = a.floor_y = g.y;
  a.flyer_start_x = g.x;
  a.flyer_start_y = g.y - 128;
  for (const Room::Object& o : room_.objects)
    if (o.name == "gaibon") { a.flyer_start_x = o.x; a.flyer_start_y = o.y; }
  auto solid = [&](int x) { return (classify(room_, x, g.y).effects & fx_bits::SOLID) != 0; };
  int left = g.x, right = g.x;
  while (left > 0 && !solid(left - 1)) --left;
  while (right < room_.pixel_width() - 1 && !solid(right + 1)) ++right;
  a.ground_min_x = a.flyer_min_x = left + 16;
  a.ground_max_x = a.flyer_max_x = right - 16;
  a.flyer_max_y = a.floor_y + 4;
  twin_.start_meeting(a);
  const EnemyDefs builtin = builtin_enemy_defs();
  auto def = [&](const char* name) -> const EnemyDef& {
    const auto it = enemy_defs_.find(name);
    return it != enemy_defs_.end() ? it->second : builtin.at(name);
  };
  enemies_.push_back(make_enemy(def("twin_ground"), a.ground_start_x, a.ground_start_y));
  enemies_.push_back(make_enemy(def("twin_flyer"), a.flyer_start_x, a.flyer_start_y));
}

// The Doppelganger's room (doppelganger.h): the door, the light and the
// fight, from the room's "dop_arena" object at the room's middle.
void Game::start_dop_fight(int object) {
  const Room::Object& o = room_.objects[size_t(object)];
  dop_.start(o.x, o.y, room_.pixel_width());
}

// The room's step for the frame: its sounds, the blocks as solids, the
// Doppelganger appearing (his body given Alucard's animations and his own
// two blades), the time attack, the prize.
void Game::update_dop_fight() {
  if (!dop_.active) return;
  uint16_t form = 0;
  switch (player_.state) {
    case PlayerState::Bat: case PlayerState::UnmorphBat: form = BTN_BAT; break;
    case PlayerState::Mist: case PlayerState::UnmorphMist: form = BTN_MIST; break;
    case PlayerState::Wolf: case PlayerState::UnmorphWolf: form = BTN_WOLF; break;
    default: break;
  }
  dop_.update(fx_floor(player_.x), form, frame_);
  for (int id : dop_.sounds) play_sfx(id);
  for (const std::string& name : dop_.swaps) room_.apply_swap(name);
  dop_.write_solids(room_);
  if (hud_layout_.mist_loaded && !dop_.dying) {  // his cloud as mist, as Alucard's
    MistCloud& m = dop_.cloud;
    const Player& b = dop_.body;
    const bool turning_back = b.state == PlayerState::UnmorphMist;
    if (b.state != PlayerState::Mist && !turning_back) m.step = MistCloud::OFF;
    else if (!turning_back && !m.active()) m.start(b, hud_layout_, false, dop_.frame_before);
    else if (turning_back && b.mist_grown && (m.step == MistCloud::GATHER || m.step == MistCloud::STEADY)) m.disperse(b, hud_layout_);
    m.update(b, frame_, hud_layout_);
  }
  if (dop_.spawn_due) {
    const EnemyDefs builtin = builtin_enemy_defs();
    const auto it = enemy_defs_.find("doppelganger10");
    const EnemyDef& d = it != enemy_defs_.end() ? it->second : builtin.at("doppelganger10");
    Player& b = dop_.body;
    b.anim.data = player_.anim.data;
    b.x = fx_from_int(dop_.x);
    b.y = fx_from_int(dop_.y);
    b.facing_left = dop_.x >= fx_floor(player_.x);
    b.smash_on_attack = true;
    Relics& r = dop_.relics;
    r = Relics{};
    r.leap_stone = r.soul_of_bat = r.form_of_mist = true;
    dop_.throw_anim = subweapon_table_.loaded ? subweapon_table_.defs[size_t(subweapon::DAGGER)].anim : 1;
    dop_.blade_attack = d.part_attack;
    dop_.blade_element = d.part_element;
    dop_.blade2_attack = d.big_shot_attack;
    dop_.blade2_element = d.big_shot_element;
    dop_.knife_attack = d.shot_attack;
    dop_.knife_element = d.shot_element;
    dop_.smash_attack = d.bite_attack;
    dop_.smash_element = d.bite_element;
    b.weapons = dop_.weapons = dop_blades(dop_);
    b.weapon_item = 1;
    b.weapon_item2 = 2;
    Enemy e = make_enemy(d, dop_.x, dop_.y);
    e.flags = eflag::KEEP_ALIVE | 0x400000;  // FLAG_SUPPRESS_STUN; no drop
    e.z = 0x94;
    enemies_.push_back(e);
  }
  if (dop_.record_due) status_.record(dop::DEFEAT_EVENT);
  if (dop_.prize_due) enemies_.push_back(make_boss_prize(dop_.x, dop_.y));
}

void Game::despawn_object(int i) {
  const int slot = object_slot_[size_t(i)];
  if (slot < 0) return;
  slot_owner_[size_t(slot)] = -1;
  object_slot_[size_t(i)] = -1;
  std::erase_if(props_, [i](const Prop& p) { return p.object == i; });
  bg_blocks_.remove_object(i);
  if (room_.objects[size_t(i)].name == "castle_bridge") bridge_ = CastleBridge{};
  if (zombie_spawner_.object == i) zombie_spawner_ = ZombieSpawner{};
  if (merman_spawner_ == i) merman_spawner_ = -1;
  std::erase_if(camera_locks_, [i, this](const CameraLock& c) {
    if (c.object == i && c.pan) cam_bounds_ = c.to;  // gone while it still pans: straight to the end
    return c.object == i;
  });
  std::erase_if(enemies_, [i](const Enemy& e) { return e.object == i && e.def_name == "relic_orb"; });
  if (room_.objects[size_t(i)].name == "push_alucard") run_ = OpeningRun{};
  if (room_.objects[size_t(i)].name == "castle_door_transition") door_ = DoorPush{};
  std::erase_if(red_doors_, [i](const RedDoor& d) { return d.object == i; });
  std::erase_if(room_fgs_, [i](const RoomForeground& f) { return f.object == i; });
  if (room_.objects[size_t(i)].name == "castle_door") castle_door_ = CastleDoor{};
  wildlife_.remove_object(i);
}

// Objects come alive as they scroll into the window around the screen
// (64 px beyond its left and top edges, 320 px right of the camera, 288 px
// below it), the moment they enter it, or straight away on entering a room.
void Game::spawn_objects(bool entering) {
  // The original's window around its screen, wider by the picture's extra
  // width so objects appear before they come into a wider view.
  const int extra = view_extra();
  const int x0 = std::max(0, cam_x_ - 0x40 - extra), x1 = cam_x_ + 0x140 + extra;
  const int y0 = std::max(0, cam_y_ - 0x40), y1 = cam_y_ + 0x120;
  for (size_t i = 0; i < room_.objects.size(); ++i) {
    const Room::Object& o = room_.objects[i];
    const bool inside = o.x >= x0 && o.x <= x1 && o.y >= y0 && o.y <= y1;
    if (inside && (entering || !in_view_[i])) scenery_comes_near(o);
    if (inside && (entering || !in_view_[i]) && object_slot_[i] < 0) spawn_object(int(i));
    in_view_[i] = inside;
  }
  // The camera locks go once they've left that window, freeing their slots:
  // Marble Gallery's share two between five, and the last bend's would
  // otherwise find its slot still held by the first bend's.
  for (size_t k = camera_locks_.size(); k-- > 0;) {
    const CameraLock c = camera_locks_[k];
    if (c.object >= 0 && (c.x < x0 || c.x > x1 || c.y < y0 || c.y > y1)) despawn_object(c.object);
  }
  // Candles go once they've left that window.
  for (size_t k = props_.size(); k-- > 0;) {
    const Prop& p = props_[k];
    if (!p.breakable()) continue;
    const int sx = p.x - cam_x_, sy = p.y - cam_y_;
    if (sx < -0x40 - extra || sx > 0x140 + extra || sy < -0x40 || sy > 0x120) despawn_object(p.object);
  }
}

namespace {
// The flicker: lit for 4 frames, then dark, lit, dark, lit, dark for 2 each.
constexpr struct { bool lit; int frames; } kFlicker[] = {{true, 4}, {false, 2}, {true, 2}, {false, 2}, {true, 2}, {false, 2}};
constexpr int kFlickerSteps = int(sizeof kFlicker / sizeof kFlicker[0]);
}  // namespace

void Game::update_lightning() {
  if (!room_.lightning) { lightning_.lit = false; return; }
  if (lightning_idle_) { lightning_.lit = false; return; }  // parameter 0x100: no flashes
  if (hall_fade_ > 0) { lightning_.lit = false; return; }  // the lights coming on: no flashes
  Lightning& l = lightning_;
  if (l.step < 0) {
    if (--l.timer > 0) return;
    l.step = 0;
  }
  if (l.timer == 0) {  // entering this step
    l.timer = kFlicker[l.step].frames;
    l.lit = kFlicker[l.step].lit;
    if (l.step == 0) {
      ++l.flashes;
      // The bolt and its cloud: a random spot and facing (lightning_sprites.h).
      const uint32_t r = next_random();
      sky_flashes_.strike(int(r & 3), (r >> 8) & 1, scenery_x(), cam_y_);
      // The thunder at a quarter volume, panned to the bolt (EntityLightningThunder).
      static constexpr int kBoltX[4] = {0x88, 0xC8, 0x30, 0x88};
      play_sfx(SFX_THUNDER, 0x40, (kBoltX[r & 3] >> 4) - 8);
    }
  }
  if (--l.timer > 0) return;
  if (++l.step == kFlickerSteps) {
    l.step = -1;
    l.lit = false;
    l.timer = int(next_random() & 0x7F) + 0x40;
  }
}

// Into another room at its spawn point, as a linked exit does: the player
// starts there afresh, and the camera jumps to it.
void Game::link_to_room(int index) {
  words_.clear();  // (nothing of his is carried into another stage)
  hit_numbers_.clear();
  room_ = world_[size_t(index)];
  room_index_ = index;
  ++room_changes_;
  effects_.clear();
  start_room_scenery();
  spawn_room_enemies();
  leave_followers();
  player_.spawn(room_);
  snap_camera_ = true;
}

// The laboratory's meeting: the actors after the script, the room's left
// red door opened and shut for the visitor (her entity reaches into the
// door's slot in the original), her sounds at the door's volume and pan.
void Game::update_maria_scene() {
  RedDoor* left = nullptr;
  for (RedDoor& d : red_doors_)
    if (!d.opens_right) { left = &d; break; }
  const auto cs = cutscenes_.find("nz0");
  static const CutsceneData kNone;
  maria_.update(player_, cam_x_, cutscene_flags_, dialogue_.skip, left ? left->step : 0,
                cs != cutscenes_.end() ? cs->second : kNone);
  if (left && maria_.door == MariaScene::DoorOpen) left->actor_open();
  if (left && maria_.door == MariaScene::DoorClose) left->actor_close();
  for (int id : maria_.sounds) play_sfx(id, MariaScene::kDoorSfxVolume, MariaScene::kDoorSfxPan);
}

// Maria in the Silver Ring's room: her actors after the script, and Alucard
// set down where the guide wants him.
void Game::update_chapel_meeting() {
  const auto cs = cutscenes_.find("dai");
  if (room_.stage != "dai" || cs == cutscenes_.end()) return;
  chapel_meeting_.may_skip |= dialogue_.box != 0;
  ChapelMeeting::View v;
  v.player_x = fx_floor(player_.x);
  v.form_button = player_.state == PlayerState::Bat    ? BTN_BAT
                  : player_.state == PlayerState::Mist ? BTN_MIST
                  : player_.state == PlayerState::Wolf ? BTN_WOLF
                                                       : 0;
  v.cam_x = cam_x_;
  v.clock = uint32_t(frame_);
  chapel_meeting_.update(v, cutscene_flags_, cs->second);
  if (chapel_meeting_.place_x >= 0) {
    player_.x = fx_from_int(chapel_meeting_.place_x);
    player_.vx = 0;
  }
  for (const ChapelMeeting::Sound& s : chapel_meeting_.sounds) play_sfx(s.id, s.volume, s.pan);
}

// The Castle Entrance's sound, as the original: the stage starts with the
// intro wind (DRA's RunMainEngine plays SE_INTRO_WIND for NO3 entered from
// the prologue), the first hallway's lightning (bg_lightning, parameter 1)
// swaps it for the quiet wind, and once the player is past x 0x300 there
// (CASTLE_TURNED_ON, when the zombies start) "Dracula's Castle" starts and
// stays.
//
// Other stages play the music the original's stage table names for them
// (the pack's stage "music": the Alchemy Laboratory's is 0x32E).
int Game::music_id() const {
  if (front_) return front_->music();
  if (over_) return over_->music();
  if (ending_) return ending_->stream;
  if (familiar_voice_.speaking()) return familiar_voice_.line;  // a familiar has something to say
  if (familiar_song_.sung()) return FamiliarSong::kId;            // or sings to him
  if (twin_.active && twin_.music >= 0) return twin_.music;  // the twin boss fight's silence or theme
  if (lib_demon_.active && lib_demon_.music >= 0) return lib_demon_.music;  // the Lesser Demon's theme
  if (kara_.active && kara_.music >= 0) return kara_.music;  // Karasuman's theme, then quiet
  // A gated boss's theme, then quiet; but what is said there is heard (Alucard's last word in the arena).
  if (lair_.active && lair_.music >= 0 && !(dialogue_.voice_left > 0 && dialogue_.voice)) return lair_.music;
  if (hip_.active && hip_.music >= 0) return hip_.music;    // the Hippogryph's theme, then quiet
  if (ric_.active && ric_.music >= 0 && !(dialogue_.voice_left > 0 && dialogue_.voice)) return ric_.music;  // Richter's theme, quiet round the talks
  if (scylla_stage() && !room_.loading_room) return scylla_.music;
  if (dop_.active && dop_.music >= 0) return dop_.music;    // the Doppelganger's theme, then the stage's
  if (librarian_.voice.active()) return librarian_.voice.heard();  // a line spoken in the librarian's shop
  if (librarian_.here && librarian_.music >= 0) return librarian_.music;  // the librarian's screens: silence or a song
  if (librarian_.here && librarian_.tune)  // his own tune has taken its place (tune_id), under what is said in the talk
    return dialogue_.voice_left > 0 && dialogue_.voice != librarian_.voice.over ? dialogue_.voice : 0;
  // A cutscene's spoken line has the stream; once the scene has stopped the
  // music, it stays quiet until the scene is over (Death's then turns the
  // castle's music on; the laboratory's script gives the stage's back).
  if (dialogue_.voice_left > 0 && dialogue_.voice) return dialogue_.voice;
  if (quiet_room(room_)) return 0;  // (faded out on the way in: music_leaving)
  if (dream_.active && dream_.music >= 0 && !scene_quiet()) return dream_.music;  // the Succubus's theme
  if (loaded_quiet_) return 0;  // a game loaded in a save room: quiet until he leaves it
  if (mechanisms_.hush) return 0;  // the clock room stops the music
  if (confession_bells_) return 0;  // the bells have taken its place (tune_id)
  if (room_.stage != "no3" && room_.stage != "np3") {
    if (scene_quiet()) return music_fade_ > 0 ? fading_music_ : 0;
    const auto sd = stage_data_.find(room_.stage);
    return sd != stage_data_.end() ? sd->second.music : 0;
  }
  // Once the scene has stopped the music, only what was playing is heard
  // fading out, then nothing (the scene's own effects go on), until Death's
  // manager starts the castle's music at the height of the closing glare,
  // after Death has gone.
  if (scene_quiet()) return music_fade_ > 0 ? fading_music_ : 0;
  if (castle_music_ || room_.stage == "np3") return MU_DRACULAS_CASTLE;
  return quiet_wind_ ? SE_INTRO_WIND_QUIET : SE_INTRO_WIND;
}

// The tunes kept as notes (sequence.h): the confessional's bells and the
// librarian's.
int Game::tune_id() const {
  if (front_ || over_ || quiet_room(room_)) return 0;
  if (librarian_.here && librarian_.tune) return MU_LIBRARIAN;
  return confession_bells_ ? MU_CONFESSIONAL_BELLS : 0;
}

// The relic orb's float and sparkles, and the "Obtained" box's steps
// (EntityRelicOrb: steps 1, 7-9).
void Game::update_relic_orbs() {
  static constexpr int kSparkleAt[8][2] = {{-8, -4}, {6, 2}, {-4, 4}, {8, -2}, {0, -4}, {-6, 0}, {4, 4}, {-2, -2}};
  for (RelicSparkle& k : relic_sparkles_) --k.life;
  std::erase_if(relic_sparkles_, [](const RelicSparkle& k) { return k.life <= 0; });
  for (Enemy& e : enemies_) {
    if (e.gone || e.def_name != "relic_orb") continue;
    // Float: the speed changes by 1/128 a frame, the change reversing every
    // 64 frames, so it rises and sinks a few pixels every ~128 frames.
    e.y += e.vy;
    e.vy += e.ay;
    if ((++e.timer & 63) == 0) e.ay = -e.ay;
    // A sparkle every 5 frames about its centre, fading over 17.
    if (e.timer % 5 == 0) {
      const auto& o = kSparkleAt[size_t((e.timer / 5) & 7)];
      relic_sparkles_.push_back({fx_floor(e.x) + o[0], fx_floor(e.y) + o[1], 17});
    }
  }
  if (relic_msg_.step) {
    ++relic_msg_.timer;
    if (relic_msg_.step == 7 && relic_msg_.timer >= 8) { relic_msg_.step = 8; relic_msg_.timer = 0; }
    else if (relic_msg_.step == 8 && relic_msg_.timer >= 8) { relic_msg_.step = 9; relic_msg_.timer = 0; }
    else if (relic_msg_.step == 9 && relic_msg_.timer > 96) relic_msg_ = RelicMessage{};
  }
}

// The "Obtained" box, on the original's screen: it opens from a point for 8
// frames, 3 px a side and 4 px up and down in each, then for 8 more sweeps out
// to x 32-224 as it closes to rows 155-179; then the text on it, for 96.
// The original lays a blue and a green gradient over each other there, both
// see-through; the owner wants the one dark blue (their word, Dec 29 2026). So
// the box is that blue (the original's at its deepest) from edge to edge, and
// solid once open, or the floor behind it would show as a second shade.
// TODO(verify): the text's look (the menu font here; the original renders it
// with its own BlitChar into a picture 16 px high).
void Game::draw_relic_message(Framebuffer& fb) const {
  if (!relic_msg_.step) return;
  constexpr int kMiddle = 167, kFrames = 8;
  constexpr int kBlue = 0x40;
  const int ox = (fb.width() - ORIGINAL_SCREEN_W) / 2;
  const int n = std::min(relic_msg_.timer + 1, kFrames);
  int half = 96, high = 12, solid = 2 * kFrames;
  if (relic_msg_.step == 7) half = 3 * n, high = 4 * n, solid = n;
  else if (relic_msg_.step == 8) half = 24 + 72 * n / kFrames, high = 32 - 20 * n / kFrames, solid = kFrames + n;
  const auto mix = [&](int behind, int own) { return uint8_t((behind * (2 * kFrames - solid) + own * solid) / (2 * kFrames)); };
  for (int y = std::max(0, kMiddle - high); y < std::min(fb.height(), kMiddle + high); ++y)
    for (int x = std::max(0, ox + 128 - half); x < std::min(fb.width(), ox + 128 + half); ++x) {
      const uint32_t c = fb.get(x, y);
      fb.put(x, y, rgb(mix(red(c), 0), mix(green(c), 0), mix(blue(c), kBlue)));
    }
  if (relic_msg_.step != 9) return;
  const SpriteSet* font = sprites_ ? sprites_->find("menu") : nullptr;
  int width = 0;
  for (char ch : relic_msg_.text) width += ch == ' ' ? 4 : 8;
  int x = ox + 128 - width / 2;
  for (char ch : relic_msg_.text) {
    if (ch != ' ') {
      if (font) draw_sprite(fb, sprites_->palettes, *font, uint8_t(ch) - 0x20, x, kMiddle - 4, SpriteDraw{});
      else draw_text_shadowed(fb, x, kMiddle - 4, std::string(1, ch), rgb(240, 240, 240));
    }
    x += ch == ' ' ? 4 : 8;
  }
}

// The mist door's words, from the stage (a width and height in px, then
// the text: Shift-JIS punctuation, 1 a new line, 0 the end).
const GameTable<uint8_t> kMistText("no1.mist_text", 20);
// And the caverns', once an ape is by the wooden bridge.
const GameTable<uint8_t> kBridgeText("no4.bridge_text", 50);

void Game::open_message_box(int which) {
  if (which != 1 && which != 2) return;
  const GameTable<uint8_t>& words = which == 1 ? kMistText : kBridgeText;
  MessageBox b;
  b.x = 0x80;
  b.y = 0xB0;
  b.frames = 0x100;
  b.step = 1;
  if (words[0]) {
    b.w = words[0];
    b.h = words[1];
    for (size_t i = 2; i < words.size() && words[i]; ++i) {
      const int c = words[i];
      if (c == 1) b.text += '\n';
      else if (c >= 0x81 && i + 1 < words.size()) { b.text += char(sjis_to_ascii(c << 8 | words[i + 1])); ++i; }
      else b.text += char(c);
    }
  } else {
    b.w = 0x40;  // no disc: a box with a mark in it
    b.h = 0x0E;
    b.text = which == 1 ? "(mist)" : "(bridge)";
  }
  message_box_ = b;
}

// The owner's own addition (Dec 30 2026): where a pack has the Castle
// Entrance's trapdoor wait for the Soul of Bat, he is told that it is open,
// once, when he is next in the Outer Wall with the relic: on his way back from
// the Long Library, where it lies. It counts as told once it has been up for
// its whole time, so what cuts it short only puts it off. It keeps off
// whatever else has that part of the picture (the area's name, a relic's own
// words, the mist door's) and waits for scenes, the boss and the coffin.
void Game::tell_of_passage() {
  if (message_box_.passage && (dying_ || stage_name_.active() || relic_msg_.step)) message_box_ = MessageBox{};
  if (message_box_.step || castle_flags_.has(UpperFlag::PassageTold)) return;
  if (!mechanisms_.trapdoor_for_bat || !relics_.has(kSoulOfBat)) return;
  if (room_.stage != "no1" || room_.loading_room || room_.save_room) return;
  if (dying_ || dop_.active || led_by_scene() || stage_name_.active() || relic_msg_.step) return;
  if (stage_name_state() == 0 && std::any_of(room_.objects.begin(), room_.objects.end(),
                                             [](const Room::Object& o) { return o.name == "stage_name_popup"; }))
    return;  // the area's name is still to come in this room
  MessageBox b;
  b.text = "A passage opened\nat the castle entrance.";
  b.w = 172;  // its longer line
  b.h = 20;
  b.x = 0x80;
  b.y = 0xB0;
  b.frames = 0x100;
  b.step = 1;
  b.passage = true;
  message_box_ = b;
}

void Game::update_message_box() {
  tell_of_passage();
  MessageBox& b = message_box_;
  if (!b.step) return;
  ++b.timer;
  if (b.step == 1 && b.timer == 8) { b.step = 2; b.timer = 0; }
  else if (b.step == 2 && b.timer > b.frames) {
    if (b.passage) castle_flags_.set(UpperFlag::PassageTold);
    b = MessageBox{};
  }
}

// The box: its two edges start as lines at its top (blue) and bottom
// (green) and sweep across it, fading; then it stays dark with the text.
// TODO(verify): the edges' blend and the text's look (the menu font here).
void Game::draw_message_box(Framebuffer& fb) const {
  const MessageBox& b = message_box_;
  if (!b.step) return;
  const int ox = (fb.width() - ORIGINAL_SCREEN_W) / 2;
  const int x0 = ox + b.x - b.w / 2 - 4, x1 = ox + b.x + b.w / 2 + 4;
  const int y0 = b.y - b.h / 2 - 4, y1 = b.y + b.h / 2 + 4, full = y1 - y0;
  auto fill = [&](int ya, int yb, auto colour) {
    for (int y = std::max(ya, 0); y < std::min(yb, fb.height()); ++y)
      for (int x = std::max(x0, 0); x < std::min(x1, fb.width()); ++x) fb.put(x, y, colour(fb.get(x, y), y));
  };
  if (b.step == 1) {
    const int reach = full * (b.timer + 1) / 8, fade = 0x80 - 0x10 * (b.timer + 1);
    // Each edge a gradient from its colour to black, added over the picture.
    auto edge = [&](int from, int to, bool top) {
      return [=](uint32_t c, int y) {
        const int t = std::abs(y - from) * fade / std::max(1, std::abs(to - from));
        const int k = std::max(0, fade - t);
        return top ? rgb(red(c), green(c), uint8_t(std::min(255, int(blue(c)) + k)))
                    : rgb(red(c), uint8_t(std::min(255, int(green(c)) + k)), blue(c));
      };
    };
    fill(y0, y0 + reach, edge(y0, y0 + reach, true));
    fill(y1 - reach, y1, edge(y1, y1 - reach, false));
    return;
  }
  fill(y0, y1, [](uint32_t, int) { return rgb(0, 0, 0); });
  const SpriteSet* font = sprites_ ? sprites_->find("menu") : nullptr;
  int line = 0;
  size_t start = 0;
  while (start <= b.text.size()) {
    const size_t end = std::min(b.text.find('\n', start), b.text.size());
    const std::string s = b.text.substr(start, end - start);
    int width = 0;
    for (char ch : s) width += ch == ' ' ? 4 : 8;
    int x = ox + b.x - width / 2;
    const int y = y0 + 4 + line * 12;
    for (char ch : s) {
      if (ch != ' ') {
        if (font) draw_sprite(fb, sprites_->palettes, *font, uint8_t(ch) - 0x20, x, y, SpriteDraw{});
        else draw_text_shadowed(fb, x, y, std::string(1, ch), rgb(240, 240, 240));
      }
      x += ch == ' ' ? 4 : 8;
    }
    ++line;
    start = end + 1;
  }
}

bool Game::load_castle_map(const std::string& path, std::string& error) {
  auto d = std::make_unique<CastleMapData>();
  if (!rq::load_castle_map(path, *d, error)) return false;
  castle_map_data_ = std::move(d);
  return true;
}

// The square under Alucard is explored (the original's check runs every
// frame of normal play): the room's place on the map plus his position in
// 256 px screens.
bool Game::own_map() const {
  const auto sd = stage_data_.find(room_.stage);
  return sd != stage_data_.end() && sd->second.own_map;
}

// The nightmare is nowhere in the castle, nor are the rooms the disc hides.
bool Game::off_map() const { return !room_.has_map || room_.hide_on_map || in_dream(); }

void Game::explore_map() {
  if (off_map()) return;
  const int px = fx_floor(player_.x), py = fx_floor(player_.y);
  if (px < 0 || py < 0) return;
  // Stepping out over the room's edge he is still in this room: what lies
  // beyond is marked once he is there (it may be no room at all).
  const int tx = room_.map_x + std::clamp(px / 256, 0, std::max(1, room_.width / 16) - 1);
  const int ty = room_.map_y + std::clamp(py / 256, 0, std::max(1, room_.height / 16) - 1);
  if (own_map()) {
    castle_map_.pages[room_.stage].insert({tx, ty});
    return;
  }
  castle_map_.explore(tx, ty);
  status_.rooms = castle_map_.squares;  // the pause menu's ROOMS
}

// The picture for where he is: the castle's with the stages joined to it that
// he has been in, or the page of a stage that has one to itself.
void Game::open_map_screen() {
  map_span_ = MapSpan{};
  stage_page_ = StagePage{};
  const auto here = stage_data_.find(room_.stage);
  if (own_map() && !here->second.joins_map) {
    stage_page_ = build_stage_page(world_, room_.stage, castle_map_.pages[room_.stage], here->second.teleports, map_picture_);
  } else {
    castle_map_.build_picture(*castle_map_data_, map_picture_, open_passages(castle_flags_));
    for (const auto& [stage, seen] : castle_map_.pages) {
      const auto sd = stage_data_.find(stage);
      if (sd == stage_data_.end() || !sd->second.joins_map || seen.empty()) continue;
      join_stage(world_, stage, seen, sd->second.teleports, sd->second.map_dx, sd->second.map_dy, map_picture_, map_span_);
    }
    if (own_map()) stage_page_ = {here->second.map_dx, here->second.map_dy};
  }
  place_map();
  map_screen_.step = MapScreen::Opening;
  map_screen_.opacity = 0;
}

void Game::place_map() {
  map_at_ = map_place(map_span_, view_w_, room_.map_x + std::max(0, fx_floor(player_.x)) / 256 + stage_page_.x);
}

// Opening: 8 frames of 8 to full; Start or Select closes it the same way.
// Left and right slide a map wider than the screen.
void Game::step_map_screen(uint16_t pressed, uint16_t held) {
  ++map_screen_.timer;
  switch (map_screen_.step) {
    case MapScreen::Opening:
      map_screen_.opacity = std::min(MapScreen::kFull, map_screen_.opacity + MapScreen::kStep);
      if (map_screen_.opacity == MapScreen::kFull) map_screen_.step = MapScreen::Shown;
      break;
    case MapScreen::Shown:
      if (pressed & (BTN_START | BTN_SELECT)) map_screen_.step = MapScreen::Closing;
      if (const int spare = view_w_ - map_span_.width(); map_span_.wide() && spare < 0)
        map_at_ = std::clamp(map_at_ + ((held & BTN_LEFT) ? 4 : 0) - ((held & BTN_RIGHT) ? 4 : 0), spare, 0);
      break;
    case MapScreen::Closing:
      map_screen_.opacity = std::max(0, map_screen_.opacity - MapScreen::kStep);
      if (map_screen_.opacity == 0) map_screen_.step = MapScreen::Hidden;
      break;
    default:
      break;
  }
}

// The world darkened by the opacity (0x40 of 0xFF at full), the map picture
// over the original's screen one pixel down, and the cursor on Alucard's
// square.
void Game::draw_map_screen(Framebuffer& fb) const {
  if (!castle_map_data_) return;
  const int k = map_screen_.opacity;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) {
      const uint32_t c = fb.get(x, y);
      auto f = [k](int v) { return uint8_t(std::max(0, v - k)); };
      fb.put(x, y, rgb(f(red(c)), f(green(c)), f(blue(c))));
    }
  const int ox = map_at_ + (fb.width() - view_w_) / 2, oy = 1, wide = map_span_.width();
  const CastleMapData& d = *castle_map_data_;
  if (map_picture_.size() >= size_t(wide) * 256)
    for (int y = 0; y < 256 && y + oy < fb.height(); ++y)
      for (int x = 0; x < wide; ++x) {
        const uint8_t ix = map_picture_[size_t(y) * size_t(wide) + size_t(x)];
        const uint16_t c = d.palette[ix & 15];
        if (!c || x + ox < 0 || x + ox >= fb.width()) continue;
        const uint32_t p = psx_rgb(c), under = fb.get(x + ox, y + oy);
        auto mix = [k](int a, int b) { return uint8_t((a * k + b * (MapScreen::kFull - k)) / MapScreen::kFull); };
        fb.put(x + ox, y + oy, rgb(mix(red(p), red(under)), mix(green(p), green(under)), mix(blue(p), blue(under))));
      }
  // The cursor: a soft disc over his square, shrinking and growing, added.
  if (off_map()) return;
  const int tx = room_.map_x + std::max(0, fx_floor(player_.x)) / 256 + stage_page_.x - map_span_.left;
  const int ty = room_.map_y + std::max(0, fx_floor(player_.y)) / 256 + stage_page_.y;
  const int tick = map_screen_.cursor_tick();
  const int x0 = ox + tx * 4 - 14 + tick, y0 = ty * 4 - 13 + tick, size = 32 - 2 * tick;
  const int shade = tick * 16 * k / MapScreen::kFull;
  for (int y = 0; y < size; ++y)
    for (int x = 0; x < size; ++x) {
      const int sx = x0 + x, sy = y0 + y;
      if (sx < 0 || sy < 0 || sx >= fb.width() || sy >= fb.height()) continue;
      const uint8_t ix = d.cursor[size_t(y * 32 / size) * 32 + size_t(x * 32 / size)];
      const uint16_t c = d.cursor_palette[ix & 15];
      if (!c) continue;
      const uint32_t p = psx_rgb(c), under = fb.get(sx, sy);
      auto add = [shade](int a, int b) { return uint8_t(std::min(255, b + a * shade / 128)); };
      fb.put(sx, sy, rgb(add(red(p), red(under)), add(green(p), green(under)), add(blue(p), blue(under))));
    }
}

bool Game::scene_quiet() const {
  return dialogue_.stream_stopped && (dialogue_.active || death_.active || maria_.active()) && !death_.castle_music;
}

// It falls with the picture, and is out a frame before the room changes: the
// change may hold the game up, and what is heard then is what was last set.
int Game::music_leaving() const {
  if (quiet_room(room_)) return 0;
  if (transition_.phase != Transition::FADE_OUT || transition_.target < 0 ||
      !quiet_room(world_[size_t(transition_.target)]))
    return 128;
  constexpr int kLast = 0xFF - transition::FADE_STEP;
  return 128 * std::max(0, kLast - transition_.fade) / kLast;
}

int Game::music_volume() const {
  const int level = front_settings_.music;  // the options' music volume, 0-10
  if (front_ || ending_) return 128 * level / 10;
  if (over_) return over_->volume(128 * level / 10);
  if (dialogue_.voice_left > 0 && dialogue_.voice) return 128 * level / 10;
  if (subs_.time_stop > 0) return 0;  // it plays on unheard while the stopwatch holds time
  if (familiar_voice_.speaking()) return 128 * level / 10;
  const int full = music_leaving() * level / 10;
  // A save room and the map screen: the music at half its volume.
  const int half = (room_.save_room || map_screen_.active()) ? 2 : 1;
  if (familiar_voice_.active()) return full * familiar_voice_.fade / FamiliarVoice::kFade / half;
  if (const FamiliarSong& s = familiar_song_; s.in || s.out) return full * (s.in ? s.in : s.out) / FamiliarSong::kFade / half;
  if (scene_quiet() && music_fade_ > 0) return full * music_fade_ / kSceneFadeFrames / half;
  return full / half;
}

void Game::reset() {
  words_.clear();
  stop_rain();
  stop_hum();
  leave_followers();
  scylla_ = ScyllaFight{};
  // A restart: the room as converted (undoing tile swaps), the opening not
  // yet played and full health, so a reset always reproduces the same run.
  status_.new_game();
  status_.make_all(items_);
  player_.weapon_item = status_.equipment[slot::HAND_1];
  player_.weapon_item2 = status_.equipment[slot::HAND_2];
  {
    const MenuSettings keep = menu_.settings;  // the System settings outlast a restart
    menu_ = PauseMenu{};
    menu_.settings = keep;
    if (!keep.buttons.complete()) menu_.settings.buttons = {};  // (restarted while he was choosing)
  }
  notice_ = Notice{};
  announcements_.clear();  // ("LEVEL UP" and the like hold the game still while they show)
  message_box_ = MessageBox{};
  transition_ = Transition{};
  taken_.clear();
  water_pain_ = 0;
  hud_.show_now();
  magic_ring_ = -1;
  time_held_ = false;
  pending_damage_ = -1;
  castle_music_ = false;
  castle_map_ = CastleMap{};
  map_screen_ = MapScreen{};
  was_scene_quiet_ = false;
  last_music_ = fading_music_ = music_fade_ = 0;
  robbed_ = false;
  arena_talk_heard_ = false;
  castle_flags_ = CastleFlags{};
  quiet_wind_ = false;
  hall_fade_ = 0;
  hall_shade_ = -1;
  dying_ = 0;
  hit_numbers_.clear();
  if (!world_.empty() && room_index_ >= 0) room_ = world_[size_t(room_index_)];
  opening_done_ = false;
  coffin_.reset();
  loaded_quiet_ = false;
  confession_bells_ = false;
  effects_.clear();
  rng_ = 0x2545F491u;
  commands_ = HandCommands{};  // half a move put in before is no part of this game
  if (loading_ && !loading_->room.empty()) flags_stage_.clear();  // a saved game: its stage starts anew, gears, bridge and lift as at first
  armor_lord_beaten_ = false;
  // Nothing of the game before: the blows a shield has stopped, the enemies'
  // numbers, how the warp rooms' rocks lie, which of the clock room's statues
  // stand aside.
  blocks_ = 0;
  tags_ = 0;
  relic_msg_ = RelicMessage{};  // ("Obtained ...", still on its way out)
  shield_ = ShieldState{};
  threw_timer_ = cast_timer_ = 0;
  hurt_by_ = 0;
  state_seen_ = PlayerState::Stand;
  sub_seen_ = 0;
  pending_element_ = flung_damage_ = 0;
  using_hand_ = -1;
  last_attack_ = 0;
  shot_ids_ = enemy_serials_ = 0;
  healing_mail_ = 0;
  red_tint_ = 0;
  gas_ready_ = false;
  familiar_holds_ = familiar_busy_ = false;
  warp_ = WarpRoom{};
  mechanisms_.new_game();
  beaten_guards_ = 0;  // a restart is a fresh run (the original's flag lasts until the stage reloads)
  // A loaded game: what it remembers is in place before the room's objects
  // come alive, so they see what has been opened.
  if (loading_) take_saved_state(*loading_);
  set_clock_inputs();  // (the clock room's hands stand at this game's time from the first)
  start_room_scenery();
  spawn_room_enemies();
  familiar_.reset();  // (placed again as play goes on)
  familiar_kind_ = Familiar::NONE;
  familiar_voice_.stop();
  familiar_song_.stop();
  hits_landed_ = 0;
  player_.spawn(room_);
  if (loading_ && !loading_->room.empty()) {
    place_player(loading_->x, loading_->y);
    player_.facing_left = loading_->facing_left;
  }
  prev_held_ = 0;
  raw_prev_ = 0;
  held_for_.fill(0);
  frame_ = 0;
  update_camera(true);
  spawn_objects(true);
  settle_camera();
  take_first_look(0);
}

// The pause menu's buttons: presses, and repeats while held (after 16
// frames, every 4).
void Game::step_menu(uint16_t held) {
  const uint16_t pressed = held & ~raw_prev_;
  uint16_t repeat = 0;
  for (int b = 0; b < 16; ++b) {
    if (!(held & (1 << b))) { held_for_[size_t(b)] = 0; continue; }
    const int t = ++held_for_[size_t(b)];
    if (t == 1 || (t >= 16 && (t - 16) % 4 == 0)) repeat |= uint16_t(1 << b);
  }
  raw_prev_ = held;
  std::vector<int> sounds;
  const bool closed = menu_.update(pressed, repeat, status_, items_, relics_, sounds);
  for (int id : sounds) play_sfx(id);
  if (closed || !menu_.active()) {
    armor_aloud_ = true;
    play_sfx(Mixer::RESUME_LOOPS);
    // Back to the game with what is now equipped.
    status_.make_all(items_);
    player_.weapon_item = status_.equipment[slot::HAND_1];
    player_.weapon_item2 = status_.equipment[slot::HAND_2];
    if (relics_.familiar() != familiar_kind_) call_familiar(Familiar::CALLED);
  }
}

// A water tile (a pack's '~') at a room pixel.
bool Game::water_tile(int x, int y) const {
  if (x < 0 || y < 0 || x >= room_.pixel_width() || y >= room_.pixel_height()) return false;
  return classify(room_, x, y).effects & fx_bits::WATER;
}

// The caverns' great fall is heard from the rooms around it, a loop that
// runs on from one into the next and stops where it has faded out. (The
// original only starts it from the rooms beside the shaft; here the shaft
// does too, for a game loaded there.)
void Game::update_roar() {
  int volume = 0, pan = 0;
  cavern_.roar(fx_floor(player_.x), cam_y_, volume, pan);
  if (!volume) {
    if (roar_) play_sfx(Mixer::RELEASE_LOOP);
    roar_ = 0;
    return;
  }
  const int now = volume << 8 | (pan + 8);
  if (now != roar_) play_sfx(roar_ ? int(Mixer::LOOP_LEVEL) : int(sfx::WATERFALL_LOOP), volume, pan);
  roar_ = now;
}

void Game::splash_water(std::vector<WaterMark>& marks) {
  for (const WaterMark& m : marks) {
    water_fx_.mark(m);
    if (!m.wave) play_sfx(sfx::WATER_SPLASH_JUMP, 0x7F, water_pan(m.x - cam_x_));
  }
  marks.clear();
}

// Alucard and the water (the original's EntityAlucardWaterEffect): how
// deep he is below the room's water surface (measured from 25 px below his
// centre, 5 as a bat or mist), and whether he is under it (deeper than 16
// standing, 8 crouching or as the wolf, 6 as a bat or mist, 4 as a crouching
// wolf). Under it, without the Holy Symbol, it hurts: 1 HP every 10 frames,
// the scrape each time and the pain voice at most every 32. The splashes,
// ripples and the pull of a current are water_effects.h.
WaterEffects::Wader Game::wader(const Player& p) {
  const bool bat = p.state == PlayerState::Bat, mist = p.state == PlayerState::Mist, small = bat || mist;
  const bool wolf = p.state == PlayerState::Wolf;
  const bool crouch = p.state == PlayerState::Crouch || (wolf && p.sub == sub::WOLF_CROUCH);
  WaterEffects::Wader w;
  w.x = fx_floor(p.x);
  w.y = fx_floor(p.y) + (small ? 5 : 25);
  w.vx = p.vx;
  w.vy = p.vy;
  w.full = crouch ? (wolf ? 10 : 20) : small ? 12 : wolf ? 20 : 40;
  w.bat = bat;
  w.mist = mist;
  w.wall_left = p.contact.wall_left;
  w.wall_right = p.contact.wall_right;
  return w;
}

// The stage's water areas, or else (a room of a pack's own stage, with no
// table) the top of the water tiles over the point it is measured from.
WaterReading Game::water_round(const WaterEffects::Wader& w) const {
  WaterReading at;
  const auto sd = stage_data_.find(room_.stage);
  if (scylla_stage()) {  // rising and falling
    if (water_index_ >= 0) at = WaterEffects::read(scylla_.water(), water_index_, water_count_, w.x, w.y);
  } else if (sd != stage_data_.end() && !sd->second.water.empty()) {
    if (water_index_ >= 0) at = WaterEffects::read(sd->second.water, water_index_, water_count_, w.x, w.y);
  } else if (const bool below = water_tile(w.x, w.y);  // standing, the point is in the floor itself: the water is the tile over it
             below || (water_tile(w.x, w.y - 16) && classify(room_, w.x, w.y).effects & fx_bits::SOLID)) {
    int surface = (w.y - (w.y & 15)) - (below ? 0 : 16);
    while (surface > 0 && water_tile(w.x, surface - 1)) surface -= 16;
    at.in = true;
    at.depth = w.y - surface;
    at.to_left = at.to_right = 0x100;
    at.area = {w.x - 0x100, 0x200, 0, surface, room_.pixel_height(), 7, 7, 0};
  }
  return at;
}

void Game::wet(Player& p, const WaterReading& at) {
  p.water_depth = p.deep_depth = 0;
  p.deep_water = false;
  if (!at.in) return;
  const bool small = p.state == PlayerState::Bat || p.state == PlayerState::Mist, wolf = p.state == PlayerState::Wolf;
  const bool crouch = p.state == PlayerState::Crouch || (wolf && p.sub == sub::WOLF_CROUCH);
  const int limit = crouch ? (wolf ? 4 : 8) : small ? 6 : wolf ? 8 : 16;
  p.water_depth = at.depth;
  p.deep_water = at.depth > limit;
  p.deep_depth = std::max(0, at.depth - limit);
}

void Game::work(Works& w, Room& room, Player& p, uint16_t pressed) {
  w.works.pressed = pressed;
  const auto middle = [](int at, int half, int size, int all) { return std::clamp(at - half, 0, std::max(0, all - size)); };
  w.works.cam_x = middle(fx_floor(p.x), 128, 256, room.pixel_width());
  const int cam_y = middle(fx_floor(p.y), 128, 240, room.pixel_height());
  w.works.update(room, p, cam_y, w.flags, ++w.frame, [&w] {
    w.seed = w.seed * 1103515245u + 12345u;
    return int(w.seed >> 16 & 0xFF);
  });
}

void Game::soak(Player& p) const {
  const WaterEffects::Wader w = wader(p);
  const WaterReading at = water_round(w);
  p.x += WaterEffects::pull(at, w);
  wet(p, at);
}

void Game::update_water() {
  if (water_pain_) --water_pain_;
  const WaterEffects::Wader w = wader(player_);
  const WaterReading at = water_round(w);
  if (scylla_stage()) water_fx_.shift(scylla_.moved);
  player_.x += water_fx_.update(at, w);
  for (const WaterEffects::Heard& h : water_fx_.sounds) play_sfx(h.id, 0x7F, water_pan(h.x - cam_x_));
  wet(player_, at);
  if (water_hurts_ && !player_.deep_water) {
    water_hurts_ = false;
    play_sfx(Mixer::HUSH_WATER);
  }
  if (!player_.deep_water || relics_.holy_symbol || dying_ || player_.invincible_timer > 0 ||
      player_.state == PlayerState::Hit)
    return;
  hero_lights_.shimmer(hero_light::DROWNING);
  if (!water_pain_) play_sfx(VO_PAIN_E);
  water_pain_ = 0x20;
  water_hurts_ = true;
  if (frame_ % 10 == 0) {
    play_sfx(SFX_SCRAPE);
    if (status_.hp <= 1) {
      status_.hp = 0;
      strike_down(Player::DeathBy::Water, false);
    } else {
      --status_.hp;
    }
  }
}

// A fireball from his bat's mouth (or a familiar bat's): two frames of
// travel ahead of it and 4 px up; its numbers from spell 9 (GetSpellDef:
// attack + (INT * 2 + 0-11) / 10).
void Game::shoot_fireball(fx x, int y) {
  Effect f{Effect::Fireball, 0, y - 4, 0};
  f.fx_vx = (player_.facing_left ? -1 : 1) * FX(3.5);
  f.fx_x = x + 2 * f.fx_vx;
  f.x = fx_floor(f.fx_x);
  f.facing_left = player_.facing_left;
  const SpellDef& sp = subweapon_table_.spells[spell::BAT_FIREBALL];
  if (subweapon_table_.spells_loaded) {
    f.attack = sp.attack + (status_.stats_total[stat::INT] * 2 + int(rand8() % 12)) / 10;
    f.element = sp.element;
    f.stun = sp.stun;
    f.invincible = sp.invincible;
  } else {
    f.attack = damage::FIREBALL;  // without the disc's table
    f.element = 0x8000;
    f.invincible = 16;
  }
  play_sfx(sfx::QUICK_STUTTER_EXPLODE_A);
  effects_.push_back(f);
}

void Game::step_words() {
  words_.update(player_.x - fx_from_int(scenery_x()), player_.y - fx_from_int(cam_y_), player_.contact.ground, view_extra() / 2);
  if (words_.clink) play_sfx(sfx::GUARD_TINK);
}

void Game::step_lights() {
  HeroLights::Causes why;
  why.poison = status_.poison;
  why.curse = status_.curse;
  why.in_water = player_.deep_water && !relics_.holy_symbol;
  why.agunea = std::any_of(hands_.shots.begin(), hands_.shots.end(), [](const HandShot& s) { return s.alive && s.kind == ShotKind::Agunea; });
  hero_lights_.update(player_, why);
}

// His MP full again: a ring of light and a chime, but only once he is himself
// and on his feet (func_80109990 and the states whose status has 0x100000).
void Game::watch_magic() {
  const bool full = status_.mp >= status_.mp_max;
  if (magic_ring_ < 0) magic_ring_ = !full;
  if (!full) { magic_ring_ = 1; return; }
  if (!magic_ring_) return;
  switch (player_.state) {
    case PlayerState::Walk: case PlayerState::Crouch: case PlayerState::Fall: case PlayerState::Jump:
    case PlayerState::HighJump: case PlayerState::Spell: break;
    case PlayerState::Stand: if (player_.sub != sub::CHAIR_SIT) break; return;
    default: return;
  }
  magic_ring_ = 0;
  hero_lights_.outline(hero_outline::MAGIC_FULL);
  play_sfx(sfx::UI_MP_FULL);
}

void Game::step(const InputFrame& pads) {
  keep_room_for_more();
  const InputFrame input{uint16_t(pads.held | pads.direct)};
  // What the buttons make him do, after the button settings (button_setup.h).
  // Menus, the map, talks and doors go by the buttons themselves.
  // The button left over is the Twin Emblem's: BTN_L2 here, whichever it is.
  const auto deeds = [&] {
    const ButtonSetup& set = menu_.settings.buttons;
    return uint16_t(set.apply(pads.held) | (set.spare_held(pads.held) ? BTN_L2 : 0) | pads.direct);
  };
  // The title screen and the file menu, before a game starts.
  if (front_) {
    step_front_end(input.held);
    return;
  }
  if (over_) {
    step_game_over(input.held);
    return;
  }
  if (ending_) {
    step_ending(input.held);
    return;
  }
  // The palette effects run every frame, paused or not (only the colours).
  if (sprites_) {
    update_cloak_colours();
    update_red_rim();
    palette_fx_.step(sprites_->palettes);
    stage_colours_.step(stage_palettes());
    palette_fx_.apply(sprites_->palettes);
  }
  // The pause menu: while it is open, the game stands still.
  if (menu_.active()) {
    step_menu(input.held);
    prev_held_ = deeds();
    return;
  }
  // The map screen: likewise (castle_map.h).
  if (map_screen_.active()) {
    step_map_screen(uint16_t(input.held & ~raw_prev_), input.held);
    raw_prev_ = input.held;
    prev_held_ = deeds();
    return;
  }
  // Changing rooms: everything waits while the screen fades out and in.
  // Presses made meanwhile are lost, as in the original.
  if (in_room_transition()) {
    step_room_transition();
    raw_prev_ = input.held;
    prev_held_ = deeds();
    ++status_.frames;
    ++frame_;
    return;
  }
  leave_first_look();  // the room's own objects take over (game_first_look.cpp)
  if (notice_.timer && !corner_taken() && !--notice_.timer) notice_.text.clear();
  // The HUD's own animation and the announcements on show.
  hud_.update(status_, status_.subweapon != 0);
  hud_.enough_hearts = status_.subweapon && status_.hearts >= heart_cost(status_.subweapon);
  if (const int code = hud_.hp_colours(status_); code != hud_.colours && palette_fx_.start(code)) hud_.colours = code;
  for (Announcement& a : announcements_) {
    a.update();
    if (a.opens) hero_lights_.outline(hero_outline::LEVEL_UP);
  }
  announcements_.erase(std::remove_if(announcements_.begin(), announcements_.end(),
                                      [](const Announcement& a) { return a.done; }),
                       announcements_.end());
  hit_numbers_.update(display_corner(), {view_x(), cam_y_}, !announcements_.empty());
  // While one is on show ("LEVEL UP", "MAX HP UP" ...) the game stands
  // still, as in the original: its text object sets the graphics struct's
  // unk28 to 3 while it plays and back to 0 as it ends (EntityLevelUpAnimation,
  // dra 7E4BC.c). Only the announcement and the HUD move; play resumes the
  // frame after it has gone. Presses made meanwhile are lost.
  // TODO(verify): the original sets unk28 partway into its first step
  // (when D_80138090 reaches 2), so its freeze may start a few frames later.
  // The words by him, his own numbers and the light on him go on meanwhile, as in the original.
  if (!announcements_.empty()) {
    step_words();
    step_lights();
    raw_prev_ = input.held;
    prev_held_ = deeds();
    ++status_.frames;
    return;
  }
  // MP comes back one point every 64 frames (the original does this in its
  // HUD code, DrawHudSubweapon), but not in a form or coming out of one, high
  // jumping, hit or stone, nor cursed or poisoned. The Mystic Pendant adds
  // another half way.
  const bool mp_waits = [&] {
    switch (player_.state) {
      case PlayerState::HighJump: case PlayerState::Hit: case PlayerState::Stone: case PlayerState::Dying:
      case PlayerState::Bat: case PlayerState::UnmorphBat:
      case PlayerState::Mist: case PlayerState::UnmorphMist:
      case PlayerState::Wolf: case PlayerState::UnmorphWolf: return true;
      default: return status_.curse > 0 || status_.poison > 0 || status_.shield_power > 0 && shield_.item == item::ALUCARD_SHIELD && shield_.visible();
    }
  }();
  if (!mp_waits && status_.mp < status_.mp_max &&
      (!(frame_ & 0x3F) || ((frame_ & 0x3F) == 0x1F && status_.worn(item::MYSTIC_PENDANT))))
    ++status_.mp;
  {
    const uint16_t raw_pressed = input.held & ~raw_prev_;
    pressed_now_ = raw_pressed;
    raw_held_ = input.held;
    raw_prev_ = input.held;
    held_for_.fill(0);
    start_tap_ = raw_pressed & BTN_START;
    // The save room's coffin (save_coffin.h): pressing up in the middle saves.
    coffin_frame_ = SaveCoffin::Frame{};
    if (room_.save_room && !dying_) {
      std::vector<int> sounds;
      coffin_frame_ = coffin_.update(player_, raw_pressed, frame_, sounds);
      for (int id : sounds) play_sfx(id);
      if (coffin_frame_.palette_fx) palette_fx_.start(coffin_frame_.palette_fx);
      if (coffin_frame_.fill) { status_.hp = status_.hp_max; status_.mp = status_.mp_max; hud_.hold_saving(); }
      if (coffin_frame_.save) {
        std::string err;
        coffin_.saved(write_save_here(err));
      }
      if (coffin_frame_.dream) leave_through_black("dre_00", 16, 180);
    }
    const bool can_pause = !dying_ && !run_.active && !door_.active && !red_door_control() && !death_.active &&
                           !maria_.walker && !clock_meeting_.guide && !hip_meeting_.guide && !chapel_meeting_.holding() && !arena_scene_.guide && !richter_scene_.guide && !dream_scene_.holding() && !(dialogue_.active && !librarian_.here) && !librarian_.locked && !coffin_frame_.pause_locked &&
                           !mechanisms_.no_pause && !warp_.holds_player() && !familiar_busy_ && !card_.active();
    if ((raw_pressed & BTN_START) && can_pause) {
      // The original opens it without a sound, holding the music.
      menu_.him = player_anims_.get();
      menu_.other_shape = player_.state == PlayerState::Bat || player_.state == PlayerState::UnmorphBat ||
                          player_.state == PlayerState::Mist || player_.state == PlayerState::UnmorphMist ||
                          player_.state == PlayerState::Wolf || player_.state == PlayerState::UnmorphWolf;
      menu_.stone = player_.state == PlayerState::Stone;
      menu_.finished = save_mark_ != 0;
      menu_.open();
      play_sfx(Mixer::HOLD_LOOPS);
      prev_held_ = deeds();
      return;
    }
    if ((raw_pressed & BTN_SELECT) && can_pause && castle_map_data_ && room_.has_map) {
      open_map_screen();
      prev_held_ = deeds();
      return;
    }
  }
  ++status_.frames;
  // During the scripted opening run, its buttons replace the player's; while
  // dying, nothing does.
  // A red door walking the player through holds his buttons too.
  const RedDoor* red = red_door_control();
  // The Doppelganger's room holds his buttons while it walks him in and the
  // door opens (the original's demo_timer: counted down as it's used).
  const bool dop_hold = dop_.active && dop_.hold > 0;
  if (dop_hold) --dop_.hold;
  const uint16_t buttons = dying_ || familiar_holds_ ? 0
                        : warp_.holds_player() || card_.active() ? 0
                        : dop_hold       ? dop_.pad
                        : run_.active    ? run_.pad
                        : door_.active   ? door_.pad
                        : death_.active  ? death_.pad
                        : maria_.walker && !(red && red->step == RedDoor::PushOut) ? maria_.pad  // (come in by her door, he is walked clear of it first)
                        : clock_meeting_.guide ? clock_meeting_.pad
                        : hip_meeting_.hold ? hip_meeting_.pad
                        : chapel_meeting_.holding() ? chapel_meeting_.pad
                        : arena_scene_.hold ? arena_scene_.pad
                        : richter_scene_.hold ? richter_scene_.pad
                        : dream_scene_.holding() ? dream_scene_.pad
                        : librarian_.steering() ? librarian_.pad
                        : red            ? red->pad
                        : coffin_frame_.hold_pad ? coffin_frame_.pad
                        : mechanisms_.pad_active ? mechanisms_.pad
                                         : deeds();
  const uint16_t held = buttons & ~BTN_L2, pressed = held & ~prev_held_;
  if (buttons & ~prev_held_ & BTN_L2) swap_subweapons();
  pad_tapped_ = pressed;
  const uint32_t swings_before = player_.swing_count;
  watch_magic();
  update_water();
  cavern_.update();
  crypt_.update(room_, {cam_x_, view_w_, fx_floor(player_.x), fx_floor(player_.y), 0}, castle_flags_.has(UpperFlag::SpikesLit));
  update_roar();
  player_.swing_roll = rand8();
  const PlayerState state_before = player_.state;
  const FrameSet set_before = frame_set_of(player_.anim.anim);
  const int frame_before = player_.anim.frame();
  // The hands hold what the equipment says (also after a change from outside the menu).
  player_.weapon_item = status_.equipment[slot::HAND_1];
  player_.weapon_item2 = status_.equipment[slot::HAND_2];
  player_.throw_request = 0;
  using_hand_ = -1;
  player_.shield_lost = shield_.flying();
  player_.fireball_ready = !subweapon_table_.spells_loaded ||
                           status_.mp >= subweapon_table_.spells[spell::BAT_FIREBALL].mp;
  player_.spike_proof = status_.equipment[slot::BODY] == item::SPIKE_BREAKER;
  player_.purse.left = status_.mp;
  player_.purse.clock = uint32_t(frame_);
  player_.purse.smashed = player_.purse.charged = false;
  if (subweapon_table_.spells_loaded) {
    player_.purse.wing_smash = subweapon_table_.spells[spell::WING_SMASH].mp;
    player_.purse.wolf_charge = subweapon_table_.spells[spell::WOLF_CHARGE].mp;
  }
  step_curse();
  // What an attack press is for: a spell, the sub-weapon, a special move or
  // what a hand holds (game_hands.cpp).
  const bool cast = decide_attack(held, pressed);
  if (cast) player_.purse.left = status_.mp;
  const bool paired = launch_.pair;  // the shield's button was the joint attack's: no guard
  player_.update(held, cast || paired ? uint16_t(pressed & ~(BTN_ATTACK | BTN_ATTACK2)) : pressed, room_, relics_);
  status_.mp = player_.purse.left;
  if (player_.purse.smashed) status_.learn_spell(spell::WING_SMASH);  // doing it teaches it
  if (player_.purse.charged) status_.learn_spell(spell::WOLF_CHARGE);
  break_spikes();
  explore_map();
  if (weapons_) shield_.update(player_, *weapons_);
  step_shield_power();
  step_shield_gifts();
  if (player_.threw && using_hand_ >= 0) {  // (without the disc's weapons)
    // One used: another from the inventory takes its place, or the hand empties.
    const int s_slot = using_hand_ == 0 ? slot::HAND_1 : slot::HAND_2;
    const int it = status_.equipment[size_t(s_slot)];
    const bool used = HandItems::is_food(it) || start_drink(it);
    if (HandItems::is_food(it)) hand_items_.toss(it, using_hand_, player_, [this] { return rand8(); });
    if (used) {
      if (status_.hand_count[size_t(it)] > 0) --status_.hand_count[size_t(it)];
      else status_.equipment[size_t(s_slot)] = item::EMPTY_HAND;
      status_.make_all(items_);
    }
    player_.weapon_item = status_.equipment[slot::HAND_1];
    player_.weapon_item2 = status_.equipment[slot::HAND_2];
  } else if (threw_timer_ > 0) {
    --threw_timer_;
  }
  launch_attack(held, pressed);
  update_hands(held, pressed);
  update_familiar();
  eat_and_drink();
  check_way_up();
  step_library_card();
  step_equipment();
  for (int id : subs_.sounds) play_sfx(id);
  subs_.sounds.clear();
  // The mist form's cloud: formed on changing to mist, dispersing once the
  // body has grown back while turning back, gone with the form.
  if (hud_layout_.mist_loaded) {
    const bool in_mist = player_.state == PlayerState::Mist;
    const bool unmisting = player_.state == PlayerState::UnmorphMist;
    if (!in_mist && !unmisting) mist_.step = MistCloud::OFF;
    else if (in_mist && !mist_.active()) mist_.start(player_, hud_layout_, relics_.gas_cloud, set_before == FrameSet::Alucard ? frame_before : -1);
    else if (unmisting && player_.mist_grown && (mist_.step == MistCloud::GATHER || mist_.step == MistCloud::STEADY))
      mist_.disperse(player_, hud_layout_);
    mist_.update(player_, frame_, hud_layout_);
  }
  // The ripple and flash between forms (EntityPlayerBlinkWhite): started by
  // the change itself, then run after the player as the original's entity is.
  if (player_.state != state_before) {
    switch (player_.state) {
      case PlayerState::Bat:         transform_fx_.start(TransformFx::BatIn); break;
      case PlayerState::UnmorphBat:  transform_fx_.start(TransformFx::BatOut); break;
      case PlayerState::Wolf:        transform_fx_.start(TransformFx::WolfIn); break;
      case PlayerState::UnmorphWolf: transform_fx_.start(TransformFx::WolfOut); break;
      default: break;
    }
    if (transform_fx_.rippling()) transform_fx_.hold(int(set_before), frame_before);
  }
  transform_fx_.update(player_);
  step_lights();
  if (const bool held = subs_.time_stop > 0; held != time_held_) {
    if (held) hero_effects_.stop_time(player_);
    else hero_effects_.run_time();
    time_held_ = held;
  }
  hero_effects_.update(player_, dying_ > 0);
  for (int id : hero_effects_.sounds) play_sfx(id);
  step_words();
  for (int which : hero_effects_.words) words_.say(which);
  {
    const uint16_t changed = (held ^ prev_held_) & ~(BTN_START | BTN_SELECT | BTN_L2);
    const bool can = leaves_after_images(player_) && !status_.poison && !status_.curse && !player_.water_depth &&
                     !subs_.time_stop && !dying_ && !run_.hide_player && !mechanisms_.hide_player && !card_.hides_him() &&
                     hero_effects_.ghosts.empty();
    after_images_.update(player_, changed != 0, can, run_.active);
  }
  prev_held_ = buttons;
  if (player_.crash_shake) shake_.start(player_.crash_shake == 1 ? CameraShake::Small : CameraShake::Sideways);
  if (player_.crash_hurts && !dying_) crash_hurts_him();
  if (player_.stone_thud) shake_.start(CameraShake::Small);
  if (player_.stone_crumbled && !dying_) { player_.stone_crumbled = false; strike_down(Player::DeathBy::Stone, false); }
  if (player_.sound) play_sfx(player_.sound);  // voices ("What?" when stuck)
  if (player_.land_sound) play_sfx(player_.land_sound);
  update_sparkles();
  // Changing form: bat and mist with the low transform sound, the wolf with
  // the other (EntityAlucard).
  if (player_.state != state_before) {
    if (player_.state == PlayerState::Bat || player_.state == PlayerState::Mist) play_sfx(SFX_TRANSFORM_LOW);
    if (player_.state == PlayerState::Wolf) play_sfx(SFX_TRANSFORM);
  }
  // The bat screeches as it sets off flying straight left or right
  // (ControlBatForm).
  {
    const uint16_t dirs = held & (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN);
    const bool straight = player_.state == PlayerState::Bat && (dirs == BTN_LEFT || dirs == BTN_RIGHT);
    if (straight && !bat_screech_) play_sfx(SFX_BAT_SCREECH);
    bat_screech_ = straight;
  }
  if (player_.wolf_bark) play_sfx(SFX_WOLF_BARK);
  if (player_.swing_sound) play_sfx(player_.swing_sound);  // the weapon's own sound, at its pose
  else if (player_.swing_count != swings_before && !player_.swing.data) play_sfx(SFX_WEAPON_SWISH);  // stand-in sword
  // Half the time a swing comes with one of Alucard's four attack shouts
  // (func_8010EA54(8): rand() % 8, the first four).
  if (!player_.ordered && player_.swing_count != swings_before && player_.swing.data && !player_.swing.failed) {
    const int r = rand8() % 8;
    if (r < 4) play_sfx(VO_ATTACK_A + r);
  }

  // Visual effects.
  const int px = fx_floor(player_.x), py = fx_floor(player_.y);
  const int dir = player_.facing_left ? -1 : 1;
  if (player_.cast_fireball && subweapon_table_.spells_loaded)  // CastSpell(9) spends its MP
    status_.mp = std::max(0, status_.mp - subweapon_table_.spells[spell::BAT_FIREBALL].mp);
  if (player_.fired_fireball) {
    shoot_fireball(player_.x, py);
  }
  if (player_.sent_sonar) {
    play_sfx(sfx::BAT_ECHO_B);
    Effect e{Effect::Sonar, px, py, 0};
    e.peak = relics_.force_of_echo ? 0x100 : 0xA0;
    effects_.push_back(e);
    crypt_.cry(player_.facing_left);
  }
  if (player_.nodded) {
    // Up and away from him at 1/4 px a frame across and 3/8 up, starting
    // 16 px up and 8 px along that way. The Outer Wall's snore with it.
    if (room_.stage == "no1") play_sfx(sfx::ALU_ZZZ_SNORE);
    Effect z{Effect::Zzz, 0, 0, 0};
    z.fx_vx = dir * FX(0.25);
    z.fx_vy = -FX(0.375);
    z.fx_x = player_.x + 32 * z.fx_vx;
    z.fx_y = player_.y - fx_from_int(16);
    z.x = fx_floor(z.fx_x);
    z.y = fx_floor(z.fx_y);
    effects_.push_back(z);
  }
  const bool is_bat = player_.state == PlayerState::Bat;
  const bool sitting = player_.state == PlayerState::Stand && player_.sub == sub::CHAIR_SIT;
  for (Effect& e : effects_) {
    ++e.age;
    if (e.kind == Effect::Zzz) {
      e.fx_x += e.fx_vx;
      e.fx_y += e.fx_vy;
      e.x = fx_floor(e.fx_x);
      e.y = fx_floor(e.fx_y);
      e.frame = std::min(4, 1 + (e.age - 1) / 8);
      continue;
    }
    if (e.kind == Effect::Fireball) {
      e.fx_x += e.fx_vx;
      e.x = fx_floor(e.fx_x);
      e.scale_x = std::min(0x180, e.scale_x + 0x10);
      e.scale_y = std::min(0x100, e.scale_y + 0x10);
      e.frame = e.frame % 8 + 1;
      continue;
    }
    e.facing_left = player_.facing_left;  // the wave turns with the bat
    if (!e.fading) {
      e.strength += 10;
      if (e.strength > e.peak) { e.strength = e.peak; e.fading = true; }
    } else {
      e.strength -= 10;
    }
  }
  step_room(pressed);
  step_rest(is_bat, sitting);
}

// What the room does in a frame: its enemies, objects and scenery, the
// scenes played in it and the blows exchanged.
void Game::step_room(uint16_t pressed) {
  // The stopwatch holds time: enemies and their spawners stand still.
  subs_.held_by_others = hands_.sub_slots();
  subs_.update(room_, player_, cam_x_, cam_y_, view_w_, [this] { return rand8(); }, shot_ids_);
  for (int id : subs_.sounds) play_sfx(id);
  for (const Subweapons::Spark& s : subs_.sparks) hero_effects_.at(s.maker, s.kind, s.x, s.y);
  if (!subs_.time_stop && !hands_.holds_world() && !familiar_holds_) {
    update_zombie_spawner();
    update_merman_spawner();
    update_ghost_spawners();
    update_guard_spawners();
    update_medusa_spawners();
  }
  update_entities();
  pieces_.step(room_, cam_x_, cam_y_, view_extra());
  for (int id : pieces_.sounds) play_sfx(id);
  update_relic_orbs();
  if (stage_name_.active() && stage_name_.update([this] { return int(next_random() >> 24) & 0xFF; }))
    mark_stage_name_shown();
  for (Prop& p : props_) {
    const uint32_t slams = p.slams;
    p.update();
    if (p.slams != slams) play_sfx_at(SFX_SHUTTING_WINDOW, p.x - cam_x_, p.y - cam_y_);
  }
  {
    const int bstep = bridge_.step, bhold = bridge_.hold;
    bridge_.update(player_, cam_x_, cam_y_);
    if (bridge_.step != bstep) play_sfx(SFX_GATE_RISE);
    if (bridge_.hold == 2 && bhold != 2) play_sfx(SFX_LAND_SOFT);
  }
  {
    const int before = run_.step;
    run_.update(player_, cam_x_);
    if (before == 4 && run_.step == 5) play_sfx(VO_ATTACK_B);  // "Rah!" as he leaps the closing gate
  }
  {
    const int dstep = castle_door_.step;
    castle_door_.update(room_, opening_done_);
    if (dstep == 4 && castle_door_.step == 6) play_sfx(SFX_DOOR_SLAM);
  }
  wildlife_.update(scenery_x(), view_extra());
  for (int id : wildlife_.take_sounds()) play_sfx(id);
  sky_flashes_.update();
  marble_sky_.update(frame_, [this] { return rand8(); });
  ++chapel_sky_.ticks;
  door_.update(player_, cam_x_);
  if (door_.dusty) hero_effects_.kick_up(door_.dust_x + FX(4), player_.y + FX(24));  // at his feet
  // The doors, switches, weights and rocks: their rules, what they throw
  // out, and the solids they leave for the next frame's collision.
  // The elevators: the buttons pressed this frame, and where room 18's
  // button skeleton stands (the blood skeleton spawned with the button).
  mechanisms_.pressed = pressed_now_;
  mechanisms_.rider_x = -100000;
  for (const Enemy& e : enemies_)
    if (!e.gone && e.kind == EnemyKind::BloodSkeleton && e.tag == kButtonSkeleton)
      mechanisms_.rider_x = fx_floor(e.x);
  mechanisms_.cam_x = cam_x_;
  mechanisms_.barrel_burst = false;
  for (const Enemy& e : enemies_)
    if (!e.gone && e.kind == EnemyKind::ApeBarrel && e.step == APE_BARREL_BURST) {
      mechanisms_.barrel_burst = true;
      mechanisms_.barrel_x = fx_floor(e.x);
      mechanisms_.barrel_y = fx_floor(e.y);
    }
  set_clock_inputs();
  {
    const auto sd = stage_data_.find(room_.stage);
    if (sd != stage_data_.end() && mechanisms_.prizes.size() != sd->second.prize_drops.size())
      mechanisms_.prizes = sd->second.prize_drops;
  }
  for (Mechanism& m : mechanisms_.list)  // the flames on Olrox's torches go out with them
    if (m.kind == Mechanism::Kind::OxFlame && m.home_x >= 0) m.open = beaten_[size_t(m.home_x)];
  mechanisms_.update(room_, player_, cam_y_, castle_flags_, frame_, [this] { return rand8(); });
  for (int id : mechanisms_.sounds) play_sfx(id);
  update_scenery_sounds();
  if (mechanisms_.message) open_message_box(mechanisms_.message);
  mechanisms_.message = 0;
  if (mechanisms_.call_ape) place_ape(mechanisms_.ape_x, mechanisms_.ape_y, 2, -1);
  cavern_.set_alcove(mechanisms_.leaking(), mechanisms_.alcove_water(castle_flags_));
  splash_water(mechanisms_.water_marks);
  update_chamber_scene();
  if (mechanisms_.ferry_talk >= 0) start_ferry_talk(mechanisms_.ferry_talk);
  update_message_box();
  cam_dy_ = mechanisms_.cam_dy;
  // Diplocephalus's back: a ledge 8 px either side, 18 above it, that only
  // holds from above; standing there, Alucard is carried by how far it
  // moved and pressed 1 px down (the original's torso entity).
  for (Enemy& e : enemies_) {
    if (!diplocephalus_rideable(e)) continue;
    const int x = fx_floor(e.x), top = fx_floor(e.y) - 18;
    const int feet = fx_floor(player_.y) + sensors::FEET;
    if (player_.contact.ground && feet >= top - 2 && feet <= top + 2 && std::abs(fx_floor(player_.x) - x) <= 8 + 4 &&
        e.aux_x != 0) {
      player_.x += fx_from_int(x - fx_floor(e.aux_x));
      player_.y += fx_from_int(1);
    }
    e.aux_x = e.x;
    Room::Solid s;
    s.x0 = x - 8;
    s.x1 = x + 8;
    s.y0 = top;
    s.y1 = fx_floor(e.y) + 18;
    s.effects = fx_bits::FROM_ABOVE | fx_bits::SOLID;
    room_.solids.push_back(s);
  }
  // A Paranthropus's skull is another, 8 px either side and 10 above its
  // middle; it gives under him.
  for (const Enemy& e : enemies_) {
    int x = 0, y = 0;
    if (!paranthropus_skull(e, x, y)) continue;
    const int top = y - 10, feet = fx_floor(player_.y) + sensors::FEET;
    if (player_.contact.ground && std::abs(feet - top) <= 2 && std::abs(fx_floor(player_.x) - x) <= 8 + 4)
      player_.y += fx_from_int(2);
    room_.solids.push_back({x - 8, top, x + 8, y + 10, fx_bits::FROM_ABOVE | fx_bits::SOLID});
  }
  // The stone doors of Olrox's hall as they slide.
  for (const Enemy& e : enemies_)
    if (Rect r; olrox_gate_box(e, r)) room_.solids.push_back({r.x, r.y, r.x + r.w, r.y + r.h, fx_bits::SOLID});
  // A Fishhead is a solid block Alucard can stand on, 4 px narrower than
  // its hitbox either side (the original pushes him out of it each frame).
  for (const Enemy& e : enemies_) {
    if (e.kind != EnemyKind::Fishhead || e.gone || e.defeated) continue;
    const Rect b = e.body();
    if (b.empty() || b.w <= 8) continue;
    Room::Solid s;
    s.x0 = b.x + 4;
    s.x1 = b.x + b.w - 4;
    s.y0 = b.y;
    s.y1 = b.y + b.h;
    s.effects = fx_bits::SOLID;
    room_.solids.push_back(s);
  }
  if (mechanisms_.shake) shake_.start(CameraShake::Small);
  // The twin boss fight's manager: the blocks (solids for the next frame),
  // the stomp's shake, the prize and the win.
  if (twin_.active) {
    twin_.update(fx_floor(player_.x), frame_);
    for (int id : twin_.sounds) play_sfx(id);
    twin_.write_solids(room_);
    if (twin_.link.shake) { shake_.start(CameraShake::Small); twin_.link.shake = false; }
    if (twin_.prize_due)
      enemies_.push_back(make_boss_prize(cam_x_ + twin_.link.arena.prize_x, twin_.link.arena.prize_y));
    if (twin_.won) {
      castle_flags_.lab_twins = true;
      status_.record(time_event::SLOGRA_GAIBON);
    }
    if (twin_.link.meeting && (twin_.link.flags & twin::RETREATED)) castle_flags_.np3_twins = true;
  }
  update_dop_fight();
  update_lib_demon_fight();
  update_kara_fight();
  update_hip_fight();
  update_lair();
  update_richter();
  update_warp_room(pressed);
  step_dream_hold();
  update_scylla();
  update_librarian();
  for (Enemy& e : mechanisms_.spawned) enemies_.push_back(std::move(e));
  mechanisms_.spawned.clear();
  for (const Mechanisms::Find& found : mechanisms_.finds) uncover(found);
  if (door_.finished) opening_done_ = true;
  for (RedDoor& d : red_doors_) {
    d.unlocked = !d.sealed || relics_.jewel_of_open || room_.stage == "no2";
    d.update(player_, room_);
    if (d.sound) play_sfx(d.sound, 0x60, d.pan);
    if (d.notice) show_notice("Magically sealed.");
  }
  if (sky_swirl_) sky_angle_ = (sky_angle_ - 32) & 0xFFF;  // a turn every 128 frames
  if (ChapelMeeting& m = chapel_meeting_; m.due && m.due_x >= cam_x_ - 0x40 && m.due_x <= cam_x_ + 0x140 &&
                                          m.due_y >= cam_y_ - 0x40 && m.due_y <= cam_y_ + 0x120) {
    m.due = false;
    start_scene_talk(0);
  }
  // The cutscene script, then the actors it has brought in (in the
  // original's slot order: the script's entity comes first).
  if (dialogue_.active) {
    const auto cs = cutscenes_.find(room_.stage == "np3" ? "no3" : room_.stage);
    if (cs != cutscenes_.end()) {
      dialogue_.glyphs = &glyphs_;
      dialogue_.update(cs->second, cutscene_flags_, start_tap_ && (room_.stage != "dai" || chapel_meeting_.may_skip));
      for (int id : dialogue_.sfx) play_sfx(id);
      for (const CutsceneSpawn& sp : dialogue_.spawns) {
        // The Castle Entrance's actors (no3.h: E_DEATH_SCENE_MGR, E_DEATH).
        if (room_.stage == "lib") {
          librarian_.spawn(sp.id, castle_flags_.met_librarian);  // the guide and the shop's menu
        } else if (room_.stage == "nz0") {
          // The laboratory's actors (nz0.h: E_UNK4C the visitor, E_UNK4D the walker).
          if (sp.id == 0x4D) maria_.spawn_walker();
          else if (sp.id == 0x4C) maria_.spawn_visitor(sp.x, sp.y);
        } else if (room_.stage == "mar") {
          clock_meeting_.spawn(sp.id, sp.x, sp.y);
        } else if (room_.stage == "bo5") {
          hip_meeting_.spawn(sp.id, cam_x_ + sp.x, cam_y_ + sp.y);
        } else if (room_.stage == "dai") {
          chapel_meeting_.spawn(sp.id, sp.x, sp.y);  // the script's places are the room's
        } else if (room_.stage == "bo2") {
          arena_scene_.spawn(sp.id, sp.x, sp.y);
        } else if (room_.stage == "bo6" || room_.stage == "top") {
          richter_scene_.spawn(sp.id, sp.x, sp.y);  // the script's places are the room's
        } else if (in_dream()) {
          dream_scene_.spawn(sp.id);
        } else if (sp.id == 0x58) death_.start_manager();
        else if (sp.id == 0x5A) death_.spawn_death(cam_x_ + sp.x, cam_y_ + sp.y);
      }
    } else {
      dialogue_.active = false;
    }
    // The meeting's script has ended: the castle remembers it (EntityCutscene step 7).
    if (!dialogue_.active && room_.stage == "nz0") castle_flags_.met_maria = true;
    if (!dialogue_.active && room_.stage == "cen") chamber_scene_done();
    if (!dialogue_.active && room_.stage == "mar") status_.record(ClockMeeting::kEvent);
    if (!dialogue_.active && room_.stage == "bo5") {  // the Hippogryph's gallery (its EntityCutscene step 7)
      castle_flags_.set(UpperFlag::MetMariaHip);
      castle_flags_.met_maria = true;
    }
    if (!dialogue_.active && room_.stage == "dai") castle_flags_.set(UpperFlag::MetMariaDai);
    if (!dialogue_.active && room_.stage == "top") {  // the way up to the inverted castle
      castle_flags_.inverted_open = true;
      castle_flags_.set(UpperFlag::InvertedOpen);
      cutscene_flags_ |= RichterScene::kTalkOver;
    }
    if (!dialogue_.active && ferry_talk_ >= 0) {
      (ferry_talk_ ? castle_flags_.met_ferryman_1 : castle_flags_.met_ferryman_2) = true;
      ferry_talk_ = -1;
    }
  } else if (dialogue_.voice_left > 0) {
    --dialogue_.voice_left;  // a line that outlasts its script is said to its end, then gives the music back
  }
  if (maria_.active()) update_maria_scene();
  if (dream_.active) update_dream();
  if (const auto cs = cutscenes_.find("mar"); clock_meeting_.active() && cs != cutscenes_.end()) {
    clock_meeting_.update(fx_floor(player_.x) - cam_x_, cutscene_flags_, dialogue_.skip, cs->second);
    for (const ClockMeeting::Sound& s : clock_meeting_.sounds) play_sfx(s.id, s.volume, s.pan);
    if (clock_meeting_.statue_due) mechanisms_.statue_aside[1] = !mechanisms_.statue_aside[1];
  }
  if (const auto cs = cutscenes_.find("bo5"); hip_meeting_.active() && cs != cutscenes_.end()) {
    const bool lying = boss_prize_waiting();
    hip_meeting_.update(fx_floor(player_.x), lying, cam_x_, cutscene_flags_, dialogue_.skip, cs->second);
    if (hip_meeting_.stop_x >= 0) {
      player_.x = fx_from_int(hip_meeting_.stop_x);
      player_.vx = 0;
    }
  }
  if (chapel_meeting_.active() || dialogue_.active) update_chapel_meeting();
  if (death_.active) {
    const int before = death_.step;
    death_.update(player_, cam_x_, cam_y_, status_, cutscene_flags_);
    if (before == 2 && death_.step == 3) {  // the gear is gone
      player_.start_robbed();  // the manager's scripted input 0x10000: he reels, then "What?!"
      hero_effects_.cue(player_, maker::BURST);
      // He turns red and the light of a turned-away blow runs over him.
      red_tint_ = 6;
      struck_colours_ = kRedColours;
      hero_lights_.shimmer(hero_light::DODGE);
      status_.make_all(items_);
      player_.weapon_item = status_.equipment[slot::HAND_1];
      player_.weapon_item2 = status_.equipment[slot::HAND_2];
    }
    for (int id : death_.sounds) play_sfx(id);
    // While the meeting lasts the view keeps to the room's lower half.
    constexpr int kDeathViewTop = 0xFC;
    if (room_.pixel_height() >= kDeathViewTop + 0x100) cam_bounds_[1] = death_.active ? kDeathViewTop : 0;
    // At the height of the glare the swirl goes, the room's own background
    // comes back and the castle's music starts; once it has faded, a fresh
    // lightning entity takes over the sky (EntityDeathCutsceneManager 4-5).
    if (death_.castle_music) { castle_music_ = true; sky_swirl_ = false; }
    if (death_.done) {
      robbed_ = true;
      status_.record(time_event::MET_DEATH);
      lightning_idle_ = false;
      lightning_ = Lightning{};
      lightning_.step = 0;  // its first flash right away
    }
  }
  // The scene stopping the music: what was playing fades out.
  {
    const bool quiet = scene_quiet();
    if (quiet && !was_scene_quiet_ && last_music_ && !(dialogue_.voice_left > 0 && dialogue_.voice)) {
      fading_music_ = last_music_;
      music_fade_ = kSceneFadeFrames;
    } else if (music_fade_ > 0) {
      --music_fade_;
    }
    if (!quiet) music_fade_ = 0;
    was_scene_quiet_ = quiet;
    if (!librarian_.voice.active()) last_music_ = music_id();  // (a line said in the shop is no music to fade)
  }
  // Background blocks and their makers, with the camera where it was last frame.
  bg_blocks_.update(scenery_x(), view_extra());
  for (int obj : bg_blocks_.take_finished()) despawn_object(obj);
  if (!looking_ahead_) resolve_combat();
  // Experience may have brought a level (or two).
  if (!looking_ahead_) {
    struct R { Game* g; int operator()() const { return g->rand8(); } };
    // One announcement a frame, in the original's order (CheckAndDoLevelUp):
    // max HP up, max hearts up, relic, then a level. Each makes the level-up
    // text entity, whose first step plays the fanfare.
    const char* text = nullptr;
    int kind = -1;
    if (status_.pending_hp_up) {
      --status_.pending_hp_up;
      text = "MAX HP UP";
      kind = Announcement::LIFE_MAX_UP;
    } else if (status_.pending_heart_up) {
      --status_.pending_heart_up;
      text = "MAX HEARTS UP";
      kind = Announcement::HEART_MAX_UP;
    } else if (status_.pending_relics) {
      --status_.pending_relics;  // the relic's own name is already on show
      kind = Announcement::GOT_ITEM;
    } else if (status_.check_level_up(items_, R{this})) {
      text = "LEVEL UP";
      kind = Announcement::LEVEL_UP;
    }
    if (kind >= 0) {
      play_sfx(SFX_LEVEL_UP);
      hero_lights_.shimmer(hero_light::LEVEL_UP);
      if (hud_layout_.loaded) {
        announcements_.emplace_back();
        announcements_.back().start(kind, fx_floor(player_.x), fx_floor(player_.y), hud_layout_);
      } else if (text) {
        show_notice(text);
      }
    }
  }
  update_lightning();
  // The first hallway (EntityBackgroundLightning, parameter 1): dark until
  // the player is past x 0x300 there, flashing with the lightning; then
  // CASTLE_TURNED_ON (the music, the zombies) and the lights fade up, one
  // palette step every 8 frames for 15 steps, with no lightning meanwhile;
  // after that it is lit and the lightning starts again at once.
  hall_shade_ = -1;
  for (size_t i = 0; i < room_.objects.size(); ++i) {
    const Room::Object& o = room_.objects[i];
    if (o.name != "bg_lightning" || o.params != 1 || !object_alive(int(i))) continue;
    if (!castle_music_) {
      quiet_wind_ = true;
      if (fx_floor(player_.x) > 0x300) {
        castle_music_ = true;
        hall_fade_ = 1;
      }
    }
    if (hall_fade_ > 0) {
      const int step = 1 + (hall_fade_ - 1) / 8;  // the fade's frame, 1..15
      if (step >= 15 && hall_fade_ % 8 == 0) {
        hall_fade_ = 0;
        lightning_ = Lightning{};
        lightning_.step = 0;  // SetStep(1): the next flash right away
      } else {
        ++hall_fade_;
      }
      hall_shade_ = step < 15 ? 1 + step : -1;  // states 2..15; step 15 is the lit set
    } else if (!castle_music_) {
      hall_shade_ = lightning_.lit ? 1 : 0;
    }
  }
}

// The end of a frame: what has run out goes, the ways out of the room, and
// the camera with what comes into its reach.
void Game::step_rest(bool is_bat, bool sitting) {
  std::erase_if(effects_, [&](const Effect& e) {
    if (e.kind == Effect::Sonar) return e.strength < 0 || !is_bat;  // ends with bat form
    if (e.kind == Effect::Zzz) return e.age > 32 || !sitting;     // gone when he gets up
    // The fireball goes on through walls until it hits something or leaves
    // the screen (the original's off-camera flag; no timer of its own).
    const int sx = e.x - cam_x_;
    return e.age > 1000 || sx < -64 - view_extra() || sx > ORIGINAL_SCREEN_W + 64 + view_extra();
  });
  const uint32_t room_before = room_changes_;
  const int old_scenery_x = scenery_x(), old_cam_y = cam_y_;
  check_throne_trigger();
  check_room_exit();
  finish_richter_scene();
  ++frame_;
  shake_.step();
  if (dying_ > DEATH_FADE && player_.dead_and_gone()) dying_ = DEATH_FADE;
  if (dying_ == DEATH_FADE && settings_read_) {
    start_game_over();
  } else if (dying_ && --dying_ == 0) {  // no title screen (a test run): back to the room's start, healed
    const Status kept = status_;
    const Relics kept_relics = relics_;
    const auto taken = taken_;
    const bool castle = castle_music_, quiet = quiet_wind_, opened = opening_done_, robbed = robbed_;
    const CastleFlags kept_flags = castle_flags_;
    const CastleMap kept_map = castle_map_;  // the explored squares stay explored
    reset();
    castle_flags_ = kept_flags;
    castle_map_ = kept_map;
    castle_music_ = castle;
    robbed_ = robbed;
    quiet_wind_ = quiet;
    opening_done_ = opened;
    status_ = kept;
    status_.hp = status_.hp_max;
    relics_ = kept_relics;
    taken_ = taken;
    player_.weapon_item = status_.equipment[slot::HAND_1];
    player_.weapon_item2 = status_.equipment[slot::HAND_2];
  }
  apply_camera_locks();
  update_camera(snap_camera_);
  snap_camera_ = false;
  if (twin_.active) keep_twins_in_view(enemies_, twin_.link, cam_y_);
  // Screen-space scenery follows the picture by its parallax.
  if (room_changes_ == room_before) {
    bg_blocks_.scroll(old_scenery_x - scenery_x(), old_cam_y - cam_y_);
    wildlife_.scroll(old_scenery_x - scenery_x(), old_cam_y - cam_y_);
    marble_sky_.scroll(old_scenery_x - scenery_x(), old_cam_y - cam_y_);
  }
  spawn_objects(room_changes_ != room_before);
  if (room_changes_ != room_before) take_first_look(0);
}

// The original's camera. Horizontally it keeps the player 128 px from the
// left of the screen, stopping at the room's edges. Vertically it aims to put
// the player 136 px down the screen, between 4 px from the room's top and 252
// px above its bottom; it follows straight away when the player moves down
// but catches up at only 4 px per frame when the player moves up. On entering
// a room it starts in place.
// The options' picture shape. Fitting the window takes its shape (told by
// the platform; until then 16:9).
void Game::apply_shape() {
  if (!settings_read_) return;  // no front end: the platform's own width stands
  if (front_settings_.shape == FrontSettings::Classic) { set_aspect(Aspect{4, 3}); return; }
  if (front_settings_.shape == FrontSettings::Wide || screen_shape_ <= 0) { set_aspect(Aspect{16, 9}); return; }
  // (A room narrower than that sits in the middle with black at its
  // sides, the HUD still at the screen's left edge.)
  const int w = int(SCREEN_H * screen_shape_ / 2 + 0.5) * 2;
  if (std::clamp(w, MIN_VIEW_W, MAX_VIEW_W) / 2 * 2 != view_w_) set_view_width(w);
}

void Game::set_screen_shape(double width_over_height) {
  if (std::abs(width_over_height - screen_shape_) < 1e-4) return;
  screen_shape_ = width_over_height;
  apply_shape();
}

void Game::set_view_width(int w) {
  w = std::clamp(w, MIN_VIEW_W, MAX_VIEW_W) & ~1;
  const int old_scenery_x = scenery_x();
  view_w_ = w;
  first_look_.reset();  // (taken for the old width)
  place_map();
  // The picture's new width moves the scenery camera: screen-space scenery
  // shifts with it as if the camera had scrolled, so nothing jumps.
  bg_blocks_.scroll(old_scenery_x - scenery_x(), 0);
  wildlife_.scroll(old_scenery_x - scenery_x(), 0);
  marble_sky_.scroll(old_scenery_x - scenery_x(), 0);
}

// The Master Librarian's room (librarian.h), after the script: the talk
// started at the door, Alucard steered and held, the chair's prizes.
void Game::update_librarian() {
  if (!librarian_.here) return;
  LibrarianScene::View v;
  v.x = fx_floor(player_.x) - cam_x_;
  v.room_y = fx_floor(player_.y);
  v.vy = player_.vy;
  v.ground = player_.contact.ground;
  v.transformed = player_.state == PlayerState::Bat || player_.state == PlayerState::Mist ||
                  player_.state == PlayerState::Wolf;
  v.gold = status_.gold;
  // What the shop screens read (librarian_shop.h).
  ShopHoldings& hold = librarian_.holdings;
  hold.status = &status_;
  hold.relics = &relics_;
  hold.spells = status_.spells;
  hold.map_bought = castle_flags_.bought_map;
  hold.unlock_level = stock_level(castle_flags_, relics_.has(0), save_mark_ != 0);
  librarian_.finished = save_mark_ != 0;
  librarian_.lists_status = &status_;
  // The menu's buttons: presses, and repeats while held (after 16 frames, every 4).
  const uint16_t tapped = pressed_now_;
  uint16_t repeat = 0;
  for (int b = 0; b < 16; ++b) {
    if (!(raw_held_ & (1 << b))) { shop_held_for_[size_t(b)] = 0; continue; }
    const int t = ++shop_held_for_[size_t(b)];
    if (t == 1 || (t >= 16 && (t - 16) % 4 == 0)) repeat |= uint16_t(1 << b);
  }
  LibrarianScene::Asks a =
      librarian_.update(v, cutscene_flags_, castle_flags_.librarian_drops,
                        castle_flags_.inverted_open, dialogue_.skip, !dialogue_.box, tapped, repeat);
  // Only one line at a time: the shop's over the talk's, a familiar's over both.
  if (familiar_voice_.active()) librarian_.voice.stop();
  if (dialogue_.voice_left <= 0) librarian_.voice.over = 0;
  else if (librarian_.voice.active()) librarian_.voice.over = dialogue_.voice;
  if (a.start_script) {
    const auto cs = cutscenes_.find("lib");
    if (cs != cutscenes_.end() && !cs->second.empty() && !dialogue_.active) {
      dialogue_.glyphs = &glyphs_;
      dialogue_.start(cs->second, 0, glyphs_.font == nullptr);
      dialogue_.vars.clear();
      for (const auto& [name, addr] : cs->second.vars)
        dialogue_.vars[addr] = name == "met_librarian" ? int(castle_flags_.met_librarian) : 0;
    }
  }
  if (a.pin_x >= 0) player_.x = fx_from_int(a.pin_x + cam_x_);
  if (a.met) {
    castle_flags_.met_librarian = true;
    status_.record(time_event::MET_LIBRARIAN);
  }
  for (int id : a.sounds) play_sfx(id);
  for (int item : a.drops) enemies_.push_back(make_drop(item, librarian_.x, librarian_.y));
  for (const ShopDeal& d : a.deals) take_shop_deal(d);
  for (const auto& [x, y] : librarian_.walls) {
    Room::Solid s;
    s.x0 = x - 8;
    s.x1 = x + 8;
    s.y0 = y - 0x48;
    s.y1 = y + 0x48;
    s.effects = fx_bits::SOLID;
    room_.solids.push_back(s);
  }
}

// A purchase or sale on the librarian's screens: the gold, and the goods
// into the inventory (a relic found, a scroll's spell learnt, the map).
void Game::take_shop_deal(const ShopDeal& d) {
  const ShopLine& l = d.line;
  if (d.sale) {
    status_.gold = std::min(999999, status_.gold + d.count * l.price);
    if (l.id >= 0 && l.id < item::NUM_BODY)
      status_.body_count[size_t(l.id)] = uint8_t(std::max(0, status_.body_count[size_t(l.id)] - d.count));
    return;
  }
  status_.gold -= d.count * l.price;
  if (l.category <= shop::ACCESSORY) {
    for (int i = 0; i < d.count; ++i) status_.add_item(items_, l.id, l.category == shop::HAND);
  } else if (l.category == shop::RELIC) {
    relics_.obtain(LibrarianShop::relic_of(l.id));
  } else if (l.id == 0) {
    castle_flags_.bought_map = true;
    castle_map_.show_bought();
  } else if (const int spell = LibrarianShop::scroll_spell(l.id); spell >= 0) {
    status_.learn_spell(spell);
  }
}

// The Lesser Demon's fight's controller (lesser_demon.h), after the
// entities: the music, the prize, the camera let go, the win remembered.
void Game::update_lib_demon_fight() {
  if (!lib_demon_.active) return;
  lib_demon_.update(fx_floor(player_.x), fx_floor(player_.y));
  if (lib_demon_.prize_due)
    enemies_.push_back(make_boss_prize(cam_x_ + 0x80, cam_y_ + 0x80));
  if (lib_demon_.won) {
    castle_flags_.lib_demon = true;
    status_.record(time_event::LESSER_DEMON);
  }
  if (lib_demon_.release_camera && std::erase_if(camera_locks_, [](const CameraLock& c) { return c.object < 0; })) {
    cam_bounds_[0] = 0;
    cam_bounds_[2] = 0x500;
  }
}

// Karasuman's fight's controller (karasuman.h), after the entities: the
// doors, the music, the prize, the win remembered. The doors push Alucard
// out of their way as they slide in (the original's GetPlayerCollisionWith).
// The Spike Breaker at work (e_spikes.h, EntitySpikes): in a room with the
// stage's spikes object, each spike tile in Alucard's column (from the row
// above him to the row below) breaks as he wears it, turning into the
// stage's broken tile (the "spikes_broken" tile set), with two pieces thrown
// off away from the walls it grew from, dust and a burst.
void Game::break_spikes() {
  if (!player_.spike_proof) return;
  if (std::none_of(room_.objects.begin(), room_.objects.end(), [](const Room::Object& o) { return o.name == "spikes"; }))
    return;
  const Room::TileSwap* broken = nullptr;
  for (const Room::TileSwap& t : room_.swaps)
    if (t.name == "spikes_broken") broken = &t;
  // Olrox's Quarters' come in three pictures, each with its own broken one.
  const bool hanging = room_.stage == "no2";
  auto broken_like = [&](int picture) -> const Room::TileSwap* {
    for (const Room::TileSwap& whole : room_.swaps)
      if (whole.name.rfind("spikes_whole_", 0) == 0 && whole.picture == picture)
        for (const Room::TileSwap& t : room_.swaps)
          if (t.name == "spikes_broken_" + whole.name.substr(13)) return &t;
    return nullptr;
  };
  if (!broken && !hanging) return;
  const int tx = fx_floor(player_.x) >> 4, row = fx_floor(player_.y) >> 4;
  for (int ty = row - 1; ty <= row + 1; ++ty) {
    const uint8_t code = room_.code(tx, ty);
    if (code < col::SPIKES || code > col::SPIKES + 3) continue;
    const size_t at = size_t(ty) * size_t(room_.width) + size_t(tx);
    if (hanging) broken = room_.fg.empty() ? nullptr : broken_like(room_.fg[at]);
    if (!broken) continue;
    room_.codes[at] = broken->code;
    if (!room_.fg.empty()) room_.fg[at] = broken->picture;
    // Which way it pointed: away from each solid block around it.
    int way = hanging ? 16 : 0;
    for (int dy = -1; dy <= 1 && !hanging; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        if (room_.code(tx + dx, ty + dy) != 3) continue;
        if (dx < 0) way |= 1;
        if (dx > 0) way |= 2;
        if (dy < 0) way |= 4;
        if (dy > 0) way |= 8;
      }
    const int cx = tx * 16 + 8, cy = ty * 16 + 8;
    for (int side = hanging ? 0 : 1; side <= 2; ++side) {
      Enemy piece;
      piece.kind = EnemyKind::SpikePiece;
      piece.x = fx_from_int(cx);
      piece.y = fx_from_int(cy);
      piece.params = way | side << 8;
      if (room_.stage == "cat") piece.art = 18;
      if (hanging) piece.art = 0xB;
      piece.hitbox_state = 0;
      piece.half_w = piece.half_h = 0;
      piece.flags = 0;
      enemies_.push_back(piece);
    }
    enemies_.push_back(make_intense_explosion(cx, cy, 0x10));
    Enemy dust;
    dust.kind = EnemyKind::SpikeDust;
    if (room_.stage == "cat") dust.art_pal = 0x9B;
    dust.x = fx_from_int(cx);
    dust.y = fx_from_int(cy);
    dust.hitbox_state = 0;
    dust.half_w = dust.half_h = 0;
    dust.flags = 0;
    enemies_.push_back(dust);
    play_sfx(sfx::EXPLODE_FAST_A);
  }
}

// What a wall or a coffin of the Catacombs held: a Blood Skeleton, or an item
// that is his for good once taken.
void Game::uncover(const Mechanisms::Find& found) {
  if (found.prize < 0) {
    const auto it = enemy_defs_.find("blood_skeleton");
    Enemy e = make_enemy(it != enemy_defs_.end() ? it->second : builtin_enemy_defs().at("blood_skeleton"), found.x, found.y);
    e.x = fx_from_int(found.x);
    e.y = fx_from_int(found.y);
    e.sub = 1;
    e.hitbox_state = 0;  // nothing to strike until it is out
    enemies_.push_back(e);
    return;
  }
  const auto sd = stage_data_.find(room_.stage);
  if (sd == stage_data_.end() || size_t(found.prize) >= sd->second.prize_drops.size() ||
      taken_.count(room_.id + ":" + std::to_string(found.object)))
    return;
  Enemy d = make_drop(sd->second.prize_drops[size_t(found.prize)], found.x, found.y, true, false);
  d.object = found.object;
  d.immune_for[2] = 0;
  enemies_.push_back(d);
}

void Game::update_kara_fight() {
  if (!kara_.active) return;
  kara_.update();
  if (kara_.doors_due) {
    for (int side = 0; side < 2; ++side) {
      Enemy d;
      d.kind = EnemyKind::KaraDoor;
      d.params = side;
      d.x = fx_from_int(side ? kara_fight::DOOR_RIGHT_X : kara_fight::DOOR_LEFT_X);
      d.y = fx_from_int(kara_fight::DOOR_Y);
      d.hitbox_state = 0;
      d.half_w = d.half_h = 0;
      d.flags = 0;
      enemies_.push_back(d);
    }
  }
  for (const Enemy& d : enemies_) {
    if (d.kind != EnemyKind::KaraDoor || d.gone || d.step != 2) continue;
    const int dx = fx_floor(d.x), dy = fx_floor(d.y);
    const int px = fx_floor(player_.x), py = fx_floor(player_.y);
    if (std::abs(py - dy) >= 32 + 24) continue;
    if (d.params == 0 && px - 8 < dx + 8) player_.x = fx_from_int(dx + 16) | (player_.x & 0xFFFF);
    if (d.params == 1 && px + 8 > dx - 8) player_.x = fx_from_int(dx - 16) | (player_.x & 0xFFFF);
  }
  if (kara_.prize_due)
    enemies_.push_back(make_boss_prize(cam_x_ + 0x80, cam_y_ + 0x80));
  if (kara_.won) {
    castle_flags_.nz1_karasuman = true;
    status_.record(time_event::KARASUMAN);
  }
}

// ---- the Hippogryph (hippogryph.h) ----

// Its theme once the fight is on; quiet from its prize on. Once the prize is
// taken the gates open, the stage's music is back and the castle remembers.
void Game::update_hip_fight() {
  if (!hip_.active) return;
  using namespace hip_fight;
  if ((hip_.flags & ON) && hip_.music < 0 && !(hip_.flags & PRIZE)) hip_.music = BOSS_MUSIC;
  if (hip_.flags & DOWN) status_.record(time_event::HIPPOGRYPH);  // (from then on the way in leads to the chapel's own gallery)
  if ((hip_.flags & PRIZE) && !hip_prize_out_ && !hip_.won) {
    hip_prize_out_ = true;
    hip_.music = 0;
    castle_flags_.set(UpperFlag::Hippogryph);
    enemies_.push_back(make_boss_prize(PRIZE_X, PRIZE_Y));
    // Maria's talk starts as it appears (hip_meeting.h), the first time only.
    const auto cs = cutscenes_.find("bo5");
    if (!castle_flags_.has(UpperFlag::MetMariaHip) && !dialogue_.active && cs != cutscenes_.end() && !cs->second.empty()) {
      hip_meeting_ = HipMeeting{};
      cutscene_flags_ = 0;
      dialogue_.glyphs = &glyphs_;
      dialogue_.start(cs->second, 0, glyphs_.font == nullptr);
    }
  }
  if (hip_prize_out_) {
    const bool lying = boss_prize_waiting();
    if (!lying) {
      hip_prize_out_ = false;
      hip_.won = true;
      hip_.flags &= ~ON;
      hip_.music = -1;
    }
  }
}

// ---- The bosses behind gates (lair_fight.h) ----

// Olrox's hall: its furniture stands whether he is there or not.
bool Game::place_olrox(const Room::Object& o, int i) {
  const bool boss = o.name == "olrox", gates = o.name == "boss_doors";
  if (!boss && !gates && o.name != "furniture") return false;
  const bool beaten = status_.recorded(LairFight::OLROX_EVENT) && !lair_.active;
  if (!beaten && !lair_.active) lair_.start(LairFight::OLROX_EVENT, LairFight::DEATH_BALLAD, 0x100, 0x1A0);
  if (beaten && (boss || gates)) return true;
  Enemy e;
  if (boss) {
    const auto it = enemy_defs_.find(o.name);
    e = make_enemy(it != enemy_defs_.end() ? it->second : builtin_enemy_defs().at(o.name), o.x, o.y);
    e.tag = ++tags_;
  } else {
    e.kind = gates ? EnemyKind::OlroxGate : EnemyKind::OlroxFurniture;
    e.params = gates ? 1 : o.params;
    e.hitbox_state = e.half_w = e.half_h = 0;
    e.flags = 0;
  }
  e.x = fx_from_int(o.x);
  e.y = fx_from_int(o.y);
  e.object = i;
  enemies_.push_back(e);
  if (gates) {  // the one object is both
    e.params = 0;
    enemies_.push_back(e);
  }
  return true;
}

// The arena's master (arena.cpp) and the talk before it, until both are
// beaten.
bool Game::place_arena(const Room::Object& o, int i) {
  if (o.name == "cutscene") return true;  // it starts with the fight
  if (o.name != "arena_fight") return false;
  if (lair_.active || status_.recorded(LairFight::ARENA_EVENT)) return true;
  lair_.start(LairFight::ARENA_EVENT, LairFight::FESTIVAL, 0x100, 0x80);
  const bool talk = !arena_talk_heard_ && start_scene_talk(0);
  const auto cs = cutscenes_.find(room_.stage);
  const bool last_word = !castle_flags_.has(UpperFlag::ArenaLastWord) && cs != cutscenes_.end() && cs->second.scripts.size() > 1;
  Enemy e;
  e.kind = EnemyKind::ArenaMaster;
  e.params = (talk ? 0 : 1) | (last_word ? 0 : 2);
  e.hitbox_state = e.half_w = e.half_h = 0;
  e.flags = 0;
  e.tag = ++tags_;
  e.x = fx_from_int(o.x);
  e.y = fx_from_int(o.y);
  e.object = i;
  enemies_.push_back(e);
  return true;
}

// The talks and the fight trade places here.
void Game::update_arena() {
  using S = ArenaScene;
  if (arena_scene_.active()) {
    const auto cs = cutscenes_.find("bo2");
    if (cs == cutscenes_.end()) return;
    const uint16_t shape = player_.state == PlayerState::Bat ? BTN_BAT : player_.state == PlayerState::Mist ? BTN_MIST
                           : player_.state == PlayerState::Wolf ? BTN_WOLF : 0;
    arena_scene_.update(fx_floor(player_.x), player_.contact.ground, shape, uint32_t(frame_), cutscene_flags_, dialogue_.skip, cs->second);
    if (arena_scene_.place_x >= 0) {
      player_.x = fx_from_int(arena_scene_.place_x);
      player_.vx = 0;
    }
    player_.held_picture = arena_scene_.picture;
  }
  if (arena_scene_.shut) lair_.flags |= LairFight::SHUT;
  if (dialogue_.active && (cutscene_flags_ & S::CALL)) lair_.flags |= LairFight::CALLED;
  if (arena_scene_.let_go) {
    arena_scene_.let_go = false;
    arena_talk_heard_ = true;
    lair_.flags |= LairFight::CALLED | LairFight::FIGHT;
  }
  if (lair_.has(LairFight::LAST_WORD) && !lair_.has(LairFight::DOWN)) {
    if (!arena_scene_.guide && !arena_scene_.said) {
      if (start_scene_talk(1)) arena_scene_.start_last_word();
      else arena_scene_.said = true;
    }
    if (arena_scene_.said) {
      castle_flags_.set(UpperFlag::ArenaLastWord);
      lair_.flags |= LairFight::DOWN;
    }
  }
  mechanisms_.arena_gates = lair_.has(LairFight::PRIZE) ? 2 : lair_.has(LairFight::SHUT) ? 1 : 0;
}

bool Game::place_lair(const Room::Object& o, int i) {
  if (room_.stage == "bo0") return place_olrox(o, i);
  if (room_.stage == "bo2") return place_arena(o, i);
  const bool dog = room_.stage == "bo7";
  const bool boss = o.name == (dog ? "cerberus" : "granfaloon"), gate = o.name == (dog ? "cerberus_gate" : "boss_door");
  if (!boss && !gate && !(dog && o.name == "cerberus_fight")) return false;
  const int event = dog ? LairFight::CERBERUS_EVENT : LairFight::GRANFALOON_EVENT;
  if (status_.recorded(event) && !lair_.active) return true;  // beaten: the room stands empty
  if (!lair_.active) {
    if (dog) lair_.start(event, LairFight::FESTIVAL, 0x100, 0x80);
    else lair_.start(event, LairFight::DEATH_BALLAD, 0x100, 0x150);
  }
  Enemy e;
  if (boss) {
    const auto it = enemy_defs_.find(o.name);
    e = make_enemy(it != enemy_defs_.end() ? it->second : builtin_enemy_defs().at(o.name), o.x, o.y);
    e.tag = ++tags_;
  } else {
    e.kind = !gate ? EnemyKind::CerberusBlaze : dog ? EnemyKind::LairGate : EnemyKind::CryptGate;
    e.params = o.params;
    e.hitbox_state = e.half_w = e.half_h = 0;
    e.flags = 0;
    // Granfaloon's room lists both gates at each end, for whichever way he
    // comes in: one of each will do.
    if (!dog && std::any_of(enemies_.begin(), enemies_.end(), [&](const Enemy& g) { return g.kind == e.kind && g.params == e.params; }))
      return true;
  }
  e.x = fx_from_int(o.x);
  e.y = fx_from_int(o.y);
  e.object = i;
  enemies_.push_back(e);
  return true;
}

void Game::update_lair() {
  if (!lair_.active) return;
  if (lair_.event == LairFight::ARENA_EVENT) update_arena();
  if (lair_.has(LairFight::AWAKE)) status_.bosses_met |= 1u << lair_.event;
  // Granfaloon's counts from the moment it starts to come apart, not with its prize.
  if (lair_.event == LairFight::GRANFALOON_EVENT && lair_.has(LairFight::DYING)) status_.record(lair_.event);
  if (lair_.has(LairFight::DOWN) && !lair_.has(LairFight::PRIZE)) {
    lair_.flags |= LairFight::PRIZE;
    status_.record(lair_.event);
    enemies_.push_back(make_boss_prize(lair_.prize_x, lair_.prize_y));
  }
  lair_.music = lair_.has(LairFight::PRIZE) ? -1 : lair_.has(LairFight::DYING) ? 0 : lair_.has(LairFight::AWAKE) ? lair_.theme : -1;
}

// ---- Richter (richter.h, richter_scene.h) ----

void Game::start_richter_fight(const Room::Object& o, int i) {
  if (ric_.active) return;
  ric_.start();
  ric_.music = 0;
  const EnemyDefs builtin = builtin_enemy_defs();
  const auto it = enemy_defs_.find("richter");
  Enemy r = make_enemy(it != enemy_defs_.end() ? it->second : builtin.at("richter"), o.x, o.y);
  r.tag = ++tags_;
  r.object = i;
  enemies_.push_back(r);
  status_.bosses_met |= 1u << RichterScene::kEvent;
  if (!start_scene_talk(0)) cutscene_flags_ = 2;  // no talk to wait for
}

// One of the stage's talks, from its start; false without the script.
bool Game::start_scene_talk(int script) {
  cutscene_flags_ = 0;
  const auto cs = cutscenes_.find(room_.stage);
  if (cs == cutscenes_.end() || int(cs->second.scripts.size()) <= script) return false;
  dialogue_ = Dialogue{};
  dialogue_.glyphs = &glyphs_;
  dialogue_.start(cs->second, script, glyphs_.font == nullptr);
  const auto tell = [&](const char* name, int value) {
    if (const auto v = cs->second.vars.find(name); v != cs->second.vars.end()) dialogue_.vars[v->second] = value;
  };
  tell("met_maria", castle_flags_.met_maria_cen);
  // Before the fight it asks after the Holy Glasses, at the end how it went.
  tell("outcome", script == 2 ? ric_.end == RichterFight::End::Freed : status_.equipment[slot::HEAD] == item::HOLY_GLASSES);
  return true;
}

// After the entities: the talks he asks for, his music, and the scenes.
void Game::update_richter() {
  using End = RichterFight::End;
  scene_safe_ = richter_scene_.guide || (ric_.active && (ric_.spare || ric_.end != End::None));
  if (ric_.active && ric_.script >= 0 && !dying_) {
    const int asked = ric_.script;  // 1 half his strength, 2 fallen, 3 the orb broken
    ric_.script = -1;
    if (!(richter_talks_ & 1 << asked)) {
      richter_talks_ |= 1 << asked;
      if (!start_scene_talk(asked == 1 ? 1 : 2)) {
        cutscene_flags_ = 0x1FF;
        if (asked > 1) richter_scene_.spawn(asked == 2 ? RichterScene::kFallen : RichterScene::kFreed, 0, 0);
      }
    }
  }
  if (ric_.active) ric_.music = dialogue_.active || ric_.end != End::None ? 0 : ric::BOSS_MUSIC;
  if (!richter_scene_.active() && !richter_scene_.white) return;
  RichterScene::View v;
  v.x = fx_floor(player_.x);
  v.grounded = player_.contact.ground;
  v.faces_left = player_.facing_left;
  v.frame = uint32_t(frame_);
  v.cam_x = cam_x_;
  v.armored = status_.equipment[slot::BODY] == item::AXE_LORD_ARMOR;
  for (const Enemy& e : enemies_)
    if (e.kind == EnemyKind::Richter) v.richter_x = fx_floor(e.x);
  switch (player_.state) {
    case PlayerState::Bat: v.form_button = BTN_BAT; break;
    case PlayerState::Mist: v.form_button = BTN_MIST; break;
    case PlayerState::Wolf: v.form_button = BTN_WOLF; break;
    default: break;
  }
  const auto cs = cutscenes_.find(room_.stage);
  richter_scene_.update(v, cutscene_flags_, cs != cutscenes_.end() ? &cs->second : nullptr);
  for (int id : richter_scene_.sounds) play_sfx(id);
  if (richter_scene_.place_x >= 0) {
    player_.x = fx_from_int(richter_scene_.place_x);
    player_.vx = 0;
  }
}

// The picture is white: Richter fell, and it is over; or he is free, and
// they stand in the throne room.
void Game::finish_richter_scene() {
  if (!richter_scene_.ended) return;
  richter_scene_.ended = false;
  if (ric_.end == RichterFight::End::Freed) {
    status_.record(RichterScene::kEvent);
    castle_flags_.set(UpperFlag::SavedRichter);
    if (!films_[1].empty()) start_ending(Ending::Kind::Freed);
    else enter_throne_room(false);
  } else {
    start_ending(castle_flags_.met_maria_cen ? Ending::Kind::Bad : Ending::Kind::Worst);
  }
}

// The white over the last room lifts there; after the film, black does.
void Game::enter_throne_room(bool from_black) {
  const int throne = room_named("top_02");
  if (throne < 0) { richter_scene_ = RichterScene{}; return; }
  player_.vx = player_.vy = 0;
  if (!from_black) {
    enter_teleport(throne, RichterScene::kThroneX, RichterScene::kThroneY);
    richter_scene_.white = 255;
    return;
  }
  richter_scene_.white = 0;
  transition_ = Transition{};
  transition_.phase = Transition::FADE_OUT;
  transition_.fade = 0xFF;
  transition_.target = throne;
  transition_.teleport = true;
  transition_.tx = RichterScene::kThroneX;
  transition_.ty = RichterScene::kThroneY;
}

void Game::start_ending(Ending::Kind kind) {
  front_.reset();
  dialogue_ = Dialogue{};
  const auto cs = cutscenes_.find("sel");
  ending_ = std::make_unique<Ending>();
  ending_->start(kind, cs != cutscenes_.end() ? &cs->second : nullptr, &credits_, &glyphs_);
  Movie film;
  std::string error;
  if (const std::string& path = films_[kind == Ending::Kind::Freed ? 1 : 0]; !path.empty() && film.load(path, error))
    ending_->show(std::move(film));
}

void Game::step_ending(uint16_t held) {
  constexpr uint16_t ENDS_FILM = BTN_START | BTN_JUMP | BTN_ATTACK2;
  ending_->step((held & ~raw_prev_ & ENDS_FILM) != 0);
  for (int id : ending_->sounds) play_sfx(id);
  ++frame_;
  prev_held_ = raw_prev_ = held;
  if (!ending_->over()) return;
  const Ending::Kind kind = ending_->kind;
  ending_.reset();
  if (!Ending::finishes(kind)) { enter_throne_room(true); return; }
  finish_game();
  show_logo();
}

// It is over: the file is marked as finished, and the title screen comes.
void Game::finish_game() {
  if (std::string error; save_slot_ >= 0) saves_.mark_cleared(save_slot_, error);
  if (settings_read_) open_front_end(saves_.dir(), uint32_t(frame_) | 1u);
  else dying_ = 1;  // no title screen to go to (a test run): the room starts over
}

// The way up to the inverted castle: looking up at its spot on the castle's
// map, Alucard is taken off in a pillar of light (the original's
// GetTeleportToOtherCastle and its EntityTeleport, dra/692E8.c and 7E4BC.c,
// as our own; library_card.h draws it). That castle isn't built, so the game
// ends once the picture is white. The original asks for nothing but the spot;
// ours opens only once Richter is free, or it could be ended without him.
void Game::check_way_up() {
  constexpr int SPOT_X = 8000, SPOT_Y = 2127, NEAR = 4;
  if (card_.active() || dying_ || room_.stage != "top" || !castle_flags_.has(UpperFlag::SavedRichter)) return;
  const int off_x = room_.map_x * 256 + fx_floor(player_.x) - SPOT_X, off_y = room_.map_y * 256 + fx_floor(player_.y) - SPOT_Y;
  const bool standing = player_.state == PlayerState::Stand && player_.contact.ground;
  const bool there = standing && player_.sub == sub::STAND_PRESS_UP && std::abs(off_x) < NEAR && std::abs(off_y) < NEAR;
  if (!there && !(standing && richter_scene_.stranded)) return;
  if (there) player_.x -= fx_from_int(off_x);
  richter_scene_.leave();
  card_.start();
  card_.up = true;
  player_.start_carried();
}

// The throne: past the edge of the picture Alucard walks on by himself, into
// the room where Richter sits, until Richter has been set free.
void Game::check_throne_trigger() {
  constexpr int THRONE_EDGE = 1024, NEAR = 8, FLOOR_TOP = 768;
  if (dying_ || room_.stage != "top" || transition_.phase != Transition::NONE || castle_flags_.has(UpperFlag::SavedRichter)) return;
  const auto trigger = std::find_if(room_.objects.begin(), room_.objects.end(),
                                    [](const Room::Object& o) { return o.name == "richter_fight_trigger"; });
  if (trigger == room_.objects.end()) return;
  const int x = fx_floor(player_.x), y = fx_floor(player_.y);
  if (x >= THRONE_EDGE + NEAR || x < THRONE_EDGE - 64 || y < FLOOR_TOP) return;
  const StageTeleport* tp = teleport_at(room_.map_x * 256 + THRONE_EDGE - 1, room_.map_y * 256 + y, true);
  const int to = tp ? room_named(tp->room) : -1;
  if (to < 0) return;
  transition_ = Transition{};
  transition_.phase = Transition::FADE_OUT;
  transition_.target = to;
  transition_.teleport = true;
  transition_.tx = tp->x;
  transition_.ty = tp->y;
}

// ---- the Succubus's nightmare (succubus.h) ----

int Game::room_named(const std::string& id) const {
  for (size_t i = 0; i < world_.size(); ++i)
    if (world_[i].id == id) return int(i);
  return -1;
}

// On through a picture that is black already: set down in another room, and
// the light comes back there.
// The warp rooms (warp_room.h): pressing up on the dais, and on to the next
// open room, at the same place in it.
void Game::update_warp_room(uint16_t pressed) {
  if (!warp_.active) return;
  const bool ready = (player_.state == PlayerState::Stand || player_.state == PlayerState::Walk) &&
                     player_.sub != sub::BACKDASH && !player_.swing.active && !dying_;
  const WarpRoom::Events now = warp_.update(player_.hurtbox(), ready && (pressed & BTN_UP), cam_y_);
  if (now.bang) play_sfx(sfx::TELEPORT_BANG_B);
  for (const auto& at : now.rattles) play_sfx_at(sfx::WALL_DEBRIS_B, at[0] - cam_x_, at[1] - cam_y_);
  if (!now.go) return;
  int map_x = room_.map_x, map_y = room_.map_y, to = room_index_;
  if (WarpRoom::square(warp_.next(castle_flags_.warps), map_x, map_y))
    for (size_t k = 0; k < world_.size(); ++k)
      if (world_[k].stage == room_.stage && world_[k].map_x == map_x && world_[k].map_y == map_y) to = int(k);
  transition_ = Transition{};
  transition_.phase = Transition::FADE_OUT;
  transition_.fade = 0xFF;  // the picture is white already, and stays so until he is there
  transition_.white = true;
  transition_.target = to;
  transition_.teleport = true;
  transition_.tx = fx_floor(player_.x);
  transition_.ty = fx_floor(player_.y);
}

void Game::leave_through_black(const char* room, int x, int y) {
  const int to = room_named(room);
  if (to < 0) return;
  transition_ = Transition{};
  transition_.phase = Transition::FADE_OUT;
  transition_.fade = 0xFF;
  transition_.target = to;
  transition_.teleport = true;
  transition_.tx = x;
  transition_.ty = y;
}

// The caverns' far save room: its coffin leads into the nightmare until she
// is beaten; he wakes in it, and after that it is gone.
void Game::start_bedroom_coffin() {
  if (waking_) coffin_.start_loaded();
  else if (status_.recorded(dream::DEFEAT_EVENT)) coffin_.start_spent();
  else if (room_named("dre_00") >= 0) {
    coffin_.start_nightmare();
    for (int colours : SaveCoffin::kNightmareColours) palette_fx_.start(colours);
  }
  waking_ = false;
}

void Game::enter_dream_stage() {
  dream_ = DreamFight{};
  dream_scene_ = DreamScene{};
  dream_.active = in_dream();
  dream_.talked = castle_flags_.succubus_talk;
}

void Game::place_succubus(const Room::Object& o) {
  if (dream_.over || std::any_of(enemies_.begin(), enemies_.end(),
                                 [](const Enemy& e) { return e.kind == EnemyKind::Succubus; }))
    return;
  const EnemyDefs builtin = builtin_enemy_defs();
  const auto it = enemy_defs_.find("succubus");
  Enemy s = make_enemy(it != enemy_defs_.end() ? it->second : builtin.at("succubus"), o.x, o.y);
  s.tag = ++tags_;
  enemies_.push_back(s);
}

// Script 0: his mother; 1: the Succubus beaten. Without the scripts the
// fight simply starts, and its end lets him go.
void Game::start_dream_talk(int script) {
  cutscene_flags_ = 0;
  dream_.skipping = false;
  const auto cs = cutscenes_.find(dream::STAGE);
  if (cs == cutscenes_.end() || int(cs->second.scripts.size()) <= script) {
    if (script == 0) {
      dream_.talked = true;
    } else {
      dream_scene_.leave_quietly();
    }
    return;
  }
  dialogue_ = Dialogue{};
  dialogue_.glyphs = &glyphs_;
  dialogue_.start(cs->second, script, glyphs_.font == nullptr);
  if (script == 1 && dream_.talked) dialogue_.skip = true;
}

// Each frame after her update: what she asks of the game, then the talks'
// staging.
void Game::update_dream() {
  if (dream_.met_due) {
    dream_.met_due = false;
    status_.bosses_met |= 1u << dream::DEFEAT_EVENT;
    dialogue_.stream_stopped = false;
  }
  if (dream_.won_due) {
    dream_.won_due = false;
    status_.record(dream::DEFEAT_EVENT);
    start_dream_talk(1);
  }
  if (dialogue_.active) {
    dream_.skipping = dialogue_.skip;
    // The last talk's lines go by the way she lies.
    if (const auto cs = cutscenes_.find(dream::STAGE); cs != cutscenes_.end())
      if (const auto v = cs->second.vars.find("succubus_facing"); v != cs->second.vars.end())
        dialogue_.vars[v->second] = dream_.fell_facing_right;
  } else if (dream_.over && dialogue_.stream_stopped) {
    dream_.music = 0;  // quiet from here on
  }
  DreamScene::Alucard a;
  a.x = fx_floor(player_.x);
  a.grounded = player_.contact.ground;
  a.frame = uint32_t(frame_);
  switch (player_.state) {
    case PlayerState::Bat: a.form_button = BTN_BAT; break;
    case PlayerState::Mist: a.form_button = BTN_MIST; break;
    case PlayerState::Wolf: a.form_button = BTN_WOLF; break;
    default: break;
  }
  dream_scene_.update(a, dream_, cutscene_flags_, dream_.skipping);
  for (int id : dream_scene_.sounds) play_sfx(id);
  if (dream_scene_.place_x >= 0) player_.x = fx_from_int(dream_scene_.place_x);
  player_.held_picture = dream_scene_.reel_picture;
  if (dream_scene_.leave && transition_.phase == Transition::NONE) {
    castle_flags_.succubus_talk = true;
    waking_ = true;
    leave_through_black(dream::BEDROOM, dream::WAKE_X, dream::WAKE_Y);
  }
}

// Her hold on him: caught, bitten, let go.
void Game::step_dream_hold() {
  using Hold = DreamFight::Hold;
  const Hold now = dream_.hold;
  if (!dream_.active || now == Hold::None) return;
  dream_.hold = Hold::None;
  if (now == Hold::Caught) {
    player_.start_grabbed();
    play_sfx(sfx::VO_ALU_PAIN_E);
  } else if (player_.state != PlayerState::Grabbed) {
    return;
  } else if (now == Hold::Bitten) {
    const PlayerDamage d = handle_player_damage(status_, dream_.bite_damage, 0, false);
    if (d.counted) hud_.hold();
    if (d.heart) heart_rises();
    if (d.immune) return;
    number_by_him(d.taken);
    if (d.dead) strike_down(Player::DeathBy::Blow, !player_.facing_left);
    else play_sfx(VO_PAIN_A);
  } else {
    player_.end_grabbed();
    play_sfx(VO_PAIN_YELL);
  }
}

// The curse and the poison wear off; the moment one does, and the other
// isn't on him (nor stone), he can't be touched.
void Game::step_curse() {
  const bool stone = player_.state == PlayerState::Stone;
  if (status_.curse > 0 && --status_.curse == 0 && !stone && !status_.poison) untouchable(12);
  if (status_.poison > 0 && --status_.poison == 0 && !stone && !status_.curse) untouchable(12);
  player_.cursed = status_.curse > 0;
}

// Scylla's rooms (scylla.h): the gates, the Wyrm (until it is beaten), and
// Scylla with her tentacles. True if the object was one of theirs.
bool Game::place_scylla(const Room::Object& o, int index) {
  static const EnemyDefs builtin = builtin_enemy_defs();
  if (o.name == "scylla_flood" || o.name == "scylla_music" || o.name == "scylla_wyrm_music") return true;  // ScyllaFight::enter
  if (o.name == "scylla_wyrm") {
    if (castle_flags_.scylla_wyrm) return true;
    EnemyContext c;
    c.defs = enemy_defs_.count("scylla_wyrm") ? &enemy_defs_ : &builtin;
    const auto sd = stage_data_.find(room_.stage);
    if (sd != stage_data_.end() && !sd->second.einit.empty()) c.einit = &sd->second.einit;
    std::vector<Enemy> w = make_wyrm(c, o.x, o.y, 0x88, ++tags_, 0);
    w.front().object = index;
    for (Enemy& p : w) enemies_.push_back(std::move(p));
    return true;
  }
  if (o.name == "scylla") {
    if (castle_flags_.scylla) return true;
    const auto it = enemy_defs_.find("scylla");
    Enemy e = make_enemy(it != enemy_defs_.end() ? it->second : builtin.at("scylla"), o.x, o.y);
    e.object = index;
    e.tag = ++tags_;
    enemies_.push_back(e);
    return true;
  }
  const bool gate = o.name == "scylla_gate";
  if (!gate && o.name != "scylla_tentacle") return false;
  if (!gate && castle_flags_.scylla) return true;
  Enemy e;
  e.kind = gate ? EnemyKind::ScyllaGate : EnemyKind::ScyllaTentacle;
  e.x = fx_from_int(o.x);
  e.y = fx_from_int(o.y);
  e.params = o.params;
  e.object = index;
  e.hitbox_state = 0;
  e.half_w = e.half_h = 0;
  enemies_.push_back(e);
  return true;
}

// After the entities: the water, the moving gates pushing Alucard out from
// under them, the prize, and what the castle remembers.
void Game::update_scylla() {
  if (!scylla_stage()) return;
  scylla_.update(fx_floor(player_.x));
  splash_water(scylla_.splashes);
  for (const Enemy& g : enemies_) {
    if (g.kind != EnemyKind::ScyllaGate || g.gone || g.vy == 0) continue;
    const int gx = fx_floor(g.x) + (g.flip ? scylla::GATE_OFF : -scylla::GATE_OFF);
    const int dx = fx_floor(player_.x) - gx, dy = fx_floor(player_.y) - fx_floor(g.y);
    const int clear = scylla::GATE_HALF_W + sensors::WALL_X + 1;
    if (std::abs(dy) >= scylla::GATE_HALF_H + sensors::FEET || std::abs(dx) >= clear) continue;
    player_.x = fx_from_int(gx + (dx > 0 ? clear : -clear)) | (player_.x & 0xFFFF);
  }
  if (scylla_.met) status_.bosses_met |= 1u << scylla::BEATEN_EVENT;
  if (scylla_.boss_beaten && !castle_flags_.scylla) {
    castle_flags_.scylla = true;
    status_.record(scylla::BEATEN_EVENT);
  }
  if (scylla_.wyrm_beaten) castle_flags_.scylla_wyrm = true;
  if (scylla_.prize_due) {
    scylla_.prize_due = false;
    enemies_.push_back(make_boss_prize(scylla::PRIZE_X, scylla::PRIZE_Y));
  }
}

namespace {

// Additive blend, like the original's translucent primitives.
void add_pixel(Framebuffer& fb, int x, int y, int r, int g, int b) {
  const uint32_t c = fb.get(x, y);
  auto clamp = [](int v) { return uint8_t(v > 255 ? 255 : v); };
  fb.put(x, y, rgb(clamp(red(c) + r), clamp(green(c) + g), clamp(blue(c) + b)));
}

// Integer sine over a 4096-step circle, returning -4096..4096 (parabola
// approximation; plenty for a display-only shimmer, and needs no libm).
int isin(int a) {
  a &= 0xFFF;
  const int half = a & 0x7FF;               // 0..2047 maps to 0..pi
  const int v = (half * (2048 - half)) >> 8; // peaks at 4096 at half = 1024
  return a < 0x800 ? v : -v;
}

const GameTable<int> kBob("game.bob", 17);
const GameTable<int> kGlow("game.glow", 17);
// Sonar fan: 16 segments of 8 px from 16 px ahead of the bat. Segment edges
// get taller along the wave (3 px more per edge); brightness peaks in the
// middle and tapers at both ends; each edge bobs a couple of pixels on its own
// phase so the wave shimmers. Display only.
void draw_sonar(Framebuffer& fb, const Effect& e, int cx, int cy) {
  const int dir = e.facing_left ? -1 : 1;
  const int base_x = cx + dir * 16, base_y = cy - 6;
  auto edge_y = [&](int i) {
    const int phase = (i << 10) + 0x100 * e.age;
    return base_y + double(isin(phase) >> 4) * kBob[i] / 512.0;  // a couple of px of bob
  };
  for (int i = 0; i < 16; ++i) {
    for (int k = 0; k < 8; ++k) {
      const double t = k / 8.0;
      const double mid = edge_y(i) * (1 - t) + edge_y(i + 1) * t;
      const double half = (3 * i + 1) * (1 - t) + (3 * (i + 1) + 1) * t;
      const double glow = (kGlow[i] * (1 - t) + kGlow[i + 1] * t) * e.strength / 256.0 / 256.0;
      const int x = base_x + dir * (i * 8 + k);
      for (int y = int(mid - half); y <= int(mid + half); ++y) {
        const double d = y - mid;
        const double edge = 1.0 - (d < 0 ? -d : d) / (half + 1);  // brighter in the middle
        const double a = glow * edge;
        add_pixel(fb, x, y, int(90 * a), int(150 * a), int(255 * a));
      }
    }
  }
}

}  // namespace

// The transformation effect between forms is TransformFx (transform_fx.h),
// drawn through draw_player in render.cpp. The same original entity
// (EntityPlayerBlinkWhite) also makes the level-up blink (mode 0x4A & 0x3F)
// and others, not modelled yet.

// A number for what he has just lost or been given; it flies to the display.
void Game::number_by_him(int amount, bool cure) {
  hit_numbers_.take(amount, cure, {fx_floor(player_.x) - view_x(), fx_floor(player_.y) - cam_y_});
}

HitNumbers::Spot Game::display_corner() const { return {margins_.left + HUD_EDGE, margins_.top + HUD_EDGE}; }

bool Game::numbers_show() const { return !dying_ || dying_ >= DEATH_FADE; }

void Game::draw_his_numbers(Framebuffer& fb) const {
  if (numbers_show())
    draw_taken_numbers(fb, hit_numbers_, sprites_.get(), display_corner(), {view_x(), cam_y_}, {shake_.dx(), shake_.dy() + cam_dy_});
}

// The words by him, the death fade, the health display and the numbers.
void Game::draw_health(Framebuffer& fb, int bar, std::vector<uint8_t>& over) const {
  draw_status_words(fb, words_, sprites_.get(), scenery_offset());
  if (dying_ && dying_ < DEATH_FADE) {  // he is gone: fade towards black
    const int k = 255 * (DEATH_FADE - dying_) / DEATH_FADE;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) {
        const uint32_t c = fb.get(x, y);
        auto f = [k](int v) { return uint8_t(v * (255 - k) / 255); };
        fb.put(x, y, rgb(f(red(c)), f(green(c)), f(blue(c))));
      }
  }
  if (cam_dy_) {  // a mechanism nudges the camera (Marble Gallery's switch)
    const Framebuffer copy = fb;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) fb.put(x, y, copy.get(x, std::clamp(y + cam_dy_, 0, fb.height() - 1)));
  }
  if (shake_.dx() || shake_.dy()) {
    const int dx = shake_.dx(), dy = shake_.dy();
    const Framebuffer copy = fb;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x)
        fb.put(x, y, copy.get(std::clamp(x + dx, 0, fb.width() - 1), std::clamp(y + dy, 0, fb.height() - 1)));
  }
  draw_spyglass_view(fb);
  draw_dop_overlay(fb);
  draw_stage_name(fb);
  // The display, on black where a bar will be.
  fb.fill_rect(0, 0, fb.width(), bar, rgb(0, 0, 0));
  // Under it, the numbers of what he lost or was given, on their way there;
  // over it, those of his own blows, which stay in the room.
  const bool numbers = numbers_show();
  const HitNumbers::Spot shaken{shake_.dx(), shake_.dy() + cam_dy_};
  draw_his_numbers(fb);
  const bool pictures = hud_layout_.loaded && sprites_ && sprites_->find("hud");
  if (pictures) {
    draw_hud(fb, *sprites_, hud_layout_, hud_, status_, status_.subweapon, reserve(), margins_);
  } else {
    // Without the pictures: an HP bar and number, an MP bar, hearts.
    const int x0 = margins_.left + HUD_EDGE, y0 = margins_.top + HUD_EDGE;
    auto gauge = [&](int y, int value, int max, uint32_t colour) {
      fb.fill_rect(x0, y, 62, 5, rgb(20, 20, 28));
      if (max > 0) fb.fill_rect(x0 + 1, y + 1, 60 * value / max, 3, colour);
    };
    const int hp = hud_.display_hp < 0 ? status_.hp : hud_.display_hp;
    gauge(y0, std::min(hp, status_.hp_max), status_.hp_max, rgb(200, 40, 50));
    gauge(y0 + 7, status_.mp, status_.mp_max, rgb(60, 110, 220));
    draw_text_shadowed(fb, x0 + 66, y0, "HP " + std::to_string(hp), rgb(235, 225, 225));
    draw_text_shadowed(fb, x0 + 66, y0 + 7, "HEARTS " + std::to_string(status_.hearts), rgb(235, 200, 120));
    if (reserve()) draw_text_shadowed(fb, x0 + 66, y0 + 14, "SUB " + std::to_string(status_.subweapon) + " / " + std::to_string(reserve()), rgb(200, 220, 235));
    const std::string gold = "$" + std::to_string(status_.gold);
    draw_text_shadowed(fb, fb.width() - 6 - text_width(gold), PLAY_BOTTOM - 9, gold, rgb(235, 215, 140));
  }
  over.assign(size_t(bar) * size_t(fb.width()), 0);
  for (size_t k = 0; k < over.size(); ++k) over[k] = fb.data()[k] != rgb(0, 0, 0);
  if (numbers) draw_dealt_numbers(fb, hit_numbers_, sprites_.get(), {view_x() + shaken.x, cam_y_ + shaken.y});
  if (pictures)
    for (const Announcement& a : announcements_) draw_announcement(fb, *sprites_, hud_layout_, a, view_x(), cam_y_);
}

void Game::render(Framebuffer& fb) const {
  const FirstLookShown shown(*this);
  const LentForOnePicture lent;
  if (front_) {
    // The front end's screens are wider than the game's (512 and 384 px for
    // the game's 256): drawn at that scale across the view's width.
    const int w = view_w_ * front_->canvas_width() / 256;
    if (fb.width() != w || fb.height() != SCREEN_H) fb.resize(w, SCREEN_H);
    front_->set_cover_title(front_settings_.shape == FrontSettings::Fit);
    front_->draw(fb, &menu_gfx_, sprites_.get());
    return;
  }
  if (over_ && !over_->shows_game()) {
    if (fb.width() != view_w_ || fb.height() != SCREEN_H) fb.resize(view_w_, SCREEN_H);
    over_->draw(fb, &menu_gfx_, front_settings_.shape == FrontSettings::Fit);
    return;
  }
  if (ending_) {
    const int w = view_w_ * ending_->canvas_width() / ORIGINAL_SCREEN_W;
    if (fb.width() != w || fb.height() != SCREEN_H) fb.resize(w, SCREEN_H);
    if (sprites_) sprites_->select_stage("sel");
    set_enemy_sprites(sprites_.get(), "sel", &items_);  // (his colours are looked up there)
    draw_ending(fb, *ending_, sprites_.get(), player_anims_.get());
    return;
  }
  if (menu_.showing()) {
    // The menu is the original's 384 x 240, never squeezed: in a picture of
    // the view's shape at least that big (taller than 240 when the view is
    // narrower), centred, its background window spread over all of it.
    const int w = std::max(view_w_, MENU_SCREEN_W);
    const int h = std::max(SCREEN_H, (w * SCREEN_H + view_w_ / 2) / view_w_);
    if (fb.width() != w || fb.height() != h) fb.resize(w, h);
    Framebuffer menu(MENU_SCREEN_W, SCREEN_H);
    menu_.draw(menu, sprites_.get(), status_, items_, relics_, frame_, true);
    menu_.draw_backdrop(fb);
    const int ox = (w - MENU_SCREEN_W) / 2, oy = (h - SCREEN_H) / 2;
    for (int y = 0; y < SCREEN_H; ++y)
      for (int x = 0; x < MENU_SCREEN_W; ++x)
        if (const uint32_t c = menu.get(x, y); c >> 24) fb.put(ox + x, oy + y, c);
    return;
  }
  if (fb.width() != view_w_ || fb.height() != SCREEN_H) fb.resize(view_w_, SCREEN_H);
  // The world is drawn from the picture's own left edge; scenery the original
  // places on its screen is shifted by where that screen sits in the picture.
  const int vx = view_x();
  set_screen_offset(scenery_offset());
  if (sprites_) {
    sprites_->select_stage(sprite_look(room_.stage));  // this stage's colours
    palette_fx_.apply(sprites_->palettes);              // with the effects' over them
    stage_colours_.apply(sprites_->palettes);           // and those that move by themselves
    crypt_.colour(sprites_->palettes);
    if (mechanisms_.reddened)  // the fountain in Olrox's Quarters: its water turns to blood
      for (int id : {0x44, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D}) {
        const auto water = sprites_->palettes.palettes.find(id);
        if (water == sprites_->palettes.palettes.end()) continue;
        for (size_t k = 1; k < 16; ++k) {
          uint16_t& c = water->second[k];
          c = uint16_t((c & ~31) | std::min(31, (c & 31) + mechanisms_.reddened));
        }
      }
  }
  // A stage drawn with another's sets (stage_look_) has no bank copies of its own.
  set_enemy_sprites(sprites_.get(), sprite_look(room_.stage), &items_,
                    sprite_look(room_.stage) == room_.stage ? room_.gfx_bank : -1, room_.stage);
  WeaponPicture weapon;
  set_weapon_picture(weapon_picture(weapon) ? &weapon : nullptr);
  WeaponPicture shield;
  set_shield_picture(shield_picture(shield) ? &shield : nullptr, shield_.flying());
  set_group_shades(mechanisms_.keep_tile_looks(room_, castle_flags_));
  set_hall_shade(crypt_.here() ? crypt_.tile_state() : hall_shade_);
  // While the cloud stands in for him (mist, and turning back until it has
  // gone), the player isn't drawn, as in the original (PAL_PLAYER_HIDDEN).
  const bool dashing = player_.state == PlayerState::SwordWarp;
  const bool armor_drawn = player_.armored() && sprites_ && sprites_->find("weapon45");
  set_player_hidden((mist_.active() && mist_.step != MistCloud::DONE) || player_.vanished || dashing || card_.hides_him() || armor_drawn);
  set_player_shadow(dashing ? &player_.shadow : nullptr);
  set_transform_fx(&transform_fx_);
  set_hero_lights(&hero_lights_);
  set_after_images(&after_images_);
  set_hero_effects(&hero_effects_);
  set_break_pieces(&pieces_);
  set_water_effects(&water_fx_);
  set_cavern_scenery(&cavern_, fx_floor(player_.x), room_.pixel_width(), scylla_stage() ? &scylla_ : nullptr);
  set_warp_room(&warp_);
  set_catacombs(&crypt_, &room_, &mechanisms_, &player_, &enemies_);
  set_room_foregrounds(&room_fgs_, &shared_sets_);
  set_background_effects(sky_swirl_ ? sky_angle_ : -1, death_.active ? death_.fade : 0);
  set_mechanisms(&mechanisms_, stage_sprites(), room_.tiles, cam_y_);
  set_stage_colours(&stage_colours_, room_.tiles);
  set_marble_sky(&marble_sky_);
  set_chapel_sky(&chapel_sky_);
  set_stair_shade(&room_, view_offset());
  set_twin_fight(&twin_);
  set_dop_fight(&dop_, vx, cam_y_);
  set_red_doors(&red_doors_);
  set_clock_meeting(clock_meeting_.here ? &clock_meeting_ : nullptr, cam_x_ - vx);
  set_hip_meeting(hip_meeting_.visible() ? &hip_meeting_ : nullptr);
  set_chapel_meeting(chapel_meeting_.here() ? &chapel_meeting_ : nullptr);
  set_arena_scene(arena_scene_.here ? &arena_scene_ : nullptr);
  set_richter_fight(ric_.active ? &ric_ : nullptr, &richter_scene_, uint32_t(frame_));
  if (room_.save_room) {
    static const SaveCoffinData kBuiltin = builtin_save_coffin();
    const SaveCoffinData& cd = coffin_data_ ? *coffin_data_ : kBuiltin;
    coffin_.picture(cd, coffin_pic_);
    set_save_coffin(&coffin_pic_, &cd);
  } else {
    set_save_coffin(nullptr, nullptr);
  }
  // What flies about him: the familiar's pictures, then what his hands let go.
  FxList about = familiar_ ? familiar_->look : FxList{};
  // (Not only while something of theirs is out: the gloves' light is drawn by the punch itself.)
  if (!hands_.fx.prims.empty()) about.prims.insert(about.prims.end(), hands_.fx.prims.begin(), hands_.fx.prims.end());
  if (armor_drawn && !card_.hides_him()) draw_armor(about);
  if (!card_.hides_him()) draw_shield_fx(about);
  about.prims.insert(about.prims.end(), card_.fx.prims.begin(), card_.fx.prims.end());
  set_hand_fx(about.prims.empty() ? nullptr : &about, scenery_offset());
  // The glow is put in his sword's colours for this picture only.
  constexpr size_t kGlowing = 11;
  uint16_t glow = 0, unlit = 0;
  const int glowing = sprites_ ? blade_glow(glow) : -1;
  const auto lit = glowing >= 0 ? sprites_->palettes.palettes.find(glowing) : decltype(sprites_->palettes.palettes.end()){};
  const bool lights = glowing >= 0 && lit != sprites_->palettes.palettes.end();
  if (lights) { unlit = lit->second[kGlowing]; lit->second[kGlowing] = glow; }
  render_world(fb, room_, player_, vx, cam_y_, show_collision_, &enemies_, lightning_.lit, &props_,
               candle_sprites_.get(), &object_slot_, &bg_blocks_.blocks(), stage_sprites(), &bridge_,
               run_.hide_player || mechanisms_.hide_player, &castle_door_, &wildlife_.critters(), &sky_flashes_.flashes());
  if (lights) lit->second[kGlowing] = unlit;
  draw_bursts(fb, hit_numbers_, sprites_.get(), {vx, cam_y_});
  draw_room_foregrounds(fb, vx, cam_y_, true);  // the pieces in front of the player
  set_room_foregrounds(nullptr, nullptr);
  if (death_.active || death_.death_here)
    draw_death_encounter(fb, death_, sprites_.get(), &items_, room_.stage == "np3" ? "no3" : room_.stage, vx, cam_y_);
  if (maria_.here) draw_maria_scene(fb, maria_, sprites_.get(), room_.stage, cam_x_ - vx);
  if (librarian_.here) draw_librarian(fb, librarian_, sprites_.get(), room_.stage, vx, cam_y_);
  // The water's translucent surface (transp_water, priority 0xB0): its
  // picture tiled leftwards from 0x130 - scroll % 0x26 (or over the left
  // 0x60 px with a parameter), 62 px tall from the object's height.
  if (sprites_) {
    char name[40];
    std::snprintf(name, sizeof name, "%s_water", room_.stage.c_str());
    if (const SpriteSet* water = sprites_->find(name)) {
      static constexpr int kWaterFrames[] = {1, 2, 3, 2};
      const int frame = kWaterFrames[(frame_ / 10) % 4];
      for (size_t i = 0; i < room_.objects.size(); ++i) {
        const Room::Object& o = room_.objects[i];
        if (o.name != "transp_water" || !object_alive(int(i))) continue;
        SpriteDraw d;
        d.blend = blend_mode::HALF;
        // Screen-space, as the original's: from its screen's x 0x130 (or
        // 0x60), shifted into the picture and carried on to its right edge.
        const int off = scenery_offset();
        int x = (o.params ? 0x60 : 0x130 - scenery_x() % 0x26) + off;
        if (!o.params)
          while (x < fb.width() + 0x26) x += 0x26;
        while (x > 0) {
          x -= 0x26;
          draw_sprite(fb, sprites_->palettes, *water, frame, x, o.y - cam_y_, d);
        }
      }
    }
  }
  set_weapon_picture(nullptr);
  set_shield_picture(nullptr, false);
  for (const Sparkle& k : sparkles_) {
    if (k.delay || !k.life) continue;
    const int size = k.life < 3 ? 1 : 2;
    for (int y = 0; y < size; ++y)
      for (int x = 0; x < size; ++x) {
        const int px = k.x - vx + x, py = k.y - cam_y_ + y;
        const uint32_t c = fb.get(px, py);
        auto add = [](int a, int b) { return uint8_t(std::min(255, a + b)); };
        if (k.green) fb.put(px, py, rgb(red(c), add(green(c), 0x7F), add(blue(c), 0x20)));
        else fb.put(px, py, rgb(add(red(c), 0x20), add(green(c), 0x20), add(blue(c), 0xFF)));
      }
  }
  if (sprites_ && sprites_->find("hud")) {
    draw_mist_cloud(fb, *sprites_, mist_, player_, vx, cam_y_);
  } else if (mist_.step != MistCloud::OFF && mist_.step != MistCloud::DONE) {  // stand-in: a cloud-sized box
    const int px = fx_floor(player_.x) - vx, py = fx_floor(player_.y) - cam_y_;
    draw_standin(fb, px - 16, py - 12, 32, 24, Standin::Effect, "MIST");
  }
  // A room narrower than the picture: black beyond its ends.
  if (const int w = room_.pixel_width(); w < fb.width()) {
    fb.fill_rect(0, 0, -vx, fb.height(), rgb(0, 0, 0));
    fb.fill_rect(w - vx, 0, fb.width() - (w - vx), fb.height(), rgb(0, 0, 0));
  }
  set_hand_fx(nullptr, 0);
  if (sprites_) draw_subweapons(fb, subs_, *sprites_, vx, cam_y_);
  if (!about.prims.empty()) draw_fx(fb, about, sprites_.get(), 2, 2, vx, cam_y_, scenery_offset());
  if (flash_ & 1) {  // a spell lighting the whole screen, every other frame
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) {
        const uint32_t c = fb.get(x, y);
        fb.put(x, y, rgb(uint8_t(std::min(255, red(c) + flash_colour_.r)), uint8_t(std::min(255, green(c) + flash_colour_.g)),
                         uint8_t(std::min(255, blue(c) + flash_colour_.b))));
      }
  }
  // Tossed food: the food file's frame for it, blinking its last 24 frames.
  if (sprites_ && weapons_) {
    const SpriteSet* foods = sprites_->find("weapon21");
    const WeaponData::Weapon* fw = weapons_->weapon(hand_item::FOOD_WEAPON);
    const auto wd = weapon_draw_.find(hand_item::FOOD_FILE);
    for (const ThrownFood& f : hand_items_.food) {
      if (!foods || (f.landed && f.timer < 24 && (f.timer & 2))) continue;
      const WeaponData::Equip* e = weapons_->equip(f.item);
      SpriteDraw d;
      d.palette = 0x2000 + hand_item::FOOD_FILE * 0x100 + (e ? e->clut : 0) * 0x20 +
                  (wd != weapon_draw_.end() ? wd->second[1] : 0) + (fw ? fw->palette : 0);
      d.flip = !f.facing_left;
      draw_sprite(fb, sprites_->palettes, *foods, f.item - hand_item::FIRST_FOOD + 1, fx_floor(f.x) - vx, fx_floor(f.y) - cam_y_, d);
    }
  }
  if (dream_.active) draw_dream_veil(fb, dream_scene_);
  draw_richter_lights(fb, vx, cam_y_);
  draw_richter_veil(fb);
  const Bars bars = bars_at(room_, room_ends_, cam_y_);
  std::vector<uint8_t> on_bar;
  draw_health(fb, bars.top, on_bar);
  draw_warp_veil(fb, vx, room_.pixel_width());
  if (dialogue_.active || dialogue_.box) {
    const auto cs = cutscenes_.find(room_.stage == "np3" ? "no3" : room_.stage);
    if (cs != cutscenes_.end())
      draw_dialogue(fb, dialogue_, cs->second, sprites_.get(), cs->first, (fb.width() - ORIGINAL_SCREEN_W) / 2);
  }
  if (coffin_.darkness()) {  // falling asleep in the caverns' far save room
    DreamScene dark;
    dark.black = coffin_.darkness();
    draw_dream_veil(fb, dark);
  }
  if (librarian_.menu) draw_librarian_card(fb, librarian_, sprites_.get(), (fb.width() - ORIGINAL_SCREEN_W) / 2);
  if (librarian_.here) draw_librarian_shop(fb, librarian_, sprites_.get(), items_, status_, (fb.width() - ORIGINAL_SCREEN_W) / 2);
  if (librarian_.here) draw_librarian_lists(fb, librarian_, sprites_.get(), items_, enemy_book_, status_, (fb.width() - ORIGINAL_SCREEN_W) / 2);
  if (transition_.fade > 0 && !transition_.white) {  // the room change's fade: subtracted from every pixel
    const int k = transition_.fade;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) {
        const uint32_t c = fb.get(x, y);
        auto sub = [k](int v) { return uint8_t(std::max(0, v - k)); };
        fb.put(x, y, rgb(sub(red(c)), sub(green(c)), sub(blue(c))));
      }
  }
  // The relic orbs' sparkles, rising, shrinking and fading over 17 frames.
  for (const RelicSparkle& k : relic_sparkles_) {
    const int age = 17 - k.life, shrunk = (age + 3) / 4, risen = age - shrunk, level = 0x80 - 6 * age;
    const double x = k.x - vx, half = 6 - shrunk, top = k.y - cam_y_ - 6 - risen, bottom = top + 12 - 2 * shrunk;
    if (half <= 0 || bottom <= top) continue;
    const Framebuffer* pic = effect_picture_piece(37);
    const int g = pic ? level : level / 2;
    const Corner q[4] = {{x - half, top, 0, 0, g, g, g}, {x + half, top, 16, 0, g, g, g},
                         {x - half, bottom, 0, 16, g, g, g}, {x + half, bottom, 16, 16, g, g, g}};
    shade_quad(fb, pic, q, QUAD_ADD);
  }
  draw_relic_message(fb);
  draw_message_box(fb);
  draw_save_box(fb);
  for (const Effect& e : effects_) {
    const int sx = e.x - vx, sy = e.y - cam_y_;
    if (e.kind == Effect::Fireball) {
      if (e.age > 1000) continue;
      // Its 8 frames from DRA set 9 (the parts' own palettes), stretched
      // as it grows, facing the way it flies.
      const SpriteSet* set = sprites_ ? sprites_->find("dra9") : nullptr;
      if (set && set->has_frame(e.frame)) {
        SpriteDraw d;
        d.flip = e.facing_left;
        d.scale_x = e.scale_x;
        d.scale_y = e.scale_y;
        draw_sprite(fb, sprites_->palettes, *set, e.frame, sx, sy, d);
      } else {
        fb.fill_rect(sx - 4, sy - 3, 9, 7, rgb(250, 140, 40));
        fb.fill_rect(sx - 2, sy - 1, 5, 3, rgb(255, 230, 120));
      }
    } else if (e.kind == Effect::Zzz) {
      const SpriteSet* set = sprites_ ? sprites_->find("dra17") : nullptr;
      if (set && set->has_frame(e.frame)) {
        SpriteDraw d;
        d.palette = 0x19F;
        draw_sprite(fb, sprites_->palettes, *set, e.frame, sx, sy, d);
      } else {
        draw_text_shadowed(fb, sx - 2, sy - 4, "z", rgb(220, 220, 255));
      }
    } else {
      draw_sonar(fb, e, fx_floor(player_.x) - vx, fx_floor(player_.y) - cam_y_);
    }
  }
  // The room's rows that the original never shows: black (room_edges.h).
  // Only the health display and the box in the other corner stand on them.
  for (size_t k = 0; k < on_bar.size(); ++k)
    if (!on_bar[k]) fb.data()[k] = rgb(0, 0, 0);
  fb.fill_rect(0, fb.height() - bars.bottom, fb.width(), bars.bottom, rgb(0, 0, 0));
  if (!corner_taken()) {
    const Rect box = draw_notice(fb);
    // The numbers of what he lost or was given fly to the display over the box,
    // not under it: once more, but only there (elsewhere they are under the display).
    if (!box.empty() && !hit_numbers_.taken.empty()) {
      Framebuffer over = fb;
      draw_his_numbers(over);
      for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x) fb.put(x, y, over.get(x, y));
    }
  }
  if (debug_overlay()) {
    // The original's hurtbox for the current pose, when its data is loaded.
    const int hb = player_.anim.hitbox();
    if (player_anims_ && hb >= 0 && hb < int(player_anims_->hitboxes.size())) {
      const PlayerAnimData::Box b = player_anims_->hitboxes[size_t(hb)];
      if (b.w > 0 && b.h > 0) {
        const int cx = fx_floor(player_.x) - vx, cy = fx_floor(player_.y) - cam_y_;
        const int hx = player_.facing_left ? cx - b.x : cx + b.x;
        const uint32_t c = rgb(255, 80, 80);
        fb.fill_rect(hx - b.w, cy + b.y - b.h, b.w * 2, 1, c);
        fb.fill_rect(hx - b.w, cy + b.y + b.h - 1, b.w * 2, 1, c);
        fb.fill_rect(hx - b.w, cy + b.y - b.h, 1, b.h * 2, c);
        fb.fill_rect(hx + b.w - 1, cy + b.y - b.h, 1, b.h * 2, c);
      }
    }
    // Combat boxes: the swing (yellow) and enemy bodies (orange).
    auto outline = [&](const Rect& r, uint32_t c) {
      if (r.empty()) return;
      const int x = r.x - vx, y = r.y - cam_y_;
      fb.fill_rect(x, y, r.w, 1, c);
      fb.fill_rect(x, y + r.h - 1, r.w, 1, c);
      fb.fill_rect(x, y, 1, r.h, c);
      fb.fill_rect(x + r.w - 1, y, 1, r.h, c);
    };
    outline(player_.attack_box(), rgb(255, 230, 60));
    for (const Enemy& e : enemies_)
      if (e.hitbox_state) outline(e.body(), rgb(255, 150, 40));  // not what neither hurts nor can be hit
    for (const Prop& p : props_) outline(p.hitbox(), rgb(120, 220, 255));
    // Background blocks with nothing to draw them from: a small marker each.
    if (!stage_sprites())
      for (const BgBlock& b : bg_blocks_.blocks()) {
        const int x = fx_floor(b.x), y = fx_floor(b.y);
        fb.fill_rect(x - 2, y, 5, 1, rgb(120, 255, 140));
        fb.fill_rect(x, y - 2, 1, 5, rgb(120, 255, 140));
      }
    // Its lines of figures, under the health display.
    const int lx = margins_.left + 4, ly = margins_.top + HUD_EDGE + HUD_H + 2;
    draw_text_shadowed(fb, lx, ly, status_line(), rgb(230, 230, 230));
    draw_text_shadowed(fb, lx, ly + 7, room_.name, rgb(170, 170, 200));
    for (size_t k = 0; k < frame_report_.size(); ++k)
      draw_text_shadowed(fb, lx, ly + 14 + 7 * int(k), frame_report_[k], rgb(255, 230, 120));
  }
  if (map_screen_.active()) draw_map_screen(fb);
  // The fade into and out of the pause menu.
  if (const int k = menu_.game_fade()) {
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) {
        const uint32_t c = fb.get(x, y);
        auto f = [k](int v) { return uint8_t(v * (255 - k) / 255); };
        fb.put(x, y, rgb(f(red(c)), f(green(c)), f(blue(c))));
      }
  }
  if (over_) over_->draw(fb, &menu_gfx_, front_settings_.shape == FrontSettings::Fit);  // over the last picture of it
}

// The corner box (BottomCornerText): money and items picked up, a sealed
// door's words, and in green the name of an enemy. A translucent box, blue (or
// green) at the top fading to black, the text in the menu font (8 px a letter,
// 4 a space) from 16 px in; 304 frames. A new one takes the last one's place.
//
// The original has it in the bottom corners, an enemy's name on the right and
// all else on the left, where a phone's controls lie. Here it goes to the
// picture's top right corner by the owner's wish, as far in as the health
// display is on the left, and under that display where the picture is too
// narrow for both.
//
// Someone talking and the librarian's screens have the top of the picture to
// themselves: the box waits, its frames too, and shows after them.
bool Game::corner_taken() const {
  return dialogue_.active || dialogue_.box || librarian_.menu || librarian_.shop.active() || librarian_.lists.active();
}
// Returns where it is, its frame too (empty: there is none).
Rect Game::draw_notice(Framebuffer& fb) const {
  if (notice_.text.empty() || !notice_.timer) return {};
  int width = 4;
  for (char ch : notice_.text) width += ch == ' ' ? 4 : 8;
  const bool enemy = notice_.enemy;
  if (enemy) width -= 4;
  constexpr int kOrnament = 6, kRise = 5;  // the frame's ends stand out this far beyond the box, sideways and up
  const int x0 = fb.width() - margins_.right - HUD_EDGE - kOrnament - 0x20 - width;
  int y0 = margins_.top + HUD_EDGE + kRise;
  if (x0 - kOrnament < margins_.left + HUD_EDGE + HUD_W + (reserve() ? HUD_RESERVE : 0) + HUD_EDGE) y0 += HUD_H + HUD_EDGE;
  const int x1 = x0 + width + 0x20, y1 = y0 + 15;
  for (int y = y0; y <= y1; ++y) {
    const int top = (enemy ? 0x5F : 0xAF) * (y1 - y) / (y1 - y0);
    for (int x = x0; x < x1; ++x) {
      const uint32_t c = fb.get(x, y);
      fb.put(x, y, rgb(uint8_t(red(c) / 2), uint8_t((green(c) + (enemy ? top : 0)) / 2),
                       uint8_t((blue(c) + (enemy ? 0 : top)) / 2)));
    }
  }
  // Its frame: an ornament at each end and a rail along the top and bottom.
  const auto lay = [&](int piece, int left, int top, int right, int bottom) {
    const Framebuffer* pic = effect_picture_piece(piece);
    if (!pic) return;
    const int w = pic->width(), h = pic->height();
    const Corner q[4] = {{double(left), double(top), 0, 0}, {double(right), double(top), w, 0},
                         {double(left), double(bottom), 0, h}, {double(right), double(bottom), w, h}};
    shade_quad(fb, pic, q, QUAD_OVER);
  };
  lay(40, x0 + 0xA, y0 - 3, x1 - 8, y1 + 2);
  lay(38, x0 - kOrnament, y0 - kRise, x0 + 10, y1 + 4);
  lay(39, x1 - 10, y0 - kRise, x1 + kOrnament, y1 + 4);
  const SpriteSet* font = sprites_ ? sprites_->find("menu") : nullptr;
  int x = x0 + 0x10;
  for (char ch : notice_.text) {
    if (ch != ' ') {
      if (font) {
        SpriteDraw d;
        draw_sprite(fb, sprites_->palettes, *font, uint8_t(ch) - 0x20, x, y0 + 4, d);
      } else {
        draw_text_shadowed(fb, x, y0 + 4, std::string(1, ch), rgb(240, 240, 240));
      }
    }
    x += ch == ' ' ? 4 : 8;
  }
  return {x0 - kOrnament, y0 - kRise, x1 - x0 + 2 * kOrnament, y1 - y0 + kRise + 5};
}

std::string Game::status_line() const {
  auto fmt_fx = [](fx v) {
    char b[24];
    const bool neg = v < 0;
    const uint32_t a = neg ? uint32_t(-int64_t(v)) : uint32_t(v);
    std::snprintf(b, sizeof b, "%s%u.%02u", neg ? "-" : "", a >> 16, ((a & 0xFFFF) * 100) >> 16);
    return std::string(b);
  };
  char buf[160];
  std::snprintf(buf, sizeof buf, "F:%u X:%s Y:%s VX:%s VY:%s %s/%d%s", frame_,
                fmt_fx(player_.x).c_str(), fmt_fx(player_.y).c_str(), fmt_fx(player_.vx).c_str(),
                fmt_fx(player_.vy).c_str(), player_state_name(player_.state), player_.sub,
                player_.contact.ground ? " G" : "");
  return buf;
}

uint64_t Game::state_hash(std::vector<std::pair<const char*, uint64_t>>* parts) const {
  uint64_t h = 1469598103934665603ull;  // FNV-1a
  auto mix = [&](uint64_t v) {
    for (int i = 0; i < 8; ++i) { h ^= (v >> (i * 8)) & 0xFF; h *= 1099511628211ull; }
  };
  // For whoever asks where two games part: the hash as it stood after each.
  const auto mark = [&](const char* name) { if (parts) parts->push_back({name, h}); };
  mix(frame_);
  mark("frame");
  if (!world_.empty()) mix(uint32_t(room_index_));
  mark("room");
  mix(uint32_t(view_w_));  // the spawn windows depend on it
  mix(uint8_t(transition_.phase)); mix(uint32_t(transition_.fade)); mix(uint32_t(transition_.timer));
  mark("room change");
  mix(uint32_t(player_.x)); mix(uint32_t(player_.y));
  mix(uint32_t(player_.vx)); mix(uint32_t(player_.vy));
  mark("place");
  const Player& p = player_;
  mix(p.facing_left);
  mix(uint8_t(p.state)); mix(uint32_t(p.sub)); mix(p.state_timer);
  mix(uint16_t(p.anim.anim)); mix(uint32_t(p.anim.pose)); mix(uint16_t(p.anim.timer));
  auto flags = [](const ContactFlags& c) {
    return uint64_t(c.ground) | uint64_t(c.ceiling) << 1 | uint64_t(c.wall_right) << 2 |
           uint64_t(c.wall_left) << 3 | uint64_t(c.at_ledge) << 4 | uint64_t(c.on_platform) << 5 |
           uint64_t(c.slope) << 8;
  };
  mix(flags(p.contact)); mix(flags(p.prev_contact));
  mix(p.land_into_walk | p.apex_float_off << 1 | p.air_move_used << 2 | p.turned << 3);
  mix(uint32_t(p.ledge_jump_timer)); mix(uint32_t(p.drop_through_timer)); mix(uint32_t(p.high_jump_timer));
  mix(uint32_t(p.combo_stage)); mix(uint32_t(p.combo_timer)); mix(p.prev_held);
  mix(p.swing.active | p.swing.grounded << 1 | p.swing.crouch << 2); mix(uint32_t(p.swing.timer)); mix(p.swing.id); mix(p.swing.data | uint32_t(p.swing.item) << 1);
  mark("Alucard");
  for (const Prop& pr : props_) {
    mix(uint32_t(pr.object)); mix(uint32_t(pr.step) | uint32_t(pr.timer) << 8 | uint32_t(pr.broken) << 16);
    mix(uint32_t(pr.angle)); mix(uint32_t(pr.speed));
  }
  for (int sl : object_slot_) mix(uint32_t(sl));
  mark("props");
  mix(uint32_t(bridge_.active) | uint32_t(bridge_.step) << 1 | uint32_t(bridge_.hold) << 4); mix(uint32_t(bridge_.angle));
  mix(uint32_t(run_.active) | uint32_t(run_.step) << 1 | uint32_t(run_.released) << 4 | uint32_t(run_.pad) << 8);
  mix(uint32_t(run_.lead)); mix(uint32_t(run_.push));
  mix(uint32_t(door_.active) | uint32_t(door_.step) << 1 | uint32_t(opening_done_) << 4 | uint32_t(door_.pad) << 8);
  mix(uint32_t(coffin_.step()) | uint32_t(coffin_.box()) << 8);
  mix(uint32_t(door_.speed));
  mix(uint32_t(castle_door_.active) | uint32_t(castle_door_.step) << 1); mix(uint32_t(castle_door_.angle));
  for (const RedDoor& d : red_doors_) { mix(uint32_t(d.object) | uint32_t(d.step) << 16); mix(uint32_t(d.angle)); }
  mix(uint32_t(death_.active) | uint32_t(death_.step) << 1 | uint32_t(death_.death_step) << 8 | uint32_t(robbed_) << 16);
  mark("doors");
  mix(death_.flags); mix(uint32_t(death_.dx)); mix(uint32_t(death_.dy)); mix(uint32_t(death_.anim.frame));
  mix(cutscene_flags_); mix(maria_.hash()); if (clock_meeting_.active()) mix(clock_meeting_.hash()); if (hip_meeting_.active()) mix(hip_meeting_.hash()); if (chapel_meeting_.active() || chapel_meeting_.due) mix(chapel_meeting_.hash()); if (arena_scene_.active()) mix(arena_scene_.hash()); mix(dialogue_.pc); mix(uint32_t(dialogue_.step) | uint32_t(dialogue_.char_timer) << 8);
  mix(uint32_t(dialogue_.voice_left)); mix(uint32_t(sky_swirl_) | uint32_t(sky_angle_) << 1 | uint32_t(lightning_idle_) << 16);
  mark("scenes");
  mix(castle_flags_.bits()); mark("castle flags"); mix(mechanisms_.hash()); mark("mechanisms"); mix(subs_.hash()); mark("sub-weapons"); mix(hand_items_.hash()); mark("hand items"); mix(shield_.hash()); mark("shield"); mix(castle_map_.hash()); mark("map"); mix(uint32_t(relic_msg_.step) | uint32_t(relic_msg_.timer) << 8); if (message_box_.step) mix(uint32_t(message_box_.step) | uint32_t(message_box_.timer) << 8 | 0x4D000000u); mix(uint32_t(stage_name_.step) | uint32_t(stage_name_.timer) << 8 | uint32_t(stage_name_.fill) << 16); mix(0 /* once the shake: kept, so that recorded hashes still hold */); mix(twin_.hash()); mix(lib_demon_.hash()); mix(kara_.hash()); if (hip_.active) mix(hip_.hash()); if (scylla_stage()) mix(scylla_.hash()); if (librarian_.here) mix(librarian_.hash() ^ uint32_t(castle_flags_.librarian_drops) << 24 ^ uint32_t(castle_flags_.met_librarian) << 30); mix(uint32_t(relic_sparkles_.size())); mix(uint32_t(map_screen_.step) | uint32_t(map_screen_.opacity) << 8); mix(uint32_t(music_fade_) | uint32_t(fading_music_) << 8 | uint32_t(was_scene_quiet_) << 24); mix(blocks_); mix(player_.guarding | player_.guard_hand << 1); mix(uint32_t(dialogue_.next_char_x) | uint32_t(dialogue_.line) << 16);
  mark("messages, bosses, music");
  mix(uint32_t(status_.hp) | uint32_t(status_.mp) << 10 | uint32_t(status_.hearts) << 20); mix(castle_music_);
  mix(uint32_t(pending_damage_) | uint32_t(dying_) << 16); mix(uint32_t(status_.gold));
  mix(uint32_t(status_.exp)); mix(uint32_t(status_.level) | uint32_t(status_.kills) << 8);
  for (int eq : status_.equipment) mix(uint32_t(eq));
  for (uint8_t c : status_.hand_count) mix(c);
  for (uint8_t c : status_.body_count) mix(c);
  mix(relics_.found); mix(uint32_t(water_index_)); mix(uint32_t(menu_.active()));
  mark("status");
  for (uint8_t b : beaten_) mix(b);
  for (const Enemy& e : enemies_) {
    mix(uint32_t(e.hp) | uint32_t(e.defeated) << 16);
    mix(uint32_t(e.x)); mix(uint32_t(e.y)); mix(uint32_t(e.step) | uint32_t(e.half_h) << 8);
    mix(uint32_t(e.kind)); mix(uint32_t(e.step_s) | uint32_t(e.pose) << 8 | uint32_t(e.pose_timer) << 16);
    mix(uint32_t(e.frame) | uint32_t(e.palette) << 16); mix(uint32_t(e.flash) | uint32_t(e.stun) << 8);
    mix(uint32_t(e.item)); mix(uint32_t(e.timer)); mix(uint32_t(e.flags));
  }
  mark("enemies");
  mix(uint32_t(beaten_guards_));
  // (Each left out while it isn't there, so older hashes hold.)
  if (save_mark_) mix(uint32_t(save_mark_) | 0xC1000000u);
  if (ric_.active) mix(ric_.hash());
  if (ending_) mix(ending_->hash());
  if (lair_.active) mix(lair_.hash());
  if (castle_flags_.warps) mix(uint32_t(castle_flags_.warps) | 0xB0000000u);
  if (warp_.active) mix(warp_.hash());
  if (richter_scene_.active()) mix(richter_scene_.hash());
  if (dream_.active) { mix(dream_.hash()); mix(dream_scene_.hash()); }
  if (status_.curse) mix(uint32_t(status_.curse) | 0xC0000000u);
  if (status_.poison) mix(uint32_t(status_.poison) | 0xD0000000u);
  if (p.crash_timer) mix(uint32_t(p.crash_timer) | 0xE9000000u);
  if (p.state == PlayerState::Dying) mix(uint32_t(p.death_age) | uint32_t(p.death_dissolve) << 12 | uint32_t(p.death_by) << 24);
  if (hands_.any()) mix(hands_.hash());
  if (card_.active()) mix(card_.hash());
  if (over_) mix(over_->hash());
  if (familiar_) mix(familiar_->hash());
  if (relics_.any_card())
    for (const auto& f : status_.familiars) mix(uint32_t(f.exp) | uint32_t(f.calls) << 16);
  if (commands_.ready(HandCommands::BACK_FORWARD)) mix(commands_.hash());
  if (status_.metamorphosis) mix(uint32_t(status_.metamorphosis) | 0xE0000000u);
  for (size_t i = 0; i < status_.buffs.size(); ++i)
    if (status_.buffs[i]) mix(uint32_t(status_.buffs[i]) | uint32_t(i) << 16 | 0xE4000000u);
  if (status_.shield_power) mix(uint32_t(status_.shield_power) | 0xE5000000u);
  if (status_.blood_drunk) mix(uint32_t(status_.blood_drunk) | 0xE8000000u);
  if (castle_flags_.dream_name || castle_flags_.succubus_talk) mix(uint32_t(castle_flags_.dream_name) | uint32_t(castle_flags_.succubus_talk) << 1 | 0xD0000000u);
  if (status_.second_subweapon) mix(uint32_t(status_.second_subweapon) | 0xEC000000u);
  if (armor_lord_beaten_) mix(0xA4u);  // (left out while false, so older hashes hold)
  mark("scenes, hands, familiar");
  mix(uint32_t(zombie_spawner_.object) ^ uint32_t(zombie_spawner_.delay) << 8 ^ uint32_t(zombie_spawner_.side) << 20);
  for (const SkyFlash& f : sky_flashes_.flashes()) { mix(uint32_t(f.x) | uint32_t(f.y) << 16); mix(uint32_t(f.frame) | uint32_t(f.timer) << 8 | uint32_t(f.life) << 16 | uint32_t(f.facing_left) << 24); }
  for (const Critter& c : wildlife_.critters()) {
    mix(uint32_t(c.x)); mix(uint32_t(c.y)); mix(uint32_t(c.vx)); mix(uint32_t(c.vy));
    mix(uint32_t(c.step) | uint32_t(c.frame) << 8 | uint32_t(c.opacity) << 16);
  }
  for (const BlockMaker& m : bg_blocks_.makers()) {
    mix(uint32_t(m.object)); mix(uint32_t(m.x)); mix(uint32_t(m.y)); mix(uint32_t(m.step)); mix(uint32_t(m.t));
  }
  for (const BgBlock& b : bg_blocks_.blocks()) {
    mix(uint32_t(b.object)); mix(uint32_t(b.x)); mix(uint32_t(b.y)); mix(uint32_t(b.params));
    mix(uint32_t(b.pose) | uint32_t(b.timer) << 8 | uint32_t(b.frame) << 16); mix(uint32_t(b.opacity));
  }
  mark("scenery");
  mix(uint32_t(lightning_.step)); mix(uint32_t(lightning_.timer)); mix(lightning_.lit); mark("lightning"); mix(rng_); mark("chance"); mix(uint32_t(hall_fade_)); mix(uint32_t(hall_shade_ + 1));
  for (const Enemy& e : enemies_) {
    mix(uint32_t(e.x)); mix(uint32_t(e.y)); mix(uint32_t(e.vx)); mix(uint32_t(e.vy));
    mix(uint32_t(e.flip) | uint32_t(e.on_ground) << 1); mix(uint32_t(e.stagger)); mix(e.last_swing); mix(e.hits);
  }
  mark("enemies' ways");
  return h;
}

}  // namespace rq

namespace rq {

// ---------------------------------------------------------------------------
// The front end and saves (front_end.h, save.h)
// ---------------------------------------------------------------------------

void Game::open_front_end(const std::string& saves_dir, uint32_t seed) {
  saves_ = SaveStore(saves_dir);
  saves_.scan();
  front_settings_ = saves_.load_settings();
  settings_read_ = true;
  apply_shape();
  front_ = std::make_unique<FrontEnd>(&saves_, &front_settings_, seed);
  front_->set_tap_to_start(tap_to_start_);
  save_slot_ = -1;
  save_mark_ = 0;
}

void Game::show_logo() {
  Movie film;
  std::string error;
  if (front_ && !films_[2].empty() && film.load(films_[2], error)) front_->show_logo(std::move(film));
}

bool Game::load_menu_graphics(const std::string& path, std::string& error) {
  if (standins_) return true;  // stand-ins only: the front end's own plain screens
  return rq::load_menu_graphics(path, menu_gfx_, error);
}

void Game::type_text(char c) {
  if (!front_) return;
  std::vector<int> sounds;
  front_->type_char(c, sounds);
  for (int id : sounds) play_sfx(id);
}

void Game::step_front_end(uint16_t held) {
  std::vector<int> sounds;
  const FrontEnd::Action a = front_->step(held, sounds);
  for (int id : sounds) play_sfx(id);
  ++frame_;
  switch (a) {
    case FrontEnd::Action::SettingsChanged:
      apply_shape();
      break;
    case FrontEnd::Action::NewGame: {
      const int slot = front_->slot();
      save_name_ = front_->name();
      save_icon_ = front_->icon();
      front_.reset();
      relics_ = Relics{};  // he sets out with none, whatever the last game found
      menu_.settings = {};  // (the System settings belong to a file, as in the original)
      if (!world_.empty()) enter_room(start_room_);
      else reset();
      save_slot_ = slot;
      save_mark_ = saves_.any_marked() ? SaveData::kReplay : 0;
      status_.name_bonus(save_name_, save_mark_ != 0, items_);
      std::string err;
      save_game(err);  // the new file, ready for the save rooms
      play_sfx(Mixer::FADE_OUT);
      break;
    }
    case FrontEnd::Action::LoadGame: {
      const int slot = front_->slot();
      front_.reset();
      if (!world_.empty()) enter_room(start_room_);
      else reset();
      if (const SaveData* s = saves_.get(slot)) {
        save_slot_ = slot;
        apply_save(*s);
      }
      play_sfx(Mixer::FADE_OUT);
      break;
    }
    default: break;
  }
  prev_held_ = raw_prev_ = held;
}

SaveData Game::make_save() const {
  SaveData s;
  s.name = save_name_;
  s.icon = save_icon_;
  s.mark = save_mark_;
  s.status = status_;
  s.status.curse = s.status.poison = 0;
  s.status.metamorphosis = 0;
  s.status.buffs = {};
  s.status.shield_power = 0;
  s.relics = relics_;
  s.castle = castle_flags_;
  s.castle.trapdoor = s.castle.no1_rising = false;
  s.map = castle_map_;
  s.taken = taken_;
  s.robbed = robbed_;
  s.castle_turned_on = castle_music_;
  s.opening_done = opening_done_;
  s.cloak_lining = menu_.settings.cloak_lining_reversed;
  s.cloak_colours = menu_.settings.cloak_colours;
  s.buttons = menu_.settings.buttons;
  s.window_color = menu_.settings.window_color;
  s.mono = menu_.settings.mono;
  s.debug_info = menu_.settings.debug_info;
  s.equip_order = menu_.settings.equip_order;
  return s;  // the place is filled in by a save room (none yet: a new file starts a new game)
}

// What a save remembers, put back.
void Game::take_saved_state(const SaveData& s) {
  status_ = s.status;
  status_.make_all(items_);
  player_.weapon_item = status_.equipment[slot::HAND_1];
  player_.weapon_item2 = status_.equipment[slot::HAND_2];
  relics_ = s.relics;
  castle_flags_ = s.castle;
  castle_map_ = s.map;
  if (castle_flags_.bought_map) castle_map_.show_bought();  // (older saves kept only the purchase)
  taken_ = s.taken;
  status_.rooms = castle_map_.squares;
  set_robbed(s.robbed);
  castle_music_ = s.castle_turned_on;
  opening_done_ = s.opening_done;
  menu_.settings.cloak_lining_reversed = s.cloak_lining;
  menu_.settings.cloak_colours = s.cloak_colours;
  menu_.settings.buttons = s.buttons;
  menu_.settings.window_color = s.window_color;
  menu_.settings.mono = s.mono;
  menu_.settings.debug_info = s.debug_info;
  menu_.settings.equip_order = s.equip_order;
}

// Loading a game: entering its room with its state already in place, so
// the room's objects (doors, switches, the clock room's floor) start as
// the save left them; Alucard where it was made.
void Game::apply_save(const SaveData& s) {
  save_name_ = s.name;
  save_icon_ = s.icon;
  save_mark_ = s.mark;
  int room = -1;
  if (!s.room.empty())
    for (int i = 0; i < int(world_.size()); ++i)
      if (world_[size_t(i)].id == s.room) { room = i; break; }
  if (room >= 0) {
    loading_ = &s;
    enter_room(room);
    loading_ = nullptr;
  } else {
    // Its room isn't in the castle (a lone test room): the state, and
    // Alucard placed in the room there is.
    take_saved_state(s);
    if (s.room.empty()) return;
    place_player(s.x, s.y);
    player_.facing_left = s.facing_left;
    update_camera(true);
  }
  if (room_.save_room) {
    coffin_.start_loaded();  // the coffin opens round him
    loaded_quiet_ = true;    // and the stage's music waits until he leaves
  }
}

bool Game::load_palette_effects(const std::string& path, std::string& error) {
  std::map<int, PaletteProgram> programs;
  if (!load_palette_programs(path, programs, error)) return false;
  palette_programs_ = std::move(programs);
  palette_fx_ = PaletteEffects{};
  cloak_shown_.clear();
  rim_shown_ = -1;
  hud_.colours = 0;
  palette_fx_.set_programs(&palette_programs_);
  // The ones the original starts when play begins (func_800EAD0C): the
  // shared colour cycles and glows, and Alucard's own glow.
  for (int code : {4, 5, 6, 7, 8, 0x17}) palette_fx_.start(code);
  update_red_rim();  // (no red before the first frame either)
  return true;
}

bool Game::load_save_coffin(const std::string& path, std::string& error) {
  auto d = std::make_unique<SaveCoffinData>();
  if (!rq::load_save_coffin(path, *d, error)) return false;
  coffin_data_ = std::move(d);
  return true;
}

// The save coffin's save: the game as it is, kept in this room with Alucard
// in the middle (where a loaded game puts him).
bool Game::write_save_here(std::string& error) {
  if (save_slot_ < 0) { error = "no save file (started without the file menu)"; return false; }
  SaveData s = make_save();
  s.room = room_.id;
  s.x = SaveCoffin::kLoadX;
  s.y = SaveCoffin::kLoadY;
  s.facing_left = player_.facing_left;
  return saves_.write(save_slot_, s, error);
}

// The coffin's message, on the original's screen: a window that opens
// downward then outward (x 56-200 from y 79), with "Data saved." (or the
// failure) in the menu font. TODO(verify): the window's colours and size.
void Game::draw_save_box(Framebuffer& fb) const {
  const int open = coffin_.box();
  if (!open) return;
  const int ox = (fb.width() - ORIGINAL_SCREEN_W) / 2;
  const int full_w = 144, full_h = 24, x0 = ox + 56, y0 = 79;
  const int h = open < 8 ? full_h * (open + 1) / 8 : full_h;
  const int w = open < 8 ? 16 : 16 + (full_w - 16) * (open - 7) / 9;
  const int x = x0 + (full_w - w) / 2;
  for (int yy = 0; yy < h; ++yy)
    for (int xx = 0; xx < w; ++xx) {
      const int k = h > 1 ? yy * 255 / (h - 1) : 0;
      uint32_t c = rgb(uint8_t(8 + k / 12), uint8_t(8 + k / 10), uint8_t(64 + k / 3));
      if (xx == 0 || yy == 0 || xx == w - 1 || yy == h - 1) c = rgb(224, 224, 224);
      fb.put(x + xx, y0 + yy, c);
    }
  if (open < 16) return;
  const std::string text = coffin_.box_ok() ? "Data saved." : "Not saved.";
  const SpriteSet* font = sprites_ ? sprites_->find("menu") : nullptr;
  int width = 0;
  for (char ch : text) width += ch == ' ' ? 4 : 8;
  int tx = ox + 128 - width / 2;
  for (char ch : text) {
    if (ch != ' ') {
      if (font) draw_sprite(fb, sprites_->palettes, *font, uint8_t(ch) - 0x20, tx, y0 + 8, SpriteDraw{});
      else draw_text_shadowed(fb, tx, y0 + 9, std::string(1, ch), rgb(240, 240, 240));
    }
    tx += ch == ' ' ? 4 : 8;
  }
}

bool Game::save_game(std::string& error) {
  if (save_slot_ < 0) { error = "no save file"; return false; }
  return saves_.write(save_slot_, make_save(), error);
}

// The area name banner: the box as a vertical gradient half mixed in, the
// name's outline (palette 0x19D) and fill (0x19F) added in by their
// brightness, then its rows drifting apart. Its two halves are frames 1
// and 2 of <stage>_stage_name (import_sprites.cpp).
// TODO(verify): the blend modes (the original's DRAW_TPAGE2 / DRAW_UNK_40
// combinations) and the fill rows' tint.
void Game::draw_stage_name(Framebuffer& fb) const {
  const StageNameBanner& b = stage_name_;
  if (!b.active() || b.step == StageNameBanner::Wait) return;
  const int ox = (view_w_ - 256) / 2;
  // The box: from (16, 40, 0) at the top to (8, 0, 56) at the bottom.
  const int h = b.y1 - b.y0;
  for (int y = b.y0; y <= b.y1; ++y) {
    const int t = h > 0 ? (y - b.y0) * 256 / h : 0;
    const int r = 16 + (8 - 16) * t / 256, gr = 40 - 40 * t / 256, bl = 56 * t / 256;
    for (int x = b.x0; x <= b.x1; ++x) {
      const int fx = ox + x;
      if (fx < 0 || y < 0 || fx >= fb.width() || y >= fb.height()) continue;
      const uint32_t c = fb.get(fx, y);
      fb.put(fx, y, rgb(uint8_t((red(c) + r) / 2), uint8_t((green(c) + gr) / 2), uint8_t((blue(c) + bl) / 2)));
    }
  }
  if (!sprites_) return;
  const SpriteSet* name = sprites_->find(room_.stage + "_stage_name");
  if (!name) return;
  // One row of a half (0 left, 1 right) at a brightness, added in.
  auto row = [&](int half, int r, int x, int pal, int bright) {
    if (bright <= 0 || !name->has_frame(half + 1)) return;
    const auto* colours = sprites_->palettes.find(pal);
    if (!colours) return;
    for (const SpriteSet::Part& p : name->frames[size_t(half + 1)]) {
      if (r >= p.h) continue;
      const int y = StageNameBanner::kTextY + r;
      for (int u = 0; u < p.w; ++u) {
        const uint16_t c = (*colours)[p.index[size_t(r) * p.w + u] & 15];
        const int fx = ox + x + u;
        if (!c || fx < 0 || y < 0 || fx >= fb.width() || y >= fb.height()) continue;
        const uint32_t back = fb.get(fx, y);
        auto add = [bright](int v, int k) { return uint8_t(std::min(255, v + k * 255 / 31 * bright / 128)); };
        fb.put(fx, y, rgb(add(red(back), c & 31), add(green(back), (c >> 5) & 31), add(blue(back), (c >> 10) & 31)));
      }
    }
  };
  const int left = StageNameBanner::kLeft, middle = StageNameBanner::kMiddle;
  if (b.step >= StageNameBanner::Outline && b.step <= StageNameBanner::FadeOut) {
    for (int half = 0; half < 2; ++half)
      for (int r = 0; r < 40; ++r) {
        const int x = half ? middle : left;
        row(half, r, x, 0x19D, b.outline);
        row(half, r, x, 0x19F, std::max(b.fill, b.fill2));
      }
  } else if (b.step >= StageNameBanner::Dissolve) {
    for (int k = 0; k < 80; ++k) {
      const StageNameBanner::Strip& s = b.strips[size_t(k)];
      const int half = k / 40, r = k % 40;
      row(half, r, (half ? middle : left) + s.dx, 0x19F, s.bright);
    }
  }
}

}  // namespace rq
