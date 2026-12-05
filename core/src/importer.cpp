#include "requiem/importer.h"

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "requiem/json.h"

namespace rq {
namespace {

// The fingerprint of the supported release: what identify_disc computes
// for an unmodified US disc. A fact about that disc, not data from it.
constexpr const char* kSupportedFingerprint = "f68770cf65388bd6";

// "BOOT = cdrom:\SLUS_000.67;1" -> "SLUS_000.67" and "SLUS-00067".
bool boot_file(const std::string& cnf, std::string& file, std::string& serial) {
  const size_t at = cnf.find("cdrom:");
  if (at == std::string::npos) return false;
  size_t a = at + 6;
  while (a < cnf.size() && (cnf[a] == '\\' || cnf[a] == '/')) ++a;
  size_t b = a;
  while (b < cnf.size() && cnf[b] != ';' && !std::isspace(static_cast<unsigned char>(cnf[b]))) ++b;
  file = cnf.substr(a, b - a);
  std::string s;
  for (char c : file)
    if (std::isalnum(static_cast<unsigned char>(c))) s += char(std::toupper(static_cast<unsigned char>(c)));
  if (s.size() < 5) return false;
  serial = s.substr(0, 4) + "-" + s.substr(4);
  return true;
}

}  // namespace

std::string fingerprint_of(const std::vector<std::vector<uint8_t>>& parts) {
  uint64_t h = 1469598103934665603ull;
  for (const auto& p : parts) {
    for (uint8_t b : p) { h ^= b; h *= 1099511628211ull; }
    h ^= 0xFF; h *= 1099511628211ull;  // keeps the parts apart
  }
  char buf[17];
  std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(h));
  return buf;
}

bool identify_disc(DiscImage& disc, DiscId& out, std::string& error) {
  out = DiscId{};
  std::vector<uint8_t> cnf, boot, dra;
  if (!disc.read_file("SYSTEM.CNF", cnf, error)) {
    error = "this is not a PlayStation game disc (no SYSTEM.CNF)";
    return false;
  }
  std::string file;
  if (!boot_file(std::string(cnf.begin(), cnf.end()), file, out.serial)) {
    error = "this disc's SYSTEM.CNF names no program to start";
    return false;
  }
  if (!disc.read_file(file, boot, error)) return false;
  if (out.serial != SUPPORTED_SERIAL) {
    out.problem = "This disc is " + out.serial + ". Requiem reads the North American release, " +
                  SUPPORTED_SERIAL + ".";
    return true;
  }
  if (!disc.read_file("DRA.BIN", dra, error)) return false;
  out.fingerprint = fingerprint_of({cnf, boot, dra});
  if (out.fingerprint != kSupportedFingerprint) {
    out.problem = "This " + out.serial + " disc differs from the release Requiem knows (fingerprint " +
                  out.fingerprint + "): it may be another revision or a modified copy.";
    return true;
  }
  out.supported = true;
  return true;
}

bool read_manifest(const std::string& cache_dir, CacheManifest& out) {
  out = CacheManifest{};
  std::ifstream f(std::filesystem::path(cache_dir) / "manifest.json", std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  Json j;
  std::string err;
  if (!parse_json(ss.str(), j, err) || !j.is_object()) return false;
  out.importer = j["importer"].as_int();
  out.serial = j["serial"].as_string();
  out.fingerprint = j["fingerprint"].as_string();
  return true;
}

bool write_manifest(const std::string& cache_dir, const CacheManifest& m, std::string& error) {
  std::error_code ec;
  std::filesystem::create_directories(cache_dir, ec);
  std::ofstream f(std::filesystem::path(cache_dir) / "manifest.json", std::ios::binary | std::ios::trunc);
  if (!f) { error = "cannot write " + cache_dir + "/manifest.json"; return false; }
  f << "{\n  \"importer\": " << m.importer << ",\n  \"serial\": \"" << m.serial << "\",\n  \"fingerprint\": \""
    << m.fingerprint << "\"\n}\n";
  return bool(f);
}

bool cache_is_current(const std::string& cache_dir) {
  CacheManifest m;
  return read_manifest(cache_dir, m) && m.importer == IMPORTER_VERSION;
}

}  // namespace rq
