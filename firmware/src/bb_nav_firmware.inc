                                        
                                                                    
  
                                                       
                                                                   
                                                                             
                                                                              
                                                                             
                                                                         
                                                                         
                                                                       
                                                                  
#define BB_NAV_FIRMWARE_INCLUDE 1
/* 2.1 P1: keys that exist only with their firmware views are roles only in those builds */
#if defined(BB_WITH_DILLO_KIT_VIEW) && BB_WITH_DILLO_KIT_VIEW
#define BB_NAV_HAS_DILLO_VIEW 1
#else
#define BB_NAV_HAS_DILLO_VIEW 0
#endif
#if defined(BB_WITH_LIVE_CAPTURE) && BB_WITH_LIVE_CAPTURE
#define BB_NAV_HAS_SONG_RECORD 1
#else
#define BB_NAV_HAS_SONG_RECORD 0
#endif
#include "bb_nav.c"
#include "bb/bb_top_mode.h"
#undef BB_NAV_FIRMWARE_INCLUDE
#undef B
#undef BOTH_OCT
#undef NONE_IDX

#define BB_NAV_FEATURES (BB_NAV_F_TAP | BB_NAV_F_SCALE | BB_NAV_F_THROW | BB_NAV_F_STEP_PITCH \
    | (BB_WITH_STEP_CONDITIONS ? BB_NAV_F_FILL : 0u))
/* FILL is present only with the condition prototype. F_RESTART and
 * F_FAV_KITS still need their integration work and remain dark. */

static bb_nav_state bb_nav;
static bb_nav_out bb_nav_o;                                            /* main-loop scratch, not on the stack */
static bb_nav_out bb_nav_aux_o __attribute__((section(".pool")));      /* forced page / kit confirmed (never nested) */
static bb_nav_facts bb_nav_f;                                     /* facts of the last scan (LEDs, drawing) */
/* 2.1 P1: 2.0's 26-byte facts object stays in .bss as a copy of the 2.0 fields (written with the LEDs). The firmware
 * is one translation unit whose small statics the compiler packs by size; keeping the set unchanged keeps every
 * interrupt / CPU1 function byte-identical (Lane S timing identity), at no RAM cost against 2.0. */
typedef struct { uint8_t b[22]; uint16_t steps; uint8_t slot, display; } bb_nav_facts20;   /* bb_nav_facts as in 2.0 */
_Static_assert(sizeof(bb_nav_facts20) == 26 && offsetof(bb_nav_facts, gen_mode) == 26, "2.0 facts are the first 26 bytes");
static bb_nav_facts20 bb_nav_f20;   /* 2.0 fields; the status bar reads its QUEUED byte */
static void bb_arr_open(void);   /* bb_arranger_firmware.inc */
/* 2.1 P1: SONG, MIDI and the Dillo kit view perform their bb_nav roles in their own files (bb_arranger_firmware.inc,
 * bb_midi_ui_input.inc, bb_dillo_kit_firmware.inc, included after this one), reached through ONE hook in the pool that
 * bb_arr_boot installs (bb_p1_ops). Calling them directly from here would make the compiler meet their statics
 * earlier in the firmware's single translation unit, which repacks the small statics that interrupt code shares and
 * changes those functions' code. With the hook every interrupt / CPU1 function stays byte-identical (Lane S). */
enum { BB_P1_FACTS, BB_P1_SYNC, BB_P1_RECORD, BB_P1_EDIT, BB_P1_ARR_KNOB, BB_P1_MIDI_KNOB, BB_P1_SAVE, BB_P1_BANK,
       BB_P1_KEY, BB_P1_OPEN_SONG, BB_P1_DILLO_VIEW, BB_P1_SONG_ARMED /* 2.1 P3b */ };
static int (*bb_nav_p1_hook)(unsigned op,unsigned a,int b) __attribute__((section(".pool")));
static int bb_nav_p1(unsigned op,unsigned a,int b){return bb_nav_p1_hook?bb_nav_p1_hook(op,a,b):0;}
static void bb_nav_ratchet_turn(unsigned key_step,int delta);   /* 2.0 ratchets, below */
static void bb_nav_level_turn(unsigned key_step,int delta);     /* 2.4 step level, below */
#if BB_WITH_STEP_CONDITIONS
static void bb_nav_condition_turn(unsigned key_step,int delta);
#endif
static uint8_t bb_nav_row;           /* focus: 0 DRUM A, 1 DRUM B, 2 DILLO BASS, 3 DILLO LEAD (Duo) */
#if BB_WITH_STEP_CONDITIONS
/* Latest desired momentary state and the newest state admitted to the FIFO.
 * A full queue may delay a press or release, but cannot strand FILL on: every
 * scan retries the unsent latest state. */
static uint8_t bb_fill_requested[BB_RICH_DRUMS],bb_fill_queued[BB_RICH_DRUMS];
#endif
static uint8_t bb_nav_top_mode;       /* SELECT: CONDUCTOR, BIG BEAT, DILLO */
static uint8_t bb_nav_conductor_row;  /* local focus inside the Conductor; B1/B2/B3 own it */
static uint8_t bb_nav_big_beat_row;   /* A/B layer last used inside the Big Beat instrument */
static uint8_t bb_nav_shown_page=0xFF,bb_nav_shown_row=0xFF; /* last projection */
static uint8_t bb_nav_meters;        /* GLOBAL white 3: meters on the GLOBAL page */
static uint8_t bb_nav_swing_x2=112;  /* swing restored by SCL (x2 units, 112 = 56 %) */
static uint8_t bb_nav_gsolo[BB_MACHINES],bb_nav_gsolo_muted[BB_MACHINES];
static uint8_t bb_nav_isolo,bb_nav_isolo_muted,bb_nav_isolo_unmuted,bb_nav_isolo_enabled;
static uint8_t bb_nav_throw,bb_nav_throw_saved;
static uint8_t bb_save_owed __attribute__((section(".pool"))),bb_save_tries __attribute__((section(".pool")));   /* slot + 1; scans left */
#if BB_WITH_FX_ANCHOR
static bb_fx_settings bb_nav_fx_anchor;
static uint8_t bb_nav_fx_marked;
#endif
static void bb_nav_arm_pattern(const bb_player *p);
static int bb_nav_confirm_pattern(bb_player *p);
static uint32_t bb_nav_note_on[4],bb_nav_note_owed[4]; /* MIDI note bitmaps, Dillo */
static uint8_t bb_nav_note_phys[128];                  /* physical key of a sounding note */
static uint8_t bb_nav_phys[BB_NAV_KEYS];               /* logical key -> physical note bit */
static uint32_t bb_global_dirty_at;
#if BB_WITH_USER_KITS
/* 2.0 kit builder (bb_user_kit_firmware.inc, included right after this file) */
static void bb_uk_nav_mode(void),bb_uk_lane_key(unsigned),bb_uk_slot_key(unsigned),bb_uk_store(void),
            bb_uk_knob(unsigned,int),bb_uk_facts(bb_nav_facts *);
static int bb_uk_kit_turn(int),bb_uk_in_build(void),bb_uk_list_commit(void);
#endif

/* ------------------------------------------------------------ mapping */
static uint32_t bb_nav_buttons(uint32_t matrix) {
    uint32_t logical=0;
    for(unsigned b=0;b<NB;b++)if(matrix&(1u<<panel.btn[b]))logical|=1u<<b;
    return logical;
}
static uint32_t bb_nav_keys_logical(uint32_t notes) {
    uint32_t logical=0;
    for(unsigned k=0;k<27;k++)if(notes&(1u<<k)) {
        int w=bb_panel_white_step(k),b=bb_panel_black_index(k);
        logical|=w>=0?1u<<w:1u<<(16+b);
    }
    return logical;
}
static void bb_nav_map_init(void) {
    for(unsigned k=0;k<27;k++) {
        int w=bb_panel_white_step(k),b=bb_panel_black_index(k);
        bb_nav_phys[w>=0?(unsigned)w:16u+(unsigned)b]=(uint8_t)k;
    }
}
static unsigned bb_nav_is_drum(void){return bb_nav_row<2u;}
/* Dillo Duo: the focused synth, 0 = BASS (Dillo), 1 = LEAD. */
static unsigned bb_nav_synth(void){return BB_WITH_TELEGRAM&&bb_nav_row==3u?1u:0u;}
static bb_page bb_nav_face_page(void){return bb_nav_is_drum()?BB_DRUMS:bb_nav_synth()?BB_TELEGRAM:BB_DILLO;}

/* ------------------------------------------------------------ focus */
/* The drum whose steps are on the screen: the lit key and the lit chip are always this one. With a source
 * rhythm it is the drum its selected lane sounds, also just after a load put the selection back. */
static unsigned bb_nav_shown_voice(void) {
#if BB_WITH_RICH_DRUM_BROWSER
    if(bb_nav_is_drum()&&bb_nav.page==BB_NAV_PLAY&&bb_rich_active())return bb_rich_lanes[bb_rich_voices[bb_face.machine]%17u];
#endif
    return bb_face.voice;
}
static void bb_nav_focus_apply(void) {
    bb_face.requested.page=bb_nav_face_page();
    if(bb_nav_is_drum())bb_face.machine=bb_nav_row;
    hm_focus.selected=bb_nav_row;
    unsigned instrument=bb_nav_synth()?BB_NAV_INSTR_TELEGRAM:BB_NAV_INSTR_DILLO,banks=bb_nav_synth()?2u:1u;
    if(bb_nav_is_drum()) {
        instrument=BB_KIT_IS_909(bb_nav_row)?BB_NAV_INSTR_DRUM_909:BB_NAV_INSTR_DRUM;
        if(instrument==BB_NAV_INSTR_DRUM_909)banks=(bb909_control_count(bb_face.voice)+3u)/4u;
#if BB_WITH_BROWSER && BB_SAMPLE_HOST_INTEGRATION && defined(BB_SAMPLE_HYBRID_TRIAL)
        /* A sampled kit's drums are recordings: no tune, decay or tone to turn. The step row then keeps
         * the four group levels on the knobs; sound_banks 2 tells bb_nav so, at no cost in memory. */
        else {
            bb_sample_status st;
            if(bb_sound_pick.sample_count&&bb_audio_sample_status_layer(&bb_sound,bb_nav_row,&st)&&st.selected!=BB_SAMPLE_808_ID)banks=2u;
        }
#endif
    }
    bb_nav_set_instrument(&bb_nav,(uint8_t)instrument,(uint8_t)(banks?banks:1u));
    bb_nav_set_focus(&bb_nav,bb_nav_row);
    bb_nav_set_voice(&bb_nav,(uint8_t)bb_nav_shown_voice());
#if BB_WITH_RETRO_TAKE
    if(bb_nav_is_drum())(void)bb_audio_retro_focus(&bb_sound,bb_face.machine);
#endif
}
static void bb_nav_focus_move(int delta) {
    unsigned row=bb_nav_row;
    (void)st_select(&row,delta);
    if(row==bb_nav_row)return;
    bb_nav_row=(uint8_t)row;
    /* SELECT on an editor is the local player control.  Remember that local
     * choice before HOME redraws the destination landing; otherwise Kit B
     * (and an editor-focused Conductor part) appears to be selected but HOME
     * silently falls back to the older row. */
    if(bb_nav_top_mode==BB_TOP_CONDUCTOR&&row<3u)bb_nav_conductor_row=(uint8_t)row;
    if(bb_nav_top_mode==BB_TOP_BIG_BEAT&&row<2u)bb_nav_big_beat_row=(uint8_t)row;
    bb_face.bank=0;
    bb_nav_focus_apply();
    bb_dirty=1;
}

/* Conductor K4 chooses the musical scope without changing mute or solo state.
 * ALL preserves the last local row as the source for section names; A/B/DILLO
 * select that player for an intentional substitution. */
static void bb_nav_conductor_scope_move(int delta) {
    int scope=bb_limit((int)bb_nav.conduct_scope+bb_limit(delta,-3,3),
                       BB_NAV_CONDUCT_ALL,BB_NAV_CONDUCT_DILLO);
    if(scope==(int)bb_nav.conduct_scope)return;
    bb_nav_set_conduct_scope(&bb_nav,(uint8_t)scope);
    if(scope!=BB_NAV_CONDUCT_ALL) {
        unsigned row=(unsigned)scope-1u;
        bb_nav_conductor_row=(uint8_t)row;bb_nav_row=(uint8_t)row;
        bb_face.bank=0;bb_nav_focus_apply();
    }
    bb_dirty=1;
}

/* ------------------------------------------------------------ Dillo notes */
/* One owner of live-key note state (replaces bb_keys_sync for the panel). A
 * refused note-off stays owed and is retried before any new input. */
static int bb_nav_note_bit(const uint32_t *map,unsigned note){return (map[note>>5]>>(note&31u))&1u;}
static void bb_nav_note_set(uint32_t *map,unsigned note,int on){
    if(on)map[note>>5]|=1u<<(note&31u);else map[note>>5]&=~(1u<<(note&31u));
}
static uint8_t bb_nav_note_synth[128];                 /* the synth a sounding note went to (Duo) */
static int bb_nav_note_push(unsigned note,unsigned velocity) {
    bb_command c={0};c.type=BB_CMD_SYNTH_KEY;c.target=velocity?(uint8_t)bb_nav_synth():bb_nav_note_synth[note&127u];c.voice=(uint8_t)note;c.value=(uint16_t)velocity;
    return bb_command_push(&bb_sound.commands,&c);
}
static void bb_nav_note_lit(unsigned note,int on) {
    unsigned k=bb_nav_note_phys[note];
    unsigned s=bb_nav_note_synth[note&127u];
    if(k<27){if(on)bb_keys_sent[s]|=1u<<k;else bb_keys_sent[s]&=~(1u<<k);}
    bb_dirty=1;
}
static void bb_nav_note_off(unsigned note) {
    if(note>127||!bb_nav_note_bit(bb_nav_note_on,note))return;
    if(bb_nav_note_push(note,0)){bb_nav_note_set(bb_nav_note_on,note,0);bb_nav_note_set(bb_nav_note_owed,note,0);bb_nav_note_lit(note,0);}
    else {bb_nav_note_set(bb_nav_note_owed,note,1);bb_say(BB_TX(TX_KEY_RELEASE_WAIT));}
}
static void bb_nav_note_on_key(unsigned note,unsigned velocity,unsigned phys) {
    if(note>127)return;
    if(bb_face.requested.synths[bb_nav_synth()].muted)return;          /* as bb_keys_sync */
#if BB_WITH_SESSION
    if(bb_session_busy())return;                          /* no producer writes during scene hold */
#endif
    if(bb_nav_note_bit(bb_nav_note_on,note))bb_nav_note_off(note);  /* same pitch twice: re-trigger */
    if(bb_nav_note_bit(bb_nav_note_on,note))return;
    if(!bb_nav_note_push(note,velocity)){bb_say(BB_TX(TX_KEYS_BUSY_RETRY));return;}
    bb_nav_note_synth[note]=(uint8_t)bb_nav_synth();
    bb_nav_note_set(bb_nav_note_on,note,1);bb_nav_note_phys[note]=(uint8_t)phys;bb_nav_note_lit(note,1);
}
static void bb_nav_notes_retry(void) {
    for(unsigned w=0;w<4;w++)while(bb_nav_note_owed[w]) {
        unsigned note=w*32u+(unsigned)__builtin_ctz(bb_nav_note_owed[w]);
        if(!bb_nav_note_push(note,0))return;
        bb_nav_note_set(bb_nav_note_on,note,0);bb_nav_note_set(bb_nav_note_owed,note,0);bb_nav_note_lit(note,0);
    }
}
static void bb_nav_notes_all_off(void) {
    for(unsigned n=0;n<128;n++)if(bb_nav_note_bit(bb_nav_note_on,n))bb_nav_note_off(n);
}

