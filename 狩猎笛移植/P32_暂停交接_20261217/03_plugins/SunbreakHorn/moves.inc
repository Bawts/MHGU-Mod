typedef Word (__attribute__((pcs("aapcs-vfp"))) *PlayMotion)(Word,Word,Word,Word,float,float,float);
typedef struct { void *address; Word length; const void *data,*original; bool enabled; } MotionPatch;
extern MotionPatch forge_patch_create(void *, const void *, Word, Word);
extern void forge_patch_enable(MotionPatch *);
extern bool forge_graphics_isMenuOpen(void);
static Call stock_weapon;
enum { GROUP=0x2506, ACTION=0x250a, HELD=0x13fc, PRESS=0x1404, X=32,A=256,B=128,R=64,ZR=2048 };
static Word owner;
static uint16_t turn_origin;
static bool full_turn;
static unsigned swing_sync;
static void end_swing_sync(Word a){
    if(!swing_sync || owner!=a)return;
    if(FIELD(float,a,0x14b0)==.5f)FIELD(float,a,0x14b0)=1.f;
    if(FIELD(float,a,0x50c)==.5f)FIELD(float,a,0x50c)=1.f;
    swing_sync=0;
}
static unsigned move, queued, queued_held, evade_slot;
static void action(Word a, Word group, Word number){
    ((Call)(uintptr_t)(base+0x2ab670))(a,group,number,0);
}
static bool begin_clip(Word a, unsigned slot, float blend, float start){
    if (!slot || !donors[slot] || a!=bound_actor || FIELD(Word,a,MOTION_BANK)!=preview) return false;
    if (FIELD(uint16_t,a,GROUP)!=16 || FIELD(uint16_t,a,ACTION)!=1) action(a,16,1);
    if (FIELD(uint16_t,a,GROUP)!=16 || FIELD(uint16_t,a,ACTION)!=1) return false;
    PlayMotion play=(PlayMotion)(uintptr_t)FIELD(Word,FIELD(Word,a,0),0xc4);
    // MOT167 starts at the pose of MOT106 frame 70. Skip the already played lead-in.
    bool swing=slot==MOT_167 && move==MOT_106;
    if(swing){
        start=(unsigned)FIELD(float,a,MOTION_FRAME)-70;
        blend=4.f;
    }
    if(slot==MOT_151)blend=16.f;
    play(a,0,5000+slot,0x81,blend,start,swing?.5f:1.f);
    if (FIELD(uint16_t,a,MOTION)!=0x500+slot) return false;
    swing_sync=swing?(unsigned)start*2:0;
    if(swing)FIELD(float,a,0x14b0)=.5f;
    full_turn=start==0 && (slot==MOT_160 || slot==MOT_161);
    if(full_turn)turn_origin=FIELD(uint16_t,a,0xfec);
    owner=a; move=slot; queued=0;
    return true;
}
static bool owns_clip(Word a){
    return a==bound_actor && owner==a && move && FIELD(Word,a,MOTION_BANK)==preview &&
        FIELD(uint16_t,a,GROUP)==16 &&
        FIELD(uint16_t,a,MOTION)==0x500+move;
}
static void finish_clip(Word a){
    owner=0; move=queued=0;
    action(a,1,0);
}
static void update_clip(Word a);
static Word horn_weapon(Word a,Word b,Word c,Word d){
    if(owns_clip(a)){update_clip(a);return 0;}
    if(owner==a){end_swing_sync(a);move=queued=0;owner=0;}
    return stock_weapon(a,b,c,d);
}
static Word __attribute__((pcs("aapcs-vfp"))) bind_motion(
    Word a, Word layer, Word id, Word flags, float blend, float start, float speed){
    bool active=a && a==bound_actor && !layer && FIELD(Word,a,MOTION_BANK)==preview;
    // Carry the roll pose into locomotion without delaying player control.
    if(active && id==5004 && (FIELD(uint8_t,a,DRAWN)&1)){
        unsigned from=FIELD(uint16_t,a,MOTION)-0x500u;
        if((from==MOT_10 || from==MOT_11 || from==MOT_12 ||
            from==MOT_13 || from==MOT_14) && blend<18.f)blend=18.f;
    }
    if(active && blend>0.f && (id==5004 || id==5106))flags|=0x81;
    if(active && (id==5011 || id==5012 || id==5013) && (FIELD(uint8_t,a,DRAWN)&1)){
        if(evade_slot)id=5000+evade_slot;
        evade_slot=0;
        flags|=0x81;
        if(blend<8.f)blend=8.f;
    }
    return ((PlayMotion)(uintptr_t)(base+0x2a1d8c))(a,layer,id,flags,blend,start,speed);
}
extern void forge_patch_disable(MotionPatch *);
extern void forge_patch_destroy(MotionPatch *);
static bool install_moves(void){
    Word vt=base+HORN_VTABLE;
    if(FIELD(Word,vt,0x320)!=base+0x2b8178 || FIELD(Word,vt,0xc4)!=base+0x2a1d8c ||
       FIELD(Word,vt,0x2f8)!=base+0x2ab670) return false;
    stock_weapon=(Call)(uintptr_t)(base+0x2b8178);
    static const unsigned offsets[]={0x320,0xc4};
    static void *detours[]={horn_weapon,bind_motion};
    static MotionPatch patches[2];
    for(unsigned i=0;i<2;i++){
        Word addr=vt+offsets[i];
        patches[i]=forge_patch_create((void *)(uintptr_t)addr,&detours[i],4,0);
        if(patches[i].address)forge_patch_enable(&patches[i]);
        if(FIELD(Word,addr,0)==(Word)(uintptr_t)detours[i])continue;
        for(unsigned j=0;j<=i;j++)if(patches[j].address){
            forge_patch_disable(&patches[j]);
            forge_patch_destroy(&patches[j]);
        }
        return false;
    }
    return true;
}
#ifdef HORN_TEST
static void trace_horn(Word a) {
    static unsigned prev, tick;
    unsigned id=FIELD(uint16_t,a,MOTION);
    float f=FIELD(float,a,MOTION_FRAME);
    unsigned group=FIELD(uint8_t,a,0x2506), action=FIELD(uint8_t,a,0x250a);
    if(id!=prev || FIELD(Word,a,0x1404) || ((id>=0x502 || move) && !(tick%2)))
        forge_log(1,"[hh] %u %x %u %u %u %x %x %d %d %u %u",tick,id,(unsigned)(f*100),group,action,FIELD(Word,a,0x13fc),FIELD(Word,a,0x1404),(int)FIELD(float,a,0x40),(int)FIELD(float,a,0x48),mount.object?mount.parent:0,(unsigned)(FIELD(float,a,0x510)*1000));
    prev=id;
    tick++;
}
#endif
#include "music.inc"
// Commands are in the 60 Hz motion timeline, including the incoming start offset.
struct Window {
    uint8_t from, cmd;
    uint16_t target;
    uint8_t open, close, pre, start, blend, first, second, third;
};
struct Link { uint8_t from, to, start; };
#include "windows.h"

