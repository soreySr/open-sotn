// The Outer Wall's small living things; see castle_mechanisms.h.
//
// The mouse: across from the Doppelganger's exit a mouse sits a while,
// then scurries back and forth along a short stretch of floor. Now and then,
// heading left through the middle of it, it hops three times.
//
// The bird: at the foot of the Outer Wall (room 3) a bird has a nest. Each
// time Alucard comes down there it flies in from the right, lands by the
// nest, tends it a while and flies off left; each visit (castle flag
// no1_birds, 0-8) the chicks are bigger. On the eighth they have grown into
// two birds that sit by the nest and then fly away themselves, and the
// cycle starts again.
//
// The spyglass: standing at it and pressing up, the screen darkens and
// Alucard looks out to sea through it; the view draws closer, a few fish
// leap, and it closes again. Once each time the room is entered.
//
// The weather: where the wall opens onto the sky, the sea shows and, by
// the weather picked as the stage was entered (castle flag no1_weather),
// rain falls, the night is clear or fog drifts by. Pictures only.
//
// Behaviour from the decomp: st/no1/e_mouse.c, st/no1/unk_381E8.c,
// st/no1/unk_3A290.c and st/no1/unk_36490.c.
// This is our own implementation of it.
#include <algorithm>
#include <utility>

#include "requiem/anim_pairs.h"
#include "requiem/bg_blocks.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/framebuffer.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

// The mouse's three animations, one after another in a table of 16-bit
// (duration, picture) pairs: sitting and looking about, running, and in
// the air; and its running speeds (right, left; 16.16).
const GameTable<uint16_t> kMouseAnims("no1.mouse_anims", 30);
const GameTable<int32_t> kMouseSpeeds("no1.mouse_speeds", 2);
enum MouseAnim { kMouseSits = 0, kMouseRuns = 18, kMouseHops = 26 };

// Where it lives in its room (room px): the stretch it runs along, the
// middle part where it may hop, and the floor under it.
constexpr int kRunLeft = 0x198, kRunRight = 0x208;
constexpr int kHopLeft = 0x1A0, kHopRight = 0x1E0;
constexpr int kMouseFloor = 0x8DD;
constexpr int kHops = 3;
constexpr fx kHopSpeed = -FX(2.75), kHopFall = FX(7.0 / 32.0);
// How long a run lasts: a 16-bit count started at 0x8000, which only comes
// round to 0 after 32768 frames (the original's own quirk), or a short run.
constexpr int kLongRun = 0x8000;

// The bird's animations, all in one table of 16-bit (duration, picture)
// pairs, and two lists of where its animations start (as addresses; the
// first animation's is the table's start). The nest's by visit (9; the
// ninth runs on into the next list, as in the original), then the nest's
// once the bird has gone (9); the bird landing by visit (8), then what it
// does there (8; 0: nothing).
const GameTable<uint16_t> kBirdAnims("no1.bird_anims", 468);
const GameTable<uint32_t> kNestAnims("no1.nest_anims", 17);
const GameTable<uint32_t> kPerchAnims("no1.perch_anims", 16);
// The bird's animations that aren't picked by visit (their places in the
// table): the chicks crying out, flying, alighting, taking off, and the
// grown birds sitting.
enum BirdAnim { kChicksCry = 32, kFlying = 82, kAlights = 96, kTakesOff = 180, kGrownSit = 454 };
constexpr int kVisits = 8;  // the grown birds' visit
constexpr fx kFlySpeed = -FX(1.375);
constexpr int kOffLeft = -0x28;    // gone, this far left of the screen
constexpr int kInFrom = 0x130;     // where it waits, on the original screen
constexpr int kBirdsWake = 0x48;   // the camera low enough to see the nest

int bird_anim_at(uint32_t address) {
  return address ? int((address - kNestAnims[0]) / 2) : -1;
}
int nest_anim(int visit) { return bird_anim_at(kNestAnims[size_t(std::clamp(visit, 0, 8))]); }
int nest_left_anim(int visit) { return bird_anim_at(kNestAnims[size_t(9 + std::clamp(visit, 0, 7))]); }
int perch_anim(int visit, bool after) { return bird_anim_at(kPerchAnims[size_t((after ? 8 : 0) + std::clamp(visit, 0, 7))]); }

void bird_anim(Mechanism& m, int which, int pose = 0) {
  m.count = which;
  m.pose = pose;
  m.pose_timer = 0;
}