/* ------------------------------------------------------------ sections */
static bb_player *bb_nav_player(void){return bb_library_current();}
static unsigned bb_nav_section_count(const bb_player *p){return p&&p->ready?(unsigned)bb_browser_part_count(&p->view):0u;}
/* The playing section of the focused instrument, on the bank being viewed. */
static unsigned bb_nav_section_playing(const bb_player *p) {
    if(!p||!p->ready||!p->playing.ticket)return BB_NAV_NONE_IDX;
    if(p->playing.choice.group!=p->view.group||p->playing.choice.bank_index!=p->view.bank_index)return BB_NAV_NONE_IDX;
    return p->playing.choice.part_index<255u?p->playing.choice.part_index:BB_NAV_NONE_IDX;
}
static int bb_nav_part_page_to(bb_player *p,unsigned page) {
    int delta=(int)page-(int)p->view.part_page;
    if(delta)(void)bb_browser_move_part_page(&p->view,delta);
    return p->view.part_page==page;
}
/* Launch section `index` (0-based) of the focused instrument's pattern at
 * the next boundary, through the existing part routes: PATTERN = preview +
 * confirm (bb_library_input), elsewhere = bb_player_part_key (hm_variation). */
static void bb_nav_section_launch(unsigned index) {
    static char text[24];
    bb_player *p=bb_nav_player();
    if(!p->ready){bb_say("LIBRARY NOT READY");return;}
    if(bb_nav.page!=BB_NAV_PATTERN && p->playing.ticket &&
       (p->view.group!=p->playing.choice.group||p->view.bank_index!=p->playing.choice.bank_index)) {
        /* Sections belong to what is playing, not to a browsed card. */
        if(p->view.group!=p->playing.choice.group)(void)bb_player_group(p,p->playing.choice.group);
        int delta=(int)p->playing.choice.bank_index-(int)p->view.bank_index;
        if(delta)(void)bb_browser_move_bank(&p->view,delta);
    }
    unsigned count=bb_nav_section_count(p);
    if(index>=count){bb_say(BB_TX(TX_NO_SUCH_SECTION));return;}
    if(!bb_nav_part_page_to(p,index/BB_BROWSER_PART_KEYS)){bb_library_result(BB_FACTORY_PATTERN_INVALID);return;}
    unsigned key=index%BB_BROWSER_PART_KEYS;int result;
    if(bb_nav.page==BB_NAV_PATTERN)
        result=bb_library_preview_part_key(p,key)?bb_nav_confirm_pattern(p):BB_FACTORY_PATTERN_INVALID;
    else {
        unsigned prior=p->launch_enable;
        p->launch_enable=(uint8_t)(p->is_drum&&p->target<BB_MACHINES&&!bb_face.requested.drums[p->target].enabled);
        result=bb_player_part_key(p,&bb_sound,key);p->launch_enable=(uint8_t)prior;
        if(result==BB_FACTORY_PATTERN_OK)bb_nav_arm_pattern(p);
    }
    if(result!=BB_FACTORY_PATTERN_OK){bb_library_result(result);return;}
    /* "SECTION 12 QUEUED" / "SECTION 12 REQUESTED" */
    unsigned n=0,v=index+1u;const char *head="SECTION ";
    while(*head)text[n++]=*head++;
    if(v>=10u)text[n++]=(char)('0'+v/10u);
    text[n++]=(char)('0'+v%10u);
    head=bb_face.requested.running?" QUEUED":" REQUESTED";
    while(*head)text[n++]=*head++;
    text[n]=0;bb_say(text);
}
static void bb_nav_section_step(int delta) {
    bb_player *p=bb_nav_player();
    unsigned count=bb_nav_section_count(p),now=bb_nav_section_playing(p);
    if(!count){bb_say("LIBRARY NOT READY");return;}
    if(now==BB_NAV_NONE_IDX)now=p->view.part_index<count?p->view.part_index:0u;
    int next=(int)now+bb_limit(delta,-32,32);
    if(next<0)next=0;
    if(next>=(int)count)next=(int)count-1;
    if((unsigned)next==now&&bb_nav_section_playing(p)==now){bb_say(delta<0?BB_TX(TX_FIRST_SECTION):BB_TX(TX_LAST_SECTION));return;}
    bb_nav_section_launch((unsigned)next);
}

/* ALGORITHM browses one list: the ERAS, then the SONGS, then (Dillo only, when the catalogue has them) the ACID
 * phrases. Moving past either end continues in the next family that accepts the cursor, with the existing kit-aware
 * preview helpers. Cursor only. */
static int bb_nav_group_step(bb_player *p,unsigned g,int dir) {
    for(unsigned k=1;k<BB_BROWSER_GROUPS;k++) {
        unsigned next=(unsigned)((int)g+dir*(int)k+(int)BB_BROWSER_GROUPS*2)%BB_BROWSER_GROUPS;
        if(bb_library_preview_group(p,next))return 1;
    }
    return 0;
}
static int bb_nav_pattern_move(bb_player *p,int delta) {
    int moved=0,dir=delta<0?-1:1;
    unsigned steps=(unsigned)(delta<0?-delta:delta);
    if(steps>32u)steps=32u;
    while(steps--) {
        unsigned count=(unsigned)bb_browser_bank_count(&p->view),g=p->view.group;
        if(count&&dir>0&&p->view.bank_index+1u>=count) {
            if(!bb_nav_group_step(p,g,1))break;
        } else if(count&&dir<0&&p->view.bank_index==0u) {
            if(!bb_nav_group_step(p,g,-1))break;
            (void)bb_library_preview_move(p,-1);
        } else if(!bb_library_preview_move(p,dir))break;
        moved=1;
    }
    return moved;
}

/* ------------------------------------------------------------ facts */
static uint16_t bb_nav_step_mask(void) {
    uint16_t mask=0;
    if(bb_nav_is_drum()) {
        const bb_machine *m=&bb_face.requested.drums[bb_face.machine];
        for(unsigned k=0;k<16;k++) {
            unsigned step=bb_face.bank*16u+k;
#if BB_WITH_RICH_DRUM_BROWSER
            if(bb_rich_active()) {
                bb_phrase_cell cell={0};
                if(bb_rich_cell(step,&cell)&&cell.hits)mask|=(uint16_t)(1u<<k);
                continue;
            }
#endif
            if(step<m->length&&(m->steps[step].hits>>bb_face.voice)&1u)mask|=(uint16_t)(1u<<k);
        }
    } else {
        const bb_sequence *seq=&bb_face.requested.synths[bb_nav_synth()];
        for(unsigned k=0;k<16;k++) {
            unsigned step=bb_face.bank*16u+k;
            if(step>=seq->length)continue;
            const bb_note *note=&seq->notes[step];
            int on=bb_face.requested.edit==BB_ACCENT?note->accent:bb_face.requested.edit==BB_SLIDE?note->slide:note->gate;
            if(on)mask|=(uint16_t)(1u<<k);
        }
    }
    return mask;
}
static unsigned bb_nav_length(void) {
    return bb_nav_is_drum()?bb_drum_visible_length(&bb_face.requested.drums[bb_face.machine]):
        bb_face.requested.synths[bb_nav_synth()].length;
}
static int bb_nav_step_pitch_ready(unsigned sy) {
    const bb_sequence *seq=&bb_face.requested.synths[sy];
    unsigned step=bb_selected_note[sy];
    /* Pitch controls may only edit a note in the visible bank. */
    return step/16u==bb_face.bank&&step<seq->length&&seq->notes[step].gate;
}
static unsigned bb_nav_instr_muted(void) {
    return (!!bb_face.requested.drums[0].muted||!bb_face.requested.drums[0].enabled) |
           ((!!bb_face.requested.drums[1].muted||!bb_face.requested.drums[1].enabled)<<1) |
           ((!!bb_face.requested.synths[0].muted)<<2);
}
static void bb_cd_facts(bb_nav_facts *f);   /* 2.1 P3b: bb_conductor_firmware.inc */
static void bb_nav_fill_facts(bb_nav_facts *f) {
    memset(f,0,sizeof *f);
    f->kit_slot=f->kit_slot_queued=f->section_queued=BB_NAV_NONE_IDX;
    f->list_cursor=f->list_playing=f->list_queued=BB_NAV_NONE_IDX;
    f->section=BB_NAV_NONE_IDX;
    f->running=bb_face.requested.running;
#if BB_WITH_SESSION
    f->saving=(uint8_t)!!bb_session_busy();
    f->slot=bb_scene_slot;
#endif
    bb_player *p=bb_nav_player();
    unsigned pending=p->ready?bb_player_pending(p):0u;
    unsigned count=bb_nav_section_count(p);
    f->section_count=(uint8_t)(count>255u?255u:count);
    f->section=(uint8_t)bb_nav_section_playing(p);
    if(pending) {
        const bb_factory_choice *rq=&p->request.choice;
        if(p->playing.ticket&&rq->group==p->playing.choice.group&&rq->bank_index==p->playing.choice.bank_index&&
           rq->part_index!=p->playing.choice.part_index) {
            f->queued|=BB_NAV_Q_SECTION;f->section_queued=(uint8_t)(rq->part_index<255u?rq->part_index:255u);
        } else f->queued|=BB_NAV_Q_PATTERN;
    }
    bb_cd_facts(f);   /* 2.1 P3b: HOME/SONGS and HOME/CONDUCT */
    if(bb_sound_pick.pending&&bb_sound_pick.page==bb_nav_face_page()&&
       (!bb_nav_is_drum()||bb_sound_pick.machine==bb_face.machine))f->queued|=BB_NAV_Q_KIT;
    if(bb_nav.page==BB_NAV_KIT && bb_sound_pick_visible()) {
        unsigned items=bb_sound_picker_items(&bb_sound_pick);
        bb_sound_picker_view view;
        f->list_count=(uint8_t)(items>16u?16u:items);
        f->list_cursor=bb_sound_pick.cursor<16u?bb_sound_pick.cursor:BB_NAV_NONE_IDX;
        if(!bb_sound_pick_audio_failed()&&bb_sound_picker_observe(&bb_sound_pick,&bb_sound,&view)&&
           view.active_index>=0&&view.active_index<16)f->list_playing=(uint8_t)view.active_index;
        if(bb_sound_pick.pending&&bb_sound_pick.requested<16u)f->list_queued=bb_sound_pick.requested;
#if BB_WITH_USER_KITS
        bb_uk_facts(f);
#endif
    } else if(bb_nav.page==BB_NAV_PATTERN && p->ready) {
        unsigned first=p->view.bank_page*BB_BROWSER_BANK_KEYS,n=0;
        for(unsigned k=0;k<BB_BROWSER_BANK_KEYS;k++)if(bb_browser_bank_cell(&p->view,k)!=BB_CATALOGUE_NONE)n=k+1u;
        f->list_count=(uint8_t)n;
        if(p->view.bank_index>=first&&p->view.bank_index<first+16u)f->list_cursor=(uint8_t)(p->view.bank_index-first);
        if(p->playing.ticket&&p->playing.choice.group==p->view.group&&
           p->playing.choice.bank_index>=first&&p->playing.choice.bank_index<first+16u)
            f->list_playing=(uint8_t)(p->playing.choice.bank_index-first);
        if(pending&&p->request.choice.group==p->view.group&&
           p->request.choice.bank_index>=first&&p->request.choice.bank_index<first+16u)
            f->list_queued=(uint8_t)(p->request.choice.bank_index-first);
    }
    f->instr_muted=(uint8_t)bb_nav_instr_muted();
    f->instr_solo=bb_nav_isolo;
    if(bb_nav_is_drum()) {
        bb_group_view view;
        if(bb_group_input(&bb_sound.commands,bb_sound.groups,bb_face.machine,BB_GROUP_READ,0,0,&view)!=BB_GROUP_REFUSED)
            f->group_muted=view.muted;
        f->group_solo=bb_nav_gsolo[bb_face.machine];
#if BB_WITH_STEP_CONDITIONS
        unsigned fill=0;if(bb_audio_phrase_fill_read(&bb_sound,bb_face.machine,&fill))f->fill_on=(uint8_t)fill;
#endif
    }
    f->swing_on=bb_swing_x2(bb_face.requested.swing)>100u;
#if BB_WITH_EVOLVE
    f->evolve_on=bb_evo_view.enabled&&!bb_evo_view.frozen;
#endif
    unsigned length=bb_nav_length();
    f->step_bank=bb_face.bank;
    f->step_length=(uint8_t)length;
    if(!bb_nav_is_drum()&&bb_nav.page==BB_NAV_PLAY&&bb_nav.play_keys==BB_NAV_PLAY_STEPS)
        f->step_pitch_unavailable=(uint8_t)!bb_nav_step_pitch_ready(bb_nav_synth());
    f->step_banks=(uint8_t)(length?(length+15u)/16u:1u);
    f->steps=bb_nav_step_mask();
    f->display=(uint8_t)((bb_face.animate?BB_NAV_DISP_ANIMATION:0)|(bb_scope_enabled?BB_NAV_DISP_SCOPE:0)|
                         (bb_nav_meters?BB_NAV_DISP_METERS:0));
    /* 2.1 P1: EVOLVE's keys show what is selected (parts, attributes, EUCLID's lane, locked steps); SONG's lights */
#if BB_WITH_EVOLVE && BB_WITH_RICH_DRUM_RENDER
    f->gen_mode=bb_gen_state.mode<BB_NAV_MODES?bb_gen_state.mode:0u;
    f->gen_voice=bb_gen_state.voice;
#endif
#if BB_WITH_EVOLVE
    f->evo_parts=bb_evo_view.settings.parts;f->evo_moves=bb_evo_view.settings.attributes;
    if(bb_nav.page==BB_NAV_EVOLVE) {   /* steps: the focused part's locked steps on this bank (REC map) */
        unsigned part=bb_nav_is_drum()?bb_face.machine:BB_MACHINES;
        f->steps=(uint16_t)(bb_evo_view.settings.locked[part]>>(16u*(bb_face.bank&3u)));
    }
#endif
#if BB_WITH_FX_ANCHOR
    f->fx_anchor = bb_nav_fx_marked;
#endif
    f->song=(uint8_t)bb_nav_p1(BB_P1_FACTS,0,0);
}

