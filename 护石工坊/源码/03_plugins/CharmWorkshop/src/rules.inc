enum { FUSE, SLOT, SAFE, RISK };
typedef struct { int8_t lo, hi; } Range;
typedef struct { uint8_t id; int8_t pt; } Skill;
typedef struct { Skill s[2]; uint8_t tier, holes, rare; } Charm;
#include "tables.inc"

static Range bounds(Charm c, unsigned k)
{
    return ranges[c.tier*2+k][c.s[k].id];
}

// Mirror sub_6014BF34. Truncate only for the slot table.
static int rarity(Charm c)
{
    if (c.tier>3 || c.holes>3 || !c.s[0].id || c.s[0].id==c.s[1].id)
        return 0;
    float score=0;
    for (int i=0;i<2;i++) {
        Skill s=c.s[i];
        if (!s.id && !s.pt) continue;
        Range r=bounds(c,i);
        if (!r.hi || !s.pt || s.pt<r.lo || s.pt>r.hi) return 0;
        if (s.pt>0) score+=s.pt/(r.hi/10.0f);
    }
    if (score>20) score=20;
    if (!(slot_mask[c.tier][(int)score] & (1u<<c.holes))) return 0;
    score+=2*c.holes;
    int low=c.tier==3 ? 8 : 1+2*c.tier;
    return low+(score>=8)+(c.tier>=2 && score>=13);
}

static int points(Charm c, int id)
{
    for (int i=0;i<2;i++)
        if (c.s[i].id==id) return c.s[i].pt;
    return 0;
}

// Four hole counts, four first records, three second records or none.
static Charm results[64];
static unsigned total;
static unsigned paths[64];
static unsigned add(Charm c)
{
    c.rare=rarity(c);
    if (!c.rare) return 64;
    for (unsigned i=0;i<total;i++) {
        Charm d=results[i];
        if (d.holes==c.holes && d.s[0].id==c.s[0].id && d.s[0].pt==c.s[0].pt &&
            d.s[1].id==c.s[1].id && d.s[1].pt==c.s[1].pt) return i;
    }
    paths[total]=0;
    results[total]=c;
    return total++;
}

static int between(int x,int a,int b)
{
    return (x>=a && x<=b) || (x>=b && x<=a);
}

static void fusion(Charm a,Charm b)
{
    if (a.tier!=b.tier) return;
    Skill pool[]={a.s[0],a.s[1],b.s[0],b.s[1],{0,0}};
    for (int h=0;h<=3;h++) {
        if (!between(h,a.holes,b.holes)) continue;
        for (int i=0;i<4;i++) for (int j=0;j<=4;j++) {
            if (!pool[i].id || pool[i].id==pool[j].id || (j<4 && !pool[j].id)) continue;
            Charm c={{pool[i],pool[j]},a.tier,h,0};
            for (int k=0;k<2;k++) {
                int hi=bounds(c,k).hi;
                if (hi && c.s[k].pt>hi) c.s[k].pt=hi;
            }
            if (between(rarity(c),a.rare,b.rare)) {
                unsigned row=add(c);
                if (row<64) paths[row]|=1u<<(5*i+j);
            }
        }
    }
}

static int cap(Charm a,int k)
{
    return a.s[k].pt>0 && a.s[k].pt+1==bounds(a,k).hi;
}

static int risk_rate(Charm a,int k)
{
    if (cap(a,k)) return 20;
    Range r=bounds(a,k);
    int lo=r.lo>0 ? r.lo : 1;
    return a.s[k].pt+1>(lo+r.hi)/2 ? 40 : 80;
}

// The caller supplies distinct box records.
static unsigned preview(int mode, Charm a, Charm b, int k, const Charm *guard)
{
    total=0;
    if (mode==FUSE) fusion(a,b);
    else if (b.rare>=a.rare) {
        Charm c=a;
        if (mode==SLOT) {
            if (b.holes>a.holes) {
                c.holes++;
                if (rarity(c)) { add(c); add(a); }
            }
            return total;
        }
        Skill s=a.s[k];
        int p=points(b,s.id);
        Range r=bounds(a,k);
        if (p<=0 || s.pt>=r.hi) return 0;
        if (mode==SAFE && s.pt>0) {
            for (int n=s.pt;n<r.hi && n<=p;n++) {
                c.s[k].pt=n;
                add(c);
            }
            if (total<2) total=0;
            return total;
        }
        c.s[k].pt=s.pt<0 ? 1 : s.pt+1;
        if (!rarity(c)) return 0;
        if (mode==RISK) {
            if (cap(a,k)) {
                if (guard) {
                    int v=points(*guard,s.id);
                    if (v<=0 || v>=s.pt) return 0;
                    a.s[k].pt=v;
                    if (!rarity(a)) return 0;
                    add(a);
                }
            } else {
                if (risk_rate(a,k)==40) a.s[k].pt--;
                if (!rarity(a)) return 0;
                add(a);
            }
        }
        add(c);
    }
    return total;
}
