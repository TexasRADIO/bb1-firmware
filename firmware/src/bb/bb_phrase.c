/* SPDX-License-Identifier: GPL-3.0-only */
#include "bb_phrase.h"
#include <string.h>
_Static_assert(BB_STEPS<=64,"Step packing needs revision");
_Static_assert(BB_PHRASE_VOICES<=32,"Voice packing needs revision");
#if BB_WITH_STEP_CONDITIONS
_Static_assert(sizeof(bb_phrase)==340,"Condition sidecar memory cost");
#else
_Static_assert(sizeof(bb_phrase)==292,"Packed ratchet metadata memory cost");
#endif
static int disjoint(const void *a,size_t n,const void *b,size_t m) {
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return a && b && x<=UINTPTR_MAX-n && y<=UINTPTR_MAX-m &&
        (x+n<=y || y+m<=x);
}
static int header(unsigned length,unsigned count,unsigned lattice,unsigned bars) {
    if(!length || length>BB_STEPS || count>BB_FACTORY_DRUM_EVENTS ||
       lattice>BB_FDL_TRIPLETS || bars>4)return 0;
    unsigned per=lattice==BB_FDL_SIXTEENTHS?16:lattice==BB_FDL_EIGHTHS?8:24;
    return !bars || length==bars*per;
}
int bb_phrase_pack(const bb_factory_drum_data *data,bb_phrase *out) {
    if(!disjoint(data,sizeof *data,out,sizeof *out) ||
       !header(data->length,data->count,data->lattice,data->bars))return 0;
    /* Validate before any destination write; no large stack staging copy. */
    for(unsigned i=0;i<data->count;i++) {
        const bb_factory_drum_event *e=&data->events[i];
        if(e->voice>=BB_PHRASE_VOICES || !e->step || e->step>data->length ||
           e->intensity>BB_FDI_UNACCENTED || e->modifiers>7)return 0;
    }
    memset(out,0,sizeof *out);
    out->length=data->length;out->count=data->count;
    out->lattice=data->lattice;out->bars=data->bars;
    for(unsigned i=0;i<data->count;i++) {
        const bb_factory_drum_event *e=&data->events[i];
        out->events[i]=(uint16_t)(e->voice|((e->step-1u)<<5)|
            (e->intensity<<11)|(e->modifiers<<13));
    }
    return 1;
}
int bb_phrase_read(const bb_phrase *p,unsigned i,bb_phrase_event *out) {
    if(!disjoint(p,sizeof *p,out,sizeof *out) ||
       !header(p->length,p->count,p->lattice,p->bars) || i>=p->count)return 0;
    unsigned word=p->events[i];
    bb_phrase_event e={(uint8_t)(word&31),(uint8_t)(((word>>5)&63)+1),
        (uint8_t)((word>>11)&3),(uint8_t)(word>>13)};
    if(e.voice>=BB_PHRASE_VOICES || e.step>p->length || e.intensity>BB_FDI_GHOST)return 0;
    *out=e;return 1;
}

unsigned bb_phrase_ratchet_count(const bb_phrase *p,unsigned ordinal){
    return p&&ordinal<p->count&&ordinal<BB_FACTORY_DRUM_EVENTS?
        1u+((p->ratchets[ordinal>>2]>>(2u*(ordinal&3u)))&3u):0u;
}
int bb_phrase_ratchets_valid(const bb_phrase *p){
    if(!p||!header(p->length,p->count,p->lattice,p->bars))return 0;
    for(unsigned i=0;i<BB_FACTORY_DRUM_EVENTS;i++){
        unsigned packed=(p->ratchets[i>>2]>>(2u*(i&3u)))&3u;
        if(i>=p->count){if(packed)return 0;continue;}
        unsigned voice=p->events[i]&31u;
        if((voice==BB_FDV_ACCENT||voice==BB_FDV_ACC)&&packed)return 0;
    }
    return 1;
}
int bb_phrase_ratchet_set(bb_phrase *p,unsigned voice,unsigned step,unsigned count){
    if(!bb_phrase_ratchets_valid(p)||voice>=BB_PHRASE_VOICES||
       voice==BB_FDV_ACCENT||voice==BB_FDV_ACC||step>=p->length||count<1u||count>4u)return 0;
    unsigned matches=0;
    for(unsigned i=0;i<p->count;i++){
        bb_phrase_event e;if(!bb_phrase_read(p,i,&e))return 0;
        matches+=e.voice==voice&&e.step==step+1u;
    }
    if(!matches)return 0;
    for(unsigned i=0;i<p->count;i++){
        unsigned word=p->events[i];
        if((word&31u)==voice&&((word>>5)&63u)==step){
            unsigned shift=2u*(i&3u);uint8_t mask=(uint8_t)(3u<<shift);
            p->ratchets[i>>2]=(uint8_t)((p->ratchets[i>>2]&~mask)|((count-1u)<<shift));
        }
    }
    return 1;
}

