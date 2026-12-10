/* SPDX-License-Identifier: GPL-3.0-only */
/* 2.4: a step's level (ghost, soft, normal, accent), and a recorded hit keeping the strength it was played at. */
#include "bb/bb_rich_scene.h"
#include "bb/bb_phrase_nudge.h"
#include "bb/bb_phrase_strike.h"
#include "bb/bb_pattern_edit.h"
#include "bb/bb_core.h"
#include "bb_nav.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int bb_drum808_source_trigger(drum808_t *d, unsigned voice, float velocity) { (void)d; (void)voice; (void)velocity; return 1; }
static float struck(const bb_phrase *p, unsigned ordinal)
{
    bb_phrase_controls c; bb_phrase_hit hit;
    assert(bb_phrase_controls_prepare(p, &c));
    assert(bb_phrase_hit_resolve(p, &c, (uint32_t)p->events[ordinal] | (uint32_t)ordinal << 16, &hit) == 1);
    return hit.velocity;
}
int main(void)
{
    static bb_phrase p, q, pair[2], back[2];
    static bb_phrase_nudges nd[2], nback[2];
    static bb_core core;
    static uint8_t out[8192];
    unsigned level = 99;
    /* two snares on step 5 (a doubled source hit) and a kick on step 1 */
    p.length = 16; p.lattice = BB_FDL_SIXTEENTHS; p.bars = 1; p.count = 3;
    p.events[0] = (uint16_t)(BB_FDV_SD | 4u << 5);
    p.events[1] = (uint16_t)(BB_FDV_BD | 0u << 5);
    p.events[2] = (uint16_t)(BB_FDV_SD | 4u << 5 | BB_FDI_ACCENTED << 11);
    assert(bb_phrase_level_cell(&p, BB_FDV_SD, 4, &level) == 2 && level == BB_PL_NORMAL);   /* the two differ */
    assert(bb_phrase_level_cell(&p, BB_FDV_SD, 3, &level) == 0);                            /* no hit there */
    assert(!bb_phrase_level_set_cell(&p, BB_FDV_SD, 3, BB_PL_GHOST));                       /* and none is made */
    assert(!bb_phrase_level_set_cell(&p, BB_FDV_SD, 4, BB_PL_COUNT));
    float v[BB_PL_COUNT];
    for (unsigned l = 0; l < BB_PL_COUNT; l++) {
        q = p;
        assert(bb_phrase_level_set_cell(&q, BB_FDV_SD, 4, l));
        assert(bb_phrase_level_cell(&q, BB_FDV_SD, 4, &level) == 1 && level == l);          /* both hits took it */
        assert(q.events[1] == p.events[1] && q.count == p.count);                           /* the kick untouched */
        assert((q.events[0] & 0x07ffu) == (p.events[0] & 0x07ffu) && (q.events[0] >> 13) == (p.events[0] >> 13));
        assert(bb_phrase_has_ghost(&q) == (l == BB_PL_GHOST));
        v[l] = struck(&q, 0);
        assert(struck(&q, 2) == v[l]);
    }
    assert(v[BB_PL_GHOST] < v[BB_PL_SOFT] && v[BB_PL_SOFT] < v[BB_PL_NORMAL] && v[BB_PL_NORMAL] < v[BB_PL_ACCENT]);
    assert(v[BB_PL_ACCENT] == 1.0f && v[BB_PL_NORMAL] == D8_VEL_NORMAL);
    printf("PASS: step level: ghost %.3f, soft %.3f, normal %.3f, accent %.3f; every hit on the step takes it, nothing else moves\n",
           v[0], v[1], v[2], v[3]);

    /* a scene: without a ghost stroke it is the record 2.3 reads; with one, the newer record, and it comes back */
    memcpy(out + BB_RICH_SCENE_OVERHEAD, "BBSC", 4);
    pair[0] = p; assert(bb_phrase_level_set_cell(&pair[0], BB_FDV_SD, 4, BB_PL_SOFT));
    size_t n = bb_rich_scene_finish_v4(out, sizeof out, 64, pair, nd, 1, &core);
    assert(n && out[4] == 4);
    memset(out, 0, sizeof out); memcpy(out + BB_RICH_SCENE_OVERHEAD, "BBSC", 4);
    assert(bb_phrase_level_set_cell(&pair[0], BB_FDV_SD, 4, BB_PL_GHOST));
    n = bb_rich_scene_finish_v4(out, sizeof out, 64, pair, nd, 1, &core);
    uint8_t mask = 0; const void *nested = 0; size_t nlen = 0;
    assert(n && out[4] == 5);
    assert(bb_rich_scene_open_v4(out, n, back, nback, &mask, &nested, &nlen) && mask == 1);
    assert(bb_phrase_level_cell(&back[0], BB_FDV_SD, 4, &level) == 1 && level == BB_PL_GHOST);
    puts("PASS: a soft step saves in the record 2.3 reads; a ghost step saves in record version 5 and comes back");

    /* recording: a plain pad hit is kept as a normal stroke, one with REC held as an accent */
    static bb_live_record take;
    assert(bb_live_record_begin(&take, &p, 1, 0, 0, 6000) == BB_REC_OK);
    assert(bb_live_record_hit_cell(&take, 8, BB_FDV_CP, 0) == BB_REC_OK);
    assert(bb_live_record_hit_cell(&take, 10, BB_FDV_CP, 1) == BB_REC_OK);
    assert(bb_phrase_level_cell(&take.take, BB_FDV_CP, 8, &level) == 1 && level == BB_PL_NORMAL);
    assert(bb_phrase_level_cell(&take.take, BB_FDV_CP, 10, &level) == 1 && level == BB_PL_ACCENT);
    /* a hit from MIDI keeps the nearest level to how it sounded; a harder strike on the same step raises it */
    assert(bb_phrase_strength_of_velocity(127) == BB_FDI_ACCENTED && bb_phrase_strength_of_velocity(88) == BB_FDI_ABSENT);
    assert(bb_phrase_strength_of_velocity(100) == BB_FDI_ABSENT && bb_phrase_strength_of_velocity(110) == BB_FDI_ACCENTED);
    assert(bb_phrase_strength_of_velocity(55) == BB_FDI_UNACCENTED && bb_phrase_strength_of_velocity(30) == BB_FDI_GHOST);
    assert(bb_phrase_strength_of_velocity(1) == BB_FDI_GHOST);
    assert(bb_live_record_hit_cell(&take, 12, BB_FDV_CP, bb_phrase_strength_of_velocity(30)) == BB_REC_OK);
    assert(bb_phrase_level_cell(&take.take, BB_FDV_CP, 12, &level) == 1 && level == BB_PL_GHOST);
    assert(bb_live_record_hit_cell(&take, 12, BB_FDV_CP, bb_phrase_strength_of_velocity(20)) == BB_REC_DUPLICATE);
    assert(bb_live_record_hit_cell(&take, 12, BB_FDV_CP, bb_phrase_strength_of_velocity(60)) == BB_REC_OK);
    assert(bb_phrase_level_cell(&take.take, BB_FDV_CP, 12, &level) == 1 && level == BB_PL_SOFT);
    assert(bb_live_record_hit_cell(&take, 4, BB_FDV_SD, BB_FDI_ACCENTED) == BB_REC_DUPLICATE);   /* what was there is not raised */
    /* the same through TAKE (the last loop, after the fact): its word carries the strength plus one */
    #define HEARD(cell, velocity) (uint16_t)(BB_FDV_CP | (cell) << 5 | (bb_phrase_strength_of_velocity(velocity) + 1u) << 11)
    const uint16_t heard[5] = { HEARD(8u, 88), HEARD(10u, 127), HEARD(12u, 30), HEARD(12u, 60), HEARD(12u, 20) };
    assert(bb_pe_retro_merge(&p, heard, 5, &q) == BB_PE_OK && q.count == 6);
    assert(bb_phrase_level_cell(&q, BB_FDV_CP, 8, &level) == 1 && level == BB_PL_NORMAL);
    assert(bb_phrase_level_cell(&q, BB_FDV_CP, 10, &level) == 1 && level == BB_PL_ACCENT);
    assert(bb_phrase_level_cell(&q, BB_FDV_CP, 12, &level) == 1 && level == BB_PL_SOFT);
    assert(!memcmp(q.events, p.events, 3 * sizeof p.events[0]));                            /* what was there is kept */
    puts("PASS: REC and TAKE keep a hit at the level nearest to how it was played: pad, REC-held pad, or any MIDI velocity");
    (void)bb_nav_knobs;
    return 0;
}
