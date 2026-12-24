enum { BASE_STONE, TARGET, DECIDE, MATERIAL, PROTECT, PRODUCTS, DONE };
enum { BOX_MAX=2000 };
static Charm box[BOX_MAX];
static uint16_t positions[BOX_MAX], choices[BOX_MAX+1];
static unsigned size, count, stage, mode, current[7], target;
enum { WORN=1, SAVED=2, JEWEL=4 };
static uint8_t locks[BOX_MAX], filters[7];
static char labels[3][64], message[512];

static void read_box(void)
{
    size=0;
    Word manager=FIELD(Word,base,0x1856fe8);
    if (!manager) return;
    unsigned limit=GAME(0x1418e0)(manager,0,0,0);
    if (limit>BOX_MAX) return;
    for (unsigned i=0;i<limit;i++) {
        Word p=GAME(0x143894)(manager,0,i,0);
        if (!p || (FIELD(uint16_t,p,4)&31)!=6) continue;
        unsigned src=FIELD(uint16_t,p,22);
        int rare=FIELD(uint16_t,p,6);
        if (src<353 || src>356 || rare<1 || rare>10) continue;
        Charm c={{{FIELD(uint8_t,p,16),FIELD(int8_t,p,18)},
                  {FIELD(uint8_t,p,17),FIELD(int8_t,p,19)}},
                 src-353,FIELD(uint8_t,p,20),rare};
        if (rarity(c)!=rare) continue;
        locks[size]=0;
        if (GAME(0x1444b4)(manager,0,i,0)) locks[size]|=WORN;
        if (GAME(0x148340)(manager,0,i,0)!=255) locks[size]|=SAVED;
        if (FIELD(uint16_t,p,10) || FIELD(uint16_t,p,12) || FIELD(uint16_t,p,14))
            locks[size]|=JEWEL;
        positions[size]=i+1;
        box[size++]=c;
    }
    forge_log(1,"[CharmWorkshop] eligible=%u capacity=%u",size,limit);
}

static unsigned first, second, protection;

enum { REGISTERED, RARITY, SKILL1, SKILL2, AVAILABLE, HOLES, USABLE, DOUBLE, THREE, FILTERS };
static int inventory(void)
{
    return stage==BASE_STONE || stage==MATERIAL || stage==PROTECT;
}

static unsigned sort_key(unsigned i,unsigned f)
{
    Charm c=box[i];
    if (f==AVAILABLE) return locks[i]!=0;
    if (f==RARITY) return 10-c.rare;
    if (f==HOLES) return 3-c.holes;
    if (f==SKILL1 || f==SKILL2) {
        Skill s=c.s[f-SKILL1];
        return s.id ? 32u*s.id+13-s.pt : 8192;
    }
    return 0;
}

static void collect(void)
{
    if (stage==TARGET) { count=box[first].s[1].id ? 2 : 1; return; }
    if (stage==DECIDE) { count=2; return; }
    if (stage==PRODUCTS) {
        count=preview(mode,box[first],box[second],target,
                      protection==BOX_MAX ? 0 : &box[protection]);
        return;
    }
    unsigned f=filters[stage];
    count=0;
    for (unsigned i=0;i<size;i++) {
        if ((f==USABLE && locks[i]) || (f==DOUBLE && !box[i].s[1].id) ||
            (f==THREE && box[i].holes!=3)) continue;
        if (stage!=BASE_STONE && (locks[i] || i==first)) continue;
        if (stage==MATERIAL && !preview(mode,box[first],box[i],target,0)) continue;
        if (stage==PROTECT && (i==second || !preview(mode,box[first],box[second],target,&box[i]))) continue;
        unsigned j=count++, key=sort_key(i,f);
        while (j && sort_key(choices[j-1],f)>key) {
            choices[j]=choices[j-1];
            j--;
        }
        choices[j]=i;
    }
}

// Skill names are limited to 24 UTF-8 bytes by the table generator.
static char *put(char *p,const char *s)
{
    while (*s) *p++=*s++;
    *p=0;
    return p;
}
static char *number(char *p,unsigned v)
{
    if (v>=10) p=number(p,v/10);
    *p++='0'+v%10;
    *p=0;
    return p;
}
static char *skill(char *p,Skill s)
{
    p=put(p,names[s.id]);
    *p++=s.pt<0 ? '-' : '+';
    return number(p,s.pt<0 ? -s.pt : s.pt);
}
// The alchemy screen creates components 0..11 except 7. Never replace an occupied slot.
typedef Word (*CreatePanel)(Word,Word,Word,Word,Word);
typedef Word (*SetEquip)(Word,Word,Word,Word,Word,Word,Word,Word);
static Word lower;
static void close_lower(Word ui)
{
    if (lower && GAME(0x65cb3c)(ui,7,0,0)==lower)
        GAME(0x65cb04)(ui,7,0,0);
    lower=0;
}

