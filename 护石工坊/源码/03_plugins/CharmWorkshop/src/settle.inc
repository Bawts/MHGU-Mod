// Derive the draw from saved charm contents, independent of slot order and protection.
static uint32_t mix(uint32_t x)
{
    x^=x>>16; x*=0x7feb352du;
    x^=x>>15; x*=0x846ca68bu;
    return x^(x>>16);
}

static uint32_t signature(Charm c)
{
    return mix(c.s[0].id | ((unsigned)(uint8_t)c.s[0].pt<<8) |
        ((unsigned)c.s[1].id<<16) | ((unsigned)(uint8_t)c.s[1].pt<<24)) ^
        mix(1+c.tier*4+c.holes);
}

static uint32_t seed;
static unsigned draw(unsigned n)
{
    uint32_t x;
    do { seed+=0x9e3779b9u; x=mix(seed); } while (x<(0u-n)%n);
    return x%n;
}

static unsigned pick_bit(unsigned mask)
{
    unsigned n=0;
    for (unsigned m=mask;m;m&=m-1) n++;
    n=draw(n);
    while (n--) mask&=mask-1;
    return mask & (0u-mask);
}

// Each bit represents a pair of source records. Column four means no second skill.
static Charm roll_fusion(void)
{
    unsigned mask=0;
    for (unsigned i=0;i<total;i++) mask|=1u<<results[i].rare;
    unsigned rare=pick_bit(mask);
    mask=0;
    for (unsigned i=0;i<total;i++)
        if (rare==(1u<<results[i].rare)) mask|=1u<<results[i].holes;
    unsigned holes=pick_bit(mask);
    mask=0;
    for (unsigned i=0;i<total;i++)
        if (rare==(1u<<results[i].rare) && holes==(1u<<results[i].holes))
            mask|=paths[i];
    unsigned single=mask&0x84210u,dual=mask&~0x84210u;
    mask=single && (!dual || draw(2)) ? single : dual;
    unsigned rows=0;
    for (unsigned j=0;j<20;j+=5) if (mask&(31u<<j)) rows|=1u<<j;
    unsigned pair=pick_bit(mask & (31u*pick_bit(rows)));
    for (unsigned i=0;i<total;i++)
        if (holes==(1u<<results[i].holes) && (paths[i]&pair)) return results[i];
    return (Charm){0};
}

enum { INVALID, CHANGED, UNCHANGED, FAILED, BROKEN };
static Charm product;

static int same(Charm a,Charm b)
{
    return a.tier==b.tier && a.rare==b.rare && a.holes==b.holes &&
        a.s[0].id==b.s[0].id && a.s[0].pt==b.s[0].pt &&
        a.s[1].id==b.s[1].id && a.s[1].pt==b.s[1].pt;
}

static int roll(Charm a,Charm b,Charm *guard,uint32_t inventory_key)
{
    if (mode==FUSE && signature(a)>signature(b)) { Charm tmp=a;a=b;b=tmp; }
    // Rebuild unsorted candidates and their weights after the UI has sorted its copy.
    if (!preview(mode,a,b,target,guard)) return INVALID;
    seed=mix(inventory_key ^ mix(signature(a)) ^ signature(b) ^ (mode*2+target));
    if (mode==FUSE) product=roll_fusion();
    else if (mode==SAFE) product=results[draw(total)];
    else if (mode==SLOT) {
        int success=draw(2u<<a.holes)==0;
        product=results[success ? 0 : 1];
        if (!success) return FAILED;
    } else {
        if ((int)draw(100)>=risk_rate(a,target)+points(b,a.s[target].id)) {
            if (!guard && cap(a,target)) return BROKEN;
            product=results[0];
            return FAILED;
        }
        product=results[total-1];
    }
    return mode==SAFE && same(product,a) ? UNCHANGED : CHANGED;
}

static int settle(void)
{
    int guarded=protection!=BOX_MAX;
    unsigned ids[]={first,second,protection};
    unsigned slots[3],n=guarded ? 3 : 2;
    Charm old[3];
    Word ptr[3];
    Word manager=FIELD(Word,base,0x1856fe8);
    if (!manager || first==second || (guarded && (first==protection || second==protection))) return INVALID;
    for (unsigned j=0;j<n;j++) {
        if (ids[j]>=size) return INVALID;
        slots[j]=positions[ids[j]];
        old[j]=box[ids[j]];
    }
    read_box();
    for (unsigned j=0;j<n;j++) {
        unsigned i=ids[j];
        if (i>=size || positions[i]!=slots[j] || locks[i] || !same(old[j],box[i])) return INVALID;
        ptr[j]=GAME(0x143894)(manager,0,slots[j]-1,0);
        if (!ptr[j]) return INVALID;
        for (unsigned k=0;k<j;k++) if (ptr[k]==ptr[j]) return INVALID;
    }
    if (guarded!=(mode==RISK && cap(old[0],target) && current[DECIDE])) return INVALID;
    uint32_t key=0;
    for (unsigned i=0;i<size;i++) key+=mix(signature(box[i]));
    int status=roll(old[0],old[1],guarded ? &old[2] : 0,key);
    if (status==INVALID) return INVALID;
    if (status!=BROKEN) {
        if (!product.rare || rarity(product)!=product.rare) return INVALID;
        unsigned i=0;
        while (i<total && !same(product,results[i])) i++;
        if (i==total) return INVALID;
    }

    // Same tick, all inputs validated. Preserve the slot's owner, flags and cache pointer.
    if (status==BROKEN) GAME(0xdac14)(ptr[0],0,0,0);
    else if (!same(product,old[0])) {
        FIELD(uint16_t,ptr[0],6)=product.rare;
        for (int k=0;k<2;k++) {
            FIELD(uint8_t,ptr[0],16+k)=product.s[k].id;
            FIELD(int8_t,ptr[0],18+k)=product.s[k].pt;
        }
        FIELD(uint8_t,ptr[0],20)=product.holes;
    }
    GAME(0xddd48)(ptr[0],0,0,0);
    // Native clear and skill refresh, as in sub_60143390, without selling anything.
    for (unsigned j=1;j<=1u+(guarded && status==FAILED);j++) {
        GAME(0xdac14)(ptr[j],0,0,0);
        GAME(0xddd48)(ptr[j],0,0,0);
    }
    return status;
}
