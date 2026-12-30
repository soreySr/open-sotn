#pragma once
// Background blocks: the single pictures the Castle Entrance's outdoor rooms
// are dressed with (bushes, foreground trees, the distant trees, the castle
// wall), and the objects that place them.
//
// Following the original (sotn-decomp: e_room_bg.h, no3/background_block_init.c,
// no3/e_outdoor_ents.c), a block is one entry of a table of 21 kinds, chosen
// by its parameter: each kind plays a short animation from the stage's own
// animation set (0x8001) at its own draw priority, palette and shading.
//
// Unlike room objects, these live in SCREEN space, as the original keeps
// them: a 16.16 position on the 256x240 screen. Every frame, after the
// camera has moved by (dx, dy), each one moves by (dx, dy) * parallax / 256
// (the original's per-object `unk68`), keeping the fraction; so blocks with
// parallax 0x100 stay put in the room, smaller values drift past slower
// (further away) and larger ones faster (nearer). Objects with no parallax
// move with the room.
//
// The "makers" are layout objects that never draw: they place blocks as the
// camera scrolls, reading a table of (x, parameter) pairs. Blocks they place
// share 64 slots (the original's objects 192-255); when all are taken, a
// block is skipped. A block is removed once it is more than 128 px off the
// screen (ASSUMED: the original's "destroy when out of camera" flag on the
// object type these use; its flags come from the disc's enemy table,
// enemy "common". Confirm against the disc).
#include <cstdint>
#include <string>
#include <vector>

#include "requiem/fixed.h"

namespace rq {

struct Room;

// The player's draw priority (the original's g_zEntityCenter). Blocks below
// it are drawn behind the player, others in front.
constexpr int kPlayerZ = 148;

// One kind of block, as the original's block table lists it.
struct BlockStyle {
  enum : uint8_t { SHADE = 0x08, SCALE_X = 0x01, SCALE_Y = 0x02 };  // draw flags
  int z;              // draw priority
  int palette;        // 0: each part's own palette; 0x8000 | n: palette n for every part
  int draw_flags;     // SHADE: colours scaled by the block's opacity / 128 (0x80 = as is);
                      // SCALE_*: drawn at the block's scale, which no maker sets (0: not drawn)
  bool additive;      // blend-bit pixels are added in (the original's translucent "add")
  int unk5a;          // the original's unk5A (1 on kind 0xC only): ASSUMED to move the texture
                      // area on by one, so it draws from the importer's _t1 variant
  const uint8_t* anim;  // (frames, picture) pairs; 0 loops back, 0xFF holds the last
};
constexpr int kBlockStyles = 21;
const BlockStyle* block_style(int params);  // nullptr when out of range

// The table is the Castle Entrance's (no3, and np3, its second visit). Every
// other stage of the game that places a "background_block" numbers its kinds
// by a table of its own, so a kind that is a front tree at the entrance is
// something else in the Long Library. True for those stages. Their blocks
// aren't drawn from here; the Colosseum and the clock's chamber bring theirs to life
// themselves (colosseum_works.cpp, castle_mechanisms.cpp).
// TODO: read the Long Library's (st/lib) and the Clock Tower's (st/nz1) own
// tables from the disc.
bool has_own_block_kinds(const std::string& stage);

struct BgBlock {
  int object = -1;     // the room object that is this block, or -1 when a maker placed it
  fx x = 0, y = 0;     // screen position, 16.16
  int parallax = 0;    // 1/256ths of the camera's movement; 0: moves with the room
  int params = 0;      // which BlockStyle
  int opacity = 0;     // for SHADE kinds
  int scale = 0;       // for SCALE kinds
  bool started = false;
  int pose = 0, timer = 0, frame = 0;  // the original's animation state

  // The original's AnimateEntity over the kind's animation.
  void animate();
};

// A layout object that places blocks.
struct BlockMaker {
  enum class Kind : uint8_t {
    ForegroundTree,  // "foreground_tree": the big trees in front (parameter 1: the paler row behind them)
    Foliage,         // "foliage_maker": the bushes along the path
    DistantTrees,    // "background_pine_maker": the dark tree shapes far away
    CastleWall,      // "background_wall": two pieces of the castle wall, then gone
  };
  Kind kind = Kind::Foliage;
  int object = -1;     // index in the room's object list
  int params = 0;
  fx x = 0, y = 0;     // screen position, 16.16
  int parallax = 0;
  bool camera_locked = false;  // no parallax but stays put in the room
  int step = 0;
  int t = 0;           // how far through its table
};
// A maker for one of the room's objects, if it is one.
bool make_block_maker(const Room& room, int object, int cam_x, int cam_y, BlockMaker& out);

class BgBlocks {
 public:
  static constexpr int kSlots = 64;

  void clear() { blocks_.clear(); makers_.clear(); finished_.clear(); }

  // Brings a room object to life if it is a block or a block maker; false
  // if it is neither, or a block of a stage with kinds of its own
  // (has_own_block_kinds). `cam_x/cam_y`: the camera now (screen = room - camera).
  bool spawn(const Room& room, int object, int cam_x, int cam_y);
  // The room object has gone (out of the spawn window, or replaced in its slot).
  void remove_object(int object);

  // One frame of the makers, then of the blocks, in the original's order.
  // `scroll_x` is the camera's x before it moves this frame.
  // extra: the picture's width beyond the original's 256 (Game::view_extra).
  // Makers place blocks that much earlier (further right) and blocks are
  // removed that much further out, so a wider picture sees no pop-in.
  void update(int scroll_x, int extra = 0);
  // After the camera moved by (dx, dy) = (old - new): the parallax shift.
  void scroll(int dx, int dy);

  // Room objects that removed themselves this frame (the castle wall, and
  // placed blocks that left the screen); the game frees their slots.
  std::vector<int> take_finished() { std::vector<int> f; f.swap(finished_); return f; }

  const std::vector<BgBlock>& blocks() const { return blocks_; }
  const std::vector<BlockMaker>& makers() const { return makers_; }
  int placed_count() const;  // blocks taking one of the 64 slots

 private:
  BgBlock* place(int params, fx x, fx y, int parallax);
  void update_maker(BlockMaker& m, int scroll_x, int extra);

  std::vector<BgBlock> blocks_;
  std::vector<BlockMaker> makers_;
  std::vector<int> finished_;
};

}  // namespace rq
