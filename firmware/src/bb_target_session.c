static int bb_pe_authoring_busy(void); /* Pending edits belong to the UI journal. */
/* SPDX-License-Identifier: GPL-3.0-only
 * Included after storage.c/project.c and before Big Beat UI. Main loop only.
 * Uses existing project slots ONLY for blank or recognized Big Beat records.
 * No automatic boot writes and no overwriting foreign/unsupported projects,
 * with one exception: a slot holding other data (no FELU record in either
 * copy) may be replaced by SAVE after the player holds SAVE to confirm
 * (bb/bb_save_claim.h). LOAD never interprets other data.
 */
#if BB_WITH_SESSION
#include "bb/bb_family_scene.h"
#include "bb/bb_text_block.h"
#include "bb/group_scene.h"
#include "bb/bb_expression_scene.h"
#include "bb/bb_save_claim.h"
#if BB_WITH_RICH_DRUM_RENDER
#include "bb/bb_rich_scene.h"
#define BB_TARGET_RICH_SCENE_BYTES BB_RICH_SCENE_OVERHEAD
#else
#define BB_TARGET_RICH_SCENE_BYTES 0u
#endif
#if BB_SAMPLE_HOST_INTEGRATION
#include "bb/sample_scene.h"
#if defined(BB_SAMPLE_DUAL_TRIAL)
#define BB_TARGET_BASE_SCENE_BYTES BB_SAMPLE_PAIR_SCENE_BYTES
static int bb_pair_session_capture(void);
static size_t bb_pair_session_encode(void);
static int bb_pair_session_decode(const void *,size_t);
static int bb_pair_session_restore(void);
#else
#define BB_TARGET_BASE_SCENE_BYTES BB_SAMPLE_SCENE_BYTES
static int bb_sample_session_capture(bb_sample_scene_identity *);
static int bb_sample_session_decode(const void *,size_t,bb_family_scene_workspace *,uint8_t *,bb_sample_scene_identity *);
static int bb_sample_session_restore(const bb_family_scene *,const uint8_t *,const bb_sample_scene_identity *,bb_sample_audio_binding *);
#endif
#else
#define BB_TARGET_BASE_SCENE_BYTES GG_SCENE_BYTES
#endif
#define BB_TARGET_SCENE_BYTES (BB_TARGET_BASE_SCENE_BYTES+BB_EXPRESSION_SCENE_OVERHEAD+BB_TARGET_RICH_SCENE_BYTES)
#if !FELUCCA_FLASH
#error "Big Beat sessions require the verified flash backend"
#endif
#if defined(BB_SAMPLE_DUAL_TRIAL) && BB_WITH_RICH_DRUM_RENDER
/* The paired encoder needs maximum staging room, but measures and refuses an
 * actual compact record above ST_PAYLOAD_MAX before st_save. */
_Static_assert(BB_TARGET_BASE_SCENE_BYTES+BB_EXPRESSION_SCENE_OVERHEAD+16u+2u*292u+
               BB_RICH_SCENE_TIMING_BYTES<=ST_PAYLOAD_MAX,
               "paired phrase/timing scene fits project journal");
#else
_Static_assert(BB_TARGET_SCENE_BYTES<=ST_PAYLOAD_MAX,"family scene fits project journal");
#endif
static struct {
#if defined(BB_SAMPLE_DUAL_TRIAL)
    bb_pair_stage pair;
#if BB_WITH_USER_KITS
    uint8_t wire[BB_PAIR_WIRE_BYTES];   /* + one USER record of staging room (dual-sample-platform-r1.inc) */
#else
    uint8_t wire[BB_TARGET_SCENE_BYTES];
#endif
    bb_sample_audio_binding sample_entries[2][8];
#else
    bb_family_scene_workspace work;
    uint8_t wire[BB_TARGET_SCENE_BYTES];
    uint8_t groups[GG_SCENE_MIX_BYTES];
    bb_note_expression expression[BB_SYNTHS][BB_STEPS];
#if BB_WITH_RICH_DRUM_RENDER
    bb_phrase rich_phrases[BB_RICH_SCENE_PARTS];
#if BB_WITH_PHRASE_NUDGE
    bb_phrase_nudges rich_nudges[BB_RICH_SCENE_PARTS];
#endif
    uint8_t rich_mask;
#endif
#if BB_SAMPLE_HOST_INTEGRATION
    bb_sample_scene_identity sample_identity;
    bb_sample_audio_binding sample_entries[8];
    uint8_t sampled;
#endif
#endif
} bb_session_memory __attribute__((section(".pool")));
static unsigned bb_session_job,bb_session_slot;
static uint32_t bb_session_started;
static const char *bb_session_message;
static uint8_t bb_session_loaded;
static uint8_t bb_session_claimed;   /* this SAVE job carries a completed held-SAVE confirm */
static bb_save_claim bb_session_claim;  /* armed by a refused SAVE into other data (bb/bb_save_claim.h) */

