/* SPDX-License-Identifier: GPL-3.0-only */
#include "bb_audio.h"
#if BB_WITH_RICH_DRUM_RENDER
#include "bb_phrase_strike.h"
#include "bb_voice_fallback.h"
#include <string.h>
extern void bb_proposal_group_span(drum808_t *,gg_state *,float *,float *,float *,int);
extern int bb_audio_phrase_buses(bb_audio *,unsigned,gg_state *,float *,float *,float *,unsigned);
#ifndef BB_RICH_TRACE
#define BB_RICH_TRACE 0
#endif
#if BB_RICH_TRACE
extern void bb_rich_trace(const bb_audio *,unsigned,uint64_t,uint32_t);
#endif
#if BB_RICH_TEST_ORACLE
extern int bb_rich_one_frame(const bb_audio *);
#endif
unsigned bb_audio_phrase_playhead(const bb_audio *a,unsigned m){
 if(!a||m>=BB_RICH_DRUMS||!a->rich.valid[m])return UINT32_MAX;
 unsigned length=a->rich.active[m].phrase.length;
 unsigned step=a->rich.player[m].step;
 if(!length||step>=length)return UINT32_MAX;
 /* At an exact interval boundary, the next primary step has not sounded yet.
  * Before first playback (and immediately after restart) show the first step,
  * not the last. STOP retains the last sounded cursor while tails decay. */
 if(a->rich.player[m].pending&&a->rich.player[m].sounded)
  return step?step-1:length-1;
 return step;
}
static int preflight_edit(const bb_phrase_index *p,uint32_t playable,unsigned voice,unsigned selected,unsigned edit_count){
 if(!bb_phrase_index_valid(p,playable))return 0;
 uint8_t repeats[BB_STEPS]={0},flams[BB_STEPS]={0},groups[BB_STEPS]={0};
 for(unsigned step=1;step<=p->phrase.length;step++){
  unsigned r=0,f=0,classes=0;
  for(unsigned at=p->start[step-1];at<p->start[step];at++){
   unsigned ordinal=p->ordinal[at],word=p->phrase.events[ordinal],mods=word>>13;
   unsigned source=word&31u,count=edit_count&&step==selected+1u&&source==voice?edit_count:bb_phrase_ratchet_count(&p->phrase,ordinal);
   if(source!=BB_FDV_ACCENT&&source!=BB_FDV_ACC&&count>1u)classes|=1u<<count;
   f+=!!(mods&BB_FDM_FLAM);r+=2u*!!(mods&BB_FDM_RETRIGGER_RATE);
  }
  if(r+f>BB_PHRASE_MODIFIER_BATCH_LIMIT)return 0;
  for(unsigned count=2;count<=4;count++)if(classes&(1u<<count))groups[step-1]+=(uint8_t)(count-1u);
  repeats[step-1]=(uint8_t)r;flams[step-1]=(uint8_t)f;
 }
 /* Absolute-frame repeats retain their original forecast after a tempo edit.
  * A30->300BPM jump can leave them pending across later steps. Across legal
  * 8..192kHz,30..300BPM,50..75%swing and2/4/6steps per quarter,22 source steps
  * conservatively cover the longest repeat horizon (including quantization);
  * three cover25ms flams. Count every cyclic overlap before publication.
  * This is stronger than a steady-tempo one-step carry bound. */
 /* The same cyclic22/3-step overlap bound, maintained as two rolling sums.
  * Repeated indices for short loops are intentional: different loop passes
  * can coexist after a tempo jump. Avoid recomputing22 entries for every step. */
 unsigned repeat_sum=0,flam_sum=0,index=0,old_repeat=0,old_flam=0;
 for(unsigned back=0;back<22;back++){
  repeat_sum+=repeats[index];if(back<3)flam_sum+=flams[index];
  if(back==21)old_repeat=index;if(back==2)old_flam=index;
  index=index?index-1:p->phrase.length-1;
 }
 for(unsigned step=0;step<p->phrase.length;step++){
  /* User groups are removed at the next source step. Only the current
   * step's <=6 groups overlap retained annotations; reserve them before
   * publishing the phrase so offer() cannot fail midway through playback. */
  if(repeat_sum+flam_sum+groups[step]>BB_DELAYED_CAPACITY)return 0;
  if(step+1==p->phrase.length)break;
  repeat_sum=repeat_sum-repeats[old_repeat]+repeats[step+1];
  flam_sum=flam_sum-flams[old_flam]+flams[step+1];
  if(++old_repeat==p->phrase.length)old_repeat=0;
  if(++old_flam==p->phrase.length)old_flam=0;
 }
 return 1;
}
int bb_audio_phrase_preflight_playable(const bb_phrase_index *p,uint32_t playable){
 if(!preflight_edit(p,playable,0,0,0))return 0;
#if BB_WITH_PHRASE_NUDGE
 bb_phrase_nudge_queue_profile profile;
 return bb_phrase_nudge_queue_measure(&p->phrase,&p->nudges,&profile)&&
        profile.combined<=BB_DELAYED_CAPACITY;
#else
 return 1;
#endif
}
int bb_audio_phrase_ratchet_preflight(const bb_phrase_index *p,unsigned voice,unsigned step,unsigned count){
 if(!p||voice>=BB_PHRASE_VOICES||voice==BB_FDV_ACCENT||voice==BB_FDV_ACC||step>=p->phrase.length||count<1u||count>4u)return 0;
 unsigned found=0;for(unsigned i=0;i<p->phrase.count;i++)
  if((p->phrase.events[i]&31u)==voice&&((p->phrase.events[i]>>5)&63u)==step){found=1;break;}
 if(!found||!preflight_edit(p,UINT32_MAX,voice,step,count))return 0;
#if BB_WITH_PHRASE_NUDGE
 bb_phrase scratch=p->phrase;bb_phrase_nudge_queue_profile profile;
 return bb_phrase_ratchet_set(&scratch,voice,step,count)&&
        bb_phrase_nudge_queue_measure(&scratch,&p->nudges,&profile)&&
        profile.combined<=BB_DELAYED_CAPACITY;
#else
 return 1;
#endif
}
int bb_audio_phrase_preflight(const bb_phrase_index *p){
 return bb_audio_phrase_preflight_playable(p,UINT32_MAX);
}
void bb_audio_phrase_restart(bb_audio *a,unsigned m){
 uint32_t generation=a->rich.player[m].generation;
 if(generation==UINT32_MAX){a->rich.render_errors++;a->rich.valid[m]=0;return;}
 memset(&a->rich.player[m],0,sizeof a->rich.player[m]);
 a->rich.player[m].generation=generation+1;a->rich.player[m].pending=1;
 a->rich.player[m].swing=a->core.swing;
 if(bb_delayed_begin(&a->rich.player[m].queue,generation+1,a->core.frame)!=BB_DELAYED_OK){
  a->rich.render_errors++;a->rich.valid[m]=0;
 }
}
void bb_audio_phrase_transport(bb_audio *a,unsigned start){
 if(!start&&a->aux)bb_aux_voices_stop(a->aux);
 for(unsigned m=0;m<BB_RICH_DRUMS;m++){
  if(a->rich.valid[m]&&start)bb_audio_phrase_restart(a,m);
  else{bb_delayed_stop(&a->rich.player[m].queue);a->rich.player[m].ratchets.active=0;}
 }
}
void bb_audio_phrase_seek(bb_audio *a,unsigned sixteenths){
 if(a->core.running)return;
 uint32_t even=bb_swing_denominator(a->core.sample_rate,a->core.swing,0);
 uint32_t odd=bb_swing_denominator(a->core.sample_rate,a->core.swing,1);
 for(unsigned m=0;m<BB_RICH_DRUMS;m++){
  unsigned lattice=a->rich.active[m].phrase.lattice,length=a->rich.active[m].phrase.length;
  if(!a->rich.valid[m]||!length)continue;
  unsigned k=lattice==BB_FDL_EIGHTHS?1u:lattice==BB_FDL_TRIPLETS?3u:2u;
  uint32_t steps;uint32_t t=bb_phrase_seek_cursor(even,odd,k,sixteenths,&steps);
  a->rich.player[m].step=(uint8_t)(steps%length);a->rich.player[m].loop=steps/length;
  a->rich.player[m].odd=(uint8_t)(steps&1u);a->rich.player[m].phase=(uint32_t)t;
  a->rich.player[m].pending=!t;a->rich.player[m].swing=a->core.swing;
  a->rich.player[m].sounded=0;a->rich.player[m].ratchets.active=0;
 }
}
void bb_audio_phrase_legacy(bb_audio *a,unsigned m){
 if(m>=BB_RICH_DRUMS)return;
 bb_audio_section_external_edit_owned(a);
 if(a->aux)bb_aux_voices_stop_machine(a->aux,m);
 bb_audio_phrase_cancel_pending(a,m);a->rich.valid[m]=0;
 a->rich.status[m].result=BB_RICH_CANCELLED;
 bb_delayed_stop(&a->rich.player[m].queue);
}
static int phrase_scene_install_reset(bb_audio *a,const bb_phrase p[2],const void *timing,unsigned mask){
#if BB_WITH_PHRASE_NUDGE
 const bb_phrase_nudges *nudges=timing;
#else
 const void *nudges=timing;
#endif
 if(!a||!p||mask>3||a->core.running||a->core.frame||!a->groups||!bb_commands_idle(&a->commands)||
    !bb_audio_groups_outside(a,p,2*sizeof *p))return 0;
#if BB_WITH_PHRASE_NUDGE
 if(nudges&&!bb_audio_groups_outside(a,nudges,2*sizeof *nudges))return 0;
#else
 if(timing)return 0;
#endif
 for(unsigned m=0;m<BB_RICH_DRUMS;m++)if(a->rich.valid[m]||a->rich.pending[m].ready||a->rich.player[m].generation)return 0;
 for(unsigned i=0;i<BB_PATTERN_SLOTS;i++)if(a->rich.inbox[i].state!=BB_PATTERN_SLOT_FREE)return 0;
 for(unsigned m=0;m<BB_MACHINES;m++)if(drum808_active(&a->kit[m]))return 0;
 for(unsigned s=0;s<BB_SYNTHS;s++)if(a->keys[s].count)return 0;
 for(unsigned m=0;m<2;m++){
  bb_sample_audio_binding *s=bb_audio_sample_layer(a,m);
  if(s)for(unsigned i=0;i<s->count;i++)if(s->slots[i].voice.active)return 0;
  if(bb_aux_voices_active(a->aux,m))return 0;
#if BB_WITH_SLOOP_KITS
  if(bb_audio_sloop_busy(a,m))return 0;
#endif
 }
 for(unsigned m=0;m<2;m++)if(mask&(1u<<m)){
  bb_phrase_index scratch;
  uint32_t playable=BB_RICH_808_VOICES|bb_audio_aux_capabilities(a);
#if BB_SAMPLE_HOST_INTEGRATION
  if(bb_audio_sample_layer(a,m)&&bb_audio_sample_layer_id(a,m)!=BB_SAMPLE_808_ID)
      playable=bb_audio_sample_source_voices(a,bb_audio_sample_layer_id(a,m))&BB_RICH_REPRESENTABLE_VOICES;
#endif
  if(a->drum_patterns.family[m]||!bb_phrase_index_prepare(&p[m],playable,&scratch))return 0;
#if BB_WITH_PHRASE_NUDGE
  if(nudges){if(!bb_phrase_nudges_valid(&p[m],&nudges[m]))return 0;scratch.nudges=nudges[m];}
#else
  if(nudges)return 0;
#endif
  if(!bb_audio_phrase_preflight(&scratch))return 0;
  for(unsigned i=p[m].count;i<BB_FACTORY_DRUM_EVENTS;i++)if(p[m].events[i])return 0;
 }else{
  const uint8_t *bytes=(const uint8_t *)&p[m];for(unsigned i=0;i<sizeof p[m];i++)if(bytes[i])return 0;
#if BB_WITH_PHRASE_NUDGE
  if(nudges){bytes=(const uint8_t *)&nudges[m];for(unsigned i=0;i<sizeof nudges[m];i++)if(bytes[i])return 0;}
#endif
 }
 /* Inputs remain immutable under the actual scene hold. Every prepare above
  * passed; failure here is an owner/reset fault and must keep audio held. */
 for(unsigned m=0;m<2;m++)if(mask&(1u<<m)){
  if(!bb_phrase_index_prepare(&p[m],BB_RICH_REPRESENTABLE_VOICES,&a->rich.active[m]))return 0;
#if BB_WITH_PHRASE_NUDGE
  if(nudges)a->rich.active[m].nudges=nudges[m];
#endif
  a->rich.source_ticket[m]=0;a->rich.valid[m]=1;a->rich.status[m].result=BB_RICH_APPLIED;bb_audio_phrase_restart(a,m);
  if(!a->rich.valid[m])return 0;
 }
 return 1;
}
int bb_audio_phrase_scene_install_reset(bb_audio *a,const bb_phrase p[2],unsigned mask){
 return phrase_scene_install_reset(a,p,NULL,mask);
}
#if BB_WITH_PHRASE_NUDGE
int bb_audio_phrase_scene_install_reset_nudges(bb_audio *a,const bb_phrase p[2],const bb_phrase_nudges nudges[2],unsigned mask){
 return nudges&&phrase_scene_install_reset(a,p,nudges,mask);
}
#endif
int bb_audio_phrase_admit(void *context,const bb_command *c){
 bb_audio *a=context;int reject=0;
 if(c->type==BB_CMD_DRUM_RATCHET){
  uint32_t applied=(uint32_t)c->note.note|((uint32_t)c->note.gate<<8)|
      ((uint32_t)c->note.accent<<16)|((uint32_t)c->note.slide<<24);
  reject=c->target>=BB_RICH_DRUMS;
  if(!reject)reject=a->rich.valid[c->target]||a->drum_patterns.family[c->target]||
      a->drum_patterns.status[c->target].state.applied!=applied;
  if(reject)a->rich.edit_refusals++;return !reject;
 }

 if(c->type==BB_CMD_DRUM_SOURCE_RATCHET){
  uint32_t applied=(uint32_t)c->note.note|((uint32_t)c->note.gate<<8)|
      ((uint32_t)c->note.accent<<16)|((uint32_t)c->note.slide<<24);
  reject=c->target>=BB_RICH_DRUMS;
  if(!reject)reject=!a->rich.valid[c->target]||a->drum_patterns.family[c->target]||
      a->rich.status[c->target].applied!=applied||a->rich.edit_revision[c->target]==UINT32_MAX||
      !bb_audio_phrase_ratchet_preflight(&a->rich.active[c->target],c->voice,c->step,c->value);
  if(reject)a->rich.edit_refusals++;return !reject;
 }

 if(c->type==BB_CMD_DRUM_SOURCE_PARAMETER){
  uint32_t epoch=(uint32_t)c->note.note|((uint32_t)c->note.gate<<8)|
      ((uint32_t)c->note.accent<<16)|((uint32_t)c->note.slide<<24);
  reject=c->target>=BB_RICH_DRUMS;
  if(!reject)reject=a->drum_patterns.family[c->target]||
      a->drum_patterns.family_epoch[c->target]!=epoch;
#if BB_SAMPLE_HOST_INTEGRATION
  if(!reject&&bb_audio_sample_layer(a,c->target)&&bb_audio_sample_layer_id(a,c->target)!=BB_SAMPLE_808_ID)reject=1;
#endif
 }
 if(c->target<BB_RICH_DRUMS&&a->rich.valid[c->target]){
  /* Until rich edits/save are integrated, refuse rather than edit an inaudible
   * legacy grid or let generic evolution mutate it behind the phrase. */
  reject|=c->type==BB_CMD_DRUM_STEP||c->type==BB_CMD_DRUM_LENGTH||
      c->type==BB_CMD_DRUM_TOGGLE||c->type==BB_CMD_DRUM_RATCHET;
 }
 /* Evolve captures the real owner; its grid path masks rich drums. */
 /* Sample selection is validated by its audio-owner handler. That handler
  * preserves the current binding on rejection and publishes a result serial.
  * Dropping it here drains the FIFO without completing the picker request. */
 if(reject)a->rich.edit_refusals++;
 return !reject;
}
#ifndef BB_FIXA
#define BB_FIXA 0
#endif
#if BB_FIXA
extern int bb_fixa_active(unsigned m);
extern int bb_fixa_metal_strike(unsigned m,unsigned voice,float velocity,uint64_t frame);
#endif
static int strike(bb_audio *a,unsigned m,uint64_t frame,uint32_t payload){
 if(!a->core.drums[m].enabled||a->core.drums[m].muted)return 1;
 bb_phrase_index *p=&a->rich.active[m];
 int result;
#if BB_WITH_DILLO_KIT_VIEW
 unsigned sounding_voice=payload&31u;
#endif
#if BB_WITH_SLOOP_KITS
 if(bb_audio_sloop_selected(a,m)){
  bb_phrase_hit hit;result=bb_phrase_hit_resolve(&p->phrase,&p->controls,payload,&hit);
  if(result==1&&!bb_audio_sloop_phrase_hit(a,m,hit.voice,hit.velocity))return 0;
 }else
#endif
#if BB_SAMPLE_HOST_INTEGRATION
 /* Release performance policy: drum B keeps the immutable source event but
  * maps auxiliary-only SY/ZAP to native 808 voices.  This is the same
  * bb_voice_fallback call used by the worker plan and by the UI preview. */
 if(m==1 && bb_audio_sample_layer_id(a,m)==BB_SAMPLE_808_ID &&
    (((payload&31u)==BB_AUX_SY)||((payload&31u)==BB_AUX_ZAP))){
  bb_phrase_hit hit;result=bb_phrase_hit_resolve(&p->phrase,&p->controls,payload,&hit);
  if(result==1){
   unsigned voice=bb_voice_fallback(hit.voice,BB_RICH_808_NATIVE_VOICES);
   if(voice==BB_FALLBACK_NONE||!bb_drum808_source_trigger(&a->kit[m],voice,hit.velocity))return 0;
#if BB_WITH_DILLO_KIT_VIEW
   sounding_voice=voice;
#endif
  }
 /* The shared SY/ZAP bank belongs to the phrase, not the selected kit.
  * The 808 path must route these two voices to that bank as well. Inspecting
  * the encoded voice first avoids an extra resolve on ordinary 808 strikes. */
 }else if((((payload&31u)==BB_AUX_SY)||((payload&31u)==BB_AUX_ZAP)) && bb_audio_aux_capabilities(a)){
  bb_phrase_hit hit;result=bb_phrase_hit_resolve(&p->phrase,&p->controls,payload,&hit);
  if(result==1&&!bb_audio_sample_phrase_hit_layer(a,m,hit.voice,hit.velocity))return 0;
 }else if(bb_audio_sample_layer(a,m)&&bb_audio_sample_layer_id(a,m)!=BB_SAMPLE_808_ID){
  bb_phrase_hit hit;result=bb_phrase_hit_resolve(&p->phrase,&p->controls,payload,&hit);
  if(result==1&&!bb_audio_sample_phrase_hit_layer(a,m,hit.voice,hit.velocity))return 0;
 }else
#endif
#if BB_FIXA
 {
  /* Fix A call: kit A's metal strikes are checked against CPU1's plan and sounded by CPU1, not triggered here. */
  bb_phrase_hit fixa_hit;
  if(bb_fixa_active(m) && (result=bb_phrase_hit_resolve(&p->phrase,&p->controls,payload,&fixa_hit))==1 &&
     bb_fixa_metal_strike(m,fixa_hit.voice,fixa_hit.velocity,frame)){}
  else result=bb_phrase_strike(&a->kit[m],&p->phrase,&p->controls,payload);
 }
#else
 result=bb_phrase_strike(&a->kit[m],&p->phrase,&p->controls,payload);
#endif
 if(!result)return 0;
 if(result==1){
#if BB_WITH_DILLO_KIT_VIEW
  if(sounding_voice<BB_PHRASE_VOICES)a->rich.strikes[m][sounding_voice]++;
#endif
  a->hits[m]++;if((payload>>23)&3)a->rich.player[m].delayed++;else a->rich.player[m].primary++;
#if BB_RICH_TRACE
  bb_rich_trace(a,m,frame,payload);
#else
  (void)frame;
#endif
 }
 return 1;
}
/* Queue expansion is event-boundary work.  Keep both ratchet and nudge group
 * walks out of the audio-span control loop while preserving the same owner. */
