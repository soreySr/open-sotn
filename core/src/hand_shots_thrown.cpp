// The thrown weapons (hand_shots.h): stars, knives, boomerangs, bombs,
// vials, coins, pentagrams, and the blades that leave the hand. After
// sotn-decomp's src/weapon/w_012 to w_022 and w_040 to w_047 for the rules;
// the code is ours.
#include "hand_shots_internal.h"

namespace rq::shots {

void at_hand(HandShot& s, const HandContext& c, int up, int standing) {
  const Player& p = *c.player;
  const Rect body = p.hurtbox();
  s.left = p.facing_left;
  s.x = body.empty() ? p.x : fx_from_int(body.x + body.w / 2);
  const int y = body.empty() ? fx_floor(p.y) : body.y + body.h / 2;
  s.y = fx_from_int(y - up - (p.state == PlayerState::Crouch ? 0 : standing));
}

bool caught(const HandShot& s, const HandContext& c, int w, int h) {
  const Rect body = c.player->hurtbox();
  if (body.empty()) return false;
  const int dx = std::abs(body.x + body.w / 2 - px(s)), dy = std::abs(body.y + body.h / 2 - py(s));
  return dx < (body.w / 2 + w) / 2 && dy < (body.h / 2 + h) / 2;
}

void home_to_him(HandShot& s, const HandContext& c, int limit, fx speed) {
  const Rect body = c.player->hurtbox();
  const int x = body.empty() ? fx_floor(c.player->x) : body.x + body.w / 2;
  const int y = body.empty() ? fx_floor(c.player->y) : body.y + body.h / 2;
  s.angle = turn_to(s.angle, angle_to(s, x, y), limit);
  aim(s, s.angle, speed);
  move(s);
}

int toss(HandShot& s, const HandContext& c, int across, int above, int below) {
  int hit = 0;
  const int side = s.vx < 0 ? -across : across;
  if (solid(c, px(s), py(s) + below) && s.vy > 0) {
    for (int i = 0; i < 16 && solid(c, px(s), py(s) + below - 1); ++i) s.y -= fx_from_int(1);
    hit |= HIT_FLOOR;
  }
  if (s.vx && wall(c, px(s) + side, py(s))) {
    for (int i = 0; i < 16 && wall(c, px(s) + side, py(s)); ++i) s.x += fx_from_int(side < 0 ? 1 : -1);
    s.vx = -s.vx / 2;
    hit |= HIT_WALL;
  }
  if (s.vy < 0 && solid(c, px(s), py(s) - above)) {
    for (int i = 0; i < 16 && solid(c, px(s), py(s) - above); ++i) s.y += fx_from_int(1);
    s.vy = FX(1);
    s.vx /= 2;
    hit |= HIT_CEILING;
  }
  return hit;
}

HandShot& piece(HandShots& all, HandContext& c, ShotKind kind, int item, int hand) {
  HandShot& s = all.add(kind, c);
  s.item = item;
  s.hand = hand;
  s.stats = c.item_stats(item, hand);
  return s;
}

HandShot& child(HandShots& all, HandContext& c, const HandShot& from, ShotKind kind) {
  HandShot& s = all.add(kind, c);
  s.loose = true;
  s.item = from.item;
  s.hand = from.hand;
  s.stats = from.stats;
  s.left = from.left;
  s.x = from.x;
  s.y = from.y;
  return s;
}

namespace {

const GameTable<int16_t> kStarFrames("weapon.star_frames", 4);
const GameTable<uint16_t> kStarFlame("weapon.star_flame", 30);
const GameTable<int16_t> kTntX("weapon.tnt_dir_x", 16), kTntY("weapon.tnt_dir_y", 16);
const GameTable<uint16_t> kTntBlast("weapon.tnt_blast", 30);
const GameTable<uint16_t> kBoomerangFlame("weapon.boomerang_flame", 30);
const GameTable<int16_t> kHeavenPalettes("weapon.heaven_palettes", 14);
const GameTable<uint8_t> kShards("weapon.pentagram_triangles", 144);
const GameTable<uint16_t> kBatIn("weapon.bat_pentagram_in", 30), kBatOn("weapon.bat_pentagram", 28),
    kBatBurst("weapon.bat_pentagram_burst", 6), kBuffalo("weapon.buffalo_star", 14);
const GameTable<uint16_t> kCoinSpin("weapon.coin_spin", 10), kCoinFall("weapon.coin_fall", 50),
    kCoinHeads("weapon.coin_heads", 8), kCoinTails("weapon.coin_tails", 8), kCoinFlash("weapon.coin_flash", 26),
    kFeather("weapon.coin_feather", 66), kFeather2("weapon.coin_feather2", 4);
const GameTable<int8_t> kCoinBoxes("weapon.coin_boxes", 48);
const GameTable<uint16_t> kAngelPalettes("weapon.angel_palettes", 6);
const GameTable<uint8_t> kAngelUv("weapon.angel_uv", 192);
const GameTable<int32_t> kAngelWaves("weapon.angel_waves", 24);
const GameTable<uint16_t> kMissileHit("weapon.missile_hit", 14), kMissileCircle("weapon.missile_circle", 66),
    kMissile("weapon.missile", 4);
const GameTable<uint16_t> kGhoulFly("weapon.vial_ghoul_fly", 18), kGhoulAttack("weapon.vial_ghoul_attack", 56),
    kGhoulShot("weapon.vial_ghoul_shot", 18), kGhoulPuff("weapon.vial_ghoul_puff", 20),
    kGhoulEnd("weapon.vial_ghoul_end", 28);
const GameTable<int8_t> kGhoulBoxes("weapon.vial_ghoul_boxes", 24);
const GameTable<uint16_t> kVialBat("weapon.vial_bat", 28), kVialBatPuff("weapon.vial_bat_puff", 20);
const GameTable<int8_t> kVialBatBoxes("weapon.vial_bat_boxes", 48);
const GameTable<int32_t> kVialBatVx("weapon.vial_bat_vx", 4), kVialBatVy("weapon.vial_bat_vy", 3);
const GameTable<int32_t> kVialSkelVx("weapon.vial_skel_vx", 4), kSkelShotVx("weapon.vial_skel_shot_vx", 3),
    kSkelShotVy("weapon.vial_skel_shot_vy", 3);
const GameTable<uint16_t> kSkelRise("weapon.vial_skel_rise", 14), kSkelAttack("weapon.vial_skel_attack", 50),
    kSkelPuff("weapon.vial_skel_puff", 20), kSkelBottle("weapon.vial_skel_bottle", 4),
    kSkelShot("weapon.vial_skel_shot", 4), kSkelEnd("weapon.vial_skel_end", 16), kSkelBurst("weapon.vial_skel_burst", 30);
const GameTable<int8_t> kSkelBoxes("weapon.vial_skel_boxes", 24);
const GameTable<int16_t> kDynamiteDirs("weapon.dynamite_dir_x", 32);
const GameTable<uint16_t> kDynamiteBlast("weapon.dynamite_blast", 16);
const GameTable<int16_t> kHolbein("weapon.holbein_slashes", 91);

// The box a list's pose names, from the file's own list of {x, y, w, h}.
void boxed(HandShot& s, int n, const GameTable<int8_t>& boxes, bool reversed = false) {
  const size_t at = size_t(n) * 4;
  if (at + 3 >= boxes.size() || !boxes.loaded()) return;
  box(s, boxes[at + 2], boxes[at + 3], reversed ? -boxes[at] : boxes[at], boxes[at + 1]);
}
void restart(HandShot& s) { s.pose = s.pose_t = 0; s.posed_out = false; }
int file_of(const HandShot& s, const HandContext& c) {
  const WeaponData::Equip* e = c.weapons->equip(s.item);
  return e && e->weapon >= 0 ? e->weapon / 8 : -1;
}

// --- stars and TNT ---

void step_star(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kPlain = 0, kBuffaloStar = 2, kFlame = 3;
  if (s.step == 0) {
    at_hand(s, c, 3, 6);
    box(s, 4, 4);
    s.vx = (s.param == kFlame ? FX(16.0 / 3) : FX(8)) * dir(s);
    c.sound(s.param == kBuffaloStar ? sfx::ARROW_SHOT_A : s.param == kFlame ? sfx::FIREBALL_SHOT_B : sfx::WEAPON_SWISH_A);
    s.step = 1;
  }
  Look k;
  k.palette = s.param == kFlame ? 0x11A : 0x110;
  if (s.step == 1) {
    if (s.param != kPlain) s.turn = (s.turn + 0x100) & 0xFFF;
    move(s);
    if (s.hit) { no_box(s); s.step = 2; s.t = 24; }
  } else {
    if (--s.t <= 0) { s.alive = false; return; }
    if (s.t & 1) return;  // blinking out where it stuck
  }
  if (off_screen(s, c)) { s.alive = false; return; }
  k.rotate = s.turn;
  const int frame = kStarFrames.loaded() ? kStarFrames[size_t(s.param & 3)] : 1;
  picture(all, s, c, frame, k);
  if (s.param == kBuffaloStar && s.step == 1 && (s.age & 1)) leave_ghost(all, c, s, 0x80, 8, 0x30, blend_mode::HALF);
  if (s.param == kFlame && s.step == 1) {
    HandShot& f = child(all, c, s, ShotKind::StarFlame);
    f.x += fx_from_int(rnd(c, 7) - 3);
    f.y += fx_from_int(rnd(c, 12) - 6);
  }
}

void step_star_flame(HandShot& s, HandShots& all, HandContext&) {
  s.y -= FX(1);
  play(s, s.param ? kBoomerangFlame : kStarFlame);
  if (s.posed_out) { s.alive = false; return; }
  shared(all, s, "dra2", s.frame, 0, s.index & 1 ? blend_mode::QUARTER : 0);
}

HitStats body_blow(int attack) {  // the bomb itself, before it goes off
  HitStats h;
  h.attack = attack;
  h.element = 0x20;
  h.invincible = 20;
  h.stun = 4;
  h.hit_effect = 1;
  return h;
}

// Sparks off a lit fuse, two a frame, on the sixteen ways the disc gives.
void burning_fuse(const HandShot& s, HandShots& all, HandContext& c, const GameTable<int16_t>& across,
                  const GameTable<int16_t>& up, size_t up_from) {
  for (int k = 0; k < 2; ++k) {
    const size_t way = size_t(rnd(c, 16));
    const fx vx = across.loaded() ? fx_from_int(across[way]) / 15 : -rnd_fx(c, FX(0.6));
    const fx vy = up.loaded() ? fx_from_int(up[way + up_from]) / 15 : -FX(1.5);
    spark(all, c, s, px(s) + 8 * dir(s), py(s), vx * dir(s), vy, {128, 64, 0}, 15);
  }
}

void step_tnt(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    at_hand(s, c, 0, 8);
    s.vx = FX(1.5) * dir(s);
    s.vy = -FX(2.5);
    s.stats = body_blow(1);
    box(s, 4, 4);
    s.step = 1;
  }
  if (s.step == 1) {
    move(s);
    s.vy = std::min(s.vy + FX(0.125), FX(7));
    if (s.hit) s.vx = s.vx * 2 / 3;
    if (s.age % 8 == 0) c.sound(sfx::RAPID_SCRAPE_3X);
    burning_fuse(s, all, c, kTntX, kTntY, 0);
    if (toss(s, c, 4, 4, 6) & HIT_FLOOR) {
      no_box(s);
      s.step = 2;
      s.t = 16;
      c.shake = std::max(c.shake, 1);
    } else {
      if (off_screen(s, c)) { s.alive = false; return; }
      s.turn = (s.turn + 0x80) & 0xFFF;
      Look k;
      k.rotate = s.turn;
      picture(all, s, c, 13, k);
      return;
    }
  }
  if (--s.t <= 0) { s.alive = false; return; }
  s.y -= FX(6);
  // A column of blasts climbs from where it fell; fourteen more go off
  // around that place, or are flung upwards when he holds down.
  if (s.t % 3 == 0 && s.n < 14)
    for (int k = 0; k < 3; ++k, ++s.n) {
      HandShot& b = child(all, c, s, ShotKind::TntBlast);
      b.stats = c.item_stats(s.item, s.hand);
      b.y = s.y + FX(6) * (16 - s.t);
      if (c.held & BTN_DOWN) {
        b.angle = 0x100 + rnd(c, 0x600);
        b.speed = 16;
      } else {
        b.x += fx_from_int(20 - rnd(c, 40));
        b.y += fx_from_int(12 - rnd(c, 24));
        b.vy = -FX(1);
      }
    }
  if (s.t & 1) {
    HandShot& b = child(all, c, s, ShotKind::TntBlast);
    b.stats = c.item_stats(s.item, s.hand);
    c.sound(sfx::FM_EXPLODE_B);
  }
}

void step_tnt_blast(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    if (s.param) s.stats = {};  // the dynamite's scraps are only for show
    else box(s, 12, 12);
    s.step = 1;
  }
  play(s, s.param ? kDynamiteBlast : kTntBlast);
  if (s.posed_out) { s.alive = false; return; }
  if (s.speed) {  // slows by a sixteenth of its first speed a frame
    aim(s, s.angle, FX(0.25) * s.speed);
    --s.speed;
  }
  move(s);
  Look k;
  k.palette = 0x111;
  k.blend = s.param && s.t ? blend_mode::QUARTER : blend_mode::ADD;
  k.w = k.h = 24;
  picture(all, s, c, s.frame, k, "_b");
}

