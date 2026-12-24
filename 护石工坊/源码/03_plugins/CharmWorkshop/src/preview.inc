// Forge free-render uses viewport pixels. Match the game's centered 1280x720 layout.
typedef struct { float x,y; } Vec;
extern Word igGetMainViewport(void);
extern Word igGetForegroundDrawList_Nil(void);
extern void ImDrawList_AddRectFilled(Word,Vec,Vec,uint32_t,float,int);
extern void ImDrawList_AddCircle(Word,Vec,float,uint32_t,int,float);
extern void ImDrawList_AddText_FontPtr(Word,Word,float,Vec,uint32_t,const char *,const char *,float,Word);
static Word canvas;
static float scale,left,top;
static Vec point(float x,float y)
{
    return (Vec){left+x*scale,top+y*scale};
}
static void rect(float x,float y,float w,float h,uint32_t color)
{
    ImDrawList_AddRectFilled(canvas,point(x,y),point(x+w,y+h),color,0,0);
}
static void text_at(float x,float y,float height,uint32_t color,const char *s)
{
    ImDrawList_AddText_FontPtr(canvas,0,height*scale,point(x,y),color,s,0,0,0);
}
static void corner(int x,int y,int dx,int dy)
{
    const uint32_t gold=0xff6feeff;
    rect(x-7,y-7,14,14,0xff000000);
    rect(x-5,y-5,10,10,gold);
    rect(x-3,y-3,6,6,0xff000000);
    rect(x+(dx<0?-5:0),y+(dy<0?-2:0),5,2,gold);
}
static void result_row(int y,Charm c)
{
    static const uint32_t colors[]={0,0xffeeeeee,0xffffd5ad,0xff90ecf7,0xffb498ed,
        0xff75cd76,0xffea875e,0xff8373ff,0xffec80b0,0xff71c3fc,0xff80e9ab};
    char buf[16];
    number(put(buf,"R"),c.rare);
    text_at(35,y+7,15,colors[c.rare],buf);
    for (int k=0;k<2;k++) {
        Skill s=c.s[k];
        int x=72+k*157;
        text_at(x,y+8,13,0xffeaeaea,s.id ? names[s.id] : "-----");
        if (s.id) {
            number(put(buf,s.pt<0?"-":"+"),s.pt<0?-s.pt:s.pt);
            text_at(x+117,y+6,16,s.pt<0 ? 0xff9999ff : 0xffeeeeee,buf);
        }
    }
    for (int i=0;i<3;i++) {
        int x=393+19*i;
        if (i<c.holes) ImDrawList_AddCircle(canvas,point(x,y+15),6*scale,0xffeeeeee,20,1.6f*scale);
        else rect(x-7,y+14,14,2,0xffbbbbbb);
    }
}

#include "notes.inc"

EXPORT void forge_onImGuiFreeRender(void)
{
    if (!book_open && (output_ready || page!=LIST || !owner || !count || !total ||
        (stage!=MATERIAL && stage!=PRODUCTS && stage!=PROTECT && stage!=DONE))) return;
    Word vp=igGetMainViewport();
    if (!vp) return;
    float w=FIELD(float,vp,16),h=FIELD(float,vp,20);
    scale=w/1280;
    if (scale>h/720) scale=h/720;
    if (scale<=0) return;
    left=FIELD(float,vp,8)+(w-1280*scale)/2;
    top=FIELD(float,vp,12)+(h-720*scale)/2;
    canvas=igGetForegroundDrawList_Nil();
    if (!canvas) return;
    if (book_open) { draw_notes(); return; }

    unsigned start=result_page*PAGE_ROWS;
    if (start>=total) return;
    unsigned rows=total-start;
    if (rows>PAGE_ROWS) rows=PAGE_ROWS;
    int bottom=158+30*(rows<9 ? 9 : rows);
    rect(26,97,422,bottom-92,0xc5090708);
    rect(30,100,414,4,0xff20379d);
    rect(30,104,414,32,0xff333667);
    rect(30,136,414,bottom-136,0x9f211517);
    rect(30,bottom,414,3,0xff20379d);
    text_at(37,109,19,0xff45e7ff,"可能产物");
    char buf[48];
    char *p=number(put(buf,"合法组合  "),total);
    put(p," 种");
    text_at(292,111,15,0xffeeeeee,buf);
    if (total>PAGE_ROWS) {
        p=number(put(buf,"<  "),result_page+1);
        p=number(put(p," / "),(total+PAGE_ROWS-1)/PAGE_ROWS);
        put(p,"  >");
        text_at(152,111,15,0xff67edff,buf);
    }
    const int edges[]={66,181,223,338,380};
    for (int i=0;i<5;i++) rect(edges[i],136,1.5f,bottom-136,0xff443c40);
    for (int y=158;y<=bottom;y+=30) rect(30,y,414,1.5f,0xff443c40);
    text_at(36,140,13,0xffc9bbba,"稀有");
    text_at(78,140,13,0xffc9bbba,"固有技能 1");
    text_at(235,140,13,0xffc9bbba,"固有技能 2");
    text_at(398,140,13,0xffc9bbba,"插槽");
    for (unsigned i=0;i<rows;i++) result_row(158+30*i,results[start+i]);
    corner(30,101,1,1);corner(444,101,-1,1);
    corner(30,bottom,1,-1);corner(444,bottom,-1,-1);
}