static __attribute__((noinline)) int strike_queued(bb_audio *a,unsigned m,uint64_t frame,uint32_t payload){
#if BB_WITH_PHRASE_NUDGE
 if(payload&BB_NUDGE_GROUP){
  if(payload&BB_RATCHET_GROUP)return 0;
  bb_phrase_index *p=&a->rich.active[m];unsigned step=payload&63u;
  if(step>=p->phrase.length)return 0;
  for(unsigned at=p->start[step];at<p->start[step+1];at++){
   uint32_t hit;int result=bb_phrase_nudge_group_hit(&p->phrase,&p->nudges,
      payload,p->ordinal[at],&hit);
   if(result<0||(result&&!strike(a,m,frame,hit)))return 0;
  }
  return 1;
 }
#endif
 if(!(payload&BB_RATCHET_GROUP))return strike(a,m,frame,payload);
 bb_phrase_index *p=&a->rich.active[m];unsigned step=payload&63u;
 if(step>=p->phrase.length)return 0;
 for(unsigned at=p->start[step];at<p->start[step+1];at++){
  uint32_t hit;int result=bb_phrase_ratchet_group_hit(p,&a->rich.player[m].ratchets,payload,p->ordinal[at],&hit);
  if(result<0||(result&&!strike(a,m,frame,hit)))return 0;
 }
 return 1;
}
#if BB_WITH_PHRASE_NUDGE
/* Nudge planning is a musical-step boundary operation, not an audio-span
 * operation.  Keep it out of bb_audio_phrase_render's span loop so the target
 * compiler cannot fold the bounded sidecar scans and next-step forecast into
 * the block's hot control path.  The helper remains on the audio owner and is
 * called at most once per primary step. */
