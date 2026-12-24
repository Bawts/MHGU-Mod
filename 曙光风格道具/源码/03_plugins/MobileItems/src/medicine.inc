/* Keep the native selected item, effect dispatch, inventory and healing cap. */
enum {
    MEDICINE_ITEM = 0x2520, MEDICINE_START = 85, MEDICINE_FINISH = 87,
    MEDICINE_RAISE_MOTION = 0x206, MEDICINE_USE_MOTION = 0x207,
    MEDICINE_MAX_HP = 0x13d8, MEDICINE_HP = 0x13d6,
    MEDICINE_ANTIDOTE = 13, MEDICINE_DASH_JUICE = 15, MEDICINE_ENERGY_DRINK = 30,
    POISON_REMAINING_TICKS = 0x288c,
    FIREBLIGHT_REMAINING = 0x28ec, BLEEDING_LEVEL = 0x29b8,
    HUNTER_TERRAIN_STATUS = 0x2770, BURNING_TERRAIN = 0x40000000,
    HUNTER_ITEM_STATUS = 0x2514, BLEEDING_DAMAGE_BLOCKED = 0x200,
    MEDICINE_HERBAL = 27, MEDICINE_MAX_POTION = 28, MEDICINE_ANCIENT = 29, MEDICINE_SUPPLY_MAX = 1724,
    MEDICINE_MIGHT_SEED = 303, MEDICINE_ADAMANT_SEED = 304, MEDICINE_NULBERRY = 305,
    SLEEP_BUILDUP = 0x28a4, SLEEP_MOVABLE_TIMER = 0x28a8,
    SPRINKLE_USE_FRAME = 100, SPRINKLE_ROLL_OPEN = 10, SPRINKLE_ROLL_CLOSE = 60,
    SPRINKLE_ROLL_RECOVERY = 102, SPRINKLE_DRAW_OPEN = 40,
    HEAL_FRAME_COUNT = 182, HEAL_FULL_HP_FRAME = 120, DRINK_MEDIUM_FALL = 60,
};

static Call native_medicine_effect, native_medicine_delta;
static Call native_before_ground_collision;
#ifndef RISE_ITEMS_STANDALONE
static Call native_terrain_action;
#endif
typedef Word (*MedicineCall5)(Word, Word, Word, Word, Word);
typedef void (__attribute__((pcs("aapcs-vfp"))) *AdjustStamina)(Word, Word, float);
static AdjustStamina native_adjust_stamina;
static MedicineCall5 native_medicine_finish, native_powder_share;
static Call native_powder_hunter_check, native_buddy_lookup;
static Word powder_source;
static bool medicine_ready, single_drink_ready;
static Word medicine_effect_actor;
static Word drowsy_actor;
static unsigned drowsy_area;
static Word medicine_simulated_actor;
#include "medicine_items.inc"

static struct {
    Word actor;
    unsigned item, area, gradual, applied;
    const struct MedicineDose *dose;
    Word finish_args[4], draw_buffer, pending_wire;
    float elapsed, recovery_end;
    float rate, raise_elapsed, fall_elapsed, land_frame, preend_start;
    bool seed_pose_logged, settled, finish_pending, exhausted, drink_pose, roll_buffered;
    bool in_fall, landed_moving;
    bool effect_pending, sip_started, unneeded, drowsy_drink, menu_was_open;
} medicine;

#include "native_items.h"
static struct {
    Word actor;
    unsigned area, item;
} mobile;
static bool item_menu_was_open;

static bool native_item_active(Word actor)
{
    return actor && actor == mobile.actor && actor == local_hunter &&
        FIELD(uint8_t, actor, ROLL_AREA) == mobile.area &&
        FIELD(uint8_t, actor, PHYSICS_MODE) == 0 &&
        FIELD(uint16_t, actor, ACTION_GROUP) == 1 &&
        FIELD(uint16_t, actor, MEDICINE_ITEM) == mobile.item &&
        mobile_native_item(FIELD(uint16_t, actor, ACTION_NO), mobile.item);
}

#include "medicine_pose.inc"

static bool drink_has_skeleton(Word actor)
{
#ifdef RISE_ITEMS_STANDALONE
    return drink_body_mask(actor) &&
        FIELD(Word, actor, FIELD_SKELETON_CACHE);
#else
    const unsigned pose_slot = DRINK_POSE_SLOT;
    return contains_motion_set(actor, &pose_slot, 1);
#endif
}

static void (*native_trap_start)(Word);
static Word (*native_trap_set)(Word, Word);
static Word (*native_trap_update)(Word);
static Word fast_trap;

// GU normally waits for motion 2010 frame 190. Use the Sunbreak clock
// instead, but submit exactly GU's local 79 -> 80 transition and flags.
static void trap_start(Word actor)
{
    if (!FIELD(uint8_t, actor, 5)) {
        native_trap_start(actor);
        if (actor != local_hunter) return;
        trap_pose.actor = 0;
        unsigned item = FIELD(uint16_t, actor, MEDICINE_ITEM);
        if (!native_trap_set || !native_trap_update || !combat_active(actor) ||
            !drink_has_skeleton(actor) || !is_action(actor, 1, 79) ||
            FIELD(uint8_t, actor, PHYSICS_MODE) || FIELD(uint8_t, actor, 0x2b20) ||
            (item != 83 && item != 84 && item != 1721 && item != 1727)) return;
        trap_pose.actor = actor;
        trap_pose.area = FIELD(uint8_t, actor, ROLL_AREA);
        trap_pose.item = item;
        trap_pose.frame = 0.f;
        if (FIELD(float, actor, 0x14b0) == 2.f) FIELD(float, actor, 0x14b0) = 1.f;
        return;
    }
    if (!owns_trap_pose(actor) || FIELD(uint8_t, actor, 5) != 1) {
        native_trap_start(actor);
        return;
    }
    trap_pose.frame += FIELD(float, actor, 0x1c);
    if (trap_pose.frame >= 84.f) {
        call(0x2831e0, actor, 1, 80, 12);
        if (!is_action(actor, 1, 80)) trap_pose.actor = 0;
    }
}

