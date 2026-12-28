// Importing the sound effects: every sound bank on the disc decoded into
// the disc pack's audio/<BANK>/vag_NN.wav (16-bit mono) and bank.txt, the
// effect table (audio/sfx.txt) and the bank-9 effects' note scripts
// (audio/scripts.txt); and the tunes kept as notes (audio/seq_NNN.seq,
// sequences.txt); and the console's echo setting (audio/echo.txt). Where things are comes from content/importer/sounds.json.
//
// A bank is a .VH header ("pBAV": programs, the tones in each, every
// sample's size) and a .VB body of samples in the console's 4-bit ADPCM:
// 16-byte blocks of a shift/filter byte, a flags byte and 28 samples.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/json.h"
#include "requiem/reverb.h"
#include "requiem/sequence.h"

namespace rq {
namespace {
namespace fs = std::filesystem;

uint32_t num(const Json& v) {
  if (v.is_number()) return uint32_t(v.n);
  return uint32_t(std::stoul(v.as_string("0"), nullptr, 0));
}

int u8_at(const std::vector<uint8_t>& b, size_t o) { return o < b.size() ? b[o] : 0; }
int u16_at(const std::vector<uint8_t>& b, size_t o) { return u8_at(b, o) | u8_at(b, o + 1) << 8; }
int s16_at(const std::vector<uint8_t>& b, size_t o) { return int16_t(u16_at(b, o)); }

struct Sample {
  std::vector<int16_t> pcm;
  int loop_start = -1;  // in samples; -1: the sample has no loop point
  bool loops = false;   // its end block jumps back to the loop point
};

// The prediction filters: each new sample adds (previous * a + the one
// before * b) / 64 to its scaled 4-bit value.
constexpr int kFilter[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};

Sample decode_adpcm(const uint8_t* data, size_t size) {
  Sample s;
  int prev1 = 0, prev2 = 0;
  for (size_t b = 0; b + 16 <= size; b += 16) {
    const int head = data[b], flags = data[b + 1];
    const int shift = head & 15, filter = std::min(head >> 4, 4);
    if ((flags & 4) && s.loop_start < 0) s.loop_start = int(s.pcm.size());
    for (int i = 0; i < 28; ++i) {
      const int byte = data[b + 2 + size_t(i / 2)];
      int n = (i & 1) ? byte >> 4 : byte & 15;
      if (n >= 8) n -= 16;
      int v = (n * 4096) >> std::min(shift, 12);
      v += (prev1 * kFilter[filter][0] + prev2 * kFilter[filter][1] + 32) >> 6;
      v = std::clamp(v, -32768, 32767);
      s.pcm.push_back(int16_t(v));
      prev2 = prev1;
      prev1 = v;
    }
    if (flags & 1) {  // the sample's last block
      s.loops = (flags & 2) != 0;
      break;
    }
  }
  return s;
}

bool write_wav(const fs::path& path, const std::vector<int16_t>& pcm, int rate) {
  std::vector<uint8_t> b;
  auto u16 = [&](uint32_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); };
  auto u32 = [&](uint32_t v) { u16(v & 0xFFFF); u16(v >> 16); };
  auto tag = [&](const char* t) { b.insert(b.end(), t, t + 4); };
  const uint32_t bytes = uint32_t(pcm.size()) * 2;
  tag("RIFF"); u32(36 + bytes); tag("WAVE");
  tag("fmt "); u32(16); u16(1); u16(1); u32(uint32_t(rate)); u32(uint32_t(rate) * 2); u16(2); u16(16);
  tag("data"); u32(bytes);
  for (int16_t v : pcm) u16(uint16_t(v));
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
  return bool(f);
}

// A tone's play mode: heard through the echo too.
constexpr int kEchoes = 4;

// One bank: its samples as WAV files and bank.txt (the bank's volume and
// pan, each sample's loop start, the tones and the programs).
bool write_bank(const std::string& name, const std::vector<uint8_t>& vh, const std::vector<uint8_t>& vb,
                const fs::path& audio, int rate, bool bends, int& echoing, std::string& message) {
  if (vh.size() < 32 + 16 * 128 || std::string(vh.begin(), vh.begin() + 4) != "pBAV") {
    message = name + ": skipped (not a sound bank header)";
    return true;
  }
  const int programs_n = u16_at(vh, 18), samples_n = u16_at(vh, 22), volume = vh[24], pan = vh[25];
  const size_t tones_at = 32 + 16 * 128, sizes_at = tones_at + 32 * 16 * size_t(programs_n);
  if (sizes_at + 512 > vh.size()) {
    message = name + ": skipped (header too short)";
    return true;
  }
  const fs::path dest = audio / name;
  std::error_code ec;
  fs::create_directories(dest, ec);
  std::ostringstream t;
  t << "# tone program index sample centre fine key_min key_max volume pan adsr1 adsr2\n"
    << "# sample N LOOP_START (-1: plays once)   bank VOLUME PAN\n"
    << "bank " << volume << ' ' << pan << '\n';
  size_t pos = 0;
  for (int i = 1; i <= samples_n; ++i) {
    const size_t size = size_t(u16_at(vh, sizes_at + 2 * size_t(i))) * 8;
    const size_t have = pos < vb.size() ? std::min(size, vb.size() - pos) : 0;
    const Sample s = decode_adpcm(vb.data() + std::min(pos, vb.size()), have);
    pos += size;
    char file[16];
    std::snprintf(file, sizeof file, "vag_%02d.wav", i);
    if (!write_wav(dest / file, s.pcm, rate)) { message = "cannot write " + (dest / file).string(); return false; }
    t << "sample " << i << ' ' << (s.loops && s.loop_start >= 0 ? s.loop_start : -1) << '\n';
  }
  std::map<int, int> seen;  // each program's tones are numbered in order
  std::ostringstream bend, echo;
  for (int k = 0; k < programs_n * 16; ++k) {
    const size_t o = tones_at + 32 * size_t(k);
    const int sample = s16_at(vh, o + 22);
    if (sample <= 0) continue;
    const int program = s16_at(vh, o + 20);
    bend << "bend " << program << ' ' << seen[program] << ' ' << int(vh[o + 12]) << ' ' << int(vh[o + 13]) << '\n';
    if (vh[o + 1] & kEchoes) { echo << "echo " << program << ' ' << seen[program] << '\n'; ++echoing; }
    t << "tone " << program << ' ' << seen[program]++ << ' ' << sample << ' ' << int(vh[o + 4]) << ' ' << int(vh[o + 5])
      << ' ' << int(vh[o + 6]) << ' ' << int(vh[o + 7]) << ' ' << int(vh[o + 2]) << ' ' << int(vh[o + 3]) << ' '
      << u16_at(vh, o + 16) << ' ' << u16_at(vh, o + 18) << '\n';
  }
  for (int p = 0; p < 128; ++p) {
    const size_t o = 32 + 16 * size_t(p);
    if (p < programs_n || vh[o]) t << "program " << p << ' ' << int(vh[o + 1]) << ' ' << int(vh[o + 4]) << '\n';
  }
  if (bends) t << "# bend program index down up (semitones)\n" << bend.str();
  if (!echo.str().empty()) t << "# echo program index (heard through the echo too)\n" << echo.str();
  std::ofstream f(dest / "bank.txt", std::ios::binary | std::ios::trunc);
  f << t.str();
  if (!f) { message = "cannot write bank.txt for " + name; return false; }
  message = name + ": " + std::to_string(samples_n) + " samples";
  return true;
}

// The tunes kept as notes. One that isn't as expected is left out, and said
// so: the game plays without it.
bool write_sequences(DiscImage& disc, const Memory& dra, const Json& cfg, const fs::path& audio, std::string& error) {
  std::ostringstream list;
  list << "# id file bank volume echo once\n";
  const uint32_t table = num(cfg["sequence_table"]);
  for (const auto& [name, tune] : cfg["sequences"].o) {
    const uint32_t id = uint32_t(std::stoul(name, nullptr, 0)), row = table + 3 * (id & 0xFF);
    const std::string path = tune["file"].as_string();
    std::vector<uint8_t> notes;
    std::string why;
    if (!disc.read_file(path, notes, why)) {
    } else if (!SequenceReader{}.open(notes)) {
      why = "not a sequence";
    } else if (!dra.has(row, 3) || int(dra.u8(row + 2) >> 4) != tune["bank_number"].as_int()) {
      why = "its settings are not where expected in DRA.BIN";
    }
    if (!why.empty()) {
      std::printf("audio: tune %s left out: %s: %s\n", name.c_str(), path.c_str(), why.c_str());
      continue;
    }
    char file[24];
    std::snprintf(file, sizeof file, "seq_%03x.seq", unsigned(id));
    std::ofstream f(audio / file, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(notes.data()), std::streamsize(notes.size()));
    if (!f) { error = std::string("cannot write ") + file; return false; }
    const int volume = int(dra.u8(row)), echo = int(dra.u8(row + 1)), once = (dra.u8(row + 2) & 15) ? 0 : 1;
    list << id << ' ' << file << ' ' << tune["bank"].as_string() << ' ' << volume << ' ' << echo << ' ' << once << '\n';
    std::printf("audio: tune %s: %zu bytes, volume %d, echo %d, %s\n", name.c_str(), notes.size(), volume, echo, once ? "once" : "round and round");
  }
  std::ofstream f(audio / "sequences.txt", std::ios::binary | std::ios::trunc);
  f << list.str();
  if (!f) { error = "cannot write sequences.txt"; return false; }
  return true;
}

// The setting of the echo unit the game picks as it starts: 32 registers in
// a table of the console's own sound library. Left out, and said so, if what
// is there isn't one: the game then plays without an echo.
bool write_echo(DiscImage& disc, const Json& cfg, const fs::path& audio, std::string& error) {
  const std::string path = cfg["file"].as_string();
  const size_t at = num(cfg["offset"]) + size_t(cfg["entry_bytes"].as_int()) * size_t(cfg["entry"].as_int()) + 4;
  std::vector<uint8_t> bytes;
  ReverbRegisters r{};
  std::string why;
  std::error_code ec;
  fs::remove(audio / "echo.txt", ec);
  if (disc.read_file(path, bytes, why)) {
    if (at + 2 * r.size() <= bytes.size())
      for (size_t k = 0; k < r.size(); ++k) r[k] = uint16_t(u16_at(bytes, at + 2 * k));
    // Its longest delay all but fills the memory the setting is known to take.
    const int units = int(num(cfg["memory"])) / 8, longest = Reverb::usable(r) ? *std::max_element(r.begin() + 10, r.begin() + 30) : 0;
    if (longest > units || longest < units - 8) why = "no echo setting where expected";
  }
  if (!why.empty()) {
    std::printf("audio: echo left out: %s: %s\n", path.c_str(), why.c_str());
    return true;
  }
  std::ofstream f(audio / "echo.txt", std::ios::binary | std::ios::trunc);
  f << "# the echo's setting: the sound chip's 32 registers from 0x1F801DC0 on\n";
  for (size_t k = 0; k < r.size(); ++k) f << (k ? " " : "") << r[k];
  f << '\n';
  if (!f) { error = "cannot write echo.txt"; return false; }
  std::printf("audio: echo setting %d\n", cfg["entry"].as_int());
  return true;
}

}  // namespace

