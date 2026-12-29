// Everything a room holds (check.h): every enemy its list names comes, moves,
// can be struck and beaten; every item, relic, candle and other breakable can
// be had, and stays had once saved and loaded; the save rooms' coffin, the
// warp rooms and the librarian do their work. Pictures asked for and not
// there are noted as it is all drawn.
#include <algorithm>
#include <sstream>
#include <cstdlib>
#include <utility>

#include "check.h"
#include "planner.h"
#include "requiem/collision.h"
#include "requiem/pickups.h"
#include "requiem/save.h"

namespace rq::play {

namespace {

// The place nearest to x, y (at least `gap` px beside it) where he fits; on
// a floor if there is one close.
bool place_by(const Room& r, int x, int y, int gap, int& bx, int& by) {
  int how = 1 << 30;
  for (int cy = 24; cy < r.pixel_height() - 24; cy += 8)
    for (int cx = 16; cx < r.pixel_width() - 16; cx += 8) {
      const int dx = std::abs(cx - x), dy = std::abs(cy - y);
      if (dx > 200 || dy > 200) continue;
      int d = dx + dy * 2 + (dx < gap ? (gap - dx) * 4 : 0);
      if (d >= how) continue;
      if (!body_fits(r, cx, cy)) continue;
      if (!(classify(r, cx, cy + 28).effects & (fx_bits::SOLID | fx_bits::FROM_ABOVE))) d += 60;
      if (d < how) { how = d; bx = cx; by = cy; }
    }
  return how < (1 << 30);
}

struct Things {
  Game& g;
  const Tell& tell;
  int room;
  const Room& r;
  Framebuffer fb;
  int drawn = 0;

  void say(Finding::Kind k, const char* what, const Room::Object& o, const std::string& text) {
    tell({k, what, r.id, o.x, o.y, 1, text});
  }
  void step(uint16_t held = 0) {
    keep_alive(g);
    g.step(InputFrame{held});
    note_sounds(g);
    if (++drawn % 8 == 0) g.render(fb);
  }
  const Enemy* of(int i) const {
    for (const Enemy& e : g.enemies())
      if (e.object == i && !e.gone && !e.is_effect()) return &e;
    return nullptr;
  }
  const Prop* prop(int i) const {
    for (const Prop& p : g.props())
      if (p.object == i) return &p;
    return nullptr;
  }
  // By the object, with everything else as at the start of a game.
  bool go(int i, int gap, bool all_open = false) {
    const Room::Object& o = r.objects[size_t(i)];
    int x = 0, y = 0;
    if (!place_by(r, o.x, o.y, gap, x, y)) { x = std::clamp(o.x, 16, r.pixel_width() - 16); y = std::clamp(o.y, 24, r.pixel_height() - 24); }
    set_down(g, room, x, y, all_open);
    if (!wait_free(g)) return false;
    return g.room_index() == room;
  }
  // Whether another object has the place in the original's list that i needs.
  bool waits(int i) const {
    const Room::Object& o = r.objects[size_t(i)];
    if (o.slot < 0) return false;
    for (size_t k = 0; k < r.objects.size(); ++k)
      if (int(k) != i && r.objects[k].slot == o.slot && g.object_alive(int(k))) return true;
    return false;
  }

  // Back on his feet, from whatever was done to him.
  void himself() {
    const auto free = [&] {
      const PlayerState s = g.player().state;
      return (s == PlayerState::Stand || s == PlayerState::Walk || s == PlayerState::Crouch || s == PlayerState::Jump || s == PlayerState::Fall) && !g.player().swing.active;
    };
    for (int k = 0; k < 200 && !free(); ++k) { g.clear_enemies(); step(); }
  }

