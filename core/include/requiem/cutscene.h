#pragma once
// The original's cutscene scripts: the dialogue box, its portraits and
// speaker names, the text typed out at the script's own pace, the voice
// lines it cues, the flags it trades with the scene's actors, and the event
// timeline that brings those actors in. Our own implementation of the rules
// of the stages' EntityCutscene and their shared helpers (sotn-decomp:
// include/cutscene.h, src/st/cutscene_*.h, src/st/no3/cutscene.c), US
// release. The data comes from your disc (import_cutscene.cpp), so
// the same runner plays any stage's scripts once their tables are converted.
//
// The script is a byte stream: opcodes below 0x20, text from 0x20. One
// letter is typed each time the letter timer runs out (SET_SPEED frames
// apart, so a letter every speed + 1 frames); SET_WAIT pauses; WAIT_FOR_FLAG
// and SET_FLAG hand control to and from the actors (bit numbers of the
// shared flags word, the original's g_CutsceneFlags).
//
// The box (SET_POS): 72 dark red rows sweep in from the right, each at its
// own speed from the disc's table (speeds in 1/16 px, 2 faster each frame),
// then the panel fades from red to its blue (a half-blended G4 over a
// subtracting grey TILE one pixel larger). Portraits (48x72, 8-bit) open
// from their centre over 6 frames and close the same way; the speaker's
// name is drawn in the menu font. Text lines are 12 px apart, four in view;
// a fifth scrolls the rest up 2 px a frame (ScaleCutsceneAvatar). CLOSE
// folds the grey panel in from the right over 12 frames and lifts the blue
// one over the next 12.
//
// Voice: sound IDs from 0x300 are streamed lines (the soundtrack's table).
// The original has one stream, so a line takes over the music channel:
// Game::music_id() reports it while it lasts. WAIT_FOR_SOUND waits until
// the line has started (the CD's seek), op 11 until it has finished.
//
// Text: the US release spells words in ASCII (letters, digits and
// punctuation, one byte each; a high-bit byte would start a two-byte code),
// turns each into its full-width Shift-JIS code and draws the BIOS's glyph for it, trimmed to
// its inked width (BlitChar): proportional, 2 px steps, a space 6 px. With
// the BIOS font converted (dialogue_font) we draw those glyphs; without it,
// the menu font's 8x8 letters stand in.
//
// Start skips the rest (CutsceneSkip): the box goes, the waits and sounds
// are passed over, the flags still run so the actors finish their parts.
//
// The compact box (the Underground Caverns' Ferryman, CutsceneData::style
// 1; src/st/no4/cutscene.c): no sweep and no scrolling. SET_POS opens a
// blue panel shading to black down its 72 rows (a half-blended G4) after a
// subtracting grey TILE widens across it for 12 frames; the panel then
// grows 6 px a frame for 12. Lines sit at x 56, 12 px apart, three of them;
// the menu font's letters are copied whole, 8 px apart, from 8 px in. Each
// line break ends the frame.
//
// The open box (the endings' talk on the cliff, CutsceneData::style 2;
// src/st/sel/cutscene.c): it opens as the compact one does, but the grey tile
// stays under the panel; the letters are the menu font's, copied whole as
// there; portraits, names, places and the scrolling fifth line are as in the
// swept box. Start doesn't skip it.
//
// TODO(verify): the CD seek before a line starts (kVoiceSeekFrames, 0 here);
// what SET_UNK_92 (sound 0x92, sent as the scene opens) does to the stream
// (stops the music here); the name's letter spacing (kNameGap, kNameSpace);
// how many of the glyph's rows the US build keeps (import_cutscene.cpp picks
// the 12 that hold the letters); the glyph advance (BlitChar's rule here).
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "requiem/sprites.h"

namespace rq {

// A stage's scripts and tables (import_cutscene.cpp: <stage>_cutscene.bin).
struct CutsceneData {
  struct Segment { uint32_t addr = 0; std::vector<uint8_t> bytes; };
  struct Speaker { int portrait_palette = 0, text_palette = 0x1A1; std::vector<uint8_t> name; };
  struct Line { int frames = 0, volume = 127; };
  std::vector<Segment> segments;             // the scripts and event lists, at their original addresses
  std::vector<uint32_t> scripts;             // where each script starts
  std::map<uint32_t, int> portrait_frames;   // portrait picture by its address (frame of <stage>_portraits)
  std::vector<Speaker> speakers;
  std::vector<int> sweep;                    // the box's rows' starting speeds (1/16 px a frame)
  std::map<int, Line> lines;                 // spoken lines by sound ID
  // The scene's actors' animations, (frames to hold, picture) pairs with
  // their end pair, as the stage's overlay has them (RQCS 2; empty in 1).
  std::vector<std::vector<uint8_t>> anims;
  // The variables the scripts' switches read, by name (RQCS 3): where each
  // lives in the stage, so the game can give the runner its value.
  std::map<std::string, uint32_t> vars;
  // How the box looks (RQCS 4): 0 the swept red box, 1 the compact one, 2 the open one.
  int style = 0;
  bool empty() const { return scripts.empty(); }
  // The byte at an original address (0 outside every segment).
  int byte(uint32_t addr) const;
};
bool load_cutscene_data(const std::string& path, CutsceneData& out, std::string& error);

// An actor the event timeline brings in: its entity ID in the stage and
// where (screen pixels, as the original's entities keep them).
struct CutsceneSpawn { int slot = 0, id = 0, x = 0, y = 0; };

struct Dialogue {
  static constexpr int kVoiceSeekFrames = 0;  // TODO(verify): see above
  static constexpr int kNameX = 0x38, kNameGap = 8, kNameSpace = 4;
  static constexpr int kLineW = 192, kLineH = 12, kLines = 5;
  static constexpr int kBoxRows = 72;
  static constexpr int SOUND_STOP_STREAM = 0x92;  // SET_UNK_92
  static constexpr int SOUND_FADE_STREAM = 0x91;  // the same, fading faster (the dream's last talk)
  // The Alchemy Laboratory's script: SET_UNK_10 as it opens and
  // SET_XA_PLAYBACK as it ends. TODO(verify): taken here as the stage's
  // music paused for the spoken lines, then given back.
  static constexpr int SOUND_PAUSE_STREAM = 0x10, SOUND_RESUME_STREAM = 0x11;

