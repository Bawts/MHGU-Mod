#include "ground_motion_ids.h"

typedef Word (__attribute__((pcs("aapcs-vfp"))) *PlayMotion)(
    Word, Word, Word, Word, float, float, float);
typedef void (__attribute__((pcs("aapcs-vfp"))) *SpendStamina)(Word, Word, float);
typedef struct {
    void *address;
    Word length;
    const void *data, *original;
    bool enabled;
} Patch;
extern Patch forge_patch_create(void *, const void *, Word, Word);
extern void forge_patch_enable(Patch *);
extern void forge_patch_disable(Patch *);
extern void forge_patch_destroy(Patch *);
extern bool forge_graphics_isMenuOpen(void);

enum {
    ACTION_GROUP = 0x2506, ACTION_NO = 0x250a, PHYSICS_MODE = 0x2505,
    DRAWN = 0x2749, HEADING = 0xfec, TARGET_HEADING = 0x14a0,
    MOTION = 0x4b4, HDP_MOTION_FRAME = 0x4fc, MOTION_FRAME = 0x500, ACTION_FLAGS = 0x2510,
    MOTION_RATE = 0x50c, PLAYER_MOTION_RATE = 0x14b0, WALK_RATE_SCALE = 0x273c,
    GUARD_FLAG = 0x10, ARMOR_FLAG = 0x80000000u,
    BUTTONS_HELD = 0x13fc, BUTTONS_PRESSED = 0x1404, STICK_MAGNITUDE = 0x1410,
    HUNTER_X = 0x20, HUNTER_A = 0x100, HUNTER_B = 0x80, HUNTER_Y = 0x10,
    HUNTER_R = 0x40, HUNTER_ZL = 0x200, HUNTER_ZR = 0x800,
    HUNTER_SPECIAL = 0x4000, HUNTER_WEAPON_R = 0x8000,
    PAD_SINGLETON = 0x2126888, PAD_HELD = 0x1d0, PAD_L = 0x100,
    PAD_ZL = 0x400,
    ATTACK_WORK = 0x3020, HIT_ENABLE = 0x3025,
    HIT_FLAGS = 0x3050, HIT_ID = 0x3054, HIT_ART = ATTACK_WORK + 0x9c, HIT_MV = 0x3058, HIT_REACTION = 0x305a, HIT_TARGET = 0x30d0,
    AERIAL_LANCE_REACTION = 0x24,
    HIT_NO_SHARPNESS = 0x08000000, ENEMY_MANAGER = 0x1851fe0, COLLISION_MANAGER = 0x1857830,
    SHARPNESS_DAMAGE_RETURN = 0x1780b0,
    HIT_ATTRIBUTES = 0x3068, HIT_ELEMENT = 0x3070, HIT_STUN = 0x3076,
    HIT_DELAY = 0x307c, HIT_TIME = 0x3080, HIT_STOP = ATTACK_WORK + 0x6c, STAMINA = 0x13e0,
    WEAPON_ELEMENT_MASK = 0x2f0, WEAPON_STATUS_MASK = 0x20007, GUARD_MEDIUM = 40, GUARD_HEAVY = 50,
    GUARD_OPENING = 16, GUARD_HOLD_FRAME = 41, GUARD_HALF_ARC = 25486,
    ENRAGED_COLOR = 0x332c, ENRAGED_TIME = 0x3330,
    LANCE_GROUND_ACTION = 0x19, LANCE_GUARD_ACTION = 0x16, LANCE_JUMP_THRUST = 0x56,
    LANCE_DASH_ACTION = 3, SWEEP_RELEASE_FRAME = 42, SWEEP_CHARGE_START = 30,
    SWEEP_FULL_CHARGE = 30, SWEEP_AUTO_RELEASE = 60,
    ANCHOR_HOLD_EXIT = 20, ANCHOR_STRIKE_START = 64, ANCHOR_STRIKE_END = 78,
    ANCHOR_TURN_SPEED = 65536 / 64, ANCHOR_CHAIN_TURN_SPEED = 65536 / 32,
    SPIRAL_FIRST_LUNGE = 56, LANCE_TRANSITION_BLEND = 10,
    TURN_30_DEGREES = 65536 / 12, TURN_15_DEGREES = 65536 / 24,
    LEAP_TURN_SPEED = 65536 / 96, LEAP_TURN_END = 16,
};

enum Move {
    NONE, MID, HIGH, GUARD_POKE, DASH_F, DASH_L, DASH_R, DASH_B, LEAP, BASH, TACKLE,
    CHARGE, SWEEP, MID_FROM_LEAP, HIGH_FROM_LEAP, MID_FROM_SWEEP, HIGH_FROM_SWEEP,
    COUNTER, COUNTER_THRUST, COUNTER_WEAK, POWER_START, POWER_LOOP, POWER_END, JUST, JUST_HIT, CROSS,
    SHIELD_RUN, SHIELD_STOP, SHIELD_THRUST, SHIELD_BASH,
    HOP_F, HOP_L, HOP_R, HOP_B, HOP_LONG,
    ANCHOR, ANCHOR_HOLD, ANCHOR_MISS, ANCHOR_THRUST, SPIRAL, SPIRAL_SECOND, SPIRAL_FINISH,
    SKY_START, SKY_UP, SKY_DOWN, SKY_LAND, POKE_HOLD, POKE_LOWER,
    POWER_LEFT, POWER_RIGHT, RUN_GUARD, TURN_SWEEP, TURN_END, LAND_THRUST, LAND_END,
    PULL_LEFT, PULL_RIGHT, PULL_BACK, PULL_LATE, PULL_LATE_BACK, RUN_DOUBLE,
};
enum Input {
    WAIT, INPUT_MID, INPUT_HIGH, INPUT_SWEEP, INPUT_STEP, INPUT_GUARD, INPUT_COUNTER,
    INPUT_DASH, INPUT_SHIELD_RUN, INPUT_TACKLE, INPUT_GUARD_POKE, INPUT_EVADE, INPUT_SHEATHE, INPUT_POWER, INPUT_REVERSE,
};

struct Hit { uint8_t start, end, row, power, element; };
struct Motion {
    uint8_t slot, end, follow, buffer, guard_end;
    struct Hit hits[3];
};

#define POSE(id, follow, buffer, block) M_##id, F_##id, follow, buffer, block
/* Sunbreak Lance FSM command windows and RCOL request timing. Rows select
 * the corresponding cutting or shield collision in GU's Lance HDP. */
static const struct Motion ground_motions[] = {
    [PULL_LEFT]       = {POSE(PULL_LEFT,      28, 14,  0)},
    [PULL_RIGHT]      = {POSE(PULL_RIGHT,     28, 14,  0)},
    [PULL_BACK]       = {POSE(PULL_BACK,      28, 14,  0)},
    [PULL_LATE]       = {POSE(PULL_LATE,      28, 20,  0)},
    [PULL_LATE_BACK]  = {POSE(PULL_LATE_BACK, 28, 20,  0)},
    [RUN_DOUBLE]      = {POSE(RUN_DOUBLE,     72, 30,  0),
                          {{9, 22, 8, 35, 100}, {29, 48, 8, 60, 100}}},
    [POWER_LEFT]      = {POSE(POWER_LEFT,      0,  0, 255)},
    [POWER_RIGHT]     = {POSE(POWER_RIGHT,     0,  0, 255)},
    [RUN_GUARD]       = {POSE(RUN_GUARD,      72, 30, 255)},
    [TURN_SWEEP]      = {POSE(TURN_SWEEP,     58,  0,  0), {{26, 41, 13, 50, 100}}},
    [TURN_END]        = {POSE(TURN_END,       60,  0,  0)},
    [LAND_THRUST]     = {POSE(LAND_THRUST,    36, 20,  0)},
    [LAND_END]        = {POSE(LAND_END,       54,  0,  0)},
    [POKE_HOLD]       = {POSE(POKE_HOLD,        0,  0, 255)},
    [POKE_LOWER]      = {POSE(POKE_LOWER,       0,  0,  0)},
    [MID]             = {POSE(MID,            36, 15,  0), {{22, 37,  1, 24, 100}}},
    [HIGH]            = {POSE(HIGH,           36, 15,  0), {{16, 32,  4, 27, 100}}},
    [GUARD_POKE]      = {POSE(GUARD_POKE,      18, 10,  0), {{ 6, 18,  6, 15, 100}}},
    [DASH_F]          = {POSE(DASH_F,         35, 14, 80)},
    [DASH_L]          = {POSE(DASH_L,         36, 15, 80)},
    [DASH_R]          = {POSE(DASH_R,         36, 15, 80)},
    [DASH_B]          = {POSE(DASH_B,         36, 15, 80)},
    [LEAP]            = {POSE(LEAP,           54, 14,  0),
                          {{26, 33, 1, 24, 150}, {33, 40, 1, 20, 100}, {40, 48, 1, 20, 100}}},
    [BASH]            = {POSE(BASH,            37, 12,  0), {{10, 29, 14, 15,   0}}},
    [TACKLE]          = {POSE(TACKLE,         42, 15, 42), {{ 9, 42, 30, 20,   0}}},
    [CHARGE]          = {POSE(CHARGE,          0,  0,  0)},
    [SWEEP]           = {POSE(SWEEP_CHARGE,   52, 12,  0), {{22, 36, 13, 28, 100}}},
    [MID_FROM_LEAP]   = {POSE(LEAP_MID,        0,  0,  0)},
    [HIGH_FROM_LEAP]  = {POSE(LEAP_HIGH,       0,  0,  0)},
    [MID_FROM_SWEEP]  = {POSE(SWEEP_MID,       0,  0,  0)},
    [HIGH_FROM_SWEEP] = {POSE(SWEEP_HIGH,      0,  0,  0)},
    [COUNTER]         = {POSE(COUNTER,        42, 42, 255)},
    [COUNTER_THRUST]  = {POSE(COUNTER_THRUST, 51, 15,  0), {{25, 40,  8, 70, 150}}},
    [COUNTER_WEAK]    = {POSE(HIGH,           36, 15,  0), {{16, 32,  4, 22, 100}}},
    [POWER_START]     = {POSE(POWER_START,    45, 19, 255)},
    [POWER_LOOP]      = {POSE(POWER_LOOP,      0,  0, 255)},
    [POWER_END]       = {POSE(POWER_END,     20, 10,  0)},
    [JUST]            = {POSE(JUST,            0,  0, GUARD_OPENING)},
    [JUST_HIT]        = {POSE(JUST_HIT,       30, 15,  0)},
    [CROSS]           = {POSE(CROSS,          82, 15,  0),
                          {{16, 36, 13, 50, 150}, {50, 65, 13, 80, 150}}},
    [SHIELD_RUN]      = {POSE(SHIELD_RUN,     42, 20, 255), {{30, 140, 26, 25, 0}}},
    [SHIELD_STOP]     = {POSE(SHIELD_STOP,    30, 30,  0)},
    [SHIELD_THRUST]   = {POSE(SHIELD_THRUST,  70, 30,  0), {{ 9, 30,  8, 50, 100}}},
    [SHIELD_BASH]     = {POSE(SHIELD_BASH,    70, 30,  0), {{10, 34, 25, 40,   0}}},
    [HOP_F]           = {POSE(HOP_F,           28,  8,  0)},
    [HOP_L]           = {POSE(HOP_L,           36, 10,  0)},
    [HOP_R]           = {POSE(HOP_R,           36, 10,  0)},
    [HOP_B]           = {POSE(HOP_B,           36, 10,  0)},
    [HOP_LONG]        = {POSE(HOP_LONG,        38, 20,  0)},
    [ANCHOR]          = {POSE(ANCHOR,           0,  0, 255)},
    [ANCHOR_HOLD]     = {POSE(ANCHOR_HOLD,      0,  0, 255)},
    [ANCHOR_MISS]     = {POSE(ANCHOR_MISS,     32, 10,  0)},
    /* MOT 162's lance swings behind the hunter before the forward thrust. */
    [ANCHOR_THRUST]   = {POSE(ANCHOR_THRUST,   94, 24,  0),
                         {{ANCHOR_STRIKE_START, ANCHOR_STRIKE_END, 8, 70, 100}}},
    [SPIRAL]          = {POSE(SPIRAL,         120, 30, 30), {{SPIRAL_FIRST_LUNGE, 98, 8, 50, 100}}},
    [SPIRAL_SECOND]   = {POSE(SPIRAL_SECOND,   98, 30,  0), {{SPIRAL_SECOND_LUNGE, 62, 8, 80, 100}}},
    [SPIRAL_FINISH]   = {POSE(LEAP,           54, 14,  0), {{26, 48, 1, 90, 100}}},
    [SKY_START]       = {POSE(SKY_START,        0,  0,  0)},
    [SKY_UP]          = {POSE(SKY_UP,           0,  0,  0), {{4, 20, 4, 40, 100}}},
    /* RCOL request 32 uses one dive collider with hit-ID renewals 10 and 4 frames apart. */
    [SKY_DOWN]        = {POSE(SKY_DOWN,         0,  0,  0),
                         {{0, 10, 8, 80, 150}, {10, 14, 8, 80, 150}, {14, F_SKY_DOWN + 1, 8, 80, 150}}},
    [SKY_LAND]        = {POSE(SKY_LAND,       104, 10,  0), {{0, 10, 8, 30, 100}}},
};
#undef POSE