  // Set down there and swinging: once he stands or falls there, since a
  // landing left over from where he was would end the swing at once.
  // Why a press gave no swing, by what he was at; for the report.
  std::map<std::string, int> no_swing;
  bool swing_at(int x, int y, bool left) {
    for (int k = 0; k < 3; ++k) {
      g.place_player(x, y);
      g.mutable_player().facing_left = left;
      g.mutable_player().invincible_timer = 60;
      step();
      const Player& p = g.player();
      if (k && (p.contact.ground ? p.state == PlayerState::Stand : p.state == PlayerState::Fall)) break;
    }
    g.place_player(x, g.player().contact.ground ? fx_floor(g.player().y) : y);
    g.mutable_player().facing_left = left;
    const PlayerState was = g.player().state;
    step(BTN_ATTACK);
    const Player& p = g.player();
    if (!p.swing.active)
      ++no_swing[std::string(player_state_name(was)) + " to " + player_state_name(p.state) + " " + std::to_string(p.sub) + (p.hit_pending ? " struck" : "") +
                 (p.input_lock_timer ? " buttons locked" : "") + (p.contact.ground ? " on the ground" : "") + (p.low_ceiling ? " low" : "") +
                 (body_fits(g.room(), x, y) ? "" : " in a wall") + (held(g) ? " held" : "") + (g.room_index() != room ? " in " + g.room().id : "")];
    return p.swing.active;
  }

  void enemy(int i, std::set<std::string>& struck, int& good) {
    const Room::Object& o = r.objects[size_t(i)];
    if (!go(i, 72)) { say(Finding::Missed, "enemies", o, o.name + ": a scene kept the test player from it"); return; }
    for (int k = 0; k < 60 && !of(i); ++k) step();
    if (!of(i)) {
      if (waits(i)) return;  // (it takes turns with another)
      say(g.object_alive(i) ? Finding::Look : Finding::Fault, "enemies", o, o.name + " doesn't appear");
      return;
    }
    const auto look = [&] {
      long long v = 0;
      for (const Enemy& e : g.enemies())
        if (e.object == i || (of(i) && e.tag && e.tag == of(i)->tag)) v = v * 31 + e.x + e.y * 7 + e.frame * 13 + e.step + e.rotate;
      return v;
    };
    const long long first = look();
    bool moved = false;
    for (int k = 0; k < 240 && of(i); ++k) { step(); moved |= look() != first; }
    // (Some sleep until he is close by; two are part of the furniture.)
    if (!moved && of(i)) {
      g.place_player(std::clamp(fx_floor(of(i)->x) - 30, 8, r.pixel_width() - 8), fx_floor(of(i)->y));
      for (int k = 0; k < 200 && !moved && of(i); ++k) { step(); moved |= look() != first; }
    }
    static const std::set<std::string> still{"red_eye_bust", "subwpn_container", "relic_container", "life_max_tank"};
    if (!moved && !still.count(o.name)) say(Finding::Look, "enemies", o, o.name + " never moves");
    const Enemy* e = of(i);
    if (e && e->max_hp > 0 && e->max_hp < 0x7FFF && struck.insert(o.name).second) {
      // With his own weapon.
      const uint32_t before = g.hits_landed();
      bool hit = false;
      for (int n = 0; n < 40 && !hit && of(i); ++n) {
        e = of(i);
        const int side = n % 2 ? 1 : -1;
        const int x = std::clamp(fx_floor(e->x) + side * (20 + n % 5 * 4), 8, r.pixel_width() - 8);
        const int y = std::clamp(fx_floor(e->y) + (n / 2 % 5 - 2) * 10, 24, r.pixel_height() - 30);
        himself();
        swing_at(x, y, side > 0);
        for (int k = 0; k < 22 && !hit; ++k) { step(); hit = g.hits_landed() != before || !of(i); }
      }
      if (!hit) say(Finding::Look, "enemies", o, o.name + " can't be struck with the sword");
    }
    bool beatable = false;
    for (int k = 0; k < 1500 && of(i); ++k) {
      beatable |= of(i)->max_hp > 0 && of(i)->max_hp < 0x7FFF;
      if (k % 40 == 0) g.beat_everything();
      if (k > 120 && !beatable) break;
      step();
    }
    // (What it leaves standing, a ball or a chair, is not it; a post stays
    // when its heads are gone, and a Blood Skeleton gets up again.)
    const bool alive = std::any_of(g.enemies().begin(), g.enemies().end(), [&](const Enemy& n) {
      return n.object == i && !n.gone && !n.defeated && !n.is_drop() && !n.is_effect() && n.max_hp > 0 && n.max_hp < 0x7FFF && n.hp != 0x7FFF && n.def_name == o.name;
    });
    if (alive && beatable && o.name != "blood_skeleton" && o.name != "fishhead_post") say(Finding::Look, "enemies", o, o.name + " is still there after a killing blow");
    ++good;
  }

