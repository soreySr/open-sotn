// The save rooms' coffin; see save_coffin.h.
#include "requiem/save_coffin.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace {

template <size_t N>
bool read_groups(std::istringstream& in, std::vector<std::array<int, N>>& out) {
  int v;
  std::array<int, N> g{};
  size_t k = 0;
  while (in >> v) {
    g[k++] = v;
    if (k == N) { out.push_back(g); k = 0; }
  }
  return k == 0;
}

// The default texture coordinates (the ornament) and the faces seen from
// behind, as the original's.
constexpr int kFrontUV[6] = {0xDB, 0xA8, 0xBC, 0xDE, 0xFA, 0xDE};
constexpr int kBackUV[6] = {0xD1, 0xF1, 0xDE, 0xFE, 0xD1, 0xFE};

}  // namespace

bool load_save_coffin(const std::string& path, SaveCoffinData& out, std::string& error) {
  std::ifstream f(path);
  if (!f) { error = "cannot open " + path; return false; }
  SaveCoffinData d;
  std::string line;
  int texture_rows = -1;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (texture_rows >= 0) {
      if (int(line.size()) < d.tex_w) { error = path + ": short texture row"; return false; }
      for (int x = 0; x < d.tex_w; ++x) {
        const char c = line[size_t(x)];
        d.texture.push_back(uint8_t(c <= '9' ? c - '0' : c - 'a' + 10));
      }
      if (--texture_rows == 0) texture_rows = -1;
      continue;
    }
    std::istringstream in(line);
    std::string key;
    in >> key;
    bool ok = true;
    if (key == "gem") ok = read_groups(in, d.gem);
    else if (key == "coffin") ok = read_groups(in, d.coffin);
    else if (key == "gem_tris") ok = read_groups(in, d.gem_tris);
    else if (key == "coffin_tris") ok = read_groups(in, d.coffin_tris);
    else if (key == "edges") ok = read_groups(in, d.edges);
    else if (key == "uv") ok = read_groups(in, d.uv);
    else if (key == "morph_from" || key == "morph_to") {
      std::vector<int>& v = key == "morph_from" ? d.morph_from : d.morph_to;
      int i;
      while (in >> i) v.push_back(i);
    } else if (key == "palette") {
      for (auto& c : d.palette) {
        unsigned v = 0;
        in >> std::hex >> v;
        c = uint16_t(v);
      }
    } else if (key == "texture") {
      ok = bool(in >> d.tex_w >> d.tex_h) && d.tex_w > 0 && d.tex_h > 0;
      texture_rows = d.tex_h;
    }
    if (!ok) { error = path + ": bad '" + key + "'"; return false; }
  }
  // Every index must name a corner.
  auto check = [&](const std::vector<std::array<int, 3>>& tris, size_t n) {
    for (const auto& t : tris)
      for (int i : t)
        if (i < 0 || size_t(i) >= n) return false;
    return true;
  };
  if (!d.loaded() || !check(d.gem_tris, d.gem.size()) || !check(d.coffin_tris, d.coffin.size()) ||
      !check(d.edges, d.coffin.size()) || d.morph_from.size() != d.coffin.size() ||
      d.morph_to.size() != d.coffin.size() || d.texture.size() != size_t(d.tex_w) * size_t(d.tex_h)) {
    error = path + ": incomplete save coffin";
    return false;
  }
  for (int i : d.morph_from)
    if (i < 0 || size_t(i) >= d.gem.size()) { error = path + ": bad morph"; return false; }
  out = std::move(d);
  return true;
}

SaveCoffinData builtin_save_coffin() {
  SaveCoffinData d;
  d.gem = {{0, -40, 0}, {30, 0, 0}, {0, 0, 30}, {-30, 0, 0}, {0, 0, -30}, {0, 40, 0}};
  d.gem_tris = {{0, 1, 2}, {0, 2, 3}, {0, 3, 4}, {0, 4, 1}, {5, 2, 1}, {5, 3, 2}, {5, 4, 3}, {5, 1, 4}};
  d.coffin = {{-15, -46, 10}, {15, -46, 10}, {15, 50, 10}, {-15, 50, 10},
              {-15, -46, -10}, {15, -46, -10}, {15, 50, -10}, {-15, 50, -10}};
  d.coffin_tris = {{0, 1, 2}, {0, 2, 3}, {5, 4, 7}, {5, 7, 6}, {1, 5, 6}, {1, 6, 2},
                   {4, 0, 3}, {4, 3, 7}, {4, 5, 1}, {4, 1, 0}, {3, 2, 6}, {3, 6, 7}};
  d.edges = {{0, 1, 2}, {1, 2, 0}, {2, 3, 0}, {3, 0, 1}, {4, 5, 6}, {5, 6, 4}, {6, 7, 4}, {7, 4, 5}};
  d.morph_from = {0, 1, 5, 5, 0, 4, 5, 3};
  d.morph_to = {0, 1, 2, 3, 4, 5, 6, 7};
  return d;
}

