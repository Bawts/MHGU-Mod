// MHGU 1.4.0 / Forge PC. Camp travel, no inventory, quest or save writes.
#include <stdint.h>
#include <stdbool.h>
typedef uint32_t U;
typedef uint8_t B;
typedef struct { uint16_t major,minor,patch; char name[64]; } Init;
typedef struct { void *target,*detour,*original,*context; void **cell; bool ctx; } Hook;
typedef struct { float x,y,z,w; } XYZ;
typedef struct { XYZ at; U yaw; } Point;
typedef struct { float x,y; } XY;
typedef U (*Place)(U,XYZ*,U,U);
typedef U (*Exit)(U);
#define API __attribute__((visibility("default")))
extern U forge_mem_getMainTextAddr(void);
extern Hook forge_hook_create(void*,void*,void**);
extern void forge_log(int,const char*,...);
extern bool forge_input_getKeyPressed(char*,U);
extern bool forge_graphics_isMenuOpen(void);
extern U igImFileOpen(const char*,const char*);
extern uint64_t igImFileGetSize(U);
extern uint64_t igImFileWrite(const void*,uint64_t,uint64_t,U);
extern bool igImFileClose(U);
extern int igImFormatString(char*,U,const char*,...);
extern U igGetForegroundDrawList_Nil(void);
extern U igGetIO_Nil(void);

extern void ImDrawList_AddText_Vec2(U,XY,U,const char*,const char*);
#define LOG(...) forge_log(1,"[camp] " __VA_ARGS__)
#ifndef MOCK
#define F(t,p,o) (*(t*)(uintptr_t)((p)+(o)))
#endif
#define R(p,o) F(U,p,o)
#define BYTE(p,o) F(B,p,o)
#define SHORT(p,o) F(uint16_t,p,o)
#define REAL(p,o) F(float,p,o)
typedef struct { B count,zone[3]; XY anchor[3]; Point point[3]; } Field;
#include "points.h"
typedef struct { XYZ center; U bytes,sig[3]; } Room;
#include "rooms.h"
static U base;
static Exit checkExit;
static Place place;
static bool installed,ready,areaReady;
static const U colors[]={0x78df64,0xffff00,0xd661ff}; // ABGR
typedef struct { U player,area,stage,manager; B zone; } World;
static World world;
static struct {
    U owner,stage,quest;
    const Field *field;
    B camp,from,to,choice;
    bool waiting,leaving,redirect,inside,mesh;
    struct { U ptr; Point point; float radius; } saved[3];
    unsigned ticks;
} trip;
static struct { int notice; B color; const char *msg; } ui;