/* ------------------------------------------------------------ projection */
/* The legacy face flags, derived from bb_nav. The renderer, LED and helper
 * predicates read these; nothing else writes them after a scan. */
static void bb_nav_project(void) {
    uint8_t page=bb_nav.page,bank=bb_nav.bank;
    int live=bb_nav.play_keys==BB_NAV_PLAY_LIVE;
    bb_nav_focus_apply();
    bb_mix_page=0;bb_diag_page=0;bb_tone_page=0;bb_drum_sound_page=0;bb_drum_color_page=0;bb_kit_page=0;
    bb_pad_page=1;bb_keys_page[0]=bb_keys_page[1]=1;
#if BB_WITH_BROWSER
    bb_library_page=0;
#endif
#if BB_WITH_SESSION
    bb_scene_page=0;
#endif
#if BB_WITH_EVOLVE
    bb_evo_page=0;
#endif
#if BB_WITH_EFFECTS
    bb_send_page=bb_effect_page=0;
#endif
    bb_sound_pick_return=0;
    int pick=0;
    switch(page) {
    case BB_NAV_STUDIO: bb_mix_page=BB_MIX_DIRECT_PAGE;break;
    case BB_NAV_PLAY:
        if(bb_nav_is_drum())bb_pad_page=(uint8_t)live;else bb_keys_page[0]=(uint8_t)live;
        break;
    case BB_NAV_KIT: pick=1;break;
    case BB_NAV_PATTERN:
#if BB_WITH_BROWSER
        bb_library_page=1;
#endif
        break;
    case BB_NAV_SOUND:
        if(bb_nav_is_drum()){bb_drum_sound_page=1;bb_drum_color_page=(uint8_t)(bank&1u);bb_ui_909_page=bank;}
        else bb_tone_page=1;
        break;
    case BB_NAV_FX:
#if BB_WITH_EFFECTS
        if(bank<4u){bb_effect_page=1;bb_effect_bank=bank;}else bb_send_page=1;
#endif
        break;
    case BB_NAV_SAVE:
#if BB_WITH_SESSION
        bb_scene_page=1;
#endif
        break;
    case BB_NAV_EVOLVE:
#if BB_WITH_EVOLVE
        bb_evo_page=1;
#endif
        break;
    default: break;  /* GLOBAL (and its MIDI banks): own face; SONG: bb_arr_draw */
    }
    (void)bb_nav_p1(BB_P1_SYNC,(unsigned)page|(unsigned)bank<<8|(unsigned)bb_nav_shown_page<<16,0);   /* mirrors; leaving SONG */
    if(pick) {
        /* (Re)open the chooser on entry or a focus change, as the old
         * PRESETS entrance did; never while a request is still owed. */
        if(bb_nav_shown_page!=BB_NAV_KIT||bb_nav_shown_row!=bb_nav_row||!bb_sound_pick.ready||
           bb_sound_pick.page!=bb_face.requested.page||(bb_nav_is_drum()&&bb_sound_pick.machine!=bb_face.machine)) {
            if(!bb_sound_pick.pending&&!bb_sound_pick_audio_failed()&&
               !bb_sound_pick_open(bb_face.requested.page,bb_face.machine))bb_say(BB_TX(TX_SOUND_LIST_NOT_READY));
        }
        bb_sound_pick_page=1;
    } else bb_sound_pick_page=0;
    /* Keyboard picture for the existing Dillo face: bottom key and the
     * GLOBAL transpose (bb_pattern_shift) are separate (OCT = keys only). */
    bb_keys_base[bb_nav_synth()]=(uint8_t)(41+12*bb_nav.key_octave);
    if(page!=bb_nav_shown_page||bb_nav_row!=bb_nav_shown_row)bb_dirty=1;
    bb_nav_shown_page=page;bb_nav_shown_row=bb_nav_row;
    bb_help_visible=bb_nav.help||bb_nav.rec_help;   /* 2.0 N5: REC held alone shows the page's chords */
}
/* Firmware-forced page change; owed releases are performed at once. */
static void bb_nav_do_keys(const bb_nav_out *o);
static void bb_nav_force_ex(uint8_t page,int quiet) {
    bb_nav_goto(&bb_nav,page,&bb_nav_aux_o);
    bb_nav_do_keys(&bb_nav_aux_o);   /* releases only: never re-enters here */
    if(bb_nav_aux_o.message&&!quiet)bb_say(bb_nav_message_text(bb_nav_aux_o.message));
    bb_nav_project();
}
static void bb_nav_force(uint8_t page) { bb_nav_force_ex(page,0); }

/* HOME exposes one of three peer instruments.  SELECT changes destination
 * only on that landing screen; once a player/editor is open it keeps the
 * established local A/B/Dillo focus job. */
static void bb_cd_restore_empty_landing(int running);
static void bb_nav_mode_move(int delta) {
    unsigned next=bb_top_mode_step(bb_nav_top_mode,delta);
    if(next==bb_nav_top_mode)return;
    if(bb_nav_top_mode==BB_TOP_CONDUCTOR&&bb_nav_row<3u)bb_nav_conductor_row=bb_nav_row;
    if(bb_nav_top_mode==BB_TOP_BIG_BEAT&&bb_nav_row<2u)bb_nav_big_beat_row=bb_nav_row;
    bb_nav_top_mode=(uint8_t)next;
    if(next==BB_TOP_CONDUCTOR)bb_nav_set_conduct_scope(&bb_nav,BB_NAV_CONDUCT_ALL);
    bb_nav_row=(uint8_t)bb_top_mode_row(next,bb_nav_conductor_row,bb_nav_big_beat_row,2u);
    bb_nav.home_page=(uint8_t)bb_top_mode_home(next,BB_NAV_STUDIO,BB_NAV_PLAY);
    bb_face.bank=0;bb_nav_focus_apply();
    bb_nav.play_keys=bb_nav_is_drum()?BB_NAV_PLAY_STEPS:BB_NAV_PLAY_LIVE;
    /* SELECT is changing instruments, not opening a submenu.  Let the new
     * landing identify itself immediately instead of covering BIG BEAT or
     * DILLO with the generic "PADS / KEYS / SEQ" entry hint.  The same hints
     * still appear when ARP or SEQ is opened inside an instrument. */
    bb_nav_force_ex(bb_nav.home_page,1);bb_nav.landing=1;bb_dirty=1;
    if(next==BB_TOP_CONDUCTOR)bb_cd_restore_empty_landing(bb_face.requested.running);
}

/* ------------------------------------------------------------ knobs */
static int bb_nav_drum_param(unsigned role) {
    switch(role) {
    case BB_NAV_R_VOICE_LEVEL: return BB_DRUM_LEVEL;
    case BB_NAV_R_TUNE: return BB_DRUM_TUNE;
    case BB_NAV_R_DECAY: return BB_DRUM_DECAY;
    case BB_NAV_R_TONE: return BB_DRUM_TONE;
    case BB_NAV_R_DRIVE: return BB_DRUM_DRIVE;
    case BB_NAV_R_ATTACK: return BB_DRUM_ATTACK;
    case BB_NAV_R_DIST: return BB_DRUM_DIST;
    case BB_NAV_R_SNAPPY: return BB_DRUM_SNAPPY;
    case BB_NAV_R_MODE: return BB_DRUM_MODE;
    case BB_NAV_R_SEND_ECHO: return BB_DRUM_ECHO;
    case BB_NAV_R_SEND_SPRING: return BB_DRUM_SPRING;
    default: return -1;
    }
}
static int bb_nav_synth_param(unsigned role) {
    switch(role) {
    case BB_NAV_R_SYNTH_LEVEL: return BB_UI_LEVEL;
    case BB_NAV_R_CUTOFF: return BB_PARAM_CUTOFF;
    case BB_NAV_R_RESO: return BB_PARAM_RESONANCE;
    case BB_NAV_R_ENV: return BB_PARAM_ENVELOPE;
    case BB_NAV_R_SYNTH_DECAY: return BB_PARAM_DECAY;
    case BB_NAV_R_ACCENT: return BB_PARAM_ACCENT;
    case BB_NAV_R_SYNTH_DRIVE: return BB_PARAM_DRIVE;
    case BB_NAV_R_SLIDE: return BB_PARAM_SLIDE_MS;
    case BB_NAV_R_WAVE: return BB_PARAM_WAVE;
    case BB_NAV_R_SQUARE: return BB_PARAM_SQUARE;
    case BB_NAV_R_SAW: return BB_PARAM_SAW;
    case BB_NAV_R_SUB: return BB_PARAM_SUB;
    case BB_NAV_R_MOD: return BB_PARAM_MODULATION;
    case BB_NAV_R_LFO: return BB_PARAM_LFO_RATE;
    case BB_NAV_R_GLIDE: return BB_PARAM_GLIDE;
    default: return -1;
    }
}
#if BB_WITH_EFFECTS
static int bb_nav_fx_param(unsigned role) {
    switch(role) {
    case BB_NAV_R_ECHO_TIME: return BB_FX_ECHO_MS;
    case BB_NAV_R_ECHO_FDBK: return BB_FX_ECHO_FEEDBACK;
    case BB_NAV_R_ECHO_HEADS: return BB_FX_ECHO_HEADS;
    case BB_NAV_R_ECHO_WET: return BB_FX_ECHO_WET;
    case BB_NAV_R_ECHO_TONE: return BB_FX_ECHO_TONE;
    case BB_NAV_R_ECHO_DRIVE: return BB_FX_ECHO_DRIVE;
    case BB_NAV_R_ECHO_WEAR: return BB_FX_ECHO_WEAR;
    case BB_NAV_R_SPRING_SIZE: return BB_FX_SPRING_SIZE;
    case BB_NAV_R_SPRING_DAMP: return BB_FX_SPRING_DAMP;
    case BB_NAV_R_SPRING_WET: return BB_FX_SPRING_WET;
    case BB_NAV_R_ECHO_MOTION: return BB_FX_ECHO_MOTION;
    default: return -1;
    }
}
static void bb_nav_fx_step(unsigned p,int delta) {
    unsigned lo,hi;
    bb_fx_parameter_limits(p,&lo,&hi);
    int scale=p==BB_FX_ECHO_MS?5:1;   /* as bb_effect_input */
    bb_send_effect_parameter(p,(unsigned)bb_limit((int)bb_fx_parameter_get(&bb_face.requested,p)+
        bb_limit(delta,-1000,1000)*scale,(int)lo,(int)hi));
}
/* SENDS bank of a sample layer: the bb_sample_sends_input body, with the
 * detents bb_nav routed (it no longer reads encoders itself). */
