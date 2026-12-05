// Browser frontend: the C side. Exposes a tiny C API that index.html calls.
// The JavaScript shell owns the canvas, keyboard/gamepad and the 60 Hz loop;
// this file only forwards to the same requiem_core used by the native apps.
#include <cstdint>

#include "requiem/game.h"

using namespace rq;

namespace {
Game* g_game = nullptr;
Framebuffer* g_fb = nullptr;
uint8_t g_rgba[MAX_VIEW_W * SCREEN_H * 4];  // the widest picture the game draws
char g_text[4096];
char g_status[256];
}  // namespace

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

EXPORT(rq_init) void rq_init() {
  if (!g_game) g_game = new Game();
  if (!g_fb) g_fb = new Framebuffer();
}

// JS writes room text into this buffer, then calls rq_load_room(len).
EXPORT(rq_text_buffer) char* rq_text_buffer() { return g_text; }
EXPORT(rq_text_capacity) int rq_text_capacity() { return int(sizeof g_text); }

EXPORT(rq_load_room) int rq_load_room(int len) {
  Room room;
  std::string err;
  if (len < 0 || len > int(sizeof g_text)) return 0;
  if (!parse_room_text(std::string_view(g_text, size_t(len)), room, err)) {
    int n = 0;
    for (char c : err) { if (n + 1 >= int(sizeof g_status)) break; g_status[n++] = c; }
    g_status[n] = 0;
    return 0;
  }
  g_game->set_room(room);
  return 1;
}

EXPORT(rq_reset) void rq_reset() { g_game->reset(); }
EXPORT(rq_step) void rq_step(int buttons) { g_game->step(InputFrame{uint16_t(buttons)}); }
EXPORT(rq_frame) uint32_t rq_frame() { return g_game->frame(); }
EXPORT(rq_set_debug) void rq_set_debug(int on) { g_game->set_debug_overlay(on != 0); }
EXPORT(rq_hit_player) void rq_hit_player(int from_right) { g_game->hit_player(from_right != 0); }
EXPORT(rq_set_relics) void rq_set_relics(int leap_stone, int gravity_boots, int soul_of_bat, int force_of_echo,
                                         int form_of_mist, int power_of_mist, int soul_of_wolf,
                                         int power_of_wolf) {
  Relics r;
  r.leap_stone = leap_stone != 0;
  r.gravity_boots = gravity_boots != 0;
  r.soul_of_bat = r.wing_smash = r.fire_of_bat = r.echo_of_bat = soul_of_bat != 0;
  r.force_of_echo = force_of_echo != 0;
  r.form_of_mist = form_of_mist != 0;
  r.power_of_mist = power_of_mist != 0;
  r.soul_of_wolf = r.skill_of_wolf = soul_of_wolf != 0;
  r.power_of_wolf = power_of_wolf != 0;
  g_game->set_relics(r);
}

// Renders and returns a pointer to rq_screen_w() x rq_screen_h() RGBA bytes
// for ImageData (the width follows the aspect ratio: rq_set_aspect).
EXPORT(rq_render) uint8_t* rq_render() {
  g_game->render(*g_fb);
  const uint32_t* src = g_fb->data();
  const int n = g_fb->width() * g_fb->height();
  for (int i = 0; i < n; ++i) {
    const uint32_t c = src[i];
    g_rgba[i * 4 + 0] = red(c);
    g_rgba[i * 4 + 1] = green(c);
    g_rgba[i * 4 + 2] = blue(c);
    g_rgba[i * 4 + 3] = 255;
  }
  return g_rgba;
}

EXPORT(rq_screen_w) int rq_screen_w() { return g_game->view_width(); }
// num, den: e.g. 16, 9 or 4, 3; 0, 0 for the original's 256 x 240.
EXPORT(rq_set_aspect) void rq_set_aspect(int num, int den) { g_game->set_aspect(Aspect{num, den}); }
EXPORT(rq_screen_h) int rq_screen_h() { return SCREEN_H; }

// Last error or status text, NUL-terminated.
EXPORT(rq_status) const char* rq_status() {
  std::string s = g_game->status_line();
  int n = 0;
  for (char c : s) { if (n + 1 >= int(sizeof g_status)) break; g_status[n++] = c; }
  g_status[n] = 0;
  return g_status;
}
EXPORT(rq_error) const char* rq_error() { return g_status; }

EXPORT(rq_state_hash_lo) uint32_t rq_state_hash_lo() { return uint32_t(g_game->state_hash()); }
EXPORT(rq_state_hash_hi) uint32_t rq_state_hash_hi() { return uint32_t(g_game->state_hash() >> 32); }