typedef float (__attribute__((pcs("aapcs-vfp"))) *AttackMultiplier)(Word);
static Call native_action, native_movement, native_weapon, native_guard, native_guard_angle, native_guard_power, native_contact;
static Call native_art_active, native_monster_push, native_monster_air_push;
static Word (*native_camera_shake)(Word, Word, Word);
static Word guard_shake_actor;
static AttackMultiplier native_enraged_multiplier;
static Word (*native_art_request)(Word);
static void (*native_air)(Word);
static Word dash_air_actor;
static Patch lance_patches[12];
static bool ground_ready;
typedef Word (*EnemyHit)(Word, Word, Word, const float *, const float *, const float *, Word, Word);
static EnemyHit native_enemy_hit;
static Word (*native_lance_sharpness)(Word);
#include "contact.inc"
static Word leap_replay_actor;
static struct {
    Word target, target_info, hurtboxes, hurtbox, attack_resource, attack_shape, sharpness;
    struct PartPose pose;
    float points[3][4];
} leap_contact;
static Word art_buff_actor, anchor_buff_actor;
static float spiral_buff_left;
static unsigned anchor_color, anchor_restart_ticks;

static struct {
    Word actor;
    enum Move move;
    enum Input buffered;
    uint8_t count, hit_index, art_slot, sound_cue;
    uint16_t hit_id, direction, leap_start, turn_target, art_direction;
    float sky_origin, sweep_charge;
    uint16_t spiral_to;
    bool hit_live, hit_shaken, charged, blocked, directed;
    bool sweep_released, aim_attack;
} ground;

#include "feedback.inc"

static bool ground_active(Word actor)
{
    return actor && ground.actor == actor;
}

static bool preview_actor(Word actor)
{
    return actor == bound_actor && actor && FIELD(Word, actor, MOTION_BANK) == preview &&
        FIELD(int16_t, actor, 0x13d6) > 0;
}

static bool landed(Word actor)
{
    return preview_actor(actor) && !FIELD(uint8_t, actor, PHYSICS_MODE);
}

static unsigned action_for(enum Move move)
{
    return ground_motions[move].guard_end ? LANCE_GUARD_ACTION : LANCE_GROUND_ACTION;
}

static bool in_carrier(Word actor)
{
    return FIELD(uint16_t, actor, ACTION_GROUP) == 16 &&
        FIELD(uint16_t, actor, ACTION_NO) == action_for(ground.move);
}

static unsigned guard_button(void)
{
    return HUNTER_R | HUNTER_WEAPON_R;
}

static bool menu_owns_input(void)
{
    if (forge_graphics_isMenuOpen()) return true;
    Word pad = FIELD(Word, base, PAD_SINGLETON);
    if (!pad) return false;
    unsigned player = FIELD(Word, pad, 0x6b60);
    return player < 9 && (FIELD(Word, pad + player * 0xb50, PAD_HELD) & (PAD_L | PAD_ZL));
}

static bool stick(Word actor)
{
    return FIELD(uint16_t, actor, STICK_MAGNITUDE) >= 50;
}

static uint16_t input_direction(Word actor)
{
    if (!stick(actor)) return FIELD(uint16_t, actor, HEADING);
    Word old = FIELD(Word, actor, TARGET_HEADING);
    call(0x27f678, actor, 0, 0, 0);
    uint16_t direction = FIELD(uint16_t, actor, TARGET_HEADING);
    FIELD(Word, actor, TARGET_HEADING) = old;
    return direction;
}

static void face(Word actor, uint16_t direction)
{
    FIELD(uint16_t, actor, HEADING) = direction;
    FIELD(uint16_t, actor, TARGET_HEADING) = direction;
}

static uint16_t limited_direction(uint16_t heading, uint16_t direction, int limit)
{
    int turn = (int16_t)(direction - heading);
    if (turn > limit) turn = limit;
    if (turn < -limit) turn = -limit;
    return heading + turn;
}

static void turn_toward(Word actor, uint16_t direction, unsigned speed)
{
    uint16_t heading = FIELD(uint16_t, actor, HEADING);
    int step = (int)(speed * FIELD(float, actor, 28));
    face(actor, limited_direction(heading, direction, step));
}

static enum Move dash_direction(Word actor, uint16_t direction)
{
    int turn = (int16_t)(direction - FIELD(uint16_t, actor, HEADING));
    if (turn >= -8192 && turn < 8192) return DASH_F;
    if (turn >= 24576 || turn < -24576) return DASH_B;
    return turn > 0 ? DASH_L : DASH_R;
}

static bool is_hop(enum Move move)
{
    return move >= HOP_F && move <= HOP_LONG;
}

static enum Move hop_direction(Word actor, bool directed, uint16_t heading, bool big_backstep)
{
    if (!directed) return HOP_B;
    switch (dash_direction(actor, heading)) {
    case DASH_F: return HOP_F;
    case DASH_L: return HOP_L;
    case DASH_R: return HOP_R;
    default: return big_backstep ? HOP_LONG : HOP_B;
    }
}

static bool native_evade(unsigned action)
{
    return action == 6 || action == 13 || action == 14 || action == 55 || action == 85 || action == 86 ||
        (action >= 158 && action <= 160);
}

static void close_hit(Word actor)
{
    if (ground.hit_live && FIELD(uint16_t, actor, HIT_ID) == ground.hit_id)
        FIELD(uint8_t, actor, HIT_ENABLE) = 0;
    ground.hit_live = false;
}

static void clear_ground(Word actor)
{
    close_hit(actor);
    if (in_carrier(actor)) FIELD(Word, actor, ACTION_FLAGS) &= ~(GUARD_FLAG | ARMOR_FLAG);
    ground.actor = 0;
    ground.move = NONE;
}

static void stamina(Word actor, float amount)
{
    ((SpendStamina)(uintptr_t)(base + 0x2a3e50))(actor, 0, amount);
}

static bool play_lance_motion(Word actor, unsigned slot, float start, float speed, unsigned blend)
{
    PlayMotion play = (PlayMotion)(uintptr_t)FIELD(Word, FIELD(Word, actor, 0), 0xc4);
    play(actor, 0, 5000 + slot, blend ? 0x81 : 0, blend ? (float)blend : 0.f, start, speed);
    return FIELD(uint16_t, actor, MOTION) == 0x500 + slot;
}

static bool motion_ended(Word actor, float frame, unsigned last)
{
    return frame >= last || (FIELD(uint8_t, actor, MOTION + 2) & 4);
}

static float sweep_speed(bool charged)
{
    return charged ? 1.30f : .95f;
}

static bool begin_move_at(Word actor, enum Move move, unsigned count, unsigned blend, float start)
{
    bool sky_follow = ground_active(actor) &&
        ((move == SKY_DOWN && ground.move == SKY_UP) || (move == SKY_LAND && ground.move == SKY_DOWN));
    if (!preview_actor(actor) || (FIELD(uint8_t, actor, PHYSICS_MODE) && !sky_follow)) return false;
    const struct Motion *motion = &ground_motions[move];
    Word bank = FIELD(Word, preview, MOTION_DATA);
    if (!FIELD(Word, bank, 8 + 4 * motion->slot)) return false;

    bool dash = move >= DASH_F && move <= DASH_B;
    if ((is_hop(move) || dash || move == SHIELD_RUN) && FIELD(float, actor, STAMINA) <= 0.f)
        return false;
    bool charged = move == SWEEP && ground.move == CHARGE && ground.charged;
    float speed = move == CHARGE ? 1.10f : move == SWEEP ? sweep_speed(charged) : 1.f;
    if (ground_active(actor)) clear_ground(actor);
    unsigned action = action_for(move);
    if (FIELD(uint16_t, actor, ACTION_GROUP) != 16 || FIELD(uint16_t, actor, ACTION_NO) != action)
        native_action(actor, 16, action, 0);
    if (FIELD(uint16_t, actor, ACTION_GROUP) != 16 || FIELD(uint16_t, actor, ACTION_NO) != action) return false;

    call(0x282fd8, actor, 0, !motion->guard_end, 0);
    if (!play_lance_motion(actor, motion->slot, start, speed, blend ? blend - 2 : 0)) return false;

    ground.actor = actor;
    ground.move = move;
    ground.count = count;
    ground.buffered = WAIT;
    ground.hit_index = 0;
    leap_contact.target = 0;
    ground.hit_shaken = false;
    ground.sound_cue = 0;
    ground.art_slot = 2;
    ground.charged = charged;
    ground.sweep_charge = 0.f;
    ground.blocked = false;
    ground.sweep_released = false;
    ground.aim_attack = false;
    if (motion->guard_end) FIELD(Word, actor, ACTION_FLAGS) |= GUARD_FLAG;
    if (move == CHARGE || move == SWEEP) FIELD(Word, actor, ACTION_FLAGS) |= ARMOR_FLAG;
    if (dash) stamina(actor, -25.f);
    if (move == SHIELD_RUN) stamina(actor, -5.f);
    if (is_hop(move)) {
        call(0x2a6844, actor, 0, 0, 0);
        stamina(actor, -12.5f);
    }
    return true;
}

static bool begin_move(Word actor, enum Move move, unsigned count, unsigned blend)
{
    return begin_move_at(actor, move, count, blend, 0.f);
}

static Word begin_guard(Word actor, Word param)
{
    if (begin_move(actor, JUST, 0, 6)) return 0;
    return native_action(actor, 32, 0, param);
}

static void finish_move(Word actor, unsigned group, unsigned action)
{
    clear_ground(actor);
    native_action(actor, group, action, 0);
}

static void advance_move(Word actor, enum Move move, unsigned count)
{
    /* The last two GU blend ticks are applied by the motion dispatcher. */
    unsigned blend = move == SKY_LAND ? 0 : LANCE_TRANSITION_BLEND + 2;
    if (!begin_move(actor, move, count, blend)) {
        if (ground_active(actor)) clear_ground(actor);
        native_action(actor, 1, 0, 0);
    }
}

