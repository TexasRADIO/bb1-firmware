/* SPDX-License-Identifier: GPL-3.0-only */
/* 2.4: the sound code itself under the sanitizers.
 *
 * The other host tests cover the panel, the scene and the step level. This one builds the instrument's audio
 * owner (bb_audio.c and every voice and effect behind it) for the host, with the candidate's own defines, and
 * plays it: every kit, every drum parameter at both ends, every Dillo sound and parameter at both ends, every
 * effect at both ends, the tempo and swing limits, then 150,000 random commands the control layer accepts.
 * After every block the output must be finite and inside the output stage's limit, and the sanitizers
 * (address, undefined behaviour, float to integer overflow) must have nothing to say.
 *
 * Not the unit: the second core's worker is absent here (bb_rich_worker_begin refuses, so the first core
 * renders the serial route, as it does on a unit whose second core is held), and the sample kits have no
 * flash behind them. It says nothing about processor load or how anything sounds. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bb_audio.h"
#include "bb_drum_sound.h"
#define X0X_DRUM_TABLES_DEFINE 1
#include "x0x_drum_tables.h"

/* What the board supplies. */
int bb_rich_worker_begin(const bb_phrase_index *p,const void *player,const drum808_t *k,const gg_state *g,
    unsigned a,unsigned b,uint64_t c,unsigned d,unsigned e,unsigned f,unsigned h,unsigned i,unsigned j){
    (void)p;(void)player;(void)k;(void)g;(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)h;(void)i;(void)j;return -1;}
int bb_rich_worker_finish(unsigned a,unsigned b,unsigned c,void *p,drum808_t *k,gg_state *g,float *x,float *y,
    float *z,uint32_t *n){(void)a;(void)b;(void)c;(void)p;(void)k;(void)g;(void)x;(void)y;(void)z;(void)n;return -1;}
void bb_rich_worker_activity(uint32_t *counts,unsigned size){if(counts)memset(counts,0,size*sizeof *counts);}
void bb_rich_worker_cleanup(void){}
int bb_rich_worker_recovery_pending(void){return 0;}
int bb_rich_worker_discard(void){return 0;}
int bb_sound_picker_user_active(void){return 0;}
const char *bb_sound_picker_user_name(unsigned slot){(void)slot;return "";}

static bb_audio a;
static gg_state groups[BB_MACHINES];
static unsigned long blocks,refused,accepted,rejected;
static double loudest;
static const char *phase="boot";

static uintptr_t enter(void *c){(void)c;return 0;}
static void leave(void *c,uintptr_t t){(void)c;(void)t;}

static int push(bb_command_type type,unsigned target,unsigned step,unsigned voice,unsigned value){
    bb_command c;memset(&c,0,sizeof c);
    c.type=type;c.target=(uint8_t)target;c.step=(uint8_t)step;c.voice=(uint8_t)voice;c.value=(uint16_t)value;
    if(bb_command_push(&a.commands,&c)){accepted++;return 1;}
    rejected++;return 0;
}
/* One block, as the board's audio interrupt asks for it. must: the block has to be rendered, not refused. */
static void block(int must){
    unsigned n=128,i;
    int ok=bb_audio_render(&a,n);
    blocks++;
    if(!ok){
        refused++;
        if(must){printf("FAIL: %s: block %lu refused\n",phase,blocks);exit(1);}
    }
    for(i=0;i<n;i++){
        double l=a.left[i],r=a.right[i];
        if(!(l==l) || !(r==r) || fabs(l)>1e30 || fabs(r)>1e30){
            printf("FAIL: %s: block %lu frame %u is not a number (%g %g)\n",phase,blocks,i,l,r);exit(1);}
        if(fabs(l)>loudest)loudest=fabs(l);
        if(fabs(r)>loudest)loudest=fabs(r);
    }
}
static void run(unsigned n,int must){while(n--)block(must);}
static void hit_all(unsigned machine,unsigned velocity){
    for(unsigned v=0;v<BB_DRUM_TRACKS;v++){push(BB_CMD_DRUM_TRIGGER,machine,0,v,velocity);block(1);}
}
static uint32_t seed=0x2400BB01u;
static uint32_t rnd(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}

