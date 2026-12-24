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
    EQUIP_RECORD = 0x13c4, WEAPON_KIND = 1236, NATIVE_STYLE = 1241, LANCE = 3,
    LANCE_VTABLE = 0x174b4f0, LMT_VTABLE = 0x1792f98, LANCE_BANK = 5,
    MOTION_BANK = 0xf04 + 4 * LANCE_BANK, MOTION_DATA = 0x64,
    RESOURCE_MANAGER = 0x2126a64, ARC_TYPE = 0x2124df0,
    SET_MOTION_BANK = 0x957400, RETAIN_RESOURCE = 0x887648, RELEASE_RESOURCE = 0x887660,
    MENU_PAD = 0x188c670, PRESSED = 0x6bfc, ACCEPT = 0x2000,
    STYLE_ROW = 6, STYLE_NODE = 0x4e, GUILD_NODE = 7,
};

static Word base, style_box, archive, preview, bound_actor, held_stock;
static bool attempted, installed, archive_failed, choose_preview, settings_loaded, committing_style;
static uint8_t selected;
static Call native_open, native_tick, native_describe, native_status_large, native_status_small;
static const char name[] = "曙光风格";
static const char help[] = "长枪专用。曙光地面连段。";
static const char settings_path[] = "savedata:/rise_lance_preview.bin";

static Word call(Word offset, Word a, Word b, Word c, Word d)
{
    return ((Call)(uintptr_t)(base + offset))(a, b, c, d);
}

static Word local_record(void)
{
    Word manager = FIELD(Word, base, PLAYER_MANAGER);
    return manager ? call(PLAYER_RECORD, manager, 0, 0, 0) : 0;
}

