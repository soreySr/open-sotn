#include "requiem/standin.h"

#include "requiem/font.h"

namespace rq {

void draw_standin(Framebuffer& fb, int x, int y, int w, int h, Standin kind, std::string_view label) {
  if (w <= 0 || h <= 0) return;
  uint32_t c = rgb(200, 200, 200);
  switch (kind) {
    case Standin::Player: c = rgb(90, 200, 230); break;
    case Standin::Enemy: c = rgb(230, 80, 80); break;
    case Standin::Item: c = rgb(240, 210, 80); break;
    case Standin::Platform: c = rgb(160, 160, 175); break;
    case Standin::Npc: c = rgb(120, 220, 120); break;
    case Standin::Effect: c = rgb(200, 120, 230); break;
  }
  const uint32_t fill = rgb(red(c) / 4, green(c) / 4, blue(c) / 4);
  if (w > 2 && h > 2) fb.fill_rect(x + 1, y + 1, w - 2, h - 2, fill);
  for (int i = 0; i < w; ++i) { fb.put(x + i, y, c); fb.put(x + i, y + h - 1, c); }
  for (int i = 0; i < h; ++i) { fb.put(x, y + i, c); fb.put(x + w - 1, y + i, c); }
  if (!label.empty() && text_width(label) + 2 <= w && h >= 7) draw_text(fb, x + 2, y + 2, label, c);
}

}  // namespace rq
