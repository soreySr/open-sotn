#pragma once
// Number tables the original game stores as data: animation sequences,
// per-frame hitboxes, scenery layouts, geometry, stat tables. They are game
// content, so the engine doesn't contain them: the importer reads them from
// the player's own disc into a pack's "tables" file (docs/ASSET_IDS.md), and
// each GameTable below is filled from it when the packs load.
//
// A GameTable reads like the array it replaces (t[i], range-for, std::size,
// decay to a pointer). Until it is loaded every entry is zero; code that
// needs the real values checks loaded(). Rules and formulas stay in code;
// only data lives here.
#include <array>
#include <cstddef>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

namespace rq {

class GameTableBase {
 public:
  GameTableBase(const char* id, size_t count, size_t ints_per_entry);
  GameTableBase(const GameTableBase&) = delete;
  GameTableBase& operator=(const GameTableBase&) = delete;
  const char* id() const { return id_; }
  size_t size() const { return count_; }
  size_t ints() const { return count_ * per_; }
  bool loaded() const { return loaded_; }
  // Sets the entries from a flat list of ints (count * ints_per_entry), or
  // back to zeros with an empty list.
  bool set(const std::vector<long long>& ints);

 protected:
  virtual void fill(const std::vector<long long>& ints) = 0;
  virtual void clear() = 0;

 private:
  const char* id_;
  size_t count_, per_;
  bool loaded_ = false;
};

namespace detail {
// How many ints make one entry, and how to build one from them. Entries are
// numbers, fixed-size rows of numbers, or small structs of numbers.
template <class T, class = void> struct TableEntry;
template <class T> struct TableEntry<T, std::enable_if_t<std::is_arithmetic_v<T>>> {
  static constexpr size_t kInts = 1;
  static void build(const long long* v, T& out) { out = T(v[0]); }
};
template <class T, size_t N> struct TableEntry<std::array<T, N>> {
  static constexpr size_t kInts = N * TableEntry<T>::kInts;
  static void build(const long long* v, std::array<T, N>& out) {
    for (size_t i = 0; i < N; ++i) TableEntry<T>::build(v + i * TableEntry<T>::kInts, out[i]);
  }
};
// A struct made only of N ints, filled in field order. Tables of such a
// struct declare it: template <> struct detail::TableEntry<UVWH> : detail::IntFields<UVWH, 4> {};
template <class T, size_t N> struct IntFields {
  static_assert(sizeof(T) == N * sizeof(int) && std::is_trivially_copyable_v<T>, "a struct of N ints");
  static constexpr size_t kInts = N;
  static void build(const long long* v, T& out) {
    int tmp[N];
    for (size_t i = 0; i < N; ++i) tmp[i] = int(v[i]);
    std::memcpy(&out, tmp, sizeof tmp);
  }
};
}  // namespace detail

template <class T>
class GameTable : public GameTableBase {
 public:
  GameTable(const char* id, size_t count)
      : GameTableBase(id, count, detail::TableEntry<T>::kInts), data_(count) {}
  const T& operator[](size_t i) const { return data_[i]; }
  operator const T*() const { return data_.data(); }
  const T* data() const { return data_.data(); }
  const T* begin() const { return data_.data(); }
  const T* end() const { return data_.data() + data_.size(); }

 protected:
  void fill(const std::vector<long long>& ints) override {
    for (size_t i = 0; i < data_.size(); ++i)
      detail::TableEntry<T>::build(ints.data() + i * detail::TableEntry<T>::kInts, data_[i]);
  }
  void clear() override { data_.assign(data_.size(), T{}); }

 private:
  std::vector<T> data_;
};

// Every table the engine declares, for the importer's checks and the loader.
const std::vector<GameTableBase*>& game_tables();

// Loads a tables file (JSON: {"id": [numbers...], ...}). Tables it names are
// filled; tables it doesn't name keep their values. Returns false (with the
// reason) on a malformed file or a table of the wrong length.
bool load_game_tables(const std::string& path, std::string& error);
// Back to all zeros (before a new set of packs loads).
void clear_game_tables();

}  // namespace rq