static Word trap_set(Word actor, Word mode)
{
    if (mode || !owns_trap_pose(actor) || !is_action(actor, 1, 80))
        return native_trap_set(actor, mode);
    if (!FIELD(uint8_t, actor, 5)) {
        // Native entry creates the item and charges inventory once. Both
        // native phases set the motion multiplier to 2 for Speed Setup.
        Word result = native_trap_set(actor, mode);
        bool fast = FIELD(float, actor, 0x14b0) == 2.f;
        if (fast) FIELD(float, actor, 0x14b0) = 1.f;
        fast_trap = fast ? FIELD(Word, actor, 12968) : 0;
        forge_log(1, "[mobile-items] trap=%u frame=%.1f fast=%u spawned=%u",
            trap_pose.item, (double)trap_pose.frame, fast, FIELD(Word, actor, 12968) != 0);
        return result;
    }
    trap_pose.frame += FIELD(float, actor, 0x1c);
    if (trap_pose.frame < DRINK_PUT_TRAP_END) return 0;
    trap_pose.actor = 0;
    return native_medicine_finish(actor, 0, 10, 0, 0);
}

static Word trap_update(Word object)
{
    if (object == fast_trap && object) {
        unsigned phase = FIELD(uint8_t, object, 4);
        if (!local_hunter || FIELD(Word, local_hunter, 12968) != object || phase >= 3)
            fast_trap = 0;
        else if (phase == 1 || phase == 2)
            // GU adds one step itself. Never accelerate the active lifetime.
            FIELD(float, object, 4984) += FIELD(float, object, 0x1c);
    }
    return native_trap_update(object);
}

static bool owns_drink(Word actor)
{
    return actor && actor == medicine.actor && FIELD(uint8_t, actor, ROLL_AREA) == medicine.area &&
        (is_action(actor, 1, MEDICINE_START) || is_action(actor, 1, MEDICINE_FINISH));
}

typedef Word (*MedicineSound)(Word, Word, Word, Word, Word, Word, Word);
static MedicineSound native_medicine_sound;

static Word queue_medicine_sound(Word manager, Word owner, Word request, Word attachment,
    Word argument, Word pool, Word bank)
{
    /* GU's raise-bottle motion also plays pl_nomu when borrowed for pills or powders.
       The heal chime and equipment sounds have independent requests. */
    if (request == 0x19 && pool == 0 && bank == (Word)-1 && attachment == 3 &&
        (Word)(uintptr_t)__builtin_return_address(0) == base + 0x4d8004 &&
        owns_drink(owner) && medicine.drink_pose) {
        unsigned motion = FIELD(uint16_t, owner, MAIN_MOTION);
        if (motion == MEDICINE_RAISE_MOTION || (medicine.dose->sprinkle && motion == MEDICINE_USE_MOTION))
            return manager;
    }
    return native_medicine_sound(manager, owner, request, attachment, argument, pool, bank);
}

static bool medicine_wire_window(Word actor, float anticipation)
{
    if (!owns_drink(actor) || medicine.drowsy_drink || medicine.menu_was_open || scroll_menu_open() ||
        FIELD(uint8_t, actor, PHYSICS_MODE) != 0 ||
        forge_graphics_isMenuOpen())
        return false;
    if (medicine.dose->take || medicine.dose->sprinkle) return medicine.unneeded || medicine.sip_started;
    return medicine.dose->single_drink && (medicine.unneeded || is_action(actor, 1, MEDICINE_FINISH) ||
        (FIELD(uint16_t, actor, MAIN_MOTION) == MEDICINE_RAISE_MOTION &&
         medicine.raise_elapsed >= 44.f - anticipation));
}

static void reserve_medicine_wire(unsigned kind)
{
    medicine.pending_wire = kind + 1;
}

static bool hunter_drowsy(Word actor)
{
    return actor && (is_action(actor, 64, 27) || is_action(actor, 64, 28));
}

static bool great_life_powder(unsigned item)
{
    return item == 32 || item == 1726;
}

static bool powder_in_range(Word target, bool buddy)
{
    /* Both donor receivers compare horizontal distance against 100 world
       units. Only the buddy receiver includes the boundary itself. */
    float dx = FIELD(float, target, 0x40) - FIELD(float, powder_source, 0x40);
    float dz = FIELD(float, target, 0x48) - FIELD(float, powder_source, 0x48);
    float squared = dx * dx + dz * dz;
    return buddy ? squared <= 10000.f * 10000.f : squared < 10000.f * 10000.f;
}

static Word powder_hunter_check(Word target, Word b, Word c, Word d)
{
    if (powder_source && (Word)(uintptr_t)__builtin_return_address(0) == base + 0x277cc8)
        return target && powder_in_range(target, false);
    return native_powder_hunter_check(target, b, c, d);
}

static Word powder_buddy_lookup(Word manager, Word slot, Word c, Word d)
{
    Word caller = (Word)(uintptr_t)__builtin_return_address(0) - base;
    Word buddy = native_buddy_lookup(manager, slot, c, d);
    if (powder_source && buddy && (caller == 0x277e9c || caller == 0x2780fc ||
            caller == 0x27818c || caller == 0x27821c) && !powder_in_range(buddy, true)) return 0;
    return buddy;
}

static Word share_life_powder(Word manager, Word effect, Word amount, Word source, Word scope)
{
    Word previous = powder_source;
    powder_source = 0;
    if (source && source == medicine_effect_actor && effect == 10 && scope == 16 && medicine.dose->sprinkle) {
        if (native_powder_hunter_check && native_buddy_lookup) {
            /* Enable the native per-recipient predicate before both healing
               and feedback. GU still owns area, authority and dispatch. */
            scope |= 0x1000;
            powder_source = source;
        }
    }
    Word result = native_powder_share(manager, effect, amount, source, scope);
    powder_source = previous;
    return result;
}

/* Split only the local dose after GU has applied skills and integer rounding.
   The stock item dispatcher still controls caps, wide range and consumption. */
