/* SPDX-License-Identifier: GPL-3.0-only */
/* Drum first (2.4 draft): the front-panel rules, checked on the host against the real bb_nav.c. */
#include "bb_nav.h"
#include "bb/bb_top_mode.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static bb_nav_state s;
static bb_nav_in in;
static bb_nav_out o;
static uint32_t now = 1000;

static void scan(uint32_t pressed, uint32_t held)
{
    in.pressed = pressed; in.held = held | pressed; in.now_ms = now += 10;
    bb_nav_input(&s, &in, &o);
    memset(in.enc, 0, sizeof in.enc); in.keys = 0;
}
static void tap(unsigned b) { scan(BB_NAV_BIT(b), 0); scan(0, 0); }

int main(void)
{
    uint8_t arg;
    /* The firmware's boot: the drum machine's step row. */
    bb_nav_init(&s, BB_NAV_PLAY, 500);
    s.play_keys = BB_NAV_PLAY_STEPS;
    bb_nav_set_instrument(&s, BB_NAV_INSTR_DRUM, 1);
    assert(s.page == BB_NAV_PLAY && s.landing);

    /* Sixteen white keys are steps; eleven black keys are the eleven drums. */
    for (unsigned n = 1; n <= 16; n++) { assert(bb_nav_key_role(&s, BB_NAV_WHITE(n), 0, &arg) == BB_NAV_K_STEP && arg == n - 1); }
    for (unsigned n = 1; n <= 11; n++) { assert(bb_nav_key_role(&s, BB_NAV_BLACK(n), 0, &arg) == BB_NAV_K_VOICE && arg == n - 1); }

    /* KNOB 1-4 on the step row are the selected drum. */
    {
        uint8_t roles[4]; const char *labels[4];
        bb_nav_knobs(&s, roles, labels);
        assert(roles[0] == BB_NAV_R_VOICE_LEVEL && roles[1] == BB_NAV_R_TUNE && roles[2] == BB_NAV_R_DECAY && roles[3] == BB_NAV_R_TONE);
    }

    /* SELECT on home is tempo, with no REC. */
    in.enc[BB_NAV_E_SELECT] = 3; scan(0, 0);
    assert(o.enc[BB_NAV_E_SELECT].target == BB_NAV_TO_TEMPO && o.enc[BB_NAV_E_SELECT].delta == 3);
    assert(s.page == BB_NAV_PLAY && s.landing);

    /* EDIT trades drum machine A and B. */
    assert(bb_nav_button_role(&s, &in.facts, BB_NAV_B_EDIT, 0) == BB_NAV_BR_DECK);
    scan(BB_NAV_BIT(BB_NAV_B_EDIT), 0);
    assert(o.kev_count == 1 && o.kev[0].role == BB_NAV_K_DRUM_FOCUS);
    scan(0, 0);

    /* HOME on home asks for the next instrument (BIG BEAT, DILLO, the Band); from the Band, back to the drums. */
    tap(BB_NAV_B_HOME);
    assert(o.enc[BB_NAV_E_SELECT].target == BB_NAV_TO_INSTRUMENT && o.enc[BB_NAV_E_SELECT].delta == 1);
    assert(bb_top_mode_step(BB_TOP_BIG_BEAT, 1) == BB_TOP_DILLO && bb_top_mode_step(BB_TOP_DILLO, 1) == BB_TOP_CONDUCTOR);
    assert(bb_top_mode_step(BB_TOP_BIG_BEAT, 2) == BB_TOP_CONDUCTOR && bb_top_mode_step(BB_TOP_CONDUCTOR, -2) == BB_TOP_BIG_BEAT);

    /* From another page HOME goes home, and home is the step row. */
    tap(BB_NAV_B_FX);
    assert(s.page == BB_NAV_FX && !s.landing);
    tap(BB_NAV_B_HOME);
    assert(s.page == BB_NAV_PLAY && s.play_keys == BB_NAV_PLAY_STEPS && s.landing);
    assert(o.enc[BB_NAV_E_SELECT].target != BB_NAV_TO_INSTRUMENT);

    /* ARP is the live face; off the landing SELECT is the local player control again. */
    tap(BB_NAV_B_ARP);
    assert(s.page == BB_NAV_PLAY && s.play_keys == BB_NAV_PLAY_LIVE && !s.landing);
    in.enc[BB_NAV_E_SELECT] = 1; scan(0, 0);
    assert(o.enc[BB_NAV_E_SELECT].target == BB_NAV_TO_INSTRUMENT);

    /* A rhythm loads when ALGORITHM comes to rest, and the step row returns; a kit loads when PRESETS rests. */
    tap(BB_NAV_B_HOME); if (s.page != BB_NAV_PLAY) tap(BB_NAV_B_HOME);
    in.enc[BB_NAV_E_ALGO] = 1; scan(0, 0);
    assert(s.page == BB_NAV_PATTERN);
    in.facts.list_cursor = 2; in.facts.list_playing = 0; in.facts.list_count = 10;
    scan(0, 0);
    assert(!(o.actions & BB_NAV_A_PATTERN_CONFIRM));          /* still within the settle time */
    now += BB_NAV_SETTLE_MS; scan(0, 0);
    assert((o.actions & BB_NAV_A_PATTERN_CONFIRM) && s.page == BB_NAV_PLAY && s.play_keys == BB_NAV_PLAY_STEPS);
    scan(0, 0);
    assert(!(o.actions & BB_NAV_A_PATTERN_CONFIRM));          /* once */
    in.enc[BB_NAV_E_PRESET] = 1; scan(0, 0);
    assert(s.page == BB_NAV_KIT);
    in.facts.list_cursor = 1; in.facts.list_playing = 0;
    now += BB_NAV_SETTLE_MS; scan(0, 0);
    assert(o.actions & BB_NAV_A_KIT_CONFIRM);
    in.enc[BB_NAV_E_PRESET] = 1; scan(0, 0);
    in.facts.list_cursor = 0;                                 /* back on the kit that is playing: nothing to load */
    now += BB_NAV_SETTLE_MS; scan(0, 0);
    assert(!(o.actions & BB_NAV_A_KIT_CONFIRM));
    memset(&in.facts, 0, sizeof in.facts);

    /* rc.2: SEQ from the pads returns to the one home (no second step page); EDIT in the rhythm list loads and goes home. */
    tap(BB_NAV_B_HOME); if (s.page != BB_NAV_PLAY) tap(BB_NAV_B_HOME);
    tap(BB_NAV_B_ARP); assert(!s.landing);
    tap(BB_NAV_B_SEQ); assert(s.page == BB_NAV_PLAY && s.play_keys == BB_NAV_PLAY_STEPS && s.landing);
    in.enc[BB_NAV_E_ALGO] = 1; scan(0, 0); assert(s.page == BB_NAV_PATTERN);
    scan(BB_NAV_BIT(BB_NAV_B_EDIT), 0);
    assert((o.actions & BB_NAV_A_PATTERN_CONFIRM) && s.page == BB_NAV_PLAY && s.landing);
    scan(0, 0);
    /* rc.2: a save asked for while playing is taken (the firmware pays it at the stop); a load still waits. */
    in.facts.running = 1;
    scan(BB_NAV_BIT(BB_NAV_B_SAVE), BB_NAV_BIT(BB_NAV_B_REC));
    assert(o.actions & BB_NAV_A_QUICK_SAVE);
    scan(0, 0);
    in.facts.running = 0;
    /* rc.2: a held step owns K2 (nudge) and K4 (ratchet); K1 and K3 do nothing and do not toggle the step. */
    in.keys = in.keys_held = 1u << BB_NAV_WHITE(1); in.facts.step_length = 16; scan(0, 0);
    if (s.step_hold) {
        in.keys_held = 1u << BB_NAV_WHITE(1); in.enc[BB_NAV_E_K3] = 1; scan(0, 0);
        assert(o.enc[BB_NAV_E_K3].target == BB_NAV_TO_NONE || BB_WITH_STEP_CONDITIONS);
        in.keys_held = 0; scan(0, 0);
        for (unsigned i = 0; i < o.kev_count; i++) assert(o.kev[i].role != BB_NAV_K_STEP || BB_WITH_STEP_CONDITIONS);
    }
    /* 2.4: a held step and K1 is the step's level; the turn is consumed and the step is not toggled. */
    in.keys = in.keys_held = 0; scan(0, 0);
    in.keys = in.keys_held = 1u << BB_NAV_WHITE(1); scan(0, 0);
    if (s.step_hold) {
        const char *labels[4]; uint8_t roles[4];
        bb_nav_knobs(&s, roles, labels); assert(!strcmp(labels[0], "LEVEL"));
        in.keys = 0; in.keys_held = 1u << BB_NAV_WHITE(1); in.enc[BB_NAV_E_K1] = -1; scan(0, 0);
        assert(o.enc[BB_NAV_E_K1].target == BB_NAV_TO_LEVEL && o.enc[BB_NAV_E_K1].delta == -1 && o.enc[BB_NAV_E_K1].index == 0);
        in.keys_held = 0; scan(0, 0);
        for (unsigned i = 0; i < o.kev_count; i++) assert(o.kev[i].role != BB_NAV_K_STEP);
    }
    in.keys = in.keys_held = 0; scan(0, 0);
    /* rc.2: with fills in the build, SEQ on the step row is the fill; without, it is still the steps button. */
    bb_nav_set_features(&s, s.features | BB_NAV_F_FILL);
    assert(bb_nav_button_role(&s, &in.facts, BB_NAV_B_SEQ, 0) == BB_NAV_BR_FILL);
    tap(BB_NAV_B_ARP);
    assert(bb_nav_button_role(&s, &in.facts, BB_NAV_B_SEQ, 0) == BB_NAV_BR_STEPS);
    assert(bb_nav_key_role(&s, BB_NAV_BLACK(5), 0, &arg) == BB_NAV_K_FILL);
    memset(&in.facts, 0, sizeof in.facts);

    /* The Band's landing: HOME returns to the drum machine. */
    bb_nav_init(&s, BB_NAV_STUDIO, 500);
    tap(BB_NAV_B_HOME);
    assert(o.enc[BB_NAV_E_SELECT].target == BB_NAV_TO_INSTRUMENT && o.enc[BB_NAV_E_SELECT].delta == -2);

    /* A synth's home is still its keyboard. */
    bb_nav_init(&s, BB_NAV_PLAY, 500);
    bb_nav_set_instrument(&s, BB_NAV_INSTR_DILLO, 1);
    tap(BB_NAV_B_FX); tap(BB_NAV_B_HOME);
    assert(s.page == BB_NAV_PLAY && s.play_keys == BB_NAV_PLAY_LIVE);
    puts("PASS: drum first: step row home, eleven drums on black keys, SELECT tempo, EDIT A/B, HOME trades the Band, drum knobs, load at rest,\n      one home, EDIT loads, save owed while playing, held-step knobs, fill on SEQ");
    return 0;
}
