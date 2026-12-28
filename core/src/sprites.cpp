#include "requiem/sprites.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "requiem/trig.h"

namespace rq {

bool load_palette_table(const std::string& path, PaletteTable& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  char magic[4] = {};
  uint32_t count = 0;
  if (!f.read(magic, 4) || std::string(magic, 4) != "RQPL" || !f.read(reinterpret_cast<char*>(&count), 4) ||
      count > 0x1000) {
    error = path + ": not a palette file";
    return false;
  }
  for (uint32_t i = 0; i < count; ++i) {
    uint16_t n = 0;
    std::array<uint16_t, 16> p{};
    if (!f.read(reinterpret_cast<char*>(&n), 2) || !f.read(reinterpret_cast<char*>(p.data()), 32)) {
      error = path + ": truncated";
      return false;
    }
    out.palettes[n] = p;
  }
  return true;
}

uint32_t SpriteSet::next_id() {
  static uint32_t n = 0;
  return ++n;
}

bool load_sprite_set(const std::string& path, SpriteSet& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  char magic[4] = {};
  uint32_t count = 0;
  if (!f.read(magic, 4) || std::string(magic, 4) != "RQIX" || !f.read(reinterpret_cast<char*>(&count), 4) ||
      count > 1024) {
    error = path + ": not an indexed sprite file";
    return false;
  }
  SpriteSet s;
  s.frames.resize(count);
  for (auto& frame : s.frames) {
    uint16_t parts = 0;
    if (!f.read(reinterpret_cast<char*>(&parts), 2) || parts > 64) { error = path + ": truncated"; return false; }
    frame.resize(parts);
    for (auto& part : frame) {
      int16_t xy[2];
      uint16_t whp[3];
      if (!f.read(reinterpret_cast<char*>(xy), 4) || !f.read(reinterpret_cast<char*>(whp), 6) || whp[0] > 256 ||
          whp[1] > 256) {
        error = path + ": truncated";
        return false;
      }
      part.x = xy[0]; part.y = xy[1]; part.w = whp[0]; part.h = whp[1]; part.palette = whp[2];
      part.index.resize(size_t(part.w) * part.h);
      if (!f.read(reinterpret_cast<char*>(part.index.data()), std::streamsize(part.index.size()))) {
        error = path + ": truncated";
        return false;
      }
    }
  }
  out = std::move(s);
  return true;
}

int load_sprite_dir(const std::string& dir, SpriteBank& out, std::string& error) {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) { error = dir + ": not a folder"; return 0; }
  std::vector<fs::path> files;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (e.is_regular_file()) files.push_back(e.path());
  std::sort(files.begin(), files.end());
  int n = 0;
  for (const fs::path& p : files) {
    if (p.extension() == ".palettes") {
      // A stage's colour table: a three-character stage name with a digit
      // (no3, nz0) or one with its own sets beside it (cen, with cen_ovl11);
      // any other is shared (hud, items) and lies over every stage's.
      const std::string stem = p.stem().string();
      const bool has_digit = std::any_of(stem.begin(), stem.end(), [](char c) { return c >= '0' && c <= '9'; });
      const bool has_sets = std::any_of(files.begin(), files.end(), [&](const fs::path& q) {
        return q.filename().string().rfind(stem + "_ovl", 0) == 0;
      });
      const bool stage_table = stem.size() == 3 && (has_digit || has_sets);
      if (!load_palette_table(p.string(), stage_table ? out.stage_palettes[stem] : out.shared, error)) return 0;
    } else if (p.extension() == ".isprites") {
      SpriteSet s;
      if (!load_sprite_set(p.string(), s, error)) return 0;
      out.sets[p.stem().string()] = std::move(s);
      ++n;
    }
  }
  // Start with the Castle Entrance's table (or the first stage's).
  out.palettes = out.shared;
  if (!out.stage_palettes.empty()) {
    out.stage.clear();
    out.select_stage(out.stage_palettes.count("no3") ? "no3" : out.stage_palettes.begin()->first);
  }
  return n;
}