static Word apply_medicine_delta(Word actor, Word amount, Word c, Word d)
{
    if (actor && actor == medicine_effect_actor && (int32_t)amount > 0 &&
        medicine.dose->gradual && !medicine.gradual) {
        unsigned first = medicine.item == 10 || medicine.item == 1717 ?
            (amount * 2 + 2) / 5 : (amount + 1) / 2;
        if (!first) first = 1;
        medicine.gradual = amount - first;
        forge_log(1, "[mobile-items] GU item=%u total=%u first=%u gradual=%u",
            medicine.item, amount, first, medicine.gradual);
        amount = first;
    }
    return native_medicine_delta(actor, amount, c, d);
}

static Word apply_medicine_effect(Word actor, Word b, Word c, Word d)
{
    unsigned item = FIELD(uint16_t, actor, MEDICINE_ITEM);
    if ((item == MEDICINE_MIGHT_SEED || item == MEDICINE_ADAMANT_SEED) && actor == local_hunter)
        forge_log(1, "[mobile-items] seed=%u takeover=%u motion=%u", item,
            owns_drink(actor) && medicine.item == item && medicine.drink_pose, FIELD(uint16_t, actor, MAIN_MOTION));
    if (!medicine_ready || !owns_drink(actor) || medicine.item != item)
        return native_medicine_effect(actor, b, c, d);
    if (medicine.unneeded) return 0;
    if (medicine.dose->take || medicine.dose->sprinkle) return 0;
    if (medicine.dose->single_drink) {
        /* GU normally binds the sip from inside the effect dispatcher. Start
           that motion now so replay can defer the inventory and buff together. */
        if (is_action(actor, 1, MEDICINE_FINISH) && FIELD(uint16_t, actor, MAIN_MOTION) != MEDICINE_USE_MOTION) {
            call(0x2fd3dc, actor, 0, 0, 0);
            if (FIELD(uint16_t, actor, MAIN_MOTION) != MEDICINE_USE_MOTION) {
                medicine.actor = 0;
                return native_medicine_effect(actor, b, c, d);
            }
        }
        if (!medicine.settled) medicine.effect_pending = true;
        return 0;
    }
    if (!is_action(actor, 1, MEDICINE_FINISH)) return native_medicine_effect(actor, b, c, d);
    if (medicine.settled) return 0;
    medicine.settled = true;  // dispatch once even if the heal is capped
    medicine_effect_actor = actor;
    Word result = native_medicine_effect(actor, b, c, d);
    medicine_effect_actor = 0;
    if (!medicine.gradual) medicine.recovery_end = 0.f;
    return result;
}

static void apply_gradual_recovery(Word actor, bool take)
{
    float progress = medicine.elapsed / (take ? 66.f : HEAL_FRAME_COUNT);
    unsigned wanted = progress >= 1.f ? medicine.gradual : (unsigned)(medicine.gradual * progress);
    if (wanted > medicine.applied && medicine.preend_start < 0.f) {
        native_medicine_delta(actor, wanted - medicine.applied, 0, 0);
        medicine.applied = wanted;
    }
}

static bool medicine_complete(Word actor)
{
    return medicine.applied >= medicine.gradual ||
        (medicine.elapsed >= HEAL_FULL_HP_FRAME &&
         FIELD(int16_t, actor, MEDICINE_HP) >= FIELD(int16_t, actor, MEDICINE_MAX_HP));
}

static bool medicine_can_finish(Word actor)
{
    if (medicine.dose->sprinkle)
        return !medicine.in_fall && medicine.raise_elapsed >= DRINK_SPRINKLE_END;
    if (medicine.dose->take)
        return !medicine.in_fall && (medicine.unneeded ? medicine.raise_elapsed >= DRINK_TAKE_UNUSED_END :
            medicine.sip_started && medicine.elapsed >= DRINK_TAKE_FINISH_END);
    if (medicine.unneeded) return !medicine.in_fall && medicine.raise_elapsed >= DRINK_UNUSED_END;
    if (medicine.drink_pose)
        return !medicine.in_fall && medicine.recovery_end >= 0.f &&
            medicine.elapsed - medicine.recovery_end >= DRINK_PUT_AWAY_END;
    return medicine_complete(actor);
}

static bool drink_dash_held(void);

static Word finish_medicine(Word actor, Word b, Word c, Word d, Word e)
{
    if (medicine_ready && owns_drink(actor) &&
        (medicine.settled || medicine.dose->single_drink || medicine.dose->take || medicine.dose->sprinkle) &&
        (medicine.unneeded || is_action(actor, 1, MEDICINE_FINISH)) &&
        !medicine_can_finish(actor)) {
        medicine.finish_args[0] = b;
        medicine.finish_args[1] = c;
        medicine.finish_args[2] = d;
        medicine.finish_args[3] = e;
        medicine.finish_pending = true;
        return 0;
    }
    bool drinking = owns_drink(actor);
    Word result = native_medicine_finish(actor, b, c, d, e);
    if (drinking) leave_drink_gait(actor, drink_dash_held());
    return result;
}

static bool moving_item_on_ground(Word actor)
{
    return medicine_ready && (owns_drink(actor) || native_item_active(actor)) &&
        FIELD(uint8_t, actor, PHYSICS_MODE) == 0 && !forge_graphics_isMenuOpen();
}

#ifndef RISE_ITEMS_STANDALONE
static Word terrain_drop_action(Word actor, Word group, Word action, Word flags)
{
    /* The floor callback has already set air physics. Keep the item action
       only for this native terrain departure, leaving hit reactions intact. */
    if ((Word)(uintptr_t)__builtin_return_address(0) == base + 0x2e8764 &&
        group == 4 && action == LEDGE_NATIVE_DROP &&
        FIELD(uint8_t, actor, PHYSICS_MODE) == 2) {
#ifndef RISE_LS_ITEMS
        if (keep_attack_on_small_drop(actor)) return 0;
#endif
        if (!owns_drink(actor) || !medicine.drink_pose)
            return native_terrain_action(actor, group, action, flags);
        if (medicine.in_fall) return 0;
        medicine.in_fall = true;
        medicine.fall_elapsed = 0.f;
        medicine.land_frame = -1.f;
        /* Native 4:1 normally initializes this impulse on entry. */
        hopper_impulse(actor, -10.22f, 4.f, -.22727273f);
        FIELD(uint8_t, actor, JUMP_FLAG) = 0;
        forge_log(1, "[mobile-items] potion %u retained through terrain drop", medicine.item);
        return 0;
    }
    return native_terrain_action(actor, group, action, flags);
}

