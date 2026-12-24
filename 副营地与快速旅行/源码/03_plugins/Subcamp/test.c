#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
static unsigned char mem[0x1900000];
#define MOCK
#define F(t,p,o) (*(t*)(mem+(((p)-0x08000000u)+(o))))
static int active(unsigned a,unsigned b){return 1;}
#include "camp.c"
#include <stdarg.h>
static FILE *csv;
static bool denyWrite;
U igImFileOpen(const char *path,const char *mode){
    if(denyWrite&&mode[0]=='w')return 0;
    if(!strcmp(path,padPath)){
        csv=fopen("build/travel-test.pad",mode);return csv!=0;
    }
    if(!strcmp(path,bindingPath)){
        csv=fopen("build/travel-test.key",mode);return csv!=0;
    }
    assert(0);return 0;
}
uint64_t igImFileGetSize(U f){assert(!fseek(csv,0,SEEK_END));long n=ftell(csv);rewind(csv);return n;}
uint64_t igImFileRead(void *d,uint64_t s,uint64_t n,U f){return fread(d,s,n,csv);}
uint64_t igImFileWrite(const void*data,uint64_t size,uint64_t count,U f){
    return fwrite(data,size,count,csv);
}
bool igImFileClose(U f){return !fclose(csv);}
int igImFormatString(char *buf,U len,const char *fmt,...){
    va_list ap;va_start(ap,fmt);int n=vsnprintf(buf,len,fmt,ap);va_end(ap);return n;
}
bool forge_graphics_isMenuOpen(void){return false;}
void forge_log(int level,const char*fmt,...){}
static XYZ got;
static U angle,destination;
static U testPlace(U m,XYZ *x,U yaw,U zone){got=*x;angle=yaw;destination=zone;return 12;}
static B nativeDest=1;
static U doorCalls;
static U testDoor(U s){doorCalls++;BYTE(world.area,74)=nativeDest;R(s,420)|=2;return 1;}
static void arrive(B dest){
    U a=world.area;
    BYTE(a,75)=world.zone;BYTE(a,73)=dest;
    XYZ native={0};
    assert(land(world.manager,&native,1,dest)==12);
    BYTE(world.player,0x1054)=world.zone=dest;
    R(world.stage,420)=0;BYTE(a,74)=255;
}
static U enter(U p,U mode){assert(mode==2);BYTE(p,5)=1;return 0;}
static void travelTo(B camp){
    if(travelMask(world)&(1u<<camp))beginTravel(world,camp);
    for(int j=0;j<12;j++){
        if(throwing(world.player))throwTick(world.player,2);
        advance(world);
    }
    if(trip.waiting&&!trip.from&&!trip.to)arrive(0);
}
static U fakeLookup(U a,U b,U c,U d,XYZ*e,U*f,U g){return 0;}
static U projection(U a,XYZ*b,XYZ*c,U d){*c=*b;return d;}
static U fakeIcon(U a,U b,U c){
    B i=trip.camp;
    XYZ dest,src={450,0,700,0};
    R(a,224)=a+256;REAL(a+256,52)=REAL(a+256,56)=1;
    XY pt=trip.field->anchor[i];
    assert(project(a,&src,&dest,0)==0&&dest.x==pt.x-128&&dest.y==pt.y-128);return 1;
}
static U pass(U obj,U stream){return 1;}
static U freeIt(U obj){return 1;}
static U raw(U stream,U b,U n){return n;}
static U named(U mgr,U *out,U kind,U map,U area){return 1;}
static XYZ rendered;
static U testView(U out,U eye,U at,U up){rendered=F(XYZ,eye,0);return out;}
static void cameraTests(XYZ c){
    U eye=base+0x130040;
    nativeView=testView;
    R(eye-64,0)=base+0x1730d0c;
    F(XYZ,eye,32)=(XYZ){c.x,c.y+120,c.z,1};
    for(int len=490;len<=666;len+=176)
    for(int i=0;i<360;i++){
        float a=i*.017453293f;
        XYZ e={c.x+len*__builtin_cosf(a),c.y+165,c.z+len*__builtin_sinf(a),1};
        F(XYZ,eye,0)=e;
        assert(roomView(7,eye,eye+32,eye+16)==7);
        assert(clearEye(rendered.x-c.x,rendered.y-c.y,rendered.z-c.z));
        assert(!memcmp(&F(XYZ,eye,0),&e,sizeof e));
    }
    R(eye-64,0)=0;
    roomView(7,eye,eye+32,eye+16);
    assert(!memcmp(&F(XYZ,eye,0),&rendered,sizeof rendered));
}
static void roomTests(U a,U s,U p){
    U sis=zoneData(s,0),list=base+0x100000,str=base+0x101000,buffer=base+0x110000;
    nativeName=named;nativeRead=raw;nativeLookup=fakeLookup;
    R(sis,164)=4;R(sis,176)=list;
    for(U i=0;i<4;i++){
        U rec=list+64+64*i;
        R(list,4*i)=rec;R(rec,0)=base+0x176a60c;
        SHORT(rec,32)=i?i-1:14;SHORT(rec,34)=531+i;
        REAL(rec,16)=i*500;REAL(rec,20)=-92;REAL(rec,24)=870;
        REAL(rec,36)=i==1?300:150;REAL(rec,40)=200;
    }
    U mgr=base+0x150000,live=mgr+256;
    R(base,0x1889ec0)=mgr;R(mgr,36)=live;
    for(U j=0;j<3;j++){
        U item=live+128*j,src=R(list,4*j+4);
        BYTE(item,112)=1;R(item,96)=4;R(item,100)=j==0?7:j==1?5:9;
        F(XYZ,item,4)=F(XYZ,src,16);R(item,36)=SHORT(src,34);REAL(item,68)=REAL(src,36);
    }
    B saved[384];memcpy(saved,&F(B,live,0),sizeof saved);
    B original[320];memcpy(original,&F(B,list,0),sizeof original);
    for(U id=1;id<=24;id++){
        if(!fields[id].count)continue;
        BYTE(a,72)=id;trip.field=&fields[id];
        REAL(sis,128)=trip.field->point[0].at.x;REAL(sis,136)=trip.field->point[0].at.z;
        const Room *r=&rooms[id];
        for(U d=0;d<(id<=4?2u:1u);d++){
            for(B i=1;i<=2;i++){
                arm(world,0,i,false);
                R(str,0)=1;R(str,4)=14;
                char *path=&F(char,str,8);
                sprintf(path,"stage\\m%02u%c\\a00",id,d?'n':'d');
                stageName(0,&str,0,id,1);assert(path[11]=='a'&&!trip.redirect);
                R(str,0)=2;stageName(0,&str,0,id,0);assert(path[11]=='a');
                R(str,0)=1;path[13]='3';stageName(0,&str,0,id,0);assert(path[11]=='a');
                path[13]='0';stageName(0,&str,0,id,0);assert(path[11]=='c'&&trip.redirect);
                for(U j=0;j<3;j++)R(buffer,4*j)=r->sig[j];
                assetRead(0,buffer,r->bytes);assert(trip.mesh);
                arrive(0);
                assert(trip.inside&&trip.camp==i&&angle==32768&&got.x==r->center.x&&got.z==r->center.z);
                U ctx=base+0xb0000,rec=base+0xa0000;
                R(ctx,36)=ctx+512;iconNative=fakeIcon;mapNative=projection;
                U yaw=R(p,0xfec);
                for(U turn=0;turn<65536;turn+=16384){
                    R(p,0xfec)=(32768+turn)&65535;hudDegrees=-1;
                    icon(ctx,rec,0);
                    assert(hudDegrees==((32768u-inwardYaw[id][i-1]-turn)&65535)*(360.f/65536));
                    assert(R(p,0xfec)==((32768+turn)&65535));
                }
                R(p,0xfec)=yaw;
                assert(REAL(live,12)==got.z+106&&REAL(live,68)==80);
                assert(REAL(live+128,4)==got.x-230&&REAL(live+128,12)==got.z-255&&REAL(live+128,68)==182);
                assert(REAL(live+256,8)==got.y-5000);
                assert(REAL(R(list,4),24)==got.z+106&&REAL(R(list,8),16)==got.x-230&&REAL(R(list,12),20)==got.y-5000);
            }
            cameraTests(got);
            if(id==12){
                REAL(p,64)=got.x-270;REAL(p,72)=got.z+70;
                assert(!roomStep(world)&&REAL(p,64)>=got.x-138);
                REAL(p,64)=got.x-172;REAL(p,72)=got.z-218;
                assert(!roomStep(world));
                float dx=REAL(p,64)-REAL(live+128,4),dz=REAL(p,72)-REAL(live+128,12);
                assert(dx*dx+dz*dz<182*182);
            }
            U old=SHORT(p,0x250a);SHORT(p,0x250a)=33;
            REAL(p,64)=got.x-260;REAL(p,72)=got.z-310;
            assert(!roomStep(world)&&REAL(p,64)+REAL(p,72)>=got.x+got.z-341);
            REAL(p,64)=got.x;REAL(p,72)=got.z+450;
            assert(!roomStep(world)&&REAL(p,72)<=got.z+164);
            REAL(p,64)=got.x+450;REAL(p,72)=got.z;
            assert(!door(s)&&REAL(p,64)<=got.x+325);
            REAL(p,64)=got.x;REAL(p,72)=got.z-290;
            assert(!door(s)&&REAL(p,72)==got.z-290);
            REAL(p,72)=got.z-485;
            assert(!door(s)&&REAL(p,72)==got.z-485);
            REAL(p,72)=got.z-530;
            U calls=doorCalls;
            assert(door(s)&&trip.waiting&&trip.leaving&&trip.to==fields[id].zone[2]);
            assert(!door(s)&&doorCalls==calls&&trip.waiting);
            assert(!memcmp(saved,&F(B,live,0),sizeof saved));
            SHORT(p,0x250a)=old;
            assert(!memcmp(original,&F(B,list,0),sizeof original));
            arrive(trip.to);assert(got.x==fields[id].point[2].at.x);
            arm(world,0,1,false);trip.redirect=true;arrive(0);
            XYZ home=fields[id].point[0].at;
            land(world.manager,&home,0,0);
            assert(!trip.inside&&!trip.camp&&!memcmp(original,&F(B,list,0),sizeof original));
            arm(world,0,0,false);
            BYTE(str,19)='a';stageName(0,&str,0,id,0);assert(BYTE(str,19)=='a'&&!trip.redirect);
            arrive(0);assert(got.x==home.x&&got.z==home.z);
        }
    }
    puts("PASS HUD bearings and player yaw, live bed/box sync and restore, tunnel threshold, 19 day/night caves, wrong/shared path, subcamp switch, walk out, native return and SIS restore");
}
static bool freeMouse;
void forge_input_setMouseFree(bool on){freeMouse=on;}
static float pointerX=640,pointerY=324;
static U mouseButtons;
static U passWord(U self,U word){return word;}
static U fakePoll(U device,U slot,U id,U out){return R(out,0);}
bool forge_input_getMouse(float *x,float *y,U *buttons){*x=pointerX;*y=pointerY;*buttons=mouseButtons;return true;}
static U priorIdle(U ui){return 9;}
Hook forge_hook_create(void *target,void *handler,void **original){
    switch((U)(uintptr_t)target-base){
    case 0x50005c:assert(handler==door);*original=testDoor;break;
    case 0x2778cc:assert(handler==land);*original=testPlace;break;
    case 0x2d36cc:assert(handler==throwTick);*original=enter;break;
    case 0x15339c:assert(handler==stageName);*original=named;break;
    case 0x66eeec:assert(handler==idleMenu);*original=priorIdle;break;
    case 0x86d34c:assert(handler==pollPad);*original=fakePoll;break;
    case 0x3de4b0:assert(handler==gameInput);*original=passWord;break;
    case 0x3de4f8:assert(handler==menuInput);*original=passWord;break;
    default:assert(0);
    }
    return (Hook){0};
}
static void menuTests(U a,U p){
    U e=base+0x102000;
    U ui=base+0x108000,sub=ui+4096,out=sub+1024;
    R(ui,0)=base+0x177aeb8;R(ui,52)=ui+2048;R(ui+2048,8)=sub;
    R(sub,0)=base+0x1776488;R(sub,36)=sub+512;
    U gui=sub+512,node=sub+2400;
    R(gui,664)=43;R(gui,248)=sub+2048;R(sub+2048,15*4)=node;
    REAL(node,144)=728;REAL(node,148)=1;
    R(sub,76)=ui+252;R(sub,84)=ui+176;
    R(base,0x66eeec)=0xe92d4070;
    R(base,0x86d34c)=0xe51ff004;
    idleAge=5;
    installTravelMenu();
    assert(idleOriginal&&!gameOriginal&&!menuOriginal);
    R(base,0x3de4b0)=R(base,0x3de4f8)=0xe51ff004;
    idleOriginal=0;pollOriginal=0;
    installTravelMenu();
    assert(idleOriginal&&pollOriginal&&gameOriginal&&menuOriginal);
    assert(gameInput(0,99)==99&&menuInput(0,77)==77);
    U village=ui+8192;R(village,0)=base+0x177e424;
    assert(idleMenu(village)==9&&!ownerUI&&idleAge==5);
    assert(idleMenu(ui)==9&&ownerUI==ui&&!idleAge);
    listening=true;captureKey("Mouse Middle");
    for(char k='2';k<='6';k++){
        char key[]={'F',k,0};
        assert(!travelInput(world,key)&&!picker.open&&!timer&&!trip.waiting);
    }
    puts("PASS unbound F2-F6 ignored");
    assert(travelInput(world,binding)&&picker.open&&idleMenu(ui)==0);
    assert(REAL(node,144)==526&&REAL(node,148)==300);
    for(U row=0;row<3;row++){
        pointerY=324+36*row;travelInput(world,"");assert(picker.cursor==row);
    }
    pointerX=830;pointerY=220;travelInput(world,"Mouse Left");assert(picker.open&&picker.cursor==2);
    pointerX=640;pointerY=324;
    assert(travelInput(world,binding)&&!picker.open&&idleMenu(ui)==9);
    assert(REAL(node,144)==728&&REAL(node,148)==1);
    const Field *original=trip.field;Field reversed=*original;reversed.zone[1]=11;trip.field=&reversed;
    travelInput(world,binding);
    assert(!strcmp(picker.name[1],"10区营地")&&!strcmp(picker.name[2],"11区营地"));
    pointerY=360;travelInput(world,"Mouse Left");
    assert(!picker.open&&timer&&selection==2);
    timer=0;SHORT(p,0x250a)=0;
    BYTE(a,73)=world.zone=BYTE(p,0x1054)=0;trip.camp=2;
    travelInput(world,binding);
    assert(listUI.row[0][0]&&!listUI.row[1][0]&&listUI.row[2][0]);
    travelInput(world,"Mouse Left");assert(picker.open&&!timer);
    pointerY=396;travelInput(world,"Mouse Left");assert(!picker.open&&timer&&selection==1);
    timer=0;SHORT(p,0x250a)=0;trip.field=original;trip.camp=0;
    BYTE(a,73)=world.zone=BYTE(p,0x1054)=1;pointerY=324;
    puts("PASS numeric ordering, disabled current camp and both reversed destinations");
    listening=true;captureKey("F5");
    puts("PASS independent idle registration and pre-hooked Forge input chain");
    assert(!padIndex&&filterPad(4)==4);
    filterPad(0);
    savePad(2);padIndex=0;loadPad();assert(padIndex==2);
    assert(filterPad(4)==0&&travelInput(world,"")&&picker.open);
    assert(filterPad(4)==0&&!padPending);
    assert(filterPad(0x140)==0&&travelInput(world,"")&&picker.cursor==1);
    assert(filterPad(0x10)==0&&travelInput(world,"")&&picker.cursor==0);
    assert(filterPad(0x4000)==0&&travelInput(world,"")&&!picker.open);
    assert(!filterPad(0x4000));filterPad(0);
    assert(filterPad(0x4000)==0x4000);
    filterPad(4);travelInput(world,"");
    SHORT(p,0x250a)=14;
    filterPad(0x2000);travelInput(world,"");assert(picker.open&&!timer);
    SHORT(p,0x250a)=0;filterPad(0);
    filterPad(0x2000);travelInput(world,"");assert(!picker.open&&timer&&selection==0);
    timer=0;SHORT(p,0x250a)=0;filterPad(0);
    savePad(0);loadPad();assert(!padIndex);
    puts("PASS pad save/load, D-pad, confirm/cancel, blocked state, held buttons and passthrough");
    listening=true;captureKey("Escape");assert(equalKey(binding,"F5"));
    listening=true;captureKey("Mouse 4");binding[0]=0;loadKey();
    assert(equalKey(binding,"Mouse 4")&&!travelInput(world,"F5"));
    assert(travelInput(world,binding)&&freeMouse&&picker.mask==7);
    assert(!strcmp(picker.name[0],"主营地")&&!strcmp(picker.name[2],"10区营地"));
    assert(R(sub,76)==(U)(uintptr_t)listUI.cursor&&listUI.count==3);
    pointerY=360;travelInput(world,"");assert(picker.cursor==1);
    travelInput(world,"Wheel Down");travelInput(world,"Enter");travelInput(world,"Mouse Right");
    assert(picker.cursor==1&&picker.open&&!timer);
    pollOriginal=fakePoll;BYTE(out+128,4)=1;
    R(out,0)=0x9000;R(out,8)=123;R(out,12)=456;R(out,16)=789;R(out,20)=111;
    assert(!pollPad(out+128,0,0,out)&&!R(out,0)&&!R(out,8)&&!R(out,12)&&!R(out,16)&&!R(out,20));
    gameOriginal=menuOriginal=passWord;
    assert(!gameInput(0,0xffff)&&!menuInput(0,0x4000));
    assert(padPending==0x4000);
    travelInput(world,binding);assert(!freeMouse&&!picker.open);
    assert(!gameInput(0,0xffff)&&!menuInput(0,0x4000));
    gameInput(0,0);menuInput(0,0);
    assert(gameInput(0,0x9000)==0x9000&&menuInput(0,0x4000)==0x4000);
    assert(R(sub,76)==ui+252&&R(sub,84)==ui+176);
    assert(filterPad(0)==0&&filterPad(0x9000)==0x9000);
    filterPad(0);travelInput(world,binding);filterPad(0x4000);travelInput(world,"");
    assert(!picker.open&&!freeMouse);filterPad(0);
    pointerY=396;
    puts("PASS native submenu swap/restore and modal input without controller binding");
    R(R(base,0x1851fe0),28)=e;BYTE(e,13)=0x44;BYTE(e,0x15ea)=1;
    R(e,0x17b0)=100;R(e,0x17b4)=1000;BYTE(e,0x1054)=1;
    travelInput(world,binding);travelInput(world,"Mouse Left");
    assert(!picker.mask&&!timer&&picker.open);
    R(R(base,0x1851fe0),28)=0;
    BYTE(a,73)=world.zone=BYTE(p,0x1054)=0;
    for(U i=0;i<3;i++){
        trip.camp=i;picker.cursor=i;travelInput(world,"Return");
        assert(picker.mask==(7u^(1u<<i))&&!timer&&picker.open);
    }
    trip.camp=0;BYTE(a,73)=world.zone=BYTE(p,0x1054)=1;
    SHORT(p,0x250a)=14;travelInput(world,"Enter");assert(!picker.mask&&!timer);
    SHORT(p,0x250a)=0;mouseButtons=1;travelInput(world,"");mouseButtons=0;
    assert(!freeMouse&&!picker.open&&timer&&selection==2&&throwing(p));
    puts("PASS Forge binding save/load, cancel, picker, current camp, combat, blocked and mouse confirm");
}
int main(void){
    FILE *measured=fopen("exits.csv","r");
    char header[96];assert(measured&&fgets(header,sizeof header,measured));
    U checked=0;
    for(U m=1;m<25;m++)if(fields[m].count){
        for(U i=1;i<=2;i++){
            U id,camp,zone,yaw,quest;float x,y,z;
            assert(fscanf(measured,"%u,%u,%u,%f,%f,%f,%u,%u",&id,&camp,&zone,&x,&y,&z,&yaw,&quest)==8);
            Point p=fields[m].point[i];
            assert(id==m&&camp==i&&zone==fields[m].zone[i]);
            assert(p.at.x==x&&p.at.y==y&&p.at.z==z&&p.yaw==yaw);
            checked++;
        }
    }
    assert(checked==30);fclose(measured);
    puts("PASS 30 measured XYZ and yaw match exits.csv at float precision");
    base=0x08000000;
    U a=base+0x10000,s=base+0x20000,m=base+0x30000,q=base+0x40000,n=base+0x50000,p=base+0x60000;
    R(base,0x188ca48)=a;R(base,0x18977a0)=s;R(base,0x188ad90)=q;R(base,0x1885b58)=m;
    R(base,0x18843f0)=n;R(base,0x1851fe0)=base+0x70000;R(q,0)=base+0x1753b30;R(q,224)=201;
    R(m,28)=p;R(p,0x13c4)=1;SHORT(p,0x2506)=1;SHORT(p,0x13d6)=50;
    assert(readWorld(&world));
    BYTE(n,1598)=1;assert(!readWorld(&world));BYTE(n,1598)=0;
    R(m,32)=p;assert(!readWorld(&world));R(m,32)=0;
    for(U i=0;i<13;i++)R(s,904+4*i)=base+0x80000+i*1024;
    REAL(zoneData(s,0),128)=1778;REAL(zoneData(s,0),136)=228;
    REAL(zoneData(s,10),128)=-320;REAL(zoneData(s,10),132)=-150;REAL(zoneData(s,10),136)=-10;
    BYTE(a,72)=1;reset();trip.field=fieldOf(world);assert(trip.field);trip.quest=201;trip.owner=p;trip.stage=s;ready=true;checkExit=testDoor;place=testPlace;
    throwNative=enter;
    // Reproduce P1 logs: 1/17, clip 529 reaches completion without an ack pulse.
    BYTE(a,73)=world.zone=BYTE(p,0x1054)=1;BYTE(a,74)=255;SHORT(p,0x4b4)=529;
    noEvent=true;
    menuTests(a,p);
    for(int j=0;j<10;j++){
        REAL(p,0x500)=j*4.f;
        throwTick(p,2);
        assert(smokeCount==(j>=5?1U:0U));
        assert(trip.waiting==(j==9));
        advance(world);
    }
    assert(trip.to==0&&trip.choice==2);arrive(0);
    assert(trip.camp==2);door(s);arrive(10);assert(got.x==1775.77222f&&angle==53826);
    noShell=true;noEvent=false;travelTo(0);
    assert(trip.waiting&&smokeCount==2);arrive(0);
    noShell=false;noEvent=true;REAL(p,0x500)=0;travelTo(1);
    assert(trip.camp==1&&smokeCount==3);
    noEvent=false;travelTo(0);assert(!trip.camp);
    puts("PASS missing event, failed smoke allocation, late animation-end recovery");
    beginTravel(world,1);SHORT(p,0x250a)=14;started=true;advance(world);assert(!timer&&!trip.camp);SHORT(p,0x250a)=0;
    assert(!timer&&!trip.camp);
    for(U field=1;field<25;field++){
      const Field *f=&fields[field];
      BYTE(a,72)=field;
      if(!f->count){assert(!fieldOf(world));continue;}
      REAL(zoneData(s,0),128)=f->point[0].at.x;REAL(zoneData(s,0),136)=f->point[0].at.z;
      trip.field=fieldOf(world);assert(trip.field==f);
      for(U i=1;i<=2;i++){
        nativeDest=i+1;
        travelTo(i);assert(trip.camp==i);{iconNative=fakeIcon;mapNative=projection;icon(base+0xb0000,base+0xa0000,0);}door(s);assert(BYTE(a,74)==f->zone[i]);
        arrive(f->zone[i]);assert(destination==f->zone[i]&&!trip.camp&&!trip.waiting);
        assert(got.x==f->point[i].at.x&&got.y==f->point[i].at.y&&got.z==f->point[i].at.z&&angle==f->point[i].yaw);
        travelTo(i);assert(trip.waiting);
        nativeLookup=fakeLookup;XYZ view;U bearing;
        lookup(s,0,f->zone[i],0,&view,&bearing,0);
        assert(view.x==f->point[0].at.x);
        arrive(0);assert(got.x==f->point[0].at.x&&trip.camp==i);
        icon(base+0xb0000,base+0xa0000,0);door(s);arrive(f->zone[i]);assert(got.x==f->point[i].at.x&&angle==f->point[i].yaw);
        travelTo(0);arrive(0);assert(!trip.camp&&got.x==f->point[0].at.x);
      }
    }
    BYTE(p,0x1054)=world.zone=BYTE(a,73)=0;
    nativeDest=1;
    BYTE(a,72)=1;REAL(zoneData(s,0),128)=1778;REAL(zoneData(s,0),136)=228;
    trip.field=fieldOf(world);assert(trip.field);
    travelTo(1);travelTo(0);door(s);assert(BYTE(a,74)==1&&!trip.waiting);arrive(1);
    travelTo(1);R(s,420)|=4;arrive(0);assert(!trip.camp&&got.x==0);
    travelTo(2);door(s);arrive(1);assert(!trip.camp&&got.x==0);
    U e=base+0x90000;
    R(R(base,0x1851fe0),28)=e;BYTE(e,13)=0x44;BYTE(e,0x15ea)=1;
    R(e,0x17b0)=100;R(e,0x17b4)=1000;BYTE(e,0x1054)=1;
    travelTo(1);assert(!trip.waiting);BYTE(e,0x1054)=2;
    travelTo(1);assert(trip.waiting);arrive(0);assert(trip.camp==1);
    R(q,224)=229;door(s);assert(BYTE(a,74)==1&&!trip.waiting);
    R(q,224)=201;arrive(1);travelTo(2);assert(trip.waiting);
    BYTE(n,1598)=1;arrive(0);assert(got.x==0&&!trip.camp);
    loadFx=pass; freeFx=freeIt;nativeRead=raw;
    U obj=base+0x100000,buf=base+0x110000;
    FILE *file=fopen("build/green.bin","rb");assert(file&&fread(&F(B,buf,0),1,0x4160,file)==0x4160);fclose(file);
    R(obj,104)=buf;R(obj,108)=0x4160;SHORT(obj,116)=25;
    fxRead(obj,0);assert(fxBuffer==buf);
    for(U i=1;i<=2;i++){
        tint(i);assert(matches(buf,i));
        assert((R(buf,tintOffset[0])&0xffffff)==colors[i]);
        for(U j=0;j<4;j++)assert((R(buf,tintOffset[j])>>24)==(green[j]>>24));
        file=fopen(i==1?"build/cyan.bin":"build/pink.bin","wb");assert(file&&fwrite(&F(B,buf,0),1,0x4160,file)==0x4160);fclose(file);
        tint(0);assert(matches(buf,0));
        file=fopen("build/green.bin","rb");assert(file);for(U j=0;j<0x4160;j++)assert(BYTE(buf,j)==fgetc(file));fclose(file);
    }
    fxFree(obj);assert(!fxBuffer);
    BYTE(n,1598)=0;
    for(U i=0;i<sizeof patches/sizeof patches[0];i++){
        const MapPatch *entry=&patches[i];U len=entry->size;char path[64];
        sprintf(path,"build/%s%u.bin",i%2?"hd":"sd",entry->map);
        file=fopen(path,"rb");assert(file&&fread(&F(B,buf,0),1,len,file)==len);fclose(file);
        memcpy(&F(B,buf+0x100000,0),&F(B,buf,0),len);
        BYTE(n,1598)=1;assetRead(obj,buf,len);BYTE(n,1598)=0;
        BYTE(buf,4)^=1;assetRead(obj,buf,len);BYTE(buf,4)^=1;
        assert(!memcmp(&F(B,buf,0),&F(B,buf+0x100000,0),len));
        assetRead(obj,buf,len);
        sprintf(path,"build/%s%u.new",i%2?"hd":"sd",entry->map);
        file=fopen(path,"rb");assert(file&&fread(&F(B,buf+0x100000,0),1,len,file)==len);fclose(file);
        assert(!memcmp(&F(B,buf,0),&F(B,buf+0x100000,0),len));
    }
    roomTests(a,s,p);
    assert(!strcmp(bindingPath,"CampTravel.key")&&!strcmp(padPath,"CampTravel.pad"));
    ready=areaReady=false;checkExit=0;pollOriginal=0;
    R(base,0x2a8d10)=0xe92d4830;R(base,0x2a8d14)=0xe1a05001;
    R(base,0x2778cc)=0xe92d4bf0;R(base,0x2778d0)=0xe24dd008;
    R(base,0x2d36cc)=0xe92d47f0;R(base,0x15339c)=0xe92d41f0;
    R(base,0x50005c)=0xe51ff004;R(base,0x500060)=0;
    install();
    assert(!ready&&!areaReady&&!checkExit&&pollOriginal);
    denyWrite=true;
    savePad(2);listening=true;captureKey("Mouse Middle");
    assert(padFailed&&keyFailed&&padIndex==2&&equalKey(binding,"Mouse Middle"));
    padHeld=padConsumed=0;assert(filterPad(4)==4);
    denyWrite=false;savePad(1);assert(!padFailed&&keyFailed);
    listening=true;captureKey("F7");assert(!keyFailed);
    padIndex=0;binding[0]=0;
    R(base,0x500060)=0x03d11000;
    install();
    assert(ready&&areaReady&&padIndex==1&&equalKey(binding,"F7"));
    reset();doorCalls=0;assert(door(s)&&doorCalls==1);
    R(base,0x50005c)=0xe92d4ff0;R(base,0x500060)=0xe28db01c;
    assert(areaEntry(0x50005c,0xe92d4ff0,0xe28db01c));
    R(base,0x500060)=0;assert(!areaEntry(0x50005c,0xe92d4ff0,0xe28db01c));
    puts("PASS Forge door chain, conflict isolation, single dispatch, portable bindings and write failure");
    puts("PASS cyan/pink smoke, opacity and exact native green restore");
    puts("PASS 30 routes, arrows, saved exits, forced return, cancellation, multiplayer, 30 map textures");
}
