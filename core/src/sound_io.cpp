// Reading the converted sound files (kept apart from the mixer so the core
// can be built without a file system, as for rooms).
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "requiem/sound.h"
#include "requiem/xa_audio.h"
#include "ima_adpcm.h"

namespace rq {
namespace {

bool read_wav(const std::filesystem::path& p, std::vector<int16_t>& out, int* rate = nullptr) {
  // Read the file in one go: songs run to tens of megabytes, and a byte-by-byte
  // read stalled the game for a noticeable moment whenever the music changed.
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  if (!f) return false;
  const std::streamsize size = f.tellg();
  if (size < 44) return false;
  std::vector<char> d(static_cast<size_t>(size));
  f.seekg(0);
  if (!f.read(d.data(), size)) return false;
  if (std::string(d.data(), 4) != "RIFF") return false;
  if (rate) *rate = int(uint32_t(uint8_t(d[24])) | uint32_t(uint8_t(d[25])) << 8 | uint32_t(uint8_t(d[26])) << 16);
  // The fmt chunk's fields, where every file of ours has it.
  auto field = [&](size_t at) { return int(uint8_t(d[at])) | int(uint8_t(d[at + 1])) << 8; };
  const int coding = field(20), channels = field(22), block = field(32);
  // Find the data chunk: 16-bit PCM, or IMA ADPCM at a quarter of the size.
  size_t o = 12;
  while (o + 8 <= d.size()) {
    const uint32_t len = uint32_t(uint8_t(d[o + 4])) | uint32_t(uint8_t(d[o + 5])) << 8 |
                         uint32_t(uint8_t(d[o + 6])) << 16 | uint32_t(uint8_t(d[o + 7])) << 24;
    if (std::string(d.data() + o, 4) == "data") {
      const size_t bytes = std::min<size_t>(len, d.size() - o - 8), n = bytes / 2;
      const auto* b = reinterpret_cast<const uint8_t*>(d.data() + o + 8);
      if (coding == kWavImaAdpcm) return decode_ima_adpcm(b, bytes, channels, block, out);
      out.resize(n);
      for (size_t i = 0; i < n; ++i) out[i] = int16_t(uint16_t(b[2 * i]) | uint16_t(b[2 * i + 1]) << 8);
      return true;
    }
    o += 8 + len + (len & 1);
  }
  return false;
}

}  // namespace

bool load_sound_library(const std::string& audio_dir, SoundLibrary& out, std::string& error) {
  namespace fs = std::filesystem;
  std::ifstream sfx(fs::path(audio_dir) / "sfx.txt");
  if (!sfx) { error = "no sfx.txt in " + audio_dir; return false; }
  SoundLibrary lib;
  std::string line;
  while (std::getline(sfx, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    int id;
    SoundLibrary::Effect e;
    if (in >> id >> e.bank >> e.program >> e.note >> e.volume >> e.mode >> e.tone) {
      if (!(in >> e.priority)) e.priority = 0;
      lib.effects[id] = e;
    }
  }
  // The scripts the "bank 9" effects play (scripts.txt).
  std::ifstream scripts(fs::path(audio_dir) / "scripts.txt");
  while (std::getline(scripts, line)) {
    std::istringstream in(line);
    std::string word;
    int n;
    if (!(in >> word >> n) || word != "script") continue;
    std::vector<SoundLibrary::Step> steps;
    SoundLibrary::Step st;
    while (in >> st.bank >> st.program >> st.note >> st.tone >> st.volume >> st.frames) steps.push_back(st);
    lib.scripts[n] = std::move(steps);
  }
  std::error_code ec;
  for (const auto& dir : fs::directory_iterator(audio_dir, ec)) {
    if (!dir.is_directory()) continue;
    std::ifstream bt(dir.path() / "bank.txt");
    if (!bt) continue;
    SoundBank bank;
    int max_sample = 0;
    while (std::getline(bt, line)) {
      std::istringstream in(line);
      std::string kind;
      in >> kind;
      if (kind == "tone") {
        SoundBank::Tone t;
        if (in >> t.program >> t.index >> t.sample >> t.centre >> t.fine >> t.key_min >> t.key_max >> t.volume >> t.pan) {
          if (!(in >> t.adsr1 >> t.adsr2)) t.adsr1 = t.adsr2 = 0;  // older files: no envelope
          bank.tones.push_back(t);
          max_sample = std::max(max_sample, t.sample);
        }
      } else if (kind == "program") {
        int p, v, pan;
        if (in >> p >> v >> pan) { bank.program_volume[p] = v; bank.program_pan[p] = pan; }
      } else if (kind == "bend") {
        int p, index, down, up;
        if (in >> p >> index >> down >> up)
          for (SoundBank::Tone& t : bank.tones)
            if (t.program == p && t.index == index) { t.bend_down = down; t.bend_up = up; }
      } else if (kind == "echo") {
        int p, index;
        if (in >> p >> index)
          for (SoundBank::Tone& t : bank.tones)
            if (t.program == p && t.index == index) t.echo = true;
      } else if (kind == "sample") {
        int n, loop;
        if (in >> n >> loop && n >= 1 && n < 4096) {
          if (int(bank.loop_start.size()) < n) bank.loop_start.resize(size_t(n), -1);
          bank.loop_start[size_t(n - 1)] = loop;
        }
      } else if (kind == "bank") {
        int v, pan;
        if (in >> v >> pan) bank.volume = v;
      }
    }
    bank.samples.resize(size_t(max_sample));
    for (int i = 1; i <= max_sample; ++i) {
      char name[32];
      std::snprintf(name, sizeof name, "vag_%02d.wav", i);
      read_wav(dir.path() / name, bank.samples[size_t(i - 1)]);
    }
    lib.banks[dir.path().filename().string()] = std::move(bank);
  }
  // The echo's setting (echo.txt): the chip's 32 registers.
  std::ifstream echo(fs::path(audio_dir) / "echo.txt");
  while (std::getline(echo, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    ReverbRegisters r{};
    bool whole = true;
    for (uint16_t& v : r) whole = whole && bool(in >> v);
    if (whole && Reverb::usable(r)) lib.echo = r;
  }
  // The tunes kept as notes (sequences.txt).
  std::ifstream tunes(fs::path(audio_dir) / "sequences.txt");
  while (std::getline(tunes, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    int id, once;
    std::string file;
    SoundLibrary::Sequence s;
    if (!(in >> id >> file >> s.bank >> s.volume >> s.reverb >> once)) continue;
    std::ifstream f(fs::path(audio_dir) / file, std::ios::binary);
    if (!f) continue;
    s.bytes.assign(std::istreambuf_iterator<char>(f), {});
    s.once = once != 0;
    lib.sequences[id] = std::move(s);
  }
  out = std::move(lib);
  return true;
}

int add_own_sounds(const std::vector<OwnSound>& sounds, SoundLibrary& out) {
  int read = 0;
  for (const OwnSound& s : sounds) {
    SoundLibrary::Own own;
    own.volume = s.volume;
    if (!read_wav(s.file, own.pcm, &own.rate) || own.pcm.empty() || own.rate <= 0) continue;
    out.own[s.id] = std::move(own);
    ++read;
  }
  return read;
}

namespace {

// Ends a song at `until` seconds and has it go round from `from`. Its last
// moments fade into the ones before `from`, so nothing clicks where it turns
// back. Times that can't be are passed over: it goes round whole.
void set_loop(MusicTrack& t, double from, double until) {
  constexpr double kBlend = 0.045;  // seconds
  const size_t frames = t.pcm.size() / 2, blend = size_t(kBlend * t.rate);
  if (!(from >= 0) || !(until > from) || until * t.rate > double(frames)) return;
  const size_t back = size_t(std::lround(from * t.rate)), end = std::min(frames, size_t(std::lround(until * t.rate)));
  if (end < back + 2 * blend) return;
  t.pcm.resize(2 * end);
  t.back_to = back;
  if (back < blend) return;  // nothing before it to fade into
  for (size_t i = 0; i < blend; ++i) {
    const double turn = double(i) / double(blend) * 1.5707963267948966;
    for (size_t side = 0; side < 2; ++side) {
      int16_t& out = t.pcm[2 * (end - blend + i) + side];
      const double v = out * std::cos(turn) + t.pcm[2 * (back - blend + i) + side] * std::sin(turn);
      out = int16_t(std::clamp(std::lround(v), -32768L, 32767L));
    }
  }
}

}  // namespace

bool load_music_library(const std::string& music_dir, MusicLibrary& out, std::string& error) {
  std::ifstream f(std::filesystem::path(music_dir) / "music.txt");
  if (!f) { error = "no music.txt in " + music_dir; return false; }
  MusicLibrary lib;
  std::string line;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    int entry;
    MusicLibrary::Entry e;
    if (!(in >> entry >> e.file >> e.volume >> e.then)) continue;
    if (!(in >> e.loop_from >> e.loop_until)) e.loop_from = e.loop_until = 0;
    e.file = (std::filesystem::path(music_dir) / e.file).string();
    lib.entries[entry] = e;
  }
  out = std::move(lib);
  return true;
}

bool load_music_library(const std::vector<std::string>& music_dirs, MusicLibrary& out, std::string& error) {
  MusicLibrary all;
  bool any = false;
  for (const std::string& dir : music_dirs) {
    MusicLibrary one;
    if (!load_music_library(dir, one, error)) continue;
    any = true;
    for (auto& [entry, song] : one.entries) all.entries[entry] = std::move(song);
  }
  if (any) out = std::move(all);
  return any;
}

bool load_music(const MusicLibrary& lib, int music_id, MusicTrack& first, MusicTrack& loop) {
  const int entry = music_id - 0x300;
  const auto it = lib.entries.find(entry);
  if (it == lib.entries.end()) return false;
  auto read = [&](const MusicLibrary::Entry& e, MusicTrack& t) {
    t = MusicTrack{};
    t.volume = std::min(127, std::max(0, e.volume)) / 127.f * 0.8f;
    const std::filesystem::path path = e.file;
    if (path.extension() == ".rqxa") {  // kept compressed by the importer: decode it now
      std::ifstream f(path, std::ios::binary | std::ios::ate);
      if (!f) return false;
      std::vector<uint8_t> bytes(static_cast<size_t>(f.tellg()));
      f.seekg(0);
      if (!f.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()))) return false;
      int channels = 2;
      if (!decode_xa_song(bytes, t.pcm, t.rate, channels)) return false;
      if (channels == 1) {  // the mixer takes both sides
        std::vector<int16_t> both;
        both.reserve(t.pcm.size() * 2);
        for (int16_t v : t.pcm) both.insert(both.end(), 2, v);
        t.pcm = std::move(both);
      }
      return true;
    }
    return read_wav(path, t.pcm, &t.rate);
  };
  if (!read(it->second, first)) return false;
  if (it->second.then == 0 && it->second.loop_until > 0) set_loop(first, it->second.loop_from, it->second.loop_until);
  loop = MusicTrack{};
  if (it->second.then == 1) {
    const auto next = lib.entries.find(entry + 1);
    if (next != lib.entries.end()) read(next->second, loop);
  }
  return true;
}

}  // namespace rq
