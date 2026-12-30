// SDL3 frontend: window, input, fixed 60 Hz timestep, framebuffer display.
// Everything game-related lives in requiem_core; this file only shuttles
// input in and pixels out.
//
// Starts at the title screen and file menu (core front_end.h); --skip-menu
// goes straight into the game. Saves and settings live in SDL's per-user
// folder for the app ("saves" inside it), or --saves DIR.
//
// Keyboard: arrows/WASD move, Z/Space jump, X attack, C/Shift backdash, V bat, B mist, N wolf, Enter start,
//           F1 debug info (also in the pause menu, System), F5 reset, F9 aspect ratio (16:9, 16:10, 21:9, 4:3, original),
//           F11 fullscreen, Esc quit.
// Gamepad:  d-pad/left stick move, South (A/Cross) jump, West (X/Square) attack,
//           North (Y/Triangle) backdash, R1 bat, L1 mist, R2 wolf.
//           L2 (G on the keyboard) swaps the sub-weapons, with the Twin
//           Emblem; the pause menu's button settings say what each button
//           does (core button_setup.h).
// Touch:    on iPhone and iPad (or --touch on a computer, the mouse as a
//           finger), on-screen controls (touch_controls.h); they hide while
//           a gamepad is connected. On a foldable held part way open, the
//           picture goes above the fold and the controls below it.
// A second screen: with a television or monitor joined to an iPhone or iPad
//           (cable or AirPlay), the game fills that and the phone keeps the
//           controls (display_out.h, ios/external_display.h).
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <iterator>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <string>

#include "requiem/display_out.h"
#include "requiem/font.h"
#include "requiem/frame_pacer.h"
#include "requiem/frame_times.h"
#include "requiem/game.h"
#include "requiem/import_screen.h"
#include "requiem/importer.h"
#include "requiem/song_feed.h"
#include "requiem/sound.h"
#include "requiem/touch_controls.h"
#if defined(SDL_PLATFORM_IOS)
#include "ios/external_display.h"
#include "ios/ios_device.h"
#endif

using namespace rq;
namespace fs = std::filesystem;

namespace {

// Usage: requiem [content_dir] [--disc-cache DIR] [--mods DIR] [--rooms DIR]
//
// Assets come from content packs in layers (docs/ASSET_IDS.md): the
// engine's stand-ins, then the disc cache the importer made from your own
// disc, then the engine's example packs, then mods. Later layers override
// earlier ones.
//
// The disc cache is --disc-cache DIR, else $REQUIEM_DISC_CACHE, else
// "disc-cache" in the app's per-user folder (once an import by this importer
// version has finished there). With none, the first-run screen, before the
// title screen, asks for the player's .cue and imports it into the per-user
// folder (import_screen.h); a cache from an older importer is imported again
// at once from the .cue its manifest names, if that is still there.
// --import shows that screen even when a disc is imported; --import-from
// CUE starts importing that file at once. Mods are --mods DIR, else
// "mods" in the per-user folder. --rooms DIR loads a plain folder of .room
// files instead (a developer tool). --standins loads no
// pictures at all, so everything draws as its stand-in. --skip-menu goes
// straight into the first room; with --relics too, Alucard has those that
// move him about (a new game starts with none).
std::string arg_value(int argc, char** argv, const char* flag) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::string(argv[i]) == flag) return argv[i + 1];
  return {};
}

std::string user_dir() {  // the app's per-user folder (saves, disc cache, mods)
  std::string dir;
  if (char* pref = SDL_GetPrefPath("Requiem", "Requiem")) {
    dir = pref;
    SDL_free(pref);
  }
  return dir;
}

std::string find_disc_cache(int argc, char** argv) {
  if (std::string d = arg_value(argc, argv, "--disc-cache"); !d.empty()) return d;
  if (const char* env = SDL_getenv("REQUIEM_DISC_CACHE"); env && *env) return env;
  std::error_code ec;
  if (const std::string u = user_dir(); !u.empty() && cache_is_current((fs::path(u) / "disc-cache").string()))
    return (fs::path(u) / "disc-cache").string();
  (void)ec;
  return {};
}

std::string find_mods_dir(int argc, char** argv) {
  if (std::string d = arg_value(argc, argv, "--mods"); !d.empty()) return d;
  const std::string u = user_dir();
  return u.empty() ? std::string() : (fs::path(u) / "mods").string();
}

// --aspect W:H (e.g. 16:9, 4:3, 21:9) or --aspect original (the original's
// 256-wide screen). Default 16:9.
Aspect find_aspect(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string(argv[i]) != "--aspect") continue;
    const std::string v = argv[i + 1];
    if (v == "original") return Aspect{0, 0};
    const size_t colon = v.find(':');
    if (colon != std::string::npos) {
      const int n = std::atoi(v.substr(0, colon).c_str()), d = std::atoi(v.substr(colon + 1).c_str());
      if (n > 0 && d > 0) return Aspect{n, d};
    }
  }
  return DEFAULT_ASPECT;
}

// The choices F9 steps through. {0, 0}: the original's 256 x 240.
constexpr Aspect kAspects[] = {{16, 9}, {16, 10}, {21, 9}, {4, 3}, {0, 0}};

std::string find_content_dir(int argc, char** argv) {
  if (argc > 1 && std::string(argv[1]).rfind("--", 0) != 0) return argv[1];
  if (const char* base = SDL_GetBasePath()) {  // .app/Contents/Resources on macOS
    fs::path p = fs::path(base) / "content";
    if (fs::exists(p)) return p.string();
  }
  return REQUIEM_CONTENT_DIR;  // dev fallback: the source tree
}

bool has_flag(int argc, char** argv, const char* flag) {
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == flag) return true;
  return false;
}

std::string find_saves_dir(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::string(argv[i]) == "--saves") return argv[i + 1];
  const std::string u = user_dir();
  return u.empty() ? std::string() : (fs::path(u) / "saves").string();
}

