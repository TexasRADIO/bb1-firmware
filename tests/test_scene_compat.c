/* SPDX-License-Identifier: GPL-3.0-only */
/* rc.2: a scene saved by a build with step conditions, with no condition in it, must be the bytes 2.3 writes
 * and reads (record version 4). Built twice by run.sh: with conditions it writes scene-c.bin, without it
 * writes scene-n.bin; run.sh compares the two files. A scene that does use a condition is version 5. */
#include "bb/bb_rich_scene.h"
#include "bb/bb_phrase_nudge.h"
#include "bb/bb_core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* one snare on step 5 of a 16-step bar: the smallest phrase the codec calls canonical */
static void one_hit(bb_phrase *p)
{
    memset(p, 0, sizeof *p);
    p->length = 16; p->lattice = BB_FDL_SIXTEENTHS; p->bars = 1; p->count = 1;
    p->events[0] = (uint16_t)(BB_FDV_SD | 4u << 5);
}
int main(int argc, char **argv)
{
    static uint8_t out[8192];
    static bb_phrase p[2], back[2];
    static bb_phrase_nudges nd[2], nback[2];
    static bb_core core;
    uint8_t mask = 0; const void *nested = 0; size_t nlen = 0, n;
    const size_t body = 64;
    assert(argc == 2);
    memset(out, 0, sizeof out);
    memcpy(out + BB_RICH_SCENE_OVERHEAD, "BBSC", 4);            /* a nested scene the framing recognises */
    n = bb_rich_scene_finish_v4(out, sizeof out, body, p, nd, 0, &core);
    assert(n && out[4] == 4);                                   /* nothing in it needs the newer record */
    assert(bb_rich_scene_open_v4(out, n, back, nback, &mask, &nested, &nlen));
    /* with a rhythm in machine A: still the record 2.3 knows, byte for byte (run.sh compares the two builds) */
    one_hit(&p[0]);
    memset(out, 0, sizeof out); memcpy(out + BB_RICH_SCENE_OVERHEAD, "BBSC", 4);
    n = bb_rich_scene_finish_v4(out, sizeof out, body, p, nd, 1, &core);
    assert(n && out[4] == 4);
    assert(bb_rich_scene_open_v4(out, n, back, nback, &mask, &nested, &nlen) && mask == 1 && back[0].count == 1);
    { FILE *f = fopen(argv[1], "wb"); assert(f); fwrite(out, 1, n, f); fclose(f); }
    printf("PASS: scene record version %u, %zu bytes, written and read back\n", out[4], n);
#if BB_WITH_STEP_CONDITIONS
    /* ...and once a step carries a condition, the newer record, which keeps it */
    {   /* HALF THE TIME: about half the passes, not the same passes for every hit, and the same on every run */
        unsigned a = 0, b = 0, same = 0;
        for (uint32_t loop = 0; loop < 64; loop++) {
            int x = bb_phrase_condition_play(BB_PC_CHANCE, loop, 0, 3), y = bb_phrase_condition_play(BB_PC_CHANCE, loop, 0, 4);
            a += (unsigned)x; b += (unsigned)y; same += x == y;
            assert(x == bb_phrase_condition_play(BB_PC_CHANCE, loop, 1, 3));
        }
        assert(a >= 22 && a <= 42 && b >= 22 && b <= 42 && same < 50);
        puts("PASS: a half-the-time step plays on about half the passes");
    }
    assert(bb_phrase_condition_set(&p[0], 0, BB_PC_FILL));
    memset(out, 0, sizeof out); memcpy(out + BB_RICH_SCENE_OVERHEAD, "BBSC", 4);
    n = bb_rich_scene_finish_v4(out, sizeof out, body, p, nd, 1, &core);
    assert(n && out[4] == 5);
    assert(bb_rich_scene_open_v4(out, n, back, nback, &mask, &nested, &nlen) && bb_phrase_condition(&back[0], 0) == BB_PC_FILL);
    puts("PASS: a scene with a fill-only step is record version 5 and keeps the condition");
#endif
    return 0;
}
