// The cutscene script runner and its data; see cutscene.h.
#include "requiem/cutscene.h"

#include <algorithm>
#include <fstream>

namespace rq {

namespace {

// Opcodes (include/cutscene.h).
enum : int {
  OP_END, OP_LINE_BREAK, OP_SET_SPEED, OP_SET_WAIT, OP_HIDE_DIALOG, OP_SET_PORTRAIT, OP_NEXT_DIALOG, OP_SET_POS,
  OP_CLOSE_DIALOG, OP_PLAY_SOUND, OP_WAIT_FOR_SOUND, OP_WAIT_SOUND_DONE, OP_SET_EVENTS, OP_NOP_13, OP_SWITCH,
  OP_JUMP, OP_WAIT_FOR_FLAG, OP_SET_FLAG, OP_STOP_EVENTS, OP_LOAD_PORTRAIT, OP_PLAY_SOUND_20, OP_RESET, OP_CLEAR_FLAG,
  OP_YIELD, OP_WAIT_FOR_FLAG_RESET,
};
constexpr uint32_t SCRIPT_BASE = 0x80100000;
// The compact box: the pen's start in a line and the letter pace a new
// speaker starts with (CutsceneUnk1's US values).
constexpr int kCompactPen = 8, kCompactSpeed = 8;

// Addresses and sound IDs as the script packs them (script_word, script_half):
// bytes that overlap the next by a nibble.
uint32_t word20(const CutsceneData& d, uint32_t a) {
  return SCRIPT_BASE + (uint32_t(d.byte(a)) << 12 | (uint32_t(d.byte(a + 1)) << 8 & 0xF00) |
                        (uint32_t(d.byte(a + 2)) << 4 & 0xF0) | (uint32_t(d.byte(a + 3)) & 0xF));
}
int half12(const CutsceneData& d, uint32_t a) { return d.byte(a) << 4 | (d.byte(a + 1) & 0xF); }

template <class T> bool rd(std::ifstream& f, T& v) { return bool(f.read(reinterpret_cast<char*>(&v), sizeof v)); }

}  // namespace

int CutsceneData::byte(uint32_t addr) const {
  for (const Segment& s : segments)
    if (addr >= s.addr && addr - s.addr < s.bytes.size()) return s.bytes[addr - s.addr];
  return 0;
}

bool load_cutscene_data(const std::string& path, CutsceneData& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "can't open " + path; return false; }
  char magic[4];
  uint32_t version = 0, n = 0;
  if (!f.read(magic, 4) || std::string(magic, 4) != "RQCS" || !rd(f, version) || version < 1 || version > 4) {
    error = path + ": not a cutscene file (RQCS 1 to 4)";
    return false;
  }
  CutsceneData d;
  if (!rd(f, n)) return error = path + ": truncated", false;
  for (uint32_t i = 0; i < n; ++i) {
    CutsceneData::Segment s;
    uint32_t len = 0;
    if (!rd(f, s.addr) || !rd(f, len) || len > (1u << 20)) return error = path + ": bad segment", false;
    s.bytes.resize(len);
    if (!f.read(reinterpret_cast<char*>(s.bytes.data()), len)) return error = path + ": truncated", false;
    d.segments.push_back(std::move(s));
  }
  uint16_t m = 0;
  if (!rd(f, m)) return error = path + ": truncated", false;
  for (int i = 0; i < m; ++i) { uint32_t a = 0; rd(f, a); d.scripts.push_back(a); }
  if (!rd(f, m)) return error = path + ": truncated", false;
  for (int i = 0; i < m; ++i) {
    uint32_t a = 0; uint16_t fr = 0;
    rd(f, a); rd(f, fr);
    d.portrait_frames[a] = fr;
  }
  if (!rd(f, m)) return error = path + ": truncated", false;
  for (int i = 0; i < m; ++i) {
    uint16_t pp = 0, tp = 0; uint8_t len = 0;
    rd(f, pp); rd(f, tp); rd(f, len);
    CutsceneData::Speaker s;
    s.portrait_palette = pp;
    s.text_palette = tp;
    s.name.resize(len);
    f.read(reinterpret_cast<char*>(s.name.data()), len);
    d.speakers.push_back(std::move(s));
  }
  if (!rd(f, m)) return error = path + ": truncated", false;
  for (int i = 0; i < m; ++i) { uint16_t v = 0; rd(f, v); d.sweep.push_back(v); }
  if (!rd(f, m)) return error = path + ": truncated", false;
  for (int i = 0; i < m; ++i) {
    uint16_t id = 0, frames = 0; uint8_t vol = 0;
    rd(f, id); rd(f, frames); rd(f, vol);
    d.lines[id] = {frames, vol};
  }
  if (version >= 2) {
    if (!rd(f, m)) return error = path + ": truncated", false;
    for (int i = 0; i < m; ++i) {
      uint16_t len = 0;
      if (!rd(f, len) || len > 512) return error = path + ": bad animation", false;
      std::vector<uint8_t> a(len);
      f.read(reinterpret_cast<char*>(a.data()), len);
      d.anims.push_back(std::move(a));
    }
  }
  if (version >= 3) {
    if (!rd(f, m)) return error = path + ": truncated", false;
    for (int i = 0; i < m; ++i) {
      uint8_t len = 0;
      uint32_t a = 0;
      rd(f, len);
      std::string name(len, '\0');
      f.read(name.data(), len);
      rd(f, a);
      d.vars[name] = a;
    }
  }
  if (version >= 4) {
    uint8_t style = 0;
    rd(f, style);
    d.style = style;
  }
  if (!f) return error = path + ": truncated", false;
  out = std::move(d);
  return true;
}