void SaveCoffin::start_loaded() {
  reset();
  step_ = Open;
  result_ = 6;
  size_ = 0x100;
  light_ = 0x100;
  speed_ = 0x10;
  mode_ = 1;
}

void SaveCoffin::start_nightmare() {
  reset();
  nightmare_ = true;
}

SaveCoffin::Frame SaveCoffin::update(const Player& p, uint16_t pressed, uint32_t timer, std::vector<int>& sounds) {
  Frame f;
  const int yaw_before = yaw_;
  const int px = fx_floor(p.x);
  switch (step_) {
    case Idle: {
      yaw_ += 6;
      // Swells for a moment, once every 64 frames.
      const int t = int(timer & 63), ping = t < 32 ? t : 63 - t;
      size_ = 0xA0 + std::min(ping, 8) * 4;
      mode_ = 0; counter_ = 0; light_ = 0; panels_ = true;
      if ((timer & 127) == 0) sounds.push_back(sfx::SAVE_HEARTBEAT);
      // Standing in the middle and pressing up (the original's
      // func_8010E334(0x60, 0xA0): the standing step's "pressing up").
      if (p.state == PlayerState::Stand && p.sub == sub::STAND_PRESS_UP && px >= 0x60 && px <= 0xA0) {
        f.fill = true;
        step_ = WalkIn;
        speed_ = 8;
      }
      break;
    }
    case WalkIn:
      yaw_ += 7;
      size_ = std::min(0xC0, size_ + 4);
      f.hold_pad = true;
      if (px < 0x7F) f.pad = BTN_RIGHT;
      else if (px > 0x80) f.pad = BTN_LEFT;
      else { f.pad = BTN_UP; step_ = Rise; }
      break;
    case Rise:
      f.hold_pad = true; f.pad = BTN_UP;
      yaw_ += speed_;
      speed_ = std::min(0x80, speed_ + 1);
      size_ = std::min(0x100, size_ + 4);
      if (size_ == 0x100) step_ = Spin;
      break;
    case Spin:
      f.hold_pad = true; f.pad = BTN_UP;
      speed_ = std::min(0x80, speed_ + 1);
      yaw_ += speed_;
      if (speed_ == 0x80) { step_ = Burst; counter_ = 0; f.save = !nightmare_; }
      break;
    case Burst:  // the gem bursts and fades; the coffin's lines grow round him
      f.hold_pad = true; f.pad = BTN_UP;
      yaw_ += 0x80;
      counter_ = std::min(0x7F, counter_ + 2);
      light_ = counter_ >= 0x10 ? std::min(0x100, (counter_ - 0x10) * 0x10) : 0;
      light_grey_ = 0;
      if (counter_ == 0x7F && (result_ != 0 || nightmare_) && (yaw_ & 0xFFF) >= 0x100 && (yaw_ & 0xFFF) < 0x180) {
        step_ = Settle;
        mode_ = 1;
        size_ = 0x100;
        slowing_ = true;
      }
      break;
    case Settle: {  // the coffin's panels close in and it slows to a stop facing us
      f.hold_pad = true; f.pad = BTN_UP;
      if (slowing_) {
        speed_ = std::max(0x40, speed_ - 1);
        if (speed_ == 0x40) slowing_ = false;
      } else {
        speed_ = std::max(0x10, ((0x1000 - (yaw_ & 0xFFF)) & 0xFFF) / 16);
      }
      yaw_ += speed_;
      counter_ = std::max(0, counter_ - 2);
      light_ = counter_ ? 0x100 : 0;
      if (!slowing_ && speed_ == 0x10 && (yaw_ & 0x7FF) >= 0x7F0) {
        yaw_ = 0;
        if (nightmare_) {
          step_ = Darken;
          f.palette_fx = kSettledColours;
          break;
        }
        step_ = Result;
        box_open_ = 0;
        box_timer_ = 0;
        sounds.push_back(result_ == 6 ? sfx::START_SLAM_B : sfx::UI_ALERT_TINK);
        f.palette_fx = kSettledColours;
      }
      break;
    }
    case Result:  // "data saved." (or the failure), then on
      f.hold_pad = true; f.pad = BTN_UP;
      box_open_ = std::min(16, box_open_ + 1);
      box_timer_ += 2;
      if ((result_ == 6 && box_timer_ >= 224) || (pressed & BTN_JUMP)) {
        box_open_ = 0;
        if (result_ == 6) { step_ = Open; }
        else { step_ = Cancel; counter_ = 0x60; mode_ = 3; }
      }
      break;
    case Open:
      f.hold_pad = true; f.pad = BTN_UP;
      light_ = 0x100;
      size_ = 0x100;
      mode_ = 1;
      speed_ = 0x10;
      step_ = SpinUp;
      break;
    case SpinUp:
      f.hold_pad = true; f.pad = BTN_UP;
      speed_ = std::min(0x40, speed_ + 2);
      yaw_ += speed_;
      if (speed_ == 0x40) { step_ = Launch; counter_ = 0; mode_ = 2; }
      break;
    case Launch:  // the panels fly outward and down; control comes back halfway
      yaw_ += 0x40;
      counter_ = std::min(0x7F, counter_ + 1);
      light_grey_ = counter_ >= 0x40 ? 0 : counter_ * 2 + 0x80;
      if (counter_ < 0x40) { f.hold_pad = true; f.pad = BTN_UP; }
      if (counter_ == 0x7F) { step_ = Fade; counter_ = 0; panels_ = false; }
      break;
    case Fade:  // the lines fade out, one end then the other
      yaw_ += 0x40;
      counter_ = std::min(0x22, counter_ + 1);
      light_grey_ = counter_;
      if (counter_ == 0x22) { step_ = Spent; light_ = 0; }
      break;
    case Darken:  // the nightmare: the picture sinks into black
      f.hold_pad = true; f.pad = BTN_UP;
      dark_ = std::min(255, dark_ + 2);
      if (dark_ == 255) { step_ = Dreaming; f.dream = true; }
      break;
    case Dreaming:
      f.hold_pad = true; f.pad = BTN_UP;
      break;
    case Cancel:  // the save failed: the coffin turns back into the gem
      yaw_ += 6;
      counter_ = std::max(0, counter_ - 2);
      size_ = std::max(0xC0, size_ - 2);
      light_ = 0;
      if (counter_ == 0) { step_ = Idle; mode_ = 0; result_ = 0; }
      break;
    default:
      break;
  }
  // The coffin's swish each half turn while it spins.
  if (step_ >= Spin && step_ <= Launch && (yaw_ & ~0x7FF) != (yaw_before & ~0x7FF))
    sounds.push_back(sfx::SAVE_COFFIN_SWISH);
  f.pause_locked = step_ != Idle && step_ != Spent && !(step_ == Launch && counter_ >= 0x40) && step_ != Fade;
  return f;
}

