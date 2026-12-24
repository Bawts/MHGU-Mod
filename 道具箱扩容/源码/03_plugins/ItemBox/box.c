#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint32_t U;
typedef uint16_t H;
typedef struct { H id,qty; } Slot;
typedef struct {
    uint8_t header[26];
    Slot slots[2300];
    uint8_t scratch[25332-9226];
    uint8_t sets[4080];
} Box;
_Static_assert(sizeof(Box)==0x72e4 && offsetof(Box,slots)==26 &&
               offsetof(Box,sets)==25332,"sItemBox layout");
typedef U (*Codec)(Box*,void*);
static Codec readBox,writeBox;
static U (*add)(Box*,U,U,U*);
static U (*take)(Box*,U,U);
static U (*sortCommit)(Box*);
static Box mirror __attribute__((aligned(16)));
static Box *owner;
static bool ready,busy;
static U edits,adds,takes,sorts;
#ifndef TEST
#define API __attribute__((visibility("default")))
typedef struct { H major,minor,patch; char name[64]; } Init;
extern U forge_mem_getMainTextAddr(void);
extern void forge_hook_create(U*,void*,void*,void**);
extern void forge_log(int,const char*,...);
#define LOG(...) forge_log(1,"[ItemBox] " __VA_ARGS__)
static U base;
static bool drawing;
#define GAMEBOX (*(Box* volatile *)(uintptr_t)(base+0x1858438))
#define CURRENT (drawing?owner:GAMEBOX)
#else
static Box *CURRENT;
#endif

