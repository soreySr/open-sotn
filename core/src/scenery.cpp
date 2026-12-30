#include <algorithm>
#include "requiem/scenery.h"

#include "requiem/collision.h"
#include "requiem/room.h"

namespace rq {

namespace {
// The candle's flicker: (frames, picture) pairs, then back to the start.
constexpr struct { int frames, picture; } kCandleFlicker[] = {{4, 1}, {4, 2}};
constexpr int kCandleSteps = 2;
}  // namespace

// Steps a looping list of [frames, picture]; a length of 0xFF holds the
// picture before it for good.
static void loop_pairs(const std::vector<std::array<int, 2>>& pairs, int& at, int& timer, int& picture) {
  if (pairs.empty()) return;
  if (timer == 0) {
    at %= int(pairs.size());
    if (pairs[size_t(at)][0] == 0xFF) return;
    picture = pairs[size_t(at)][1];
    timer = std::max(1, pairs[size_t(at)][0]);
    at = (at + 1) % int(pairs.size());
  }
  --timer;
}

void Prop::update() {
  if (kind == Kind::ShuttingWindow) {
    switch (step) {
      case 0:  // swinging open
        angle += 8;
        if (angle > 0x300) { angle = 0x300; speed = 0; step = 1; }
        break;
      case 1:  // slamming shut
        angle += speed;
        speed -= 4;
        if (angle < 0) { angle = 0; timer = 32; step = 2; ++slams; }
        break;
      default:  // resting shut
        if (--timer == 0) step = 0;
        break;
    }
    return;
  }
  if (broken) {
    if (puff > 0) --puff;
    if (kind == Kind::Breakable && lamp_remains >= 0) lamp_frame = lamp_remains;
    if (kind == Kind::Breakable && lamp_remains < 0) loop_pairs(lamp_anim, lamp_step, lamp_timer, lamp_frame);
    return;
  }
  if (kind == Kind::Breakable) {  // the table's animations, looping
    ++ticks;
    loop_pairs(anim, step, timer, frame);
    loop_pairs(lamp_anim, lamp_step, lamp_timer, lamp_frame);
    return;
  }
  if (timer == 0) {
    frame = kCandleFlicker[step].picture;
    timer = kCandleFlicker[step].frames;
  }
  if (--timer == 0) step = (step + 1) % kCandleSteps;
}

bool parse_stage_sprite_name(const std::string& name, const std::string& prefix, int& palette, int& shift) {
  const std::string ext = ".sprites";
  if (name.size() < prefix.size() + ext.size() || name.compare(0, prefix.size(), prefix) != 0 ||
      name.compare(name.size() - ext.size(), ext.size(), ext) != 0)
    return false;
  std::string rest = name.substr(prefix.size(), name.size() - prefix.size() - ext.size());
  palette = 0;
  shift = 0;
  auto number = [&](char tag, int base, int& out) {
    if (rest.size() < 3 || rest[0] != '_' || rest[1] != tag) return true;
    size_t i = 2;
    int v = 0;
    for (; i < rest.size() && rest[i] != '_'; ++i) {
      const char c = rest[i];
      const int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                  : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 99;
      if (d >= base) return false;
      v = v * base + d;
    }
    out = v;
    rest = rest.substr(i);
    return true;
  };
  if (!number('p', 16, palette) || !number('t', 10, shift)) return false;
  return rest.empty();
}

int standing_reach(const Room& room, const Prop& p, const std::string& what) {
  // Each to its own top: the golden jug is 48 px tall, the bust 46. The red
  // urn is only 32, and a blade held level passes 34 or 35 px over the floor,
  // so it is struck a little over its rim too.
  constexpr int JUG = 48, BUST = 46, URN = 40;
  const int tall = what == "jug" ? JUG : what == "urn" ? URN : what == "bust" && room.stage == "lib" ? BUST : 0;
  if (!tall) return 0;
  // From the floor it stands on. On a table it is high enough as it is.
  for (int down = 0; down < tall; ++down)
    if (classify(room, p.x, p.y + down).effects & fx_bits::SOLID)
      return std::max(0, p.hitbox_dy - p.hitbox_h - (down - tall));
  return 0;
}

bool make_prop(const Room& room, int object, Prop& out) {
  const Room::Object& o = room.objects[size_t(object)];
  // Breakable type 0 (the upper four bits of its parameters) is a candle.
  if (o.name == "breakable" && (o.params >> 12) == 0) {
    out = Prop{};
    out.kind = Prop::Kind::Candle;
    out.object = object;
    out.x = o.x;
    out.y = o.y;
    return true;
  }
  if (o.name == "shutting_window") {
    out = Prop{};
    out.kind = Prop::Kind::ShuttingWindow;
    out.object = object;
    out.x = o.x;
    out.y = o.y;
    return true;
  }
  return false;
}

}  // namespace rq

