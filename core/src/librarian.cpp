// The Master Librarian's scene; see librarian.h.
#include "requiem/librarian.h"

#include <algorithm>
#include <array>

#include "requiem/anim_pairs.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/sfx_ids.h"
#include "requiem/status.h"
#include "requiem/trig.h"

namespace rq {

namespace {

// His animations (LIB.BIN, e_shop.c's data): (frames, picture) pairs.
const GameTable<uint8_t> kGreet("librarian.greet", 6);
const GameTable<uint8_t> kTalkA("librarian.talk_a", 10);
const GameTable<uint8_t> kTalkB("librarian.talk_b", 10);
const GameTable<uint8_t> kTalkC("librarian.talk_c", 22);
const GameTable<uint8_t> kTalkD("librarian.talk_d", 14);
const GameTable<uint8_t> kTalkE("librarian.talk_e", 42);
const GameTable<uint8_t> kBow("librarian.bow", 8);
const GameTable<uint8_t> kNod("librarian.nod", 6);
const GameTable<uint8_t> kBounce("librarian.bounce", 6);
// The menu's lists: [count, entries...] for a new game, the game once
// cleared, and the PSP's; 8 bytes apart.
const GameTable<uint8_t> kMenus("librarian.menus", 24);
// The spoken lines' rows of the soundtrack's table, from Alucard's to the
// farewell: where each is, its length in frames, channel and volume, what follows.
const GameTable<std::array<uint32_t, 4>> kSpoken("librarian.lines", librarian::VO_FAREWELL - librarian::VO_INTERESTED + 1);

enum Clip { GREET, TALK_A, TALK_B, TALK_C, TALK_D, TALK_E, BOW, NOD, BOUNCE };
const GameTable<uint8_t>* clip(int which) {
  static const GameTable<uint8_t>* const all[] = {&kGreet, &kTalkA, &kTalkB, &kTalkC, &kTalkD,
                                                  &kTalkE, &kBow,   &kNod,   &kBounce};
  return all[which];
}

// The chair's steps (as numbered in the original, for the skip's rule).
enum Chair {
  C_SETUP = 0, C_WAIT = 1, C_GREET = 2, C_TALK_A, C_TALK_B, C_TALK_C, C_TALK_D, C_TALK_E,
  C_WELCOME = 9, C_BOW = 10, C_IDLE = 11, C_NOD = 12, C_STILL = 13, C_BOUNCE = 16,
};
// The guide's steps.
enum Guide {
  G_SETUP, G_LOCK, G_WALK_IN, G_AT_DOOR, G_STOP, G_MET, G_WAIT_SHOP, G_REVISIT = 8, G_WATCH, G_SETTLE, G_WAIT_AGAIN,
  G_LEAVE = 16, G_LEAVING,
};
// The menu's steps.
enum Menu { M_SETUP, M_LABELS, M_WAIT, M_OPEN, M_CHOOSE, M_SCREEN, M_FAREWELL, M_HIDE_BAR, M_CLOSE, M_FOLD, M_UNFOLD };
constexpr int kFoldFrames = 24;

constexpr int kDoorX = 0xE8, kDeskX = 0x74, kGoneX = 0xFF;
constexpr int kInsideX = 0xE0, kDoorTop = 0x60, kDoorBottom = 0xA0;  // the talk's trigger: screen x; room y
constexpr int kChairReachX = 0x38, kChairHitY = 201, kChairSeatY = 172;  // screen x; room y
constexpr int kFarewellFrames = 0x20, kOpenFrames = 0x40, kNodFrames = 0x30, kLeaveFrames = 32;
constexpr int kAxeLordHits = 64, kArcanaHits = 16, kTunicHits = 24;

// Body items (the original's numbering) as make_drop items.
int body_drop(int body) { return 0x80 + item::NUM_HAND + body; }
constexpr int kAxeLordArmor = 0x19, kRingOfArcana = 0x4B, kDraculaTunic = 0x17;

}  // namespace

void ShopVoice::say(int id) {
  const int row = id - librarian::VO_INTERESTED;
  const int length = kSpoken.loaded() && row >= 0 && row < int(kSpoken.size()) ? int(kSpoken[size_t(row)][1]) : 0;
  if (length <= 0) return;
  gap = active() ? kGap : 0;
  line = id;
  left = length + kTail;
}

void ShopVoice::update() {
  if (gap > 0) --gap;
  else if (line && --left <= 0) stop();
}

bool LibrarianScene::play(int which) {
  const GameTable<uint8_t>& t = *clip(which);
  if (!t.loaded()) return false;
  return play_pairs(anim.index, anim.timer, anim.frame, &t[0]) != 0;
}

void LibrarianScene::place_chair(int room_x, int room_y, bool alucard) {
  here = true;
  x = room_x;
  y = room_y;
  z = 0x80;
  anim = Anim{};
  flip = !alucard;
  if (!alucard) x -= 8;
  c_step = C_WAIT;
  c_timer = 0x20;
}

void LibrarianScene::spawn(int id, bool met) {
  if (id == librarian::GUIDE_ID && !guide) {
    guide = true;
    tune = true;
    g_step = met ? G_REVISIT : G_SETUP;
    g_sub = 0;
  } else if (id == librarian::MENU_ID && !menu) {
    menu = true;
    m_step = M_SETUP;
  }
}

LibrarianScene::Asks LibrarianScene::update(const View& p, uint32_t& flags, uint8_t& prizes,
                                            bool inverted_open, bool skipped, bool script_done, uint16_t tapped,
                                            uint16_t repeat) {
  Asks a;
  if (!here) return a;
  voice.update();
  // The door's trigger: the talk starts as he comes in at his door. The room is
  // two floors high with a way in below too, so the height is the room's: on the
  // screen he stands as high in either.
  if (trigger_step == 0 && p.x > kInsideX && p.room_y >= kDoorTop && p.room_y < kDoorBottom) {
    trigger_step = 1;
    a.start_script = true;
  }
  if (guide) update_guide(p, flags, a);
  // The talk skipped: he goes straight to sitting there.
  if (c_step >= C_WAIT && c_step < C_IDLE && skipped && script_done) {
    c_step = C_IDLE;
    anim.frame = 2;
  }
  update_chair(p, flags, prizes, inverted_open, a);
  if (menu) update_menu(flags, tapped, repeat, a);
  if (shop.step() == LibrarianShop::S_THANKS) voice.say(librarian::VO_THANKS);
  if (shop.active()) shop.update(flags, tapped, repeat, p.gold, a.deals, a.sounds);
  if (lists.active()) {
    LibrarianLists::Io io;
    io.status = lists_status;
    lists.update(flags, tapped, repeat, io);
    a.sounds.insert(a.sounds.end(), io.sounds.begin(), io.sounds.end());
    if (io.stop_music || io.sound_test || io.play_song >= 0) voice.stop();
    if (io.stop_music) music = 0;
    if (io.play_song >= 0) music = io.play_song;
    if (io.sound_test) tune = false;
    if (io.sound_test_over) tune = true;
    if (!lists.active()) music = -1;  // the stage's music again once the screen has shut
  }
  return a;
}

// The guide (func_us_801AFE0C): walks him to the door's mark, then on to
// the desk, and keeps him there until the shop is done.
void LibrarianScene::update_guide(const View& p, uint32_t& flags, Asks& a) {
  if (hold > 0) --hold;
  auto steer = [&](uint16_t buttons, int frames) { pad = buttons; hold = frames; };
  switch (g_step) {
    case G_SETUP:
      g_step = G_LOCK;
      break;
    case G_LOCK:
      locked = true;
      steer(BTN_LEFT, 1);
      g_step = G_WALK_IN;
      break;
    case G_WALK_IN:
      if (p.x > kDoorX) {
        steer(BTN_LEFT, 1);
        break;
      }
      flags |= librarian::F_AT_DESK;
      steer(0, 1);
      a.pin_x = kDoorX;
      g_step = G_AT_DOOR;
      break;
    case G_AT_DOOR:
      if (!(flags & librarian::F_STEP_IN)) {
        a.pin_x = kDoorX;
        steer(0, 1);
      } else if (p.x > kDeskX) {
        steer(BTN_LEFT, 1);
      } else {
        a.pin_x = kDeskX;
        steer(0, 1);
        g_step = G_STOP;
      }
      break;
    case G_STOP:
      steer(0, 1);
      g_step = G_MET;
      break;
    case G_MET:
      a.met = true;
      hold = 1;
      g_step = G_WAIT_SHOP;
      [[fallthrough]];
    case G_WAIT_SHOP:
      // Held still at the desk (the original's padSim 0x20000: Alucard
      // stays in his frozen step until the shop lets him go).
      steer(0, 1);
      if (flags & librarian::F_CLOSED) {
        flags |= librarian::F_RELEASE;
        g_step = G_LEAVE;
      } else {
        a.pin_x = kDeskX;
      }
      break;
    case G_REVISIT:
      g_step = G_WATCH;
      [[fallthrough]];
    case G_WATCH:
      if (p.x > kGoneX) {  // gone: the room's music back
        a.stop_music = true;
        tune = false;
        guide = false;
        locked = false;
        return;
      }
      if (p.x >= kDeskX + 1) break;
      if (g_sub == 0) {
        locked = true;
        steer(0, 16);
        flags |= librarian::F_AT_DESK;
        g_sub = 1;
      } else if (g_sub == 1) {
        steer(BTN_LEFT, 1);  // a step to face the desk
        g_sub = 2;
      } else {
        steer(0, 128);
        g_step = G_SETTLE;
        g_sub = 0;
      }
      a.pin_x = kDeskX;
      break;
    case G_SETTLE:
      if (hold == 0 && p.ground) {
        steer(0, 1);
        g_step = G_WAIT_AGAIN;
      }
      a.pin_x = kDeskX;
      break;
    case G_WAIT_AGAIN:
      steer(0, 1);
      if (flags & librarian::F_CLOSED) {
        flags |= librarian::F_RELEASE;
        g_step = G_LEAVE;
      }
      break;
    case G_LEAVE:
      steer(BTN_RIGHT, kLeaveFrames);
      a.stop_music = true;
      g_step = G_LEAVING;
      break;
    case G_LEAVING:
      if (hold == 0) {
        g_step = G_WATCH;
        g_sub = 0;
        locked = false;
      }
      break;
  }
}

// The librarian in his chair (EntityLibrarianChair).
void LibrarianScene::update_chair(const View& p, uint32_t& flags, uint8_t& prizes, bool inverted_open, Asks& a) {
  auto go = [&](int s) { c_step = s; anim.index = anim.timer = 0; };
  if (p.x < kChairReachX) {
    z = 0xC0;
    const bool jumped_into = c_step < C_BOUNCE && p.room_y < kChairHitY && p.vy < 0 && !p.transformed;
    if (jumped_into) {
      go(C_BOUNCE);
      if (p.high_jump && !p.high_jump_rising) a.bounce = true;
      a.sounds.push_back(sfx::QUICK_STUTTER_EXPLODE_B);
      ++total_hits;
      ++air_hits;
      struct Prize { uint8_t bit; bool earned; int item; };
      const Prize list[] = {
          {librarian::PRIZE_VESSEL, true, prize::LIFE_VESSEL},
          {librarian::PRIZE_AXE_LORD, total_hits >= kAxeLordHits, body_drop(kAxeLordArmor)},
          {librarian::PRIZE_ARCANA, air_hits >= kArcanaHits, body_drop(kRingOfArcana)},
          {librarian::PRIZE_TUNIC, air_hits >= kTunicHits && inverted_open, body_drop(kDraculaTunic)},
      };
      for (const Prize& pr : list)
        if (pr.earned && !(prizes & pr.bit)) {
          a.drops.push_back(pr.item);
          prizes |= pr.bit;
        }
    }
  } else {
    z = 0x80;
  }
  if (p.ground) air_hits = 0;

  // The talk's animations, each until the script's next flag.
  struct Beat { int step, clip; uint32_t until; int next; };
  static constexpr Beat kTalk[] = {
      {C_TALK_A, TALK_A, librarian::F_TALK_A, C_TALK_B},
      {C_TALK_B, TALK_B, librarian::F_TALK_B, C_TALK_C},
      {C_TALK_C, TALK_C, librarian::F_TALK_C, C_TALK_D},
      {C_TALK_D, TALK_D, librarian::F_TALK_D, C_TALK_E},
  };
  for (const Beat& b : kTalk)
    if (c_step == b.step) {
      play(b.clip);
      if (flags & b.until) go(b.next);
      return;
    }

  switch (c_step) {
    case C_WAIT:
      if (flags & librarian::F_GREET) {
        if (--c_timer) go(C_GREET);
      } else if (flags & librarian::F_WELCOME) {
        go(C_WELCOME);
      }
      break;
    case C_GREET:
      if (!play(GREET)) go(C_TALK_A);
      break;
    case C_TALK_E:
      if (!play(TALK_E)) go(C_IDLE);
      break;
    case C_WELCOME:
      if (!play(GREET)) go(C_BOW);
      break;
    case C_BOW:
      if (!play(BOW)) go(C_IDLE);
      break;
    case C_IDLE:
      if (flags & librarian::F_NOD) {
        go(C_NOD);
        c_timer = kNodFrames;
      }
      if (flags & librarian::F_STILL) go(C_STILL);
      break;
    case C_NOD:
      play(NOD);
      if (--c_timer == 0) {
        flags &= ~librarian::F_NOD;
        anim.frame = 2;
        go(C_IDLE);
      }
      if (flags & librarian::F_STILL) {
        anim.frame = 2;
        go(C_STILL);
      }
      break;
    case C_BOUNCE: {
      play(BOUNCE);
      // Up with Alucard (his screen y less 0x1C) until he lands back.
      const int seat = kChairSeatY;  // room px
      if (p.transformed) {
        vy = std::min(vy + FX(0.375), FX(7.0));
        y += fx_floor(vy);
      } else {
        if (p.high_jump && !p.high_jump_rising) a.bounce = true;
        y = p.room_y - 0x1C;
        vy = p.vy;
      }
      if (y >= seat) {
        y = seat;
        anim.frame = 2;
        go(C_WAIT);
      }
      break;
    }
    default:
      break;
  }
}

// The shop's first menu (func_us_801B15C0).
void LibrarianScene::update_menu(uint32_t& flags, uint16_t tapped, uint16_t repeat, Asks& a) {
  switch (m_step) {
    case M_SETUP: {
      entries.clear();
      // A new game's list, or the finished game's with the sound test, without
      // Tactics: its recorded fights can't be played yet, so it isn't sold.
      const size_t at = finished ? 16 : 8;
      if (kMenus.loaded())
        for (int i = 0; i < kMenus[at] && i < 7; ++i)
          if (const int e = kMenus[at + 1 + size_t(i)]; e != librarian::TACTICS) entries.push_back(e);
      if (entries.empty()) entries = {librarian::EXIT};
      rows_h = int(entries.size()) * 8 + 4;
      m_step = M_LABELS;
      break;
    }
    case M_LABELS:
      m_step = M_WAIT;
      break;
    case M_WAIT:
      if (flags & librarian::F_MENU) {
        m_step = M_OPEN;
        m_t = m_angle = m_sel = 0;
      }
      break;
    case M_OPEN:
      ++m_t;
      m_angle += 0x40;
      if (m_t == kOpenFrames) m_step = M_CHOOSE;
      break;
    case M_CHOOSE:
      if (repeat & BTN_DOWN) {
        if (m_sel < int(entries.size()) - 1) { ++m_sel; a.sounds.push_back(sfx::UI_MOVE); }
      } else if (repeat & BTN_UP) {
        if (m_sel > 0) { --m_sel; a.sounds.push_back(sfx::UI_MOVE); }
      }
      if (tapped & BTN_JUMP) {
        a.sounds.push_back(sfx::UI_CONFIRM);
        const int e = entries[size_t(m_sel)];
        if (e == librarian::EXIT) {
          m_step = M_FAREWELL;
          m_sub = 0;
          break;
        }
        if (e != librarian::SOUND_TEST) voice.say(librarian::VO_INTERESTED);
        if (e == librarian::BUY || e == librarian::SELL_GEM) {
          flags |= librarian::F_SCREEN;
          shop.open(e == librarian::SELL_GEM, holdings);
          m_step = M_FOLD;
          m_t = 0;
        } else if (e == librarian::TACTICS || e == librarian::ENEMY_LIST || e == librarian::SOUND_TEST) {
          flags |= librarian::F_SCREEN;
          lists.open(e == librarian::TACTICS      ? LibrarianLists::TACTICS
                     : e == librarian::ENEMY_LIST ? LibrarianLists::ENEMIES
                                                  : LibrarianLists::SOUNDS);
          m_step = M_FOLD;
          m_t = 0;
        }
      } else if (tapped & BTN_BACKDASH) {
        a.sounds.push_back(sfx::UI_CONFIRM);
        m_step = M_FAREWELL;
        m_sub = 0;
      }
      break;
    case M_FOLD:  // the card folds to the chosen entry and moves aside
      if (++m_t >= kFoldFrames) {
        flags &= ~librarian::F_MENU;
        m_step = M_SCREEN;
      }
      break;
    case M_SCREEN:  // the screen is up; it hands back the flag as it shuts
      if (flags & librarian::F_MENU) m_step = M_UNFOLD;
      break;
    case M_UNFOLD:
      if (--m_t == 0) {
        m_step = M_CHOOSE;
        m_t = kOpenFrames;  // the card whole again
      }
      break;
    case M_FAREWELL:
      if (m_sub == 0) {
        voice.say(librarian::VO_FAREWELL);
        m_timer = kFarewellFrames;
        m_sub = 1;
      } else if (--m_timer == 0) {
        flags |= librarian::F_CLOSED;
        locked = false;
        m_step = M_HIDE_BAR;
      }
      break;
    case M_HIDE_BAR:
      m_angle = 0;
      m_t = kOpenFrames;
      m_step = M_CLOSE;
      break;
    case M_CLOSE:
      --m_t;
      m_angle += 0x40;
      if (m_t == 0) {
        flags &= ~librarian::F_MENU;
        m_step = M_WAIT;
      }
      break;
    default:
      break;
  }
}

bool LibrarianScene::card(int (&cx)[4], int (&cy)[4], bool& face) const {
  if (!menu || m_step < M_OPEN || m_step == M_WAIT || m_step == M_SCREEN || m_step >= M_FOLD) return false;
  if (m_step == M_CLOSE && m_t == 0) return false;
  const int h = rows_h;
  const int full_w = std::min(m_t * kCardHalfW / 0x20, kCardHalfW);
  const int full_h = std::min(m_t * h / 0x20, h);
  const int c = icos(m_angle);
  const int turn_w = m_t * kCardHalfW / 0x40 * c / 0x1000;
  const int turn_h = m_t * h / 0x40 * c / 0x1000;
  const bool opening = m_step <= M_FAREWELL;
  // Opening, corners 1 and 2 reach out first and 0 and 3 turn after them;
  // shutting, 0 and 3 stay out and 1 and 2 turn in.
  const int out_a = opening ? 1 : 3, out_b = opening ? 2 : 0;
  const int turn_a = opening ? 0 : 2, turn_b = opening ? 3 : 1;
  const int sign = opening ? 1 : -1;
  cx[out_a] = kCardX + full_w;  cy[out_a] = kCardY - sign * full_h;
  cx[out_b] = kCardX - full_w;  cy[out_b] = kCardY + sign * full_h;
  cx[turn_a] = kCardX - turn_w; cy[turn_a] = kCardY - sign * turn_h;
  cx[turn_b] = kCardX + turn_w; cy[turn_b] = kCardY + sign * turn_h;
  face = !(m_angle >= 0x400 && m_angle < 0xC00) && !(m_step == M_CLOSE && m_angle >= 0xC00);
  if (m_step == M_CHOOSE || m_step == M_FAREWELL) face = true;
  return true;
}

bool LibrarianScene::title(int (&cx)[4], int (&cy)[4], int (&u)[4], int (&v)[4]) const {
  if (!menu || (m_step != M_FOLD && m_step != M_SCREEN && m_step != M_UNFOLD)) return false;
  const int t = m_t, h = rows_h, row = m_sel * 16;
  // The first two rows go left and down to the screen's corner; the rest
  // straight down. All but the two lists' titles narrow by a third of t
  // (the original's first three rows; Tactics, the third, is left out).
  const bool aside = m_sel < 2;
  const int dy = t * ((aside ? h + 0x18 : h + 0x40) - row) / kFoldFrames;
  const int dx = aside ? t * -0x98 / kFoldFrames : 0;
  const int chosen = m_sel < int(entries.size()) ? entries[size_t(m_sel)] : librarian::EXIT;
  const bool wide = chosen == librarian::ENEMY_LIST || chosen == librarian::SOUND_TEST;
  const int trim = wide ? 0 : t / 3;
  const int top = t * (row + 2) / kFoldFrames, cut = t * (2 * h - (row + 0x15)) / kFoldFrames;
  const int x0 = dx + 0x96 + trim, x1 = dx + 0xEA - trim;
  const int y0 = kCardY - h + top + dy, y1 = kCardY + h - cut + dy;
  const int u0 = trim, u1 = 2 * kCardHalfW - trim, v0 = top, v1 = 2 * h - cut;
  cx[0] = cx[2] = x0; cx[1] = cx[3] = x1;
  cy[0] = cy[1] = y0; cy[2] = cy[3] = y1;
  u[0] = u[2] = u0; u[1] = u[3] = u1;
  v[0] = v[1] = v0; v[2] = v[3] = v1;
  return true;
}

uint32_t LibrarianScene::hash() const {
  uint32_t h = uint32_t(here) | uint32_t(trigger_step) << 1 | uint32_t(g_step) << 4 | uint32_t(c_step) << 10 |
               uint32_t(m_step) << 16 | uint32_t(m_sel) << 20 | uint32_t(guide) << 24 | uint32_t(menu) << 25;
  h = h * 31 + uint32_t(y) * 7 + uint32_t(anim.frame) + uint32_t(total_hits) * 131 + uint32_t(m_t) * 17;
  if (shop.active()) h = h * 31 + shop.hash();
  if (lists.active()) h = h * 31 + lists.hash();
  return h;
}

}  // namespace rq
