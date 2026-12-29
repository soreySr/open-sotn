#pragma once
// Hands the mixer the song the game asks for (Game::music_id).
//
// Songs are read on a worker thread, so the game never waits on the disk: the
// song before plays on until the next one is ready (a few frames). Silence
// needs no reading and doesn't wait: asked for no song, the mixer loses the
// one it has at once, before the volume can be set anew. A song asked for and
// then no longer wanted is dropped when it has been read.
#include <chrono>
#include <functional>
#include <future>
#include <utility>

#include "requiem/sound.h"

namespace rq {

class SongFeed {
 public:
  struct Song { bool ok = false, loops = false; MusicTrack first, loop; };
  using Reader = std::function<Song(int)>;  // called on the worker thread
  explicit SongFeed(Reader read) : read_(std::move(read)) {}

  // Every frame, with the mixer held: the song wanted now (0: none).
  void update(Mixer& mixer, int wanted) {
    Song song;
    int got = 0;
    if (reading_.valid() && reading_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
      song = reading_.get();
      got = reading_id_;
    }
    if (wanted == playing_) return;
    if (!wanted || got == wanted) {
      if (!wanted || !song.ok) song = Song{};
      mixer.set_music(std::move(song.first), std::move(song.loop), song.loops);
      playing_ = wanted;
    } else if (!reading_.valid()) {
      reading_id_ = wanted;
      reading_ = std::async(std::launch::async, read_, wanted);
    }
  }

 private:
  Reader read_;
  std::future<Song> reading_;  // (its end waits for a song still being read)
  int reading_id_ = 0;
  int playing_ = 0;  // what the mixer has
};

// Reads songs from the packs' music.
inline SongFeed::Reader song_reader(const MusicLibrary& lib) {
  return [&lib](int id) {
    SongFeed::Song song;
    song.ok = load_music(lib, id, song.first, song.loop);
    const auto entry = lib.entries.find(id - 0x300);
    song.loops = song.ok && song.loop.pcm.empty() && entry != lib.entries.end() && entry->second.then == 0;
    return song;
  };
}

}  // namespace rq
