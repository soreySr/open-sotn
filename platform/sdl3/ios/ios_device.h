#pragma once
// What the iOS app asks UIKit for that SDL does not give (ios_device.mm):
// a foldable's hinge and where its fold divides the screen, and the folder
// the player's files are shared in.
#include <SDL3/SDL.h>

#include <string>

namespace rq::ios {

struct Fold {
  int status = 0;        // 0 unknown or no hinge, 1 closed, 2 part way open, 3 fully open (UIHingeStatus)
  float angle = 0;       // radians
  SDL_FRect band{};      // where the fold divides the window (points; w or h 0: none)
  bool operator==(const Fold& o) const {
    return status == o.status && band.x == o.band.x && band.y == o.band.y && band.w == o.band.w && band.h == o.band.h;
  }
};

// Starts watching the hinge (once) and returns what is known now.
Fold fold(SDL_Window* window);

// The app's Documents folder (where Files and Finder put shared files).
std::string documents_dir();

}  // namespace rq::ios
