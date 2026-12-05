#!/usr/bin/env python3
"""Read a stage's cutscene scripts from your disc: the script itself (text,
pace, portraits, voice cues, the flags it trades with the actors), the
event timeline it starts, the portraits, the speakers' names, the box's
sweep table and how long each spoken line lasts; and, if you point it at
your PlayStation BIOS, the dialogue font.

    tools/convert_cutscene.py <disc files dir> <out dir> [stage] [--bios <file>]
    tools/convert_cutscene.py ~/Documents/Requiem-assets/disc/us \\
                              ~/Documents/Requiem-assets/content/sprites no3 \\
                              --bios ~/Documents/Requiem-assets/bios/scph1001.bin

Writes into <out dir> (keep it outside the repository: it comes from your
copy of the game):

    <stage>_cutscene.bin      the scripts and their tables (RQCS, below)
    <stage>_portraits.isprites the portraits, frame n + 1 = portrait n, 48x72,
                              8-bit (index i is colour i & 15 of palette
                              + i / 16; drawn with the speaker's palette)
    dialogue_font.isprites    (with --bios) the 16x15 Shift-JIS glyphs the
                              game takes from the BIOS for its US text,
                              scaled to 12 wide as the game does, 12 rows;
                              frame = the glyph's place in the BIOS's
                              non-kanji block (0x8140-0x84BE) + 1

Where things are (US; decomp: config/splat.us.stno3.yaml, include/cutscene.h,
src/st/no3/cutscene.c):
- the script (cutscene_data): NO3.BIN 0x4CE0. Opcodes below 0x20, text
  bytes from 0x20 (ASCII, with two-byte Shift-JIS punctuation). Addresses in
  it are 20-bit offsets from 0x80100000.
- the cutscene's .data (NO3.BIN 0x1A28): the speakers' portrait palettes
  (0x1A30), the text palettes (0x1A38), the 72 rows' sweep speeds for the
  box (0x1A3C) and the name pointers (0x1ACC; names in the menu font's codes,
  0xFF ends).
- each spoken line's length: DRA.BIN's streamed-audio table (0x1D224, 16
  bytes an entry, length in 1/60 s); sound IDs from 0x300 are its entries.
- the font: the US text converts letters to full-width Shift-JIS and the
  game (DRA func_80106A28) asks the BIOS for them (Krom2RawAdd: the
  non-kanji block at ROM 0x66000, 30 bytes a glyph, 16x15, one bit a pixel,
  leftmost pixel in the top bit), then scales each 16-pixel row to 12: every
  4 pixels a, b, c, d become 3*a + b, 2*(b + c), c + 3*d (0-4).

RQCS (little-endian):
  "RQCS", u32 version (1)
  u32 segment count; per segment: u32 address, u32 length, bytes
      (the scripts, the event lists, in the original's address space)
  u16 script count; per script: u32 address
  u16 portrait count; per portrait: u32 address, u16 frame
  u16 speaker count; per speaker: u16 portrait palette, u16 text palette,
      u8 name length, name bytes (menu font codes)
  u16 sweep count; per row: u16 speed
  u16 line count; per spoken line: u16 sound ID, u16 frames, u8 volume
  (version 2) u16 actor animation count; per animation: u16 length, bytes
      (the scene's actors' (frames, picture) pairs, with their end marker)
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_items import write_set  # noqa: E402

OVERLAY_BASE = 0x80180000
SCRIPT_BASE = 0x80100000
XA_TABLE = 0x1D224          # DRA.BIN (US): g_XaMusicConfigs
PORTRAIT_W, PORTRAIT_H = 48, 72

# Per stage: script offsets in the overlay file, and its cutscene tables.
STAGES = {
    "no3": {
        "scripts": [0x4CE0],
        "portrait_palettes": (0x1A30, 2),
        "text_palettes": (0x1A38, 2),
        "sweep": (0x1A3C, 72),
        "names": (0x1ACC, 2),
    },
    # The Alchemy Laboratory: Maria and Alucard (decomp: config/splat.us.stnz0.yaml,
    # src/st/nz0/cutscene.c, cutscene_data.c; .data from 0x13C8, names' pointers
    # after the sweep table, the script at cutscene_data).
    "nz0": {
        "scripts": [0x3B0C],
        "portrait_palettes": (0x13D0, 2),
        "text_palettes": (0x13D8, 2),
        "sweep": (0x13DC, 72),
        "names": (0x146C, 2),
        # The scene's actor's animations (maria.c .data, 0x1474): eleven
        # tables of (frames, picture) pairs, each ending 0 0 (start over) or
        # 0xFF (hold), padded to 4 bytes.
        "actor_anims": (0x1474, 11),
    },
}

# Operand bytes after each opcode (include/cutscene.h).
OPERANDS = {0: 0, 1: 0, 2: 1, 3: 1, 4: 0, 5: 2, 6: 0, 7: 2, 8: 0, 9: 2, 10: 0, 11: 0, 12: 4, 13: 0, 14: 4,
            15: 4, 16: 1, 17: 1, 18: 0, 19: 5, 20: 2, 21: 0, 22: 1, 23: 0, 24: 1}
OP_END, OP_PLAY_SOUND, OP_SET_EVENTS, OP_LOAD_PORTRAIT, OP_UNK_20 = 0, 9, 12, 19, 20

# The BIOS font: Shift-JIS 0x8140-0x84BE, 188 codes a row.
KROM_NONKANJI = 0x66000
KROM_GLYPH = 30
KROM_COUNT = 4 * 188


def word20(b):
    """An address as the script stores it (script_word): four bytes holding
    20 bits, each overlapping the next by a nibble."""
    return (b[0] << 12) | (b[1] << 8 & 0xF00) | (b[2] << 4 & 0xF0) | (b[3] & 0xF)


def half12(b):
    """A sound ID as the script stores it (script_half)."""
    return (b[0] << 4) | (b[1] & 0xF)


def sjis_index(code):
    hi, lo = code >> 8, code & 0xFF
    if not (0x81 <= hi <= 0x84) or lo < 0x40 or lo == 0x7F or lo > 0xFC:
        return -1
    i = (hi - 0x81) * 188 + (lo - 0x40) - (1 if lo >= 0x80 else 0)
    return i if i < KROM_COUNT else -1


def walk_script(ovl, start):
    """The script from `start` to its end, and the event lists, portraits
    and sounds it names."""
    o = start - OVERLAY_BASE
    events, portraits, sounds = [], [], []
    while True:
        op = ovl[o]
        if op >= 0x20:
            o += 1
            continue
        if op not in OPERANDS:
            raise SystemExit(f"unknown opcode {op:#x} at {o:#x}")
        args = ovl[o + 1:o + 1 + OPERANDS[op]]
        if op == OP_SET_EVENTS:
            events.append(SCRIPT_BASE + word20(args))
        elif op == OP_LOAD_PORTRAIT:
            portraits.append(SCRIPT_BASE + word20(args[:4]))
        elif op in (OP_PLAY_SOUND, OP_UNK_20):
            sounds.append(half12(args))
        o += 1 + OPERANDS[op]
        if op == OP_END:
            return ovl[start - OVERLAY_BASE:o], events, portraits, sounds


def walk_events(ovl, start):
    o = start - OVERLAY_BASE
    sizes = {0: 6, 1: 1, 2: 1, 3: 1}
    while True:
        if ovl[o] == 0xFF and ovl[o + 1] == 0xFF:
            return ovl[start - OVERLAY_BASE:o + 2]
        op = ovl[o + 2]
        if op not in sizes:
            raise SystemExit(f"unknown event {op} at {o:#x}")
        o += 3 + sizes[op]


def actor_anims(ovl, off, count):
    """`count` animation tables from `off`: (frames, picture) pairs up to
    and including the end pair (0, 0) or (0xFF, x), each padded to 4 bytes."""
    out = []
    for _ in range(count):
        o = off
        while True:
            a = ovl[o]
            o += 2
            if a == 0 or a == 0xFF:
                break
            if o - off > 256:
                raise SystemExit(f"animation at {off:#x} has no end")
        out.append(ovl[off:o])
        off = (o + 3) & ~3
    return out


def bios_font(path):
    """The non-kanji block as 12-wide glyphs (values 0-4), and the 12 rows
    that hold the letters."""
    rom = open(path, "rb").read()
    if len(rom) != 512 * 1024:
        raise SystemExit(f"{path}: {len(rom)} bytes; a PlayStation BIOS is 524288")
    glyphs = []
    for n in range(KROM_COUNT):
        g = rom[KROM_NONKANJI + n * KROM_GLYPH:KROM_NONKANJI + (n + 1) * KROM_GLYPH]
        rows = []
        for r in range(15):
            bits = (g[2 * r] << 8) | g[2 * r + 1]
            px = [(bits >> (15 - i)) & 1 for i in range(16)]
            row = []
            for k in range(0, 16, 4):
                a, b, c, d = px[k:k + 4]
                row += [3 * a + b, 2 * (b + c), c + 3 * d]
            rows.append(row)
        rows.append([0] * 12)
        glyphs.append(rows)
    # Letters and digits (full width) decide the 12 rows shown.
    used = [sjis_index(c) for c in list(range(0x824F, 0x8259)) + list(range(0x8260, 0x827A)) +
            list(range(0x8281, 0x829B))]
    top, bottom = 16, -1
    for i in used:
        for r, row in enumerate(glyphs[i]):
            if any(row):
                top, bottom = min(top, r), max(bottom, r)
    if bottom < 0:
        raise SystemExit(f"{path}: no letters where the font should be; is it a PlayStation BIOS?")
    first = max(0, min(top, bottom - 11))
    return glyphs, first, (top, bottom)


def main():
    args = sys.argv[1:]
    bios = None
    if "--bios" in args:
        k = args.index("--bios")
        bios = os.path.expanduser(args[k + 1])
        del args[k:k + 2]
    if len(args) < 2:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(args[0]), os.path.expanduser(args[1])
    stage = args[2] if len(args) > 2 else "no3"
    if stage not in STAGES:
        sys.exit(f"no cutscene tables for {stage} yet (known: {', '.join(STAGES)})")
    t = STAGES[stage]
    os.makedirs(out_dir, exist_ok=True)
    ovl = open(os.path.join(disc, "ST", stage.upper(), f"{stage.upper()}.BIN"), "rb").read()
    dra = open(os.path.join(disc, "DRA.BIN"), "rb").read()

    segments, scripts, portraits, sounds = [], [], [], []
    for off in t["scripts"]:
        addr = OVERLAY_BASE + off
        body, events, pics, snd = walk_script(ovl, addr)
        scripts.append(addr)
        segments.append((addr, body))
        for e in events:
            segments.append((e, walk_events(ovl, e)))
        portraits += [p for p in pics if p not in portraits]
        sounds += [s for s in snd if s not in sounds]

    # Portraits: 48x72, one byte a pixel.
    frames = [[]]
    for p in portraits:
        o = p - OVERLAY_BASE
        frames.append([(0, 0, PORTRAIT_W, PORTRAIT_H, 0, ovl[o:o + PORTRAIT_W * PORTRAIT_H])])
    write_set(os.path.join(out_dir, f"{stage}_portraits.isprites"), frames)

    def u16s(off, n):
        return list(struct.unpack_from(f"<{n}H", ovl, off))

    pal_off, n_speakers = t["portrait_palettes"]
    portrait_pals = u16s(pal_off, n_speakers)
    text_pals = u16s(*t["text_palettes"])
    names = []
    for ptr in struct.unpack_from(f"<{t['names'][1]}I", ovl, t["names"][0]):
        o, name = ptr - OVERLAY_BASE, bytearray()
        while ovl[o] != 0xFF and len(name) < 32:
            name.append(ovl[o])
            o += 1
        names.append(bytes(name))
    sweep = u16s(*t["sweep"])

    lines = []
    for s in sounds:
        if s >= 0x300:
            addr, length, _file, _ch, volume, _u, _then = struct.unpack_from("<IiBBBBI", dra, XA_TABLE + 16 * (s - 0x300))
            lines.append((s, max(0, length), volume))

    with open(os.path.join(out_dir, f"{stage}_cutscene.bin"), "wb") as f:
        anims = actor_anims(ovl, *t["actor_anims"]) if "actor_anims" in t else []
        f.write(b"RQCS" + struct.pack("<I", 2))
        f.write(struct.pack("<I", len(segments)))
        for addr, data in segments:
            f.write(struct.pack("<II", addr, len(data)) + data)
        f.write(struct.pack("<H", len(scripts)) + b"".join(struct.pack("<I", a) for a in scripts))
        f.write(struct.pack("<H", len(portraits)))
        for i, p in enumerate(portraits):
            f.write(struct.pack("<IH", p, i + 1))
        f.write(struct.pack("<H", n_speakers))
        for i in range(n_speakers):
            f.write(struct.pack("<HHB", portrait_pals[i], text_pals[i], len(names[i])) + names[i])
        f.write(struct.pack("<H", len(sweep)) + struct.pack(f"<{len(sweep)}H", *sweep))
        f.write(struct.pack("<H", len(lines)))
        for s, frames_long, volume in lines:
            f.write(struct.pack("<HHB", s, frames_long, volume))
        f.write(struct.pack("<H", len(anims)))
        for a in anims:
            f.write(struct.pack("<H", len(a)) + a)

    text_bytes = sum(1 for _a, d in segments[:1] for b in d if b >= 0x20)
    print(f"{stage}_cutscene.bin: {len(scripts)} script(s), {len(segments) - len(scripts)} event list(s), "
          f"{text_bytes} text bytes, {len(portraits)} portraits, {n_speakers} speakers "
          f"(portrait palettes {[hex(p) for p in portrait_pals]}), {len(sweep)} sweep rows, "
          f"spoken lines {[(hex(s), n) for s, n, _v in lines]} (frames), {len(anims)} actor animations "
          f"(highest picture {max((max(a[1::2][:-1] or [0]) for a in anims), default=0)})")
    lit = [sum(1 for b in fr[0][5] if b) for fr in frames[1:]]
    print(f"{stage}_portraits.isprites: {len(portraits)} portraits, {lit} non-zero pixels")

    if bios:
        glyphs, first, (top, bottom) = bios_font(bios)
        frames = [[]]
        for rows in glyphs:
            idx = bytes(v for r in rows[first:first + 12] for v in r)
            frames.append([(0, 0, 12, 12, 0, idx)])
        write_set(os.path.join(out_dir, "dialogue_font.isprites"), frames)
        print(f"dialogue_font.isprites: {KROM_COUNT} glyphs; letters on rows {top}-{bottom}, rows {first}-{first + 11} kept")
    else:
        print("no --bios: the dialogue uses the menu font until dialogue_font.isprites is converted")


if __name__ == "__main__":
    main()