static bool begin_lance_art(Word actor, unsigned slot, uint16_t direction)
{
    if (!arts_ready || slot >= 2 || !(FIELD(uint8_t, actor, DRAWN) & 1)) return false;
    unsigned id = equipped_art(slot);
    if (absolute_art(id)) {
        // The native common art consumes its own gauge and handles the weapon state.
        if (!call(0x2a26c8, actor, slot, 0, 0)) return false;
        FIELD(Word, actor, ART_SELECTION) = slot;
        clear_ground(actor);
        native_action(actor, 0x4000, id, 0x40);
        return true;
    }
    unsigned idx = art_index(id);
    if (idx == 3 || FIELD(uint16_t, actor, ART_POINTS + 2*slot) < lance_arts[idx].cost) return false;
    static const enum Move start[] = {ANCHOR, SPIRAL, SKY_START};
    if (!begin_move(actor, start[idx], 0, LANCE_TRANSITION_BLEND + 2)) return false;
    if (start[idx] == SPIRAL) {
        ground.spiral_to = direction;
        face(actor, direction);
    }
    FIELD(Word, actor, ART_SELECTION) = slot;
    call(0x2ac4bc, actor, 0, 0, 0);
    art_charge_carry[slot] = 0.f;
    return true;
}

/* Each silkbind uses its own command window and the equipped GU art slot. */
static bool art_window(unsigned slot, float frame, bool buffering)
{
    enum Move move = ground.move;
    unsigned art = equipped_art(slot);
    unsigned start = ground_motions[move].follow, prior = ground_motions[move].buffer;
    switch (move) {
    case RUN_DOUBLE: case RUN_GUARD: case LAND_THRUST: case LAND_END: case TURN_END: break;
    case JUST: case POWER_LEFT: case POWER_RIGHT: case POWER_LOOP: case POKE_HOLD: case POKE_LOWER: start = 0; break;
    case DASH_F: case DASH_L: case DASH_R: case DASH_B: start = 36; prior = 15; break;
    case MID:
        if (art == ART_SKYWARD && ground.count < 3) start = 38;
        break;
    case SWEEP:
        if (art == ART_SKYWARD && ground.count == 2) {
            start = 60;
            prior = 20;
        }
        break;
    case HIGH: case GUARD_POKE: case LEAP: case BASH: case TACKLE:
    case COUNTER_THRUST: case COUNTER_WEAK: case POWER_START: case JUST_HIT:
    case CROSS: case SHIELD_STOP: case SHIELD_THRUST: case SHIELD_BASH: case SPIRAL_FINISH:
        break;
    default: return false;
    }
    return frame >= (float)start - (buffering ? prior : 0);
}

static unsigned pressed_art(Word actor)
{
    if (!arts_ready) return 2;
    Call key = (Call)(uintptr_t)FIELD(Word, FIELD(Word, actor, 0), 0x2e8);
    if (key(actor, 64, 0, 0)) return 0;
    return key(actor, 65, 0, 0) ? 1 : 2;
}

static bool leap_target_alive(Word actor, Word target)
{
    Word enemies = FIELD(Word, base, ENEMY_MANAGER);
    if (!enemies || !target) return false;
    for (unsigned slot = 0; slot < 10; ++slot)
        if (FIELD(Word, enemies, 0x1c + 4 * slot) == target)
            return FIELD(uint8_t, actor, 0x1054) == FIELD(uint8_t, target, 0x1054) &&
                FIELD(int32_t, target, 0x17b0) > 0 && !call(0x7e11c, target, 0, 0, 0);
    return false;
}

static Word lance_sharpness(Word actor)
{
    /* Only the melee damage query uses the snapshot. Gauge updates still see the live grade. */
    if (actor == leap_replay_actor &&
        (Word)(uintptr_t)__builtin_return_address(0) == base + SHARPNESS_DAMAGE_RETURN)
        return leap_contact.sharpness;
    return native_lance_sharpness(actor);
}

// GU's enemy collision loop advances the descriptor by 44 bytes per 32-byte world shape.
static bool part_pose(Word manager, Word info, Word list, Word part, struct PartPose *pose)
{
    if (!info || part < list || (part - list) % 44 || (part - list) / 44 > 255) return false;
    Word first = FIELD(Word, info, 1280);
    unsigned index = (part - list) / 44;
    if (first > 255 - index) return false;
    Word shape = manager + (first + index) * 32;
    pose->kind = FIELD(uint8_t, shape, 28);
    if (pose->kind < 1 || pose->kind > 3) return false;
    float length = 0.f;
    for (unsigned i = 0; i < 3; ++i) {
        float start = FIELD(float, shape, 36 + 4*i);
        float end = pose->kind == 1 ? start : FIELD(float, shape, 48 + 4*i);
        pose->center[i] = .5f * (start + end);
        pose->axis[i] = end - start;
        length += pose->axis[i] * pose->axis[i];
    }
    float scale = length > .0001f ? 1.f / __builtin_sqrtf(length) : 0.f;
    for (unsigned i = 0; i < 3; ++i) pose->axis[i] *= scale;
    return true;
}

static Word capture_leap_contact(Word manager, Word work, Word target, const float *contact,
                                 const float *attack_point, const float *body_point,
                                 Word hurtbox, Word attack_shape)
{
    Word actor = ground.actor;
    bool first = actor && ground.move == LEAP && ground.hit_index == 1 &&
        ground.hit_live && !leap_contact.target && work == actor + ATTACK_WORK &&
        FIELD(uint16_t, actor, HIT_ID) == ground.hit_id;
    Word sharpness = first ? native_lance_sharpness(actor) : 0;
    Word result = native_enemy_hit(manager, work, target, contact, attack_point, body_point, hurtbox, attack_shape);
    if (!first || ground.actor != actor || ground.move != LEAP || !hurtbox || !attack_shape ||
        FIELD(Word, actor, HIT_TARGET) != target || FIELD(Word, work, 172) != hurtbox ||
        !leap_target_alive(actor, target)) return result;

    Word hurtboxes = call(0x710b0, target, 0, 0, 0);
    if (!hurtboxes) return result;
    leap_contact.target_info = FIELD(Word, target, 0x1428);
    if (!part_pose(manager, leap_contact.target_info, hurtboxes, hurtbox, &leap_contact.pose)) return result;
    leap_contact.hurtboxes = hurtboxes;
    leap_contact.hurtbox = hurtbox;
    leap_contact.attack_resource = FIELD(Word, work, 132);
    leap_contact.attack_shape = attack_shape;
    leap_contact.sharpness = sharpness;
    const float *points[] = {contact, attack_point, body_point};
    // Recompute both follow-ups from the first contact, avoiding cumulative drift.
    for (unsigned p = 0; p < 3; ++p)
        for (unsigned i = 0; i < 4; ++i)
            leap_contact.points[p][i] = points[p][i];
    leap_contact.target = target;
    return result;
}

static void repeat_leap_contact(Word actor)
{
    Word target = leap_contact.target, hurtbox = leap_contact.hurtbox;
    Word work = actor + ATTACK_WORK, manager = FIELD(Word, base, COLLISION_MANAGER);
    if (!manager || !leap_target_alive(actor, target) ||
        FIELD(Word, target, 0x1428) != leap_contact.target_info ||
        call(0x710b0, target, 0, 0, 0) != leap_contact.hurtboxes ||
        FIELD(Word, work, 132) != leap_contact.attack_resource) return;

    Word table = FIELD(Word, target, 0);
    Call part_disabled = (Call)(uintptr_t)FIELD(Word, table, 880);
    uint16_t part_flags = FIELD(uint16_t, hurtbox, 10);
    if (part_disabled(target, FIELD(uint16_t, hurtbox, 12), 0, 0) || (part_flags & 0x152) ||
        ((part_flags & 0x8000) && (!(FIELD(Word, actor, HIT_FLAGS) & 4) || !call(0xc03b8, target, 0, 0, 0))))
        return;

    _Alignas(16) float points[3][4];
    struct PartPose now;
    if (!part_pose(manager, leap_contact.target_info, leap_contact.hurtboxes, hurtbox, &now) ||
        now.kind != leap_contact.pose.kind) return;
    for (unsigned p = 0; p < 3; ++p)
        follow_point(points[p], leap_contact.points[p], &leap_contact.pose, &now);
#ifdef LANCE_TEST
    forge_log(1, "[follow] part %x pos %d %d %d -> %d %d %d", hurtbox,
        (int)leap_contact.points[0][0], (int)leap_contact.points[0][1], (int)leap_contact.points[0][2],
        (int)points[0][0], (int)points[0][1], (int)points[0][2]);
#endif
    FIELD(Word, actor, HIT_FLAGS) |= HIT_NO_SHARPNESS;
    leap_replay_actor = actor;
    native_enemy_hit(manager, work, target, points[0], points[1], points[2], hurtbox, leap_contact.attack_shape);
    leap_replay_actor = 0;
    if (FIELD(Word, actor, HIT_TARGET) != target) return;
    Call attacker_contact = (Call)(uintptr_t)FIELD(Word, FIELD(Word, actor, 0), 148);
    Call target_contact = (Call)(uintptr_t)FIELD(Word, table, 152);
    attacker_contact(actor, work, target, 1);
    target_contact(target, work, actor, FIELD(uint8_t, work, 16));
}

// GU collision 0x16db68 uses work+0x6c only after resolving the hit zone.
// Set the runtime byte after HDP decoding (raw HDP value 1 decodes to zero).
static unsigned lance_hitstop(enum Move move, unsigned segment)
{
    switch (move) {
    case MID: case HIGH: case GUARD_POKE: return 1;
    case SWEEP: return ground.charged ? 3 : 1;
    case TACKLE: case COUNTER_WEAK: case SPIRAL: case SPIRAL_SECOND: return 2;
    case CROSS: return segment ? 3 : 0;
    case LEAP: return segment ? 0 : 3;
    case ANCHOR_THRUST: return 5;
    case COUNTER_THRUST: case SPIRAL_FINISH: return 4;
    case SKY_UP: return 4;
    // Give each renewed dive collider its own hitstop without repeating the camera cue.
    case SKY_DOWN: return segment ? 2 : 4;
    default: return 3;
    }
}