int sjis_to_ascii(int c) {
  if (c >= 0x8260 && c <= 0x8279) return c - 0x821F;  // A-Z
  if (c >= 0x8281 && c <= 0x829A) return c - 0x8220;  // a-z
  if (c >= 0x824F && c <= 0x8258) return c - 0x821F;  // 0-9
  switch (c) {
    case 0x8140: return ' ';  case 0x8143: return ',';  case 0x8144: return '.';  case 0x8146: return ':';
    case 0x8147: return ';';  case 0x8148: return '?';  case 0x8149: return '!';  case 0x815E: return '/';
    case 0x8165: case 0x8166: return '\'';
    case 0x8167: case 0x8168: return '"';
    case 0x8169: return '(';  case 0x816A: return ')';  case 0x817B: return '+';
    case 0x817C: case 0x815B: case 0x8145: return '-';
    case 0x8160: return '~';  case 0x8181: return '=';  case 0x8195: return '&';  case 0x8196: return '*';
    case 0x8194: return '#';  case 0x8190: return '$';  case 0x8193: return '%';  case 0x8183: return '<';
    case 0x8184: return '>';  case 0x8197: return '@';  case 0x816D: return '[';  case 0x816E: return ']';
    case 0x818F: return '\\'; case 0x814F: return '^';  case 0x8151: return '_';  case 0x814D: return '`';
    case 0x816F: return '{';  case 0x8170: return '}';  case 0x8162: return '|';
    default: return 0;
  }
}

int ascii_to_sjis(int c) {
  if (c >= 'a' && c <= 'z') return c + 0x8220;
  if (c >= 'A' && c <= 'Z') return c + 0x821F;
  if (c >= '0' && c <= '9') return c + 0x821F;
  switch (c) {
    case ' ': return 0x8140;  case '!': return 0x8149;  case '"': return 0x8168;  case '#': return 0x8194;
    case '$': return 0x8190;  case '%': return 0x8193;  case '&': return 0x8195;  case '\'': return 0x8166;
    case '(': return 0x8169;  case ')': return 0x816A;  case '*': return 0x8196;  case '+': return 0x817B;
    case ',': return 0x8143;  case '-': return 0x817C;  case '.': return 0x8144;  case '/': return 0x815E;
    case ':': return 0x8146;  case ';': return 0x8147;  case '<': return 0x8183;  case '=': return 0x8181;
    case '>': return 0x8184;  case '?': return 0x8148;  case '@': return 0x8197;  case '[': return 0x816D;
    case '\\': return 0x818F; case ']': return 0x816E;  case '^': return 0x814F;  case '_': return 0x8151;
    case '`': return 0x814D;  case '{': return 0x816F;  case '|': return 0x8162;  case '}': return 0x8170;
    case '~': return 0x8160;
    default: return 0;
  }
}

int sjis_font_index(int c) {
  const int hi = c >> 8, lo = c & 0xFF;
  if (hi < 0x81 || hi > 0x84 || lo < 0x40 || lo == 0x7F || lo > 0xFC) return -1;
  const int i = (hi - 0x81) * 188 + (lo - 0x40) - (lo >= 0x80 ? 1 : 0);
  return i < 4 * 188 ? i : -1;
}

