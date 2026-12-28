#pragma once
// The transformation effect between Alucard's forms, re-implemented from the
// decomp's EntityPlayerBlinkWhite (DRA 7879C.c, its mode table at DRA.BIN
// 0x800AD670). Our own code: it follows the original's rules, not its source.
//
// Changing to or from the bat or the wolf, the player's picture is cut into
// eight horizontal strips that sway sideways as a travelling wave (the
// "ripple"). The sway grows, the form changes at its peak, and it dies away
// again; then a faint shimmering white light passes over the new form (the
// "flash") and fades.
//
// Ripple (the original's modes 0x20 bat in, 0x21 bat out, 0x23 wolf in,
// 0x24 wolf out). While it plays the ordinary picture is hidden and the
// strips stand in for it:
// - Each strip edge k (0 top .. 8 bottom) moves sideways by
//   ((sin(wave - k * 0x600) >> 7) * amp) / 256 px (4096-step sine), and
//   each strip is sheared between its top and bottom edges' offsets. wave
//   grows 0x100 a frame, so the wave runs down the picture.
// - amp: bat in rises 8 a frame to 0x80, then falls 8 a frame; bat out
//   rises 8 a frame (to 0x80 at most) until the bat's body has grown back,
//   then falls 8 a frame; wolf in rises 0x10 a frame to 0x100, then falls 8;
//   wolf out rises 0x10 a frame (to 0x100 at most) until the body has grown
//   back, then falls 8. The peak and the end are what the player code waits
//   for (bat::ENTER/EXIT_STAGE_FRAMES, wolf::ENTER/EXIT_FRAMES); a unit test
//   keeps the two in step.
//
// Flash (modes 0x1B after the bat and after the wolf turns back, 0x25 after
// the wolf forms). Drawn over the ordinary picture:
// - The same strips, every opaque pixel white (PAL_FILL_WHITE), shaded per
//   strip edge by ((sin(a) + 0x1000) >> 6) * level / 0x100 (128 = as is) and
//   added to the screen at a quarter strength (draw mode 0x31). Strip edge k
//   uses angle[k % 8]; angle[i] starts at i << 9 and grows 0x200 a frame, so
//   the light shimmers down the picture.
// - level rises (0x1B: 0x50 a frame, 0x25: 0xA a frame) to 0x100, then
//   holds a frame, then falls 10 a frame and the effect ends.
//   TODO(verify): the original holds the level while a player status flag is
//   set (0x400000 for 0x1B, 0x40000000 for 0x25); what sets those flags isn't
//   known yet, so the level never holds here.
//
// The mist form has no part in it (the original removes the effect in mist;
// the mist cloud has its own). Getting hit mid-change ends the ripple at
// once; a flash already under way fades as usual.
//
// The strips divide the picture's opaque extent; the original divides the
// frame's own rectangle, which can include a transparent margin. The wolf's
// pieces are rippled together as one picture.
//
// TODO(verify): the original raises bat-in's sway faster (0x10 a frame, to
// 0x100) when the frame being drawn is already one of the bat's; the player
// code's bat timing (17 + 17 frames) assumes the slower rate, kept here.
// Confirm both against a recording.
#include <array>
#include <cstdint>

#include "requiem/framebuffer.h"

namespace rq {

struct Player;

struct TransformFx {
  enum Kind : uint8_t { None, BatIn, BatOut, WolfIn, WolfOut, FlashQuick, FlashSlow };
  enum Phase : uint8_t { Off, Rise, Fall, FlashUp, FlashHold, FlashDown };

  Kind kind = None;
  Phase phase = Off;
  int amp = 0;    // the ripple's sway (the original's unk98)
  int wave = 0;   // the ripple's phase (unk9C), 0x1000 a turn
  int level = 0;  // the flash's brightness (unk90), 0-0x100
  std::array<int, 8> angle{};  // the flash's shimmer, per strip edge
  int flash_frames = 0;        // frames the flash has been drawn
  // The form being left: its frame set (the player's FrameSet as a number;
  // -1 none) and frame as the change began. A turning-back pose shows no
  // frame of its own (animation 0xCA), so while the ripple plays the old
  // form's last frame stays in view, the way the original's effect keeps
  // drawing it (its bat-form state, D_801396E0).
  // TODO(verify): which frame the original keeps for the wolf.
  int held_set = -1, held_frame = 0;
  void hold(int set, int frame) { held_set = set; held_frame = frame; }

  bool active() const { return phase != Off; }
  bool rippling() const { return phase == Rise || phase == Fall; }
  bool flashing() const { return phase == FlashUp || phase == FlashHold || phase == FlashDown; }

  void start(Kind k);
  void stop() { *this = TransformFx{}; }
  // One frame, after the player's own (the original runs it as an entity,
  // after the player). The turning-back ripples wait on the player's body.
  void update(const Player& p);

  // The ripple's sideways shift of strip edge k (0 top .. 8 bottom), px.
  int edge_shift(int k) const;
  // The flash's shade at strip edge k (0-0x80; 0x80 = the white as is).
  int edge_shade(int k) const;
};

// Ripples (picture replaced) or flashes (light over the picture) whatever
// `draw` puts down: it is called with a clear transparent canvas the size of
// `fb`, and the effect composites the result onto `fb`.
template <class DrawFn>
void draw_with_transform_fx(Framebuffer& fb, Framebuffer& scratch, const TransformFx& t, DrawFn&& draw);
void composite_transform_fx(Framebuffer& fb, const Framebuffer& picture, const TransformFx& t);

template <class DrawFn>
void draw_with_transform_fx(Framebuffer& fb, Framebuffer& scratch, const TransformFx& t, DrawFn&& draw) {
  if (!t.active()) { draw(fb); return; }
  if (t.flashing()) draw(fb);  // the flash lies over the ordinary picture
  if (scratch.width() != fb.width() || scratch.height() != fb.height()) scratch.resize(fb.width(), fb.height());
  scratch.clear(0);
  draw(scratch);
  composite_transform_fx(fb, scratch, t);
}

}  // namespace rq
