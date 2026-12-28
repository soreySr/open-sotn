// See breakable_list.h.
#include "requiem/breakable_list.h"

#include <map>

#include "requiem/game.h"
#include "requiem/sprites.h"

namespace rq {

namespace {

std::string item_name(const ItemDb& items, int drop) {
  if (drop == prize::HEART_VESSEL) return "Heart Vessel";
  if (drop == prize::LIFE_VESSEL) return "Life Vessel";
  if (drop == prize::SMALL_HEART) return "a small heart";
  if (drop == prize::BIG_HEART) return "a big heart";
  if (const int gold = prize::gold(drop)) return "$" + std::to_string(gold);
  if (drop >= prize::SUBWEAPON_FIRST && drop <= prize::SUBWEAPON_LAST) return "a sub-weapon";
  if (drop < 0x80) return "drop " + std::to_string(drop);
  const int item = drop - 0x80;
  return item < item::NUM_HAND ? items.hand_item(item).name : items.body_item(item - item::NUM_HAND).name;
}

const char* how_it_falls(FallsApart f) {
  switch (f) {
    case FallsApart::TallCandelabrum: return ", falls into four pieces";
    case FallsApart::ShortCandelabrum: return ", falls into three pieces";
    case FallsApart::Brazier: return ", bursts into four pieces";
    case FallsApart::TallBrazier: return ", bursts into six pieces and its foot";
    default: return "";
  }
}

}  // namespace

BreakableList list_breakables(const Game& game) {
  BreakableList out;
  std::map<std::string, int> plain;
  for (int i = 0; i < game.room_count(); ++i) {
    const Room& r = game.world_room(i);
    const Game::StageData* d = game.stage_data(r.stage);
    for (size_t k = 0; k < r.objects.size(); ++k) {
      const Room::Object& o = r.objects[k];
      const bool table = o.name == "candle_table" && !(o.params & 0x600);
      if (o.name != "breakable" && !table) continue;
      BreakableList::Spot s;
      s.room = r.id;
      s.object = int(k);
      s.x = o.x;
      s.y = o.y;
      s.kind = table ? 0 : o.params >> 12 & 0xF;
      s.holds = table ? 0 : o.params & 0xFFF;
      s.prize = game.prize_of(r.stage, o);
      if (!table && s.kind == 0) { ++plain[r.stage]; continue; }
      const Game::StageData::BreakableType* t =
          d && !table && size_t(s.kind) < d->breakables.size() ? &d->breakables[size_t(s.kind)] : nullptr;
      if (table) {
        s.what = "candle table";
      } else if (!t || t->anim.empty()) {
        s.what = "?";
        s.trouble = "the stage's data has no such kind: it won't be there";
      } else {
        const bool own = t->set & 0x8000;
        s.what = t->name.empty() ? "breakable" : t->name;
        if (!own) s.what += t->anim[0][1] ? " (a plain candle)" : " (not seen)";
        s.what += how_it_falls(t->falls);
        if (t->remains) s.what += ", leaves a stump";
        if (const SpriteBank* bank = game.sprite_bank(); bank && own) {
          const SpriteSet* set = bank->find(r.stage + "_ovl" + std::to_string(t->set & 0x7FFF));
          if (!set || !set->has_frame(t->anim[0][1])) s.trouble = "its picture wasn't imported";
          const SpriteSet* pieces = bank->find(r.stage + "_candelabrum_pieces");
          if ((t->falls == FallsApart::TallCandelabrum || t->falls == FallsApart::ShortCandelabrum) && !(pieces && pieces->has_frame(1)))
            s.trouble += std::string(s.trouble.empty() ? "" : "; ") + "its pieces' pictures weren't imported";
        }
      }
      if (s.prize >= 0) {
        if (d && size_t(s.prize) < d->prize_drops.size())
          s.gives = item_name(game.items(), d->prize_drops[size_t(s.prize)]) + ", once";
        else
          s.trouble += std::string(s.trouble.empty() ? "" : "; ") + "the stage has no prize " + std::to_string(s.prize);
      } else if (s.holds != prize::DUMMY) {
        s.gives = item_name(game.items(), s.holds) + (t && t->drop == -3 ? "" : ", with the Cube of Zoe");
      }
      out.spots.push_back(std::move(s));
    }
  }
  for (const auto& [stage, n] : plain) out.plain.push_back(stage + ": " + std::to_string(n) + " of kind 0");
  return out;
}

std::vector<std::string> breakable_lines(const BreakableList& list) {
  std::vector<std::string> out;
  std::string room;
  for (const BreakableList::Spot& s : list.spots) {
    if (s.room != room) out.push_back(room = s.room);
    out.push_back("  at " + std::to_string(s.x) + "," + std::to_string(s.y) + "  kind " + std::to_string(s.kind) + ": " + s.what +
                  (s.gives.empty() ? "" : "; gives " + s.gives) + (s.trouble.empty() ? "" : "  <- " + s.trouble));
  }
  if (!list.plain.empty()) out.push_back("The ordinary ones:");
  for (const std::string& p : list.plain) out.push_back("  " + p);
  return out;
}

}  // namespace rq
