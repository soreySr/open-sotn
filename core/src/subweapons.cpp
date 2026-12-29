// Sub-weapons; see subweapons.h.
#include "requiem/subweapons.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace {

using Kind = SubShot::Kind;

bool solid_at(const Room& room, int x, int y, uint32_t bits) { return classify(room, x, y).effects & bits; }

// The vial over a floor (its middle in it, open space above): set on its surface.
bool rests(const Room& room, SubShot& s) {
  const int x = fx_floor(s.x), y = fx_floor(s.y);
  const Collider at = classify(room, x, y);
  if (!(at.effects & fx_bits::SOLID)) return false;
  int top = y + at.top;
  if (const Collider over = classify(room, x, top - 1); over.effects & fx_bits::SOLID) {
    if (!(over.effects & fx_bits::FLOOR_SLOPE)) return false;  // deep inside a wall
    top += over.top - 1;
  }
  s.y = fx_from_int(top);
  return true;
}
// Against a wall ahead, looked for a little above its middle: set beside it.
bool meets_wall(const Room& room, SubShot& s) {
  const int ahead = s.vx < 0 ? -4 : 4;
  const Collider at = classify(room, fx_floor(s.x) + ahead, fx_floor(s.y) - 7);
  if (!(at.effects & fx_bits::SIDE)) return false;
  s.x = fx_from_int(fx_floor(s.x) + (ahead > 0 ? at.left - 1 : at.right + 1));
  return true;
}

}  // namespace

bool load_subweapon_table(const std::string& path, SubweaponTable& out, std::string& error) {
  std::ifstream f(path);
  if (!f) { error = "can't open " + path; return false; }
  SubweaponTable t;
  std::string line;
  int n_read = 0;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    std::string word, element;
    int n = 0;
    if (line.compare(0, 6, "spell ") == 0) {
      SpellDef sp;
      if (!(in >> word >> n >> sp.attack >> sp.mp >> element >> sp.invincible >> sp.stun >> sp.hitbox_state >>
            sp.hit_effect) || n < 0 || n >= int(t.spells.size())) {
        error = path + ": bad line: " + line;
        return false;
      }
      sp.element = int(std::stoul(element, nullptr, 0));
      t.spells[size_t(n)] = sp;
      t.spells_loaded = true;
      continue;
    }
    SubweaponDef d;
    if (!(in >> word >> n >> d.attack >> d.hearts >> element >> d.chain >> d.invincible >> d.stun >> d.anim >>
          d.blueprint >> d.hit_effect >> d.crash) || word != "sub" || n < 0 || n >= int(t.defs.size())) {
      error = path + ": bad line: " + line;
      return false;
    }
    d.element = int(std::stoul(element, nullptr, 0));
    t.defs[size_t(n)] = d;
    ++n_read;
  }
  t.loaded = n_read > 0;
  out = t;
  return t.loaded;
}

int Subweapons::out(int weapon) const {
  int n = 0;
  for (const SubShot& s : shots) {
    if (!s.alive || s.weapon != weapon) continue;
    if (s.kind == Kind::Dagger || s.kind == Kind::HolyWater || s.kind == Kind::Stopwatch) ++n;
  }
  return n;
}

// The number the fewest pieces have, for a new one.
int Subweapons::free_slot(const std::vector<SubShot>& made) const {
  std::array<int, 4> held = held_by_others;
  for (const auto* list : {&shots, &made})
    for (const SubShot& s : *list)
      if (s.alive && s.slot >= FIRST_SLOT) ++held[size_t(s.slot - FIRST_SLOT)];
  return FIRST_SLOT + int(std::min_element(held.begin(), held.end()) - held.begin());
}

bool Subweapons::throw_from(int weapon, const Player& p, uint32_t& next_id) {
  SubShot s;
  s.weapon = weapon;
  s.facing_left = p.facing_left;
  s.x = p.x;
  s.y = p.y;
  s.id = ++next_id;
  const int dir = p.facing_left ? -1 : 1;
  switch (weapon) {
    case subweapon::DAGGER:
      s.kind = Kind::Dagger;
      if (p.state != PlayerState::Crouch) s.y -= fx_from_int(9);
      s.vx = FX(8.0) * dir;
      s.can_hit = true;
      sounds.push_back(sfx::WEAPON_SWISH_C);
      break;
    case subweapon::HOLY_WATER:
      s.kind = Kind::HolyWater;
      s.y += fx_from_int(8);
      s.vx = FX(1.25) * dir;
      s.vy = -FX(3.125);
      s.z = 0x94 - 2;
      s.can_hit = true;
      break;
    case subweapon::STOPWATCH:
      if (time_stop > 0) return false;  // already stopped
      s.kind = Kind::Stopwatch;
      s.y -= fx_from_int(16);
      s.step = 1;
      s.lift = 0;
      time_stop = 1;
      sounds.push_back(sfx::UI_ALERT_TINK);
      {
        SubShot ring;
        ring.kind = Kind::Ring;
        ring.weapon = weapon;
        ring.x = s.x;
        ring.y = s.y;
        shots.push_back(ring);
      }
      break;
    default:
      return false;
  }
  if (s.can_hit) s.slot = free_slot({});
  shots.push_back(s);
  return true;
}

