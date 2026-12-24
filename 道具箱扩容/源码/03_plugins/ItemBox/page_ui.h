// Only the town item screen binds the cursor at +372 to the selection at +816.
// Native actions always see a physical index. Only rendering and cursor input
// use a virtual page. The scratch image has no live save or loadout pointers.
typedef struct {
    uint8_t head[26];
    Slot slots[CELLS];
    uint8_t unused[23026-26-CELLS*4],flags[CELLS];
    uint8_t tail[sizeof(Box)-23026-CELLS];
} PageImage;
_Static_assert(sizeof(PageImage)==sizeof(Box),"display image");
static PageImage view __attribute__((aligned(16)));
static U (*renderBox)(uintptr_t);
static U (*renderCounter)(uintptr_t);
static uintptr_t counter;
static void virtualGrid(uint8_t *g){
    *(H*)(g+26)=PAGES;*(H*)(g+28)=CELLS;
    point(g,focus);
}
static void nativeGrid(uint8_t *g,U at,U cap){
    *(H*)(g+26)=cap/100;*(H*)(g+28)=cap;
    point(g,at);
}
static void finishStep(uint8_t *g,Box *b,U cap);
static U drawCounter(uintptr_t ui){
    if(!boxGrid || counter!=ui || drawing || !CURRENT || !managed(CURRENT,1) ||
       *(uint8_t**)(ui+124)!=boxGrid) return renderCounter(ui);
    U cap=capacity();
    finishStep(boxGrid,CURRENT,cap);
    U at=cursor(boxGrid);
    virtualGrid(boxGrid);
    U result=renderCounter(ui);
    nativeGrid(boxGrid,at,cap);
    return result;
}
static U (*navigate)(uint8_t*,U);
static U (*exchange)(Box*,U,U);
static void (*filter)(Box*,U,U);
static U lastMode,lastArg;
static U *mark,*second;
static U marked(U *p){return p?*p:0xffff;}
static U virtualMark(Box *b,U cap,U i){
    if(i>=cap) return 0xffff;
    U id=b->slots[i].id;
    if(id<TYPES && position[id]) return position[id]-1;
    return selected<CELLS?selected:0xffff;
}
static void flagsFor(Box *b,U mode,U arg){
    if(b==owner){
        lastMode=mode;lastArg=arg;
        if(mode==6) selected=focus;
        else if(mode==1) selected=CELLS;
    }
    filter(b,mode,arg);
}
static U swapPositions(Box *b,U target,U source){
    if(!boxGrid || !managed(b,1) || selected>=CELLS || focus>=CELLS ||
       target!=cursor(boxGrid) || source!=marked(mark)) return exchange(b,target,source);
    locate(b,capacity());
    moveCell(selected,focus);
    point(boxGrid,source);
    physicalCursor=source;
    LOG("move cell=%u to=%u",selected,focus);
    return b->slots[target].id;
}
// MenuMouse uses LR to find the game's 10x10 hit map. Let the original
// cursor return directly to its caller, then translate before drawing.
// Only this copy can hold an index beyond the native slot array.
static uint8_t inputGrid[44] __attribute__((aligned(4)));
static void finishStep(uint8_t *g,Box *b,U cap){
    if(g!=pendingGrid) return;
    pendingGrid=NULL;
    if(cursor(g)!=physicalCursor) return;
    *(U*)(g+8)=*(U*)(inputGrid+8);
    U dest=cursor(inputGrid);
    if(dest>=CELLS || dest==focus) return;
    locate(b,cap);
    U id=cell[dest];
    bool change=!physical[id] && (id || emptySlot==cap);
    U at=materialize(b,cap,id,marked(mark),marked(second));
    if(at>=cap) return;
    if(change && lastMode<=6) filter(b,lastMode,lastArg);
    if(dest/100!=focus/100) LOG("page %u -> %u",focus/100+1,dest/100+1);
    physicalCursor=at;focus=dest;
    point(g,at);
}
static __attribute__((noinline)) uint8_t *prepareStep(uint8_t *g){
    Box *b=CURRENT;
    if(g!=boxGrid || !b || !managed(b,1) || g[22]!=10 || g[23]!=10) return g;
    U cap=capacity();
    if(*(H*)(g+28)!=cap || cursor(g)>=cap) return g;
    finishStep(g,b,cap);
    U previous=cursor(g);
    if(previous!=physicalCursor){
        locate(b,cap);
        U id=b->slots[previous].id;
        focus=id<TYPES && position[id]?position[id]-1u:previous;
        physicalCursor=previous;
    }
    for(U i=0;i<sizeof inputGrid;i++) inputGrid[i]=g[i];
    virtualGrid(inputGrid);
    pendingGrid=g;
    return inputGrid;
}
static U step(uint8_t *g,U keys){
    return navigate(prepareStep(g),keys);
}
static U drawPages(uintptr_t ui){
    uint8_t *g=*(uint8_t**)(ui+88);
    U mode=*(U*)(ui+80);
    Box *b=CURRENT;
    if(!g || mode>5 || *(uint8_t**)(ui+100)!=g+444 || g[22]!=10 || g[23]!=10 ||
       !b || drawing || !managed(b,1)) return renderBox(ui);
    U cap=capacity(),at=cursor(g);
    if(at>=cap || *(H*)(g+28)!=cap || *(H*)(g+26)!=cap/100) return renderBox(ui);
    counter=*(uintptr_t*)(ui+92);
    if(boxGrid!=g){
        boxGrid=g;pendingGrid=NULL;physicalCursor=CELLS;selected=CELLS;
        LOG("grid physical=%u pages=%u mode=%u",cap,PAGES,mode);
    }
    mark=(U*)(g+444);
    second=mode==4?*(U**)(ui+104):NULL;
    finishStep(g,b,cap);
    at=cursor(g);
    if(mode==3) return renderBox(ui); // native sorting preview always uses page zero
    locate(b,cap);
    if(at!=physicalCursor || cell[focus]!=b->slots[at].id){
        physicalCursor=at;
        U id=b->slots[at].id;
        focus=id<TYPES && position[id]?position[id]-1u:at;
        if(!id && cell[focus]){
            focus=0;
            while(focus<CELLS && cell[focus]) focus++;
        }
    }
    U start=focus/100*100;
    for(U i=start;i<start+100;i++){
        U id=cell[i],k=physical[id];
        if(k){
            view.slots[i]=b->slots[k-1];
            view.flags[i]=*((uint8_t*)b+23026+k-1);
        }else if(id){
            view.slots[i]=extra[stored[id]-1];
            view.flags[i]=1;
        }else{
            view.slots[i]=(Slot){0,0};
            view.flags[i]=lastMode==1 || (lastMode==6 && selected<CELLS && cell[selected]);
        }
    }
    U firstIndex=marked(mark),secondIndex=marked(second);
    *mark=virtualMark(b,cap,firstIndex);
    if(second) *second=virtualMark(b,cap,secondIndex);
    virtualGrid(g);
    drawing=true;
    GAMEBOX=(Box*)&view;
    U result=renderBox(ui);
    GAMEBOX=b;
    drawing=false;
    nativeGrid(g,at,cap);
    *mark=firstIndex;
    if(second) *second=secondIndex;
    return result;
}