static void bind_equipment(Word panel,unsigned i)
{
    Word rec=GAME(0x143894)(FIELD(Word,base,0x1856fe8),0,positions[i]-1,0);
    if (rec && panel)
        ((SetEquip)(base+0x57f468))(panel,rec,0,0,0,0x488,0,0);
}

static void compare(Word ui,unsigned i)
{
    Word top=GAME(0x65cb3c)(ui,4,0,0);
    if (!top) return;
    if (!lower && !GAME(0x65cb3c)(ui,7,0,0)) {
        lower=((CreatePanel)(base+0x65ca84))(ui,7,base+0x189a610,0,2);
        if (lower) {
            forge_log(1,"[CharmWorkshop] independent detail=%u",
                      FIELD(Word,lower,36)!=FIELD(Word,top,36));
            GAME(0x57e65c)(lower,1,0,0);
            GAME(0x57e938)(lower,ui+232,0,0);
            FIELD(uint32_t,lower,84)=4;
            for (int k=168;k<=180;k+=4)
                FIELD(uint32_t,lower,k)=FIELD(uint32_t,top,k);
            FIELD(uint32_t,lower,172)+=236;
        }
    }
    bind_equipment(top,first);
    bind_equipment(lower,i);
}

// uUIAlchemy binds component 3 to the cursor at +196 and nine rows at +372.
// Only use this transient buffer while the original alchemy top menu is idle.
static int list_open, detail_open;
static uint32_t saved_detail[5];
static void order_visible_in_list(Word ui,int visible)
{
    Word panel=GAME(0x65cb3c)(ui,3,0,0);
    if (!panel) return;
    GAME(0x56e530)(panel,12,2,visible);
    GAME(0x56e530)(panel,12,3,visible);
}

static void panels(Word ui,int open)
{
    int show=open || (page==LIST && stage!=BASE_STONE && stage!=DONE);
    if (list_open!=open) {
        if (!open) order_visible_in_list(ui,1);
        list_open=open;
        GAME(open ? 0x65cbc4 : 0x65cba0)(ui,0,0,0);
        GAME(open ? 0x65cba0 : 0x65cbc4)(ui,3,0,0);
        GAME(0x65e794)(open ? 143 : 2,1,0,0);
        GAME(0x65e938)(0,0,0,0);
    }
    if (detail_open==show) return;
    detail_open=show;
    Word detail=GAME(0x65cb3c)(ui,4,0,0);
    if (show) {
        GAME(0x65cba0)(ui,4,0,0);
        if (detail) {
            saved_detail[4]=FIELD(uint32_t,detail,84);
            FIELD(uint32_t,detail,84)=4;
            for (int i=0;i<4;i++) {
                saved_detail[i]=FIELD(uint32_t,detail,168+i*4);
                FIELD(uint32_t,detail,168+i*4)=FIELD(uint32_t,base,i<2 ? 0x18a3f30+i*4 : 0x191ea90+(i-2)*4);
            }
        }
        GAME(0x54ecc0)(ui+232,0,0,0);
    } else {
        GAME(0x65cbc4)(ui,4,0,0);
        GAME(0x54ecc0)(ui+232,2,0,0);
        FIELD(uint8_t,ui,245)=0;
        FIELD(uint16_t,ui,248)=0;
        if (detail) {
            FIELD(uint32_t,detail,84)=saved_detail[4];
            for (int i=0;i<4;i++) FIELD(uint32_t,detail,168+i*4)=saved_detail[i];
        }
    }
}

