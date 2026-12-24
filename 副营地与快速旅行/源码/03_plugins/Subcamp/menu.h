// Forge settings and GU quest submenu.
extern void forge_input_setMouseFree(bool);
extern bool forge_input_getMouse(float*,float*,U*);
extern uint64_t igImFileRead(void*,uint64_t,uint64_t,U);
static const char bindingPath[]="CampTravel.key";
static char binding[48]="F5";
static bool listening,keyFailed,padFailed;
static struct {
    bool open,leftHeld;
    U cursor,mask;
    B camp[3];
    float mx,my;
    char name[3][32];
} picker;

// FullKey output uses GU's sPad masks, not the Switch HID bit order.
static const char padPath[]="CampTravel.pad";
static const U padBits[]={0,2,4,0x100,0x200,0x400,0x800,0x10,0x40,0x80,0x20,0x2000,0x4000,0x1000,0x8000,1,8};
static B padIndex;
static U padHeld,padPending,padConsumed;
static U (*pollOriginal)(U,U,U,U);
static void loadPad(void){
    U f=igImFileOpen(padPath,"rb");
    if(!f)return;
    B i;
    if(igImFileRead(&i,1,1,f)==1&&i<sizeof padBits/sizeof *padBits)padIndex=i;
    igImFileClose(f);
}
static void savePad(B index){
    U f=igImFileOpen(padPath,"wb");
    padFailed=!f||igImFileWrite(&index,1,1,f)!=1;
    if(f&&!igImFileClose(f))padFailed=true;
    padIndex=index;
}
// The quest's idle handler runs outside the + menu. Borrow only its hidden
// cUIOSMenuSub. The game's rows, cursor and page counts stay untouched.
static U ownerUI,subUI,idleAge;
static Exit idleOriginal;
static Pair gameOriginal,menuOriginal;
static struct {U cursor[9],data,count,row[3][2];} listUI;
static bool questMenu(U menu){
    return valid(menu)&&R(menu,0)==base+0x177aeb8;
}
static U idleMenu(U menu){
    static U lastTable;
    if(lastTable!=R(menu,0)){
        lastTable=R(menu,0);
        LOG("idle UI=%x table=%x",menu,lastTable-base);
    }
    if(questMenu(menu)){
        ownerUI=menu;
        idleAge=0;
        if(picker.open)return 0;
    }
    return idleOriginal(menu);
}
static bool attached(U sub){
    return questMenu(ownerUI)&&valid(R(ownerUI,52))&&
        valid(sub)&&R(R(ownerUI,52),8)==sub&&R(sub,0)==base+0x1776488;
}
// GU 1280x720. Pane 15 contains the frame and all three 36px rows.
enum { rowWidth=216,rowHeight=36,rowX=(1280-rowWidth)/2,rowY=(720-3*rowHeight)/2 };
static XY oldPosition;
static U listPane(U sub){
    U gui=R(sub,36);
    if(!valid(gui)||R(gui,664)<=15||!valid(R(gui,248)))return 0;
    U pane=R(R(gui,248),15*4);
    return valid(pane)?pane:0;
}
static void moveList(U pane,float x,float y){
    REAL(pane,144)=x;REAL(pane,148)=y;
    R(pane,84)|=0x10000;
}
static void hideList(void){
    if(subUI&&attached(subUI)&&R(subUI,76)==(U)(uintptr_t)listUI.cursor){
#ifndef MOCK
        ((Exit)(uintptr_t)(base+0x56dfac))(subUI);
#endif
        U pane=listPane(subUI);
        if(pane)moveList(pane,oldPosition.x,oldPosition.y);
        R(subUI,76)=ownerUI+252;
        R(subUI,84)=ownerUI+176;
    }
    subUI=0;
}
static void updateList(void){
    for(U i=0;i<3;i++){
        listUI.row[i][0]=(picker.mask>>picker.camp[i])&1;
        listUI.row[i][1]=(U)(uintptr_t)picker.name[i];
    }
    ((B*)listUI.cursor)[13]=picker.cursor;
#ifndef MOCK
    ((Exit)(uintptr_t)(base+0x62ca2c))(subUI);
#endif
}
static bool showList(void){
    if(idleAge>3||!questMenu(ownerUI)||!valid(R(ownerUI,52)))return false;
    U sub=R(R(ownerUI,52),8);
    if(!attached(sub)||!valid(R(sub,36))||R(sub,76)!=ownerUI+252||R(sub,84)!=ownerUI+176){
        if(valid(sub))LOG("submenu=%x table=%x gui=%x cursor=%x rows=%x",sub,R(sub,0)-base,R(sub,36),R(sub,76),R(sub,84));
        return false;
    }
    U pane=listPane(sub);
    if(!pane)return false;
    oldPosition=(XY){REAL(pane,144),REAL(pane,148)};
    subUI=sub;
    for(U i=0;i<9;i++)listUI.cursor[i]=R(ownerUI,252+4*i);
    listUI.data=(U)(uintptr_t)listUI.row;
    listUI.count=3;
#ifndef MOCK
    ((U(*)(U*,U,U,U))(uintptr_t)(base+0x54edec))(listUI.cursor,3,1,0);
#endif
    listUI.cursor[1]=0;
    listUI.cursor[2]=0;
    R(sub,76)=(U)(uintptr_t)listUI.cursor;
    R(sub,84)=(U)(uintptr_t)&listUI.data;
#ifndef MOCK
    ((Exit)(uintptr_t)(base+0x56de60))(sub);
#endif
    moveList(pane,rowX-6,rowY-6);
    updateList();
    LOG("native list owner=%x sub=%x",ownerUI,sub);
    return true;
}
// Recomp may add rebound actions after FullKey polling.
static U gameBlocked,menuBlocked,menuHeld;
static U gameInput(U self,U word){
    gameBlocked&=word;
    if(picker.open){gameBlocked=word;return 0;}
    return gameOriginal(self,word&~gameBlocked);
}
static U menuInput(U self,U word){
    U pressed=word&~menuHeld;
    menuHeld=word;
    menuBlocked&=word;
    if(picker.open){
        padPending|=pressed&0x6000;
        menuBlocked=word;
        return 0;
    }
    return menuOriginal(self,word&~menuBlocked);
}
static U filterPad(U held){
    U pressed=held&~padHeld;
    padHeld=held;
    padConsumed&=held;
    if(picker.open){
        padPending|=pressed&(0x6050|padBits[padIndex]);
        padConsumed|=held;
        return 0;
    }
    if(padIndex&&ready&&trip.owner&&ownerUI&&idleAge<=3&&!forge_graphics_isMenuOpen()&&!timer&&!trip.waiting&&stable(world)){
        padPending|=pressed&padBits[padIndex];
        padConsumed|=pressed&padBits[padIndex];
    }
    return held&~padConsumed;
}
static U pollPad(U device,U slot,U id,U out){
    U result=pollOriginal(device,slot,id,out);
    if(BYTE(device,4)){
        R(out,0)=filterPad(R(out,0));
        if(picker.open){
            for(U offset=4;offset<=20;offset+=4)R(out,offset)=0;
            SHORT(out,24)=0;
            result=0;
        }
    }
    return result;
}

