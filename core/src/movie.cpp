// The endings' films; see requiem/movie.h.
#include "requiem/movie.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>

#include "requiem/framebuffer.h"
#include "requiem/xa_audio.h"

namespace rq {
namespace {

constexpr int kSectorsPerSecond = 150, kFramesPerSecond = 60;
constexpr uint32_t kMaxWidth = 640, kMaxHeight = 512, kMaxParts = 256;
constexpr size_t kPartHead = 32, kPartData = 2016;

uint32_t le16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
uint32_t le32(const uint8_t* p) { return le16(p) | le16(p + 2) << 16; }
void put32(std::vector<uint8_t>& b, uint32_t v) { for (int k = 0; k < 4; ++k) b.push_back(uint8_t(v >> (8 * k))); }

// ---- the code tables ----

// MPEG-1's codes for "this many zeros, then this level" (a sign bit follows).
// The codes of one length are consecutive numbers, from `first` up.
struct Pair { uint8_t zeros, level; };
struct CodeRow { int bits; uint32_t first; std::vector<Pair> pairs; };

const std::vector<CodeRow>& code_rows() {
  static const std::vector<CodeRow> rows = {
      {2, 0x3, {{0, 1}}},
      {3, 0x3, {{1, 1}}},
      {4, 0x4, {{0, 2}, {2, 1}}},
      {5, 0x5, {{0, 3}, {4, 1}, {3, 1}}},
      {6, 0x4, {{7, 1}, {6, 1}, {1, 2}, {5, 1}}},
      {7, 0x4, {{2, 2}, {9, 1}, {0, 4}, {8, 1}}},
      {8, 0x20, {{13, 1}, {0, 6}, {12, 1}, {11, 1}, {3, 2}, {1, 3}, {0, 5}, {10, 1}}},
      {10, 0x8, {{16, 1}, {5, 2}, {0, 7}, {2, 3}, {1, 4}, {15, 1}, {14, 1}, {4, 2}}},
      {12, 0x10, {{0, 11}, {8, 2}, {4, 3}, {0, 10}, {2, 4}, {7, 2}, {21, 1}, {20, 1},
                  {0, 9}, {19, 1}, {18, 1}, {1, 5}, {3, 3}, {0, 8}, {6, 2}, {17, 1}}},
      {13, 0x10, {{10, 2}, {9, 2}, {5, 3}, {3, 4}, {2, 5}, {1, 7}, {1, 6}, {0, 15},
                  {0, 14}, {0, 13}, {0, 12}, {26, 1}, {25, 1}, {24, 1}, {23, 1}, {22, 1}}},
      {14, 0x10, {{0, 31}, {0, 30}, {0, 29}, {0, 28}, {0, 27}, {0, 26}, {0, 25}, {0, 24},
                  {0, 23}, {0, 22}, {0, 21}, {0, 20}, {0, 19}, {0, 18}, {0, 17}, {0, 16}}},
      {15, 0x10, {{0, 40}, {0, 39}, {0, 38}, {0, 37}, {0, 36}, {0, 35}, {0, 34}, {0, 33},
                  {0, 32}, {1, 14}, {1, 13}, {1, 12}, {1, 11}, {1, 10}, {1, 9}, {1, 8}}},
      {16, 0x10, {{1, 18}, {1, 17}, {1, 16}, {1, 15}, {6, 3}, {16, 2}, {15, 2}, {14, 2},
                  {13, 2}, {12, 2}, {11, 2}, {31, 1}, {30, 1}, {29, 1}, {28, 1}, {27, 1}}},
  };
  return rows;
}

// By the next 16 bits: how many the code takes, what it means.
struct Code { uint8_t bits = 0, zeros = 0, level = 0; };
constexpr uint8_t kEndOfBlock = 0xFE, kSpelledOut = 0xFF;  // in `zeros`

const std::vector<Code>& codes() {
  static const std::vector<Code> table = [] {
    std::vector<Code> t(1 << 16);
    const auto fill = [&](uint32_t code, int bits, Code c) {
      c.bits = uint8_t(bits);
      std::fill_n(t.begin() + long(code << (16 - bits)), size_t(1) << (16 - bits), c);
    };
    for (const CodeRow& row : code_rows())
      for (size_t k = 0; k < row.pairs.size(); ++k)
        fill(row.first + uint32_t(k), row.bits, {0, row.pairs[k].zeros, row.pairs[k].level});
    fill(0b10, 2, {0, kEndOfBlock, 0});
    fill(0b000001, 6, {0, kSpelledOut, 0});
    return t;
  }();
  return table;
}

// The order a block's 64 numbers come in: diagonal by diagonal.
const std::array<uint8_t, 64>& zigzag() {
  static const std::array<uint8_t, 64> order = [] {
    std::array<uint8_t, 64> z{};
    int n = 0;
    for (int d = 0; d < 15; ++d)
      for (int k = 0; k <= d; ++k) {
        const int row = d % 2 ? k : d - k, col = d - row;
        if (row < 8 && col < 8) z[size_t(n++)] = uint8_t(row * 8 + col);
      }
    return z;
  }();
  return order;
}

// MPEG-1's own weights, by row, but for the first, which is 2 here.
constexpr uint8_t kWeights[64] = {
    2,  16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37, 19, 22, 26, 27, 29, 34, 34, 38, 22, 22, 26, 27, 29, 34, 37, 40,
    22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58, 26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83};

// ---- reading a picture ----

// The data are 16-bit words, each read from its top bit down.
class Bits {
 public:
  Bits(const uint8_t* data, size_t size) : data_(data), end_(size / 2 * 16) {}
  uint32_t peek16() const {
    const size_t w = at_ / 16;
    const uint32_t two = word(w) << 16 | word(w + 1);
    return two >> (16 - at_ % 16) & 0xFFFF;
  }
  void skip(int n) { at_ += size_t(n); }
  uint32_t take(int n) {  // up to 16
    const uint32_t v = peek16() >> (16 - n);
    skip(n);
    return n ? v : 0;
  }
  int take_signed(int n) {
    const int v = int(take(n));
    return v >> (n - 1) ? v - (1 << n) : v;
  }
  bool past_end() const { return at_ > end_; }