static void fill_rows(Word ui)
{
    Word manager=FIELD(Word,base,0x1856fe8);
    unsigned start=current[stage]/9*9;
    for (unsigned r=0;r<9;r++) {
        Word row=ui+372+24*r;
        for (int k=0;k<24;k+=4) FIELD(uint32_t,row,k)=0;
        FIELD(uint32_t,row,8)=0xffff;
        if (start+r>=count) continue;
        unsigned i=choices[start+r], pos=positions[i]-1;
        Charm c=box[i];
        Word rec=GAME(0x143894)(manager,0,pos,0);
        if (!rec) continue;
        Word info=GAME(0x13f03c)(FIELD(Word,base,0x1856b18),rec,0,0);
        if (!info) continue;
        Word vt=FIELD(Word,info,0);
        GameFn name=FIELD(GameFn,vt,60);
        GameFn rare=FIELD(GameFn,vt,28);
        FIELD(uint32_t,row,0)=locks[i] ? 2 : 1;
        if (locks[i]&WORN) FIELD(uint32_t,row,0)|=8;
        if (locks[i]&SAVED) FIELD(uint32_t,row,0)|=32;
        FIELD(uint8_t,row,4)=rare(info,0,0,0);
        FIELD(uint8_t,row,5)=GAME(0xdb568)(rec,0,0,0);
        FIELD(uint8_t,row,6)=c.holes;
        FIELD(uint32_t,row,8)=pos;
        FIELD(uint32_t,row,20)=name(info,0,0,0);
        for (int k=0;k<2;k++) {
            FIELD(int16_t,row,12+2*k)=c.s[k].pt;
            FIELD(uint16_t,row,16+2*k)=c.s[k].id;
        }
    }
    order_visible_in_list(ui,filters[stage]!=AVAILABLE);
    FIELD(uint32_t,ui,368)=filters[stage]<=HOLES ? filters[stage] : REGISTERED;
    FIELD(uint32_t,ui,364)=0x80;
}

static const char *const titles[]={"护石合成","护石增幅","安全强化","风险强化"};
static const char *const steps[]={"选择胚子","选择技能","封顶保护","选择材料","选择保护护石","产物预览"};
static const char *const order[]={"登记顺序","稀有度","技能一","技能二","","孔数","仅可用","双技能","三孔"};

enum { PAGE_ROWS=12 };
static unsigned result_page;
// Separate cUIOAlchemyBox layout. Populate its visual nodes directly so no
// preview row ever needs a real inventory index or a fabricated item record.
static Word output_box;
static Word extra_rows;
static int output_dirty, output_ready;
static unsigned stick_dir;
extern void forge_input_getStickL(float *x,float *y);

// sub_60148910 mode 0 compares the skill IDs in ascending order, with
// missing skills last. Rarity, signed points and holes are descending.
static int before(Charm a,Charm b)
{
    if (a.rare!=b.rare) return a.rare>b.rare;
    for (int k=0;k<2;k++) {
        Skill x=a.s[k], y=b.s[k];
        if (x.id!=y.id) return x.id && (!y.id || x.id<y.id);
        if (x.pt!=y.pt) return x.pt>y.pt;
    }
    return a.holes>b.holes;
}

static void sort_results(void)
{
    for (unsigned i=1;i<total;i++) {
        Charm c=results[i];
        unsigned j=i;
        while (j && before(c,results[j-1])) {
            results[j]=results[j-1];
            --j;
        }
        results[j]=c;
    }
}

static void release_box(Word panel)
{
    if (panel) FIELD(GameFn,FIELD(Word,panel,0),4)(panel,0,0,0);
}

static void close_output(void)
{
    release_box(extra_rows);
    release_box(output_box);
    output_box=extra_rows=0;
    output_ready=0;
    output_dirty=0;
    stick_dir=0;
}

static void shift_node(Word gui,unsigned node,float dx,float dy)
{
    Word pos=GAME(0x545a04)(gui,node,0,0);
    if (pos<=144) return;
    float xy[4]={FIELD(float,pos,0)+dx,FIELD(float,pos,4)+dy,0,0};
    GAME(0x545bcc)(gui,node,(Word)xy,0);
}

