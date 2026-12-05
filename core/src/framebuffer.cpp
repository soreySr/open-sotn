#include "requiem/framebuffer.h"

#include <algorithm>

namespace rq {

Framebuffer::Framebuffer(int w, int h) : w_(w), h_(h), px_(size_t(w) * h, 0xFF000000u) {}

void Framebuffer::resize(int w, int h) {
  w_ = w;
  h_ = h;
  px_.assign(size_t(w) * h, 0xFF000000u);
}

void Framebuffer::clear(uint32_t c) { std::fill(px_.begin(), px_.end(), c); }

void Framebuffer::fill_rect(int x, int y, int w, int h, uint32_t c) {
  int x0 = std::max(x, 0), y0 = std::max(y, 0);
  int x1 = std::min(x + w, w_), y1 = std::min(y + h, h_);
  for (int yy = y0; yy < y1; ++yy)
    for (int xx = x0; xx < x1; ++xx) px_[size_t(yy) * w_ + xx] = c;
}

void Framebuffer::blit(const Framebuffer& src, int dx, int dy) {
  for (int y = 0; y < src.height(); ++y)
    for (int x = 0; x < src.width(); ++x) put(dx + x, dy + y, src.get(x, y));
}

}  // namespace rq