// --- knives, boomerangs, the javelin and the iron ball ---

void step_bwaka(HandShot& s, HandShots& all, HandContext& c) {
  // Circles a point that itself flies ahead, wider and wider.
  if (s.step == 0) {
    at_hand(s, c, 8, 6);
    s.a = px(s);
    s.b = py(s);
    s.angle = 0x800;
    box(s, 4, 4);
    c.sound(sfx::THROW_WEAPON_SWISHES);
    s.step = 1;
  }
  s.radius = std::min(448, s.radius + 8);
  s.angle -= 0x100;
  s.turn = (s.turn + 0x100) & 0xFFF;
  s.vx += FX(3.5) * dir(s);
  s.x = fx_from_int(s.a) + s.vx + icos(s.angle) * s.radius * dir(s);
  s.y = fx_from_int(s.b) - isin(s.angle) * s.radius;
  if (off_screen(s, c)) { s.alive = false; return; }
  Look k;
  k.palette = 0x11A;
  k.rotate = s.turn;
  picture(all, s, c, 14, k);
  if (s.age & 1) leave_ghost(all, c, s, 0x80, 8, 0x30, blend_mode::HALF);
}

void step_boomerang(HandShot& s, HandShots& all, HandContext& c) {
  // Curves up and round, faster on its way back.
  if (s.step == 0) {
    at_hand(s, c, 0, 8);
    s.x += fx_from_int(20) * dir(s);
    s.angle = -0x20;
    s.a = 10;       // how hard it turns
    s.speed = 0x48;
    s.turn = 0x400;
    box(s, 12, 12);
    c.sound(sfx::THROW_WEAPON_SWISHES);
    if (s.param) c.sound(sfx::FM_EXPLODE_B);
    s.step = 1;
  }
  s.angle += s.a;
  s.turn = (s.turn - 0x100) & 0xFFF;
  s.x += icos(s.angle) * s.speed * dir(s);
  s.y -= isin(s.angle) * s.speed;
  if (s.t < 0x23) s.a += 2;
  if (s.t > 0x23) {
    s.speed += 3;
    if (s.a > 6) s.a -= 6;
  }
  if (++s.t >= 0x40 && off_screen(s, c)) { s.alive = false; return; }
  Look k;
  k.palette = 0x11A;
  k.rotate = s.turn;
  k.w = k.h = 24;
  picture(all, s, c, 15, k);
  if (s.t & 1) leave_ghost(all, c, s, 0x80, 8, 0x30, blend_mode::HALF);
  if (s.param) {
    HandShot& f = child(all, c, s, ShotKind::StarFlame);
    f.param = 1;
    f.index = rnd(c, 2);
    f.x += fx_from_int(rnd(c, 8) - 3);
    f.y += fx_from_int(rnd(c, 12) - 6);
  }
}

void step_javelin(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    at_hand(s, c, 6, 8);
    s.x += fx_from_int(10) * dir(s);
    s.vx = FX(6) * dir(s);
    s.vy = -FX(1.125);
    box(s, 12, 12);
    c.sound(sfx::WEAPON_SWISH_B);
    s.step = 1;
  }
  if (s.vy < FX(7)) s.vy += FX(3.0 / 64);
  move(s);
  if (off_screen(s, c)) { s.alive = false; return; }
  Look k;
  k.palette = 0x11B;
  k.rotate = iatan2(s.vy, std::abs(s.vx)) & 0xFFF;
  k.w = 32;
  k.h = 6;
  picture(all, s, c, 16, k);
}