namespace rq {

bool make_room_foreground(int object, int x, int y, int params, RoomForeground& out) {
  // eRoomForegroundInit (US): animation set, priority, the frame its
  // animation holds ({64, frame, -1, 0}).
  static constexpr int kKinds[6][3] = {{6, 0x1EC, 1},  {12, 0x1EC, 2}, {12, 0x80, 1},
                                       {6, 0x1EC, 2},  {12, 0x1EC, 3}, {12, 0x80, 1}};
  if (params < 0 || params >= 6) return false;
  out = RoomForeground{};
  out.object = object;
  out.x = x;
  out.y = y;
  out.set = kKinds[params][0];
  out.z = kKinds[params][1];
  out.frame = kKinds[params][2];
  out.turned = params > 4;
  return true;
}

bool StageNameBanner::update(const std::function<int()>& random) {
  auto drift = [](Strip& k) {
    switch (k.state) {
      case 0:
        if (k.count < 128) { if (--k.count == 0) k.state = 1; }
        else if (++k.count == 0) k.state = 2;
        if (k.state) { k.bright = 80; k.speed = 0; }
        break;
      default:
        if (k.speed < 20) ++k.speed;
        k.dx += (k.state == 1 ? 1 : -1) * (k.speed / 5);
        k.bright = std::max(0, k.bright - 4);
        break;
    }
  };
  switch (step) {
    case Off:
      break;
    case Wait:
      if (timer > 0) { --timer; break; }
      x0 = x1 = kMiddle;
      y0 = y1 = 177;
      step = Expand;
      break;
    case Expand: {
      bool more = false;
      if (y0 > kTop) { y0 -= 4; y1 += 4; more = true; }
      if (x0 > kLeft) { x0 -= 8; x1 += 8; more = true; }
      if (!more) { outline = fill = fill2 = 0; step = Outline; }
      break;
    }
    case Outline:
      outline += 3;
      if (outline >= 128) step = Fill;
      break;
    case Fill:
      outline = std::max(0, outline - 2);
      fill = outline ? 128 - outline : fill + 4;
      fill2 = fill;
      if (fill >= 128) {
        fill = fill2 = 128;
        outline = 0;
        timer = 64;
        step = Hold;
        return true;
      }
      break;
    case Hold:
      if (--timer == 0) step = FadeOut;
      break;
    case FadeOut:
      fill2 -= 4;
      if (fill2 < 0) {
        fill2 = 0;
        fill = 0;
        // Each half's upper 20 rows wait 4 frames more each, top first, and
        // drift right; the lower 20 wait 4 frames less each and drift left.
        for (int side = 0; side < 2; ++side)
          for (int i = 0; i < 20; ++i) {
            Strip& up = strips[size_t(side * 40 + i)];
            Strip& low = strips[size_t(side * 40 + 20 + i)];
            up = Strip{};
            low = Strip{};
            up.count = uint8_t(i * 4);
            low.count = uint8_t(-((20 - i) * 4));
            up.speed = uint8_t(random() & 3);
            low.speed = uint8_t(random() & 3);
          }
        timer = 112;
        step = Dissolve;
      }
      break;
    case Dissolve:
      for (Strip& k : strips) drift(k);
      if (--timer == 0) step = Shrink;
      break;
    case Shrink:
      for (Strip& k : strips) drift(k);
      y0 += 2;
      y1 -= 2;
      x0 -= 2;
      x1 += 2;
      if (y1 < y0) step = Off;
      break;
  }
  return false;
}

}  // namespace rq
