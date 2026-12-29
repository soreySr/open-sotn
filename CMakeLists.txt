cmake_minimum_required(VERSION 3.21)
project(Requiem VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(REQUIEM_BUILD_SDL      "Build the SDL3 desktop app"                  ON)
# On iOS only the app is built (the test runners are desktop tools).
if(IOS)
  set(_requiem_tools OFF)
else()
  set(_requiem_tools ON)
endif()
option(REQUIEM_BUILD_HEADLESS "Build the headless test runner"              ${_requiem_tools})
option(REQUIEM_BUILD_TESTS    "Build core unit tests"                       ${_requiem_tools})
option(REQUIEM_FETCH_SDL      "Download SDL3 automatically if not installed" ON)
# The game draws its picture in software, which without optimising takes five
# to seven times as long: too slow on a phone started from Xcode, whose Run
# uses the Debug configuration. So the core is optimised there too (its checks
# and symbols stay). OFF to step through the core in a debugger.
option(REQUIEM_FAST_DEBUG "Optimise the game's core in Debug builds as well" ON)
set(REQUIEM_SDL3_TAG "release-3.4.22" CACHE STRING "SDL3 git tag used when downloading")

# Where the dev builds look for game content. Shipping builds copy content next
# to the executable (or into the .app bundle) and find it at runtime instead.
set(REQUIEM_CONTENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/content")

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
