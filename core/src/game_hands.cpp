// What an attack press does, and the game's side of everything that leaves
// Alucard's hands (hand_shots.h): the numbers they hit with, what they cost,
// what they ask back. The order of the choices follows the original's
// attack check (sotn-decomp: src/dra/6E42C.c func_8010EB5C, func_8010EDB8,
// CheckChainLimit; 5D5BC.c GetEquipProperties, func_800FE3C4, GetSpellDef;
// US), written as our own.
//
// One press, in this order:
// 1. a spell, when its directions are done (hand_commands.h);
// 2. Up held: the sub-weapon, for hearts. None, too few, or too many out
//    already: the weapon instead;
// 3. both hands at once: the two weapons' joint attack, if they have one;
// 4. the weapon's special move, when its directions are done;
// 5. the item itself.
// An item of limit 128 needs the swing before it to be past its lock; the
// others count the pieces of theirs that are out.
#include <algorithm>
#include <cmath>

#include "requiem/game.h"
#include "requiem/sfx_ids.h"

namespace rq {
namespace {

constexpr int MOJO_MAIL = 0x15, BRILLIANT_MAIL = 0x14, STAUROLITE = 0x3D, HEART_BROACH = 0x4D, DUPLICATOR = 0x54;
constexpr int BODY_ARMOUR = 2, ACCESSORY = 4;  // Status::count's kinds
constexpr int SWORD_OF_DAWN = 17, ESTOC = 95, MURAMASA = 141;
constexpr int FIRST_PAIR = 0xAA, LAST_PAIR = 0xD8;
constexpr int KIND_THROWN = 129, KIND_THROWN_LOW = 130, KIND_DRUNK = 131, KIND_EATEN = 132, KIND_FLASHING = 134, KIND_WARP = 135;

bool on_foot(PlayerState s) { return s == PlayerState::Stand || s == PlayerState::Walk; }

}  // namespace

int Game::heart_cost(int sub) const {
  const int broaches = status_.count(items_, HEART_BROACH, ACCESSORY);
  int cost = subweapon_table_.defs[size_t(std::clamp(sub, 0, 12))].hearts;
  if (broaches == 1) cost /= 2;
  if (broaches == 2) cost /= 3;
  return std::max(1, cost);
}

HitStats Game::sub_stats(int sub) {
  const SubweaponDef& d = subweapon_table_.defs[size_t(std::clamp(sub, 0, 12))];
  HitStats h;
  h.attack = d.attack;
  if (status_.count(items_, BRILLIANT_MAIL, BODY_ARMOUR)) h.attack += 10;
  if (sub == subweapon::CROSS) h.attack *= 1 + status_.count(items_, STAUROLITE, ACCESSORY);
  h.attack += (status_.stats_total[stat::INT] * 2 + rand8() % 12) / 10;
  h.element = d.element ? d.element : 0x20;
  h.stun = d.stun;
  h.invincible = d.invincible ? d.invincible : 16;
  h.hit_effect = d.hit_effect;
  return h;
}

HitStats Game::spell_stats(int spell) {
  const SpellDef& d = subweapon_table_.spells[size_t(std::clamp(spell, 0, 31))];
  HitStats h;
  h.attack = d.attack + (status_.stats_total[stat::INT] * 2 + rand8() % 12) / 10;
  if (status_.count(items_, MOJO_MAIL, BODY_ARMOUR)) h.attack += h.attack / 2;
  h.element = d.element ? d.element : 0x20;
  h.stun = d.stun;
  h.invincible = d.invincible ? d.invincible : 16;
  h.hit_effect = d.hit_effect;
  h.hitbox_state = d.hitbox_state ? d.hitbox_state : 2;
  return h;
}

// An item's numbers, or a special move's: its own attack with his strength
// and what he wears, like the hand's (Status::calc_attack).
HitStats Game::item_stats(int item, int hand) {
  HitStats h;
  const WeaponData::Equip* e = weapons_ ? weapons_->equip(item) : nullptr;
  if (!e) return h;
  h.attack = status_.calc_attack(items_, item, status_.equipment[size_t(1 - hand)], e->attack);
  if (status_.poison > 0) h.attack /= 2;
  h.element = e->element ? e->element : 0x20;
  const int own = item < item::NUM_HAND ? items_.hand_item(item).critical : 0;
  h.crit = std::clamp(own + int(std::sqrt(double(status_.stats_total[stat::LCK] * 2 + (rand8() & 15)))) - 5, 0, 255);
  h.stun = e->stun;
  h.invincible = e->invincibility ? e->invincibility : 10;
  h.hit_effect = e->hit_effect;
  h.hitbox_state = e->hitbox_state;
  return h;
}

HandContext Game::hand_context(uint16_t held, uint16_t pressed) {
  HandContext c;
  c.room = &room_;
  c.player = &player_;
  c.weapons = weapons_.get();
  c.cam_x = cam_x_;
  c.cam_y = cam_y_;
  c.view_w = view_w_;
  c.clock = uint32_t(frame_);
  c.held = held;
  c.pressed = pressed;
  c.random = [this] { return rand8(); };
  c.item_stats = [this](int item, int hand) { return item_stats(item, hand); };
  c.sub_stats = [this](int sub) { return sub_stats(sub); };
  c.spell_stats = [this](int spell) { return spell_stats(spell); };
  c.pay_hearts = [this](int cost) {
    if (status_.hearts < cost) return false;
    status_.hearts -= cost;
    return true;
  };
  c.metamorphosis = status_.metamorphosis > 0;
  // What can be aimed at: in view, able to be struck, and not one of the
  // things that only look like enemies.
  for (Enemy& e : enemies_) {
    if (e.gone || !e.can_be_hit() || e.hp <= 0 || e.hp >= 0x7000) continue;
    const int x = fx_floor(e.x), y = fx_floor(e.y), sx = x - cam_x_, sy = y - cam_y_;
    if (sx < -16 || sx > view_w_ + 16 || sy < 0 || sy > 240) continue;
    if (!e.serial) e.serial = ++enemy_serials_;
    c.targets.push_back({e.serial, x, y});
  }
  return c;
}

// What the pieces asked for while they moved.
void Game::settle_hands(HandContext& c) {
  for (const HandSound& s : c.sounds) {
    if (s.volume >= 0x7F) play_sfx(s.id);
    else play_sfx(s.id, s.volume, 0);
  }
  if (c.shake) shake_.start(c.shake == 1 ? CameraShake::Small : c.shake == 2 ? CameraShake::Medium : CameraShake::Heavy);
  if (c.flash) { flash_ = c.flash; flash_colour_ = c.flash_colour; }
  if (c.hearts) status_.add_hearts(c.hearts);
  if (c.gold) status_.gold = std::min(999999, status_.gold + c.gold);
  if (c.protect) player_.invincible_timer = std::max(player_.invincible_timer, c.protect);
  if (c.stretch_metamorphosis) status_.metamorphosis = std::max(status_.metamorphosis, c.stretch_metamorphosis);
  if (c.heal > 0) {
    if (status_.hp < status_.hp_max)
      damage_numbers_.push_back({fx_floor(player_.x), fx_floor(player_.y) - 24, c.heal, 0, false, true});
    status_.hp = std::min(status_.hp_max, status_.hp + c.heal);
    hud_.hold();
    // The Muramasa in both hands remembers the blood it drank.
    if (both_hands(MURAMASA)) ++status_.blood_drunk;
  }
  if (c.blink) transform_fx_.start(TransformFx::FlashSlow);
  for (int code : c.shimmers) hero_lights_.shimmer(code);
  for (int look : c.outlines) hero_lights_.outline(look);
  for (int buff : c.given)
    if (const int word = word_for_buff(buff); word >= 0) hero_effects_.cue(player_, maker::WORD, word);
  if (c.blessing >= 0) bless(c.blessing, c);
}

bool Game::both_hands(int item) const {
  return status_.equipment[slot::HAND_1] == item && status_.equipment[slot::HAND_2] == item;
}

bool Game::within_limit(int item, int hand) const {
  const WeaponData::Equip* e = weapons_->equip(item);
  if (!e) return false;
  if (e->limit & 0x80) return !player_.swing_locked();
  return hands_.out(item, hand) + hand_items_.out(item, hand) < std::max(1, int(e->limit));  // (counted only once one is out, so 0 still lets one go)
}

// The joint attack of what the two hands hold (0: none), and whose hand it
// counts as.
int Game::pair_attack(int& hand) const {
  const WeaponData::Equip* right = weapons_->equip(status_.equipment[slot::HAND_1]);
  const WeaponData::Equip* left = weapons_->equip(status_.equipment[slot::HAND_2]);
  if (!right || !left) return 0;
  uint32_t shared = right->pair_sub & left->pair_main;
  hand = shared ? 0 : 1;
  shared |= right->pair_main & left->pair_sub;
  if (!shared) return 0;
  for (int i = FIRST_PAIR; i <= LAST_PAIR; ++i)
    if (const WeaponData::Equip* e = weapons_->equip(i); e && (e->pair_sub & shared)) return i;
  return 0;
}

// One less of what a hand holds, if it is the kind that is used up: another
// from the inventory takes its place, or the hand empties.
void Game::spend_hand_item(int hand) {
  const size_t at = size_t(hand ? slot::HAND_2 : slot::HAND_1);
  const int item = status_.equipment[at];
  const WeaponData::Equip* e = weapons_ ? weapons_->equip(item) : nullptr;
  if (!e || !e->used_up || status_.count(items_, DUPLICATOR, ACCESSORY)) return;
  if (status_.hand_count[size_t(item)] > 0) --status_.hand_count[size_t(item)];
  else status_.equipment[at] = item::EMPTY_HAND;
  status_.make_all(items_);
}

// Which of a hand's attacks the press is for: a special move or the item.
// 0 with nothing to do (its pieces are all out).
int Game::choose_attack(int hand) {
  const int held_item = status_.equipment[size_t(hand ? slot::HAND_2 : slot::HAND_1)];
  const WeaponData::Equip* e = weapons_->equip(held_item);
  if (!e) return -1;
  const bool forward = commands_.ready(HandCommands::BACK_FORWARD);
  // A weapon with one move for both commands alternates with it instead (the
  // Combat Knife): after one, the other.
  if (e->back_forward && e->back_forward == e->quarter_circle) {
    if (last_attack_ == held_item && within_limit(e->back_forward, hand)) return e->back_forward;
    if (last_attack_ == e->back_forward && within_limit(held_item, hand)) return held_item;
  }
  if (commands_.ready(HandCommands::QUARTER_CIRCLE) && e->quarter_circle && player_.contact.ground &&
      !(held_item == SWORD_OF_DAWN && player_.contact.slope != SlopeKind::None)) {
    const WeaponData::Equip* m = weapons_->equip(e->quarter_circle);
    if (m && within_limit(e->quarter_circle, hand) && status_.mp >= m->mp) return e->quarter_circle;
  }
  if (forward && e->back_forward && within_limit(e->back_forward, hand)) return e->back_forward;
  return within_limit(held_item, hand) ? held_item : -1;
}

bool Game::cast_spell(uint16_t pressed) {
  if (!(pressed & (BTN_ATTACK | BTN_ATTACK2)) || !subweapon_table_.spells_loaded || player_.swing_locked()) return false;
  const bool foot = on_foot(player_.state), low = player_.state == PlayerState::Crouch;
  const struct { HandCommands::Id command; int spell; bool now; } kSpells[] = {
      {HandCommands::DARK_METAMORPHOSIS, spell::DARK_METAMORPHOSIS, foot},
      {HandCommands::SUMMON_SPIRIT, spell::SUMMON_SPIRIT, low},
      {HandCommands::HELLFIRE, spell::HELLFIRE, foot || low},
      {HandCommands::TETRA_SPIRIT, spell::TETRA_SPIRIT, low},
      {HandCommands::SOUL_STEAL, spell::SOUL_STEAL, foot},
      {HandCommands::SWORD_BROTHERS, spell::SWORD_BROTHERS, low},
  };
  for (const auto& k : kSpells) {
    const int cost = subweapon_table_.spells[size_t(k.spell)].mp;
    if (!k.now || !commands_.ready(k.command) || status_.mp < cost) continue;
    status_.mp -= cost;
    status_.learn_spell(k.spell);  // casting one teaches it
    commands_.used(k.command);
    player_.start_spell(k.spell);
    cast_timer_ = 4;
    HandContext c = hand_context(0, 0);
    switch (k.spell) {
      case spell::DARK_METAMORPHOSIS:
        status_.metamorphosis = 0x400 + 4 * status_.stats_total[stat::INT];
        c.sound(sfx::VO_ALU_DARK_META);
        c.sound(sfx::UI_MP_FULL);
        c.flash = 0x12;
        c.flash_colour = {0x7F, 0, 0};
        c.outlines.push_back(hero_outline::METAMORPHOSIS);
        hands_.cast(k.spell, c);
        break;
      case spell::SOUL_STEAL:  // goes off later in the pose (launch_attack)
        c.sound(sfx::VO_ALU_SOUL_STEAL);
        c.flash = 0x12;
        c.flash_colour = {0x7F, 0x7F, 0x7F};
        break;
      case spell::HELLFIRE: hands_.cast(k.spell, c); break;
      case spell::SWORD_BROTHERS:  // the sword's own to carry out
        if (familiar_) {
          FamiliarContext f = familiar_context();
          familiar_->great_spell(f);
        }
        c.outlines.push_back(hero_outline::SWORD_BROTHERS);
        break;
      default:
        c.sound(sfx::VO_ALU_ATTACK_D);
        hands_.cast(k.spell, c);
        break;
    }
    settle_hands(c);
    return true;
  }
  return false;
}

// Before his update: what the press is for, as an order to him. True if a
// spell took the press.
bool Game::decide_attack(uint16_t held, uint16_t pressed) {
  launch_ = Launch{};
  player_.order = Player::Order{};
  player_.ordered = weapons_ != nullptr;  // without the disc's weapons: the stand-in sword
  commands_.update(held, pressed, player_.facing_left, player_.low_ceiling != 0);
  if (relics_.familiar() != Familiar::SWORD) commands_.used(HandCommands::SWORD_BROTHERS);
  if (player_.hit_pending || !player_.can_swing() || dying_ || hands_.holds_world()) return false;
  if (player_.input_lock_timer > 0) return false;
  if (cast_spell(pressed)) return true;

  uint16_t buttons = pressed & (BTN_ATTACK | BTN_ATTACK2);
  if (!buttons) return false;
  // The sub-weapon.
  const int sub = status_.subweapon;
  if ((held & BTN_UP) && subweapon_table_.loaded && sub > 0 && sub <= subweapon::AGUNEA) {
    const SubweaponDef& d = subweapon_table_.defs[size_t(sub)];
    const bool stopped = sub == subweapon::STOPWATCH && subs_.time_stop;
    if (status_.hearts < heart_cost(sub)) {
      // The owner wants nothing to come of it: no pose, no cry, no swing. (The
      // original attacks with that button's hand instead.) A shield still
      // comes up, since that is no attack: Player::update_guard sees the press.
      player_.ordered = true;
      return false;
    }
    if (subs_.out(sub) + hands_.out_sub(sub) < d.chain && !stopped) {
      player_.order.kind = Player::Order::Pose;
      player_.order.anim = d.anim;
      launch_ = {Launch::Sub, sub, 0, false};
      player_.ordered = true;
      return false;
    }
  }
  if (!weapons_) {
    for (int h = 1; h >= 0; --h)
      if (const int it = status_.equipment[size_t(h)]; (buttons & (h ? BTN_ATTACK2 : BTN_ATTACK)) && HandItems::usable(it)) {
        player_.throw_request = HandItems::anim_for(it);
        player_.throw_button = h ? BTN_ATTACK2 : BTN_ATTACK;
        using_hand_ = h;
      }
    return false;
  }
  // A shield already held up counts as pressed with the other hand's button.
  if (!player_.guarding)
    for (int h = 0; h < 2; ++h)
      if (player_.shield_in_hand(h) && (held & (h ? BTN_ATTACK2 : BTN_ATTACK))) buttons |= h ? BTN_ATTACK2 : BTN_ATTACK;

  int item = -1, hand = buttons & BTN_ATTACK ? 0 : 1;
  bool pair = false;
  if (buttons == (BTN_ATTACK | BTN_ATTACK2) && !player_.low_ceiling) {
    int whose = 0;
    const int joint = pair_attack(whose);
    const WeaponData::Equip* e = joint ? weapons_->equip(joint) : nullptr;
    if (e && within_limit(joint, whose) && status_.mp >= e->mp) {
      item = joint;
      hand = whose;
      pair = true;
    }
  }
  if (item < 0) item = choose_attack(hand);
  const WeaponData::Equip* e = item >= 0 ? weapons_->equip(item) : nullptr;
  if (!e || e->shield()) return false;  // (the guard is Player::update_guard's)
  if (item == hand_item::LIBRARY_CARD) {
    if (use_library_card()) spend_hand_item(hand);
    return false;
  }
  const bool drinks = HandItems::is_drink(item);
  if (drinks && hand_items_.drink.item) return false;  // one at a time
  if (e->category == item::MEDICINE && e->weapon < 0 && !drinks) return false;

  Player::Order& o = player_.order;
  o.item = item;
  o.hand = hand;
  o.anim = e->player_anim;
  int kind = e->kind;
  // The Shotel's own swing needs it in his hand: while it is out flying he
  // punches.
  if (kind == 12 && e->quarter_circle &&
      (!within_limit(e->quarter_circle, 0) || !within_limit(e->quarter_circle, 1))) {
    o.item = item = item::EMPTY_HAND;
    e = weapons_->equip(item);
    if (!e) return false;
    kind = e->kind;
  }
  const bool cursed = status_.curse > 0;
  const bool clumsy = (kind == 13 || (kind == 29 && item_stats(item, hand).attack < 11)) && (rand8() & 7) == 0;
  launch_ = {Launch::Item, item, hand, pair};
  if (cursed && item != item::EMPTY_HAND && !drinks) launch_.kind = Launch::Fumble;
  if (item == ESTOC && player_.low_ceiling) return false;
  if (kind < 128) {
    if (kind == kind::HELD_TO_END && !on_foot(player_.state) && player_.state != PlayerState::Crouch) {
      launch_ = Launch{};
      return false;
    }
    o.kind = Player::Order::Swing;
    o.fumble = clumsy;
  } else if (launch_.kind == Launch::Fumble) {
    // Cursed, throwing is a stumble too.
    o.kind = Player::Order::Swing;
    o.item = item::EMPTY_HAND;
  } else if (kind == KIND_WARP) {
    o.kind = Player::Order::Warp;
  } else {
    o.kind = Player::Order::Pose;
    o.crouch_pose = kind != KIND_DRUNK;
  }
  return false;
}

// After his update: the order was carried out, so the thing itself is made
// and paid for.
void Game::launch_attack(uint16_t held, uint16_t pressed) {
  HandContext c = hand_context(held, pressed);
  auto shout = [&](int one_in) {  // half the time, one of his four attack shouts
    const int r = rand8() % one_in;
    if (r < 4) c.sound(sfx::VO_ALU_ATTACK_A + r);
  };
  const int what = launch_.what, hand = launch_.hand;
  if (launch_.kind != Launch::None && (player_.obeyed || launch_.kind == Launch::Item)) {
    if (launch_.kind == Launch::Sub) {
      subs_.held_by_others = hands_.sub_slots();
      const bool thrown = subs_.throw_from(what, player_, shot_ids_) || hands_.throw_sub(what, c);
      if (thrown) {
        status_.hearts = std::max(0, status_.hearts - heart_cost(what));
        threw_timer_ = 4;
        shout(8);
      }
    } else if (launch_.kind == Launch::Fumble) {
      hero_lights_.outline(hero_outline::FUMBLE);  // nothing comes of it, and nothing is used up
    } else if (const WeaponData::Equip* e = weapons_->equip(what); e && player_.obeyed) {
      const int kind = e->kind;
      if (e->mp > 0 && status_.mp >= e->mp) status_.mp -= e->mp;
      if (!player_.swing.failed || player_.order.kind != Player::Order::Swing) hands_.use_item(what, hand, c);
      if (HandItems::is_drink(what)) start_drink(what);
      if (HandItems::is_food(what)) hand_items_.toss(what, hand, player_, [this] { return rand8(); });
      spend_hand_item(hand);
      if (launch_.pair) spend_hand_item(1 - hand);
      last_attack_ = what;
      if (player_.order.kind == Player::Order::Swing && player_.swing.failed) {
        // (his grunt is the swing's own sound)
      } else if (kind == KIND_WARP) {
        c.sound(sfx::VO_ALU_ATTACK_C);
      } else if (kind >= kind::WIND_UP && kind <= kind::SHORT_WIND_UP && kind != kind::FIST_MOVE) {
        c.sound(sfx::VO_ALU_ATTACK_B);
      } else if (kind != 8 && kind != 9 && kind != 10 && kind != kind::FIST_MOVE && kind != KIND_DRUNK && kind != KIND_EATEN) {
        shout(8);
      }
      // The two that flash him white as they fly (Holbein's, the knuckles).
      if (kind == KIND_FLASHING) transform_fx_.start(TransformFx::FlashQuick);
      player_.weapon_item = status_.equipment[slot::HAND_1];
      player_.weapon_item2 = status_.equipment[slot::HAND_2];
    }
  }
  if (player_.state == PlayerState::Spell && player_.spell_let_go) {
    if (player_.spell == spell::SOUL_STEAL) {
      c.sound(sfx::UI_MP_FULL);
      c.outlines.push_back(hero_outline::SOUL_STEAL);
      hands_.cast(spell::SOUL_STEAL, c);
    } else if (player_.spell == spell::HELLFIRE) {
      cast_timer_ = 4;
      HandShot& glow = hands_.add(ShotKind::RedGlow, c);
      glow.loose = true;
      glow.t = 14;
    }
  }
  settle_hands(c);
  launch_ = Launch{};
}

// Everything in flight, once a frame.
void Game::update_hands(uint16_t held, uint16_t pressed) {
  if (cast_timer_ > 0) --cast_timer_;
  if (flash_ > 0) --flash_;
  if (status_.metamorphosis > 0) {
    --status_.metamorphosis;
    if (player_.state == PlayerState::Hit && player_.state_timer <= 1) status_.metamorphosis = 0;  // a blow ends it
  }
  if (both_hands(MURAMASA)) status_.metamorphosis = std::max(status_.metamorphosis, 0x20);
  if (status_.step_buffs()) status_.make_all(items_);
  step_blade_glow();
  if (player_.swing.active && player_.swing.id != blood_swing_.swing)
    blood_swing_ = {player_.swing.id, holds_gurthang() && status_.metamorphosis > 0};
  HandContext c = hand_context(held, pressed);
  hands_.hellfire = player_.state == PlayerState::Spell ? hands_.hellfire : 0;
  hands_.update(c);
  player_.beam = hands_.hellfire;
  if (player_.state != PlayerState::Spell) player_.vanished = false;
  if (player_.state == PlayerState::SwordWarp) player_.warp_over = !player_.shadow.on;
  settle_hands(c);
}

// The pieces' part of who hits whom.
void Game::hands_hit() {
  struct Taken { int x, y; };
  std::vector<Taken> souls, bloods;
  for (HandShot& s : hands_.shots) {
    if (!s.can_hit()) continue;
    const Rect box = s.box();
    const bool everywhere = s.stats.hitbox_state & 0x80;
    const int slot = std::clamp(s.slot, 0, int(std::tuple_size_v<decltype(Enemy::immune_for)>) - 1);
    for (Enemy& e : enemies_) {
      if (e.gone || e.defeated || !e.can_be_hit() || e.immune_for[size_t(slot)]) continue;
      const int ex = fx_floor(e.x), ey = fx_floor(e.y);
      if (everywhere) {
        const int sx = ex - cam_x_, sy = ey - cam_y_;
        if (sx < 0 || sx > view_w_ || sy < 0 || sy > 240) continue;
      } else if (!overlaps(box, e.body())) {
        continue;
      }
      const int effect = s.stats.hit_effect & 0x7F;
      const bool gives_soul = effect == 2 || (effect == 6 && (e.hitbox_state & 0x20));
      const bool bleeds = (s.stats.element & 0x40) && (e.flags & eflag::BLOOD);
      const int struck = hit_enemy(e, slot, s.stats.attack, s.stats.element, s.stats.crit, s.stats.stun,
                                   s.stats.invincible, s.stats.hit_effect, fx_floor(s.x) > ex);
      if (!struck) continue;
      if (s.hit != 1) s.hit = struck;
      if (!e.serial) e.serial = ++enemy_serials_;
      s.target = s.kind == ShotKind::Agunea ? e.serial : s.target;
      if (struck == 1 && gives_soul) souls.push_back({ex, ey});
      if (struck == 1 && bleeds) bloods.push_back({ex, ey});
    }
    if (everywhere) continue;
    mechanisms_.attack(box, s.stats.attack, s.stats.invincible);
    for (Prop& p : props_) {
      const Rect there = p.hitbox();
      if (!there.empty() && overlaps(box, there)) { break_prop(p); s.hit = 1; }
    }
  }
  if (souls.empty() && bloods.empty()) return;
  HandContext c = hand_context(0, 0);
  for (const Taken& t : souls) hands_.soul_orb(t.x, t.y, c);
  for (const Taken& t : bloods) hands_.blood(t.x, t.y, c);
}

// The Shield Rod's blessings (the records' effect 86 brings them).
void Game::bless(int which, HandContext& c) {
  constexpr Status::Buff kGives[] = {Status::MORE_DEF, Status::MORE_ATTACK, Status::MORE_INT,
                                     Status::LESS_FIRE, Status::LESS_THUNDER, Status::LESS_DARK};
  if (which == blessing::SHIELD_POWER) { status_.shield_power = Status::BUFF_FRAMES; return; }
  if (which < 0 || which >= int(std::size(kGives))) return;
  status_.buffs[kGives[which]] = Status::BUFF_FRAMES;
  status_.make_all(items_);
  hands_.bless(which, c);
}

bool Game::shield_strikes() const { return status_.shield_power > 0 && shield_.up() && shield_.item == item::ALUCARD_SHIELD; }

// It lasts while the shield is held up, and drinks his magic: the cards fly
// off when either has run out.
void Game::step_shield_power() {
  if (status_.shield_power <= 0 || shield_.item != item::ALUCARD_SHIELD || !shield_.visible() || shield_.flying()) return;
  if (frame_ % 16 == 0) status_.mp = std::max(0, status_.mp - 1);
  if (!shield_.up() || (--status_.shield_power > 0 && status_.mp > 0)) return;
  status_.shield_power = 0;
  HandContext c = hand_context(0, 0);
  hands_.bless(blessing::SHIELD_POWER, c);
  settle_hands(c);
}

}  // namespace rq
