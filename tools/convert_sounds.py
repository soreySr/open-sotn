#!/usr/bin/env python3
"""Decode the sound banks on your disc into WAV files the engine can play.

PlayStation sound banks come in pairs: a .VH header (programs, the tones in
each, and the size of every sample) and a .VB body (the samples, in the
PlayStation's 4-bit ADPCM). This writes, for each bank, into
<out dir>/<BANK>/:

    vag_NN.wav     each sample, decoded to 16-bit mono at 44100 Hz (the
                   rate a sample plays at on its tone's centre note)
    bank.json      the programs and tones (key range, centre note and fine
                   tune, volume, pan, envelope, which sample) and each
                   sample's loop start, so the engine can play them

    tools/convert_sounds.py <disc files dir> <out dir> [BANK ...]
    tools/convert_sounds.py ~/Documents/Requiem-assets/disc/us \\
                            ~/Documents/Requiem-assets/content/audio SD_ALK SD_ZKNO3

Bank names are file names without .VH, or SD_COMMON (the shared effects
bank: its header is inside DRA.BIN, its samples in SD_J010.VB); with none
given, every bank on the disc is converted. It also writes sfx.json, the
game's sound-effect table (which bank, program and note each effect plays). Keep the output outside the repository: it comes from
your copy of the game.

Format notes (PsyQ's VabHdr / ProgAtr / VagAtr layout, and the PlayStation
SPU's ADPCM: 16-byte blocks of a shift/filter byte, a flags byte and 28
4-bit samples).
"""
import json
import os
import struct
import sys
import wave

FILTERS = [(0, 0), (60, 0), (115, -52), (98, -55), (122, -60)]