void step_iron_ball(HandShot& s, HandShots& all, HandContext& c) {
  using namespace fx_bits;
  auto bang = [&] { c.sound(sfx::EXPLODE_B); c.shake = std::max(c.shake, 2); };
  switch (s.step) {
    case 0:
      at_hand(s, c, 0, 0);
      s.vx = (FX(1.25) + rnd_fx(c, FX(0.5))) * dir(s);
      s.vy = -FX(2.25) - rnd_fx(c, FX(0.5));
      box(s, 8, 8);
      s.t = 0x40;
      c.sound(sfx::VO_ALU_ATTACK_A);
      s.step = 1;
      break;
    case 1: {  // in the air: each thing it meets rings and shakes
      move(s);
      if (s.vy < FX(7)) s.vy += FX(0.125);
      const int hit = toss(s, c, 5, 6, 7);
      if (hit) bang();
      if (hit & HIT_WALL) s.left = !s.left;
      if (hit & HIT_FLOOR) {
        s.vy = -FX(1.125);
        s.vx /= 2;
        for (int i = 0; i < 4; ++i) puff(all, c, s, px(s) + rnd(c, 17) - 8, py(s) + 8, i * 2);
        if (s.n++ > 0) s.step = 2;
      }
      break;
    }
    case 2: {  // rolling: slopes speed it up, level ground slows it
      if (s.vx == 0 && --s.t <= 0) { s.step = 3; s.t = 0x20; break; }
      int y = py(s) + 8;
      int down = 0;
      while (down < 8 && !solid(c, px(s), y + down)) ++down;
      if (down == 8) { s.step = 1; s.vy = 0; box(s, 8, 8); break; }
      for (int up = 0; down == 0 && up < 8 && solid(c, px(s), y - 1); ++up) { --y; }
      s.y = fx_from_int(y + down - 8);
      const uint32_t floor = tile(c, px(s), y + down);
      if (floor & FLOOR_SLOPE) {
        const fx pull = floor & GENTLER ? 0x200 : floor & GENTLE ? 0x300 : 0x400;
        s.vx += floor & RISES_LEFT ? pull : -pull;
      } else if (std::abs(s.vx) > FX(1.0 / 128)) {
        s.vx -= s.vx > 0 ? FX(1.0 / 128) : -FX(1.0 / 128);
      } else {
        s.vx = 0;
      }
      s.vx = std::clamp<fx>(s.vx, -FX(1), FX(1));
      if (s.vx && wall(c, px(s) + (s.vx < 0 ? -5 : 5), py(s))) { s.vx = -s.vx / 2; bang(); }
      s.x += s.vx;
      box(s, std::abs(s.vx) < FX(0.5) ? 0 : 8, 8);
      s.turn = (s.turn + (s.vx >> 9)) & 0xFFF;
      break;
    }
    default:
      no_box(s);
      if (--s.t <= 0) { s.alive = false; return; }
      if (s.t & 1) return;
      break;
  }
  if (off_screen(s, c)) { s.alive = false; return; }
  Look k;
  k.palette = 0x11D;
  k.rotate = s.turn;
  picture(all, s, c, 17, k);
}

// --- the blades that leave the hand and come back ---

void step_runesword(HandShot& s, HandShots& all, HandContext& c) {
  switch (s.step) {
    case 0:
      at_hand(s, c, 8, 8);
      s.vx = FX(6) * dir(s) + c.player->vx;
      s.vy = FX(1);
      s.t = 22;
      s.turn = -0x700;
      box(s, 4, 4);
      c.sound(sfx::RUNESWORD_ATTACK, 0x50);
      c.sound(sfx::BONE_SWORD_SWISH_A);
      for (int i = 0; i < 4; ++i) {  // the rest of the blade strikes too
        HandShot& e = child(all, c, s, ShotKind::RuneEcho);
        e.index = i;
        e.slot = s.slot;
        e.a = all.thrown;
      }
      s.b = all.thrown++;
      s.step = 1;
      break;
    case 1:
      s.turn = std::min(0, s.turn + 0x70);
      move(s);
      if (--s.t < 7) s.vx = s.vx > FX(14) ? s.vx - FX(14) : s.vx < -FX(14) ? s.vx + FX(14) : 0;
      if (s.t <= 0) { s.t = 8; s.vx = -FX(3) * dir(s); s.step = 2; }
      break;
    case 2:
      s.turn = 0;
      s.x += s.vx;
      if (--s.t <= 0) s.step = 3;
      break;
    default:
      if (caught(s, c, 16, 4)) { s.alive = false; return; }
      home_to_him(s, c, 0x800, FX(5));
      s.turn = (s.left ? s.angle : 0x800 - s.angle) & 0xFFF;
      break;
  }
  Look k;
  k.palette = 0x11C;
  k.rotate = s.turn & 0xFFF;
  k.w = 48;
  k.h = 6;
  picture(all, s, c, 8, k);
  // The trail: a ribbon between the blade's tip and its middle, the last
  // sixteen places of it.
  HandShot::Grain g;
  auto along = [&](int r, fx& x, fx& y) {
    x = px(s) + ((icos(s.turn) * r) >> 12) * dir(s);
    y = py(s) + ((isin(s.turn) * r) >> 12);
  };
  along(47, g.x, g.y);
  along(8, g.vx, g.vy);
  s.grains.push_back(g);
  if (s.grains.size() > 17) s.grains.erase(s.grains.begin());
  const int n = int(s.grains.size()) - 1;
  const Sheet sh = sheet(s, c);
  const int step = n > 0 ? 128 / n : 128;
  for (int i = 0; i < n; ++i) {
    const HandShot::Grain &f = s.grains[size_t(i)], &t = s.grains[size_t(i) + 1];
    all.fx.quad(sh.at(i * step, 0x60, step, 0x1F, weapon_palette(s, c, 0x11D)), {f.x, t.x, f.vx, t.vx},
                {f.y, t.y, f.vy, t.vy}, grey(128), blend_mode::ADD, -1);
  }
}

void step_rune_echo(HandShot& s, HandShots& all, HandContext&) {
  for (const HandShot& o : all.shots)
    if (o.alive && o.kind == ShotKind::Runesword && o.b == s.a) {
      const int r = 10 * (s.index + 1);
      s.x = o.x + icos(o.turn) * r * 16 * dir(o);
      s.y = o.y + isin(o.turn) * r * 16;
      box(s, 4, 4);
      return;
    }
  s.alive = false;
}

int heaven_palette(int n) { return kHeavenPalettes.loaded() ? kHeavenPalettes[size_t(n / 2 % 14)] : 0; }

void step_heaven(HandShot& s, HandShots& all, HandContext& c) {
  switch (s.step) {
    case 0:
      at_hand(s, c, 8, 8);
      s.vx = FX(6) * dir(s) + c.player->vx;
      s.t = 0x16;
      s.shade = 0x50;  // its swishes' volume
      box(s, 18, 4);
      c.sound(sfx::WEAPON_SWISH_C);
      s.step = 1;
      break;
    case 1:
      s.x += s.vx;
      if (--s.t < 7) s.vx = s.vx > FX(1) ? s.vx - FX(1) : s.vx < -FX(1) ? s.vx + FX(1) : 0;
      if (s.t <= 0) { s.vx = -FX(3) * dir(s); s.vy = -FX(1.5); s.t = 0x18; s.step = 2; }
      break;
    case 2:
      box(s, 12, 12);
      move(s);
      s.vy += FX(1.0 / 16);
      if (--s.t <= 0) { s.a = 0x80; s.angle = iatan2(-s.vy, s.vx) & 0xFFF; s.step = 3; }
      break;
    default:
      if (caught(s, c, 12, 12)) { s.alive = false; return; }
      home_to_him(s, c, s.a, FX(4));
      s.a += 0x20;
      break;
  }
  Look k;
  if (s.step >= 2) {
    s.turn = (s.turn - 0x80) & 0xFFF;
    if (c.clock % 8 == 0) { c.sound(sfx::WEAPON_SWISH_A, s.shade); s.shade = std::max(0, s.shade - 4); }
  }
  k.rotate = s.turn;
  k.w = 36;
  k.h = 8;
  if (s.step >= 2 && !(c.clock & 1)) {
    k.palette = 0x110 + heaven_palette(s.n);
    picture(all, s, c, 6, k);
    leave_ghost(all, c, s, 0x80, 8, 0x30, blend_mode::HALF);
    all.fx.prims.pop_back();
    k.palette = 0x110;
  }
  if (s.step >= 2) ++s.n;
  picture(all, s, c, 6, k);
}

