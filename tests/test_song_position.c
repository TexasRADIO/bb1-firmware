/* 2.4: MIDI Song Position. A stopped machine sent to sixteenth P and continued plays exactly what a machine
 * started from the top plays from sixteenth P on: same steps, same spacing (to a sample: the reference carries a
 * fraction of a sample from its earlier steps, the continued one starts clean), with swing and uneven lengths. */
#include <stdio.h>
#include <string.h>
#include "bb_core.h"
#include "bb_control.h"
#include "bb_midi_compat.h"
#include "bb_phrase.h"
#include "bb_swing.h"
static int fails;
#define CHECK(c,...) do{if(!(c)){fails++;printf("FAIL: ");printf(__VA_ARGS__);printf("\n");}}while(0)
typedef struct{uint64_t frame;uint8_t machine,voice,step;}seen;
static seen log_a[4096],log_b[4096];static unsigned n_a,n_b;static seen *into;static unsigned *count;
static void hit(void *ctx,const bb_hit *e){(void)ctx;if(*count<4096){into[*count]=(seen){e->frame,e->machine,e->voice,e->step};(*count)++;}}
static void setup(bb_core *c,unsigned swing){
    bb_init(c,48000);bb_set_tempo(c,133);bb_set_swing(c,swing);
    c->drums[0].enabled=1;c->drums[0].length=16;c->drums[1].enabled=1;c->drums[1].length=12;
    for(unsigned s=0;s<16;s++){c->drums[0].steps[s].hits=(uint16_t)(1u<<(s%5));c->drums[1].steps[s].hits=(uint16_t)(1u<<(s%3));}
}
int main(void){
    static bb_core a,b;
    for(unsigned swing=50;swing<=66;swing+=16)for(unsigned p=0;p<200;p+=(p<40?1:37)){
        setup(&a,swing);setup(&b,swing);n_a=n_b=0;
        into=log_a;count=&n_a;bb_start(&a);
        while(a.ticks<p+40u)bb_process(&a,1,hit,NULL,NULL);
        into=log_b;count=&n_b;bb_seek(&b,p);b.running=1;
        while(b.ticks<p+40u)bb_process(&b,1,hit,NULL,NULL);
        /* the reference's hits from sixteenth p on: two machines, one hit a step each */
        unsigned first=2u*p;
        CHECK(n_a==first+n_b,"swing %u p %u: %u hits after the position, wanted %u",swing,p,n_b,n_a-first);
        for(unsigned i=0;i<n_b&&first+i<n_a;i++){
            seen *x=&log_a[first+i],*y=&log_b[i];
            if(x->machine!=y->machine||x->voice!=y->voice||x->step!=y->step||
               (long long)(x->frame-log_a[first].frame)-(long long)(y->frame-log_b[0].frame)>1||
               (long long)(x->frame-log_a[first].frame)-(long long)(y->frame-log_b[0].frame)<-1){
                CHECK(0,"swing %u p %u hit %u: machine %u/%u step %u/%u at %llu/%llu",swing,p,i,x->machine,y->machine,
                      x->step,y->step,(unsigned long long)(x->frame-log_a[first].frame),(unsigned long long)(y->frame-log_b[0].frame));break;}
        }
    }
    /* a running machine ignores the position */
    setup(&a,50);bb_start(&a);for(unsigned i=0;i<30000;i++)bb_process(&a,1,NULL,NULL,NULL);
    {uint32_t t=a.ticks;bb_seek(&a,99);CHECK(a.ticks==t,"a running machine was moved");}
    /* the MIDI side: F2 from the clock's source becomes the command; from elsewhere, or with transport off, not */
    {bb_midi_compat_state s;bb_midi_compat_settings c;bb_command out;bb_midi_compat_reset(&s);c=bb_midi_settings_default();
     c.clock_source=BB_KEY_USB;c.transport=1;
     uint32_t pkt=3u|0xf2u<<8|(uint32_t)(300u&127u)<<16|(uint32_t)(300u>>7)<<24;
     CHECK(bb_midi_compat_plan(&s,&c,pkt,BB_KEY_USB,0,&out)&&out.type==BB_CMD_SONG_POSITION&&out.value==300,"F2 300 from USB");
     CHECK(!bb_midi_compat_plan(&s,&c,pkt,BB_KEY_TRS,0,&out),"F2 from the other input is ignored");
     c.transport=0;CHECK(!bb_midi_compat_plan(&s,&c,pkt,BB_KEY_USB,0,&out),"F2 with transport off is ignored");
     c.transport=1;c.clock_source=BB_KEY_TRS;
     CHECK(bb_midi_compat_plan(&s,&c,pkt,BB_KEY_TRS,0,&out)&&out.value==300,"F2 300 from TRS");
     pkt=3u|0xf2u<<8|127u<<16|127u<<24;
     CHECK(bb_midi_compat_plan(&s,&c,pkt,BB_KEY_TRS,0,&out)&&out.value==16383,"F2 at its largest");}
    /* through the command queue: taken while stopped, held back behind a Stop, dropped while running */
    {static bb_commands q;bb_command c={0};setup(&a,50);memset(&q,0,sizeof q);
     c.type=BB_CMD_SONG_POSITION;c.value=21;
     CHECK(bb_command_push(&q,&c),"push while stopped");bb_apply_pending_live(&a,&q,NULL,NULL);
     CHECK(a.ticks==21&&a.drums[0].next==5&&a.drums[1].next==9&&!a.running,"stopped: at 21 (%u %u %u)",(unsigned)a.ticks,a.drums[0].next,a.drums[1].next);
     bb_command go={0};go.type=BB_CMD_TRANSPORT_RESUME;bb_command_push(&q,&go);bb_apply_pending_live(&a,&q,NULL,NULL);
     CHECK(a.running&&a.ticks==21,"Continue plays from 21");
     c.value=4;bb_command_push(&q,&c);bb_apply_pending_live(&a,&q,NULL,NULL);CHECK(a.ticks==21,"running: position ignored");
     bb_command stop={0};stop.type=BB_CMD_TRANSPORT;bb_command_push(&q,&stop);
     CHECK(!bb_command_push(&q,&c),"behind a Stop the position waits");
     bb_apply_pending_live(&a,&q,NULL,NULL);CHECK(!a.running&&bb_command_push(&q,&c),"once stopped it is taken");
     bb_apply_pending_live(&a,&q,NULL,NULL);CHECK(a.ticks==4,"and obeyed");
     c.value=16384;CHECK(!bb_command_push(&q,&c),"a position past 14 bits is refused");}
    /* a drum phrase on its own lattice (eighths, sixteenths, triplets): the cursor a position gives is the one
     * the phrase's own clock reaches when the machine's clock reaches that sixteenth */
    for(unsigned swing=50;swing<=75;swing+=5)for(unsigned k=1;k<=3;k++){
        uint32_t even=bb_swing_denominator(48000,swing,0),odd=bb_swing_denominator(48000,swing,1);
        uint32_t inc=133u*400u,pinc=133u*200u*k;
        uint32_t cphase=0,codd=0,pphase=0,psteps=0;unsigned tick=0;
        for(unsigned p=0;p<70;p++){
            /* run both clocks sample by sample until the machine's clock is at sixteenth p */
            while(tick<p){
                cphase+=inc;{uint32_t d=codd?odd:even;if(cphase>=d){cphase-=d;codd^=1;tick++;}}
                pphase+=pinc;{uint32_t d=(psteps&1u)?odd:even;if(pphase>=d){pphase-=d;psteps++;}}
            }
            uint32_t steps,phase=bb_phrase_seek_cursor(even,odd,k,p,&steps);
            /* the walked clocks are within a sample or two of the exact place; compare as one phase distance */
            int64_t pair=(int64_t)even+odd;
            int64_t want=(int64_t)(psteps/2u)*pair+((psteps&1u)?even:0)+pphase,got=(int64_t)(steps/2u)*pair+((steps&1u)?even:0)+phase;
            int64_t d=want-got;if(d<0)d=-d;
            CHECK(d<=3*(int64_t)pinc,"swing %u lattice %u position %u: step %u phase %u, walked step %u phase %u",swing,k,p,
                  (unsigned)steps,(unsigned)phase,(unsigned)psteps,(unsigned)pphase);
        }
    }
    if(!fails)printf("PASS: Song Position: the core, a phrase in eighths, sixteenths or triplets with swing, the MIDI plan, the command queue\n");
    return fails!=0;
}
