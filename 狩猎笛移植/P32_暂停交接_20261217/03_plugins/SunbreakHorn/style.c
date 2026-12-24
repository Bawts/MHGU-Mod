#include <stdbool.h>
#include <stdint.h>

typedef uint32_t Word;
typedef Word (*Call)(Word, Word, Word, Word);
typedef struct { uint16_t major, minor, patch; char name[64]; } PluginInitParam;
typedef struct { void *target, *detour, *original, *context; void **cell; bool has_context; } Hook;
extern Word forge_mem_getMainTextAddr(void);
extern Hook forge_hook_create(void *, void *, void **);
extern void forge_log(int, const char *, ...);
extern bool forge_fs_mountSaveData(void);
extern void forge_fs_unmountSaveData(void);
extern void *fopen(const char *, const char *);
extern Word fread(void *, Word, Word, void *);
extern Word fwrite(const void *, Word, Word, void *);
extern int fclose(void *);

#define EXPORT __attribute__((visibility("default")))
#define FIELD(type, object, offset) (*(type *)(uintptr_t)((object) + (offset)))

enum {
    PLAYER_MANAGER = 0x1885b58, LOCAL_ACTOR = 0x2772c4, PLAYER_RECORD = 0x275a30,
    CHARACTER_MANAGER = 0x188c76c, CHARACTER_INDEX = 64, CHARACTERS = 3,
    EQUIP_RECORD = 0x13c4, WEAPON_KIND = 1236, NATIVE_STYLE = 1241, HORN = 12,
    HORN_VTABLE = 0x174fb80, LMT_VTABLE = 0x1792f98, HORN_BANK = 5,
    MOTION_BANK = 0xf04 + 4 * HORN_BANK, MOTION_DATA = 0x64,
    RESOURCE_MANAGER = 0x2126a64, ARC_TYPE = 0x2124df0,
    SET_MOTION_BANK = 0x957400, RETAIN_RESOURCE = 0x887648, RELEASE_RESOURCE = 0x887660,
    MENU_PAD = 0x188c670, PRESSED = 0x6bfc, ACCEPT = 0x2000,
    STYLE_ROW = 6, STYLE_NODE = 0x4e, GUILD_NODE = 7,
};

static Word white_score,red_score;
static Word swing_hts,swing_shape,slam_hts,horn_pel;
static Word base, style_box, archive, preview, bound_actor, held_stock;
static bool attempted, installed, archive_failed, choose_preview, settings_loaded;
static uint8_t selected;
static Call native_open, native_tick, native_describe, native_status_large, native_status_small;
static const char name[] = "曙光风格";
static const char help[] = "狩猎笛专用。曙光响模式，三色集齐后可用三音。";
static const char settings_path[] = "savedata:/rise_horn_preview.bin";

static Word call(Word offset, Word a, Word b, Word c, Word d)
{
    return ((Call)(uintptr_t)(base + offset))(a, b, c, d);
}

static Word local_record(void)
{
    Word manager = FIELD(Word, base, PLAYER_MANAGER);
    return manager ? call(PLAYER_RECORD, manager, 0, 0, 0) : 0;
}

static bool is_horn(Word record)
{
    return record && FIELD(uint8_t, record, WEAPON_KIND) == HORN;
}

static void load_setting(void)
{
    if (settings_loaded || !forge_fs_mountSaveData()) return;
    void *file = fopen(settings_path, "rb");
    if (file) {
        uint8_t value = 0;
        if (fread(&value, 1, 1, file) == 1) selected = value & 7u;
        fclose(file);
    }
    forge_fs_unmountSaveData();
    settings_loaded = true;
}

static unsigned character_mask(void)
{
    Word manager = FIELD(Word, base, CHARACTER_MANAGER);
    unsigned slot = manager ? FIELD(Word, manager, CHARACTER_INDEX) : CHARACTERS;
    return slot < CHARACTERS ? 1u << slot : 0;
}

static bool preview_selected(void)
{
    load_setting();
    return (selected & character_mask()) != 0;
}