// Both hands' Heaven Swords: a widening spiral of copies, which then all
// rush to one place in front of him, and a cut across the whole screen.
void step_heaven_pair(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kAhead = 0x78;
  Look k;
  k.w = 36;
  k.h = 8;
  switch (s.step) {
    case 0:
      at_hand(s, c, 8, 8);
      s.vx = s.x;  // the centre
      s.vy = s.y;
      s.angle = -0x200;
      s.radius = 0x100;
      s.shade = 0x60;
      box(s, 14, 14);
      s.step = 1;
      break;
    case 1:
      s.turn = (s.turn + 0x100) & 0xFFF;
      s.x = s.vx + icos(s.angle) * s.radius * dir(s);
      s.y = s.vy - isin(s.angle) * s.radius;
      s.angle -= 0x20;
      s.radius += 0x10;
      if (!(c.clock & 1) && s.angle < -0x400) {
        HandShot& copy = child(all, c, s, ShotKind::HeavenCopy);
        copy.turn = s.turn;
        copy.param = heaven_palette(s.n++);
        copy.t = rnd(c, 32) + 1;
        copy.a = fx_floor(s.vx) + kAhead * dir(s);
        copy.b = fx_floor(s.vy);
        copy.n = s.b = s.b ? s.b : all.thrown++ + 1;
      }
      if (c.clock % 6 == 0) { c.sound(sfx::WEAPON_SWISH_A, s.shade); s.shade = std::max(0, s.shade - 4); }
      if (s.angle < -0xB00) { s.t = 8; s.step = 2; }
      break;
    case 2:
      if (--s.t <= 0) s.step = 3;
      break;
    case 3:
      ++s.t;
      if (s.t < 0x20 && !(s.t & 3)) c.sound(sfx::WEAPON_SWISH_B);
      if (s.t > 0x10) {
        s.x = s.vx + fx_from_int(kAhead) * dir(s);
        s.y = s.vy;
        s.turn = 0;
        box(s, 18, 4);
      }
      if (s.t == 0x34) { c.sound(sfx::MAGIC_WEAPON_APPEAR_B); s.a = 0; s.b = 0xF0; s.scale = 0x100; s.step = 4; }
      else if (s.t <= 0x30 && (s.t & 1)) return;
      break;
    default: {
      s.a += 16;  // the line runs out both ways, then dims
      const int left = px(s) - s.a, right = px(s) + s.a;
      if (left < c.cam_x && right > c.cam_x + c.view_w) s.b -= 8;
      if (s.b <= 0x70) { s.alive = false; return; }
      const FxColour violet{s.b - 0x70 + 0x40, (s.b - 0x70) / 2 + 0x20, s.b - 0x70 + 0x40};
      all.fx.line(std::max(left, c.cam_x - 16), py(s), std::min(right, c.cam_x + c.view_w + 16), py(s), violet, violet,
                  blend_mode::ADD);
      s.scale += 0x80;
      s.x = std::clamp(s.x, fx_from_int(c.cam_x), fx_from_int(c.cam_x + c.view_w));
      box(s, 0xFE, 2);
      if (s.scale >= 0x700) return;
      k.white = true;
      k.scale_x = s.scale;
      k.scale_y = 0x20;
      break;
    }
  }
  k.rotate = s.turn;
  picture(all, s, c, 6, k);
}

void step_heaven_copy(HandShot& s, HandShots& all, HandContext& c) {
  const HandShot* main = nullptr;
  for (const HandShot& o : all.shots)
    if (o.alive && o.kind == ShotKind::HeavenPair && o.b == s.n) main = &o;
  if (s.step < 2 && !main) { s.alive = false; return; }
  if (s.step == 0 && main->step >= 3) s.step = 1;
  if (s.step == 1 && --s.t <= 0) {
    s.turn = 0;
    aim(s, angle_to(s, s.a, s.b), FX(16));
    box(s, 18, 4);
    s.step = 2;
  }
  if (s.step == 2) {
    move(s);
    if (s.left ? px(s) < s.a : px(s) > s.a) { s.alive = false; return; }
  }
  if (c.clock & 1) return;
  Look k;
  k.palette = 0x110 + s.param;
  k.rotate = s.turn;
  k.w = 36;
  k.h = 8;
  picture(all, s, c, 6, k);
}

// The Vorpal blade's and Crissaegrim's cuts, and the Chakram.
void step_slash(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    if (s.t-- > 0) return;
    s.loose = false;
    s.x = c.player->x;
    s.y = c.player->y;
    s.left = c.player->facing_left;
    s.index = all.thrown++ % 3;
    s.b = c.player->state == PlayerState::Crouch ? 0x18 : 0;
    s.vx = FX(4) * dir(s);
    s.x -= s.vx * 4;
    s.n = 0;
    s.a = s.radius = s.index == 2 || (s.b && s.index == 1) ? 0x10 : 0;
    box(s, 0x1E, 0x1C - s.b / 2, 0x2B, s.b - 6);
    c.sound(sfx::WEAPON_SWISH_B);
    s.step = 1;
  } else {
    const fx slow = s.param == 2 ? FX(0.0625) : FX(0.1875);
    s.vx = std::abs(s.vx) > slow ? s.vx - slow * dir(s) : 0;
    s.x += s.vx;
    if (++s.n >= 10) { s.alive = false; return; }
  }
  // Three tilts by turns: down, up, and flat; each opens as it flies.
  const int spread = s.n * (s.index == 2 ? 1 : 2), lean = s.n;
  int near_top = 0x0B, near_bottom = 0x0B, top = -0x27, bottom = 0x19;
  int top_shift = 0, bottom_shift = 0;
  if (s.index == 0) { near_top -= 0x10; top_shift = spread; bottom_shift = lean + (s.b ? 0x10 : 0); }
  if (s.index == 1) { near_bottom -= 0x10; top = 0x27; bottom = -0x19; top_shift = -spread - (s.b ? 0x10 : 0); bottom_shift = -lean; }
  if (s.index == 2) { top_shift = 0x10 + spread; bottom_shift = 0x10 + lean; }
  if (s.param == 2) { near_top += 7 * s.n; near_bottom += 7 * s.n; }
  const int x = px(s), y = py(s) + s.b, d = dir(s);
  const Sheet sh = sheet(s, c);
  all.fx.quad(sh.at(0, 0, 0x40, 0x40, weapon_palette(s, c, 0x110 + s.n)),
              {x + near_top * d, x + 0x4B * d, x + near_bottom * d, x + 0x4B * d},
              {y + top + top_shift, y + (s.index == 1 ? -0x27 + 0x4E - 0 : -0x27) + top_shift, y + bottom - bottom_shift, y + bottom - bottom_shift},
              grey(128), blend_mode::ADD);
}

void step_shotel(HandShot& s, HandShots& all, HandContext& c) {
  // Slows, turns over and swings back to him.
  if (s.step == 0) {
    at_hand(s, c, 8, 8);
    s.vx = (FX(4.5) + rnd_fx(c, FX(0.5))) * dir(s) + c.player->vx;
    s.vy = FX(2) + rnd_fx(c, FX(1));
    s.speed = -FX(0.125);
    s.t = 0x1C;
    s.a = 0x80;
    s.shade = 0x60;
    s.frame = 3;
    box(s, 4, 4);
    s.step = 1;
  }
  if (s.step == 1) {
    move(s);
    s.vx -= FX(0.15625) * dir(s);
    s.vy += s.speed;
    s.speed -= FX(7.0 / 1024);
    if (s.t == 4) ++s.frame;
    if (--s.t <= 0) { s.angle = iatan2(-s.vy, s.vx) & 0xFFF; ++s.frame; s.step = 2; }
  } else {
    if (caught(s, c, 4, 4)) { s.alive = false; return; }
    home_to_him(s, c, s.a, FX(4));
    s.a += 0x10;
    s.left = false;
    s.turn = (0x800 - s.angle) & 0xFFF;
  }
  if (!(s.age & 7)) {
    c.sound(sfx::WEAPON_SWISH_A, s.shade);
    if (s.step == 2) s.shade = std::max(0, s.shade - 0xC);
  }
  Look k;
  k.rotate = s.turn;
  picture(all, s, c, s.frame, k);
  if (!(c.clock & 3)) leave_ghost(all, c, s, 0x80, 8, 0x30, blend_mode::HALF);
}

// --- what strikes the whole screen ---

void screen_place(HandShot& s, const HandContext& c, int x, int y) {
  s.x = fx_from_int(c.cam_x + c.view_w / 2 - 128 + x);
  s.y = fx_from_int(c.cam_y + y);
}