#if BB_SAMPLE_HOST_INTEGRATION
static int bb_nav_sample_send(unsigned k,int delta) {
    bb_sample_status view;int route=bb_sample_sends_view(&view);
    if(!route)return 0;
    bb_dirty=1;
    if(route<0){bb_say(BB_TX(TX_SAMPLE_STATE_WAIT));return 1;}
    if(!view.queue_idle||view.stop_pending){bb_say(BB_TX(TX_MIX_BUSY_RETRY));return 1;}
    unsigned value=(unsigned)bb_limit((int)bb_sample_sends_value(&view,k)+bb_limit(delta,-127,127),k==3?1:0,k==3?100:127);
    if(k==2){bb_send_machine(view.machine,BB_CMD_DRUM_LEVEL,value);return 1;}
    bb_command command;
    unsigned parameter=k==3?BB_SAMPLE_MIX_GAIN:k;
    if(!bb_audio_sample_mix_command(&view,parameter,value,&command)||
       !bb_command_push(&bb_sound.commands,&command)){bb_say(BB_TX(TX_MIX_BUSY_RETRY));return 1;}
    bb_say(BB_TX(TX_SAMPLE_MIX_REQUESTED));return 1;
}
#endif
#endif
static void bb_nav_level(unsigned type,unsigned target,unsigned current,int delta) {
    bb_send_machine(target,type,(unsigned)bb_limit((int)current+bb_limit(delta,-127,127),0,127));
}
static void bb_nav_knob(unsigned role,unsigned index,int delta) {
    bb_machine *m=&bb_face.requested.drums[bb_face.machine];
    int p;
#if BB_WITH_USER_KITS
    if(role>=BB_NAV_R_UK_LEVEL&&role<=BB_NAV_R_UK_VOICE){bb_uk_knob(role,delta);return;}
#endif
    if(role>=BB_NAV_R_SONG_ROW&&role<=BB_NAV_R_SONG_LENGTH){(void)bb_nav_p1(BB_P1_ARR_KNOB,role,delta);return;}   /* 2.1 P1 */
    if(role>=BB_NAV_R_MIDI_CH_A&&role<=BB_NAV_R_CLOCK_OUT){(void)bb_nav_p1(BB_P1_MIDI_KNOB,(role-BB_NAV_R_MIDI_CH_A)%4u,delta);return;}
    switch(role) {
    case BB_NAV_R_CONDUCT_SCOPE: bb_nav_conductor_scope_move(delta);return;
    case BB_NAV_R_GROUP_KICK: case BB_NAV_R_GROUP_SNCL: case BB_NAV_R_GROUP_HATS: case BB_NAV_R_GROUP_PERC: {
        bb_group_view view;   /* bb_group_knobs_input body */
        int result=bb_group_input(&bb_sound.commands,bb_sound.groups,bb_face.machine,BB_GROUP_TURN,
                                  role-BB_NAV_R_GROUP_KICK,delta,&view);
        bb_dirty=1;
        if(result==BB_GROUP_REFUSED){bb_face.rejected++;bb_say(BB_TX(TX_GROUP_BUSY_RETRY));}
        else bb_face.rejected=0;
        return;
    }
    case BB_NAV_R_LAYER_LEVEL: bb_nav_level(BB_CMD_DRUM_LEVEL,bb_face.machine,m->level,delta);return;
    case BB_NAV_R_MIX_DRUM_A: bb_nav_level(BB_CMD_DRUM_LEVEL,0,bb_face.requested.drums[0].level,delta);return;
    case BB_NAV_R_MIX_DRUM_B: bb_nav_level(BB_CMD_DRUM_LEVEL,1,bb_face.requested.drums[1].level,delta);return;
    case BB_NAV_R_MIX_DILLO: bb_nav_level(BB_CMD_BAND_LEVEL,BB_MIX_DILLO,bb_face.requested.band_level[BB_MIX_DILLO],delta);return;
    case BB_NAV_R_SWING:
        bb_send(BB_CMD_SWING_X2,(unsigned)bb_limit((int)bb_swing_x2(bb_face.requested.swing)+bb_limit(delta,-50,50),100,150));
        return;
    case BB_NAV_R_BPM:
        bb_send(BB_CMD_TEMPO,(unsigned)bb_limit((int)bb_face.requested.bpm+bb_limit(delta,-270,270),30,300));return;
    case BB_NAV_R_AB_BALANCE: {
        /* Opposite-direction level pair: right = more DRUM B. */
        int d=bb_limit(delta,-127,127);
        bb_nav_level(BB_CMD_DRUM_LEVEL,0,bb_face.requested.drums[0].level,-d);
        bb_nav_level(BB_CMD_DRUM_LEVEL,1,bb_face.requested.drums[1].level,d);
        return;
    }
    case BB_NAV_R_TRANSPOSE: {
        /* Dillo pattern transpose, the command OCT used to send. */
        const unsigned sy=bb_nav_synth();
        int wanted=bb_limit((int)bb_pattern_shift[sy]+bb_limit(delta,-24,24),-BB_TRANSPOSE_LIMIT,BB_TRANSPOSE_LIMIT);
        if(wanted==bb_pattern_shift[sy]){bb_say(BB_TX(TX_TRANSPOSE_LIMIT));return;}
        bb_command c={0};c.type=BB_CMD_SYNTH_TRANSPOSE;c.target=(uint8_t)sy;c.value=(uint16_t)(wanted+BB_TRANSPOSE_LIMIT);
        if(bb_command_push(&bb_sound.commands,&c)){bb_pattern_shift[sy]=(int8_t)wanted;bb_dirty=1;}
        else bb_say(BB_TX(TX_BUSY_RETRY));
        return;
    }
#if BB_WITH_EFFECTS
    case BB_NAV_R_FX_RETURN: {
        /* Master return: echo and spring wet move together. */
        bb_nav_fx_step(BB_FX_ECHO_WET,delta);bb_nav_fx_step(BB_FX_SPRING_WET,delta);return;
    }
#endif
    case BB_NAV_R_909_CONTROL: (void)bb_ui_909_knob(index%4u,delta);return;
    case BB_NAV_R_SLOT:
#if BB_WITH_SESSION
        bb_scene_slot=(uint8_t)bb_limit((int)bb_scene_slot+bb_limit(delta,-3,3),0,3);bb_dirty=1;
#endif
        return;
#if BB_WITH_EVOLVE
    case BB_NAV_R_EVO_AMOUNT: if(bb_gen_state.mode){bb_gen_knob(0,delta);return;} bb_evo_send(BB_EV_AMOUNT,(unsigned)bb_limit((int)bb_evo_view.settings.amount+bb_limit(delta,-100,100),0,100),0,0);return;
    case BB_NAV_R_EVO_EVERY: if(bb_gen_state.mode){bb_gen_knob(1,delta);return;} bb_evo_send(BB_EV_INTERVAL,(unsigned)bb_limit((int)bb_evo_view.settings.every_phrases+bb_limit(delta,-64,64),1,64),0,0);return;
    case BB_NAV_R_EVO_ROOT: if(bb_gen_state.mode){bb_gen_knob(2,delta);return;} bb_evo_send(BB_EV_ROOT,(unsigned)bb_limit((int)bb_evo_view.settings.root+bb_limit(delta,-12,12),0,11),0,0);return;
    case BB_NAV_R_EVO_SCALE: if(bb_gen_state.mode){bb_gen_knob(3,delta);return;} bb_evo_send(BB_EV_SCALE,delta>0?0x5ad:0xab5,0,0);return;
#endif
    default: break;
    }
#if BB_WITH_EFFECTS
    if((p=bb_nav_fx_param(role))>=0){bb_nav_fx_step((unsigned)p,delta);return;}
    if(bb_nav.page==BB_NAV_FX && (role==BB_NAV_R_SEND_ECHO||role==BB_NAV_R_SEND_SPRING||
       role==BB_NAV_R_VOICE_LEVEL||role==BB_NAV_R_DRIVE)) {
        /* SENDS bank: bb_effect_input's send branch. */
        if(bb_nav_is_drum()) {
#if BB_SAMPLE_HOST_INTEGRATION
            static const uint8_t slot[]={0,1,2,3};
            unsigned k=role==BB_NAV_R_SEND_ECHO?slot[0]:role==BB_NAV_R_SEND_SPRING?slot[1]:role==BB_NAV_R_VOICE_LEVEL?slot[2]:slot[3];
            if(bb_nav_sample_send(k,delta))return;
#endif
            p=bb_nav_drum_param(role);
            bb_send_drum_parameter((unsigned)p,(unsigned)bb_limit((int)bb_visible_drum_value(&m->sound,(unsigned)p)+bb_limit(delta,-127,127),0,127));
        } else if(role==BB_NAV_R_SEND_ECHO||role==BB_NAV_R_SEND_SPRING) {
            unsigned q=BB_FX_DILLO_ECHO+(role==BB_NAV_R_SEND_SPRING);
            bb_send_effect_parameter(q,(unsigned)bb_limit((int)bb_fx_parameter_get(&bb_face.requested,q)+bb_limit(delta,-127,127),0,127));
        }
        return;
    }
#endif
    if((p=bb_nav_drum_param(role))>=0 && bb_nav_is_drum()) {
        if(bb_nav.page==BB_NAV_SOUND) {
            /* Voice editor: the existing clamp to the voice's own range. */
            int max=bb_drum_parameter_max(&m->sound,bb_face.voice,(unsigned)p);
            if(max<0){bb_say(BB_TX(TX_NO_CONTROL_ON_THIS_VOICE));return;}
            bb_send_drum_parameter((unsigned)p,(unsigned)bb_limit((int)bb_drum_parameter_get(&m->sound,bb_face.voice,(unsigned)p)+bb_limit(delta,-127,127),0,max));
        } else bb_send_drum_parameter((unsigned)p,(unsigned)bb_limit((int)bb_visible_drum_value(&m->sound,(unsigned)p)+bb_limit(delta,-127,127),0,127));
        return;
    }
    if((p=bb_nav_synth_param(role))>=0 && !bb_nav_is_drum()) {
        const unsigned sy=bb_nav_synth(),band=sy?BB_MIX_TELEGRAM:BB_MIX_DILLO;
        if(p==BB_UI_LEVEL){bb_nav_level(BB_CMD_BAND_LEVEL,band,bb_face.requested.band_level[band],delta);return;}
        if(p==BB_PARAM_WAVE && !sy) {
            unsigned wave=delta>0;   /* right = SAW, left = SQUARE (was SCL) */
            if(wave==bb_face.requested.dillo.wave)return;
            if(bb_send_synth(0,BB_CMD_SYNTH_PARAMETER,wave,BB_PARAM_WAVE)){bb_patch_edited[0]=1;bb_say(wave?"DILLO: SAW":BB_TX(TX_DILLO_SQUARE));}
            return;
        }
        unsigned lo,hi;   /* bb_synth_knobs_input body */
        int scale=p==BB_PARAM_CUTOFF?50:p==BB_PARAM_RESONANCE?25:p==BB_PARAM_LFO_RATE?10:1;
        bb_synth_parameter_limits(sy,(unsigned)p,&lo,&hi);
        unsigned value=(unsigned)bb_limit((int)bb_synth_parameter_get(&bb_face.requested,sy,(unsigned)p)+bb_limit(delta,-20000,20000)*scale,(int)lo,(int)hi);
        if(bb_send_synth(sy,BB_CMD_SYNTH_PARAMETER,value,(unsigned)p))bb_patch_edited[sy]=1;
        return;
    }
}

/* ------------------------------------------------------------ mutes/solos */
static void bb_nav_group_toggle(unsigned group) {
    bb_group_view view;   /* bb_group_mutes_input body */
    int result=bb_group_input(&bb_sound.commands,bb_sound.groups,bb_face.machine,BB_GROUP_TOGGLE,group,0,&view);
    bb_dirty=1;
    if(result==BB_GROUP_REFUSED){bb_face.rejected++;bb_say(BB_TX(TX_GROUP_BUSY_RETRY));}
    else bb_face.rejected=0;
}
static unsigned bb_nav_group_muted(void) {
    bb_group_view view;
    return bb_group_input(&bb_sound.commands,bb_sound.groups,bb_face.machine,BB_GROUP_READ,0,0,&view)!=BB_GROUP_REFUSED?view.muted:0u;
}
/* Solo = mute every other group; un-solo unmutes exactly the groups the
 * solo muted. Plain mute while soloed ends the solo bookkeeping. */
static void bb_nav_group_solo(unsigned group) {
    unsigned machine=bb_face.machine,muted=bb_nav_group_muted(),bit=1u<<group;
    if(bb_nav_gsolo[machine]==bit) {
        for(unsigned g=0;g<GG_COUNT;g++)if((bb_nav_gsolo_muted[machine]>>g)&1u&&(muted>>g)&1u)bb_nav_group_toggle(g);
        bb_nav_gsolo[machine]=0;bb_nav_gsolo_muted[machine]=0;bb_say("SOLO OFF");return;
    }
    if(bb_nav_gsolo[machine]) {   /* move the solo: restore first */
        for(unsigned g=0;g<GG_COUNT;g++)if((bb_nav_gsolo_muted[machine]>>g)&1u&&(muted>>g)&1u)bb_nav_group_toggle(g);
        muted&=~bb_nav_gsolo_muted[machine];
    }
    bb_nav_gsolo_muted[machine]=0;
    if(muted&bit){bb_nav_group_toggle(group);}
    for(unsigned g=0;g<GG_COUNT;g++)if(g!=group&&!((muted>>g)&1u)){bb_nav_group_toggle(g);bb_nav_gsolo_muted[machine]|=(uint8_t)(1u<<g);}
    bb_nav_gsolo[machine]=(uint8_t)bit;bb_say(BB_TX(TX_GROUP_SOLO_REC_KEY_OFF));
}
/* Instrument mute: hm_native_input's row loop (enable an off layer, else
 * toggle mute). Instrument 3 = both drums (KILL ALL DRUMS). */
static void bb_nav_instr_toggle(unsigned row) {
    if(row<2) {
        if(!bb_face.requested.drums[row].enabled)bb_send_machine(row,BB_CMD_DRUM_ENABLE,1);
        else bb_send_machine(row,BB_CMD_DRUM_MUTE,!bb_face.requested.drums[row].muted);
    } else bb_send_machine(0,BB_CMD_SYNTH_MUTE,!bb_face.requested.synths[0].muted);
}
/* The main loop is the only producer here. The audio consumer can only
 * free entries during the gesture. Refuse before changing any solo state. */
static int bb_nav_instr_queue_room(unsigned needed) {
    uintptr_t token=bb_target_enter(0);
    int space=bb_sound.commands.count+needed<=BB_COMMAND_CAPACITY;
    bb_target_leave(0,token);
    if(!space)bb_say(BB_TX(TX_BUSY_RETRY));
    return space;
}
static unsigned bb_nav_instr_solo_restore(unsigned muted, unsigned except) {
    unsigned restore=((bb_nav_isolo_muted&muted)|(bb_nav_isolo_unmuted&~muted))&~except;
    for(unsigned r=0;r<3;r++)if((restore>>r)&1u)bb_nav_instr_toggle(r);
    unsigned disable=bb_nav_isolo_enabled&~except;
    for(unsigned r=0;r<2;r++)if((disable>>r)&1u)bb_send_machine(r,BB_CMD_DRUM_ENABLE,0);
    bb_nav_isolo=bb_nav_isolo_muted=bb_nav_isolo_unmuted=bb_nav_isolo_enabled=0;
    return (muted^restore)|disable;
}
static void bb_nav_instr_mute(unsigned row) {
    if(row==3) {   /* ALL DRUMS: both follow A's audible state */
        if(!bb_nav_instr_queue_room(2))return;
        unsigned mute=!(bb_nav_instr_muted()&3u);
        for(unsigned r=0;r<2;r++)if(((bb_nav_instr_muted()>>r)&1u)!=mute)bb_send_machine(r,BB_CMD_DRUM_MUTE,mute);
        return;
    }
    if(row>2)return;
    if(bb_nav_isolo==(1u<<row)){
        if(!bb_nav_instr_queue_room(3))return;
        bb_nav_instr_solo_restore(bb_nav_instr_muted(),1u<<row);
    }
    bb_nav_instr_toggle(row);
}
static void bb_nav_instr_solo(unsigned row) {
    if(row>2)return;
    unsigned muted=bb_nav_instr_muted(),bit=1u<<row;
    unsigned previous=bb_nav_isolo;
    /* An off and muted drum may need both an enable and a mute command. */
    unsigned needed=3u;
    if(previous&&previous!=bit)needed+=3u;
    if(bb_nav_isolo_enabled&bb_nav_isolo_unmuted)needed++;
    if(previous!=bit&&row<2&&!bb_face.requested.drums[row].enabled&&
       bb_face.requested.drums[row].muted)needed++;
    if(!bb_nav_instr_queue_room(needed))return;
    if(previous) {
        muted=bb_nav_instr_solo_restore(muted,0);
        if(previous==bit){bb_say("SOLO OFF");return;}
    }
    if(muted&bit){
        if(row<2&&!bb_face.requested.drums[row].enabled){
            bb_send_machine(row,BB_CMD_DRUM_ENABLE,1);
            bb_nav_isolo_enabled=(uint8_t)bit;
        }
        if(row>=2||bb_face.requested.drums[row].muted){
            bb_nav_instr_toggle(row);
            bb_nav_isolo_unmuted=(uint8_t)bit;
        }
    }
    for(unsigned r=0;r<3;r++)if(r!=row&&!((muted>>r)&1u)){bb_nav_instr_toggle(r);bb_nav_isolo_muted|=(uint8_t)(1u<<r);}
    bb_nav_isolo=(uint8_t)bit;bb_say(BB_TX(TX_SOLO_REC_KEY_OFF));
}

