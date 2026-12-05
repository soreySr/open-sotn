#!/usr/bin/env python3
"""Read the item tables, item icons, the menu's text and pictures, and the
level table from your disc (DRA.BIN and BIN/F_GAME.BIN), for the inventory,
the item drops and the pause menu.

    tools/convert_items.py <disc files dir> <out dir>
    tools/convert_items.py ~/Documents/Requiem-assets/disc/us \\
                           ~/Documents/Requiem-assets/content/sprites

Writes into <out dir>:

    items.json         hand items (169) and body items (90) with their stats,
                       names, descriptions, icons; the menu's text; the
                       experience table and the HP each level adds
    items.isprites     the 320 item icons (16x16), frame n = icon n
    items.palettes     the icons' palettes, as palettes 0x1000 + n
    menu.isprites      the menu font (frames 0-255, 8x8, by character code
                       minus 0x20) and Alucard's portrait (frame 256: the
                       top 64x64, frame 257: the 64x32 below it)

Same formats as tools/convert_sprite_sets.py. Keep the output outside the
repository: it comes from your copy of the game.

Where things are (US, decomp: config/assets.us.yaml, src/config_us.h):
- hand items: DRA.BIN 0x4B04, 169 x 0x34 bytes (Equipment); body items
  0x7718, 90 x 0x20 (Accessory). Names use the game's text code (characters
  moved down by 0x20, 0xFF ends); descriptions are ASCII with Shift-JIS
  punctuation.
- icons: 0x25324, 320 x 16x16 4-bit; their palettes 0x388D4, 320 x 16.
- the menu's text: a table of pointers, found by its first entry "ALUCARD".
- relics (g_RelicDefs): 30 x 0x10 bytes, found by the first name.
- experience for each level (g_ExpNext): found by its first values.
- HP added per level, by tens (g_LevelHPIncrease): 0x2EC0.
- the font: F_GAME.BIN's font block in video memory at texture page 0x1E
  (palette 0x196); the portrait: 8-bit, page 0x9C at v 0x80 (palettes
  0x150-0x15F).
"""
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_player import DRA_BASE, Image, build_vram, texel4  # noqa: E402

HAND = 0x4B04
HAND_COUNT, HAND_SIZE = 169, 0x34
BODY = 0x7718
BODY_COUNT, BODY_SIZE = 90, 0x20
ICONS = 0x25324
ICON_PALETTES = 0x388D4
ICON_COUNT = 320
LEVEL_HP = 0x2EC0
ICON_PALETTE_BASE = 0x1000
CATEGORIES = ["short sword", "sword", "throwing sword", "fist", "club", "two-handed sword", "food", "bomb",
              "projectile", "shield", "medicine", "other"]
EQUIP_TYPES = ["head", "body", "cloak", "other"]

# Shift-JIS punctuation the US text uses.
SJIS = {0x8140: " ", 0x8143: ",", 0x8144: ".", 0x8146: ":", 0x8147: ";", 0x8148: "?", 0x8149: "!",
        0x815E: "/", 0x8166: "'", 0x8168: '"', 0x8169: "(", 0x816A: ")", 0x817B: "+", 0x817C: "-",
        0x8181: "=", 0x8183: "<", 0x8184: ">", 0x8190: "$", 0x8193: "%", 0x8195: "&", 0x8196: "*",
        0x8197: "@", 0x8145: "-", 0x815B: "-", 0x8165: "'", 0x8167: '"', 0x8160: "~"}


def game_text(dra, addr, limit=80):
    """The game's own text code: characters moved down by 0x20; 0 is a
    space; 0xFF ends (as in the enemy names)."""
    o = addr - DRA_BASE
    out = []
    while 0 <= o < len(dra.data) and len(out) < limit:
        c = dra.data[o]
        o += 1
        if c == 0xFF:
            break
        out.append(" " if c == 0 else chr(c + 0x20) if c + 0x20 < 0x7F else "?")
    return "".join(out)


def plain_text(dra, addr, limit=120):
    """ASCII with Shift-JIS punctuation; 0 ends."""
    o = addr - DRA_BASE
    out = []
    while 0 <= o < len(dra.data) and len(out) < limit:
        c = dra.data[o]
        if c == 0:
            break
        if c >= 0x81 and o + 1 < len(dra.data):
            out.append(SJIS.get((c << 8) | dra.data[o + 1], " "))
            o += 2
            continue
        out.append(chr(c) if 0x20 <= c < 0x7F else " ")
        o += 1
    return "".join(out)


def hand_items(dra):
    items = []
    for i in range(HAND_COUNT):
        o = DRA_BASE + HAND + i * HAND_SIZE
        f = struct.unpack_from("<IIhhHBBBBBBBBBBBBBBIIHHHHHHH", dra.data, o - DRA_BASE)
        (name, desc, attack, defense, element, category, weapon, palette, unk11, anim, unk13, unk14, lock,
         chain, unk17, special, consumable, invincible, unk1b, combo_sub, combo_main, mp, stun, hit_type,
         hit_effect, icon, icon_palette, critical) = f
        items.append({
            "id": i, "name": game_text(dra, name), "description": plain_text(dra, desc),
            "attack": attack, "defense": defense, "element": element,
            "category": category, "category_name": CATEGORIES[category] if category < len(CATEGORIES) else "",
            "weapon": weapon, "player_anim": anim, "lock": lock, "consumable": consumable,
            "invincibility": invincible, "mp": mp, "stun": stun, "hit_type": hit_type,
            "hit_effect": hit_effect, "icon": icon, "icon_palette": icon_palette, "critical": critical,
            "special": special,
        })
    return items