static bool enter(Box *b){
    if(!ready || !b || b!=CURRENT || busy) return false;
    busy=true;
    return true;
}
static bool different(Slot a,Slot b){return a.id!=b.id || a.qty!=b.qty;}
#include "expand.h"
#include "pages.h"
#ifdef TEST
static U expectedIdentity(void);
#endif
static U capacity(void);
#include "storage.h"
#include "materials.h"
#include "native.h"
// Native UI, loadouts and undo may write the live array between calls.
static void syncSlots(Box *b){
    for(U i=0;i<2300;i++){
        Slot live=b->slots[i];
        if(owner==b && different(live,mirror.slots[i])) edits++;
        mirror.slots[i]=live;
    }
    owner=b;
}
static void report(const char *event){
    U occupied=0,total=0,hash=2166136261u;
    for(U i=0;i<2300;i++){
        Slot s=mirror.slots[i];
        occupied+=s.id!=0;
        total+=s.qty;
        hash=(hash^(s.id|((U)s.qty<<16)))*16777619u;
    }
    LOG("%s slots=%u total=%u hash=%08x add=%u take=%u sort=%u resync=%u",
        event,occupied,total,hash,adds,takes,sorts,edits);
}
// These two codecs touch only slots and the 24 loadouts, never the object header.
static U loadItems(Box *b,void *stream){
    if(!enter(b)) return readBox(b,stream);
    Stream *s=stream;
    U slot=slotOf(s);
    U identity=slot<3 ? hashBytes(s->cursor-632,36) : 0;
    U result=readBox(&mirror,stream);
    clearExtra();resetPages();
    if(slot<3 && saving==3) restore(slot,identity);
    else LOG("nonstandard load, native only");
    if(character<3 && !locked) mergeStacks(mirror.slots,2300,false);
    for(U i=0;i<2300;i++) b->slots[i]=mirror.slots[i];
    for(U i=0;i<sizeof b->sets;i++) b->sets[i]=mirror.sets[i];
    owner=b;
    edits=adds=takes=sorts=0;
    report("load");
    busy=false;
    return result;
}
static U saveItems(Box *b,void *stream){
    if(!enter(b)) return writeBox(b,stream);
    syncSlots(b);
    for(U i=0;i<sizeof b->sets;i++) mirror.sets[i]=b->sets[i];
    Stream *s=stream;
    if(saving<3 && slotOf(s)==saving){
        U identity=hashBytes(s->cursor-632,36);
        bool changed=identity!=pending.identity;
        for(U i=0;i<2300;i++) if(different(pending.items[i],mirror.slots[i])) changed=true;
        if(changed) snapshot(saving,identity);
        staged=!changed || persist(nextFile[saving]);
    }
    U result=writeBox(&mirror,stream);
    report("serialize");
    busy=false;
    return result;
}
// 1990DC and 1995B4 only change slots and the external discovery flags.
static void commit(Box *b){
    for(U i=0;i<2300;i++)
        if(different(b->slots[i],mirror.slots[i])) b->slots[i]=mirror.slots[i];
    busy=false;
}
static U deposit(Box *b,U id,U qty,U *index){
    if(qty && qty<=99 && managed(b,id)){
        U size=capacity();
        if(qty>LIMIT-totalInBox(b,id,size)) return 5;
        bool open=false;
        for(U i=0;i<size;i++){
            if(!b->slots[i].id) open=true;
            if(b->slots[i].id!=id) continue;
            open=true;
            Slot *s=&b->slots[i];
            if(s->qty>99) return 5;
            U native=99-s->qty;
            if(qty<=native) break;
            Slot overflow={id,qty-native};
            U target=EXTRA;
            for(U j=0;j<EXTRA;j++){
                if(extra[j].id==id && extra[j].qty+overflow.qty<=LIMIT){target=j;break;}
                if(!extra[j].id && target==EXTRA) target=j;
            }
            if(target==EXTRA) return 5;
            s->qty=99;
            extra[target].id=id;
            extra[target].qty+=overflow.qty;
            dirty=true;
            if(index) *index=i;
            if(++adds==1) LOG("overflow id=%u qty=%u",id,overflow.qty);
            return 1;
        }
        if(!open){
            locate(b,size);
            U pin=selected<CELLS && cell[selected]?physical[cell[selected]]-1u:size;
            if(materialize(b,size,0,pin,physicalCursor)>=size) return 5;
        }
    }
    if(!enter(b)) return add(b,id,qty,index);
    syncSlots(b);
    U result=add(&mirror,id,qty,index);
    commit(b);
    if(++adds==1) LOG("deposit active");
    return result;
}
static U depositPartial(Box *b,U id,U qty,U *index,U *remaining){
    if(!managed(b,id)) return partial(b,id,qty,index,remaining);
    U n=room(b,id);
    if(n>qty) n=qty;
    U result=n?deposit(b,id,n,index):8;
    if(remaining) *remaining=result>=5?qty:qty-n;
    return result;
}
static U withdraw(Box *b,U id,U qty){
    if(qty && qty<=65535 && managed(b,id)){
        qty=consumeExtra(id,qty);
        if(!qty) return 0;
    }
    if(!enter(b)) return take(b,id,qty);
    syncSlots(b);
    U result=take(&mirror,id,qty);
    commit(b);
    if(++takes==1) LOG("withdraw active");
    return result;
}
static U sorted(Box *b){
    U result=sortCommit(b);
    if(managed(b,1)) {mergeStacks(b->slots,capacity(),true);resetPages();}
    if(enter(b)){
        syncSlots(b);
        if(++sorts==1) report("sorted");
        busy=false;
    }
    return result;
}
#ifndef TEST

