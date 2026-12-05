#pragma once
// Importing the player's own disc into the disc cache (docs/ASSET_IDS.md):
// recognising the disc, and the manifest that says what a cache holds.
#include <cstdint>
#include <string>

#include "requiem/disc_image.h"

namespace rq {

// Bumped whenever the importer's output changes; a cache made by another
// version is imported again.
constexpr int IMPORTER_VERSION = 1;

// The release the importer knows how to read.
constexpr const char* SUPPORTED_SERIAL = "SLUS-00067";

struct DiscId {
  std::string serial;        // from SYSTEM.CNF, e.g. "SLUS-00067"
  std::string fingerprint;   // of the boot program, SYSTEM.CNF and DRA.BIN
  bool supported = false;    // the release and revision the importer reads
  std::string problem;       // for people, when not supported
};

// Reads the disc's serial and fingerprint and judges whether it can be
// imported. False only when the disc can't be read at all.
bool identify_disc(DiscImage& disc, DiscId& out, std::string& error);

// What a disc cache holds: <cache>/manifest.json.
struct CacheManifest {
  int importer = 0;
  std::string serial, fingerprint;
};

bool read_manifest(const std::string& cache_dir, CacheManifest& out);
bool write_manifest(const std::string& cache_dir, const CacheManifest& m, std::string& error);
// True when the cache was made by this importer version (from any disc
// the player chose; re-importing a different disc is their choice).
bool cache_is_current(const std::string& cache_dir);

// FNV-1a, 64 bits, as 16 hex digits: enough to tell revisions apart.
std::string fingerprint_of(const std::vector<std::vector<uint8_t>>& parts);

}  // namespace rq