// `typing`: a name is being typed on the keyboard, so the letter keys and
// Space type instead of pressing buttons (arrows, Enter and the gamepad still do).
uint16_t read_input(SDL_Gamepad* pad, bool typing = false) {
  uint16_t held = 0;
  const bool* k = SDL_GetKeyboardState(nullptr);
  static bool keys[SDL_SCANCODE_COUNT];
  if (typing) {
    std::copy(k, k + SDL_SCANCODE_COUNT, keys);
    for (int sc = SDL_SCANCODE_A; sc <= SDL_SCANCODE_Z; ++sc) keys[sc] = false;
    keys[SDL_SCANCODE_SPACE] = keys[SDL_SCANCODE_LSHIFT] = false;
    k = keys;
  }
  if (k[SDL_SCANCODE_LEFT]  || k[SDL_SCANCODE_A]) held |= BTN_LEFT;
  if (k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) held |= BTN_RIGHT;
  if (k[SDL_SCANCODE_UP]    || k[SDL_SCANCODE_W]) held |= BTN_UP;
  if (k[SDL_SCANCODE_DOWN]  || k[SDL_SCANCODE_S]) held |= BTN_DOWN;
  if (k[SDL_SCANCODE_Z] || k[SDL_SCANCODE_SPACE]) held |= BTN_JUMP;
  if (k[SDL_SCANCODE_X]) held |= BTN_ATTACK;
  if (k[SDL_SCANCODE_F]) held |= BTN_ATTACK2;  // the left hand's item
  if (k[SDL_SCANCODE_C] || k[SDL_SCANCODE_LSHIFT]) held |= BTN_BACKDASH;
  if (k[SDL_SCANCODE_V]) held |= BTN_BAT;
  if (k[SDL_SCANCODE_B]) held |= BTN_MIST;
  if (k[SDL_SCANCODE_N]) held |= BTN_WOLF;
  if (k[SDL_SCANCODE_G]) held |= BTN_L2;  // the Twin Emblem's, or what the pause menu's button settings say
  if (k[SDL_SCANCODE_RETURN]) held |= BTN_START;
  if (k[SDL_SCANCODE_TAB] || k[SDL_SCANCODE_M]) held |= BTN_SELECT;

  if (pad) {
    const int dead = 12000;
    const int lx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
    const int ly = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT)  || lx < -dead) held |= BTN_LEFT;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || lx >  dead) held |= BTN_RIGHT;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP)    || ly < -dead) held |= BTN_UP;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN)  || ly >  dead) held |= BTN_DOWN;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH)) held |= BTN_JUMP;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST))  held |= BTN_ATTACK;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST))  held |= BTN_ATTACK2;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH)) held |= BTN_BACKDASH;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) held |= BTN_BAT;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) held |= BTN_MIST;
    if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000) held |= BTN_WOLF;
    if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000) held |= BTN_L2;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_START)) held |= BTN_START;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK)) held |= BTN_SELECT;
  }
  return held;
}

}  // namespace

// Sound: the mixer (core) runs on SDL's audio thread, which asks for more
// samples whenever it needs them; the game thread starts effects. One lock
// guards the mixer between the two.
struct Audio {
  rq::SoundLibrary library;
  rq::MusicLibrary music;
  rq::SongFeed songs{rq::song_reader(music)};
  rq::Mixer mixer;
  std::mutex lock;
  std::vector<int16_t> buffer;
};

// The importer runs on a worker thread; the first-run screen shows its
// progress.
struct ImportJob {
  std::mutex lock;
  std::string what, error;
  float done = 0.0f;
  bool finished = false, ok = false;
  std::thread thread;
  ~ImportJob() { if (thread.joinable()) thread.join(); }
};

void report_import(void* user, const char* what, float done) {
  ImportJob& j = *static_cast<ImportJob*>(user);
  std::lock_guard<std::mutex> hold(j.lock);
  j.what = what;
  j.done = done;
}

// The file the open dialog returns (SDL may call back on another thread).
struct FileChoice {
  std::mutex lock;
  bool ready = false;
  std::string path;   // empty: cancelled, or failed with `error`
  std::string error;
};

void SDLCALL file_chosen(void* user, const char* const* files, int /*filter*/) {
  FileChoice& c = *static_cast<FileChoice*>(user);
  std::lock_guard<std::mutex> hold(c.lock);
  c.ready = true;
  c.path = files && files[0] ? files[0] : "";
}

#if defined(SDL_PLATFORM_IOS)
// The iOS document picker's answer (ios::pick_disc).
void disc_picked(void* user, const std::string& cue, const std::string& error) {
  FileChoice& c = *static_cast<FileChoice*>(user);
  std::lock_guard<std::mutex> hold(c.lock);
  c.ready = true;
  c.path = cue;
  c.error = error;
}
#endif

void SDLCALL feed_audio(void* user, SDL_AudioStream* stream, int additional_amount, int /*total_amount*/) {
  Audio& a = *static_cast<Audio*>(user);
  const int frames = additional_amount / 4;  // 16-bit stereo
  if (frames <= 0) return;
  a.buffer.resize(size_t(frames) * 2);
  {
    std::lock_guard<std::mutex> hold(a.lock);
    a.mixer.mix(a.buffer.data(), frames);
  }
  SDL_PutAudioStreamData(stream, a.buffer.data(), frames * 4);
}

// The game's picture on a window: a texture of the picture's size.
struct Canvas {
  SDL_Renderer* renderer = nullptr;
  SDL_Texture* screen = nullptr;
  int screen_w = 0, screen_h = 0;
  // Scaling by a fraction without jagged pixels ("sharp bilinear"): the
  // picture is first blown up a whole number of times, crisp, then shrunk
  // smoothly the last bit to its place.
  SDL_Texture* sharp = nullptr;
  int sharp_w = 0, sharp_h = 0;

