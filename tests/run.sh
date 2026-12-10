#!/bin/sh
# The front-panel rules against the real bb_nav.c: the build as shipped before fills, and with them.
set -e
for defs in "" "-DBB_WITH_STEP_CONDITIONS=1 -DBB_WITH_PHRASE_NUDGE=1"; do
    cc -std=c11 -Wall -Ifirmware/src $defs -g -fsanitize=address,undefined tests/test_drum_first.c firmware/src/bb_nav.c -o /tmp/test_drum_first
    /tmp/test_drum_first
done
# A scene saved by the build with step conditions, with none in it, is the scene 2.3 writes: same bytes.
SC="firmware/src/bb/bb_rich_scene.c firmware/src/bb/bb_phrase.c firmware/src/bb/bb_phrase_index.c firmware/src/bb/bb_phrase_nudge.c firmware/src/bb/bb_crc32.c firmware/src/bb/bb_wire.c firmware/src/bb/bb_phrase_controls.c firmware/src/bb/bb_delayed.c"
cc -std=c11 -Ifirmware/src -Ifirmware/src/bb -DBB_WITH_PHRASE_NUDGE=1 -g -fsanitize=address,undefined tests/test_scene_compat.c $SC -o /tmp/test_scene_n && /tmp/test_scene_n /tmp/scene-n.bin
cc -std=c11 -Ifirmware/src -Ifirmware/src/bb -DBB_WITH_PHRASE_NUDGE=1 -DBB_WITH_STEP_CONDITIONS=1 -g -fsanitize=address,undefined tests/test_scene_compat.c $SC -o /tmp/test_scene_c && /tmp/test_scene_c /tmp/scene-c.bin
cmp /tmp/scene-n.bin /tmp/scene-c.bin && echo "PASS: the two builds write the same scene bytes"
# 2.4: step level, and recorded hits keeping the strength they were played at.
cc -std=c11 -w -Ifirmware/src -Ifirmware/src/bb -Ifirmware/src/bb/x0x -Ibuild/gen -DBB_WITH_PHRASE_NUDGE=1 -DBB_WITH_STEP_CONDITIONS=1 -DBB_WITH_RETRO_TAKE=1 -g -fsanitize=address,undefined tests/test_step_level.c $SC firmware/src/bb/bb_phrase_strike.c firmware/src/bb/bb_live_record.c firmware/src/bb/bb_gen.c firmware/src/bb/bb_retro_take.c -lm -o /tmp/test_step_level && /tmp/test_step_level
# 2.4: MIDI Song Position, with the candidate's own defines.
BBF="$(tr ' ' '\n' < big-beat/emulator/flags.txt | grep '^-DBB_' | tr '\n' ' ') $(python3 -c "
import json;d=json.load(open('RELEASE-BUILD-PINS.json'))['candidate_defines']
print(' '.join('-D%s=%s'%(k,v) for k,v in d.items() if k.startswith('BB_')))")"
cc -std=c11 -w -Ifirmware/src -Ifirmware/src/bb -Ifirmware/src/bb/x0x -Ibuild/gen $BBF -g -fsanitize=address,undefined tests/test_song_position.c firmware/src/bb/bb_core.c firmware/src/bb/bb_control.c -lm -o /tmp/test_song_position && /tmp/test_song_position