 private:
  uint32_t word(size_t w) const { return w * 16 < end_ ? le16(data_ + w * 2) : 0; }
  const uint8_t* data_;
  size_t at_ = 0, end_;
};

// Version 3's first number of a block: the change from the last block of its
// kind, its size in bits coded first (MPEG-1's DC sizes).
bool dc_change(Bits& in, bool bright, int& change) {
  int size = 0;
  if (bright) {
    static constexpr int kShort[4] = {1, 2, 0, 3};  // 00 01 100 101
    const uint32_t two = in.peek16() >> 14;
    if (two < 2) { size = kShort[two]; in.skip(2); }
    else if (two == 2) { size = in.peek16() >> 13 & 1 ? 3 : 0; in.skip(3); }
    else {
      in.skip(2);
      size = 4;
      while (in.take(1)) if (++size > 8) return false;
    }
  } else {
    const uint32_t two = in.take(2);
    size = int(two);
    if (two == 3) {
      while (in.take(1)) if (++size > 8) return false;
    }
  }
  change = 0;
  if (size) {
    const int v = int(in.take(size));
    change = v >> (size - 1) ? v : v - (1 << size) + 1;
  }
  return true;
}

using Block = std::array<int, 64>;

bool read_block(Bits& in, int first, int scale, Block& b) {
  b.fill(0);
  b[0] = first * kWeights[0];
  for (int n = 0;;) {
    const Code c = codes()[in.peek16()];
    if (!c.bits || in.past_end()) return false;
    in.skip(c.bits);
    if (c.zeros == kEndOfBlock) return true;
    int level;
    if (c.zeros == kSpelledOut) {
      n += int(in.take(6));
      level = in.take_signed(10);
    } else {
      n += c.zeros;
      level = in.take(1) ? -c.level : c.level;
    }
    if (++n > 63) return false;
    const size_t at = zigzag()[size_t(n)];
    b[at] = std::clamp((level * int(kWeights[at]) * scale + 4) >> 3, -1024, 1023);
  }
}

// Frequencies to brightness: the 8 x 8 inverse cosine transform, along the
// rows and then down the columns, in whole numbers.
void to_samples(Block& b) {
  // cos(k pi / 16) / 2 (and 1 / sqrt 8 for the first), in 1/8192.
  static constexpr int kCos[8] = {2896, 4017, 3784, 3406, 2896, 2276, 1567, 799};
  static const std::array<int, 64> basis = [] {
    std::array<int, 64> m{};
    for (int x = 0; x < 8; ++x)
      for (int u = 0; u < 8; ++u) {
        int a = (2 * x + 1) * u % 32;  // in sixteenths of half a turn
        if (a > 16) a = 32 - a;
        m[size_t(x * 8 + u)] = u == 0 ? kCos[0] : a == 8 ? 0 : a < 8 ? kCos[a] : -kCos[16 - a];
      }
    return m;
  }();
  Block half{};
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 8; ++x) {
      int s = 0;
      for (int u = 0; u < 8; ++u) s += basis[size_t(x * 8 + u)] * b[size_t(y * 8 + u)];
      half[size_t(y * 8 + x)] = (s + (1 << 9)) >> 10;  // three bits kept
    }
  for (int x = 0; x < 8; ++x)
    for (int y = 0; y < 8; ++y) {
      int s = 0;
      for (int v = 0; v < 8; ++v) s += basis[size_t(y * 8 + v)] * half[size_t(v * 8 + x)];
      b[size_t(y * 8 + x)] = std::clamp((s + (1 << 15)) >> 16, -128, 127);
    }
}

uint8_t byte_of(int v) { return uint8_t(std::clamp(v, 0, 255)); }

}  // namespace