  void item(int i, int& good) {
    const Room::Object& o = r.objects[size_t(i)];
    const bool relic = o.name == "relic_orb";
    const char* what = relic ? "relics" : "items";
    const std::string name = relic && o.params >= 0 && size_t(o.params) < g.items().relics.size() ? g.items().relics[size_t(o.params)].name
                             : relic ? "relic " + std::to_string(o.params) : "an item (" + std::to_string(o.params) + ")";
    g.set_relics(Relics{});
    if (!go(i, 40)) { say(Finding::Missed, what, o, name + ": a scene kept the test player from it"); return; }
    for (int k = 0; k < 60 && !of(i); ++k) step();
    if (!of(i)) {
      if (relic || !waits(i)) say(g.object_alive(i) ? Finding::Fault : Finding::Look, what, o, name + " doesn't appear");
      return;
    }
    for (int k = 0; k < 240 && of(i); ++k) {
      g.place_player(fx_floor(of(i)->x), fx_floor(of(i)->y) - 4);
      step();
    }
    if (of(i)) { say(Finding::Fault, what, o, name + " can't be picked up"); return; }
    if (relic && !g.relics().has(o.params)) { say(Finding::Fault, what, o, name + " isn't his after he took it"); return; }
    if (stays_gone(i)) ++good;
    else say(Finding::Fault, what, o, name + " is back after saving and loading");
  }

  bool stays_gone(int i) {
    SaveData s = g.make_save(), back;
    s.room = r.id;
    s.x = px(g);
    s.y = std::clamp(py(g), 24, r.pixel_height() - 40);
    std::string error;
    if (!save_from_text(save_to_text(s), back, error)) return false;
    g.apply_save(back);
    for (int k = 0; k < 40; ++k) step();
    const Enemy* e = of(i);
    return !e || (!e->is_drop() && e->def_name != "relic_orb");
  }

