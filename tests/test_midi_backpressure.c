/* Exercise the real MIDI planner and command queue under congestion. */
#include <assert.h>
#include <stdio.h>
#include "bb_core.h"
#include "bb_control.h"
#include "bb_midi_compat.h"

static uint32_t packet(unsigned cin,unsigned status,unsigned a,unsigned b) {
    return cin | status<<8 | a<<16 | b<<24;
}
static void fill(bb_commands *q,unsigned count) {
    bb_command c={0}; c.type=BB_CMD_TEMPO; c.value=120;
    while(q->count<count) assert(bb_command_push(q,&c));
}
int main(void) {
    static bb_core core;
    bb_commands q;
    bb_midi_compat_state state;
    bb_midi_compat_settings config=bb_midi_settings_default();
    bb_init(&core,48000);
    assert(bb_commands_init(&q,0,0,0));
    bb_midi_compat_reset(&state);
    fill(&q,BB_COMMAND_CAPACITY-4);
    uint32_t note=packet(9,0x99,36,100);
    assert(!bb_midi_compat_dispatch(&state,&config,note,BB_KEY_USB,0,&q));
    assert(state.pending && q.count==BB_COMMAND_CAPACITY-4);
    assert(!bb_midi_compat_dispatch(&state,&config,note,BB_KEY_USB,500,&q));
    assert(q.count==BB_COMMAND_CAPACITY-4);
    bb_apply_pending(&core,&q);
    assert(bb_midi_compat_dispatch(&state,&config,note,BB_KEY_USB,1000,&q));
    assert(!state.pending && q.count==1);
    assert(q.items[q.read].type==BB_CMD_DRUM_TRIGGER && q.items[q.read].value==100);
    bb_apply_pending(&core,&q);

    /* Stop is admitted even when every FIFO slot is occupied. */
    fill(&q,BB_COMMAND_CAPACITY);
    assert(bb_midi_compat_dispatch(&state,&config,packet(15,0xfc,0,0),BB_KEY_USB,2000,&q));
    assert(q.stop_pending && q.count==BB_COMMAND_CAPACITY);
    bb_apply_pending(&core,&q);
    assert(!core.running && bb_commands_idle(&q));

    /* A newer Stop cancels a parked Start rather than restarting playback. */
    fill(&q,BB_COMMAND_CAPACITY-4);
    uint32_t start=packet(15,0xfa,0,0);
    assert(!bb_midi_compat_dispatch(&state,&config,start,BB_KEY_USB,3000,&q));
    assert(state.pending);
    bb_command stop={0}; stop.type=BB_CMD_TRANSPORT;
    assert(bb_command_push(&q,&stop));
    assert(bb_midi_compat_dispatch(&state,&config,start,BB_KEY_USB,4000,&q));
    assert(!state.pending && q.stop_pending);
    bb_apply_pending(&core,&q);
    assert(!core.running && bb_commands_idle(&q));
    puts("PASS: MIDI backpressure, retry, reserved slots and STOP priority");
    return 0;
}