int main(void){
    static const bb_drum_sound schema={0};
    unsigned k,v,p,i;

    drum808_prepare_curves();
    if(!bb_audio_init(&a,enter,leave,0)){printf("FAIL: bb_audio_init\n");return 1;}
    if(!bb_audio_groups_bind(&a,groups,BB_MACHINES)){printf("FAIL: groups\n");return 1;}
    bb_audio_demo(&a.core);
    for(k=0;k<BB_MACHINES;k++)bb_set_length(&a.core,k,16);
    for(k=1;k<BB_MACHINES;k++)bb_set_enabled(&a.core,k,0);

    phase="the starting groove";
    run(8,1);
    push(BB_CMD_TRANSPORT,0,0,0,1);
    run(700,1);                                     /* two seconds */
    if(loudest<=0.0){printf("FAIL: the starting groove is silent\n");return 1;}
    printf("PASS: the starting groove plays (peak %.3f)\n",loudest);

    phase="every kit";
    for(k=0;k<BB_DRUM_KITS;k++){
        if(!push(BB_CMD_DRUM_KIT,0,0,0,k)){printf("FAIL: kit %u refused\n",k);return 1;}
        block(1);hit_all(0,127);hit_all(0,1);run(40,1);
    }
    printf("PASS: every kit, every drum, hard and soft\n");

    phase="every drum parameter at both ends";
    {
        unsigned seen=0;
        for(v=0;v<32;v++)for(p=0;p<64;p++){
            int max=bb_drum_parameter_max(&schema,v,p);
            if(max<0)continue;
            seen++;
            for(i=0;i<2;i++){
                if(!push(BB_CMD_DRUM_PARAMETER,0,p,v,i?(unsigned)max:0u)){
                    printf("FAIL: drum parameter %u/%u refused at %u\n",v,p,i?(unsigned)max:0u);return 1;}
                if(v<BB_DRUM_TRACKS)push(BB_CMD_DRUM_TRIGGER,0,0,v,127);else hit_all(0,127);
                run(12,1);
            }
        }
        if(!seen){printf("FAIL: no drum parameters found\n");return 1;}
        /* Everything at the top at once, then everything at the bottom, the groove still running. */
        for(i=0;i<2;i++){
            for(v=0;v<32;v++)for(p=0;p<64;p++){
                int max=bb_drum_parameter_max(&schema,v,p);
                if(max<0)continue;
                push(BB_CMD_DRUM_PARAMETER,0,p,v,i?0u:(unsigned)max);block(1);
            }
            hit_all(0,127);run(300,1);
        }
        printf("PASS: %u drum parameters at both ends, singly and all together\n",seen);
    }
    push(BB_CMD_DRUM_KIT,0,0,0,0);block(1);

    phase="Dillo";
    {
        unsigned seen=0,lo,hi;
        for(k=0;k<BB_DILLO_PATCHES;k++){
            if(!push(BB_CMD_DILLO_PATCH,0,0,0,k)){printf("FAIL: Dillo sound %u refused\n",k);return 1;}
            run(60,1);
        }
        for(p=0;p<256;p++){
            if(!bb_synth_parameter_limits(0,p,&lo,&hi))continue;
            seen++;
            for(i=0;i<2;i++){
                if(!push(BB_CMD_SYNTH_PARAMETER,0,0,p,i?hi:lo)){printf("FAIL: Dillo parameter %u refused\n",p);return 1;}
                push(BB_CMD_SYNTH_KEY,0,0,i?127u:0u,127);run(10,1);
                push(BB_CMD_SYNTH_KEY,0,0,i?127u:0u,0);run(6,1);
            }
        }
        for(i=0;i<2;i++){
            for(p=0;p<256;p++)if(bb_synth_parameter_limits(0,p,&lo,&hi)){push(BB_CMD_SYNTH_PARAMETER,0,0,p,i?lo:hi);block(1);}
            for(v=0;v<=127;v+=127){
                push(BB_CMD_SYNTH_KEY,0,0,v,127);run(40,1);push(BB_CMD_SYNTH_KEY,0,0,v,1);run(40,1);
                push(BB_CMD_SYNTH_KEY,0,0,v,0);run(20,1);
            }
            push(BB_CMD_SYNTH_TRANSPOSE,0,0,0,i?0u:2u*BB_TRANSPOSE_LIMIT);run(200,1);
        }
        push(BB_CMD_SYNTH_TRANSPOSE,0,0,0,BB_TRANSPOSE_LIMIT);
        push(BB_CMD_SYNTH_RELEASE,0,0,0,0);push(BB_CMD_DILLO_PATCH,0,0,0,0);run(20,1);
        if(!seen){printf("FAIL: no Dillo parameters found\n");return 1;}
        printf("PASS: %u Dillo sounds, %u parameters at both ends, the lowest and highest keys\n",(unsigned)BB_DILLO_PATCHES,seen);
    }

    phase="every effect at both ends";
    {
        unsigned lo,hi,keep[BB_FX_PARAMETER_COUNT];
        for(p=0;p<BB_FX_PARAMETER_COUNT;p++)keep[p]=bb_fx_parameter_get(&a.core,p);
        for(p=0;p<BB_FX_PARAMETER_COUNT;p++){
            if(!bb_fx_parameter_limits(p,&lo,&hi)){printf("FAIL: effect %u has no limits\n",p);return 1;}
            for(i=0;i<2;i++){
                if(!push(BB_CMD_FX_PARAMETER,0,0,p,i?hi:lo)){printf("FAIL: effect %u refused\n",p);return 1;}
                hit_all(0,127);run(40,1);
            }
            push(BB_CMD_FX_PARAMETER,0,0,p,keep[p]);block(1);
        }
        for(i=0;i<2;i++){
            for(p=0;p<BB_FX_PARAMETER_COUNT;p++){bb_fx_parameter_limits(p,&lo,&hi);push(BB_CMD_FX_PARAMETER,0,0,p,i?lo:hi);block(1);}
            hit_all(0,127);run(700,1);
        }
        for(p=0;p<BB_FX_PARAMETER_COUNT;p++){push(BB_CMD_FX_PARAMETER,0,0,p,keep[p]);block(1);}
        printf("PASS: %u effect settings at both ends, singly and all together\n",(unsigned)BB_FX_PARAMETER_COUNT);
    }

    phase="tempo, swing and a full grid";
    for(v=0;v<BB_DRUM_TRACKS;v++)for(i=0;i<16;i++){
        push(BB_CMD_DRUM_STEP,0,i,v,3);push(BB_CMD_DRUM_RATCHET,0,i,v,4);block(1);
    }
    {
        static const uint16_t tempo[]={30,300,120},swing[]={50,75};
        for(k=0;k<3;k++)for(i=0;i<2;i++){
            push(BB_CMD_TEMPO,0,0,0,tempo[k]);push(BB_CMD_SWING,0,0,0,swing[i]);run(500,1);
        }
        for(k=0;k<BB_MIX_CHANNELS;k++)for(i=0;i<2;i++){
            if(push(BB_CMD_BAND_LEVEL,k,0,0,i?0u:127u))run(60,1);
        }
        for(k=0;k<BB_MIX_CHANNELS;k++)push(BB_CMD_BAND_LEVEL,k,0,0,100);
        for(i=0;i<4;i++){push(BB_CMD_GROUP_LEVEL,0,0,i,127);push(BB_CMD_GROUP_MUTE,0,0,i,0);}
        push(BB_CMD_DRUM_LEVEL,0,0,0,127);run(300,1);
        for(i=0;i<40;i++){push(BB_CMD_TRANSPORT,0,0,0,0);run(3,1);push(BB_CMD_TRANSPORT,0,0,0,1);run(5,1);}
        push(BB_CMD_SONG_POSITION,0,0,0,16383);push(BB_CMD_TRANSPORT_RESTART,0,0,0,0);run(60,1);
    }
    printf("PASS: 30 and 300 BPM, both swing limits, every step on with four repeats, start and stop\n");

    /* Anything the control layer accepts, in any order. A command may park the audio (the layers this build
     * does not play), so a refused block is allowed here; a number that is not one, or a sanitizer report, is not. */
    phase="random commands";
    {
        unsigned long tried=0,before=accepted;
        while(tried<150000ul){
            bb_command c;uint32_t r=rnd();
            memset(&c,0,sizeof c);
            c.type=(bb_command_type)(r%((unsigned)BB_CMD_SONG_POSITION+1u));
            c.target=(uint8_t)((r>>8)%5u);
            r=rnd();
            c.step=(uint8_t)((r&1u)?(r>>1)%66u:(r>>1)&255u);
            c.voice=(uint8_t)((r&0x100u)?(r>>9)%24u:(r>>9)&255u);
            r=rnd();
            c.value=(uint16_t)((r&3u)==0?r>>16:(r&3u)==1?(r>>16)%128u:(r&3u)==2?(r>>16)%4u:(r>>16)%400u);
            if(rnd()&1u){r=rnd();c.note.note=(uint8_t)(r&127u);c.note.gate=(uint8_t)((r>>8)&1u);
                c.note.accent=(uint8_t)((r>>9)&1u);c.note.slide=(uint8_t)((r>>10)&1u);}
            tried++;
            if(bb_command_push(&a.commands,&c))accepted++;else rejected++;
            if((tried&3u)==0)block(0);
            if((tried&1023u)==0){
                /* Put the machine back where it plays, so the run is sound and not a parked engine. */
                for(k=1;k<BB_MACHINES;k++)push(BB_CMD_DRUM_ENABLE,k,0,0,0);
                push(BB_CMD_DRUM_ENABLE,0,0,0,1);push(BB_CMD_DRUM_MUTE,0,0,0,0);push(BB_CMD_SYNTH_MUTE,0,0,0,0);
                push(BB_CMD_TRANSPORT,0,0,0,1);run(8,0);
            }
        }
        printf("PASS: %lu random commands, %lu accepted (%lu blocks, %lu of them parked)\n",
            tried,accepted-before,blocks,refused);
    }
    if(loudest>1.0 || a.output.faults){
        printf("FAIL: peak %.3f past full scale, or output-stage faults %lu\n",loudest,(unsigned long)a.output.faults);return 1;}
    printf("PASS: %lu blocks rendered, every sample a number, peak %.3f, output-stage faults %lu\n",
        blocks,loudest,(unsigned long)a.output.faults);
    return 0;
}
