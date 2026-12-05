// The front end's pictures; see menu_graphics.h.
#include "requiem/menu_graphics.h"

#include <algorithm>
#include <cstring>
#include <fstream>

#include "requiem/sprites.h"

namespace rq {

namespace {
struct Reader {
  std::vector<uint8_t> data;
  size_t pos = 0;
  bool ok = true;
  bool need(size_t n) { if (pos + n > data.size()) ok = false; return ok; }
  uint32_t u8() { if (!need(1)) return 0; return data[pos++]; }
  uint32_t u16() { if (!need(2)) return 0; const uint32_t v = data[pos] | data[pos + 1] << 8; pos += 2; return v; }
  uint32_t u32() { const uint32_t lo = u16(); return lo | u16() << 16; }
  std::string name() {
    const size_t n = u8();
    if (!need(n)) return {};
    std::string s(reinterpret_cast<const char*>(data.data() + pos), n);
    pos += n;
    return s;
  }
};
}  // namespace

bool load_menu_graphics(const std::string& path, MenuGraphics& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  Reader r;
  r.data.assign(std::istreambuf_iterator<char>(f), {});
  if (r.data.size() < 12 || std::memcmp(r.data.data(), "RQMN", 4) != 0) { error = path + ": not a menu file"; return false; }
  r.pos = 4;
  if (r.u32() != 1) { error = path + ": unknown version"; return false; }
  MenuGraphics g;
  const uint32_t images = r.u32();
  for (uint32_t i = 0; i < images && r.ok; ++i) {
    const std::string name = r.name();
    MenuImage img;
    img.w = int(r.u16());
    img.h = int(r.u16());
    const uint32_t n = r.u16();
    for (uint32_t k = 0; k < n && r.ok; ++k) img.colours.push_back(uint16_t(r.u16()));
    const size_t px = size_t(img.w) * size_t(img.h);
    if (!r.need(px)) break;
    img.index.assign(r.data.begin() + long(r.pos), r.data.begin() + long(r.pos + px));
    r.pos += px;
    g.images[name] = std::move(img);
  }
  const uint32_t pals = r.ok ? r.u32() : 0;
  for (uint32_t i = 0; i < pals && r.ok; ++i) {
    const std::string name = r.name();
    const uint32_t n = r.u16();
    std::vector<uint16_t> c;
    for (uint32_t k = 0; k < n && r.ok; ++k) c.push_back(uint16_t(r.u16()));
    g.palettes[name] = std::move(c);
  }
  if (!r.ok) { error = path + ": truncated"; return false; }
  out = std::move(g);
  return true;
}

void draw_menu_image(Framebuffer& fb, const MenuImage& img, int x, int y, const MenuDraw& d) {
  const int w = d.w > 0 ? d.w : img.w - d.sx, h = d.h > 0 ? d.h : img.h - d.sy;
  const std::vector<uint16_t>& cols = d.colours ? *d.colours : img.colours;
  const int s = std::max(1, d.scale);
  for (int yy = 0; yy < h; ++yy) {
    const int iy = d.sy + yy;
    if (iy < 0 || iy >= img.h) continue;
    for (int xx = 0; xx < w; ++xx) {
      const int ix = d.sx + xx;
      if (ix < 0 || ix >= img.w) continue;
      const uint8_t k = img.index[size_t(iy) * size_t(img.w) + size_t(ix)];
      if (k >= cols.size()) continue;
      const uint16_t c = cols[k];
      if (!c) continue;
      uint32_t p = psx_rgb(c);
      int r = red(p), g = green(p), b = blue(p);
      if (d.shade != 128) {
        r = std::min(255, r * d.shade / 128); g = std::min(255, g * d.shade / 128); b = std::min(255, b * d.shade / 128);
      }
      for (int oy = 0; oy < s; ++oy)
        for (int ox = 0; ox < s; ++ox) {
          const int px = x + xx * s + ox, py = y + yy * s + oy;
          if (px < 0 || py < 0 || px >= fb.width() || py >= fb.height()) continue;
          if (d.blend && (c & 0x8000)) {
            const uint32_t q = fb.get(px, py);
            fb.put(px, py, rgb(uint8_t((red(q) + r) / 2), uint8_t((green(q) + g) / 2), uint8_t((blue(q) + b) / 2)));
          } else {
            fb.put(px, py, rgb(uint8_t(r), uint8_t(g), uint8_t(b)));
          }
        }
    }
  }
}

std::vector<uint16_t> mix_palette(const std::vector<uint16_t>& a, const std::vector<uint16_t>& b, int k) {
  std::vector<uint16_t> out(std::max(a.size(), b.size()));
  for (size_t i = 0; i < out.size(); ++i) {
    const uint16_t ca = i < a.size() ? a[i] : 0, cb = i < b.size() ? b[i] : 0;
    if (!ca && !cb) continue;
    auto ch = [&](int shift) {
      const int va = (ca >> shift) & 31, vb = (cb >> shift) & 31;
      return uint16_t((va + (vb - va) * k / 256) & 31);
    };
    out[i] = uint16_t(ch(0) | ch(5) << 5 | ch(10) << 10 | ((ca | cb) & 0x8000));
    if (!out[i]) out[i] = 0x8000;  // keep a black that isn't see-through
  }
  return out;
}

}  // namespace rq