/* ------------------------------------------------------------ kit / pattern */
/* Returns 1 when the choice was taken (requested, already loaded, or the
 * kit intent of a sample layer): bb_nav then continues to PATTERN. */
static int bb_nav_kit_commit(void) {
    if(!bb_sound_pick_visible()){bb_say(BB_TX(TX_SOUND_LIST_NOT_READY));return 0;}
    return bb_sound_pick_commit_result();
}
static void bb_nav_kit_chosen(void) {
    bb_nav_kit_confirmed(&bb_nav,&bb_nav_aux_o);
    bb_nav_do_keys(&bb_nav_aux_o);   /* releases only: never re-enters here */
    /* D4: a sound request in flight keeps its QUEUED notice (APPLIED follows from the picker poll) */
    if(bb_nav_aux_o.message&&!bb_sound_pick.pending)bb_say(bb_nav_message_text(bb_nav_aux_o.message));
    bb_nav_project();
}
/* ------------------------------------------------------------ 2.1 P2: live Dillo patch audition (SPEC 3) */
#include "bb_dillo_audition_firmware.inc"
static int bb_nav_pattern_is_playing(const bb_player *p) {
    return p->playing.ticket&&p->playing.choice.group==p->view.group&&
        p->playing.choice.bank_index==p->view.bank_index&&p->playing.choice.part_index==p->view.part_index;
}
/* PLAY. On PATTERN while stopped: the highlighted pattern is the one that
 * starts (confirm, then START), with the queue room check of the old first
 * PLAY. Elsewhere: start/stop exactly as before. */
static int bb_cd_play(void);
static void bb_nav_transport(int pattern_play) {
    if(bb_arr_transport())return;
    if(pattern_play==2&&bb_cd_play())return;   /* song list: load all three; start if stopped, keep running otherwise */
    pattern_play=pattern_play==1;             /* (REC's record start passes 0: never the list's CHOOSE) */
    int start=!bb_face.requested.running;
    bb_player *p=bb_nav_player();
    if(start&&pattern_play&&p->ready) {
        int intent=bb_nav_is_drum()&&bb_face.machine<BB_MACHINES&&bb_kit_intent[bb_face.machine].valid;
        if(intent||!bb_nav_pattern_is_playing(p)) {
            uintptr_t token=bb_target_enter(0);
            int space=bb_sound.commands.count+2u<=BB_COMMAND_CAPACITY &&
                      !bb_sound.commands.stop_pending && !bb_sound.commands.stop_inflight;
            bb_target_leave(0,token);
            if(!space){bb_say(BB_TX(TX_BUSY_SELECT_AGAIN));return;}
            int result=bb_nav_confirm_pattern(p);
            if(result!=BB_FACTORY_PATTERN_OK){bb_library_result(result);return;}
        }
    }
    if(!start)bb_nav_notes_all_off();
    bb_send(BB_CMD_TRANSPORT,(unsigned)start);
}

/* Drum layer switch-on, bound to the applied outcome (r9.8): decisions in bb_nav_arm.h (host-tested).
 * A sample-kit intent changes no audio, so it arms nothing: the pattern confirmed next does. */
#include "bb_nav_arm.h"
static bb_nav_arm_state bb_nav_arm[BB_MACHINES];
static unsigned bb_nav_arm_enables,bb_nav_arm_dropped;   /* diagnostics: switched on / disarmed */
static void bb_nav_arm_enable(unsigned m) {
    if(bb_face.requested.drums[m].enabled)return;
    if(!bb_send_machine(m,BB_CMD_DRUM_ENABLE,1)){bb_say(BB_TX(TX_LOADED_LAYER_STILL_OFF_REC_ARP));return;}
    bb_nav_arm_enables++;
    if(bb_face.requested.drums[m].muted)bb_say(BB_TX(TX_LAYER_ON_STILL_MUTED));
}
static void bb_nav_arm_pattern(const bb_player *p) {
    unsigned m=bb_face.machine;
    if(bb_nav_is_drum()&&m<BB_MACHINES&&p&&p->is_drum&&p->target==m){
        bb_nav_arm_on_pattern(&bb_nav_arm[m],bb_face.requested.drums[m].enabled,p->request.ticket);
        bb_library_panel_pending|=(uint8_t)(1u<<m);
    }
}
/* All physical UI confirmation routes share the same accepted-ticket policy.
 * Do not enable on a cursor move, a refused request or before owner APPLIED. */
static int bb_nav_confirm_pattern(bb_player *p) {
    int result=bb_library_confirm(p);
    if(result==BB_FACTORY_PATTERN_OK)bb_nav_arm_pattern(p);
    return result;
}
/* Drum first: a kit chosen by letting PRESETS rest keeps the rhythm that is playing. The list cursor
 * must still be on that rhythm; the library then launches it again with the new kit (KIT QUEUED,
 * on the bar while running). Returns 0 where that cannot be done (an 808 pattern under a sampled
 * kit, a moved cursor, nothing playing): the caller shows the kit's rhythms, as EDIT always has. */
static int bb_nav_kit_keep_rhythm(void) {
    bb_player *p=bb_nav_player();
    unsigned m=bb_face.machine;
    if(!bb_nav_is_drum()||m>=BB_MACHINES||!bb_kit_intent[m].valid||!p->ready)return 0;
#if BB_WITH_RICH_DRUM_BROWSER && BB_SAMPLE_HOST_INTEGRATION
    /* A beat is already in the machine and this kit has every drum it uses: change the kit under it.
     * The beat, and any edits made to it, stay exactly as they are. */
    {
        bb_sound_picker_view v;
        unsigned cursor=bb_kit_intent[m].cursor;
        if(bb_sound_picker_observe(&bb_sound_pick,&bb_sound,&v)&&v.queue_idle&&!v.stop_queued&&
           cursor<64u&&(v.sample_compatible&(UINT64_C(1)<<cursor))){
            bb_command c={0};c.type=BB_CMD_SAMPLE_KIT;c.target=(uint8_t)m;c.value=bb_kit_intent[m].id;
            if(bb_command_push(&bb_sound.commands,&c)){bb_kit_intent[m].valid=0;bb_library_page=0;bb_dirty=1;return 1;}
        }
    }
#endif
    /* This kit cannot play the beat as it stands. A beat the player made or changed is never replaced
     * unasked: the rhythm list opens and the choice is theirs. An untouched factory rhythm gives way to the
     * one the kit choice lined up (itself when the kit can play it, otherwise the nearest). */
    if(!bb_rich_active()||bb_pe_entries(&bb_pe.edit,m))return 0;
    return bb_nav_confirm_pattern(p)==BB_FACTORY_PATTERN_OK;
}
/* Called only after bb_nav_kit_commit() accepted the choice. */
static void bb_nav_arm_kit(void) {
    unsigned m=bb_face.machine;
    if(!bb_nav_is_drum()||m>=BB_MACHINES||bb_face.requested.drums[m].enabled)return;
#if BB_WITH_BROWSER && BB_SAMPLE_HOST_INTEGRATION && defined(BB_SAMPLE_HYBRID_TRIAL)
    if(bb_sound_pick.sample_count)return;     /* sample-kit intent: no audio change until the pattern */
#endif
    if(bb_sound_pick.pending)bb_nav_arm_on_sound(&bb_nav_arm[m],0);
    else bb_nav_arm_enable(m);                /* SOUND ALREADY LOADED: accepted, nothing pending */
}
static void bb_nav_arm_poll(void) {
    for(unsigned m=0;m<BB_MACHINES;m++) {
        if(bb_nav_arm[m].kind==BB_NAV_ARM_NONE)continue;
        const bb_player *p=&bb_drum_library[m];
        /* QUEUED is an acknowledgement, not a failed terminal result. Keep
         * the owed enable armed until APPLIED, rejection or cancellation. */
        unsigned terminal=p->status.result==BB_PATTERN_APPLIED||p->status.result==BB_PATTERN_REJECTED||
                          p->status.result==BB_PATTERN_CANCELLED;
        bb_nav_arm_view v={p->request.ticket,terminal?p->status.seen:0,(uint8_t)(p->status.result==BB_PATTERN_APPLIED),
            bb_sound_pick.pending,(uint8_t)(bb_sound_pick.machine==m),
            (uint8_t)(bb_sound_pick.status==BB_SP_APPLIED||bb_sound_pick.status==BB_SP_SAME)};
        int verdict=bb_nav_arm_step(&bb_nav_arm[m],&v);
        if(verdict==BB_NAV_ARM_ENABLE){
            if(p->request.enable_on_apply){
                /* Owner already committed it; never enqueue a late second enable. */
                if(bb_face.requested.drums[m].enabled)bb_nav_arm_enables++;
            }else bb_nav_arm_enable(m);
        }
        else if(verdict==BB_NAV_ARM_DROP)bb_nav_arm_dropped++;
    }
}
static void bb_record_pattern_begin(void);   /* bb_record_firmware.inc, after this file */
static void bb_record_retro_take_last(void); /* clean REC tap, same owner/Undo lane */
/* ------------------------------------------------------------ actions */
#include "bb_conductor_firmware.inc"   /* 2.1 P3b: the Rhythm Conductor */
static void bb_nav_do_actions(const bb_nav_out *o) {
    uint32_t a=o->actions;
#if BB_WITH_PHRASE_NUDGE
    if(o->nudge_end)bb_pe_nudge_end(o->nudge_end);
#endif
    if(a&BB_NAV_A_RESTORE)bb_audition_home(&bb_aud);
    int kit_at_rest=(a&BB_NAV_A_KIT_CONFIRM)&&(a&BB_NAV_A_HOME_AGAIN);   /* drum first: PRESETS came to rest */
    if(kit_at_rest)a&=~(uint32_t)BB_NAV_A_HOME_AGAIN;
    if((a&BB_NAV_A_KIT_CONFIRM)&&!bb_nav_is_drum()){a&=~(uint32_t)BB_NAV_A_KIT_CONFIRM;bb_aud_keep();}   /* 2.1 P2 */
    if((a&BB_NAV_A_HOME_AGAIN)&&!bb_cd_open_list())bb_arr_open();   /* 2.0 N4: HOME again on STUDIO opens SONG */
    /* BB1 2.3: HOME-again also resets the Conductor scope to ALL.
     * Prevents getting stuck in a single-instrument redirect mode. */
    if(a&BB_NAV_A_HOME_AGAIN)
        bb_nav_set_conduct_scope(&bb_nav,BB_NAV_CONDUCT_ALL);
    bb_machine *m=&bb_face.requested.drums[bb_face.machine];
    if(a&BB_NAV_A_TRANSPORT)bb_nav_transport(o->pattern_play);
    if(a&BB_NAV_A_PANIC) {
        /* All Dillo notes off (every source), transport untouched. Drum
         * voices are one-shots; no choke command exists (follow-up). */
        bb_nav_notes_all_off();
        bb_command c={0};c.type=BB_CMD_SYNTH_RELEASE;c.target=0;
        if(!bb_command_push(&bb_sound.commands,&c))bb_say(BB_TX(TX_BUSY_RETRY));
        bb_dirty=1;
    }
                                                                                                        
                                                                                                       
                                                                                           
#if BB_WITH_USER_KITS
    if(a&BB_NAV_A_BUILD)bb_uk_nav_mode();
    if(a&BB_NAV_A_UK_STORE)bb_uk_store();
    if(a&BB_NAV_A_KIT_CONFIRM){
        int user=bb_uk_list_commit();   /* -1: a machine row, as before */
        if(user>0||(user<0&&bb_nav_kit_commit())){
            bb_nav_arm_kit();
            if(kit_at_rest&&user<0&&bb_nav_kit_keep_rhythm()){bb_nav.play_keys=BB_NAV_PLAY_STEPS;bb_nav_force_ex(bb_nav.home_page,1);bb_nav.landing=1;}
            else bb_nav_kit_chosen();
        }
    }
#else
    if(a&BB_NAV_A_KIT_CONFIRM){if(bb_nav_kit_commit()){bb_nav_arm_kit();bb_nav_kit_chosen();}}
#endif
    if((a&BB_NAV_A_PATTERN_CONFIRM)&&bb_nav.page==BB_NAV_STUDIO){a&=~(uint32_t)BB_NAV_A_PATTERN_CONFIRM;bb_cd_choose();}
    if(a&BB_NAV_A_PATTERN_CONFIRM) {
        bb_player *p=bb_nav_player();
        if(!p->ready)bb_say("LIBRARY NOT READY");
        else{int r=bb_nav_confirm_pattern(p);if(r!=BB_FACTORY_PATTERN_OK||!p->request.has_kit)bb_library_result(r);}   /* D4: KIT QUEUED stays */
    }
    if(a&BB_NAV_A_UNDO)bb_pe_undo_last();   /* REC+EDIT on PLAY/STEPS */
#if BB_WITH_RETRO_TAKE
    if(o->take_last)bb_record_retro_take_last();
#endif
    if(a&BB_NAV_A_RECORD){   /* REC+SEQ on PLAY/STEPS, drums (bb_record_firmware.inc); a REC tap on SONG: a take */
        if(bb_nav.page==BB_NAV_SONG)(void)bb_nav_p1(BB_P1_RECORD,0,0);else bb_record_pattern_begin();
    }
    if(a&BB_NAV_A_SONG_EDIT)(void)bb_nav_p1(BB_P1_EDIT,0,0);      /* 2.1 P1: EDIT on SONG */
    if(a&BB_NAV_A_GLOBALS_SAVE)(void)bb_nav_p1(BB_P1_SAVE,0,0);   /* 2.1 P1: EDIT or SAVE on MIDI */
    if(a&BB_NAV_A_MUTE) {
        if(bb_nav_is_drum())bb_send(BB_CMD_DRUM_MUTE,!m->muted);
        else bb_send_synth(bb_nav_synth(),BB_CMD_SYNTH_MUTE,!bb_face.requested.synths[bb_nav_synth()].muted,0);
    }
    if(a&BB_NAV_A_EDIT_TYPE){bb_face.requested.edit=(bb_edit)((bb_face.requested.edit+1u)%3u);bb_dirty=1;
        bb_say(bb_face.requested.edit==BB_ACCENT?"ACCENT":bb_face.requested.edit==BB_SLIDE?"SLIDE":"GATE");}
    if(a&BB_NAV_A_SWING_TOGGLE) {
        unsigned x2=bb_swing_x2(bb_face.requested.swing);
        if(x2>100u){bb_nav_swing_x2=(uint8_t)x2;bb_send(BB_CMD_SWING_X2,100);}
        else bb_send(BB_CMD_SWING_X2,bb_nav_swing_x2>100u?bb_nav_swing_x2:112u);
    }
    if(a&BB_NAV_A_LAYER_ENABLE) {
        if(bb_nav_is_drum())bb_send(BB_CMD_DRUM_ENABLE,!m->enabled);
        else bb_send_synth(bb_nav_synth(),BB_CMD_SYNTH_MUTE,!bb_face.requested.synths[bb_nav_synth()].muted,0);
    }
    if(a&BB_NAV_A_STEP_BANK_NEXT) {
        unsigned length=bb_nav_length();
        bb_face.bank=(uint8_t)((bb_face.bank+1u)*16u<length?bb_face.bank+1u:0u);bb_dirty=1;
    }
    if(a&BB_NAV_A_REVERT) {
        if(!bb_nav_is_drum()) {
            const unsigned sy=bb_nav_synth();
            if(bb_send_synth(sy,sy?BB_CMD_TELEGRAM_PATCH:BB_CMD_DILLO_PATCH,bb_patch_index[sy],0)){bb_patch_edited[sy]=0;bb_patch_from_scene[sy]=0;bb_say(BB_TX(TX_SOUND_BACK_TO_ITS_PRESET));}
        } else bb_say(BB_TX(TX_NOT_IN_THIS_BUILD));   /* drum voice revert needs a new command */
    }
#if BB_WITH_EVOLVE
    if(a&BB_NAV_A_EVO_OPEN) {
        if(bb_evo_source_blocked()){bb_nav_force(BB_NAV_PLAY);bb_say(BB_TX(TX_SOURCE_PATTERN_EVOLVE_OFF));}
        else if(!bb_evo_view.ready)bb_evo_send(BB_EV_CAPTURE,0,0,0);
    }
    if(a&BB_NAV_A_EVO_TOGGLE) {
        if(bb_evo_view.enabled&&!bb_evo_view.frozen)bb_evo_send(BB_EV_ENABLE,0,0,0);
        else bb_evo_send(BB_EV_RUN,0,0,0);
    }
    if(a&BB_NAV_A_EVO_CAPTURE){if(bb_gen_state.mode)bb_gen_apply();else bb_evo_send(BB_EV_CAPTURE,0,0,0);}
    if(a&BB_NAV_A_GEN_MODE)bb_gen_mode_next();     /* 2.1 P1: LFO on EVOLVE: EVOLVE -> EUCLID -> RANDOM (no music change) */
#endif
    if(a&BB_NAV_A_TEMPO_SET)
        bb_send(BB_CMD_TEMPO,(unsigned)bb_limit(((int)o->tempo_x10+5)/10,30,300));
#if BB_WITH_EFFECTS
    if((a&BB_NAV_A_THROW_ON)&&!bb_nav_throw) {
        /* Dub throw: echo return to full while FX is held, then restored.
         * A new press while restore is owed keeps the original saved value. */
        bb_nav_throw_saved=(uint8_t)bb_fx_parameter_get(&bb_face.requested,BB_FX_ECHO_WET);
        bb_nav_throw=bb_send_effect_parameter(BB_FX_ECHO_WET,BB_FX_PERCENT_MAX);
    }
    if((a&BB_NAV_A_THROW_OFF)&&bb_nav_throw) {
        if(bb_send_effect_parameter(BB_FX_ECHO_WET,bb_nav_throw_saved))bb_nav_throw=0;
    }
#endif
#if BB_WITH_SESSION
    if(a&(BB_NAV_A_SAVE_STORE|BB_NAV_A_QUICK_SAVE)){
        /* Flash is never written under the music: a save asked for while playing is owed, and paid at the stop. */
        if(bb_face.requested.running){bb_save_owed=(uint8_t)(bb_scene_slot+1u);bb_save_tries=255;bb_say("SAVES AT STOP");}
        else{(void)bb_session_request(bb_scene_slot,0);bb_say(bb_session_message);}
    }
#endif
    if(a&BB_NAV_A_KEY_OCTAVE) {
        static char text[]="KEYS OCTAVE +0";
        text[12]=o->key_octave<0?'-':'+';text[13]=(char)('0'+(o->key_octave<0?-o->key_octave:o->key_octave));
        bb_say(text);
    }
    if(o->oct==BB_NAV_OCT_STEP_BANK) {
        unsigned length=bb_nav_length();
        if(o->oct_dir<0&&bb_face.bank)bb_face.bank--;
        if(o->oct_dir>0&&(bb_face.bank+1u)*16u<length)bb_face.bank++;
        bb_dirty=1;
    } else if(o->oct==BB_NAV_OCT_LIST_PAGE&&bb_nav.page==BB_NAV_STUDIO) {
        bb_cd_page(o->oct_dir);   /* 2.1 P3b: the song list page (RC2: the view's) */
    } else if(o->oct==BB_NAV_OCT_LIST_PAGE&&bb_nav.page==BB_NAV_PATTERN) {
        bb_player *p=bb_nav_player();
        if(p->ready){(void)bb_player_page(p,o->oct_dir,0);bb_dirty=1;}
    }
}
/* A retry of a still-pending throw-off (queue was full). */
static void bb_nav_throw_retry(void) {
#if BB_WITH_EFFECTS
    if(bb_nav_throw&&!bb_nav.throw_on&&bb_send_effect_parameter(BB_FX_ECHO_WET,bb_nav_throw_saved))bb_nav_throw=0;
#endif
}