static void update_output(Word ui)
{
    if (!count || !total || stage==TARGET || stage==DECIDE || stage==BASE_STONE) {
        close_output();
        return;
    }
    if (!output_dirty) return;
    if (!result_page) sort_results();
    if (!output_box) {
        Word manager=FIELD(Word,base,0x18a1cd8);
        output_box=GAME(0x65c1e0)(manager,base+0x1899940,0,2);
        if (output_box) extra_rows=GAME(0x65c1e0)(manager,base+0x1899940,0,2);
        if (!extra_rows) {
            close_output();
            return;
        }
    }
    if (!output_ready) {
        Word gui=FIELD(Word,output_box,36), extra=FIELD(Word,extra_rows,36);
        if (!gui || !extra || !FIELD(Word,output_box,96) || !FIELD(Word,extra_rows,96)) return;
        Word right=GAME(0x65cb3c)(ui,3,0,0);
        if (!right || gui==extra || FIELD(Word,right,36)==gui || FIELD(Word,right,36)==extra) return;
        shift_node(gui,0,-830,48);
        GAME(0x56e528)(output_box,20,0,0);
        GAME(0x567aa4)(output_box,0,0,0);
        // Move the footer's right-aligned text into the title bar.
        for (unsigned k=1;k<=8;k++)
            if (k!=3) GAME(0x56e530)(output_box,12,k,0);
        shift_node(gui,12,0,-320);

        // common_stone.gui has nine native rows at 32-unit intervals.
        // Only expose rows 7..9 of an independent layout shifted down three rows.
        shift_node(extra,0,-830,48+3*32);
        const uint8_t hidden[]={1,2,4,5,6,7,8,9,12,13,14,20,22};
        for (unsigned k=0;k<sizeof hidden;k++) GAME(0x56e528)(extra_rows,hidden[k],0,0);
        for (unsigned k=2;k<=8;k++) GAME(0x56e530)(extra_rows,16,k,0);
        output_ready=1;
        forge_log(1,"[CharmWorkshop] native preview ready, outcomes=%u",total);
    }
    static char title[64],summary[48];
    char *p=number(put(title,"可能产物  "),result_page+1);
    number(put(p," / "),(total+PAGE_ROWS-1)/PAGE_ROWS);
    put(number(put(summary,"合法组合  "),total)," 种");
    GAME(0x56ea08)(output_box,2,3,(Word)title);
    GAME(0x56ea08)(output_box,12,3,(Word)summary);
    Word palette=FIELD(Word,base,0x1899458);
    for (unsigned r=0;r<PAGE_ROWS;r++) {
        Word panel=r<9 ? output_box : extra_rows;
        unsigned row=r<9 ? r : r-3;
        unsigned i=result_page*PAGE_ROWS+r, node=row==8 ? 17 : 4+row;
        GAME(0x56e528)(panel,node,i<total,0);
        if (i>=total) continue;
        Charm c=results[i];
        // Use the same equipment metadata as fill_rows. The item ID is
        // one-based, whereas the native icon palette is zero-based.
        Word info=GAME(0x13c208)(FIELD(Word,base,0x1856b18),6,c.rare,0);
        Word key=c.rare-1;
        if (info) {
            GameFn icon_key=FIELD(GameFn,FIELD(Word,info,0),28);
            key=icon_key(info,0,0,0);
        }
        GAME(0x56e6fc)(panel,node,1,GAME(0x560ef0)(palette,key,1,0));
        GAME(0x56e530)(panel,node,2,0);
        for (int k=0;k<2;k++) {
            Skill s=c.s[k];
            GAME(0x56ea08)(panel,node,3+2*k,(Word)(s.id ? names[s.id] : "-----"));
            if (s.id) {
                typedef Word (*ValueFn)(Word,Word,Word,int,Word,Word);
                ((ValueFn)(base+0x56fe88))(panel,node,4+2*k,s.pt,0,1);
            } else GAME(0x56e530)(panel,node,4+2*k,0);
        }
        for (int k=0;k<3;k++)
            ((CreatePanel)(base+0x56e6a8))(panel,node,7+k,7,k<c.holes ? 2 : 0);
    }
    output_dirty=0;
}

static int flip_output(Word ui,unsigned dir)
{
    unsigned pages=(total+PAGE_ROWS-1)/PAGE_ROWS;
    if (pages<=1) return 0;
    result_page=(result_page+(dir==1 ? pages-1 : 1))%pages;
    output_dirty=1;
    update_output(ui);
    GAME(0x54f260)(0,0,0,0);
    return 1;
}

static void describe_stone(Word ui)
{
    unsigned i=choices[current[stage]];
    const char *step=stage==MATERIAL && mode>=SAFE ? "选择强化垫子" : steps[stage];
    char *p=put(put(put(message,titles[mode]),"  "),step);
    if (filters[stage]!=AVAILABLE) put(put(p,"  "),order[filters[stage]]);
    if (stage==BASE_STONE) {
        GAME(0x6e03f8)(ui,0,0,0);
        if (locks[i]) put(message,(locks[i]&WORN) ? "装备中" :
            (locks[i]&SAVED) ? "已登记到套装" : "装有装饰品");
    } else {
        compare(ui,i);
        if (stage==MATERIAL) preview(mode,box[first],box[i],target,0);
        else preview(mode,box[first],box[second],target,&box[i]);
        result_page=0;
    }
    output_dirty=1;
    update_output(ui);
    help_text(message);
}

