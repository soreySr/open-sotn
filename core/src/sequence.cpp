// Reading sequenced music (sequence.h), and the Mixer's side of it: which
// voices each note keys on and how loud, as the console's sound library does
// it (rules: decomp, main/psxsdk/libsnd/vmanager.c; how the game asks for a
// tune: dra/sound.c PlaySeq, StopSeq).
#include "requiem/sequence.h"

#include <algorithm>
#include <cmath>

#include "requiem/sound.h"

namespace rq {

namespace {
constexpr int kMinute = 60'000'000;     // microseconds
constexpr int kFrames = 60;             // a second
constexpr int kTooMany = 4096;          // events in one frame: the file is broken
constexpr int kRepeatFrom = 20, kRepeatTo = 30, kForEver = 127;
}  // namespace

int SequenceReader::byte() {
  if (at_ < bytes_->size()) return (*bytes_)[at_++];
  close_after_ = true;
  return 0;
}

int SequenceReader::ticks() {
  int n = 0, b = 0;
  do {
    b = byte();
    n = (n << 7 | (b & 0x7F)) & 0x0FFFFFFF;
  } while ((b & 0x80) && !close_after_);
  return std::min(n, 1 << 24) * 10;
}

void SequenceReader::set_pace(int beats) {
  const int64_t a_minute = int64_t(quarter_) * beats * 10, frames = 60 * kFrames;
  pace_ = int(std::clamp<int64_t>((a_minute + frames / 2 - 1) / frames, 1, 1 << 24));
}

bool SequenceReader::open(const std::vector<uint8_t>& bytes, bool once) {
  close();
  constexpr size_t kHeader = 15;
  if (bytes.size() <= kHeader || (bytes[0] != 'p' && bytes[0] != 'S') || bytes[7] != 1) return false;
  *this = SequenceReader{};
  bytes_ = &bytes;
  once_ = once;
  at_ = 8;
  quarter_ = byte() << 8;
  quarter_ |= byte();
  int beat = byte() << 16;
  beat |= byte() << 8;
  beat |= byte();
  if (!beat || !quarter_) { close(); return false; }
  set_pace(int((int64_t(kMinute) + beat / 2) / beat));
  at_ = kHeader;
  wait_ = ticks();
  if (close_after_) { close(); return false; }
  top_ = repeat_ = at_;
  for (int c = 0; c < 16; ++c) program_[size_t(c)] = c;
  return true;
}

void SequenceReader::frame(std::vector<Event>& out) {
  if (!playing()) return;
  if (wait_ <= pace_) {
    int left = kTooMany;
    // Everything up to the end of this frame; what is struck together with
    // the last of it goes with it.
    do {
      int next = 0;
      do next = event(out);
      while (!next && !close_after_ && --left > 0);
      wait_ += next;
    } while (wait_ < pace_ && !close_after_ && left > 0);
    if (close_after_ || left <= 0) return close();
  }
  wait_ -= pace_;
}

// One event; gives the ticks (in tenths) to the next.
int SequenceReader::event(std::vector<Event>& out) {
  int first = byte();
  if (first & 0x80) {
    status_ = first;
    first = byte();
  }
  const int channel = status_ & 15, program = program_[size_t(channel)];
  switch (status_ & 0xF0) {
    case 0x90: {
      const int velocity = byte();
      out.push_back({velocity ? Kind::NoteOn : Kind::NoteOff, channel, program, first, velocity});
      break;
    }
    case 0xB0:
      --at_;
      return controller(channel, out);
    case 0xC0: program_[size_t(channel)] = first & 0x7F; break;
    case 0xE0: out.push_back({Kind::Bend, channel, program, byte(), 0}); break;
    case 0xF0:
      --at_;
      return meta();
    default: close_after_ = true; return 0;  // nothing the format has
  }
  return ticks();
}

int SequenceReader::controller(int channel, std::vector<Event>& out) {
  const int number = byte(), value = byte(), program = program_[size_t(channel)];
  auto tell = [&](Kind k) { out.push_back({k, channel, program, value, 0}); };
  switch (number) {
    case 7: tell(Kind::Volume); break;
    case 10: tell(Kind::Pan); break;
    case 11: tell(Kind::Expression); break;
    case 64: tell(Kind::Pedal); break;
    case 121:
      tell(Kind::Reset);
      program_[size_t(channel)] = channel;
      break;
    case 6:  // read again each time round, but it counts only the first
      if (count_next_ && !again_) {
        again_ = value;
        count_next_ = false;
      }
      break;
    case 98:
      if (!marked_) count_next_ = false;  // the 6 to come is an instrument's
      break;
    case 99: {
      const int next = ticks();
      marked_ = value == kRepeatFrom || value == kRepeatTo;
      if (value == kRepeatFrom) {
        count_next_ = true;
        repeat_ = at_;
      } else if (value == kRepeatTo && again_) {
        if (again_ >= kForEver) {
          at_ = repeat_;
          return 0;
        }
        if (--again_) at_ = repeat_;
      }
      return next;
    }
    default: break;  // the rest shape the instruments themselves: not heard here
  }
  return ticks();
}

int SequenceReader::meta() {
  const int what = byte();
  if (what == 0x51) {
    int beat = byte() << 16;
    beat |= byte() << 8;
    beat |= byte();
    if (beat) set_pace(kMinute / beat);
    return ticks();
  }
  if (what != 0x2F || once_) {
    close_after_ = true;
    return 0;
  }
  at_ = top_;  // round again
  count_next_ = false;
  return 0;
}

// ---------------------------------------------------------------------------

namespace {
constexpr int kTuneVoices = 16;  // of the console's 24, what a tune may use
constexpr int kStopRelease = 8;  // how fast its notes die away once it is stopped

struct Sides { float left, right; };
// A pan (0 left .. 127 right) only ever quietens the side it turns from.
Sides sides(int pan) {
  pan = std::clamp(pan, 0, 127);
  return pan < 64 ? Sides{1.f, float(pan) / 63.f} : Sides{float(127 - pan) / 63.f, 1.f};
}
int value_or(const std::map<int, int>& m, int k, int other) {
  const auto it = m.find(k);
  return it == m.end() ? other : it->second;
}
}  // namespace

bool Mixer::play_sequence(const SoundLibrary& lib, int id) {
  if (id == tune_id_) return tune_.playing();
  if (tune_.playing()) {
    tune_.close();
    for (Voice& v : voices_)
      if (v.group == kTuneGroup) {
        v.adsr2 = (v.adsr2 & ~0x1F) | kStopRelease;
        v.phase = std::max(v.phase, 3);
        v.counter = 0;
      }
  }
  tune_id_ = id;
  const auto s = lib.sequences.find(id);
  if (s == lib.sequences.end()) return false;
  const auto b = lib.banks.find(s->second.bank);
  // Round again at its end, even one listed as ending there: it is a room's
  // music, and the room lets go of it by asking for another or none.
  if (b == lib.banks.end() || !tune_.open(s->second.bytes)) return false;
  lib_ = &lib;
  echo_.set(lib.echo);
  depth_.tune(s->second.reverb);
  tune_bank_ = &b->second;
  tune_volume_ = s->second.volume;
  tune_programs_ = b->second.program_volume;
  tune_channels_.fill(TuneChannel{});
  tune_pedal_ = false;
  return true;
}

// How loud a note's voice is on each side: everything that scales it
// multiplied together, then squared.
void Mixer::level_tune_voice(Voice& v) {
  const TuneChannel& c = tune_channels_[size_t(v.channel)];
  const float loud = v.struck * float(c.volume) / 127.f * float(value_or(tune_programs_, v.program, 127)) / 127.f;
  const Sides tone = sides(v.tone->pan), program = sides(value_or(tune_bank_->program_pan, v.program, 64)), channel = sides(c.pan);
  const float l = loud * tone.left * program.left * channel.left, r = loud * tone.right * program.right * channel.right;
  v.left = 0.5f * l * l;  // a voice at its loudest is half the output's range
  v.right = 0.5f * r * r;
}

// Every tone of the program whose keys take in the note.
void Mixer::strike(int channel, int program, int note, int velocity) {
  for (const SoundBank::Tone& t : tune_bank_->tones) {
    if (t.program != program || note < t.key_min || note > t.key_max) continue;
    if (t.sample < 1 || t.sample > int(tune_bank_->samples.size())) continue;
    const size_t n = size_t(t.sample - 1);
    if (tune_bank_->samples[n].empty()) continue;
    if (std::count_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.group == kTuneGroup; }) >= kTuneVoices) {
      const auto quietest = std::min_element(voices_.begin(), voices_.end(), [](const Voice& a, const Voice& b) {
        const auto rank = [](const Voice& v) { return std::pair(v.group != kTuneGroup, v.level); };
        return rank(a) < rank(b);
      });
      voices_.erase(quietest);
    }
    Voice v;
    v.pcm = &tune_bank_->samples[n];
    v.loop = n < tune_bank_->loop_start.size() ? tune_bank_->loop_start[n] : -1;
    v.step = std::pow(2.0, ((note - t.centre) + t.fine / 128.0) / 12.0);
    v.unbent = v.step;
    v.adsr1 = t.adsr1;
    v.adsr2 = t.adsr2 + (tune_pedal_ ? 2 : 0);  // the pedal only slows the dying away
    if (!t.adsr1 && !t.adsr2) { v.phase = 2; v.level = 0x7FFF; }
    v.group = kTuneGroup;
    v.channel = channel;
    v.program = program;
    v.note = note;
    v.tone = &t;
    v.echo = t.echo;
    v.struck = float(velocity) / 127.f * float(t.volume) / 127.f * float(tune_bank_->volume) / 127.f * float(tune_volume_) / 127.f;
    level_tune_voice(v);
    voices_.push_back(v);
  }
}