// The fish leaping in the spyglass's view: where each may be on the
// original's screen and its size (x, y, scale; the eighth: out of sight),
// how long one waits before it leaps, and its leap (byte pairs).
const GameTable<int16_t> kFishPlaces("no1.spyglass_fish", 24);
const GameTable<int16_t> kFishDelays("no1.fish_delays", 8);
const GameTable<uint8_t> kFishLeaps("no1.fish_leaps", 22);
constexpr int kFish = 3;
constexpr int kSpyglassFrame = 0x3D;
constexpr int kSeaFar = 0xB80, kSeaNear = 0x380;
constexpr int kLookWait = 0x80;

// The open sky: for each object parameter, the stretch of the stage (x
// from, x to) where the wall opens onto it. The rain's slant by play time
// and its streaks' lengths.
const GameTable<int16_t> kSkySpans("no1.sky_spans", 12);
const GameTable<int16_t> kRainAngles("no1.rain_angles", 8);
const GameTable<int16_t> kRainLengths("no1.rain_lengths", 8);
// How the sky looks in each weather: 16 bytes a kind, the first the colour
// program's number, 12 to 14 the red, green and blue behind everything.
const GameTable<uint8_t> kSkyLooks("no1.sky_looks", 48);
constexpr int kRainStreaks = 128;
constexpr int kRainSpeed = 0x30;
enum Weathers { kRain = 0, kClear = 1, kFog = 2 };

// Alucard standing still on the ground (the original asks for its status
// to be exactly "on the ground, nothing else").
bool standing_still(const Player& p) {
  return (p.state == PlayerState::Stand && p.sub != sub::CHAIR_SIT) ||
         (p.state == PlayerState::Crouch && p.sub == sub::CROUCH_STAND_UP);
}

void mouse_anim(Mechanism& m, int which, int pose) {
  m.count = which;
  m.pose = pose;
  m.pose_timer = 0;
}

void mouse_runs(Mechanism& m) { m.vx = kMouseSpeeds[m.facing_left ? 1 : 0]; }

}  // namespace

// A row of the table is where the sky begins, on to the room's end, and where
// a strip of its own 32 px wide begins (0x7000: none). They are places in the
// room, so each shows wherever the picture stands and however wide it is; the
// original works out the piece on its own screen (st/no1/unk_36490.c). Once
// that screen holds some of both it draws what lies between them as well.
// Parameters 2 and 4 open further as the camera goes lower.
std::vector<Mechanisms::SkyStretch> Mechanisms::open_sky(int params, int sx, int sy) {
  constexpr int kStrip = 0x20;
  if (params < 0) return {};
  const size_t row = size_t(std::min(params, 5)) * 2;
  int from = kSkySpans[row], strip = kSkySpans[row + 1];
  if (params == 4) {
    if (sy < 0x260) from += 0x50;
    if (sy < 0x80) from += 0x10;
    if (sy > 0x190) strip = SKY_NO_END;
  }
  if (params == 2 && sy > 0x1B0) {
    from -= 0x210;
    strip = SKY_NO_END;
  }
  const int end = sx + ORIGINAL_SCREEN_W;
  if (strip >= SKY_NO_END) return {{from, SKY_NO_END}};
  if (from < end && strip < end && strip + kStrip > sx) return {{std::min(from, strip), SKY_NO_END}};
  return {{strip, strip + kStrip}, {from, SKY_NO_END}};
}

Mechanisms::SkyLook Mechanisms::sky_look(int no1_weather) {
  const uint8_t* row = kSkyLooks.data() + 16 * std::clamp(no1_weather & 0x7F, 0, 2);
  return {row[0], row[12], row[13], row[14]};
}

void Mechanisms::spawn_outer_wall_ambient(Mechanism& m, const CastleFlags& f) {
  const int visit = f.no1_birds;
  switch (m.kind) {
    case Kind::OwNest:
      m.z = kPlayerZ + 4;
      bird_anim(m, nest_anim(visit));
      break;
    case Kind::OwBird:
      if (visit == kVisits) {  // the grown birds' turn: no bird comes
        m.step = 0xFF;
        break;
      }
      m.home_x = fx_floor(m.x) + (visit >= 5 ? 9 : 0);
      m.vx = kFlySpeed;
      m.y -= FX(0x16);
      m.z = kPlayerZ;
      bird_anim(m, kFlying);
      break;
    case Kind::OwSky:
    case Kind::OwWeather:
      // One of each per room is enough (rooms place several, all alike).
      for (const Mechanism& o : list)
        if (o.kind == m.kind && !o.gone) m.gone = true;
      m.z = m.kind == Kind::OwSky ? 0x40 : 0x48;
      break;
    case Kind::OwSpyglass:
      m.frame = kSpyglassFrame;
      m.facing_left = true;
      m.hit_state = 1;
      m.half_w = m.half_h = 4;
      break;
    case Kind::OwFledgling:
      if (visit != kVisits) {
        m.step = 0xFF;
        break;
      }
      m.y -= FX(16);
      m.x += fx_from_int(m.params ? 6 : -6);
      m.z = kPlayerZ;
      bird_anim(m, kGrownSit, m.params ? 3 : 0);
      break;
    case Kind::OwMouse:
      m.z = std::max(0, kPlayerZ - 0x10);
      m.facing_left = true;
      mouse_anim(m, kMouseSits, 0);
      m.step = 1;
      break;
    default:
      break;
  }
}