  std::string why() const {
    std::string t;
    for (const auto& [w, n] : no_swing) t += (t.empty() ? "; no swing: " : ", ") + std::to_string(n) + "x " + w;
    return t.substr(0, 300);
  }
  void breakable(int i, int& good) {
    const Room::Object& o = r.objects[size_t(i)];
    if (o.name == "candle_table" && (o.params & 0x600)) return;  // a picture only
    if (!go(i, 32)) { say(Finding::Missed, "breakables", o, "a scene kept the test player from it"); return; }
    Relics cube = g.relics();
    cube.obtain(10);
    g.set_relics(cube);
    for (int k = 0; k < 40 && !prop(i); ++k) step();
    if (!prop(i)) { if (!waits(i)) say(Finding::Fault, "breakables", o, o.name + " doesn't appear"); return; }
    const int prize = g.prize_of(r.stage, o);
    bool broken = false, gave = false;
    int swings = 0, near_x = 999, near_y = 999;  // for the report: how close his sword came
    Rect box;
    no_swing.clear();
    bool met = false;  // his sword's box over its own
    // (Beside it may be out of the room: he is brought back then, whole candle and all.)
    const auto back = [&] {
      if (g.room_index() == room && !g.in_room_transition()) return true;
      if (!go(i, 32)) return false;
      g.set_relics(cube);
      for (int k = 0; k < 40 && !prop(i); ++k) step();
      return prop(i) != nullptr;
    };
    for (int n = 0; n < 36 && !broken; ++n) {
      if (!back() || !prop(i)) break;
      box = prop(i)->hitbox();
      const int side = n % 2 ? 1 : -1;
      const int x = std::clamp(o.x + side * (24 + n % 3 * 6), 6, r.pixel_width() - 6);
      const int y = std::clamp(box.y + box.h / 2 + (n / 2 % 6 - 2) * 9, 24, r.pixel_height() - 30);
      g.clear_enemies();
      himself();
      if (!body_fits(r, x, y)) continue;
      swings += swing_at(x, y, side > 0);
      if (g.room_index() != room || g.in_room_transition() || !prop(i)) continue;
      for (int k = 0; k < 24 && !broken; ++k) {
        step();
        if (g.room_index() != room || g.in_room_transition()) break;
        broken = !prop(i) || prop(i)->broken;
        if (const Rect a = g.player().attack_box(); !a.empty()) {
          met |= overlaps(a, box);
          near_x = std::min(near_x, std::max({0, a.x - (box.x + box.w), box.x - (a.x + a.w)}));
          near_y = std::min(near_y, std::max({0, a.y - (box.y + box.h), box.y - (a.y + a.h)}));
        }
      }
    }
    // Not from beside it: from where he can get to by himself.
    Walks::Answer gets = Walks::Yes;
    if (!broken) {
      const Walks w(g, room);
      gets = w.near(o.x, box.y + box.h / 2, 52, 44);
      go(i, 32);
      g.set_relics(cube);
      for (int k = 0; k < 40 && !prop(i); ++k) step();
      for (const auto& [x, y] : w.places(o.x, box.y + box.h / 2, 52, 44, 60)) {
        if (broken || !back() || !prop(i)) break;
        g.clear_enemies();
        himself();
        swings += swing_at(x, y, o.x < x);
        for (int k = 0; k < 24 && !broken && g.room_index() == room; ++k) { step(); broken = !prop(i) || prop(i)->broken; }
      }
    }
    if (!broken) { say(gets == Walks::Yes ? Finding::Fault : Finding::Look, "breakables", o, o.name + (gets == Walks::Yes ? "" : gets == Walks::No ? " (he finds no way to it)" : " (not known whether he gets to it)") + " can't be broken with the sword (kind " + std::to_string(o.params >> 12) + ", its box " + std::to_string(box.x - o.x) + "," +
        std::to_string(box.y - o.y) + " " + std::to_string(box.w) + "x" + std::to_string(box.h) + ", " + std::to_string(swings) + " swings, nearest " + std::to_string(near_x) + "," +
        std::to_string(near_y) + ", he is " + player_state_name(g.player().state) + " with " + std::to_string(g.status().equipment[0]) + (met ? ", the sword over it" : "") + why() + ")"); return; }
    // (It may come a moment later, or be his already.)
    const auto worth = [&] { return g.status().gold + g.status().hearts + int(g.make_save().taken.size()); };
    const int had = worth();
    for (int k = 0; k < 60 && !gave; ++k) {
      for (const Enemy& e : g.enemies()) gave |= e.is_drop();
      gave |= worth() != had;
      if (!gave) step();
    }
    if (prize >= 0 || (o.name == "breakable" && (o.params >> 12) == 0 && (o.params & 0xFFF) != prize::DUMMY)) {
      if (!gave) { say(Finding::Look, "breakables", o, o.name + " gives nothing, though it should hold something (kind " + std::to_string(o.params >> 12) + ", prize " + std::to_string(prize) + ")"); return; }
      if (prize >= 0) {
        int lx = 0, ly = 0;
        for (int k = 0; k < 300 && of(i); ++k) { lx = fx_floor(of(i)->x); ly = fx_floor(of(i)->y); g.place_player(lx, ly - 4); step(); }
        const std::string at = " (it was last at " + std::to_string(lx) + "," + std::to_string(ly) + ", he in " + g.room().id + " at " + std::to_string(px(g)) + "," + std::to_string(py(g)) + ")";
        if (of(i) && g.room_index() != room) { say(Finding::Look, "breakables", o, "what it held led out of the room" + at); return; }
        if (of(i)) { say(Finding::Fault, "breakables", o, "what it held can't be picked up" + at); return; }
        if (g.room_index() != room || !g.prize_given(prize)) { say(Finding::Look, "breakables", o, "what it held went before he had it" + at); return; }
        // Broken again after a load: nothing the second time.
        stays_gone(i);
        if (!g.prize_given(prize)) { say(Finding::Fault, "breakables", o, "what it held is there again after saving and loading"); return; }
      }
    }
    ++good;
  }

