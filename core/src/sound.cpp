#include "requiem/sound.h"

#include <algorithm>
#include <cmath>

#include "requiem/sfx_ids.h"

namespace rq {

std::string SoundLibrary::bank_name(int bank, const std::string& stage) {
  if (bank == 0) return "SD_COMMON";
  if (bank == 1) return "SD_ALK";  // Alucard's voice
  if (bank == 3 && !stage.empty()) {
    std::string up = stage;
    for (char& c : up) c = char(c >= 'a' && c <= 'z' ? c - 32 : c);
    return "SD_ZK" + up;
  }
  return "";
}

namespace {
constexpr int kScriptGroup = 4, kGroup20 = 7, kGroup22 = 8;
// How a pack's own sound is held (level: the slowest rate) and let go (about a tenth of a second).
constexpr int kHushRate = 0x1F << 8 | 0x2A;
constexpr int kFramesPerTick = 735;  // 44100 / 60: the driver runs once a frame

// One step of the SPU's envelope, once per output sample (44100 Hz), as
// documented for the PlayStation SPU: each phase moves the level by a step
// every so many cycles, both set by a shift and a step value; exponential
// increase slows above 0x6000, exponential decrease scales with the level.
void envelope(int& phase, int& level, int& counter, int adsr1, int adsr2) {
  bool exp = false, dec = false;
  int shift = 0, step = 0;
  switch (phase) {
    case 0: exp = adsr1 >> 15 & 1; shift = adsr1 >> 10 & 0x1F; step = 7 - (adsr1 >> 8 & 3); break;
    case 1: exp = dec = true; shift = adsr1 >> 4 & 0xF; step = -8; break;
    case 2:
      exp = adsr2 >> 15 & 1;
      dec = adsr2 >> 14 & 1;
      shift = adsr2 >> 8 & 0x1F;
      step = dec ? -8 + (adsr2 >> 6 & 3) : 7 - (adsr2 >> 6 & 3);
      break;
    case 3: exp = adsr2 >> 5 & 1; dec = true; shift = adsr2 & 0x1F; step = -8; break;
    default: return;
  }
  int cycles = 1 << std::min(30, std::max(0, shift - 11));  // the slowest rates hardly move
  int delta = step * (1 << std::max(0, 11 - shift));
  if (exp && !dec && level > 0x6000) cycles *= 4;
  if (exp && dec) delta = delta * level >> 15;  // rounded down, so it does reach silence
  if (--counter > 0) return;
  counter = cycles;
  level = std::clamp(level + delta, 0, 0x7FFF);
  if (phase == 0 && level >= 0x7FFF) { phase = 1; counter = 0; }
  else if (phase == 1 && level <= ((adsr1 & 0xF) + 1) * 0x800) { phase = 2; counter = 0; }
  else if (phase == 3 && level == 0) phase = 4;
}
}  // namespace

bool Mixer::group_busy(int g) const {
  for (const Voice& v : voices_)
    if (v.group == g && v.phase != 4) return true;
  return false;
}

void Mixer::key_off(int g) {
  for (Voice& v : voices_)
    if (v.group == g && v.phase < 3) { v.phase = 3; v.counter = 0; }
}

void Mixer::cut(int g) {
  std::erase_if(voices_, [g](const Voice& v) { return v.group == g; });
}

// SsUtKeyOnV for a tone and the next one in its program (the driver keys
// both, func_80132A04), on the group's own two channels, so whatever still
// sounded there ends (else a looping sample keyed by a script's earlier step
// would sound for ever): pitched from the tone's centre note to `note`, at
// `volume` (0-127) x the tone's, the program's and the bank's volumes.
bool Mixer::key_on(int group, int bank_no, int program, int tone, int note, int volume, const std::string& stage) {
  if (!lib_) return false;
  const auto b = lib_->banks.find(SoundLibrary::bank_name(bank_no, stage));
  if (b == lib_->banks.end()) return false;
  const SoundBank& bank = b->second;
  cut(group);
  bool any = false;
  for (int k = 0; k < 2; ++k) {
    const SoundBank::Tone* t = bank.find(program, tone + k);
    if (!t || t->sample < 1 || t->sample > int(bank.samples.size())) continue;
    const auto& pcm = bank.samples[size_t(t->sample - 1)];
    if (pcm.empty()) continue;
    const double semis = (note - t->centre) + t->fine / 128.0;
    const auto pv = bank.program_volume.find(program);
    // A voice at full volume is half the SPU's output range (0x3FFF of 0x7FFF).
    const float vol = 0.5f * std::clamp(volume, 0, 127) / 127.f * t->volume / 127.f *
                      (pv == bank.program_volume.end() ? 1.f : pv->second / 127.f) * bank.volume / 127.f;
    const float pan = std::clamp(t->pan, 0, 127) / 127.f;
    Voice v;
    v.pcm = &pcm;
    v.loop = size_t(t->sample - 1) < bank.loop_start.size() ? bank.loop_start[size_t(t->sample - 1)] : -1;
    v.step = std::pow(2.0, semis / 12.0);
    // The effect's own pan (PlaySfxVolPan: -8 left .. 8 right) on top.
    const float side = pan_ / 8.f;
    v.left = vol * std::min(1.f, 2 * (1 - pan)) * std::min(1.f, 1 - side);
    v.right = vol * std::min(1.f, 2 * pan) * std::min(1.f, 1 + side);
    const float at_full = volume > 0 ? 127.f / std::min(volume, 127) : 0;
    v.full_left = vol * at_full * std::min(1.f, 2 * (1 - pan));
    v.full_right = vol * at_full * std::min(1.f, 2 * pan);
    v.adsr1 = t->adsr1;
    v.adsr2 = t->adsr2;
    v.group = group;
    v.echo = t->echo;
    if (!v.adsr1 && !v.adsr2) { v.phase = 2; v.level = 0x7FFF; }  // no envelope given
    if (voices_.size() >= 24) voices_.erase(voices_.begin());     // the SPU's 24 voices
    voices_.push_back(v);
    any = true;
  }
  return any;
}

// How loud a single channel's sound is now, on top of its own volume in the
// effect table (SetVolume22_23), and from which side (-8 to 8).
void Mixer::level_loop(int g, int volume, int pan) {
  const auto e = lib_->effects.find(groups_[size_t(g)].effect);
  const int own = e == lib_->effects.end() ? 127 : e->second.volume;
  const float level = float(own * std::clamp(volume, 0, 127) >> 7) / 127.f, side = pan / 8.f;
  for (Voice& v : voices_)
    if (v.group == g) {
      v.left = v.full_left * level * std::min(1.f, 1 - side);
      v.right = v.full_right * level * std::min(1.f, 1 + side);
    }
}

// The script steps due this frame (func_80135D8C).
void Mixer::step_scripts() {
  for (int i = 0; i < 3; ++i) {
    Running& r = scripts_[size_t(i)];
    if (!r.steps) continue;
    if (r.wait > 0) { --r.wait; continue; }
    if (r.next >= r.steps->size()) { r.steps = nullptr; continue; }
    const SoundLibrary::Step& st = (*r.steps)[r.next++];
    pan_ = r.pan;
    key_on(kScriptGroup + i, st.bank, st.program, st.tone, st.note, r.volume * st.volume >> 7, r.stage);
    r.wait = st.frames;
  }
}

// An effect, routed as the original's driver does (func_8013572C): scripts
// to one of three script groups, the rest by their mode to one of the four
// effect groups or the two single channels. A group already playing the
// same effect is cut off and restarted; otherwise a free group, or one
// playing something of lower priority.
bool Mixer::play(const SoundLibrary& lib, int effect, const std::string& stage, int volume, int pan) {
  lib_ = &lib;
  echo_.set(lib.echo);
  pan_ = std::clamp(pan, -8, 8);
  // Driver commands (include/sfx.h): SET_RELEASE_RATE_HIGH_20_21 lets go of
  // channels 20-21 (the death ambience, when Death's scene ends).
  if (effect == RELEASE_RAIN) { key_off(kGroup20); groups_[kGroup20] = {}; loops_[0] = {}; return true; }
  if (effect == HOLD_LOOPS) {
    for (int k = 0; k < 2; ++k) {
      const int g = k ? kGroup22 : kGroup20;
      for (const Voice& v : voices_) loops_[size_t(k)].held |= v.group == g && v.phase < 3 && v.loop >= 0;
      key_off(g);
    }
    return true;
  }
  if (effect == RESUME_LOOPS) {
    for (size_t k = 0; k < 2; ++k)
      if (const Loop l = loops_[k]; l.held && l.effect) {
        play(lib, l.effect, l.stage, 127, 0);  // (started at full, then set: a level of 0 can still rise)
        level_loop(k ? kGroup22 : kGroup20, l.volume, l.pan);
        loops_[k] = l;
        loops_[k].held = false;
      }
    return true;
  }
  if (effect == FADE_OUT) { depth_.fade_out(16); return true; }
  if (effect == FADE_OUT_SLOW) { depth_.fade_out(64); return true; }
  if (effect == RELEASE_LOOP) { key_off(kGroup22); groups_[kGroup22] = {}; loops_[1] = {}; return true; }
  if (effect == LOOP_LEVEL) {
    level_loop(kGroup22, volume, pan_);
    loops_[1].volume = volume;
    loops_[1].pan = pan_;
    return true;
  }
  if (effect == HUSH_WATER) {
    for (int g = 0; g < kGroup20; ++g) {
      const int plays = groups_[size_t(g)].effect;
      if (plays != sfx::RAPID_SCRAPE_3X && plays != sfx::VO_ALU_PAIN_E) continue;
      if (g >= kScriptGroup) scripts_[size_t(g - kScriptGroup)] = {};
      key_off(g);
    }
    return true;
  }
  if (effect == HUSH_OWN) { key_off(kOwnGroup); return true; }
  if (const auto o = lib.own.find(effect); o != lib.own.end()) {
    const SoundLibrary::Own& own = o->second;
    if (own.pcm.empty()) return false;
    const float level = 0.5f * float(std::clamp(own.volume, 0, 127) * std::clamp(volume, 0, 127)) / (127.f * 127.f), side = float(pan_) / 8.f;
    Voice v;
    v.pcm = &own.pcm;
    v.step = own.rate / 44100.0;
    v.left = level * std::min(1.f, 1 - side);
    v.right = level * std::min(1.f, 1 + side);
    v.adsr2 = kHushRate;
    v.phase = 2;
    v.level = 0x7FFF;
    v.group = kOwnGroup;
    if (voices_.size() >= 24) voices_.erase(voices_.begin());
    voices_.push_back(v);
    return true;
  }
  const auto e = lib.effects.find(effect);
  if (e == lib.effects.end()) return false;
  const SoundLibrary::Effect& fx = e->second;
  auto choose = [&](int first, int count) -> int {
    // A tune takes the other groups' channels: effects share the last one.
    if (tune_.playing()) { first += count - 1; count = 1; }
    for (int g = first; g < first + count; ++g)
      if (groups_[size_t(g)].effect == effect) { key_off(g); return g; }
    for (int g = first; g < first + count; ++g)
      if (!group_busy(g)) return g;
    for (int g = first; g < first + count; ++g)
      if (fx.priority > groups_[size_t(g)].priority) { key_off(g); return g; }
    for (int g = first; g < first + count; ++g)
      if (fx.priority == groups_[size_t(g)].priority) { key_off(g); return g; }
    return -1;
  };
  if (fx.bank == 9) {
    const auto sc = lib.scripts.find(fx.program + 1);
    if (sc == lib.scripts.end()) return false;
    const int g = choose(kScriptGroup, 3);
    if (g < 0) return false;
    groups_[size_t(g)] = {effect, fx.priority};
    Running& r = scripts_[size_t(g - kScriptGroup)];
    r = Running{&sc->second, 0, 0, std::clamp(fx.volume, 0, 127) * std::clamp(volume, 0, 127) >> 7, stage, pan_};
    step_scripts();  // the first step keys on this frame
    return true;
  }
  switch (fx.mode) {
    case 1:  // channels 22-23: one at a time
      cut(kGroup22);
      groups_[kGroup22] = {effect, fx.priority};
      loops_[1] = {effect, volume, pan_, stage};
      return key_on(kGroup22, fx.bank, fx.program, fx.tone, fx.note, fx.volume * volume >> 7, stage);
    case 2:  // release channels 22-23
      key_off(kGroup22);
      groups_[kGroup22] = {};
      loops_[1] = {};
      return true;
    case 3:
      cut(kGroup20);
      groups_[kGroup20] = {effect, fx.priority};
      loops_[0] = {effect, volume, pan_, stage};
      return key_on(kGroup20, fx.bank, fx.program, fx.tone, fx.note, fx.volume * volume >> 7, stage);
    default: {
      const int g = choose(0, 4);
      if (g < 0) return false;
      groups_[size_t(g)] = {effect, fx.priority};
      return key_on(g, fx.bank, fx.program, fx.tone, fx.note, fx.volume * volume >> 7, stage);
    }
  }
}

void Mixer::set_music(MusicTrack first, MusicTrack loop, bool first_loops) {
  music_ = std::move(first);
  music_loop_ = std::move(loop);
  music_first_loops_ = first_loops;
  music_pos_ = 0;
}

void Mixer::mix(int16_t* out, int frames) {
  for (int i = 0; i < frames; ++i) {
    float l = 0, r = 0;
    Reverb::Frame echoing;  // the voices that go through the echo
    // Music: resampled from its own rate to 44100, linear (held while paused).
    if (!music_.pcm.empty() && !music_paused) {
      const size_t n = music_.pcm.size() / 2;
      size_t k = size_t(music_pos_);
      if (k + 1 >= n) {  // this part is over: on to the loop, or round again
        if (!music_loop_.pcm.empty()) { music_ = std::move(music_loop_); music_loop_ = MusicTrack{}; music_first_loops_ = true; }
        else if (!music_first_loops_) music_.pcm.clear();
        else depth_.song_loops();
        k = music_.back_to < music_.pcm.size() / 2 ? music_.back_to : 0;  // (0 for a loop of its own)
        music_pos_ = double(k);
      }
      if (!music_.pcm.empty() && music_.pcm.size() >= 4) {
        const float f = float(music_pos_ - double(k));
        const int16_t* p = music_.pcm.data() + 2 * k;
        l += (p[0] * (1 - f) + p[2] * f) * music_.volume * music_gain;
        r += (p[1] * (1 - f) + p[3] * f) * music_.volume * music_gain;
        music_pos_ += double(music_.rate) / 44100.0;
      }
    }
    for (Voice& v : voices_) {
      const bool tune = v.group == kTuneGroup;
      if (v.phase == 4 || (tune && music_paused)) continue;
      size_t k = size_t(v.pos);
      if (k + 1 >= v.pcm->size()) {
        if (v.loop < 0 || size_t(v.loop) + 1 >= v.pcm->size()) { v.phase = 4; continue; }
        v.pos = v.loop + (v.pos - double(k));  // back to the loop start
        k = size_t(v.pos);
      }
      envelope(v.phase, v.level, v.counter, v.adsr1, v.adsr2);
      const float f = float(v.pos - double(k));
      const float s = ((*v.pcm)[k] * (1 - f) + (*v.pcm)[k + 1] * f) * (v.level / 32767.f) * (tune ? music_gain : sfx_gain);
      l += s * v.left;
      r += s * v.right;
      if (v.echo) { echoing.left += s * v.left; echoing.right += s * v.right; }
      v.pos += v.step;
    }
    const Reverb::Frame echo = echo_.step(echoing);
    l += echo.left * float(depth_.now()) / 127.f;
    r += echo.right * float(depth_.now()) / 127.f;
    if (++tick_ >= kFramesPerTick) { tick_ = 0; depth_.tick(); step_scripts(); if (!music_paused) step_sequence(); }
    if (mono) l = r = (l + r) * 0.5f;  // the menu's "Mono" sound setting
    out[2 * i] = int16_t(std::clamp(l, -32768.f, 32767.f));
    out[2 * i + 1] = int16_t(std::clamp(r, -32768.f, 32767.f));
  }
  // Voices that have ended: off, or sustaining at a level of nothing.
  std::erase_if(voices_, [](const Voice& v) { return v.phase == 4 || (v.phase >= 2 && v.level == 0); });
  for (int g = 0; g < int(groups_.size()); ++g)
    if (!group_busy(g) && (g < kScriptGroup || g >= kScriptGroup + 3 || !scripts_[size_t(g - kScriptGroup)].steps))
      groups_[size_t(g)] = {};
}

}  // namespace rq
