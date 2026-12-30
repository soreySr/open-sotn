#pragma once
// On-screen touch controls for phones and tablets (the iOS app): where the
// game's picture goes and where each control sits for the screen's shape,
// which buttons the fingers hold, and the controls' pictures.
//
// Layouts:
//  - Wide (landscape): the picture fills the height, centred; the cross on
//    the left and the four buttons on the right sit over its sides, the
//    shapes (mist; bat, wolf) a short reach above them, Map and Start at the
//    bottom middle.
//  - Tall (portrait, or a nearly square open foldable): the picture across
//    the top, the controls on a panel below it.
//  - Folded part way (a foldable held like a small laptop): the picture
//    above the fold, the panel below it, nothing under the fold itself.
//
// The look is our own, after the game's gothic style: a stone plus-shaped pad with a
// gold edge and a pointed mark on each arm, crimson buttons ringed in gold with pale bone
// marks (a rising arrow for jump, a sword, a turning arrow for backdash, a
// shield for the other hand, wings, mist, a wolf's head and two arrows turning), and a dark
// panel with a gold rule and a row of pointed arches.
//
// Buttons map to the game's (input.h) as a gamepad's do: south jump, west
// attack, north backdash, east the other hand, L1 mist, R1 bat, R2 wolf, and
// L2, beside the mist, swaps the sub-weapons once he has the Twin Emblem.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"

namespace rq {

struct TouchRect {
  float x = 0, y = 0, w = 0, h = 0;
  bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

class TouchControls {
 public:
  enum class Mode { Wide, Tall, Folded };

  // The screen in pixels, pixels per point, the safe area (inside notches
  // and rounded corners), a fold's band (w or h 0: none) and the picture's
  // shape (width over height).
  void layout(int w, int h, float unit, TouchRect safe, TouchRect fold, double picture_aspect);
  // Whether there is a button to swap the sub-weapons (only while he has the
  // Twin Emblem switched on); it counts from the next layout.
  void set_swap(bool on) { swap_ = on; }
  bool swap() const { return swap_; }
  Mode mode() const { return mode_; }
  TouchRect picture() const { return picture_; }  // where to draw the game
  // The shape (width over height) of the space the picture may fill, for
  // a picture fitted to the screen.
  double area_shape() const { return area_shape_; }

  // A finger down or moving (pixels), and one lifted.
  void touch(int64_t finger, float x, float y);
  void lift(int64_t finger);
  void lift_all();
  uint16_t held() const;
  // Whether a point (pixels) is on one of the controls.
  bool on_control(float x, float y) const { return press_of(x, y) != 0; }

  // The controls' picture, `w` x `h` with see-through pixels (0xAARRGGBB);
  // `changed` says whether it needs drawing again.
  bool changed() const { return changed_; }
  void draw(Framebuffer& fb);

  // Drawing the whole picture again on every press is slow on a large
  // screen, so a front end can instead keep `draw_released` (all controls
  // up) and lay each pressed control's own small picture over it.
  // `state` says how a control is pressed (its held buttons, as `pressed`
  // lists them); `sprite` draws it so into `out` and says where it goes.
  void draw_released(Framebuffer& fb);
  struct Press { int control; uint16_t state; };
  std::vector<Press> pressed() const;
  TouchRect sprite(int control, uint16_t state, Framebuffer& out) const;
  // All of them at once, for a front end to make ahead of time and away from
  // the game's own thread (on a copy of this): on a phone's screen one press
  // alone takes a tenth of a second to draw, several times that unoptimised.
  struct Picture { int control = 0; uint16_t state = 0; TouchRect at; Framebuffer pixels{1, 1}; };
  struct Pictures { int generation = 0; Framebuffer released{1, 1}; std::vector<Picture> pressed; };
  Pictures pictures();
  // Bumped whenever the layout changes (the pictures kept go stale).
  int generation() const { return generation_; }
  // Whether the pictures of an earlier layout still do while new ones are
  // made: nothing has changed since but the swap button coming or going.
  bool still_fits(int generation) const { return generation >= fits_since_ && generation <= generation_; }

  struct Control {
    enum Kind { Cross, Round, Pill } kind = Round;
    uint16_t button = 0;  // what it presses (a cross: all four directions)
    int mark = 0;         // which picture
    float x = 0, y = 0;   // centre
    float r = 0;          // radius (a pill: half its height)
    float half_w = 0;     // a pill's half width
    std::string label;
  };
  const std::vector<Control>& controls() const { return controls_; }

 private:
  uint16_t press_of(float x, float y) const;

  Mode mode_ = Mode::Wide;
  int w_ = 0, h_ = 0;
  float unit_ = 1;
  TouchRect picture_, panel_, fold_;
  std::vector<Control> controls_;
  std::map<int64_t, uint16_t> fingers_;
  uint16_t drawn_held_ = 0xFFFF;
  bool changed_ = true;
  int generation_ = 0, fits_since_ = 0;
  double area_shape_ = 16.0 / 9;
  bool swap_ = false;
};

}  // namespace rq
