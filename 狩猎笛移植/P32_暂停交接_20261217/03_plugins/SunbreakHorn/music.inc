#include "horn.h"

static struct {
    Word actor;
    HornState state;
    uint8_t notes[4], count;
    unsigned time[3], swing_note;
    Word ink[3],tone[3];
    float self;
    bool visible;
} music;

// Reuse GU's own add-note event. The second argument is the plate mask.
static Call native_add_note;
static Word filter_note(Word tone,Word plates,Word c,Word d){
#ifdef HORN_TEST
    if(bound_actor)forge_log(1,"[score] stock %u plates%x",tone,plates);
#endif
    if(bound_actor && music.tone[0])return 0;
    return native_add_note(tone,plates,c,d);
}

static void read_tones(Word a){
    // Same player query as GU's cPlHorn note writer (vtable +0x15c).
    Word getter=FIELD(Word,FIELD(Word,a,0),0x15c);
    for(unsigned i=0;i<3;i++){
        Word tone=((Call)(uintptr_t)getter)(a,0x1b+i,0,0);
        if(!tone || tone>8){music.tone[0]=0;return;}
        music.tone[i]=tone;
        Word color=call(0x560f94,0,tone,0,0);
        music.ink[i]=color|0xff000000;
#ifdef HORN_TEST
        forge_log(1,"[score] tone%u=%u color%x",i,tone,color);
#endif
    }
}

static void music_update(Word a){
    if(a!=music.actor){
        music.actor=a;
        music.tone[0]=0;
        if(a)read_tones(a);
        music.state=(HornState){0};
        music.count=0;
        for(unsigned i=0;i<3;i++)music.time[i]=0;
    }
    static Word clock,elapsed,stopped;
    Word q=FIELD(Word,base,0x188ad90);
    if(!a || !q || FIELD(Word,q,0)!=base+0x1753b30){music.visible=false;return;}
    Word t=FIELD(Word,q,0x1c),e=FIELD(Word,q,0x24);
    stopped=t==clock && e==elapsed?stopped+1:0;
    clock=t;elapsed=e;
    if(stopped>=5){music.visible=false;return;}
    music.visible= (FIELD(uint8_t,a,DRAWN)&1) && !forge_graphics_isMenuOpen();

    music.self=FIELD(uint8_t,a,0x29dc)==2 && FIELD(float,a,0x2a70)>0.f?
        FIELD(float,a,0x29fc)/FIELD(float,a,0x2a70):0.f;
#ifdef HORN_TEST
    static unsigned tick;
    if(!(tick++%30))forge_log(1,"[self] %u %u %d %d",FIELD(uint8_t,a,0x29dc),(unsigned)FIELD(float,a,0x29fc),(int)FIELD(float,a,0x40),(int)FIELD(float,a,0x48));
#endif
    if(music.state.burn && !--music.state.burn){
#ifdef HORN_TEST
        forge_log(1,"[gauge] expired");
#endif
    }
    for(unsigned i=0;i<3;i++)if(music.time[i])music.time[i]--;
}

static void music_note(unsigned slot){
    unsigned note;
    switch(slot){
        case MOT_102:case MOT_105:case MOT_144:note=X_NOTE;break;
        case MOT_101:case MOT_143:case MOT_145:note=A_NOTE;break;
        case MOT_168:case MOT_169:note=music.swing_note;break;
        case MOT_103:case MOT_106:case MOT_149:case MOT_160:case MOT_161:case MOT_167:
        case MOT_352:case MOT_354:note=XA_NOTE;break;
        default:return;
    }
    if(music.count==4){
        for(unsigned i=0;i<3;i++)music.notes[i]=music.notes[i+1];
        music.count=3;
        music.state.pending=music.notes[0]|music.notes[1]|music.notes[2];
    }
    play_note(&music.state,ECHO,note);
    music.notes[music.count++]=note;
    if(music.tone[0])native_add_note(music.tone[note>>1],0,0,0);
#ifdef HORN_TEST
    forge_log(1,"[music] mot%u note%u count%u pending%u colors%u",donors[slot],note,music.count,music.state.pending,music.state.colors);
#endif
}
static void music_play(bool trio){
    unsigned mask=trio?commit_trio(&music.state):recital(&music.state);
    // Native GU self-improvement, slot zero. GU ticks and clears it on expiry.
    Word a=music.actor;
    float duration=FIELD(float,a,0x2a70);
    if(duration<10800.f)duration=10800.f;
    FIELD(uint8_t,a,0x29dc)=2;
    FIELD(float,a,0x29fc)=duration;
    FIELD(float,a,0x2a70)=duration;
    music.count=0;
    if(music.tone[0])call(0x666dec,0,0,0,0);
    for(unsigned i=0;i<3;i++)if(mask&(1u<<i))music.time[i]=3600;
#ifdef HORN_TEST
    forge_log(1,"[music] play%u mask%u colors%u",trio,mask,music.state.colors);
#endif
}

typedef struct {float x,y;} HudPoint;
extern Word igGetMainViewport(void);
extern Word igGetForegroundDrawList_Nil(void);
extern void ImDrawList_AddRectFilled(Word,HudPoint,HudPoint,Word,float,int);
extern void ImDrawList_AddText_FontPtr(Word,Word,float,HudPoint,Word,const char *,const char *,float,Word);
#include "horn_ui.h"
typedef struct { void *data; uint64_t id; } TextureRef;
extern void *ImTextureData_ImTextureData(void);
extern void ImTextureData_Create(void *,int,int,int);
extern unsigned char *ImTextureData_GetPixels(void *);
extern void ImTextureData_destroy(void *);
extern void igRegisterUserTexture(void *);
extern TextureRef ImTextureData_GetTexRef(void *);
extern void ImDrawList_AddImage(Word,TextureRef,HudPoint,HudPoint,HudPoint,HudPoint,Word);

