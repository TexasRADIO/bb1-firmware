#!/usr/bin/env python3
"""List the main unit's largest functions and whether each is built for size (CI aid)."""
import re, sys
ll = open(sys.argv[1], errors="replace").read()
mp = open(sys.argv[2], errors="replace").read().split("\n")
groups = {m.group(1): m.group(2) for m in re.finditer(r"^attributes #(\d+) = \{([^}]*)\}", ll, re.M)}
attr = {}
for m in re.finditer(r"^define [^\n]*@([\w.$]+)\(([^\n]*)$", ll, re.M):
    line = m.group(0)
    g = re.search(r"#(\d+)\s*(?:section [^{]*)?(?:!dbg !\d+ )?\{?\s*$", line)
    a = groups.get(g.group(1), "") if g else ""
    attr[m.group(1)] = "minsize" if (" minsize" in line or "minsize" in a) else "optsize" if "optsize" in a else "speed"
sizes = []
for i, l in enumerate(mp):
    m = re.match(r"^ \.text\.([\w.$]+)\s*$", l)
    if m and i + 1 < len(mp):
        m2 = re.match(r"^\s+0x[0-9a-f]+\s+0x([0-9a-f]+)\s+\S*main\.o", mp[i + 1])
        if m2: sizes.append((int(m2.group(1), 16), m.group(1)))
    m = re.match(r"^ \.text\.([\w.$]+)\s+0x[0-9a-f]+\s+0x([0-9a-f]+)\s+\S*main\.o", l)
    if m: sizes.append((int(m.group(2), 16), m.group(1)))
tot = {}
for s, n in sorted(sizes, reverse=True):
    k = attr.get(n, "?"); tot[k] = tot.get(k, 0) + s
    if s >= 200: print(f"{s:7d} {k:8s} {n}")
print(tot)