// Corners turned about the vertical axis by the yaw, 256 in front of the
// viewer, projected at a screen distance of 256 around (0x80, 0x88), as the
// original's geometry settings.
void SaveCoffin::project(const SaveCoffinData& d, int mode, int size, int counter, std::vector<CoffinTri>& out) const {
  const auto& corners = (mode == 0) ? d.gem : d.coffin;
  const auto& tris = (mode == 0) ? d.gem_tris : d.coffin_tris;
  const size_t count = mode == 0 ? std::min<size_t>(20, tris.size()) : tris.size();
  const float a = float(yaw_ & 0xFFF) * 6.2831853f / 4096.f, c = std::cos(a), s = std::sin(a);
  const bool lid = (result_ == 6 || nightmare_) && (mode == 1 || mode == 2 || (mode == 3 && counter >= 0x40));
  for (size_t t = 0; t < count; ++t) {
    // The corners, scaled, then the whole panel moved along its own
    // direction from the middle (bursting apart, closing in, flying off).
    float pts[3][3];
    float nx = 0, ny = 0, nz = 0;
    for (int k = 0; k < 3; ++k) {
      std::array<float, 3> v;
      if (mode == 3) {
        const auto& from = d.gem[size_t(d.morph_from[size_t(tris[t][size_t(k)])])];
        const auto& to = d.coffin[size_t(d.morph_to[size_t(tris[t][size_t(k)])])];
        for (int i = 0; i < 3; ++i) v[size_t(i)] = float(from[size_t(i)] + (to[size_t(i)] - from[size_t(i)]) * counter / 96);
      } else {
        const auto& p = corners[size_t(tris[t][size_t(k)])];
        for (int i = 0; i < 3; ++i) v[size_t(i)] = float(p[size_t(i)]);
      }
      nx += v[0]; ny += v[1]; nz += v[2];
      for (int i = 0; i < 3; ++i) pts[k][i] = v[size_t(i)] * float(size) / 256.f;
    }
    const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (len > 0) { nx /= len; ny /= len; nz /= len; }
    float ox = 0, oy = 0, oz = 0;
    if (mode == 0 || mode == 1) {
      ox = nx * float(counter); oy = ny * float(counter); oz = nz * float(counter);
    } else if (mode == 2) {
      // Flying off: each panel a little after the one before, outward and
      // four times as fast downward. TODO(verify): the original's spread.
      const int amount = std::clamp(counter * 2 - int(t) * 3, 0, 0x7F);
      ox = nx * float(amount); oz = nz * float(amount); oy = float(amount * 4);
    }
    CoffinTri tri;
    float zsum = 0;
    for (int k = 0; k < 3; ++k) {
      const float x = pts[k][0] + ox, y = pts[k][1] + oy, z = pts[k][2] + oz;
      const float rx = x * c + z * s, rz = -x * s + z * c + 256.f;
      const float zz = std::max(16.f, rz);
      tri.x[k] = float(kCentreX) + rx * 256.f / zz;
      tri.y[k] = float(kCentreY) + y * 256.f / zz;
      zsum += rz;
    }
    tri.depth = zsum / 3.f;
    if (tri.depth / 4.f >= 0xF0) continue;
    const float area = (tri.x[1] - tri.x[0]) * (tri.y[2] - tri.y[0]) - (tri.x[2] - tri.x[0]) * (tri.y[1] - tri.y[0]);
    tri.back = area < 0;
    const int* uv = tri.back ? kBackUV : (lid && t < d.uv.size()) ? d.uv[t].data() : kFrontUV;
    for (int k = 0; k < 3; ++k) { tri.u[k] = uv[k * 2]; tri.v[k] = uv[k * 2 + 1]; }
    // The open coffin's panels use the palette the room's effects fill
    // (0x1F0); the gem and the closed coffin's ornament 0x1F1.
    // The nightmare's have 0x1F2 for both.
    tri.palette = nightmare_ ? 0x1F2 : lid ? 0x1F0 : 0x1F1;
    if (tri.back) {  // drawn the other way round, as the original swaps the last two
      std::swap(tri.x[1], tri.x[2]);
      std::swap(tri.y[1], tri.y[2]);
    }
    out.push_back(tri);
  }
}