void step_pentagram(HandShot& s, HandShots& all, HandContext& c) {
  screen_place(s, c, 0x80, 0x68);
  s.left = false;
  if (s.step == 0) {
    c.sound(sfx::PENTAGRAM_ATTACK);
    c.shake = std::max(c.shake, 1);
    c.flash = 16;
    c.flash_colour = {0x7F, 0x3F, 0};
    s.t = 24;
    s.step = 1;
  }
  box(s, 1, 1);  // its numbers strike all that is on the screen
  const int palette = s.param ? 0x19F : weapon_palette(s, c, 0x110 + int((c.clock >> 1) & 1));
  const Sheet sh = sheet(s, c);
  const int u0 = s.param ? 0x80 : 0;
  const int cx = px(s), cy = py(s);
  if (s.step == 1) {
    all.fx.patch(sh.at(u0, 0, 0x7F, 0x7F, palette), cx, cy, 0x40, 0x40, 0, grey(128), blend_mode::ADD, 2);
    if (--s.t <= 0) { s.step = 2; s.t = 0; }
    return;
  }
  no_box(s);
  if (++s.t >= 128) { s.alive = false; return; }
  // Twenty-four shards tumble outward and away.
  for (size_t i = 0; i < 24; ++i) {
    int tx[3], ty[3];
    if (!kShards.loaded()) break;
    for (size_t k = 0; k < 3; ++k) { tx[k] = kShards[i * 6 + k * 2]; ty[k] = kShards[i * 6 + k * 2 + 1]; }
    const int mx = (tx[0] + tx[1] + tx[2]) / 3 - 0x40, my = (ty[0] + ty[1] + ty[2]) / 3 - 0x40;
    const int away = 0x100 + s.t * 6, tumble = s.t * (0x20 + int(i % 5) * 0x10);
    const int size = std::max(0, 0x100 - s.t * 2);
    int x[4], y[4];
    for (size_t k = 0; k < 3; ++k) {
      const int ox = (tx[k] - 0x40 - mx) * size >> 8, oy = (ty[k] - 0x40 - my) * size >> 8;
      x[k] = cx + (mx * away >> 8) + (ox * icos(tumble) >> 12);
      y[k] = cy + (my * away >> 8) + oy + s.t * s.t / 64;
    }
    x[3] = x[2];
    y[3] = y[2];
    FxPrim& q = all.fx.quad(sh.at(u0, 0, 0x7F, 0x7F, palette), x, y, grey(std::max(0, 128 - s.t)), blend_mode::ADD, 2);
    for (size_t k = 0; k < 4; ++k) { q.u[k] = u0 + tx[std::min<size_t>(k, 2)]; q.v[k] = ty[std::min<size_t>(k, 2)]; }
  }
}

void step_bat_pentagram(HandShot& s, HandShots& all, HandContext& c) {
  s.x = c.player->x;
  s.y = c.player->y - fx_from_int(0x38);
  s.left = false;
  Look k;
  k.blend = blend_mode::ADD;
  k.layer = 2;
  k.w = k.h = 48;
  switch (s.step) {
    case 0:
      c.sound(sfx::MAGIC_WEAPON_APPEAR_B);
      s.step = 1;
      [[fallthrough]];
    case 1:
      play(s, kBatIn);
      if (s.posed_out) {
        restart(s);
        s.step = 2;
        s.t = 71;
        c.shake = std::max(c.shake, 1);
        c.sound(sfx::TELEPORT_BANG_A);
      }
      break;
    case 2:
      play(s, kBatOn);
      if (s.posed_out) restart(s);
      if (s.t >= 9 && s.t % 8 == 0) {
        HandShot& b = child(all, c, s, ShotKind::BatBurst);  // each strikes everything again
        b.angle = rnd(c, 0x1000);
        c.flash = 6;
        c.flash_colour = {0, 0x3F, 0x7F};
        c.sound(sfx::MAGIC_SWITCH);
      }
      if (--s.t <= 0) { s.t = 14; s.a = s.b = 0x100; s.step = 3; c.sound(sfx::TELEPORT_BANG_B); }
      break;
    default:
      if (--s.t <= 0) { s.alive = false; return; }
      s.a = std::max(0x10, s.a - 32);
      s.b += 192;
      k.white = true;
      k.scale_x = s.a;
      k.scale_y = s.b;
      break;
  }
  picture(all, s, c, s.frame, k);
}

void step_bat_burst(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    box(s, 1, 1);
    aim(s, s.angle, FX(8));
    s.scale = 0x100;
    s.step = 1;
  } else {
    no_box(s);
  }
  play(s, kBatBurst);
  if (s.posed_out) restart(s);
  move(s);
  if ((s.scale += 16) >= 0x200) { s.alive = false; return; }
  Look k;
  k.blend = blend_mode::ADD;
  k.layer = 2;
  k.scale_x = k.scale_y = s.scale;
  k.rotate = s.angle & 0xFFF;
  picture(all, s, c, s.frame, k);
}

void step_buffalo(HandShot& s, HandShots& all, HandContext& c) {  // the neutron bomb
  if (s.step == 0) {
    c.sound(sfx::WEAPON_APPEAR);
    c.sound(sfx::EXPLODE_A);
    c.flash = 12;
    c.flash_colour = {0x7F, 0x3F, 0x7F};
    s.radius = 0x7F;
    s.a = 0x100;
    s.shade = 0x80;
    s.step = 1;
  }
  s.x = c.player->x;
  s.y = c.player->y;
  s.left = false;
  if (s.radius > 0) {
    all.fx.patch(page(0x1A, 0x40, 0xC0, 0x3F, 0x3F, 0x1B0), px(s), py(s), s.radius, s.radius, 0, grey(128), blend_mode::ADD, 2);
    s.radius -= 16;
    return;
  }
  play(s, kBuffalo);
  s.t == 0 ? box(s, 1, 1) : no_box(s);
  ++s.t;
  if (s.pose >= 5 || s.posed_out || !kBuffalo.loaded()) {
    s.a += 0x10;
    s.turn = (s.turn + 0x40) & 0xFFF;
    if ((s.shade -= 2) <= 0) { s.alive = false; return; }
  }
  Look k;
  k.blend = blend_mode::ADD;
  k.opacity = s.shade;
  k.scale_x = k.scale_y = s.a;
  k.rotate = s.turn;
  k.layer = 2;
  k.w = k.h = 64;
  picture(all, s, c, s.frame, k);
}

// --- the Karma Coin ---

void step_coin(HandShot& s, HandShots& all, HandContext& c) {
  static constexpr int kVolume[4] = {0x60, 0x48, 0x30, 0x18};
  switch (s.step) {
    case 0:
      s.vx = (FX(0.875) + rnd_fx(c, FX(0.25))) * dir(s);
      s.vy = -FX(4);
      s.left = false;
      s.step = 1;
      break;
    case 1:
      move(s);
      s.vy += FX(0.15625);
      play(s, kCoinSpin);
      if (toss(s, c, 4, 8, 1) & HIT_FLOOR) { restart(s); c.sound(sfx::GOLD_PICKUP); s.step = 2; }
      break;
    case 2:
      if (play(s, kCoinFall) && s.pose % 8 == 6) c.sound(sfx::GOLD_PICKUP, kVolume[std::min(3, s.n++)]);
      if (s.posed_out) { restart(s); s.param = rnd(c, 2); s.step = 3; c.sound(sfx::KARMA_COIN_JINGLE); }
      break;
    default:
      play(s, s.param ? kCoinTails : kCoinHeads);
      if (s.posed_out) {
        HandShot& r = child(all, c, s, s.param ? ShotKind::CoinTails : ShotKind::Angel);
        r.loose = false;
        s.alive = false;
        return;
      }
      break;
  }
  if (off_screen(s, c, 32, 0x400)) { s.alive = false; return; }
  Look k;
  k.w = k.h = 12;
  picture(all, s, c, s.frame, k);
}

void step_coin_tails(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    c.sound(sfx::THUNDER_B);
    c.flash = 16;
    c.flash_colour = {0x3F, 0x3F, 0x7F};
    box(s, 24, 40, 0, -24);
    s.step = 1;
  }
  play(s, kCoinFlash);
  if (s.posed_out) { s.alive = false; return; }
  if (kCoinFlash.loaded()) boxed(s, pose_box(s, kCoinFlash), kCoinBoxes);
  Look k;
  k.w = 48;
  k.h = 80;
  picture(all, s, c, s.frame, k);
}

