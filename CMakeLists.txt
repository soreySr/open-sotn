cmake_minimum_required(VERSION 3.21)
project(Requiem VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(REQUIEM_BUILD_SDL      "Build the SDL3 desktop app"                  ON)
option(REQUIEM_BUILD_HEADLESS "Build the headless test runner"              ON)
option(REQUIEM_BUILD_TESTS    "Build core unit tests"                       ON)
option(REQUIEM_FETCH_SDL      "Download SDL3 automatically if not installed" ON)
set(REQUIEM_SDL3_TAG "release-3.2.0" CACHE STRING "SDL3 git tag used when downloading")

# Where the dev builds look for game content. Shipping builds copy content next
# to the executable (or into the .app bundle) and find it at runtime instead.
set(REQUIEM_CONTENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/content")

# Developer convenience: a disc cache the desktop app falls back to when the
# player hasn't imported one (docs/ASSET_IDS.md). Defaults to an importer-made
# cache in the asset folder on the developer's Mac if there is one (make it with
# requiem_disc import CUE ~/Documents/Requiem-assets/disc-cache); release builds turn it off with
# -DREQUIEM_RELEASE=ON so nothing outside the app's own folders is ever read.
option(REQUIEM_RELEASE "Release build: no developer fallbacks" OFF)
if(NOT DEFINED REQUIEM_DEV_DISC_CACHE)
  set(_rq_dev_cache "")
  if(EXISTS "$ENV{HOME}/Documents/Requiem-assets/disc-cache/manifest.json")
    set(_rq_dev_cache "$ENV{HOME}/Documents/Requiem-assets/disc-cache")
  endif()
  set(REQUIEM_DEV_DISC_CACHE "${_rq_dev_cache}" CACHE PATH "Developer builds: disc cache to use when none is imported")
endif()
if(REQUIEM_RELEASE)
  set(REQUIEM_DEV_DISC_CACHE "" CACHE PATH "Developer builds: disc cache to use when none is imported" FORCE)
endif()

add_subdirectory(core)

if(REQUIEM_BUILD_HEADLESS)
  add_subdirectory(platform/headless)
endif()

if(REQUIEM_BUILD_SDL)
  add_subdirectory(platform/sdl3)
endif()

if(REQUIEM_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
