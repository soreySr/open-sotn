#pragma once
// The two films of the original's endings (END_WS.STR once Richter has been
// killed, TYK_WS.STR once he is free) and the maker's logo before the title
// (LOGO15XA.STR), kept as the importer copies them from
// the player's disc: still in the console's own compressed picture format,
// decoded one picture at a time as they are shown. Our own decoder, written
// from the public descriptions of the format (psx-spx, "MDEC" and "STR";
// the code tables are MPEG-1's). Their sound is copied beside the songs
// (music/movie_*.rqxa) and plays as a song of its own number.
//
// RQMV (little-endian): "RQMV", u32 version 1, u32 width, u32 height, u32
// sectors (how long the film runs on the disc), u32 pictures, then for each
// picture u32 the sector it is complete at, u32 its size, and its data.
//
// The disc turns at 150 sectors a second here, and a picture is shown as soon
// as it has been read, so the sectors keep both the pace (ten a picture: 15 a
// second) and the sound's place beside it.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rq {

// Gathers a film out of its raw disc sectors, in order.
class MovieCutter {
 public:
  // `last` is the last picture wanted.
  explicit MovieCutter(int last) : last_(last) {}
  // One raw 2352-byte sector; false once the last picture is complete.
  bool add(const uint8_t* raw);
  int pictures() const { return int(pictures_.size()); }
  bool has_sound() const { return sound_sectors_ > 0; }
  std::vector<uint8_t> film() const;   // an RQMV file
  std::vector<uint8_t> sound() const;  // an RQXA file (xa_audio.h)

 private:
  struct Picture { uint32_t sector = 0; std::vector<uint8_t> data; };
  int last_;
  uint32_t sectors_ = 0;
  uint32_t width_ = 0, height_ = 0;
  uint32_t number_ = 0, parts_ = 0, got_ = 0, size_ = 0;  // the picture being read
  std::vector<uint8_t> data_;
  std::vector<Picture> pictures_;
  int file_ = -1, channel_ = -1;  // whose sound sectors are kept
  uint32_t sound_sectors_ = 0;
  std::vector<uint8_t> sound_;
};

// Decodes one picture's data (versions 1 to 3 of the format) into width x
// height colours (framebuffer.h's). False if it is damaged.
bool decode_movie_picture(const uint8_t* data, size_t size, int width, int height, std::vector<uint32_t>& out);

class Movie {
 public:
  bool parse(std::vector<uint8_t> file, std::string& error);
  bool load(const std::string& path, std::string& error);
  int width() const { return width_; }
  int height() const { return height_; }
  int pictures() const { return int(pictures_.size()); }
  int length() const;           // in frames of play (60 a second)
  int picture_at(int frame) const;  // -1 before the first
  // Picture n's colours. A damaged one shows the last that was whole (null
  // if there has been none).
  const uint32_t* picture(int n) const;

 private:
  struct Picture { uint32_t sector = 0; size_t at = 0, size = 0; };
  std::vector<uint8_t> file_;
  std::vector<Picture> pictures_;
  int width_ = 0, height_ = 0;
  uint32_t sectors_ = 0;
  mutable int decoded_ = -1;
  mutable std::vector<uint32_t> shown_, next_;
};

}  // namespace rq
