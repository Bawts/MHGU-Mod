from pathlib import Path
import subprocess,tempfile
project=Path('03_plugins/CharmWorkshop')
source=(project/'src/plugin.c').read_text(encoding='utf-8')
source=source[:source.index('EXPORT void forge_onLoad')].replace('typedef uint32_t Word;', 'typedef uintptr_t Word;').replace('#define GAME(offset) ((GameFn)(base + (offset)))','#define GAME(offset) fake_api(offset)\nstatic GameFn fake_api(Word);').replace('0x188c670','16').replace('0x6bfc','32').replace('0x6c34','48')
source=source.replace('#include "browse.inc"',(project/'src/browse.inc').read_text(encoding='utf8').replace('0x1856fe8','24').replace('0x1856b18','32').replace('0x18a3f30','40').replace('0x191ea90','48'))
source=source.replace('((SetEquip)(base+0x57f468))','test_equip').replace('((CreatePanel)(base+0x65ca84))','test_create')
source=source.replace('static Word lower;', '''static Word test_equip(Word,Word,Word,Word,Word,Word,Word,Word);
static Word test_create(Word,Word,Word,Word,Word);
static Word lower;''')
source=source.replace('#include "settle.inc"',(project/'src/settle.inc').read_text(encoding='utf8').replace('0x1856fe8','24'))
source=source.replace('0x18a1cd8','8').replace('0x1899458','0')
source=source.replace('((ValueFn)(base+0x56fe88))','mock_value').replace('((CreatePanel)(base+0x56e6a8))','mock_hole')
source=source.replace('static Word output_box;', '''static Word mock_value(Word,Word,Word,int,Word,Word);
static Word mock_hole(Word,Word,Word,Word,Word);
static Word output_box;''')
source+=r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
static float mx,my;static uint32_t buttons;static int free_mode;static const char *wheel_key;
void forge_input_setMouseFree(int on){free_mode=on;}
int forge_input_getMouse(float *x,float *y,uint32_t *b){if(!free_mode)return 0;*x=mx;*y=my;*b=buttons;return 1;}
int forge_input_getKeyPressed(char *k,unsigned cap){if(!wheel_key)return 0; strcpy(k,wheel_key);wheel_key=0;return 1;}
static unsigned draws,lines,holes,native_lines;
static float axis;
static int native;
void forge_input_getStickL(float *x,float *y){*x=axis;}
static Word mock_value(Word a,Word b,Word c,int d,Word e,Word f){assert(d && d>=-10 && d<=13);return 1;}
static Word mock_hole(Word a,Word b,Word c,Word d,Word e){assert(d==7 && (e==0||e==2));holes++;return 1;}
static Word dispose(Word a,Word b,Word c,Word d){assert(a==output_box || a==extra_rows);return 1;}
static Word spawn(Word manager,Word cls,Word params,Word flags){
    static unsigned char panels[2][144],methods[24];
    unsigned char *data=panels[output_box!=0];
    assert(flags==2 && cls==base+0x1899940);
    if(!native)return 0;
    FIELD(Word,data,0)=(Word)methods;
    FIELD(GameFn,methods,4)=dispose;
    FIELD(Word,data,36)=output_box ? 99 : 88;FIELD(Word,data,96)=1;
    return (Word)data;
}
static Word position(Word a,Word b,Word c,Word d){static float pos[4];return (Word)pos;}
static Word row_toggle(Word a,Word b,Word c,Word d){if(b>=4 && b<=17 && c)native_lines++;return 1;}
static float vp[]={0,0,0,0,1280,720};
Word igGetMainViewport(void){return (Word)vp;}
Word igGetForegroundDrawList_Nil(void){return 1;}
void ImDrawList_AddRectFilled(Word a,Vec b,Vec c,uint32_t d,float e,int f){
    if(book_open){assert(b.x>=0 && c.x<=1280 && b.y>=0 && c.y<=720);return;}
    assert(b.x>=18 && c.x<460 && b.y>85 && c.y<590);draws++;
}
void ImDrawList_AddCircle(Word a,Vec b,float c,uint32_t d,int e,float f){assert(b.x<440);}
void ImDrawList_AddText_FontPtr(Word a,Word b,float c,Vec d,uint32_t e,const char *s,const char *g,float h,Word j){
    if(book_open){assert(d.y<600);if(g)assert(g>s && g-s<=110);return;}
    assert(!strchr(s,'%')); if(s[0]=='R')lines++;
}
static unsigned char below[256];
static Word upper_rec,lower_rec;
static Word test_equip(Word panel,Word rec,Word a,Word b,Word c,Word flags,Word e,Word f){
    assert(flags==0x488);if(panel==(Word)below)lower_rec=rec;else upper_rec=rec;return 0;
}
static Word test_create(Word a,Word slot,Word cls,Word c,Word d){
    assert(slot==7 && !lower && d==2);return (Word)below;
}
static int visible=1, changes;
static Word hide_low(Word a,Word b,Word c,Word d){if(b!=11)return 0;assert(visible);visible=0;changes++;return 0;}
static Word show_low(Word a,Word b,Word c,Word d){if(b!=11)return 0;assert(!visible);visible=1;changes++;return 0;}
static unsigned char object[600],panel[160],pad[96],memory[64];
static Word ui,stock_calls;
void forge_log(int level,const char *msg,...){}
static Word get_panel(Word a,Word b,Word c,Word d){static unsigned char detail[220];if(b==7)return lower;return b==4?(Word)detail:(Word)panel;}
static Word reset(Word cur,Word count,Word mode,Word keep){
    FIELD(uint8_t,cur,14)=count;
    if(!keep) FIELD(uint8_t,cur,13)=0;
    else if(FIELD(uint8_t,cur,13)>=count)FIELD(uint8_t,cur,13)=count-1;
    return 0;
}
static Word pages(Word cur,Word n,Word mode,Word d){
    FIELD(uint16_t,cur,20)=n;return 0;
}
static Word down(Word cur,Word p,Word c,Word d){
    if(cur==ui+196){
        unsigned n=FIELD(uint16_t,cur,20), page=FIELD(uint16_t,cur,16);
        if(p==32 || p==128) {
            FIELD(uint16_t,cur,16)=page?0:1;
            FIELD(uint8_t,cur,13)=0;
            return 1;
        }
        if(p==16){
            unsigned rows=n-page*9;
            FIELD(uint8_t,cur,13)=(FIELD(uint8_t,cur,13)+1)%(rows>9?9:rows);
            return 1;
        }
        return 0;
    }
    if(p==16) FIELD(uint8_t,cur,13)=(FIELD(uint8_t,cur,13)+1)%FIELD(uint8_t,cur,14);
    return p==16;
}
static unsigned char help_window[184], methods[144];
static Word help_get(Word a,Word b,Word c,Word d){return (Word)help_window;}
static const char *shown;
static Word help_set(Word panel,Word text,Word format,Word d){
    assert(panel==(Word)help_window && format==0);
    shown=(const char *)text;return 0;
}
static Word noop(Word a,Word b,Word c,Word d){return 0;}
static unsigned char stones[13][44],copy[13][44];
static Word clear_record(Word a,Word b,Word c,Word d){memset((void *)(a+4),0,36);return 0;}
static Word capacity(Word a,Word b,Word c,Word d){return 13;}
static Word record(Word a,Word b,Word c,Word d){assert(c<13);return (Word)stones[c];}
static Word worn(Word a,Word b,Word c,Word d){return c==7;}
static Word set_id(Word a,Word b,Word c,Word d){return c==8 ? 1 : 255;}
static Word color_key;
static Word native_key(Word a,Word b,Word c,Word d){return color_key;}
static Word lookup(Word a,Word b,Word c,Word d){
    static unsigned char vt[88];
    static Word info;
    color_key=(c ? c : FIELD(uint16_t,b,6))-1;
    FIELD(GameFn,vt,28)=native_key;FIELD(GameFn,vt,60)=noop;
    info=(Word)vt;return (Word)&info;
}
static Word detail_check(Word a,Word b,Word c,Word d){
    unsigned row=object[209],i=choices[current[stage]];
    assert(row<9 && row+9*FIELD(uint16_t,ui,212)==current[stage]);
    assert(FIELD(uint32_t,ui,380+24*row)==positions[i]-1);
    assert(FIELD(int16_t,ui,386+24*row)==box[i].s[1].pt);
    assert(FIELD(uint8_t,ui,378+24*row)==box[i].holes);
    return 0;
}
static Word palette_requests[12],used;
static Word color(Word a,Word key,Word c,Word d){
    if(used<12)palette_requests[used++]=key;
    return key;
}
static int order_visible=1;
static Word order_visibility(Word panel,Word node,Word child,Word on){
    if(panel==get_panel(ui,3,0,0) && node==12 && child==3)order_visible=on;
    return 0;
}
static Word help_mask=1;
static Word help_key(Word a,Word b,Word c,Word d){return help_mask;}
static GameFn fake_api(Word off){
    switch(off){
    case 0xdac14:return clear_record;
    case 0x56e530:return order_visibility;
    case 0x65f830:return help_key;
    case 0x13c208:return lookup;
    case 0x560ef0:return color;
    case 0x65c1e0:return spawn;
    case 0x545a04:return position;
    case 0x56e528:return row_toggle;
    case 0x13f03c:return lookup;
    case 0x54ee34:return pages;
    case 0x6e03f8:return detail_check;
    case 0x1418e0:return capacity;
    case 0x143894:return record;
    case 0x1444b4:return worn;
    case 0x148340:return set_id;
    case 0x65cbc4:return hide_low;
    case 0x65cba0:return show_low;
    case 0x65e580:return help_get;
    case 0x65cb3c:return get_panel;
    case 0x54edec:return reset;
    case 0x54ee98:return down;
    default:return noop;
    }
}
static Word stock(Word obj){
    if(object[4]!=1){object[4]=1;return 1;}
    if(FIELD(Word,pad,32)&(CONFIRM|CANCEL)){
        assert(FIELD(Word,panel,84)==ui+MENU_DATA);
        assert(object[173]<2);
        stock_calls++;
        object[4]=(FIELD(Word,pad,32)&CANCEL)?4:2+object[173];
    } else down(ui+160,FIELD(Word,pad,32),0,0);
    return 0;
}
static void press(Word p){FIELD(Word,pad,32)=p;tick(ui);}
static void mouse_at(int x,int y,int b){mx=x;my=y;buttons=b;press(0);}
static Charm stone(int x,int y,int h){
    Charm c={{{71,x},{y?70:0,y}},3,h,0};
    c.rare=rarity(c);assert(c.rare);
    return c;
}
static void boundaries(void){
    unsigned checked=0;
    for(int t=0;t<4;t++) for(int id=1;id<256;id++){
        Range r=ranges[2*t][id];
        if(!r.hi)continue;
        for(int n=r.lo;n<=r.hi;n++) for(int h=0;h<4;h++){
            Charm a={{{id,n},{0,0}},t,h,0};
            a.rare=rarity(a);
            if(!a.rare)continue;
            checked++;
            Charm b=a;
            b.s[0].pt=r.hi+1;assert(!rarity(b));
            b=a;b.s[1]=a.s[0];assert(!rarity(b));
            b=a;b.holes=4;assert(!rarity(b));
            assert(preview(FUSE,a,a,0,0)==1 && results[0].rare==a.rare);
            assert(!preview(SAFE,a,a,0,0));
            if(n==r.hi)assert(!preview(RISK,a,a,0,0));
            if(!t){b=a;b.s[1]=(Skill){70,1};assert(!rarity(b));}
        }
    }
    printf("Checked %u legal single-skill inputs across four tiers\n",checked);
}
static void setup(void){
    boundaries();
    Charm a=stone(2,0,2), b=stone(6,0,2);
    assert(a.rare==8 && b.rare==10 && preview(FUSE,a,b,0,0)==2);
    assert(results[0].rare==8 && results[1].rare==10);
    assert(preview(SLOT,stone(3,0,1),b,0,0)==2 && results[0].rare==9);
    Charm x={{{18,3},{70,6}},1,2,4};
    assert(rarity(x)==4);x.s[0].pt=4;assert(!rarity(x));
    Charm n=stone(2,-7,0),m=stone(2,-6,0),v=stone(3,8,0),u=stone(3,9,0);
    assert(!preview(SAFE,n,m,1,0) && !preview(RISK,n,m,1,0));
    assert(preview(SAFE,n,v,1,0)==1 && results[0].s[1].pt==1);
    assert(preview(RISK,n,v,1,0)==2 && results[1].s[1].pt==1);
    assert(preview(SAFE,v,u,1,0)==2 && results[0].s[1].pt==8 && results[1].s[1].pt==9);
    assert(preview(RISK,u,v,1,0)==1 && results[0].s[1].pt==10);
    assert(preview(RISK,u,v,1,&v)==2 && results[0].s[1].pt==8);
    assert(!preview(RISK,u,v,1,&u));
    for (int i=0;i<10;i++){
        Charm c=i==0?stone(5,0,1):i==1?b:i==2?a:i==3?n:v;
        unsigned char *p=stones[i];
        p[4]=6;p[6]=c.rare;p[16]=71;p[17]=c.s[1].id;p[18]=c.s[0].pt;
        p[19]=c.s[1].pt;p[20]=c.holes;FIELD(uint16_t,p,22)=356;
    }
    stones[5][4]=1;stones[6][10]=1;stones[9][6]=0;
    for(int i=10;i<13;i++){memcpy(stones[i],stones[0],44);stones[i][10]=1;}
    memcpy(copy,stones,sizeof stones);
}
static void check_colors(void){
    Charm guard={{{86,2},{0,0}},2,1,5},ice={{{30,7},{25,4}},2,2,7};
    Charm weak={{{71,2},{80,-1}},2,1,5},blunt={{{39,2},{80,2}},3,2,9};
    assert(rarity(guard)==5 && rarity(ice)==7 && rarity(weak)==5 && rarity(blunt)==9);
    stage=MATERIAL;native=1;result_page=0;
    count=preview(SLOT,guard,ice,0,0);
    output_dirty=1;used=0;update_output(ui);
    assert(count==2 && results[0].holes==2 && results[1].holes==1);
    assert(results[0].rare==5 && results[1].rare==5);
    assert(used==2 && palette_requests[0]==4 && palette_requests[1]==4);
    count=preview(RISK,weak,blunt,1,0);
    output_dirty=1;used=0;update_output(ui);
    assert(count==2 && results[0].s[1].pt==1 && results[1].s[1].pt==-1);
    assert(results[0].rare==6 && results[1].rare==5);
    assert(used==2 && palette_requests[0]==5 && palette_requests[1]==4);
    total=count=10;
    for(int i=0;i<10;i++){results[i]=guard;results[i].rare=i+1;}
    output_dirty=1;used=0;update_output(ui);
    assert(used==10);
    for(int i=0;i<10;i++)assert(palette_requests[i]==9-i);
    close_output();native=0;holes=native_lines=0;
    puts("PASS: slot R5/R5, repair R6/R5 and R1-R10 palette mapping");
}
static void transactions(void){
    Charm a=stone(5,0,1), b=stone(6,0,2), g=stone(2,0,2);
    int hits=0,slots=0,kept=0;
    mode=SAFE;target=1;first=3;second=4;protection=BOX_MAX;
    read_box();assert(settle()==CHANGED && stones[3][19]==1 && !stones[4][4]);
    assert(stones[3][6]==product.rare && stones[3][18]==2 && !stones[3][20]);
    memcpy(stones,copy,sizeof stones);
    int safe_seen=0,slot_seen=0;
    for(int j=1;j<=10;j++){
        for(int op=SLOT;op<=SAFE;op++){
            memcpy(stones,copy,sizeof stones);
            stones[2][18]=2+j%5;stones[2][20]=j/5;
            stones[2][6]=stone(2+j%5,0,j/5).rare;
            mode=op;target=op==SAFE;first=op==SAFE?4:0;second=1;
            if(op==SAFE){memcpy(stones[1],stones[4],44);stones[1][19]=9;stones[1][6]=stone(3,9,0).rare;}
            read_box();
            int st=settle();
            assert(st!=INVALID && !stones[1][4] && stones[first][6]==product.rare);
            if(op==SAFE){
                assert(stones[4][19]==(st==UNCHANGED?8:9));
                safe_seen|=st==UNCHANGED?1:2;
            } else {
                assert(stones[0][20]==(st==FAILED?1:2));
                slot_seen|=st==FAILED?1:2;
            }
        }
    }
    assert(safe_seen==3 && slot_seen==3);
    memcpy(stones,copy,sizeof stones);
    target=0;
    for(unsigned k=0;k<10000;k++){
        mode=RISK;
        int status=roll(a,b,0,k);
        int protected_status=roll(a,b,&g,k);
        assert((status==CHANGED && protected_status==CHANGED && product.s[0].pt==6) ||
               (status==BROKEN && protected_status==FAILED && same(product,g)==0 && product.s[0].pt==2));
        hits+=status==CHANGED;
        mode=SLOT;
        slots+=roll(a,b,0,k)==CHANGED;
        mode=SAFE;target=1;
        kept+=roll(stone(3,8,0),stone(3,9,0),0,k)==UNCHANGED;
        target=0;mode=FUSE;
        assert(roll(a,b,0,k)==CHANGED && rarity(product)==product.rare);
        Charm result=product;
        assert(roll(b,a,0,k)==CHANGED && same(result,product));
    }
    assert(hits>2400 && hits<2800 && slots>2300 && slots<2700 && kept>4700 && kept<5300);
    for(unsigned i=0;i<4;i++){
        memcpy(stones,copy,sizeof stones);read_box();
        first=0;second=1;mode=RISK;protection=BOX_MAX;current[DECIDE]=0;
        if(!i)stones[1][10]=1;
        if(i==1)stones[0][18]=4;
        if(i==2)second=first;
        if(i==3)current[DECIDE]=1;
        unsigned char snapshot[sizeof stones];memcpy(snapshot,stones,sizeof stones);
        assert(settle()==INVALID && !memcmp(stones,snapshot,sizeof stones));
    }
    for(int guard=0;guard<=1;guard++){
        int seen=0;
        for(int j=1;j<=6;j++){
            memcpy(stones,copy,sizeof stones);
            stones[4][18]=j;
            read_box();first=0;second=1;protection=guard?2:BOX_MAX;current[DECIDE]=guard;
            int status=settle();
            assert(!stones[1][4]);
            if(status==CHANGED){assert(stones[0][18]==6 && stones[2][4]);seen|=1;}
            else if(guard){assert(status==FAILED && stones[0][18]==2 && !stones[2][4]);seen|=2;}
            else {assert(status==BROKEN && !stones[0][4] && stones[2][4]);seen|=2;}
            assert(!memcmp(stones+3,copy+3,44));
            assert(settle()==INVALID);
        }
        assert(seen==3);
    }
    memcpy(stones,copy,sizeof stones);
    printf("PASS: transaction checks, cap %d, slot %d, safe unchanged %d per 10000\n",hits,slots,kept);
}
static void check_stage_help(void){
    unsigned old_page=page,old_stage=stage,old_row=current[stage],old_filter=filters[stage],preview_page=result_page;
    unsigned char snapshot[sizeof stones];
    memcpy(snapshot,stones,sizeof stones);
    press(help_mask);assert(book_open);
    press(32);press(CONFIRM);assert(book_open && book_page==1);
    press(CANCEL);assert(!book_open);
    mouse_at(1150,690,1);assert(book_open);
    mouse_at(1150,690,0);mouse_at(1150,690,4);assert(!book_open);
    mouse_at(1150,690,0);
    assert(page==old_page && stage==old_stage && current[stage]==old_row);
    assert(filters[stage]==old_filter && result_page==preview_page && !memcmp(snapshot,stones,sizeof stones));
}
static void guide_test(void){
    mouse_at(1010,155,0);assert(object[173]==2);
    for(help_mask=1;help_mask<=8;help_mask*=8){
        press(help_mask);assert(book_open && free_mode);
        press(CONFIRM);assert(page==WORKSHOP && book_open);
        for(int k=0;k<CHAPTERS;k++){
            assert(book_page==k);forge_onImGuiFreeRender();press(32);
        }
        wheel_key="Wheel Up";press(0);assert(book_page==CHAPTERS-1);
        press(help_mask);assert(!book_open && object[173]==2);
    }
    help_mask=1;
    mouse_at(1150,690,1);assert(book_open);
    mouse_at(1150,690,1);assert(book_open);
    mouse_at(950,570,0);mouse_at(950,570,1);assert(book_page==1);
    mouse_at(950,570,4);assert(!book_open && free_mode);
    mouse_at(950,570,0);press(1);press(CANCEL);
    assert(!book_open && object[173]==2 && page==WORKSHOP);
    mouse_at(1000,60,0);assert(!object[173]);
    puts("PASS: native help bindings, seven pages, mouse, input isolation and cursor restore");
}
int main(){
    setup();
    FIELD(Word,memory,24)=1;
    FIELD(Word,help_window,0)=(Word)methods;
    FIELD(GameFn,methods,100)=help_set;
    base=(Word)memory;ui=(Word)object;original_tick=stock;
    FIELD(Word,base,16)=(Word)pad;
    FIELD(Word,panel,76)=ui+160;FIELD(Word,panel,84)=ui+304;
    object[174]=2;
    transactions();check_colors();
    press(0);assert(object[174]==3);
    press(CONFIRM);assert(object[4]==2);press(0);
    press(16);press(CONFIRM);assert(object[4]==3);press(0);
    press(16);
    for(int i=0;i<100;i++){
        assert(shown && shown[0]);
        const char *home_text=shown;
        press(CONFIRM);assert(!visible && page==WORKSHOP && shown!=home_text);
        mouse_at(1000,155,1);assert(page==WORKSHOP && object[173]==0);
        mouse_at(1000,155,1);assert(page==WORKSHOP);
        mouse_at(1000,155,0);
        if(!i)guide_test();
        const char *combine=shown;
        press(CONFIRM);assert(size==11 && count==11);
        assert(!strstr(shown,"可用顺序") && !order_visible);
        press(32);assert(current[stage]==9);assert(FIELD(uint32_t,ui,428)==0xffff);
        press(CONFIRM);assert(stage==BASE_STONE);press(128);
        for(int f=0;f<8;f++){
            if(f==0){mouse_at(1000,110,4);mouse_at(1000,110,0);assert(filters[stage]!=AVAILABLE);}
            else if(f==1){mouse_at(1150,644,1);mouse_at(1150,644,0);}
            else press(0x1000);
            if(filters[stage]==DOUBLE) { assert(count==5);for(unsigned j=0;j<count;j++) assert(box[choices[j]].s[1].id); }
            if(filters[stage]==USABLE) assert(count==5);
        }
        assert(filters[stage]==AVAILABLE);
        press(CONFIRM);assert(count==4 && choices[0]==1);
        assert(upper_rec==(Word)stones[0] && lower_rec==(Word)stones[1]);
        assert(FIELD(uint32_t,below,172)==236);
        press(16);assert(upper_rec==(Word)stones[0] && lower_rec==(Word)stones[2]);
        press(16);press(16);press(16);
        draws=lines=0;forge_onImGuiFreeRender();assert(draws && lines==(total>PAGE_ROWS?PAGE_ROWS:total));
        press(CONFIRM);assert(stage==PRODUCTS && count>0 && !strchr(shown,'%'));
        press(CANCEL);press(CANCEL);assert(!lower);press(CANCEL);
        press(16);assert(shown!=combine);
        const char *slot=shown;
        press(CONFIRM);press(CONFIRM);assert(count);
        press(CONFIRM);assert(stage==PRODUCTS && count==2);
        press(CANCEL);press(CANCEL);press(CANCEL);
        press(16);assert(shown!=slot);
        const char *enhance=shown;
        press(CONFIRM);assert(shown!=enhance);
        const char *safe=shown;
        press(CONFIRM);press(CONFIRM);press(CONFIRM);assert(!count);
        press(CANCEL);press(CANCEL);press(CANCEL);assert(shown==safe);
        assert(page==UPGRADE&&object[174]==2);check_stage_help();
        assert(free_mode);
        mouse_at(1000,60,0);mouse_at(1000,110,0);assert(object[173]==1);
        mouse_at(1000,110,1);assert(stage==BASE_STONE&&page==LIST&&mode==RISK);
        mouse_at(1000,110,1);assert(stage==BASE_STONE);
        mouse_at(1000,110,0);wheel_key="Wheel Down";press(0);assert(current[stage]==9);
        wheel_key="Wheel Up";press(0);assert(current[stage]==0);
        mouse_at(1000,174,1);assert(stage==TARGET);
        mouse_at(1000,60,0);mouse_at(1000,60,1);assert(stage==MATERIAL);
        press(CANCEL);press(CANCEL);assert(stage==BASE_STONE);
        mouse_at(1000,110,0);mouse_at(1000,110,1);assert(stage==TARGET);
        mouse_at(1000,60,0);mouse_at(1000,60,1);assert(stage==DECIDE);
        mouse_at(1000,110,1);assert(stage==DECIDE);
        mouse_at(1000,110,0);mouse_at(1000,110,1);assert(stage==MATERIAL);
        mouse_at(1000,110,0);mouse_at(1000,110,1);assert(stage==PROTECT);
        mouse_at(1000,110,0);for(int j=0;j<5;j++)press(CANCEL);assert(page==UPGRADE);
        mouse_at(1000,60,0);assert(object[173]==0);
        press(16);assert(!visible && shown!=safe && strcmp(shown,"固定提升技能点，封顶强化失败可能碎石，可选强化保护")==0);
        press(CONFIRM);check_stage_help();press(CONFIRM);check_stage_help();press(CONFIRM);assert(stage==DECIDE && count==2);check_stage_help();
        press(CONFIRM);assert(stage==MATERIAL);press(CONFIRM);assert(stage==PRODUCTS && count==1);
        press(CANCEL);press(CANCEL);assert(stage==DECIDE);
        press(16);press(CONFIRM);assert(stage==MATERIAL);check_stage_help();press(CONFIRM);assert(stage==PROTECT && count);check_stage_help();
        press(CONFIRM);assert(stage==PRODUCTS && count==2);check_stage_help();
        for(int j=0;j<7;j++) press(CANCEL);
        assert(!memcmp(copy,stones,sizeof stones));
        assert(!visible && shown==enhance);
        assert(page==WORKSHOP&&object[173]==2);
        press(CANCEL);assert(visible && changes==2*(i+1) && shown==home_text);assert(!free_mode && page==HOME&&object[173]==2);
    }
    press(CONFIRM);press(0);press(CONFIRM);press(CONFIRM);press(CONFIRM);
    assert(stage==PRODUCTS && current[PRODUCTS]==0 && object[173]==0);
    press(16);assert(current[PRODUCTS]==1);
    press(CONFIRM);assert(stage==MATERIAL && !memcmp(stones,copy,sizeof stones));
    press(CONFIRM);unsigned outcomes=total;upper_rec=0;mouse_at(1000,60,1);assert(stage==DONE && stones[0][4] && !stones[1][4]);
    assert(total==outcomes && total && detail_open && !lower && upper_rec==(Word)stones[0]);
    assert(!strcmp(shown,"成功") && FIELD(uint32_t,get_panel(ui,4,0,0),172)==FIELD(uint32_t,base,44)+152);
    mouse_at(1000,60,1);assert(stage==DONE);
    mouse_at(1000,60,0);check_stage_help();press(CONFIRM);assert(stage==BASE_STONE && size==10);
    assert(FIELD(uint32_t,get_panel(ui,4,0,0),172)==FIELD(uint32_t,base,44));
    press(CANCEL);press(CANCEL);assert(page==HOME);
    assert(order_visible);
    // Identical charms, with a consumed material before the result on page two.
    for(int j=0;j<13;j++)memcpy(stones[j],copy[0],44);
    page=LIST;mode=FUSE;read_box();enter(ui,BASE_STONE);
    press(32);press(16);assert(positions[choices[current[BASE_STONE]]]==13);
    press(CONFIRM);press(CONFIRM);press(CONFIRM);assert(stage==DONE);
    press(CANCEL);assert(stage==BASE_STONE && current[stage]==9);
    assert(positions[choices[9]]==13 && object[209]==0 && FIELD(uint16_t,ui,212)==1);
    assert(!strstr(shown,"可用顺序") && !order_visible);
    press(0x1000);assert(order_visible && strstr(shown,"孔数"));
    panels(ui,0);memcpy(stones,copy,sizeof stones);
    page=LIST;mode=RISK;first=0;second=1;target=0;current[DECIDE]=0;protection=BOX_MAX;
    int shattered=0;
    for(int j=1;j<=6 && !shattered;j++){
        memcpy(stones,copy,sizeof stones);stones[4][18]=j;read_box();
        enter(ui,PRODUCTS);press(CONFIRM);assert(stage==DONE && total==1);
        shattered=!stones[0][4];
        if(shattered)assert(!detail_open && strstr(shown,"碎裂"));
        else assert(detail_open);
        panels(ui,0);
    }
    assert(shattered);memcpy(stones,copy,sizeof stones);read_box();
    page=LIST;stage=PRODUCTS;mode=FUSE;
    Charm fast={{{77,2},{66,2}},2,1,6},thunder={{{77,2},{29,-6}},2,0,5};
    assert(rarity(fast)==6 && rarity(thunder)==5);
    count=preview(FUSE,fast,thunder,0,0);
    assert(count==10 && PAGE_ROWS>=count);
    native=1;output_dirty=1;result_page=0;update_output(ui);
    assert(output_ready && native_lines==10 && holes==30 && !flip_output(ui,2));
    for(unsigned j=1;j<count;j++)assert(!before(results[j],results[j-1]));
    assert(results[0].rare==6 && results[0].s[0].id==66 && results[0].s[1].id==29);
    assert(before(fast,thunder));
    Charm low=fast;low.s[0].pt--;assert(before(fast,low));
    low=fast;low.s[1].pt--;assert(before(fast,low));
    low=fast;low.holes=0;assert(before(fast,low));
    low=fast;low.s[1]=(Skill){0,0};assert(before(fast,low));
    close_output();native=0;native_lines=holes=0;
    puts("PASS: all ten screenshot outcomes on one page, original rarity ordering");
    int found=0;
    for(int id=1;id<256&&!found;id++){
        Range a=ranges[6][id],b=ranges[7][id];
        if(!a.hi||!b.hi)continue;
        for(int j=id+1;j<256&&!found;j++){
            Range c=ranges[6][j],d=ranges[7][j];if(!c.hi||!d.hi)continue;
            Charm x={{{id,a.lo},{j,c.lo}},3,0,0},y={{{j,c.hi},{id,b.hi}},3,3,0};
            x.rare=rarity(x);y.rare=rarity(y);
            if(!x.rare||!y.rare)continue;
            count=preview(FUSE,x,y,0,0);
            if(count<=PAGE_ROWS)continue;
            found=1;lines=0;result_page=0;
            unsigned seen[64]={0};
            for(int trial=0;trial<20000;trial++){
                Charm out=roll_fusion();
                unsigned k=0;while(k<count && !same(out,results[k]))k++;
                assert(k<count);seen[k]++;
            }
            for(unsigned k=0;k<count;k++)assert(seen[k]);
            puts("PASS: all dual-input fusion rows reachable");
            do{forge_onImGuiFreeRender();press(32);}while(result_page);
            assert(lines==count);
            for(unsigned k=1;k<count;k++)assert(!before(results[k],results[k-1]));
            native=1;stage=MATERIAL;list_open=1;current[stage]=3;
            output_dirty=1;update_output(ui);assert(output_ready);
            unsigned pages=(count+PAGE_ROWS-1)/PAGE_ROWS;
            for (unsigned p=1;p<pages;p++) {
                axis=1;press(32);press(32);assert(result_page==p && current[stage]==3);
                axis=0;press(0);
            }
            assert(native_lines==count && holes==count*3);
            axis=-1;press(128);assert(result_page==pages-2 && current[stage]==3);
            axis=0;press(0);
            workshop_pointer(1);press(0);
            mouse_at(380,175,1);assert(result_page==pages-1 && current[stage]==3);
            mouse_at(380,175,0);wheel_key="Wheel Up";press(0);
            assert(result_page==pages-2 && current[stage]==3);
            unsigned expected=count;
            Charm pair[]={x,y};
            for(int k=0;k<2;k++){
                Charm c=pair[k];stones[k][6]=c.rare;stones[k][20]=c.holes;
                for(int s=0;s<2;s++){stones[k][16+s]=c.s[s].id;stones[k][18+s]=c.s[s].pt;}
            }
            read_box();enter(ui,PRODUCTS);press(32);assert(result_page==1);check_stage_help();
            press(CONFIRM);assert(stage==DONE && result_page==1 && total==expected && output_ready);
            for(unsigned k=1;k<total;k++)assert(!before(results[k],results[k-1]));
            axis=-1;press(0);assert(result_page==0);axis=0;press(0);
            panels(ui,0);count=expected;
            workshop_pointer(0);close_output();assert(!output_box && !output_ready);
            printf("Paged %u legal outcomes, ids %d and %d\n",count,id,j);
        }
    }
    assert(found);page=HOME;
    press(CANCEL);assert(object[4]==4&&stock_calls==3);
    puts("PASS: entry click, result detail, shatter, result paging, mouse hover, click, hold, wheel, filters, optional cap protection, native rows, stick routing, nine-row mapping, filters, locked rows, rules, inventory filters, preview, guards, unchanged records, native panel hide/restore, exact risk text, help dispatch and text changes, native routes, 100 workshop cycles, upgrade menu, cancel and restore");
}
"""
with tempfile.TemporaryDirectory(dir=project/'build') as folder:
    exe=Path(folder)/'menu_check.exe'
    subprocess.run(['02_toolchain/winlibs/mingw64/bin/gcc.exe','-I',str(project/'src'),'-x','c','-','-o',str(exe)],input=source.encode(),check=True)
    subprocess.run([str(exe)],check=True)