def body_items(dra):
    items = []
    for i in range(BODY_COUNT):
        o = BODY + i * BODY_SIZE
        f = struct.unpack_from("<IIhhbbbbHHHHHHH", dra.data, o)
        name, desc, att, defense, s0, s1, s2, s3, weak, resist, immune, absorb, icon, icon_palette, kind = f
        items.append({
            "id": i, "name": game_text(dra, name), "description": plain_text(dra, desc),
            "attack": att, "defense": defense, "stats": [s0, s1, s2, s3],
            "weak": weak, "resist": resist, "immune": immune, "absorb": absorb,
            "icon": icon, "icon_palette": icon_palette, "equip_type": kind,
            "equip_type_name": EQUIP_TYPES[kind] if kind < len(EQUIP_TYPES) else "",
        })
    return items


def menu_strings(dra):
    enc = bytes(c - 0x20 for c in b"ALUCARD") + b"\xff"
    s = dra.data.find(enc)
    if s < 0:
        return []
    table = dra.data.find(struct.pack("<I", s + DRA_BASE))
    if table < 0:
        return []
    out = []
    for j in range(120):
        p = struct.unpack_from("<I", dra.data, table + 4 * j)[0]
        if not dra.ok(p, 1):
            break
        out.append(game_text(dra, p))
    return out


def relics(dra):
    """The relic table (g_RelicDefs): name, description (plain text), icon
    and its palette, 0x10 bytes each; found by the first name."""
    at = dra.data.find(b" Soul of Bat\x00")
    if at < 0:
        return []
    table = dra.data.find(struct.pack("<I", at + DRA_BASE))
    out = []
    for j in range(30):
        name, desc, icon, pal = struct.unpack_from("<IIHH", dra.data, table + 0x10 * j)
        if not dra.ok(name, 1):
            break
        out.append({"id": j, "name": plain_text(dra, name).strip(), "description": plain_text(dra, desc),
                    "icon": icon, "icon_palette": pal})
    return out


def exp_table(dra):
    start = dra.data.find(struct.pack("<6i", 0, 0, 100, 250, 450, 700))
    if start < 0:
        return []
    return list(struct.unpack_from("<100i", dra.data, start))


def write_set(path, frames):
    with open(path, "wb") as f:
        f.write(b"RQIX")
        f.write(struct.pack("<I", len(frames)))
        for parts in frames:
            f.write(struct.pack("<H", len(parts)))
            for x, y, w, h, clut, idx in parts:
                f.write(struct.pack("<hhHHH", x, y, w, h, clut))
                f.write(idx)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
        dra = Image(f.read(), DRA_BASE)
    with open(os.path.join(disc, "BIN", "F_GAME.BIN"), "rb") as f:
        game = f.read()

    hand, body = hand_items(dra), body_items(dra)
    data = {
        "hand": hand, "body": body,
        "menu_strings": menu_strings(dra),
        "relics": relics(dra),
        "exp_next": exp_table(dra),
        "level_hp": list(struct.unpack_from("<10i", dra.data, LEVEL_HP)),
    }
    with open(os.path.join(out_dir, "items.json"), "w") as f:
        json.dump(data, f, indent=1)
    print(f"items.json: {len(hand)} hand items, {len(body)} body items, {len(data['menu_strings'])} menu strings, "
          f"{len(data['exp_next'])} levels (level 99 at {data['exp_next'][-1] if data['exp_next'] else '?'})")
    print("   e.g.", hand[123]["name"], "/", hand[123]["description"], "/", body[1]["name"])
    print(f"   {len(data['relics'])} relics, e.g.", data["relics"][0]["name"] if data["relics"] else "?")

    # Icons: 16x16, 4-bit, 8 bytes a row.
    frames = []
    for n in range(ICON_COUNT):
        o = ICONS + n * 128
        idx = bytearray()
        for i in range(256):
            b = dra.data[o + i // 2]
            idx.append((b >> 4) if i & 1 else (b & 15))
        frames.append([(-8, -8, 16, 16, 0, bytes(idx))])
    write_set(os.path.join(out_dir, "items.isprites"), frames)
    with open(os.path.join(out_dir, "items.palettes"), "wb") as f:
        f.write(b"RQPL")
        f.write(struct.pack("<I", ICON_COUNT))
        for n in range(ICON_COUNT):
            p = struct.unpack_from("<16H", dra.data, ICON_PALETTES + n * 32)
            f.write(struct.pack("<H16H", ICON_PALETTE_BASE + n, *p))
    print(f"items.isprites: {ICON_COUNT} icons; items.palettes: their palettes (0x1000+)")

    # The menu font and the portrait, from F_GAME.BIN where the game puts it.
    vram = build_vram(dra, game)
    frames = []
    for ch in range(256):
        idx = bytearray()
        for v in range(8):
            for u in range(8):
                idx.append(texel4(vram, 0x1E, (ch & 0xF) * 8 + u, ((ch >> 4) & 0xF) * 8 + v))
        frames.append([(0, 0, 8, 8, 0x196, bytes(idx))])

    def texel8(u, v):
        x = 12 * 64 + (u >> 1)       # texture page 0x9C: x 768, y 256, 8-bit
        y = 256 + v
        return (vram[y * 1024 + x] >> ((u & 1) * 8)) & 0xFF

    for v0, h in ((0x80, 64), (0xC0, 32)):
        idx = bytearray(texel8(u, v0 + v) for v in range(h) for u in range(64))
        frames.append([(0, 0, 64, h, 0x150, bytes(idx))])
    write_set(os.path.join(out_dir, "menu.isprites"), frames)
    lit = sum(1 for p in frames[0x21][0][5] if p)  # 'A'
    print(f"menu.isprites: font (glyph 'A' has {lit} lit pixels) and the portrait (8-bit, palettes 0x150+)")


if __name__ == "__main__":
    main()
