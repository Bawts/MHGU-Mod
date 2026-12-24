#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#define TEST
#define LOG(...) do{printf(__VA_ARGS__);puts("");}while(0)
#include <stdint.h>
#include <stdbool.h>
#include <direct.h>
#include <errno.h>
static FILE *file;
static int failWrite,failMount,failOpen,mounted,scoped;
static bool forge_fs_mountSaveData(void){
    assert(!mounted);
    mounted=!failMount;return mounted;
}
static void forge_fs_unmountSaveData(void){
    assert(mounted && !scoped && !file);mounted=0;
}
static void disableAbort(unsigned *old){assert(!scoped);*old=7;scoped=1;}
static void restoreContext(unsigned old){assert(scoped && old==7);scoped=0;}
static const char *hostPath(const char *path){
    assert(!strncmp(path,"savedata:/ItemBox",17));
    return path+10;
}
static unsigned makeDir(const char *path){
    return !_mkdir(hostPath(path))?0:errno==EEXIST?0x402:1;
}
static unsigned createFile(const char *path,int64_t size){
    FILE *f=fopen(hostPath(path),"wb");
    if(!f) return 1;
    int rc=_chsize_s(_fileno(f),size);
    return fclose(f) || rc;
}
static unsigned openFile(unsigned *h,const char *path,unsigned mode){
    assert(!file && mounted && scoped);
    if(failOpen) return 0x1002;
    file=fopen(hostPath(path),mode==1?"rb":"r+b");
    if(!file) return errno==ENOENT?0x202:1;
    *h=1;return 0;
}
static unsigned fileSize(int64_t *n,unsigned h){
    assert(h && !fseek(file,0,SEEK_END));
    *n=ftell(file);rewind(file);return 0;
}
static unsigned resizeFile(unsigned h,int64_t n){
    assert(h);return _chsize_s(_fileno(file),n);
}
static unsigned readFile(unsigned h,int64_t off,void *p,unsigned n){
    assert(h && !off);return fread(p,1,n,file)!=n;
}
static unsigned writeFile(unsigned h,int64_t off,const void *p,unsigned n,const unsigned *flush){
    assert(h && !off && *flush==1);return fwrite(p,1,failWrite?n/2:n,file)!=n;
}
static void closeFile(unsigned h){assert(h && !fclose(file));file=NULL;}
#include "box.c"
static unsigned char *payload;
static Box live,other;
static U decode(Box *b,void *p){
    p=payload;
    memcpy(b->slots,p,9200);
    memcpy(b->sets,(char*)p+9200,4080);
    return 123;
}
static U encode(Box *b,void *p){
    p=payload;
    memcpy(p,b->slots,9200);
    memcpy((char*)p+9200,b->sets,4080);
    return 456;
}
static U put(Box *b,U id,U n,U *index){
    assert(b==&mirror || b==&other || !ready || busy);
    if(b->slots[2299].qty+n>99) return 5;
    b->slots[2299]=(Slot){id,b->slots[2299].qty+n};
    if(index) *index=2299;
    return 1;
}
static U get(Box *b,U id,U n){
    assert(b==&mirror && b->slots[2299].id==id);
    return b->slots[2299].qty-=n;
}
static U swap(Box *b){
    Slot tmp=b->slots[0]; b->slots[0]=b->slots[2299]; b->slots[2299]=tmp;
    return 2300;
}
static Stream stream;
static U expectedIdentity(void){return hashBytes(stream.cursor-632,36);}
static U success;
static U simulateSave(void *manager,U slot){
    assert(manager==&live && slot==saving);
    assert(saveItems(&live,&stream)==456);
    return success;
}
static int stock;
static int totalOf(U id){return id==1?stock:0;}
static int checkStock(U id,int n){return totalOf(id)>=n;}
static int spendStock(U id,int n){
    int used=totalOf(id)<n?totalOf(id):n;
    stock-=used;
    return n-used;
}
static int useOne(U id){return spendStock(id,1)?-1:0;}
static U decSlot(Box *b,U i,H n){
    assert(b->slots[i].qty>=n);
    if(!(b->slots[i].qty-=n)) b->slots[i].id=0;
    return 1;
}
static void testMaterials(void){
    originalTotal=totalOf; originalEnough=checkStock;
    originalSpend=spendStock; originalOne=useOne;
    clearExtra();character=0;stock=3;
    extra[0]=(Slot){1,4};extra[4999]=(Slot){1,5};
    assert(materialTotal(1)==12 && enough(1,12) && !enough(1,13));
    assert(spend(1,2)==0 && stock==3 && dirty);
    assert(spend(1,6)==0 && stock==3 && !extra[0].id && extra[4999].qty==1 && dirty);
    assert(!spendOne(1) && !extra[4999].qty && stock==3);
    stock=0;extra[4999]=(Slot){1,3};
    locked=true;
    assert(!materialTotal(1) && !enough(1,1) && spendOne(1)==-1 && spend(1,3)==3);
    locked=false;
    assert(spend(1,5)==2 && !extra[4999].id && spendOne(1)==-1);
    assert(spendOne(0)==-1);
    extra[0]=(Slot){1,9999};extra[1]=(Slot){1,1};
    assert(materialTotal(1)==9999 && enough(1,10000) && !enough(1,10001));
    assert(!spend(1,10000) && !materialTotal(1));
    puts("PASS mixed material deductions, lock, single, insufficient, multi-stack");
}
static bool drawing;
static Box *GAMEBOX;
#include "page_ui.h"
static U mockRender(uintptr_t ui){
    (void)ui;
    assert(drawing && GAMEBOX==(Box*)&view && cursor(boxGrid)==focus);
    assert(view.slots[focus].id==cell[focus] && *(H*)(boxGrid+26)==50);
    return 1;
}
static U mockNavigate(uint8_t *g,U dest){
    assert(*(H*)(g+28)==5000 && cursor(g)==focus);
    point(g,dest);
    return 1;
}
static U mockCounter(uintptr_t ui){
    assert(ui==counter && cursor(boxGrid)==4999 && *(H*)(boxGrid+26)==50);
    return 1;
}
static void mockFilter(Box *b,U mode,U arg){
    assert(b==&live && (mode==1 || mode==6) && !arg);
}
static void testGrid(void){
    static uint8_t grid[452],ui[144],label[144];
    grid[22]=grid[23]=10;
    nativeGrid(grid,0,2300);
    *(uint8_t**)(ui+88)=grid;
    *(uint8_t**)(ui+100)=grid+444;
    *(uint8_t**)(label+124)=grid;
    renderBox=mockRender;navigate=mockNavigate;filter=mockFilter;renderCounter=mockCounter;
    assert(drawPages((uintptr_t)ui) && focus==0 && GAMEBOX==&live);
    for(U row=0;row<10;row++){
        U dest=row*10+7;
        assert(step(grid,dest) && pendingGrid==grid && cursor(grid)<2300);
        assert(drawPages((uintptr_t)ui) && focus==dest && !pendingGrid);
    }
    assert(step(grid,0) && drawPages((uintptr_t)ui) && focus==0);
    puts("PASS mouse grid rows 1-10 and return to first slot");
    flagsFor(&live,6,0);
    assert(step(grid,4999) && cursor(grid)==0 && *(H*)(grid+26)==23);
    assert(drawPages((uintptr_t)ui) && cursor(grid)==2 && !cell[4999]);
    assert(!swapPositions(&live,2,0) && cursor(grid)==0);
    flagsFor(&live,1,0);
    assert(drawPages((uintptr_t)ui) && cell[4999]==271 && !cell[0]);
    counter=(uintptr_t)label;
    assert(drawCounter(counter) && !cursor(grid) && *(H*)(grid+28)==2300);
    assert(step(grid,0) && drawPages((uintptr_t)ui) && cursor(grid)==2);
    counter=(uintptr_t)label;
    assert(step(grid,4999) && drawCounter(counter) && !cursor(grid));
    assert(live.slots[0].id==271 && boxDisplay(271)==2074);
    puts("PASS UI page 50, counter, native cursor restoration, manual move");
}
static void testPages(void){
    clearExtra();resetPages();character=0;
    memset(&live,0,sizeof live);
    owner=CURRENT=&live;
    live.slots[0]=(Slot){271,99};extra[0]=(Slot){271,1975};
    live.slots[1]=(Slot){9,86};
    uint8_t g[36]={0};
    for(U i=0;i<CELLS;i++){point(g,i);assert(cursor(g)==i);}
    locate(&live,1700);
    moveCell(0,4999);
    moveCell(1,4999);
    locate(&live,1700);
    assert(cell[1]==271 && cell[4999]==9 && !cell[0]);
    moveCell(1,4999);
    syncSlots(&live);
    snapshot(0,123);
    assert(persist(0));
    clearExtra();resetPages();restore(0,123);locate(&live,1700);
    assert(!locked && cell[4999]==271 && physical[271]==1 && boxDisplay(271)==2074);
    snapshot(0,123);
    FILE *legacy=fopen(hostPath(pathFor(0,0)),"wb");
    assert(legacy && fwrite(&pending,1,29216,legacy)==29216 && !fclose(legacy));
    clearExtra();resetPages();restore(0,123);locate(&live,1700);
    assert(!locked && cell[0]==271 && !cell[4999] && boxDisplay(271)==2074);
    snapshot(0,123);
    assert(persist(0) && matches(0,NULL));
    testGrid();
    clearExtra();resetPages();character=0;
    for(U i=0;i<2300;i++) live.slots[i]=(Slot){i+1,99};
    U idx=0;
    assert(room(&live,2500)==99 && deposit(&live,2500,5,&idx)==1);
    assert(idx==2299 && boxDisplay(2300)==99 && boxDisplay(2500)==5);
    locate(&live,2300);
    assert(materialize(&live,2300,2300,2299,2298)==2297);
    assert(live.slots[2297].id==2300 && reserveCount(2298)==99);
    locate(&live,2300);
    assert(materialize(&live,2300,0,2299,2298)==2297);
    fillHoles(&live,2300);
    for(U i=1;i<=2300;i++) assert(boxDisplay(i)==99);
    assert(boxDisplay(2500)==5 && live.slots[2297].id);
    puts("PASS 50 pages, swap, save/reload, P4.1 migration, full box, pinning and refill");
}
int main(void){
    unsigned char data[13280],out[13280];
    readBox=decode;writeBox=encode;add=put;take=get;sortCommit=swap;
    CURRENT=&live;takeSlot=decSlot;
    memset(&live,0x55,sizeof live);
    ready=true;
    _setmode(_fileno(stdin),_O_BINARY);
    int count=0;
    while(fread(data,1,sizeof data,stdin)==sizeof data){
        payload=data;
        assert(loadItems(&live,&stream)==123);
        assert(!memcmp(live.slots,data,9200) && !memcmp(live.sets,data+9200,4080));
        payload=out;
        assert(saveItems(&live,&stream)==456 && !memcmp(data,out,sizeof data));
        assert(!memcmp(live.slots,mirror.slots,9200));
        if(count==0){
            static U expected[2991];
            for(U i=0;i<2300;i++) expected[live.slots[i].id]+=live.slots[i].qty;
            mergeStacks(live.slots,2300,false);
            mergeStacks(live.slots,2300,true);
            U used=0,overflow=0;
            for(U i=0;i<2300;i++){
                Slot s=live.slots[i];
                if(!s.id) continue;
                assert(s.qty==(expected[s.id]<99?expected[s.id]:99));
                assert(totalInBox(&live,s.id,2300)==expected[s.id]);
                expected[s.id]=0; used++;
            }
            for(U i=0;i<2991;i++) assert(!expected[i]);
            for(U i=0;i<EXTRA;i++) overflow+=extra[i].qty;
            printf("Real save simulated: %u native slots, %u external items\n",used,overflow);
        }
        count++;
    }
    assert(count==4);
    ready=false;
    live.slots[2299]=(Slot){37,0};
    assert(deposit(&live,37,1,NULL)==1 && mirror.slots[2299].qty==99);
    ready=true;
    busy=true;
    assert(deposit(&live,37,1,NULL)==1 && live.slots[2299].qty==2);
    busy=false;
    live.slots[2299]=(Slot){37,98};
    live.sets[4079]=11;
    U idx=0;
    assert(deposit(&live,37,1,&idx)==1 && idx==2299);
    assert(deposit(&live,37,1,NULL)==5 && live.slots[2299].qty==99);
    assert(withdraw(&live,37,5)==94 && live.slots[2299].qty==94);
    assert(sorted(&live)==2300 && mirror.slots[0].qty==94);
    live.slots[0]=(Slot){13,27};
    payload=out;
        assert(saveItems(&live,&stream)==456 && out[13279]==11 && !memcmp(out,live.slots,9200));
    assert(deposit(&other,1,1,NULL)==1 && other.slots[2299].qty==1);
    for(U i=0;i<sizeof live.header;i++) assert(live.header[i]==0x55);
    for(U i=0;i<sizeof live.scratch;i++) assert(live.scratch[i]==0x55);
    memset((uint8_t*)&live+25328,0,4);
    static U backing[5159064/4];
    backing[4]=1024;backing[5]=20000;backing[6]=40000;
    stream.start=(uint8_t*)backing;stream.size=sizeof backing;
    stream.cursor=stream.start+1024+632;
    saveGame=simulateSave;
    memset(data,0,sizeof data);
    Slot init[]={{1,99},{1,42},{2,98},{1,3}};
    memcpy(data,init,sizeof init);
    payload=data;
    failMount=1;
    assert(loadItems(&live,&stream)==123 && locked && !mounted);
    failMount=0;failOpen=1;
    assert(loadItems(&live,&stream)==123 && locked && !mounted);
    failOpen=0;
    assert(_access("ItemBox",0)!=0);
    puts("PASS failed mount and denied read do not initialize inventory");
    assert(loadItems(&live,&stream)==123 && !locked && character==0);
    assert(!strcmp(pathFor(0,0),"savedata:/ItemBox/itembox_1_a_p3.bin"));
    assert(extra[0].qty==45 && live.slots[0].qty==99 && !live.slots[1].id);
    assert(totalInBox(&live,1,2300)==144);
    assert(deposit(&live,2,4,&idx)==1 && idx==2 && live.slots[2].qty==99 && reserveCount(2)==3);
    bySlot(&live,2,5);
    assert(!reserveCount(2) && live.slots[2].qty==97);
    bySlot(&live,0,1);
    assert(reserveCount(1)==44 && live.slots[0].qty==99);
    loadItems(&live,&stream);
    assert(extra[0].qty==45 && live.slots[2].qty==98 && matches(1,NULL));
    payload=out;success=0;
    assert(!saveConfirmed(&live,0));
    payload=data;loadItems(&live,&stream);
    assert(!locked && extra[0].qty==45);
    payload=out;success=1;
    assert(saveConfirmed(&live,0)==1 && matches(0,NULL) && !dirty);
    bySlot(&live,0,10);
    loadItems(&live,&stream);
    assert(extra[0].qty==45 && live.slots[0].qty==99);
    bySlot(&live,0,10);
    unsigned char tmp[13280];payload=tmp;
    success=0;stream.cursor[-600]=1;
    assert(!saveConfirmed(&live,0) && nextFile[0]==1);
    stream.cursor[-600]=0;payload=out;loadItems(&live,&stream);
    assert(extra[0].qty==45 && !locked);
    bySlot(&live,0,10);
    success=1;failWrite=1;payload=tmp;stream.cursor[-600]=1;
    assert(!saveConfirmed(&live,0) && nextFile[0]==1 && storageError);
    failWrite=0;
    assert(saveConfirmed(&live,0)==1 && matches(1,NULL));
    loadItems(&live,&stream);
    assert(extra[0].qty==35 && live.slots[0].qty==99);
    stream.cursor[-600]=0;payload=out;loadItems(&live,&stream);
    assert(extra[0].qty==45 && nextFile[0]==1);
    stream.cursor[-600]=1;
    FILE *bad=fopen(hostPath(pathFor(0,1)),"r+b");
    assert(bad && !fseek(bad,9212,SEEK_SET) && fputc(0,bad)==0 && !fclose(bad));
    payload=tmp;loadItems(&live,&stream);
    assert(locked && !extra[0].qty && live.slots[0].qty==99);
    for(U i=1;i<3;i++){
        stream.cursor=stream.start+backing[4+i]+632;
        assert(slotOf(&stream)==i);
        loadItems(&live,&stream);
        assert(!locked && !extra[0].id);
        assert(saveConfirmed(&live,i)==1 && disk.slot==i);
        stream.cursor[-632]=1;
        loadItems(&live,&stream);
        assert(locked);
    }
    stream.cursor++;
    assert(slotOf(&stream)==3);
    for(U i=0;i<5000;i++) extra[i]=(Slot){2,9999};
    snapshot(2,99);
    assert(persist(0) && disk.reserve[4999].qty==9999);
    extra[4999]=(Slot){3,9998};
    Slot src={3,99};
    assert(moveStack(&src,extra,5000,9999,99)==1 && src.qty==98 && extra[4999].qty==9999);
    assert(!moveStack(&src,extra,5000,9999,99));
    for(U i=0;i<2300;i++) live.slots[i]=(Slot){1,99};
    live.slots[2299]=(Slot){3,98};
    assert(moveStack(&extra[4999],live.slots,2300,99,9999)==1 && extra[4999].qty==9998);
    assert(!moveStack(&extra[4999],live.slots,2300,99,9999));
    memset(live.slots,0,sizeof live.slots);
    extra[4999].qty=9999;
    assert(moveStack(&extra[4999],live.slots,2300,99,9999)==9999);
    assert(live.slots[100].qty==99 && !live.slots[101].id && !extra[4999].id);
    clearExtra();character=0;
    memset(live.slots,0,sizeof live.slots);
    live.slots[0]=(Slot){1,99};extra[0]=(Slot){1,9898};
    U rem=0;
    assert(room(&live,1)==2 && depositPartial(&live,1,5,&idx,&rem)==1 && rem==3);
    assert(totalInBox(&live,1,2300)==9999 && !room(&live,1));
    assert(deposit(&live,1,1,NULL)==5);
    withdraw(&live,1,12);
    assert(extra[0].qty==9888 && live.slots[0].qty==99);
    clearExtra();character=0;
    memset(live.slots,0,sizeof live.slots);
    live.slots[0]=(Slot){271,99};extra[0]=(Slot){271,1996};
    live.slots[1]=(Slot){9,86};
    live.slots[2]=(Slot){10,99};extra[1]=(Slot){10,379};
    assert(boxDisplay(271)==2095 && fullColor(boxDisplay(271))==0);
    extra[0].qty=1975;
    assert(boxDisplay(271)==2074 && boxDisplay(9)==86 && boxDisplay(10)==478);
    assert(!fullColor(99) && !fullColor(9998) && fullColor(9999)==3);
    assert(!boxDisplay(0) && !boxDisplay(2991));
    locked=true;assert(!boxDisplay(271));
    puts("PASS box color 99/2095/9998/9999 and recipe counts 86/2074/478");
    testMaterials();
    testPages();
    printf("PASS 5000 slots, 9999 split, partial, rollback, failure, corruption, identity, 3 slots\n");
    printf("PASS %d round trips, direct writes, boundary, sorting, isolation, guards\n",count);
}
