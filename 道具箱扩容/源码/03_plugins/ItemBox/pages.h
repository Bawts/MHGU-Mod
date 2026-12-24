// Locations are 1-based so zero always means unplaced. No virtual index
// is passed to native inventory logic or written into the game save.
enum { TYPES=2991, PAGES=50, CELLS=PAGES*100 };
static H position[TYPES],cell[CELLS],physical[TYPES],stored[TYPES];
static U focus,selected,emptySlot,physicalCursor;
static uint8_t *boxGrid,*pendingGrid;
static void resetPages(void){
    for(U i=0;i<TYPES;i++) position[i]=0;
    focus=0;selected=CELLS;boxGrid=pendingGrid=NULL;
}
static void locate(Box *b,U cap){
    for(U i=0;i<TYPES;i++) physical[i]=stored[i]=0;
    for(U i=0;i<CELLS;i++) cell[i]=0;
    emptySlot=cap;
    for(U i=0;i<cap;i++){
        U id=b->slots[i].id;
        if(!id && emptySlot==cap) emptySlot=i;
        if(id && id<TYPES) physical[id]=i+1;
    }
    for(U i=0;i<EXTRA;i++){
        U id=extra[i].id;
        if(id && id<TYPES) stored[id]=i+1;
    }
    for(U id=1;id<TYPES;id++){
        U p=position[id];
        if(!p) continue;
        if((!physical[id] && !stored[id]) || p>CELLS || cell[p-1]) position[id]=0;
        else cell[p-1]=id;
    }
    U next=0;
    for(U i=0;i<cap+EXTRA;i++){
        U id=i<cap?b->slots[i].id:extra[i-cap].id;
        if(!id || id>=TYPES || position[id]) continue;
        U p=i;
        if(i>=cap || cell[i]){
            while(next<CELLS && cell[next]) next++;
            p=next;
        }
        if(p<CELLS){cell[p]=id;position[id]=p+1;}
    }
}
static void moveCell(U from,U to){
    if(from>=CELLS || to>=CELLS || from==to) return;
    H a=cell[from],b=cell[to];
    if(a) position[a]=to+1;
    if(b) position[b]=from+1;
    cell[to]=a;cell[from]=b;
    dirty=true;
}
static U cursor(const uint8_t *g){
    return *(const H*)(g+24)*100u+g[21]*10u+g[20];
}
static void point(uint8_t *g,U i){
    *(H*)(g+24)=i/100;g[21]=(i/10)%10;g[20]=i%10;
}
// Only needed past the native type limit. Keep both marked ingredients pinned.
static U materialize(Box *b,U cap,U id,U pin,U pin2){
    if(id>=TYPES || (id && !stored[id] && !physical[id])) return cap;
    if(physical[id]) return physical[id]-1;
    U i=emptySlot;
    if(i>=cap){
        while(i && (i-1==pin || i-1==pin2)) i--;
        if(!i) return cap;
        i--;
        Slot *s=&b->slots[i];
        if(!validItem(*s,99)) return cap;
        U j=stored[s->id]?stored[s->id]-1u:0;
        if(!stored[s->id]) while(j<EXTRA && extra[j].id) j++;
        if(j==EXTRA || extra[j].qty+s->qty>LIMIT) return cap;
        physical[s->id]=0;
        stored[s->id]=j+1;
        moveStack(s,&extra[j],1,LIMIT,99);
    }
    if(id){
        moveStack(&extra[stored[id]-1],&b->slots[i],1,99,99);
        physical[id]=i+1;
        if(!extra[stored[id]-1].id) stored[id]=0;
    }
    emptySlot=cap;
    return i;
}
static void fillHoles(Box *b,U cap){
    locate(b,cap);
    U i=emptySlot;
    for(U j=0;j<EXTRA && i<cap;j++){
        U id=extra[j].id;
        if(!id || id>=TYPES || physical[id]) continue;
        moveStack(&extra[j],&b->slots[i],1,99,99);
        physical[id]=i+1;
        do{i++;}while(i<cap && b->slots[i].id);
    }
}
