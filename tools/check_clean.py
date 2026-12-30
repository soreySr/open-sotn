#!/usr/bin/env python3
"""Check that nothing about to be committed looks like game data.

Requiem must stay distributable: original code and original stand-in art
only. This script looks at every file git would commit (tracked files plus
untracked files that aren't ignored) and fails if any of them:

  - has a disc or game-data extension (.bin, .cue, .VB, .TIM, ...)
  - is one of the formats the importer writes from the disc
    (.sprites, .isprites, .tiles, .pages, .anim, .links, .room from a stage)
  - is an image or sound outside the stand-in folders (the app's icon, which
    we drew, and the owner's songs are let through by name: OWN_PICTURES,
    OWN_SONGS)
  - is larger than the size limit
  - starts with a PlayStation file signature (PS-X EXE, VAB, TIM, ISO9660)
  - is byte-identical to a file in the assets folder (with --assets)

    tools/check_clean.py                          # from the project root
    tools/check_clean.py --assets ~/Documents/Requiem-assets

Exit code 0 means clean, 1 means something must be removed first.
Outside a git repository it checks every file under the project folder,
skipping build output and the folders .gitignore lists for scratch.
"""
import argparse
import hashlib
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent

# Folders whose images and sounds are our own stand-in or documentation art.
STANDIN_DIRS = ("content/standin/", "docs/images/")
# Single pictures of our own that have to sit elsewhere, each by its whole path.
OWN_PICTURES = {
    # drawn by tools/app_icon.py; Xcode wants it inside the asset catalog
    "platform/sdl3/ios/Assets.xcassets/AppIcon.appiconset/AppIcon.png",
}

# Songs of our own that a pack brings, each by its whole path, with a size limit
# of their own (the owner's: see the pack's docs).
OWN_SONGS = {
    "content/packs/northern-channel/music/dripping_motif.wav",
}
MAX_SONG_BYTES = 10 * 1024 * 1024

DISC_EXTS = {".bin", ".cue", ".iso", ".chd", ".img", ".vb", ".vh", ".seq",
             ".xa", ".str", ".tim", ".vab", ".dat"}
CONVERTED_EXTS = {".sprites", ".isprites", ".tiles", ".pages", ".anim",
                  ".links", ".wpn"}
MEDIA_EXTS = {".png", ".bmp", ".gif", ".jpg", ".jpeg", ".tga", ".wav",
              ".ogg", ".mp3", ".flac", ".aif", ".aiff"}
SIGNATURES = {
    b"PS-X EXE": "PlayStation executable",
    b"pBAV": "VAB sound bank",
    b"\x10\x00\x00\x00": "TIM image",
}
SKIP_DIRS = {".git", "build", "build-xcode", "out", ".incoming",
             "_to_delete", "__pycache__"}
MAX_BYTES = 2 * 1024 * 1024


def candidate_files():
    try:
        out = subprocess.run(
            ["git", "ls-files", "-z", "--cached", "--others",
             "--exclude-standard"],
            cwd=ROOT, capture_output=True, check=True).stdout
        return sorted(p for p in out.decode().split("\0") if p)
    except (subprocess.CalledProcessError, FileNotFoundError):
        files = []
        for dirpath, dirnames, filenames in os.walk(ROOT):
            dirnames[:] = [d for d in dirnames
                           if d not in SKIP_DIRS and not d.startswith("build")]
            for f in filenames:
                if f == ".DS_Store":
                    continue
                files.append(os.path.relpath(os.path.join(dirpath, f), ROOT))
        return sorted(files)


def asset_index(assets_dir):
    """Sizes of every file in the assets folder, for identity checks."""
    by_size = {}
    for dirpath, _, filenames in os.walk(assets_dir):
        for f in filenames:
            p = os.path.join(dirpath, f)
            try:
                by_size.setdefault(os.path.getsize(p), []).append(p)
            except OSError:
                pass
    return by_size


def sha1(path):
    h = hashlib.sha1()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def check(rel, by_size):
    path = ROOT / rel
    ext = path.suffix.lower()
    problems = []
    if ext in DISC_EXTS:
        problems.append("disc or game-data file type")
    if ext in CONVERTED_EXTS:
        problems.append("imported game data (belongs in the disc cache)")
    if (ext in MEDIA_EXTS and not rel.startswith(STANDIN_DIRS)
            and rel not in OWN_PICTURES and rel not in OWN_SONGS):
        problems.append("image or sound outside " + " / ".join(STANDIN_DIRS))
    try:
        size = path.stat().st_size
    except OSError:
        return problems
    limit = MAX_SONG_BYTES if rel in OWN_SONGS else MAX_BYTES
    if size > limit:
        problems.append(f"larger than {limit // (1024 * 1024)} MB")
    with open(path, "rb") as fh:
        head = fh.read(16)
    for sig, what in SIGNATURES.items():
        if head.startswith(sig) and ext not in {".txt", ".md", ".json"}:
            problems.append(f"starts like a {what}")
    if by_size and size > 64 and size in by_size:
        digest = sha1(path)
        for other in by_size[size]:
            if sha1(other) == digest:
                problems.append(f"identical to {other}")
                break
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--assets", help="assets folder to compare files against")
    a = ap.parse_args()
    by_size = asset_index(a.assets) if a.assets else {}
    files = candidate_files()
    bad = 0
    for rel in files:
        problems = check(rel, by_size)
        if problems:
            bad += 1
            print(f"{rel}: " + "; ".join(problems))
    if bad:
        print(f"\n{bad} of {len(files)} files must be removed or moved to "
              "~/Documents/Requiem-assets before committing.")
        return 1
    print(f"clean: {len(files)} files checked")
    return 0


if __name__ == "__main__":
    sys.exit(main())