// Forge leaves LDR pc,[pc,#-4] at a hooked entry. Its trampoline calls
// the previous plugin, so keep the existing wheel and input handlers.
static void chainInput(U offset,U expected,void *handler,void **original){
    U entry=R(base,offset);
    if(entry==expected||entry==0xe51ff004)
        forge_hook_create((void*)(uintptr_t)(base+offset),handler,original);
    LOG("menu hook %x entry=%x ready=%u",offset,entry,*original!=0);
}
static void installTravelMenu(void){
    chainInput(0x66eeec,0xe92d4070,idleMenu,(void**)&idleOriginal);
    chainInput(0x86d34c,0xe92d48f0,pollPad,(void**)&pollOriginal);
    chainInput(0x3de4b0,0xe92d4800,gameInput,(void**)&gameOriginal);
    chainInput(0x3de4f8,0xe3a02010,menuInput,(void**)&menuOriginal);
    LOG("native travel=%u game=%u menu=%u",idleOriginal!=0,gameOriginal!=0,menuOriginal!=0);
}

static bool equalKey(const char *a,const char *b){
    while(*a&&*a==*b){a++;b++;}
    return *a==*b;
}
static void loadKey(void){
    U f=igImFileOpen(bindingPath,"rb");
    if(!f)return;
    uint64_t size=igImFileGetSize(f);
    char key[sizeof binding]={0};
    if(size&&size<sizeof key&&igImFileRead(key,1,size,f)==size&&key[0]&&!equalKey(key,"Escape"))
        for(U i=0;i<=size;i++)binding[i]=key[i];
    igImFileClose(f);
}
static void captureKey(const char *key){
    if(!listening||!*key)return;
    listening=false;
    if(equalKey(key,"Escape"))return;
    U n=0;
    while(key[n])n++;
    U f=igImFileOpen(bindingPath,"wb");
    keyFailed=!f||igImFileWrite(key,1,n,f)!=n;
    if(f&&!igImFileClose(f))keyFailed=true;
    for(U i=0;i<=n;i++)binding[i]=key[i];
}
static void closePicker(void){
    hideList();
    if(picker.open)forge_input_setMouseFree(false);
    picker.open=false;
    padPending=0;
}
static U travelMask(World w){
    if(trip.waiting||timer||!allowed(w))return 0;
    return w.zone?7u:7u&~(1u<<trip.camp);
}
static bool travelInput(World w,const char *key){
    U pad=padPending;padPending=0;
    if(!picker.open){
        if(!pad&&!equalKey(key,binding))return false;
        if(!stable(w)||trip.waiting||timer)return true;
        picker.mx=picker.my=-1;
        picker.leftHeld=false;
        picker.mask=travelMask(w);
        picker.cursor=picker.mask==6?1:0;
        igImFormatString(picker.name[0],32,"主营地");
        picker.camp[1]=exitZone(1)<=exitZone(2)?1:2;
        picker.camp[2]=3-picker.camp[1];
        for(U i=1;i<3;i++)igImFormatString(picker.name[i],32,"%u区营地",exitZone(picker.camp[i]));
        if(!pollOriginal||!showList()){
            LOG("no idle submenu owner=%x age=%u",ownerUI,idleAge);
            toast("快速旅行菜单暂不可用");
            return true;
        }
        picker.open=true;
        forge_input_setMouseFree(true);
        return true;
    }
    if(!attached(subUI)||idleAge>3||!stable(w)||trip.waiting||timer||
       (pad&(0x4000|padBits[padIndex]))||equalKey(key,binding)){
        closePicker();return true;
    }
    U previous=picker.cursor,mask=picker.mask;
    picker.mask=travelMask(w);
    float x,y;U buttons;
    bool click=equalKey(key,"Mouse Left");
    bool mouse=forge_input_getMouse(&x,&y,&buttons);
    if(mouse){
        click=click||((buttons&1)&&!picker.leftHeld);
        picker.leftHeld=(buttons&1)!=0;
    }
    if(click)pad&=~0x2000u;
    if(mouse){
        if(x>=rowX&&x<rowX+rowWidth&&y>=rowY&&y<rowY+3*rowHeight){
            if(click||x!=picker.mx||y!=picker.my)picker.cursor=(U)(y-rowY)/rowHeight;
        }else click=false;
        picker.mx=x;picker.my=y;
    }else click=false;
    if(pad&0x10)picker.cursor=(picker.cursor+2)%3;
    else if(pad&0x40)picker.cursor=(picker.cursor+1)%3;
    B camp=picker.camp[picker.cursor];
    if((click||(pad&0x2000))&&(picker.mask&(1u<<camp))){
        closePicker();
        beginTravel(w,camp);
    }else if(previous!=picker.cursor||mask!=picker.mask)updateList();
    return true;
}

