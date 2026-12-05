#!/usr/bin/env python3
"""Measures how closely our engine code follows the decompilation's code.

Requiem may use the decomp as a reference for behaviour but must not
translate its code (CLAUDE.md). This tool finds, for every function in our
engine, the decomp function whose token sequence it shares most with, the
way plagiarism checkers do:

  - Both sides are split into functions and tokenized. Identifiers become
    one placeholder, so renaming variables changes nothing. Keywords,
    operators and the shape of the code stay.
  - Each function's closest decomp candidates are found by shared K-token
    windows, then aligned token by token (like diff). The score is the
    share of both sequences that line up in order: 1 means the same code
    with names changed.
  - For scale, each function is also aligned with a random decomp function
    of the same size ("unrelated code scores"), and --selftest shows how
    decomp functions score after random edits.

Same numbers and the same order of steps are expected when re-creating
behaviour, so moderate scores are normal. High scores mean the code's shape
follows the decomp's closely: rewrite it in our own structure.

    tools/similarity_check.py DECOMP_DIR [--src core/src] [--top 40] [--min 0.5]

Run it on the machine where the decomp lives. It prints only function
names, scores and the decomp function each one resembles, never code.
"""
import argparse
import difflib
import random
import os
import re
import sys
from collections import defaultdict

K = 5             # tokens per window (finding candidates)
MIN_TOKENS = 60   # ignore functions shorter than this
COMMON = 40       # windows in more decomp functions than this are boilerplate
CANDIDATES = 8    # decomp functions aligned with each of ours

KEYWORDS = {
    "if", "else", "for", "while", "do", "switch", "case", "default", "break",
    "continue", "return", "goto", "sizeof", "struct", "const", "static",
    "unsigned", "signed", "int", "short", "char", "long", "void", "bool",
}
TOKEN = re.compile(r"""
    (?P<id>[A-Za-z_]\w*) |
    (?P<num>0[xX][0-9A-Fa-f]+|\d+) |
    (?P<op><<=|>>=|->|\+\+|--|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^~!<>=?:;,.(){}\[\]])
""", re.X)
C_COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)
STRING = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'')
# Map our C++ spellings onto C's so equivalent code tokenizes alike.
CPP_TYPES = {"int8_t": "char", "uint8_t": "char", "int16_t": "short", "uint16_t": "short",
             "int32_t": "int", "uint32_t": "int", "s8": "char", "u8": "char", "s16": "short",
             "u16": "short", "s32": "int", "u32": "int", "true": "1", "false": "0", "nullptr": "0",
             "NULL": "0", "auto": "int", "constexpr": "const"}


def tokens(code):
    code = STRING.sub(" S ", C_COMMENT.sub(" ", code))
    out = []
    for m in TOKEN.finditer(code):
        if m.group("id"):
            w = CPP_TYPES.get(m.group("id"), m.group("id"))
            out.append(w if w in KEYWORDS or w in ("0", "1") else "I")
        elif m.group("num"):
            n = m.group("num")
            out.append(str(int(n, 16) if n[:2] in ("0x", "0X") else int(n, 10)))
        else:
            out.append(m.group("op"))
    # A chain of member accesses is one name: e.x and self->posX.i.hi alike.
    merged = []
    for t in out:
        if t == "I" and len(merged) >= 2 and merged[-1] in (".", "->") and merged[-2] == "I":
            merged.pop()
            continue
        merged.append(t)
    return merged


FUNC_HEAD = re.compile(r"^[A-Za-z_][\w\s\*:<>,&]*?\b([A-Za-z_]\w*(?:::[A-Za-z_~]\w*)?)\s*\([^;{}]*\)\s*(?:const\s*)?\{",
                       re.M)


def functions(code):
    """(name, body) for each top-level-looking function definition."""
    code = C_COMMENT.sub(lambda m: "\n" * m.group(0).count("\n"), code)
    for m in FUNC_HEAD.finditer(code):
        name = m.group(1)
        if name in KEYWORDS:
            continue
        i, depth = m.end() - 1, 0
        while i < len(code):
            c = code[i]
            if c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    break
            i += 1
        yield name, code[m.end():i]


def shingles(toks):
    return {hash(tuple(toks[i:i + K])) for i in range(len(toks) - K + 1)}


