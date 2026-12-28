#pragma once
// The familiars: the bat, the ghost, the faerie, the demon and the sword
// that fly with Alucard once their card is found and switched on. One is out
// at a time. Each hovers behind his shoulder, turns when he turns, and has a
// trade of its own that improves with its level (Status::familiars); what
// each one does is told at the top of its file (familiar_bat.cpp and so on).
//
// The behaviour follows the original (sotn-decomp: src/servant; US). Its
// numbers (waits, reach, poses, places) are game tables read from the disc,
// named "fam."; without them a familiar only hovers.
//
// A familiar sees the game through a FamiliarContext, filled every frame by
// the game (game_familiar.cpp), and asks for things the same way.
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "requiem/fixed.h"
#include "requiem/fx_draw.h"
#include "requiem/game_tables.h"
#include "requiem/hand_shots.h"

namespace rq {

struct Room;
struct Player;
struct Status;
struct ItemDb;
struct Relics;

// Something a familiar may go for.
struct FamiliarTarget {
  uint32_t id = 0;
  int x = 0, y = 0;      // room px
  int hp = 0;
  bool turned = false;   // faces right
  bool wasteful = false; // one that shrugs its blows off: only a green familiar tries
};

// A spoken line: the music fades out, the line is said, the music comes back.
struct FamiliarVoice {
  int line = 0;          // the music id being said or about to be
  int fade = 0, left = 0;  // frames of the fade still to run, then of the line
  bool active() const { return line != 0; }
  bool speaking() const { return line && !fade; }
  void say(int id);
  void stop() { *this = FamiliarVoice{}; }
  void update() {
    if (!line) return;
    if (fade > 0) --fade;
    else if (--left <= 0) stop();
  }
  static constexpr int kFade = 16;
};

// The faerie's song, "Nocturne", sung to him in a chair: the area's music
// fades out, she sings it once, the area's music starts again. Cut short,
// it fades out first.
struct FamiliarSong {
  int in = 0, left = 0, out = 0;  // frames still to run of the fade before it, of the song, of its own fade
  bool active() const { return in || left || out; }
  bool sung() const { return !in && (left || out); }
  bool begin();                   // false when the disc has no such song
  void cut();
  void stop() { *this = FamiliarSong{}; }
  void update() {
    if (in > 0) --in;
    else if (out > 0) { if (--out == 0) stop(); }
    else if (left > 0) --left;
  }
  static constexpr int kFade = 16, kId = 0x33F;
};

struct FamiliarSound { int id = 0, volume = 0x7F, pan = 0; };

struct FamiliarContext {
  const Room* room = nullptr;
  Player* player = nullptr;
  Status* status = nullptr;
  const ItemDb* items = nullptr;
  int origin_x = 0, origin_y = 0;   // where the original's 256 px screen sits in the room
  int camera_x = 0, camera_y = 0;   // where its camera would be (for the events)
  uint32_t clock = 0;
  int whose = 0;                    // which familiar is out (Familiar::Kind)
  bool calm = true;                 // no scene is leading him
  bool moving = false;              // he is on the move and nothing stops him
  bool restless = false;            // or doing anything but standing about
  bool fired = false;               // the bat's fireball left him this frame
  bool save_or_scene = false;       // in a save room, or somewhere it should come quietly
  int margin = 0;                   // how much wider than the original's the picture is, each side
  bool dead = false;                // his health is gone (and nothing has saved him yet)
  bool poisoned = false;
  bool sword_given = false;         // the sword has made him its gift,
  bool sword_thanked = false;       // and has been called back since
  uint16_t hurt_by = 0;             // the element of a blow that landed on him this frame
  std::vector<FamiliarTarget> targets;
  FamiliarVoice* voice = nullptr;
  FamiliarSong* song = nullptr;
  bool may_sing = false;            // the area's own music is on, and nothing is in its way
  std::function<int()> random;      // 0-0x7FFF
  std::function<HitStats(int spell)> strike;  // a familiar's attack at its level
  std::function<bool(int flag)> flag;         // the castle's flags, by the original's number
  std::function<bool(int relic)> found;
  // What it asks of the game.
  std::vector<FamiliarSound> sounds;
  struct Spot { int x = 0, y = 0; };
  std::vector<Spot> fireballs;      // the bat's, let go from here
  int shake = 0;                    // frames
  bool hold_world = false;          // everything else stands still
  bool saving = false;              // it is about to raise him: his death waits
  bool restored = false;            // and has
  int drink = 0;                    // a potion of this kind takes effect on him
  bool wake_stone = false;          // the stone he was turned to breaks
  bool busy = false;                // in the middle of a talk: no pausing
  bool put_away = false;            // the card is switched off
  bool give_sword = false;          // the Sword Familiar weapon
  bool thanked = false;             // sword_thanked from here on
  void sound(int id, int volume = 0x7F, int pan = 0) { sounds.push_back({id, volume, pan}); }
  int level(int which) const;
};

// The familiars' pose lists: each pose a time and a picture, ending with a
// loop, a stop or another animation. A picture's number also names its
// hitbox.
class FamiliarPoses {
 public:
  FamiliarPoses(const GameTable<uint16_t>& poses, const GameTable<uint32_t>& anims, uint32_t first)
      : poses_(poses), anims_(anims), first_(first) {}
  int start(int anim) const;
  int time(int at) const { return at < count() ? poses_[size_t(at) * 2] : kStop; }
  int picture(int at) const { return at < count() ? poses_[size_t(at) * 2 + 1] & 0x1FF : 1; }
  int box(int at) const { return at < count() ? poses_[size_t(at) * 2 + 1] >> 9 : 0; }
  int link(int at) const { return at < count() ? poses_[size_t(at) * 2 + 1] : 0; }
  static constexpr int kStop = 0xFFFF, kNext = 0xFFFE;