/* ------------------------------------------------------------ encoders */
static void bb_nav_do_encoders(const bb_nav_out *o) {
    for(unsigned e=0;e<BB_NAV_ENCODERS;e++) {
        const bb_nav_route *r=&o->enc[e];
        int d=r->delta;
        if(r->target==BB_NAV_TO_NONE||!d)continue;
        switch(r->target) {
        case BB_NAV_TO_INSTRUMENT:
            if(bb_nav.landing)bb_nav_mode_move(d);else bb_nav_focus_move(d);
            break;
        case BB_NAV_TO_TEMPO:
            bb_send(BB_CMD_TEMPO,(unsigned)bb_limit((int)bb_face.requested.bpm+bb_limit(d,-270,270),30,300));
            if(!bb_face.rejected){
                /* the number being set, said where the eye already is */
                static char tempo[10] __attribute__((section(".pool")));
                memcpy(tempo,"TEMPO ",6);fmt_int(tempo+6,(int32_t)bb_face.requested.bpm);
                bb_say(bb_nav.rec_down?BB_TX(TX_TEMPO_REC_SELECT):tempo);
            }
            break;
        case BB_NAV_TO_SECTION: bb_nav_section_step(d);break;
        case BB_NAV_TO_KIT:
#if BB_WITH_USER_KITS
            if(bb_uk_kit_turn(d))break;        /* BUILD: the lane's machine */
#endif
            if(bb_sound_pick_audio_failed()){bb_say("AUDIO FAULT / LOAD BLOCKED");break;}
            if(bb_sound_pick.pending){bb_say(BB_TX(TX_SOUND_REQUEST_STILL_PENDING));break;}
            bb_nav_project();   /* opens the chooser on this scan's entry */
            if(bb_sound_pick_visible()){(void)bb_sound_picker_move(&bb_sound_pick,d);bb_dirty=1;bb_sound_pick_poll();
                if(bb_aud_page())bb_aud_detent();}
            break;
        case BB_NAV_TO_PATTERN: {
            if(bb_nav.page==BB_NAV_STUDIO){
                bb_cd_move(d);
                /* BB1 2.3: immediate all-three song load on ALGO turn.
                 * Works on both SONGS and CONDUCT — the Conductor is a
                 * performance instrument, not a browse-then-confirm menu.
                 * Skip silently when a cue is in flight. */
                if(!bb_cd.ticket){
                    bb_factory_choice ch;
                    if(bb_browser_current(&bb_cd.list,&ch)){
                        bb_cd.key=(uint8_t)ch.part_index;bb_cd.retried=0;bb_cd.chose=1;
                        (void)bb_cd_submit(7u,&ch,0);
                    }
                }
                break;
            }
            bb_player *p=bb_nav_player();
            if(!p->ready){bb_say("LIBRARY NOT READY");break;}
            if(bb_nav_pattern_move(p,d))bb_dirty=1;else bb_library_result(BB_FACTORY_PATTERN_INVALID);
            break;
        }
        case BB_NAV_TO_VOICE:
#if BB_WITH_USER_KITS
            if(bb_uk_in_build())break;         /* BUILD: the lanes are on the keys */
#endif
#if BB_WITH_RICH_DRUM_BROWSER
            if(bb_rich_active()&&bb_nav.page==BB_NAV_PLAY){bb_rich_move(bb_limit(d,-17,17));break;}
#endif
            bb_face.voice=(uint8_t)bb_limit((int)bb_face.voice+bb_limit(d,-11,11),0,BB_KIT_IS_909(bb_face.machine)?11:10);
            bb_nav_set_voice(&bb_nav,bb_face.voice);bb_dirty=1;
            break;
        case BB_NAV_TO_STEP_PITCH: {
            const unsigned sy=bb_nav_synth();
            if(bb_nav_step_pitch_ready(sy))bb_pitch_edit(sy,d);
            else bb_say(BB_TX(TX_CHOOSE_A_STEP_FIRST));
            break;
        }
        case BB_NAV_TO_KNOB: bb_nav_knob(r->role,r->index,d);break;
#if BB_WITH_PHRASE_NUDGE
        case BB_NAV_TO_NUDGE: bb_pe_nudge_turn(r->index,d);break;
#endif
#if BB_WITH_STEP_CONDITIONS
        case BB_NAV_TO_CONDITION: bb_nav_condition_turn(r->index,d);break;
#endif
        case BB_NAV_TO_LEVEL: bb_nav_level_turn(r->index,d);break;       /* 2.4: hold a drum step + K1 */
        case BB_NAV_TO_RATCHET: bb_nav_ratchet_turn(r->index,d);break;   /* 2.0: hold a drum step + K4 */
        case BB_NAV_TO_SONG_BANK: (void)bb_nav_p1(BB_P1_BANK,0,d);break;  /* 2.1 P1: ALGORITHM on SONG ADD */
        default: break;
        }
    }
}

                                                                              
                                                                                                          
                                                                                                         
                                                                                                    
#ifndef BB_WITH_RATCHETS
#define BB_WITH_RATCHETS 1
#endif
/* The owner's voice for the selected row: the physical lane (0..10) on native grids, the BB_FDV_* source on a
 * rich phrase (bb_rich_sources[], so SH and the other folded sources stay distinct). */
static unsigned bb_ratchet_voice(void){
    return bb_rich_active()?bb_rich_sources[bb_rich_voices[bb_face.machine]%17u]:(bb_face.voice<11u?bb_face.voice:0u);
}
#if BB_WITH_RATCHETS
/* The owner's identity for the source a ratchet edit applies to (rich phrase or native pattern ticket). */
static uint32_t bb_ratchet_source(unsigned m){
    if(m>=BB_MACHINES)return 0;
    return m<BB_RICH_DRUMS&&bb_sound.rich.valid[m]?bb_sound.rich.status[m].applied:bb_sound.drum_patterns.status[m].state.applied;
}
/* bb_audio_ratchet_get: 1..4, 0 = invalid or mixed. bb_audio_ratchet_request: 1 = queued (not yet applied). */
static int bb_ratchet_get(unsigned machine,unsigned voice,unsigned step){return (int)bb_audio_ratchet_get(&bb_sound,machine,voice,step);}
static int bb_ratchet_request(unsigned machine,unsigned voice,unsigned step,unsigned count){return bb_pe_count_request(machine,voice,step,count);}
#else
static int bb_ratchet_get(unsigned machine,unsigned voice,unsigned step){(void)machine;(void)voice;(void)step;return 1;}
#endif
#if BB_WITH_RATCHETS
static struct{uint32_t cell,source,refusals,ms;uint8_t want,live;}bb_nav_ratchet_pend;
static void bb_nav_ratchet_cancel(void){bb_nav_ratchet_pend.live=0;}
#else
static void bb_nav_ratchet_cancel(void){}
#endif
static void bb_nav_ratchet_turn(unsigned key_step,int delta){
    unsigned m=bb_face.machine,step=bb_face.bank*16u+key_step;
    if(m>=BB_MACHINES||!delta)return;
#if BB_WITH_RATCHETS
    /* A request is only queued, so the owner still reports the old count for a scan or two. Fast turns on the
     * same cell build on the count last asked for, but only while that ask can still be pending: same cell,
     * same applied source (a new pattern or phrase gets a new ticket), no refusal since, within 400 ms. */
    unsigned v=bb_ratchet_voice(),cell=m<<16|v<<8|step;
    uint32_t source=bb_ratchet_source(m),refusals=bb_sound.rich.edit_refusals;
    int now=bb_ratchet_get(m,v,step),want;
    if(bb_nav_ratchet_pend.live&&bb_nav_ratchet_pend.cell==cell&&bb_nav_ratchet_pend.source==source&&bb_nav_ratchet_pend.refusals==refusals&&fm1_ms-bb_nav_ratchet_pend.ms<400u)now=bb_nav_ratchet_pend.want;
    if(now<1)want=delta>0?2:1;                           /* mixed counts: up sets every copy x2, down x1 */
    else{want=bb_limit(now+(delta>0?1:-1),1,4);if(want==now)return;}
    bb_nav_ratchet_pend.live=0;
    if(bb_ratchet_request(m,v,step,(unsigned)want)){
        static char msg[]="RATCHET x1 QUEUED";msg[9]=(char)('0'+want);bb_say(msg);bb_dirty=1;   /* series 0005: the owner applies it; ticks show APPLIED */
        bb_nav_ratchet_pend.cell=cell;bb_nav_ratchet_pend.source=source;bb_nav_ratchet_pend.refusals=refusals;bb_nav_ratchet_pend.ms=fm1_ms;bb_nav_ratchet_pend.want=(uint8_t)want;bb_nav_ratchet_pend.live=1;
    } else bb_say(BB_TX(TX_RATCHET_NOT_SET_TRY_AGAIN));
#else
    (void)step;bb_say("RATCHETS: NOT IN THIS BUILD YET");
#endif
}

