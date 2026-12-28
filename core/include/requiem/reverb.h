#pragma once
// The echo the console's sound chip adds: one unit shared by every voice
// whose instrument asks for it, running at half the output's rate.
//
// Reverb is that unit, as the chip is documented (psx-spx, "SPU Reverb
// Formula" and "Reverb Buffer Resampling"): what comes in is reflected
// between and along two walls, picked up at four distances, and smeared by
// two all-pass stages. What it sounds like is set by 32 registers. The game
// uses one setting throughout; the importer reads it from the player's disc
// (audio/echo.txt), so without a disc, or a mod's file, there is no echo.
//
// EchoDepth is how much of it is heard, 0-127, which the game changes as it
// goes (decomp: dra/sound.c SetReverbDepth and its callers).
#include <array>
#include <cstdint>
#include <vector>

namespace rq {

// The registers in the chip's own order (0x1F801DC0 on), as stored: offsets
// count 8 bytes, volumes are signed with 0x8000 as one.
using ReverbRegisters = std::array<uint16_t, 32>;

class Reverb {
 public:
  struct Frame { float left = 0, right = 0; };
  // Whether registers can be a setting at all: something heard, within the
  // chip's memory, that dies away.
  static bool usable(const ReverbRegisters& r);
  // Takes up a setting, from silence; the one in use just goes on. One that
  // isn't usable means no echo.
  void set(const ReverbRegisters& r);
  // One output frame: the echoing voices' sum goes in, their echo at full
  // depth comes out. Next to nothing to do while there is none to hear.
  Frame step(Frame in);
  bool sounding() const { return awake_; }

 private:
  static constexpr int kIn = 64, kOut = 32;  // samples kept for the filters (powers of two)
  float& cell(int offset) { return memory_[size_t(head_ + offset) & (memory_.size() - 1)]; }
  float reflect(float in, int from, int to);
  float gather(int side);
  Frame half_step(Frame in);
  void silence();

  ReverbRegisters registers_{};
  std::array<float, 32> volume_{};  // the registers as volumes, and as distances in samples
  std::array<int, 32> place_{};
  std::vector<float> memory_;       // the chip's echo memory, both sides; empty: no echo
  int head_ = 0, longest_ = 0;
  std::array<Frame, kIn> in_{};     // at the output's rate
  std::array<Frame, kOut> out_{};   // at half of it
  unsigned frame_ = 0;
  int quiet_ = 0;                   // frames without a sound in or out
  bool awake_ = false;
};

// The depth the game plays its echo at, in frames of 1/60 s.
class EchoDepth {
 public:
  int now() const { return now_; }
  // A tune kept as notes starts: it brings its own depth, which is kept.
  void tune(int depth) { now_ = kept_ = depth; }
  // All sound fades out over so many frames, and the echo is off after it.
  void fade_out(int frames) { fading_ = frames; }
  // A song goes back to where it loops: as deep as can be while the disc is
  // sought, then the depth kept from the last tune (none before the first).
  void song_loops() { now_ = kDeepest; seeking_ = kSeek; }
  void tick();

 private:
  static constexpr int kStart = 10, kDeepest = 127;
  // How long the console's drive takes to go back: ours never has to. An
  // estimate, as it differs from drive to drive and song to song.
  static constexpr int kSeek = 20;
  int now_ = kStart, kept_ = 0, fading_ = 0, seeking_ = 0;
};

}  // namespace rq