void step_angel(HandShot& s, HandShots& all, HandContext& c) {
  // Heads: light falls from the top of the screen, a halo closes in, and an
  // angel stands in it while everything on the screen is struck.
  const int ox = c.cam_x + c.view_w / 2 - 128, oy = c.cam_y;
  if (s.step == 0) {
    c.sound(sfx::TRANSFORM_3X);
    c.flash = 16;
    c.flash_colour = {0xFF, 0xFF, 0xFF};
    s.stats = HitStats{4, 0x20, 0, 4, 0x50, 2, 0x82};
    s.radius = 0x20;  // the light's half width at the floor
    s.a = 0;          // how bright the halo is
    s.b = 0x100;      // how far out it is
    s.t = 0xE0;
    s.shade = 0x5F;
    s.step = 1;
  }
  screen_place(s, c, 0x80, 0x64);
  box(s, 1, 1);
  if (!(c.clock & 3)) s.radius = std::min(0x60, s.radius + 1);
  bool angel = false;
  switch (s.step) {
    case 1:
      s.a = std::min(0x120, s.a + 8);
      s.b -= 4;
      if (s.b <= 0x28) { s.b = 0x28; s.step = 2; }
      break;
    case 2:
      if (--s.b < 0) { s.b = 0; s.step = 3; }
      break;
    case 3:
      angel = true;
      s.a = std::max(0, s.a - 0x10);
      if (s.t % 24 == 0) {
        HandShot& f = child(all, c, s, ShotKind::Feather);
        f.index = s.n++;
      }
      if (--s.t < 0) s.step = 4;
      break;
    case 4:
      angel = true;
      s.shade = std::max(8, s.shade - 2);
      if ((s.a += 0x10) > 0x120) { c.sound(sfx::TELEPORT_BANG_B); s.step = 5; }
      break;
    default:
      s.shade = std::max(0, s.shade - 2);
      s.a = std::max(0, s.a - 8);
      if ((s.b += 12) > 0x200) { s.alive = false; return; }
      break;
  }
  const FxColour top = grey(s.shade), foot = grey(s.shade / 3);
  all.fx.shade({ox + 0x74, ox + 0x8C, ox + 0x80 - s.radius, ox + 0x80 + s.radius}, {oy, oy, oy + 0xF0, oy + 0xF0},
               {top, top, foot, foot}, blend_mode::ADD, 2);
  const int cycle = int(c.clock % 3);
  const int palette = kAngelPalettes.loaded() ? int(kAngelPalettes[size_t(cycle)]) & 0x7FFF : 0x110;
  const int pal = weapon_palette(s, c, palette >= 0x110 && palette < 0x128 ? palette : 0x110);
  const Sheet sh = sheet(s, c);
  if (angel)
    all.fx.quad(sh.at(0x80, 0, 0x57, 0x67, pal), {ox + 0x54, ox + 0xAC, ox + 0x54, ox + 0xAC},
                {oy + 0x30, oy + 0x30, oy + 0x98, oy + 0x98}, grey(128), 0, 2);
  if (!kAngelUv.loaded() || !kAngelWaves.loaded() || s.a <= 0) return;
  auto phase = [&](size_t i) { return kAngelWaves[i % 24] + s.age * 0x40; };
  for (size_t i = 0; i < 24; ++i) {
    int x[4], y[4], u[4], v[4], lit[2];
    for (size_t e = 0; e < 2; ++e) {
      const int a = phase(i + e);
      const int dx = (icos(a) >> 5) * s.b / 256, dy = -(isin(a) >> 5) * s.b / 256;
      lit[e] = std::min(255, ((isin(a) + 0x1000) >> 6) * s.a / 256);
      for (size_t k = 0; k < 2; ++k) {
        const size_t at = i * 8 + e * 4 + k * 2, to = k * 2 + e;
        u[to] = kAngelUv[at] + 0x80;
        v[to] = kAngelUv[at + 1];
        x[to] = ox + 0x54 + kAngelUv[at] + dx;
        y[to] = oy + 0x30 + kAngelUv[at + 1] + dy;
      }
    }
    FxPrim& q = all.fx.quad(sh.at(0, 0, 1, 1, pal), x, y, grey(0), blend_mode::ADD, 2);
    for (size_t k = 0; k < 4; ++k) { q.u[k] = u[k]; q.v[k] = v[k]; q.c[k] = grey(lit[k & 1]); }
  }
}

void step_feather(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    s.param = s.index % 4 == 1;
    if (s.param) {
      screen_place(s, c, 140, 100);
      s.vx = FX(8.0 / 128);
      s.vy = FX(34.0 / 128);
    } else {
      screen_place(s, c, s.index % 3 * 10 + 148, s.index % 3 * 10 + 76);
      s.vx = FX(19.0 / 256);
      s.vy = FX(0.25) + rnd_fx(c, FX(0.125));
      if (kFeather.loaded()) s.pose = rnd(c, int(kFeather.size() / 2) - 1);
    }
    s.stats = {};
    s.step = 1;
  }
  move(s);
  play(s, s.param ? kFeather2 : kFeather);
  if (s.posed_out || off_screen(s, c)) { s.alive = false; return; }
  Look k;
  k.layer = 2;
  k.w = k.h = 6;
  picture(all, s, c, s.frame, k);
}

// --- the Magic Missile ---

void step_missile(HandShot& s, HandShots& all, HandContext& c) {
  Look k;
  k.w = k.h = 24;
  if (s.step == 0) {
    s.x -= fx_from_int(32) * dir(s);
    s.y -= fx_from_int(6);
    c.sound(sfx::MAGIC_WEAPON_APPEAR_A);
    s.step = 1;
  }
  if (s.param == 0) {  // the circle it comes out of
    if (play(s, kMissileCircle) && s.pose == 20) {
      HandShot& m = child(all, c, s, ShotKind::Missile);
      m.param = 1;
      m.step = 1;
      m.loose = false;
      m.vx = FX(5) * dir(m);
      box(m, 8, 4, 8, 0);
      c.sound(sfx::ARROW_SHOT_A);
    }
    if (s.posed_out) { s.alive = false; return; }
    k.blend = blend_mode::ADD;
  } else {
    play(s, s.step == 1 ? kMissile : kMissileHit);
    if (s.step == 1) {
      move(s);
      if (s.hit) { no_box(s); restart(s); s.step = 2; }
      if (off_screen(s, c)) { s.alive = false; return; }
    } else if (s.posed_out) {
      s.alive = false;
      return;
    }
  }
  picture(all, s, c, s.frame, k);
}

// --- the monster vials ---

constexpr int kGhoulVial = 40, kBatVial = 41;

void step_vial(HandShot& s, HandShots& all, HandContext& c) {
  const int file = file_of(s, c);
  Look k;
  k.w = k.h = 8;
  if (s.step == 0) {
    const size_t turn = size_t(all.thrown++);
    static constexpr fx kAcross[4] = {FX(0.875), FX(1), FX(0.75), FX(1.125)};
    s.y -= fx_from_int(4);
    s.vy = -FX(2.5);
    s.vx = kAcross[turn % 4];
    if (file == kBatVial) {
      if (kVialBatVx.loaded()) s.vx = kVialBatVx[turn % 4];
      if (kVialBatVy.loaded()) s.vy = kVialBatVy[turn % 3];
      s.t = 24 + rnd(c, 16);
    } else if (file != kGhoulVial && kVialSkelVx.loaded()) {
      s.vx = kVialSkelVx[turn % 4];
    }
    s.vx *= dir(s);
    s.step = 1;
  }
  if (s.step == 1) {
    move(s);
    s.vy += FX(0.15625);
    const int hit = toss(s, c, 4, 8, 0);
    const bool broke = file == kBatVial ? --s.t <= 0 || (hit & HIT_FLOOR) : hit & HIT_FLOOR;
    if (broke) {
      c.sound(sfx::GLASS_BREAK_A, 0x50);
      child(all, c, s, file == kBatVial ? ShotKind::VialBat : ShotKind::VialMonster).loose = false;
      restart(s);
      s.loose = true;
      s.step = 2;
    } else {
      if (off_screen(s, c)) { s.alive = false; return; }
      s.frame = file == kGhoulVial ? 0x1A : file == kBatVial ? 0x0D : 0x16;
      if (file != kGhoulVial && file != kBatVial) play(s, kSkelBottle);
      picture(all, s, c, s.frame, k);
      return;
    }
  }
  play(s, file == kGhoulVial ? kGhoulPuff : file == kBatVial ? kVialBatPuff : kSkelPuff);
  if (s.posed_out) { s.alive = false; return; }
  k.blend = blend_mode::ADD;
  k.w = k.h = 16;
  picture(all, s, c, s.frame, k);
}