def main():
    global K, COMMON
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("decomp")
    ap.add_argument("--src", default=os.path.join(os.path.dirname(__file__), "..", "core", "src"))
    ap.add_argument("--top", type=int, default=40)
    ap.add_argument("--min", type=float, default=0.0, help="only list scores at or above this")
    ap.add_argument("--k", type=int, default=K, help=f"tokens per window (default {K})")
    ap.add_argument("--common", type=int, default=COMMON,
                    help=f"ignore windows found in more decomp functions than this (default {COMMON})")
    ap.add_argument("--only", help="check only our files whose name contains this")
    ap.add_argument("--samples", type=int, default=150, help="decomp functions the self-test alters")
    ap.add_argument("--selftest", action="store_true",
                    help="check the detector: score altered copies of decomp functions")
    a = ap.parse_args()
    K, COMMON = a.k, a.common

    index = defaultdict(set)  # shingle -> decomp functions
    names, bodies = [], []
    for root, _, files in os.walk(os.path.join(a.decomp, "src")):
        for f in files:
            if not f.endswith(".c"):
                continue
            path = os.path.join(root, f)
            try:
                code = open(path, encoding="utf-8", errors="replace").read()
            except OSError:
                continue
            for name, body in functions(code):
                t = tokens(body)
                if len(t) < MIN_TOKENS:
                    continue
                k = len(names)
                names.append(os.path.relpath(path, a.decomp) + ":" + name)
                bodies.append(t)
                for s in shingles(t):
                    index[s].add(k)
    if not names:
        sys.exit("no decomp functions found under " + os.path.join(a.decomp, "src"))
    # Windows found in many decomp functions are boilerplate, not evidence.
    common = {s for s, ks in index.items() if len(ks) > COMMON}
    for s in common:
        del index[s]

    def align(x, y):
        """Share of the two token sequences that line up in order (like diff)."""
        return difflib.SequenceMatcher(None, x, y, autojunk=False).ratio()

    def best_match(t, skip=None):
        """The decomp function that lines up best with t, among the few that
        share the most windows with it."""
        ours = shingles(t) - common
        hits = defaultdict(int)
        for s in ours:
            for k in index.get(s, ()):
                if k != skip:
                    hits[k] += 1
        cands = sorted(hits, key=lambda k: -hits[k])[:CANDIDATES]
        best, score = None, 0.0
        for k in cands:
            if len(bodies[k]) > 4 * len(t) or len(t) > 4 * len(bodies[k]):
                continue  # too different in size to be a translation of each other
            sm = difflib.SequenceMatcher(None, t, bodies[k], autojunk=False)
            if sm.real_quick_ratio() <= score or sm.quick_ratio() <= score:
                continue  # can't beat the best so far
            r = sm.ratio()
            if r > score:
                best, score = names[k], r
        return best, score

    rnd = random.Random(1)

    def unrelated(t):
        """Alignment with a random decomp function of about the same size:
        what any two pieces of C-like code score."""
        near = [k for k in range(len(bodies)) if 0.8 * len(t) <= len(bodies[k]) <= 1.25 * len(t)]
        return align(t, bodies[rnd.choice(near)]) if near else 0.0

    if a.selftest:
        # A translation renames things (already invisible here), rewrites
        # some lines and drops or adds others. Simulate it by dropping and
        # inserting tokens at random, then look the result up in the index
        # without the original. The detector is useful if these still score
        # well above our own code.
        picks = rnd.sample(range(len(bodies)), min(a.samples, len(bodies)))
        for rate in (0.0, 0.05, 0.1, 0.2):
            got = []
            for k in picks:
                t = [x for x in bodies[k] if rnd.random() >= rate]
                for _ in range(int(len(t) * rate)):
                    t.insert(rnd.randrange(len(t) + 1), rnd.choice(("I", ";", "=", "+", "(", ")")))
                got.append(align(t, bodies[k]))
            got.sort()
            print(f"altered {int(rate * 100):2d}% of tokens: median score {got[len(got) // 2]:.2f}, "
                  f"lowest tenth {got[len(got) // 10]:.2f}")
        return

    results = []
    ours = [(a.src, f) for f in sorted(os.listdir(a.src)) if f.endswith(".cpp")]
    inc = os.path.join(a.src, "..", "include", "requiem")
    if os.path.isdir(inc):  # functions defined in headers too
        ours += [(inc, f) for f in sorted(os.listdir(inc)) if f.endswith(".h")]
    for folder, f in ours:
        if a.only and a.only not in f:
            continue
        code = open(os.path.join(folder, f), encoding="utf-8").read()
        for name, body in functions(code):
            t = tokens(body)
            if len(t) < MIN_TOKENS:
                continue
            best, score = best_match(t)
            results.append((score, f + ":" + name, len(t), best, unrelated(t)))

    results.sort(reverse=True)
    scores = [r[0] for r in results]
    base = sorted(r[4] for r in results)
    print(f"decomp functions indexed: {len(names)}, our functions checked: {len(results)}")
    print(f"unrelated code scores: median {base[len(base) // 2]:.2f}, top tenth from {base[len(base) * 9 // 10]:.2f}")
    for lo, hi in ((0.8, 1.01), (0.7, 0.8), (0.6, 0.7), (0.5, 0.6), (0.0, 0.5)):
        print(f"  score {lo:.2f}-{min(hi, 1):.2f}: {sum(lo <= s < hi for s in scores)}")
    print()
    for score, ours, n, best, _ in results[:a.top]:
        if score < a.min:
            break
        print(f"{score:.2f}  {ours} ({n} tokens)  ~ {best}")


if __name__ == "__main__":
    main()