static void select_style(bool enable)
{
    unsigned mask = character_mask();
    if (!mask) return;
    load_setting();
    uint8_t next = (uint8_t)(enable ? selected | mask : selected & ~mask);
    if (next == selected) return;
    selected = next;
    forge_log(1, "[rise-horn] style enabled=%u", enable);
    settings_loaded = true;
    bool saved = false;
    if (forge_fs_mountSaveData()) {
        void *file = fopen(settings_path, "wb");
        if (file) {
            unsigned count = fwrite(&selected, 1, 1, file);
            saved = !fclose(file) && count == 1;
        }
        forge_fs_unmountSaveData();
    }
    if (!saved) forge_log(2, "[rise-horn] style change could only be kept for this session");
}

static void set_text(Word ui, Word node, Word part, const char *text)
{
    call(0x56ea08, ui, node, part, (Word)(uintptr_t)text);
}

static void label_current(Word menu)
{
    bool active = !FIELD(Word, menu, 104) && preview_selected();
    call(0x56e530, menu, STYLE_NODE, 1, active);
    if (!active) return;
    call(0x56e530, menu, GUILD_NODE, 1, 0);
    set_text(menu, 0x55, 1, name);
}

static void refresh_list(Word box, bool restore)
{
    Word menu = FIELD(Word, box, 4);
    Word list = FIELD(Word, menu, 88);
    Word cursor = box + 12;
    uint8_t row = FIELD(uint8_t, cursor, 13);
    call(0x54edec, cursor, STYLE_ROW + 1, 1, 0);
    if (restore && !FIELD(Word, menu, 104) && preview_selected()) row = STYLE_ROW;
    FIELD(uint8_t, cursor, 13) = row;
    call(0x5c5500, list, STYLE_ROW + 1, 0, 0);
    set_text(menu, STYLE_NODE, 2, name);
    label_current(menu);
    call(0x548e24, box, 0, 0, 0);
}

#include "mouse.inc"

static Word open_menu(Word box, Word menu, Word down, Word flags)
{

    Word result = native_open(box, menu, down, flags);

    style_box = 0;
    over_seventh = false;
    left_down = true;
    if (installed && menu && down && FIELD(Word, box, 128) == 1 && is_horn(local_record())) {
        style_box = box;
        choose_preview = false;
        refresh_list(box, true);
    }
    return result;
}

static Word describe(Word down, Word kind, Word row, Word page)
{
    if (!installed || !style_box || down != FIELD(Word, style_box, 8) || kind || row != STYLE_ROW)
        return native_describe(down, kind, row, page);
    Word result = native_describe(down, kind, 0, page);
    set_text(down, 2, 2, name);
    set_text(down, 3, 2, help);
    return result;
}

static void confirm_style(Word box)
{
    FIELD(uint8_t, box, 120) = 0;
    FIELD(Word, box, 128) = 2;
    call(0x54ecc0, box + 12, 0, 0, 0);
    call(0x54ecc0, box + 84, 0, 0, 0);
    call(0x54f260, 0, 1, 0, 0);
    call(0x54ecc0, box + 12, 1, 0, 0);
    call(0x54ecc0, box + 84, 1, 0, 0);
}

static Word tick_menu(Word box, Word b, Word c, Word d)
{
    if (!installed || box != style_box) return native_tick(box, b, c, d);
    unsigned state = FIELD(Word, box, 128);
    uint8_t row = FIELD(uint8_t, box, 25);
    if (state == 1) {
        Word pad = FIELD(Word, base, MENU_PAD);
        Word pressed = pad ? FIELD(Word, pad, PRESSED) : 0;
        bool clicked = style_mouse(box, &row);
        if ((clicked || (pressed & ACCEPT)) && (row == STYLE_ROW || (!row && preview_selected()))) {
            choose_preview = row == STYLE_ROW;
            Word record = local_record();
            if (choose_preview && is_horn(record) &&
                !FIELD(uint8_t, record, NATIVE_STYLE) && preview_selected()) {
                call(0x549e24, box, 0, 0, 0);
                call(0x548f94, box, 5, 0, 0);
                call(0x54f260, 0, 1, 0, 0);

                label_current(FIELD(Word, box, 4));
            } else {
                confirm_style(box);
            }
            return 1;
        }
    }
    if (state == 3 && choose_preview) {
        FIELD(uint8_t, box, 25) = 0;
        FIELD(uint16_t, box, 28) = 0;
    }

    Word result = native_tick(box, b, c, d);

    unsigned next = FIELD(Word, box, 128);
    if (state == 3 && next == 4) select_style(choose_preview);
    if (next == 1 && next != state) {
        over_seventh = false;
        left_down = true;
        choose_preview = false;
        refresh_list(box, false);
    }
    if (next == 5 && next != state) label_current(FIELD(Word, box, 4));
    if (next >= 5 && preview_selected()) set_text(FIELD(Word, box, 4), 0x55, 1, name);
    if (!next) style_box = 0;
    return result;
}