 private:
  int count() const { return poses_.loaded() ? int(poses_.size() / 2) : 0; }
  const GameTable<uint16_t>& poses_;
  const GameTable<uint32_t>& anims_;
  uint32_t first_;
};

struct FamiliarAnim {
  int anim = -1, pose = 0, timer = 0;
  void play(int n) { if (n != anim) { anim = n; pose = 0; timer = 0; started_ = false; } }
  void restart(int n) { anim = -1; play(n); }
  enum Result { RUNNING, ENDED, CHAINED };  // ended: holding its last pose
  Result step(const FamiliarPoses& p);
  int picture(const FamiliarPoses& p) const { return p.picture(p.start(anim) + pose); }
  int box(const FamiliarPoses& p) const { return p.box(p.start(anim) + pose); }

 private:
  bool started_ = false;
};

// One thing it strikes with this frame. `arm`: which of the things it may
// have about at once, each with its own count of when an enemy can be hit
// again.
struct FamiliarBlow { Rect box; HitStats stats; int from_x = 0, arm = 0; };
constexpr int kFamiliarArms = 4;

// Headings: 4096 a turn, anticlockwise from facing right, y down the screen.
namespace heading {
int to(int from_x, int from_y, int to_x, int to_y);
int turn(int now, int wanted, int most);  // the short way round
int length(int dx, int dy);
}  // namespace heading

class Familiar {
 public:
  enum Kind { NONE = -1, BAT, GHOST, FAERIE, DEMON, SWORD };
  enum Arrival { CALLED, ARRIVED };  // switched on in the menu, or into a room with him
  static std::unique_ptr<Familiar> make(int kind);
  virtual ~Familiar() = default;

  void arrive(FamiliarContext& c, Arrival how);
  // Once a frame, after Alucard has moved.
  void update(FamiliarContext& c);
  virtual bool great_spell(FamiliarContext&) { return false; }  // Sword Brothers
  virtual uint32_t hash() const;

  FxList look;                       // what it looks like this frame
  std::vector<FamiliarBlow> blows;   // what it strikes this frame
  fx x = 0, y = 0;                   // room px, 16.16
  bool right = false;                // facing right

 protected:
  virtual void act(FamiliarContext& c) = 0;
  virtual void on_event(FamiliarContext&, int) {}
  // Behind his shoulder: how far back and up it hovers.
  virtual int gap() const = 0;
  virtual int height() const = 0;

  int px() const { return fx_floor(x); }
  int py() const { return fx_floor(y); }
  void move() { x += vx; y += vy; }
  // In a save room it waits beside the way in instead of behind him.
  static bool resting(const FamiliarContext& c);
  int rest_x(const FamiliarContext& c) const;
  FamiliarContext::Spot perch(const FamiliarContext& c, int gap, int height) const;
  // Turns to travel only if its place is well behind it, and back to his
  // facing when it gets there.
  void face_like_him(const FamiliarContext& c, int place_x, int slack = 31);
  // Its place drifting about a little loop beside `at` (the faerie's and the
  // demon's way of hovering).
  FamiliarContext::Spot wander(FamiliarContext& c, FamiliarContext::Spot at);
  // Flying to a place, how fast by how far off it is (past the last pace, a
  // quarter of the way a frame). Returns the distance before the move.
  struct Pace { int within; fx speed; int turn; };
  int approach(FamiliarContext::Spot to, const Pace* pace, int paces);
  int approach(FamiliarContext::Spot to, fx speed, int turn);
  int distance(FamiliarContext::Spot to) const { return heading::length(to.x - px(), to.y - py()); }
  static constexpr Pace kHoverPace[] = {{40, FX(0.5), 0x20}, {60, FX(1.0), 0x40}, {100, FX(2.0), 0x60}, {256, FX(4.0), 0x80}};
  static constexpr Pace kStroll[] = {{60, FX(0.5), 0x40}, {100, FX(1.0), 0x60}, {0x7FFFFFFF, FX(2.0), 0x80}};
  // The next enemy: one it has never gone for, then the others in turn.
  // `may`: which it would go for; `again`: which of them more than once.
  using Pick = std::function<bool(const FamiliarTarget&)>;
  uint32_t next_target(FamiliarContext& c, const Pick& may, const Pick& again);
  static const FamiliarTarget* find(const FamiliarContext& c, uint32_t id);
  void strike(const HitStats& stats, int half_w, int half_h, int dx = 0, int dy = 0);

  fx vx = 0, vy = 0;
  int step = 0, timer = 0;
  int facing_ = 0, turn_ = 0x20;  // its heading, and how far it can turn in a frame
  int sway_ = -1;                 // where in its loop it is; -1 not chosen yet
  FamiliarAnim anim;
  uint32_t target = 0, last_target_ = 0;
  Arrival how_ = ARRIVED;

 private:
  void watch_events(FamiliarContext& c);
  std::vector<uint32_t> met_;
  struct Watch { int row = 0, wait = 0; };
  std::vector<Watch> watches_;
  bool watching_ = false;
};

constexpr uint32_t kFamiliarProgram = 0x80170000;  // where the tables' addresses count from
constexpr int familiar_palette(int which, int n) { return 0x7000 + which * 16 + n; }

std::unique_ptr<Familiar> make_bat_familiar();
std::unique_ptr<Familiar> make_ghost_familiar();
std::unique_ptr<Familiar> make_faerie_familiar();
std::unique_ptr<Familiar> make_demon_familiar();
std::unique_ptr<Familiar> make_sword_familiar();

}  // namespace rq