bool import_sounds(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  Json cfg;
  {
    std::ifstream f(fs::path(content_dir) / "importer" / "sounds.json", std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (!f || !parse_json(ss.str(), cfg, error)) { error = "importer/sounds.json: " + error; return false; }
  }
  std::vector<uint8_t> dra_bytes;
  if (!disc.read_file("DRA.BIN", dra_bytes, error)) return false;
  const Memory dra{&dra_bytes, kDraBase};
  const fs::path audio = fs::path(pack_dir) / "audio";
  std::error_code ec;
  fs::create_directories(audio, ec);

  // The effect table.
  const uint32_t table = num(cfg["sfx_table"]), end = num(cfg["sfx_table_end"]), first = num(cfg["sfx_first"]);
  if (!dra.has(table, end - table)) { error = "the sound-effect table is outside DRA.BIN"; return false; }
  const uint32_t count = (end - table) / 7;
  for (const Json& a : cfg["sfx_anchors"].a) {
    const uint32_t id = num(a.a[0]);
    const uint32_t e = table + 7 * (id - first);
    if (id < first || id - first >= count || dra.u8(e) != uint32_t(a.a[1].as_int()) || dra.u8(e + 1) != uint32_t(a.a[2].as_int())) {
      error = "the sound-effect table is not where expected: is this the US disc?";
      return false;
    }
  }
  std::ostringstream sfx;
  sfx << "# id bank program note volume mode tone priority\n";
  const int script_bank = cfg["script_bank"].as_int();
  int scripts_n = 1;  // (the highest script an effect names) + 2
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t e = table + 7 * i;
    sfx << first + i << ' ' << int(dra.u8(e)) << ' ' << int(dra.u8(e + 1)) << ' ' << int(dra.u8(e + 2)) << ' '
        << int(int8_t(dra.u8(e + 3))) << ' ' << int(dra.u8(e + 4)) << ' ' << int(dra.u8(e + 5)) << ' ' << int(dra.u8(e + 6))
        << '\n';
    if (dra.u8(e) == script_bank) scripts_n = std::max(scripts_n, int(dra.u8(e + 1)) + 2);
  }
  {
    std::ofstream f(audio / "sfx.txt", std::ios::binary | std::ios::trunc);
    f << sfx.str();
    if (!f) { error = "cannot write sfx.txt"; return false; }
  }

  // The note scripts.
  std::ostringstream sc;
  sc << "# script N then per step: bank program note tone volume frames\n";
  for (int n = 0; n < scripts_n; ++n) {
    const uint32_t at = num(cfg["scripts"]) + 4 * uint32_t(n);
    if (!dra.has(at, 4)) break;
    uint32_t p = dra.u32(at);
    if (!dra.has(p)) break;
    std::string steps;
    for (int k = 0; k < cfg["script_max_steps"].as_int() && dra.has(p, 6) && dra.u8(p) != 0xFF; ++k, p += 6)
      for (uint32_t j = 0; j < 6; ++j) steps += (steps.empty() ? "" : " ") + std::to_string(int8_t(dra.u8(p + j)));
    sc << "script " << n << ' ' << steps << '\n';
  }
  {
    std::ofstream f(audio / "scripts.txt", std::ios::binary | std::ios::trunc);
    f << sc.str();
    if (!f) { error = "cannot write scripts.txt"; return false; }
  }

  // Every bank: those with a header file of their own, then those whose
  // header is inside DRA.BIN.
  const int rate = cfg["sample_rate"].as_int();
  std::map<std::string, std::string> banks;  // name -> path without .VH
  for (const auto& [path, entry] : disc.files()) {
    if (entry.directory || path.size() < 3 || path.compare(path.size() - 3, 3, ".VH") != 0) continue;
    const size_t slash = path.find_last_of('/');
    banks[path.substr(slash == std::string::npos ? 0 : slash + 1, path.size() - 3 - (slash == std::string::npos ? 0 : slash + 1))] =
        path.substr(0, path.size() - 3);
  }
  int done = 0, echoing = 0;  // echoing: the instruments heard through the echo
  std::string message;
  std::set<std::string> tuned;  // the banks a tune plays on
  for (const auto& [id, tune] : cfg["sequences"].o) tuned.insert(tune["bank"].as_string());
  for (const auto& [name, base] : banks) {
    std::vector<uint8_t> vh, vb;
    if (!disc.read_file(base + ".VH", vh, error) || !disc.read_file(base + ".VB", vb, error)) return false;
    if (!write_bank(name, vh, vb, audio, rate, tuned.count(name) > 0, echoing, message)) { error = message; return false; }
    ++done;
  }
  for (const auto& [name, spec] : cfg["dra_banks"].o) {
    const uint32_t at = num(spec.a[0]);
    if (!dra.has(at)) { error = name + ": header outside DRA.BIN"; return false; }
    const std::vector<uint8_t> vh(dra_bytes.begin() + long(at - kDraBase), dra_bytes.end());
    const std::string body = spec.a[1].as_string();
    const auto found = std::find_if(disc.files().begin(), disc.files().end(), [&](const auto& kv) {
      const size_t slash = kv.first.find_last_of('/');
      return kv.first.substr(slash == std::string::npos ? 0 : slash + 1) == body;
    });
    if (found == disc.files().end()) { error = name + ": " + body + " is not on the disc"; return false; }
    std::vector<uint8_t> vb;
    if (!disc.read_file(found->first, vb, error)) return false;
    if (!write_bank(name, vh, vb, audio, rate, tuned.count(name) > 0, echoing, message)) { error = message; return false; }
    ++done;
  }
  if (!write_sequences(disc, dra, cfg, audio, error) || !write_echo(disc, cfg["echo"], audio, error)) return false;
  std::printf("audio: %u effects, %d scripts, %d sound banks, %d instruments with echo\n", count, scripts_n, done, echoing);
  return true;
}

}  // namespace rq