#if BB_WITH_STEP_CONDITIONS
static unsigned condition_raw(const bb_phrase *p,unsigned ordinal){
    unsigned bit=ordinal*3u,byte=bit>>3,shift=bit&7u;
    unsigned word=p->conditions[byte];
    if(shift>5u)word|=(unsigned)p->conditions[byte+1u]<<8;
    return (word>>shift)&7u;
}
static void condition_raw_set(bb_phrase *p,unsigned ordinal,unsigned condition){
    unsigned bit=ordinal*3u,byte=bit>>3,shift=bit&7u;
    unsigned word=p->conditions[byte];
    if(shift>5u)word|=(unsigned)p->conditions[byte+1u]<<8;
    word=(word&~(7u<<shift))|((condition&7u)<<shift);
    p->conditions[byte]=(uint8_t)word;
    if(shift>5u)p->conditions[byte+1u]=(uint8_t)(word>>8);
}
int bb_phrase_conditions_valid(const bb_phrase *p){
    if(!p||!header(p->length,p->count,p->lattice,p->bars))return 0;
    unsigned edits=0;
    for(unsigned i=0;i<BB_FACTORY_DRUM_EVENTS;i++){
        unsigned condition=condition_raw(p,i);
        if(i>=p->count){if(condition)return 0;continue;}
        if(condition>=BB_PC_COUNT)return 0;
        edits+=condition!=BB_PC_ALWAYS;
        bb_phrase_event event;if(!bb_phrase_read(p,i,&event))return 0;
        if((event.voice==BB_FDV_ACCENT||event.voice==BB_FDV_ACC)&&condition!=BB_PC_ALWAYS)return 0;
    }
    return edits<=BB_PHRASE_CONDITION_EDITS;
}
unsigned bb_phrase_condition_count(const bb_phrase *p){
    if(!bb_phrase_conditions_valid(p))return BB_PHRASE_CONDITION_EDITS+1u;
    unsigned count=0;for(unsigned i=0;i<p->count;i++)count+=condition_raw(p,i)!=BB_PC_ALWAYS;
    return count;
}
unsigned bb_phrase_condition(const bb_phrase *p,unsigned ordinal){
    return p&&ordinal<p->count&&ordinal<BB_FACTORY_DRUM_EVENTS&&
        bb_phrase_conditions_valid(p)?condition_raw(p,ordinal):BB_PC_COUNT;
}
unsigned bb_phrase_condition_prepared(const bb_phrase *p,unsigned ordinal){
    return p&&ordinal<p->count&&ordinal<BB_FACTORY_DRUM_EVENTS?
        condition_raw(p,ordinal):BB_PC_COUNT;
}
int bb_phrase_condition_set(bb_phrase *p,unsigned ordinal,unsigned condition){
    if(!bb_phrase_conditions_valid(p)||ordinal>=p->count||
       condition>=BB_PC_COUNT)return 0;
    unsigned voice=p->events[ordinal]&31u;
    if((voice==BB_FDV_ACCENT||voice==BB_FDV_ACC)&&condition!=BB_PC_ALWAYS)return 0;
    if(condition!=BB_PC_ALWAYS&&condition_raw(p,ordinal)==BB_PC_ALWAYS&&
       bb_phrase_condition_count(p)>=BB_PHRASE_CONDITION_EDITS)return 0;
    condition_raw_set(p,ordinal,condition);return 1;
}
int bb_phrase_condition_set_cell(bb_phrase *p,unsigned voice,unsigned step,unsigned condition){
    if(!bb_phrase_conditions_valid(p)||voice>=BB_PHRASE_VOICES||
       voice==BB_FDV_ACCENT||voice==BB_FDV_ACC||step>=p->length||condition>=BB_PC_COUNT)return 0;
    unsigned matches=0,old_nonzero=0;
    for(unsigned i=0;i<p->count;i++){
        bb_phrase_event event;if(!bb_phrase_read(p,i,&event))return 0;
        if(event.voice==voice&&event.step==step+1u){matches++;old_nonzero+=condition_raw(p,i)!=BB_PC_ALWAYS;}
    }
    if(!matches)return 0;
    unsigned edits=bb_phrase_condition_count(p);
    if(condition!=BB_PC_ALWAYS&&edits-old_nonzero+matches>BB_PHRASE_CONDITION_EDITS)return 0;
    for(unsigned i=0;i<p->count;i++){
        unsigned word=p->events[i];
        if((word&31u)==voice&&((word>>5)&63u)==step)condition_raw_set(p,i,condition);
    }
    return 1;
}
int bb_phrase_condition_play(unsigned condition,uint32_t loop,unsigned fill,unsigned salt){
    fill=!!fill;
    switch(condition){
    case BB_PC_ALWAYS:return 1;
    case BB_PC_FIRST:return loop==0;
    case BB_PC_EVERY_2:return (loop&1u)==1u;
    case BB_PC_EVERY_4:return (loop&3u)==3u;
    case BB_PC_FILL:return fill;
    case BB_PC_NOT_FILL:return !fill;
    case BB_PC_CHANCE:{uint32_t h=(loop+1u)*2654435761u+(salt+1u)*40503u;h^=h>>15;h*=2246822519u;return (int)((h>>13)&1u);}
    default:return 0;
    }
}
#endif