static void update_hits(Word actor, const struct Motion *motion, float frame)
{
    unsigned n = ground.hit_index;
    bool sky_dive = ground.move == SKY_DOWN;
    if (ground.hit_live && !ground.hit_shaken &&
        FIELD(uint16_t, actor, HIT_ID) == ground.hit_id && FIELD(Word, actor, HIT_TARGET)) {
        ground.hit_shaken = true;
        unsigned level = FIELD(uint8_t, actor, HIT_STOP);
        enum Move move = ground.move;
        // Keep Spiral's camera cue independent of its shorter hitstop.
        if (level && (move == LEAP || move == CROSS || (move == SWEEP && ground.charged) ||
                      move == COUNTER_THRUST || move == ANCHOR_THRUST ||
                      move == SPIRAL || move == SPIRAL_SECOND || move == SPIRAL_FINISH ||
                      move == SKY_UP || (sky_dive && n == 1) || move == SKY_LAND)) {
            unsigned preset = move == ANCHOR_THRUST ? LANCE_THRUST_SHAKE :
                              move == SPIRAL_FINISH ? LANCE_MEDIUM_SHAKE : LANCE_LIGHT_SHAKE;
            call(0x2a063c, actor, preset, 0, 0);
#ifdef LANCE_TEST
            forge_log(1, "[impact] move%u part%u stop%u shake%u", ground.move, n, level, preset);
#endif
        }
    }
    if (n && ground.hit_live && frame >= motion->hits[n - 1].end) close_hit(actor);
    if (n >= 3) return;
    const struct Hit *hit = &motion->hits[n];
    if (!hit->end || frame < hit->start) return;
    ++ground.hit_index;
    if (frame >= hit->end) return;
    bool leap_follow = ground.move == LEAP && n != 0;
    if (leap_follow && !leap_contact.target) return;
    if (ground.move == ANCHOR_THRUST || sky_dive || leap_follow || ground.move == RUN_DOUBLE || ground.move == TURN_SWEEP) {
        /* Initialize the native hit data before applying the imported
         * window, even after the donor row's own timing has expired. */
        float native_frame = FIELD(float, actor, HDP_MOTION_FRAME);
        FIELD(float, actor, HDP_MOTION_FRAME) = 0.f;
        call(0x2b7240, actor, 0, hit->row, 0);
        FIELD(float, actor, HDP_MOTION_FRAME) = native_frame;
    } else {
        call(0x2b7240, actor, 0, hit->row, 0);
    }
    unsigned power = hit->power, element = hit->element;
    if ((ground.move == MID || ground.move == HIGH) && ground.count == 3) {
        power = 33;
        element = 140;
    } else if (ground.move == SWEEP && ground.charged) {
        power = 84;
        element = 120;
    }

    /* Apply ceil(MV * 4/5) to every imported hit after selecting the move variant. */
    power = (4 * power + 4) / 5;
    // GU rows 25/26 are art attacks with zero gauge gain. Let native contact
    // apply its normal modifiers once, using the unbuffed move value.
    if (!FIELD(uint16_t, actor, HIT_ART)) FIELD(uint16_t, actor, HIT_ART) = power;
    if (actor == art_buff_actor) {
        if (spiral_buff_left > 0.f) power = (power * 110 + 99) / 100;
    }
    FIELD(uint16_t, actor, HIT_MV) = power;
    /* The stock aerial thrust reaction feeds GU's native mounting accumulator. */
    if (sky_dive) FIELD(uint8_t, actor, HIT_REACTION) = AERIAL_LANCE_REACTION;
    if (ground.move == LEAP && (FIELD(Word, actor, HIT_ATTRIBUTES) & WEAPON_STATUS_MASK))
        element = n ? 70 : 100;
    if (!element)
        FIELD(Word, actor, HIT_ATTRIBUTES) &= ~(WEAPON_ELEMENT_MASK | WEAPON_STATUS_MASK);
    FIELD(uint16_t, actor, HIT_ELEMENT) =
        (FIELD(uint16_t, actor, HIT_ELEMENT) * element + 50) / 100;
    if (ground.move == SHIELD_BASH)
        FIELD(uint8_t, actor, HIT_STUN) = 40;
    else if (ground.move == BASH || ground.move == TACKLE || ground.move == SHIELD_RUN)
        FIELD(uint8_t, actor, HIT_STUN) = 20;
    /* The GU HDP row's startup belongs to its original motion. Late hits can
     * already be expired when initialized on a longer Sunbreak clip. */
    FIELD(uint8_t, actor, HIT_STOP) = lance_hitstop(ground.move, n);
    FIELD(float, actor, HIT_DELAY) = 0.f;
    float speed = ground.move == SWEEP ? sweep_speed(ground.charged) : 1.f;
    FIELD(float, actor, HIT_TIME) = (hit->end - frame) / speed;
    FIELD(uint8_t, actor, HIT_ENABLE) = 1;
    if (ground.move != LEAP) ground.hit_shaken = false;
    ground.hit_id = FIELD(uint16_t, actor, HIT_ID);
    ground.hit_live = true;
    if (leap_follow) {
        repeat_leap_contact(actor);
        close_hit(actor);
    }
}

static enum Input read_input(unsigned held, unsigned pressed, unsigned guard, bool directed)
{
    unsigned face_buttons = HUNTER_X | HUNTER_A;
    if (held & HUNTER_ZL) return WAIT;
    if (pressed & HUNTER_SPECIAL) return INPUT_DASH;
    if ((held & face_buttons) == face_buttons && (pressed & (face_buttons | guard))) {
        if (held & guard) return INPUT_SHIELD_RUN;
        return INPUT_SWEEP;
    }
    if (pressed & HUNTER_B) return INPUT_EVADE;
    if (pressed & HUNTER_Y) return INPUT_SHEATHE;
    if (directed && (held & HUNTER_ZR) && (held & HUNTER_X) &&
        (pressed & (HUNTER_X | HUNTER_ZR))) return INPUT_TACKLE;
    if ((held & guard) && (held & HUNTER_X) && (pressed & (HUNTER_X | guard)))
        return directed ? INPUT_STEP : INPUT_GUARD_POKE;
    if ((held & guard) && (pressed & HUNTER_A)) return INPUT_COUNTER;
    if (pressed & guard) return INPUT_GUARD;
    if (pressed & HUNTER_A) return INPUT_HIGH;
    if (pressed & HUNTER_X) return INPUT_MID;
    return WAIT;
}

/* A Guard Dash's face-button routes are independent of whether R remains
 * held. Other attack states still interpret R+X/A as guard routes. */
static enum Input follow_input(enum Move move, unsigned held, unsigned pressed, unsigned guard, bool directed)
{
    enum Input input = read_input(held, pressed, guard, directed);
    if ((move == SHIELD_RUN || move == SHIELD_STOP) && !(held & HUNTER_ZL)) {
        if (pressed & HUNTER_X) return INPUT_MID;
        if (pressed & HUNTER_A) return INPUT_HIGH;
    }
    if (move == SWEEP && input == INPUT_SWEEP) return WAIT;
    if (move == JUST_HIT && input == INPUT_COUNTER) return INPUT_HIGH;
    if (move == CROSS && directed && (held & guard) && (held & HUNTER_X) &&
        !(held & (HUNTER_A | HUNTER_ZL)) && (input == WAIT || input == INPUT_GUARD_POKE))
        return INPUT_STEP;
    if (move == JUST_HIT && input == INPUT_GUARD_POKE) return INPUT_MID;
    if (move >= DASH_F && move <= DASH_B) {
        if (input == INPUT_STEP || input == INPUT_GUARD_POKE) return INPUT_MID;
        if (input == INPUT_COUNTER) return INPUT_HIGH;
    }
    return input;
}

static bool follow_move(Word actor, enum Input input)
{
    enum Move move = ground.move;
    unsigned next = is_hop(move) || move == ANCHOR_THRUST || move == ANCHOR_MISS ? 1 : ground.count + 1;
    uint16_t heading = ground.direction;
    bool directed = ground.directed;
    bool dash = move >= DASH_F && move <= DASH_B;
    if (move == CROSS && directed && (input == INPUT_MID || input == INPUT_HIGH))
        face(actor, limited_direction(FIELD(uint16_t, actor, HEADING), heading, TURN_30_DEGREES));
    if (move == TACKLE && (input == INPUT_MID || input == INPUT_HIGH ||
        input == INPUT_SWEEP || input == INPUT_COUNTER)) {
        enum Move target = input == INPUT_MID ? MID : input == INPUT_HIGH ? HIGH :
            input == INPUT_SWEEP ? CHARGE : COUNTER;
        return begin_move_at(actor, target, target == COUNTER ? 0 : 1, 12, target == HIGH ? 5.f : 10.f);
    }
    if (move == SPIRAL_SECOND && input == INPUT_MID) {
        if (!begin_move_at(actor, SPIRAL_FINISH, 1, 12, 14.f)) return false;
        if (directed) face(actor, heading);
    } else if (input == INPUT_REVERSE) {
        if (!begin_move(actor, TURN_SWEEP, 0, 0)) return false;
        face(actor, FIELD(uint16_t, actor, HEADING) + 0x8000u);
    } else if (dash && (input == INPUT_MID || input == INPUT_HIGH)) {
        advance_move(actor, input == INPUT_HIGH ? LEAP : BASH, input == INPUT_HIGH);
        if (ground.move == LEAP) {
            ground.aim_attack = true;
            ground.leap_start = FIELD(uint16_t, actor, HEADING);
            ground.turn_target = heading;
        }
    } else if ((move == SHIELD_RUN || move == SHIELD_STOP) && (input == INPUT_MID || input == INPUT_HIGH)) {
        if (directed) {
            int limit = input == INPUT_HIGH ? TURN_30_DEGREES : TURN_15_DEGREES;
            face(actor, limited_direction(FIELD(uint16_t, actor, HEADING), heading, limit));
        }
        advance_move(actor, input == INPUT_HIGH ? SHIELD_THRUST : SHIELD_BASH, input == INPUT_HIGH);
    } else if (move == JUST_HIT && (input == INPUT_MID || input == INPUT_HIGH || input == INPUT_SWEEP)) {
        face(actor, heading);
        advance_move(actor, CROSS, 0);
    } else if (input == INPUT_STEP) {
        enum Move step = dash_direction(actor, heading);
        if (move == CROSS && step == DASH_F)
            face(actor, limited_direction(FIELD(uint16_t, actor, HEADING), heading, TURN_30_DEGREES));
        advance_move(actor, step, 0);
    } else if (input == INPUT_TACKLE) {
        face(actor, heading);
        advance_move(actor, TACKLE, 0);
    } else if (input == INPUT_GUARD_POKE) {
        advance_move(actor, GUARD_POKE, 0);
    } else if (input == INPUT_COUNTER) {
        advance_move(actor, COUNTER, 0);
    } else if (input == INPUT_GUARD) {
        clear_ground(actor);
        begin_guard(actor, 0);
    } else if (input == INPUT_DASH) {
        finish_move(actor, 16, LANCE_DASH_ACTION);
    } else if (input == INPUT_SHIELD_RUN) {
        face(actor, heading);
        advance_move(actor, SHIELD_RUN, 0);
    } else if (input == INPUT_EVADE) {
        if (is_hop(move) && ground.count >= 3) return false;
        if (FIELD(float, actor, STAMINA) <= 0.f) return false;
        bool big_backstep = !is_hop(move) || (ground.count < 3 && move != HOP_LONG);
        advance_move(actor, hop_direction(actor, directed, heading, big_backstep),
                     is_hop(move) ? ground.count + 1 : 1);
    } else if (input == INPUT_SHEATHE) {
        finish_move(actor, 1, directed ? 3 : 2);
    } else if (next <= 3 && input == INPUT_SWEEP) {
        advance_move(actor, CHARGE, next);
    } else if (next <= 3 && (input == INPUT_MID || input == INPUT_HIGH)) {
        bool high = input == INPUT_HIGH;
        if (move == LEAP || move == SPIRAL_FINISH || move == SHIELD_THRUST)
            advance_move(actor, high ? HIGH_FROM_LEAP : MID_FROM_LEAP, next);
        else if (move == SWEEP)
            advance_move(actor, high ? HIGH_FROM_SWEEP : MID_FROM_SWEEP, next);
        else {
            advance_move(actor, high ? HIGH : MID, next);
            if ((move == ANCHOR_THRUST || move == ANCHOR_MISS || move == MID || move == HIGH) && directed &&
                ground.move == (high ? HIGH : MID)) {
                ground.aim_attack = true;
                ground.turn_target = move == MID || move == HIGH ?
                    limited_direction(FIELD(uint16_t, actor, HEADING), heading, TURN_30_DEGREES) : heading;
            }
        }
    } else {
        return false;
    }
    return true;
}

static unsigned guard_cancel_frame(enum Move move)
{
    switch (move) {
    // Lance FSM 252-257, 287-295, 304/310/325 -> switch C (137).
    case HOP_F: return 32;
    case HOP_B: case HOP_L: case HOP_R: return 38;
    case HOP_LONG: return 45;
    case MID: case HIGH: case COUNTER_WEAK: return 70;
    case SWEEP: return 100;
    case LEAP: return 109;
    case COUNTER_THRUST: return 110;
    case TACKLE: return 52;
    case SPIRAL: return 140;
    case SPIRAL_SECOND: return 120;
    case ANCHOR_MISS: return 50;
    case ANCHOR_THRUST: return 130;
    default: return 0;
    }
}

/* Stick-only recovery is separate from the earlier attack and evade windows.
 * Shield ends without a stick condition use a provisional recovery after impact. */
static unsigned walk_cancel_frame(enum Move move)
{
    switch (move) {
    case MID: case HIGH: case COUNTER_WEAK: case COUNTER_THRUST: case SWEEP: case LEAP:
        return guard_cancel_frame(move);
    case ANCHOR_MISS: case ANCHOR_THRUST: case SPIRAL: case SPIRAL_SECOND: case TACKLE:
        return guard_cancel_frame(move);
    case TURN_END: case LAND_END: return 90;
    case BASH: return 60;
    case SHIELD_THRUST: case SHIELD_BASH: return 90;
    case CROSS: return 110;
    default: return 0;
    }
}

