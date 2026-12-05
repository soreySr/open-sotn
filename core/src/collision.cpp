#include "requiem/collision.h"

#include "requiem/room.h"

namespace rq {
using namespace fx_bits;

namespace {

// Shape families, keyed by (code - 0x80). Several codes share a rule and
// differ only by an offset that says which tile of a multi-tile slope this is.
enum class Shape {
  None, UnderFloorSlope, OverCeilSlope,
  Floor45R, Floor45L, Floor22R, Floor22L, Floor11R, Floor11L,
  Ceil45L, Ceil45R, Ceil22L, Ceil22R, Ceil11L, Ceil11R,
  Simple,  // a fixed effect, possibly on half the tile only
};

struct ShapeInfo {
  Shape shape;
  int offset;          // 16 * (tiles from the high/far end) for multi-tile slopes
  uint32_t effects;    // for Simple
  int half;            // for Simple: 0 whole tile, 1 bottom half only, 2 top half only
};

ShapeInfo shape_of(int t) {
  switch (t) {
    case 0x01: case 0x02: case 0x0A: case 0x0B: case 0x18: case 0x19: return {Shape::UnderFloorSlope, 0, 0, 0};
    case 0x05: case 0x06: case 0x10: case 0x11: case 0x22: case 0x23: return {Shape::OverCeilSlope, 0, 0, 0};
    case 0x00: return {Shape::Floor45R, 0, 0, 0};
    case 0x03: return {Shape::Floor45L, 0, 0, 0};
    case 0x04: return {Shape::Ceil45L, 0, 0, 0};
    case 0x07: return {Shape::Ceil45R, 0, 0, 0};
    case 0x08: return {Shape::Floor22R, 16, 0, 0};
    case 0x09: return {Shape::Floor22R, 0, 0, 0};
    case 0x0C: return {Shape::Floor22L, 16, 0, 0};
    case 0x0D: return {Shape::Floor22L, 0, 0, 0};
    case 0x0E: return {Shape::Ceil22L, 16, 0, 0};
    case 0x0F: return {Shape::Ceil22L, 0, 0, 0};
    case 0x12: return {Shape::Ceil22R, 16, 0, 0};
    case 0x13: return {Shape::Ceil22R, 0, 0, 0};
    case 0x14: return {Shape::Floor11R, 48, 0, 0};
    case 0x15: return {Shape::Floor11R, 32, 0, 0};
    case 0x16: return {Shape::Floor11R, 16, 0, 0};
    case 0x17: return {Shape::Floor11R, 0, 0, 0};
    case 0x1A: return {Shape::Floor11L, 48, 0, 0};
    case 0x1B: return {Shape::Floor11L, 32, 0, 0};
    case 0x1C: return {Shape::Floor11L, 16, 0, 0};
    case 0x1D: return {Shape::Floor11L, 0, 0, 0};
    case 0x1E: return {Shape::Ceil11L, 48, 0, 0};
    case 0x1F: return {Shape::Ceil11L, 32, 0, 0};
    case 0x20: return {Shape::Ceil11L, 16, 0, 0};
    case 0x21: return {Shape::Ceil11L, 0, 0, 0};
    case 0x24: return {Shape::Ceil11R, 48, 0, 0};
    case 0x25: return {Shape::Ceil11R, 32, 0, 0};
    case 0x26: return {Shape::Ceil11R, 16, 0, 0};
    case 0x27: return {Shape::Ceil11R, 0, 0, 0};
    // Half and whole-tile specials.
    case 0x65: return {Shape::Simple, 0, FROM_BELOW | SOLID, 2};
    case 0x66: return {Shape::Simple, 0, FROM_BELOW | SOLID, 1};
    case 0x67: return {Shape::Simple, 0, FROM_ABOVE | SOLID, 2};
    case 0x68: return {Shape::Simple, 0, FROM_ABOVE | SOLID, 1};
    case 0x69: return {Shape::Simple, 0, SINK, 2};
    case 0x6A: return {Shape::Simple, 0, WATER, 2};
    case 0x6D: return {Shape::Simple, 0, WATER, 0};
    case 0x6E: case 0x6F: case 0x70: case 0x71: case 0x72: case 0x73: return {Shape::Simple, 0, BLOCK, 0};
    case 0x74: case 0x75: case 0x76: case 0x77: return {Shape::Simple, 0, HURT, 0};
    case 0x78: return {Shape::Simple, 0, MIST_ONLY | BLOCK, 0};
    case 0x79: return {Shape::Simple, 0, WATER, 1};
    case 0x7A: return {Shape::Simple, 0, SINK, 1};
    case 0x7B: return {Shape::Simple, 0, SINK, 0};
    case 0x7C: return {Shape::Simple, 0, SOLID, 2};
    case 0x7D: return {Shape::Simple, 0, SOLID, 1};
    case 0x7E: return {Shape::Simple, 0, BLOCK, 2};
    case 0x7F: return {Shape::Simple, 0, BLOCK, 1};
    default:   return {Shape::None, 0, 0, 0};
  }
}

}  // namespace

bool is_floor_slope_code(uint8_t code) {
  if (code < 0x80) return false;
  const Shape s = shape_of(code - 0x80).shape;
  return s == Shape::Floor45R || s == Shape::Floor45L || s == Shape::Floor22R || s == Shape::Floor22L ||
         s == Shape::Floor11R || s == Shape::Floor11L;
}

bool is_ceiling_slope_code(uint8_t code) {
  if (code < 0x80) return false;
  const Shape s = shape_of(code - 0x80).shape;
  return s == Shape::Ceil45L || s == Shape::Ceil45R || s == Shape::Ceil22L || s == Shape::Ceil22R ||
         s == Shape::Ceil11L || s == Shape::Ceil11R;
}

Collider classify(const Room& room, int px, int py, bool nested) {
  Collider c;
  for (const Room::Solid& s : room.solids) {
    if (px < s.x0 || px >= s.x1 || py < s.y0 || py >= s.y1) continue;
    c.effects = s.effects;
    c.raw_left = c.left = s.x0 - px;
    c.raw_right = c.right = s.x1 - 1 - px;
    c.raw_top = c.top = s.y0 - py;
    c.raw_bottom = c.bottom = s.y1 - 1 - py;
    c.object = true;
    return c;
  }
  const uint8_t code = room.code_px(px, py);
  // Distances to the tile's edges. "From the right/bottom" (fr, fb) are how
  // far the pixel is from the tile's right and bottom edges.
  c.raw_left = c.left = -(px & 15);
  c.raw_right = c.right = c.left + 15;
  c.raw_top = c.top = -(py & 15);
  c.raw_bottom = c.bottom = c.top + 15;
  if (!(code & 0x80)) {
    c.effects = code & BLOCK;
    return c;
  }

  const ShapeInfo s = shape_of(code - 0x80);
  const int fr = c.right, fb = c.bottom;  // 0..15
  const int off = s.offset;
  auto solid_if = [&](bool cond, uint32_t shape_bits) { c.effects = shape_bits | (cond ? SOLID : 0); };

  switch (s.shape) {
    case Shape::None:
      break;

    // A block directly under a floor slope (or over a ceiling slope) joins
    // it: its surface is the slope's surface in the neighbouring tile.
    case Shape::UnderFloorSlope:
      if (nested) { c.effects = SOLID; break; }
      {
        const Collider above = classify(room, px, py + c.top - 1, true);
        if (above.effects & FLOOR_SLOPE) {
          if (above.effects & SOLID) c.top += above.top - 1;
          c.effects = above.effects | BLOCK;
        } else {
          c.effects = FLOOR_SLOPE | BLOCK;
        }
      }
      break;
    case Shape::OverCeilSlope:
      if (nested) { c.effects = SOLID; break; }
      {
        const Collider below = classify(room, px, py + c.bottom + 1, true);
        if (below.effects & CEIL_SLOPE) {
          if (below.effects & SOLID) c.bottom += below.bottom + 1;
          c.effects = below.effects | BLOCK;
        } else {
          c.effects = CEIL_SLOPE | BLOCK;
        }
      }
      break;

    // Floor slopes rising to the right: solid below the line; the distance to
    // the surface replaces the distance to the tile top.
    case Shape::Floor45R:
      solid_if(fr + fb < 16, FLOOR_SLOPE);
      if (c.effects & SOLID) c.left = c.top = fr + fb - 15;
      break;
    case Shape::Floor22R:
      solid_if(fr + off + fb * 2 < 32, FLOOR_SLOPE | GENTLE);
      if (c.effects & SOLID) {
        c.left = fr + off + fb * 2 - 31;
        c.top = ((fr + off) >> 1) + fb - 15;
      }
      break;
    case Shape::Floor11R:
      solid_if(fr + off + fb * 4 < 64, FLOOR_SLOPE | GENTLER);
      if (c.effects & SOLID) {
        c.left = fr + off + fb * 4 - 63;
        c.top = ((fr + off) >> 2) + fb - 15;
      }
      break;

    // Floor slopes rising to the left.
    case Shape::Floor45L:
      solid_if(fr >= fb, FLOOR_SLOPE | RISES_LEFT);
      if (c.effects & SOLID) { c.top = fb - fr; c.right = -c.top; }
      break;
    case Shape::Floor22L:
      solid_if(fr + off >= fb * 2, FLOOR_SLOPE | RISES_LEFT | GENTLE);
      if (c.effects & SOLID) c.top = fb - ((off + fr) >> 1);
      break;
    case Shape::Floor11L:
      solid_if(fr + off >= fb * 4, FLOOR_SLOPE | RISES_LEFT | GENTLER);
      if (c.effects & SOLID) c.top = fb - (fr + off) / 4;
      break;

    // Ceiling slopes whose underside rises to the left (deeper on the right).
    case Shape::Ceil45L:
      solid_if(fr <= fb, CEIL_SLOPE);
      if (c.effects & SOLID) { c.left = fr - fb; c.bottom = -c.left; }
      break;
    case Shape::Ceil22L:
      solid_if(fr + off <= fb * 2, CEIL_SLOPE | GENTLE);
      if (c.effects & SOLID) { c.left = fr + off - fb * 2; c.bottom = -c.left / 2; }
      break;
    case Shape::Ceil11L:
      solid_if(fr + off <= fb * 4, CEIL_SLOPE | GENTLER);
      if (c.effects & SOLID) { c.left = fr + off - fb * 4; c.bottom = -c.left / 4; }
      break;

    // Ceiling slopes whose underside rises to the right (deeper on the left).
    case Shape::Ceil45R:
      solid_if(fr + fb > 14, CEIL_SLOPE | RISES_LEFT);
      if (c.effects & SOLID) c.right = c.bottom = c.left + 15 + c.top;
      break;
    case Shape::Ceil22R:
      solid_if(fr + off + fb * 2 > 29, CEIL_SLOPE | RISES_LEFT | GENTLE);
      if (c.effects & SOLID) c.bottom = (((c.left + off - 15) >> 1) + 15) + c.top;
      break;
    case Shape::Ceil11R:
      solid_if(fr + off + fb * 4 > 59, CEIL_SLOPE | RISES_LEFT | GENTLER);
      if (c.effects & SOLID) c.bottom = (((c.left + off - 45) >> 2) + 15) + c.top;
      break;

    case Shape::Simple:
      if (s.half == 0) {
        c.effects = s.effects;
      } else if (s.half == 1) {  // bottom half only
        if (fb < 8) { c.effects = s.effects; c.top += 8; }
      } else {                   // top half only
        if (fb >= 8) { c.effects = s.effects; c.bottom -= 8; }
      }
      break;
  }
  return c;
}

}  // namespace rq
