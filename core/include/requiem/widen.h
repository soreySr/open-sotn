#pragma once
// Widening a still background: what to show beside a picture that ends.
//
// A background that neither moves nor repeats is one screen (256 px) wide in
// the original, so a wider picture needs more of it. What is added is cut
// from the picture itself: blocks of it are laid side by side, each chosen
// for how well it goes on from what is there already, near its own height,
// and joined along the line between them where the two differ least (the
// "image quilting" of Efros and Freeman, 2001). Every pixel is one of the
// picture's own: nothing is blended and no pattern laid over it, so its
// colours, its grain and its dithering go on as they are.
//
// The first joining line winds through the picture's outer kReach px, so it
// is that strip and what is beyond that change; the middle stays as it is.
#include <cstdint>
#include <memory>
#include <vector>

#include "requiem/framebuffer.h"

namespace rq {

struct WidePlan {
  static constexpr int kReach = 40;
  int w = 0, h = 0, extend = 0;
  // Row by row, (extend + w + extend) x h: which pixel of the picture (y * w + x).
  std::vector<uint32_t> from;
  int width() const { return w + 2 * extend; }
};

// `px`: w x h, alpha 0 see-through; `behind`: what shows there. `extend`: the
// px wanted at each side. The same picture always gives the same plan.
WidePlan widen(const std::vector<uint32_t>& px, int w, int h, int extend, uint32_t behind);

// The same, kept: a picture is planned once (a quarter of a second or so).
struct StillPicture { std::vector<uint32_t> px; int w = 0, h = 0, extend = 0; uint32_t behind = 0; };
std::shared_ptr<const WidePlan> wide_plan(const StillPicture& p);
// Plans these ahead of time, off the game's own thread.
void plan_ahead(std::vector<StillPicture> pictures);

// Backgrounds of this kind in the rooms (render.cpp).
struct Room;
bool still_background(const Room& room, int view_w);  // whether it would leave the picture's sides bare
void prepare_backgrounds(const std::vector<Room>& rooms, int view_w);  // plans them ahead
// FOR THE PREVIEW (requiem_headless --clouds), until the owner has chosen: the
// background as it was widened before, its edge reflected and faded over.
void set_old_widening(bool on);
void draw_still_background(Framebuffer& fb, const Room& room);  // nothing but it

}  // namespace rq
