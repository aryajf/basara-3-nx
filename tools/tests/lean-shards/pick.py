#!/usr/bin/env python3
"""Cut functions out of the translated shards for the test.

    pick.py ORIGINALS OUT SHARDS LINES SEED

Takes SHARDS random shards; from each, functions that call nothing and do not
loop, those with floats first, up to LINES lines. Writes OUT/partN.cpp (each
with its shard's own preamble) and OUT/table.inc.
"""
import os
import random
import re
import sys

source, out, shards, budget, seed = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
rng = random.Random(seed)
HEAD = re.compile(r'^extern "C" void (func_[0-9A-F]{8})\(CpuContext\*.*\)$')
ANY = re.compile(r"^(?!#|//)\S.*\bfunc_\w+\(.*\)$")
OUTSIDE = re.compile(r"Invoke|MKW_|GuestSafePoint|GX_HLE|\bfunc_|_HLE_|PPC_M[tf]f?s|PPC_(?:Read|Write)Spr|PPC_Psq\w*<\d+u, [1-7]u>|PPC_PsqL?(?:St)?\(|lwarx|stwcx|mftb|TimeBase", re.I)


def end(lines, start):
    """The line closing the function that starts here (its blocks close at column 0 too)."""
    depth = 0
    for i in range(start + 1, len(lines)):
        if lines[i].startswith("{"):
            depth += 1
        elif lines[i].startswith("}"):
            depth -= 1
            if depth == 0:
                return i
    raise RuntimeError(lines[start])


files = sorted(f for f in os.listdir(source) if f.endswith(".cpp"))
rng.shuffle(files)
names = []
for part, name in enumerate(files[:shards]):
    with open(os.path.join(source, name), encoding="utf-8") as f:
        lines = f.read().split("\n")
    kept, found, i = [], [], 0
    while i < len(lines):
        m = HEAD.match(lines[i])
        if not m and ANY.match(lines[i]):  # (a state-free twin: no function here calls it)
            i = end(lines, i) + 1
            continue
        if not m:
            kept.append(lines[i])
            i += 1
            continue
        j = end(lines, i)
        body = lines[i:j + 1]
        text = "\n".join(body[1:])
        if len(body) > 25 and not OUTSIDE.search(text):
            backwards = False
            at = {m2.group(1): n for n, l in enumerate(body) if (m2 := re.match(r"(loc_\w+):", l))}
            for n, l in enumerate(body):
                for target in re.findall(r"goto (loc_\w+);", l):
                    backwards = backwards or at.get(target, n + 1) <= n
            if not backwards:
                found.append(((".d" in text) + ("Psq" in text or "PPC_Ps" in text), m.group(1), body))
        i = j + 1
    rng.shuffle(found)
    found.sort(key=lambda f: -f[0])
    # (half of the lines for the float ones at most, so that plain ones get in)
    used = 0
    for limit, pool in ((budget * 2 // 3, [f for f in found if f[0]]), (budget, [f for f in found if not f[0]])):
        for _, function, body in pool:
            if used + len(body) > limit:
                continue
            used += len(body)
            kept += body
            names.append(function)
    with open(os.path.join(out, "part%d.cpp" % part), "w", encoding="utf-8") as f:
        f.write("\n".join(kept) + "\n")
with open(os.path.join(out, "table.inc"), "w") as f:
    for n in names:
        f.write('extern "C" void %s(CpuContext*);\n' % n)
    f.write("struct Entry { const char* name; void (*run)(CpuContext*); };\nstatic const Entry kFunctions[] = {\n")
    for n in names:
        f.write('    {"%s", %s},\n' % (n[5:], n))
    f.write("};\n")
print("%d fungsi dari %d shard" % (len(names), shards))
