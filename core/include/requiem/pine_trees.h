#pragma once
// The Castle Entrance approach's pine trees and distant tree line: scenery
// the original draws as textured shapes from the stage's texture pages,
// scrolling slower than the camera (parallax).
//
// Pine trees ("background_pine_trees", parameter = row 0-2), following the
// original (sotn-decomp: no3/e_outdoor_ents.c, EntityBackgroundPineTrees):
// each row lists trees as (x, palette and height) pairs and scrolls at its
// own speed (0x80, 0x40, 0x20 of 0x100: 1/2, 1/4, 1/8), drawn at its own
// size (0x100, 0xD8, 0xB0 of 0x100) and darkness (colour 0x80, 0x60, 0x40
// of 0x80), behind everything but the background layer (priority 0x3F, 0x3D,
// 0x3B; the trunks one lower). A tree is a crown (page 0xE, 40 x 80) above a
// trunk (page 0xF, 8 x 48); the trunk stands with its foot at screen row
// 0x9C, and the crown's foot rises with the tree's height value.
//
// Distant tree line ("dist_bg_trees", EntityDistantBackgroundTrees): nine
// 30 px tiles (page 0xE, palette 0x67) across the screen from row 0xC0 to
// 0xE3, scrolling at 1/16 of the camera, priority 0x40.
//
// Both are pure drawing: their positions follow from the camera, so they
// keep no state. The tables were read from your disc's NO3.BIN (US) at
// 0x8018160C, 0x801816FC, 0x80181788 (rows) and 0x801817D4- (per-row values).
// ASSUMED: tree x on screen = its listed x - camera x * speed / 0x100; the
// crown is twice the summarised half-width; trunks use the crown's palette.
#include <vector>
#include "requiem/framebuffer.h"

namespace rq {

struct Room;

constexpr int kPineRowZ[3] = {0x3F, 0x3D, 0x3B};  // crowns; trunks are one lower
constexpr int kDistantTreesZ = 0x40;

// Draw what lies at exactly draw priority `z`: pine crowns or trunks of the
// rows that are alive, and the distant tree line. `alive`: by room object,
// >= 0 while alive (Game::object_slots()).
// cam_x is the original's camera; everything is drawn `off_x` px to the right
// (where its screen sits in a wider picture).
void draw_pines_at(Framebuffer& fb, const Room& room, const std::vector<int>* alive, int cam_x, int cam_y,
                   bool lit, int z, int off_x = 0);

}  // namespace rq