void step_vial_monster(HandShot& s, HandShots& all, HandContext& c) {
  const bool ghoul = file_of(s, c) == kGhoulVial;
  const int feet = ghoul ? 0x16 : 0x14;
  if (s.step == 0) { s.y -= fx_from_int(feet); s.scale = 0; s.step = 1; }
  if (s.step == 1) {
    play(s, ghoul ? kGhoulFly : kSkelRise);
    s.scale += 4;
    if (s.scale >= 0x100) { s.scale = 0x100; restart(s); s.step = 2; }
  } else if (s.step == 2) {
    const auto& list = ghoul ? kGhoulAttack : kSkelAttack;
    play(s, list);
    const bool last = s.pose_t == 1;
    if (last && (ghoul ? s.pose == 0xB || s.pose == 0xF || s.pose == 0x13 : s.pose == 6 || s.pose == 0xC || s.pose == 0x12)) {
      HandShot& shot = child(all, c, s, ghoul ? ShotKind::VialShot : ShotKind::VialThrow);
      shot.param = s.n++;
      if (ghoul) c.sound(sfx::EXPLODE_B);
    }
    boxed(s, pose_box(s, list), ghoul ? kGhoulBoxes : kSkelBoxes, true);
    if (s.posed_out) {
      restart(s);
      if (ghoul) c.sound(sfx::VO_ALU_PAIN_A);
      s.step = 3;
    }
  } else {
    no_box(s);
    play(s, ghoul ? kGhoulEnd : kSkelEnd);
    if (s.scale == 0x40) {
      HandShot& p = child(all, c, s, ShotKind::Vial);
      p.y += fx_from_int(0x10);
      p.step = 2;
    }
    if (s.pose >= (ghoul ? 5 : 1) || s.posed_out) s.scale -= 4;
    if (s.scale < 0) { s.alive = false; return; }
  }
  Look k;
  k.reversed = true;
  k.scale_x = k.scale_y = s.scale;
  k.pivot_y = feet;
  k.w = 24;
  k.h = 40;
  picture(all, s, c, s.frame, k);
}

void step_vial_shot(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    s.x += fx_from_int(0x18) * dir(s);
    s.y -= fx_from_int(10);
    s.vx = FX(2.5) * dir(s);
    s.stats.element |= 0x8000;
    box(s, 10, 4, 4, 1);
    s.step = 1;
  }
  play(s, kGhoulShot);
  move(s);
  if (s.hit || off_screen(s, c)) { s.alive = false; return; }
  Look k;
  k.reversed = true;
  k.h = 8;
  picture(all, s, c, s.frame, k);
}

void step_vial_throw(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    const size_t n = size_t(s.param % 3);
    s.x += fx_from_int(8) * dir(s);
    s.y -= fx_from_int(0x10);
    s.vx = std::abs(kSkelShotVx.loaded() ? kSkelShotVx[n] : FX(1.5)) * dir(s);
    s.vy = kSkelShotVy.loaded() ? kSkelShotVy[n] : -FX(4.5);
    box(s, 3, 3);
    c.sound(sfx::ARROW_SHOT_D);
    s.step = 1;
  }
  if (s.step == 1) {
    play(s, kSkelShot);
    s.turn = (s.turn - 0x60) & 0xFFF;
    move(s);
    s.vy += FX(0.15625);
    if (off_screen(s, c)) { s.alive = false; return; }
    if (s.hit) { no_box(s); restart(s); s.turn = 0; s.vy = -FX(0.5); s.step = 2; }
    Look k;
    k.rotate = s.turn;
    k.reversed = true;
    k.w = k.h = 8;
    picture(all, s, c, s.frame, k);
    return;
  }
  s.y += s.vy;
  play(s, kSkelBurst);
  if (s.posed_out) { s.alive = false; return; }
  shared(all, s, "dra2", s.frame, 0x8000 | 0x170, 0);
}

void step_vial_bat(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) { s.scale = 0; s.step = 1; }
  play(s, kVialBat);
  if (s.posed_out) restart(s);
  switch (s.step) {
    case 1:
      s.scale += 4;
      if (s.scale >= 0x100) { s.scale = 0x100; s.t = 8; s.step = 2; }
      break;
    case 2:
      if (--s.t > 0) break;
      s.angle = s.left ? 0x800 : 0;
      s.a = 0x80;
      for (const HandTarget& t : c.targets) {  // only one roughly ahead of it
        const int off = std::abs(((angle_to(s, t.x, t.y) - s.angle + 0x800) & 0xFFF) - 0x800);
        if (off < 0x280) { s.target = t.id; break; }
      }
      c.sound(sfx::BAT_WING_SWISHES);
      c.sound(sfx::BAT_SCREECH);
      s.t = 0x16;
      s.step = 3;
      break;
    case 3:
      s.angle = turn_to(s.angle, way_to_target(s, c), s.a);
      aim(s, s.angle, FX(3));
      if (--s.t <= 0) s.step = 4;
      move(s);
      break;
    default:
      move(s);
      break;
  }
  if (s.step >= 2) boxed(s, pose_box(s, kVialBat), kVialBatBoxes, true);
  if (s.step >= 2 && s.bw == 0 && !kVialBat.loaded()) box(s, 8, 8);
  if (off_screen(s, c)) { s.alive = false; return; }
  Look k;
  k.reversed = true;
  k.scale_x = k.scale_y = s.scale;
  picture(all, s, c, s.frame, k);
}

// --- dynamite ---

void step_dynamite(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    at_hand(s, c, 0, 8);
    s.vx = (FX(1.5) + rnd_fx(c, FX(0.5))) * dir(s);
    s.vy = -FX(2.5);
    s.t = 128;
    s.n = rnd(c, 8) == 0;  // one in eight is a dud
    s.step = 1;
  }
  if (s.step == 1) {
    move(s);
    s.vy = std::min(s.vy + FX(0.125), FX(7));
    if (toss(s, c, 4, 4, 4) & HIT_FLOOR) {
      s.vx = s.vy = 0;
      c.sound(sfx::STOMP_SOFT_A);
      s.step = 2;
    }
  }
  if (s.step <= 2) {
    if (!s.n) {  // a dud doesn't even burn
      if (s.age % 8 == 0) c.sound(sfx::RAPID_SCRAPE_3X);
      burning_fuse(s, all, c, kDynamiteDirs, kDynamiteDirs, 16);
    }
    if (--s.t <= 0) {
      if (s.n) {
        s.step = 3;
        s.t = 24;
      } else {
        HandShot& b = child(all, c, s, ShotKind::Blast);
        b.loose = false;
        s.alive = false;
        return;
      }
    }
  } else if (--s.t <= 0) {
    s.alive = false;
    return;
  } else if (s.t & 1) {
    return;
  }
  if (off_screen(s, c, 64, 0x400, 64)) { s.alive = false; return; }
  Look k;
  picture(all, s, c, 1, k);
}

void step_blast(HandShot& s, HandShots& all, HandContext& c) {
  // A ring of fire opening out: 32 wedges of a round picture.
  if (s.step == 0) {
    c.sound(sfx::EXPLODE_A);
    c.shake = std::max(c.shake, 3);
    s.shade = 0xFF;
    s.a = 4;
    s.step = 1;
  }
  s.radius = std::min(0x8000, s.radius + 0x480);
  s.a = std::min(0x60, s.a + 6);
  if (s.shade < 5) { s.alive = false; return; }
  box(s, s.a, s.a);
  if (s.shade > 0x58) {  // burning scraps thrown out of it, all upwards
    HandShot& b = child(all, c, s, ShotKind::TntBlast);
    b.param = 1;
    aim(b, 0x100 + rnd(c, 0x600), FX(8));
    b.x += b.vx * 2;
    b.y += b.vy * 2;
    b.t = rnd(c, 2);
  }
  const Sheet sh = sheet(s, c);
  const int r = s.radius >> 8, x = px(s), y = py(s);
  auto rim = [&](int a, int k, int cx, int cy, int up) { return std::pair{cx + ((icos(a) * k) >> 12), cy + up * ((isin(a) * k) >> 12)}; };
  for (int i = 0; i < 32; ++i) {
    const auto [x0, y0] = rim(i * 0x80, r, x, y, -1);
    const auto [x1, y1] = rim(i * 0x80 + 0x80, r, x, y, -1);
    const auto [u0, v0] = rim(i * 0x80, 0x3F, 0xC0, 0x40, -1);
    const auto [u1, v1] = rim(i * 0x80 + 0x80, 0x3F, 0xC0, 0x40, -1);
    FxPrim& q = all.fx.quad(sh.at(0, 0, 1, 1, 0x159), {x, x0, x, x1}, {y, y0, y, y1}, grey(0), blend_mode::QUARTER, 2);
    q.c[0] = q.c[2] = grey(s.shade);  // bright in the middle, dark at the rim
    q.u[0] = q.u[2] = 0xC0; q.v[0] = q.v[2] = 0x40;
    q.u[1] = u0; q.v[1] = v0; q.u[3] = u1; q.v[3] = v1;
  }
  s.shade -= 4;
}

// --- the Holbein dagger and the Blue knuckles ---

