add_executable(requiem_core_tests core_tests.cpp)
target_link_libraries(requiem_core_tests PRIVATE requiem_core)
add_test(NAME core_tests COMMAND requiem_core_tests)
add_executable(requiem_camera_tests camera_tests.cpp)
target_link_libraries(requiem_camera_tests PRIVATE requiem_core)
add_test(NAME camera_tests COMMAND requiem_camera_tests)
add_executable(requiem_chapel_tests chapel_tests.cpp)
target_link_libraries(requiem_chapel_tests PRIVATE requiem_core)
add_test(NAME chapel_tests COMMAND requiem_chapel_tests)
add_executable(requiem_keep_sky_tests keep_sky_tests.cpp)
target_link_libraries(requiem_keep_sky_tests PRIVATE requiem_core)
add_test(NAME keep_sky_tests COMMAND requiem_keep_sky_tests)
add_executable(requiem_shortcut_tests shortcut_tests.cpp)
target_link_libraries(requiem_shortcut_tests PRIVATE requiem_core)
add_test(NAME shortcut_tests COMMAND requiem_shortcut_tests)
add_executable(requiem_echo_tests echo_tests.cpp)
target_link_libraries(requiem_echo_tests PRIVATE requiem_core)
add_test(NAME echo_tests COMMAND requiem_echo_tests)
add_executable(requiem_detail_tests detail_tests.cpp)
target_link_libraries(requiem_detail_tests PRIVATE requiem_core)
add_test(NAME detail_tests COMMAND requiem_detail_tests)
add_executable(requiem_shield_tests shield_tests.cpp)
target_link_libraries(requiem_shield_tests PRIVATE requiem_core)
add_test(NAME shield_tests COMMAND requiem_shield_tests)
add_executable(requiem_word_tests word_tests.cpp)
target_link_libraries(requiem_word_tests PRIVATE requiem_core)
add_test(NAME word_tests COMMAND requiem_word_tests)
add_executable(requiem_hit_glow_tests hit_glow_tests.cpp)
target_link_libraries(requiem_hit_glow_tests PRIVATE requiem_core)
add_test(NAME hit_glow_tests COMMAND requiem_hit_glow_tests)
add_executable(requiem_voice_tests voice_tests.cpp)
target_link_libraries(requiem_voice_tests PRIVATE requiem_core)
add_test(NAME voice_tests COMMAND requiem_voice_tests)
add_executable(requiem_map_tests map_tests.cpp)
target_link_libraries(requiem_map_tests PRIVATE requiem_core)
target_compile_definitions(requiem_map_tests PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")
add_test(NAME map_tests COMMAND requiem_map_tests)
add_executable(requiem_finish_tests finish_tests.cpp)
target_link_libraries(requiem_finish_tests PRIVATE requiem_core)
target_compile_definitions(requiem_finish_tests PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")
add_test(NAME finish_tests COMMAND requiem_finish_tests)
add_executable(requiem_scenery_tests scenery_tests.cpp)
target_link_libraries(requiem_scenery_tests PRIVATE requiem_core)
add_test(NAME scenery_tests COMMAND requiem_scenery_tests)
add_executable(requiem_break_tests break_tests.cpp)
target_link_libraries(requiem_break_tests PRIVATE requiem_core)
target_compile_definitions(requiem_break_tests PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")
add_test(NAME break_tests COMMAND requiem_break_tests)
add_executable(requiem_menu_tests menu_tests.cpp)
target_link_libraries(requiem_menu_tests PRIVATE requiem_core)
add_test(NAME menu_tests COMMAND requiem_menu_tests)
add_executable(requiem_hero_drawing_tests hero_drawing_tests.cpp)
target_link_libraries(requiem_hero_drawing_tests PRIVATE requiem_core)
add_test(NAME hero_drawing_tests COMMAND requiem_hero_drawing_tests)

if(REQUIEM_BUILD_HEADLESS)
  add_executable(requiem_play_tests play_tests.cpp)
  target_link_libraries(requiem_play_tests PRIVATE requiem_play)
  add_test(NAME play_tests COMMAND requiem_play_tests)
  add_test(NAME determinism_tour
    COMMAND requiem_headless --content ${REQUIEM_CONTENT_DIR}
            --script ${CMAKE_CURRENT_SOURCE_DIR}/scripts/tour.txt --check-determinism)
  # With no assets at all (no disc cache, no mods, no pictures): the engine
  # must still load, play every test room and stay deterministic.
  foreach(room test_hall combat_test slopes hazards flat_compare)
    add_test(NAME no_assets_${room}
      COMMAND requiem_headless --content ${REQUIEM_CONTENT_DIR} --layers --standins
              --disc-cache ${CMAKE_BINARY_DIR}/no-disc-cache --mods ${CMAKE_BINARY_DIR}/no-mods
              --room ${room}.txt --script ${CMAKE_CURRENT_SOURCE_DIR}/scripts/tour.txt --check-determinism)
    set_tests_properties(no_assets_${room} PROPERTIES PASS_REGULAR_EXPRESSION "determinism OK")
  endforeach()
  # The front end (title screen, file menu) on stand-ins.
  add_test(NAME no_assets_front_end
    COMMAND requiem_headless --content ${REQUIEM_CONTENT_DIR} --layers --standins
            --front-end ${CMAKE_BINARY_DIR}/no-assets-saves
            --script ${CMAKE_CURRENT_SOURCE_DIR}/scripts/tour.txt --check-determinism)
  set_tests_properties(no_assets_front_end PROPERTIES PASS_REGULAR_EXPRESSION "determinism OK")
  # The endings after Richter's death on stand-ins, from first to last.
  foreach(ending worst bad freed)
    add_test(NAME no_assets_ending_${ending}
      COMMAND requiem_headless --content ${REQUIEM_CONTENT_DIR} --layers --standins --ending ${ending} --frames 3000
              --disc-cache ${CMAKE_BINARY_DIR}/no-disc-cache --mods ${CMAKE_BINARY_DIR}/no-mods --check-determinism)
    set_tests_properties(no_assets_ending_${ending} PROPERTIES PASS_REGULAR_EXPRESSION "determinism OK")
  endforeach()
endif()

# The hand-made example pack in content/packs is loaded by the pack tests.
target_compile_definitions(requiem_core_tests PRIVATE REQUIEM_CONTENT_DIR="${REQUIEM_CONTENT_DIR}")
