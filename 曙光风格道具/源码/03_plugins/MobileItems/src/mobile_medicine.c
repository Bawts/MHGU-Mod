#include <stdbool.h>
#include <stdint.h>

typedef uint32_t Word;
typedef Word (*Call)(Word, Word, Word, Word);
typedef struct { uint16_t major, minor, patch; char name[64]; } PluginInitParam;
typedef struct { void *target, *detour, *original, *context; void **cell; bool has_context; } Hook;
extern Word forge_mem_getMainTextAddr(void);
extern Hook forge_hook_create(void *, void *, void **);
extern void forge_log(int, const char *, ...);
extern bool forge_graphics_isMenuOpen(void);
extern void *fopen(const char *, const char *);
extern int fclose(void *);

#define EXPORT __attribute__((visibility("default")))
#define FIELD(type, object, offset) (*(type *)(uintptr_t)((object) + (offset)))

#define RISE_ITEMS_STANDALONE
enum {
    EQUIP_BOX = 0x1856fe8, PLAYER_MANAGER = 0x1885b58, LOCAL_ACTOR = 0x2772c4,
    AREA_MANAGER = 0x188ca48, EQUIP_RECORD = 0x13c4, CHARGE_BLADE_VTABLE = 0x1750d20,
    LONG_SWORD_VTABLE = 0x174cf64, CURRENT_STYLE_TAG = 254028 + 98, RISE_LONG_SWORD_TAG = 0x574c,
    ACTION_GROUP = 0x2506, ACTION_NO = 0x250a,
    MAIN_FRAME = 0x500, MAIN_MOTION = 0x4b4, ADVANCE_TARGET_HEADING = 0x14a0,
    PHYSICS_MODE = 0x2505, HEADING = 0xfec, VELOCITY = 0x1010, GRAVITY = 0x1024,
    STICK_MAGNITUDE = 0x1410, ROLL_AREA = 0x1054, ROLL_STAMINA = 0x13e0,
    PAD_SINGLETON = 0x2126888, PAD_PRESSED = 0x1e0,
    PAD_X = 0x1000, PAD_B = 0x4000, SETTINGS_MORPH = 0x800,
    HUNTER_JOY = 0x6b9c, HUNTER_R = 0x40, HUNTER_ZR = 0x800,
    GAME_OPTIONS = 0x1897f78, SHOULDER_SWAP = 0x446e,
    FIELD_RUN_ACTION = 1, FIELD_DASH_ACTION = 2, FIELD_LIGHT_WALK_ACTION = 9,
    FIELD_RUN_LOOP = 364, FIELD_WALK_LOOP = 366,
    FIELD_STICK_MIN = 50, FIELD_STICK_RUN = 110, RISE_RUN_STAMINA_LIMIT = 150,
    FIELD_SLOPE_TRACK_SIZE = 0x24, FIELD_SKELETON_JOINTS = 0x490,
    FIELD_SKELETON_CACHE = 0x5e0, FIELD_JOINT_CACHE_SIZE = 0x34,
};

static Word base, local_hunter;
static bool attempted, embedded_longsword_medicine;
static Word call(Word offset, Word a, Word b, Word c, Word d)
{
    return ((Call)(uintptr_t)(base + offset))(a, b, c, d);
}

static Word current_box(void) { return FIELD(Word, base, EQUIP_BOX); }
static Word gameplay_pad(void)
{
    Word pad = FIELD(Word, base, PAD_SINGLETON);
    if (!pad) return 0;
    unsigned slot = FIELD(Word, pad, 0x6b60);
    return slot < 9 ? pad + slot * 0xb50 : 0;
}

static unsigned dash_button(void)
{
    Word options = FIELD(Word, base, GAME_OPTIONS);
    return options && FIELD(uint8_t, options, SHOULDER_SWAP) ? HUNTER_ZR : HUNTER_R;
}

static bool is_action(Word actor, unsigned group, unsigned action)
{
    return FIELD(uint16_t, actor, ACTION_GROUP) == group && FIELD(uint16_t, actor, ACTION_NO) == action;
}