static bool shows_preview(Word record)
{
    return installed && is_horn(record) && record == local_record() &&
        !FIELD(uint8_t, record, NATIVE_STYLE) && preview_selected();
}

static Word status_large(Word ui, Word record, Word detail, Word d)
{
    Word result = native_status_large(ui, record, detail, d);
    if (shows_preview(record)) {
        set_text(ui, 0x5c, 1, name);
        Word cursor = FIELD(Word, ui, 80);
        if (detail && cursor && !FIELD(uint8_t, cursor, 13)) {
            set_text(ui, 0x14, 1, name);
            set_text(ui, 0x14, 2, help);
        }
    }
    return result;
}

static Word status_small(Word ui, Word b, Word c, Word d)
{
    Word result = native_status_small(ui, b, c, d);
    if (shows_preview(FIELD(Word, ui, 76))) set_text(ui, 0x69, 2, name);
    return result;
}

static bool load_preview(void)
{
    if (preview) return true;
    if (archive_failed) return false;
    if (!archive) {
        Word manager = FIELD(Word, base, RESOURCE_MANAGER);
        if (!manager) return false;
        typedef Word (*LoadArc)(Word, Word, const char *, unsigned);
        LoadArc load = (LoadArc)(uintptr_t)FIELD(Word, FIELD(Word, manager, 0), 0x30);
        archive = load(manager, base + ARC_TYPE, "arc/forge/rise_horn_preview", 1);
    }
    if (archive) {
        unsigned flags = FIELD(uint8_t, archive, 0x50);
        if (!(flags & 0x50)) {
            if (!(flags & 1)) return false;
            Word objects = FIELD(Word, archive, 0x64);
            if (objects && FIELD(Word, archive, 0x68) == 9) {
                Word object = FIELD(Word, objects, 0);
                if (!object) return false;
                unsigned child_flags = FIELD(uint8_t, object, 0x50);
                if (!(child_flags & 0x50)) {
                    if (!(child_flags & 1)) return false;
                    Word data = FIELD(Word, object, MOTION_DATA);
                    if (FIELD(Word, object, 0) == base + LMT_VTABLE &&
                        data && FIELD(Word, data, 0) == 0x00544d4c &&
                        FIELD(uint16_t, data, 4) == 67 && FIELD(uint16_t, data, 6) == 256) {
                        Word effects=FIELD(Word,objects,24);
                        if(!effects || (FIELD(uint8_t,effects,0x50)&0x51)!=1)return false;
                        Word size=FIELD(Word,objects,28);
                        if(!size || (FIELD(uint8_t,size,0x50)&0x51)!=1)return false;
                        Word swing=FIELD(Word,objects,32);
                        if(!swing || (FIELD(uint8_t,swing,0x50)&0x51)!=1)return false;
                        Word group=call(0x16a4e4,swing,0,0,0);
                        Word list=group && FIELD(Word,group,4)==1?FIELD(Word,group,8):0;
                        Word shape=list?FIELD(Word,list,0):0;
                        if(!shape || FIELD(uint16_t,shape,4)!=1 || FIELD(float,shape,12)!=50.f)return false;
                        swing_hts=swing;
                        swing_shape=shape;
                        slam_hts=size;
                        white_score=FIELD(Word,objects,16);
                        red_score=FIELD(Word,objects,20);
                        horn_pel=effects;
                        preview = object;
                        return true;
                    }
                }
            }
        }
    }
    archive_failed = true;
    forge_log(3, "[rise-horn] could not load the preview motion archive");
    return false;
}

