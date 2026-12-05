// SDL3 frontend: window, input, fixed 60 Hz timestep, framebuffer display.
// Everything game-related lives in requiem_core; this file only shuttles
// input in and pixels out.
//
// Starts at the title screen and file menu (core front_end.h); --skip-menu
// goes straight into the game. Saves and settings live in SDL's per-user
// folder for the app ("saves" inside it), or --saves DIR.
//
// Keyboard: arrows/WASD move, Z/Space jump, X attack, C/Shift backdash, V bat, B mist, N wolf, Enter start,
//           F1 debug overlay, F5 reset, F9 aspect ratio (16:9, 16:10, 21:9, 4:3, original),
//           F11 fullscreen, Esc quit.
// Gamepad:  d-pad/left stick move, South (A/Cross) jump, West (X/Square) attack,
//           North (Y/Triangle) backdash, R1 bat, L1 mist, R2 wolf.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iterator>
#include <filesystem>
#include <future>
#include <mutex>
#include <vector>
#include <string>

#include "requiem/game.h"
#include "requiem/sound.h"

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
// "disc-cache" in the app's per-user folder, else (developer builds only)
// the folder CMake's REQUIEM_DEV_DISC_CACHE names. Mods are --mods DIR, else
// "mods" in the per-user folder. --rooms DIR loads a plain folder of .room
// files instead (a developer tool for converter output). --standins loads no
// pictures at all, so everything draws as its stand-in.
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
  if (const std::string u = user_dir(); !u.empty() && fs::is_directory(fs::path(u) / "disc-cache", ec))
    return (fs::path(u) / "disc-cache").string();
#ifdef REQUIEM_DEV_DISC_CACHE
  return REQUIEM_DEV_DISC_CACHE;
#else
  return {};
#endif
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
  int music_id = -1;  // what the game last asked for
  rq::Mixer mixer;
  // Songs load on a worker thread so the game never waits on the disk: the
  // old song keeps playing until the new one is ready (a few frames).
  struct LoadedSong { int id = 0; bool ok = false, loops = false; rq::MusicTrack first, loop; };
  std::future<LoadedSong> loading;
  int loading_id = -1;
  std::mutex lock;
  std::vector<int16_t> buffer;
};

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

