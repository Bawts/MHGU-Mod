// Paired pouch + box material APIs. Never return a synthetic native slot index.
static int (*originalTotal)(U);
static int (*originalEnough)(U,int);
static int (*originalSpend)(U,int);
static int (*originalOne)(U);
static bool preview;
static bool available(U id){
    return id && id<=2990 && ready && !busy && !preview && !locked && !storageError &&
           character<3 && saving==3 && owner && CURRENT==owner;
}
static int reserveCount(U id){
    int count=0;
    for(U i=0;i<EXTRA;i++) if(extra[i].id==id) count+=extra[i].qty;
    return count;
}
static int materialTotal(U id){
    int total=originalTotal(id);
    if(!available(id) || total>=9999) return total;
    total+=reserveCount(id);
    return total>9999?9999:total;
}
static int enough(U id,int required){
    if(originalEnough(id,required)) return 1;
    return required>0 && available(id) && originalTotal(id)+reserveCount(id)>=required;
}
static int consumeExtra(U id,int missing){
    if(missing<=0 || !available(id)) return missing;
    int initial=missing;
    for(U i=0;i<EXTRA && missing;i++){
        Slot *s=&extra[i];
        if(s->id!=id) continue;
        int n=s->qty<missing?s->qty:missing;
        s->qty-=n;
        if(!s->qty) s->id=0;
        missing-=n;
    }
    if(missing<initial){
        dirty=true;
        LOG("material id=%u reserve=%d missing=%d",id,initial-missing,missing);
    }
    return missing;
}
static int spend(U id,int required){
    int rest=consumeExtra(id,required);
    return rest>0?originalSpend(id,rest):rest;
}
static int spendOne(U id){
    return consumeExtra(id,1)?originalOne(id):0;
}
