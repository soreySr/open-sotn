#!/usr/bin/env python3
"""Read the title screen's and the file menus' pictures from your disc.

    tools/convert_menu.py <disc files dir> <out dir>
    tools/convert_menu.py ~/Documents/Requiem-assets/disc/us \\
                          ~/Documents/Requiem-assets/content/menu

Where the original keeps them (the SEL stage; decomp src/st/sel):

- The title screen (512 px wide) is drawn from BIN/F_TITLE0.BIN and
  F_TITLE1.BIN, which the game copies into video memory as the stages'
  F_*.BIN files are (128 x 128 4-bit blocks, four per texture page:
  top-left, top-right, bottom-left, bottom-right), F_TITLE0 at x 0x200-0x3FF,
  y 0-255 and F_TITLE1 below it at y 256-511. The background is 8-bit
  (texture pages 0x88-0x8B, palette 0x10), the logo above it 8-bit (pages
  0x8C-0x8F, palette 0), the blinking "press start" strips and the lines
  below 4-bit (page 0x18, palettes 0x20 and 0x21) and the logo's shimmer
  4-bit (pages 0x18-0x1B, palette 0x22). Palette n (16 colours, or 256 for
  an 8-bit picture) sits at x 0x200 + (n % 16) * 16, y 0xF0 + n / 16 of the
  first file.
- The menus (384 px wide) are drawn from ST/SEL/F_SEL.BIN, copied the same
  way to x 0x200-0x37F, y 0-255, with palettes from SEL.BIN's own tables:
  the background (pages 0x89-0x8B, 8-bit, palette 0x210), the name-entry
  font and the windows (pages 0x0C and 0x0D, palettes 0x200-0x204; 0x203
  and 0x204 are the original's glowing palettes, written here as their
  colour sets), and the save icons (16 of them, 16 x 48: three frames).

Output: menu.rqmn ("RQMN", u32 version 1; u32 image count; per image a u8
name length and name, u16 width, u16 height, u16 colour count, the colours
(PlayStation 15-bit with the blend bit), then width x height u8 colour
indices; then u32 palette count; per palette a name and u16 colour count
and colours). Keep the output outside the repository: it comes from your
copy of the game.
"""
import os
import struct
import sys

SEL_BASE = 0x80180000