enum { MOTION=0x4b4, MOTION_FRAME=0x500, DRAWN=0x2749 };
#include "placement.inc"

static void update_motion_bank(void)
{
    Word manager = FIELD(Word, base, PLAYER_MANAGER);
    Word actor = manager ? call(LOCAL_ACTOR, manager, 0, 0, 0) : 0;
    bool is_local_horn = actor && FIELD(Word, actor, 0) == base + HORN_VTABLE &&
        !FIELD(Word, actor, 0x13c8);
    Word bank = is_local_horn ? FIELD(Word, actor, MOTION_BANK) : 0;
    Word record = is_local_horn ? FIELD(Word, actor, EQUIP_RECORD) : 0;
    bool wants_preview = bank && is_horn(record) && !FIELD(uint8_t, record, NATIVE_STYLE) &&
        FIELD(int16_t, actor, 0x13d6) > 0 && preview_selected();

    if (held_stock && (actor != bound_actor || bank != preview || !wants_preview)) {
        if (actor == bound_actor) {
            if (bank == preview) {
                call(SET_MOTION_BANK, actor, held_stock, HORN_BANK, 0);
                bank = held_stock;
            }
        }
        call(RELEASE_RESOURCE, held_stock, 0, 0, 0);
        held_stock = bound_actor = 0;
        forge_log(1, "[rise-horn] released preview");
    }
    if (!wants_preview || held_stock || FIELD(Word, bank, 0) != base + LMT_VTABLE ||
        !load_preview()) return;

    call(RETAIN_RESOURCE, bank, 0, 0, 0);
    held_stock = bank;
    bound_actor = actor;
    call(SET_MOTION_BANK, actor, preview, HORN_BANK, 0);
    forge_log(1, "[rise-horn] bound w12 P32");
}

EXPORT void forge_onLoad(PluginInitParam *params)
{
    params->major = 2;
    params->minor = 0;
    params->patch = 0;
    const char plugin_name[] = "曙光狩猎笛";
    for (unsigned i = 0; i < sizeof(plugin_name); ++i) params->name[i] = plugin_name[i];
}

EXPORT void forge_onInit(void)
{
    base = forge_mem_getMainTextAddr();
}

#include "moves.inc"
#include "audio.inc"
#ifdef HORN_TEST
static Word (*native_hit_sample)(Word,Word,Word,const float*,const float*,const float*,Word,Word);
static Word hit_sample(Word m,Word w,Word e,const float *pt,const float *atk,const float *body,Word box,Word shape){
    Word a=bound_actor;
    if(a && w==a+0x3020 && pt && atk && body){
        forge_log(1,"[impact] %u f%u id%u point %d %d %d atk %d %d %d body %d %d %d hts %x %x",
            donors[combat.slot],(unsigned)FIELD(float,a,MOTION_FRAME),FIELD(uint16_t,w,0x34),
            (int)pt[0],(int)pt[1],(int)pt[2],(int)atk[0],(int)atk[1],(int)atk[2],
            (int)body[0],(int)body[1],(int)body[2],FIELD(Word,w,0x84),FIELD(Word,a,0x319c));
    }
    return native_hit_sample(m,w,e,pt,atk,body,box,shape);
}
#endif
// As in Rise CB wire_fx.inc, type-5 models interpolate two world-space samples.
static Call native_score_draw;
static Word draw_score(Word generator,Word render,Word pass,Word output){
    Word effect=bound_actor?FIELD(Word,generator,8):0;
    Word resource=effect?FIELD(Word,effect,0xf4):0;
    if(resource && (resource==white_score || resource==red_score)){
        Word particle=FIELD(Word,generator,0xb0);
        if(particle){
            // The staff is already view-aligned. Keep its local rotation neutral.
            for(unsigned j=0;j<32;j+=16){
                FIELD(float,particle,0x20+j)=FIELD(float,bound_actor,0x40);
                FIELD(float,particle,0x24+j)=FIELD(float,bound_actor,0x44)+100.f;
                FIELD(float,particle,0x28+j)=FIELD(float,bound_actor,0x48);
                FIELD(float,particle,0x60+j)=0.f;
                FIELD(float,particle,0x64+j)=0.f;
                FIELD(float,particle,0x68+j)=0.f;
            }
        }
    }
    return native_score_draw(generator,render,pass,output);
}