void Mechanisms::update_outer_wall_ambient(Mechanism& m, bool touched, Player& p, int cam_y, CastleFlags& f,
                                           const std::function<int()>& random, std::vector<Mechanism>& made) {
  int& visit = f.no1_birds;
  auto nest = [&]() -> Mechanism* {
    for (Mechanism& n : list)
      if (n.kind == Kind::OwNest && !n.gone) return &n;
    return nullptr;
  };
  // The flaps while it rises: one every 16 frames for the first 48.
  auto flaps = [&]() {
    if (++m.timer < 49 && m.timer % 16 == 0) sounds.push_back(sfx::WING_FLAP_A);
  };
  auto takes_off = [&]() {
    m.vx = kFlySpeed;
    bird_anim(m, kFlying);
  };
  switch (m.kind) {
    case Kind::OwSpyglass:
      update_spyglass(m, touched, p, f, random, made);
      return;
    case Kind::OwSky:
      if (m.step == 1) {  // this stage visit's weather, chosen as it was entered
        weather.kind = std::clamp(f.no1_weather & 0x7F, 0, 2);
        f.no1_weather |= 0x80;
        ++m.step;
      }
      weather.sky = std::max(m.params, 0);
      ++weather.ticks;
      return;
    case Kind::OwWeather:
      update_weather(m);
      return;
    case Kind::OwFish:
      switch (m.step) {
        case 1:
          if (--m.timer == 0) ++m.step;
          return;
        case 2:
          if (play_pairs(m.pose, m.pose_timer, m.frame, kFishLeaps.data()) == 0) m.gone = true;
          return;
      }
      return;
    case Kind::OwNest:
      break;
    case Kind::OwBird:
      switch (m.step) {
        case 1:  // waiting off to the right until the camera comes down
          m.x = fx_from_int(cam_x + kInFrom);
          if (cam_y >= kBirdsWake) ++m.step;
          break;
        case 2: {  // flying in, slowing as it nears the nest
          m.x += m.vx;
          const int x = fx_floor(m.x), land = m.home_x + 0x20;
          if (x - land < 0x28) m.vx += 0x600;
          if (x <= land) {
            bird_anim(m, kAlights);
            m.sub = 0x90;
            if (visit == 7) {  // the chicks are nearly grown: they cry out
              if (Mechanism* n = nest()) bird_anim(*n, kChicksCry);
              m.sub = 0x100;
              sounds.push_back(sfx::NO1_BIRD_CYCLE);
            }
            ++m.step;
          }
          break;
        }
        case 3:
          if (--m.sub == 0) {
            m.vy = FX(0.15625);
            m.vx = -FX(0.5);
            ++m.step;
            if (visit == 7) {  // it doesn't land: straight off again
              takes_off();
              m.step = 8;
              m.z = kPlayerZ + 8;
              if (Mechanism* n = nest()) bird_anim(*n, nest_left_anim(visit));
            }
          }
          break;
        case 4:  // gliding down onto the nest
          m.x += m.vx;
          m.y += m.vy;
          if (fx_floor(m.x) <= m.home_x) {
            bird_anim(m, perch_anim(visit, false));
            if (Mechanism* n = nest()) m.y = fx_from_int(fx_floor(n->y)) | (m.y & 0xFFFF);
            if (visit >= 2 && visit <= 4) m.z = kPlayerZ + 8;
            if (visit >= 5) m.y -= FX(0x10);
            ++m.step;
          }
          break;
        case 5:  // perched; then whatever it does there
          if (m.pose_timer >= 0) break;
          ++m.step;
          if (const int then = perch_anim(visit, true); then >= 0) {
            bird_anim(m, then);
            if (visit) m.z = kPlayerZ + 8;
            break;
          }
          [[fallthrough]];
        case 6:
          if (m.pose_timer < 0) {
            sounds.push_back(sfx::WING_FLAP_A);
            m.timer = 0;
            ++m.step;
            bird_anim(m, kTakesOff);
            m.y -= fx_from_int(visit >= 5 ? 4 : 20);
            m.z = kPlayerZ + 8;
            if (Mechanism* n = nest()) bird_anim(*n, nest_left_anim(visit));
          }
          break;
        case 7:  // rising
          flaps();
          if (m.pose_timer < 0) {
            takes_off();
            ++m.step;
          }
          break;
        case 8:  // away to the left; the next visit's chicks are bigger
          flaps();
          m.x += m.vx;
          if (fx_floor(m.x) - cam_x < kOffLeft) {
            if (++visit > kVisits) visit = 0;
            ++m.step;
          }
          break;
        default:
          m.frame = 0;
          return;
      }
      break;
    case Kind::OwFledgling:
      switch (m.step) {
        case 1:
          if (cam_y >= kBirdsWake) {
            m.sub = m.params ? 0x300 : 0x200;
            ++m.step;
          }
          break;
        case 2:
          if (--m.sub == 0) {
            bird_anim(m, kTakesOff);
            m.y -= FX(4);
            sounds.push_back(sfx::WING_FLAP_A);
            ++m.step;
          }
          break;
        case 3:
          if (m.pose_timer < 0) {
            takes_off();
            ++m.step;
          }
          break;
        case 4:
          m.x += m.vx;
          if (fx_floor(m.x) - cam_x < kOffLeft) {
            if (m.params) visit = 0;  // the last one gone: the cycle begins again
            ++m.step;
          }
          break;
        default:
          m.frame = 0;
          return;
      }
      break;
    case Kind::OwMouse: {
      const int x = fx_floor(m.x);
      switch (m.step) {
        case 1:  // sitting: off it runs once the animation is over
          if (m.pose_timer < 0) {
            mouse_anim(m, kMouseRuns, 0);
            mouse_runs(m);
            m.timer = kLongRun;
            m.step = 2;
          }
          break;
        case 2:
          m.timer = (m.timer - 1) & 0xFFFF;
          if (m.timer == 0) {
            if (!m.facing_left && x > kHopLeft && x < kHopRight) {
              mouse_anim(m, kMouseHops, 0);
              m.sub = kHops;
              m.vy = kHopSpeed;
              m.step = 3;
            } else {
              mouse_anim(m, kMouseSits, 3);
              m.step = 1;
            }
            break;
          }
          m.x += m.vx;
          if ((!m.facing_left && x < kRunLeft) || (m.facing_left && x > kRunRight)) {
            m.facing_left = !m.facing_left;
            mouse_runs(m);
            m.timer = (random() & 3) == 0 ? (random() & 0xF) + 0x18 : kLongRun;
          }
          break;
        case 3:  // hopping
          m.vy += kHopFall;
          m.y += m.vy;
          if (m.vy > 0 && fx_floor(m.y) >= kMouseFloor) {
            m.y = fx_from_int(kMouseFloor);
            if (--m.sub > 0) {
              m.vy = kHopSpeed;
              m.pose = m.pose_timer = 0;
            } else {
              mouse_anim(m, kMouseSits, 3);
              m.step = 1;
            }
          }
          break;
      }
      play_frames16(m.pose, m.pose_timer, m.frame, kMouseAnims.data() + m.count);
      return;
    }
    default:
      return;
  }
  if (m.count >= 0 && size_t(m.count) < kBirdAnims.size())
    play_frames16(m.pose, m.pose_timer, m.frame, kBirdAnims.data() + m.count);
}