class Vram:
    """Video memory as 16-bit words, filled from F_*.BIN-style files."""

    def __init__(self):
        self.words = {}

    def load(self, path, x0=0x200, y0=0):
        with open(path, "rb") as f:
            data = f.read()
        for b in range(len(data) // 0x2000):
            page, q = b // 4, b % 4
            bx = x0 + page * 0x40 + (0x20 if q & 1 else 0)
            by = y0 + (0x80 if q & 2 else 0)
            for r in range(128):
                row = struct.unpack_from("<32H", data, b * 0x2000 + r * 64)
                for w in range(32):
                    self.words[(bx + w, by + r)] = row[w]

    def word(self, x, y):
        return self.words.get((x, y), 0)

    def texel(self, tpage, u, v, bits):
        x, y = (tpage & 15) * 64, ((tpage >> 4) & 1) * 256 + v
        if bits == 8:
            return (self.word(x + u // 2, y) >> ((u & 1) * 8)) & 0xFF
        return (self.word(x + u // 4, y) >> ((u & 3) * 4)) & 15

    def palette(self, n, count):
        x, y = 0x200 + (n % 16) * 16, 0xF0 + n // 16
        return [self.word(x + i, y) for i in range(count)]


def cut(vram, tpage, u, v, w, h, bits):
    """A w x h picture; wider than one page carries on into the next."""
    out = bytearray()
    for y in range(h):
        for x in range(w):
            uu = u + x
            per = 128 if bits == 8 else 256
            out.append(vram.texel(tpage + uu // per, uu % per, v + y, bits))
    return bytes(out)


def sel_palette(sel, offset, count=16):
    return list(struct.unpack_from("<%dH" % count, sel, offset))


def write(path, images, palettes):
    with open(path, "wb") as f:
        f.write(b"RQMN")
        f.write(struct.pack("<II", 1, len(images)))
        for name, w, h, colours, idx in images:
            assert len(idx) == w * h, name
            f.write(struct.pack("<B", len(name)) + name.encode())
            f.write(struct.pack("<HHH", w, h, len(colours)))
            f.write(struct.pack("<%dH" % len(colours), *colours))
            f.write(idx)
        f.write(struct.pack("<I", len(palettes)))
        for name, colours in palettes:
            f.write(struct.pack("<B", len(name)) + name.encode())
            f.write(struct.pack("<H", len(colours)))
            f.write(struct.pack("<%dH" % len(colours), *colours))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    title = Vram()
    title.load(os.path.join(disc, "BIN", "F_TITLE0.BIN"), 0x200, 0)
    title.load(os.path.join(disc, "BIN", "F_TITLE1.BIN"), 0x200, 256)
    menu = Vram()
    menu.load(os.path.join(disc, "ST", "SEL", "F_SEL.BIN"), 0x200, 0)
    with open(os.path.join(disc, "ST", "SEL", "SEL.BIN"), "rb") as f:
        sel = f.read()

    images = []

    def add(name, vram, tpage, u, v, w, h, bits, colours):
        images.append((name, w, h, colours, cut(vram, tpage, u, v, w, h, bits)))

    # The title screen.
    add("title_bg", title, 0x88, 0, 0, 512, 240, 8, title.palette(0x10, 256))
    add("title_logo", title, 0x8C, 0, 0, 512, 136, 8, title.palette(0x00, 256))
    for i, (w, v) in enumerate(((128, 0xB0), (128, 0xC0), (32, 0xD0))):
        add("title_press%d" % i, title, 0x18, 128, v, w, 16, 4, title.palette(0x20, 16))
    for i, (w, v) in enumerate(((128, 144), (128, 152), (128, 160), (100, 168))):
        add("title_line%d" % i, title, 0x18, 128, v, w, 8, 4, title.palette(0x21, 16))
    for i in range(4):
        add("title_shine%d" % i, title, 0x18 + i, 0, 0, 255, 144, 4, title.palette(0x22, 16))

    # The menus. Palettes 0x200-0x202 (SEL.BIN 0xCD54), the background's 0x210
    # (0xCDB4); the glowing 0x203 (two sets) and 0x204 (four).
    font = [sel_palette(sel, 0xCD54 + 32 * k) for k in range(3)]
    add("menu_bg", menu, 0x89, 0, 0, 384, 240, 8, sel_palette(sel, 0xCDB4, 256))
    add("font16", menu, 0x0C, 0x80, 0xB0, 128, 80, 4, font[0])
    add("digits8", menu, 0x0C, 176, 120, 80, 8, 4, font[0])
    add("header", menu, 0x0D, 0, 0, 144, 72, 4, font[1])
    add("name_window", menu, 0x0C, 0, 0x50, 160, 48, 4, font[2])
    add("grid_window0", menu, 0x0D, 0, 0x78, 128, 120, 4, font[2])
    add("grid_window1", menu, 0x0D, 0x80, 0x78, 128, 120, 4, font[2])
    add("grid_window2", menu, 0x0D, 0xE0, 0, 32, 120, 4, font[2])
    add("letter_cursor", menu, 0x0D, 0, 0x48, 32, 32, 4, sel_palette(sel, 0x7A4))
    add("text_cursor", menu, 0x0C, 0xF0, 0xF0, 15, 15, 4, font[0])
    add("summary_window", menu, 0x0C, 0, 0, 176, 80, 4, font[2])
    add("card_window0", menu, 0x0C, 176, 0, 80, 120, 4, font[2])
    add("card_window1", menu, 0x0D, 144, 0, 80, 120, 4, font[2])
    add("block_free", menu, 0x0C, 128, 128, 16, 16, 4, font[0])
    add("block_used", menu, 0x0C, 144, 128, 16, 16, 4, font[0])
    # The save icons: 16 x 48 (three 16 x 16 frames), each with its palette.
    for i in range(16):
        gfx = 0xAE4 + 0x180 * i
        pixels = bytearray()
        for b in sel[gfx:gfx + 16 * 48 // 2]:
            pixels.append(b & 15)
            pixels.append(b >> 4)
        images.append(("icon%d" % i, 16, 48, sel_palette(sel, 0x8E4 + 0x20 * i), bytes(pixels)))

    palettes = [("font", font[0]), ("font1", font[1]), ("font2", font[2]),
                ("glow_a", sel_palette(sel, 0x764)), ("glow_b", sel_palette(sel, 0x784))]
    palettes += [("cursor%d" % k, sel_palette(sel, o)) for k, o in enumerate((0x7A4, 0x7C4, 0x7E4, 0x804))]

    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, "menu.rqmn")
    write(path, images, palettes)
    print(f"menu: {len(images)} pictures, {len(palettes)} palettes -> {path}")


if __name__ == "__main__":
    main()
