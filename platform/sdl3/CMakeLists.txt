# Desktop / mobile frontend. SDL3 is found on the system if installed,
# otherwise downloaded and built from source (needs internet on first build).

find_package(SDL3 CONFIG QUIET)
if(NOT SDL3_FOUND)
  if(NOT REQUIEM_FETCH_SDL)
    message(WARNING "SDL3 not found and REQUIEM_FETCH_SDL is OFF: skipping the 'requiem' app target")
    return()
  endif()
  include(FetchContent)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        ${REQUIEM_SDL3_TAG}
    GIT_SHALLOW    TRUE)
  FetchContent_MakeAvailable(SDL3)
endif()

add_executable(requiem WIN32 MACOSX_BUNDLE main.cpp)
target_link_libraries(requiem PRIVATE requiem_core SDL3::SDL3)
target_compile_definitions(requiem PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")
if(REQUIEM_DEV_DISC_CACHE)
  target_compile_definitions(requiem PRIVATE REQUIEM_DEV_DISC_CACHE="${REQUIEM_DEV_DISC_CACHE}")
endif()

set_target_properties(requiem PROPERTIES
  MACOSX_BUNDLE_BUNDLE_NAME "Requiem"
  MACOSX_BUNDLE_GUI_IDENTIFIER "local.requiem.engine"
  MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
  XCODE_GENERATE_SCHEME TRUE
  XCODE_SCHEME_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# Ship content with the executable: inside the .app on Apple platforms, next
# to the executable everywhere else. The app looks there first at runtime.
if(APPLE)
  add_custom_command(TARGET requiem POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${REQUIEM_CONTENT_DIR}"
            "$<TARGET_BUNDLE_CONTENT_DIR:requiem>/Resources/content")
else()
  add_custom_command(TARGET requiem POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${REQUIEM_CONTENT_DIR}"
            "$<TARGET_FILE_DIR:requiem>/content")
endif()
