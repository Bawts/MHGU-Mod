// Forge reports pointer coordinates in the game's 1280x720 UI space.
// Keep stock menu handling on HOME. Only the custom pages own a free pointer.
extern int forge_input_getMouse(float *,float *,uint32_t *);
extern int forge_input_getKeyPressed(char *,unsigned);
extern void forge_input_setMouseFree(int);
static float last_x,last_y;
static uint32_t held;
static int book_open,book_page;
static int pointer_active,entry_click;

static void workshop_pointer(int on)
{
    if (pointer_active==on) return;
    pointer_active=on;
    forge_input_setMouseFree(on);
    held=0;
    entry_click=on;
}

static int wheel_direction(void)
{
    char key[16];
    int wheel=0;
    if (forge_input_getKeyPressed(key,sizeof key) && key[0]=='W' && key[1]=='h' &&
        key[2]=='e' && key[3]=='e' && key[4]=='l' && key[5]==' ')
        wheel=key[6]=='U' ? -1 : 1;
    return wheel;
}

static Word pointer_input(Word ui)
{
    float x,y;
    uint32_t buttons;
    if (!forge_input_getMouse(&x,&y,&buttons)) return 0;
    unsigned click=buttons & ~held;
    held=buttons;
    int moved=x!=last_x || y!=last_y;
    last_x=x;
    last_y=y;
    // The stock menu can hand over the same physical click one tick later.
    if (entry_click) {
        entry_click=buttons&1;
        return 0;
    }
    int wheel=wheel_direction();
    if (book_open) {
        if ((click&12) || ((click&1) && (x<210 || x>=1070 || y<93 || y>=621 ||
            (y>=541 && x>=420 && x<860)))) return CANCEL;
        if ((click&1) && y>=541) return x<420 ? 128 : 32;
        return wheel ? (wheel<0 ? 128 : 32) : 0;
    }
    if ((click&1) && x>=1100 && x<1268 && y>=670 && y<708)
        return GAME(0x65f830)(0,0,0,0);
    int box_open=page==LIST && list_open && stage!=PRODUCTS;
    if (click&8) return CANCEL;
    if (click&4) return box_open ? 0x1000 : CANCEL;
    if (page==LIST && count && total && (stage==MATERIAL || stage==PROTECT || stage==PRODUCTS || stage==DONE)) {
        if (x>=24 && x<440 && y>=90 && y<544 && (wheel || (click&1))) {
            flip_output(ui,(wheel ? wheel<0 : x<232) ? 1 : 2);
            return 0;
        }
        if (stage==DONE && detail_open && x>=446 && x<832 &&
            (wheel || ((click&1) && y>=426 && y<457)))
            return (wheel ? wheel<0 : x<640) ? 0x100 : 0x200;
        if ((stage==PRODUCTS || stage==DONE) && wheel && x<850) {
            flip_output(ui,wheel<0 ? 1 : 2);
            return 0;
        }
    }
    if (box_open) {
        if ((click&1) && x>=1090 && y>=624 && y<674) return 0x1000;
        if (x>=468 && x<852 && (wheel || ((click&1) &&
            ((y>=274 && y<305) || (lower && y>=510 && y<541)))))
            return (wheel ? wheel<0 : x<660) ? 0x100 : 0x200;
        if (wheel && count>9) return wheel<0 ? 128 : 32;
        if ((click&1) && y>=56 && y<96 && count>9) {
            if (x>=1120 && x<1160) return 128;
            if (x>=1220 && x<1260) return 32;
        }
    }
    if (wheel) return wheel<0 ? 16 : 64;
    if (!moved && !(click&1)) return 0;
    if (box_open) {
        if (x<862 || x>=1252 || y<98 || y>=386) return 0;
        unsigned row=(unsigned)(y-98)/32;
        unsigned index=current[stage]/9*9+row;
        if (index>=count) return 0;
        if (current[stage]!=index) {
            current[stage]=index;
            FIELD(uint8_t,ui,209)=row;
            describe_stone(ui);
        }
    } else {
        if (x<850 || x>=1268 || y<40 || y>=184) return 0;
        unsigned row=(unsigned)(y-40)/48;
        if (row>=FIELD(uint8_t,ui,CURSOR+14)) return 0;
        if (row!=FIELD(uint8_t,ui,CURSOR+13)) {
            FIELD(uint8_t,ui,CURSOR+13)=row;
            if (page==LIST) {
                current[stage]=row;
                if (stage!=PRODUCTS && stage!=DONE) draw_list(ui);
            } else describe(row);
        }
    }
    return (click&1) ? CONFIRM : 0;
}