const uint8_t* SpriteGlyphs::glyph(int sjis, int& w, int& h) const {
  const SpriteSet::Part* p = nullptr;
  if (font) {
    const int i = sjis_font_index(sjis);
    if (i >= 0 && font->has_frame(i + 1)) p = &font->frames[size_t(i + 1)][0];
  } else if (menu) {
    const int a = sjis_to_ascii(sjis);
    if (a > 0x20 && menu->has_frame(a - 0x20)) p = &menu->frames[size_t(a - 0x20)][0];
  }
  if (!p || p->index.empty()) return nullptr;
  w = p->w;
  h = p->h;
  return p->index.data();
}

const uint8_t* SpriteGlyphs::menu_glyph(int ascii, int& w, int& h) const {
  if (!menu || ascii <= 0x20 || !menu->has_frame(ascii - 0x20)) return nullptr;
  const SpriteSet::Part& p = menu->frames[size_t(ascii - 0x20)][0];
  if (p.index.empty()) return nullptr;
  w = p.w;
  h = p.h;
  return p.index.data();
}

void Dialogue::start(const CutsceneData& data, int index, bool menu_font_only) {
  const Glyphs* g = glyphs;
  *this = Dialogue{};
  glyphs = g;
  if (index < 0 || index >= int(data.scripts.size())) return;
  active = true;
  step = 1;
  pc = data.scripts[size_t(index)];
  menu_font = menu_font_only;
  compact = data.style == 1;
  open_box = data.style == 2;
}

// The compact and open boxes' letters: the menu font's 8x8 picture copied whole at
// the pen, which moves 8 px whatever the letter (a space too).
void Dialogue::put_menu_char(int a) {
  constexpr int kAdvance = 8;
  Strip& s = strips[size_t(line)];
  int w = 0, h = 0;
  const uint8_t* g = (glyphs && a > 0x20) ? glyphs->menu_glyph(a, w, h) : nullptr;
  if (a > 0x20 && !g) ++missing_glyphs;
  for (int y = 0; g && y < h && y < kLineH; ++y)
    for (int x = 0; x < w; ++x) {
      const int dx = next_char_x + x;
      if (dx >= 0 && dx < kLineW && g[y * w + x]) s.px[size_t(y * kLineW + dx)] = g[y * w + x];
    }
  next_char_x += kAdvance;
}

// SET_POS in the compact and open boxes: the grey tile starts across, the blue panel
// under it starts with no height.
void Dialogue::open_compact_box() {
  box = 2;
  shaded = true;
  panel_r = 0;
  panel_b = 0x7F;
  panel_h = 0;
  tile_grey = 16;
  tile_w = 0;
  timer = 24;
  step = 5;
}

// A new line (CutsceneUnk4): clear the strip the line uses and place it.
void Dialogue::new_line() {
  Strip& s = strips[size_t(line)];
  s.px.fill(0);
  s.y = next_line_y;
  s.cut = 0;
  s.rows = kLineH;
  s.shown = !skip;
}

// One letter (the US default case, with BlitChar's trimming): draws it at
// the line's pen and moves the pen by its inked width.
void Dialogue::put_char(int sjis) {
  constexpr int DOUBLE_SPACE = 0x8140;
  int w = 0, h = 0;
  const uint8_t* g = (glyphs && sjis != DOUBLE_SPACE) ? glyphs->glyph(sjis, w, h) : nullptr;
  Strip& s = strips[size_t(line)];
  if (!g) {  // a space (or a letter we have no picture for)
    if (sjis != DOUBLE_SPACE) ++missing_glyphs;
    next_char_x += menu_font ? 4 : 6;
    return;
  }
  if (menu_font) {
    // The menu's 8x8 letters: trimmed of empty columns on the left, one
    // column of space after the ink.
    int left = w, right = -1;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        if (g[y * w + x]) { left = std::min(left, x); right = std::max(right, x); }
    if (right < 0) { next_char_x += 4; return; }
    for (int y = 0; y < h && y + 2 < kLineH; ++y)
      for (int x = left; x <= right; ++x) {
        const int dx = next_char_x + x - left;
        if (dx >= 0 && dx < kLineW && g[y * w + x]) s.px[size_t((y + 2) * kLineW + dx)] = g[y * w + x];
      }
    next_char_x += right - left + 2;
    return;
  }
  // BIOS glyphs: 12 wide, trimmed two pixels (one byte) at a time.
  int shift = 0;
  auto col_empty = [&](int c) {
    for (int y = 0; y < h; ++y)
      if (g[y * w + c * 2] || g[y * w + c * 2 + 1]) return false;
    return true;
  };
  while (shift < 6 && col_empty(shift)) ++shift;
  if (shift == 6) { next_char_x += 2; return; }  // nothing inked
  int last = 0;
  for (int c = shift; c < 6; ++c)
    if (!col_empty(c)) last = c - shift;
  bool right_px = false;
  for (int y = 0; y < h; ++y) right_px |= g[y * w + (last + shift) * 2 + 1] != 0;
  int width = last + (right_px ? 1 : 0);
  if (width < 6) ++width;
  for (int y = 0; y < h && y < kLineH; ++y)
    for (int x = 0; x < 12 - shift * 2; ++x) {
      const int dx = next_char_x + x;
      if (dx >= 0 && dx < kLineW) s.px[size_t(y * kLineW + dx)] = g[y * w + x + shift * 2];
    }
  next_char_x += width * 2;
}

