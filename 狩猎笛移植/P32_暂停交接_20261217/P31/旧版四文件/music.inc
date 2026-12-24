#include "horn.h"

static struct {
    Word actor;
    HornState state;
    uint8_t notes[4], count;
    unsigned time[3], flash, swing_note;
    float self;
    bool visible;
} music;

static void music_update(Word a){
    if(a!=music.actor){
        music.actor=a;
        music.state=(HornState){0};
        music.count=music.flash=0;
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
    if(music.flash)music.flash--;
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
    music.flash=14;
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
    if(!music.visible)return;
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
        ImTextureData_Create(atlas,0,256,256);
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
#define LABEL(x,y,c,t) do { ImDrawList_AddText_FontPtr(d,0,16*s,HP((x)+1,(y)+1),0xff000000,t,0,0,0); \
    ImDrawList_AddText_FontPtr(d,0,16*s,HP(x,y),c,t,0,0,0); } while(0)
#define ICON(id,x,y,b,h,c) do { const unsigned char *r=sprites[id]; \
    ImDrawList_AddImage(d,ref,HP(x,y),HP((x)+(b),(y)+(h)), \
    ((HudPoint){(r[0]+.5f)/256,(r[1]+.5f)/256}),((HudPoint){(r[0]+r[2]-.5f)/256,(r[1]+r[3]-.5f)/256}),c); } while(0)
    const Word gold=0xff88eaff,white=0xffffffff;
    const unsigned small[]={12,10,11},large[]={5,4,3};
    const Word tint[]={0xffffbc80,0xff9090ff,0xff86fbc5};
    static const char *const titles[]={"自我强化","攻击强化","击晕强化","音波强化"};
    const Word dim=0xffb9b4aa,edge=0xff648eab,red=0xff6565ff;
    unsigned colors=music.state.colors;
    unsigned count=(colors&1)+((colors>>1)&1)+(colors>>2);
    const char *const steps[]={"三音 0/3","三音 1/3","三音 2/3","三音 X+R"};
    bool ready=music.state.infernal_ready;
    unsigned burn=music.state.burn;
    float gauge=burn?burn/1200.f:music.state.gauge/100.f;
    Word glow=burn?red:ready?gold:0xff559aff;
    BAR(106,62,445,36,0xf21c1814);
    BAR(106,62,180,36,0xff1c1814);
    BAR(106,62,445,1,edge);
    BAR(106,97,445,1,edge);
    ICON(0,110,66,30,28,white);
    ICON(1,140,66,64,28,white);
    ICON(2,204,66,35,28,white);
    for(unsigned i=0;i<music.count;i++){
        unsigned k=large[music.notes[i]>>1];
        float size=(i+1==music.count && music.flash)?33:28;
        float width=sprites[k][2]*size/42;
        ICON(k,126+i*26-width/2,79-size/2,width,size,white);
    }
    BAR(228,67,1,26,edge);
    LABEL(237,71,count==3?gold:white,steps[count]);
    for(unsigned i=0;i<3;i++){
        unsigned x=309+i*23,k=small[i];
        bool got=colors&(1u<<i);
        BAR(x,68,21,24,got?0xff40372f:0xff302a24);
        ICON(k,x+10-sprites[k][2]*.40f,69,sprites[k][2]*.8f,20,got?white:0x88999999);
        BAR(x,91,21,2,got?tint[i]:0xff625951);
    }
    BAR(384,67,1,26,edge);
    ICON(31,391,68,22,22,glow);
    LABEL(419,66,glow,burn?"气炎生效":ready?"气炎就绪":"气炎");
    char value[6];
    number(value,burn?(burn+59)/60:music.state.gauge,burn?'s':'%');
    LABEL(502,66,white,value);
    BAR(419,86,122,6,0xff564c42);
    BAR(419,86,122*gauge,6,glow);
    for(unsigned i=1;i<4;i++)BAR(419+30.5f*i,86,1,6,0xaa151515);
    for(unsigned i=0;i<4;i++){
        float y=104+i*23;
        unsigned ticks=i?music.time[i-1]:(unsigned)(music.self*10800.f+.5f);
        float fraction=i?ticks/3600.f:music.self;
        bool pending=i && (music.state.pending&(1u<<(i-1)));
        bool covered=i==1 && burn;
        Word color=covered?red:ticks?gold:pending?tint[i-1]:dim;
        BAR(245,y,183,22,0xdd1c1814);
        BAR(245,y,3,22,covered?red:ticks?gold:0xff574d40);
        if(!i){
            ICON(31,252,y+1,20,20,white);
            LABEL(282,y+2,white,"R");
        }else{
            unsigned k=small[i-1];
            ICON(k,252,y+1,sprites[k][2]*.74f,19,white);
            ICON(i==2?15:14,273,y+3,16,16,white);
            if(i==3)ICON(15,289,y+3,16,16,white);
        }
        LABEL(309,y+2,color,titles[i]);
        if(covered)LABEL(389,y+2,red,"气炎");
        else if(ticks){
            number(value,(ticks+59)/60,'s');
            LABEL(385,y+2,gold,value);
        }else LABEL(389,y+2,color,pending?"待奏":"--");
        if(ticks)BAR(308,y+20,116*fraction,1.5f,gold);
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
