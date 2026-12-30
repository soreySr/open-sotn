// The game's side of the familiars (familiar.h): who is out, what it can
// see and what comes of what it asks for.
#include <algorithm>

#include "requiem/game.h"
#include "requiem/sfx_ids.h"

namespace rq {
namespace {
constexpr int kFamiliarSlot = 14;  // the first of its arms among an enemy's attackers (Enemy::immune_for)
}  // namespace

// A scene or a walk that leads him: the familiars hold back and hold their
// tongues.
bool Game::led_by_scene() const {
  return run_.active || door_.active || red_door_control() || death_.active || maria_.walker || clock_meeting_.guide ||
         hip_meeting_.guide || chapel_meeting_.holding() || arena_scene_.guide || richter_scene_.guide || dream_scene_.holding() || dialogue_.active ||
         librarian_.locked || warp_.holds_player() || mechanisms_.pad_active;
}

// The original's number of a castle flag, for the places a familiar minds.
bool Game::castle_flag(int n) const {
  const CastleFlags& f = castle_flags_;
  switch (n) {
    case 0x20: return f.has(UpperFlag::OlroxWall);
    case 0x42: return f.has(UpperFlag::SpikesLit);
    case 0x50: return f.has(UpperFlag::MineSwitch);
    case 0x70: return f.lib_shelf;
    case 0x81: return f.lab_wall;
    case 0x82: return f.lab_floor;
    case 0xA1: return f.nz1_lower_wall;
    case 0xA2: return f.nz1_upper_wall;
    case 0xC4: return f.no4_floor;
    case 0xC6: return f.no4_wall;
    default: return false;
  }
}

FamiliarContext Game::familiar_context() {
  FamiliarContext c;
  c.room = &room_;
  c.player = &player_;
  c.status = &status_;
  c.items = &items_;
  c.origin_x = c.camera_x = cam_x_;
  c.origin_y = c.camera_y = cam_y_;
  c.clock = uint32_t(frame_);
  c.whose = relics_.familiar();
  c.calm = !led_by_scene();
  const ContactFlags& at = player_.contact;
  c.moving = (player_.vy < 0 && !at.ground) || (player_.vy > 0 && !at.ceiling) || (player_.vx < 0 && !at.wall_left) ||
             (player_.vx > 0 && !at.wall_right);
  c.restless = c.moving || player_.state != PlayerState::Stand || player_.state != state_seen_ || player_.sub != sub_seen_ ||
               (player_.sub != sub::STAND && player_.sub != sub::CHAIR_SIT);
  c.fired = player_.fired_fireball;
  c.dead = dying_ > 0 && status_.hp <= 0;
  c.poisoned = status_.poison > 0;
  c.hurt_by = hurt_by_;
  c.sword_given = castle_flags_.has(UpperFlag::SwordGiven);
  c.sword_thanked = castle_flags_.has(UpperFlag::SwordBack);
  const int aside = view_extra() / 2;
  for (Enemy& e : enemies_) {
    if (e.gone || !e.can_be_hit() || e.hp <= 0 || e.hp >= 0x7000) continue;
    const int ex = fx_floor(e.x), ey = fx_floor(e.y), sx = ex - cam_x_, sy = ey - cam_y_;
    if (sx < -16 - aside || sx > ORIGINAL_SCREEN_W + 16 + aside || sy < 0 || sy > 240) continue;
    if (!e.serial) e.serial = ++enemy_serials_;
    c.targets.push_back({e.serial, ex, ey, e.hp, e.flip, (e.hitbox_state & 8) != 0});
  }
  c.margin = view_extra() / 2;
  c.save_or_scene = room_.save_room || !c.calm;
  c.voice = &familiar_voice_;
  c.song = &familiar_song_;
  c.may_sing = !c.save_or_scene && !familiar_voice_.active() && !confession_bells_ && !mechanisms_.hush && !loaded_quiet_ &&
               !room_.loading_room;
  c.random = [this] { return int(next_random() >> 16) & 0x7FFF; };
  c.strike = [this, which = c.whose](int spell) {
    HitStats s = spell_stats(spell);
    s.attack *= status_.familiars[size_t(which)].level * 4 / 95 + 1;
    return s;
  };
  c.flag = [this](int n) { return castle_flag(n); };
  c.found = [this](int n) { return relics_.has(n); };
  return c;
}

// The card switched on brings its familiar down from above; into another
// room it comes with him.
void Game::call_familiar(Familiar::Arrival how) {
  familiar_kind_ = relics_.familiar();
  familiar_room_ = room_changes_;
  familiar_holds_ = familiar_busy_ = false;
  familiar_song_.cut();
  familiar_ = Familiar::make(familiar_kind_);
  if (!familiar_) return;
  if (how == Familiar::CALLED) {
    Status::FamiliarGrowth& grown = status_.familiars[size_t(relics_.familiar())];
    grown.calls = std::min(grown.calls + 1, 9999);
  }
  FamiliarContext c = familiar_context();
  familiar_->arrive(c, how);
}

void Game::settle_familiar() {
  if (familiar_kind_ != relics_.familiar() || familiar_room_ != room_changes_) call_familiar(Familiar::ARRIVED);
}

void Game::update_familiar() {
  settle_familiar();
  familiar_voice_.update();
  familiar_song_.update();
  if (!familiar_ || hands_.holds_world()) return;
  if (familiar_voice_.active() && led_by_scene()) familiar_voice_.stop();
  if (familiar_song_.active() && led_by_scene()) familiar_song_.stop();
  FamiliarContext c = familiar_context();
  hurt_by_ = 0;
  familiar_->update(c);
  state_seen_ = player_.state;
  sub_seen_ = player_.sub;
  familiar_holds_ = c.hold_world;
  familiar_busy_ = c.busy;
  for (const FamiliarSound& s : c.sounds) {
    if (s.volume >= 0x7F && !s.pan) play_sfx(s.id);
    else play_sfx(s.id, s.volume, s.pan);
  }
  for (const FamiliarContext::Spot& at : c.fireballs) shoot_fireball(fx_from_int(at.x), at.y);
  if (c.shake) shake_.start(CameraShake::Medium);  // the faerie's hammer
  if (c.drink) start_drink(c.drink);
  if (c.wake_stone && player_.state == PlayerState::Stone) {
    player_.stone_wriggles = 1;
    player_.stone_struck = true;
  }
  if (c.saving) dying_ = std::max(dying_, DEATH_LIMIT);
  player_.death_held = c.saving && c.hold_world;
  if (c.restored) {  // back on his feet, everything he had about him gone
    dying_ = 0;
    status_.hp = status_.hp_max;
    status_.mp = status_.mp_max;
    status_.curse = status_.poison = 0;
    hands_.clear();
    subs_.shots.clear();
    player_.rise_again();
    player_.invincible_timer = std::max(player_.invincible_timer, 0x60);  // TODO(verify): how long he can't be hurt
  }
  if (c.give_sword) {
    castle_flags_.set(UpperFlag::SwordGiven);
    status_.add_item(items_, item::SWORD_FAMILIAR, true);
  }
  if (c.thanked) castle_flags_.set(UpperFlag::SwordBack);
  if (c.put_away) {
    relics_.call_familiar(-1);
    call_familiar(Familiar::ARRIVED);  // nobody
  }
}

// What it strikes this frame, with everything else's blows.
void Game::familiar_hits() {
  if (!familiar_) return;
  std::vector<FamiliarContext::Spot> souls;
  for (const FamiliarBlow& b : familiar_->blows) {
    if ((b.stats.hit_effect & 0x7F) == 7) {  // a push, not a blow
      mechanisms_.demon_push(b.box);
      continue;
    }
    const int slot = kFamiliarSlot + b.arm;
    for (Enemy& e : enemies_) {
      if (e.gone || e.defeated || !e.can_be_hit() || e.immune_for[size_t(slot)]) continue;
      if (b.stats.hitbox_state & 0x80) {
        const int sx = fx_floor(e.x) - cam_x_, sy = fx_floor(e.y) - cam_y_;
        if (sx < -view_extra() / 2 || sx > ORIGINAL_SCREEN_W + view_extra() / 2 || sy < 0 || sy > 240) continue;
      } else if (!overlaps(b.box, e.body())) {
        continue;
      }
      const int ex = fx_floor(e.x), ey = fx_floor(e.y), effect = b.stats.hit_effect & 0x7F;
      const bool soul = effect == 2 || (effect == 6 && (e.hitbox_state & 0x20));
      if (hit_enemy(e, slot, b.stats.attack, b.stats.element, b.stats.crit, b.stats.stun, b.stats.invincible,
                    b.stats.hit_effect, b.from_x > ex, b.stats.hitbox_state & 0x80 ? Rect{} : b.box) == 1 && soul)
        souls.push_back({ex, ey});
    }
    if (b.stats.hitbox_state & 0x80) continue;
    mechanisms_.attack(b.box, b.stats.attack, b.stats.invincible);
    for (Prop& p : props_)
      if (const Rect there = p.hitbox(); !there.empty() && overlaps(b.box, there)) break_prop(p);
  }
  if (souls.empty()) return;
  HandContext c = hand_context(0, 0);
  for (const auto& s : souls) hands_.soul_orb(s.x, s.y, c);
}

}  // namespace rq
