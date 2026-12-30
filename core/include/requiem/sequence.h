#pragma once
// Sequenced music: a tune kept as notes and played on a sound bank's own
// samples, where the rest of the game's music is recorded (xa_audio.h). On
// the disc only two rooms have one: the Royal Chapel's confessional (its
// bells) and the librarian's. Files are in the console's own SEQ format:
//
//   "pQES", a 4-byte version (1), then, big-endian: ticks a quarter note (2
//   bytes), microseconds a quarter note (3), a time signature (2), the ticks
//   before the first event, and events, each followed by the ticks to the
//   next. Events are MIDI's (running status too): 9n note and velocity (0
//   lets go), Bn controller and value, Cn program, En bend, FF 51 a new
//   tempo, FF 2F the end. Controllers 99 = 20 and 99 = 30 are the ends of a
//   passage to repeat, the 6 after the first how often (127 for ever). With
//   other values of 99, 98 and 6 set up an instrument: not heard here.
//
// The reader steps in 60ths of a second, as the console's library does (its
// rules: decomp, main/psxsdk/libsnd/seqread.c, seqinit.c). Playing the notes
// is the Mixer's (sound.h, sequence.cpp).
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rq {

class SequenceReader {
 public:
  enum class Kind : uint8_t { NoteOn, NoteOff, Volume, Pan, Expression, Bend, Pedal, Reset };
  // `program`: the instrument the channel has then; a: the note, or the
  // controller's value; b: the velocity.
  struct Event {
    Kind kind;
    int channel, program, a, b;
  };

  // Starts at the top of `bytes` (kept by the caller while it plays); false
  // if they aren't a sequence.
  bool open(const std::vector<uint8_t>& bytes, bool once = false);
  void close() { bytes_ = nullptr; }
  bool playing() const { return bytes_ != nullptr; }
  // The next 60th of a second's events, added to `out`.
  void frame(std::vector<Event>& out);

 private:
  const std::vector<uint8_t>* bytes_ = nullptr;
  size_t at_ = 0, top_ = 0, repeat_ = 0;
  int quarter_ = 0;             // ticks a quarter note
  int pace_ = 1, wait_ = 0;     // tenths of a tick a frame, and left to the next event
  int status_ = 0;              // the running status byte
  bool once_ = false;
  bool close_after_ = false;    // the tune is over, or its file makes no sense
  bool count_next_ = false;     // a passage has begun, its count not read yet
  bool marked_ = false;         // the last 99 was one of a passage's ends
  int again_ = 0;               // times left to play the passage; 0 outside one
  std::array<int, 16> program_{};

  int byte();
  int ticks();                  // a variable-length number, in tenths
  void set_pace(int beats);     // beats a minute
  int event(std::vector<Event>& out);
  int controller(int channel, std::vector<Event>& out);
  int meta();
};

}  // namespace rq
