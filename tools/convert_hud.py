#!/usr/bin/env python3
"""Read the HUD's pictures and layout, the sub-weapon icons, the MP gauge and
the "Level up" / "Life max up" / "Heart max up" / "Got an item" text from
your disc (DRA.BIN and BIN/F_GAME.BIN).

    tools/convert_hud.py <disc files dir> <out dir>
    tools/convert_hud.py ~/Documents/Requiem-assets/disc/us \\
                         ~/Documents/Requiem-assets/content/sprites

Writes into <out dir> (same formats as tools/convert_sprite_sets.py):

    hud.isprites   frames 0-13   the HUD's fourteen pictures, each placed at
                                 its screen position (frame 5: the full MP
                                 gauge strip, 8 x 56, which the engine cuts)
                   frames 20-29  HP digits 0-9 (8 x 16)
                   frames 30-39  heart digits 0-9 (8 x 8)
                   frames 40-53  the sub-weapon box's sparkle (16 x 16)
                   frames 60-69  sub-weapon icons 0-9 (16 x 16)
                   frames 80-83  the announcement text strips (112 x 24), in
                                 the order of the game's table: Level up,
                                 Heart max up, Life max up, Got an item
                   frame 90      the mist form's cloud texture (64 x 64,
                                 centred on texture page 0x18's (0x60, 0xA0))
    hud.palettes   the palettes those use (0x10F, 0x170-0x176, 0x193, 0x196,
                   0x19F)
    hud.txt        the layout: the fourteen pictures' position, size, palette
                   and draw mode; the sparkle's palettes; the announcement
                   table and its wave angles; the mist cloud's tables

Where things are (US; decomp src/dra/5F60C.c DrawHud / DrawHudSubweapon,
src/dra/7E4BC.c EntityLevelUpAnimation, src/dra/4AEA4.c LoadPendingGfx):
- g_HudSpriteX .. g_HudSubwpnSpriteV: DRA 0x800A2EE8 (byte tables padded to
  16 bytes; checked against the decomp's values before use).
- The HUD's pictures: F_GAME.BIN's block in video memory at texture page 0x1F.
- Sub-weapon icons and the MP gauge: D_800C52F8, eleven PixPatterns (u8 w,
  u8 h, u16, then 4-bit pixels); the game copies the current icon to
  (0x3C0, 0x120) and the gauge's first mp * 50 / mpMax rows to (0x3DC, 0x100).
- The announcement text: a compressed graphics bank (0x800A384C) unpacked to
  (0x320, 0x100), texture page 0x1C u 0x80; table D_800AE180 (palette, v),
  wave angles D_800AE190.
- The mist cloud (src/dra/7E4BC.c EntityMist): its texture is F_GAME.BIN's
  at page 0x18 around (0x60, 0xA0), palette 0x10F; the ring's corner order
  D_800AE230 (facing left) / D_800AE250 (facing right), 8 x s32; the ring's
  shape by direction D_800AE1B0, 32 x s16; which points trail the player
  D_800AE1F0, 32 x s16. Its colours come from palette operations
  (D_800A3BB8 0x1B, 0x1C, 0x1D, 0x1F) that copy and blend the game's own
  palettes 0x10A (start), 0x10C (mist), 0x10B (Gas Cloud) and 0x100 (turning
  back) into palette 0x10F; those four are read from DRA's start-up palettes.

Keep the output outside the repository: it comes from your copy of the game.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_player import DRA_BASE, PLAYER_PALETTES, Image, build_vram, texel4  # noqa: E402
from convert_items import write_set  # noqa: E402
from convert_stage_sprites import decompress  # noqa: E402

HUD_TABLES = 0x800A2EE8
HUD_COUNT = 14
HUD_PAGE = 0x1F
PIX_PATTERNS = 0x800C52F8
TEXT_BANK = 0x800A384C
TEXT_TABLE = 0x800AE180
TEXT_ANGLES = 0x800AE190
EXPECT_X = [90, 90, 90, 34, 2, 31, 3, 9, 15, 21, 59, 63, 67, 71]
MIST_ORDER_LEFT = 0x800AE230
MIST_ORDER_RIGHT = 0x800AE250
MIST_SIZE = 0x800AE1B0
MIST_FOLLOW = 0x800AE1F0
GAME_PALETTES = 0x800DB1F4   # palettes 0x100-0x10D as DRA loads them
MIST_PALETTES = [("start", 0x10A), ("form", 0x10C), ("gas", 0x10B), ("unform", 0x100)]
PALETTES = [0x10F, 0x170, 0x171, 0x172, 0x173, 0x174, 0x175, 0x176, 0x193, 0x196, 0x19F]


def hud_tables(dra):
    a = HUD_TABLES
    t = {}
    for name in ("x", "y", "u", "v", "w", "h"):
        t[name] = [dra.u8(a + i) for i in range(HUD_COUNT)]
        a += 16
    for name in ("clut", "blend", "sub_clut"):
        t[name] = [dra.u16(a + 2 * i) for i in range(HUD_COUNT)]
        a += 28
    for name in ("sub_u", "sub_v"):
        t[name] = [dra.u8(a + i) for i in range(HUD_COUNT)]
        a += 16
    if t["x"] != EXPECT_X:
        sys.exit(f"HUD tables not where expected (x = {t['x']}): is this the US disc?")
    return t


def page_rect(vram, page, u, v, w, h):
    return bytes(texel4(vram, page, (u + x) & 0xFF, (v + y) & 0xFF) for y in range(h) for x in range(w))


def pix_pattern(dra, n):
    p = dra.u32(PIX_PATTERNS + 4 * n)
    w, h = dra.u8(p), dra.u8(p + 1)
    out = bytearray()
    for i in range(w * h):
        b = dra.u8(p + 4 + i // 2)
        out.append((b >> 4) if i & 1 else (b & 15))
    return w, h, bytes(out)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
        dra = Image(f.read(), DRA_BASE)
    with open(os.path.join(disc, "BIN", "F_GAME.BIN"), "rb") as f:
        game = f.read()
    vram = build_vram(dra, game)
    t = hud_tables(dra)

    frames = [[] for _ in range(91)]
    for i in range(HUD_COUNT):
        if i == 5:  # the MP gauge: its own strip, not the page (the game loads it there)
            w, h, idx = pix_pattern(dra, 10)
            frames[i] = [(t["x"][i], t["y"][i], w, h, t["clut"][i], idx)]
        else:
            idx = page_rect(vram, HUD_PAGE, t["u"][i], t["v"][i], t["w"][i], t["h"][i])
            frames[i] = [(t["x"][i], t["y"][i], t["w"][i], t["h"][i], t["clut"][i], idx)]
    for d in range(10):
        frames[20 + d] = [(0, 0, 8, 16, 0x171, page_rect(vram, HUD_PAGE, 0x20 + 8 * d, 0x20, 8, 16))]
        frames[30 + d] = [(0, 0, 8, 8, 0x196, page_rect(vram, HUD_PAGE, 0x20 + 8 * d, 0x18, 8, 8))]
    for k in range(HUD_COUNT):
        frames[40 + k] = [(0, 0, 16, 16, t["sub_clut"][k],
                           page_rect(vram, HUD_PAGE, t["sub_u"][k], t["sub_v"][k], 16, 16))]
    for n in range(10):
        w, h, idx = pix_pattern(dra, n)
        frames[60 + n] = [(0, 0, w, h, 0x173, idx)]

    # The announcement text: unpack the bank and cut the four strips.
    kind = dra.u32(TEXT_BANK)
    xy, wh, ptr = dra.u32(TEXT_BANK + 4), dra.u32(TEXT_BANK + 8), dra.u32(TEXT_BANK + 12)
    if kind != 4 or xy != (0x320 << 16 | 0x100):
        sys.exit(f"text bank not where expected (kind {kind}, xy {xy:#x})")
    pix = decompress(dra.data, ptr - DRA_BASE)
    tw = 128  # the bank unpacks to 128 x 128 4-bit texels

    def text_texel(u, v):
        o = v * (tw // 2) + u // 2
        if o >= len(pix):
            return 0
        return (pix[o] >> 4) if u & 1 else (pix[o] & 15)

    texts = []
    for k in range(4):
        pal, v = dra.u16(TEXT_TABLE + 4 * k), dra.u8(TEXT_TABLE + 4 * k + 2)
        texts.append((pal, v))
        idx = bytes(text_texel(x, v + y) for y in range(24) for x in range(112))
        frames[80 + k] = [(0, 0, 112, 24, pal, idx)]
    angles = [dra.u16(TEXT_ANGLES + 2 * i) for i in range(16)]

    # The mist cloud's texture: 64 x 64 around page 0x18's (0x60, 0xA0).
    frames[90] = [(-32, -32, 64, 64, 0x10F, page_rect(vram, 0x18, 0x40, 0x80, 64, 64))]
    s32 = lambda a, n: list(struct.unpack_from(f"<{n}i", dra.data, a - DRA_BASE))
    mist = {
        "mist_order_left": s32(MIST_ORDER_LEFT, 8),
        "mist_order_right": s32(MIST_ORDER_RIGHT, 8),
        "mist_size": [dra.s16(MIST_SIZE + 2 * i) for i in range(32)],
        "mist_follow": [dra.s16(MIST_FOLLOW + 2 * i) for i in range(32)],
    }
    if sorted(mist["mist_order_left"]) != list(range(8)) or sorted(mist["mist_order_right"]) != list(range(8)):
        sys.exit("mist tables not where expected: is this the US disc?")

    write_set(os.path.join(out_dir, "hud.isprites"), frames)
    with open(os.path.join(out_dir, "hud.palettes"), "wb") as f:
        f.write(b"RQPL")
        f.write(struct.pack("<I", len(PALETTES)))
        for n in PALETTES:
            f.write(struct.pack("<H16H", n, *struct.unpack_from("<16H", game, PLAYER_PALETTES + (n - 0x100) * 32)))
    with open(os.path.join(out_dir, "hud.txt"), "w") as f:
        f.write("# Written by tools/convert_hud.py from your disc. Do not commit.\n")
        f.write("# sprite <i> <x> <y> <w> <h> <palette> <draw mode>\n")
        for i in range(HUD_COUNT):
            f.write(f"sprite {i} {t['x'][i]} {t['y'][i]} {t['w'][i]} {t['h'][i]} {t['clut'][i]} {t['blend'][i]}\n")
        f.write("# sparkle <k> <palette>\n")
        for k in range(HUD_COUNT):
            f.write(f"sparkle {k} {t['sub_clut'][k]}\n")
        f.write("# text <k> <palette> <v>   (k: the table's order)\n")
        for k, (pal, v) in enumerate(texts):
            f.write(f"text {k} {pal} {v}\n")
        f.write("angles " + " ".join(str(a) for a in angles) + "\n")
        for k, vals in mist.items():
            f.write(k + " " + " ".join(str(v) for v in vals) + "\n")
        for name, n in MIST_PALETTES:
            cols = [dra.u16(GAME_PALETTES + (n - 0x100) * 32 + 2 * i) for i in range(16)]
            f.write(f"mist_palette {name} " + " ".join(str(c) for c in cols) + "\n")
    blank = sum(1 for fr in frames for (_, _, _, _, _, idx) in fr if not any(idx))
    print(f"hud.isprites: {sum(1 for fr in frames if fr)} frames ({blank} blank); hud.palettes; hud.txt")


if __name__ == "__main__":
    main()
