#pragma once
// Tile collision, using the original game's per-tile collision type byte.
//
// Every tile has one collision code. Codes below 0x80 are plain: bit 0 means
// "solid for floors and ceilings", bit 1 means "solid for walls" (so 3 is an
// ordinary block and 1 is a floor you can't bump into sideways). Codes from
// 0x80 up describe shapes: 45, 22.5 and 11.25 degree floor and ceiling slopes,
// the blocks underneath / above slopes, half-height blocks, one-way floors,
// water, hazards and mist-only grates.
//
// classify() answers "what is at this pixel?" the way the original's
// collision probe does: which effects apply, and how far it is to the edges
// of the surface (adjusted for slopes) and of the tile itself. The player's
// sensors are built entirely on this. The shape rules are our own
// implementation of the behaviour documented by the decompilation.
#include <cstdint>

namespace rq {

struct Room;

namespace fx_bits {  // collision effects
constexpr uint32_t SOLID = 1u << 0;        // floors and ceilings
constexpr uint32_t SIDE = 1u << 1;         // walls
constexpr uint32_t BLOCK = SOLID | SIDE;
constexpr uint32_t SINK = 1u << 2;
constexpr uint32_t WATER = 1u << 3;
constexpr uint32_t MIST_ONLY = 1u << 4;    // grates: mist passes
constexpr uint32_t HURT = 1u << 5;
constexpr uint32_t FROM_ABOVE = 1u << 6;   // one-way floor (drop-through)
constexpr uint32_t FROM_BELOW = 1u << 7;   // one-way ceiling
constexpr uint32_t CEIL_SLOPE = 1u << 11;  // sloped ceiling (0x0800)
constexpr uint32_t GENTLE = 1u << 12;      // 22.5 degree (0x1000)
constexpr uint32_t GENTLER = 1u << 13;     // 11.25 degree (0x2000)
constexpr uint32_t RISES_LEFT = 1u << 14;  // high side on the left (0x4000)
constexpr uint32_t FLOOR_SLOPE = 1u << 15; // sloped floor (0x8000)
}  // namespace fx_bits

struct Collider {
  uint32_t effects = 0;
  // Distances from the probed pixel, tile-based (raw) and surface-based
  // (adjusted for slope shape). Left/top are <= 0, right/bottom >= 0 for a
  // plain tile.
  int raw_left = 0, raw_top = 0, raw_right = 0, raw_bottom = 0;
  int left = 0, top = 0, right = 0, bottom = 0;
  bool object = false;  // an object's solid (Room::solids), not a tile: no dropping through it
};

Collider classify(const Room& room, int px, int py, bool nested = false);

// Collision codes used by the room text format and tests.
namespace col {
constexpr uint8_t EMPTY = 0x00, FLOOR_ONLY = 0x01, BLOCK = 0x03;
constexpr uint8_t SLOPE45_R = 0x80, UNDER_FLOOR_SLOPE = 0x81, SLOPE45_L = 0x83;
constexpr uint8_t CEIL45_L = 0x84, OVER_CEIL_SLOPE = 0x85, CEIL45_R = 0x87;
constexpr uint8_t SLOPE22_R0 = 0x88, SLOPE22_R1 = 0x89, SLOPE22_L1 = 0x8C, SLOPE22_L0 = 0x8D;
constexpr uint8_t CEIL22_L1 = 0x8E, CEIL22_L0 = 0x8F, CEIL22_R1 = 0x92, CEIL22_R0 = 0x93;
constexpr uint8_t SLOPE11_R0 = 0x94, SLOPE11_R1 = 0x95, SLOPE11_R2 = 0x96, SLOPE11_R3 = 0x97;
constexpr uint8_t SLOPE11_L3 = 0x9A, SLOPE11_L2 = 0x9B, SLOPE11_L1 = 0x9C, SLOPE11_L0 = 0x9D;
constexpr uint8_t DROP_THROUGH = 0xE7, WATER = 0xED, SPIKES = 0xF4, GRATE = 0xF8;
}  // namespace col

bool is_floor_slope_code(uint8_t code);
bool is_ceiling_slope_code(uint8_t code);

}  // namespace rq
