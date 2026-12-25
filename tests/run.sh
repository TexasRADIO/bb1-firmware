#!/bin/sh
# The front-panel rules against the real bb_nav.c: the build as shipped before fills, and with them.
set -e
for defs in "" "-DBB_WITH_STEP_CONDITIONS=1 -DBB_WITH_PHRASE_NUDGE=1"; do
    cc -std=c11 -Wall -Ifirmware/src $defs -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined,float-cast-overflow tests/test_drum_first.c firmware/src/bb_nav.c -o /tmp/test_drum_first
    /tmp/test_drum_first
done
# A scene saved by the build with step conditions, with none in it, is the scene 2.3 writes: same bytes.
SC="firmware/src/bb/bb_rich_scene.c firmware/src/bb/bb_phrase.c firmware/src/bb/bb_phrase_index.c firmware/src/bb/bb_phrase_nudge.c firmware/src/bb/bb_crc32.c firmware/src/bb/bb_wire.c firmware/src/bb/bb_phrase_controls.c firmware/src/bb/bb_delayed.c"
cc -std=c11 -Ifirmware/src -Ifirmware/src/bb -DBB_WITH_PHRASE_NUDGE=1 -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined,float-cast-overflow tests/test_scene_compat.c $SC -o /tmp/test_scene_n && /tmp/test_scene_n /tmp/scene-n.bin
cc -std=c11 -Ifirmware/src -Ifirmware/src/bb -DBB_WITH_PHRASE_NUDGE=1 -DBB_WITH_STEP_CONDITIONS=1 -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined,float-cast-overflow tests/test_scene_compat.c $SC -o /tmp/test_scene_c && /tmp/test_scene_c /tmp/scene-c.bin
cmp /tmp/scene-n.bin /tmp/scene-c.bin && echo "PASS: the two builds write the same scene bytes"
# 2.4: step level, and recorded hits keeping the strength they were played at.
cc -std=c11 -w -Ifirmware/src -Ifirmware/src/bb -Ifirmware/src/bb/x0x -Ibuild/gen -DBB_WITH_PHRASE_NUDGE=1 -DBB_WITH_STEP_CONDITIONS=1 -DBB_WITH_RETRO_TAKE=1 -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined,float-cast-overflow tests/test_step_level.c $SC firmware/src/bb/bb_phrase_strike.c firmware/src/bb/bb_live_record.c firmware/src/bb/bb_gen.c firmware/src/bb/bb_retro_take.c -lm -o /tmp/test_step_level && /tmp/test_step_level
# 2.4: MIDI Song Position, with the candidate's own defines.
BBF="$(tr ' ' '\n' < big-beat/emulator/flags.txt | grep '^-DBB_' | tr '\n' ' ') $(python3 -c "
import json;d=json.load(open('RELEASE-BUILD-PINS.json'))['candidate_defines']
print(' '.join('-D%s=%s'%(k,v) for k,v in d.items() if k.startswith('BB_')))")"
cc -std=c11 -w -Ifirmware/src -Ifirmware/src/bb -Ifirmware/src/bb/x0x -Ibuild/gen $BBF -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined,float-cast-overflow tests/test_song_position.c firmware/src/bb/bb_core.c firmware/src/bb/bb_control.c -lm -o /tmp/test_song_position && /tmp/test_song_position
# 2.4: the sound code itself. Every unit of the candidate's audio owner, built for the host with its own
# defines, played at every setting's two ends and with random commands (tests/test_sound.c).
SND=/tmp/bb1-test-sound; rm -rf $SND; mkdir -p $SND
python3 tests/sound_units.py . > $SND/units.txt
SNDF="$(grep '^FLAGS' $SND/units.txt | cut -d' ' -f2-)"
SNDC="cc -std=gnu11 -w -Ifirmware/hal -Ifirmware/src -Ibuild/gen -Ifirmware/src/bb -Ifirmware/src/bb/x0x $SNDF -g -O1 -fno-omit-frame-pointer -ffunction-sections -fdata-sections -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined,float-cast-overflow"
(grep '^UNIT' $SND/units.txt; echo "UNIT tests/test_sound.c") | while read _ f own; do
    $SNDC $own -c $f -o $SND/$(basename $f .c).o
done
cc -g -fsanitize=address,undefined,float-cast-overflow -Wl,--gc-sections $SND/*.o -lm -o $SND/test_sound && $SND/test_sound
# A failed flash read must never turn a valid set into an empty slot.
mkdir -p build/host-tests
cc -std=c11 -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined,float-cast-overflow \
    -Ifirmware/src -Ifirmware/src/bb tests/test_storage_read_fault.c firmware/src/bb/bb_crc32.c \
    -o build/host-tests/test_storage_read_fault && build/host-tests/test_storage_read_fault
# MIDI congestion must retain input and allow STOP through a full queue.
cc -std=c11 -w -Ifirmware/src -Ifirmware/src/bb -Ifirmware/src/bb/x0x -Ibuild/gen $BBF \
    -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined,float-cast-overflow \
    tests/test_midi_backpressure.c firmware/src/bb/bb_core.c firmware/src/bb/bb_control.c -lm \
    -o build/host-tests/test_midi_backpressure && build/host-tests/test_midi_backpressure
# The same for the four user kits, which share one object: a failed read must not drop the other three.
sed -n '/^static unsigned bb_uk_bank_read/,/^#endif/p' firmware/src/bb_target_session.c | sed '$d' > build/host-tests/user_kit_store.inc
cc -std=c11 -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined,float-cast-overflow \
    -ffunction-sections -Wl,--gc-sections -Ibuild/host-tests -Ifirmware/src -Ifirmware/src/bb tests/test_user_kit_read_fault.c firmware/src/bb/bb_user_kit.c firmware/src/bb/bb_wire.c firmware/src/bb/bb_crc32.c \
    -o build/host-tests/test_user_kit_read_fault && build/host-tests/test_user_kit_read_fault
