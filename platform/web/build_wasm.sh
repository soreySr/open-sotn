#!/usr/bin/env bash
# Builds the browser version with plain clang + wasm-ld (no Emscripten).
#
#   platform/web/build_wasm.sh [output_dir]      (default: build-web)
#
# Produces requiem.wasm and a single self-contained play.html with the wasm
# and the test room embedded, so it opens anywhere, including as a published
# page. Needs: clang with the wasm32 target, wasm-ld, python3, and GCC's
# libstdc++ headers (stock Ubuntu/Debian). Header-only use of std::vector and
# std::string is all the core needs; wasm_runtime.cpp supplies the rest.
#
# Once Emscripten is available, an emcmake build of platform/sdl3 replaces this.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${1:-$ROOT/build-web}"
OBJ="$OUT/obj"
mkdir -p "$OBJ/shim/gnu"
: > "$OBJ/shim/gnu/stubs-32.h"   # glibc header expected by 32-bit targets; empty is fine here

GCC_VER="$(ls /usr/include/c++ | sort -V | tail -1)"
TRIPLE_DIR="$(ls -d /usr/include/*-linux-gnu | head -1)"
FLAGS=(--target=wasm32 -std=c++20 -O2 -fno-exceptions -fno-rtti -nostdlib
       -isystem "$OBJ/shim"
       -isystem "/usr/include/c++/$GCC_VER" -isystem "$TRIPLE_DIR/c++/$GCC_VER"
       -isystem /usr/include -isystem "$TRIPLE_DIR"
       -I "$ROOT/core/include")

for f in framebuffer font room collision weapons player wolf_body enemy scenery bg_blocks pine_trees castle_bridge opening_run castle_door intro_wildlife lightning_sprites pickups sound render game; do
  clang++ "${FLAGS[@]}" -c "$ROOT/core/src/$f.cpp" -o "$OBJ/$f.o"
done
clang++ "${FLAGS[@]}" -c "$ROOT/platform/web/web_main.cpp" -o "$OBJ/web_main.o"
clang++ "${FLAGS[@]}" -fno-builtin -c "$ROOT/platform/web/wasm_runtime.cpp" -o "$OBJ/wasm_runtime.o"

wasm-ld --no-entry --strip-all -O2 -o "$OUT/requiem.wasm" "$OBJ"/*.o

# If a native headless build exists, record its result for the demo so the page
# can show that browser and native simulate identically.
EXPECT=""
NATIVE="$ROOT/build/platform/headless/requiem_headless"
if [ -x "$NATIVE" ]; then
  EXPECT="$("$NATIVE" --content "$ROOT/content" --script "$ROOT/tests/scripts/tour.txt" | sed -n 's/^hash //p')"
fi

python3 "$ROOT/platform/web/embed.py" \
  --expect-hash "$EXPECT" \
  --template "$ROOT/platform/web/shell.html" \
  --wasm "$OUT/requiem.wasm" \
  --room "$ROOT/content/rooms/test_hall.txt" \
  --room "$ROOT/content/rooms/slopes.txt" \
  --room "$ROOT/content/rooms/hazards.txt" \
  --script "$ROOT/tests/scripts/tour.txt" \
  --out "$OUT/play.html"

echo "built $OUT/requiem.wasm ($(wc -c < "$OUT/requiem.wasm") bytes) and $OUT/play.html"
