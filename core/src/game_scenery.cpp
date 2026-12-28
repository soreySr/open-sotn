// The castle's living scenery: the Outer Wall's rain and the hum of its
// lift, and the colours that move by themselves (stage_colours.h). Only what
// is seen and heard: none of it changes the game.
//
// The rain is heard from the first room whose weather shows it and goes on
// through the rooms after it, until one that stops it (most of the rooms
// inside do). The lift's gears hum once its lever has been thrown, from the
// moment the lever comes near: louder the nearer he is to it, twice as far
// off up and down as across, and from the side of the screen it stands on.
// How loud it last was stays when he leaves by a door close to it.
//
// The rope's colours run from the same moment. The sky's by the weather: each
// kind has a program and a colour behind everything, in the stage's table.
//
// Behaviour from the decomp: st/no1/unk_36490.c (the sky, the rain and what
// ends it), unk_39184.c (the lever), st/e_trigger_before_castle_warp.h (the
// Castle Keep's programs). This is our own implementation of it.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "requiem/game.h"
#include "requiem/sfx_ids.h"
#include "requiem/sound.h"

namespace rq {
namespace {

constexpr int kRopeProgram = 3;
constexpr int kKeepPrograms = 9;  // the Castle Keep's: 1 to 9
constexpr int kHumReach = 0xA0;   // how far the gears are heard

struct Hum { int volume, pan; };

// `x`, `y` the lever, `cam_x` the original's screen.
Hum gears_hum(int x, int y, int cam_x, int him_x, int him_y) {
  const int across = std::abs(x - him_x) / 2, down = std::abs(y - him_y);
  const int far = int(std::sqrt(double(across * across + down * down)));
  const int off = x - cam_x - 0x80;
  const int side = std::clamp((std::abs(off) - 0x20) >> 5, 0, 8);
  return {std::clamp(kHumReach - far, 0, 127), off < 0 ? -side : side};
}

}  // namespace

// The stage's colours as they were imported.
const PaletteTable& Game::stage_palettes() const {
  const auto own = sprites_->stage_palettes.find(sprite_look(room_.stage));
  return own == sprites_->stage_palettes.end() ? sprites_->palettes : own->second;
}

// The room's own colours, as he comes into it.
void Game::enter_room_colours() {
  if (colours_stage_ != room_.stage) {
    colours_stage_ = room_.stage;
    const auto set = stage_colour_sets_.find(room_.stage);
    stage_colours_.enter_stage(set == stage_colour_sets_.end() ? nullptr : &set->second);
    if (sprites_) sprites_->stage.clear();  // (the next picture takes the new stage's colours afresh)
  }
  stage_colours_.enter_room(room_.colour_program);
  room_colours_on_ = lift_seen_running_ = false;
}

// An object coming near, for the sounds and colours it brings.
void Game::scenery_comes_near(const Room::Object& o) {
  // Rooms place several of some, all alike: one sets the colours going.
  const auto once = [](bool& done) { return !std::exchange(done, true); };
  if (o.name == "ow_rain_ends") {
    stop_rain();
  } else if (o.name == "ow_weather") {
    if ((castle_flags_.no1_weather & 0x7F) == 0 && once(rain_heard_)) play_sfx(sfx::RAIN_LOOP);
  } else if (o.name == "ow_sky") {
    if (once(room_colours_on_)) stage_colours_.start(Mechanisms::sky_look(castle_flags_.no1_weather).program, false);
  } else if (o.name == "ow_lift_lever") {
    if (castle_flags_.no1_lift && once(lift_seen_running_)) stage_colours_.start(kRopeProgram, false);
  } else if (o.name == "castle_warp_trigger") {
    if (once(room_colours_on_))
      for (int n = 1; n <= kKeepPrograms; ++n) stage_colours_.start(n, true);
  }
}

void Game::stop_rain() {
  if (rain_heard_) play_sfx(Mixer::RELEASE_RAIN);
  rain_heard_ = false;
}

void Game::stop_hum() {
  if (hum_) play_sfx(Mixer::RELEASE_LOOP);
  hum_ = 0;
}

void Game::update_scenery_sounds() {
  if (room_.stage != "no1" || room_.loading_room) {
    stop_rain();
    stop_hum();
    return;
  }
  const Mechanism* lever = nullptr;
  for (const Mechanism& m : mechanisms_.list)
    if (m.kind == Mechanism::Kind::OwLiftHandle && !m.gone) lever = &m;
  if (!lever || !castle_flags_.no1_lift) return;
  if (!std::exchange(lift_seen_running_, true)) stage_colours_.start(kRopeProgram, false);  // thrown just now
  const Hum h = gears_hum(fx_floor(lever->x), fx_floor(lever->y), cam_x_,
                          fx_floor(player_.x), fx_floor(player_.y));
  if (!h.volume) return stop_hum();
  const int now = h.volume << 8 | (h.pan + 8);
  if (now != hum_) play_sfx(hum_ ? int(Mixer::LOOP_LEVEL) : int(sfx::ELEVATOR_GEARS_LOOP), h.volume, h.pan);
  hum_ = now;
}

}  // namespace rq