  void fit(int w, int h) {
    if (!screen || w != screen_w || h != screen_h) {
      if (screen) SDL_DestroyTexture(screen);
      screen = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
      SDL_SetTextureScaleMode(screen, SDL_SCALEMODE_NEAREST);
      screen_w = w;
      screen_h = h;
    }
  }
  void take(const Framebuffer& fb) {
    fit(fb.width(), fb.height());
    SDL_UpdateTexture(screen, nullptr, fb.data(), fb.pitch_bytes());
  }
  void present(const SDL_FRect& dst) {
    const int kx = std::max(1, int(std::ceil(dst.w / screen_w - 0.01f)));
    const int ky = std::max(1, int(std::ceil(dst.h / screen_h - 0.01f)));
    if (std::abs(dst.w - float(screen_w * kx)) < 0.5f && std::abs(dst.h - float(screen_h * ky)) < 0.5f) {
      SDL_RenderTexture(renderer, screen, nullptr, &dst);  // whole numbers: as it is
      return;
    }
    const int tw = screen_w * kx, th = screen_h * ky;
    if (!sharp || tw != sharp_w || th != sharp_h) {
      if (sharp) SDL_DestroyTexture(sharp);
      sharp = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, tw, th);
      if (sharp) SDL_SetTextureScaleMode(sharp, SDL_SCALEMODE_LINEAR);
      sharp_w = tw;
      sharp_h = th;
    }
    if (!sharp) {
      SDL_RenderTexture(renderer, screen, nullptr, &dst);
      return;
    }
    SDL_SetRenderTarget(renderer, sharp);
    SDL_RenderTexture(renderer, screen, nullptr, nullptr);
    SDL_SetRenderTarget(renderer, nullptr);
    SDL_RenderTexture(renderer, sharp, nullptr, &dst);
  }
  void drop() {
    if (screen) SDL_DestroyTexture(screen);
    if (sharp) SDL_DestroyTexture(sharp);
    screen = sharp = nullptr;
    screen_w = screen_h = sharp_w = sharp_h = 0;
  }
};

#if defined(SDL_PLATFORM_IOS)
// The window on a joined television or monitor (ios/external_display.h).
struct BigScreen {
  SDL_Window* window = nullptr;
  Canvas canvas;

  bool open(const ios::ExternalDisplay& d) {
    // On that display and in its scene. SDL makes it the display's size.
    SDL_Rect at{};
    SDL_GetDisplayBounds(d.display, &at);
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Requiem");
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, at.x);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, at.y);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, at.w);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, at.h);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_BORDERLESS_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
    SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_WINDOWSCENE_POINTER, d.scene);
    window = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    if (window) canvas.renderer = SDL_CreateRenderer(window, nullptr);
    if (!canvas.renderer) {
      SDL_Log("external display: %s", SDL_GetError());
      close();
      return false;
    }
    SDL_SetRenderVSync(canvas.renderer, 1);
    return true;
  }
  void close() {
    canvas.drop();
    if (canvas.renderer) SDL_DestroyRenderer(canvas.renderer);
    canvas.renderer = nullptr;
    if (window) SDL_DestroyWindow(window);
    window = nullptr;
  }
  // The window's size in pixels (false: none yet).
  bool size(int& w, int& h) const {
    w = h = 0;
    return window && SDL_GetWindowSizeInPixels(window, &w, &h) && w > 0 && h > 0;
  }
  // The part of it that is surely seen.
  TouchRect seen(const ios::ExternalDisplay& d) const {
    int w = 0, h = 0;
    size(w, h);
    float density = SDL_GetWindowPixelDensity(window);
    if (density <= 0) density = 1;
    EdgeInsets in{d.hidden.left * density, d.hidden.top * density, d.hidden.right * density, d.hidden.bottom * density};
    SDL_Rect s{};
    if (SDL_GetWindowSafeArea(window, &s) && s.w > 0) {
      in.left = std::max(in.left, s.x * density);
      in.top = std::max(in.top, s.y * density);
    }
    return inside(float(w), float(h), in);
  }
};
#endif

int main(int argc, char** argv) {
#if defined(SDL_PLATFORM_IOS)
  const bool touch_mode = true;
#else
  const bool touch_mode = has_flag(argc, argv, "--touch");
  if (touch_mode) SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");  // the mouse as a finger
#endif
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
    SDL_Log("SDL_Init failed: %s", SDL_GetError());
    return 1;
  }

  SDL_Window* window = nullptr;
  SDL_Renderer* renderer = nullptr;
  // The picture's size follows the game's aspect ratio (Game::set_aspect);
  // the window, its logical size and the texture follow whenever it changes.
  const Aspect start_aspect = find_aspect(argc, argv);
  const int start_w = view_width_for(start_aspect);
#if defined(SDL_PLATFORM_IOS)
  const SDL_WindowFlags window_flags = SDL_WINDOW_FULLSCREEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#else
  const SDL_WindowFlags window_flags = SDL_WINDOW_RESIZABLE;
#endif
  if (!SDL_CreateWindowAndRenderer("Requiem", start_w * 3, SCREEN_H * 3, window_flags, &window, &renderer)) {
    SDL_Log("window creation failed: %s", SDL_GetError());
    return 1;
  }
  SDL_SetRenderVSync(renderer, 1);
  // The picture is placed by hand (below): no logical presentation, the
  // renderer draws in the window's own pixels.
  SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
  Canvas canvas{renderer};
  canvas.fit(start_w, SCREEN_H);

#if defined(SDL_PLATFORM_IOS)
  // A joined television or monitor: the game goes there, the controls stay.
  ios::offer_external_display(window);
  ios::ExternalDisplay outside;
  DisplayOut display_out;
  BigScreen big;
  PhoneRedraw phone_redraw;
  bool app_active = true;
  SDL_Texture* note_tex[2] = {nullptr, nullptr};  // what the phone says meanwhile
#endif

  // The touch controls: laid out again whenever the window, its safe area,
  // the picture's width or a foldable's fold changes, and as the button to swap
  // the sub-weapons comes and goes with the Twin Emblem.
  TouchControls touch;
  int touch_w = 0, touch_h = 0;      // the screen they were laid out for
  SDL_Texture* touch_tex = nullptr;  // the controls, all released
  int touch_drawn = -1;              // the layout it shows (generation)
  // Their pictures are drawn on a worker thread, all of them for a layout at
  // once: drawn as they were first pressed, each held the game up for a tenth
  // of a second and more. Until they are there the controls work unseen.
  std::future<TouchControls::Pictures> touch_making;
  // Each pressed control's own picture, by the way it is pressed, laid
  // over the released ones.
  struct TouchSprite { SDL_Texture* tex = nullptr; SDL_FRect at{}; };
  std::map<uint32_t, TouchSprite> touch_sprites;
  auto drop_touch_sprites = [&] {
    for (auto& [k, sp] : touch_sprites) SDL_DestroyTexture(sp.tex);
    touch_sprites.clear();
  };
  int touch_view_w = 0;
  bool touch_dirty = true;