static void update_drink_terrain(Word actor, float step)
{
    if (medicine.in_fall) {
        medicine.fall_elapsed += step;
        if (FIELD(uint8_t, actor, PHYSICS_MODE) == 2) {
            if (!hopper_grounded(actor)) return;
            FIELD(float, actor, POSITION_Y) = FIELD(float, actor, FLOOR_Y);
        }
        stop_air_motion(actor);
        medicine.in_fall = false;
        medicine.landed_moving = FIELD(uint16_t, actor, STICK_MAGNITUDE) >= 50;
        medicine.land_frame = 0.f;
        forge_log(1, "[mobile-items] potion %u ground contact after %.1f frames",
            medicine.item, (double)medicine.fall_elapsed);
    } else if (medicine.land_frame >= 0.f) {
        medicine.land_frame += step;
        if (medicine.land_frame >= drink_landing_duration()) medicine.land_frame = -1.f;
    }
}

#endif

static bool drink_dash_held(void)
{
    return field_sprint_held();
}

#if !defined(RISE_LS_ITEMS) && !defined(RISE_ITEMS_STANDALONE)
static bool wall_loop_active(Word actor);
#endif
static void __attribute__((pcs("aapcs-vfp"))) drink_stamina(Word actor, Word kind, float amount)
{
#ifndef RISE_ITEMS_STANDALONE
    if (amount > 0.f && (Word)(uintptr_t)__builtin_return_address(0) == base + 0x29de64 &&
        wall_loop_active(actor)) return;
#endif
    /* Suppress only the native passive recovery call for the active drink. */
    if ((Word)(uintptr_t)__builtin_return_address(0) == base + 0x29de64 && amount > 0.f &&
        moving_item_on_ground(actor)) {
        if (drink_gaits[drink_gait.gait].stamina_ticks) return;
    }
    native_adjust_stamina(actor, kind, amount);
}

static void start_item_stride(Word actor, unsigned area, bool run)
{
    stride_blend_logged = false;
    seed_drink_gait(actor, area, run, stride_sampled ? last_stride : 0);
    if (!(drink_gait.entry_time > 0.f) || !stride_sampled) return;
    for (unsigned j = 0; j < DRINK_SLOT_COUNT; ++j)
        for (unsigned usage = 0; usage < 2; ++usage)
            for (unsigned axis = 0; axis < 4; ++axis)
                drink_boundary.pose[j][usage][axis] = last_stride[j][usage][axis];
    drink_boundary.actor = actor;
    drink_boundary.area = area;
    drink_boundary.bank = field_actor_bank(actor);
    drink_boundary.drinking = true;
    drink_boundary.has_sample = false;
    drink_boundary.age = 0.f;
}

// GU may select the item before collision or later in the same simulation tick.
// Capture the field stride before update_medicine discards the previous sample.
static void enter_native_item(Word actor)
{
    if (native_item_active(actor)) return;
    mobile.actor = 0;
    if (!actor || !medicine_ready || !drink_pose_ready || !native_before_ground_collision ||
        FIELD(uint8_t, actor, PHYSICS_MODE) || FIELD(uint16_t, actor, ACTION_GROUP) != 1 ||
        FIELD(uint16_t, actor, STICK_MAGNITUDE) < FIELD_STICK_MIN) return;
    unsigned id = FIELD(uint16_t, actor, MEDICINE_ITEM);
    if (!mobile_native_item(FIELD(uint16_t, actor, ACTION_NO), id) || !drink_has_skeleton(actor)) return;
    mobile.actor = actor;
    mobile.area = FIELD(uint8_t, actor, ROLL_AREA);
    mobile.item = id;
    medicine.actor = 0;
    medicine.exhausted = FIELD(float, actor, ROLL_STAMINA) <= 0.f;
    reset_drink_gait(actor);
    start_item_stride(actor, mobile.area, drink_dash_held() && !medicine.exhausted);
    forge_log(1, "[mobile-items] native item=%u gait=%u phase=%.1f", id,
        (unsigned)drink_gait.gait, (double)drink_gait.frame);
}

static Word update_before_ground_collision(Word actor, Word b, Word c, Word d)
{
    if (actor && actor == local_hunter) {
        medicine_simulated_actor = actor;
        if (!forge_graphics_isMenuOpen() && FIELD(float, actor, 0x1c) > 0.f && combat_active(actor))
            enter_native_item(actor);
    }
#ifndef RISE_ITEMS_STANDALONE
    scale_dash_root(actor);
#endif
    if (moving_item_on_ground(actor)) {
        unsigned stick = FIELD(uint16_t, actor, STICK_MAGNITUDE);
        float step = FIELD(float, actor, 0x1c);
        bool wants_run = drink_dash_held();
        float stamina = FIELD(float, actor, ROLL_STAMINA);
        if (!wants_run || stamina >= RISE_RUN_STAMINA_LIMIT) medicine.exhausted = false;
        else if (stamina <= 0.f) medicine.exhausted = true;
        bool running = wants_run && !medicine.exhausted;
        if (step > 0.f) {
            update_drink_gait(actor, step, stick, running);
            unsigned ticks = drink_gaits[drink_gait.gait].stamina_ticks;
            for (unsigned i = 0; i < ticks; ++i) settle_drink_run(actor);
        }
    } else if (owns_drink(actor) && medicine.in_fall && FIELD(uint8_t, actor, PHYSICS_MODE) == 2 &&
               !forge_graphics_isMenuOpen()) {
        /* The item action has no air integrator of its own. Use the
           departure impulse before the same floor and wall collision pass. */
        float step = FIELD(float, actor, 0x1c);
        if (step > 0.f) {
            for (unsigned i = 0; i < 3; ++i)
                FIELD(float, actor, 0x40 + 4 * i) += FIELD(float, actor, VELOCITY + 4 * i) * step;
            FIELD(float, actor, VELOCITY + 4) += FIELD(float, actor, GRAVITY) * step;
        }
    } else if (actor && drink_pose_ready && is_action(actor, 1, MEDICINE_START) &&
        FIELD(uint16_t, actor, MAIN_MOTION) == MEDICINE_RAISE_MOTION &&
        drink_entry_matches(actor, FIELD(uint8_t, actor, ROLL_AREA)) &&
        !forge_graphics_isMenuOpen()) {
        /* GU can enter the item carrier after movement but before our
           medicine update. Take over the same step at that first boundary. */
        unsigned item = FIELD(uint16_t, actor, MEDICINE_ITEM);
        const struct MedicineDose *dose = medicine_dose(item);
        float step = FIELD(float, actor, 0x1c);
        if (dose && (dose->gradual || dose->single_drink || dose->take || dose->sprinkle) &&
            drink_has_skeleton(actor) && step > 0.f) {
            drink_entry_gait.moved = step;
            apply_drink_step(actor, FIELD(uint16_t, actor, HEADING),
                step * drink_entry_gait.rate[0], step * drink_entry_gait.rate[1], true);
        }
    }
    return native_before_ground_collision(actor, b, c, d);
}

