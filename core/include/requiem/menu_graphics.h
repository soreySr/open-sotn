#pragma once
// The title screen's and the file menus' pictures from your disc
// (tools/convert_menu.py → menu.rqmn): indexed pictures with their own
// colours, and a few named colour sets (the glowing palettes). Drawing
// helpers for the front end (front_end.h).
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"

namespace rq {

struct MenuImage {
  int w = 0, h = 0;
  std::vector<uint16_t> colours;  // PlayStation 15-bit, bit 15 the blend bit; 0 is see-through
  std::vector<uint8_t> index;     // w * h
};

struct MenuGraphics {
  std::map<std::string, MenuImage> images;
  std::map<std::string, std::vector<uint16_t>> palettes;
  bool loaded() const { return !images.empty(); }
  const MenuImage* find(const std::string& name) const {
    const auto it = images.find(name);
    return it == images.end() ? nullptr : &it->second;
  }
  const std::vector<uint16_t>* palette(const std::string& name) const {
    const auto it = palettes.find(name);
    return it == palettes.end() ? nullptr : &it->second;
  }
};

bool load_menu_graphics(const std::string& path, MenuGraphics& out, std::string& error);

// How a picture is drawn: a part of it (sx, sy, w, h; w 0 for all), another
// colour set in place of its own, a brightness (128 as is, 0 black), and
// whether pixels with the blend bit are mixed half and half with what is
// below (the original's semi-transparent sprites); `scale` repeats pixels.
struct MenuDraw {
  int sx = 0, sy = 0, w = 0, h = 0;
  const std::vector<uint16_t>* colours = nullptr;
  int shade = 128;
  bool blend = false;
  int scale = 1;
};
void draw_menu_image(Framebuffer& fb, const MenuImage& img, int x, int y, const MenuDraw& d = {});

// A colour set between two others (k 0..256), for the glowing palettes.
std::vector<uint16_t> mix_palette(const std::vector<uint16_t>& a, const std::vector<uint16_t>& b, int k);

}  // namespace rq