static int bb_session_usb_recording(void) {
#if FELUCCA_UAC
    return uac.alt!=0;
#else
    return 0;
#endif
}
static int bb_kit_switch_busy(void);
static int bb_session_busy(void){return bb_session_job!=0||bb_kit_switch_busy();}
static int bb_session_families_match(void){
    int owner=bb909_audio_layer();
    for(unsigned i=0;i<BB_MACHINES;i++)
        if(bb_sound.drum_patterns.family[i]!=(unsigned)((int)i==owner))return 0;
    return !bb_c1_909_pending.count;
}
static int bb_session_patterns_idle(void){
#if BB_WITH_RICH_DRUM_RENDER
    for(unsigned m=0;m<BB_RICH_DRUMS;m++)if(bb_sound.rich.pending[m].ready)return 0;
    for(unsigned i=0;i<BB_PATTERN_SLOTS;i++)if(bb_sound.rich.inbox[i].state!=BB_PATTERN_SLOT_FREE)return 0;
#endif
    for(unsigned i=0;i<BB_MACHINES;i++)if(bb_sound.drum_patterns.pending[i].ready)return 0;
    for(unsigned i=0;i<BB_SYNTHS;i++)if(bb_sound.patterns.pending[i].ready)return 0;
    for(unsigned i=0;i<BB_PATTERN_SLOTS;i++)if(bb_sound.patterns.inbox[i].state!=BB_PATTERN_SLOT_FREE||
        bb_sound.drum_patterns.inbox[i].state!=BB_PATTERN_SLOT_FREE)return 0;
    return 1;
}
#if BB_WITH_RICH_DRUM_RENDER && !defined(BB_SAMPLE_DUAL_TRIAL)
static int bb_session_rich_admit(void){
    for(unsigned m=0;m<BB_RICH_DRUMS;m++)if(bb_session_memory.rich_mask&(1u<<m)){
        if(bb_session_memory.work.decoded.family[m])return 0;
        uint32_t playable=BB_RICH_808_VOICES|bb_audio_aux_capabilities(&bb_sound);
#if BB_SAMPLE_HOST_INTEGRATION
        if(!m&&bb_session_memory.sampled&&bb_session_memory.sample_identity.kind!=1)
            playable=bb_audio_sample_source_voices(&bb_sound,bb_session_memory.sample_identity.kit)&BB_RICH_REPRESENTABLE_VOICES;
#endif
        bb_phrase_index prepared;
        if(!bb_phrase_index_prepare(&bb_session_memory.rich_phrases[m],
             playable,&prepared)
#if BB_WITH_PHRASE_NUDGE
           ||!bb_phrase_nudges_valid(&bb_session_memory.rich_phrases[m],&bb_session_memory.rich_nudges[m])
#endif
           )return 0;
#if BB_WITH_PHRASE_NUDGE
        prepared.nudges=bb_session_memory.rich_nudges[m];
#endif
        if(
           !bb_audio_phrase_preflight(&prepared))return 0;
    }
    return 1;
}
static int bb_session_rich_capture(void){
    memset(bb_session_memory.rich_phrases,0,sizeof bb_session_memory.rich_phrases);
#if BB_WITH_PHRASE_NUDGE
    memset(bb_session_memory.rich_nudges,0,sizeof bb_session_memory.rich_nudges);
#endif
    bb_session_memory.rich_mask=0;
    for(unsigned m=0;m<BB_RICH_DRUMS;m++)if(bb_sound.rich.valid[m]){
        if(!bb_phrase_index_valid(&bb_sound.rich.active[m],bb_audio_phrase_source_voices_owned(&bb_sound,m))||
           !bb_audio_phrase_preflight(&bb_sound.rich.active[m]))return 0;
        bb_session_memory.rich_phrases[m]=bb_sound.rich.active[m].phrase;
#if BB_WITH_PHRASE_NUDGE
        bb_session_memory.rich_nudges[m]=bb_sound.rich.active[m].nudges;
#endif
        bb_session_memory.rich_mask|=(uint8_t)(1u<<m);
    }
    return 1;
}
#endif
/* Saving reads the last CPU0-owned scene, never a failed worker payload.
 * A physically held failed worker may permit a save without being retired
 * for audio. Loads still require the existing operable/recovery contract. */
