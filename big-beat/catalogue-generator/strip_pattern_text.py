#!/usr/bin/env python3
"""Drop the drum-pattern text that is never shown and plays nothing (room for 2.4; 9 December 2026).

usage: python3 -I strip_pattern_text.py TREE            rewrite TREE/firmware/src/bb/bb_performance_catalogue.inc
       python3 -I strip_pattern_text.py TREE --report   only say what would go

What goes, in every drum pattern (an object with both "events" and "lattice"):
  the pattern's   label, category, meter      (meter is "4/4" in all of them; the reader now takes a missing one as 4/4)
  each hit's      role, source_role           (role only repeats what the voice already says)
                  source_voice                (the name on the source sheet; kept only where the firmware acts on it:
                                               a closed hat marked "SH", which it plays as the shaker)
What stays: every id, every step, voice, accent and modifier, every name that is shown, all bass and lead parts.
The encoding stays BBPC v4, written by bbpc.py and decoded again here to prove the round trip. No device access."""
import collections, hashlib, json, sys
from pathlib import Path
tree = Path(sys.argv[1]); here = Path(__file__).resolve().parent
sys.path.insert(0, str(here)); import bbpc
inc = tree / 'firmware/src/bb/bb_performance_catalogue.inc'
blob = bbpc.read_inc(inc); value = bbpc.decode(blob)
PATTERN, HIT = ('label', 'category', 'meter'), ('role', 'source_role')
gone = collections.Counter()
def strip(x):
    if isinstance(x, list): return [strip(y) for y in x]
    if not isinstance(x, dict): return x
    if 'events' in x and 'lattice' in x:
        if x.get('meter', '4/4') != '4/4': sys.exit(f'pattern {x.get("id")}: meter {x["meter"]!r} is not 4/4; it must stay')
        out = {}
        for k, y in x.items():
            if k in PATTERN: gone['pattern ' + k] += 1; continue
            if k != 'events': out[k] = strip(y); continue
            hits = []
            for e in y:
                h = {}
                for ek, ey in e.items():
                    if ek in HIT: gone['hit ' + ek] += 1; continue
                    if ek == 'source_voice' and not (e.get('voice') == 'HH' and ey == 'SH'): gone['hit source_voice'] += 1; continue
                    h[ek] = ey
                hits.append(h)
            out[k] = hits
        return out
    return {k: strip(y) for k, y in x.items()}
out = strip(value)
new, _ = bbpc.encode(out, version=4)
assert bbpc.decode(new) == out, 'round trip'
report = {'before_bytes': len(blob), 'after_bytes': len(new), 'saving': len(blob) - len(new),
          'removed': dict(sorted(gone.items())), 'after_sha256': hashlib.sha256(new).hexdigest()}
if new == blob: print('already stripped'); sys.exit(0)
if '--report' not in sys.argv:
    inc.write_text(bbpc.inc_text(new, 'Generated BBPC v4 catalogue: 2304-byte fixed-Huffman pages, compact 24-bit text/sparse offsets. '
                                      'Drum patterns carry no label, category, meter, role or source names '
                                      '(catalogue-generator/strip_pattern_text.py); ids, steps, voices, accents and modifiers unchanged.'))
print(json.dumps(report, indent=1))