def decode_adpcm(data):
    """16-bit samples, the loop start (in samples) or None, and whether the
    sample loops (its last block's end flag has the repeat bit: the SPU
    jumps back to the loop start; otherwise the voice stops there)."""
    out = []
    s1 = s2 = 0
    loop_start = None
    loops = False
    for b in range(0, len(data) - 15, 16):
        head, flags = data[b], data[b + 1]
        shift, filt = head & 15, min(head >> 4, 4)
        f0, f1 = FILTERS[filt]
        if flags & 4 and loop_start is None:
            loop_start = len(out)
        for i in range(28):
            byte = data[b + 2 + i // 2]
            n = (byte >> 4) if i & 1 else (byte & 15)
            if n >= 8:
                n -= 16
            v = (n << 12) >> shift if shift <= 12 else (n << 12) >> 12
            v += (s1 * f0 + s2 * f1 + 32) // 64
            v = max(-32768, min(32767, v))
            out.append(v)
            s2, s1 = s1, v
        if flags & 1:  # end of the sample
            loops = bool(flags & 2)
            break
    return out, loop_start, loops


def read_bank(vh, vb):
    if vh[:4] != b"pBAV":
        raise ValueError("not a sound bank header")
    ver, vab_id, fsize, _r0, ps, ts, vs, mvol, mpan, _a1, _a2 = struct.unpack_from("<IIIHHHHBBBB", vh, 4)
    o = 32
    programs = []
    for p in range(128):
        tones, pvol, prior, mode, ppan = struct.unpack_from("<BBBBB", vh, o + 16 * p)
        if p < ps or tones:
            programs.append({"program": p, "tones": tones, "volume": pvol, "pan": ppan})
    o += 16 * 128
    tones_out = []
    for t in range(ps * 16):
        (prior, mode, vol, pan, center, shift, kmin, kmax, vibw, vibt, porw, port, pbmin, pbmax, _r1, _r2,
         adsr1, adsr2, prog, vag) = struct.unpack_from("<BBBBBBBBBBBBBBBBHHhh", vh, o + 32 * t)
        if vag <= 0:
            continue
        tones_out.append({"program": prog, "priority": prior, "mode": mode, "volume": vol, "pan": pan,
                          "center": center, "fine": shift, "key_min": kmin, "key_max": kmax,
                          "adsr1": adsr1, "adsr2": adsr2, "vag": vag})
    o += 32 * 16 * ps
    sizes = struct.unpack_from("<256H", vh, o)
    samples = []
    pos = 0
    for i in range(1, vs + 1):
        size = sizes[i] * 8
        samples.append(decode_adpcm(vb[pos:pos + size]) + (size,))
        pos += size
    return {"version": ver, "id": vab_id, "volume": mvol, "pan": mpan, "programs": programs, "tones": tones_out}, samples


def write_wav(path, pcm, rate=44100):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(struct.pack("<%dh" % len(pcm), *pcm))


def find_banks(disc):
    out = {}
    for root, _dirs, files in os.walk(disc):
        for f in files:
            if f.upper().endswith(".VH"):
                out[f[:-3].upper()] = os.path.join(root, f[:-3])
    return out


# Banks whose header is stored inside DRA.BIN (decomp asset list: us/vh_0)
# with the samples in a file of their own. Bank 0 of the sound-effect table.
DRA_BANKS = {"SD_COMMON": (0x1107C, "SD_J010.VB")}
# The sound-effect table (decomp g_SfxData; file offset in DRA.BIN, US):
# 7 bytes per effect, from effect 0x601: bank, program, note, volume, mode,
# tone, and a last byte not yet understood. Bank 3 is the current stage's
# own bank (SD_ZK<stage>); bank 9 entries name scripts (sequences of notes)
# rather than single sounds (program = script number): not converted yet.
# g_SfxData (0x800BF554): 7 bytes an effect (bank, program, note, volume,
# mode, tone, priority), from effect 0x600 (PlaySfx indexes it with
# id - SFX_START, SFX_START = 0x600) to 0x8E0.
SFX_TABLE, SFX_TABLE_END, SFX_FIRST = 0x1F554, 0x2097B, 0x600
# Effects whose table entry is known from the decomp's sound data, to catch
# a misaligned table: (id, bank, program). Scripts are bank 9 with program
# + 1 = their place in g_SfxScripts (heart pickup 1, the menu cursor 2, the
# menu's error 12, level up 13).
SFX_ANCHORS = [(0x67A, 9, 0), (0x67B, 9, 1), (0x686, 9, 11), (0x687, 9, 12)]
# g_SfxScripts (0x800C1ECC in the US DRA.BIN): the effects of "bank 9" are
# short note sequences; an effect's program + 1 picks its script. Each step
# is 6 signed bytes (bank, program, note, tone, volume, frames to wait),
# ended by a bank of -1 (decomp: dra/sound.c, func_80135D8C).
SFX_SCRIPTS = 0x800C1ECC - 0x800A0000


def write_sfx_scripts(dra, out_dir, count):
    lines = ["# script N then per step: bank program note tone volume frames"]
    for n in range(count):
        p = struct.unpack_from("<I", dra, SFX_SCRIPTS + 4 * n)[0]
        o = p - 0x800A0000
        if not 0 <= o < len(dra):
            break
        steps = []
        while o + 6 <= len(dra) and len(steps) < 64:
            step = struct.unpack_from("<6b", dra, o)
            if step[0] == -1:
                break
            steps.append(step)
            o += 6
        lines.append("script %d %s" % (n, " ".join(" ".join(str(v) for v in st) for st in steps)))
    with open(os.path.join(out_dir, "scripts.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print(f"sound scripts: {len(lines) - 1} -> {os.path.join(out_dir, 'scripts.txt')}")


def write_sfx_table(disc, out_dir):
    with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
        dra = f.read()
    effects = []
    for i in range((SFX_TABLE_END - SFX_TABLE) // 7):
        bank, prog, note, vol, mode, tone, extra = struct.unpack_from("<BBBbBBB", dra, SFX_TABLE + 7 * i)
        effects.append({"id": SFX_FIRST + i, "bank": bank, "program": prog, "note": note, "volume": vol,
                        "mode": mode, "tone": tone, "extra": extra})
    by_id = {e["id"]: e for e in effects}
    for sid, bank, prog in SFX_ANCHORS:
        e = by_id.get(sid)
        if not e or e["bank"] != bank or e["program"] != prog:
            sys.exit(f"effect {sid:#x} should be bank {bank} program {prog}, the table gives "
                     f"{e and (e['bank'], e['program'])}: the effect table is misaligned")
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "sfx.json"), "w") as f:
        json.dump(effects, f, indent=1)
    with open(os.path.join(out_dir, "sfx.txt"), "w") as f:  # for the engine
        f.write("# id bank program note volume mode tone priority\n")
        for e in effects:
            f.write("%d %d %d %d %d %d %d %d\n" % (e["id"], e["bank"], e["program"], e["note"], e["volume"], e["mode"],
                                                 e["tone"], e["extra"]))
    write_sfx_scripts(dra, out_dir, max(e["program"] for e in effects if e["bank"] == 9) + 2)
    print(f"sound-effect table: {len(effects)} effects -> {os.path.join(out_dir, 'sfx.json')}")


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    banks = find_banks(disc)
    wanted = [b.upper() for b in sys.argv[3:]] or sorted(banks) + sorted(DRA_BANKS)
    write_sfx_table(disc, out_dir)
    for name in wanted:
        if name in DRA_BANKS:
            off, body = DRA_BANKS[name]
            with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
                vh = f.read()[off:]
            body_path = next((os.path.join(r, n) for r, _d, fs in os.walk(disc) for n in fs if n.upper() == body), None)
            if not body_path:
                print(f"{name}: {body} not on the disc")
                continue
            with open(body_path, "rb") as f:
                vb = f.read()
        elif name in banks:
            base = banks[name]
            with open(base + ".VH", "rb") as f:
                vh = f.read()
            with open(base + ".VB", "rb") as f:
                vb = f.read()
        else:
            print(f"{name}: not on the disc")
            continue
        try:
            info, samples = read_bank(vh, vb)
        except (ValueError, struct.error) as e:
            print(f"{name}: skipped ({e})")
            continue
        dest = os.path.join(out_dir, name)
        os.makedirs(dest, exist_ok=True)
        info["samples"] = []
        total = 0
        for i, (pcm, loop, loops, size) in enumerate(samples, start=1):
            write_wav(os.path.join(dest, "vag_%02d.wav" % i), pcm)
            info["samples"].append({"vag": i, "frames": len(pcm), "loop_start": loop, "loops": loops,
                                    "bytes": size})
            total += size
        with open(os.path.join(dest, "bank.json"), "w") as f:
            json.dump(info, f, indent=1)
        with open(os.path.join(dest, "bank.txt"), "w") as f:  # for the engine
            f.write("# tone program index sample centre fine key_min key_max volume pan adsr1 adsr2\n")
            f.write("# sample N LOOP_START (-1: plays once)   bank VOLUME PAN\n")
            f.write("bank %d %d\n" % (info["volume"], info["pan"]))
            for smp in info["samples"]:
                f.write("sample %d %d\n" % (smp["vag"], smp["loop_start"] if smp["loops"] and smp["loop_start"] is not None
                                             else -1))
            seen = {}
            for t in info["tones"]:
                k = seen.get(t["program"], 0)
                seen[t["program"]] = k + 1
                f.write("tone %d %d %d %d %d %d %d %d %d %d %d\n" % (
                    t["program"], k, t["vag"], t["center"], t["fine"], t["key_min"], t["key_max"], t["volume"],
                    t["pan"], t["adsr1"], t["adsr2"]))
            for p in info["programs"]:
                f.write("program %d %d %d\n" % (p["program"], p["volume"], p["pan"]))
        print(f"{name}: {len(samples)} samples ({sum(len(s[0]) for s in samples)} frames), {len(info['tones'])} tones, "
              f"{total}/{len(vb)} bytes of samples used")


if __name__ == "__main__":
    main()
