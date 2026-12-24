#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef unsigned Word;
typedef Word (*Call)(Word, Word, Word, Word);
enum {MENU_PAD=0,PRESSED=0x6bfc, STYLE_ROW=6};
static uint8_t mem[32000];
#define FIELD(type,obj,off) (*(type*)(mem+(obj)+(off)))
static Word base, buttons, seen;
static float mx,my;
static bool installed=true, horn=true, overlay;
static const char *key;
static Word local_record(void){return 1;}
static bool is_horn(Word r){return r && horn;}
static Word call(Word a,Word b,Word c,Word d,Word e){assert(!e && a==0x548e24 && b==16 && !c && !d);return 0;}
static void forge_log(int level,const char *msg,...){(void)level;(void)msg;}
#include "mouse.inc"
int forge_input_getMouse(float *x,float *y,Word *b){*x=mx;*y=my;*b=buttons;return !overlay;}
int forge_input_getKeyPressed(char *out,unsigned n){return snprintf(out,n,"%s",key)>0;}
bool forge_graphics_isMenuVisible(void){return overlay;}
static Word tick(Word ui,Word b,Word c,Word d){
    (void)ui;(void)b;(void)c;(void)d;
    seen=FIELD(Word,64,PRESSED);
    return 11;
}
int main(void){
    native_status_tick=tick;
    FIELD(Word,0,0)=64;
    uint8_t row=5;
    mx=1000; my=315;
    assert(!style_mouse(16,&row)&&row==5);
    my=316;
    assert(!style_mouse(16,&row)&&row==6&&mem[41]==6);
    row=4;
    assert(!style_mouse(16,&row)&&row==4);
    buttons=1;
    assert(style_mouse(16,&row)&&row==6);
    assert(!style_mouse(16,&row));
    buttons=0;my=352;row=3;
    assert(!style_mouse(16,&row)&&row==3);
    FIELD(Word,64,PRESSED)=0x40;
    key="Wheel Down";assert(status_tick(8,0,0,0)==11&&seen==32&&FIELD(Word,64,PRESSED)==64);
    key="Wheel Up";status_tick(8,0,0,0);assert(seen==128);
    horn=false;status_tick(8,0,0,0);assert(seen==64);
    horn=true;overlay=true;status_tick(8,0,0,0);assert(seen==64);
    overlay=false;FIELD(Word,64,PRESSED)=32;status_tick(8,0,0,0);assert(seen==32);
    FIELD(Word,64,PRESSED)=0;key="Space";status_tick(8,0,0,0);assert(!seen);
    puts("OK hover, bounds, direction, click, wheel, restore, non-horn, overlay");
}