#if defined(SDL_PLATFORM_IOS)
  ios::Fold last_fold;
#endif
  auto layout_touch = [&](int view_w) {
    int ow = 0, oh = 0;
    SDL_GetCurrentRenderOutputSize(renderer, &ow, &oh);
    if (ow <= 0 || oh <= 0) return;
    float density = SDL_GetWindowPixelDensity(window);
    if (density <= 0) density = 1;
    SDL_Rect safe_pt{};
    TouchRect safe{0, 0, float(ow), float(oh)};
    if (SDL_GetWindowSafeArea(window, &safe_pt) && safe_pt.w > 0)
      safe = {safe_pt.x * density, safe_pt.y * density, safe_pt.w * density, safe_pt.h * density};
    TouchRect fold{};
#if defined(SDL_PLATFORM_IOS)
    last_fold = ios::fold(window);
    if (last_fold.status == 2)  // part way open: the picture above the fold
      fold = {last_fold.band.x * density, last_fold.band.y * density, last_fold.band.w * density, last_fold.band.h * density};
#endif
    touch.layout(ow, oh, density, safe, fold, double(view_w) / SCREEN_H);
    touch_w = ow;
    touch_h = oh;
    touch_view_w = view_w;
    touch_dirty = false;
  };

  auto keep_picture = [&](const Framebuffer& p) {
    SDL_Texture* t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, p.width(), p.height());
    if (!t) return t;
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_UpdateTexture(t, nullptr, p.data(), p.pitch_bytes());
    return t;
  };
  // Has the pictures of the layout as it is now made, and takes them in once
  // they are; false until then.
  auto touch_pictures = [&] {
    if (touch_drawn == touch.generation()) return true;
    if (touch_making.valid() && touch_making.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
      const TouchControls::Pictures made = touch_making.get();
      if (made.generation == touch.generation()) {
        if (touch_tex) SDL_DestroyTexture(touch_tex);
        touch_tex = keep_picture(made.released);
        drop_touch_sprites();
        for (const TouchControls::Picture& p : made.pressed)
          touch_sprites[uint32_t(p.control) << 16 | p.state] = {keep_picture(p.pixels), SDL_FRect{p.at.x, p.at.y, p.at.w, p.at.h}};
        touch_drawn = touch.generation();
        return true;
      }
    }
    if (!touch_making.valid() && touch.generation() > 0)
      touch_making = std::async(std::launch::async, [copy = touch]() mutable { return copy.pictures(); });
    return false;
  };

  const std::string content = find_content_dir(argc, argv);
  const std::string rooms_dir = arg_value(argc, argv, "--rooms");
  const std::string user = user_dir();
  const std::string user_cache = user.empty() ? std::string() : (fs::path(user) / "disc-cache").string();
  std::string disc_cache = find_disc_cache(argc, argv);
  bool standins = has_flag(argc, argv, "--standins");  // no pictures: check the game plays on stand-ins
  size_t aspect_choice = 0;
  for (size_t i = 0; i < std::size(kAspects); ++i)
    if (view_width_for(kAspects[i]) == start_w) aspect_choice = i;

  std::unique_ptr<Game> game;
  std::unique_ptr<Audio> audio;
  SDL_AudioStream* audio_stream = nullptr;
  bool have_world = false;
  uint32_t shown_changes = ~0u;
  bool text_input = false;

  // Loads the packs (or a rooms folder), the sound and the music, and opens
  // the title screen: at start, and again after an import.
  auto stop_game = [&]() {
    if (audio_stream) { SDL_DestroyAudioStream(audio_stream); audio_stream = nullptr; }
    audio.reset();  // (waits for a song still loading)
    game.reset();
  };
  auto start_game = [&]() {
    stop_game();
    game = std::make_unique<Game>();
    audio = std::make_unique<Audio>();
    game->set_view_width(start_w);
    game->set_standins(standins);
    std::string err;
    have_world = false;
    shown_changes = ~0u;
    if (!rooms_dir.empty()) {  // developer tool: a plain folder of converted rooms
      const int n = game->load_world_dir(rooms_dir, err);
      if (n > 0) { have_world = true; SDL_Log("loaded %d rooms from %s", n, rooms_dir.c_str()); }
      else SDL_Log("could not load rooms (%s)", err.c_str());
    }
    if (!have_world) {
      const std::vector<std::string> layers =
          existing_layer_dirs(make_asset_layers(content, disc_cache, find_mods_dir(argc, argv)));
      if (disc_cache.empty()) SDL_Log("no disc cache: running on stand-ins");
      if (!layers.empty()) {
        const int n = game->load_packs(layers, err);
        if (n > 0) {
          have_world = true;
          std::string names;
          for (const std::string& id : game->loaded_packs()) names += (names.empty() ? "" : ", ") + id;
          SDL_Log("loaded %d rooms from packs: %s", n, names.c_str());
          game->prepare_backgrounds();
        } else {
          SDL_Log("could not load packs (%s)", err.c_str());
        }
      }
    }
    if (!have_world && !game->load_room((fs::path(content) / "rooms" / "test_hall.txt").string(), err))
      SDL_Log("could not load room (%s); using built-in empty room", err.c_str());

    if (has_flag(argc, argv, "--relics")) game->set_relics(Relics::for_testing());

    // Sound effects and music from the packs ("sounds" and "music"; your
    // disc's come from the importer). Without them the game is silent.
    const PackMedia& media = game->pack_media();
    if (!media.sounds.empty() || !media.music.empty() || !media.effects.empty()) {
      const std::string& audio_dir = media.sounds;
      std::string sound_err;
      std::string music_err;
      if (load_music_library(media.music, audio->music, music_err))
        SDL_Log("music: %zu songs and lines from %zu packs", audio->music.entries.size(), media.music.size());
      else
        SDL_Log("no music (%s)", music_err.c_str());
      const bool disc_sounds = !audio_dir.empty() && load_sound_library(audio_dir, audio->library, sound_err);
      const int own_sounds = add_own_sounds(media.effects, audio->library);
      if (disc_sounds || own_sounds || !audio->music.empty()) {
        SDL_AudioSpec spec;
        spec.format = SDL_AUDIO_S16;
        spec.channels = 2;
        spec.freq = 44100;
        audio_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed_audio, audio.get());
        if (audio_stream) {
          SDL_ResumeAudioStreamDevice(audio_stream);
          SDL_Log("sound: %zu effects, %zu banks from %s", audio->library.effects.size(), audio->library.banks.size(),
                  audio_dir.c_str());
        } else {
          SDL_Log("no audio device (%s)", SDL_GetError());
        }
      } else {
        SDL_Log("no sound effects (%s)", sound_err.c_str());
      }
    }

    // The title screen and file menu (with the pictures a pack names as
    // "menu"; without them, stand-ins).
    if (!has_flag(argc, argv, "--skip-menu")) {
      if (const std::string& menu_file = game->pack_media().menu; !menu_file.empty()) {
        std::string menu_err;
        if (!game->load_menu_graphics(menu_file, menu_err)) SDL_Log("no menu pictures (%s)", menu_err.c_str());
      }
      const std::string saves = find_saves_dir(argc, argv);
      SDL_Log("saves: %s", saves.c_str());
      game->open_front_end(saves, uint32_t(SDL_GetTicksNS()) | 1u);
      game->show_logo();
    }
  };

  // The first-run screen: no imported disc (and nothing else to play from),
  // or --import.
  std::unique_ptr<ImportScreen> importer;
  std::unique_ptr<ImportJob> job;
  FileChoice choice;