namespace {

uint8_t clamp8(int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

// One textured pixel onto the framebuffer, as the PlayStation draws it.
void plot(Framebuffer& fb, int x, int y, uint16_t c, const SpriteDraw& d) {
  if (c == 0 || x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  int r = (c & 31) * 255 / 31, g = ((c >> 5) & 31) * 255 / 31, b = ((c >> 10) & 31) * 255 / 31;
  if (d.opacity >= 0) {
    const int sr = d.mask_r ? 128 : d.opacity, sg = d.mask_g ? 128 : d.opacity, sb = d.mask_b ? 128 : d.opacity;
    r = r * sr / 128; g = g * sg / 128; b = b * sb / 128;
    r = clamp8(r); g = clamp8(g); b = clamp8(b);
  }
  if (d.blend && (c & 0x8000)) {
    const uint32_t back = fb.get(x, y);
    const int br = red(back), bg = green(back), bb = blue(back);
    switch (d.blend & 0x60) {
      case 0x00: r = (br + r) / 2; g = (bg + g) / 2; b = (bb + b) / 2; break;
      case 0x20: r = br + r; g = bg + g; b = bb + b; break;
      case 0x40: r = br - r; g = bg - g; b = bb - b; break;
      default:   r = br + r / 4; g = bg + g / 4; b = bb + b / 4; break;
    }
  }
  fb.put(x, y, rgb(clamp8(r), clamp8(g), clamp8(b)));
}

}  // namespace

void draw_sprite(Framebuffer& fb, const PaletteTable& pals, const SpriteSet& set, int frame, int sx, int sy,
                 const SpriteDraw& d) {
  if (!set.has_frame(frame)) {
    if (frame > 0 && SpriteMisses::noting) SpriteMisses::noting->frames.insert({&set, frame});
    return;
  }
  const bool scaled = d.scale_x != 0x100 || d.scale_y != 0x100;
  const bool rotated = (d.rotate & 0xFFF) != 0;
  const int px = sx + (d.flip ? -d.pivot_x : d.pivot_x), py = sy + d.pivot_y;
  // The original adds each part to the front of its depth's list, so the
  // last part is drawn first and the first part ends on top: drawn here in
  // that order.
  const auto& parts = set.frames[size_t(frame)];
  for (int part_no = int(parts.size()) - 1; part_no >= 0; --part_no) {
    const SpriteSet::Part& part_ref = parts[size_t(part_no)];
    if (d.only_part >= 0 && part_no != d.only_part) continue;
    // One part alone (a piece breaking off): centred on the given spot.
    SpriteSet::Part centred;
    if (d.only_part >= 0) {
      centred = part_ref;
      centred.x = -(part_ref.w / 2);
      centred.y = -(part_ref.h / 2);
    }
    const SpriteSet::Part& part = d.only_part >= 0 ? centred : part_ref;
    int pal_n = (d.palette & 0x8000)      ? (d.palette & 0x7FFF)
                : (part.palette & 0x8000) ? (part.palette & 0x7FFF)
                                          : part.palette + d.palette;
    if (pal_n == d.swap_from) pal_n = d.swap_to;
    const auto* pal = pals.find(pal_n);
    if (!pal) continue;
    // A colour index: 4-bit, or 8-bit (index n: colour n & 15 of palette
    // pal_n + n / 16, as the PlayStation's 256-colour palettes run on).
    auto colour = [&](uint8_t ix) -> uint16_t {
      if (ix < 16) return (*pal)[ix];
      const auto* p = pals.find(pal_n + (ix >> 4));
      return p ? (*p)[ix & 15] : 0;
    };
    // The part's rectangle on screen before scaling: x0 <= x < x1.
    const int x0 = d.flip ? sx - part.x - part.w + 1 : sx + part.x;
    const int y0 = sy + part.y;
    if (!scaled && !rotated) {
      for (int yy = 0; yy < part.h; ++yy)
        for (int xx = 0; xx < part.w; ++xx) {
          const int u = d.flip ? part.w - 1 - xx : xx;
          plot(fb, x0 + xx, y0 + yy, colour(part.index[size_t(yy) * part.w + u]), d);
        }
      continue;
    }
    // Scaled and/or rotated: corners as the original moves them, then each
    // screen pixel inside is mapped back onto the part.
    auto sc = [](int v, int pivot, int s) { return pivot + ((v - pivot) * s >> 8); };
    const double ax = sc(x0, px, d.scale_x), bx = sc(x0 + part.w, px, d.scale_x);
    const double ay = sc(y0, py, d.scale_y), by = sc(y0 + part.h, py, d.scale_y);
    if (bx == ax || by == ay) continue;
    const int rot = d.flip ? -d.rotate : d.rotate;
    const double cs = rotated ? icos(rot) / 4096.0 : 1.0, sn = rotated ? isin(rot) / 4096.0 : 0.0;
    // Bounding box of the rotated rectangle.
    double minx = 1e9, maxx = -1e9, miny = 1e9, maxy = -1e9;
    for (int k = 0; k < 4; ++k) {
      const double qx = (k & 1) ? bx : ax, qy = (k & 2) ? by : ay;
      const double rx = px + (qx - px) * cs - (qy - py) * sn, ry = py + (qx - px) * sn + (qy - py) * cs;
      minx = std::min(minx, rx); maxx = std::max(maxx, rx);
      miny = std::min(miny, ry); maxy = std::max(maxy, ry);
    }
    for (int y = int(miny); y <= int(maxy); ++y)
      for (int x = int(minx); x <= int(maxx); ++x) {
        // Undo the rotation, then the scale.
        const double cx = x + 0.5 - px, cy = y + 0.5 - py;
        const double ux = px + cx * cs + cy * sn, uy = py - cx * sn + cy * cs;
        const double fu = (ux - ax) / (bx - ax), fv = (uy - ay) / (by - ay);
        if (fu < 0 || fu >= 1 || fv < 0 || fv >= 1) continue;
        int u = int(fu * part.w), v = int(fv * part.h);
        if (d.flip) u = part.w - 1 - u;
        plot(fb, x, y, colour(part.index[size_t(v) * part.w + u]), d);
      }
  }
}

}  // namespace rq
