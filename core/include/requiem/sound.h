#pragma once
// Sound effects: the game's own effect table and sound banks, read from the
// files import_sounds.cpp writes from your disc (content/audio:
// sfx.txt, and per bank bank.txt and vag_NN.wav), and a small mixer.
//
// An effect names a bank, a program and a tone in it, a note and a volume.
// Bank 0 is the shared effects bank (SD_COMMON), bank 3 the current stage's
// own (SD_ZK<stage>). The mixer plays the tone's sample pitched from its
// centre note (and fine tune, in 1/128 semitone) to the effect's note, at
// effect x tone x program volume, panned by the tone's pan, at 44100 Hz
// stereo.
//
// As the original's sound driver (decomp: dra/sound.c) and the SPU: an
// effect keys on two voices, its tone and the next (most effects are a
// slightly detuned pair); "bank 9" effects are scripts, short sequences of
// such notes a frame count apart (the gold pickup, the menu cursor, the
// sword's swish); each voice follows its tone's ADSR envelope and loops its
// sample when the sample is a looping one; effects of one kind share the
// original's channel groups (four for ordinary effects, three for scripts,
// and two single channels), so a repeated effect cuts its earlier copy.
// Voices whose instrument asks for it also go through the console's echo
// (reverb.h), as deep as the game has it at the time.
// The core decides what plays (Game::take_sound_events()); the platform
// layer owns the audio device and calls Mixer::mix.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "requiem/reverb.h"
#include "requiem/sequence.h"