#if defined(SDL_PLATFORM_IOS)
  bool tapped = false;  // the import screen was tapped (off the controls): choose a file
#endif
  bool title_tap = false;  // the title was tapped (touch only): Start
  bool was_title = false;
  const bool first_run = disc_cache.empty() && !standins && rooms_dir.empty() && !user_cache.empty();
  if (has_flag(argc, argv, "--import") || first_run) importer = std::make_unique<ImportScreen>(!first_run);
  else start_game();

  // Imports into a fresh folder beside the cache, swapped in when done, so
  // a failed or interrupted import never spoils a working one.
  auto begin_import = [&](const std::string& cue) {
    if (!importer || job || user_cache.empty()) return;
    importer->started(cue);
    const std::string target = user_cache + ".new";
    std::error_code ec;
    fs::remove_all(target, ec);
    job = std::make_unique<ImportJob>();
    job->thread = std::thread([j = job.get(), cue, content, target]() {
      std::string err;
      const bool ok = import_disc(cue, content, target, report_import, j, err);
      std::lock_guard<std::mutex> hold(j->lock);
      j->ok = ok;
      j->error = err;
      j->finished = true;
    });
  };
  auto check_import = [&]() {
    if (!job) return;
    std::string what, error;
    float done = 0.0f;
    bool finished = false, ok = false;
    {
      std::lock_guard<std::mutex> hold(job->lock);
      what = job->what;
      done = job->done;
      finished = job->finished;
      ok = job->ok;
      error = job->error;
    }
    importer->progress(what, done);
    if (!finished) return;
    job.reset();  // joins the worker
#if defined(SDL_PLATFORM_IOS)
    ios::clear_picked_disc();  // the copies the document picker made
#endif
    const std::string target = user_cache + ".new";
    std::error_code ec;
    if (ok) {
      stop_game();  // nothing may read the old cache while it is replaced
      fs::remove_all(user_cache, ec);
      ec.clear();
      fs::rename(target, user_cache, ec);
      if (ec) { ok = false; error = "could not move the imported files into place: " + ec.message(); }
    }
    if (!ok) {
      fs::remove_all(target, ec);
      SDL_Log("import failed: %s", error.c_str());
      importer->failed(error);
      return;
    }
    SDL_Log("imported the disc into %s", user_cache.c_str());
    disc_cache = user_cache;
    importer.reset();
    start_game();
  };

  // --import-from CUE: start importing that file straight away (for
  // scripts and testing the first-run flow).
  if (const std::string cue = arg_value(argc, argv, "--import-from"); !cue.empty()) {
    if (!importer) importer = std::make_unique<ImportScreen>(game != nullptr);
    begin_import(cue);
  } else if (first_run) {
    // Imported before, by another importer version: import again from the
    // same .cue straight away if it's still there (else the screen asks).
    CacheManifest old;
    std::error_code ec;
    if (read_manifest(user_cache, old) && !old.source.empty() && fs::is_regular_file(old.source, ec)) {
      SDL_Log("importing the disc again (importer version %d -> %d)", old.importer, IMPORTER_VERSION);
      begin_import(old.source);
    }
  }

  Framebuffer fb(start_w, SCREEN_H);
  SDL_Gamepad* pad = nullptr;
  bool running = true;

  // Fixed timestep: exactly 60 simulation ticks per second regardless of the
  // display's refresh rate. Rendering just shows the latest state.
  // (frame_pacer.h shares them out evenly; frame_times.h tells the debug
  // info where the time goes.)
  FramePacer pacer(TICKS_PER_SECOND);
  FrameTimes times;
  bool redraw = true;  // the picture must be made though no tick was run

  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_DROP_FILE:  // a .cue dropped on the window
          if (importer && importer->state() != ImportScreen::State::Importing && e.drop.data) begin_import(e.drop.data);
          break;
        case SDL_EVENT_TEXT_INPUT:
          if (game && !importer)
            for (const char* c = e.text.text; c && *c; ++c) game->type_text(*c);
          break;
        case SDL_EVENT_KEY_DOWN:
          if (e.key.repeat) break;
          if (e.key.scancode == SDL_SCANCODE_ESCAPE) running = false;
          if (e.key.scancode == SDL_SCANCODE_F11) {
            const bool fs_on = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
            SDL_SetWindowFullscreen(window, !fs_on);
          }
          if (!game || importer) break;
          if (text_input && e.key.scancode == SDL_SCANCODE_BACKSPACE) game->type_text('\b');
          if (e.key.scancode == SDL_SCANCODE_F1) game->set_debug_overlay(!game->debug_overlay());
          if (e.key.scancode == SDL_SCANCODE_F2) game->set_show_collision(!game->show_collision());
          if (e.key.scancode == SDL_SCANCODE_F5) game->restart_room();
          if (e.key.scancode == SDL_SCANCODE_F9) {  // the next aspect ratio
            aspect_choice = (aspect_choice + 1) % std::size(kAspects);
            game->set_aspect(kAspects[aspect_choice]);
          }
          // Room browser: PageUp/PageDown (or [ and ]) jump to the previous or
          // next room's spawn point, keeping the game's progress.
          if (have_world && (e.key.scancode == SDL_SCANCODE_PAGEDOWN || e.key.scancode == SDL_SCANCODE_RIGHTBRACKET))
            game->jump_to_room(game->room_index() + 1);
          if (have_world && (e.key.scancode == SDL_SCANCODE_PAGEUP || e.key.scancode == SDL_SCANCODE_LEFTBRACKET))
            game->jump_to_room(game->room_index() - 1);
          break;
        case SDL_EVENT_FINGER_DOWN:
#if defined(SDL_PLATFORM_IOS)
          // No Enter key on iOS: tapping the import screen anywhere but on a
          // control asks for the disc.
          if (importer && touch_w > 0 &&
              (importer->state() == ImportScreen::State::Welcome || importer->state() == ImportScreen::State::Failed) &&
              (pad || !touch.on_control(e.tfinger.x * touch_w, e.tfinger.y * touch_h)))
            tapped = true;
          [[fallthrough]];
#endif
        case SDL_EVENT_FINGER_MOTION:
          // Touch only, the title screen: a tap anywhere starts (its
          // controls are hidden there).
          if (e.type == SDL_EVENT_FINGER_DOWN && touch_mode && !pad && !importer && game && game->on_title_screen())
            title_tap = true;
          if (touch_mode && touch_w > 0)
            touch.touch(int64_t(e.tfinger.fingerID), e.tfinger.x * touch_w, e.tfinger.y * touch_h);
          break;
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
          if (touch_mode) touch.lift(int64_t(e.tfinger.fingerID));
          break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
          if (e.window.windowID == SDL_GetWindowID(window)) touch_dirty = true;
          break;
        case SDL_EVENT_WILL_ENTER_BACKGROUND:  // the app goes away: let go, and hush
          touch.lift_all();
          if (audio_stream) SDL_PauseAudioStreamDevice(audio_stream);
#if defined(SDL_PLATFORM_IOS)
          app_active = false;
#endif
          break;
        case SDL_EVENT_DID_ENTER_FOREGROUND:
#if defined(SDL_PLATFORM_IOS)
          app_active = true;
          phone_redraw.force();
#endif
          if (audio_stream) SDL_ResumeAudioStreamDevice(audio_stream);
          break;
        case SDL_EVENT_GAMEPAD_ADDED:
          if (!pad) pad = SDL_OpenGamepad(e.gdevice.which);
          break;
        case SDL_EVENT_GAMEPAD_REMOVED:
          if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) { SDL_CloseGamepad(pad); pad = nullptr; }
          break;
        default: break;
      }
    }

#if defined(SDL_PLATFORM_IOS)
    // The big screen comes and goes. A window is closed here, before anything
    // more is drawn, and opened only while the app is in front.
    outside = ios::external_display();
    switch (display_out.next({outside.screen, outside.display != 0, app_active}, SDL_GetTicksNS())) {
      case DisplayOut::Step::Open: {
        const bool ok = big.open(outside);
        display_out.opened(ok, SDL_GetTicksNS());
        ios::keep_keys(window);
        if (!ok) break;
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");  // (whichever window has the keys)
        int w = 0, h = 0;
        big.size(w, h);
        SDL_Log("external display: %d x %d", w, h);
        phone_redraw.force();
        touch_dirty = redraw = true;
        pacer = FramePacer(TICKS_PER_SECOND);  // another screen's rate, and the wait to open it is let go
        break;
      }
      case DisplayOut::Step::Close:
        SDL_Log("external display: gone");
        big.close();
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0");
        ios::keep_keys(window);
        touch_dirty = redraw = true;
        pacer = FramePacer(TICKS_PER_SECOND);
        break;
      default: break;
    }
    const bool on_big = display_out.on();
