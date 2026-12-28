# The test player (play/play.h), apart so that its tests can use it.
add_library(requiem_play STATIC
  play/common.cpp
  play/content_check.cpp
  play/planner.cpp
  play/play.cpp
  play/route.cpp
  play/sweep.cpp
  play/things.cpp
  png_writer.cpp
)
target_include_directories(requiem_play PUBLIC play)
target_link_libraries(requiem_play PUBLIC requiem_core)
target_compile_definitions(requiem_play PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")

add_executable(requiem_headless
  main.cpp
  input_script.cpp
)
target_link_libraries(requiem_headless PRIVATE requiem_core requiem_play)
target_compile_definitions(requiem_headless PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")

# Looks inside a disc image with the importer's reader (developer tool).
add_executable(requiem_disc disc_tool.cpp)
target_link_libraries(requiem_disc PRIVATE requiem_core)
target_compile_definitions(requiem_disc PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")