static void number(char *out,unsigned n,char suffix){
    if(n>=100)*out++='0'+n/100;
    if(n>=10)*out++='0'+n/10%10;
    *out++='0'+n%10;
    *out++=suffix;
    *out=0;
}
EXPORT void forge_onImGuiFreeRender(void){
    if(!music.visible || !music.tone[0])return;
    Word vp=igGetMainViewport();
    if(!vp)return;
    Word d=igGetForegroundDrawList_Nil();
    float w=FIELD(float,vp,16),h=FIELD(float,vp,20);
    float s=w/1280.f<h/720.f?w/1280.f:h/720.f;
    if(!d || s<=0)return;
    static void *atlas;
    if(!atlas){
        atlas=ImTextureData_ImTextureData();
        if(!atlas)return;
        ImTextureData_Create(atlas,0,128,96);
        unsigned char *data=ImTextureData_GetPixels(atlas);
        if(!data){ImTextureData_destroy(atlas);atlas=0;return;}
        for(unsigned i=0;i<sizeof pixels;i++)data[i]=pixels[i];
        igRegisterUserTexture(atlas);
        return;
    }
    TextureRef ref=ImTextureData_GetTexRef(atlas);
    float ox=FIELD(float,vp,8)+(w-1280*s)*.5f,oy=FIELD(float,vp,12)+(h-720*s)*.5f;
#define HP(x,y) ((HudPoint){ox+(x)*s,oy+(y)*s})
#define BAR(x,y,b,h,c) ImDrawList_AddRectFilled(d,HP(x,y),HP((x)+(b),(y)+(h)),c,0,0)
#define LABEL(x,y,c,t) do { for(int k=-1;k<=1;k++) for(int l=-1;l<=1;l++)if(k||l) ImDrawList_AddText_FontPtr(d,0,16*s,HP((x)+k,(y)+l),0xeb000000,t,0,0,0); ImDrawList_AddText_FontPtr(d,0,16*s,HP(x,y),c,t,0,0,0); } while(0)
#define ICON(id,x,y,b,h,c) do { const unsigned char *r=sprites[id]; \
    ImDrawList_AddImage(d,ref,HP(x,y),HP((x)+(b),(y)+(h)), \
    ((HudPoint){(r[0]+.5f)/128,(r[1]+.5f)/96}),((HudPoint){(r[0]+r[2]-.5f)/128,(r[1]+r[3]-.5f)/96}),c); } while(0)
    const Word gold=0xff88eaff,white=0xffffffff,dim=0xffd6d6d6,red=0xff7065ff;
    static const char *const titles[]={"自我强化","攻击强化","击晕强化","音波强化"};
    unsigned colors=music.state.colors;
    unsigned count=(colors&1)+((colors>>1)&1)+(colors>>2);
    const char *const steps[]={"三音 0/3","三音 1/3","三音 2/3","三音 X+R"};
    bool ready=music.state.infernal_ready;
    unsigned burn=music.state.burn;
    float gauge=burn?burn/1200.f:music.state.gauge/100.f;
    Word glow=burn?red:ready?gold:0xff509aff;
    LABEL(280,73,count==3?gold:white,steps[count]);
    for(unsigned j=0;j<3;j++){
        int x=351+23*j;
        bool got=colors&(1u<<j);
        ICON(0,x,69,24,24,got?music.ink[j]:0x99505050);
        BAR(x+3,93,17,2,0xc0000000);
        if(got)BAR(x+4,93,15,1,music.ink[j]);
    }
    LABEL(435,60,ready||burn?glow:white,burn?"气炎生效":ready?"气炎就绪":"气炎");
    char value[6];
    number(value,burn?(burn+59)/60:music.state.gauge,burn?'s':'%');
    LABEL(515,60,white,value);
    BAR(438,82,106,7,0x99433122);
    BAR(438,82,106*gauge,7,glow);
    BAR(438,82,106*gauge,2,0x80ffffff);
    ICON(4,430,73,129,25,white);
    for(unsigned i=0;i<4;i++){
        float y=105+i*23;
        unsigned ticks=i?music.time[i-1]:(unsigned)(music.self*10800.f+.5f);
        float fraction=i?ticks/3600.f:music.self;
        bool pending=i && (music.state.pending&(1u<<(i-1)));
        bool covered=i==1 && burn;
        Word color=covered?red:ticks?gold:pending?white:dim;
        if(!i)ICON(3,279,y+1,19,19,white);
        else{
            ICON(0,245,y-2,24,24,music.ink[i-1]);
            ICON(i==2?2:1,271,y+1,19,19,white);
            if(i==3)ICON(2,289,y+1,19,19,white);
        }
        LABEL(313,y+2,color,titles[i]);
        if(covered)LABEL(393,y+2,red,"气炎");
        else if(ticks){
            number(value,(ticks+59)/60,'s');
            LABEL(390,y+2,gold,value);
        }else if(pending)LABEL(393,y+2,white,"待奏");
        if(ticks){
            BAR(312,y+20,117*fraction,3,0xff13100d);
            BAR(313,y+21,115*fraction,1,gold);
        }
    }
#undef ICON
#undef LABEL
#undef BAR
#undef HP
#ifdef HORN_TEST
    static bool once;
    if(!once){once=true;forge_log(1,"[music] hud %u x %u",(unsigned)w,(unsigned)h);}
#endif
}
