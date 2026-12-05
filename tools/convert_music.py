#!/usr/bin/env python3
"""Cut the game's streamed music (and spoken lines) out of your disc image.

The soundtrack is one streamed file on the disc (/SD/XA_STR1.): 8 channels
taking turns one sector each, every channel holding several songs one after
another. The game finds a song with a table in DRA.BIN (the decomp's
g_XaMusicConfigs, at file offset 0x1D224 in the US release; 16 bytes an
entry: the 8-sector group it starts in (in the stream file), length in 1/60 s, file and channel
numbers, volume, what follows). Music ID n (the decomp's MU_ values) is
entry n - 0x300. This reads that table from your disc, and has
tools/xa_music.cpp decode each distinct entry into <out dir>/xa_NNN.wav,
plus music.json: for each table entry, its file, volume and length.

    tools/convert_music.py <disc files dir> <disc image .bin> <out dir>
    tools/convert_music.py ~/Documents/Requiem-assets/disc/us \\
        "~/Documents/Requiem-assets/Castlevania - Symphony of the Night (USA) (Track 1).bin" \\
        ~/Documents/Requiem-assets/content/music

Needs a C++ compiler for the decoder (built next to this script on first
use). Keep the output outside the repository: it comes from your copy of
the game.
"""
import json
import os
import struct
import subprocess
import sys

TABLE, TABLE_END = 0x1D224, 0x1F554   # DRA.BIN (US)
STREAM_LBA = 47542                    # /SD/XA_STR1. in the US disc image
SECTORS_PER_FRAME = 37800 / (60 * 2016)  # a channel's sectors per 1/60 s


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    disc, image, out = (os.path.expanduser(a) for a in sys.argv[1:])
    with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
        dra = f.read()
    entries, songs = [], {}
    rows = [struct.unpack_from("<IiBBBBI", dra, TABLE + 16 * i) for i in range((TABLE_END - TABLE) // 16)]
    # Songs are named in the order they first appear, those at address 0 (the
    # start of their XA file, e.g. 0x32A, the intro wind) after the rest, so
    # that names from earlier runs stay the same.
    for late in (False, True):
        for addr, length, file_no, channel, volume, _u, then in rows:
            if length > 0 and (addr == 0) == late:
                songs.setdefault((addr, channel, file_no, length), "xa_%03d" % len(songs))
    for i, (addr, length, file_no, channel, volume, _u, then) in enumerate(rows):
        if length <= 0:
            entries.append(None)
            continue
        key = (addr, channel, file_no, length)
        # then: 1 = play once, then the next entry loops; 0 = loops; 2 = plays once.
        entries.append({"entry": i, "file": songs[key] + ".wav", "volume": volume,
                        "seconds": round(length / 60, 2), "then": then})
    os.makedirs(out, exist_ok=True)
    list_path = os.path.join(out, "songs.txt")
    with open(list_path, "w") as f:
        for (addr, channel, file_no, length), name in songs.items():
            if os.path.exists(os.path.join(out, name + ".wav")):
                continue  # already cut (delete it to cut it again)
            # The address is the start of an 8-sector group; the channel picks
            # the song's own sector in it.
            f.write(f"{name} {addr + channel} {channel} {file_no} {round(length * SECTORS_PER_FRAME)}\n")
    here = os.path.dirname(os.path.abspath(__file__))
    tool = os.path.join(here, "xa_music")
    if not os.path.exists(tool):
        subprocess.run(["c++", "-std=c++17", "-O2", os.path.join(here, "xa_music.cpp"), "-o", tool], check=True)
    subprocess.run([tool, image, str(STREAM_LBA), list_path, out], check=True)
    with open(os.path.join(out, "music.json"), "w") as f:
        json.dump([e for e in entries if e], f, indent=1)
    # For the engine: entry file volume then (music ID = entry + 0x300).
    with open(os.path.join(out, "music.txt"), "w") as f:
        f.write("# entry file volume then  (music ID = entry + 0x300; then: 1 next entry loops, 0 loops, 2 once)\n")
        for e in entries:
            if e:
                f.write("%d %s %d %d\n" % (e["entry"], e["file"], e["volume"], e["then"]))
    print(f"{len([e for e in entries if e])} table entries, {len(songs)} distinct songs and lines")


if __name__ == "__main__":
    main()
