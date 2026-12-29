// The first look of a room just entered.
//
// A room's objects come alive behind the black, but take their first step
// only when play goes on, after the fade. Many get their picture in that step
// (scenery pieces, mechanisms, the makers that place trees and bushes), so
// they used to appear a moment after the room did. The original gives them
// two steps behind the black (decomp: dra/5087C.c, RunMainEngine: after
// InitRoomEntities, Update twice) and only then fades in.
//
// Stepping them early here would shift every enemy's timing and random
// numbers. So the room takes its first step ahead of time for the picture
// alone, two of them as in the original: everything they may touch is put
// aside, they are made, what is drawn of them is kept, and everything is put
// back as it was. The kept state is drawn until the real second step, which
// by the same state and the same random numbers comes out the same: nothing
// jumps when play goes on.
#include <tuple>
#include <type_traits>
#include <utility>

#include "requiem/game.h"

namespace rq {

namespace {
template <class T>
struct Values;
template <class... T>
struct Values<std::tuple<T&...>> { using type = std::tuple<std::remove_cv_t<T>...>; };
}  // namespace

struct Game::FirstLookParts {
  // What is drawn of a room and its objects.
  static auto seen(Game& g) {
    return std::tie(g.room_, g.enemies_, g.props_, g.object_slot_, g.room_fgs_, g.bg_blocks_, g.bridge_, g.red_doors_,
                    g.castle_door_, g.mechanisms_, g.wildlife_, g.marble_sky_, g.chapel_sky_, g.sky_flashes_,
                    g.lightning_, g.hall_shade_, g.sky_swirl_, g.sky_angle_, g.warp_, g.crypt_, g.cavern_,
                    g.relic_sparkles_, g.cam_dy_, g.death_, g.maria_, g.clock_meeting_, g.hip_meeting_,
                    g.chapel_meeting_, g.arena_scene_, g.richter_scene_, g.librarian_, g.twin_, g.lib_demon_, g.kara_,
                    g.hip_, g.lair_, g.ric_, g.dream_, g.dream_scene_, g.dop_, g.scylla_);
  }
  // What else the room's step may touch.
  static auto touched(Game& g) {
    return std::tuple_cat(
        std::tie(g.player_, g.status_, g.relics_, g.rng_, g.frame_, g.castle_flags_, g.flags_stage_, g.slot_owner_,
                 g.in_view_, g.beaten_, g.taken_, g.unknown_objects_, g.cam_x_, g.cam_y_, g.cam_bounds_, g.camera_locks_,
                 g.snap_camera_, g.transition_, g.run_, g.door_, g.opening_done_, g.dialogue_, g.cutscene_flags_,
                 g.arena_talk_heard_, g.hip_prize_out_, g.richter_talks_, g.scene_safe_, g.waking_, g.robbed_,
                 g.lightning_idle_, g.ferry_talk_, g.shop_held_for_),
        std::tie(g.zombie_spawner_, g.merman_spawner_, g.ghost_spawners_, g.guard_spawners_, g.medusa_spawners_,
                 g.enemy_serials_, g.tags_, g.shot_ids_, g.hits_landed_, g.blocks_, g.armor_lord_beaten_,
                 g.beaten_guards_, g.subs_, g.hands_, g.hand_items_, g.shield_, g.shield_fx_, g.threw_timer_,
                 g.pending_damage_, g.pending_element_, g.dying_, g.flung_damage_, g.damage_numbers_, g.effects_),
        std::tie(g.sound_events_, g.castle_music_, g.quiet_wind_, g.hall_fade_, g.was_scene_quiet_, g.last_music_,
                 g.fading_music_, g.music_fade_, g.fade_frames_, g.roar_, g.hum_, g.rain_heard_, g.lift_seen_running_,
                 g.room_colours_on_, g.palette_fx_, g.stage_colours_, g.confession_bells_, g.loaded_quiet_, g.coffin_),
        std::tie(g.notice_, g.message_box_, g.relic_msg_, g.stage_name_, g.shake_, g.announcements_, g.pieces_,
                 g.hero_effects_, g.hero_lights_, g.after_images_, g.words_, g.mist_, g.red_tint_, g.struck_colours_,
                 g.water_fx_, g.water_index_, g.water_count_, g.water_pain_, g.flash_, g.card_));
  }
};

struct Game::FirstLook {
  Values<decltype(FirstLookParts::seen(std::declval<Game&>()))>::type picture;
  int left = kSteps - 1;  // frames of play it is still drawn for
  static constexpr int kSteps = 2;
};

void Game::take_first_look(int frames_ahead) {
  first_look_.reset();
  if (transition_.phase == Transition::FADE_OUT && transition_.target < 0) return;
  using Look = FirstLookParts;
  const Values<decltype(Look::seen(*this))>::type seen = Look::seen(*this);
  const Values<decltype(Look::touched(*this))>::type touched = Look::touched(*this);
  looking_ahead_ = true;
  frame_ += uint32_t(frames_ahead);
  for (int k = 0; k < FirstLook::kSteps; ++k, ++frame_) {
    rand8();  // (a frame's first number is the swing's: step())
    cavern_.update();
    crypt_.update(room_, {cam_x_, view_w_, fx_floor(player_.x), fx_floor(player_.y), 0}, castle_flags_.has(UpperFlag::SpikesLit));
    step_room(0);
  }
  looking_ahead_ = false;
  auto look = std::make_shared<FirstLook>(FirstLook{Look::seen(*this)});
  Look::seen(*this) = seen;
  Look::touched(*this) = touched;
  first_look_ = std::move(look);
}

void Game::leave_first_look() {
  if (first_look_ && --first_look_->left < 0) first_look_.reset();
}

// While a room's first look is there, it takes the place of what it is the
// look of, for as long as one picture is drawn.
Game::FirstLookShown::FirstLookShown(const Game& game) : g(const_cast<Game&>(game)) { trade(); }
Game::FirstLookShown::~FirstLookShown() { trade(); }
void Game::FirstLookShown::trade() {
  if (!g.first_look_) return;
  auto now = FirstLookParts::seen(g);
  std::apply([&](auto&... mine) {
    std::apply([&](auto&... kept) { (std::swap(mine, kept), ...); }, g.first_look_->picture);
  }, now);
}

}  // namespace rq