int main(int argc, char** argv) {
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
  if (!SDL_CreateWindowAndRenderer("Requiem", start_w * 3, SCREEN_H * 3, SDL_WINDOW_RESIZABLE,
                                   &window, &renderer)) {
    SDL_Log("window creation failed: %s", SDL_GetError());
    return 1;
  }
  SDL_SetRenderVSync(renderer, 1);
  SDL_Texture* screen = nullptr;
  int screen_w = 0, logical_w = 0;
  // The texture is the picture's size; the window shows it at the game's
  // view size (the front end's wider screens are squeezed into the same
  // shape, as the original's 512- and 384-wide modes are on a television).
  auto fit_screen = [&](int w, int view_w) {
    if (!screen || w != screen_w) {
      if (screen) SDL_DestroyTexture(screen);
      screen = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, SCREEN_H);
      SDL_SetTextureScaleMode(screen, SDL_SCALEMODE_NEAREST);
      screen_w = w;
    }
    if (view_w != logical_w) {
      SDL_SetRenderLogicalPresentation(renderer, view_w, SCREEN_H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
      logical_w = view_w;
    }
  };
  fit_screen(start_w, start_w);

  const std::string content = find_content_dir(argc, argv);
  Game game;
  game.set_view_width(start_w);
  game.set_standins(has_flag(argc, argv, "--standins"));  // no pictures: check the game plays on stand-ins
  size_t aspect_choice = 0;
  for (size_t i = 0; i < std::size(kAspects); ++i)
    if (view_width_for(kAspects[i]) == start_w) aspect_choice = i;
  std::string err;
  bool have_world = false;
  const std::string rooms_dir = arg_value(argc, argv, "--rooms");
  if (!rooms_dir.empty()) {  // developer tool: a plain folder of converted rooms
    const int n = game.load_world_dir(rooms_dir, err);
    if (n > 0) { have_world = true; SDL_Log("loaded %d rooms from %s", n, rooms_dir.c_str()); }
    else SDL_Log("could not load rooms (%s)", err.c_str());
  }
  if (!have_world) {
    const std::string disc_cache = find_disc_cache(argc, argv);
    const std::vector<std::string> layers =
        existing_layer_dirs(make_asset_layers(content, disc_cache, find_mods_dir(argc, argv)));
    if (disc_cache.empty()) SDL_Log("no disc cache: running on stand-ins");
    if (!layers.empty()) {
      const int n = game.load_packs(layers, err);
      if (n > 0) {
        have_world = true;
        std::string names;
        for (const std::string& id : game.loaded_packs()) names += (names.empty() ? "" : ", ") + id;
        SDL_Log("loaded %d rooms from packs: %s", n, names.c_str());
      } else {
        SDL_Log("could not load packs (%s)", err.c_str());
      }
    }
  }
  if (!have_world && !game.load_room((fs::path(content) / "rooms" / "test_hall.txt").string(), err))
    SDL_Log("could not load room (%s); using built-in empty room", err.c_str());
  uint32_t shown_changes = ~0u;

  // Sound effects and music from the packs ("sounds" and "music"; your
  // disc's come from the importer). Without them the game is silent.
  Audio audio;
  SDL_AudioStream* audio_stream = nullptr;
  const PackMedia& media = game.pack_media();
  if (!media.sounds.empty() || !media.music.empty()) {
    const std::string& audio_dir = media.sounds;
    std::string sound_err;
    const std::string& music_dir = media.music;
    std::string music_err;
    if (!music_dir.empty() && load_music_library(music_dir, audio.music, music_err))
      SDL_Log("music: %zu songs and lines from %s", audio.music.entries.size(), music_dir.c_str());
    else
      SDL_Log("no music (%s)", music_err.c_str());
    if ((!audio_dir.empty() && load_sound_library(audio_dir, audio.library, sound_err)) || !audio.music.empty()) {
      SDL_AudioSpec spec;
      spec.format = SDL_AUDIO_S16;
      spec.channels = 2;
      spec.freq = 44100;
      audio_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed_audio, &audio);
      if (audio_stream) {
        SDL_ResumeAudioStreamDevice(audio_stream);
        SDL_Log("sound: %zu effects, %zu banks from %s", audio.library.effects.size(), audio.library.banks.size(),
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
    if (const std::string& menu_file = game.pack_media().menu; !menu_file.empty()) {
      std::string menu_err;
      if (!game.load_menu_graphics(menu_file, menu_err)) SDL_Log("no menu pictures (%s)", menu_err.c_str());
    }
    const std::string saves = find_saves_dir(argc, argv);
    SDL_Log("saves: %s", saves.c_str());
    game.open_front_end(saves, uint32_t(SDL_GetTicksNS()) | 1u);
  }
  bool text_input = false;

  Framebuffer fb(game.view_width(), SCREEN_H);
  SDL_Gamepad* pad = nullptr;
  bool running = true;

  // Fixed timestep: exactly 60 simulation ticks per second regardless of the
  // display's refresh rate. Rendering just shows the latest state.
  const Uint64 tick_ns = 1000000000ull / TICKS_PER_SECOND;
  Uint64 last = SDL_GetTicksNS();
  Uint64 accumulator = 0;

  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_TEXT_INPUT:
          for (const char* c = e.text.text; c && *c; ++c) game.type_text(*c);
          break;
        case SDL_EVENT_KEY_DOWN:
          if (e.key.repeat) break;
          if (e.key.scancode == SDL_SCANCODE_ESCAPE) running = false;
          if (text_input && e.key.scancode == SDL_SCANCODE_BACKSPACE) game.type_text('\b');
          if (e.key.scancode == SDL_SCANCODE_F1) game.set_debug_overlay(!game.debug_overlay());
          if (e.key.scancode == SDL_SCANCODE_F2) game.set_show_collision(!game.show_collision());
          if (e.key.scancode == SDL_SCANCODE_F5) game.reset();
          if (e.key.scancode == SDL_SCANCODE_F9) {  // the next aspect ratio
            aspect_choice = (aspect_choice + 1) % std::size(kAspects);
            game.set_aspect(kAspects[aspect_choice]);
          }
          // Room browser: PageUp/PageDown (or [ and ]) jump to the previous or
          // next room's spawn point.
          if (have_world && (e.key.scancode == SDL_SCANCODE_PAGEDOWN || e.key.scancode == SDL_SCANCODE_RIGHTBRACKET))
            game.enter_room(game.room_index() + 1);
          if (have_world && (e.key.scancode == SDL_SCANCODE_PAGEUP || e.key.scancode == SDL_SCANCODE_LEFTBRACKET))
            game.enter_room(game.room_index() - 1);
          if (e.key.scancode == SDL_SCANCODE_F11) {
            const bool fs_on = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
            SDL_SetWindowFullscreen(window, !fs_on);
          }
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

    const Uint64 now = SDL_GetTicksNS();
    accumulator += now - last;
    last = now;
    if (accumulator > tick_ns * 5) accumulator = tick_ns * 5;  // don't spiral after a stall

    bool stepped = false;
    while (accumulator >= tick_ns) {
      // Typing a name: the keyboard's letters type (SDL's text input).
      const bool typing = game.front_end_active() && game.front_end()->screen() == FrontEnd::Screen::Name;
      if (typing != text_input) {
        if (typing) SDL_StartTextInput(window); else SDL_StopTextInput(window);
        text_input = typing;
      }
      game.step(InputFrame{read_input(pad, typing)});
      const std::vector<int> sounds = game.take_sound_events_with_levels();
      if (audio_stream && !sounds.empty()) {
        std::lock_guard<std::mutex> hold(audio.lock);
        for (int s : sounds) {
          const int volume = (s >> 16) & 0xFF, pan = ((s >> 24) & 0xFF) ? ((s >> 24) & 0xFF) - 9 : 0;
          audio.mixer.play(audio.library, s & 0xFFFF, game.room().stage, volume ? volume : 127, pan);
        }
      }
      // Music: when the game asks for another song, load it in the background
      // and hand it to the mixer once it's read.
      if (audio_stream) {
        if (game.music_id() != audio.music_id) audio.music_id = game.music_id();
        if (audio.loading.valid() &&
            audio.loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
          Audio::LoadedSong song = audio.loading.get();
          if (song.id == audio.music_id) {
            std::lock_guard<std::mutex> hold(audio.lock);
            audio.mixer.set_music(song.ok ? std::move(song.first) : rq::MusicTrack{}, std::move(song.loop), song.loops);
          }
        }
        if (!audio.loading.valid() && audio.loading_id != audio.music_id) {
          audio.loading_id = audio.music_id;
          const rq::MusicLibrary* lib = &audio.music;
          audio.loading = std::async(std::launch::async, [lib, id = audio.music_id]() {
            Audio::LoadedSong song;
            song.id = id;
            song.ok = id && load_music(*lib, id, song.first, song.loop);
            song.loops = song.ok && song.loop.pcm.empty() && lib->entries.count(id - 0x300) &&
                         lib->entries.at(id - 0x300).then == 0;
            return song;
          });
        }
      }
      if (audio_stream) {
        // The pause menu holds the music; its Mono setting mixes both sides.
        std::lock_guard<std::mutex> hold(audio.lock);
        audio.mixer.music_paused = game.paused();
        audio.mixer.music_gain = float(game.music_volume()) / 128.0f;
        audio.mixer.sfx_gain = float(game.sound_volume()) / 128.0f;
        audio.mixer.mono = game.menu().settings.mono;
      }
      accumulator -= tick_ns;
      stepped = true;
    }

    if (game.room_changes() != shown_changes) {
      shown_changes = game.room_changes();
      const std::string title = game.front_end_active() ? std::string("Requiem") : "Requiem - " + game.room().name;
      SDL_SetWindowTitle(window, title.c_str());
    }
    game.render(fb);  // sizes fb to the game's picture
    fit_screen(fb.width(), game.view_width());
    SDL_UpdateTexture(screen, nullptr, fb.data(), fb.pitch_bytes());
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, screen, nullptr, nullptr);
    SDL_RenderPresent(renderer);
    if (!stepped) SDL_Delay(1);  // if vsync is unavailable, don't spin a core
  }

  if (audio_stream) SDL_DestroyAudioStream(audio_stream);
  if (pad) SDL_CloseGamepad(pad);
  SDL_DestroyTexture(screen);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
