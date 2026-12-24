static void perform_fx(Word a,unsigned uid){
    static Word handle,manager;
    Word current=FIELD(Word,base,0x18509e8);
    if(!horn_pel || !current || current!=FIELD(Word,base,0x188a0d4) ||
       FIELD(Word,current,0)!=base+0x1731534)return;
    if(current!=manager){
        handle=call(0x3268d8,current,horn_pel,0,0);
        manager=current;
    }
    if(!handle || FIELD(Word,handle,4)>=FIELD(Word,current,0x5c))return;
    uint8_t storage[0x110] __attribute__((aligned(16)));
    Word request=(Word)(uintptr_t)storage, table=FIELD(Word,a,0);
    call(0x40b10,request,0,0,0);
    FIELD(Word,request,8)=2;
    FIELD(Word,request,0x1c)|=2;
    FIELD(Word,request,0xd0)=((Call)(uintptr_t)FIELD(Word,table,0x130))(a,0,0,0);
    typedef Word (*Spawn)(Word,Word,Word,Word,Word,Word);
    Word proof=((Spawn)(uintptr_t)FIELD(Word,table,0x138))(a,handle,2,uid,request,FIELD(Word,a,0x3310));
    call(0x40b50,request,0,0,0);
#ifdef HORN_TEST
    forge_log(1,"[horn-fx] %u %x",uid,proof);
#else
    (void)proof;
#endif
}
// The native player has separate 0xb8-byte hit work areas. Keep a wave
// independent of the physical hit and let GU own the collision and damage.
struct Strike { uint16_t slot, start, end; uint8_t power, stun, exhaust, row, gain; };
static const struct Strike strikes[]={
#include "hits.inc"
};
static struct {
    Word actor;
    unsigned slot;
    float frame;
    const struct Strike *hit[2];
    uint16_t id[2];
    bool counted[2];
} combat;

static void combat_tick(Word a,unsigned slot,float frame){
    if(a!=combat.actor){
        combat.actor=a;
        combat.slot=0;
        combat.hit[0]=combat.hit[1]=0;
    }
    if(!slot && !combat.slot)return;
    // GU keeps the contacted body on the hit work for multiple frames.
    for(unsigned i=0;i<2;i++){
        Word w=a+0x3020+i*0xb8;
        if(!combat.hit[i] || combat.counted[i] || FIELD(uint16_t,w,0x34)!=combat.id[i] ||
           !FIELD(Word,w,0xb0))continue;
        combat.counted[i]=true;
        charge_infernal(&music.state,combat.hit[i]->gain);
#ifdef HORN_TEST
        forge_log(1,"[gauge] id%u gain%u total%u burn%u",combat.id[i],combat.hit[i]->gain,music.state.gauge,music.state.burn);
#endif
    }
    float before=slot==combat.slot?combat.frame:-1.f;
    combat.frame=frame;
    // Early Infernal branches at 134, so carry the remaining white cue into 365.
    if(slot==MOT_151 && before<98 && frame>=98){music_play(false);perform_fx(a,510);}
    if((slot==MOT_152 && before<158 && frame>=158) ||
       (slot==MOT_365 && before<24 && frame>=24)){music_play(true);perform_fx(a,511);}
    if(slot==MOT_166 && before<86 && frame>=86 && commit_infernal(&music.state,TRIO)){
        perform_fx(a,512);
#ifdef HORN_TEST
        forge_log(1,"[gauge] activated");
#endif
    }
    // The three side finishes resume the same swing, including its hit ID.
    if(slot==MOT_146 || slot==MOT_147 || slot==MOT_148){
        slot=MOT_145;
        frame+=65.f;
    }
    const struct Strike *active[2]={0,0};
    for(unsigned i=0;i<sizeof strikes/sizeof strikes[0];i++){
        const struct Strike *h=strikes+i;
        if(h->slot==slot && frame>=h->start && frame<h->end)active[h->row==10]=h;
    }
    if(active[0] && combat.hit[0]!=active[0]){
        const struct Strike *first=strikes;
        while(first<active[0] && first->slot!=slot)first++;
        if(first==active[0])music_note(slot);
    }
    for(unsigned i=0;i<2;i++){
        Word work=a+0x3020+i*0xb8;
        const struct Strike *h=active[i];
        if(slot && combat.slot!=slot)FIELD(uint8_t,work,5)=0;
        if(combat.hit[i]==h)continue;
        if(combat.hit[i] && FIELD(uint16_t,work,0x34)==combat.id[i])FIELD(uint8_t,work,5)=0;
        combat.hit[i]=h;
        combat.counted[i]=false;
        if(!h)continue;
        float native=FIELD(float,a,0x4fc);
        FIELD(float,a,0x4fc)=0.f;
        // Native init retains the shape resource on the hit work itself.
        Word stock=FIELD(Word,a,0x319c);
        bool slam=slot==MOT_103 && h->start==83;
        bool swing=slot==MOT_168 || slot==MOT_169;
        if(slam || swing)FIELD(Word,a,0x319c)=slam?slam_hts:swing_hts;
        call(0x2b7240,a,i,h->row,0);
        if(slam || swing)FIELD(Word,a,0x319c)=stock;
        FIELD(float,a,0x4fc)=native;
        combat.id[i]=FIELD(uint16_t,work,0x34);
        // Trial set: physical power, stun and wave power. No changes to saved stats.
        unsigned power=h->power,stun=h->stun;
        if(music.state.burn)power=(power*120+50)/100;
        else if(!i && music.time[0])power=(power*110+50)/100;
        if(i && music.time[2])power=(power*120+50)/100;
        if(music.time[1])stun+=(stun+4)/5;
        FIELD(uint16_t,work,0x38)=power;
        FIELD(uint8_t,work,0x56)=stun;
        FIELD(uint8_t,work,0x59)=h->exhaust;
        if(i){
            perform_fx(a,116);
            FIELD(Word,work,0x30)|=0x08000000;
            FIELD(Word,work,0x48)&=~0x202f7u;
            FIELD(uint16_t,work,0x50)=0;
        }
        FIELD(float,work,0x5c)=0.f;
        FIELD(float,work,0x60)=h->end-frame;
        FIELD(uint8_t,work,5)=1;
#ifdef HORN_TEST
        forge_log(1,"[strike] %u f%u slot%u id%u mv%u",donors[slot],(unsigned)frame,i,combat.id[i],power);
#endif
    }
    combat.slot=slot;
}
#ifdef HORN_TEST
static void trace_contact(Word a){
    static unsigned t;
    Word manager=FIELD(Word,base,0x1851fe0);
    if(!manager)return;
    unsigned hp=0;
    for(unsigned i=0;i<10;i++){
        Word e=FIELD(Word,manager,0x1c+4*i);
        if(!e || FIELD(uint8_t,e,0x1054)!=FIELD(uint8_t,a,0x1054))continue;
        hp+=FIELD(Word,e,0x17b0);
        if(!(t%120))forge_log(1,"[mob] %u %x %d %d hp%d",i,e,(int)FIELD(float,e,0x40),(int)FIELD(float,e,0x48),FIELD(Word,e,0x17b0));
    }
    if(!(t++%120))forge_log(1,"[player] %d %d hp%u",(int)FIELD(float,a,0x40),(int)FIELD(float,a,0x48),hp);
    for(unsigned i=0;i<2;i++){
        Word w=a+0x3020+i*0xb8;
        if(combat.hit[i] && FIELD(Word,w,0xb0))forge_log(1,"[contact] %u %u %u %x hp%u",donors[combat.slot],i,combat.id[i],FIELD(Word,w,0xb0),hp);
    }
}
#endif