static bool follow_window(enum Move move, enum Input input, float frame, bool buffering)
{
    if (input == WAIT) return false;
    if (input == INPUT_GUARD) {
        unsigned guard_start = guard_cancel_frame(move);
        if (guard_start) return frame >= guard_start;
    }
    const struct Motion *motion = &ground_motions[move];
    unsigned start = motion->follow, prior = motion->buffer;
    switch (move) {
    case CROSS:
        if (input != INPUT_STEP && input != INPUT_TACKLE && input != INPUT_MID &&
            input != INPUT_HIGH && input != INPUT_EVADE) return false;
        break;
    case DASH_F: case DASH_L: case DASH_R: case DASH_B:
        if (input == INPUT_EVADE) {
            start = move == DASH_F ? 54 : 50;
            prior = move == DASH_L ? 16 : 15;
        } else if (input == INPUT_MID) {
            start = 36;
            prior = 15;
        } else if (input != INPUT_HIGH) {
            return false;
        }
        break;
    case SWEEP:
        if (input == INPUT_MID) start = 48;
        if (ground.count < 3 && input == INPUT_STEP) start = 46;
        break;
    case GUARD_POKE:
        // FSM 4030: only movement cancels before the guard loop.
        if (input == INPUT_EVADE) {
            start = 20;
            prior = 2;
        } else if (input != INPUT_STEP && input != INPUT_TACKLE &&
                   input != INPUT_DASH && input != INPUT_SHIELD_RUN) return false;
        break;
    case POKE_HOLD:
        if (input == INPUT_GUARD_POKE) {
            start = 32;
            prior = 26;
        }
        else if (input == INPUT_GUARD || input == INPUT_MID ||
                 input == INPUT_HIGH || input == INPUT_SWEEP) return false;
        break;
    case JUST_HIT:
        if (input == INPUT_GUARD) return true;
        if (input == INPUT_EVADE) {
            start = 26;
            prior = 10;
        } else if (input != INPUT_MID && input != INPUT_HIGH && input != INPUT_SWEEP) {
            return false;
        }
        break;
    case SPIRAL: case SPIRAL_SECOND:
        if (input != INPUT_MID && input != INPUT_HIGH && input != INPUT_STEP && input != INPUT_TACKLE &&
            input != INPUT_EVADE && input != INPUT_COUNTER && input != INPUT_DASH &&
            input != INPUT_SHIELD_RUN && input != INPUT_REVERSE) return false;
        break;
    case RUN_DOUBLE:
        if (input == INPUT_COUNTER || input == INPUT_TACKLE) prior = 40;
        if (input != INPUT_MID && input != INPUT_HIGH && input != INPUT_STEP && input != INPUT_TACKLE &&
            input != INPUT_EVADE && input != INPUT_COUNTER && input != INPUT_SWEEP) return false;
        break;
    case TURN_END: case LAND_END: case LAND_THRUST:
        if (input == INPUT_STEP && move == LAND_THRUST) prior = 10;
        if (input != INPUT_MID && input != INPUT_HIGH && input != INPUT_COUNTER &&
            input != INPUT_STEP && input != INPUT_TACKLE && input != INPUT_EVADE &&
            !(input == INPUT_SWEEP && move != TURN_END)) return false;
        break;
    case SHIELD_RUN:
        if (input == INPUT_REVERSE) prior = 10;
        else if (input == INPUT_HIGH) start = 60;
        else if (input != INPUT_MID) return false;
        break;
    case SHIELD_STOP:
        if (input == INPUT_EVADE) {
            start = 50;
            prior = 10;
        } else if (input == INPUT_MID || input == INPUT_HIGH || input == INPUT_REVERSE) {
            start = 0;
        } else return false;
        break;
    case ANCHOR_MISS: case ANCHOR_THRUST:
        if (input != INPUT_MID && input != INPUT_HIGH && input != INPUT_EVADE &&
            input != INPUT_DASH && input != INPUT_SHIELD_RUN && input != INPUT_GUARD) return false;
        break;
    case SKY_LAND:
        if (input == INPUT_EVADE) start = 100;
        else if (input != INPUT_MID && input != INPUT_HIGH && input != INPUT_SWEEP)
            return false;
        break;
    default: break;
    }
    return frame >= (float)start - (buffering ? prior : 0);
}

static void remember_input(Word actor, enum Input input)
{
    if (input == WAIT) return;
    ground.buffered = input;
    ground.direction = input_direction(actor);
    ground.directed = stick(actor);
}

