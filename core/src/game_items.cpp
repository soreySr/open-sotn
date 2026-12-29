// What Alucard's food, drinks and equipment do for him: health and cures,
// the potions' stats, the Library Card, and what some of the things he wears
// do by themselves. (The parts that belong to a blow, a drop or a stat are
// where those are worked out: status.cpp and game.cpp.)
#include <algorithm>

#include "requiem/collision.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {
namespace {
const GameTable<int32_t> kCloaks("hero.cloaks", 20);  // cloak, palette program; -1: any other
}  // namespace

void Game::untouchable(int frames) {
  player_.invincible_timer = std::max(player_.invincible_timer, frames);
  player_.unblinking = std::max(player_.unblinking, frames);
}

void Game::heal_shown(int amount) {
  damage_numbers_.push_back({fx_floor(player_.x), fx_floor(player_.y) - 24, amount, 0, false, true});
  if (player_.state == PlayerState::Stone) return;
  hero_lights_.shimmer(hero_light::HEAL_A);
  hero_lights_.shimmer(hero_light::HEAL_B);
}

void Game::heal(int amount, bool loud) {
  status_.hp = std::min(status_.hp_max, status_.hp + amount);
  hud_.hold();
  if (loud) {
    play_sfx(sfx::HEALTH_PICKUP);
    heal_shown(amount);
    return;
  }
  damage_numbers_.push_back({fx_floor(player_.x), fx_floor(player_.y) - 24, amount, 0, false, true});
  hero_lights_.shimmer(hero_light::HEAL_B);
}

bool Game::start_drink(int item) {
  if (!HandItems::is_drink(item) || hand_items_.drink.item) return false;
  const WeaponData::Equip* e = weapons_ ? weapons_->equip(item) : nullptr;
  const int which = e ? e->param : -1;
  const DrinkEffect does = drink_effect(which);
  hand_items_.drink = {item, does.frames ? does.frames : HandItems::kDrinkFrames};
  if (!does.frames) {  // without the disc's cues
    play_sfx(sfx::TRANSFORM);
    untouchable(64);
    return true;
  }
  if (does.does < Status::BUFFS) {
    status_.buffs[size_t(does.does)] = Status::BUFF_FRAMES;
    status_.make_all(items_);
  } else {
    untouchable(64);
  }
  HandContext c = hand_context(0, 0);
  hands_.drink(which, c);
  settle_hands(c);
  return true;
}

void Game::finish_drink(int item) {
  using namespace hand_item;
  // The Ankh of Life makes half as much again of a potion.
  const auto strong = [&](int hp) { return status_.worn(item::ANKH_OF_LIFE) ? hp + hp / 2 : hp; };
  switch (item) {
    case ANTIVENOM: status_.poison = std::min(status_.poison, 2); break;
    case UNCURSE: status_.curse = std::min(status_.curse, 2); break;
    case POTION: heal(strong(50), true); break;
    case HIGH_POTION: heal(strong(100), true); break;
    case ELIXIR: heal(status_.hp_max, true); break;
    case MANNA_PRISM: status_.mp = status_.mp_max; break;
    default: break;
  }
}

void Game::eat_and_drink() {
  hand_items_.update(room_, player_, [this] { return rand8(); });
  if (dying_) return;
  if (hand_items_.drunk) finish_drink(hand_items_.drunk);
  for (const HandItems::Eaten& e : hand_items_.eaten) heal(items_.hand_item(e.item).attack, true);
  if (hand_items_.dazed) {
    player_.input_lock_timer = std::max(player_.input_lock_timer, hand_items_.dazed);
    player_.locked_buttons = hand_items_.ducking ? BTN_DOWN : 0;
  }
  if (hand_items_.sickened) player_takes_hit(0, ELEMENT_POISON | 1, !player_.facing_left);
}

// What he wears that works by itself, and the red of a blow he shrugged off.
void Game::step_equipment() {
  if (red_tint_ > 0) player_.tint = --red_tint_ > 0 ? struck_colours_ : 0;
  step_armor();
  // The Healing Mail: a point of health for every 128 frames he walks.
  if (status_.worn(item::HEALING_MAIL) && player_.state == PlayerState::Walk) {
    if (++healing_mail_ >= 128) {
      healing_mail_ = 0;
      heal(1, false);
    }
  } else {
    healing_mail_ = 0;
  }
  // Vlad's relics (tooth, rib, ring, eye, heart), as they are switched on.
  const std::array<bool, 5> vlad{relics_.vlad[1], relics_.vlad[2], relics_.vlad[3], relics_.vlad[4], relics_.vlad[0]};
  const bool by_the_clock = status_.worn(item::SUNSTONE) || status_.worn(item::MOONSTONE) || status_.worn(item::WALK_ARMOR);
  if (vlad != status_.vlad || (by_the_clock && !(frame_ & 0x3F))) {
    status_.vlad = vlad;
    status_.make_all(items_);
  }
  // The Secret Boots, a sixteenth taller: but not in another shape, as
  // stone, or turned or bent by anything else.
  bool as_he_is = !player_.armored() && !dying_ && player_.stone_tilt == 0;
  switch (player_.state) {
    case PlayerState::Bat: case PlayerState::UnmorphBat: case PlayerState::Mist: case PlayerState::UnmorphMist:
    case PlayerState::Wolf: case PlayerState::UnmorphWolf: case PlayerState::Stone: as_he_is = false; break;
    default: break;
  }
  player_.stretch = as_he_is && status_.worn(item::SECRET_BOOTS) ? 0x110 : 0x100;
}