void SaveCoffin::project_lines(const SaveCoffinData& d, int size, std::vector<CoffinTri>& out) const {
  const float a = float(yaw_ & 0xFFF) * 6.2831853f / 4096.f, c = std::cos(a), s = std::sin(a);
  for (const auto& e : d.edges) {
    CoffinTri l;
    float zsum = 0;
    for (int k = 0; k < 3; ++k) {
      const auto& p = d.coffin[size_t(e[size_t(k)])];
      const float x = float(p[0]) * float(size) / 256.f, y = float(p[1]) * float(size) / 256.f,
                  z = float(p[2]) * float(size) / 256.f;
      const float rx = x * c + z * s, rz = -x * s + z * c + 256.f;
      l.x[k] = float(kCentreX) + rx * 256.f / std::max(16.f, rz);
      l.y[k] = float(kCentreY) + y * 256.f / std::max(16.f, rz);
      zsum += rz;
    }
    l.depth = zsum / 3.f;
    const float area = (l.x[1] - l.x[0]) * (l.y[2] - l.y[0]) - (l.x[2] - l.x[0]) * (l.y[1] - l.y[0]);
    l.back = area < 0;
    out.push_back(l);
  }
}

void SaveCoffin::picture(const SaveCoffinData& d, Picture& out) const {
  out = Picture{};
  if (step_ == Spent) return;
  out.behind = mode_ == 0;  // Alucard walks in front of the gem
  if (panels_ && step_ != Fade) {
    const int counter = mode_ == 0 && step_ != Burst ? 0 : counter_;
    project(d, mode_, size_, counter, out.tris);
    // Bursting or settling with the panels far apart, the gem and coffin
    // fade (added in, dimmed by (0x7F - counter) / 64).
    if ((mode_ == 0 || mode_ == 1) && counter >= 0x40) {
      out.tris_add = true;
      out.tri_shade = 176 * (0x7F - counter) / 64;
    }
  }
  if (light_ > 0) {
    // The lines' brightness argument, as the original's: 0 as they are
    // (white), bit 0x80 both ends at that grey, 1-0x10 the first end fading,
    // 0x11-0x20 the second, beyond that gone.
    const int g = light_grey_;
    if (g == 0) { out.line_grey[0] = out.line_grey[1] = 255; }
    else if (g & 0x80) { out.line_grey[0] = out.line_grey[1] = (g & 0x7F) * 2; }
    else if (g <= 0x10) { out.line_grey[0] = (0x10 - g) * 8 * 2; out.line_grey[1] = 255; }
    else if (g <= 0x20) { out.line_grey[0] = 0; out.line_grey[1] = (0x20 - g) * 8 * 2; }
    else return;
    project_lines(d, light_, out.lines);
  }
}

}  // namespace rq