static bool valid(U p){ return p>=0x08000000u && p<0xa8000000u && !(p&3); }
static U zoneData(U st,U i){return R(st,904+4*i);}
static const Field *fieldOf(World w){
    U id=BYTE(w.area,72);
    if(id>=25||!fields[id].count)return 0;
    U a=zoneData(w.stage,0);
    XYZ spawn=fields[id].point[0].at;
    return valid(a)&&REAL(a,128)==spawn.x&&REAL(a,136)==spawn.z?&fields[id]:0;
}
static bool sameQuest(World w){
    return trip.field&&fieldOf(w)==trip.field&&R(R(base,0x188ad90),224)==trip.quest;
}
// Stage archive path is an MtString (refcount, length, bytes). The archive
// changes, but its internal stage keys still match the original map and time.
typedef U (*StageName)(U,U*,U,U,U);
static StageName nativeName;
static U stageName(U mgr,U *out,U kind,U map,U area){
    U ok=nativeName(mgr,out,kind,map,area);
    if(!ok||!trip.waiting||trip.leaving||!trip.choice||trip.to||area||map>=25||
       trip.field!=&fields[map]||!rooms[map].bytes||!out||!valid(*out))return ok;
    U str=*out,len=R(str,4);
    LOG("stage path kind=%u map=%u len=%u refs=%u",kind,map,len,R(str,0));
    if(len<14||len>128||R(str,0)!=1)return ok;
    U p=str+8+len-14;
    static const char pattern[]="stage\\m00d\\a00";
    for(U i=0;i<14;i++){
        B ch=BYTE(p,i);
        if((i==5||i==10)&&ch=='/')continue;
        if(i==7&&ch=='0'+map/10)continue;
        if(i==8&&ch=='0'+map%10)continue;
        if(i==9&&ch=='n'&&map<=4)continue;
        if(i==7||i==8||ch!=pattern[i])return ok;
    }
    BYTE(p,11)='c';
    trip.redirect=true;
    LOG("cave archive map=%u time=%c kind=%u",map,BYTE(p,9),kind);
    return ok;
}
// SIS cylinder list is distinct from the native exit list at +184.
// Keep the original records for the duration of this visit only.
// GU 0x31aee8 copies SIS into 128-byte interaction records on area load.
// Match only live area-zero fixtures still at their previous position.
static U syncFixture(U i,U src,XYZ before){
    U mgr=R(base,0x1889ec0);
    if(!valid(mgr)||!valid(R(mgr,36)))return 0;
    static const U type[]={7,5,9};
    for(U j=0;j<128;j++){
        U p=R(mgr,36)+128*j;
        if(!(BYTE(p,112)&1)||BYTE(p,85)||R(p,96)!=4||R(p,100)!=type[i])continue;
        if(REAL(p,4)!=before.x||REAL(p,8)!=before.y||REAL(p,12)!=before.z)continue;
        REAL(p,4)=REAL(src,16);REAL(p,8)=REAL(src,20);REAL(p,12)=REAL(src,24);
        R(p,36)=SHORT(src,34);REAL(p,68)=REAL(src,36);
        return 1u<<i;
    }
    return 0;
}
static void fixtures(U stage,bool enter){
    U sis=zoneData(stage,0);
    if(!valid(sis))return;
    U count=R(sis,164),list=R(sis,176);
    if(count<3||count>8||!valid(list))return;
    U slot[3]={0};
    for(U i=0;i<count;i++){
        U p=R(list,i*4);
        if(!valid(p)||R(p,0)!=base+0x176a60c)return;
        U type=SHORT(p,32);
        if(type<3)slot[type]=p;
    }
    for(U i=0;i<3;i++){
        if(!slot[i])return;
        if(enter&&(!(REAL(slot[i],36)>=120&&REAL(slot[i],36)<=300)||!(REAL(slot[i],40)>=150&&REAL(slot[i],40)<=300)))return;
        if(!enter&&slot[i]!=trip.saved[i].ptr)return;
    }
    XYZ c=rooms[trip.field-fields].center;
    U mask=0;
    for(U i=0;i<3;i++){
        U p=slot[i];
        XYZ before=F(XYZ,p,16);
        if(enter){
            trip.saved[i].ptr=p;trip.saved[i].radius=REAL(p,36);
            // GU's resting pose extends about 300 units from its sleep origin.
            REAL(p,36)=i?182.f:80.f;
            trip.saved[i].point=(Point){{REAL(p,16),REAL(p,20),REAL(p,24),0},SHORT(p,34)};
            REAL(p,16)=c.x-(i==1?230.f:0.f);
            REAL(p,20)=c.y-(i==2?5000.f:0.f);
            REAL(p,24)=c.z+(i==1?-255.f:i==0?106.f:208.f);
            SHORT(p,34)=0;
        }else{
            Point old=trip.saved[i].point;
            REAL(p,16)=old.at.x;REAL(p,20)=old.at.y;REAL(p,24)=old.at.z;
            SHORT(p,34)=old.yaw;REAL(p,36)=trip.saved[i].radius;
            trip.saved[i].ptr=0;
        }
        mask|=syncFixture(i,p,before);
    }
    LOG("cave fixtures active=%u interactions=%x",enter,mask);
}
static void closeRoom(U stage){
    if(trip.saved[0].ptr&&R(base,0x18977a0)==stage&&valid(stage))fixtures(stage,false);
    trip.inside=false;
}
static void toast(const char *s){ui.msg=s;ui.notice=110;LOG("%s",s);}
static void closePicker(void);
static void reset(void){
    closePicker();
    if(trip.inside)closeRoom(trip.stage);
    trip=(__typeof__(trip)){0};
    ui.notice=0;
}
#ifndef MOCK
static bool active(U area,U quest){
    return ((U(*)(U))(uintptr_t)(base+0x3f8634))(area)==1 &&
        !((U(*)(U,U,U))(uintptr_t)(base+0x3a5ed0))(quest,5,1);
}
#endif
static bool readWorld(World *w){
    U a=R(base,0x188ca48),s=R(base,0x18977a0),q=R(base,0x188ad90);
    U m=R(base,0x1885b58),n=R(base,0x18843f0);
    if(!valid(a)||!valid(s)||!valid(q)||!valid(m)||!valid(n)||R(q,0)!=base+0x1753b30 ||
       BYTE(n,1598)||BYTE(m,40028)>1||BYTE(q,85)>12||!active(a,q))return false;
    U slot=R(a,48);
    if(slot>3)return false;
    U p=R(m,28+4*slot);
    if(!valid(p))return false;
    for(U i=0;i<4;i++)if(i!=slot && valid(R(m,28+4*i)))return false;
    *w=(World){p,a,s,m,BYTE(p,0x1054)};
    return true;
}
static bool stable(World w){
    U pending=BYTE(w.area,74);
    return trip.field&&w.zone<trip.field->count && w.zone==BYTE(w.area,73) &&
        (pending==255||pending==w.zone)&&!(R(w.stage,420)&14);
}
static bool monster(World w){
    U mgr=R(base,0x1851fe0);
    if(!valid(mgr))return true;
    for(U i=0;i<10;i++){
        U e=R(mgr,28+4*i);
        if(valid(e)&&BYTE(e,0x1054)==w.zone&&F(int32_t,e,0x17b0)>0&&R(e,0x17b4)>100&&
           BYTE(e,0x15ea)&&(BYTE(e,13)==0x44||BYTE(e,13)==0x4c))return true;
    }
    return false;
}
static Point position(U p){
    return (Point){{REAL(p,64),REAL(p,68),REAL(p,72),0},SHORT(p,0xfec)};
}
static void trace(const char *tag,World w){
    Point p=position(w.player);
    LOG("%s map=%u zone=%u mgr=%u>%u flags=%x action=%u/%u xyz=%d,%d,%d yaw=%u camp=%u",
      tag,BYTE(w.area,72),w.zone,BYTE(w.area,73),BYTE(w.area,74),R(w.stage,420),
      SHORT(w.player,0x2506),SHORT(w.player,0x250a),(int)p.at.x,(int)p.at.y,(int)p.at.z,p.yaw,trip.camp);
}
static bool walking(U p){
    U act=SHORT(p,0x250a);
    return F(int16_t,p,0x13d6)>0 && SHORT(p,0x2506)==1 && (act==0||act==1||act==9);
}
static void arm(World w,B dest,B camp,bool out){
    if(trip.inside)closeRoom(w.stage);
    trip.redirect=false;trip.mesh=false;
    trip.waiting=true;trip.from=w.zone;trip.to=dest;trip.choice=camp;trip.leaving=out;trip.ticks=0;
    BYTE(w.area,74)=dest;
    BYTE(w.area,81)=0;
    R(w.stage,420)|=2;
    LOG("request %u -> %u camp=%u exit=%u",w.zone,dest,camp,out);
}
static B exitZone(B i){
    return trip.field->zone[i];
}
// Also run between native exit checks, including rolls and sprint actions.
static U roomStep(World w){
    if(!trip.inside||trip.waiting||!trip.camp||w.zone||!stable(w)||F(int16_t,w.player,0x13d6)<=0)return 0;
    XYZ c=rooms[trip.field-fields].center;
    float x=REAL(w.player,64)-c.x,z=REAL(w.player,72)-c.z;
    // The arch is at -456, the tunnel lining starts at -495.
    if(z<-267&&x>-111&&x<111){
        if(x<-80)x=-80;
        if(x>80)x=80;
        REAL(w.player,64)=c.x+x;
        if(z>-525)return 0;
        B dest=exitZone(trip.camp);
        if(valid(zoneData(w.stage,dest))){arm(w,dest,trip.camp,true);return 1;}
    }
    float d=x*x+z*z;
    if(d>285.f*285.f){
        float scale=285.f/__builtin_sqrtf(d);
        x*=scale;z*=scale;
    }
    if(z>163)z=163;
    if(x+z<-340){float h=(-340-x-z)*.5f;x+=h;z+=h;}
    if(x-z>316){float h=(x-z-316)*.5f;x-=h;z+=h;}
    if(trip.field==&fields[12]){
        float left=-91.f-(z>-220.f?.16f*(z+220.f):0.f);
        if(x<left)x=left;
    }
    REAL(w.player,64)=c.x+x;REAL(w.player,72)=c.z+z;
    return 0;
}
static U (*nativeView)(U,U,U,U);
static bool clearEye(float x,float y,float z){
    if(z<-255&&z>-730&&x>-93&&x<93&&y>85&&y<205)return true;
    return x*x+z*z<335*335 && y>70 && y<280 &&
        (y>210||x+z>-342) && (y>140||x-z<330) && (y>125||z<190);
}
static U roomView(U out,U eye,U at,U up){
    if(!trip.inside||trip.waiting||!valid(eye)||eye<0x08000040u||
       at!=eye+32||up!=eye+16||R(eye-64,0)!=base+0x1730d0c)
        return nativeView(out,eye,at,up);
    XYZ c=rooms[trip.field-fields].center,orig=F(XYZ,eye,0),a=F(XYZ,at,0);
    if(clearEye(orig.x-c.x,orig.y-c.y,orig.z-c.z))return nativeView(out,eye,at,up);
    float dx=orig.x-a.x,dy=orig.y-a.y,dz=orig.z-a.z;
    float lo=0,hi=1;
    for(int j=0;j<11;j++){
        float t=(lo+hi)*.5f;
        if(clearEye(a.x+t*dx-c.x,a.y+t*dy-c.y,a.z+t*dz-c.z))lo=t;
        else hi=t;
    }
    if(lo<.01f)lo=.01f;
    static bool logged;
    if(!logged){LOG("cave view scale=%u%%",(U)(100*lo));logged=true;}
    F(XYZ,eye,0)=(XYZ){a.x+dx*lo,a.y+dy*lo,a.z+dz*lo,orig.w};
    U result=nativeView(out,eye,at,up);
    F(XYZ,eye,0)=orig;
    return result;
}
static U door(U s){
    // arm() has already queued the transition. A second exit scan can overwrite it.
    if(ready&&trip.waiting&&s==trip.stage&&(R(s,420)&14)==2){
        World w;
        if(readWorld(&w)&&w.stage==s&&w.player==trip.owner&&sameQuest(w)&&
           w.zone==trip.from&&BYTE(w.area,74)==trip.to)return 0;
    }
    if(ready&&trip.inside&&trip.camp&&s==trip.stage){
        World w;
        if(readWorld(&w)&&w.stage==s&&sameQuest(w)&&w.player==trip.owner)return roomStep(w);
        return 0;
    }
    U before=R(s,420),ok=checkExit(s);
    if(!ready||!ok||!trip.camp||trip.waiting||s!=trip.stage||(before&14)||(R(s,420)&14)!=2)return ok;
    World w;
    if(!readWorld(&w)||!sameQuest(w)||w.stage!=s||w.player!=trip.owner||w.zone!=0||
        BYTE(w.area,73)!=0||!BYTE(w.area,74)||BYTE(w.area,74)>=trip.field->count)return ok;
    B dest=exitZone(trip.camp);
    if(valid(zoneData(s,dest)))arm(w,dest,trip.camp,true);
    return ok;
}
// rEffectList::load copies the bytes after the 48-byte EFL header into +104.
// pl_com_000_ef011 -> list 0, id 31 -> cm002_008, mask 2, layers 5..8.
typedef U (*Four)(U,U,U,U);
typedef U (*Pair)(U,U);