static void update_ground(Word actor)
{
    enum Move move = ground.move;
    const struct Motion *motion = &ground_motions[move];
    float frame = FIELD(float, actor, MOTION_FRAME);
    unsigned held = FIELD(uint16_t, actor, BUTTONS_HELD);
    bool menu = menu_owns_input();
    unsigned pressed = menu ? 0 : FIELD(uint16_t, actor, BUTTONS_PRESSED);
    unsigned guard = guard_button();

    if (move == ANCHOR_THRUST && frame < ANCHOR_STRIKE_START) {
        if (!menu && stick(actor)) ground.turn_target = input_direction(actor);
        turn_toward(actor, ground.turn_target, ANCHOR_TURN_SPEED);
    }
    if ((move == MID || move == HIGH) && ground.aim_attack && frame < 16.f)
        turn_toward(actor, ground.turn_target, ANCHOR_CHAIN_TURN_SPEED);

    bool guarding = motion->guard_end == 255 || frame < motion->guard_end;
    if (move == JUST && frame >= GUARD_OPENING)
        guarding = (held & guard) != 0;
    if (guarding) FIELD(Word, actor, ACTION_FLAGS) |= GUARD_FLAG;
    else FIELD(Word, actor, ACTION_FLAGS) &= ~GUARD_FLAG;
#ifdef LANCE_TEST
    if (move == JUST) forge_log(1, "[guard] f%u held%u active%u", (unsigned)frame,
        !!(held & guard), !!(FIELD(Word, actor, ACTION_FLAGS) & GUARD_FLAG));
#endif
    if (move == SKY_UP || move == SKY_DOWN) {
        const int16_t *height = move == SKY_UP ? sky_up_height : sky_down_height;
        float sample = frame < motion->end ? frame : motion->end;
        unsigned index = (unsigned)sample;
        float y = height[index];
        if (index < motion->end) y += (height[index + 1] - y) * (sample - index);
        if (move == SKY_DOWN) y += sky_up_height[F_SKY_UP];
        FIELD(float, actor, 0x44) = ground.sky_origin + y;
    }
    update_hits(actor, motion, frame);
    update_lance_attack_sound(actor, frame);
    if (move == COUNTER && !ground.blocked && (held & guard) && !menu && !(held & HUNTER_ZL)) {
        // FSM 4033 -> 4040: F20 with 20 frames of input buffering.
        if (pressed & HUNTER_B) ground.buffered = INPUT_POWER;
        if (ground.buffered == INPUT_POWER && frame >= 20.f) {
            advance_move(actor, POWER_START, 0);
            return;
        }
    }
    if (!menu || (held & HUNTER_ZL)) {
        unsigned slot = pressed_art(actor);
        if (slot < 2 && art_window(slot, frame, true)) {
            ground.art_slot = slot;
            ground.art_direction = input_direction(actor);
        }
        if (ground.art_slot < 2 && art_window(ground.art_slot, frame, false)) {
            slot = ground.art_slot;
            ground.art_slot = 2;
            uint16_t direction = stick(actor) ? input_direction(actor) : ground.art_direction;
            if (begin_lance_art(actor, slot, direction)) return;
        }
    }
    if (move == ANCHOR || move == ANCHOR_HOLD ||
        (move >= SKY_START && move <= SKY_DOWN)) {
        unsigned end = move == ANCHOR_HOLD ? ANCHOR_HOLD_EXIT : motion->end;
        if (frame >= end) {
            if (move == SKY_START) ground.sky_origin = FIELD(float, actor, 0x44);
            enum Move next = move == ANCHOR ? ANCHOR_HOLD :
                move == ANCHOR_HOLD ? ANCHOR_MISS : move + 1;
            advance_move(actor, next, next == SKY_LAND ? 1 : 0);
        }
        return;
    }
    if (move == SPIRAL) {
        if (frame < 46.f && !menu_owns_input() && stick(actor))
            ground.spiral_to = input_direction(actor);
        face(actor, ground.spiral_to);
        // FSM 4181 -> 4185 or 4190. Early and late pulls have distinct end poses.
        bool early = frame >= 80.f && frame <= 86.f;
        bool late = frame >= 100.f && frame <= 124.f;
        if ((early || late) && !menu && stick(actor)) {
            uint16_t to = input_direction(actor);
            enum Move dir = dash_direction(actor, to);
            if (early && dir == DASH_F) {
                advance_move(actor, SPIRAL_SECOND, 1);
                face(actor, to);
            } else {
                enum Move pull = late ? (dir == DASH_B ? PULL_LATE_BACK : PULL_LATE) :
                    dir == DASH_B ? PULL_BACK : dir == DASH_L ? PULL_LEFT : PULL_RIGHT;
                advance_move(actor, pull, 1);
                ground.spiral_to = to;
                ground.turn_target = FIELD(uint16_t, actor, HEADING);
                // MOT 175 starts facing backwards, 177 rotates in the opposite reference frame.
                if (pull == PULL_BACK) face(actor, to);
            }
            return;
        }
    }
    if (move >= PULL_LEFT && move <= PULL_LATE_BACK) {
        bool late = move >= PULL_LATE;
        // The pelvis already carries the cardinal turn. Ease only the remaining stick angle.
        if (move != PULL_BACK) {
            int authored = move == PULL_LEFT ? 16384 : move == PULL_RIGHT ? -16384 :
                move == PULL_LATE_BACK ? 32768 : 0;
            int correction = (int16_t)(ground.spiral_to - ground.turn_target - authored);
            float t = frame < motion->end ? frame / motion->end : 1.f;
            face(actor, ground.turn_target + (int)(correction * t * t * (3.f - 2.f * t)));
        }
        if ((pressed & HUNTER_B) && frame >= motion->follow - motion->buffer) remember_input(actor, INPUT_EVADE);
        if (ground.buffered == INPUT_EVADE && frame >= motion->follow && follow_move(actor, INPUT_EVADE)) return;
        if (motion_ended(actor, frame, motion->end)) {
            uint16_t to = ground.spiral_to;
            if (begin_move_at(actor, SPIRAL_SECOND, 1, 12, late ? 28.f : 27.f)) face(actor, to);
            else finish_move(actor, 1, 0);
        }
        return;
    }
    if (move == JUST) {
        enum Input input = read_input(held, pressed, guard, stick(actor));
        if (input == INPUT_COUNTER) {
            advance_move(actor, COUNTER, 0);
            return;
        }
        if (input == INPUT_GUARD_POKE) {
            advance_move(actor, GUARD_POKE, 0);
            return;
        }
        if (frame < GUARD_OPENING) {
            if (input == INPUT_STEP || input == INPUT_TACKLE || input == INPUT_DASH || input == INPUT_SHIELD_RUN) {
                remember_input(actor, input);
                follow_move(actor, input);
                return;
            }
        }
        if ((held & guard) && frame >= GUARD_HOLD_FRAME) {
            finish_move(actor, 32, 1);
            // The native guard handler takes over on its next update.
            if (FIELD(uint16_t, actor, ACTION_GROUP) == 32 && FIELD(uint16_t, actor, ACTION_NO) == 1)
                FIELD(Word, actor, ACTION_FLAGS) |= GUARD_FLAG;
#ifdef LANCE_TEST
            forge_log(1, "[guard] handoff group%u action%u active%u",
                FIELD(uint16_t, actor, ACTION_GROUP), FIELD(uint16_t, actor, ACTION_NO),
                !!(FIELD(Word, actor, ACTION_FLAGS) & GUARD_FLAG));
#endif
        }
        else if (frame >= motion->end - 1.f) finish_move(actor, 1, 0);
        return;
    }
    if (move == CHARGE) {
        if (!(held & HUNTER_X)) ground.sweep_released = true;
        if (!ground.sweep_released && frame >= SWEEP_CHARGE_START)
            ground.sweep_charge += FIELD(float, actor, 28);
        if (ground.sweep_charge >= SWEEP_FULL_CHARGE && !ground.charged) {
            ground.charged = true;
            pending_flash_actor = actor;
            pending_flash_mode = FX_CHARGE;
        }
        if (ground.sweep_released && frame >= SWEEP_RELEASE_FRAME) {
            if (!begin_move(actor, SWEEP, ground.count, 20 + 2)) finish_move(actor, 1, 0);
        } else if (ground.sweep_charge >= SWEEP_AUTO_RELEASE) {
            advance_move(actor, SWEEP, ground.count);
        }
        return;
    }
    if (move == LEAP && ground.aim_attack && frame < LEAP_TURN_END) {
        if (!menu && stick(actor)) ground.turn_target = input_direction(actor);
        uint16_t aim = limited_direction(ground.leap_start, ground.turn_target, TURN_30_DEGREES);
        turn_toward(actor, aim, LEAP_TURN_SPEED);
    }
    if (move == COUNTER) {
        // 4033 samples early releases at F42. A held counter stays armed to motion end.
        if (!(held & guard) && frame <= 43.f) ground.buffered = INPUT_HIGH;
        if (ground.blocked || (ground.buffered == INPUT_HIGH && frame >= 42.f) || frame >= motion->end - 1.f) {
            enum Move thrust = ground.blocked || frame >= motion->end - 1.f ? COUNTER_THRUST : COUNTER_WEAK;
            if (thrust == COUNTER_THRUST && !ground.blocked) {
                if (!begin_move_at(actor, thrust, 1, 12, 16.f)) finish_move(actor, 1, 0);
            } else advance_move(actor, thrust, 1);
        }
        return;
    }
    bool pivot = move == POWER_LEFT || move == POWER_RIGHT;
    if (move == POWER_START || move == POWER_LOOP || pivot) {
        stamina(actor, -.35f * FIELD(float, actor, 28));
        // 4040 opens F45 with a 19-frame pre-window. 4042 accepts immediately.
        if ((move != POWER_START || frame >= 26.f) && (pressed & (HUNTER_X | HUNTER_A))) {
            remember_input(actor, pressed & HUNTER_X ? INPUT_MID : INPUT_HIGH);
        }
        if (ground.buffered != WAIT && (move != POWER_START || frame >= 45.f)) {
            enum Move next = ground.buffered == INPUT_MID ? LEAP : COUNTER_THRUST;
            face(actor, !menu && stick(actor) ? input_direction(actor) : ground.direction);
            advance_move(actor, next, 1);
        } else if (!(held & guard) || FIELD(float, actor, STAMINA) <= 0.f) {
            advance_move(actor, POWER_END, 0);
        } else if (pivot && motion_ended(actor, frame, motion->end)) {
            face(actor, FIELD(uint16_t, actor, HEADING) + (move == POWER_LEFT ? 8192 : -8192));
            advance_move(actor, POWER_LOOP, 0);
        } else if (move == POWER_LOOP && !menu && stick(actor)) {
            int delta = (int16_t)(input_direction(actor) - FIELD(uint16_t, actor, HEADING));
            if (delta > 4096 || delta < -4096)
                advance_move(actor, delta > 0 ? POWER_LEFT : POWER_RIGHT, 0);
        } else if (move == POWER_START && frame >= motion->end - 1.f) {
            enum Input queued = ground.buffered;
            uint16_t direction = ground.direction;
            bool directed = ground.directed;
            advance_move(actor, POWER_LOOP, 0);
            ground.buffered = queued;
            ground.direction = direction;
            ground.directed = directed;
        }
        return;
    }
    if (move >= MID_FROM_LEAP && move <= HIGH_FROM_SWEEP) {
        if (frame >= motion->end) {
            /* The authored bridge ends inside the next thrust. Starting the
             * thrust at F0 repeats its windup and moves the weapon backward. */
            static const uint8_t continuation[] = {19, 14, 16, 12};
            enum Move thrust = move == MID_FROM_LEAP || move == MID_FROM_SWEEP ? MID : HIGH;
            if (!begin_move_at(actor, thrust, ground.count, 12, continuation[move - MID_FROM_LEAP]))
                finish_move(actor, 1, 0);
        }
        return;
    }
    if (move == TURN_SWEEP || move == RUN_GUARD) {
        if (motion_ended(actor, frame, motion->end)) {
            if (move == TURN_SWEEP) {
                if (!begin_move_at(actor, TURN_END, 0, 0, 60.f)) finish_move(actor, 1, 0);
            } else if (held & guard) finish_move(actor, 32, 1);
            else advance_move(actor, POKE_LOWER, 0);
        }
        return;
    }
    if (move == SHIELD_RUN) {
        if ((pressed & guard) && frame > 0.f) {
            advance_move(actor, RUN_GUARD, 0);
            return;
        }
        stamina(actor, -.25f * FIELD(float, actor, 28));
        if (FIELD(float, actor, STAMINA) <= 0.f) {
            advance_move(actor, SHIELD_STOP, 0);
            return;
        }
    }
    enum Input input = follow_input(move, menu ? 0 : held, pressed, guard, stick(actor));
    if ((move == SHIELD_RUN || move == SHIELD_STOP || move == SPIRAL_SECOND) &&
        (input == INPUT_MID || input == INPUT_HIGH) && stick(actor) &&
        dash_direction(actor, input_direction(actor)) == DASH_B) input = INPUT_REVERSE;
#ifdef LANCE_TEST
    if (input != WAIT) forge_log(1, "[route] move%u f%u input%u accept%u",
        move, (unsigned)frame, input, follow_window(move, input, frame, true));
#endif
    if (follow_window(move, input, frame, true)) remember_input(actor, input);
    if ((move == ANCHOR_THRUST || move == MID || move == HIGH) && !menu && stick(actor) &&
        (ground.buffered == INPUT_MID || ground.buffered == INPUT_HIGH)) {
        ground.direction = input_direction(actor);
        ground.directed = true;
    }
    if (follow_window(move, ground.buffered, frame, false) && follow_move(actor, ground.buffered)) return;
    if (move == LAND_THRUST && motion_ended(actor, frame, motion->end)) {
        if (!begin_move_at(actor, LAND_END, 1, 12, 54.f)) finish_move(actor, 1, 0);
        return;
    }
    // 4030 -> 4031 -> 4032. Never restart the guard raise after a poke.
    if (move == GUARD_POKE && motion_ended(actor, frame, motion->end)) {
        advance_move(actor, POKE_HOLD, 0);
        return;
    }
    if (move == POKE_HOLD) {
        if (ground.buffered == INPUT_GUARD_POKE) return;
        if (!(held & guard) && frame >= 26.f)
            begin_move(actor, POKE_LOWER, 0, 0);
        else if ((held & guard) && !menu && stick(actor) && frame >= 16.f)
            finish_move(actor, 32, 1);
        return;
    }
    unsigned guard_frame = guard_cancel_frame(move);
    unsigned walk_frame = walk_cancel_frame(move);
    if (guard_frame && frame >= guard_frame && !menu && (held & guard)) {
        clear_ground(actor);
        begin_guard(actor, 0);
    } else if (walk_frame && frame >= walk_frame && !menu && !(held & guard) && stick(actor)) {
        finish_move(actor, 2, 0);
    } else if (motion_ended(actor, frame, motion->end)) {
        if (move == SHIELD_RUN) advance_move(actor, SHIELD_STOP, 0);
        else finish_move(actor, held & guard ? 32 : !menu && stick(actor) ? 2 : 1, 0);
    }
}

static enum Move native_request_move(unsigned action)
{
    switch (action) {
    case 0: case 1: case 0x18: case 0x1a: case 0x5f: return MID;
    case 7: case 8: case 0x13: case 0x14: case 0x1b: return HIGH;
    case 0x10: return GUARD_POKE;
    case 0x16: case 0x27: return DASH_F;
    case 0x19: case 0x1c: case 0x1d: case 0x1e: return CHARGE;
    case 2: case 0x11: case 0x15: case 0x7a: case 0x7b: case 0x7c: return COUNTER;
    default: return NONE;
    }
}

static bool sky_skips_monster_push(Word actor)
{
    if (!ground_active(actor) || !preview_actor(actor) || !in_carrier(actor))
        return false;
    enum Move move = ground.move;
    return (move == SKY_UP || move == SKY_DOWN) &&
        FIELD(uint16_t, actor, MOTION) == 0x500 + ground_motions[move].slot;
}

static Word lance_monster_push(Word system, Word actor, Word monster, Word unused)
{
    if (sky_skips_monster_push(actor)) return 0;
    return native_monster_push(system, actor, monster, unused);
}

static Word lance_monster_air_push(Word system, Word actor, Word monster, Word unused)
{
    if (sky_skips_monster_push(actor)) return 0;
    return native_monster_air_push(system, actor, monster, unused);
}

static Word lance_art_request(Word actor)
{
    Word requested = native_art_request(actor);
    if (requested && arts_ready && preview_actor(actor) && !(FIELD(uint8_t, actor, DRAWN) & 1) &&
        !absolute_art(equipped_art(FIELD(Word, actor, ART_SELECTION)))) {
        /* The command scanner retries a selected slot even after the button edge. */
        FIELD(Word, actor, ART_SELECTION) = ART_NO_SELECTION;
        return 0;
    }
    return requested;
}

static bool guard_dash_active(Word actor)
{
    return ground_active(actor) && in_carrier(actor) && preview_actor(actor) &&
        ground.move >= DASH_F && ground.move <= DASH_B;
}

static bool try_dash_air_thrust(Word actor)
{
    if (dash_air_actor != actor || !preview_actor(actor) ||
        FIELD(uint8_t, actor, PHYSICS_MODE) != 2 || !(FIELD(uint8_t, actor, DRAWN) & 1) ||
        !(FIELD(uint16_t, actor, BUTTONS_PRESSED) & (HUNTER_X | HUNTER_A)) ||
        (FIELD(uint16_t, actor, BUTTONS_HELD) & HUNTER_ZL) || menu_owns_input()) return false;

    dash_air_actor = 0;
    if (ground_active(actor)) clear_ground(actor);
    native_action(actor, 16, LANCE_JUMP_THRUST, 0);
    return true;
}

// GU owns the charge hit events. Take over follow-ups only on the grounded
// finishing thrust (GU 112 / Rise 121), before GU starts its own bridge.
static bool charge_finish(Word actor)
{
    return landed(actor) && FIELD(uint16_t, actor, ACTION_GROUP) == 16 &&
        FIELD(uint16_t, actor, ACTION_NO) == 6 && FIELD(uint16_t, actor, MOTION) == 0x570;
}

static bool charge_step(Word actor);