void Dialogue::run_events(const CutsceneData& d, uint32_t& flags) {
  if (++ev_timer >= 0xFFFF) { has_events = false; return; }
  for (int guard = 0; guard < 64; ++guard) {
    const int at = d.byte(ev) << 8 | d.byte(ev + 1);
    if (at == 0xFFFF) { has_events = false; return; }
    if (ev_timer < at) return;
    const int op = d.byte(ev + 2);
    if (op == 0) {  // bring in an actor
      CutsceneSpawn sp;
      sp.slot = d.byte(ev + 3);
      sp.id = d.byte(ev + 4);
      sp.x = d.byte(ev + 5) << 4 | (d.byte(ev + 6) & 0xF);
      sp.y = d.byte(ev + 7) << 4 | (d.byte(ev + 8) & 0xF);
      spawns.push_back(sp);
      ev += 9;
    } else if (op == 1) {  // remove one (by slot)
      spawns.push_back({d.byte(ev + 3), -1, 0, 0});
      ev += 4;
    } else if (op == 2) {  // wait for a flag, then clear it
      const int bit = d.byte(ev + 3);
      if (!((flags >> bit) & 1)) return;
      flags &= ~(1u << bit);
      ev += 4;
    } else if (op == 3) {
      flags |= 1u << d.byte(ev + 3);
      ev += 4;
    } else {
      has_events = false;
      return;
    }
  }
}

