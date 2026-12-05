-- Per-frame movement recorder for the original game (US PlayStation release),
-- for the BizHawk emulator. Records what the game itself sees and does each
-- frame, so our engine can replay the same inputs and be compared exactly.
--
-- How to use:
--   1. Load your own copy of the game in BizHawk (PlayStation core).
--   2. Get Alucard standing on a long flat floor with room to move.
--   3. Tools > Lua Console > Open Script > this file. Recording starts at once.
--   4. Do the moves you want compared (see tools/README.md), then stop the
--      script in the Lua Console. The file is saved next to this script as
--      sotn_trace.csv (or whatever OUT_FILE says).
--
-- Memory addresses are for the US release and come from the decompilation's
-- symbol list (config/symbols.us.txt in github.com/Xeeynamo/sotn-decomp).

local OUT_FILE = "sotn_trace.csv"

local RAM = "MainRAM"
local ENTITY0   = 0x0733D8  -- player entity (g_Entities[0])
local PLAYER    = 0x072BD0  -- player state (g_Player)
local TILEMAP   = 0x073084  -- room/camera state (g_Tilemap)
local TIMER     = 0x03C998  -- frame counter, advances once per game logic frame (g_Timer)

local function s32(addr) return memory.read_s32_le(addr, RAM) end
local function u32(addr) return memory.read_u32_le(addr, RAM) end
local function u16(addr) return memory.read_u16_le(addr, RAM) end

local f = io.open(OUT_FILE, "w")
if not f then
  console.log("Could not open " .. OUT_FILE .. " for writing")
  return
end
f:write("timer,pad,x,y,vx,vy,facing_left,step,step_s,vram_flag,scroll_x,scroll_y\n")

local rows = 0
local last_timer = nil

event.onexit(function()
  f:close()
  console.log(string.format("Saved %d frames to %s", rows, OUT_FILE))
end)

console.log("Recording to " .. OUT_FILE .. " - stop the script to finish.")

while true do
  emu.frameadvance()
  local timer = u32(TIMER)
  -- Only log frames where the game's logic actually ran (skips lag/load frames).
  if timer ~= last_timer then
    last_timer = timer
    local scroll_x = s32(TILEMAP + 0x08)
    local scroll_y = s32(TILEMAP + 0x0C)
    f:write(string.format("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
      timer,
      u32(PLAYER + 0x318),        -- buttons held this frame (padPressed)
      s32(ENTITY0 + 0x00) + scroll_x,  -- x in room space, 16.16 fixed point
      s32(ENTITY0 + 0x04) + scroll_y,  -- y in room space, 16.16 fixed point
      s32(ENTITY0 + 0x08),        -- x velocity, 16.16
      s32(ENTITY0 + 0x0C),        -- y velocity, 16.16
      u16(ENTITY0 + 0x14),        -- facing left
      u16(ENTITY0 + 0x2C),        -- step (0 stand, 1 walk, 2 crouch, 3 fall, 4 jump, ...)
      u16(ENTITY0 + 0x2E),        -- sub-step
      s32(PLAYER + 0x350),        -- collision flags (1 ground, 2 ceiling, 4 wall right, 8 wall left)
      scroll_x, scroll_y))
    rows = rows + 1
    if rows % 60 == 0 then f:flush() end
  end
  gui.text(10, 10, string.format("REC %d frames", rows))
end