static bool cancel_drink_with_draw(Word actor, Word pressed, bool execute)
{
    medicine.draw_buffer |= pressed & PAD_X;
    if (sheathed_axe_pressed(pressed)) medicine.draw_buffer |= SETTINGS_MORPH;
    if (!execute || !medicine.draw_buffer) return false;
    bool moving = FIELD(uint16_t, actor, STICK_MAGNITUDE) >= 50;
    enum RollDraw draw = medicine.draw_buffer & SETTINGS_MORPH ? ROLL_DRAW_AXE :
        (moving ? ROLL_DRAW_SWORD : ROLL_DRAW_READY);
    medicine.draw_buffer = 0;
    if (!begin_ground_draw(actor, draw, input_heading(actor)) && owns_drink(actor)) {
        // A style can refuse the draw. Release a deferred native finish once,
        // and never call a finish transition on an unrelated action.
        if (!medicine.finish_pending) return false;
        medicine.finish_pending = false;
        native_medicine_finish(actor, FIELD(uint8_t, actor, PHYSICS_MODE),
            medicine.finish_args[1], medicine.finish_args[2], medicine.finish_args[3]);
        if (owns_drink(actor)) return false;
    }
    medicine.actor = 0;
    return true;
}

static bool hunter_can_eat_mushrooms(Word actor)
{
    return call(0x2864c4, actor, 0xe8, 0, 0) || call(0x2864c4, actor, 0x130, 0, 0);
}


static void settle_motion_item(Word actor, unsigned item)
{
    if (medicine.sip_started || medicine.settled) return;
    medicine.sip_started = true;
    medicine.elapsed = 0.f;
    medicine.recovery_end = 0.f;
    unsigned stock = call(0x28813c, actor, item, 0, 0);
    if (!stock ||
        (medicine.dose->mushroom && !hunter_can_eat_mushrooms(actor))) return;
    medicine_effect_actor = actor;
    native_medicine_effect(actor, 0, 0, 0);
    medicine_effect_actor = 0;
    medicine.settled = true;
    forge_log(1, "[mobile-items] %s %u settled at source frame %.1f",
        medicine.dose->sprinkle ? "powder" : "take", item, (double)medicine.raise_elapsed);
    if (item == MEDICINE_ANCIENT)
        forge_log(1, "[mobile-items] Ancient Potion stock %u -> %u", stock, call(0x28813c, actor, item, 0, 0));
}

static void enter_medicine_recovery(Word actor, unsigned item)
{
    if (!is_action(actor, 1, MEDICINE_FINISH)) request_action(actor, 1, MEDICINE_FINISH);
    if (!is_action(actor, 1, MEDICINE_FINISH)) return;
    if (FIELD(uint16_t, actor, MAIN_MOTION) != MEDICINE_USE_MOTION)
        call(0x2fd3dc, actor, 0, 0, 0);
    if (owns_drink(actor) && FIELD(uint16_t, actor, MEDICINE_ITEM) == item)
        settle_motion_item(actor, item);
}

static void finish_motion_item(Word actor)
{
    if (medicine.finish_pending) {
        medicine.finish_pending = false;
        native_medicine_finish(actor, FIELD(uint8_t, actor, PHYSICS_MODE), medicine.finish_args[1],
            medicine.finish_args[2], medicine.finish_args[3]);
        if (!is_action(actor, 1, MEDICINE_FINISH)) medicine.actor = 0;
    } else {
        medicine.actor = 0;
        request_action(actor, 1, 0);
    }
    leave_drink_gait(actor, drink_dash_held());
}

static void update_sprinkle(Word actor, unsigned item, Word pad, float step, bool commands)
{
    unsigned motion = FIELD(uint16_t, actor, MAIN_MOTION);
    if (motion != MEDICINE_RAISE_MOTION && motion != MEDICINE_USE_MOTION) return;
    if (medicine.raise_elapsed < 0.f) medicine.raise_elapsed = 0.f;
    else if (step > 0.f) medicine.raise_elapsed += step;
    float frame = medicine.raise_elapsed;
    if (FIELD(uint8_t, actor, PHYSICS_MODE) == 0 && commands) {
        Word pressed = pad ? FIELD(Word, pad, PAD_PRESSED) : 0;
        if (frame > SPRINKLE_ROLL_CLOSE) medicine.roll_buffered = false;
        bool roll_pressed = pressed & PAD_B;
        if (frame < SPRINKLE_ROLL_OPEN && roll_pressed) medicine.roll_buffered = true;
        bool can_roll = (frame >= SPRINKLE_ROLL_OPEN && frame <= SPRINKLE_ROLL_CLOSE) ||
            (medicine.sip_started && frame >= SPRINKLE_ROLL_RECOVERY);
        if (can_roll && (roll_pressed || medicine.roll_buffered) &&
            FIELD(float, actor, ROLL_STAMINA) >= 150.f) {
            medicine.roll_buffered = false;
            request_rise_roll(actor, input_heading(actor));
            if (!owns_drink(actor)) {
                forge_log(1, "[mobile-items] powder %u rolled at source frame %.1f", item, (double)frame);
                medicine.actor = 0;
                return;
            }
        }
        if (frame >= SPRINKLE_DRAW_OPEN - 10.f &&
            cancel_drink_with_draw(actor, pressed, frame >= SPRINKLE_DRAW_OPEN)) return;
    }
    if (!medicine.sip_started && frame >= SPRINKLE_USE_FRAME) enter_medicine_recovery(actor, item);
    if (medicine.sip_started && medicine_can_finish(actor)) finish_motion_item(actor);
}

