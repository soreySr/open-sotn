#pragma once
// Hand equipment and the weapons' attack data, read from your disc by
// import_player.cpp (numbers only: no pictures). Without the file the
// player swings the stand-in sword in combat.h.
//
// How a swing works in the original (re-implemented in player.cpp):
// - Pressing attack plays the player animation `player_anim + variant`. The
//   variant comes from what the player is doing: 0 standing (1 at a ledge),
//   2 crouching (3 with left or right held), 4 jumping, 5 falling (6 falling
//   with down held).
// - Until the animation reaches pose `lock`, the swing is committed: no
//   walking, jumping or steering. In its first three poses on the ground
//   the player can still turn around, or press down to finish the swing
//   crouching. From pose `lock` on, anything else cancels it.
// - The weapon follows the player's poses. Its own list, one per variant,
//   names a hitbox for each pose; past the end of the list the weapon is
//   gone and the swing can't hit any more.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rq {

struct WeaponData {
  static constexpr int PER_FILE = 16;  // `Equip::weapon` is the weapon file's number * this + the record in it
  struct Equip {
    std::string name;
    int attack = 0, defense = 0;
    int element = 0;          // element bits (0x40 cut, 0x20 hit, ...)
    int category = 0;         // item category (sword, shield, food...)
    int weapon = -1;          // weapon file * PER_FILE + its record there (-1: none)
    int kind = 0;             // how it attacks: 0-18 ordinary swings, 128 shields, 129+ other items
    bool shield() const { return kind == 128; }
    int player_anim = 0;      // first of the swing's player animations
    int lock = 0;             // poses before the swing can be cancelled
    int invincibility = 0;    // frames an enemy can't be hit again after a hit
    int stun = 0;
    int mp = 0;
    int clut = 0;             // which set of the weapon file's palettes it loads (LoadWeaponPalette)
    // How it is used (the "euse" line). Item records from 170 on are special
    // moves, reached from a weapon's `back_forward` or `quarter_circle`.
    int effect = 0;           // the recipe that makes what it throws (0: nothing beyond the swing)
    int param = 0;            // which of its weapon file's variants
    int limit = 128;          // how many of its pieces may be out at once (128: one swing at a time)
    int back_forward = 0;     // the move for back, forward + attack (0: none)
    int quarter_circle = 0;   // the move for down, down-forward, forward + attack
    bool used_up = false;     // one is spent each time
    int hitbox_state = 2, hit_effect = 0;
    uint32_t pair_sub = 0, pair_main = 0;  // two hands whose bits meet make a joint attack
  };
  // A hitbox: centre and half-size, relative to the player's position,
  // facing right. w or h 0: no hit.
  struct Box { int x = 0, y = 0, w = 0, h = 0; };
  struct Weapon {
    bool present = false;
    int first_anim = 0;       // player animation of variant 0
    int sound = 0;            // effect played as `sound_pose` starts (0: none)
    int sound_pose = 0;
    std::vector<uint8_t> poses[7];  // per variant: hitbox index per pose
    std::vector<uint16_t> frames[7];  // per variant: the weapon's own picture per pose (0: none)
    int palette = 0;          // added to the weapon's palettes (the attack record's)
    std::vector<Box> boxes;
    // Shields play animations of their own (shield.h): per index, steps of
    // a duration, a picture and a hitbox; `hold` stops on the last step,
    // otherwise the list loops.
    struct Step { int duration = 0, frame = 0, box = 0; };
    struct Anim { bool hold = false; std::vector<Step> steps; };
    std::vector<Anim> anims;
  };
  std::vector<Equip> equips;    // by item id
  std::vector<Weapon> weapons;  // by weapon number: file * PER_FILE + the record an item uses

  const Equip* equip(int id) const {
    return id >= 0 && id < int(equips.size()) && !equips[size_t(id)].name.empty() ? &equips[size_t(id)] : nullptr;
  }
  const Weapon* weapon(int n) const {
    return n >= 0 && n < int(weapons.size()) && weapons[size_t(n)].present ? &weapons[size_t(n)] : nullptr;
  }
};

namespace items {
constexpr int EMPTY_HAND = 0;
constexpr int LEATHER_SHIELD = 5;
constexpr int ALUCARD_SHIELD = 16;
constexpr int ALUCARD_SWORD = 123;
}  // namespace items

// The text file import_player.cpp writes:
//   equip ID ATTACK DEFENSE ELEMENT CATEGORY WEAPON KIND ANIM LOCK INVINCIBLE STUN MP NAME...
//   weapon N FIRST_ANIM SOUND SOUND_POSE      (FIRST_ANIM and SOUND in hex; N: file * 16 + record)
//   wposes N VARIANT HITBOX...                (hitbox index per pose)
//   wbox N X Y W H
//   wframes N VARIANT FRAME...                (the weapon's picture per pose)
//   wpal N PALETTE                            epal ID CLUT
//   euse ID EFFECT PARAM LIMIT BACK_FORWARD QUARTER_CIRCLE USED_UP HITBOX_STATE HIT_EFFECT PAIR_SUB PAIR_MAIN
//   wanim N INDEX HOLD (DURATION FRAME HITBOX)...   (a shield's own animations)
bool parse_weapon_text(std::string_view text, WeaponData& out, std::string& error);
bool load_weapon_file(const std::string& path, WeaponData& out, std::string& error);

// The players' hands. A start on the inventory: what each hand holds (item
// ids, as in the original's equipment table).
struct Equipment {
  int right_hand = items::ALUCARD_SWORD;
  int left_hand = items::EMPTY_HAND;
};

}  // namespace rq
