add_executable(requiem_headless
  main.cpp
  png_writer.cpp
  input_script.cpp
)
target_link_libraries(requiem_headless PRIVATE requiem_core)
target_compile_definitions(requiem_headless PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")

# Looks inside a disc image with the importer's reader (developer tool).
add_executable(requiem_disc disc_tool.cpp)
target_link_libraries(requiem_disc PRIVATE requiem_core)
target_compile_definitions(requiem_disc PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")
