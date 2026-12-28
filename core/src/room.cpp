// All player character sprites and animations are allowed to be imported for the
//test purpose of this project

#include "requiem/room.h"

#include <cstdlib>

#include "requiem/collision.h"

namespace rq {
namespace {

std::string_view trim_right(std::string_view s) {
  while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

bool code_for_char(char ch, uint8_t& code) {
  switch (ch) {
    case '.': case ' ': case 'P': case 'E': case 'R': code = col::EMPTY; return true;
    case '#': code = col::BLOCK; return true;
    case '=': code = col::FLOOR_ONLY; return true;
    case '-': code = col::DROP_THROUGH; return true;
    case '^': code = col::SPIKES; return true;
    case '%': code = col::GRATE; return true;
    case '~': code = col::WATER; return true;
    case '/': code = col::SLOPE45_R; return true;
    case '\\': code = col::SLOPE45_L; return true;
    case 'a': code = col::SLOPE22_R0; return true;
    case 'b': code = col::SLOPE22_R1; return true;
    case 'A': code = col::SLOPE22_L0; return true;
    case 'B': code = col::SLOPE22_L1; return true;
    case 'w': code = col::SLOPE11_R0; return true;
    case 'x': code = col::SLOPE11_R1; return true;
    case 'y': code = col::SLOPE11_R2; return true;
    case 'z': code = col::SLOPE11_R3; return true;
    case 'W': code = col::SLOPE11_L0; return true;
    case 'X': code = col::SLOPE11_L1; return true;
    case 'Y': code = col::SLOPE11_L2; return true;
    case 'Z': code = col::SLOPE11_L3; return true;
    case 'k': code = col::CEIL45_R; return true;
    case 'K': code = col::CEIL45_L; return true;
    case 'm': code = col::CEIL22_R0; return true;
    case 'n': code = col::CEIL22_R1; return true;
    case 'M': code = col::CEIL22_L0; return true;
    case 'N': code = col::CEIL22_L1; return true;
    default: return false;
  }
}

int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace

bool parse_room_text(std::string_view text, Room& out, std::string& error) {
  Room room;
  std::vector<std::string_view> grid;
  enum { Header, Chars, Codes, Fg, Bg } mode = Header;
  std::vector<std::string_view> fg_rows, bg_rows;
  bool have_spawn = false, have_size = false;
  int line_no = 0;

  while (!text.empty()) {
    const size_t nl = text.find('\n');
    std::string_view line = text.substr(0, nl);
    text = (nl == std::string_view::npos) ? std::string_view{} : text.substr(nl + 1);
    ++line_no;

    if (mode == Header) {
      line = trim_right(line);
      if (line.empty() || line[0] == '#') continue;
      if (line == "---") { mode = Chars; continue; }
      if (line == "---codes") { mode = Codes; continue; }
      if (line.substr(0, 5) == "name ") { room.name = std::string(line.substr(5)); continue; }
      if (line == "lightning") { room.lightning = true; continue; }
      if (line.substr(0, 9) == "backdrop ") { room.backdrop = std::string(line.substr(9)); if (room.backdrop == "sky") room.backdrop.clear(); continue; }
      if (line == "save_room") { room.save_room = true; continue; }
      if (line == "loading_room") { room.loading_room = true; continue; }
      if (line == "hide_on_map") { room.hide_on_map = true; continue; }
      if (line.substr(0, 11) == "exit right ") { room.exit_right = std::string(line.substr(11)); continue; }
      if (line.substr(0, 5) == "swap ") {
        // swap NAME TX TY CODE PIC (code and picture in hex)
        const std::string rest(line.substr(5));
        Room::TileSwap t;
        size_t a = rest.find(' ');
        t.name = rest.substr(0, a);
        int vals[4] = {0, 0, 0, 0}, n = 0;
        while (a != std::string::npos && n < 4) {
          while (a < rest.size() && rest[a] == ' ') ++a;
          size_t b = rest.find(' ', a);
          const std::string tok = rest.substr(a, b == std::string::npos ? std::string::npos : b - a);
          int v = 0;
          bool ok = !tok.empty();
          for (char ch : tok) {
            const int d = (ch >= '0' && ch <= '9') ? ch - '0' : (ch >= 'a' && ch <= 'f') ? ch - 'a' + 10
                        : (ch >= 'A' && ch <= 'F') ? ch - 'A' + 10 : -1;
            if (d < 0 || (n < 2 && d > 9)) { ok = false; break; }
            v = v * (n < 2 ? 10 : 16) + d;
          }
          if (!ok) break;
          vals[n++] = v;
          a = b;
        }
        if (t.name.empty() || n != 4) {
          error = "line " + std::to_string(line_no) + ": expected 'swap NAME TX TY CODE PIC'";
          return false;
        }
        t.tx = vals[0]; t.ty = vals[1]; t.code = uint8_t(vals[2]); t.picture = uint16_t(vals[3]);
        room.swaps.push_back(t);
        continue;
      }
      if (line.substr(0, 9) == "gfx_bank ") {
        const std::string v(line.substr(9));
        if (v.empty() || v.find_first_not_of("0123456789") != std::string::npos) {
          error = "line " + std::to_string(line_no) + ": expected 'gfx_bank N'";
          return false;
        }
        room.gfx_bank = std::stoi(v);
        continue;
      }
      if (line.substr(0, 15) == "colour_program ") {
        const std::string v(line.substr(15));
        if (v.empty() || v.size() > 4 || v.find_first_not_of("0123456789") != std::string::npos) {
          error = "line " + std::to_string(line_no) + ": expected 'colour_program N'";
          return false;
        }
        room.colour_program = std::stoi(v);
        continue;
      }
      if (line.substr(0, 8) == "layer_z ") {
        int z[2] = {-1, -1}, n = 0;
        std::string_view rest = line.substr(8);
        while (n < 2) {
          while (!rest.empty() && rest[0] == ' ') rest.remove_prefix(1);
          if (rest.empty() || rest[0] < '0' || rest[0] > '9') break;
          int v = 0;
          while (!rest.empty() && rest[0] >= '0' && rest[0] <= '9') { v = v * 10 + (rest[0] - '0'); rest.remove_prefix(1); }
          z[n++] = v;
        }
        if (n != 2) {
          error = "line " + std::to_string(line_no) + ": expected 'layer_z FG BG'";
          return false;
        }
        room.fg_z = z[0];
        room.bg_z = z[1];
        continue;
      }
      if (line.substr(0, 7) == "object ") {
        // object NAME X Y PARAMS
        std::string_view rest = line.substr(7);
        const size_t sp = rest.find(' ');
        Room::Object o;
        o.name = std::string(rest.substr(0, sp));
        int nums[5] = {0, 0, 0, -1, 0}, n = 0;
        if (sp != std::string_view::npos) {
          rest = rest.substr(sp);
          while (!rest.empty() && n < 5) {
            while (!rest.empty() && rest[0] == ' ') rest.remove_prefix(1);
            bool neg = false;
            if (!rest.empty() && rest[0] == '-') { neg = true; rest.remove_prefix(1); }
            if (rest.empty() || rest[0] < '0' || rest[0] > '9') break;
            int v = 0;
            while (!rest.empty() && rest[0] >= '0' && rest[0] <= '9') { v = v * 10 + (rest[0] - '0'); rest.remove_prefix(1); }
            nums[n++] = neg ? -v : v;
          }
        }
        if (o.name.empty() || (n != 3 && n != 5)) {
          error = "line " + std::to_string(line_no) + ": expected 'object NAME X Y PARAMS [SLOT MODE]'";
          return false;
        }
        o.x = nums[0]; o.y = nums[1]; o.params = nums[2]; o.slot = nums[3]; o.mode = nums[4];
        room.objects.push_back(o);
        continue;
      }
      if (line.substr(0, 6) == "enemy ") {
        // enemy KIND X Y [PARAMS]
        std::string_view rest = line.substr(6);
        const size_t sp = rest.find(' ');
        Room::EnemySpawn e;
        e.kind = std::string(rest.substr(0, sp));
        bool ok = sp != std::string_view::npos && !e.kind.empty();
        int nums[3] = {0, 0, 0}, n = 0;
        if (ok) {
          rest = rest.substr(sp);
          while (!rest.empty() && n < 3) {
            while (!rest.empty() && rest[0] == ' ') rest.remove_prefix(1);
            bool neg = false;
            if (!rest.empty() && rest[0] == '-') { neg = true; rest.remove_prefix(1); }
            if (rest.empty() || rest[0] < '0' || rest[0] > '9') break;
            int v = 0;
            while (!rest.empty() && rest[0] >= '0' && rest[0] <= '9') { v = v * 10 + (rest[0] - '0'); rest.remove_prefix(1); }
            nums[n++] = neg ? -v : v;
          }
        }
        if (!ok || n < 2) {
          error = "line " + std::to_string(line_no) + ": expected 'enemy KIND X Y [PARAMS]'";
          return false;
        }
        e.x = nums[0];
        e.y = nums[1];
        e.params = nums[2];
        room.enemies.push_back(e);
        continue;
      }
      if (line.substr(0, 5) == "size " || line.substr(0, 6) == "spawn " || line.substr(0, 4) == "map ") {
        const std::string s(line);
        const char* p = s.c_str() + (line[1] == 'i' ? 5 : line[1] == 'a' ? 4 : 6);
        // Two whitespace-separated integers (hand-rolled so the browser build
        // needs no C library number parsing).
        auto read_int = [](const char*& q) {
          while (*q == ' ' || *q == '\t') ++q;
          bool neg = false;
          if (*q == '-') { neg = true; ++q; }
          long v = 0;
          while (*q >= '0' && *q <= '9') v = v * 10 + (*q++ - '0');
          return neg ? -v : v;
        };
        const long a = read_int(p);
        const long b = read_int(p);
        if (line[1] == 'i') { room.width = int(a); room.height = int(b); have_size = true; }
        else if (line[1] == 'a') { room.map_x = int(a); room.map_y = int(b); room.has_map = true; }
        else { room.spawn_tx = int(a); room.spawn_ty = int(b); have_spawn = true; }
        continue;
      }
      error = "line " + std::to_string(line_no) + ": unknown header '" + std::string(line) + "'";
      return false;
    }
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty()) continue;
    auto read_int = [](const char*& q) {
      while (*q == ' ' || *q == '\t') ++q;
      int v = 0;
      while (*q >= '0' && *q <= '9') v = v * 10 + (*q++ - '0');
      return v;
    };
    if (mode != Chars && line.substr(0, 5) == "---fg") {
      const std::string s(line.substr(5));
      const char* p = s.c_str();
      room.fg_flags = read_int(p);
      mode = Fg;
      continue;
    }
    if (mode != Chars && line.substr(0, 5) == "---bg") {
      const std::string s(line.substr(5));
      const char* p = s.c_str();
      room.bg_width = read_int(p);
      room.bg_height = read_int(p);
      room.bg_scroll_mode = read_int(p);
      room.bg_flags = read_int(p);
      mode = Bg;
      continue;
    }
    if (mode == Fg) fg_rows.push_back(line);
    else if (mode == Bg) bg_rows.push_back(line);
    else grid.push_back(line);
  }

  auto read_ids = [&](const std::vector<std::string_view>& rows, int w, int h, std::vector<uint16_t>& ids,
                      const char* what) {
    if (int(rows.size()) != h) { error = std::string(what) + ": expected " + std::to_string(h) + " rows"; return false; }
    ids.resize(size_t(w) * h);
    for (int ty = 0; ty < h; ++ty) {
      if (int(rows[ty].size()) != w * 4) { error = std::string(what) + " row " + std::to_string(ty) + " has the wrong length"; return false; }
      for (int tx = 0; tx < w; ++tx) {
        int v = 0;
        for (int k = 0; k < 4; ++k) {
          const int d = hex_digit(rows[ty][tx * 4 + k]);
          if (d < 0) { error = std::string("bad hex in ") + what + " row " + std::to_string(ty); return false; }
          v = v * 16 + d;
        }
        ids[size_t(ty) * w + tx] = uint16_t(v);
      }
    }
    return true;
  };

  if (mode == Codes || mode == Fg || mode == Bg) {
    if (!have_size || room.width <= 0 || room.height <= 0) { error = "code room needs a 'size W H' header"; return false; }
    if (int(grid.size()) != room.height) { error = "expected " + std::to_string(room.height) + " code rows"; return false; }
    room.codes.resize(size_t(room.width) * room.height);
    for (int ty = 0; ty < room.height; ++ty) {
      if (int(grid[ty].size()) != room.width * 2) { error = "code row " + std::to_string(ty) + " has the wrong length"; return false; }
      for (int tx = 0; tx < room.width; ++tx) {
        const int hi = hex_digit(grid[ty][tx * 2]), lo = hex_digit(grid[ty][tx * 2 + 1]);
        if (hi < 0 || lo < 0) { error = "bad hex in code row " + std::to_string(ty); return false; }
        room.codes[size_t(ty) * room.width + tx] = uint8_t(hi * 16 + lo);
      }
    }
    if (!fg_rows.empty() && !read_ids(fg_rows, room.width, room.height, room.fg, "fg")) return false;
    if (!bg_rows.empty() && !read_ids(bg_rows, room.bg_width, room.bg_height, room.bg, "bg")) return false;
    out = std::move(room);
    return true;
  }

  if (grid.empty()) { error = "room has no grid (missing '---' line?)"; return false; }
  room.width = int(grid[0].size());
  room.height = int(grid.size());
  room.codes.assign(size_t(room.width) * room.height, col::EMPTY);
  for (int ty = 0; ty < room.height; ++ty) {
    if (int(grid[ty].size()) != room.width) {
      error = "grid row " + std::to_string(ty) + " is " + std::to_string(grid[ty].size()) + " wide, expected " +
              std::to_string(room.width);
      return false;
    }
    for (int tx = 0; tx < room.width; ++tx) {
      uint8_t c;
      if (!code_for_char(grid[ty][tx], c)) {
        error = "unknown tile '" + std::string(1, grid[ty][tx]) + "' at " + std::to_string(tx) + "," + std::to_string(ty);
        return false;
      }
      if (grid[ty][tx] == 'P') { room.spawn_tx = tx; room.spawn_ty = ty; have_spawn = true; }
      if (grid[ty][tx] == 'E' || grid[ty][tx] == 'R')
        room.enemies.push_back({grid[ty][tx] == 'E' ? "dummy" : "walker", tx * TILE_SIZE + TILE_SIZE / 2, (ty + 1) * TILE_SIZE});
      room.codes[size_t(ty) * room.width + tx] = c;
    }
  }
  // Join blocks to the slopes they sit under (or hang over).
  for (int ty = 0; ty < room.height; ++ty)
    for (int tx = 0; tx < room.width; ++tx) {
      uint8_t& c = room.codes[size_t(ty) * room.width + tx];
      if (c != col::BLOCK) continue;
      if (is_floor_slope_code(room.code(tx, ty - 1))) c = col::UNDER_FLOOR_SLOPE;
      else if (is_ceiling_slope_code(room.code(tx, ty + 1))) c = col::OVER_CEIL_SLOPE;
    }
  if (!have_spawn) { error = "room has no 'P' spawn point"; return false; }
  out = std::move(room);
  return true;
}

}  // namespace rq
