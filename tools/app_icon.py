#!/usr/bin/env python3
"""Draw the iPhone app's icon: a pixel bat in front of a full moon.

Original art, drawn here from the letters below; nothing in it comes from
the game. Writes the one 1024 x 1024 picture the asset catalog needs (iOS
makes the smaller sizes from it).

    tools/app_icon.py            # writes the icon into platform/sdl3/ios
    tools/app_icon.py OUT.png    # writes it somewhere else
"""
import pathlib
import struct
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
ICON = ROOT / "platform/sdl3/ios/Assets.xcassets/AppIcon.appiconset/AppIcon.png"

SIZE = 1024
GRID = 38    # the drawing is 38 x 38 squares ...
SQUARE = 27  # ... of 27 pixels: 1026, so one pixel is cut off each side

COLOURS = {
    "o": 0x0C0714, "d": 0x2C1A4A, "m": 0x4D2F7D, "l": 0x7A52B3,
    "h": 0xB08AE0, "r": 0xFF3B4E, "R": 0xFFD0C0, "w": 0xFFF4E0,
    "k": 0x1A0F2C,
}
SKY = (0x140A26, 0x1F0F38, 0x32164C, 0x4D1D58)
MOON, MOON_RIM, MOON_SHADE = 0xF3DFA0, 0xC9A865, 0xDFC383
CRATERS = ((12, 10), (13, 10), (12, 11), (23, 8), (24, 8), (24, 9),
           (15, 25), (16, 25), (21, 26), (22, 26), (22, 25))

# The bat's left half; the right half is its mirror image.
BAT_X, BAT_Y = 3, 8
BAT = """
................
............o...
............oo..
...o........olo.
..olo.......omlo
.olmo.......ommm
.ohmlo.....oommm
olmhmlo...oolmmm
olmmhmloooolmrrm
olmmmhmllllmmrRm
olmdmmhmmmmmmmmm
olmddmmhmmmmmmmm
olmdddmmhmmmkkkk
omddoddmmhmmmwmm
omdo.oddmmhmmmmm
omo...odddmhmmll
oo....oddodmhmlh
o......oo.odmmll
.......o...odmml
............odmm
.............odm
.............olo
.............oo.
""".split()


def draw():
    grid = []
    for y in range(GRID):
        row = []
        for x in range(GRID):
            # Flat bands of sky, chequered where one meets the next.
            band = min(3, int(y / 9.5))
            if y / 9.5 - band > 0.7 and band < 3 and (x + y) % 2 == 0:
                band += 1
            colour = SKY[band]
            dx, dy = x - 18.5, y - 17.5
            away = (dx * dx + dy * dy) ** 0.5
            if away < 14.6:
                colour = (MOON_RIM if away > 13.4
                          else MOON_SHADE if dx + dy > 10 else MOON)
            row.append(colour)
        grid.append(row)
    for x, y in CRATERS:
        grid[y][x] = MOON_SHADE
    for j, half in enumerate(BAT):
        for i, letter in enumerate(half + half[::-1]):
            if letter != ".":
                grid[BAT_Y + j][BAT_X + i] = COLOURS[letter]
    return grid


def png(grid):
    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data
                + struct.pack(">I", zlib.crc32(kind + data)))

    # RGB with no alpha: an app icon may not be see-through.
    lines = [b"\0" + b"".join(row[(x + 1) // SQUARE].to_bytes(3, "big")
                              for x in range(SIZE)) for row in grid]
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(
                b"".join(lines[(y + 1) // SQUARE] for y in range(SIZE)), 9))
            + chunk(b"IEND", b""))


if __name__ == "__main__":
    out = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else ICON
    out.write_bytes(png(draw()))
    print(f"wrote {out}")