void Dialogue::run_script(const CutsceneData& d, uint32_t& flags) {
  if (char_timer > 0 && !skip) { --char_timer; return; }
  for (int guard = 0; guard < 4096; ++guard) {
    const uint32_t at = pc;
    const int op = d.byte(pc++);
    switch (op) {
      case OP_END:
        step = 7;
        return;
      case OP_LINE_BREAK:
        if (compact) {  // a line further down, no scrolling; the frame ends
          if (skip) continue;
          next_char_x = kCompactPen;
          next_line_y += kLineH;
          line = std::min(line + 1, kLines - 1);
          new_line();
          return;
        }
        next_char_x = open_box ? kCompactPen : 0;
        if (!scrolled) next_line_y += kLineH;
        line = (line + 1) % kLines;
        new_line();
        if (scrolled || line > 3) {
          scrolled = true;
          anim_timer = 0;
          step_s = 0;
          step = 2;
          return;
        }
        continue;
      case OP_SET_SPEED:
        speed = d.byte(pc++);
        continue;
      case OP_SET_WAIT:
        char_timer = d.byte(pc++);
        return;
      case OP_HIDE_DIALOG:
        if (compact) return;  // only ends the frame there
        for (Strip& s : strips) s.shown = false;
        if (open_box) return;
        continue;
      case OP_SET_PORTRAIT: {
        const int who = d.byte(pc), side = d.byte(pc + 1);
        pc += 2;
        speaker = (who >= 0 && who < int(d.speakers.size())) ? who : -1;
        if (speaker >= 0) text_palette = d.speakers[size_t(speaker)].text_palette;
        portrait_frame = slot_frame[size_t(side & 1)];
        mirror = side & 0x80;
        // A fresh page (CutsceneUnk1, CutsceneUnk4).
        next_line_y = start_y + 20;
        next_char_x = whole_letters() ? kCompactPen : 0;
        if (whole_letters()) speed = kCompactSpeed;
        line = 0;
        scrolled = false;
        for (Strip& s : strips) s.shown = false;
        new_line();
        name_shown = !skip;
        px0 = px1 = start_x - 30;
        py0 = py1 = start_y + 36;
        portrait_shown = !skip;
        anim_timer = 6;
        if (!skip) { step = 3; return; }
        px0 = start_x - 54; px1 = start_x - 6; py0 = start_y; py1 = start_y + 72;
        continue;
      }
      case OP_NEXT_DIALOG:
        for (Strip& s : strips) s.shown = false;
        name_shown = false;
        anim_timer = 6;
        if (!skip) { step = 4; return; }
        portrait_shown = false;
        continue;
      case OP_SET_POS:
        start_x = d.byte(pc);
        start_y = d.byte(pc + 1);
        pc += 2;
        if (!skip && whole_letters()) { open_compact_box(); return; }
        if (!skip) { step = 5; step_s = 0; return; }
        continue;
      case OP_CLOSE_DIALOG:
        if (!skip) { timer = 24; step = 6; return; }
        box = 0;
        portrait_shown = false;
        continue;
      case OP_PLAY_SOUND:
      case OP_PLAY_SOUND_20: {
        const int id = half12(d, pc);
        pc += 2;
        if (skip) continue;
        if (id == SOUND_STOP_STREAM || id == SOUND_FADE_STREAM || id == SOUND_PAUSE_STREAM) {
          stream_stopped = true;
          last_stream = 0;
        } else if (id == SOUND_RESUME_STREAM) {
          stream_stopped = false;
        } else if (id >= 0x300) {
          const auto it = d.lines.find(id);
          voice = last_stream = id;
          voice_left = it != d.lines.end() ? it->second.frames : 0;
          voice_wait = kVoiceSeekFrames;
          stream_stopped = true;  // the line has the stream; nothing resumes after it
        } else {
          sfx.push_back(id);
        }
        continue;
      }
      case OP_WAIT_FOR_SOUND:
        if (!skip && voice_wait > 0) { pc = at; return; }
        continue;
      case OP_WAIT_SOUND_DONE:
        if (!skip && voice_left > 0) { pc = at; return; }
        continue;
      case OP_SET_EVENTS:
        ev = word20(d, pc);
        pc += 4;
        has_events = true;
        ev_timer = 0;
        continue;
      case OP_NOP_13:
        continue;
      case OP_SWITCH: {  // a jump table: the variable's value picks the address
        const auto it = vars.find(word20(d, pc));
        const int value = it != vars.end() ? it->second : 0;
        pc = word20(d, pc + 4 + 4 * uint32_t(value));
        continue;
      }
      case OP_JUMP:
        pc = word20(d, pc);
        continue;
      case OP_WAIT_FOR_FLAG: {
        const int bit = d.byte(pc);
        if (!((flags >> bit) & 1)) { pc = at; return; }
        flags &= ~(1u << bit);
        ++pc;
        continue;
      }
      case OP_SET_FLAG:
        flags |= 1u << d.byte(pc++);
        continue;
      case OP_STOP_EVENTS:
        has_events = false;
        continue;
      case OP_LOAD_PORTRAIT: {
        const uint32_t addr = word20(d, pc);
        const int slot = d.byte(pc + 4) & 1;
        pc += 5;
        const auto it = d.portrait_frames.find(addr);
        slot_frame[size_t(slot)] = it != d.portrait_frames.end() ? it->second : 0;
        continue;
      }
      case OP_RESET:
        flags = 0;
        skip = false;
        box_opened = false;
        continue;
      case OP_CLEAR_FLAG:
        flags &= ~(1u << d.byte(pc++));
        continue;
      case OP_YIELD:
        return;
      case OP_WAIT_FOR_FLAG_RESET: {
        const int bit = d.byte(pc);
        // (Named for a reset, but every stage's copy waits until the flag is
        // set, as the op above does, and leaves it so.)
        if (!((flags >> bit) & 1)) { pc = at; return; }
        ++pc;
        continue;
      }
      default: {
        if (op < 0x20) {  // unknown: stop rather than run off into the weeds
          step = 7;
          return;
        }
        if (open_box) {  // a byte a letter, as the menu font has them
          put_menu_char(op);
          char_timer = speed;
          return;
        }
        // Text: the US script is single-byte ASCII (letters, digits and
        // punctuation alike), each byte drawn as its full-width Shift-JIS
        // glyph; only a byte with the high bit set starts a two-byte code.
        int code = ascii_to_sjis(op);
        if (!code) {
          code = op << 8 | d.byte(pc++);
          if (code == 0x8168) pc += 2;  // a two-byte closing quote skips two more bytes (BlitChar)
        }
        if (!skip) compact ? put_menu_char(sjis_to_ascii(code)) : put_char(code);
        char_timer = speed;
        if (!skip) return;
        continue;
      }
    }
  }
}

