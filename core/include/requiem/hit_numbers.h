#pragma once
// The numbers of blows and cures. Two kinds, as in the original:
//
// - What his blows do to others (with the Spirit Orb), where the blow met its
//   mark (sotn-decomp: st/entity_damage_display.h, st/collision.h). They stand
//   in the room, rise half a pixel a frame, flicker between two colours and
//   are there for 63 frames, the last 5 see-through. A plain number falls
//   together out of a wide, flat smear; a critical one swells and settles
//   again under "CRITICAL!!"; "GUARD" stands where a blow did nothing; and an
//   enemy that drinks the blow shows what it drank in blue.
// - What he loses or is given (dra/7879C.c): it swells twice as it rises from
//   him, waits, then flies in 16 frames, small and with a loop, to his health
//   display, dropping specks. There it swells twice more, rests, and is pulled
//   apart sideways. It stands on the screen, not in the room.
//
// The health display (hud.h) lets its HP stand for 64 frames after a blow or a
// cure; the number is there at the 60th, so it lands just before the count.
//
// Drawing only: his real HP changes at once, nothing in play reads these back,
// and they are not hashed. All of a number's motion goes by its age.
#include <cstdint>
#include <vector>

#include "requiem/fx_draw.h"

namespace rq {

class Framebuffer;
struct SpriteBank;

struct HitNumbers {
  struct Spot { int x = 0, y = 0; };

  enum class Blow : uint8_t { Plain, Critical, Absorbed, Guarded };
  struct Dealt {
    Blow kind = Blow::Plain;
    int amount = 0;
    Spot at;      // room px
    int age = 0;  // frames; unseen in the one it is made in
  };

  struct Speck { int x = 0, y = 0, left = 0; };  // room px
  struct Taken {
    int amount = 0;
    bool cure = false;
    Spot from;    // px of the picture
    int age = 0;
    std::vector<Speck> specks;
  };

  static constexpr int DEALT_FRAMES = 64;            // gone at this age
  static constexpr int LANDS = 60, TAKEN_FRAMES = 108;  // at the display; gone
  static constexpr size_t MOST_DEALT = 32, MOST_TAKEN = 8;  // at a time; more aren't shown

  std::vector<Dealt> dealt;
  std::vector<Taken> taken;

  void clear() { dealt.clear(); taken.clear(); }
  void strike(Blow kind, int amount, Spot room);
  void take(int amount, bool cure, Spot picture);
  // One frame. `display`: the top left corner of the health display in the
  // picture; `view`: the picture's in the room. `still`: the game stands still
  // for an announcement, and only his own go on.
  void update(Spot display, Spot view, bool still);

  // How a number of his looks at its age. Its middle, half its digits' size,
  // and how far its top and bottom are pulled apart.
  struct Pose { int x = 0, y = 0, half_w = 0, half_h = 0, pulled = 0; };
  static Pose pose(const Taken& n, Spot display);

  void show_dealt(FxList& out) const;                          // room px
  void show_taken(FxList& out, Spot display, Spot view) const;  // px of the picture
};

// Draw them, `off` px further left and up (the camera's, and its shaking).
// Without the pictures: the engine's own small figures.
void draw_dealt_numbers(Framebuffer& fb, const HitNumbers& numbers, const SpriteBank* bank, HitNumbers::Spot off);
void draw_taken_numbers(Framebuffer& fb, const HitNumbers& numbers, const SpriteBank* bank, HitNumbers::Spot display,
                        HitNumbers::Spot view, HitNumbers::Spot off);

}  // namespace rq
