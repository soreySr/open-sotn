#pragma once
// Alucard's status, equipment and inventory, following the original
// (decomp: src/dra/menu.c make_all, CalcAttack, CalcDefense,
// UpdateEquipStatBonuses; 5D5BC.c AddToInventory, CheckAndDoLevelUp,
// func_800FE044 (experience and vessels), DealDamage, HandleDamage;
// 5F60C.c InitStatsAndGear).
//
// Item data (names, stats, icons), the menu's text and the experience table
// come from your disc (import_items.cpp writes items.json); without
// it a few built-in entries keep the game running.
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace rq {

struct Json;

struct ItemDb {
  struct Hand {
    std::string name, description;
    int attack = 0, defense = 0, element = 0, category = 0, weapon = -1;
    int player_anim = 0, lock = 0, consumable = 0, invincibility = 0, mp = 0, stun = 0;
    int hit_type = 0, hit_effect = 0, icon = 0, icon_palette = 0, critical = 0, special = 0;
  };
  struct Body {
    std::string name, description;
    int attack = 0, defense = 0;
    std::array<int, 4> stats{};
    int weak = 0, resist = 0, immune = 0, absorb = 0;
    int icon = 0, icon_palette = 0, equip_type = 0;  // 0 head, 1 body, 2 cloak, 3 other
  };
  // A pack's own relic (pack.json's "relics") has its picture in a set of its
  // own: `set`'s frame `icon`, in palette `icon_palette`.
  struct Relic { std::string name, description; int icon = 0, icon_palette = 0; std::string set; };
  struct Spell { std::string name, description; int mp = 0; std::vector<int> input; };  // input: menu font codes
  std::vector<Spell> spells;
  std::vector<Hand> hand;
  std::vector<Body> body;
  std::vector<Relic> relics;
  std::vector<std::string> menu_str;  // the menu's own words (g_MenuStr)
  std::vector<int> exp_next;          // experience needed for each level (0..99)
  std::array<int, 10> level_hp{{1, 3, 6, 10, 20, 30, 40, 50, 100, 200}};
  bool loaded = false;

  const Hand& hand_item(int id) const;
  const Body& body_item(int id) const;
  std::string menu(int i, const char* fallback) const {
    return i >= 0 && i < int(menu_str.size()) && !menu_str[size_t(i)].empty() ? menu_str[size_t(i)] : fallback;
  }
  int exp_for(int level) const;
};
// The built-in minimum (the starting equipment, the experience table).
ItemDb builtin_item_db();
bool item_db_from_json(const Json& j, ItemDb& out, std::string& error);
bool load_item_db(const std::string& path, ItemDb& out, std::string& error);

// The time attack's events (Status::record; the original's TimeAttackEvents)
// that no fight of its own header names.
namespace time_event {
constexpr int SLOGRA_GAIBON = 6, HIPPOGRYPH = 7, KARASUMAN = 10, LESSER_DEMON = 17, MET_DEATH = 23, MET_LIBRARIAN = 25;
constexpr int COUNT = 27;  // those the time attack lists
}  // namespace time_event

// Item ids the engine names (decomp include/items.h).
namespace item {
constexpr int NUM_HAND = 169, NUM_BODY = 90;
constexpr int EMPTY_HAND = 0x00, ALUCARD_SHIELD = 0x10, SHORT_SWORD = 0x13, RED_RUST = 0x1A,
              ALUCARD_SWORD = 0x7B, SWORD_FAMILIAR = 0x7E, POTION = 0x9F;
// Body items (their own numbering).
constexpr int NO_ARMOR = 0x00, SPIKE_BREAKER = 0x0E, ALUCARD_MAIL = 0x0F, EMPTY_HEAD = 0x1A, DRAGON_HELM = 0x2D, NO_CAPE = 0x30,
              TWILIGHT_CLOAK = 0x38, NO_ACCESSORY = 0x39, HOLY_GLASSES = 0x22, GOLD_RING = 0x48, SILVER_RING = 0x49,
              NECKLACE_OF_J = 0x4E;
constexpr int IRON_SHIELD = 7, HERALD_SHIELD = 9;
constexpr int SHIELD_ROD = 4, MEDUSA_SHIELD = 13, FIRE_SHIELD = 15, ALUCART_SHIELD = 167, ALUCART_SWORD = 168;
constexpr int HEALING_MAIL = 17, WALK_ARMOR = 19, FURY_PLATE = 22, AXE_LORD_ARMOR = 25, BALLROOM_MASK = 28,
              CAT_EYE_CIRCLET = 43, REVERSE_CLOAK = 50, BLOOD_CLOAK = 54, JOSEPHS_CLOAK = 55, MOONSTONE = 58, SUNSTONE = 59,
              LAPIS_LAZULI = 70, RING_OF_ARCANA = 75, MYSTIC_PENDANT = 76, ANKH_OF_LIFE = 80, TALISMAN = 83, SECRET_BOOTS = 88,
              ALUCART_MAIL = 89;
// Item categories (hand items).
enum Category { SHORT_SWORD_C, SWORD, THROWING_SWORD, FIST, CLUB, TWO_HANDED, FOOD, BOMB, PROJECTILE, SHIELD,
                MEDICINE, OTHER };
}  // namespace item

// Equipment slots, as the original's g_Status.equipment.
namespace slot {
constexpr int HAND_1 = 0, HAND_2 = 1;  // the menu's "Right hand" / "Left hand" (attack buttons 1 and 2)
constexpr int HEAD = 2, BODY = 3, CLOAK = 4, OTHER_1 = 5, OTHER_2 = 6;
constexpr int COUNT = 7;
}  // namespace slot

namespace stat { enum { STR, CON, INT, LCK }; }

struct Status {
  int level = 1, exp = 0;
  int hp = 70, hp_max = 70, mp = 20, mp_max = 20, hearts = 10, hearts_max = 50;
  int gold = 0;
  std::array<int, 4> stats_base{{6, 6, 6, 6}}, stats_equip{}, stats_total{};
  std::array<int, 2> attack_hands{};
  int defense = 0;
  int weak = 0, resist = 0, immune = 0, absorb = 0;  // element bits from the armour
  std::array<int, slot::COUNT> equipment{{item::ALUCARD_SWORD, item::ALUCARD_SHIELD, item::DRAGON_HELM,
                                           item::ALUCARD_MAIL, item::TWILIGHT_CLOAK, item::NECKLACE_OF_J,
                                           item::NO_ACCESSORY}};
  // How many of each item are carried (besides those worn), and the order the
  // menu lists them in.
  std::array<uint8_t, item::NUM_HAND> hand_count{}, hand_order{};
  std::array<uint8_t, item::NUM_BODY> body_count{}, body_order{};
  int subweapon = 0;
  // The one in reserve, with the Twin Emblem (0: none). It stays his while the
  // relic is switched off, out of reach.
  int second_subweapon = 0;
  uint32_t spells = 0;  // the spells learnt (bit n: the original's spell n; spellsLearnt)
  std::vector<int> spell_order;  // the same, first learnt first (the Spells page's lines)
  void learn_spell(int id) {
    if (id < 0 || id >= 8 || (spells >> id & 1)) return;
    spells |= 1u << id;
    spell_order.push_back(id);
  }
  // The librarian's lists (librarian_lists.h): the bestiary entries struck
  // (ENEMY_LIST) and their rare drops seen (ENEMY_LIST_RAREDROP), the
  // bosses met (bit per tactics item; the original's D_8003CB00) and the
  // tactics bought (ENEMY_TACTICS).
  std::array<uint8_t, 19> enemies_struck{}, rare_drops_seen{};
  int metamorphosis = 0;  // frames of Dark Metamorphosis left: blood heals him (never saved)
  int blood_drunk = 0;    // by the Muramasa in both hands; its attack grows with it
  // Frames left of what drinks and the Shield Rod's spells give (never saved;
  // the original's order): 20 more DEF, attack, LCK, INT or STR, then half
  // the hurt of fire, ice, thunder, curses, holy blows, stone and dark.
  enum Buff { MORE_DEF, MORE_ATTACK, MORE_LCK, MORE_INT, MORE_STR, LESS_FIRE, LESS_ICE, LESS_THUNDER, LESS_CURSE, LESS_HOLY,
              LESS_STONE, LESS_DARK, BUFFS };
  static constexpr int BUFF_FRAMES = 0x1000;
  std::array<int, BUFFS> buffs{};
  int shield_power = 0;   // frames of the Alucard Shield's power left, while it is held up (never saved)
  // One frame of them; true when one has run out (make_all again).
  bool step_buffs();
  int curse = 0;  // frames left cursed: every weapon fumbles (never saved)
  int poison = 0;  // frames left poisoned: hurt twice as much, striking half as hard (never saved)
  // What the relics of Vlad add, set by the game from those that are on: 10
  // more STR, CON, INT, LCK, and no curse takes hold.
  std::array<bool, 5> vlad{};
  uint32_t bosses_met = 0, tactics_bought = 0;
  int kills = 0, rooms = 0;
  // The familiars (bat, ghost, faerie, demon, sword): how far each has grown,
  // a level every 100 experience, and how many times each was called.
  struct FamiliarGrowth {
    int level = 1, exp = 0, calls = 0;
    // For an enemy worth `amount` beaten while it is out: a point for each
    // time the worth, shared by its level, can be halved (at least one).
    void learn(int amount);
    void set_exp(int e) { exp = std::clamp(e, 0, 9899); level = exp / 100 + 1; }
  };
  std::array<FamiliarGrowth, 5> familiars{};
  uint32_t frames = 0;  // play time
  // The time-attack records (the original's timeAttackRecords): for each
  // event (a boss beaten and the like, 0-31), the play time in frames when
  // it happened; 0: not yet. A beaten boss's room teleport stops on it.
  std::array<int, 32> time_attack{};
  void record(int event) {
    if (event >= 0 && event < 32 && !time_attack[size_t(event)]) time_attack[size_t(event)] = int(std::max(frames, 1u));
    // A boss beaten has been met (TODO(verify): the original also marks a
    // boss met as its fight starts, TIMEATTACK_SET_VISITED).
    if (event >= 0 && event < 32) bosses_met |= 1u << event;
  }
  bool recorded(int event) const { return event >= 0 && event < 32 && time_attack[size_t(event)] != 0; }
  // Level-ups and vessel pick-ups waiting to be announced (the original's
  // D_80137960.. counters).
  int pending_level_ups = 0, pending_hp_up = 0, pending_heart_up = 0, pending_relics = 0;

  // A new game, as the original's InitStatsAndGear for the Castle Entrance,
  // for a prologue finished with more than half HP left, 40 hearts or fewer
  // and no sub-weapon (the commonest outcome): STR 9, CON 6, INT 6, LCK 6,
  // 75 HP, 20 MP, 10 of 50 hearts, Alucard's own equipment.
  void new_game();
  // Totals from the equipment (make_all).
  void make_all(const ItemDb& db);
  // The attack one hand item gives (CalcAttack).
  int calc_attack(const ItemDb& db, int id, int other) const;
  // The same for a record outside the item list (a special move), by its own attack.
  int calc_attack(const ItemDb& db, int id, int other, int own) const;
  // One more of an item in the inventory (AddToInventory). `hand`: a hand
  // item; otherwise a body item.
  void add_item(const ItemDb& db, int id, bool hand);
  // Experience for beating an enemy of a level (func_800FE044); returns how
  // much was added.
  int add_exp(const ItemDb& db, int amount, int enemy_level);
  // One level gained if there is enough experience (CheckAndDoLevelUp);
  // `rand` gives the original's rand() values. Returns true if it levelled.
  template <class Rand> bool check_level_up(const ItemDb& db, Rand rand);
  int next_exp(const ItemDb& db) const { return level >= 99 ? 0 : db.exp_for(level + 1) - exp; }
  int count(const ItemDb& db, int id, int equip_kind) const;  // CheckEquipmentItemCount
  int worn(int body_item) const { return int(std::count(equipment.begin() + slot::HEAD, equipment.end(), body_item)); }
  bool held(int hand_item) const { return equipment[slot::HAND_1] == hand_item || equipment[slot::HAND_2] == hand_item; }
  // The Alucart sword, shield and mail together: a joke with its own luck.
  bool alucart() const { return held(item::ALUCART_SWORD) && held(item::ALUCART_SHIELD) && worn(item::ALUCART_MAIL); }
  void add_hearts(int n) { if (hearts < hearts_max) hearts = std::min(hearts + n, hearts_max); }
  int time_hours() const { return int(frames / 216000); }
  int time_minutes() const { return int(frames / 3600 % 60); }
  int time_seconds() const { return int(frames / 60 % 60); }
  // What a new file's name changes (the original's InitStatsAndGear):
  // "x-x!v''q" always, "axearmor" only once the game has been finished.
  void name_bonus(const std::string& name, bool finished, const ItemDb& db);
};

template <class Rand> bool Status::check_level_up(const ItemDb& db, Rand rand) {
  // Every level the experience now reaches: 4 or 5 more MP, more HP (by
  // tens of levels, from the item data) and two more hearts.
  int gained = 0;
  while (level < 99 && db.exp_for(level + 1) <= exp) {
    ++level;
    ++gained;
    mp_max += 4 + (rand() & 1);
    const int more_hp = db.level_hp[size_t(std::min(level / 10, 9))];
    hp += more_hp;
    hp_max += more_hp;
    hearts_max += 2;
  }
  // Then for each of those levels: every stat goes up by 0 or 1 (to at most
  // 99), and if fewer than two did, one random stat goes up as well.
  for (int n = 0; n < gained; ++n) {
    int rose = 0;
    for (auto& stat : stats_base) {
      const int before = stat;
      stat = std::min(stat + (rand() & 1), 99);
      if (stat > before) ++rose;
    }
    if (rose < 2) {
      auto& stat = stats_base[size_t(rand() & 3)];
      stat = std::min(stat + 1, 99);
    }
    ++pending_level_ups;
    make_all(db);
  }
  return gained > 0;
}

// Damage against an enemy (DealDamage): the attacker's attack and element
// against the enemy's defence, weaknesses, strengths, immunities and
// absorptions; a critical (chance `crit` out of 256) picks a bonus by the
// highest of four random rolls added to the base stats. Returns the damage,
// with 0x8000 for absorbed (it heals) and 0xC000 for immune; `critical` set
// when it was one.
struct EnemyDef;
int deal_damage(const Status& s, const EnemyDef& e, int attack, int element, int crit, int (*rand)(void*), void* rng,
                bool* critical = nullptr);

// What a hit does to the player (HandleDamage's main path): the damage after
// defence, weaknesses and resistances, and how hard it knocks them back
// (2 light, 3 normal, 4 a big hit), or 0 for an immune hit.
// `stone`: the hit turns Alucard to stone (the stone element); `struck_stone`:
// it hit him while he is stone (an eighth of his most HP, and it counts as a
// wriggle toward breaking out). `healed`: absorbed, it gave him this much.
// `dodged`: the Talisman turned it away. `shrugged`: with 100 defence, a hit
// it covers takes 1 and he doesn't flinch.
struct PlayerDamage {
  int taken = 0, kind = 2;
  bool immune = false, dead = false, stone = false, struck_stone = false, dodged = false, shrugged = false;
  int healed = 0;
  bool counted = false;  // the HP on show waits a moment before it follows (HudState::hold)
  bool heart = false;  // the Blood Cloak made some of it hearts
};
constexpr int ELEMENT_POISON = 0x80, ELEMENT_CURSE = 0x100, ELEMENT_STONE = 0x200;
constexpr int ELEMENT_CUT = 0x40, ELEMENT_DARK = 0x800, ELEMENT_HOLY = 0x1000, ELEMENT_ICE = 0x2000, ELEMENT_THUNDER = 0x4000,
              ELEMENT_FIRE = 0x8000, ELEMENT_STRONG = 0x10000;
// `roll`: 0-511, against his luck, for the Talisman.
PlayerDamage handle_player_damage(Status& s, int amount, int element, bool is_stone = false, int roll = 0x7FFFFFFF);

}  // namespace rq