static void install(void)
{
    const struct { Word address, first, second; Call replacement; Call *original; } hooks[] = {
        {0x666d70, 0xe92d4070, 0xe1a05000, filter_note, &native_add_note},
        {0xa956d8, 0xe5d03046, 0xe353001e, draw_score, &native_score_draw},
        {0x3078b8, 0xe92d4bf0, 0xe28db018, horn_placement, &native_horn_placement},
        {0x673adc, 0xe92d4ff0, 0xe24dd004, status_tick, &native_status_tick},
        {0x6394b8, 0xe92d48f0, 0xe24dd008, describe, &native_describe},
        {0x62fb78, 0xe92d4ff0, 0xe24dd004, status_large, &native_status_large},
        {0x633450, 0xe92d4ff0, 0xe24dd014, status_small, &native_status_small},
        {0x5490fc, 0xe92d4ff0, 0xe24dd004, tick_menu, &native_tick},
        {0x548b7c, 0xe92d4ff0, 0xe24dd014, open_menu, &native_open},
    };
#ifdef HORN_TEST
    if(FIELD(Word,base,0x170968)==0xe92d41f0 && FIELD(Word,base,0x17096c)==0xe24dd010)
        forge_hook_create((void *)(uintptr_t)(base+0x170968),(void *)hit_sample,(void **)&native_hit_sample);
#endif
    if (FIELD(Word, base, SET_MOTION_BANK) != 0xe92d48f0 ||
        FIELD(Word, base, SET_MOTION_BANK + 4) != 0xe1a04002) {
        forge_log(3, "[rise-horn] unsupported motion bank setter");
        return;
    }
    for (unsigned i = 0; i < sizeof(hooks) / sizeof(*hooks); ++i) {
        Word first = FIELD(Word, base, hooks[i].address);
        Word second = FIELD(Word, base, hooks[i].address + 4);
        if ((first != hooks[i].first || second != hooks[i].second) &&
            (first != 0xe51ff004 || !second)) {
            forge_log(3, "[rise-horn] unsupported style menu entry %x", hooks[i].address);
            return;
        }
    }
    for (unsigned i = 0; i < sizeof(hooks) / sizeof(*hooks); ++i) {
        forge_hook_create((void *)(uintptr_t)(base + hooks[i].address),
            (void *)hooks[i].replacement, (void **)hooks[i].original);
        if (!*hooks[i].original) {
            forge_log(3, "[rise-horn] could not attach style menu entry %x", hooks[i].address);
            return;
        }
    }
    if(!install_moves()) return;
    installed = true;
    forge_log(1, "[rise-horn] P32 style, wrist placement and mouse ready");
}


EXPORT void forge_onUpdate(float dt)
{
    (void)dt;
    if (!attempted && base) {
        attempted = true;
        install();
    }
    if (installed) update_motion_bank();
    music_update(bound_actor);
    if (bound_actor) {
        load_horn_audio();
        horn_tick(bound_actor);
        unsigned slot=owns_clip(bound_actor)?move:0;
        if(FIELD(uint16_t,bound_actor,MOTION)==0x500+MOT_109 && FIELD(uint16_t,bound_actor,GROUP)==16)slot=MOT_109;
        audio_tick(bound_actor,slot,FIELD(float,bound_actor,MOTION_FRAME));
        combat_tick(bound_actor,slot,FIELD(float,bound_actor,MOTION_FRAME));
    }
}