#include "settle.inc"

static void finish(Word ui)
{
    stage=DONE;
    close_lower(ui);
    int status=settle();
    count=1;
    current[DONE]=0;
    GAME(0x54edec)(ui+CURSOR,1,1,0);
    menu.rows[0]=(Row){1,"返回护石列表"};
    if (status==INVALID || status==BROKEN) panels(ui,0);
    else {
        Word detail=GAME(0x65cb3c)(ui,4,0,0);
        if (detail) {
            FIELD(uint32_t,detail,168)-=20;
            FIELD(uint32_t,detail,172)+=152;
            FIELD(uint8_t,ui,245)=0;
            FIELD(uint16_t,ui,248)=0;
            bind_equipment(detail,first);
        }
    }
    // Settlement regenerated candidates in draw order. Keep the viewed page.
    if (status==INVALID) { total=0; close_output(); }
    else {
        if (result_page) sort_results();
        output_dirty=1;
        update_output(ui);
    }
    help_text(status==INVALID ? "未执行，护石状态已变化。" :
              status==BROKEN ? "失败，护石碎裂。" :
              status==FAILED ? "失败" : "成功");
    forge_log(1,"[CharmWorkshop] mode=%u result=%d",mode,status);
}

static void draw_list(Word ui)
{
    unsigned index=current[stage];
    result_page=0;
    output_dirty=1;
    if (stage==PRODUCTS) {
        panels(ui,0);
        GAME(0x54edec)(ui+CURSOR,2,1,0);
        FIELD(uint8_t,ui,CURSOR+13)=index;
        menu.rows[0]=(Row){1,"确认执行"};
        menu.rows[1]=(Row){1,"返回"};
        update_output(ui);
        if (mode==FUSE) help_text("合成将消耗两枚护石，成品放回胚子位置。");
        else if (mode==SLOT) help_text("增幅消耗垫子，失败时保留原护石。");
        else if (mode==SAFE) help_text("安全强化消耗垫子，抽到原值也会消耗。");
        else if (protection!=BOX_MAX) {
            char *p=put(message,"消耗强化垫子。失败时消耗保护护石，\n目标技能降至 +");
            number(p,points(box[protection],box[first].s[target].id));
            help_text(message);
        } else if (cap(box[first],target)) help_text("未使用保护！封顶失败将碎石。\n无论成败都消耗强化垫子。");
        else help_text(risk_rate(box[first],target)==40 ?
            "消耗强化垫子，失败时技能降低 1 点。" : "消耗强化垫子，失败时保留原值。");
        return;
    }
    if (stage==BASE_STONE || stage==TARGET || stage==DECIDE || (stage==MATERIAL && !count))
        close_lower(ui);
    panels(ui,inventory() && count!=0);
    if (list_open) {
        GAME(0x54edec)(ui+196,9,1,0);
        GAME(0x54ee34)(ui+196,count,3,0);
        FIELD(uint8_t,ui,209)=index%9;
        FIELD(uint16_t,ui,212)=index/9;
        fill_rows(ui);
        describe_stone(ui);
        return;
    }
    GAME(0x54edec)(ui+CURSOR,count ? count : 1,1,0);
    FIELD(uint8_t,ui,CURSOR+13)=index;
    if (!count) {
        menu.rows[0]=(Row){1,"返回"};
        help_text(stage==BASE_STONE ? "没有可用护石" :
                  stage==PROTECT ? "没有可用保护护石" : "没有可用材料");
    } else if (stage==DECIDE) {
        menu.rows[0]=(Row){1,"不使用保护"};
        menu.rows[1]=(Row){1,"使用保护护石"};
        help_text(index ? "封顶强化是否使用保护？\n失败时消耗保护护石，技能降到保护值。" :
                  "封顶强化是否使用保护？\n不使用保护时，失败会碎石。");
    } else {
        for (unsigned r=0;r<count;r++) {
            skill(labels[r],box[first].s[r]);
            menu.rows[r]=(Row){1,labels[r]};
        }
        help_text("选择技能");
    }
    update_output(ui);
}

static void enter(Word ui,unsigned next)
{
    stage=next;
    current[stage]=0;
    filters[stage]=inventory() ? AVAILABLE : REGISTERED;
    collect();
    forge_log(1,"[CharmWorkshop] mode=%u stage=%u count=%u",mode,stage,count);
    draw_list(ui);
}

