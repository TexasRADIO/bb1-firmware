#!/usr/bin/env python3
# The units and defines of the 2.4 candidate, for building its sound code on the host (tests/run.sh).
# Follows big-beat/emulator/compile.py: the same recipe, the same unit list, the same defines, so the
# host test plays the code the browser player and the package are built from.
import json, sys
from pathlib import Path
S = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('.')
P = S / 'big-beat/emulator'
native = json.loads((S / 'big-beat/integration/build/recipes/composition-21/recipe.json').read_text())
order = [n for n in native['link_order'] if n not in ('bb_echo', 'bb_spring')]
order.insert(order.index('bb_output'), 'bb_fxbus')
for unit in ('bb_dillo_kick', 'bb_learn_report', 'bb_screen_cast', 'bb_editor', 'bb_editor_snapshot'):
    if unit not in order:
        order.insert(order.index('bb_wire') + 1, unit)
if 'bb_profile' not in order:
    order.insert(order.index('bb_audio') + 1, 'bb_profile')
derived = {'bb_fxbus', 'bb_dillo_kick', 'bb_learn_report', 'bb_screen_cast', 'bb_editor',
           'bb_editor_snapshot', 'bb_profile'}
pins = json.loads((S / 'RELEASE-BUILD-PINS.json').read_text())['candidate_defines']
over = {k: v for k, v in pins.items() if k.startswith('BB_')}
base = [f for f in (P / 'flags.txt').read_text().split() if not f.startswith('-DFELUCCA_ID=')]
base += [f for f in native['extra_flags'] if f.startswith('-D')]
flags = [f for f in base if f[2:].split('=', 1)[0] not in over]
flags += ['-D%s=%s' % kv for kv in sorted(over.items())]
print('FLAGS', ' '.join(flags))
for unit in order:
    if unit == 'main':
        continue
    named = 'bb_echo' if unit in derived else unit
    path = S / 'big-beat/integration/build/cmds-r4-onepass' / (named + '-o-command.json')
    if not path.is_file():
        continue                      # startup and interrupt units: the board's, not the instrument's
    cmd = json.loads(path.read_text())
    if unit in derived:
        cmd = [x.replace(named, unit) for x in cmd]
    own = [x for x in cmd if x.startswith('-Ddrum909_') or x in ('-DBB909_EXTERNAL_PCM=1', '-DBB909_EXTERNAL_TABLES=1')]
    for x in cmd:
        if x.startswith('/work/source/') and x.endswith('.c'):
            print('UNIT', x[len('/work/source/'):], ' '.join(own))
# In the unit these two come in through the board's single-file build.
print('UNIT firmware/src/bb909_owner.c')
print('UNIT firmware/src/bb/bb_factory_trio_launch.c')