void Subweapons::update(const Room& room, const Player& p, int cam_x, int cam_y, int view_w,
                        const std::function<int()>& random, uint32_t& next_id) {
  sounds.clear();
  sparks.clear();
  std::vector<SubShot> made;
  for (SubShot& s : shots) {
    if (!s.alive) continue;
    ++s.age;
    const int dir = s.facing_left ? -1 : 1;
    switch (s.kind) {
      case Kind::Dagger:
        if (s.step == 0) {  // flying: eight 1 px steps, each looking 8 px ahead
          if (s.hit_something) { s.can_hit = false; s.step = 3; s.timer = 4; break; }
          for (int k = 0; k < 8; ++k) {
            const int ahead = fx_floor(s.x) + 8 * dir, y = fx_floor(s.y);
            if (solid_at(room, ahead, y, fx_bits::SIDE)) {
              s.vx = -(s.vx >> 3);
              s.vy = -FX(2.5);
              s.timer = 64;
              s.step = 2;
              s.can_hit = false;
              sparks.push_back({maker::SPARKS, 0, fx_from_int(ahead), s.y});
              sounds.push_back(sfx::UI_SUBWEAPON_TINK);
              break;
            }
            s.x += fx_from_int(dir);
          }
          // Off the screen: gone.
          const int sx = fx_floor(s.x) - cam_x;
          if (sx < -32 || sx > view_w + 32) s.alive = false;
        } else if (s.step == 2) {  // tumbling back
          s.x += s.vx;
          s.y += s.vy;
          s.vy += FX(0.125);
          s.rotate += s.facing_left ? 0x80 : -0x80;
          if (s.timer < 32) s.shade = std::max(0, 0x60 * s.timer / 32);
          if (--s.timer <= 0) s.alive = false;
        } else if (s.step == 3) {  // hit something: gone after 4 frames
          if (--s.timer <= 0) s.alive = false;
        }
        break;
      case Kind::HolyWater:
        if (s.step == 0) {
          s.y += s.vy;
          if (s.vy < FX(4)) s.vy += FX(28.0 / 128);
          const bool landed = rests(room, s);
          s.x += s.vx;
          if (meets_wall(room, s) || landed) {
            sounds.push_back(sfx::ALU_HOLY_WATER_ATTACK);
            s.step = 1;
            s.timer = 16;
            // The glass: eight shards and eight drops of colour.
            for (int k = 0; k < 16; ++k) {
              SubShot g;
              g.kind = k < 8 ? Kind::Shard : Kind::Drop;
              g.weapon = s.weapon;
              g.x = s.x;
              g.y = s.y;
              g.vx = ((random() & 0x3F) + 0x40) * 0x100 * ((k & 1) ? 1 : -1);  // 0.25-0.5 px
              g.vy = -FX(2.5) - (random() << 7);
              g.timer = 20;
              g.cell = k & 3;
              g.r = 0x30 + (random() & 0xF);
              g.g = 0x30 + (random() & 0x1F);
              g.b = 0x80 + (random() & 0x7F);
              made.push_back(g);
            }
          }
          const int sx = fx_floor(s.x) - cam_x, sy = fx_floor(s.y) - cam_y;
          if (sx < -64 || sx > view_w + 64 || sy > 300) s.alive = false;
        } else {
          if ((s.timer & 3) == 0 && s.timer > 0) {  // a flame every 4 frames
            SubShot fl;
            fl.kind = Kind::Flame;
            fl.weapon = s.weapon;
            fl.x = s.x;
            fl.y = s.y;
            fl.facing_left = s.facing_left;
            fl.timer = 80;
            fl.base = (random() & 0xF) + 0x12;
            fl.r = 0x40 + (random() & 0x1F);
            fl.g = 0x80 + (random() & 0x1F);
            fl.b = 0x60 + (random() & 0x1F);
            fl.id = ++next_id;
            fl.slot = free_slot(made);
            fl.z = 0x94 + 2;
            made.push_back(fl);
          }
          if (--s.timer < -4) s.alive = false;
        }
        break;
      case Kind::Flame: {
        const int left = s.timer--;
        if (s.timer < 17) { s.alive = false; break; }
        const int angle = (left - 0x10) * 64 + 0xC00;
        s.height = (isin(angle) >> 8) + s.base;
        s.sway += 0x180;
        s.cell = (s.age >> 2) & 7;
        if (s.timer < 41) {
          s.r = std::max(16, s.r - 5);
          s.g = std::max(16, s.g - 5);
          s.b = std::max(16, s.b - 5);
        }
        s.can_hit = (left & 3) == 0;
        const int h = s.height;
        s.box = Rect{fx_floor(s.x) - 4, fx_floor(s.y) - h, 8, h};
        break;
      }
      case Kind::Shard:
      case Kind::Drop:
        s.x += s.vx;
        s.y += s.vy;
        s.vy += FX(36.0 / 128);
        if (--s.timer <= 0) s.alive = false;
        break;
      case Kind::Stopwatch: {
        // Floats to 8 px beside him and 16 + lift above: 1/12 of the gap a
        // frame across, 1/4 up and down.
        const fx tx = p.x + fx_from_int(p.facing_left ? 8 : -8), ty = p.y - fx_from_int(16) - (s.lift << 12);
        s.x += (tx - s.x) / 12;
        s.y += (ty - s.y) / 4;
        if (std::abs(fx_floor(tx - s.x)) < 2) s.facing_left = p.facing_left;
        switch (s.step) {
          case 1:  // rises (1.5 a frame, to 26)
            s.lift += 24;
            if (s.lift >= 26 * 16) { s.lift = 26 * 16; s.step = 2; }
            break;
          case 2:  // and settles (1 a frame, to 16)
            s.lift -= 16;
            if (s.lift <= 16 * 16) { s.lift = 16 * 16; s.step = 3; s.count = 5; s.timer = 0; sounds.push_back(sfx::STOPWATCH_TICK); }
            break;
          case 3:  // counts down, 81 frames a number
            s.rotate += 0x40;
            if (++s.timer > 80) {
              s.timer = 0;
              --s.count;
              if (s.count >= 0) sounds.push_back(sfx::STOPWATCH_TICK);
              else { s.step = 4; s.timer = 0; }
            }
            break;
          case 4:  // lets go
            s.x += fx_from_int(6 * (s.facing_left ? -1 : 1));
            s.step = 5;
            s.timer = 0;
            break;
          case 5:
            if (++s.timer >= 4) { s.shade = 255; sounds.push_back(sfx::UI_SUBWEAPON_TINK); s.step = 6; s.timer = 0; }
            break;
          case 6:
            if (++s.timer > 14) { s.step = 7; sparks.push_back({maker::SPLASH, 14, s.x, s.y}); }
            break;
          case 7:
            time_stop = 0;
            s.alive = false;
            break;
        }
        if (s.alive && time_stop > 0) ++time_stop;
        break;
      }
      case Kind::Ring:
        if (++s.timer > 30) s.alive = false;
        break;
    }
    if (s.can_hit && (s.kind == Kind::Dagger)) {
      const int cx = fx_floor(s.x) + 4 * dir;
      s.box = Rect{cx - 4, fx_floor(s.y) - 2, 8, 4};
    } else if (s.can_hit && s.kind == Kind::HolyWater) {
      s.box = Rect{fx_floor(s.x) - 4, fx_floor(s.y) - 4, 8, 8};
    } else if (s.kind != Kind::Flame || !s.can_hit) {
      s.box = Rect{};
    }
    s.hit_something = false;
  }
  for (SubShot& m : made) shots.push_back(m);
  shots.erase(std::remove_if(shots.begin(), shots.end(), [](const SubShot& s) { return !s.alive; }), shots.end());
}

uint32_t Subweapons::hash() const {
  uint32_t h = 2166136261u ^ uint32_t(time_stop);
  auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
  for (const SubShot& s : shots) {
    mix(uint32_t(s.kind) | uint32_t(s.step) << 8 | uint32_t(s.timer) << 16);
    mix(uint32_t(s.x)); mix(uint32_t(s.y));
  }
  return h;
}

}  // namespace rq