static int needs_guard(void)
{
    return mode==RISK && cap(box[first],target);
}

static void back(Word ui)
{
    if (stage==BASE_STONE) {
        panels(ui,0);
        show_page(ui,mode<SAFE ? WORKSHOP : UPGRADE,mode%2);
        return;
    }
    if (stage==PRODUCTS) stage=protection==BOX_MAX ? MATERIAL : PROTECT;
    else if (stage==MATERIAL) stage=mode<SAFE ? BASE_STONE : needs_guard() ? DECIDE : TARGET;
    else stage--;
    collect();
    draw_list(ui);
}

static Word browse(Word ui,Word pressed,Word keys)
{
    unsigned i=current[stage];
    if (stage==DONE) {
        if (pressed&(CONFIRM|CANCEL)) {
            unsigned slot=positions[first];
            panels(ui,0);
            read_box();
            stage=BASE_STONE;
            filters[stage]=AVAILABLE;
            collect();
            // Consumed records can shift both the box array and the sorted list.
            unsigned i=0;
            while (i<count && positions[choices[i]]!=slot) i++;
            if (i<count) current[stage]=i;
            else if (current[stage]>=count) current[stage]=count ? count-1 : 0;
            draw_list(ui);
            return 1;
        }
        if (detail_open && (keys&0x300) && GAME(0x54ee98)(ui+232,keys&0x300,0,0))
            bind_equipment(GAME(0x65cb3c)(ui,4,0,0),first);
        if (!total) return 1;
    }
    if ((pressed&CANCEL) || ((pressed&CONFIRM) && (!count || (stage==PRODUCTS && i)))) {
        back(ui);
        return GAME(0x54f260)(0,2,0,0);
    }
    if (pressed&CONFIRM) {
        if (stage==PRODUCTS) finish(ui);
        else if (stage==BASE_STONE) {
            if (locks[choices[i]]) return GAME(0x54f260)(0,3,0,0);
            first=choices[i];
            target=0;
            enter(ui,mode<SAFE ? MATERIAL : TARGET);
        } else if (stage==TARGET) {
            target=i;
            enter(ui,needs_guard() ? DECIDE : MATERIAL);
        } else if (stage==DECIDE) {
            enter(ui,MATERIAL);
        } else if (stage==MATERIAL) {
            second=choices[i];
            protection=BOX_MAX;
            enter(ui,needs_guard() && current[DECIDE] ? PROTECT : PRODUCTS);
        } else {
            protection=choices[i];
            enter(ui,PRODUCTS);
        }
        return GAME(0x54f260)(0,1,0,0);
    }
    if (!count) return 1;
    if (stage==MATERIAL || stage==PROTECT || stage==PRODUCTS || stage==DONE) {
        float x=0;
        forge_input_getStickL(&x,0);
        unsigned dir=x<-.55f ? 1 : x>.55f ? 2 : 0;
        if (dir && dir!=stick_dir) flip_output(ui,dir);
        if (dir || (x>-.3f && x<.3f)) stick_dir=dir;
        if (stick_dir) keys &= ~0xa0u;
        if (output_dirty) update_output(ui);
    }
    if (stage==PRODUCTS || stage==DONE) {
        if (keys&0xa0) flip_output(ui,(keys&128) ? 1 : 2);
        if (stage==PRODUCTS && (keys&0x50) && GAME(0x54ee98)(ui+CURSOR,keys&0x50,0,0))
            current[stage]=FIELD(uint8_t,ui,CURSOR+13);
        return 1;
    }
    if (list_open) {
        if (pressed&0x1000) {
            do {
                filters[stage]=(filters[stage]+1)%FILTERS;
                collect();
            } while (!count);
            current[stage]=0;
            draw_list(ui);
            return GAME(0x54f260)(0,14,0,0);
        }
        if (GAME(0x54ee98)(ui+196,keys,0,0)) {
            unsigned pos=9u*FIELD(uint16_t,ui,212)+FIELD(uint8_t,ui,209);
            if (pos>=count) { draw_list(ui); return 1; }
            current[stage]=pos;
            if (i/9!=pos/9) fill_rows(ui);
            describe_stone(ui);
        } else if (GAME(0x54ee98)(ui+232,keys,0,0))
            describe_stone(ui);
        return 1;
    }
    if (GAME(0x54ee98)(ui+CURSOR,keys,0,0)) {
        current[stage]=FIELD(uint8_t,ui,CURSOR+13);
        draw_list(ui);
    }
    return 1;
}
