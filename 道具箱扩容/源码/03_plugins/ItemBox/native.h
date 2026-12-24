static U (*takeSlot)(Box*,U,H);
static U (*space)(Box*,U);
static U (*partial)(Box*,U,U,U*,U*);
#ifndef TEST
static U capacity(void){return ((U(*)(void))(base+0x198f04))();}
#else
static U capacity(void){return 2300;}
#endif
static bool managed(Box *b,U id){
    return b==owner && available(id) && !*(U*)((uint8_t*)b+25328);
}
static U totalInBox(Box *b,U id,U size){
    U n=reserveCount(id);
    for(U i=0;i<size;i++) if(b->slots[i].id==id) n+=b->slots[i].qty;
    return n>LIMIT?LIMIT:n;
}
static U room(Box *b,U id){
    if(!managed(b,id)) return space(b,id);
    U left=LIMIT-totalInBox(b,id,capacity());
    return left>99?99:left;
}
static U bySlot(Box *b,U index,H qty){
    if(index<2300 && managed(b,b->slots[index].id) && qty<=99){
        qty=consumeExtra(b->slots[index].id,qty);
        if(!qty) return (U)(uintptr_t)b+4*index;
    }
    return takeSlot(b,index,qty);
}
static U fullColor(U count){return count>=LIMIT?3:0;}
static U boxDisplay(U id){
    Box *b=CURRENT;
    return b && managed(b,id)?totalInBox(b,id,2300):0;
}
// The native code uses short-lived inventory copies to preview transactions.
#ifndef TEST
static void (*previewA)(U,H);
static void (*previewB)(U);
static void simulateA(U ui,H n){
    bool old=preview;preview=true;previewA(ui,n);preview=old;
}
static void simulateB(U ui){
    bool old=preview;preview=true;previewB(ui);preview=old;
}
static U (*details)(U,U,U);
static U (*summary)(U,U,U,U,U,U);
static U displayCount(U index){
    Box *b=CURRENT;
    if(drawing && index<CELLS) return boxDisplay(cell[index]);
    return b && index<2300?boxDisplay(b->slots[index].id):0;
}
typedef U (*Number)(U,U,U,U,U,U);
static void setFullColor(U ui,U group,U field,U n){
    U color=((U(*)(U,U))(base+0x560e90))(*(U*)(base+0x1899458),fullColor(n));
    ((U(*)(U,U,U,U))(base+0x56e6fc))(ui,group,field,color);
}
static U drawDetails(U ui,U item,U index){
    U result=details(ui,item,index);
    if(item && *(U*)(ui+84)==2){
        U n=displayCount(index);
        if(n){
            Number number=(Number)(base+0x56fde0);
            number(ui,11,11,n,0,0);
            number(ui,11,12,n,0,0);
            setFullColor(ui,11,11,n);
        }
    }
    return result;
}
static U drawSummary(U ui,U name,U qty,U sum,U canAdd,U color){
    uint8_t *grid=*(uint8_t**)(ui+88);
    U n=0;
    if(grid && *(U*)(ui+84)==1 && !color && qty<=99){
        U i=*(H*)(grid+24)*grid[22]*grid[23]+grid[20]+grid[22]*grid[21];
        n=displayCount(i);
        if(n) qty=sum=n;
    }
    U result=summary(ui,name,qty,sum,canAdd,color);
    if(n) setFullColor(ui,6,2,n);
    return result;
}
// 5CEC68 uses groups 15 and 19. Only the box variant (+88 == 1)
// should include external stock. Leave pouch counts and hidden recipes alone.
static U (*ingredient)(U,U,U,U);
static Number product;
static U drawIngredient(U ui,U group,U id,U empty){
    U result=ingredient(ui,group,id,empty);
    if(*(U*)(ui+88)==1 && (group==15 || group==19)){
        U n=boxDisplay(id);
        if(n) ((Number)(base+0x56fde0))(ui,group,4,n,0,0);
    }
    return result;
}
static U drawProduct(U ui,U selected,U recipe,U state,U known,U mode){
    U result=product(ui,selected,recipe,state,known,mode);
    if(*(U*)(ui+88)==1 && (*(uint8_t*)(ui+92)&2) && known==1 && recipe!=0xffff){
        U id=(H)selected;
        if(*(U*)(ui+108)!=2){
            U data=((U(*)(U,U))(base+0x1938bc))(*(U*)(base+0x18583a8),(H)recipe);
            if(!data) return result;
            id=*(H*)(data+16);
        }
        U n=boxDisplay(id);
        if(n) ((Number)(base+0x56fde0))(ui,9,5,n,0,0);
    }
    return result;
}
#endif