void Mechanisms::update_weather(Mechanism& m) {
  Weather& w = weather;
  if (w.kind < 0 || w.kind == kClear) return;
  m.z = w.kind == kFog ? 0xE0 : 0x48;
  ++w.tick;
  if (w.kind == kFog) {
    if (m.step == 1) {  // five drifting phases, a fifth of a turn apart
      constexpr int kFifths[5] = {0x1000, 0xCCC, 0x999, 0x666, 0x333};
      for (int k = 0; k < 5; ++k) {
        w.fog_x[k] = kFifths[k];
        w.fog_y[k] = kFifths[(k + 2) % 5];
      }
      ++m.step;
    }
    for (int k = 0; k < 5; ++k) {
      w.fog_x[k] += 16;
      w.fog_y[k] += 16;
    }
    return;
  }
  // The rain's slant swings slowly with the play time's minutes.
  const int minutes = int(play_frames / 3600 % 60);
  const int t = std::clamp((isin(minutes * 0x42) >> 10) + 4, 0, 7);
  const int angle = kRainAngles[size_t(t)], length = kRainLengths[size_t(t)];
  const int dx = ((icos(angle) >> 8) * length) >> 4, dy = (-(isin(angle) >> 8) * length) >> 4;
  const fx vx = icos(angle) * 16 * kRainSpeed, vy = -isin(angle) * 16 * kRainSpeed;
  auto restart = [&](Weather::Streak& s) {
    s.x = fx_from_int((w.next() & 0xFF) + (w.next() & 0x3F) + 0x10) | (s.x & 0xFFFF);
    s.dx = dx;
    s.dy = dy;
    s.vx = vx;
    s.vy = vy;
  };
  if (m.step == 1) {
    w.rain.assign(kRainStreaks, Weather::Streak{});
    for (Weather::Streak& s : w.rain) {
      restart(s);
      s.y = fx_from_int(w.next() & 0xFF);
    }
    ++m.step;
  }
  // A quarter of the streaks move (and show) each frame, in turn.
  for (size_t i = size_t(w.tick & 3); i < w.rain.size(); i += 4) {
    Weather::Streak& s = w.rain[i];
    s.x += s.vx;
    s.y += s.vy;
    if (fx_floor(s.y) > 0x100) {
      restart(s);
      s.y -= fx_from_int(0x120);
    }
  }
}