// The colours of the cloak he wears: a palette program for each (group 6),
// Joseph's with the player's own colours, the Twilight Cloak's glow besides.
void Game::update_cloak_colours() {
  constexpr int kGroup = 6, kJosephs = 0x11, kGlow = 0x415;
  if (!kCloaks.loaded() || palette_programs_.empty()) return;
  const MenuSettings& set = menu_.settings;
  std::vector<int> now{status_.equipment[slot::CLOAK], set.cloak_lining_reversed};
  now.insert(now.end(), set.cloak_colours.begin(), set.cloak_colours.end());
  if (now == cloak_shown_) return;
  cloak_shown_ = now;
  const int cloak = now[0];
  int code = 0;
  for (size_t i = 0; i < kCloaks.size() && !code; i += 2)
    if (kCloaks[i] == cloak || kCloaks[i] < 0) code = kCloaks[i + 1];
  if (cloak == item::REVERSE_CLOAK && set.cloak_lining_reversed) ++code;
  if (const auto p = palette_programs_.find(kJosephs); p != palette_programs_.end() && !p->second.frames.empty()) {
    const auto colours = set.josephs_colours();
    p->second.frames[0].colours.assign(colours.begin(), colours.end());
  }
  palette_fx_.stop(kGroup);
  palette_fx_.start(code);
  if (cloak == item::TWILIGHT_CLOAK) palette_fx_.start(kGlow);
}

// One colour of palette 0x100 is the rim round his picture. Its glow program
// runs all the time, between two colours the original sets as the spell (or
// two Muramasas) begins and ends (func_801092E8): black and red while it is
// on, else both clear. (Those the program has on your disc are never shown.)
void Game::update_red_rim() {
  constexpr int kRimGlow = 0x17;
  constexpr uint16_t kClear = 0, kBlack = 0x8000, kRed = 0x801F;
  const int red = status_.metamorphosis > 0;
  const auto glow = palette_programs_.find(kRimGlow);
  if (red == rim_shown_ || glow == palette_programs_.end()) return;
  rim_shown_ = red;
  bool brighter = false;
  for (PaletteProgram::Frame& f : glow->second.frames) {
    f.colours.assign(1, !red ? kClear : brighter ? kRed : kBlack);
    brighter = true;
  }
  palette_fx_.set(glow->second.frames.front().offset, red ? kBlack : kClear);
}

void Game::step_armor() {
  const bool worn = status_.worn(item::AXE_LORD_ARMOR);
  if (worn && !player_.armored() && !dying_) {
    switch (player_.state) {
      case PlayerState::Stand: case PlayerState::Walk: case PlayerState::Crouch: case PlayerState::Jump:
      case PlayerState::Fall: case PlayerState::HighJump: break;
      default: return;
    }
    player_.put_on_armor();
    if (armor_aloud_) {
      play_sfx(sfx::VO_ALU_WHAT);
      player_.input_lock_timer = 32;
      player_.locked_buttons = 0;
    }
  } else if (!worn && player_.armored()) {
    player_.take_off_armor();
  }
  armor_aloud_ = false;
}

// The stroke of its axe, with the numbers of spell record 11.
void Game::armor_hits() {
  constexpr int kAxeSpell = 11, kSlot = 0;
  if (player_.armor_struck) armor_axe_ = spell_stats(kAxeSpell);
  const Rect axe = player_.armor_axe();
  if (axe.empty()) return;
  for (Enemy& e : enemies_)
    if (!e.gone && !e.defeated && e.can_be_hit() && !e.immune_for[kSlot] && overlaps(axe, e.body()))
      hit_enemy(e, kSlot, armor_axe_.attack, armor_axe_.element, armor_axe_.crit, armor_axe_.stun, armor_axe_.invincible,
                armor_axe_.hit_effect, player_.x > e.x);
  for (Prop& p : props_)
    if (const Rect there = p.hitbox(); !there.empty() && overlaps(axe, there)) break_prop(p);
  mechanisms_.attack(axe, armor_axe_.attack, armor_axe_.invincible);
}