namespace rq {

struct SoundBank {
  struct Tone {
    int program = 0, index = 0, sample = 0, centre = 60, fine = 0, key_min = 0, key_max = 127, volume = 127, pan = 64;
    int adsr1 = 0x80FF, adsr2 = 0x5FC0;  // the SPU envelope (0: none given: plays at full level)
    int bend_down = 0, bend_up = 0;      // how far a sequence may bend it, in semitones
    bool echo = false;                   // heard through the echo too
  };
  std::vector<Tone> tones;
  std::map<int, int> program_volume;               // by program
  std::map<int, int> program_pan;                  // by program (sequences only)
  std::vector<std::vector<int16_t>> samples;       // by sample number - 1, 44100 Hz mono
  std::vector<int> loop_start;                     // by sample number - 1: where it loops back to, -1 none
  int volume = 127;                                // the bank's master volume
  const Tone* find(int program, int index) const {
    for (const Tone& t : tones)
      if (t.program == program && t.index == index) return &t;
    return nullptr;
  }
};

struct SoundLibrary {
  struct Effect { int bank = 0, program = 0, note = 60, volume = 127, mode = 0, tone = 0, priority = 0; };
  std::map<int, Effect> effects;        // by effect id
  // Scripts (bank 9 effects: program + 1 picks one): steps of bank,
  // program, note, tone, volume and frames to wait.
  struct Step { int bank = 0, program = 0, note = 60, tone = 0, volume = 127, frames = 0; };
  std::map<int, std::vector<Step>> scripts;
  std::map<std::string, SoundBank> banks;  // by name (SD_COMMON, SD_ZKNO3, ...)
  // Tunes kept as notes (sequence.h), by music id (0x200 + n): the bank they
  // are played on, how loud, how deep an echo they bring (`reverb`, 0-127),
  // and whether the original's list has them end (the Mixer goes round anyway).
  struct Sequence { std::vector<uint8_t> bytes; std::string bank; int volume = 127, reverb = 0; bool once = false; };
  std::map<int, Sequence> sequences;
  ReverbRegisters echo{};  // the echo's setting (all zeros: none)
  // Packs' own sounds, by effect id: a recording played through once.
  struct Own { std::vector<int16_t> pcm; int rate = 44100, volume = 127; };
  std::map<int, Own> own;
  bool empty() const { return effects.empty(); }
  // The bank an effect's bank number means in a stage ("" if none).
  static std::string bank_name(int bank, const std::string& stage);
};

// Reads sfx.txt and the banks in `audio_dir` (every bank folder found);
// false if there's no effect table.
bool load_sound_library(const std::string& audio_dir, SoundLibrary& out, std::string& error);

// A pack's own sound: its effect id (0x1000 to 0x7FFF), a mono 16-bit .wav and its volume.
struct OwnSound { int id = 0; std::string file; int volume = 127; };
// Adds them to a library, after its disc's are read. How many could be read.
int add_own_sounds(const std::vector<OwnSound>& sounds, SoundLibrary& out);

// Music: the soundtrack's songs (import_music.cpp: content/music,
// music.txt and xa_NNN.wav). Music ID n (the decomp's MU_ values) is table
// entry n - 0x300; an entry either plays once and hands over to the next
// entry, which loops (then = 1), loops itself (0), or plays once (2).
// An entry that loops may name the seconds of its file where it goes back to
// and from (`loop_from`, `loop_until`): it plays from its start up to the
// second, then round between the two. The game's songs with an opening are two
// files instead. The game's own numbers end below 0x700; a pack's own songs go from there up.
struct MusicLibrary {
  struct Entry { std::string file; int volume = 64, then = 0; double loop_from = 0, loop_until = 0; };  // file: its whole path
  std::map<int, Entry> entries;  // by table entry
  bool empty() const { return entries.empty(); }
};
bool load_music_library(const std::string& music_dir, MusicLibrary& out, std::string& error);
// The songs of several folders, a later one's entries laid over the earlier
// ones'. A folder without a list is passed over (`error` says which); false
// if none has one.
bool load_music_library(const std::vector<std::string>& music_dirs, MusicLibrary& out, std::string& error);

// A song's audio, stereo interleaved, at its own rate.
// `back_to`: the frame it goes back to when it goes round.
struct MusicTrack { std::vector<int16_t> pcm; int rate = 37800; float volume = 0.5f; size_t back_to = 0; };
// Reads the song for a music ID: its first part, and the part that loops
// after it (empty if none). False if the library doesn't have it.
bool load_music(const MusicLibrary& lib, int music_id, MusicTrack& first, MusicTrack& loop);

class Mixer {
 public:
  // Effect ids that command channels 22-23, where the long loops play
  // (a waterfall): let go of them (the original's 0xA6), and set how loud
  // and from which side (its SetVolumeCommand22_23; our own number).
  // FADE_OUT and FADE_OUT_SLOW are the fades of all sound as he changes
  // stage, a game starts and he dies (0x80, 0x81). The music's own fade is
  // the game's (music_volume); here they switch the echo off.
  // RELEASE_RAIN lets go of channels 20-21, the other long loop's (the rain
  // on the Outer Wall, Death's scene). HOLD_LOOPS and RESUME_LOOPS: both
  // loops fall silent for the pause menu, and start again after it (its 0xA3
  // and 0xA7, 0xA4 and 0xA8).
  enum Command { FADE_OUT = 0x80, FADE_OUT_SLOW = 0x81, RELEASE_RAIN = 0xA1, HOLD_LOOPS = 0xA3, RESUME_LOOPS = 0xA4,
                 RELEASE_LOOP = 0xA6, LOOP_LEVEL = 0xFFF0,
                 HUSH_OWN = 0xFFF1 };  // (ours) packs' own sounds die away at once
  // (Ours too:) he is out of the deep water: its scrape and his cry stop with it.
  static constexpr int HUSH_WATER = 0xFFF2;
  // Play a song: `first` once, then `loop` over and over (or `first` again
  // if `loop` is empty and `first_loops`). An empty `first` stops the music.
  void set_music(MusicTrack first, MusicTrack loop, bool first_loops);
  // Start an effect; false if the library can't play it (unknown, or its
  // bank isn't converted).
  bool play(const SoundLibrary& lib, int effect, const std::string& stage, int volume = 127, int pan = 0);
  // Play a tune kept as notes, over and over, beside the music and the
  // effects; asked again for the one it plays, it goes on. Any other id (0:
  // none) stops it, its last notes dying away. False if nothing plays.
  bool play_sequence(const SoundLibrary& lib, int id);
  // Fill `frames` stereo frames (interleaved left, right) at 44100 Hz.
  void mix(int16_t* out, int frames);
  int voices() const { return int(voices_.size()); }
  int echo_depth() const { return depth_.now(); }  // 0-127
  bool music_paused = false;  // held where it is (the pause menu), a tune too
  float music_gain = 1.0f;    // the game's music volume (a scene's fade-out), 0-1
  float sfx_gain = 1.0f;      // the sound effects' volume (the front end's option), 0-1
  bool mono = false;          // both channels the same