// The tune's next 60th of a second.
void Mixer::step_sequence() {
  if (!tune_.playing()) return;
  tune_events_.clear();
  tune_.frame(tune_events_);
  using Kind = SequenceReader::Kind;
  for (const SequenceReader::Event& e : tune_events_) {
    TuneChannel& c = tune_channels_[size_t(e.channel)];
    switch (e.kind) {
      case Kind::NoteOn: strike(e.channel, e.program, e.a, e.b); continue;
      case Kind::Pedal: tune_pedal_ = e.a >= 64; continue;
      case Kind::Volume: c.volume = e.a; break;
      case Kind::Pan: c.pan = e.a; break;
      case Kind::Expression: tune_programs_[e.program] = e.a; break;
      case Kind::Reset:
        c = TuneChannel{};
        tune_pedal_ = false;
        continue;  // heard from the next note on
      default: break;
    }
    for (Voice& v : voices_) {
      if (v.group != kTuneGroup || v.program != e.program) continue;
      if (e.kind == Kind::NoteOff) {
        if (v.note == e.a && v.phase < 3) { v.phase = 3; v.counter = 0; }
      } else if (e.kind == Kind::Bend) {
        const int off = e.a - 64;
        const double semis = off >= 0 ? off * v.tone->bend_up / 63.0 : off * v.tone->bend_down / 64.0;
        v.step = v.unbent * std::pow(2.0, semis / 12.0);
      } else {  // for every note on the instrument, whichever channel struck it
        v.channel = e.channel;
        level_tune_voice(v);
      }
    }
  }
}

}  // namespace rq