static int bb_session_worker_ready(int load) {
    if(bb_target_cpu0_serial_ok())return 1; /* N1: unarmed-but-held CPU1 is serial CPU0 */
    return !load && bb_c1_live.failed && bb_c1_live.held &&
        !bb_c1_live.busy && (BB_C1_CON&10u)==2u;
}
static __attribute__((noinline)) int bb_session_request_ex(unsigned slot,int load,int claim) {
    uintptr_t token;
    if(bb_pe_authoring_busy()||bb_session_busy()){bb_session_message=BB_TX(TX_BUSY_PLEASE_WAIT);return 0;}
    if(bb_kit_hold_request||bb_asset_hold_request||bb_session_hold_request||
       !bb_session_worker_ready(load)){bb_session_message=BB_TX(TX_WORKER_NOT_READY);return 0;}
    if(slot>=4 || !flash_ok){bb_session_message="STORAGE UNAVAILABLE";return 0;}
    if(bb_session_usb_recording()){bb_session_message="STOP USB RECORDING FIRST";return 0;}
    token=bb_target_enter(0);
    if(bb_sound.core.running || !bb_commands_idle(&bb_sound.commands)||
#if BB_WITH_PREPARED_BANK
       !pb_ownership_idle(&bb_sound.parts)||
#endif
       !bb_session_patterns_idle()||!bb_session_families_match()) {
        bb_target_leave(0,token);bb_session_message=BB_TX(TX_STOP_WAIT_THEN_RETRY);return 0;
    }
    bb_session_loaded=0;bb_session_slot=slot;bb_session_job=load?2u:1u;
    bb_session_claimed=(uint8_t)(!load&&claim);
    bb_session_started=fm1_ms;bb_session_hold_ack=0;
    bb_kit_hold_ack=0;
    __asm__ volatile("" ::: "memory");bb_session_hold_request=bb_kit_hold_request=1;
    bb_target_leave(0,token);
    bb_session_message=BB_TX(TX_PREPARING_AUDIO_PAUSED);return 1;
}
static int bb_session_request(unsigned slot,int load){return bb_session_request_ex(slot,load,0);}
#if BB_WITH_USER_KITS
/* 2.0 kit builder: USER 1-4 live in their own 496-byte object "BBUB" (bb_user_kit.h) in the storage object of
 * the second stock user-preset bank (A/B sectors 0xDE000/0xDF000), which Big Beat never reads otherwise. It is
 * written only when blank or already BBUB, through the same pause, verified A/B write and readback as a scene;
 * anything else there is left untouched and STORE says so. Placement awaits the storage owner (README). */
#define BB_UK_OBJ (OBJ_UPRESET0+1u)
/* Scratch for four decoded records while no scene job runs (boot, the store job, a USER load). */
static bb_user_kit *bb_uk_bank4(void){return (bb_user_kit *)(void *)&bb_session_memory.pair;}
_Static_assert(sizeof bb_session_memory.pair>=BB_UK_SLOTS*sizeof(bb_user_kit)&&
               sizeof bb_session_memory.pair>=sizeof(bb_uk_resolved),"kit builder scratch");
/* Read USER 1-4 into bb_uk_bank4(): their used mask; blank = 0; anything not BBUB there: foreign 1; a
 * failed flash read: foreign 2, the stored kits unknown. Flash reads run beside the audio (storage_hw.c reads in
 * 256-byte IRQ-off windows). */