  // A text line: its pixels (colour indices), where it is and how much of
  // it shows (rows from `cut`, `rows` of them).
  struct Strip {
    std::array<uint8_t, kLineW * kLineH> px{};
    int y = 0, cut = 0, rows = kLineH;
    bool shown = false;
  };

  bool active = false;
  int step = 0, step_s = 0, timer = 0;
  uint32_t pc = 0;               // the script's next byte
  bool skip = false;
  bool box_opened = false;       // Start skips nothing before a box has opened (the actors aren't in their places)
  // The event timeline.
  bool has_events = false;
  uint32_t ev = 0;
  int ev_timer = 0;
  // Text.
  int start_x = 0, start_y = 0, next_line_y = 0, next_char_x = 0, line = 0;
  bool scrolled = false;         // the box has filled: new lines scroll in
  int char_timer = 0, speed = 0;
  int text_palette = 0x1A1;
  bool menu_font = false;        // the BIOS font isn't converted: menu letters
  bool compact = false;          // the compact box (CutsceneData::style 1)
  bool open_box = false;         // the open box (CutsceneData::style 2)
  std::array<Strip, kLines> strips{};
  int anim_timer = 0;
  // Portrait and name.
  std::array<int, 2> slot_frame{};  // the two portrait slots' pictures
  int speaker = -1, portrait_frame = 0;
  bool mirror = false, portrait_shown = false, name_shown = false;
  int px0 = 0, px1 = 0, py0 = 0, py1 = 0;  // the portrait's quad
  // The box.
  int box = 0;                   // 0 none, 1 rows sweeping, 2 panel shown
  std::array<int, kBoxRows> row_x3{}, row_speed{};
  int panel_r = 0, panel_b = 0, tile_grey = 0, tile_w = 0, panel_h = 0;
  bool shaded = false;           // the panel shades from panel_b at its top to black (the compact box)
  // Sound: the line playing (a sound ID from 0x300) and frames left.
  int voice = 0, voice_left = 0, voice_wait = 0;
  bool stream_stopped = false;   // the music channel held silent
  int last_stream = 0;           // the last song or line the script put on (0: it stopped it)
  int missing_glyphs = 0;        // letters typed that the font has no picture for (diagnostics)
  std::vector<int> sfx;          // effects started this frame
  std::vector<CutsceneSpawn> spawns;  // actors brought in this frame
  std::map<uint32_t, int> vars;  // the switches' variables' values, by address (set by the game)

  // Starts script `index` of `data`. `menu_font_only`: no dialogue_font.
  void start(const CutsceneData& data, int index, bool menu_font_only);
  // One frame. `flags` is shared with the scene's actors; `skip_pressed`
  // is Start pressed this frame.
  void update(const CutsceneData& data, uint32_t& flags, bool skip_pressed);
  // What the platform should stream now (0: nothing; -1: no opinion).
  int stream() const { return voice_left > 0 ? voice : stream_stopped ? 0 : -1; }
  // Where the letters come from: a Shift-JIS code's glyph, `w` x `h`
  // colour indices (12x12 BIOS glyphs, values 0-4, or 8x8 menu letters), or
  // null. Set by the game; not part of the scene's state.
  struct Glyphs {
    virtual const uint8_t* glyph(int sjis, int& w, int& h) const = 0;
    // The menu font's letter for an ASCII character (the compact box).
    virtual const uint8_t* menu_glyph(int ascii, int& w, int& h) const { (void)ascii; (void)w; (void)h; return nullptr; }
    virtual ~Glyphs() = default;
  };
  const Glyphs* glyphs = nullptr;

 private:
  void run_events(const CutsceneData& data, uint32_t& flags);
  void run_script(const CutsceneData& data, uint32_t& flags);
  void new_line();
  void put_char(int sjis);
  void put_menu_char(int ascii);
  bool whole_letters() const { return compact || open_box; }
  void open_compact_box();
};

// The menu font's character for a Shift-JIS code (letters, digits and the
// punctuation the US text uses); 0 if none.
int sjis_to_ascii(int sjis);
// The US script's single-byte text (letters, digits, punctuation) as full-width Shift-JIS; 0 for any other byte.
int ascii_to_sjis(int ascii);
// A code's place in the BIOS font's non-kanji block (0x8140-0x84BE, 188
// codes a row, as Krom2RawAdd counts them); -1 outside it.
int sjis_font_index(int sjis);

// Letters from the converted sets: the BIOS glyphs (dialogue_font, frame =
// the code's place + 1) or, without them, the menu font (frame = character
// - 0x20).
struct SpriteGlyphs : Dialogue::Glyphs {
  const SpriteSet* font = nullptr;
  const SpriteSet* menu = nullptr;
  const uint8_t* glyph(int sjis, int& w, int& h) const override;
  const uint8_t* menu_glyph(int ascii, int& w, int& h) const override;
};

}  // namespace rq
