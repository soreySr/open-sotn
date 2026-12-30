#!/usr/bin/env python3
"""Draw the Twin Emblem's icon: a gold badge in two halves, a cross and an axe.

The Twin Emblem is a relic of our own (it is not in the original game), so its
picture is too: original art, drawn here from the letters below; nothing in it
comes from the game. It keeps to what the disc's item icons are
(core/src/import_items.cpp): 16 x 16, up to 15 colours of the PlayStation's
15-bit kind, and one see-through.

    tools/twin_emblem.py OUT.png            # the icon, 16 x 16
    tools/twin_emblem.py OUT.png enamel     # another drawing of it (see LOOKS)

Light falls from the upper left.
"""
import struct
import sys
import zlib

SIZE = 16

# Each a 15-bit colour: red, green and blue of 0-31.
COLOURS = {
    "o": (3, 1, 2),                                                # the outline, and the cut
    "H": (31, 31, 23), "h": (31, 27, 12), "g": (27, 20, 5),        # gold, light to dark
    "d": (19, 12, 3), "b": (12, 7, 3),
    "w": (31, 31, 31), "s": (24, 26, 28), "m": (15, 17, 21),       # silver
    "c": (9, 3, 5), "a": (14, 5, 6), "t": (26, 17, 9),             # dark red, the axe's wood
    "B": (4, 6, 15), "n": (6, 10, 22), "R": (15, 2, 4), "e": (22, 4, 5),  # enamel
}

LOOKS = {
    # Solid gold, the cross and the axe in silver on it.
    "gold": """
        .....oooooo.....
        ...ooHHohhhoo...
        ..ooHHgohghhoo..
        .ooHwbgohcdghoo.
        .oHgwbgohcdgggo.
        oHHgwbgohcdgwbgo
        ohwwwwsohcwwwbgo
        ohbbsbbohcwwsbgo
        ohggsbgohcwssbgo
        ohggsbgogcbbmbdo
        ohhgsbgogcdgbbdo
        .oggmbgogcdggdo.
        .oogbbgogcdgdoo.
        ..oogggogdddoo..
        ...ooggodddoo...
        .....oooooo.....""",
    # A gold rim round two dark hollows.
    "dark": """
        .....oooooo.....
        ...ooHHohhhoo...
        ..ooHHcocchhoo..
        .ooHwccoctcchoo.
        .oHcwccoctcccgo.
        oHHcwccoctccwcgo
        ohwwwwsoctwwwcgo
        ohccsccoctwwscgo
        ohccsccoctwsscgo
        ohccsccoctaamado
        ohhcsccoctaaaddo
        .ogcmccoataaado.
        .oogccaoataadoo.
        ..ooggaoaaddoo..
        ...ooggodddoo...
        .....oooooo.....""",
    # The same rim round blue and red enamel.
    "enamel": """
        .....oooooo.....
        ...ooHHohhhoo...
        ..ooHHBoRRhhoo..
        .ooHwBBoRtRRhoo.
        .oHBwBBoRtRRRgo.
        oHHBwBBoRtRRwRgo
        ohwwwwsoRtwwwRgo
        ohBBsBBoRtwwsego
        ohBBsBBoRtwssego
        ohBBsBBoeteemedo
        ohhBsBnoeteeeddo
        .ogBmnnoeteeedo.
        .oognnnoeteedoo.
        ..ooggnoeeddoo..
        ...ooggodddoo...
        .....oooooo.....""",
}


def pixels(look="gold"):
    """The drawing's rows, each pixel a 15-bit colour or None (see-through)."""
    rows = LOOKS[look].split()
    if len(rows) != SIZE or any(len(r) != SIZE for r in rows):
        raise SystemExit(f"{look}: not {SIZE} x {SIZE}")
    if len(set("".join(rows)) - {"."}) > 15:
        raise SystemExit(f"{look}: more than 15 colours")
    return [[COLOURS.get(c) for c in r] for r in rows]


def write_png(path, rows):
    raw = b""
    for row in rows:
        raw += b"\0"
        for c in row:
            raw += bytes([*(v * 255 // 31 for v in c), 255]) if c else bytes(4)  # as psx_rgb (sprites.h)

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    if not 2 <= len(sys.argv) <= 3 or (len(sys.argv) == 3 and sys.argv[2] not in LOOKS):
        raise SystemExit(__doc__)
    write_png(sys.argv[1], pixels(*sys.argv[2:]))


if __name__ == "__main__":
    main()