static Word lance_action(Word actor, Word group, Word action, Word param)
{
    if ((group == 16 || group == 32) && !(param & 0x40) && !ground_active(actor) &&
        FIELD(uint16_t, actor, MOTION) == 0x566 && charge_step(actor)) return 0;
    if (group == 16 && !(param & 0x40) && charge_finish(actor) &&
        (action == 0x60 || action == 0x5f || native_request_move(action) != NONE)) return 0;
    /* An authored Skyward ascent leaves the floor under the ground carrier.
     * Keep the native fall request from replacing its ascent or descent. */
    bool fall = (group == 64 && action == 33 && param == 12) ||
        (group == 4 && action == 1 && !param);
    if (fall && ground_active(actor) && preview_actor(actor) && in_carrier(actor) &&
        ground.move >= SKY_UP && ground.move <= SKY_LAND) return 0;
    if (group == 16 && !(param & 0x40) && try_dash_air_thrust(actor)) return 0;
    if (group == 4 && guard_dash_active(actor)) dash_air_actor = actor;
    else if (group != 4 && dash_air_actor == actor) dash_air_actor = 0;
    if (!landed(actor)) return native_action(actor, group, action, param);
    if (arts_ready && group == 16 && (param & 0x40)) {
        unsigned slot = FIELD(Word, actor, ART_SELECTION);
        unsigned idx = art_index(equipped_art(slot));
        if (idx == 3 || action != lance_arts[idx].action) return 0;
        uint16_t direction = input_direction(actor);
        if (ground_active(actor)) {
            float frame = FIELD(float, actor, MOTION_FRAME);
            if (!art_window(slot, frame, false)) {
                if (art_window(slot, frame, true)) {
                    ground.art_slot = slot;
                    ground.art_direction = direction;
                }
                return 0;
            }
        }
        return begin_lance_art(actor, slot, direction) ? 1 : 0;
    }
    unsigned held = FIELD(uint16_t, actor, BUTTONS_HELD);
    unsigned pressed = FIELD(uint16_t, actor, BUTTONS_PRESSED);
    unsigned guard = guard_button();
    bool drawn = FIELD(uint8_t, actor, DRAWN) & 1;
    enum Move move = group == 16 ? native_request_move(action) : NONE;
    bool guard_request = group == 32 && action == 0;
    bool thrust_request = group == 16 && action == LANCE_DASH_ACTION;
    bool attack_request = move != NONE || thrust_request;
    if (ground_active(actor)) {
        /* Leave damage, status and ledge actions to the native dispatcher. */
        if (in_carrier(actor) && (attack_request || guard_request ||
            (group == 1 && (action == 0 || native_evade(action)))))
            return 0;
        clear_ground(actor);
    }

    if (!drawn || FIELD(uint16_t, actor, ACTION_GROUP) >= 64)
        return native_action(actor, group, action, param);
    if ((held & HUNTER_ZL) && (attack_request || guard_request)) return 0;
    if (menu_owns_input()) return native_action(actor, group, action, param);

    enum Input input = read_input(held, pressed, guard, stick(actor));
    if (attack_request || guard_request || (group == 2 && input == INPUT_TACKLE)) {
        if (input == INPUT_DASH) return native_action(actor, 16, LANCE_DASH_ACTION, 0);
        if (input == INPUT_SHIELD_RUN || (thrust_request && (held & guard)))
            move = SHIELD_RUN;
        else if (input == INPUT_STEP)
            move = DASH_F;
        else if (input == INPUT_TACKLE ||
            (move == MID && stick(actor) && (held & (HUNTER_ZR | HUNTER_X)) == (HUNTER_ZR | HUNTER_X)))
            move = TACKLE;
        else if (input == INPUT_GUARD_POKE)
            move = GUARD_POKE;
        else if (input == INPUT_COUNTER)
            move = COUNTER;
        // A held R can reach the guard request after the hop has consumed its edge.
        else if (guard_request && ((pressed & guard) ||
                 ((held & guard) && FIELD(uint16_t, actor, ACTION_GROUP) == 1)))
            return begin_guard(actor, param);
    }
    if (group == 1 && native_evade(action) && (pressed & HUNTER_B) &&
        FIELD(float, actor, STAMINA) > 0.f)
        move = hop_direction(actor, stick(actor), input_direction(actor), false);
    if (move == DASH_F || move == SHIELD_RUN || move == TACKLE) face(actor, input_direction(actor));
    if (move != NONE && begin_move(actor, move, move == MID || move == HIGH || move == CHARGE || is_hop(move), move == GUARD_POKE ? 12 : 6))
        return 0;
    return native_action(actor, group, action, param);
}

static Word walking_actor;

static bool walk_action(Word actor)
{
    return FIELD(uint16_t, actor, ACTION_GROUP) == 2 && FIELD(uint16_t, actor, ACTION_NO) == 0;
}

static bool custom_walk(Word actor)
{
    unsigned motion = FIELD(uint16_t, actor, MOTION);
    return walking_actor == actor && walk_action(actor) &&
        (motion == 0x500 + M_WALK_LOOP || motion == 0x500 + M_WALK_STOP);
}

static void set_walk_rate(Word actor)
{
    FIELD(float, actor, WALK_RATE_SCALE) = 1.f;
    FIELD(float, actor, MOTION_RATE) = 1.f;
    FIELD(float, actor, PLAYER_MOTION_RATE) = 1.f;
}

static void play_walk(Word actor, bool moving, uint16_t heading)
{
    // Enter the rising part of the stride directly, including after attack recovery.
    unsigned slot = moving ? M_WALK_LOOP : M_WALK_STOP;
    if (!play_lance_motion(actor, slot, moving ? 30.f : 0.f, 1.f, 10)) return;
    walking_actor = actor;
    face(actor, heading);
    set_walk_rate(actor);
}

static Word lance_movement(Word actor, Word b, Word c, Word d)
{
    if (!landed(actor) || !walk_action(actor) || !(FIELD(uint8_t, actor, DRAWN) & 1)) {
        if (walking_actor == actor) walking_actor = 0;
        return native_movement(actor, b, c, d);
    }

    uint16_t heading = FIELD(uint16_t, actor, HEADING);
    bool moving = !menu_owns_input() && stick(actor);
    uint16_t target = moving ? input_direction(actor) : heading;
    // GU delays X while it waits for X+A. A short tap can expire in that delay.
    if (moving && read_input(FIELD(uint16_t, actor, BUTTONS_HELD),
                             FIELD(uint16_t, actor, BUTTONS_PRESSED), guard_button(), true) == INPUT_TACKLE &&
        begin_move(actor, TACKLE, 0, 6)) {
        walking_actor = 0;
        face(actor, target);
        return 0;
    }
    if (!custom_walk(actor)) {
        walking_actor = 0;
        Word result = native_movement(actor, b, c, d);
        if (moving && walk_action(actor) && FIELD(uint16_t, actor, MOTION) == 0x504)
            play_walk(actor, true, heading);
        return result;
    }

    bool stopping = FIELD(uint16_t, actor, MOTION) == 0x500 + M_WALK_STOP;
    if (moving && !stopping) {
        // Follow the stride at the source pivot rates, easing into the target.
        int delta = (int16_t)(target - heading);
        int distance = delta < 0 ? -delta : delta;
        float rate = 65536.f / 64.f;
        if (distance > 16384) rate += (distance - 16384) * .0375f;
        if (distance < 3072) rate = 128.f + distance * (896.f / 3072.f);
        heading = limited_direction(heading, target, (int)(rate * FIELD(float, actor, 28)));
    }
    face(actor, heading);
    Word result = 0;
    if ((moving && !stopping) || FIELD(uint16_t, actor, BUTTONS_PRESSED) ||
        (FIELD(uint16_t, actor, BUTTONS_HELD) & guard_button())) {
        result = native_movement(actor, b, c, d);
        if (!custom_walk(actor)) return result;
        face(actor, heading);
    }

    set_walk_rate(actor);
    if (stopping && moving) {
        play_walk(actor, true, heading);
    } else if (stopping && motion_ended(actor, FIELD(float, actor, MOTION_FRAME), F_WALK_STOP)) {
        walking_actor = 0;
        native_action(actor, 1, 0, 0);
    } else if (!stopping && !moving) {
        play_walk(actor, false, heading);
    }
    return result;
}

static void lance_air(Word actor)
{
    if (try_dash_air_thrust(actor)) return;
    bool taking_off = dash_air_actor == actor && !FIELD(uint8_t, actor, PHYSICS_MODE);
    native_air(actor);
    if (taking_off && FIELD(uint16_t, actor, ACTION_GROUP) == 4) try_dash_air_thrust(actor);
}

// Stay inside the native charge so that the loop resumes without another windup.
static bool charge_step(Word actor)
{
    if (!landed(actor) || FIELD(uint16_t, actor, ACTION_GROUP) != 16 ||
        FIELD(uint16_t, actor, ACTION_NO) != LANCE_DASH_ACTION) return false;
    unsigned slot = FIELD(uint16_t, actor, MOTION) - 0x500u;
    if (slot == 102) {
        if (menu_owns_input()) return false;
        unsigned pressed = FIELD(uint16_t, actor, BUTTONS_PRESSED);
        if (pressed & guard_button()) return begin_move(actor, RUN_GUARD, 0, 12);
        if (pressed & (HUNTER_X | HUNTER_A)) {
            if (stick(actor) && dash_direction(actor, input_direction(actor)) == DASH_B)
                return follow_move(actor, INPUT_REVERSE);
            // GU raises byte 7 when the first full charge loop accelerates.
            if (FIELD(uint8_t, actor, 7)) return begin_move(actor, RUN_DOUBLE, 0, 12);
        }
        if (!stick(actor)) return false;
        if (!(pressed & HUNTER_B)) return false;
        enum Move dir = dash_direction(actor, input_direction(actor));
        if (dir == DASH_F) return false;
        unsigned next = dir == DASH_B ? M_RUN_TURN : dir == DASH_L ? M_RUN_LEFT : M_RUN_RIGHT;
        if (!play_lance_motion(actor, next, 0.f, 1.f, 10)) return false;
        FIELD(uint8_t, actor, HIT_ENABLE) = 0;
        return true;
    }
    if (slot != M_RUN_LEFT && slot != M_RUN_RIGHT && slot != M_RUN_TURN) return false;
    unsigned end = slot == M_RUN_TURN ? F_RUN_TURN : slot == M_RUN_LEFT ? F_RUN_LEFT : F_RUN_RIGHT;
    stamina(actor, -.25f * FIELD(float, actor, 28));
    if (FIELD(float, actor, STAMINA) <= 0.f) {
        native_action(actor, 16, 5, 0);
    } else if (motion_ended(actor, FIELD(float, actor, MOTION_FRAME), end)) {
        // MOT119 already carries the full turn in its pelvis. Transfer yaw only at the seam.
        if (slot == M_RUN_TURN) face(actor, FIELD(uint16_t, actor, HEADING) + 0x8000u);
        if (!play_lance_motion(actor, 102, 0.f, 1.f, 0)) native_action(actor, 16, 5, 0);
    }
    return true;
}

static Word lance_weapon(Word actor, Word b, Word c, Word d)
{
    if (charge_step(actor)) return 0;
    // GU 149 carries MOT 131. Keep the native aerial collision until touchdown.
    if (FIELD(uint16_t, actor, MOTION) == 0x595 && FIELD(float, actor, MOTION_FRAME) >= 12.f && landed(actor) &&
        FIELD(uint16_t, actor, ACTION_GROUP) == 16 && !ground_active(actor) &&
        begin_move_at(actor, LAND_THRUST, 1, 0, FIELD(float, actor, MOTION_FRAME))) return 0;
    static Word finishing_actor;
    static enum Input queued;
    if (charge_finish(actor)) {
        float frame = FIELD(float, actor, MOTION_FRAME);
        if (actor != finishing_actor || frame < 32.f) queued = WAIT;
        finishing_actor = actor;
        if (!menu_owns_input()) {
            unsigned guard = guard_button();
            enum Input input = read_input(FIELD(uint16_t, actor, BUTTONS_HELD),
                                          FIELD(uint16_t, actor, BUTTONS_PRESSED), guard, stick(actor));
            // FSM 4060: upper thrust has 40 frames of lead, the other routes 30.
            if (input == INPUT_HIGH || input == INPUT_MID || input == INPUT_COUNTER ||
                input == INPUT_STEP || input == INPUT_TACKLE || input == INPUT_EVADE || input == INPUT_SWEEP) {
                if (frame >= (input == INPUT_HIGH ? 32.f : 42.f)) queued = input;
            }
            if (frame >= 72.f && queued != WAIT) {
                enum Input next = queued;
                queued = WAIT;
                ground.count = 0;
                remember_input(actor, next);
                if (follow_move(actor, next)) return 0;
            }
        } else queued = WAIT;
    } else if (actor == finishing_actor) {
        finishing_actor = 0;
        queued = WAIT;
    }
    if (ground_active(actor)) {
        bool sky = ground.move >= SKY_UP && ground.move <= SKY_LAND;
        if ((landed(actor) || (sky && preview_actor(actor))) && in_carrier(actor) &&
            FIELD(uint16_t, actor, MOTION) == 0x500 + ground_motions[ground.move].slot) {
            update_ground(actor);
            return 0;
        }
        /* Physics can leave the floor before GU dispatches its air action. */
        if (FIELD(uint8_t, actor, PHYSICS_MODE) == 2 && guard_dash_active(actor))
            dash_air_actor = actor;
        clear_ground(actor);
    }
    if (try_dash_air_thrust(actor)) return 0;
    return native_weapon(actor, b, c, d);
}

