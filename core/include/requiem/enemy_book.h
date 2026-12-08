#pragma once
// The librarian's enemy list's data (librarian_lists.h): each entry's
// name and numbers and its picture, from your disc (import_enemies.cpp) or
// a pack (docs/CONTENT_PACKS.md, enemy_book and enemy_pictures).
#include <cstdint>
#include <string>
#include <vector>

namespace rq {

struct EnemyBook {
  struct Entry {
    bool present = false;
    int table_id = -1, level = 0, hp = 0, exp = 0;
    int strong = 0, immune = 0, weak = 0, absorb = 0;
    int rare_item = 0, uncommon_item = 0;
    std::string name;
  };
  std::vector<Entry> entries;
  // The pictures: 16-bit colour (the original's, 0 clear), one per entry.
  int pic_w = 0, pic_h = 0;
  std::vector<std::vector<uint16_t>> pictures;

  const Entry* entry(int i) const {
    return i >= 0 && i < int(entries.size()) && entries[size_t(i)].present ? &entries[size_t(i)] : nullptr;
  }
  const std::vector<uint16_t>* picture(int i) const {
    return i >= 0 && i < int(pictures.size()) && !pictures[size_t(i)].empty() ? &pictures[size_t(i)] : nullptr;
  }
};

bool load_enemy_book(const std::string& path, EnemyBook& out, std::string& error);
bool load_enemy_pictures(const std::string& path, EnemyBook& out, std::string& error);

}  // namespace rq