#endif

    const Uint64 now = SDL_GetTicksNS();
    const int ticks = pacer.ticks(now);
    times.begin(now, ticks);
    const bool stepped = ticks > 0;
    for (int tick = 0; tick < ticks; ++tick) {
      if (importer) {  // the import screen instead of the game
        if (text_input) { SDL_StopTextInput(window); text_input = false; }
        {
          std::lock_guard<std::mutex> hold(choice.lock);
          if (choice.ready) {
            choice.ready = false;
            if (!choice.path.empty()) begin_import(choice.path);
            else if (!choice.error.empty()) importer->failed(choice.error);
            else importer->cancelled();
          }
        }
        check_import();
        if (!importer) continue;  // the import finished: the title screen is next
        uint16_t touch_held = touch_mode && !pad ? touch.held() : 0;
#if defined(SDL_PLATFORM_IOS)
        importer->set_touch(true);
        if (tapped) touch_held |= BTN_START;  // a tap is Start for one frame
        tapped = false;
#endif
        switch (importer->step(read_input(pad) | touch_held)) {
          case ImportScreen::Action::ChooseFile: {
#if defined(SDL_PLATFORM_IOS)
            // The system's document picker: the player selects the .cue with
            // its .bin files, from anywhere Files reaches (ios_device.mm).
            importer->choosing();
            ios::pick_disc(window, disc_picked, &choice);
#else
            importer->choosing();
            static const SDL_DialogFileFilter kCue[] = {{"Disc image (.cue)", "cue"}};
            SDL_ShowOpenFileDialog(file_chosen, &choice, window, kCue, 1, nullptr, false);
#endif
            break;
          }
          case ImportScreen::Action::Back:
            importer.reset();
            if (!game) start_game();
            break;
          case ImportScreen::Action::PlayStandins:
            importer.reset();
            standins = true;
            start_game();
            break;
          default: break;
        }
        continue;
      }
      if (!game) continue;
      // Typing a name: the keyboard's letters type (SDL's text input).
      const bool typing = game->front_end_active() && game->front_end()->screen() == FrontEnd::Screen::Name;
      if (typing != text_input) {
        if (typing) SDL_StartTextInput(window); else SDL_StopTextInput(window);
        text_input = typing;
      }
      game->set_tap_to_start(touch_mode && !pad);
      const bool title = game->on_title_screen();
      if (was_title && !title) touch.lift_all();  // the starting tap presses nothing on the next screen
      was_title = title;
      uint16_t touch_held = touch_mode && !pad && !title ? touch.held() : 0;
      if (title_tap) touch_held |= BTN_START;  // a tap is Start for one frame
      title_tap = false;
      const uint32_t rooms_before = game->room_changes();
      game->step(InputFrame{read_input(pad, typing), touch_held});
      times.at(game->front_end_active() ? std::string("MENU") : game->room().id, game->room_changes() != rooms_before);
      times.mark(FrameTimes::GAME, SDL_GetTicksNS());
      const std::vector<int> sounds = game->take_sound_events_with_levels();
      if (audio_stream && !sounds.empty()) {
        std::lock_guard<std::mutex> hold(audio->lock);
        for (int s : sounds) {
          const int volume = (s >> 16) & 0xFF, pan = ((s >> 24) & 0xFF) ? ((s >> 24) & 0xFF) - 9 : 0;
          audio->mixer.play(audio->library, s & 0xFFFF, game->sound_stage(), volume ? volume : 127, pan);
        }
      }
      // The music (song_feed.h) and how loud it is, set as one: the volume of
      // what comes next is never heard on what was playing.
      if (audio_stream) {
        Audio& a = *audio;
        std::lock_guard<std::mutex> hold(a.lock);
        a.songs.update(a.mixer, game->music_id());
        // The pause menu holds the music; its Mono setting mixes both sides.
        a.mixer.play_sequence(a.library, game->tune_id());
        a.mixer.music_paused = game->music_held();
        a.mixer.music_gain = float(game->music_volume()) / 128.0f;
        a.mixer.sfx_gain = float(game->sound_volume()) / 128.0f;
        a.mixer.mono = game->menu().settings.mono;
      }
      times.mark(FrameTimes::SOUND, SDL_GetTicksNS());
    }

    bool fill = false;  // "fit to screen": no whole-number scaling, the picture fills its space
    if (importer || !game) {
      redraw = true;  // (the game's first picture after it)
      const int w = game ? game->view_width() : start_w;
      if (fb.width() != w) fb.resize(w, SCREEN_H);
      if (importer) importer->render(fb);
      else fb.clear(0);
    } else {
      if (game->room_changes() != shown_changes) {
        shown_changes = game->room_changes();
        const std::string title = game->front_end_active() ? std::string("Requiem") : "Requiem - " + game->room().name;
        SDL_SetWindowTitle(window, title.c_str());
      }
      // "Fit to screen" (the options): the picture takes the window's shape
      // (with touch controls, the space they leave it).
      fill = game->front_settings().shape == FrontSettings::Fit;
#if defined(SDL_PLATFORM_IOS)
      int big_w = 0, big_h = 0;
      if (on_big) {
        if (big.size(big_w, big_h)) game->set_screen_shape(double(big_w) / big_h);
      } else
#endif
      if (touch_mode) {
        if (!touch_dirty) game->set_screen_shape(touch.area_shape());
      } else {
        int ow = 0, oh = 0;
        SDL_GetWindowSizeInPixels(window, &ow, &oh);
        if (ow > 0 && oh > 0) game->set_screen_shape(double(ow) / oh);
      }
      // Only after a tick: a 120 Hz screen shows each picture twice.
      if (stepped || redraw) {
        std::vector<std::string> report;
        if (game->debug_overlay()) {
          report = times.lines();
#if defined(SDL_PLATFORM_IOS)
          if (outside.screen) {
            const SDL_DisplayMode* mode = outside.display ? SDL_GetDesktopDisplayMode(outside.display) : nullptr;
            char line[96];
            if (on_big) SDL_snprintf(line, sizeof line, "SECOND SCREEN %dX%d %.0f HZ", big_w, big_h, mode ? mode->refresh_rate : 0.0f);
            else SDL_snprintf(line, sizeof line, "SECOND SCREEN NOT USED: %s", display_out.failed() ? "NO WINDOW" : outside.display ? "WAITING" : "NOT LISTED");
            report.push_back(line);
          }
#endif
        }
        game->set_frame_report(std::move(report));
        times.mark(FrameTimes::SCREEN, SDL_GetTicksNS());
        game->render(fb);  // sizes fb to the game's picture
        times.mark(FrameTimes::DRAW, SDL_GetTicksNS());
      }
      redraw = false;
    }
#if defined(SDL_PLATFORM_IOS)
    // The import asks for the phone's own file picker, so it shows on both.
    const bool phone_picture = !on_big || importer || !game;