void step_holbein_cut(HandShot& s, HandShots& all, HandContext& c) {
  s.left = c.player->facing_left;
  const bool low = c.player->state == PlayerState::Crouch;
  s.x = c.player->x + fx_from_int(20) * dir(s);
  s.y = c.player->y + fx_from_int(low ? 11 : -5);
  if (s.n == 0 && s.param == 0) { box(s, 15, 20, 0, -5); c.sound(sfx::WEAPON_SWISH_A); }
  if (s.param == 0 && (s.n == 3 || s.n == 6)) child(all, c, s, ShotKind::HolbeinCut).param = s.n / 3;
  if (s.param == 0 && s.n == 7) c.sound(sfx::WEAPON_SWISH_A, 0x50);
  if (s.n >= 9) { s.alive = false; return; }
  const size_t row = size_t(s.param) * 7;
  auto field = [&](size_t i) { return kHolbein.loaded() ? int(kHolbein[row + i]) & 0xFFFF : i == 3 ? 0x20 : 0; };
  const bool back = field(6) >> 8;
  const int palette = back ? 0x122 - s.n : 0x11A + s.n;
  const FxColour tint = kHolbein.loaded() ? FxColour{field(5) & 0xFF, field(5) >> 8, field(6) & 0xFF} : grey(128);
  const int u = field(1) ? 0x40 : 0, v = field(2) ? 0x40 : 0;
  const Sheet sh = sheet(s, c);
  FxList::Page p = sh.at(u, v, u ? -0x40 : 0x40, v ? -0x40 : 0x40, weapon_palette(s, c, palette));
  int x[4], y[4];
  static constexpr int kCorner[4] = {0x600, 0x200, 0xA00, 0xE00};
  for (int i = 0; i < 4; ++i) {
    const int a = field(4) + kCorner[i];
    x[i] = px(s) + ((icos(a) * field(3)) >> 12) * dir(s);
    y[i] = py(s) - ((isin(a) * field(3)) >> 12);
  }
  all.fx.quad(p, x, y, tint, blend_mode::ADD);
  ++s.n;
}

void step_holbein_arc(HandShot& s, HandShots& all, HandContext& c) {
  // A glowing sweep: `angle` its front edge, `turn` its tail, `a` its light.
  const bool low = s.param;
  if (s.step == 0) {
    s.param = c.player->state == PlayerState::Crouch;
    s.angle = s.turn = s.param ? -0x200 : -0x500;
    s.a = 0x100;
    if (s.param) box(s, 8, 0x18, 0xB, 2);
    else box(s, 0x10, 0x16, 8, -0x13);
    c.sound(sfx::WEAPON_SWISH_C);
    s.step = 1;
    s.x = c.player->x;
    s.y = c.player->y;
    return;
  }
  s.x = c.player->x;
  s.y = c.player->y;
  s.left = c.player->facing_left;
  const int end = low ? 0x280 : 0x700, speed = low ? 0x80 : 0x200, r = low ? 0x2E : 0x13;
  if (s.step == 1 && (s.angle += speed) >= end) s.step = 2;
  if (s.step == 2) {
    s.a -= 0x10;
    s.turn = std::min(end, s.turn + speed / 4);
    if (s.a < 0x80) no_box(s);
    if (s.a <= 0) { s.alive = false; return; }
  }
  const int cx = px(s) + (low ? -0x20 : 0) * dir(s), cy = py(s) + (low ? 4 : -0x10);
  static constexpr int kParts = 16;
  auto swell = [](int i) { return isin(std::clamp(i, 0, kParts) * 0x800 / kParts); };  // 0 at both ends
  for (int i = 0; i < kParts; ++i)
    for (int side = -1; side <= 1; side += 2) {
      int x[4], y[4];
      FxColour k[4];
      for (int e = 0; e < 2; ++e) {
        const int a = s.turn + (s.angle - s.turn) * (i + e) / kParts;
        const int wide = 13 * swell(i + e) >> 12, lit = 0x150 * swell(i + e) / 4096 * s.a / 256;
        for (int o = 0; o < 2; ++o) {
          const int rr = r + (o ? side * wide : 0);
          x[o * 2 + e] = cx + ((icos(a) * rr) >> 12) * dir(s);
          y[o * 2 + e] = cy - ((isin(a) * rr) >> 12);
          k[o * 2 + e] = o ? FxColour{0, 0, 0} : FxColour{std::min(255, lit * 0x60 / 256), std::min(255, lit * 0x60 / 256), std::min(255, lit * 0xC0 / 256)};
        }
      }
      all.fx.shade(x, y, k, blend_mode::ADD);
    }
}

}  // namespace

bool start_thrown(int item, int hand, HandShots& all, HandContext& c) {
  const WeaponData::Equip* e = c.weapons->equip(item);
  if (!e || e->weapon < 0) return false;
  const int file = e->weapon / 8;
  auto make = [&](ShotKind k) -> HandShot& {
    HandShot& s = piece(all, c, k, item, hand);
    s.param = e->param;
    return s;
  };
  switch (file) {
    case 12:
      if (e->effect == 56) { make(ShotKind::ShotelThrow); return true; }
      for (int i = 0; i < (e->effect == 52 ? 4 : 1); ++i) {
        HandShot& s = make(ShotKind::Slash);
        s.t = i * 4;
        s.loose = i > 0;
      }
      return true;
    case 13: make(e->effect == 62 ? ShotKind::HeavenPair : ShotKind::HeavenSword); return true;
    case 14: make(ShotKind::Runesword); return true;
    case 15: make(e->effect == 68 ? ShotKind::Tnt : ShotKind::Star); return true;
    case 16:
      make(e->effect == 62 ? ShotKind::Boomerang : e->effect == 68 ? ShotKind::Javelin : e->effect == 63 ? ShotKind::IronBall : ShotKind::Bwaka);
      return true;
    case 17: make(ShotKind::Pentagram); return true;
    case 18: make(ShotKind::BatPentagram); return true;
    case 19: make(ShotKind::Buffalo); return true;
    case 20: make(ShotKind::Coin); return true;
    case 22: make(ShotKind::Missile); return true;
    case 40: case 41: case 42: make(ShotKind::Vial); return true;
    case 46: {
      HandShot& s = make(e->effect == 56 ? ShotKind::HolbeinArc : ShotKind::HolbeinCut);
      s.param = 0;
      return true;
    }
    case 47: make(ShotKind::Dynamite); return true;
    default: return false;
  }
}

bool step_thrown(HandShot& s, HandShots& all, HandContext& c) {
  switch (s.kind) {
    case ShotKind::Star: step_star(s, all, c); return true;
    case ShotKind::StarFlame: step_star_flame(s, all, c); return true;
    case ShotKind::Tnt: step_tnt(s, all, c); return true;
    case ShotKind::TntBlast: step_tnt_blast(s, all, c); return true;
    case ShotKind::Bwaka: step_bwaka(s, all, c); return true;
    case ShotKind::Boomerang: step_boomerang(s, all, c); return true;
    case ShotKind::Javelin: step_javelin(s, all, c); return true;
    case ShotKind::IronBall: step_iron_ball(s, all, c); return true;
    case ShotKind::Runesword: step_runesword(s, all, c); return true;
    case ShotKind::RuneEcho: step_rune_echo(s, all, c); return true;
    case ShotKind::HeavenSword: step_heaven(s, all, c); return true;
    case ShotKind::HeavenPair: step_heaven_pair(s, all, c); return true;
    case ShotKind::HeavenCopy: step_heaven_copy(s, all, c); return true;
    case ShotKind::Slash: step_slash(s, all, c); return true;
    case ShotKind::ShotelThrow: step_shotel(s, all, c); return true;
    case ShotKind::Pentagram: step_pentagram(s, all, c); return true;
    case ShotKind::BatPentagram: step_bat_pentagram(s, all, c); return true;
    case ShotKind::BatBurst: step_bat_burst(s, all, c); return true;
    case ShotKind::Buffalo: step_buffalo(s, all, c); return true;
    case ShotKind::Coin: step_coin(s, all, c); return true;
    case ShotKind::CoinTails: step_coin_tails(s, all, c); return true;
    case ShotKind::Angel: step_angel(s, all, c); return true;
    case ShotKind::Feather: step_feather(s, all, c); return true;
    case ShotKind::Missile: case ShotKind::MissileHit: step_missile(s, all, c); return true;
    case ShotKind::Vial: step_vial(s, all, c); return true;
    case ShotKind::VialMonster: step_vial_monster(s, all, c); return true;
    case ShotKind::VialShot: step_vial_shot(s, all, c); return true;
    case ShotKind::VialBat: step_vial_bat(s, all, c); return true;
    case ShotKind::VialThrow: step_vial_throw(s, all, c); return true;
    case ShotKind::Dynamite: step_dynamite(s, all, c); return true;
    case ShotKind::Blast: step_blast(s, all, c); return true;
    case ShotKind::HolbeinCut: step_holbein_cut(s, all, c); return true;
    case ShotKind::HolbeinArc: step_holbein_arc(s, all, c); return true;
    default: return false;
  }
}

}  // namespace rq::shots
