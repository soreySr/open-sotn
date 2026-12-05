#pragma once
// Stand-ins: what the engine draws for a thing whose pictures no pack
// provides (docs/ASSET_IDS.md). Deliberately plain: a flat-coloured outline
// box the size of the thing, coloured by what it is, with an optional short
// label in the built-in debug font. Imported or modded art replaces them.
#include <string_view>

#include "requiem/framebuffer.h"

namespace rq {

enum class Standin { Player, Enemy, Item, Platform, Npc, Effect };

// The box with its top-left at (x, y), w x h pixels.
void draw_standin(Framebuffer& fb, int x, int y, int w, int h, Standin kind, std::string_view label = {});

}  // namespace rq