static bool is_lance(Word record)
{
    return record && FIELD(uint8_t, record, WEAPON_KIND) == LANCE;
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
    if (!saved) forge_log(2, "[rise-lance] style change could only be kept for this session");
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

#include "arts.inc"

static Word open_menu(Word box, Word menu, Word down, Word flags)
{
    art_menu_begin(false);
    Word result = native_open(box, menu, down, flags);
    art_menu_end();
    if (installed && menu && down && FIELD(Word, box, 128) == 1 && is_lance(local_record())) {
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

static void refresh_art_menu(Word box)
{
    art_menu_begin(false);
    call(0x54aae4, box + 140, FIELD(Word, box, 136), 0, 0);
    call(0x54edec, box + 48, 8, 1, 0);
    call(0x54ee34, box + 48, FIELD(Word, box, 144), 3, 0);
    call(0x549e24, box, 0, 0, 0);
    art_menu_end();
}

static void show_art_slots(Word box)
{
    Word menu = FIELD(Word, box, 4);
    if (arts_style()) {
        call(0x54edec, box + 12, 2, 1, 1);
        call(0x548e24, box, 0, 0, 0);
    }
    label_current(menu);
}

static Word tick_menu(Word box, Word b, Word c, Word d)
{
    if (!installed || box != style_box) return native_tick(box, b, c, d);
    unsigned state = FIELD(Word, box, 128);
    uint8_t row = FIELD(uint8_t, box, 25);
    if (state == 1) {
        Word pad = FIELD(Word, base, MENU_PAD);
        Word pressed = pad ? FIELD(Word, pad, PRESSED) : 0;
        if ((pressed & ACCEPT) && (row == STYLE_ROW || (!row && preview_selected()))) {
            choose_preview = row == STYLE_ROW;
            Word record = local_record();
            if (choose_preview && is_lance(record) &&
                !FIELD(uint8_t, record, NATIVE_STYLE) && preview_selected()) {
                art_menu_begin(false);
                call(0x549e24, box, 0, 0, 0);
                call(0x548f94, box, 5, 0, 0);
                call(0x54f260, 0, 1, 0, 0);
                art_menu_end();
                show_art_slots(box);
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
    // Native style changes normalize the stock equipment. Present its own arts during that step.
    committing_style = state == 3;
    art_menu_begin(state >= 5);
    Word result = native_tick(box, b, c, d);
    art_menu_end();
    committing_style = false;
    unsigned next = FIELD(Word, box, 128);
    if (state == 3 && next == 4) select_style(choose_preview);
    if (next == 1 && next != state) {
        choose_preview = false;
        refresh_list(box, false);
    }
    if (next == 5 && next != state) {
        if (state == 4) refresh_art_menu(box);
        show_art_slots(box);
    }
    if (next >= 5 && arts_style()) set_text(FIELD(Word, box, 4), 0x55, 1, name);
    if (!next) style_box = 0;
    return result;
}

static bool shows_preview(Word record)
{
    return installed && is_lance(record) && record == local_record() &&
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
        archive = load(manager, base + ARC_TYPE, "arc/forge/rise_lance_preview", 1);
    }
    if (archive) {
        unsigned flags = FIELD(uint8_t, archive, 0x50);
        if (!(flags & 0x50)) {
            if (!(flags & 1)) return false;
            Word objects = FIELD(Word, archive, 0x64);
            if (objects && FIELD(Word, archive, 0x68) == 1) {
                Word object = FIELD(Word, objects, 0);
                if (!object) return false;
                unsigned child_flags = FIELD(uint8_t, object, 0x50);
                if (!(child_flags & 0x50)) {
                    if (!(child_flags & 1)) return false;
                    Word data = FIELD(Word, object, MOTION_DATA);
                    if (FIELD(Word, object, 0) == base + LMT_VTABLE &&
                        data && FIELD(Word, data, 0) == 0x00544d4c &&
                        FIELD(uint16_t, data, 4) == 67 && FIELD(uint16_t, data, 6) == 256) {
                        preview = object;
                        return true;
                    }
                }
            }
        }
    }
    archive_failed = true;
    forge_log(3, "[rise-lance] could not load the preview motion archive");
    return false;
}


#include "ground.inc"
#include "weapon_mount.inc"

static void update_motion_bank(void)
{
    Word manager = FIELD(Word, base, PLAYER_MANAGER);
    Word actor = manager ? call(LOCAL_ACTOR, manager, 0, 0, 0) : 0;
    bool is_local_lance = actor && FIELD(Word, actor, 0) == base + LANCE_VTABLE &&
        !FIELD(Word, actor, 0x13c8);
    Word bank = is_local_lance ? FIELD(Word, actor, MOTION_BANK) : 0;
    Word record = is_local_lance ? FIELD(Word, actor, EQUIP_RECORD) : 0;
    bool wants_preview = bank && is_lance(record) && !FIELD(uint8_t, record, NATIVE_STYLE) &&
        FIELD(int16_t, actor, 0x13d6) > 0 && preview_selected();

    if (held_stock && (actor != bound_actor || bank != preview || !wants_preview)) {
        if (ground_active(actor)) clear_ground(actor);
        else ground.actor = 0;
        walking_actor = dash_air_actor = 0;
        if (actor == bound_actor) {
            if (anchor_buff_actor == actor) {
                FIELD(uint8_t, actor, ENRAGED_COLOR) = 0xff;
                FIELD(float, actor, ENRAGED_TIME) = 0.f;
            }
            if (bank == preview) {
                call(SET_MOTION_BANK, actor, held_stock, LANCE_BANK, 0);
                bank = held_stock;
            }
        }
        call(RELEASE_RESOURCE, held_stock, 0, 0, 0);
        held_stock = bound_actor = art_buff_actor = anchor_buff_actor = 0;
        anchor_restart_ticks = 0;
        spiral_buff_left = 0.f;
    }
    if (!wants_preview || held_stock || FIELD(Word, bank, 0) != base + LMT_VTABLE ||
        !load_preview()) return;

    call(RETAIN_RESOURCE, bank, 0, 0, 0);
    held_stock = bank;
    bound_actor = actor;
    call(SET_MOTION_BANK, actor, preview, LANCE_BANK, 0);
    if (arts_ready) {
        current_art_ids[0] = current_art_ids[1] = 0;
        FIELD(uint16_t, actor, ART_REQUIRED + 4) = 0;
        FIELD(uint16_t, actor, ART_POINTS + 4) = 0;
        sync_art_slots(actor);
    }
    forge_log(1, "[rise-lance] loaded the ground motion preview");
}

EXPORT void forge_onLoad(PluginInitParam *params)
{
    params->major = 2;
    params->minor = 0;
    params->patch = 0;
    const char plugin_name[] = "曙光长枪";
    for (unsigned i = 0; i < sizeof(plugin_name); ++i) params->name[i] = plugin_name[i];
}

EXPORT void forge_onInit(void)
{
    base = forge_mem_getMainTextAddr();
}

static void install(void)
{
    const struct { Word address, first, second; Call replacement; Call *original; } hooks[] = {
        {0x6394b8, 0xe92d48f0, 0xe24dd008, describe, &native_describe},
        {0x62fb78, 0xe92d4ff0, 0xe24dd004, status_large, &native_status_large},
        {0x633450, 0xe92d4ff0, 0xe24dd014, status_small, &native_status_small},
        {0x5490fc, 0xe92d4ff0, 0xe24dd004, tick_menu, &native_tick},
        {0x548b7c, 0xe92d4ff0, 0xe24dd014, open_menu, &native_open},
    };
    if (FIELD(Word, base, SET_MOTION_BANK) != 0xe92d48f0 ||
        FIELD(Word, base, SET_MOTION_BANK + 4) != 0xe1a04002) {
        forge_log(3, "[rise-lance] unsupported motion bank setter");
        return;
    }
    for (unsigned i = 0; i < sizeof(hooks) / sizeof(*hooks); ++i) {
        Word first = FIELD(Word, base, hooks[i].address);
        Word second = FIELD(Word, base, hooks[i].address + 4);
        if ((first != hooks[i].first || second != hooks[i].second) &&
            (first != 0xe51ff004 || !second)) {
            forge_log(3, "[rise-lance] unsupported style menu entry %x", hooks[i].address);
            return;
        }
    }
    for (unsigned i = 0; i < sizeof(hooks) / sizeof(*hooks); ++i) {
        forge_hook_create((void *)(uintptr_t)(base + hooks[i].address),
            (void *)hooks[i].replacement, (void **)hooks[i].original);
        if (!*hooks[i].original) {
            forge_log(3, "[rise-lance] could not attach style menu entry %x", hooks[i].address);
            return;
        }
    }
    ground_ready = install_lance_placement() && install_ground();
    installed = ground_ready;
    if (installed && !install_arts()) forge_log(3, "[rise-lance] Hunter Art hooks unavailable");
    forge_log(1, "[rise-lance] equipment style ready");
}

EXPORT void forge_onUpdate(float dt)
{
    (void)dt;
    if (!attempted && base) {
        attempted = true;
        install();
    }
    if (installed && ground_ready) {
        update_motion_bank();
#ifdef LANCE_TEST
        Word a = bound_actor;
        if (a) {
            forge_log(1, "[L] %u %u %x %u %u %u %x %u %u %u %d %d",
                FIELD(uint16_t,a,ACTION_GROUP), FIELD(uint16_t,a,ACTION_NO),
                FIELD(uint16_t,a,MOTION), (unsigned)FIELD(float,a,MOTION_FRAME),
                ground.move, ground.count, FIELD(uint16_t,a,BUTTONS_PRESSED),
                FIELD(uint16_t,a,STICK_MAGNITUDE), FIELD(uint16_t,a,HEADING),
                ground.buffered, (int)FIELD(float,a,0x40), (int)FIELD(float,a,0x48));
        }
#endif
        if (anchor_restart_ticks && !--anchor_restart_ticks) {
            FIELD(uint8_t, anchor_buff_actor, ENRAGED_COLOR) = anchor_color;
            FIELD(float, anchor_buff_actor, ENRAGED_TIME) = 1800.f;
        }
        update_art_charge(bound_actor);
        update_lance_feedback(bound_actor);
    }
    if (art_buff_actor) {
        float step = FIELD(float, art_buff_actor, 28);
        spiral_buff_left -= step;
        if (spiral_buff_left <= 0.f) art_buff_actor = 0;
    }
}