#include "page_ui.h"
API void forge_onLoad(Init *out){
    out->major=0; out->minor=5; out->patch=5;
    const char name[]="ItemBox P5.5";
    for(U i=0;i<sizeof name;i++) out->name[i]=name[i];
}
API void forge_onInit(void){base=forge_mem_getMainTextAddr();}
API void forge_onUpdate(float dt){
    (void)dt;
    static U hooks[24][6];
    static bool installed;
    if(installed || !base) return;
    installed=true;
    #define CHECK(x,a,b) if(*(U*)(base+x)!=a || *(U*)(base+x+4)!=b){LOG("disabled: entry mismatch " #x);return;}
    CHECK(0x19a4ec,0xe92d48f0,0xe1a05000)
    CHECK(0x19a55c,0xe92d41f0,0xe1a08000)
    CHECK(0x1990dc,0xe92d4ff0,0xe24dd014)
    CHECK(0x1995b4,0xe92d4ff0,0xe24dd004)
    CHECK(0x199d6c,0xe92d47f0,0xe1a04000)
    CHECK(0x3e0980,0xe92d41f0,0xe24dd018)
    CHECK(0x198f04,0xe92d4010,0xe59f0030)
    CHECK(0x275a30,0xe3091c5c,0xe7d02001)
    CHECK(0x54fe8c,0xe92d4830,0xe1a04000)
    CHECK(0x54ff2c,0xe92d4070,0xe1a05000)
    CHECK(0x54ff80,0xe92d4070,0xe1a04000)
    CHECK(0x55003c,0xe92d4830,0xe1a04000)
    CHECK(0x19956c,0xe92d4070,0xe1a06000)
    CHECK(0x199390,0xe92d4ff0,0xe24dd004)
    CHECK(0x19945c,0xe92d4ff0,0xe24dd00c)
    CHECK(0x5b87fc,0xe92d41f0,0xe24dd008)
    CHECK(0x5b8f38,0xe92d4bf0,0xe24dd008)
    CHECK(0x56fde0,0xe92d41f0,0xe24dd040)
    CHECK(0x6684a0,0xe92d4ff0,0xe24dd00c)
    CHECK(0x668da8,0xe92d48f0,0xe24dd008)
    CHECK(0x5cf514,0xe92d4bf0,0xe24dd010)
    CHECK(0x5ced3c,0xe92d4ff0,0xe24dd054)
    CHECK(0x1938bc,0xe5900020,0xeafffc50)
    CHECK(0x56e6fc,0xe5900024,0xeaff6241)
    CHECK(0x560e90,0xe59f0008,0xe79f0000)
    CHECK(0x5530b8,0xe3a02000,0xe5802008)
    CHECK(0x5b68fc,0xe92d4010,0xe1a04000)
    CHECK(0x199e00,0xe92d48f0,0xe1a05000)
    CHECK(0x199e98,0xe92d4ff0,0xe24dd00c)
    CHECK(0x600ec8,0xe92d47f0,0xe24dd048)
    #define INSTALL(n,x,fn,orig) forge_hook_create(hooks[n],(void*)(base+x),fn,(void**)&orig)
    INSTALL(0,0x19a4ec,loadItems,readBox);
    INSTALL(1,0x19a55c,saveItems,writeBox);
    INSTALL(2,0x1990dc,deposit,add);
    INSTALL(3,0x1995b4,withdraw,take);
    INSTALL(4,0x199d6c,sorted,sortCommit);
    INSTALL(5,0x3e0980,saveConfirmed,saveGame);
    INSTALL(6,0x54fe8c,materialTotal,originalTotal);
    INSTALL(7,0x54ff2c,enough,originalEnough);
    INSTALL(8,0x54ff80,spend,originalSpend);
    INSTALL(9,0x55003c,spendOne,originalOne);
    INSTALL(10,0x19956c,bySlot,takeSlot);
    INSTALL(11,0x199390,room,space);
    INSTALL(12,0x19945c,depositPartial,partial);
    INSTALL(13,0x5b87fc,drawDetails,details);
    INSTALL(14,0x5b8f38,drawSummary,summary);
    INSTALL(15,0x6684a0,simulateA,previewA);
    INSTALL(16,0x668da8,simulateB,previewB);
    INSTALL(17,0x5cf514,drawIngredient,ingredient);
    INSTALL(18,0x5ced3c,drawProduct,product);
    INSTALL(19,0x5530b8,step,navigate);
    INSTALL(20,0x5b68fc,drawPages,renderBox);
    INSTALL(21,0x199e00,swapPositions,exchange);
    INSTALL(22,0x199e98,flagsFor,filter);
    INSTALL(23,0x600ec8,drawCounter,renderCounter);
    ready=renderCounter && navigate && renderBox && exchange && filter && ingredient && product && takeSlot && space && partial && details && summary && previewA && previewB &&
          originalTotal && originalEnough && originalSpend && originalOne &&
          saveGame && readBox && writeBox && add && take && sortCommit;
    LOG("P5.5 ready=%u",ready);
}
#endif