static Word lance_guard(Word actor, Word b, Word c, Word d)
{
    if (landed(actor) && !menu_owns_input()) {
        unsigned held = FIELD(uint16_t, actor, BUTTONS_HELD);
        unsigned pressed = FIELD(uint16_t, actor, BUTTONS_PRESSED);
        unsigned action = FIELD(uint16_t, actor, ACTION_NO);
        if ((held & guard_button()) && (pressed & HUNTER_B) && action >= 2 && action <= 4 &&
            begin_move(actor, POWER_START, 0, 6)) return 0;
        if (action <= 1) {
            enum Input input = read_input(held, pressed, guard_button(), stick(actor));
            if (input == INPUT_GUARD_POKE && begin_move(actor, GUARD_POKE, 0, 12)) return 0;
            if (input == INPUT_STEP || input == INPUT_TACKLE || input == INPUT_SHIELD_RUN) {
                face(actor, input_direction(actor));
                enum Move move = input == INPUT_STEP ? DASH_F : input == INPUT_TACKLE ? TACKLE : SHIELD_RUN;
                if (begin_move(actor, move, 0, 6)) return 0;
            }
        }
    }
    return native_guard(actor, b, c, d);
}

static bool power_guard(enum Move move)
{
    return move == POWER_START || move == POWER_LOOP || move == POWER_LEFT || move == POWER_RIGHT;
}

static Word lance_guard_angle(Word actor, Word incoming, Word c, Word d)
{
    if (!landed(actor) || !(FIELD(Word, actor, ACTION_FLAGS) & GUARD_FLAG))
        return native_guard_angle(actor, incoming, c, d);
    uint16_t facing = FIELD(uint16_t, actor, TARGET_HEADING);
    int delta = (int16_t)(incoming - facing);
    if (delta < 0) delta = -delta;
    // GU already checks +/-110 degrees. A front-facing retry re-enters here at delta zero.
    if (delta <= 20025) return 0;
    if (delta > (int)GUARD_HALF_ARC && !(ground_active(actor) && in_carrier(actor) && power_guard(ground.move)))
        return 0;
    // Keep GU's unblockable flags, Guard Up, stamina and action checks.
    return call(0x2f2ba0, actor, facing, 0, 0);
}

static Word lance_guard_power(Word actor, Word b, Word c, Word d)
{
    Word power = native_guard_power(actor, b, c, d);
    if (!ground_active(actor) || !landed(actor) || !in_carrier(actor) ||
        !(FIELD(Word, actor, ACTION_FLAGS) & GUARD_FLAG)) return power;
    enum Move move = ground.move;
    if (move == JUST) {
        float frame = FIELD(float, actor, MOTION_FRAME);
        if (frame < GUARD_OPENING) return 1;
        if (frame < GUARD_HOLD_FRAME && power >= GUARD_MEDIUM && power < GUARD_HEAVY)
            return GUARD_HEAVY;
    }
    if (move == ANCHOR || move == ANCHOR_HOLD) return 1;
    if (((move >= DASH_F && move <= DASH_B) || move == TACKLE || move == SHIELD_RUN) &&
        power >= GUARD_MEDIUM && power < GUARD_HEAVY) return GUARD_MEDIUM - 1;
    return power;
}

static Word lance_camera_shake(Word actor, Word preset, Word flags)
{
    /* GU's Lance guard callback requests preset 15. Only remap that request during our moves. */
    if (actor == guard_shake_actor && preset == 15) {
        if (ground.move == TACKLE) return 0;
        preset = LANCE_LIGHT_SHAKE;
    }
    return native_camera_shake(actor, preset, flags);
}

static Word lance_guard_contact(Word actor, Word kind, Word hit, Word damage)
{
    guard_shake_actor = actor;
    Word result = native_contact(actor, kind, hit, damage);
    guard_shake_actor = 0;
    return result;
}

static Word lance_contact(Word actor, Word kind, Word hit, Word damage)
{
    if (!ground_active(actor) || !landed(actor) || !in_carrier(actor) || kind > 2)
        return native_contact(actor, kind, hit, damage);
    enum Move move = ground.move;
    if (move == ANCHOR || move == ANCHOR_HOLD) {
        // GU proxy for attack strength, before Guard skill reduction.
        unsigned raw = FIELD(uint8_t, hit, 3);
        Word result = native_contact(actor, 0, hit, damage);
        anchor_buff_actor = actor;
        kind = raw < GUARD_MEDIUM ? 0 : raw < GUARD_HEAVY ? 1 : 2;
        anchor_color = kind;
        if (FIELD(float, actor, ENRAGED_TIME) > 0.f && FIELD(uint8_t, actor, ENRAGED_COLOR) != kind) {
            // Let GU retire the previous color before applying the new one.
            FIELD(float, actor, ENRAGED_TIME) = 0.f;
            anchor_restart_ticks = 2;
        } else {
            FIELD(uint8_t, actor, ENRAGED_COLOR) = kind;
            FIELD(float, actor, ENRAGED_TIME) = 1800.f;
        }
        uint16_t direction = input_direction(actor);
        advance_move(actor, ANCHOR_THRUST, 1);
        ground.turn_target = direction;
        return result;
    }
    if (move == SPIRAL && FIELD(float, actor, MOTION_FRAME) < ground_motions[SPIRAL].guard_end) {
        if (kind) return lance_guard_contact(actor, kind, hit, damage);
        Word result = lance_guard_contact(actor, 0, hit, damage);
        art_buff_actor = actor;
        spiral_buff_left = 600.f;
        return result;
    }
    if (move == JUST && FIELD(float, actor, MOTION_FRAME) < GUARD_OPENING) {
        Word result = native_contact(actor, 0, hit, damage);
        pending_flash_actor = actor;
        pending_flash_mode = FX_GUARD;
        advance_move(actor, JUST_HIT, 0);
        return result;
    }
    if (move == COUNTER && FIELD(float, actor, MOTION_FRAME) < ground_motions[COUNTER].guard_end) {
        Word result = lance_guard_contact(actor, 0, hit, damage);
        ground.blocked = true;
        return result;
    }
    if (power_guard(move)) return lance_guard_contact(actor, 0, hit, damage);
    return lance_guard_contact(actor, kind, hit, damage);
}

static float __attribute__((pcs("aapcs-vfp"))) enraged_multiplier(Word actor)
{
    if (actor == anchor_buff_actor && preview_actor(actor) &&
        (anchor_restart_ticks || FIELD(float, actor, ENRAGED_TIME) > 0.f)) {
        static const float multipliers[] = {1.10f, 1.15f, 1.20f};
        return multipliers[anchor_color];
    }
    return native_enraged_multiplier(actor);
}

static Word lance_art_active(Word actor, Word id, Word c, Word d)
{
    if (id == ART_ANCHOR && hud_art_record == FIELD(Word, actor, EQUIP_RECORD) + 4)
        return 0;
    return native_art_active(actor, id, c, d);
}

static bool install_ground(void)
{
    const struct { Word slot, function; void *detour; void **original; } hooks[] = {
        {0x2f8, 0x2ab670, lance_action, (void **)&native_action},
        {0x31c, 0x2e5810, lance_movement, (void **)&native_movement},
        {0x320, 0x2b8178, lance_weapon, (void **)&native_weapon},
        {0x328, 0x2c4eec, lance_guard, (void **)&native_guard},
        {0x33c, 0x2c8110, lance_air, (void **)&native_air},
        {0x584, 0x2f4a24, lance_guard_angle, (void **)&native_guard_angle},
        {0x588, 0x2f4a2c, lance_guard_power, (void **)&native_guard_power},
        {0x590, 0x117dc84, lance_contact, (void **)&native_contact},
        {0x630, 0x2a8b34, lance_art_request, (void **)&native_art_request},
        {0x198, 0x117e134, lance_art_active, (void **)&native_art_active},
        {0x200, 0x117e2e8, enraged_multiplier, (void **)&native_enraged_multiplier},
        {0x1fc, 0x26893c, lance_sharpness, (void **)&native_lance_sharpness},
    };
    Word vtable = base + LANCE_VTABLE;
    for (unsigned i = 0; i < sizeof(hooks) / sizeof(*hooks); ++i) {
        Word address = FIELD(Word, vtable, hooks[i].slot);
        if (address != base + hooks[i].function) {
            forge_log(3, "[rise-lance] unsupported ground callback %x", hooks[i].slot);
            return false;
        }
        *hooks[i].original = (void *)(uintptr_t)address;
    }
    for (unsigned i = 0; i < sizeof(hooks) / sizeof(*hooks); ++i) {
        Word address = vtable + hooks[i].slot;
        lance_patches[i] = forge_patch_create((void *)(uintptr_t)address, &hooks[i].detour, 4, 0);
        if (lance_patches[i].address) forge_patch_enable(&lance_patches[i]);
        if (FIELD(Word, address, 0) == (Word)(uintptr_t)hooks[i].detour) continue;
        for (unsigned n = 0; n <= i; ++n) {
            if (!lance_patches[n].address) continue;
            forge_patch_disable(&lance_patches[n]);
            forge_patch_destroy(&lance_patches[n]);
        }
        forge_log(3, "[rise-lance] could not install ground callback %x", hooks[i].slot);
        return false;
    }
    Word enemy_hit = base + 0x170968;
    Word first = FIELD(Word, enemy_hit, 0), second = FIELD(Word, enemy_hit, 4);
    if ((first == 0xe92d41f0 && second == 0xe24dd010) || (first == 0xe51ff004 && second))
        forge_hook_create((void *)(uintptr_t)enemy_hit, (void *)capture_leap_contact, (void **)&native_enemy_hit);
    if (!native_enemy_hit) forge_log(3, "[rise-lance] could not attach Leaping Thrust contact");
    /* sHitPush resolves these player/monster pairs in separate passes.
     * The attack, terrain and player/player collision queries are independent. */
    const struct { Word offset; Call replacement; Call *original; } push_hooks[] = {
        {0x17cf40, lance_monster_push, &native_monster_push},
        {0x17ea00, lance_monster_air_push, &native_monster_air_push},
    };
    for (unsigned i = 0; i < sizeof(push_hooks) / sizeof(*push_hooks); ++i) {
        Word target = base + push_hooks[i].offset;
        first = FIELD(Word, target, 0);
        second = FIELD(Word, target, 4);
        if ((first == 0xe92d4ff0 && second == 0xe28db01c) ||
            (first == 0xe51ff004 && second))
            forge_hook_create((void *)(uintptr_t)target, (void *)push_hooks[i].replacement,
                              (void **)push_hooks[i].original);
        if (!*push_hooks[i].original)
            forge_log(3, "[rise-lance] could not attach monster push callback %x", push_hooks[i].offset);
    }
    Word camera_shake = base + 0x2a063c;
    first = FIELD(Word, camera_shake, 0);
    second = FIELD(Word, camera_shake, 4);
    if ((first == 0xe92d4070 && second == 0xe24dd008) || (first == 0xe51ff004 && second))
        forge_hook_create((void *)(uintptr_t)camera_shake, (void *)lance_camera_shake, (void **)&native_camera_shake);
    if (!native_camera_shake) forge_log(3, "[rise-lance] could not attach guard camera shake");
    forge_log(1, "[rise-lance] Sunbreak ground action routes ready");
    return true;
}
