// See play.h.
#include "play.h"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

#if defined(__unix__) || defined(__APPLE__)
#define REQUIEM_PLAY_FORKS 1
#include <execinfo.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "../png_writer.h"
#include "route.h"

namespace rq::play {

namespace fs = std::filesystem;

std::string area_name(const std::string& s) {
  static const std::map<std::string, std::string> names{
      {"no3", "Castle Entrance"}, {"np3", "Castle Entrance, second visit"}, {"nz0", "Alchemy Laboratory"},
      {"no0", "Marble Gallery"}, {"no1", "Outer Wall"}, {"lib", "Long Library"}, {"nz1", "Clock Tower"},
      {"no2", "Olrox's Quarters"}, {"are", "Colosseum"}, {"dai", "Royal Chapel"}, {"top", "Castle Keep"},
      {"chi", "Abandoned Mine"}, {"cat", "Catacombs"}, {"no4", "Underground Caverns"}, {"cen", "Castle Center"},
      {"wrp", "Warp rooms"}, {"dre", "Nightmare"}, {"mar", "Clock room (first meeting)"}, {"nch", "Northern Channel"},
      {"bo0", "Olrox's room"}, {"bo1", "Granfaloon's room"}, {"bo2", "The Colosseum's arena"}, {"bo3", "Scylla's rooms"},
      {"bo4", "The Doppelganger's room"}, {"bo5", "The Hippogryph's gallery"}, {"bo6", "Throne room fight"}, {"bo7", "Cerberus's room"}};
  const auto it = names.find(s);
  return it != names.end() ? it->second : s.empty() ? "Everywhere" : s;
}

namespace {

#ifdef REQUIEM_PLAY_FORKS
// What a job leaves behind when it crashes: the signal, where he was, what
// was by him and the functions it was in, in a small file of its own.
struct CrashWatch {
  const Game* game = nullptr;
  int fd = -1;
  void begin(const std::string& file) {
    fd = ::open(file.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0644);
    static char stack[1 << 16];  // its own, for when the usual one has run out
    stack_t own{};
    own.ss_sp = stack;
    own.ss_size = sizeof stack;
    sigaltstack(&own, nullptr);
    void* warm[1];
    backtrace(warm, 1);  // (loads what it needs now, not in the crash)
    struct sigaction how{};
    how.sa_handler = crashed;
    how.sa_flags = SA_ONSTACK | int(SA_RESETHAND);
    for (const int s : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT, SIGTRAP}) sigaction(s, &how, nullptr);
  }
  void place() {
    if (fd < 0 || !game) return;
    char text[160];
    int alive = 0;
    for (const Enemy& e : game->enemies()) alive += !e.gone;
    const int n = std::snprintf(text, sizeof text, "%s at %d,%d with %d enemies of %d\n", game->room().id.c_str(), fx_floor(game->player().x),
                                fx_floor(game->player().y), alive, int(game->enemies().size()));
    if (n > 0 && ::lseek(fd, 0, SEEK_SET) == 0) (void)!::write(fd, text, size_t(n));
  }
  static void crashed(int signal);
};
CrashWatch& crash_watch() {
  static CrashWatch w;
  return w;
}
void CrashWatch::crashed(int signal) {
  CrashWatch& w = crash_watch();
  void* at[24];
  const int n = backtrace(at, 24);
  w.place();
  if (w.fd >= 0) backtrace_symbols_fd(at, n, w.fd);
  ::raise(signal);  // (as it would have ended)
}
#endif

std::string stage_of(const std::string& room) {
  const size_t u = room.find('_');
  return u == std::string::npos ? room : room.substr(0, u);
}

}  // namespace

void entered_room() {
#ifdef REQUIEM_PLAY_FORKS
  crash_watch().place();
#endif
}