static bool roll_action(unsigned action)
{
    return action == 6 || action == 13 || action == 14 || (action >= 158 && action <= 160);
}

static float hopper_sine(uint16_t heading)
{
    int angle = (int16_t)heading;
    if (angle > 16384) angle = 32768 - angle;
    if (angle < -16384) angle = -32768 - angle;
    float x = (float)angle * (3.14159265f / 32768.f);
    float x2 = x * x;
    return x * (1.f + x2 * (-1.f / 6.f + x2 * (1.f / 120.f - x2 / 5040.f)));
}

#include "steering.h"


static uint16_t input_heading(Word actor)
{
    if (FIELD(uint16_t, actor, STICK_MAGNITUDE) < 50)
        return FIELD(uint16_t, actor, HEADING);
    Word previous = FIELD(Word, actor, ADVANCE_TARGET_HEADING);
    call(0x27f678, actor, 0, 0, 0);
    uint16_t target = FIELD(uint16_t, actor, ADVANCE_TARGET_HEADING);
    FIELD(Word, actor, ADVANCE_TARGET_HEADING) = previous;
    return target;
}

static void face_heading(Word actor, uint16_t heading)
{
    FIELD(uint16_t, actor, HEADING) = heading;
    FIELD(uint16_t, actor, ADVANCE_TARGET_HEADING) = heading;
}

static bool morph_weapon_entry(Word entry, Word prologue, Word following)
{
    Word first = FIELD(Word, base, entry), second = FIELD(Word, base, entry + 4);
    return (first == prologue && second == following) ||
        (first == 0xe51ff004 && second && !(second & 3));
}

static bool scroll_menu_open(void)
{
    Word ref = FIELD(Word, base, 0x1838bd8);
    Word manager = ref ? FIELD(Word, ref, 0) : 0;
    Word menu = manager ? FIELD(Word, manager, 0x154) : 0;
    return menu && FIELD(Word, menu, 0) == base + 0x177aeb8 && FIELD(Word, menu, 0x48) != (Word)-1;
}

static Word field_actor_bank(Word actor)
{
    Word resource = FIELD(Word, actor, 0xf18);
    return resource ? FIELD(Word, resource, 0x64) : 0;
}


static unsigned current_style_tag(void)
{
    Word box = current_box();
    return box ? FIELD(uint16_t, box, CURRENT_STYLE_TAG) : 0;
}

static bool longsword_owns_medicine(Word actor)
{
    if (!embedded_longsword_medicine || FIELD(Word, actor, 0) != base + LONG_SWORD_VTABLE) return false;
    return current_style_tag() == RISE_LONG_SWORD_TAG;
}

static bool combat_active(Word actor)
{
    return actor && local_hunter == actor && FIELD(Word, actor, EQUIP_RECORD) &&
        !FIELD(Word, actor, 0x13c8) &&
        FIELD(int16_t, actor, 0x13d6) > 0 && !longsword_owns_medicine(actor);
}

static Word original_action(Word actor, Word group, Word action, Word flags)
{
    Call submit = (Call)(uintptr_t)FIELD(Word, FIELD(Word, actor, 0), 0x2f8);
    return submit(actor, group, action, flags);
}

static void request_action(Word actor, unsigned group, unsigned action)
{
    original_action(actor, group, action, 0);
}

static void request_rise_roll(Word actor, uint16_t heading)
{
    face_heading(actor, heading);
    request_action(actor, 1, 6);
}

enum RollDraw { ROLL_DRAW_READY, ROLL_DRAW_SWORD, ROLL_DRAW_AXE };
static bool sheathed_axe_pressed(Word pressed) { (void)pressed; return false; }
static bool begin_ground_draw(Word actor, enum RollDraw draw, uint16_t heading)
{
    (void)draw;
    face_heading(actor, heading);
    request_action(actor, 1, 1);
    return is_action(actor, 1, 1);
}

