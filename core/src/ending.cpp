// The endings after Richter's death; see ending.h.
#include "requiem/ending.h"

#include <algorithm>
#include <fstream>
#include <sstream>

#include "requiem/anim_pairs.h"

namespace rq {

namespace {

// The cues the script and the actors trade.
constexpr uint32_t LIGHT = 1 << 0, SAID = 1 << 1, HE_COMES = 1 << 2, HE_GOES = 1 << 3, SHE_NEARS = 1 << 4,
                   SHE_TURNS = 1 << 5, SHE_GOES = 1 << 6;
// The disc's animations (cutscene.json, "sel": actor_anims), in its order.
enum Poses : int { POSES_UNUSED, HE_RUNS, HE_TURNS, HE_STOPS, HE_STANDS, SHE_RUNS, SHE_LOOKS, SHE_WALKS };

constexpr int HIS_BACK = 0x8E, SHE_STANDS = 0xC, SHE_STIRS = 0x2C, SHE_SETS_OFF = 0x20;
constexpr int SPACE = 0x8140;
constexpr int GAP_ENTRY = 6, GAP_SECTION = 12, FIRST_COLUMN = 36;
constexpr int FOOT = 240;  // the credits come up from here

}  // namespace

// ---- the credits ----

bool parse_credits(const std::string& text, CreditsText& out, std::string& error) {
  CreditsText t;
  std::istringstream in(text);
  std::string row;
  for (int n = 1; std::getline(in, row); ++n) {
    if (!row.empty() && row.back() == '\r') row.pop_back();
    if (row.empty() || row[0] == '#') continue;
    std::istringstream words(row);
    std::string kind;
    CreditsText::Line line;
    const auto bad = [&](const char* what) { error = "credits line " + std::to_string(n) + ": " + what; return false; };
    if (!(words >> kind >> line.column) || line.column < 0 || line.column > 255) return bad("wants a kind, a column and its text");
    if (kind == "entry") line.gap = GAP_ENTRY;
    else if (kind == "section") line.gap = GAP_SECTION;
    else if (kind != "line" && kind != "first") return bad("the kind is first, line, entry or section");
    std::string s;
    words.get();  // the space before the text
    std::getline(words, s);
    for (size_t i = 0; i < s.size(); ++i) {
      if (s[i] != '\\') { line.letters.push_back(ascii_to_sjis(uint8_t(s[i])) ? ascii_to_sjis(uint8_t(s[i])) : SPACE); continue; }
      if (i + 1 < s.size() && s[i + 1] == '\\') { line.letters.push_back(ascii_to_sjis('\\')); ++i; continue; }
      if (i + 5 >= s.size() || s[i + 1] != 'x' || s.find_first_not_of("0123456789abcdefABCDEF", i + 2) < i + 6)
        return bad("\\ starts \\\\ or \\xHHHH");
      line.letters.push_back(std::stoi(s.substr(i + 2, 4), nullptr, 16));
      i += 5;
    }
    t.lines.push_back(std::move(line));
  }
  out = std::move(t);
  return true;
}

bool load_credits(const std::string& path, CreditsText& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "can't open " + path; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  return parse_credits(ss.str(), out, error);
}

void CreditsRoll::start(const CreditsText* text) {
  *this = CreditsRoll{};
  text_ = text;
  int top = FOOT;
  for (const CreditsText::Line& l : text->lines) {
    top += l.gap;
    tops_.push_back(top);
    top += kLineStep;
  }
  line_ = 1;  // the first is set whole, with the second's heading, on the first frame
}

int CreditsRoll::line_y(size_t line) const { return line < tops_.size() ? tops_[line] - risen_ : FOOT; }

// The roll itself, and the wait for a line's worth of room.
void CreditsRoll::rise() {
  if (room_in_ == 0) {
    setting_ = true;
    room_in_ = kFramesPerPx * kLineStep;
  }
  --room_in_;
  if (tick_ == 0) { ++risen_; tick_ = kFramesPerPx; }
  --tick_;
}

bool CreditsRoll::step() {
  if (hold_) return --hold_ > 0;
  if (tops_.empty()) return false;
  if (setting_) {
    const auto& lines = text_->lines;
    if (line_ < lines.size() && letter_ < lines[line_].letters.size()) {
      ++letter_;
    } else {  // the next line's heading, or the end: the roll waits a frame
      letter_ = 0;
      setting_ = false;
      if (++line_ >= lines.size()) hold_ = kLastHold;
      else room_in_ += kFramesPerPx * lines[line_].gap;
      return true;
    }
  }
  rise();
  return true;
}

uint32_t CreditsRoll::hash() const {
  return uint32_t(risen_) ^ uint32_t(line_) << 12 ^ uint32_t(letter_) << 22 ^ uint32_t(hold_ + room_in_ * 5 + tick_) * 2654435761u;
}

// ---- the cliff ----

namespace {

// Without a disc: a roll of our own.
const char* const kOwnCredits =
    "first 36 REQUIEM\n"
    "section 24 no disc imported\n"
    "line 0 \nline 0 \nline 0 \nline 0 \nline 0 \nline 0 \n";

int toward(int from, int step) { return from < 0 ? std::min(0, from + step) : from; }

}  // namespace

void Ending::start(Kind which, const CutsceneData* data, const CreditsText* text, const Dialogue::Glyphs* letters) {
  *this = Ending{};
  kind = which;
  data_ = data;
  scripted_ = data && !data->empty();
  text_ = text;
  if (!text_ || text_->lines.empty()) {
    std::string error;
    parse_credits(kOwnCredits, own_text_, error);
    text_ = nullptr;  // own_text_ (which moves with this)
  }
  talk.glyphs = letters;
  phase = Phase::Whiteout;
  white = 255;
}

bool Ending::play(Actor& a, int which) {
  if (!data_ || size_t(which) >= data_->anims.size() || data_->anims[size_t(which)].size() < 2) return false;
  return play_pairs(a.pose, a.pose_timer, a.frame, data_->anims[size_t(which)].data()) != 0;
}

void Ending::step(bool skip) {
  sounds.clear();
  const int was = age_++;
  switch (phase) {
    case Phase::Whiteout:
      white -= 4;
      if (white < 5) {
        white = 0;
        age_ = 0;
        if (film_.pictures()) {
          phase = Phase::Film;
          stream = kind == Kind::Freed ? kFreedFilmSound : kFilmSound;
        } else {
          begin_cliff();
        }
      }
      break;
    case Phase::Film:
      if (!skip && age_ < film_.length()) break;
      stream = 0;
      film_ = Movie{};
      begin_cliff();
      break;
    case Phase::Cliff: step_cliff(); break;
    case Phase::Credits:
      if (was == 0) roll.start(text_ ? text_ : &own_text_);
      else if (!roll.step()) phase = Phase::Fade;
      break;
    case Phase::Fade:
      dark = std::min(255, dark + 2);
      if (dark >= 254) { dark = 255; phase = Phase::Over; }
      break;
    default: break;
  }
}

void Ending::begin_cliff() {
  if (kind == Kind::Freed) { phase = Phase::Over; return; }
  phase = Phase::Cliff;
  dark = 255;
  slide = -64 * 65536;
  age_ = 0;
  alucard = Actor{};
  alucard.here = kind == Kind::Worst;
  alucard.x = fx_from_int(kind == Kind::Worst ? 128 : 0);
  alucard.y = 159;
  alucard.frame = HIS_BACK;
  maria = Actor{};
  if (kind == Kind::Bad) maria = {true, true, fx_from_int(128), 160, kMariaSet, SHE_STANDS, 0, 0, 0};
  if (scripted_) {
    talk.start(*data_, 0, true);
    if (const auto v = data_->vars.find("ending"); v != data_->vars.end()) talk.vars[v->second] = int(kind);
  }
}

void Ending::step_cliff() {
  // The scene's course first, then the two of them, then the talk.
  if (beat_ == Dusk && dark >= 254) {
    phase = Phase::Credits;
    dark = 0;
    age_ = 0;
    return;
  }
  const bool begun = age_ > 1;  // (its first frame only sets things out)
  if (age_ > 2 && beat_ != Dusk) slide = toward(slide, kind == Kind::Worst ? 0x2000 : 0x4000);
  const bool light = dark < 5;
  if (beat_ == Dawn && light) {
    beat_ = Talking;
    cues |= kind == Kind::Bad ? LIGHT | HE_COMES : LIGHT;
  } else if (beat_ == Talking && kind == Kind::Worst) {
    cues |= LIGHT;  // alone, it keeps being given
  }
  if (beat_ == Talking && (cues & SAID)) {
    beat_ = Dusk;
    if (kind == Kind::Worst) alucard.step = 1;  // he turns and leaves
  }
  move_alucard();
  if (maria.here) move_maria();
  if (scripted_ && begun) {
    const int before = talk.last_stream;
    talk.update(*data_, cues, false);
    sounds = talk.sfx;
    if (talk.last_stream != before) stream = talk.last_stream;
  } else if (!scripted_ && beat_ == Talking) {
    timetable();
  }
  if (beat_ == Dawn && begun) dark -= 2;
  else if (beat_ == Dusk) ++dark;
  ripple = (ripple + 0x40) & 0xFFF;
}

// With no script to follow: long enough to see each of their moves.
void Ending::timetable() {
  struct Cue { int at; uint32_t cue; };
  static constexpr Cue kAlone[] = {{300, SAID}};
  static constexpr Cue kBoth[] = {{300, SHE_NEARS}, {400, HE_GOES}, {500, SHE_TURNS}, {560, SHE_GOES}, {640, SAID}};
  const auto run = [&](const auto& list) {
    for (const Cue& c : list)
      if (age_ == c.at) cues |= c.cue;
  };
  if (kind == Kind::Worst) run(kAlone);
  else run(kBoth);
}

void Ending::move_alucard() {
  constexpr fx kRun = FX(1.5);
  Actor& a = alucard;
  const auto on = [&](int step) { a.step = step; a.pose = a.pose_timer = 0; };
  if (kind == Kind::Worst) {  // 0 his back to us, 1 turning, 2 running off, 3 there
    if (a.step == 0) { a.frame = HIS_BACK; return; }
    if (a.step > 2) return;
    a.flip = true;
    if (a.step == 2) play(a, HE_RUNS);
    else if (!play(a, HE_TURNS)) on(2);
    a.x -= kRun;
    if (a.step == 2 && fx_floor(a.x) < 64) a.step = 3;
    return;
  }
  // With her: 0 running where he is, 1 running on, 2 stopping, 3 standing in
  // the wind, 4 turning, 5 running off, 6 there.
  switch (a.step) {
    case 0:
      a.here = true;
      play(a, HE_RUNS);
      if (cues & HE_COMES) a.step = 1;
      break;
    case 1:
      play(a, HE_RUNS);
      a.x += kRun;
      if (fx_floor(a.x) > 72) on(2);
      break;
    case 2:
      if (!play(a, HE_STOPS)) on(3);
      break;
    case 3:
      play(a, HE_STANDS);
      if (cues & HE_GOES) on(4);
      break;
    case 4:
      a.flip = true;
      if (!play(a, HE_TURNS)) on(5);
      a.x -= kRun;
      break;
    case 5:
      play(a, HE_RUNS);
      a.x -= kRun;
      if (fx_floor(a.x) < 32) a.step = 6;
      break;
    default: break;
  }
}

void Ending::move_maria() {
  constexpr fx kWalk = FX(0.75);
  Actor& m = maria;
  const auto on = [&](int step, int set, int frame) {
    m.step = step;
    m.set = set;
    m.frame = frame;
    m.pose = m.pose_timer = 0;
  };
  // 0 looking away, 1 a step nearer him, 2 watching him go, 3 looking round,
  // 4 still, 5 setting off, 6 running after him, 7 there.
  switch (m.step) {
    case 0:
      if (cues & SHE_NEARS) on(1, kMariaWalkSet, SHE_STIRS);
      break;
    case 1:
      m.x -= kWalk;
      if (!play(m, SHE_WALKS)) on(2, kMariaSet, SHE_STANDS);
      break;
    case 2:
      if (cues & SHE_TURNS) { m.flip = false; on(3, kMariaWalkSet, SHE_STIRS); }
      break;
    case 3:
      if (!play(m, SHE_LOOKS)) on(4, kMariaSet, SHE_STANDS);
      break;
    case 4:
      if (cues & SHE_GOES) { m.flip = true; on(5, kMariaWalkSet, SHE_STIRS); }
      break;
    case 5:
      if (!play(m, SHE_LOOKS)) on(6, kMariaSet, SHE_SETS_OFF);
      m.x -= kWalk;
      break;
    case 6:
      play(m, SHE_RUNS);
      m.x -= 2 * kWalk;
      if (fx_floor(m.x) < 32) m.step = 7;
      break;
    default: break;
  }
}

uint32_t Ending::hash() const {
  uint32_t h = 2166136261u;
  for (int k : {int(kind), int(phase), white, dark, slide, int(cues), int(beat_), age_, int(alucard.x), alucard.step, alucard.frame,
                int(maria.x), maria.step, maria.frame, talk.step, int(talk.pc), talk.next_char_x, stream, int(roll.hash())})
    h = (h ^ uint32_t(k)) * 16777619u;
  return h;
}

}  // namespace rq