std::string report(const std::vector<Finding>& all, const std::string& headline) {
  std::map<std::string, std::vector<const Finding*>> by;  // area
  std::vector<const Finding*> story;
  std::map<Finding::Kind, int> sum;
  std::set<std::string> seen;
  for (const Finding& f : all) {
    if (f.kind == Finding::Story) { story.push_back(&f); continue; }
    if (f.kind != Finding::Done) {
      // (The same found twice, from two pictures' shapes or two tries.)
      std::string t = f.text;
      if (const size_t p = t.rfind(" ("); f.what == "camera" && p != std::string::npos) t.resize(p);
      if (!seen.insert(f.what + f.room + std::to_string(f.x / 64) + "," + std::to_string(f.y / 64) + t).second) continue;
      sum[f.kind] += 1;
    }
    by[f.what == "route" ? "" : stage_of(f.room)].push_back(&f);
  }
  std::string out = headline + "\n\n";
  out += std::to_string(sum[Finding::Fault]) + " faults, " + std::to_string(sum[Finding::Look]) + " things to look at, " +
         std::to_string(sum[Finding::Missed]) + " things the test player couldn't check.\n";
  if (!story.empty()) {
    out += "\nTHE ROUTE\n";
    for (const Finding* f : story) out += "  " + f->text + "\n";
  }
  for (const auto& [stage, list] : by) {
    out += "\n" + area_name(stage) + (stage.empty() || area_name(stage) == stage ? "" : " (" + stage + ")") + "\n";
    std::map<std::string, std::pair<int, std::set<std::string>>> done;
    for (const Finding* f : list)
      if (f->kind == Finding::Done) { done[f->what].first += f->count; done[f->what].second.insert(f->room); }
    std::string right;
    for (const auto& [what, n] : done)
      right += (right.empty() ? "" : ", ") + what + " " + std::to_string(n.first) + (n.second.size() > 1 ? " (in " + std::to_string(n.second.size()) + " rooms)" : "");
    if (!right.empty()) out += "  Right: " + right + "\n";
    for (const auto& [kind, title] : {std::pair{Finding::Fault, "FAULT"}, std::pair{Finding::Look, "Look at"}, std::pair{Finding::Missed, "Not checked"}})
      for (const Finding* f : list) {
        if (f->kind != kind) continue;
        out += std::string("  ") + title + ": " + f->what + ": " + f->text;
        if (!f->room.empty()) out += "  [" + f->room + (f->x || f->y ? " at " + std::to_string(f->x) + "," + std::to_string(f->y) : "") + "]";
        out += "\n";
      }
  }
  return out;
}