  void save_room() {
    set_down(g, room, SaveCoffin::kCentreX, SaveCoffin::kRoomY, false);
    for (int k = 0; k < 400 && !(g.player().contact.ground && g.player().state == PlayerState::Stand); ++k) step();
    if (g.save_coffin().nightmare()) return;
    bool started = false, over = false;
    for (int k = 0; k < 1500 && !over; ++k) {
      step(k % 30 >= 3 ? 0 : !started ? BTN_UP : g.save_coffin().step() == SaveCoffin::Result ? BTN_JUMP : 0);
      started |= g.save_coffin().step() > SaveCoffin::WalkIn && g.save_coffin().step() < SaveCoffin::Spent;
      // (With no file to save in it says so, and lets him go another way.)
      over = started && (g.save_coffin().step() == SaveCoffin::Spent || g.save_coffin().step() == SaveCoffin::Idle);
    }
    if (over) tell({Finding::Done, "save rooms", r.id, 0, 0, 1, ""});
    else tell({Finding::Fault, "save rooms", r.id, 128, 152, 1, started ? "the coffin never lets him go" : "nothing happens when he presses up in the middle"});
  }

  void warp_room(const Room::Object& o) {
    set_down(g, room, 128, std::clamp(o.y, 40, r.pixel_height() - 60), true);
    for (int k = 0; k < 400; ++k) step();
    const uint32_t before = g.room_changes();
    for (int k = 0; k < 900 && g.room_changes() == before; ++k) step(k % 60 < 3 ? BTN_UP : 0);
    if (g.room_changes() == before) say(Finding::Fault, "warp rooms", o, "pressing up on the dais doesn't take him to the next one");
    else if (g.room().stage != r.stage) say(Finding::Fault, "warp rooms", o, "the dais takes him to " + g.room().id);
    else tell({Finding::Done, "warp rooms", r.id, 0, 0, 1, ""});
  }