#ifndef MOCK
extern bool igCollapsingHeader_TreeNodeFlags(const char*,U);
extern bool igCombo_Str(const char*,int*,const char*,int);
extern void igTextUnformatted(const char*,const char*);
extern bool igButton(const char*,XY);
API void forge_onImGuiRender(void){
    char label[96];
    if(!igCollapsingHeader_TreeNodeFlags("副营地与快速旅行",0)){
        listening=false;
        return;
    }
    igImFormatString(label,sizeof label,"键盘 / 鼠标    %s",binding);
    igTextUnformatted(label,0);
    if(listening)igTextUnformatted("请按键盘键或鼠标键，Esc 取消",0);
    else if(igButton("重新绑定##CampTravel",(XY){0,0}))listening=true;
    int choice=padIndex;
    if(installed&&!pollOriginal)igTextUnformatted("手柄输入接口未就绪，可先保存绑定",0);
    if(installed&&(!idleOriginal||!gameOriginal||!menuOriginal))igTextUnformatted("旅行菜单接口冲突，旅行已停用",0);
    if(installed&&!areaReady)igTextUnformatted("区域接口冲突，旅行已停用，请检查换区插件和日志",0);
    if(igCombo_Str("手柄按键##CampPad",&choice,
        "未绑定\0L3 左摇杆按下\0R3 右摇杆按下\0L\0R\0ZL\0ZR\0十字键上\0十字键下\0十字键左\0十字键右\0A\0B\0X\0Y\0减号\0加号\0",8))
        savePad((B)choice);
    if(padIndex)igTextUnformatted("十字键上下选择    A 确认    B 返回",0);
    if(padFailed)igTextUnformatted("手柄设置写入失败，本次有效，请检查 CampTravel.pad 权限",0);
    if(keyFailed)igTextUnformatted("键鼠设置写入失败，本次有效，请检查 CampTravel.key 权限",0);
}
#endif