static void update_medicine(Word actor)
{
    /* StartMenu still simulates the hunter. An actual pause skips the hunter
       update and leaves the last value of actor->step in memory. */
    bool simulated = actor && (actor == medicine_simulated_actor || !native_before_ground_collision);
    medicine_simulated_actor = 0;
    bool overlay = actor && forge_graphics_isMenuOpen();
    float step = actor && !overlay ? FIELD(float, actor, 0x1c) : 0.f;
    if (trap_pose.actor && !owns_trap_pose(actor)) trap_pose.actor = 0;
    if (fast_trap && (!actor || FIELD(Word, actor, 12968) != fast_trap)) fast_trap = 0;
    if ((actor == medicine.actor || actor == mobile.actor) && !simulated) step = 0.f;
    tick_drink_boundary(actor, step);
    if (!native_item_active(actor)) mobile.actor = 0;
    if (simulated && !overlay && step > 0.f) enter_native_item(actor);
    // Also allow rolling from stationary use, without forcing a moving pose.
    bool item_action = actor && FIELD(uint16_t, actor, ACTION_GROUP) == 1;
    unsigned action = item_action ? FIELD(uint16_t, actor, ACTION_NO) : 0;
    unsigned id = item_action ? FIELD(uint16_t, actor, MEDICINE_ITEM) : 0;
    bool sharpening = action == 90 && (id == 56 || id == 1720 || id == 362 || id == 252);
    if (sharpening || mobile_native_item(action, id)) {
        bool menu = overlay || scroll_menu_open();
        if (!menu && !item_menu_was_open && simulated && step > 0.f &&
            !FIELD(uint8_t, actor, PHYSICS_MODE) && FIELD(float, actor, ROLL_STAMINA) >= 150.f) {
            Word pad = gameplay_pad();
            // Only request the transition. GU owns the release event and inventory.
            if (pad && (FIELD(Word, pad, PAD_PRESSED) & PAD_B)) {
                request_rise_roll(actor, input_heading(actor));
                if (!native_item_active(actor)) mobile.actor = 0;
            }
        }
        item_menu_was_open = menu;
        medicine.actor = drink_entry_gait.actor = 0;
        return;
    }
    item_menu_was_open = false;
    unsigned area = actor ? FIELD(uint8_t, actor, ROLL_AREA) : 0;
    bool from_drowsy = actor && actor == drowsy_actor && area == drowsy_area;
    drowsy_actor = hunter_drowsy(actor) ? actor : 0;
    drowsy_area = area;
    if (!actor || !medicine_ready ||
        (!is_action(actor, 1, MEDICINE_START) && !is_action(actor, 1, MEDICINE_FINISH))) {
        medicine.actor = 0;
        sample_drink_entry(actor, step);
        stride_sampled = drink_entry_gait.actor && drink_has_skeleton(actor) &&
            sample_drink_locals(actor, last_stride);
        return;
    }
    unsigned item = FIELD(uint16_t, actor, MEDICINE_ITEM);
    if (medicine.actor != actor || medicine.area != area || medicine.item != item) {
        medicine.actor = 0;
        if (!is_action(actor, 1, MEDICINE_START)) return;
        medicine.dose = medicine_dose(item);
        if (!medicine.dose || (great_life_powder(item) && !native_powder_share)) return;
        medicine.drink_pose = (medicine.dose->gradual || medicine.dose->single_drink ||
            medicine.dose->take || medicine.dose->sprinkle) &&
            drink_pose_ready && drink_has_skeleton(actor);
        if (!medicine.drink_pose || !native_before_ground_collision) return;
        // Food and modded styles can select another clip. Never defer a
        // native item whose clock we cannot drive.
        unsigned clip = FIELD(uint16_t, actor, MAIN_MOTION);
        if (clip != MEDICINE_RAISE_MOTION && clip != MEDICINE_USE_MOTION) return;
        if (!single_drink_ready && (medicine.dose->single_drink || medicine.dose->take || medicine.dose->sprinkle)) return;
        forge_log(1, "[mobile-items] start item=%u joints=%u", item, FIELD(Word, actor, FIELD_SKELETON_JOINTS));
        medicine.actor = actor;
        medicine.area = area;
        medicine.item = item;
        medicine.elapsed = 0.f;

        medicine.exhausted = false;
        medicine.seed_pose_logged = false;
        medicine.applied = 0;
        medicine.gradual = 0;
        medicine.settled = false;
        medicine.effect_pending = false;
        medicine.sip_started = false;
        medicine.finish_pending = false;
        reset_drink_gait(actor);
        if (medicine.drink_pose) start_item_stride(actor, area, drink_dash_held());
        medicine.in_fall = false;
        medicine.land_frame = -1.f;
        medicine.drowsy_drink = item == MEDICINE_ENERGY_DRINK && from_drowsy;
        medicine.unneeded = medicine.dose->take ? take_unneeded(actor, item) :
            medicine.dose->single_drink && !medicine.drowsy_drink && single_drink_unneeded(actor, item);
        bool quick = item == 9 || item == 1716 || item == MEDICINE_ANTIDOTE || medicine.drowsy_drink;
        medicine.rate = quick && !medicine.unneeded ? 1.2f : 1.f;
        if (medicine.drowsy_drink) {
            /* Item_Sleep clears drowsiness on entry; the dose itself commits later. */
            FIELD(int32_t, actor, SLEEP_BUILDUP) = 0;
            FIELD(float, actor, SLEEP_MOVABLE_TIMER) = 0.f;
        }
        medicine.recovery_end = -1.f;
        medicine.preend_start = -1.f;
        medicine.raise_elapsed = -1.f;
        medicine.roll_buffered = false;
        medicine.draw_buffer = medicine.pending_wire = 0;
        medicine.menu_was_open = false;
    }
    bool menu_open = overlay || scroll_menu_open();
    bool commands = !menu_open && !medicine.menu_was_open && !medicine.drowsy_drink;
#ifndef RISE_ITEMS_STANDALONE
    commands = commands && !weapon_commands_suppressed(actor);
#endif
    medicine.menu_was_open = menu_open;
    if (menu_open) {
        medicine.roll_buffered = false;
        medicine.draw_buffer = medicine.pending_wire = 0;
    }
    if (step <= 0.f) return;
#ifndef RISE_ITEMS_STANDALONE
    if (medicine.drink_pose && step > 0.f) update_drink_terrain(actor, step);
#endif
    Word pad = gameplay_pad();
    if (medicine.dose->sprinkle) {
        update_sprinkle(actor, item, pad, step, commands);
        return;
    }
    float frame = FIELD(float, actor, MAIN_FRAME);
    if (medicine.drink_pose) frame *= medicine.rate;
    bool take = medicine.dose->take;
    bool raising = medicine.drink_pose && (medicine.unneeded ||
        (take ? !medicine.sip_started : is_action(actor, 1, MEDICINE_START)));
    unsigned motion = FIELD(uint16_t, actor, MAIN_MOTION);
    bool raise_bound = raising && (motion == MEDICINE_RAISE_MOTION || (take && motion == MEDICINE_USE_MOTION));
    if (raise_bound) {
        /* GU's entry blend holds the native animation clock at F0. Use the
           donor clock for both the split pose and the cancel windows. */
        if (medicine.raise_elapsed < 0.f) medicine.raise_elapsed = 0.f;
        else if (step > 0.f) medicine.raise_elapsed += step * medicine.rate;
        frame = medicine.raise_elapsed;
    }
    float cancel_frame = take ? 40.f : 44.f;
    bool can_roll = medicine.unneeded || !raising || (raise_bound && frame >= cancel_frame);
    Word pressed = pad && commands ? FIELD(Word, pad, PAD_PRESSED) : 0;
    bool roll_pressed = pressed & PAD_B;
    bool can_draw = (medicine.dose->single_drink || take) && FIELD(uint8_t, actor, PHYSICS_MODE) == 0 &&
        (can_roll || (raise_bound && frame >= cancel_frame - 10.f));
    if (medicine.unneeded && can_draw && cancel_drink_with_draw(actor, pressed, commands)) return;
    if (raise_bound && !can_roll && roll_pressed && frame >= cancel_frame - 10.f)
        medicine.roll_buffered = true;
    if (can_roll && (roll_pressed || medicine.roll_buffered) &&
        FIELD(float, actor, ROLL_STAMINA) >= 150.f && FIELD(uint8_t, actor, PHYSICS_MODE) == 0) {
        medicine.roll_buffered = false;
        request_rise_roll(actor, input_heading(actor));
        if (!is_action(actor, 1, MEDICINE_START) && !is_action(actor, 1, MEDICINE_FINISH)) {
            if (take)
                forge_log(1, "[mobile-items] take %u rolled at source frame %.1f", item,
                    raising ? (double)frame : (double)(DRINK_TAKE_START_END + medicine.elapsed));
            else if (medicine.dose->single_drink)
                forge_log(1, "[mobile-items] single drink %u rolled at source frame %.1f", item,
                    raising ? (double)frame : (double)(DRINK_RAISE_END + medicine.elapsed));
            else
                forge_log(1, "[mobile-items] potion %u cancelled after %u gradual HP", item, medicine.applied);
            medicine.actor = 0;
            return;
        }
    }
    if (!medicine.unneeded && can_draw && cancel_drink_with_draw(actor, pressed, can_roll && commands)) return;
    unsigned raise_end = take ? DRINK_TAKE_START_END : DRINK_RAISE_END;
    if (!medicine.unneeded && raise_bound && frame >= raise_end) {
        /* Enter the native consume/effect state at the source's first sip. */
        if (take) enter_medicine_recovery(actor, item);
        else request_action(actor, 1, MEDICINE_FINISH);
        return;
    }
    if (medicine.unneeded && !medicine.finish_pending && medicine_can_finish(actor)) {
        finish_motion_item(actor);
        return;
    }
    if (take) {
        if (medicine.sip_started && step > 0.f) medicine.elapsed += step * medicine.rate;
    } else if (!raising && medicine.dose->single_drink) {
        if (!is_action(actor, 1, MEDICINE_FINISH) || FIELD(uint16_t, actor, MAIN_MOTION) != MEDICINE_USE_MOTION)
            return;
        if (medicine.sip_started && step > 0.f) medicine.elapsed += step * medicine.rate;
        medicine.sip_started = true;
        if (medicine.elapsed >= DRINK_DRINK_END) {
            if (medicine.recovery_end < 0.f) medicine.recovery_end = DRINK_DRINK_END;
            if (!medicine.settled && medicine.effect_pending) {
                /* The native dispatcher handles inventory and the buff in one call. */
                medicine.effect_pending = false;
                medicine.settled = true;
                if (call(0x28813c, actor, item, 0, 0)) {
                    native_medicine_effect(actor, 0, 0, 0);
                    forge_log(1, "[mobile-items] single drink %u settled at source frame %.1f", item,
                        (double)(DRINK_RAISE_END + medicine.elapsed));
                }
            }
        }
    } else if (!medicine.dose->single_drink) {
        if (!medicine.settled) return;
        /* ItemUsed commits the first sip at MOT105 F0. Count the first
           interval on the following simulation update, as the pose advances. */
        if (medicine.sip_started) medicine.elapsed += step * (medicine.drink_pose ? medicine.rate : 1.f);
        medicine.sip_started = true;
    }
    if (medicine.settled && medicine.dose->gradual) {
        apply_gradual_recovery(actor, take);
        if (!take && medicine.drink_pose && medicine.recovery_end < 0.f) {
            /* ToVitalMaxInItemUsed tests the current layer frame strictly
               before F120 and skips the transition for Wide-Range or HP drain. */
            if (medicine.preend_start < 0.f && medicine.elapsed < HEAL_FULL_HP_FRAME &&
                FIELD(int16_t, actor, MEDICINE_HP) >= FIELD(int16_t, actor, MEDICINE_MAX_HP) &&
                !medicine_can_share(actor) && !medicine_slip_damage(actor))
                medicine.preend_start = medicine.elapsed;
            float end = DRINK_DRINK_END;
            if (medicine.preend_start >= 0.f) end += medicine.preend_start - HEAL_FULL_HP_FRAME;
            if (medicine.elapsed >= end) medicine.recovery_end = end;
        }
    }
    if ((take || medicine.preend_start >= 0.f) && medicine_can_finish(actor)) {
        finish_motion_item(actor);
        return;
    }
    if (medicine.finish_pending && medicine_can_finish(actor)) {
        medicine.finish_pending = false;
        Word mode = medicine.drink_pose ? FIELD(uint8_t, actor, PHYSICS_MODE) : medicine.finish_args[0];
        native_medicine_finish(actor, mode, medicine.finish_args[1],
            medicine.finish_args[2], medicine.finish_args[3]);
        leave_drink_gait(actor, drink_dash_held());
        if (!is_action(actor, 1, MEDICINE_FINISH)) medicine.actor = 0;
        return;
    }
#ifndef RISE_ITEMS_STANDALONE
    if (medicine.pending_wire && !radial_owns_input(actor) && medicine_wire_window(actor, 0.f)) {
        unsigned kind = medicine.pending_wire - 1;
        medicine.pending_wire = 0;
        if (start_wiredash(actor, kind)) medicine.actor = 0;
    }
#endif
}

