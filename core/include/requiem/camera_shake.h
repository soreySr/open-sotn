#pragma once
// The picture shaken by a heavy blow (behaviour from the decomp's
// dra/624DC.c, ShakeCamera): it is thrown as far one way as the other, frame
// by frame, a pixel less each time round, and is still again on the last
// frame. A new blow starts it afresh, whatever was left of the one before.
#include <cstdint>

namespace rq {

struct CameraShake {
  enum Kind : uint8_t { Still, Small, Sideways, Medium, Heavy } kind = Still;
  int age = 0;     // frames since it began
  int offset = 0;  // how far the camera is off this frame

  bool sideways = false;

  void start(Kind k) { kind = k; age = 0; sideways = k == Sideways; }
  void step() {
    if (kind == Still) { offset = 0; return; }
    const int reach = kind == Heavy ? 6 : 3;     // px at first
    const int rounds = kind == Small ? 1 : 2;    // there and back so many times at each reach
    const int frames = reach * rounds * 2;
    const int far = reach - age / (rounds * 2);
    offset = age % 2 ? -far : far;
    if (++age >= frames) { kind = Still; offset = 0; }
  }
  int dx() const { return sideways ? offset : 0; }
  int dy() const { return sideways ? 0 : offset; }
};

}  // namespace rq
