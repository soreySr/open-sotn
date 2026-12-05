#pragma once
// Reading the player's own disc image (.cue with its .bin tracks), for the
// importer. Nothing here knows about the game: it reads CD sectors and the
// ISO 9660 file system on the first track, as any disc reader would.
//
// A .bin holds raw 2352-byte sectors. Data sectors on a PlayStation disc are
// mode 2: a 12-byte sync, a 4-byte header, an 8-byte subheader, then either
// 2048 bytes of data (form 1, ordinary files) or 2324 (form 2, streamed
// audio and video).
#include <cstdint>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace rq {

class DiscImage {
 public:
  static constexpr int kRawSector = 2352;
  static constexpr int kDataSize = 2048;   // form 1
  static constexpr int kForm2Size = 2324;  // form 2

  struct Track {
    int number = 0;
    bool audio = false;
    std::string file;       // the .bin holding it (full path)
    int64_t file_offset = 0;  // byte where the track's INDEX 01 starts in that file
    int sectors = 0;        // length in sectors
  };

  struct Entry {
    std::string path;       // "BIN/DRA.BIN" (upper case, no ";1")
    uint32_t lba = 0;       // first sector, on the data track
    uint32_t size = 0;      // bytes, as the directory gives it
    bool directory = false;
    // Streamed (XA audio, video: form 2 or interleaved sectors) or CD audio:
    // read as whole raw 2352-byte sectors rather than 2048-byte payloads.
    bool raw = false;
    bool cd_audio = false;  // its sectors are on an audio track
  };

  // Opens a .cue and the .bin files it names (beside it). False with the
  // reason if anything is missing or not understood.
  bool open(const std::string& cue_path, std::string& error);

  const std::vector<Track>& tracks() const { return tracks_; }
  // Every file and folder on the data track, by path.
  const std::map<std::string, Entry>& files() const { return files_; }
  const Entry* find(const std::string& path) const;

  // One raw 2352-byte sector, by its address on the whole disc (sector 0 is
  // the start of the first file; later files follow on).
  bool read_raw(uint32_t lba, uint8_t* out);
  // A file's contents. Ordinary files: their 2048-byte payloads, cut to the
  // size the directory gives. Streamed and CD audio files: their whole raw
  // sectors (size / 2048 of them), the usual way such files are copied.
  bool read_file(const Entry& e, std::vector<uint8_t>& out, std::string& error);
  bool read_file(const std::string& path, std::vector<uint8_t>& out, std::string& error);

  // The volume's identifier (from the primary volume descriptor).
  const std::string& volume_id() const { return volume_id_; }

 private:
  bool read_dir(uint32_t lba, uint32_t size, const std::string& prefix, int depth, std::string& error);

  // Where each disc sector is: the .bin files in order, each a run of sectors.
  struct Span { std::string file; uint32_t first = 0, sectors = 0; };
  std::vector<Span> spans_;
  std::vector<Track> tracks_;
  std::map<std::string, Entry> files_;
  std::map<std::string, std::unique_ptr<std::ifstream>> streams_;
  std::string volume_id_;
};

// Parses cue sheet text. `dir` is the folder the .bin names are relative to.
// Track lengths are filled in by DiscImage::open from the file sizes.
bool parse_cue(const std::string& text, const std::string& dir, std::vector<DiscImage::Track>& out,
               std::string& error);

}  // namespace rq