/* 2.4 step level: hold a step, turn K1. "Latest wins", as a condition is: a turn of several clicks lands on the
 * level it reached, however long the audio owner takes to admit each edit. The state is in the pool, not RAM. */
static struct{uint8_t on,m,voice,step,want,tries;}bb_level_owed __attribute__((section(".pool")));   /* on: 1 to send, 2 sent */
static void bb_nav_level_turn(unsigned key_step,int delta){
 static const char *const name[BB_PL_COUNT]={"GHOST","SOFT","NORMAL","ACCENT"};
 unsigned m=bb_face.machine,step=bb_face.bank*16u+key_step,level=BB_PL_NORMAL;
 if(m>=BB_RICH_DRUMS||!delta)return;
 if(!bb_rich_active()){bb_say("LOAD A RHYTHM FIRST (ALGO)");return;}
 unsigned voice=bb_ratchet_voice();const bb_phrase_view *view=bb_rich_view(m);
 if(!view->valid||!bb_phrase_level_cell(&view->phrase,voice,step,&level)){bb_say("NO HIT ON THIS STEP");return;}
 if(bb_level_owed.on&&bb_level_owed.m==m&&bb_level_owed.voice==voice&&bb_level_owed.step==step)level=bb_level_owed.want;
 unsigned want=(unsigned)bb_limit((int)level+(delta>0?1:-1),BB_PL_GHOST,BB_PL_COUNT-1);
 if(want==level)return;
 bb_level_owed.on=1;bb_level_owed.m=(uint8_t)m;bb_level_owed.voice=(uint8_t)voice;bb_level_owed.step=(uint8_t)step;
 bb_level_owed.want=(uint8_t)want;bb_level_owed.tries=255;
 bb_say(name[want]);bb_dirty=1;
}
static void bb_nav_level_poll(void){
 if(bb_level_owed.on==1){
  if(bb_pe_level_request(bb_level_owed.m,bb_level_owed.voice,bb_level_owed.step,bb_level_owed.want))bb_level_owed.on=2;
  else if(!--bb_level_owed.tries){bb_level_owed.on=0;bb_say("LEVEL NOT SET / TRY AGAIN");}
 }else if(bb_level_owed.on&&!bb_pe.pending[0]&&!bb_pe.pending[1])bb_level_owed.on=0;
}
#if BB_WITH_STEP_CONDITIONS
static const char *bb_condition_name(unsigned condition){
 static const char *const name[BB_PC_COUNT]={"ALWAYS","FIRST","EVERY 2","EVERY 4","FILL","NOT FILL","HALF THE TIME"};
 return condition<BB_PC_COUNT?name[condition]:"MIXED";
}
/* Drum first: a condition is "latest wins", as the fill is. A turn of several clicks lands on the value it
 * reached, however long the audio owner takes to admit each edit; nothing is refused for being quick. */
static struct{uint8_t on,m,voice,step,want,tries;}bb_cond_owed __attribute__((section(".pool")));   /* on: 1 to send, 2 sent */
static void bb_nav_condition_turn(unsigned key_step,int delta){
 unsigned m=bb_face.machine,step=bb_face.bank*16u+key_step,condition=BB_PC_COUNT;
 if(m>=BB_RICH_DRUMS||!delta)return;
 if(!bb_rich_active()){bb_say("LOAD A RHYTHM FIRST (ALGO)");return;}
 unsigned voice=bb_ratchet_voice();const bb_phrase_view *view=bb_rich_view(m);
 int state=bb_phrase_view_condition(view,voice,step,&condition);
 if(!state){bb_say("NO HIT ON THIS STEP");return;}
 if(state==2||condition>=BB_PC_COUNT)condition=BB_PC_ALWAYS;
 if(bb_cond_owed.on&&bb_cond_owed.m==m&&bb_cond_owed.voice==voice&&bb_cond_owed.step==step)condition=bb_cond_owed.want;
 unsigned want=(unsigned)bb_limit((int)condition+(delta>0?1:-1),BB_PC_ALWAYS,BB_PC_COUNT-1);
 if(want==condition)return;
 bb_cond_owed.on=1;bb_cond_owed.m=(uint8_t)m;bb_cond_owed.voice=(uint8_t)voice;bb_cond_owed.step=(uint8_t)step;
 bb_cond_owed.want=(uint8_t)want;bb_cond_owed.tries=255;
 bb_say(bb_condition_name(want));bb_dirty=1;
}
static void bb_nav_condition_poll(void){
 if(bb_cond_owed.on==1){
  if(bb_pe_condition_request(bb_cond_owed.m,bb_cond_owed.voice,bb_cond_owed.step,bb_cond_owed.want))bb_cond_owed.on=2;
  else if(!--bb_cond_owed.tries){bb_cond_owed.on=0;bb_say("CONDITION NOT SET / TRY AGAIN");}
 }else if(bb_cond_owed.on&&!bb_pe.pending[0]&&!bb_pe.pending[1])bb_cond_owed.on=0;
}
static void bb_nav_fill_send(unsigned m,unsigned on){
 if(m>=BB_RICH_DRUMS)return;
 bb_fill_requested[m]=(uint8_t)!!on;
 if(bb_fill_requested[m]==bb_fill_queued[m])return;
 bb_command c={0};c.type=BB_CMD_DRUM_FILL;c.target=(uint8_t)m;c.value=bb_fill_requested[m];
 if(bb_command_push(&bb_sound.commands,&c))bb_fill_queued[m]=bb_fill_requested[m];
}
static void bb_nav_fill_poll(void){
 for(unsigned m=0;m<BB_RICH_DRUMS;m++){
  unsigned actual=0;
  /* A pattern/transport restart clears the audio-owned momentary state. If
   * the key is still held, reconcile only after the FIFO drains so an
   * accepted-but-not-yet-applied ON is never duplicated. */
  if(bb_fill_requested[m]==bb_fill_queued[m]&&bb_commands_idle(&bb_sound.commands)&&
     bb_audio_phrase_fill_read(&bb_sound,m,&actual)&&actual!=bb_fill_requested[m])
      bb_fill_queued[m]=(uint8_t)actual;
  if(bb_fill_requested[m]!=bb_fill_queued[m])bb_nav_fill_send(m,bb_fill_requested[m]);
 }
}
#endif

/* ------------------------------------------------------------ keys */
static void bb_nav_do_keys(const bb_nav_out *o) {
    for(unsigned i=0;i<o->kev_count;i++) {
        const bb_nav_key_ev *e=&o->kev[i];
        unsigned arg=e->arg,accent=(e->flags&BB_NAV_KF_ACCENT)!=0,release=(e->flags&BB_NAV_KF_RELEASE)!=0;
        unsigned phys=e->key<BB_NAV_KEYS?bb_nav_phys[e->key]:27u;
        switch(e->role) {
        case BB_NAV_K_PAD:
            /* An off deck still lets the player select a voice for editing. */
            if(!bb_face.requested.drums[bb_face.machine].enabled||
               bb_panel_drum_hit(&bb_face,&bb_sound.commands,arg,accent?127u:88u)) {
                bb_face.voice=(uint8_t)arg;bb_nav_set_voice(&bb_nav,(uint8_t)arg);bb_dirty=1;
            } else bb_say(BB_TX(TX_BUSY_RETRY));
            break;
        case BB_NAV_K_NOTE:
            if(release)bb_nav_note_off(arg);else bb_nav_note_on_key(arg,accent?127u:88u,phys);
            break;
        case BB_NAV_K_STEP:
            if(bb_nav_is_drum()) {
                if(bb_rich_active()){bb_pe_step(arg,accent);break;}   /* 2.0: first edit makes an editable copy */
#if BB_WITH_PATTERN_COPY
                if(bb_pe_native_step(arg,accent))break;
#endif
                uint8_t was=bb_face.accent;bb_face.accent=(uint8_t)accent;
                (void)bb_panel_step(&bb_face,&bb_sound.commands,arg);
                bb_face.accent=was;bb_dirty=1;
            } else {
                /* bb_synth_input's step loop */
                const unsigned sy=bb_nav_synth();
                const bb_sequence *seq=&bb_face.requested.synths[sy];
                unsigned step=bb_face.bank*16u+arg;
                if(step>=seq->length)break;
                bb_edit edit=accent?BB_ACCENT:bb_face.requested.edit;
                unsigned pitch=seq->notes[step].gate?seq->notes[step].note:bb_entry_pitch[sy];
                bb_selected_note[sy]=(uint8_t)step;
                if(!bb_panel_synth_step(&bb_face,&bb_sound.commands,sy,arg,edit,pitch))bb_say(BB_TX(TX_NOTE_EDIT_REJECTED));
                else bb_entry_pitch[sy]=(uint8_t)pitch;
                bb_dirty=1;
            }
            break;
        case BB_NAV_K_VOICE:
#if BB_WITH_RICH_DRUM_BROWSER
            if(bb_rich_active()&&bb_nav.page==BB_NAV_PLAY){
                /* Drum first: black key n is drum n of the kit. A source rhythm has seventeen source
                 * lanes on those eleven drums; the key takes the drum's own lane (congas, claves and
                 * maracas share drums and stay on REC + PRESETS). */
                static const uint8_t first[11]={0,1,2,3,4,8,10,12,13,14,15};
                if(arg<11u)bb_rich_select(first[arg]);
            } else
#endif
            bb_face.voice=(uint8_t)arg;bb_dirty=1;
            /* Drum first: on the step row a black key is also the drum's pad, so you hear what you chose. */
            if(!release&&bb_nav.page==BB_NAV_PLAY&&bb_face.requested.drums[bb_face.machine].enabled)
                (void)bb_panel_drum_hit(&bb_face,&bb_sound.commands,arg,accent?127u:88u);
            break;
        case BB_NAV_K_BANK_PREV: if(bb_face.bank)bb_face.bank--;bb_dirty=1;break;
        case BB_NAV_K_BANK_NEXT: if((bb_face.bank+1u)*16u<bb_nav_length())bb_face.bank++;bb_dirty=1;break;
        case BB_NAV_K_GROUP_MUTE:
            if(arg>=16u){   /* drum first: asked for by a drum's own key on the step row */
                int g=gg_808_sound(bb_drum_sound_index(&bb_face.requested.drums[bb_face.machine].sound,arg-16u));
                if(g<0||g>3)break;
                arg=(unsigned)g;
            }
            if(bb_nav_gsolo[bb_face.machine]){bb_nav_gsolo[bb_face.machine]=0;bb_nav_gsolo_muted[bb_face.machine]=0;}
            bb_nav_group_toggle(arg);break;
        case BB_NAV_K_GROUP_SOLO: bb_nav_group_solo(arg);break;
#if BB_WITH_STEP_CONDITIONS
        case BB_NAV_K_FILL: bb_nav_fill_send(bb_face.machine,!release);break;
#endif
        case BB_NAV_K_INSTR_MUTE: bb_nav_instr_mute(arg);break;
        case BB_NAV_K_INSTR_SOLO: bb_nav_instr_solo(arg);break;
        case BB_NAV_K_KILL: bb_nav_instr_mute(arg);break;
        case BB_NAV_K_DRUM_FOCUS: bb_nav_focus_move(bb_nav_row ? -1 : 1);break;
        case BB_NAV_K_SECTION:
            if(bb_nav.page==BB_NAV_STUDIO)bb_cd_redirect(arg);
            else bb_nav_section_launch(arg);
            break;
        case BB_NAV_K_CONDUCT: bb_chord_press(&bb_cd.chord,e->key,arg,fm1_ms);break;   /* RC3: a chord (bb_cd_poll commits) */                                                  /* 2.1 P3b */
        case BB_NAV_K_SONG_PICK: bb_cd_pick(arg);break;
        case BB_NAV_K_COLLECTION: bb_cd_collection(arg);break;   /* RC2: SONGS / ERAS / PRESETS */
        case BB_NAV_K_SECTION_PREV: bb_nav_section_step(-1);break;
        case BB_NAV_K_SECTION_NEXT: bb_nav_section_step(1);break;
        case BB_NAV_K_PICK:
            if(bb_nav.page==BB_NAV_KIT) {
                if(!bb_sound_pick_visible()||arg>=bb_sound_picker_items(&bb_sound_pick)){bb_say(BB_TX(TX_NO_SOUND_ON_THIS_KEY));break;}
                (void)bb_sound_picker_key(&bb_sound_pick,arg);
#if BB_WITH_USER_KITS
                {int user=bb_uk_list_commit();   /* drum A's USER 1-4 rows; -1: a machine row, as before */
                 if(user>0||(user<0&&bb_nav_kit_commit())){bb_nav_arm_kit();bb_nav_kit_chosen();}}
#else
                if(bb_nav_kit_commit()){bb_nav_arm_kit();bb_nav_kit_chosen();}
#endif
            } else {
                bb_player *p=bb_nav_player();
                if(!p->ready){bb_say("LIBRARY NOT READY");break;}
                int valid=bb_library_preview_bank_key(p,arg);
                bb_library_result(valid?bb_nav_confirm_pattern(p):BB_FACTORY_PATTERN_INVALID);
            }
            break;
#if BB_WITH_SESSION
        case BB_NAV_K_SLOT: bb_scene_slot=(uint8_t)arg;bb_dirty=1;break;
        case BB_NAV_K_SLOT_LOAD: (void)bb_session_request(arg,1);bb_say(bb_session_message);break;
#endif
        /* ANIMATION / SCOPE / METERS: no longer offered (bb_nav.c GLOBAL keys are inert on v3) */
#if BB_WITH_EVOLVE
        case BB_NAV_K_GEN_VOICE: if(arg<16){bb_gen_state.voice=(uint8_t)arg;bb_dirty=1;}break;   /* EUCLID's lane */
        case BB_NAV_K_EVO_KEY: case BB_NAV_K_EVO_MOVE:   /* 2.1 P1: parts (white 1-3) and what moves (7-10) */
            if(!bb_evo_view.ready)break;
            if(arg<6)bb_evo_send(BB_EV_PARTS,bb_evo_view.settings.parts^(1u<<arg),0,0);
            else if(arg<10)bb_evo_send(BB_EV_ATTRIBUTES,bb_evo_view.settings.attributes^(1u<<(arg-6)),0,0);
            break;
        case BB_NAV_K_EVO_LOCK: {
            if(!bb_evo_view.ready)break;
            unsigned part=bb_nav_is_drum()?bb_face.machine:BB_MACHINES;
            unsigned step=bb_face.bank*16u+arg;
            if(step<BB_STEPS)bb_evo_send(BB_EV_LOCK,!(bb_evo_view.settings.locked[part]&(UINT64_C(1)<<step)),part,step);
            break;
        }
        case BB_NAV_K_EVO_FREEZE: if(bb_evo_view.ready)bb_evo_send(BB_EV_FREEZE,bb_evo_view.pending?1u:!bb_evo_view.frozen,0,0);break;
        case BB_NAV_K_EVO_HOME: if(bb_evo_view.ready)bb_evo_send(BB_EV_HOME,0,0,0);break;
        case BB_NAV_K_GEN_MODE: bb_gen_mode_next();break;
#endif
#if BB_WITH_FX_ANCHOR
        case BB_NAV_K_FX_ANCHOR:
            if (bb_nav_throw) bb_say("RELEASE DUB THROW");
            else if (arg == 5u) {
                bb_nav_fx_anchor = bb_face.requested.effects;
                bb_nav_fx_marked = 1;
                bb_say("FX MARKED");
            } else if (bb_nav_fx_marked)
                bb_say(bb_panel_fx_recall(&bb_face, &bb_sound.commands, &bb_nav_fx_anchor)
                    ? "FX RECALLED" : BB_TX(TX_BUSY_RETRY));
            break;
#endif
        case BB_NAV_K_SUBPAGE:   /* 2.1 P1: GLOBAL white 4 SONG, white 5 the Dillo kit view (1 / 2: bb_nav's MIDI banks) */
            if(arg==3u)(void)bb_nav_p1(BB_P1_OPEN_SONG,0,0);else if(arg==4u)(void)bb_nav_p1(BB_P1_DILLO_VIEW,0,0);
            break;
        case BB_NAV_K_SONG_BAND:
            if(bb_nav.page==BB_NAV_SONG||(bb_nav.page==BB_NAV_STUDIO&&o->kev_count==1&&!o->actions))
                (void)bb_nav_p1(BB_P1_KEY,e->role,(int)arg);
            break;
        case BB_NAV_K_SONG_ADD: case BB_NAV_K_BACK: case BB_NAV_K_SONG_COPY: case BB_NAV_K_SONG_DELETE:
        case BB_NAV_K_SONG_UP: case BB_NAV_K_SONG_DOWN:
        case BB_NAV_K_SONG_UNDO: case BB_NAV_K_SONG_REDO: case BB_NAV_K_SONG_DILLO:
            if(bb_nav.page==BB_NAV_SONG)(void)bb_nav_p1(BB_P1_KEY,e->role,(int)arg);
            break;
#if BB_WITH_USER_KITS
        case BB_NAV_K_LANE: bb_uk_lane_key(arg);break;
        case BB_NAV_K_UK_SLOT: bb_uk_slot_key(arg);break;
#endif
        case BB_NAV_K_STEP_PITCH: {
            const unsigned sy=bb_nav_synth();
            const bb_sequence *seq=&bb_face.requested.synths[sy];
            unsigned step=bb_selected_note[sy];
            if(!bb_nav_step_pitch_ready(sy))break;
            int delta=(int)arg-(int)seq->notes[step].note;
            if(delta)bb_pitch_edit(sy,delta);
            break;
        }
        default: break;
        }
    }
}