bool decode_movie_picture(const uint8_t* data, size_t size, int width, int height, std::vector<uint32_t>& out) {
  if (size < 8 || width <= 0 || height <= 0 || uint32_t(width) > kMaxWidth || uint32_t(height) > kMaxHeight) return false;
  const int scale = int(le16(data + 4)), version = int(le16(data + 6));
  if (le16(data + 2) != 0x3800 || version < 1 || version > 3 || scale > 63) return false;
  Bits in(data + 8, size - 8);
  out.assign(size_t(width) * size_t(height), 0);
  int last[3] = {0, 0, 0};  // version 3: red, blue, brightness
  // Squares of 16 x 16, down each column in turn: red and blue at half size,
  // then the four quarters' brightness.
  std::array<Block, 6> b;
  for (int left = 0; left < width; left += 16)
    for (int top = 0; top < height; top += 16) {
      for (int k = 0; k < 6; ++k) {
        int first;
        if (version < 3) {
          first = in.take_signed(10);
        } else {
          int change = 0;
          if (!dc_change(in, k > 1, change)) return false;
          first = last[std::min(k, 2)] += change * 4;
        }
        if (!read_block(in, first, scale, b[size_t(k)])) return false;
        to_samples(b[size_t(k)]);
      }
      for (int y = 0; y < 16 && top + y < height; ++y)
        for (int x = 0; x < 16 && left + x < width; ++x) {
          const size_t half = size_t(y / 2 * 8 + x / 2);
          const int light = b[size_t(2 + y / 8 * 2 + x / 8)][size_t(y % 8 * 8 + x % 8)] + 128;
          const int cr = b[0][half], cb = b[1][half];
          out[size_t(top + y) * size_t(width) + size_t(left + x)] =
              rgb(byte_of(light + ((cr * 359 + 128) >> 8)), byte_of(light - ((cb * 88 + cr * 183 + 128) >> 8)),
                  byte_of(light + ((cb * 454 + 128) >> 8)));
        }
    }
  return true;
}

// ---- off the disc ----