#endif
    // The picture's place in `area`, as large as fits in its shape (the
    // front end's wider screens shown at the view's shape, as the
    // original's 512- and 384-wide modes are on a television); a whole
    // number of times its size when that fills most of it, unless filling.
    int out_w = 0, out_h = 0;
    SDL_GetCurrentRenderOutputSize(renderer, &out_w, &out_h);
    TouchRect area{0, 0, float(out_w), float(out_h)};
    const double shape = (game && !importer && game->squeezed()) ? double(game->view_width()) / SCREEN_H
                                                                         : double(fb.width()) / fb.height();
    // What a phone's corners and camera (or a television's edges) hide of the
    // game's picture, for what is in its top corners. (Not while the menus'
    // other sizes show.)
    auto tell_margins = [&](const SDL_FRect& at, const TouchRect& safe) {
      if (!game || importer || game->squeezed() || fb.width() != game->view_width() || fb.height() != SCREEN_H) return;
      game->set_safe_margins(safe_margins({at.x, at.y, at.w, at.h}, safe));
    };
    auto place = [&](const TouchRect& r) {
      float h = r.h, w = float(h * shape);
      if (w > r.w) { w = r.w; h = float(w / shape); }
      const float k = h / fb.height();
      if (!fill && std::floor(k) >= 1 && std::floor(k) >= k * 0.85f) { h = fb.height() * std::floor(k); w = float(h * shape); }
      const SDL_FRect at{std::round(r.x + (r.w - w) / 2), std::round(r.y + (r.h - h) / 2), std::round(w), std::round(h)};
      float density = SDL_GetWindowPixelDensity(window);
      if (density <= 0) density = 1;
      SDL_Rect s{};
      TouchRect safe{0, 0, float(out_w), float(out_h)};
      if (SDL_GetWindowSafeArea(window, &s) && s.w > 0) safe = {s.x * density, s.y * density, s.w * density, s.h * density};
      tell_margins(at, safe);
      return at;
    };
    const bool title = game && !importer && game->on_title_screen();  // a tap starts: no controls
    if (touch_mode) {
      const int view_w = (game && !importer) ? game->view_width() : fb.width();
#if defined(SDL_PLATFORM_IOS)
      if (!(ios::fold(window) == last_fold)) touch_dirty = true;
#endif
      const bool swap = game && !importer && !game->front_end_active() && game->relics().twin_emblem;
      if (touch_dirty || view_w != touch_view_w || swap != touch.swap()) {
        touch.set_swap(swap);
        layout_touch(view_w);
      }
    }
    auto draw_controls = [&] {
      if (!(touch_pictures() || touch.still_fits(touch_drawn)) || pad || !touch_tex || title) return;
      SDL_RenderTexture(renderer, touch_tex, nullptr, nullptr);
      for (const TouchControls::Press& pr : touch.pressed())
        if (const auto sp = touch_sprites.find(uint32_t(pr.control) << 16 | pr.state); sp != touch_sprites.end() && sp->second.tex)
          SDL_RenderTexture(renderer, sp->second.tex, nullptr, &sp->second.at);
    };
#if defined(SDL_PLATFORM_IOS)
    if (!phone_picture) {
      // The game is on the big screen: here only the controls and a line of
      // text, drawn when they change (display_out.h: PhoneRedraw).
      const int note = title && !pad ? 1 : 0;
      if (!note_tex[note]) {
        const char* text = note ? "TAP TO START" : "PLAYING ON THE SECOND SCREEN";
        Framebuffer p(text_width(text), 7);
        p.clear(0);
        draw_text(p, 0, 1, text, 0xFFA89878u);
        note_tex[note] = keep_picture(p);
        if (note_tex[note]) SDL_SetTextureScaleMode(note_tex[note], SDL_SCALEMODE_NEAREST);
      }
      float tw = 0, th = 0;
      if (note_tex[note]) SDL_GetTextureSize(note_tex[note], &tw, &th);
      const TouchRect tp = touch.picture();
      const float k = std::max(1.0f, std::floor(std::min(tp.w * 0.45f / std::max(tw, 1.0f), tp.h * 0.05f / std::max(th, 1.0f))));
      PhoneFace face;
      face.w = out_w;
      face.h = out_h;
      face.controls = (touch_pictures() || touch.still_fits(touch_drawn)) && !pad && !title ? touch_drawn : -1;
      face.note = note;
      face.at = {std::round(tp.x + (tp.w - tw * k) / 2), std::round(tp.y + tp.h * 0.4f), tw * k, th * k};
      if (face.controls >= 0)
        for (const TouchControls::Press& pr : touch.pressed()) face.pressed.push_back(uint32_t(pr.control) << 16 | pr.state);
      const bool visible = app_active && !(SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN));
      if (phone_redraw.wants(face, visible, SDL_GetTicksNS())) {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        draw_controls();
        const SDL_FRect at{face.at.x, face.at.y, face.at.w, face.at.h};
        if (note_tex[note]) SDL_RenderTexture(renderer, note_tex[note], nullptr, &at);
        SDL_RenderPresent(renderer);
      }
      times.mark(FrameTimes::TOUCH, SDL_GetTicksNS());
    } else
#endif
    {
#if defined(SDL_PLATFORM_IOS)
      phone_redraw.force();  // (whatever it showed is painted over)
#endif
      canvas.take(fb);
      SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
      SDL_RenderClear(renderer);
      if (touch_mode) {
        // Fitting the screen, the picture may fill all of it (the controls
        // lie over it); else the space the controls leave it.
        const TouchRect tp = touch.picture();
        if (fill && touch.mode() == TouchControls::Mode::Wide) area = {0, 0, float(out_w), float(out_h)};
        else area = {tp.x, tp.y, tp.w, tp.h};
        canvas.present(place(area));
        times.mark(FrameTimes::SCREEN, SDL_GetTicksNS());
        draw_controls();
        times.mark(FrameTimes::TOUCH, SDL_GetTicksNS());
      } else {
        canvas.present(place(area));
      }
      times.mark(FrameTimes::SCREEN, SDL_GetTicksNS());
      SDL_RenderPresent(renderer);
      times.mark(FrameTimes::WAIT, SDL_GetTicksNS());
    }
#if defined(SDL_PLATFORM_IOS)
    // The big screen: the picture as large as it goes, whatever the scale. It
    // is this window's pictures that the loop waits for.
    if (int w = 0, h = 0; on_big && big.size(w, h)) {
      big.canvas.take(fb);
      SDL_SetRenderDrawColor(big.canvas.renderer, 0, 0, 0, 255);
      SDL_RenderClear(big.canvas.renderer);
      const TouchRect r = place_on_display(float(w), float(h), shape, fb.height());
      const SDL_FRect at{r.x, r.y, r.w, r.h};
      tell_margins(at, big.seen(outside));
      big.canvas.present(at);
      times.mark(FrameTimes::SCREEN, SDL_GetTicksNS());
      SDL_RenderPresent(big.canvas.renderer);
      times.mark(FrameTimes::WAIT, SDL_GetTicksNS());
    }
#endif
    if (!stepped) SDL_Delay(1);  // if vsync is unavailable, don't spin a core
  }

#if defined(SDL_PLATFORM_IOS)
  big.close();
  for (SDL_Texture* t : note_tex)
    if (t) SDL_DestroyTexture(t);
#endif
  job.reset();  // an import still running finishes first
  stop_game();
  if (pad) SDL_CloseGamepad(pad);
  canvas.drop();
  if (touch_tex) SDL_DestroyTexture(touch_tex);
  drop_touch_sprites();
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
