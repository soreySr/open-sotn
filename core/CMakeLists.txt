add_library(requiem_core STATIC
  src/framebuffer.cpp
  src/font.cpp
  src/room.cpp
  src/collision.cpp
  src/room_io.cpp
  src/weapons.cpp
  src/json.cpp
  src/content_pack.cpp
  src/content_pack_io.cpp
  src/player_io.cpp
  src/player.cpp
  src/wolf_body.cpp
  src/enemy.cpp
  src/scenery.cpp
  src/bg_blocks.cpp
  src/pine_trees.cpp
  src/castle_bridge.cpp
  src/opening_run.cpp
  src/castle_door.cpp
  src/intro_wildlife.cpp
  src/lightning_sprites.cpp
  src/pickups.cpp
  src/sound.cpp
  src/sound_io.cpp
  src/render.cpp
  src/sprites.cpp
  src/status.cpp
  src/hud.cpp
  src/mist_cloud.cpp
  src/transform_fx.cpp
  src/red_door.cpp
  src/death_encounter.cpp
  src/maria_scene.cpp
  src/cutscene.cpp
  src/castle_mechanisms.cpp
  src/twin_boss.cpp
  src/twin_enemies.cpp
  src/subweapons.cpp
  src/hand_items.cpp
  src/standin.cpp
  src/game_tables.cpp
  src/disc_image.cpp
  src/importer.cpp
  src/stage_file.cpp
  src/import_gfx.cpp
  src/import_rooms.cpp
  src/import_sprites.cpp
  src/import_player.cpp
  src/shield.cpp
  src/castle_map.cpp
  src/front_end.cpp
  src/menu_graphics.cpp
  src/save.cpp
  src/save_coffin.cpp
  src/render_subweapons.cpp
  src/render_cutscene.cpp
  src/menu.cpp
  src/game.cpp
)

target_include_directories(requiem_core PUBLIC include)

if(MSVC)
  target_compile_options(requiem_core PRIVATE /W4)
else()
  target_compile_options(requiem_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