void Dialogue::update(const CutsceneData& d, uint32_t& flags, bool skip_pressed) {
  sfx.clear();
  spawns.clear();
  if (!active) return;
  if (voice_wait > 0) --voice_wait;
  else if (voice_left > 0) --voice_left;
  if (has_events) run_events(d, flags);
  box_opened |= box != 0;
  if (skip_pressed && !skip && box_opened && step >= 1 && step < 7) {
    // CutsceneSkip: the box goes, the music stops, the rest runs at once.
    skip = true;
    box = 0;
    portrait_shown = name_shown = false;
    for (Strip& s : strips) s.shown = false;
    voice_left = voice_wait = 0;
    stream_stopped = true;
    step = 1;
  }
  switch (step) {
    case 1:
      run_script(d, flags);
      break;
    case 2: {  // a full box: the top line folds away, the rest move up
      const int top = (line + 1) % kLines;
      for (int i = 0; i < kLines; ++i) {
        Strip& s = strips[size_t(i)];
        if (i == top) {
          if (step_s == 0) {
            s.cut += 2;
            s.rows -= 2;
            if (s.rows <= 0) { s.rows = 0; s.shown = false; step_s = 1; }
          }
        } else {
          s.y -= 2;
        }
      }
      if (++anim_timer >= 6) { anim_timer = 0; step = 1; }
      break;
    }
    case 3:  // the portrait opens from its centre
      px0 -= 4; px1 += 4; py0 -= 6; py1 += 6;
      if (--anim_timer <= 0) step = 1;
      break;
    case 4:  // and closes
      px0 += 4; px1 -= 4; py0 += 6; py1 -= 6;
      if (--anim_timer <= 0) { portrait_shown = false; step = 1; }
      break;
    case 5:  // the box
      if (whole_letters()) {  // the grey tile widens, then the panel grows down
        --timer;
        if (timer >= 12) {
          tile_w += (timer & 1) ? 21 : 20;
        } else {
          if (compact) tile_w = 0;  // the tile goes
          panel_h += 6;
          if (timer <= 0) step = 1;
        }
        break;
      }
      if (step_s == 0) {
        box = 1;
        for (int i = 0; i < kBoxRows; ++i) {
          row_x3[size_t(i)] = 0xF70;
          row_speed[size_t(i)] = i < int(d.sweep.size()) ? d.sweep[size_t(i)] : 16;
        }
        step_s = 1;
      } else if (step_s == 1) {
        bool moving = false;
        for (int i = 0; i < kBoxRows; ++i) {
          row_x3[size_t(i)] -= row_speed[size_t(i)];
          row_speed[size_t(i)] += 2;
          if (row_x3[size_t(i)] / 16 >= 5) moving = true;
        }
        if (!moving) {
          box = 2;
          panel_r = 0xFF;
          panel_b = 0;
          tile_grey = 0xFF;
          tile_w = 0xF6;
          panel_h = kBoxRows;
          step_s = 2;
        }
      } else {
        panel_r = panel_r < 16 ? 0 : panel_r - 16;
        if (panel_r < 16) panel_r = 0;
        panel_b = std::min(0x7F, panel_b + 8);
        tile_grey = std::max(16, tile_grey - 15);
        if (panel_r == 0 && panel_b == 0x7F && tile_grey == 16) step = 1;
      }
      break;
    case 6:  // the box folds away
      --timer;
      if (timer >= 12) tile_w = std::max(0, tile_w - ((timer & 1) ? 21 : 20));
      else if (timer >= 1) panel_h = std::max(0, panel_h - 6);
      if (timer <= 0) { box = 0; portrait_shown = false; step = 1; }
      break;
    case 7:  // over
      active = false;
      box = 0;
      portrait_shown = name_shown = false;
      for (Strip& s : strips) s.shown = false;
      break;
  }
}

}  // namespace rq
