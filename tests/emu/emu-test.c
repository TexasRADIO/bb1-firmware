
/* ---- test-only exports (appended by host_prep.py when BB_EMU_TEST is set; never in the published emulator) ---- */
/* The storage areas as a blank NOR, and the boot's flash check passed. Call before emu_init. */
EMU_EXPORT(emu_test_flash) void emu_test_flash(void)
{
    memset((void *)fm1_xip_ptr(0x97000u), 0xFF, 0xA0000u - 0x97000u);
    memset((void *)fm1_xip_ptr(0xDC000u), 0xFF, 0x100000u - 0xDC000u);
    flash_ok = 1;
}
/* One MIDI packet as the USB or TRS input interrupt would queue it, stamped `ms` (the firmware clock is advanced
 * to it first if it is later, as real time would). source: 1 USB, 2 TRS. */
EMU_EXPORT(emu_test_midi) unsigned emu_test_midi(unsigned status, unsigned a, unsigned b, unsigned source, unsigned ms)
{
    uint32_t keep = fm1_ms, cin = status >= 0xF8u ? 15u : status == 0xF2u ? 3u : status >> 4;   /* F2: Song Position */
    unsigned ok;
    usb.config = 1; usb.suspended = 0;
    fm1_ms = ms;
    ok = (unsigned)midi_enqueue(cin | status << 8 | a << 16 | b << 24, source);
    fm1_ms = keep;
    return ok;
}
EMU_EXPORT(emu_test_ms) unsigned emu_test_ms(void) { return fm1_ms; }
EMU_EXPORT(emu_test_bpm) unsigned emu_test_bpm(void) { return bb_sound.core.bpm; }
EMU_EXPORT(emu_test_clock_source) void emu_test_clock_source(unsigned source)
{
    bb_midi_compat_settings c = bb_midi_compat_config;
    c.clock_source = (uint8_t)source;
    (void)bb_midi_configure(&c);
}
/* The engine's own counters: hits played per drum machine, hits it had to leave out, sampled voices sounding now. */
EMU_EXPORT(emu_test_hits) unsigned emu_test_hits(unsigned m) { return m < 2u ? bb_sound.hits[m] : 0u; }
EMU_EXPORT(emu_test_denied) unsigned emu_test_denied(void) { return bb_sound.sample_rejected; }
EMU_EXPORT(emu_test_voices) unsigned emu_test_voices(unsigned layer)
{
    const bb_sample_audio_binding *s = layer ? bb_sound.sample_b : bb_sound.sample;
    unsigned n = 0, i;
    if (!s || !s->slots) return 0u;
    for (i = 0; i < s->count; i++) n += s->slots[i].voice.active != 0;
    return n | s->count << 8;
}
EMU_EXPORT(emu_test_session) unsigned emu_test_session(void) { return (unsigned)bb_session_job | (unsigned)bb_session_loaded << 8; }
EMU_EXPORT(emu_test_playhead) unsigned emu_test_playhead(unsigned m) { return bb_audio_phrase_playhead(&bb_sound, m) | bb_playhead[m] << 8; }
EMU_EXPORT(emu_test_ticks) unsigned emu_test_ticks(void) { return bb_ticks; }