int play(const std::function<bool(Game&)>& load, const PlayOptions& o, std::string& error) {
  std::error_code ec;
  const fs::path out = fs::weakly_canonical(fs::absolute(o.out), ec), source = fs::weakly_canonical(fs::path(REQUIEM_CONTENT_DIR).parent_path(), ec);
  if (std::mismatch(source.begin(), source.end(), out.begin(), out.end()).first == source.end()) {
    error = "the report's folder must be outside the source folder (its pictures can show the game's art)";
    return -1;
  }
  fs::create_directories(out / "pictures", ec);
  fs::create_directories(out / "work", ec);
  for (const auto& f : fs::directory_iterator(out / "work", ec))
    if (f.path().extension() == ".part" || f.path().extension() == ".crash") fs::remove(f.path(), ec);
  for (const auto& f : fs::directory_iterator(out / "pictures", ec))
    if (f.path().extension() == ".png" && f.path().filename().string().rfind("fault_", 0) == 0) fs::remove(f.path(), ec);

  Game g;
  if (!load(g)) { error = "the content couldn't be loaded"; return -1; }
  static SpriteMisses misses;
  misses = {};
  SpriteMisses::noting = &misses;
  asked() = {};
  Reach::known().find(g);

  struct Job { int check, room; };  // check -1: the route
  std::vector<Job> jobs;
  if (o.route) jobs.push_back({-1, 0});
  if (o.rooms)
    for (int check = 0; check < 6; ++check)
      for (int k = 0; k < g.room_count(); ++k) {
        const Room& r = g.world_room(k);
        if (!o.only.empty() && r.id != o.only && r.stage != o.only) continue;
        jobs.push_back({check, k});
      }
  static const char* const kChecks[] = {"camera", "doors", "things", "same twice", "traps", "talks"};
  const auto name = [&](const Job& j) { return j.check < 0 ? std::string("the route") : std::string(kChecks[j.check]); };

  std::vector<Finding> all;
  const auto t0 = std::chrono::steady_clock::now();
  const auto run = [&](Game& game, const Job& j, const Tell& tell) {
    if (j.check < 0) { play_route(game, o.speed, (out / "route").string(), tell); return; }
    if (j.check == 0) return check_camera(game, j.room, o.speed, tell);
    if (j.check == 1) return check_doors(game, j.room, o.speed, tell);
    if (j.check == 4) return check_traps(game, j.room, o.speed, tell);
    if (j.check == 2) return check_things(game, j.room, o.speed, tell);
    if (j.check == 5) return check_talks(game, j.room, o.speed, tell);
    check_same_twice(game, j.room, tell);
  };
  Finding f;
  check_content(g, [&](const Finding& x) { all.push_back(x); });

#ifdef REQUIEM_PLAY_FORKS
  crash_watch().game = &g;
  // A process for each job, so that a crash costs one and none finds the game
  // as another left it; as many at a time as asked for, and one more for the
  // route, which is long.
  const size_t hands = size_t(std::clamp(o.workers > 0 ? o.workers : int(std::thread::hardware_concurrency()), 1, 64)) + (o.route ? 1 : 0);
  std::map<pid_t, size_t> busy;
  const auto part = [&](size_t k) { return out / "work" / ("job_" + std::to_string(k) + ".part"); };
  const auto last = [&](size_t k) { return out / "work" / ("job_" + std::to_string(k) + ".crash"); };
  const auto start = [&](size_t k) {
    std::fflush(nullptr);
    const pid_t pid = fork();
    if (pid) { if (pid > 0) busy[pid] = k; return pid > 0; }
    FILE* to = std::fopen(part(k).string().c_str(), "w");
    if (!to) _exit(3);
    int shot = 0;
    const Job& j = jobs[k];
    crash_watch().begin(last(k).string());
    alarm(j.check < 0 ? 4500 : 240);
    run(g, j, [&](const Finding& x) {
      std::fprintf(to, "%s\n", to_line(x).c_str());
      std::fflush(to);
      if (x.kind == Finding::Fault && shot < 3) {
        Framebuffer fb(g.view_width(), SCREEN_H);
        g.render(fb);
        std::string n = "fault_" + (x.room.empty() ? "castle" : x.room) + "_" + x.what + "_" + std::to_string(shot++) + ".png";
        std::replace(n.begin(), n.end(), ' ', '-');
        write_png((out / "pictures" / n).string(), fb, 2);
      }
    });
    alarm(0);
    // What was asked of the content, for check_asked() at the end.
    for (const auto& [stage, id] : asked().sounds) std::fprintf(to, "?s %d %s\n", id, stage.c_str());
    for (const auto& [stage, id] : asked().music) std::fprintf(to, "?m %d %s\n", id, stage.c_str());
    for (const std::string& u : g.unknown_objects()) std::fprintf(to, "?u 0 %s\n", u.c_str());
    for (const std::string& n : misses.sets) std::fprintf(to, "?p 0 %s\n", n.c_str());
    for (const auto& [set, frame] : misses.frames)
      for (const auto& [n, have] : g.sprite_bank()->sets)
        if (&have == set) std::fprintf(to, "?f %d %s\n", frame, n.c_str());
    std::fprintf(to, "@end\n");
    std::fclose(to);
    _exit(0);
  };
  size_t next = 0;
  while (next < jobs.size() || !busy.empty()) {
    while (next < jobs.size() && busy.size() < hands) {
      if (!start(next)) { error = "no process could be started"; return -1; }
      ++next;
    }
    int status = 0;
    const pid_t pid = wait(&status);
    if (pid < 0) break;
    const auto it = busy.find(pid);
    if (it == busy.end()) continue;
    const size_t k = it->second;
    busy.erase(it);
    std::ifstream in(part(k));
    std::string line;
    bool end = false;
    while (std::getline(in, line)) {
      if (line == "@end") end = true;
      else if (line.size() > 3 && line[0] == '?') {
        char* rest = nullptr;
        const int n = int(std::strtol(line.c_str() + 3, &rest, 10));
        const std::string name = *rest ? rest + 1 : "";
        if (line[1] == 's') asked().sounds.insert({name, n});
        else if (line[1] == 'm') asked().music.insert({name, n});
        else if (line[1] == 'u') asked().unknown.insert(name);
        else if (line[1] == 'p') misses.sets.insert(name);
        else if (g.sprite_bank() && g.sprite_bank()->sets.count(name)) misses.frames.insert({&g.sprite_bank()->sets.at(name), n});
      } else if (from_line(line, f)) all.push_back(f);
    }
    if (end) continue;
    const Job& j = jobs[k];
    const bool slow = WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM;
    std::string where, how = WIFSIGNALED(status) ? "signal " + std::to_string(WTERMSIG(status)) + (WTERMSIG(status) == SIGKILL ? ", stopped by the system: out of memory?" : "")
                                                 : "ended with " + std::to_string(WEXITSTATUS(status));
    std::ifstream trail(last(k));
    for (std::string l; std::getline(trail, l) && how.size() < 1500;) {
      if (where.empty()) where = l.substr(0, l.find(' '));
      how += "; " + l;
    }
    all.push_back({slow ? Finding::Missed : Finding::Fault, name(j), j.check < 0 ? where : g.world_room(j.room).id, 0, 0, 1,
                   slow ? "took too long and was stopped" : "the game crashes here (" + how + ")"});
    // The route goes again, minding the room it crashed in.
    if (j.check < 0 && !slow && !where.empty() && ++route_crashes()[where] <= 2 && route_crashes().size() <= 4) {
      all.erase(std::remove_if(all.begin(), all.end(), [](const Finding& x) { return x.what == "route"; }), all.end());
      if (!start(k)) { error = "no process could be started"; return -1; }
    }
  }
#else
  for (const Job& j : jobs) run(g, j, [&](const Finding& x) { all.push_back(x); });
#endif
  check_asked(g, asked(), [&](const Finding& x) { all.push_back(x); });
  SpriteMisses::noting = nullptr;

  int faults = 0;
  for (const Finding& x : all) faults += x.kind == Finding::Fault;
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  char head[200];
  std::snprintf(head, sizeof head, "Requiem test play%s: %d rooms, %.0f seconds.", o.speed.quick ? " (first, shorter pass)" : "", g.room_count(), s);
  std::ofstream(out / "report.txt") << report(all, head);
  return faults;
}

}  // namespace rq::play