/* 2.4 step level. Quietest first, so a knob turned up gets louder. */
static const uint8_t level_intensity[BB_PL_COUNT]={BB_FDI_GHOST,BB_FDI_UNACCENTED,BB_FDI_ABSENT,BB_FDI_ACCENTED};
unsigned bb_phrase_level_of(unsigned intensity){
    for(unsigned i=0;i<BB_PL_COUNT;i++)if(level_intensity[i]==intensity)return i;
    return BB_PL_COUNT;
}
int bb_phrase_has_ghost(const bb_phrase *p){
    if(!p||p->count>BB_FACTORY_DRUM_EVENTS)return 0;
    for(unsigned i=0;i<p->count;i++)if(((p->events[i]>>11)&3u)==BB_FDI_GHOST)return 1;
    return 0;
}
int bb_phrase_level_cell(const bb_phrase *p,unsigned voice,unsigned step,unsigned *level){
    if(!p||!level||!header(p->length,p->count,p->lattice,p->bars)||voice>=BB_PHRASE_VOICES||step>=p->length)return 0;
    unsigned matches=0,first=BB_PL_COUNT,mixed=0;
    for(unsigned i=0;i<p->count;i++){
        unsigned word=p->events[i];
        if((word&31u)!=voice||((word>>5)&63u)!=step)continue;
        unsigned l=bb_phrase_level_of((word>>11)&3u);
        if(!matches++)first=l;else if(l!=first)mixed=1;
    }
    if(!matches)return 0;
    *level=first;return mixed?2:1;
}
int bb_phrase_level_set_cell(bb_phrase *p,unsigned voice,unsigned step,unsigned level){
    if(!p||!header(p->length,p->count,p->lattice,p->bars)||voice>=BB_PHRASE_VOICES||
       voice==BB_FDV_ACCENT||voice==BB_FDV_ACC||step>=p->length||level>=BB_PL_COUNT)return 0;
    unsigned matches=0;
    for(unsigned i=0;i<p->count;i++){
        unsigned word=p->events[i];
        if((word&31u)!=voice||((word>>5)&63u)!=step)continue;
        p->events[i]=(uint16_t)((word&~(3u<<11))|((unsigned)level_intensity[level]<<11));matches++;
    }
    return matches!=0;
}