static unsigned bb_uk_bank_read(void){
    int n=flash_ok?st_load(BB_UK_OBJ,bb_session_memory.wire,sizeof bb_session_memory.wire):-1;
    bb_uk.foreign=(uint8_t)(n>=0&&(n!=(int)BB_UK_BANK_BYTES||memcmp(bb_session_memory.wire,"BBUB",4)));
    if(n==-2)bb_uk.foreign=2;
    return n<0||bb_uk.foreign?0u:bb_uk_bank_decode(bb_session_memory.wire,bb_uk_bank4());
}
static void bb_uk_bank_names(unsigned used){
    bb_uk.used=(uint8_t)used;
    for(unsigned i=0;i<BB_UK_SLOTS;i++)memcpy(bb_uk.name[i],bb_uk_bank4()[i].name,BB_UK_NAME);
}
static int bb_uk_store_request(void){
    if(bb_uk.foreign==1){bb_session_message="USER SLOTS: OTHER DATA IN FLASH";return 0;}
    if(!bb_session_request_ex(0,0,0))return 0;
    bb_session_job=4;bb_session_message=BB_TX(TX_STORING_USER_KIT);return 1;
}
/* Paused (bb_session_poll job 4): the draft into USER save_slot; the other slots kept as stored. */
static const char *bb_uk_store_commit(void){
    unsigned s=bb_uk.save_slot&3u,used=bb_uk_bank_read();
    if(bb_uk.foreign==2)return "STORE FAILED / KEPT AS DRAFT";   /* storing now would drop the other three kits */
    if(bb_uk.foreign)return "USER SLOTS: OTHER DATA IN FLASH";
    const bb_user_kit *slots[BB_UK_SLOTS];
    bb_uk_bank4()[s]=bb_uk.draft;used|=1u<<s;
    for(unsigned i=0;i<BB_UK_SLOTS;i++)slots[i]=(used>>i&1u)?&bb_uk_bank4()[i]:0;
    if(!bb_uk_bank_encode(slots,bb_session_memory.wire)||st_save(BB_UK_OBJ,bb_session_memory.wire,BB_UK_BANK_BYTES))
        return "STORE FAILED / KEPT AS DRAFT";
    bb_uk_bank_names(used);bb_uk.origin=(uint8_t)s;bb_uk.edits=0;bb_uk.stored=1;
    return BB_TX(TX_USER_KIT_STORED);
}
#endif
/* Return 1 for an existing supported scene, 0 for blank, -1 for protected
 * foreign/corrupt content. Even a valid journal CRC needs scene validation. */
