// Private GU request bank, using Rise CB's positioned action sound interface.
static Word horn_audio;
static void load_horn_audio(void){
    static Word bank;
    if(horn_audio)return;
    if(!bank){
        Word manager=FIELD(Word,base,RESOURCE_MANAGER);
        if(!manager)return;
        typedef Word (*Load)(Word,Word,const char *,unsigned);
        Load load=(Load)(uintptr_t)FIELD(Word,FIELD(Word,manager,0),0x30);
        bank=load(manager,base+ARC_TYPE,"arc/forge/rise_horn_audio",1);
    }
    if(!bank || (FIELD(uint8_t,bank,0x50)&0x51)!=1)return;
    Word objects=FIELD(Word,bank,0x64);
    if(!objects)return;
    for(unsigned i=0;i<FIELD(Word,bank,0x68);i++){
        Word obj=FIELD(Word,objects,i*4);
        if(obj && FIELD(Word,obj,0)==base+0x1794210 && (FIELD(uint8_t,obj,0x50)&0x51)==1){
            horn_audio=obj;
            forge_log(1,"[rise-horn] audio ready: %u requests",FIELD(Word,obj,0x68));
            return;
        }
    }
}

static const struct HornCue { uint16_t mot,frame; uint8_t first,count; } cues[]={
#include "audio.h"
};
static void audio_tick(Word a,unsigned slot,float frame){
    static Word actor;
    static unsigned previous,cursor;
    static float last;
    static uint8_t variant[16];
    if(!slot){previous=0;return;}
    unsigned mot=donors[slot];
    if(actor!=a || previous!=slot || frame<last){
        actor=a;
        previous=slot;
        cursor=0;
        // Skip cues before an inherited entry frame. 365 joins 166 two frames after its spin cue.
        float start=mot==166 && frame>=57 && frame<60?55.f:frame-1.f;
        while(cursor<sizeof cues/sizeof cues[0] && (cues[cursor].mot<mot ||
              (cues[cursor].mot==mot && cues[cursor].frame<start)))cursor++;
    }
    last=frame;
    while(cursor<sizeof cues/sizeof cues[0] && cues[cursor].mot==mot && cues[cursor].frame<=frame){
        const struct HornCue *cue=cues+cursor++;
        Word manager=FIELD(Word,base,0x1896f5c);
        // A zero variant count selects the equipped GU instrument's SRQR.
        Word bank=cue->count?horn_audio:FIELD(Word,a,0x1294);
        if(!manager || !bank || FIELD(Word,bank,0)!=base+0x1794210 ||
           (FIELD(uint8_t,bank,0x50)&0x51)!=1 || cue->first>=FIELD(Word,bank,0x68))continue;
        unsigned request=cue->first;
        if(cue->count)request+=variant[cue->first]++%cue->count;
#ifdef HORN_TEST
        else forge_log(1,"[inst] %s mot%u f%u request%u",(char*)(uintptr_t)(bank+8),mot, cue->frame,request);
#endif
        float pos[4]={FIELD(float,a,0x40),FIELD(float,a,0x44)+80.f,FIELD(float,a,0x48),0.f};
        typedef void (*Play)(Word,unsigned,Word,unsigned,Word,const float *,Word);
        ((Play)(uintptr_t)(base+0x4ee980))(manager,FIELD(uint8_t,a,0x111a)?13:12,bank,request,a,pos,a);
    }
}
