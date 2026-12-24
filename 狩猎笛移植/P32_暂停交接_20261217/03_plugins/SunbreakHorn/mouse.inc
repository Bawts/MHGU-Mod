// Forge supplies 1280 x 720 coordinates. The host sometimes learns row 6 at row 0.
extern int forge_input_getMouse(float *,float *,Word *);
extern int forge_input_getKeyPressed(char *,unsigned);
extern bool forge_graphics_isMenuVisible(void);
static Call native_status_tick;
static bool over_seventh, left_down;

static bool style_mouse(Word box, uint8_t *row)
{
    float x, y;
    Word buttons;
    if (!forge_input_getMouse(&x,&y,&buttons)) {
        over_seventh = left_down = false;
        return false;
    }
    bool hit = x >= 896 && x < 1252 && y >= 316 && y < 352;
    bool click = hit && (buttons & 1) && !left_down;
    left_down = (buttons & 1) != 0;
    if (hit && (!over_seventh || click) && *row != STYLE_ROW) {
        FIELD(uint8_t, box, 25) = *row = STYLE_ROW;
        call(0x548e24, box, 0, 0, 0);
        forge_log(1, "[rise-horn] style mouse row 7");
    }
    over_seventh = hit;
    return click;
}

// The hunter status screen reads Left/Right before calling the host's list cursor.
// Supply one missing key edge for that update only, leaving real pad presses intact.
static Word status_tick(Word ui, Word b, Word c, Word d)
{
    Word pad = FIELD(Word, base, MENU_PAD);
    char key[16] = {0};
    if (!installed || !pad || !forge_input_getKeyPressed(key, sizeof key) ||
        key[0]!='W' || key[1]!='h' || key[2]!='e' || key[3]!='e' || key[4]!='l' ||
        key[5]!=' ' || (key[6]!='U' && key[6]!='D') || forge_graphics_isMenuVisible() ||
        !is_horn(local_record()))
        return native_status_tick(ui,b,c,d);

    Word pressed = FIELD(Word,pad,PRESSED);
    Word repeat = FIELD(Word,pad,PRESSED+56);
    if ((pressed & 0xf0a0) || (repeat & 0xa0))
        return native_status_tick(ui,b,c,d);
    Word turn = key[6]=='U' ? 0x80 : 0x20;
    unsigned before = FIELD(uint16_t,ui,412);
    FIELD(Word,pad,PRESSED) = (pressed & ~0x50u) | turn;
    Word result = native_status_tick(ui,b,c,d);
    FIELD(Word,pad,PRESSED) = pressed;
    forge_log(1,"[rise-horn] status wheel %u page %u -> %u",turn,before,FIELD(uint16_t,ui,412));
    return result;
}