static __attribute__((noinline)) int schedule_nudged_step(bb_audio *a,unsigned m,
 bb_phrase_index *p,bb_delayed *q,uint64_t frame,uint32_t duration,
 uint32_t increment,uint32_t denom,unsigned step,uint32_t condition_loop,
 unsigned condition_fill){
 unsigned opening=!a->rich.player[m].sounded&&!step;
 for(unsigned at=p->start[step];at<p->start[step+1];at++){
  unsigned ordinal=p->ordinal[at];uint32_t payload=p->phrase.events[ordinal]|(ordinal<<16);
#if BB_WITH_STEP_CONDITIONS
  if(!bb_phrase_index_hit_enabled(p,ordinal,condition_loop,condition_fill))continue;
#endif
  bb_phrase_event source;if(!bb_phrase_read(&p->phrase,ordinal,&source))return 0;
  int nudge=bb_phrase_nudge_prepared(&p->nudges,source.voice,source.step-1u);
  if(nudge&&!(opening&&nudge<0))continue;
  if(!strike(a,m,frame,payload))return 0;
 }
 bb_phrase_ratchet_snapshot_nudged(p,step,condition_loop,condition_fill,
    opening,&a->rich.player[m].ratchets);
 uint64_t advanced=(uint64_t)a->rich.player[m].phase+(uint64_t)duration*increment;
 if(advanced<denom)return 0;
 uint64_t next_phase=advanced-denom;
 uint32_t next_denom=bb_swing_denominator(a->core.sample_rate,
    a->rich.player[m].swing,a->rich.player[m].odd^1u);
 if(next_phase>=next_denom)return 0;
 uint32_t next_duration=(uint32_t)((next_denom-next_phase+increment-1u)/increment);
 uint64_t period64=((uint64_t)a->core.sample_rate*6000u+increment-1u)/increment;
 return next_duration&&period64<=UINT32_MAX&&
    bb_phrase_index_delays_nudged(p,step+1,frame,duration,next_duration,
      (uint32_t)period64,a->core.sample_rate,condition_loop,condition_fill,
      opening,q)==BB_DELAYED_OK;
}
#endif
int bb_audio_phrase_render(bb_audio *a,unsigned m,gg_state *groups,
 float *dry,float *rev,float *dly,unsigned frames,uint64_t first){
 if(m>=BB_RICH_DRUMS||!a->rich.valid[m]||UINT64_MAX-first<frames)return 0;
 if(a->drum_patterns.family[m]){
  a->rich.render_errors++;return 0;
 }
 if(!a->core.running)return bb_audio_phrase_buses(a,m,groups,dry,rev,dly,frames);
 bb_phrase_index *p=&a->rich.active[m];bb_delayed *q=&a->rich.player[m].queue;
 unsigned offset=0;
 while(offset<frames){
  uint64_t frame=first+offset;bb_delayed_event event;int status;
  if(a->rich.player[m].pending&&a->rich.player[m].ratchets.active){
   if(bb_delayed_remove_mask(q,BB_RATCHET_GROUP)!=BB_DELAYED_OK)goto fail;
   a->rich.player[m].ratchets.active=0;
  }
  /* Already pending equal-frame strikes precede the next primary step. A
   * transport/pattern change has already canceled obsolete generations. */
  while((status=bb_delayed_peek(q,&event))==BB_DELAYED_OK&&event.frame==frame){
   if(bb_delayed_pop(q,frame,&event)!=BB_DELAYED_OK||!strike_queued(a,m,frame,event.payload))goto fail;
  }
  if(status!=BB_DELAYED_OK&&status!=BB_DELAYED_WAIT)goto fail;
  if(status==BB_DELAYED_OK&&event.frame<frame)goto fail;
  bb_audio_phrase_apply_seamless(a,m,frame);
  unsigned lattice=p->phrase.lattice;
  uint32_t increment=(uint32_t)a->core.bpm*(lattice==BB_FDL_EIGHTHS?200u:lattice==BB_FDL_TRIPLETS?600u:400u);
  if(a->rich.player[m].pending){
   if(!a->rich.player[m].odd)a->rich.player[m].swing=a->core.swing;
   uint32_t denom=bb_swing_denominator(a->core.sample_rate,a->rich.player[m].swing,a->rich.player[m].odd);
   uint32_t duration=(denom-a->rich.player[m].phase+increment-1)/increment;
   unsigned step=a->rich.player[m].step;
   uint32_t condition_loop=0;unsigned condition_fill=0;
#if BB_WITH_STEP_CONDITIONS
   condition_loop=a->rich.player[m].loop;condition_fill=a->rich.player[m].fill;
#endif
#if BB_WITH_PHRASE_NUDGE
   if(!schedule_nudged_step(a,m,p,q,frame,duration,increment,denom,step,
      condition_loop,condition_fill))goto fail;
#else
   for(unsigned at=p->start[step];at<p->start[step+1];at++){
    unsigned ordinal=p->ordinal[at];uint32_t payload=p->phrase.events[ordinal]|(ordinal<<16);
#if BB_WITH_STEP_CONDITIONS
    if(!bb_phrase_index_hit_enabled(p,ordinal,condition_loop,condition_fill))continue;
#endif
    if(!strike(a,m,frame,payload))goto fail;
   }
   bb_phrase_ratchet_snapshot(p,step,condition_loop,condition_fill,&a->rich.player[m].ratchets);
   if(bb_phrase_index_delays(p,step+1,frame,duration,a->core.sample_rate,
      condition_loop,condition_fill,q)!=BB_DELAYED_OK)goto fail;
#endif
   a->rich.player[m].sounded=1;
   a->rich.player[m].pending=0;
   /* Only a primary step can add delayed strikes after the draining peek.
    * Refresh then; otherwise its status/event still describe the queue head.
    * The audio owner is exclusive throughout this span. */
   status=bb_delayed_peek(q,&event);
  }
#if BB_WITH_RETRO_TAKE
  /* Arm only on an exact loop boundary.  Focusing halfway through a pass must
   * not publish that partial tail as a completed retrospective take.  The
   * opening primary step has already latched the applied swing here. */
  if(!a->rich.player[m].step&&!a->rich.player[m].phase)
   (void)bb_audio_retro_observe_owned(a,m);
#endif
  uint32_t denom=bb_swing_denominator(a->core.sample_rate,a->rich.player[m].swing,a->rich.player[m].odd);
  unsigned n=(denom-a->rich.player[m].phase+increment-1)/increment;
  if(n>frames-offset)n=frames-offset;
  if(status==BB_DELAYED_OK&&event.frame<frame+n)n=(unsigned)(event.frame-frame);
#if BB_RICH_TEST_ORACLE
  if(n>1&&bb_rich_one_frame(a))n=1;
#endif
  if(!n)goto fail;
  if(!bb_audio_phrase_buses(a,m,groups,dry+offset,rev+offset,dly+offset,n))goto fail;
  a->rich.player[m].phase+=n*increment;
  if(a->rich.player[m].phase>=denom){
   a->rich.player[m].phase-=denom;a->rich.player[m].pending=1;a->rich.player[m].odd^=1;
   a->rich.player[m].step=(uint8_t)((a->rich.player[m].step+1u)%p->phrase.length);
#if BB_WITH_RETRO_TAKE || BB_WITH_STEP_CONDITIONS
   if(!a->rich.player[m].step){a->rich.player[m].loop++;
#if BB_WITH_RETRO_TAKE
    (void)bb_audio_retro_observe_owned(a,m);}
#else
   }
#endif
#endif
  }
  offset+=n;q->floor=first+offset;
 }
 return 1;
fail:
 a->rich.render_errors++;return 0;
}
#endif