static Pair loadFx,throwNative;
static Exit freeFx;

static U fxOwner,fxBuffer,tintTicks;
static const U green[]={0xff3fc13f,0x403fc13f,0xa073dc73,0xff7deb7d};
static const U tintOffset[]={0x1b58,0x1cd8,0x1e18,0x1fc8};
static const U palette[2][3]={
    {0xffff00,0xffff49,0xffff8c},{0xd661ff,0xe086ff,0xebb0ff}};
static U shade(U camp,U j){
    return camp ? (green[j]&0xff000000)|palette[camp-1][j<2?0:j-1] : green[j];
}
static B painted;
static bool matches(U buf,B camp){
    if(!buf||R(buf,0)!=0x1c000||R(buf,4)!=0x13c005)return false;
    for(U j=0;j<4;j++){
        U off=tintOffset[j];
        if(R(buf,off)!=shade(camp,j)||R(buf,off+4)!=shade(camp,j))return false;
    }
    return true;
}
static void tint(B camp){
    U buf=fxBuffer;
    if(!buf||!fxOwner||R(fxOwner,104)!=buf||!matches(buf,painted))return;
    for(U j=0;j<4;j++){
        U off=tintOffset[j];
        R(buf,off)=R(buf,off+4)=shade(camp,j);
    }
    painted=camp;tintTicks=camp?90:0;
}
static U fxRead(U object,U stream){
    U ok=loadFx(object,stream);
    if(ok&&R(object,108)==0x4160&&SHORT(object,116)==25&&matches(R(object,104),0)){
        fxOwner=object;fxBuffer=R(object,104);painted=0;tintTicks=0;
        LOG("Farcaster layers identified");
    }
    return ok;
}
static U fxFree(U object){
    if(fxOwner==object){fxBuffer=fxOwner=0;tintTicks=0;painted=0;}
    return freeFx(object);
}
typedef struct { U offset,value; } Change;
typedef struct { U map,size,hash; const Change *items; U count; } MapPatch;
#include "patch.h"
static U (*nativeRead)(U,U,U);
static U assetRead(U stream,U buf,U size){
    U n=nativeRead(stream,buf,size);
    if(trip.waiting&&trip.redirect&&n==size&&buf&&!(buf&3)){
        const Room *r=&rooms[trip.field-fields];
        if(size==r->bytes&&R(buf,0)==r->sig[0]&&R(buf,4)==r->sig[1]&&R(buf,8)==r->sig[2]){
            trip.mesh=true;
            LOG("cave geometry verified bytes=%u",size);
        }
    }
    if(n!=size||(size!=65536&&size!=32768)||!buf||(buf&3))return n;
    U net=R(base,0x18843f0);
    if(!valid(net)||BYTE(net,1598))return n;
    U h=2166136261u;
    for(U j=0;j<size;j+=4)h=(h^R(buf,j))*16777619u;
    for(U k=0;k<sizeof patches/sizeof patches[0];k++){
        const MapPatch *p=&patches[k];
        if(p->size!=size||p->hash!=h)continue;
        for(U j=0;j<p->count;j++)R(buf,p->items[j].offset)=p->items[j].value;
        LOG("camp icons map=%u bytes=%u",p->map,size);
        break;
    }
    return n;
}
static Point goal(B camp,bool leaving){
    if(!leaving&&camp&&trip.redirect)return (Point){rooms[trip.field-fields].center,32768};
    if(!leaving)return trip.field->point[0];
    return trip.field->point[camp];
}
typedef U (*Lookup)(U,U,U,U,XYZ*,U*,U);
static Lookup nativeLookup;
static U lookup(U s,U z,U src,U mode,XYZ *at,U *yaw,U gate){
    U result=nativeLookup(s,z,src,mode,at,yaw,gate);
    if(trip.waiting && s==trip.stage && z==trip.to && src==trip.from &&
       !mode&&at&&yaw&&!(R(s,420)&12)){
        Point pt=goal(trip.choice,trip.leaving);
        *at=pt.at;*yaw=pt.yaw;
    }
    return result;
}
typedef U (*Icon)(U,U,U);
static Icon iconNative;
typedef U (*Project)(U,XYZ*,XYZ*,U);
static Project mapNative;
static bool localIcon;
static U shown;
// The tunnel points along -Z. Rotate just the HUD sprite after GU lays it out.
#ifdef MOCK
static float hudDegrees;
static void setHeading(U hud,U slot,float angle){hudDegrees=angle;}
#else
typedef void (__attribute__((pcs("aapcs-vfp"))) *RotateIcon)(U,U,float);
static void setHeading(U hud,U slot,float angle){
    ((RotateIcon)(uintptr_t)(base+0x545f78))(hud,slot,angle);
}
#endif
static U icon(U ctx,U record,U slot){
    bool prior=localIcon;
    localIcon=trip.owner&&record&&R(record,20)==0&&R(record,16)==R(world.area,48);
    U result=iconNative(ctx,record,slot);
    if(result&&localIcon&&trip.inside&&!trip.waiting&&trip.camp&&valid(R(ctx,36))){
        B i=trip.camp;
        U inward=inwardYaw[trip.field-fields][i-1];
        U angle=(65536u-inward-SHORT(trip.owner,0xfec))&65535;
        setHeading(R(ctx,36),slot,angle*(360.f/65536));
    }
    localIcon=prior;
    return result;
}
static U project(U ctx,XYZ *in,XYZ *out,U z){
    B i=trip.waiting&&!trip.leaving?trip.choice:trip.camp;
    if(!z&&localIcon&&i&&!trip.leaving){
        if(shown!=i){LOG("map camp=%u anchor=%u",i,exitZone(i));shown=i;}
        U result=mapNative(ctx,in,out,z),hud=R(ctx,224);
        XY anchor=trip.field->anchor[i];
        out->x=2*REAL(hud,60)+(anchor.x-128)*REAL(hud,52);
        out->y=2*REAL(hud,64)+(anchor.y-128)*REAL(hud,56);
        return result;
    }
    return mapNative(ctx,in,out,z);
}
static U timer,selection;
static bool fired,started;
static bool throwing(U p){return SHORT(p,0x2506)==1&&SHORT(p,0x250a)==17;}
#ifndef MOCK
static void action(U p,U no){
    ((Four)(uintptr_t)R(R(p,0),0x2f8))(p,1,no,0);
}
// GU 2D37B0: mode 2 sets S0 to 20.0f. The plugin itself is softfp.
typedef U (__attribute__((pcs("aapcs-vfp"))) *MotionEvent)(U,float);
static bool event(U p){return ((MotionEvent)(uintptr_t)(base+0x280c1c))(p,20.f)==1;}
static bool finished(U p){return ((Exit)(uintptr_t)(base+0x950bcc))(p+1200)!=0;}
static U smoke(U p){
    U mgr=R(base,0x1892550);
    if(!valid(mgr)||!R(mgr,(20+7)*4)){
        LOG("missing native smoke resource mgr=%x",mgr);
        return 0;
    }
    U setup=((Pair)(uintptr_t)(base+0x49ae60))(16,16);
    if(!setup)return 0;
    R(setup,0)=base+0x1748954;R(setup,4)=20;R(setup,8)=11;R(setup,12)=p;
    return ((Icon)(uintptr_t)(base+0x48c4f0))(mgr,setup,0);
}
#else
static void action(U p,U no){SHORT(p,0x250a)=no;BYTE(p,5)=0;}
static bool noEvent,noShell;
static unsigned smokeCount;
static bool event(U p){return !noEvent&&timer==4;}
static bool finished(U p){return timer==10;}
static U smoke(U p){smokeCount++;return !noShell;}
#endif
static bool allowed(World w){
    return stable(w)&&walking(w.player)&&R(w.player,0x13c4)&&!R(w.player,0x13c8)&&
        !forge_graphics_isMenuOpen()&&(!w.zone||!monster(w));
}
static void cancelTravel(U p){
    timer=0;
    if(throwing(p))action(p,0);
    LOG("cancelled state=%u started=%u fired=%u",BYTE(p,5),started,fired);
    toast("Travel cancelled");
}
// GU 602D36CC mode 2. Keep the original entry and animation event timing.
// The item debit and the unconditional return-to-base flag are never dispatched for menu travel.
static U throwTick(U p,U mode){
    if(!timer||p!=trip.owner||mode!=2){
        if(mode==2&&painted&&p==world.player)tint(0);
        return throwNative(p,mode);
    }
    World w;
    if(!throwing(p)||!readWorld(&w)||w.player!=p||w.stage!=trip.stage||w.zone!=world.zone||
       !stable(w)||F(int16_t,p,0x13d6)<=0||trip.waiting||!sameQuest(w)){
        cancelTravel(p);return 0;
    }
    if(!started&&BYTE(p,5)==0){
        started=true;
        U r=throwNative(p,2);
        LOG("throw entered camp=%u motion=%u",selection,SHORT(p,0x4b4));
        return r;
    }
    if(!started||BYTE(p,5)!=1){cancelTravel(p);return 0;}
    bool done=finished(p);
    bool pulse=!fired&&event(p);
    // GU may skip the event tick at a motion transition. Only recover on this
    // verified Farcaster clip, never from a timer, hit or interrupted action.
    if(!fired&&(pulse||(SHORT(p,0x4b4)==529 && (REAL(p,0x500)>=20.f||done)))){
        tint(selection);
        U shell=smoke(p);
        LOG("native smoke=%x camp=%u palette=%u pulse=%u frame=%d",shell,selection,painted,pulse,(int)REAL(p,0x500));
        if(!shell){tint(0);LOG("smoke unavailable, wait for throw completion");}
        fired=true;
    }
    if(done){
        LOG("throw complete fired=%u motion=%u frame=%d",fired,SHORT(p,0x4b4),(int)REAL(p,0x500));
        if(!fired||(w.zone&&monster(w))){cancelTravel(p);return 0;}
        timer=0;
        action(p,0);
        arm(w,0,selection,false);
    }
    return 0;
}
// Override only this pending call, never the shared SIS entry or the general spawn lookup.
static U land(U m,XYZ *xyz,U yaw,U zone){
    Point pt;
    if(ready&&trip.inside&&m==world.manager)closeRoom(trip.stage);
    if(ready&&trip.waiting&&m==world.manager){
        World w;
        bool exact=zone==trip.to && readWorld(&w) && sameQuest(w) && w.manager==m && w.player==trip.owner &&
          w.stage==trip.stage && BYTE(w.area,75)==trip.from && BYTE(w.area,73)==zone &&
          !(R(w.stage,420)&12)&&F(int16_t,w.player,0x13d6)>0;
        trip.waiting=false;trip.camp=0;
        if(exact){
            B i=trip.choice;
            if(!trip.leaving)trip.camp=i;
            pt=goal(i,trip.leaving);
            if(trip.camp){
                trip.inside=trip.redirect;
                if(trip.inside)fixtures(w.stage,true);
                LOG("cave land map=%u archive=%u mesh=%u fixtures=%u",BYTE(w.area,72),trip.redirect,trip.mesh,trip.saved[0].ptr!=0);
            }
            LOG("land zone=%u xyz=%d,%d,%d yaw=%u",zone,(int)pt.at.x,(int)pt.at.y,
              (int)pt.at.z,pt.yaw);
            return place(m,&pt.at,pt.yaw,zone);
        }
        LOG("different transition, use native spawn");
    }
    if(zone==0 && m==world.manager)trip.camp=0;
    return place(m,xyz,yaw,zone);
}