// Him in the armor: its own pictures, and lying knocked over, its feet.
void Game::draw_armor(FxList& out) const {
  constexpr int kColours = 0x2000 + 45 * 0x100, kFeet = 7, kPivotY = 0x14;
  const int x = fx_floor(player_.x), y = fx_floor(player_.y);
  SpriteDraw d;
  d.palette = kColours;
  d.flip = player_.facing_left;
  d.rotate = player_.armor_tilt;
  d.pivot_y = kPivotY;
  if (player_.state == PlayerState::ArmorHit && player_.sub == sub::ARMOR_DOWN)
    d.opacity = ((isin(player_.armor_flash) >> 7) - 0x40) & 0xFF;
  if (const int f = player_.anim.frame(); f > 0) out.sprite("weapon45", f, x, y, d, 1);
  if (player_.state != PlayerState::ArmorHit) return;
  const bool leaning = std::abs(player_.armor_tilt) == 0x200;
  const int side = player_.hit_from_right ? -1 : 1;
  d.rotate = 0;
  out.sprite("weapon45", kFeet, x + side * (leaning ? 16 : 24), y + (leaning ? 9 : 16) + int(frame_ >> 1 & 1), d, 1);
}

// The Gas Cloud: his mist hurts what it touches, in a large box half way to
// its middle and a small one at each point of its ring. (The original's
// UnknownEntId48; its strength is worked out once, as he turns to mist.)
void Game::gas_hits() {
  constexpr int kGasSpell = 12, kSlot = 4, kMiddle = 28, kPoint = 8;
  if (player_.state != PlayerState::Mist) { gas_ready_ = false; return; }
  if (!relics_.gas_cloud) return;
  if (!gas_ready_) gas_ = spell_stats(kGasSpell);
  gas_ready_ = true;
  const auto around = [](int x, int y, int half) { return Rect{x - half, y - half, half * 2, half * 2}; };
  std::vector<Rect> boxes;
  if (mist_.active()) {
    boxes.push_back(around(fx_floor((player_.x + mist_.mid_x) / 2), fx_floor((player_.y + mist_.mid_y) / 2), kMiddle));
    for (const MistCloud::Point& p : mist_.ring) boxes.push_back(around(fx_floor(p.x), fx_floor(p.y), kPoint));
  } else {
    boxes.push_back(around(fx_floor(player_.x), fx_floor(player_.y), kMiddle));
  }
  const auto touches = [&](const Rect& r) { return std::any_of(boxes.begin(), boxes.end(), [&](const Rect& b) { return overlaps(b, r); }); };
  for (Enemy& e : enemies_)
    if (!e.gone && !e.defeated && e.can_be_hit() && !e.immune_for[kSlot] && touches(e.body()))
      hit_enemy(e, kSlot, gas_.attack, gas_.element, gas_.crit, gas_.stun, gas_.invincible, gas_.hit_effect, player_.x > e.x);
  for (Prop& p : props_)
    if (const Rect there = p.hitbox(); !there.empty() && touches(there)) break_prop(p);
  for (const Rect& b : boxes) mechanisms_.attack(b, gas_.attack, gas_.invincible);
}

bool Game::use_library_card() {
  const bool ready = player_.state == PlayerState::Stand || player_.state == PlayerState::Walk || player_.state == PlayerState::Crouch;
  if (!ready || card_.active() || room_named(LibraryCard::kRoom) < 0) return false;
  card_.start();
  player_.start_carried();
  return true;
}

void Game::step_library_card() {
  if (!card_.active()) return;
  const bool raised = player_.anim.pose >= 8 || !player_.anim.data;
  const LibraryCard::Events now =
      card_.update(fx_floor(player_.x), fx_floor(player_.y), cam_y_, raised, [this] { return rand8(); });
  untouchable(12);
  if (now.up) { play_sfx(sfx::TELEPORT_BANG_A); play_sfx(sfx::TELEPORT_SYNTH_UP); }
  if (now.down) play_sfx(sfx::TELEPORT_SYNTH_DOWN);
  if (now.bang) play_sfx(sfx::TELEPORT_BANG_B);
  if (now.over) player_.warp_over = true;
  if (!now.go) return;
  if (card_.up) {  // no inverted castle to arrive in yet
    card_ = LibraryCard{};
    finish_game();
    return;
  }
  transition_ = Transition{};
  transition_.phase = Transition::FADE_OUT;
  transition_.fade = 0xFF;  // the picture is white already
  transition_.white = true;
  transition_.target = room_named(LibraryCard::kRoom);
  transition_.teleport = true;
  transition_.tx = LibraryCard::kArriveX;
  transition_.ty = LibraryCard::kArriveY;
  player_.facing_left = true;
  card_.arrive();
}

}  // namespace rq