static int bb_target_scene_decode(const void *data,size_t bytes){
#if defined(BB_SAMPLE_DUAL_TRIAL)
    return bb_pair_session_decode(data,bytes);
#else
    const void *nested;size_t nested_bytes;
#if BB_WITH_RICH_DRUM_RENDER
    const void *ratchet_wire=data;size_t ratchet_bytes=bytes;
#if BB_WITH_PHRASE_NUDGE
    if(!bb_rich_scene_open_v4(data,bytes,bb_session_memory.rich_phrases,bb_session_memory.rich_nudges,
                           &bb_session_memory.rich_mask,&nested,&nested_bytes))return 0;
#else
    if(!bb_rich_scene_open(data,bytes,bb_session_memory.rich_phrases,&bb_session_memory.rich_mask,
                           &nested,&nested_bytes))return 0;
#endif
    data=nested;bytes=nested_bytes;
#endif
    /* Disposable staging only. Neither metadata nor musical state reaches
     * the renderer until the nested scene/library decoder and restore pass. */
    if(!bb_expression_scene_open(data,bytes,bb_session_memory.expression,
                                 &nested,&nested_bytes))return 0;
    data=nested;bytes=nested_bytes;
#if BB_SAMPLE_HOST_INTEGRATION
    bb_session_memory.sampled=0;
    if(bytes>=4&&!memcmp(data,"BBKS",4)){
        if(!bb_sample_session_decode(data,bytes,&bb_session_memory.work,bb_session_memory.groups,
                                    &bb_session_memory.sample_identity))return 0;
        bb_session_memory.sampled=1;
#if BB_WITH_RICH_DRUM_RENDER
        return bb_rich_scene_apply_ratchets(ratchet_wire,ratchet_bytes,&bb_session_memory.work.decoded.core)&&bb_session_rich_admit();
#else
        return 1;
#endif
    }
#endif
    if(!gg_scene_decode_staged(data,bytes,44100,&bb_session_memory.work,bb_session_memory.groups))return 0;
#if BB_WITH_RICH_DRUM_RENDER
    return bb_rich_scene_apply_ratchets(ratchet_wire,ratchet_bytes,&bb_session_memory.work.decoded.core)&&bb_session_rich_admit();
#else
    return 1;
#endif
#endif
}
#include "bb_session_slot.inc"
static void bb_session_release(void) {
    __asm__ volatile("" ::: "memory");bb_session_hold_request=bb_kit_hold_request=0;
    bb_session_job=0;bb_session_claimed=0;
}
/* Returns 1 exactly when a job completes; UI then consumes message/loaded. */
static __attribute__((noinline)) int bb_session_poll(void) {
    unsigned obj;int state,gate;
    if(!bb_session_job)return 0;
    if(bb_session_job==3)return 0; /* latched reset failure: keep silent */
    if(!bb_session_hold_ack||!bb_kit_hold_ack) {
        if((uint32_t)(fm1_ms-bb_session_started)<1000u)return 0;
        bb_session_message=BB_TX(TX_AUDIO_PAUSE_TIMEOUT);bb_session_release();return 1;
    }
    __asm__ volatile("" ::: "memory");
    if(bb_session_usb_recording()) {
        bb_session_message="USB RECORDING / CANCELLED";bb_session_release();return 1;
    }
    if(!bb_session_families_match()||!bb_session_patterns_idle()) {
        bb_session_message=BB_TX(TX_KIT_CHANGED_CANCELLED);bb_session_release();return 1;
    }
    /* Recheck after the pause handshake, before any flash access. */
    if(!bb_session_worker_ready(bb_session_job==2)) {
        bb_session_message=BB_TX(TX_WORKER_NOT_READY_CANCELLED);bb_session_release();return 1;
    }
#if BB_WITH_USER_KITS
    if(bb_session_job==4){bb_session_message=bb_uk_store_commit();bb_session_release();return 1;}
#endif
    obj=OBJ_PROJECT0+bb_session_slot;
    state=bb_session_slot_state(obj);
    gate=bb_save_gate(state,bb_session_job==2,bb_session_claimed);
    if(gate==BB_GATE_ASK){
        /* Other data and no confirm: write nothing; the SAVE page asks for a held SAVE. */
        bb_claim_arm(&bb_session_claim,bb_session_slot,fm1_ms);
        bb_session_message=BB_TX(TX_OTHER_DATA_HOLD_SAVE);bb_session_release();return 1;
    }
    if(gate==BB_GATE_PROTECT){bb_session_message="PROTECTED / NOT BIG BEAT";bb_session_release();return 1;}
    /* No restore has begun. A failed precondition must release the pause;
     * only a failure after live-state mutation may retain the reset hold. */
    if(!pab_target_session_ready(&bb_sound)) {
        bb_session_message=BB_TX(TX_OWNER_NOT_READY_CANCELLED);bb_session_release();return 1;
    }
    if(gate==BB_GATE_STORE) {
        if(!pab_session_snapshot_groups(&bb_sound,1)) {
            bb_session_message="OWNER STATE ERROR / NOT SAVED";bb_session_release();return 1;
        }
#if defined(BB_SAMPLE_DUAL_TRIAL)
        size_t bytes=bb_pair_session_capture()?bb_pair_session_encode():0;
#else
        bb_family_scene *s=&bb_session_memory.work.decoded;
        memset(s,0,sizeof *s);s->core=bb_sound.core;
        memcpy(bb_session_memory.expression,bb_sound.patterns.expression,
               sizeof bb_session_memory.expression);
        memcpy(s->family,bb_sound.drum_patterns.family,4);
        int owner=bb909_audio_layer();if(owner>=0)s->patch[owner]=bb_c1_909_controls;
        size_t bytes=0;
        if(gg_scene_capture(bb_sound.groups,bb_session_memory.groups)
#if BB_WITH_RICH_DRUM_RENDER
           &&bb_session_rich_capture()
#endif
           ){
#if BB_SAMPLE_HOST_INTEGRATION
            if(bb_sound.sample){
                if(bb_sample_session_capture(&bb_session_memory.sample_identity))
                    bytes=bb_sample_scene_encode(s,bb_session_memory.groups,&bb_session_memory.sample_identity,
                                                bb_session_memory.wire+BB_TARGET_RICH_SCENE_BYTES+BB_EXPRESSION_SCENE_OVERHEAD,
                                                BB_TARGET_BASE_SCENE_BYTES);
            }else
#endif
            bytes=gg_scene_encode(s,bb_session_memory.groups,
                                  bb_session_memory.wire+BB_TARGET_RICH_SCENE_BYTES+BB_EXPRESSION_SCENE_OVERHEAD,
                                  BB_TARGET_BASE_SCENE_BYTES);
        }
        if(bytes)bytes=bb_expression_scene_finish(bb_session_memory.wire+BB_TARGET_RICH_SCENE_BYTES,
                         sizeof bb_session_memory.wire-BB_TARGET_RICH_SCENE_BYTES,bytes,bb_session_memory.expression);
#if BB_WITH_RICH_DRUM_RENDER
        if(bytes)bytes=
#if BB_WITH_PHRASE_NUDGE
          bb_rich_scene_finish_v4(bb_session_memory.wire,sizeof bb_session_memory.wire,bytes,
                         bb_session_memory.rich_phrases,bb_session_memory.rich_nudges,bb_session_memory.rich_mask,&s->core);
#else
          bb_rich_scene_finish_v2(bb_session_memory.wire,sizeof bb_session_memory.wire,
                         bytes,bb_session_memory.rich_phrases,bb_session_memory.rich_mask,&s->core);
#endif
#endif
#endif
        if(!bytes)
            bb_session_message="INVALID SCENE / NOT SAVED";
        else if(st_save(obj,bb_session_memory.wire,(uint32_t)bytes))
            bb_session_message="SAVE FAILED / KEEP SCENE";
        else bb_session_message="SAVED / FLASH VERIFIED";
    } else if(gate==BB_GATE_EMPTY)bb_session_message=BB_TX(TX_EMPTY_SCENE);
    else {
        int n=st_load(obj,bb_session_memory.wire,sizeof bb_session_memory.wire);
        int result=BB_C1_SCENE_REJECTED;
        if(n>0&&bb_target_scene_decode(bb_session_memory.wire,(size_t)n)){
#if defined(BB_SAMPLE_DUAL_TRIAL)
            result=bb_pair_session_restore();
#else
#if BB_SAMPLE_HOST_INTEGRATION
            if(bb_session_memory.sampled)
                result=bb_sample_session_restore(&bb_session_memory.work.decoded,bb_session_memory.groups,
                                                &bb_session_memory.sample_identity,bb_session_memory.sample_entries);
            else
#endif
            result=bb_c1_family_scene_restore(&bb_sound,&bb_session_memory.work.decoded,bb_session_memory.groups);
#endif
        }
#if BB_WITH_RICH_DRUM_RENDER && !defined(BB_SAMPLE_DUAL_TRIAL)
        if(result==BB_C1_SCENE_OK&&!
#if BB_WITH_PHRASE_NUDGE
           bb_audio_phrase_scene_install_reset_nudges(&bb_sound,bb_session_memory.rich_phrases,
              bb_session_memory.rich_nudges,bb_session_memory.rich_mask)
#else
           bb_audio_phrase_scene_install_reset(&bb_sound,bb_session_memory.rich_phrases,bb_session_memory.rich_mask)
#endif
          )result=BB_C1_SCENE_HELD_FAILURE;
#endif
        if(result==BB_C1_SCENE_HELD_FAILURE) {
            /* Do not let a half-initialized engine run. UBOOT/USB recovery
             * remain available. Keep this hold until restart. */
            bb_session_message="AUDIO RESET ERROR / RESTART";bb_session_job=3;return 1;
        }
        if(result!=BB_C1_SCENE_OK)bb_session_message="LOAD FAILED / KEEP SCENE";
        else {
            /* Both owners remain suspended here. Legacy scenes supplied zero
             * sidecars; failed decodes/restores never publish staged metadata. */
#if !defined(BB_SAMPLE_DUAL_TRIAL)
            memcpy(bb_sound.patterns.expression,bb_session_memory.expression,
                   sizeof bb_sound.patterns.expression);
#endif
            bb_session_loaded=1;bb_session_message=BB_TX(TX_LOADED_PRESS_PLAY);
            bb_ticks=0;bb_visual_peak=0;
            for(unsigned k=0;k<BB_MACHINES;k++)bb_playhead[k]=0;
            for(unsigned k=0;k<BB_SYNTHS;k++)bb_synth_playhead[k]=0;
        }
    }
    bb_session_release();return 1;
}
#endif