static void beginTravel(World w,B i){
    if(!w.zone && trip.camp==i)return;
    selection=i;timer=1;ui.color=i;started=fired=false;
    action(w.player,17);
    LOG("request action=%u/%u",SHORT(w.player,0x2506),SHORT(w.player,0x250a));
}
#include "menu.h"
static void advance(World w){
    if(!timer)return;
    if(!throwing(w.player)){
        if(++timer>4||started){timer=0;toast("Action interrupted");}
    }else if(++timer>480)cancelTravel(w.player);
}
#ifndef MOCK
void *memcpy(void *dst,const void *src,U n){
    for(U i=0;i<n;i++)((B*)dst)[i]=((const B*)src)[i];
    return dst;
}
void *memset(void *dst,int val,U n){
    for(U i=0;i<n;i++)((B*)dst)[i]=(B)val;
    return dst;
}
API void forge_onLoad(Init *out){*out=(Init){0,28,0,"Camp Travel P28"};}
API void forge_onInit(void){base=forge_mem_getMainTextAddr();}
#endif
// Recomp dispatches a chained original to the previous Forge handler.
// Only accept aligned jumps into its plugin or context-stub regions.
static bool areaEntry(U off,U first,U second){
    U op=R(base,off),dst=R(base,off+4);
    if(op==first&&(!second||dst==second))return true;
    bool chained=op==0xe51ff004&&!(dst&3)&&
        ((dst>=0x03200000&&dst<0x03e00000)||(dst>=0x03f00000&&dst<0x04000000)||
         (dst>=0xf0100000&&dst<0xf8100000));
    LOG("area hook %x entry=%x next=%x chained=%u",off,op,dst,chained);
    return chained;
}
static void install(void){
    installed=true;
    loadKey();
    loadPad();
    installTravelMenu();
    LOG("FullKey=%u binding=%u",pollOriginal!=0,padIndex);
    if(!areaEntry(0x2a8d10,0xe92d4830,0xe1a05001)||
       !areaEntry(0x50005c,0xe92d4ff0,0xe28db01c)||
       !areaEntry(0x2778cc,0xe92d4bf0,0xe24dd008)||
       !areaEntry(0x2d36cc,0xe92d47f0,0)||!areaEntry(0x15339c,0xe92d41f0,0)){
        LOG("0.28.0 incompatible area entry ready=0");return;
    }
    forge_hook_create((void*)(uintptr_t)(base+0x50005c),(void*)door,(void**)&checkExit);
    forge_hook_create((void*)(uintptr_t)(base+0x2778cc),(void*)land,(void**)&place);
    #define INSTALL(off,word,det,orig) do { if(R(base,off)==word) forge_hook_create((void*)(uintptr_t)(base+off),(void*)det,(void**)&orig); } while(0)
    forge_hook_create((void*)(uintptr_t)(base+0x2d36cc),(void*)throwTick,(void**)&throwNative);
    INSTALL(0x5004fc,0xe92d4ff0,lookup,nativeLookup);
    INSTALL(0x619bf8,0xe92d4ff0,icon,iconNative);
    INSTALL(0x61bde8,0xe92d4c70,project,mapNative);
    INSTALL(0xb5d028,0xe92d41f0,fxFree,freeFx);
    if(freeFx)INSTALL(0xb5c5cc,0xe92d41f0,fxRead,loadFx);
    INSTALL(0x82710c,0xe92d48f0,assetRead,nativeRead);
    forge_hook_create((void*)(uintptr_t)(base+0x15339c),(void*)stageName,(void**)&nativeName);
    INSTALL(0x7c5e4c,0xe92d4070,roomView,nativeView);
    areaReady=checkExit&&place&&throwNative&&nativeName;
    ready=areaReady&&pollOriginal&&idleOriginal&&gameOriginal&&menuOriginal;
    LOG("map=%u preview=%u efl=%u icons=%u",iconNative&&mapNative,nativeLookup!=0,loadFx!=0,nativeRead!=0);
    LOG("0.28.0 view=%u ready=%u door=%x place=%x",nativeView!=0,ready,(U)(uintptr_t)checkExit,(U)(uintptr_t)place);
}
#ifndef MOCK
API void forge_onUpdate(float delta){
    (void)delta;
    if(!base)return;
    if(!installed)install();
    char key[sizeof binding]={0};
    forge_input_getKeyPressed(key,sizeof key);
    bool forge=forge_graphics_isMenuOpen();
    if(forge){
        closePicker();
        captureKey(key);
        key[0]=0;
    }else listening=false;
    if(!ready)return;
    if(idleAge<5)idleAge++;
    if(tintTicks&&!--tintTicks)tint(0);
    if(ui.notice>0)ui.notice--;
    World w;
    if(!readWorld(&w)){
        if(trip.owner){LOG("session closed wait=%u",trip.waiting);reset();timer=0;}
        return;
    }
    const Field *field=fieldOf(w);
    if(!field){
        if(trip.owner){reset();timer=0;}
        return;
    }
    if(trip.owner!=w.player||trip.stage!=w.stage||!sameQuest(w)){
        reset();timer=0;trip.owner=w.player;trip.stage=w.stage;world=w;
        trip.field=field;trip.quest=R(R(base,0x188ad90),224);
        trace("enabled",w);
    }
    if((R(w.stage,420)&12)||F(int16_t,w.player,0x13d6)<=0){
        if(trip.inside)closeRoom(w.stage);
        trip.camp=0;trip.waiting=false;timer=0;
    }
    if(trip.waiting&&++trip.ticks>900){trip.waiting=false;trip.camp=0;LOG("timeout");}
    if(stable(w)&&!trip.waiting&&w.zone){
        if(trip.inside)closeRoom(w.stage);
        trip.camp=0;
    }
    if(w.zone!=world.zone)trace("transition",w);
    roomStep(w);
    advance(w);world=w;
    if(!forge)travelInput(w,key);
}
API void forge_onImGuiFreeRender(void){
    if(!ready||!ui.notice||picker.open)return;
    U io=igGetIO_Nil(),d=igGetForegroundDrawList_Nil();
    if(!io||!d)return;
    float width=REAL(io,8),height=REAL(io,12);
    if(!(width>=320&&width<=16384&&height>=200&&height<=16384))return;
    ImDrawList_AddText_Vec2(d,(XY){width*.04f+1,height*.43f+1},0xff000000,ui.msg,0);
    ImDrawList_AddText_Vec2(d,(XY){width*.04f,height*.43f},0xff000000|colors[ui.color],ui.msg,0);
}
#endif