/* ------------------------------------------------------------ boot */
static void bb_nav_boot(void) {
    bb_nav_map_init();
#if BB_WITH_FX_ANCHOR
    bb_nav_fx_marked = 0;
#endif
    /* Drum first: power on at drum machine A's step row. */
    bb_nav_init(&bb_nav,BB_NAV_PLAY,HOLD_MS[settings_hold]);
    bb_nav.play_keys=BB_NAV_PLAY_STEPS;
    bb_nav_set_features(&bb_nav,BB_NAV_FEATURES);
    memset(bb_nav_note_on,0,sizeof bb_nav_note_on);memset(bb_nav_note_owed,0,sizeof bb_nav_note_owed);
    memset(bb_nav_gsolo,0,sizeof bb_nav_gsolo);memset(bb_nav_gsolo_muted,0,sizeof bb_nav_gsolo_muted);
#if BB_WITH_STEP_CONDITIONS
    memset(bb_fill_requested,0,sizeof bb_fill_requested);memset(bb_fill_queued,0,sizeof bb_fill_queued);
#endif
    bb_nav_isolo=bb_nav_isolo_muted=bb_nav_isolo_unmuted=bb_nav_isolo_enabled=0;bb_nav_throw=0;bb_nav_meters=0;
    bb_nav_top_mode=BB_TOP_BIG_BEAT;bb_nav_conductor_row=bb_nav_big_beat_row=0;
    bb_nav_row=0;bb_nav_shown_page=bb_nav_shown_row=0xFF;
    bb_nav_focus_apply();
                                                                                                   
                                                                                               
}

                                                                                      
                                                                                                               
                                                                                                                  
                                                                                                              
                                                                                                                       
                                                                                                                   
#include "bb_p1_measure.h"
#if BB_P1_HALF_LIT_PICKER
static uint8_t bb_half_pick __attribute__((section(".pool")));   /* 0 today's glow, 1..4 the four candidates */
#endif
#include "bb_half_pick.h"
#if BB_P1_HALF_LIT_PICKER
static void bb_half_pick_scan(uint32_t pressed,int quiet_before){
    static const char *const name[5]={"HALF-LIT 0/4: TODAY (MENU)","HALF-LIT 1/4: GLOW DIM HI","HALF-LIT 2/4: GLOW DIM LO",
                                      "HALF-LIT 3/4: MID 1/8","HALF-LIT 4/4: MID 1/12"};
    int next=bb_half_pick_step(&bb_nav,quiet_before,bb_nav_buttons(pressed),bb_nav_buttons(fm1_in.buttons),bb_half_pick);
    if(next<0)return;                                                                    
    bb_half_pick=(uint8_t)next;
    fm1_led_dim_level(bb_half_glow_lo(bb_half_pick,settings_leds==LEDS_DIM_LO));
    bb_say(name[bb_half_pick]);
}
#else
static void bb_half_pick_scan(uint32_t pressed,int quiet_before){(void)pressed;(void)quiet_before;}
#endif

/* ------------------------------------------------------------ the scan */
static void bb_nav_scan_mode(uint32_t pressed,uint32_t notes,int count_busy) {
    bb_nav_in in;
    memset(&in,0,sizeof in);
    in.pressed=bb_nav_buttons(pressed);
    in.held=bb_nav_buttons(fm1_in.buttons)|(ui.uboot?(BB_NAV_BIT(BB_NAV_B_OCTDN)|BB_NAV_BIT(BB_NAV_B_OCTUP)):0u);
    for(unsigned e=0;e<BB_NAV_ENCODERS;e++)in.enc[e]=(int16_t)bb_limit(bb_read_encoder(e),-32767,32767);
    in.keys=bb_nav_keys_logical(notes);
    in.keys_held=bb_nav_keys_logical(fm1_in.notes);
    in.now_ms=fm1_ms;
    bb_nav_fill_facts(&in.facts);
    bb_nav_f=in.facts;
    /* Drum first: the lit drum on the black-key row is the drum whose steps are shown, also after a
     * kit or rhythm load puts the selection back on the bass drum. */
    if(bb_nav_is_drum())bb_nav_set_voice(&bb_nav,(uint8_t)bb_nav_shown_voice());
    if(count_busy)bb_nav_input_count_busy(&bb_nav,&in,&bb_nav_o);
    else bb_nav_input(&bb_nav,&in,&bb_nav_o);
#if BB_WITH_STEP_CONDITIONS
    /* Drum first: SEQ held on the step row is the fill (the pads keep it on black 5). */
    if(bb_nav_is_drum()&&bb_nav.page==BB_NAV_PLAY&&bb_nav.play_keys==BB_NAV_PLAY_STEPS&&bb_face.machine<BB_RICH_DRUMS){
        unsigned on=!bb_nav.rec_down&&(in.held&BB_NAV_BIT(BB_NAV_B_SEQ));
        if(on&&!bb_fill_requested[bb_face.machine])bb_say("FILL");
        bb_nav_fill_send(bb_face.machine,on);
    }
#endif
    /* HOME always restores the selected destination's own player. A local
     * editor may have focused another row, but that must not make BIG BEAT
     * reopen as Dillo (or vice versa). */
    if(bb_nav.landing) {
        unsigned row=bb_top_mode_row(bb_nav_top_mode,bb_nav_conductor_row,bb_nav_big_beat_row,2u);
        if(row!=bb_nav_row){bb_nav_row=(uint8_t)row;bb_face.bank=0;bb_nav_focus_apply();bb_dirty=1;}
    }
#if BB_WITH_SESSION
    if(bb_save_owed&&!bb_face.requested.running&&(bb_session_request(bb_save_owed-1u,0)||!--bb_save_tries)){
        bb_save_owed=0;bb_say(bb_session_message);
    }
    /* SAVE into other data (bb/bb_save_claim.h): after the refused STORE armed
     * the claim, a fresh SAVE press held 2 s on this page and slot, alone,
     * replaces the slot. bb_nav does nothing with SAVE on the SAVE page. */
    if(!count_busy&&bb_claim_scan(&bb_session_claim,fm1_ms,bb_nav.page==BB_NAV_SAVE,bb_scene_slot,
         !!(in.pressed&BB_NAV_BIT(BB_NAV_B_SAVE)),!!(in.held&BB_NAV_BIT(BB_NAV_B_SAVE)),
         (in.held&~BB_NAV_BIT(BB_NAV_B_SAVE))||in.keys_held||in.keys)) {
        (void)bb_session_request_ex(bb_scene_slot,0,1);bb_say(bb_session_message);
    }
#endif
    if(bb_nav_o.uboot) {
        /* Untouched platform gesture. Sounding panel notes stop now, as the
         * installed bb_keys_sync did (and bb_midi_input does for MIDI); the
         * module's owed releases then find nothing sounding. */
        bb_nav_notes_all_off();
        bb_nav_project();return;
    }
    if(bb_nav_o.message)bb_say(bb_nav_message_text(bb_nav_o.message));
    if(bb_nav_o.page_changed&&!bb_nav_o.message)bb_dirty=1;
    /* REC (or black 9 on drum steps) is the accent; the face shows it. */
    bb_face.accent=(uint8_t)!!(in.held&BB_NAV_BIT(BB_NAV_B_REC));
    /* A fresh press proves that key was released, even if the main loop
     * missed the all-up scan. Finish the old hold before routing the tap. */
    if((in.keys&0xFFFFu)&&bb_cd.chord.hold&&
       !(bb_cd.chord.down&(in.keys_held&~in.keys)))
        bb_cd_chord(0,in.now_ms);
    /* Resolve a SONG row detent before an action on that row. Otherwise
     * the detent clears a DELETE prompt opened earlier in the same scan. */
    bb_nav_route *row=&bb_nav_o.enc[BB_NAV_E_K1];
    if(row->target==BB_NAV_TO_KNOB&&row->role==BB_NAV_R_SONG_ROW){
        bb_nav_knob(row->role,row->index,row->delta);
        row->target=BB_NAV_TO_NONE;
    }
    bb_nav_do_keys(&bb_nav_o);       /* releases come first in the array */
    bb_nav_do_actions(&bb_nav_o);
    bb_nav_do_encoders(&bb_nav_o);
#if BB_WITH_STEP_CONDITIONS
    bb_nav_fill_poll();bb_nav_condition_poll();
#endif
    bb_nav_level_poll();
    bb_aud_poll();
    bb_cd_chord(bb_nav_keys_logical(fm1_in.notes)&0xFFFFu,fm1_ms);   /* RC3: the PERFORM chord (white keys) */
    bb_cd_poll();
    if(bb_nav.page!=BB_NAV_SOUND&&bb_face.voice>10)bb_face.voice=10;
    bb_nav_project();
}

static void bb_nav_scan(uint32_t pressed,uint32_t notes){
    int quiet=BB_HALF_PICK_QUIET_BEFORE(&bb_nav);   /* help up or HOME held before this scan */
    bb_nav_scan_mode(pressed,notes,0);bb_half_pick_scan(pressed,quiet);
#if BB_WITH_PATTERN_COPY
    /* Scan releases before the next queued edit occupies the owner slot. */
    bb_pe_send_native_input();
#endif
}
static void bb_nav_scan_count_busy(uint32_t pressed,uint32_t notes){
    if(pressed&(1u<<panel.btn[B_PLAY])){bb_nav_notes_all_off();bb_send(BB_CMD_TRANSPORT,0);}
    bb_nav_scan_mode(pressed,notes,1);
}

/* ------------------------------------------------------------ LEDs */
/* One LED language from bb_nav_leds() for every button and key:
 * DARK / DIM (fm1_led_dim) / LIT (fm1_led) / BREATH (fm1_led_breath).
 * PLAY's green LED keeps its running meaning. */
static bb_nav_led_out bb_nav_l;
static void bb_nav_leds_out(void) {
    uint8_t lit[FM1_NCOL]={0},dim[FM1_NCOL]={0},breath[FM1_NCOL]={0};
    bb_nav_fill_facts(&bb_nav_f);
    bb_nav_leds(&bb_nav,&bb_nav_f,bb_nav_keys_logical(fm1_in.notes),&bb_nav_l);
    memcpy(&bb_nav_f20,&bb_nav_f,sizeof bb_nav_f20);
    for(unsigned b=0;b<BB_NAV_BUTTONS;b++) {
        unsigned id=panel.btn[b],v=bb_nav_l.button[b];
        led_put(v==BB_NAV_LED_LIT?lit:v==BB_NAV_LED_DIM?dim:breath,id,v!=BB_NAV_LED_DARK);
    }
    for(unsigned k=0;k<BB_NAV_KEYS;k++) {
        unsigned id=14u+bb_nav_phys[k],v=bb_nav_l.key[k];
        led_put(v==BB_NAV_LED_LIT?lit:v==BB_NAV_LED_DIM?dim:breath,id,v!=BB_NAV_LED_DARK);
    }
    if(bb_face.requested.running&&!bb_sound_pick_audio_failed())lit[LED_PLAY_GREEN>>3]|=(uint8_t)(1u<<(LED_PLAY_GREEN&7));
    for(unsigned c=0;c<FM1_NCOL;c++){fm1_led[c]=lit[c];fm1_led_dim[c]=dim[c];fm1_led_breath[c]=breath[c];fm1_led_mid[c]=BB_HALF_MID(dim[c]);}
}
