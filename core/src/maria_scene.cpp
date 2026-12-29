// The Alchemy Laboratory meeting's actors; see maria_scene.h.
#include "requiem/maria_scene.h"

#include "requiem/cutscene.h"
#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/red_door.h"
#include "requiem/sfx_ids.h"

namespace rq {

void MariaScene::spawn_walker() {
  walker = true;
  walker_step = 0;
  pad = 0;
}

void MariaScene::spawn_visitor(int screen_x, int screen_y) {
  here = true;
  step = 0;
  x = fx_from_int(screen_x);
  y = screen_y;
  vx = 0;
  anim = Anim{};
  door = DoorNone;
}

// One frame of animation `which` from the disc's tables, as the original's
// AnimateEntity steps (frames to hold, picture) pairs: a pair 0 starts the
// table over, 0xFF holds the last picture.
void MariaScene::animate(const CutsceneData& data, int which) {
  if (which < 0 || size_t(which) >= data.anims.size()) return;
  const std::vector<uint8_t>& t = data.anims[size_t(which)];
  auto at = [&t](int i) { return size_t(i) < t.size() ? int(t[size_t(i)]) : 0; };
  if (anim.timer == 0) {
    const int hold = at(anim.index * 2);
    if (hold == 0xFF) return;
    if (hold == 0) {
      anim.index = 1;
      anim.timer = at(0);
      anim.frame = at(1);
    } else {
      anim.timer = hold;
      anim.frame = at(anim.index * 2 + 1);
      ++anim.index;
    }
  }
  --anim.timer;
}

void MariaScene::update(const Player& p, int cam_x, uint32_t& flags, bool skipping, int door_step,
                        const CutsceneData& data) {
  sounds.clear();
  door = DoorNone;

  // The walker (func_801B8E0C).
  if (walker) {
    switch (walker_step) {
      case 0:
        pad = BTN_LEFT;
        walker_step = 1;
        break;
      case 1:
        if (fx_floor(p.x) - cam_x < kWalkToScreenX) {
          pad = 0;
          walker_step = 2;
        } else {
          pad = BTN_LEFT;
        }
        break;
      default:
        pad = 0;
        if (flags & F_RELEASE) walker = false;
        break;
    }
  }

  // The visitor (EntityMariaNZ0).
  if (!here) return;
  if (skipping && step < 12) {
    flags |= F_IN_PLACE;
    set_step(12);
  }
  switch (step) {
    case 0:
      anim.frame = 1;
      x = fx_from_int(kStartX);
      step = 1;
      break;
    case 1:
      if (flags & F_OPEN_DOOR) {
        sounds.push_back(sfx::DOOR_OPEN);
        door = DoorOpen;
        step = 2;
      }
      break;
    case 2:
      if (door_step == RedDoor::PassThrough || door_step == 0) {
        vx = kWalkSpeed;
        step = 3;
      } else if (door_step == RedDoor::Closed) {
        door = DoorOpen;  // it was still shutting behind him
      }
      break;
    case 3:
      animate(data, 0);
      x += vx;
      if (fx_floor(x) > kPastDoorX) {
        flags |= F_PAST_DOOR;
        door = DoorClose;
        step = 4;
      }
      break;
    case 4:
      animate(data, 0);
      x += vx;
      if (fx_floor(x) > kStopX) {
        flags |= F_IN_PLACE;
        set_step(5);
        vx = 0;
      }
      break;
    case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 13: {
      // Animation step - 4, until the script's next flag (8 << (step - 5)).
      const uint32_t next = 8u << (step - 5);
      animate(data, step - 4);
      if (flags & next) {
        const int to = step + 1;
        set_step(to);
        if (to == 6) animate(data, 2);  // the original starts its next animation at once here
        if (to == 14) vx = kWalkSpeed;
      }
      break;
    }
    case 14:
      animate(data, 10);
      x += vx;
      if (fx_floor(x) > kOffX) {
        flags |= F_OFF;
        step = 15;
      }
      break;
    case 15:
      animate(data, 10);
      x += vx;
      if (fx_floor(x) > kGoneX) here = false;
      break;
  }
}

uint32_t MariaScene::hash() const {
  const uint32_t state = uint32_t(walker) | uint32_t(walker_step) << 1 | uint32_t(here) << 4 | uint32_t(step) << 5 |
                         uint32_t(anim.frame) << 10 | uint32_t(anim.index) << 17 | uint32_t(anim.timer) << 23;
  return state ^ uint32_t(x) * 2654435761u;
}

}  // namespace rq
