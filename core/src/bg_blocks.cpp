#include "requiem/bg_blocks.h"

#include <algorithm>
#include <iterator>

#include "requiem/anim_pairs.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"

namespace rq {

namespace {

// --- the block table -------------------------------------------------------
// Values as the decomp lists them (no3/background_block_init.c). NOT YET
// CHECKED against your disc's NO3.BIN: the importer can confirm them once
// it can read the disc (see docs/NEXT_STEPS.md).
constexpr uint8_t kAnim0[] = {16, 11, 0, 0};
const GameTable<uint8_t> kAnim1("bg_blocks.anim1", 12);
constexpr uint8_t kAnim2[] = {16, 50, 0, 0};
constexpr uint8_t kAnim3[] = {16, 51, 0, 0};
constexpr uint8_t kAnim4[] = {16, 41, 0, 0};
constexpr uint8_t kAnim5[] = {16, 42, 0, 0};
constexpr uint8_t kAnim6[] = {16, 43, 0, 0};
constexpr uint8_t kAnim7[] = {16, 44, 0, 0};
constexpr uint8_t kAnim8[] = {16, 38, 0, 0};
constexpr uint8_t kAnim9[] = {16, 45, 0, 0};
constexpr uint8_t kAnim10[] = {16, 46, 0, 0};
constexpr uint8_t kAnim11[] = {16, 55, 0, 0};
constexpr uint8_t kAnim12[] = {16, 2, 0, 0};
constexpr uint8_t kAnim13[] = {16, 60, 255, 0};
constexpr uint8_t kAnim14[] = {16, 61, 255, 0};
constexpr uint8_t kAnim15[] = {16, 62, 255, 0};

constexpr int S = BlockStyle::SHADE, SXY = BlockStyle::SHADE | BlockStyle::SCALE_X | BlockStyle::SCALE_Y;
const BlockStyle kStyles[kBlockStyles] = {
    // z, palette, draw flags, additive, unk5A, animation
    {105, 0, 0, false, 0, kAnim0},           // 0x00
    {105, 0, 0, true, 0, kAnim1},            // 0x01
    {192, 0x8068, 0, false, 0, kAnim2},      // 0x02 foreground tree
    {191, 0, S, false, 0, kAnim3},           // 0x03 foreground tree, back row
    {192, 0x8069, 0, false, 0, kAnim2},      // 0x04 foreground tree
    {191, 0x8068, S, false, 0, kAnim3},      // 0x05 foreground tree, back row
    {64, 0, 0, false, 0, kAnim4},            // 0x06-0x09 bushes
    {64, 0, 0, false, 0, kAnim5},
    {64, 0, 0, false, 0, kAnim6},
    {64, 0, 0, false, 0, kAnim7},
    {193, 0, 0, false, 0, kAnim11},          // 0x0A
    {64, 0, 0, false, 0, kAnim12},           // 0x0B castle wall (lower piece)
    {63, 0, 0, false, 1, kAnim10},           // 0x0C castle wall
    {62, 0x8049, SXY, false, 0, kAnim8},     // 0x0D
    {61, 0, SXY, false, 0, kAnim8},          // 0x0E
    {61, 0x8049, SXY, false, 0, kAnim8},     // 0x0F
    {57, 0, 0, false, 0, kAnim9},            // 0x10 distant trees
    {57, 0, 0, false, 0, kAnim10},           // 0x11 distant trees, last one
    {193, 0, S, false, 0, kAnim13},          // 0x12-0x14 extras on the front trees
    {193, 0, S, false, 0, kAnim14},
    {193, 0, S, false, 0, kAnim15},
};

// --- the makers' tables (decomp: no3/e_outdoor_ents.c) ----------------------
// Foreground trees: (screen x where it enters, picture << 8 | y) pairs.
const GameTable<uint16_t> kTreeRow0("bg_blocks.tree_row0", 70);
const GameTable<uint16_t> kTreeRow1("bg_blocks.tree_row1", 66);
// Bushes: (x, block kind) pairs.
const GameTable<uint16_t> kFoliage("bg_blocks.foliage", 144);
// Distant trees: x only.
const GameTable<uint16_t> kDistantTreeX("bg_blocks.distant_tree_x", 7);

template <class Table>
int pairs(const Table& t) { return int(std::size(t) / 2); }

fx with_hi(fx v, int hi) { return fx(uint32_t(hi) << 16 | (uint32_t(v) & 0xFFFF)); }
int hi(fx v) { return int(int16_t(uint32_t(v) >> 16)); }

}  // namespace

const BlockStyle* block_style(int params) {
  return (params >= 0 && params < kBlockStyles) ? &kStyles[params] : nullptr;
}

bool has_own_block_kinds(const std::string& stage) {
  static constexpr const char* kStages[] = {"are", "cen", "lib", "nz1",
                                            "rare", "rcat", "rlib", "rno0", "rno1", "rno4", "rnz1"};
  return std::find(std::begin(kStages), std::end(kStages), stage) != std::end(kStages);
}

void BgBlock::animate() {
  if (const BlockStyle* s = block_style(params)) play_pairs(pose, timer, frame, s->anim);
}

bool make_block_maker(const Room& room, int object, int cam_x, int cam_y, BlockMaker& out) {
  const Room::Object& o = room.objects[size_t(object)];
  BlockMaker m;
  if (o.name == "foreground_tree") m.kind = BlockMaker::Kind::ForegroundTree;
  else if (o.name == "foliage_maker") m.kind = BlockMaker::Kind::Foliage;
  else if (o.name == "background_pine_maker") m.kind = BlockMaker::Kind::DistantTrees;
  else if (o.name == "background_wall") m.kind = BlockMaker::Kind::CastleWall;
  else return false;
  m.object = object;
  m.params = o.params;
  m.x = fx_from_int(o.x - cam_x);
  m.y = fx_from_int(o.y - cam_y);
  out = m;
  return true;
}

bool BgBlocks::spawn(const Room& room, int object, int cam_x, int cam_y) {
  BlockMaker m;
  if (make_block_maker(room, object, cam_x, cam_y, m)) {
    makers_.push_back(m);
    return true;
  }
  const Room::Object& o = room.objects[size_t(object)];
  if (o.name != "background_block" || has_own_block_kinds(room.stage)) return false;
  BgBlock b;
  b.object = object;
  b.params = o.params;
  b.x = fx_from_int(o.x - cam_x);
  b.y = fx_from_int(o.y - cam_y);
  blocks_.push_back(b);
  return true;
}

void BgBlocks::remove_object(int object) {
  std::erase_if(makers_, [object](const BlockMaker& m) { return m.object == object; });
  std::erase_if(blocks_, [object](const BgBlock& b) { return b.object == object; });
}

int BgBlocks::placed_count() const {
  int n = 0;
  for (const BgBlock& b : blocks_) n += b.object < 0;
  return n;
}

BgBlock* BgBlocks::place(int params, fx x, fx y, int parallax) {
  if (placed_count() >= kSlots) return nullptr;  // every slot taken: this one is skipped
  BgBlock b;
  b.params = params;
  b.x = x;
  b.y = y;
  b.parallax = parallax;
  blocks_.push_back(b);
  return &blocks_.back();
}

void BgBlocks::update_maker(BlockMaker& m, int scroll_x, int extra) {
  using K = BlockMaker::Kind;
  switch (m.kind) {
    case K::ForegroundTree: {
      const uint16_t* table = m.params ? kTreeRow1 : kTreeRow0;
      const int n = m.params ? pairs(kTreeRow1) : pairs(kTreeRow0);
      const int speed = m.params ? 320 : 448;
      if (m.step == 0) {  // the trees already on screen
        m.step = 1;
        m.camera_locked = true;
        m.parallax = speed;
        for (; m.t < n && table[m.t * 2] <= 352 + extra; ++m.t) {
          const int v = table[m.t * 2 + 1];
          if (BgBlock* b = place(((v >> 8) & 0xFF) + m.params, fx_from_int(table[m.t * 2]), fx_from_int(v & 0xFF), speed))
            if (m.params) b->opacity = 0x60;
        }
        return;
      }
      m.x = with_hi(m.x, 128);
      const uint16_t edge = uint16_t(scroll_x * speed / 256 + 352 + extra);
      if (m.t >= n || edge < table[m.t * 2]) return;
      const int v = table[m.t * 2 + 1];
      const fx bx = fx_from_int(int16_t(uint16_t(edge - table[m.t * 2] + 368 + extra)));
      BgBlock* b = place(((v >> 8) & 0xFF) + m.params, bx, fx_from_int(v & 0xFF), speed);
      if (b) {
        if (m.params) {
          b->opacity = 0x60;
        } else if (m.t == 7 || m.t == 10 || m.t == 15) {
          // A few front trees get an extra picture on them, a little above or below.
          const fx x = b->x, y = b->y;
          const int kind = m.t == 7 ? 0x12 : m.t == 10 ? 0x13 : 0x14;
          const int dy = m.t == 7 ? -16 : m.t == 10 ? 48 : 4;
          if (BgBlock* extra = place(kind, x, with_hi(y, hi(y) + dy), speed)) extra->opacity = 0x40;
        }
      }
      ++m.t;
      return;
    }
    case K::Foliage: {
      const int n = pairs(kFoliage);
      if (m.step == 0) {
        m.step = 1;
        m.camera_locked = true;
        m.parallax = 0xC0;
        m.t = 0;
        for (; m.t < n && kFoliage[m.t * 2] <= 288 + extra; ++m.t)
          place(kFoliage[m.t * 2 + 1], fx_from_int(kFoliage[m.t * 2]), fx_from_int(hi(m.y)), 0xC0);
        return;
      }
      m.x = with_hi(m.x, 128);
      const uint16_t edge = uint16_t(scroll_x * 0xC0 / 0x100 + 288 + extra);
      if (m.t >= n || edge < kFoliage[m.t * 2]) return;
      const fx bx = with_hi(m.x, int16_t(uint16_t(edge - kFoliage[m.t * 2] + 288 + extra)));  // keeps the maker's fraction
      place(kFoliage[m.t * 2 + 1], bx, fx_from_int(hi(m.y)), 0xC0);
      ++m.t;
      return;
    }
    case K::DistantTrees: {
      const int n = int(std::size(kDistantTreeX));
      if (m.step == 0) {
        m.step = 1;
        m.camera_locked = true;
        m.t = 0;
        for (; m.t < n && kDistantTreeX[m.t] <= 288 + extra; ++m.t)
          place(0x10, fx_from_int(kDistantTreeX[m.t]), fx_from_int(hi(m.y)), 0x18);
        return;
      }
      m.x = with_hi(m.x, 0x80);
      const uint16_t edge = uint16_t(scroll_x * 0x18 / 0x100 + 288 + extra);
      if (m.t >= n || edge < kDistantTreeX[m.t]) return;
      const fx bx = with_hi(m.x, int16_t(uint16_t(edge - kDistantTreeX[m.t] + 288 + extra)));
      place(m.t == 5 ? 0x11 : 0x10, bx, fx_from_int(hi(m.y)), 0x18);
      ++m.t;
      return;
    }
    case K::CastleWall: {
      // Two pieces, at their own depths; then the wall object is gone.
      if (place(0x0C, fx_from_int(hi(m.x)), fx_from_int(hi(m.y)), 0x80))
        place(0x0B, fx_from_int(hi(m.x) + 0x40), fx_from_int(0x80), 0xC0);
      m.step = -1;
      return;
    }
  }
}

void BgBlocks::update(int scroll_x, int extra) {
  for (size_t i = 0; i < makers_.size();) {
    update_maker(makers_[i], scroll_x, extra);
    if (makers_[i].step < 0) {
      finished_.push_back(makers_[i].object);
      makers_.erase(makers_.begin() + std::ptrdiff_t(i));
    } else {
      ++i;
    }
  }
  for (size_t i = 0; i < blocks_.size();) {
    BgBlock& b = blocks_[i];
    if (b.started) {
      const int sx = hi(b.x), sy = hi(b.y);
      if (sx < -128 - extra || sx > 384 + extra || sy < -128 || sy > 352) {
        if (b.object >= 0) finished_.push_back(b.object);
        blocks_.erase(blocks_.begin() + std::ptrdiff_t(i));
        continue;
      }
    }
    b.started = true;
    b.animate();
    ++i;
  }
}

void BgBlocks::scroll(int dx, int dy) {
  auto shift = [dx, dy](fx& x, fx& y, int parallax) {
    if (parallax) {  // the original: position += camera movement * parallax * 0x100, in 16.16
      x = fx(uint32_t(x) + uint32_t(dx) * uint32_t(parallax) * 0x100u);
      y = fx(uint32_t(y) + uint32_t(dy) * uint32_t(parallax) * 0x100u);
    } else {         // stays put in the room
      x = fx(uint32_t(x) + (uint32_t(dx) << 16));
      y = fx(uint32_t(y) + (uint32_t(dy) << 16));
    }
  };
  for (BlockMaker& m : makers_) shift(m.x, m.y, m.parallax);
  for (BgBlock& b : blocks_) shift(b.x, b.y, b.parallax);
}

}  // namespace rq
