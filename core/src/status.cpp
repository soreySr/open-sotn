#include "requiem/status.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <sstream>

#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/json.h"
#include "requiem/trig.h"

namespace rq {

namespace {
// g_ExpNext (decomp: src/config_us.h), for when no items.json is loaded.
const GameTable<int> kExpNext("status.exp_next", 100);
}  // namespace

const ItemDb::Hand& ItemDb::hand_item(int id) const {
  static const Hand kNone{};
  return id >= 0 && id < int(hand.size()) ? hand[size_t(id)] : kNone;
}
const ItemDb::Body& ItemDb::body_item(int id) const {
  static const Body kNone{};
  return id >= 0 && id < int(body.size()) ? body[size_t(id)] : kNone;
}
int ItemDb::exp_for(int level) const {
  level = std::clamp(level, 0, 99);
  if (level < int(exp_next.size())) return exp_next[size_t(level)];
  // Without the game's experience table there is no level curve: no level-ups.
  return kExpNext.loaded() ? kExpNext[level] : std::numeric_limits<int>::max();
}

ItemDb builtin_item_db() {
  ItemDb db;
  db.hand.resize(item::NUM_HAND);
  db.body.resize(item::NUM_BODY);
  db.hand[item::EMPTY_HAND].name = "Empty hand";
  db.hand[item::EMPTY_HAND].category = item::FIST;
  // The Alucard sword's numbers (attack 42, cut; its swing data is weapon
  // file 43): enough to fight with when no items.json is loaded.
  ItemDb::Hand& s = db.hand[item::ALUCARD_SWORD];
  s.name = "Alucard sword";
  s.attack = 42;
  s.element = 0x40;
  s.category = item::SWORD;
  s.weapon = 43;
  s.invincibility = 14;
  s.icon = 123;
  s.icon_palette = 123;
  db.hand[item::ALUCARD_SHIELD].name = "Alucard shield";
  db.hand[item::ALUCARD_SHIELD].defense = 5;
  db.hand[item::ALUCARD_SHIELD].category = item::SHIELD;
  db.body[item::NO_ARMOR].name = "----";
  db.body[item::NO_ARMOR].equip_type = 1;
  db.body[item::EMPTY_HEAD].name = "----";
  db.body[item::NO_CAPE].name = "----";
  db.body[item::NO_CAPE].equip_type = 2;
  db.body[item::NO_ACCESSORY].name = "----";
  db.body[item::NO_ACCESSORY].equip_type = 3;
  if (kExpNext.loaded()) db.exp_next.assign(std::begin(kExpNext), std::end(kExpNext));
  return db;
}

bool item_db_from_json(const Json& j, ItemDb& out, std::string& error) {
  if (!j.is_object() || !j.has("hand") || !j.has("body") || !j["hand"].is_array() || !j["body"].is_array()) {
    error = "items: expected \"hand\" and \"body\" lists";
    return false;
  }
  ItemDb db = builtin_item_db();
  auto num = [](const Json& o, const char* k, int fallback = 0) {
    return o.has(k) && o[k].is_number() ? int(o[k].n) : fallback;
  };
  auto str = [](const Json& o, const char* k) { return o.has(k) && o[k].is_string() ? o[k].s : std::string(); };
  db.hand.assign(j["hand"].a.size(), {});
  for (size_t i = 0; i < j["hand"].a.size(); ++i) {
    const Json& o = j["hand"].a[i];
    ItemDb::Hand& h = db.hand[i];
    h.name = str(o, "name");
    h.description = str(o, "description");
    h.attack = num(o, "attack"); h.defense = num(o, "defense"); h.element = num(o, "element");
    h.category = num(o, "category"); h.weapon = num(o, "weapon", -1); h.player_anim = num(o, "player_anim");
    h.lock = num(o, "lock"); h.consumable = num(o, "consumable"); h.invincibility = num(o, "invincibility");
    h.mp = num(o, "mp"); h.stun = num(o, "stun"); h.hit_type = num(o, "hit_type");
    h.hit_effect = num(o, "hit_effect"); h.icon = num(o, "icon"); h.icon_palette = num(o, "icon_palette");
    h.critical = num(o, "critical"); h.special = num(o, "special");
  }
  db.body.assign(j["body"].a.size(), {});
  for (size_t i = 0; i < j["body"].a.size(); ++i) {
    const Json& o = j["body"].a[i];
    ItemDb::Body& b = db.body[i];
    b.name = str(o, "name");
    b.description = str(o, "description");
    b.attack = num(o, "attack"); b.defense = num(o, "defense");
    if (o.has("stats") && o["stats"].is_array())
      for (size_t k = 0; k < 4 && k < o["stats"].a.size(); ++k) b.stats[k] = int(o["stats"].a[k].n);
    b.weak = num(o, "weak"); b.resist = num(o, "resist"); b.immune = num(o, "immune"); b.absorb = num(o, "absorb");
    b.icon = num(o, "icon"); b.icon_palette = num(o, "icon_palette"); b.equip_type = num(o, "equip_type");
  }
  if (j.has("relics") && j["relics"].is_array())
    for (const Json& o : j["relics"].a)
      db.relics.push_back({str(o, "name"), str(o, "description"), num(o, "icon"), num(o, "icon_palette"), {}});
  if (j.has("spells") && j["spells"].is_array())
    for (const Json& o : j["spells"].a) {
      db.spells.push_back({str(o, "name"), str(o, "description"), num(o, "mp"), {}});
      if (o.has("input") && o["input"].is_array())
        for (const Json& b : o["input"].a) db.spells.back().input.push_back(int(b.n));
    }
  if (j.has("menu_strings") && j["menu_strings"].is_array())
    for (const Json& o : j["menu_strings"].a) db.menu_str.push_back(o.is_string() ? o.s : std::string());
  if (j.has("exp_next") && j["exp_next"].is_array() && j["exp_next"].a.size() == 100) {
    db.exp_next.clear();
    for (const Json& o : j["exp_next"].a) db.exp_next.push_back(int(o.n));
  }
  if (j.has("level_hp") && j["level_hp"].is_array() && j["level_hp"].a.size() == 10)
    for (size_t k = 0; k < 10; ++k) db.level_hp[k] = int(j["level_hp"].a[k].n);
  if (db.hand.size() < size_t(item::NUM_HAND) || db.body.size() < size_t(item::NUM_BODY)) {
    error = "items: too few items";
    return false;
  }
  db.loaded = true;
  out = std::move(db);
  return true;
}

bool load_item_db(const std::string& path, ItemDb& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  Json j;
  if (!parse_json(ss.str(), j, error)) { error = path + ": " + error; return false; }
  return item_db_from_json(j, out, error);
}

void Status::new_game() {
  *this = Status{};
  // InitStatsAndGear for the Castle Entrance: 6 in each stat; the prologue
  // ended with more than half HP (STR + 1, 5 more HP), 40 hearts or fewer
  // (STR + 1) and no sub-weapon (STR + 1).
  stats_base = {9, 6, 6, 6};
  hp_max = 75;
  hp = hp_max;
  mp_max = mp = 20;
  hearts = 10;
  hearts_max = 50;
  for (int i = 0; i < item::NUM_HAND; ++i) hand_order[size_t(i)] = uint8_t(i);
  for (int i = 0; i < item::NUM_BODY; ++i) body_order[size_t(i)] = uint8_t(i);
  hand_count[item::EMPTY_HAND] = 1;
  body_count[item::EMPTY_HEAD] = 1;
  body_count[item::NO_ARMOR] = 1;
  body_count[item::NO_CAPE] = 1;
  body_count[item::NO_ACCESSORY] = 1;
}

void Status::name_bonus(const std::string& name, bool finished, const ItemDb& db) {
  if (name == "x-x!v''q") {  // all luck, and next to nothing else
    stats_base = {1, 0, 0, 99};
    hp = hp_max = 25;
    mp = mp_max = 1;
    hearts = hearts_max = 5;
    equipment[slot::OTHER_2] = item::LAPIS_LAZULI;
  } else if (finished && name == "axearmor") {
    add_item(db, item::AXE_LORD_ARMOR, false);
  }
  make_all(db);
}

int Status::count(const ItemDb&, int id, int kind) const {
  // The slots each kind of item can be worn in (-1: none): two hands, one
  // head, one body, one cloak, two accessories.
  static constexpr int kSlotsOf[5][2] = {{slot::HAND_1, slot::HAND_2}, {slot::HEAD, -1}, {slot::BODY, -1},
                                         {slot::CLOAK, -1}, {slot::OTHER_1, slot::OTHER_2}};
  if (kind < 0 || kind >= 5) return 0;
  int worn = 0;
  for (const int at : kSlotsOf[kind])
    if (at >= 0 && equipment[size_t(at)] == id) ++worn;
  return worn;
}

int Status::calc_attack(const ItemDb& db, int id, int other) const {
  const ItemDb::Hand& h = db.hand_item(id);
  if (h.category == item::FOOD || h.category == item::MEDICINE) return 0;
  if (h.category == item::SHIELD && h.attack == 1) return 0;
  if (id == item::ALUCARD_SHIELD) return 0;
  return calc_attack(db, id, other, h.attack);
}

int Status::calc_attack(const ItemDb& db, int id, int other, int own) const {
  int bonus = 0;
  for (int i = 0; i < 5; ++i) bonus += db.body_item(equipment[size_t(2 + i)]).attack;
  int total = own;
  const int str = stats_total[stat::STR];
  total += total <= str ? str : str / 2;
  total += bonus;
  // A few weapons grow in their own way: the Badelaire by the hours played,
  // the Muramasa by the blood it drank, the Shield Rod beside a shield.
  // The sword familiar's by its level.
  constexpr int BADELAIRE = 125, MURAMASA = 141;
  if (id == item::SWORD_FAMILIAR) total += familiars[4].level;
  if (id == BADELAIRE) total += int(frames / (60 * 60 * 60));
  if (id == MURAMASA) for (int r = 1; r * r <= blood_drunk; ++r) ++total;
  if (id == item::SHIELD_ROD && db.hand_item(other).category == item::SHIELD) total += 5;
  if (buffs[MORE_ATTACK]) total += 20;
  return std::clamp(total, 0, 999);
}

void Status::FamiliarGrowth::learn(int amount) {
  int points = 0;
  for (int share = amount / level; share > 0; share /= 2) ++points;
  set_exp(exp + std::max(points, 1));
}

bool Status::step_buffs() {
  bool over = false;
  for (int& t : buffs)
    if (t > 0 && --t == 0) over = true;
  return over;
}

void Status::make_all(const ItemDb& db) {
  // UpdateEquipStatBonuses.
  stats_equip = {};
  for (int i = 0; i < 5; ++i)
    for (int k = 0; k < 4; ++k) {
      int b = db.body_item(equipment[size_t(slot::HEAD + i)]).stats[size_t(k)];
      if (b > 128) b -= 256;
      stats_equip[size_t(k)] += b;
    }
  constexpr Buff kRaised[4] = {MORE_STR, BUFFS, MORE_INT, MORE_LCK};
  for (size_t k = 0; k < 4; ++k)
    if (kRaised[k] != BUFFS && buffs[kRaised[k]]) stats_equip[k] += 20;
  // The Sunstone by day (6 to 18 of the hours played), the Moonstone by night.
  const int hour = time_hours() % 24;
  const int stones = 5 * worn(hour >= 6 && hour < 18 ? item::SUNSTONE : item::MOONSTONE);
  for (int& k : stats_equip) k += stones;
  if (alucart()) stats_equip[stat::LCK] += 30;
  for (size_t k = 0; k < 4; ++k) stats_equip[k] += vlad[k] ? 10 : 0;
  for (int k = 0; k < 4; ++k) {
    if (stats_equip[size_t(k)] > 99) stats_equip[size_t(k)] = 99;
    stats_total[size_t(k)] = stats_base[size_t(k)] + stats_equip[size_t(k)];
  }
  stats_total[1] = stats_base[1] + stats_equip[1] * 8;
  stats_total[2] = stats_base[2] + stats_equip[2] * 4;
  for (int& t : stats_total) t = std::max(t, 0);
  // make_att.
  for (int i = 0; i < 2; ++i) attack_hands[size_t(i)] = calc_attack(db, equipment[size_t(i)], equipment[size_t(1 - i)]);
  // CalcDefense.
  int def = 0;
  weak = resist = immune = absorb = 0;
  for (int i = 0; i < 2; ++i) def += db.hand_item(equipment[size_t(i)]).defense;
  for (int i = 0; i < 5; ++i) {
    const ItemDb::Body& b = db.body_item(equipment[size_t(2 + i)]);
    def += b.defense;
    weak |= b.weak;
    resist |= b.resist;
    immune |= b.immune;
    absorb |= b.absorb;
  }
  constexpr int kEased[] = {0x8000, 0x2000, 0x4000, 0x100, 0x1000, 0x200, 0x800};  // from LESS_FIRE on
  for (size_t i = 0; i < std::size(kEased); ++i)
    if (buffs[LESS_FIRE + i]) resist |= kEased[i];
  if (held(item::MEDUSA_SHIELD)) immune |= ELEMENT_STONE;
  if (held(item::FIRE_SHIELD)) immune |= 0x8000;
  if (vlad[4]) immune |= ELEMENT_CURSE;
  for (int i = 0; i < 2; ++i)  // the Shield Rod beside a shield
    if (equipment[size_t(i)] == item::SHIELD_ROD && db.hand_item(equipment[size_t(1 - i)]).category == item::SHIELD) def += 2;
  if (worn(item::WALK_ARMOR)) def += rooms / 60;
  def += int(isqrt(stats_total[stat::CON])) - 2;
  if (buffs[MORE_DEF]) def += 20;
  defense = std::clamp(def, 0, 999);
}

void Status::add_item(const ItemDb& db, int id, bool hand) {
  uint8_t* count = hand ? hand_count.data() : body_count.data();
  uint8_t* order = hand ? hand_order.data() : body_order.data();
  const int n = hand ? item::NUM_HAND : item::NUM_BODY;
  if (id < 0 || id >= n || count[id] >= 99) return;
  if (++count[id] != 1) return;
  // The first one: the menu lists it at the first empty place of its kind.
  --count[id];
  const int kind = hand ? -1 : db.body_item(id).equip_type;
  int existing = 0, empty = 0;
  for (int i = 0; i < n; ++i)
    if (order[i] == id) { existing = i; break; }
  for (int i = 0; i < n; ++i) {
    if (count[order[i]]) continue;
    if (hand || db.body_item(order[i]).equip_type == kind) { empty = i; break; }
  }
  ++count[id];
  if (existing > empty) {
    order[existing] = order[empty];
    order[empty] = uint8_t(id);
  }
}

int Status::add_exp(const ItemDb& db, int amount, int enemy_level) {
  if (!amount || level == 99) return 0;
  int boost = amount;
  if (level > enemy_level) {
    for (int i = 0; i < level - enemy_level; ++i) boost = boost * 2 / 3;
    if (boost == 0) boost = 1;
  }
  if (level < enemy_level) {
    const int diff = std::min(enemy_level - level, 5);
    for (int i = 0; i < diff; ++i) boost += boost / 4;
  }
  exp += boost;
  if (db.exp_for(99) <= exp) exp = db.exp_for(99);
  return boost;
}

namespace {

// How an enemy takes an element. The upper element bits (0xFF80) and the
// basic ones (0x7F) are judged apart: an attack's elements count as
// covered by a set when every one of them is in it.
enum class Affinity { Immune, Absorbs, Resists, Normal };

Affinity affinity_to(int element, const EnemyDef& e) {
  const int group = (element & 0xFF80) ? 0xFF80 : 0x7F;
  const int mine = element & group;
  auto all_in = [mine](int set) { return (mine & ~set) == 0; };
  if (all_in(e.immune)) return Affinity::Immune;
  if (all_in(e.absorb)) return Affinity::Absorbs;
  if (all_in(e.strong)) return Affinity::Resists;
  return Affinity::Normal;
}

// A critical hit: four rolls, one per stat (a random 0-63 on top of the
// stat), and the highest picks the bonus. Ties go to the earlier stat.
int with_critical_bonus(int damage, const Status& s, const EnemyDef& e, int (*rand)(void*), void* rng) {
  std::array<int, 4> roll{};
  for (size_t k = 0; k < roll.size(); ++k) roll[k] = (rand(rng) & 0x3F) + s.stats_base[k];
  const auto top = int(std::max_element(roll.begin(), roll.end()) - roll.begin());
  if (top == stat::STR) return damage * 2;                                    // strength: double
  if (top == stat::CON) return damage + std::max(e.defense, damage) / 2;      // constitution: half of the larger
  if (top == stat::INT) return damage + int(isqrt(s.rooms));                  // intelligence: grows with exploring
  const int luck = s.stats_total[stat::LCK];                                  // luck: anything up to it
  return damage + (luck ? rand(rng) % luck : 0);
}

}  // namespace

int deal_damage(const Status& s, const EnemyDef& e, int attack, int element, int crit, int (*rand)(void*), void* rng,
                bool* critical) {
  if (critical) *critical = false;
  const int el = element ? element : 0x20;  // no element: a plain hit
  const Affinity how = affinity_to(el, e);
  if (how == Affinity::Immune) return 0xC000;           // "guard"
  if (how == Affinity::Absorbs) return attack + 0x8000;  // heals the enemy
  int damage = how == Affinity::Resists ? attack / 2 : attack;
  if (el & e.weak) damage *= 2;
  const bool lucky = crit > (rand(rng) & 0xFF);
  if (lucky) damage = with_critical_bonus(damage, s, e, rand, rng);
  if (critical) *critical = lucky;
  const int guard = s.worn(item::DRAGON_HELM) ? e.defense / 2 : e.defense;
  return std::min(std::max(damage - guard, 1), 9999);
}

PlayerDamage handle_player_damage(Status& s, int amount, int element, bool is_stone, int roll) {
  PlayerDamage r;
  int effects = element & ~0x1F;
  int kind = element & 0x1F;
  if (s.weak & effects) amount *= 2;
  if (s.resist & effects) amount /= 2;
  if (s.immune & effects) {
    // Immune to stone: the hit still lands, only without turning him to stone.
    if (s.immune & effects & ELEMENT_STONE) effects &= ~ELEMENT_STONE;
    else { r.immune = true; r.taken = 0; return r; }
  }
  // Absorbed: heals instead (at least 1). The Cat-eye Circlet drinks the
  // seventh kind of blow, twice over.
  const bool drunk = kind == 7 && s.worn(item::CAT_EYE_CIRCLET);
  if ((s.absorb & effects) || drunk) {
    r.healed = std::max(s.absorb & effects ? amount : amount * 2, 1);
    r.counted = s.hp != s.hp_max;
    s.hp = std::min(s.hp_max, s.hp + r.healed);
    r.immune = true;
    return r;
  }
  // The Ballroom Mask: a fifth less of anything but blows, cuts, water and stone.
  constexpr int kMasked = 0x8000 | 0x4000 | 0x2000 | 0x1000 | 0x0800 | ELEMENT_CURSE | ELEMENT_POISON;
  if ((effects & kMasked) && s.worn(item::BALLROOM_MASK)) amount -= amount / 5;
  // Already stone: an eighth of his most HP. A stone hit: his defence
  // counts twice and it may take nothing.
  if (is_stone || (effects & ELEMENT_STONE)) {
    const int taken = is_stone ? s.hp_max / 8 : std::max(0, amount - s.defense * 2);
    r.taken = taken;
    r.stone = !is_stone;
    r.struck_stone = is_stone;
    if (s.hp <= taken) {
      s.hp = 0;
      r.dead = is_stone;  // turned to stone at 0 HP, he crumbles once he lands
    } else {
      s.hp -= taken;
      r.counted = true;
    }
    return r;
  }
  // (Kinds from 16 on take an eighth of his most HP, whatever he wears.)
  int taken = kind < 16 ? amount - s.defense : s.hp_max / 8;
  if (s.poison) taken *= 2;
  if (const int charms = s.worn(item::TALISMAN); charms && s.stats_total[stat::LCK] * charms >= roll) {
    r.dodged = true;
    return r;
  }
  if (taken > 0) {
    if (kind == 0 || kind == 1) {
      if (taken * 2 >= s.hp_max) kind = 4;
      else if (amount * 50 >= s.hp_max) kind = 3;
      else kind = 2;
    }
  } else {
    // A hit that defence covers still takes 1; with 100 of it he doesn't even
    // flinch, unless it carries a curse or poison.
    r.shrugged = s.defense >= 100 && !(effects & (ELEMENT_CURSE | ELEMENT_POISON));
    kind = r.shrugged ? 0 : 2;
    taken = 1;
  }
  r.taken = taken;
  r.kind = kind;
  if (s.hp <= taken) { s.hp = 0; r.dead = true; }
  else {
    s.hp -= taken;
    r.counted = true;
    if (s.worn(item::BLOOD_CLOAK) && s.hearts < s.hearts_max) { s.add_hearts(taken); r.heart = true; }
    if (s.worn(item::FURY_PLATE)) s.buffs[Status::MORE_DEF] = std::max(s.buffs[Status::MORE_DEF], 0x200);
  }
  return r;
}

}  // namespace rq
