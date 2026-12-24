enum { EXTRA=5000, LIMIT=9999, NONE=3 };
static Slot extra[EXTRA];
static U character=NONE;
static bool locked,dirty,storageError;
static void clearExtra(void){
    for(U i=0;i<EXTRA;i++) extra[i]=(Slot){0,0};
    character=NONE;
    dirty=locked=storageError=false;
}
static bool validItem(Slot s,U limit){
    return s.id && s.id<=2990 && s.qty && s.qty<=limit;
}
// Partial moves leave the part that did not fit in the source.
static U moveStack(Slot *src,Slot *to,U size,U limit,U amount){
    if(!validItem(*src,limit==99?LIMIT:99)) return 0;
    U left=amount<src->qty?amount:src->qty,initial=left;
    for(U pass=0;pass<2 && left;pass++){
        for(U i=0;i<size && left;i++){
            Slot *d=&to[i];
            if(pass==0 ? d->id!=src->id || d->qty>=limit : d->id || d->qty) continue;
            U n=limit-d->qty;
            if(n>left) n=left;
            d->id=src->id; d->qty+=n; left-=n;
        }
    }
    U moved=initial-left;
    src->qty-=moved;
    if(!src->qty) src->id=0;
    if(moved) dirty=true;
    return moved;
}
// Keep one ordinary slot per type. Retain all legacy quantities, even above LIMIT.
static void mergeStacks(Slot *slots,U count,bool compact){
    static H first[2991];
    for(U i=0;i<2991;i++) first[i]=0;
    for(U i=0;i<count;i++){
        Slot *s=&slots[i];
        if(!validItem(*s,99)) continue;
        if(!first[s->id]){first[s->id]=i+1;continue;}
        Slot *target=&slots[first[s->id]-1];
        moveStack(s,target,1,99,99);
        if(s->qty) moveStack(s,extra,EXTRA,LIMIT,99);
    }
    U freeSlot=0;
    for(U i=0;i<EXTRA;i++){
        Slot *s=&extra[i];
        if(!validItem(*s,LIMIT)) continue;
        if(!first[s->id]){
            if(!compact) continue;
            while(freeSlot<count && slots[freeSlot].id) freeSlot++;
            if(freeSlot==count) continue;
            first[s->id]=freeSlot+1;
        }
        moveStack(s,&slots[first[s->id]-1],1,99,99);
    }
    if(compact){
        U dest=0;
        for(U i=0;i<count;i++) if(slots[i].id){
            if(dest!=i){slots[dest]=slots[i];slots[i]=(Slot){0,0};}
            dest++;
        }
    }
}