static bool field_sprint_held(void)
{
    Word pad = FIELD(Word, base, PAD_SINGLETON);
    return pad && (FIELD(Word, pad, HUNTER_JOY) & dash_button());
}

static unsigned field_start_family(unsigned source) { (void)source; return 4; }
typedef void (__attribute__((pcs("aapcs-vfp"))) *RunAmount)(Word, float);
static RunAmount native_run_stamina;
static Word active_drink_runner;

static void __attribute__((pcs("aapcs-vfp"))) item_run_stamina(Word actor, float amount)
{
    if (actor == active_drink_runner && amount < 0.f) amount *= .2f;
    native_run_stamina(actor, amount);
}

static void settle_drink_run(Word actor)
{
    active_drink_runner = actor;
    call(0x2a6294, actor, 0, 0, 0);
    active_drink_runner = 0;
}

struct FieldTrackCursor { Word row; float frame; Word key, reserved; };
struct FieldTrackValue { float axes[4]; };
struct FieldSlopeRow { Word type, flags[3]; struct FieldTrackValue value; };
typedef struct FieldTrackValue (__attribute__((pcs("aapcs-vfp"))) *FieldTrackSample)(
    struct FieldTrackCursor *, float);
static FieldTrackSample sample_field_track;
static struct FieldTrackValue field_sample_track(Word row, float frame)
{
    struct FieldTrackCursor cursor = {row, 0.f, FIELD(Word, row, 0xc), 0};
    return sample_field_track(&cursor, frame);
}


static Word evaluate_field_pose(Call native, Word actor, Word b, Word c, Word d)
{
    return native(actor, b, c, d);
}

#include "medicine.inc"

EXPORT void forge_onLoad(PluginInitParam *params)
{
    *params = (PluginInitParam){0, 3, 7, "Sunbreak Mobile Items"};
}

EXPORT void forge_onImGuiRender(void) {}

EXPORT void forge_onInit(void)
{
    void *legacy = fopen("app:/nativeNX/plugins/mhgu_rise_drink_test1.nro", "rb");
    if (legacy) {
        fclose(legacy);
        forge_log(1, "[mobile-items] disabled: legacy drink plugin present");
        return;
    }
    base = forge_mem_getMainTextAddr();
    void *rise_longsword = fopen("app:/nativeNX/arc/forge/rise_longsword.arc", "rb");
    void *style_plugin = rise_longsword ? fopen("app:/nativeNX/plugins/mhw_ls_rebuild.nro", "rb") : 0;
    embedded_longsword_medicine = style_plugin != 0;
    if (style_plugin) fclose(style_plugin);
    if (rise_longsword) fclose(rise_longsword);
}

EXPORT void forge_onUpdate(float dt)
{
    (void)dt;
    if (!base) return;
    if (!attempted) {
        attempted = true;
        if (morph_weapon_entry(0xafe6d4, 0xe92d47f0, 0xed2d8b02))
            sample_field_track = (FieldTrackSample)(uintptr_t)(base + 0xafe6d4);
        if (morph_weapon_entry(0x2a5ce4, 0xe92d4830, 0xed2d8b06))
            forge_hook_create((void *)(uintptr_t)(base + 0x2a5ce4), (void *)item_run_stamina,
                (void **)&native_run_stamina);
        install_medicine();
        forge_log(1, "[mobile-items] v0.3.7 medicine=%u pose=%u movement=%u single=%u take=%u powder=%u",
            medicine_ready, drink_pose_ready, native_before_ground_collision != 0,
            single_drink_ready, single_drink_ready && drink_pose_ready, native_powder_share != 0);
    }
    Word manager = FIELD(Word, base, PLAYER_MANAGER);
    Word area = FIELD(Word, base, AREA_MANAGER);
    local_hunter = manager && area && call(0x3f8634, area, 0, 0, 0) == 1 ?
        call(LOCAL_ACTOR, manager, 0, 0, 0) : 0;
    Word actor = combat_active(local_hunter) ? local_hunter : 0;
    update_medicine(actor);
}