void Mechanisms::update_spyglass(Mechanism& m, bool touched, const Player& p, const CastleFlags& f,
                                 const std::function<int()>& random, std::vector<Mechanism>& made) {
  SpyglassView& v = spyglass;
  auto hold = [&]() {
    pad = 0;
    pad_active = true;
  };
  if (m.step > 1 && m.step < 7) hold();
  v.clear = (f.no1_weather & 1) != 0;
  switch (m.step) {
    case 1:  // waiting for him to stand at it and press up
      if (touched && pressed == BTN_UP && standing_still(p)) {
        hold();
        no_pause = true;
        sounds.push_back(sfx::TINK_JINGLE);
        ++m.step;
      }
      break;
    case 2:
      ++m.step;
      break;
    case 3:
      v = SpyglassView{};
      v.phase = 1;
      v.clear = (f.no1_weather & 1) != 0;
      v.ship = (random() & 3) != 0;
      v.distance = kSeaFar;
      ++m.step;
      break;
    case 4:  // the screen darkens; once it is black the view is up
      v.dark += 4;
      if (v.dark > 0xF0) {
        v.phase = 2;
        hide_player = true;
        m.frame = 0;
        m.sub = 0;
        ++m.step;
      }
      break;
    case 5:  // the eyepiece brightens, the sea draws near, the fish leap
      ++v.ticks;
      switch (m.sub) {
        case 0:
          ++m.sub;
          break;
        case 1:
          if (++v.rim == 0x30) {
            sounds.push_back(sfx::TELESCOPE_SHUTTER_CLICK);
            m.sub = 2;
          }
          break;
        case 2:
          if (++v.lens == 0x20) m.sub = 3;
          break;
        case 3:
          v.distance -= 8;
          if (v.distance < kSeaNear) {
            m.timer = kLookWait;
            ++m.sub;
            for (int k = 0; k < kFish; ++k) {
              int row = random() & 7;
              if ((random() & 1) == 0) row = 7;
              Mechanism fish;
              fish.kind = Kind::OwFish;
              fish.step = 1;
              fish.x = fx_from_int(kFishPlaces[size_t(row * 3)]);
              fish.y = fx_from_int(kFishPlaces[size_t(row * 3 + 1)]);
              fish.scale = kFishPlaces[size_t(row * 3 + 2)];
              fish.z = fish.scale < 0x100 ? 0x45 : 0x49;
              fish.timer = kFishDelays[size_t(random() & 7)];
              made.push_back(fish);
            }
          }
          break;
        case 4:
          v.drift = (kLookWait - m.timer + 1) / 16;
          if (--m.timer == 0) {
            sounds.push_back(sfx::TELESCOPE_SHUTTER_CLICK);
            m.sub = 0;
            ++m.step;
          }
          break;
      }
      break;
    case 6:  // it closes, then the black parts top and bottom
      switch (m.sub) {
        case 0:
          v.phase = 3;
          if (v.shut < 0x40) v.shut += 2;
          else m.sub = 1;
          break;
        case 1:
          v.phase = 4;
          v.part = 0;
          hide_player = false;
          m.frame = kSpyglassFrame;
          ++m.sub;
          break;
        case 2:
          v.part += 8;
          if (0x80 + v.part > 0x100) m.sub = 3;
          break;
        case 3:
          v.phase = 0;
          m.hit_state = 0;
          no_pause = false;
          ++m.step;
          break;
      }
      break;
    default:
      break;
  }
}

}  // namespace rq