 private:
  struct Voice {
    const std::vector<int16_t>* pcm = nullptr;
    int loop = -1;            // where the sample loops back to (-1 plays once)
    double pos = 0, step = 1;
    float left = 0, right = 0;
    float full_left = 0, full_right = 0;  // the same at full volume, in the middle
    int adsr1 = 0, adsr2 = 0;
    int phase = 0;            // 0 attack, 1 decay, 2 sustain, 3 release, 4 off
    int level = 0, counter = 0;
    int group = -1;           // the channel group that started it
    // A tune's: whose note it is, and what it sounds like before the
    // channel's volume, pan and bend.
    int channel = 0, program = 0, note = 0;
    const SoundBank::Tone* tone = nullptr;
    float struck = 0;
    double unbent = 1;
    bool echo = false;
  };
  // A channel group: what it plays now (an effect id) and its priority.
  struct Group { int effect = 0, priority = 0; };
  // A script running in a group: its steps, the next one, frames to wait.
  struct Running {
    const std::vector<SoundLibrary::Step>* steps = nullptr;
    size_t next = 0;
    int wait = 0, volume = 127;
    std::string stage;
    int pan = 0;
  };
  int pan_ = 0;  // the pan of the effect being keyed on
  std::vector<Voice> voices_;
  std::array<Group, 9> groups_{};       // 0-3 effects, 4-6 scripts, 7 channels 20-21, 8 channels 22-23
  std::array<Running, 3> scripts_{};
  // What the two single channels last played, to start again after a pause.
  struct Loop { int effect = 0, volume = 127, pan = 0; std::string stage; bool held = false; };
  std::array<Loop, 2> loops_{};  // channels 20-21, 22-23
  const SoundLibrary* lib_ = nullptr;
  Reverb echo_;
  EchoDepth depth_;
  int tick_ = 0;                        // output frames since the last 1/60 s
  MusicTrack music_, music_loop_;
  bool music_first_loops_ = false;
  double music_pos_ = 0;  // in frames of the playing part

  // The tune playing (sequence.cpp).
  static constexpr int kTuneGroup = 9;  // its voices' group, after groups_
  struct TuneChannel { int volume = 127, pan = 64; };
  SequenceReader tune_;
  int tune_id_ = 0;
  const SoundBank* tune_bank_ = nullptr;
  int tune_volume_ = 127;
  std::map<int, int> tune_programs_;    // the programs' volumes as it sets them
  std::array<TuneChannel, 16> tune_channels_{};
  bool tune_pedal_ = false;
  std::vector<SequenceReader::Event> tune_events_;
  void strike(int channel, int program, int note, int velocity);
  void level_tune_voice(Voice& v);
  void step_sequence();

  bool group_busy(int g) const;
  void key_off(int g);                  // release the group's voices
  void cut(int g);                      // stop them at once (keyed on again)
  static constexpr int kOwnGroup = 10;  // packs' own sounds: any number, none in another's way
  bool key_on(int group, int bank, int program, int tone, int note, int volume, const std::string& stage);
  void step_scripts();
  void level_loop(int g, int volume, int pan);
};

}  // namespace rq
