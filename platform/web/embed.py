#!/usr/bin/env python3
"""Inline the wasm binary, a room file and a demo input script into shell.html."""
import argparse
import base64
import json
import pathlib

ap = argparse.ArgumentParser()
ap.add_argument("--template", required=True)
ap.add_argument("--wasm", required=True)
ap.add_argument("--room", required=True, action="append", help="room file; repeat for more")
ap.add_argument("--script", required=True)
ap.add_argument("--out", required=True)
ap.add_argument("--expect-hash", default="", help="final hash the native headless build printed for --script")
a = ap.parse_args()

html = pathlib.Path(a.template).read_text()
payload = {
    "wasm": base64.b64encode(pathlib.Path(a.wasm).read_bytes()).decode("ascii"),
    "rooms": [{"name": pathlib.Path(r).stem, "text": pathlib.Path(r).read_text()} for r in a.room],
    "script": pathlib.Path(a.script).read_text(),
    "expectHash": a.expect_hash,
}
# json.dumps escapes quotes/newlines; also escape "</" so the data can't close the <script> tag.
blob = json.dumps(payload).replace("</", "<\\/")
html = html.replace("/*__REQUIEM_PAYLOAD__*/null", blob)
pathlib.Path(a.out).write_text(html)