  void library(const Room::Object& o) {
    // In by the door and up to the desk, and buy: until gold is spent.
    set_down(g, room, r.pixel_width() - 12, 135, true);
    g.mutable_status().gold = 900000;
    bool open = false;
    for (int k = 0; k < 6000 && g.status().gold == 900000 && g.room_index() == room; ++k) {
      open |= g.librarian().shop.step() != LibrarianShop::S_NONE;
      const bool talk = held(g) || g.librarian().locked;
      step(talk ? (k % 24 < 2 ? BTN_JUMP : 0) : px(g) < o.x ? BTN_RIGHT : BTN_LEFT);
    }
    if (g.status().gold < 900000) {
      tell({Finding::Done, "shop", r.id, 0, 0, 1, ""});
      // Out of it again, and out of the room.
      for (int k = 0; k < 6000 && g.room_index() == room && !g.in_room_transition(); ++k) {
        const bool busy = g.librarian().locked || g.librarian().shop.step() != LibrarianShop::S_NONE;
        step(uint16_t(busy ? (k % 24 < 2 ? BTN_BACKDASH : 0) : BTN_RIGHT | (k % 48 < 20 ? BTN_JUMP : 0)));  // (up the steps to the door)
      }
      if (g.room_index() == room && !g.in_room_transition()) say(Finding::Fault, "shop", o, "after buying he can't leave the librarian's room (he is at " + std::to_string(px(g)) + "," + std::to_string(py(g)) + ")");
    }
    else say(open ? Finding::Look : Finding::Missed, "shop", o, open ? "the shop opened, but the test player bought nothing" : "the test player couldn't get the shop to open");
  }
};

}  // namespace

void check_things(Game& g, int room, const Speed& speed, const Tell& tell) {
  start_fresh(g);
  g.set_debug_overlay(false);
  const Room r = g.world_room(room);
  Things t{g, tell, room, r, Framebuffer(g.view_width(), SCREEN_H)};
  std::set<std::string> struck;
  int enemies = 0, items = 0, relics = 0, breakables = 0, plain = 0;
  for (size_t k = 0; k < r.objects.size(); ++k) {
    const Room::Object& o = r.objects[k];
    if (o.mode == 0x8000) continue;
    const int i = int(k);
    if (o.name == "relic_orb") t.item(i, relics);
    else if (o.name == "persistent_item_drop") t.item(i, items);
    else if (o.name == "breakable" || o.name == "candle_table") {
      // (Candles are all alike: in the first pass every fourth.)
      if (speed.quick && (o.params >> 12) == 0 && plain++ % 4) continue;
      t.breakable(i, breakables);
    } else if (g.enemy_defs().count(o.name)) t.enemy(i, struck, enemies);
    else if (o.name == "warp") t.warp_room(o);
    else if (o.name == "librarian_chair") t.library(o);
    else {
      // Everything else only has to be known: unknown_objects() tells.
      t.go(i, 24);
      for (int n = 0; n < 60; ++n) t.step();
    }
  }
  // Enemies a pack puts in by hand.
  for (const Room::EnemySpawn& e : r.enemies) {
    const Room::Object at{e.kind, e.x, e.y, e.params, -1, 0};
    int x = e.x, y = e.y;
    place_by(r, e.x, e.y, 72, x, y);
    set_down(g, room, x, y, false);
    const auto find = [&]() -> const Enemy* {
      for (const Enemy& n : g.enemies())
        if (!n.gone && (n.def_name == e.kind || n.def_name.empty()) && std::abs(fx_floor(n.x) - e.x) < 200 && !n.is_effect() && !n.is_drop()) return &n;
      return nullptr;
    };
    for (int k = 0; k < 20 && !find(); ++k) t.step();
    if (!find()) { t.say(Finding::Fault, "enemies", at, e.kind + " doesn't appear"); continue; }
    for (int k = 0; k < 120; ++k) t.step();
    const bool beatable = find() && find()->max_hp > 0 && find()->max_hp < 0x7FFF;
    for (int k = 0; k < 900 && beatable && find(); ++k) {
      if (k % 40 == 0) g.beat_everything();
      t.step();
    }
    if (beatable && find()) t.say(Finding::Look, "enemies", at, e.kind + " is still there after a killing blow");
    ++enemies;
  }
  if (r.save_room) t.save_room();
  if (enemies) tell({Finding::Done, "enemies", r.id, 0, 0, enemies, ""});
  if (items) tell({Finding::Done, "items", r.id, 0, 0, items, ""});
  if (relics) tell({Finding::Done, "relics", r.id, 0, 0, relics, ""});
  if (breakables) tell({Finding::Done, "breakables", r.id, 0, 0, breakables, ""});
}

void check_talks(Game& g, int room, const Speed& speed, const Tell& tell) {
  start_fresh(g);
  const Room r = g.world_room(room);
  std::vector<int> sides;
  for (const Opening& o : openings(r)) if (o.dir_x && leads_on(g, r, o) && Reach::known().here(room, o.dir_x < 0 ? 8 : r.pixel_width() - 8, (o.from + o.to) / 2)) sides.push_back(o.dir_x * 100000 + std::max(o.to - 26, o.from + 24));
  int good = 0;
  for (const int side : sides) {
    const bool left = side < 0;
    const int x = left ? 12 : r.pixel_width() - 12, y = left ? side + 100000 : side - 100000;
    const uint16_t inward = left ? BTN_RIGHT : BTN_LEFT;  // some talks wait for him to walk in
    std::string bad;
    // -1: Start is never pressed. A door walks him in, and is no talk.
    for (const int press : speed.quick ? std::vector<int>{-1, 40} : std::vector<int>{-1, 5, 20, 40, 90, 200, 400, 700, 1200, 2000, 3500}) {
      if (!set_down(g, room, x, y, false) || g.librarian().here) break;
      const auto talks = [&] { return g.dialogue().active || g.maria_scene().active() || g.clock_meeting().active() || g.hip_meeting().active() || g.chapel_meeting().active() || g.richter_scene().active(); };
      int k = 0;
      for (; k < 60 && !talks() && g.room_index() == room; ++k) { keep_alive(g); g.step(InputFrame{}); }
      if (!talks()) break;
      int free = 0;
      for (k = 0; k < 18000 && free < 30 && !g.ending() && !g.front_end_active(); ++k) {
        keep_alive(g);
        g.step(InputFrame{uint16_t(k == press || (g.paused() && k % 40 == 0) ? BTN_START : inward)});
        free = held(g) ? 0 : free + 1;
      }
      if (free >= 30) { ++good; continue; }
      bad += (bad.empty() ? "" : "; ") + (press < 0 ? std::string("without Start") : "with Start at frame " + std::to_string(press)) + ": " + held_by(g);
      if (press < 0 || bad.size() > 900) break;
    }
    if (!bad.empty()) tell({Finding::Fault, "talks", r.id, x, y, 1, "the talk that begins here never lets him go (five minutes): " + bad + "; one comes here " + Reach::known().how(g, room, left ? 8 : r.pixel_width() - 8, y)});
  }
  if (good) tell({Finding::Done, "talks", r.id, 0, 0, good, ""});
}

void check_same_twice(Game& g, int room, const Tell& tell) {
  uint64_t end[2] = {};
  start_fresh(g);
  const Room r = g.world_room(room);
  uint64_t seen[2][400] = {};
  std::vector<std::pair<const char*, uint64_t>> parts[2][400];
  std::vector<std::string> who[2];  // each frame's enemies, to name the one that parts
  const auto all_of_them = [&] {
    std::string t;
    for (const Enemy& n : g.enemies())
      t += (n.def_name.empty() ? "a thing of kind " + std::to_string(int(n.kind)) : n.def_name) + " at " + std::to_string(fx_floor(n.x)) + "," + std::to_string(fx_floor(n.y)) + " step " + std::to_string(n.step) + "." +
           std::to_string(n.step_s) + " timer " + std::to_string(n.timer) + " frame " + std::to_string(n.frame) + " hp " + std::to_string(n.hp) + " item " + std::to_string(n.item) + " pose " + std::to_string(n.pose) + "." + std::to_string(n.pose_timer) +
           " palette " + std::to_string(n.palette) + " flash " + std::to_string(int(n.flash)) + " stun " + std::to_string(int(n.stun)) + " flags " + std::to_string(n.flags) + " tall " + std::to_string(int(n.half_h)) + " to the hair " + std::to_string(n.x) + "," + std::to_string(n.y) + (n.defeated ? " beaten" : "") + "\n";
    return t;
  };
  for (int go = 0; go < 2; ++go) {
    uint64_t& e = end[go];
    set_down(g, room, r.spawn_tx * 16 + 8, r.spawn_ty * 16 + 8, false);
    uint32_t dice = 77;
    uint16_t held = 0;
    for (int k = 0; k < 400; ++k) {
      if (k % 12 == 0) {
        dice = dice * 1664525u + 1013904223u;
        held = uint16_t((dice >> 16) & (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN | BTN_JUMP | BTN_ATTACK));
      }
      g.step(InputFrame{held});
      seen[go][k] = g.state_hash(&parts[go][k]);
      who[go].push_back(all_of_them());
      e = e * 1099511628211ull ^ seen[go][k];
    }
  }
  if (end[0] == end[1]) tell({Finding::Done, "same twice", g.world_room(room).id, 0, 0, 1, ""});
  else {
    const size_t at = size_t(std::mismatch(seen[0], seen[0] + 400, seen[1]).first - seen[0]);
    std::string what;
    for (size_t n = 0; what.empty() && at < 400 && n < parts[0][at].size() && n < parts[1][at].size(); ++n)
      if (parts[0][at][n].second != parts[1][at][n].second) what = parts[0][at][n].first;
    if (what == "enemies") {
      std::istringstream a(who[0][at]), b(who[1][at]);
      std::string x, y;
      do { x = y = ""; std::getline(a, x); std::getline(b, y); } while (x == y && !x.empty());
      what += ": " + (x == y ? "alike to look at" : (x.empty() ? "none" : x) + ", then " + (y.empty() ? "none" : y));
    }
    tell({Finding::Fault, "same twice", g.world_room(room).id, 0, 0, 1, "the same buttons played twice don't give the same game (from frame " + std::to_string(at) + " on, first in: " + what + ")"});
  }
}

}  // namespace rq::play