bool MovieCutter::add(const uint8_t* raw) {
  ++sectors_;
  const uint8_t* body = raw + 24;
  if (raw[18] & 4) {  // sound: the first channel met
    if (channel_ < 0) { file_ = raw[16]; channel_ = raw[17]; }
    if (raw[16] == file_ && raw[17] == channel_) {
      ++sound_sectors_;
      sound_.push_back(raw[19]);
      sound_.insert(sound_.end(), body, body + kXaGroups * kXaGroupBytes);
    }
    return true;
  }
  if (le16(body) != 0x0160 || le16(body + 2) != 0x8001) return true;  // neither
  const uint32_t part = le16(body + 4), parts = le16(body + 6), number = le32(body + 8);
  const uint32_t w = le16(body + 16), h = le16(body + 18);
  if (!w || !h || w > kMaxWidth || h > kMaxHeight || !parts || parts > kMaxParts || part >= parts) return true;
  if (part == 0) {
    number_ = number;
    parts_ = parts;
    got_ = 0;
    size_ = le32(body + 12);
    data_.clear();
  }
  // A part out of turn: the picture is given up, and the last one stays on.
  if (number != number_ || parts != parts_ || part != got_) { parts_ = 0; return true; }
  data_.insert(data_.end(), body + kPartHead, body + kPartHead + kPartData);
  if (++got_ < parts_) return true;
  parts_ = 0;
  if (!width_) { width_ = w; height_ = h; }
  if (w == width_ && h == height_) {
    if (size_ && size_ < data_.size()) data_.resize(size_);
    pictures_.push_back({sectors_, std::move(data_)});
    data_ = {};
  }
  return int64_t(number) < last_;
}

std::vector<uint8_t> MovieCutter::film() const {
  std::vector<uint8_t> b{'R', 'Q', 'M', 'V'};
  for (uint32_t v : {1u, width_, height_, sectors_, uint32_t(pictures_.size())}) put32(b, v);
  for (const Picture& p : pictures_) {
    put32(b, p.sector);
    put32(b, uint32_t(p.data.size()));
    b.insert(b.end(), p.data.begin(), p.data.end());
  }
  return b;
}

std::vector<uint8_t> MovieCutter::sound() const {
  std::vector<uint8_t> b{'R', 'Q', 'X', 'A'};
  put32(b, 1);
  put32(b, sound_sectors_);
  b.insert(b.end(), sound_.begin(), sound_.end());
  return b;
}

// ---- playing one ----

bool Movie::parse(std::vector<uint8_t> file, std::string& error) {
  *this = Movie{};
  const auto bad = [&](const char* what) { *this = Movie{}; error = what; return false; };
  if (file.size() < 24 || std::memcmp(file.data(), "RQMV", 4) != 0 || le32(&file[4]) != 1) return bad("not a film of ours");
  const uint32_t w = le32(&file[8]), h = le32(&file[12]), count = le32(&file[20]);
  sectors_ = le32(&file[16]);
  if (!w || !h || w > kMaxWidth || h > kMaxHeight || sectors_ > 1000000 || !count) return bad("a film with no pictures, or too large");
  width_ = int(w);
  height_ = int(h);
  size_t at = 24;
  uint32_t before = 0;
  for (uint32_t n = 0; n < count; ++n) {
    if (file.size() - at < 8) return bad("the film is cut short");
    const Picture p{le32(&file[at]), at + 8, le32(&file[at + 4])};
    if (p.size > file.size() - p.at || p.sector < before || p.sector > sectors_) return bad("the film is damaged");
    before = p.sector;
    at = p.at + p.size;
    pictures_.push_back(p);
  }
  file_ = std::move(file);
  return true;
}

bool Movie::load(const std::string& path, std::string& error) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) { error = "can't open " + path; return false; }
  std::vector<uint8_t> bytes(static_cast<size_t>(f.tellg()));
  f.seekg(0);
  if (!f.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()))) { error = "can't read " + path; return false; }
  return parse(std::move(bytes), error);
}

int Movie::length() const { return int((sectors_ * kFramesPerSecond + kSectorsPerSecond - 1) / kSectorsPerSecond); }

int Movie::picture_at(int frame) const {
  const uint32_t read = uint32_t(std::max(0, frame)) * kSectorsPerSecond / kFramesPerSecond;
  const auto next = std::upper_bound(pictures_.begin(), pictures_.end(), read,
                                     [](uint32_t at, const Picture& p) { return at < p.sector; });
  return int(next - pictures_.begin()) - 1;
}

const uint32_t* Movie::picture(int n) const {
  if (n < 0 || n >= pictures()) return nullptr;
  if (n != decoded_) {
    decoded_ = n;
    const Picture& p = pictures_[size_t(n)];
    if (decode_movie_picture(file_.data() + p.at, p.size, width_, height_, next_)) std::swap(shown_, next_);
  }
  return shown_.empty() ? nullptr : shown_.data();
}

}  // namespace rq