static void install_medicine(void)
{
#if !defined(RISE_LS_ITEMS) && !defined(RISE_ITEMS_STANDALONE)
    if (hopper_ready && FIELD(Word, base, 0x2e8760) == 0xebfe6a9e &&
        morph_weapon_entry(0x2831e0, 0xe92d4800, 0xe3a0cc25))
        forge_hook_create((void *)(uintptr_t)(base + 0x2831e0), (void *)terrain_drop_action,
            (void **)&native_terrain_action);
#endif
    if (!morph_weapon_entry(0x2fafc4, 0xe92d41f0, 0xed2d8b02) ||
        !morph_weapon_entry(0x2a451c, 0xe92d48f0, 0xe1a05002) ||
        !morph_weapon_entry(0x2b6e94, 0xe92d4010, 0xe24dd010)) return;
    forge_hook_create((void *)(uintptr_t)(base + 0x2fafc4), (void *)apply_medicine_effect,
        (void **)&native_medicine_effect);
    forge_hook_create((void *)(uintptr_t)(base + 0x2a451c), (void *)apply_medicine_delta,
        (void **)&native_medicine_delta);
    forge_hook_create((void *)(uintptr_t)(base + 0x2b6e94), (void *)finish_medicine,
        (void **)&native_medicine_finish);
    medicine_ready = native_medicine_effect && native_medicine_delta && native_medicine_finish;
    if (medicine_ready && morph_weapon_entry(0x4f0be8, 0xe92d4ff0, 0xe24dd00c) &&
        FIELD(Word, base, 0x4d8000) == 0xeb0062f8)
        forge_hook_create((void *)(uintptr_t)(base + 0x4f0be8), (void *)queue_medicine_sound,
            (void **)&native_medicine_sound);
    single_drink_ready = medicine_ready && morph_weapon_entry(0x2fd3dc, 0xe92d4830, 0xe3a02901);
    if (medicine_ready && morph_weapon_entry(0x277a1c, 0xe92d4ff0, 0xe24dd02c))
        forge_hook_create((void *)(uintptr_t)(base + 0x277a1c), (void *)share_life_powder,
            (void **)&native_powder_share);
    if (native_powder_share && morph_weapon_entry(0x27b918, 0xe30113cc, 0xe7d00001) &&
        morph_weapon_entry(0x258ffc, 0xe92d4830, 0xe1a04001)) {
        forge_hook_create((void *)(uintptr_t)(base + 0x27b918), (void *)powder_hunter_check,
            (void **)&native_powder_hunter_check);
        forge_hook_create((void *)(uintptr_t)(base + 0x258ffc), (void *)powder_buddy_lookup,
            (void **)&native_buddy_lookup);
    }
    if (!medicine_ready || !morph_weapon_entry(0x2e9720, 0xe92d4830, 0xed2d8b0a)) return;
    if (morph_weapon_entry(0x2a3e50, 0xe92d4830, 0xed2d8b02) &&
        FIELD(Word, base, 0x2a6294) == 0xe92d4830)
        forge_hook_create((void *)(uintptr_t)(base + 0x2a3e50), (void *)drink_stamina,
            (void **)&native_adjust_stamina);
    if (native_adjust_stamina)
        forge_hook_create((void *)(uintptr_t)(base + 0x2e9720), (void *)update_before_ground_collision,
            (void **)&native_before_ground_collision);
    install_drink_pose();
    if (medicine_ready && drink_pose_ready &&
        morph_weapon_entry(0x2831e0, 0xe92d4800, 0xe3a0cc25) &&
        morph_weapon_entry(0x2d4c1c, 0xe92d4830, 0xed2d8b02) &&
        morph_weapon_entry(0x2d4e50, 0xe92d4830, 0xe24dd008) &&
        morph_weapon_entry(0x4612e8, 0xe92d4ff0, 0xe28db01c)) {
        forge_hook_create((void *)(uintptr_t)(base + 0x4612e8), (void *)trap_update,
            (void **)&native_trap_update);
        forge_hook_create((void *)(uintptr_t)(base + 0x2d4e50), (void *)trap_set,
            (void **)&native_trap_set);
        forge_hook_create((void *)(uintptr_t)(base + 0x2d4c1c), (void *)trap_start,
            (void **)&native_trap_start);
    }
#ifdef RISE_LS_ITEMS
    if (drink_pose_ready && morph_weapon_entry(0x2831e0, 0xe92d4800, 0xe3a0cc25))
        forge_hook_create((void *)(uintptr_t)(base + 0x2831e0), (void *)terrain_drop_action,
            (void **)&native_terrain_action);
#endif
}