static bool matches(unsigned cmd, unsigned keys, bool stick){
    switch(cmd){
        case 24:return keys&B;
        case 0:case 8:return keys==R;
        case 6:return keys==(R|X);
        case 137:return stick && keys==(X|A);
        case 138:return stick && keys==A;
        case 139:return stick && keys==X;
        case 141:return !stick && keys==(X|A);
        case 142:return !stick && keys==A;
        case 143:return !stick && keys==X;
        case 1:return keys==A;
        case 2:return keys==X;
        case 4:return keys==(X|A);
        default:return false;
    }
}
static unsigned destination(const struct Window *w, unsigned held){
    bool right=held&0x80000, left=held&0x40000;
    switch(w->target){
        case 268:case 3987:return (held&ZR)?w->second:w->first;
        case 293:case 4018:return left?w->second:w->first;
        case 4015:return left?w->third:right?w->second:w->first;
        default:return right && w->second?w->second:w->first;
    }
}
static bool dispatch(Word a,unsigned slot,float f){
    unsigned press=FIELD(Word,a,PRESS);
    unsigned held=FIELD(Word,a,HELD)|press;
    unsigned keys=(press&B)?B:held&(X|A|R);
    bool stick=FIELD(uint16_t,a,0x1410)>=50;
    if((press&(X|A|R|B)) && !forge_graphics_isMenuOpen()){
        for(unsigned i=0;i<sizeof windows/sizeof windows[0];i++){
            const struct Window *w=windows+i;
            if(w->from!=slot || f+w->pre<w->open || (w->close && f>w->close))continue;
            if(!matches(w->cmd,keys,stick))continue;
            // Use the MR double swing switch skill for repeated X/A.
            if((slot==MOT_101 && w->target==270) || (slot==MOT_102 && w->target==272))continue;
            if(!queued || keys==B || w->open<windows[queued-1].open){
                queued=i+1;
                queued_held=held;
            }
            break;
        }
    }
    if(!queued)return false;
    const struct Window *w=windows+queued-1;
    if(w->from!=slot || (w->close && f>w->close)){queued=0;return false;}
    if(f<w->open)return false;
    queued=0;
    unsigned next=destination(w,queued_held);
    if((next==MOT_365 || next==MOT_166) && !music.state.infernal_ready)return false;
    if(next==MOT_168 || next==MOT_169)music.swing_note=w->cmd==1?A_NOTE:X_NOTE;
#ifdef HORN_TEST
    forge_log(1,"[window] %u %u %u %u %u %u",donors[slot],(unsigned)f,w->cmd,w->open,w->close,donors[next]);
#endif
    if(next==MOT_152 && !music.state.trio_ready)next=MOT_151;
    if(next)return begin_clip(a,next,w->blend,w->start);
    if(!(FIELD(float,a,0x13e0)>0.f))return false;
    owner=0;move=0;
    evade_slot=(queued_held&0x20000)?MOT_13:(queued_held&0x40000)?MOT_11:(queued_held&0x80000)?MOT_12:0;
    action(a,1,6);
    if(FIELD(uint16_t,a,GROUP)!=1 || FIELD(uint16_t,a,ACTION)!=6)evade_slot=0;
    return true;
}
static void update_clip(Word a){
    float f=FIELD(float,a,MOTION_FRAME);
    // GU applies the player rate on the next tick, so release it one half-frame early.
    if(swing_sync && f+.5f>=swing_sync)end_swing_sync(a);
    if(full_turn && (move==MOT_160 || move==MOT_161) && f>=0.f){
        const uint16_t *turn=move==MOT_160?turn_160:turn_161;
        uint16_t heading=turn_origin+turn[f<48.f?(unsigned)f:48];
        FIELD(uint16_t,a,0xfec)=heading;
        FIELD(uint16_t,a,0x14a0)=heading;
        if(f>=48.f)full_turn=false;
    }
    if(dispatch(a,move,f))return;
    if(f<ends[move] && !(FIELD(uint8_t,a,MOTION+2)&4))return;
    for(unsigned i=0;i<sizeof links/sizeof links[0];i++){
        const struct Link *l=links+i;
        if(l->from==move && begin_clip(a,l->to,0,l->start))return;
    }
    if(move==MOT_145){
        unsigned dir=FIELD(Word,a,HELD);
        if(begin_clip(a,(dir&0x40000)?MOT_147:(dir&0x80000)?MOT_148:MOT_146,10,0))return;
    }
    finish_clip(a);
}
#include "combat.inc"
static void horn_tick(Word a){
#ifdef HORN_TEST
    trace_horn(a);
    trace_contact(a);
#endif
    if(owns_clip(a))return;
    end_swing_sync(a);
    static unsigned roll;
    unsigned g=FIELD(uint16_t,a,GROUP),slot=FIELD(uint16_t,a,MOTION)-0x500u;
    float f=FIELD(float,a,MOTION_FRAME);
    owner=0;move=0;
    bool rolling=g==1 && FIELD(uint16_t,a,ACTION)==6;
    if(!rolling)evade_slot=0;
    if(!rolling || roll!=slot || f<1.f)queued=0;
    roll=rolling?slot:0;
    if(slot>=256 || FIELD(uint8_t,a,0x2505) || !(FIELD(uint8_t,a,DRAWN)&1))return;
    if(rolling){
        // Horn v43: forward roll can branch into its moving recovery at 40-46.
        bool stick=FIELD(uint16_t,a,0x1410)>=50 && !forge_graphics_isMenuOpen();
        if(slot==MOT_14){
            if(dispatch(a,MOT_10,f+40.f))return;
            if(f>=20.f)action(a,stick?2:1,0);
            return;
        }
        if(dispatch(a,slot,f) || queued || !stick)return;
        if(slot==MOT_10 && f>=40.f && f<=46.f){
            PlayMotion play=(PlayMotion)(uintptr_t)FIELD(Word,FIELD(Word,a,0),0xc4);
            play(a,0,5000+MOT_14,0x81,0.f,f-40.f,1.f);
        }else if((slot==MOT_10 && f>=60.f) ||
                 ((slot==MOT_11 || slot==MOT_12) && f>=42.f) ||
                 (slot==MOT_13 && f>=72.f)){
            action(a,2,0);
        }
        return;
    }
    if(g!=16)return;
    unsigned held=FIELD(Word,a,HELD);
    if(f<2.f){
        if(slot==103 && (held&ZR)){begin_clip(a,MOT_149,10,0);return;}
        if(slot==145){begin_clip(a,MOT_145,10,0);return;}
        if(slot==111){begin_clip(a,(held&X) && music.state.trio_ready?MOT_152:MOT_151,10,0);return;}
    }
    if(slot>=101 && slot<=107 && donors[slot]){
        owner=a;move=slot;
    }
}
