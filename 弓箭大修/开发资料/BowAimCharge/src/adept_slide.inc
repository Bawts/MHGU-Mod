/* Included by plugin.c after the shared input and camera declarations. */
#include "slide_poses.h"

#define OFF_SET_BOW_ACTION   0x11B2A44u
#define OFF_CHARGE_DRAW      0x11B3620u
#define OFF_ROLL_GROUND      0x2A8384u
#define OFF_BODY_ROTATION    0x53A9FCu
#define OFF_DRAW_BODY        0x27C354u
#define OFF_MOTION_INIT      0x954640u
#define OFF_BOW_CHARGE_TIER  0x11B887Cu
#define OFF_BOW_CHARGE_FLASH 0x11B9828u
#define OFF_BOW_CHARGE_FX    0x28272Cu
#define OFF_BOW_CHARGE_STOP  0x11B9898u
#define P_CHARGE_FX_REQUEST  0x2550u
#define P_CHARGE_FX_OWNER    0x2634u
#define FX_SLOT_HANDLES      0x15A8u
#define FX_SLOT_VARIANTS     0x15ACu
#define STYLE_ADEPT         3
#define ACT_DRAW_CHARGE     2
#define ACT_MOVE_CHARGE     13
#define COMMAND_B           (1u << 4)
#define COMMAND_X_EDGE      (1u << 3)
#define COMMAND_X_HELD      ((1u << 0) | (1u << 20) | (1u << 21))
#define P_STAMINA           0x13E0u /* sub_602A3E50 clamps this float to [0, max]. */
#define P_BODY_QUATERNION   0x50u
#define P_BODY_MATRICES     0x494u
#define BODY_MATRIX_STRIDE  160u   /* Native body-bone table returned by sub_6027C40C. */
#define P_MOTION_FRAME      0x4FCu  /* Simulation frame, advanced by sub_60951EB0. */
#define P_LAST_POSE_FRAME   0x504u
#define P_CHANNEL_OPTIONS      0x4BCu
#define P_MOTION_RATE       0x50Cu

#define P_VELOCITY_X        0x1010u /* Horizontal components used by sub_60280428/474. */
#define P_ACCELERATION_X    0x1020u
#define P_ROOT_BLEND_X      0x1100u /* Outgoing root delta used by sub_6053A5BC. */

#define SLIDE_RISE_START    26.0f   /* Blend starts near the end of the authored crouch. */
#define ROLL_JUST_EVADE_END 20.0f   /* EndFrame in Adept bow command table 2020. */
#define SLIDE_CHAIN_START   28.0f   /* First chainable pose frame. */
#define JUST_EVADE_POSE_LEAD 7.0f   /* Native J evade starts with a paused pose clock. */
#define SLIDE_IDLE_UPPER_END 36.0f   /* Match the aimed torso and arms before the slide ends. */
#define SLIDE_HANDOFF_TICKS  4u
#define SLIDE_HANDOFF_LIMIT  8u
#define SLIDE_BASIC_FOLLOWUP_TICKS 18u
#define SLIDE_BASIC_DISPATCH_TICKS 4u
#define SHOT_MOVE_FOLLOWUP_TICKS 2u
#define CHARGE_CHANNEL      0x0569u /* Bow bank 5, slot 105 (motion 5105). */
#define CHARGE_LOOP_FRAME   140u
#define CHARGE_CLIP_FRAMES  151u
#define CHARGE_MOTION_SLOT   105u /* 105 neutral, 106 up, 107 down. */
#define MOTION_RELATIVE_FRAME 0x20000u

typedef int (*RollGroundCheck)(u32, float *, int, float, float) __attribute__((pcs("aapcs-vfp")));
typedef int (*MotionInit)(u32, int, u32, u32, float, float, float) __attribute__((pcs("aapcs-vfp")));

static int (*g_orig_set_bow_action)(u32, u16, u16, u16);
static int (*g_orig_charge_draw)(u32, int);
static RollGroundCheck g_roll_ground;
static MotionInit g_orig_motion_init;
static u32 (*g_make_body_rotation)(u32);
static u32 (*g_orig_draw_body)(u32);
static u32 (*g_bow_charge_tier)(u32, int);
static u32 (*g_bow_charge_flash)(u32);
static u8 g_slide_ready;
static u32 g_slide_scan_player;
static PoseTrackRef g_slide_charge_tracks[3][SLIDE_COMPONENTS];
static u32 g_derived_draw_player;
static u16 g_derived_draw_action;
static u32 (*g_start_charge_fx)(u32, int, unsigned, u32, int);
static u32 (*g_stop_charge_fx)(u32, int);
static u32 g_charge_fx_player, g_charge_fx_handle;
static struct {
    u32 player, move_tick;
    u16 action;
    u8 level;
} g_slide_shot;
static struct {
    u32 player, tick;
    u16 action;
    u8 level;
    float time;
} g_held_bow_charge;

static int adept_slide_active(void)
{
    return g_adept_slide_enabled && g_slide_ready;
}

static void note_slide_shot(u32 player, unsigned stage, unsigned level)
{
    if (!adept_slide_active() || (stage != STAGE_BASIC && stage != STAGE_POWER) || level > 3u ||
            act_st(player) != ACTION_GROUP_BOW || hunter_style(player) != STYLE_ADEPT)
        return;
    g_slide_shot.player = player;
    g_slide_shot.move_tick = ~0u;
    g_slide_shot.action = act_no(player);
    g_slide_shot.level = (u8)level;
    if (g_debug_log)
        forge_log(1, "[bowac] 箭已离弦 tick=%u act=16/%u 类型=%u 蓄力=%u",
                  g_updates, (unsigned)g_slide_shot.action, stage, level + 1);
}

static struct SlideState {
    u32 player;
    u16 evade, travel_yaw, direction, last_pose_slot;
    u8 charge, resume, exit_pose, live_charge, b_seen, fire_queued, firing;
    float charge_time;
    u32 handoff_tick, handoff_pose_tick, basic_input_tick, chain_tick, just_evade_tick;
    u32 last_pose_mask, probe_tick, pose_tick;
    u8 pose_tracks;
} g_slide;
static Rotation g_slide_last_pose[SLIDE_COMPONENTS];

static void clear_slide(void)
{
    g_slide = (struct SlideState){0};
}

static u16 slide_action(u32 player)
{
    if (act_st(player) != 1) return 0;
    u16 action = act_no(player);
    return action == ACT_ROLL || action == ACT_JUST_EVADE ? action : 0;
}

static int at_charge_entry(u32 player)
{
    return act_st(player) == ACTION_GROUP_BOW && act_no(player) == ACT_DRAW_CHARGE;
}

static int ground_bow_charge_action(u16 action)
{
    return (action >= ACT_DRAW_CHARGE && action <= 7) || action == ACT_MOVE_CHARGE;
}

static void note_held_bow_charge(u32 player)
{
    g_held_bow_charge.player = player;
    g_held_bow_charge.action = act_no(player);
    g_held_bow_charge.tick = g_updates;
    g_held_bow_charge.level = (u8)g_orig_level(player);
    g_held_bow_charge.time = rdf(player + P_CHARGE_TIMER);
}

static int recent_bow_charge(u32 player, u16 group, u16 action)
{
    return group == ACTION_GROUP_BOW && player == g_held_bow_charge.player &&
           action == g_held_bow_charge.action && g_updates - g_held_bow_charge.tick <= 2u;
}

static int slide_keeps_aim(u32 player, u16 group, u16 action)
{
    /* The native setter clears P_DRAWN until the incoming action updates. */
    if (!adept_slide_active() || player != g_slide.player || !g_slide.last_pose_mask ||
            g_updates != g_slide.handoff_tick)
        return 0;
    return (g_slide.exit_pose && group == 1 && action == 0) ||
           (group == ACTION_GROUP_BOW &&
            ((g_slide.resume && action == ACT_DRAW_CHARGE) || (g_slide.firing && action == 0)));
}

static int at_drawn_idle(u32 player)
{
    u16 group = act_st(player), action = act_no(player);
    return (rd8(player + P_DRAWN) || slide_keeps_aim(player, group, action)) &&
           (bow_standing_pose(player) || (group == 2 && (action == 0 || action == 9)));
}

static u16 slide_camera_yaw(u32 player)
{
    u32 pitch, yaw;
    g_aim_from_camera(player, &pitch, &yaw);
    return (u16)yaw;
}

static float slide_pose_frame(u32 player, u32 field)
{
    float end = rdf(player + P_LAST_POSE_FRAME);
    float frame = rdf(player + field);
    if (!(end > 2.0f && end < 160.0f) || !(frame >= 0.0f)) return -1.0f;
    float finish = end - 1.0f;
    /* Make up the J evade's initial pause, then converge on the normal end frame. */
    float progress = frame < finish ? frame / finish : 1.0f;
    if (g_slide.evade == ACT_JUST_EVADE) {
        float elapsed = (float)(g_updates - g_slide.just_evade_tick);
        float lead = elapsed < JUST_EVADE_POSE_LEAD ? elapsed : JUST_EVADE_POSE_LEAD;
        progress += (1.0f - progress) * lead / finish;
    }
    return progress * (SLIDE_FRAMES - 1u);
}

static void begin_slide_handoff(void)
{
    g_slide.handoff_tick = g_updates;
    g_slide.handoff_pose_tick = g_slide.basic_input_tick = ~0u;
}

static int slide_handoff_active(void)
{
    return g_updates - g_slide.handoff_tick < SLIDE_HANDOFF_LIMIT &&
           (g_slide.handoff_pose_tick == ~0u ||
            g_updates - g_slide.handoff_pose_tick <= SLIDE_HANDOFF_TICKS);
}

static int bow_walking(u32 player)
{
    return act_st(player) == 2 && (act_no(player) == 0 || act_no(player) == 9);
}

static int slide_shot_active(u32 player)
{
    return g_slide_shot.player == player && act_st(player) == ACTION_GROUP_BOW &&
           act_no(player) == g_slide_shot.action && rd8(player + P_ACTION_PHASE) != 0;
}

static int shot_move_followup(u32 player)
{
    return g_slide_shot.player == player && g_slide_shot.move_tick != ~0u &&
           g_updates - g_slide_shot.move_tick <= SHOT_MOVE_FOLLOWUP_TICKS && bow_walking(player);
}

static int slide_idle_followup(u32 player)
{
    return g_slide.exit_pose && at_drawn_idle(player) &&
           (g_updates - g_slide.handoff_tick <= SLIDE_BASIC_FOLLOWUP_TICKS ||
            (g_slide.basic_input_tick != ~0u &&
             g_updates - g_slide.basic_input_tick <= SLIDE_BASIC_DISPATCH_TICKS));
}

static int slide_keeps_basic_chain(u32 player)
{
    return adept_slide_active() && (shot_move_followup(player) || (g_slide.player == player &&
           ((g_slide.evade && slide_action(player)) || slide_idle_followup(player))));
}

static float slide_ease(float amount)
{
    if (amount <= 0.0f) return 0.0f;
    if (amount >= 1.0f) return 1.0f;
    return amount * amount * (3.0f - 2.0f * amount);
}

static void set_slide_evade(u16 evade)
{
    if (evade == ACT_JUST_EVADE && g_slide.evade != evade) g_slide.just_evade_tick = g_updates;
    g_slide.evade = evade;
}

static void begin_slide(u32 player, u16 evade, int level, float charge_time, u16 travel_yaw, u16 direction)
{
    int cap = (int)weapon_stages(player);
    if (!cap) {
        clear_slide();
        return;
    }
    g_slide.charge = (u8)(level >= cap ? cap - 1 : level);
    g_slide.charge_time = charge_time;
    set_slide_evade(evade);
    g_slide.travel_yaw = travel_yaw;
    g_slide.direction = direction;
    g_slide.resume = g_slide.exit_pose = 0;
    g_slide.fire_queued = g_slide.firing = 0;
    g_slide.last_pose_mask = 0;
    g_slide.chain_tick = g_slide.probe_tick = g_slide.pose_tick = ~0u;
    if (g_debug_log)
        forge_log(1, "[bowac] 武士道滑步 act=1/%u 段位=%u 方向=%04X",
                  (unsigned)evade, (unsigned)g_slide.charge + 1, (unsigned)direction);
}

static int slide_charge_level(u32 player)
{
    if (g_slide.evade == ACT_JUST_EVADE) {
        u32 cap = weapon_stages(player);
        if (cap) return (int)cap - 1;
    }
    return g_slide.charge;
}

static void set_slide_heading(u32 player, u16 yaw)
{
    wr32(player + P_AIM_YAW, yaw);
    wr32(player + P_BODY_YAW, yaw);
}

static u32 draw_slide_model(u32 player, u32 (*original)(u32))
{
    if (!adept_slide_active() || g_slide.player != player || !bow_aim_active(player))
        return original(player);
    int sliding = g_slide.evade && slide_action(player);
    int handoff = slide_handoff_active() &&
                  ((g_slide.exit_pose && at_drawn_idle(player) && !bow_moving(player)) ||
                   (g_slide.resume && at_charge_entry(player)));
    if (!sliding && !handoff) return original(player);

    /* Slot 204 builds a quaternion also consumed by native movement.
     * Apply the camera-facing quaternion only for the model call. */
    u32 saved[4];
    for (unsigned i = 0; i < 4; ++i)
        saved[i] = rd32(player + P_BODY_QUATERNION + 4u*i);
    u32 travel = rd32(player + P_BODY_YAW);
    u16 camera = slide_camera_yaw(player);
    wr32(player + P_BODY_YAW, camera);
    g_make_body_rotation(player);
    wr32(player + P_BODY_YAW, travel);

    u32 result = original(player);
    if (g_debug_log && original == g_orig_draw_body && g_slide.probe_tick != g_updates &&
            (handoff || rdf(player + P_MOTION_FRAME) + 12.0f >= rdf(player + P_LAST_POSE_FRAME) ||
             (g_slide.evade == ACT_JUST_EVADE && g_updates - g_slide.just_evade_tick <= 8u))) {
        g_slide.probe_tick = g_updates;
        u32 bones = rd32(player + P_BONE_COUNT), map = rd32(player + P_BONE_MAP);
        u32 matrices = rd32(player + P_BODY_MATRICES);
        if (bones && bones <= 256u && mem_ok(map, 20u, MEM_READ) &&
                mem_ok(matrices, bones * BODY_MATRIX_STRIDE, MEM_READ)) {
            u8 root = rd8(map), hand = rd8(map + 12u);
            if (root < bones && hand < bones) {
                u32 root_matrix = matrices + BODY_MATRIX_STRIDE * root + 16u;
                u32 hand_matrix = matrices + BODY_MATRIX_STRIDE * hand + 16u;
                forge_log(1, "[bowac] 滑步探针 tick=%u act=%u/%u phase=%u slot=%04X time=%u pose=%d cam=%04X body=%04X aim=%04X draw=%08X/%08X root=%08X/%08X hand=%08X/%08X/%08X override=%d",
                          g_updates, (unsigned)act_st(player), (unsigned)act_no(player),
                          (unsigned)rd8(player + P_ACTION_PHASE), (unsigned)rd16(player + P_BODY_CHANNEL_ID),
                          (unsigned)rdf(player + P_POSE_FRAME), (int)slide_pose_frame(player, P_POSE_FRAME),
                          (unsigned)camera, (unsigned)(u16)travel,
                          (unsigned)rd16(player + P_AIM_YAW), rd32(player + P_BODY_QUATERNION + 4u),
                          rd32(player + P_BODY_QUATERNION + 12u), rd32(root_matrix), rd32(root_matrix + 8u),
                          rd32(hand_matrix + 48u), rd32(hand_matrix + 52u), rd32(hand_matrix + 56u),
                          g_slide.pose_tick == g_updates ? (int)g_slide.pose_tracks : -1);
            }
        }
    }
    for (unsigned i = 0; i < 4; ++i)
        wr32(player + P_BODY_QUATERNION + 4u*i, saved[i]);
    return result;
}

static void complete_slide_charge(u32 player);

static int keep_slide_charge_fx(u32 player)
{
    return adept_slide_active() && player && g_slide.player == player &&
           g_slide.live_charge && bow_aim_active(player) && slide_action(player);
}

static void sync_bow_charge_fx(u32 player)
{
    int derived = g_derived_draw_player == player && act_st(player) == ACTION_GROUP_BOW &&
                  act_no(player) == g_derived_draw_action && rd8(player + P_ACTION_PHASE) != 0;
    if (!derived && g_derived_draw_player == player) g_derived_draw_player = 0;
    int slide_charge = g_slide.player == player &&
        ((g_slide.live_charge && slide_action(player)) || (g_slide.resume && at_charge_entry(player)));
    if (!(derived || slide_charge) && g_charge_fx_player != player) return;
    if (!g_start_charge_fx || !g_stop_charge_fx) return;

    u32 owner = rd32(player + P_CHARGE_FX_OWNER);
    if (!mem_ok(owner, FX_SLOT_VARIANTS + 4u, MEM_READ)) return;
    u32 handles = rd32(owner + FX_SLOT_HANDLES), variants = rd32(owner + FX_SLOT_VARIANTS);
    if (!mem_ok(handles, 4u, MEM_READ) || !mem_ok(variants, 1u, MEM_READ)) return;
    u32 handle = rd32(handles);
    int level = derived || slide_charge ? g_orig_level(player) : 0;
    if (slide_charge && g_slide.live_charge && slide_action(player)) level = slide_charge_level(player);
    if (derived && g_basic_progress && g_basic_player == player && g_basic_next > level)
        level = g_basic_next;
    if (level > 0 && level <= 3) {
        if (handle && rd8(variants) == (u8)level) return;
        g_charge_fx_handle = g_start_charge_fx(player, 0, (unsigned)level, player + P_CHARGE_FX_REQUEST, 1);
        g_charge_fx_player = g_charge_fx_handle ? player : 0;
        if (g_debug_log && g_charge_fx_handle)
            forge_log(1, "[bowac] 蓄力手部光效 act=%u/%u 段位=%d tick=%u",
                      (unsigned)act_st(player), (unsigned)act_no(player), level + 1, g_updates);
    } else if (g_charge_fx_player == player) {
        if (handle && handle == g_charge_fx_handle) g_stop_charge_fx(player, 0);
        g_charge_fx_player = g_charge_fx_handle = 0;
    }
}

static u32 detour_draw_body(u32 player)
{
    if (!adept_slide_active()) return g_orig_draw_body(player);
    if (g_slide.resume == 1 && g_slide.player == player && at_charge_entry(player) &&
            bow_aim_active(player))
        complete_slide_charge(player);
    u32 result = draw_slide_model(player, g_orig_draw_body);
    sync_bow_charge_fx(player);
    return result;
}

static void face_slide_exit(u32 player)
{
    set_slide_heading(player, slide_camera_yaw(player));
    g_make_body_rotation(player);
}

static void aim_slide_charge(u32 player)
{
    u32 pitch, yaw;
    g_aim_from_camera(player, &pitch, &yaw);
    g_seed_aim_pitch(player, pitch, (float *)(player + P_AIM_PITCH));
}

static void stop_slide_travel(u32 player)
{
    wr32(player + P_VELOCITY_X, 0);
    wr32(player + P_VELOCITY_X + 8u, 0);
    wr32(player + P_ACCELERATION_X, 0);
    wr32(player + P_ACCELERATION_X + 8u, 0);
    wr32(player + P_ROOT_BLEND_X, 0);
    wr32(player + P_ROOT_BLEND_X + 8u, 0);
}

static int slide_exit_pose(u32 player)
{
    if (!adept_slide_active() || !g_slide.exit_pose || g_slide.player != player || !at_drawn_idle(player) ||
            !bow_aim_active(player) || !slide_handoff_active())
        return 0;
    if (bow_moving(player)) return 0;
    face_slide_exit(player);
    return 1;
}

static int finish_slide_to_bow(u32 player, int holds_x);
static void cancel_slide_charge(u32 player);

static void remember_slide_x(u16 buttons, float frame)
{
    if (!(buttons & PAD_X) || g_slide.fire_queued || g_updates == g_slide.chain_tick) return;
    g_slide.fire_queued = 1;
    if (g_debug_log)
        forge_log(1, "[bowac] 预约滑步出箭 tick=%u 姿势帧=%u", g_updates, frame > 0.0f ? (unsigned)frame : 0u);
}

static void inherit_manual_charge(void)
{
    g_held_bow_charge.player = 0;
    g_slide.chain_tick = ~0u;
    g_slide.live_charge = 1;
    remember_slide_x(PAD_X, 0.0f);
    if (g_debug_log)
        forge_log(1, "[bowac] 手动蓄力接滑 tick=%u 段位=%u 计时=%u", g_updates,
                  (unsigned)g_slide.charge + 1, (unsigned)g_slide.charge_time);
}

static int detour_set_bow_action(u32 player, u16 group, u16 action, u16 parameter)
{
    if (!adept_slide_active()) return g_orig_set_bow_action(player, group, action, parameter);
    int sliding = g_slide.player == player && g_slide.evade &&
                  slide_action(player) && bow_aim_active(player);
    if (sliding && group == 1 && action == 0) {
        u16 held = rd16(player + P_PAD_HELD);
        remember_slide_x(held | rd16(player + P_PAD_PRESSED), slide_pose_frame(player, P_MOTION_FRAME));
        if (finish_slide_to_bow(player, (held & PAD_X) != 0)) return 1;
        cancel_slide_charge(player);
        g_slide.exit_pose = 1;
        begin_slide_handoff();
        stop_slide_travel(player);
        face_slide_exit(player);
    }
    int shot_before = slide_shot_active(player);
    int result = g_orig_set_bow_action(player, group, action, parameter);
    if (g_slide_shot.player == player && !slide_shot_active(player)) {
        if (shot_before && bow_walking(player)) g_slide_shot.move_tick = g_updates;
        else if (!shot_move_followup(player)) g_slide_shot.player = 0;
    }
    if (sliding && (at_drawn_idle(player) || at_charge_entry(player)) && bow_aim_active(player)) {
        stop_slide_travel(player);
        face_slide_exit(player);
        if (!g_slide.exit_pose) begin_slide_handoff();
        g_slide.exit_pose = at_drawn_idle(player);
    }
    return result;
}

static void allow_charge_roll(u32 table, u32 command)
{
    u32 player = g_slide_scan_player;
    if (!adept_slide_active() || !player || rd32(player + P_COMMAND_TABLE) != table) return;
    u16 group = rd16(command + CMD_GROUP), action = rd16(command + CMD_ACTION);
    u16 type = rd16(command + CMD_TYPE);
    u32 input = rd32(command + CMD_INPUT);
    int roll = group == 1 && action == ACT_ROLL && type == 0x8006u && input == 4u;
    /* Stock charge table 2003 fires on release commands 4 and 5. The
     * inherited draw is already visually raised when those commands arrive. */
    int release = g_slide.resume && group == ACTION_GROUP_BOW && type == 8 &&
                  ((action == 0 && input == 4) || (action == 1 && input == 5));
    if (roll || release) *(volatile u16 *)(command + CMD_START) = 0;
}

static void seed_slide_charge(u32 player, int level)
{
    if (g_orig_level(player) >= level) return;
    volatile float *timer = (volatile float *)(player + P_CHARGE_TIMER);
    float initial = *timer;
    unsigned low = 0, high = 240;
    while (low < high) {
        unsigned guess = (low + high) / 2;
        *timer = (float)guess;
        if (g_orig_level(player) >= level) high = guess;
        else low = guess + 1;
    }
    *timer = (float)low;
    if (g_orig_level(player) < level) *timer = initial;
}

static void cancel_slide_charge(u32 player)
{
    if (g_slide.live_charge) {
        wr32(player + P_CHARGE_TIMER, 0);
        g_bow_charge_tier(player, 0);
    }
    g_slide.live_charge = 0;
    g_slide.charge_time = 0.0f;
}

static void reset_adept_slide(void)
{
    u32 player = g_slide.player;
    if (g_slide.live_charge && player && local_player_ok(player) && slide_action(player))
        cancel_slide_charge(player);
    clear_slide();
    g_slide_shot.player = g_held_bow_charge.player = g_derived_draw_player = g_slide_scan_player = 0;
    if (g_charge_fx_player && local_player_ok(g_charge_fx_player))
        sync_bow_charge_fx(g_charge_fx_player);
    g_charge_fx_player = g_charge_fx_handle = 0;
}

static void update_slide_charge(u32 player)
{
    *(volatile float *)(player + P_CHARGE_TIMER) = g_slide.charge_time;
    seed_slide_charge(player, slide_charge_level(player));
    int level = g_orig_level(player);
    g_bow_charge_tier(player, level);
    if (level > 0) {
        g_bow_charge_flash(player);
        if (g_debug_log)
            forge_log(1, "[bowac] 滑步蓄力点亮 tick=%u 段位=%d", g_updates, level + 1);
    }
    g_slide.live_charge = 1;
}

static void enter_just_evade(u32 player)
{
    set_slide_evade(ACT_JUST_EVADE);
    if (g_slide.live_charge && slide_charge_level(player) > g_slide.charge)
        update_slide_charge(player);
}

static int start_slide(u32 player, u16 direction, int level, float charge_time)
{
    u16 travel = (u16)(slide_camera_yaw(player) + direction);
    u32 body = rd32(player + P_BODY_YAW), aim = rd32(player + P_AIM_YAW);
    set_slide_heading(player, travel);
    /* The native probe checks [actor Y + offset, actor Y + offset + span].
     * Recompute it in the requested direction and include level ground. */
    if (rdf(player + P_STAMINA) > 0.0f && g_roll_ground(player, 0, 1, -100.0f, 200.0f) == 1) {
        stop_slide_travel(player);
        g_orig_set_bow_action(player, 1, ACT_ROLL, 0);
        if (slide_action(player) == ACT_ROLL && rd8(player + P_ACTION_PHASE) == 0) {
            g_slide_shot.player = 0;
            if (!(rd16(player + P_PAD_HELD) & PAD_X)) cancel_slide_charge(player);
            begin_slide(player, ACT_ROLL, level, charge_time, travel, direction);
            g_slide.chain_tick = g_updates;
            g_slide.b_seen = 1;
            return 1;
        }
    }
    wr32(player + P_BODY_YAW, body);
    wr32(player + P_AIM_YAW, aim);
    return 0;
}

static void update_slide_input(u32 player, u16 pressed)
{
    if (!adept_slide_active() || !bow_aim_active(player)) return;
    u16 held = rd16(player + P_PAD_HELD);
    /* X can be read before the native command handler starts the next draw. */
    if ((pressed & PAD_X) && g_slide.player == player && g_basic_player == player && g_basic_next &&
            g_updates - g_slide.handoff_tick <= SLIDE_BASIC_FOLLOWUP_TICKS && slide_idle_followup(player)) {
        g_slide.basic_input_tick = g_updates;
        if (g_debug_log)
            forge_log(1, "[bowac] 滑步收尾接X tick=%u 收尾间隔=%u", g_updates, g_updates - g_slide.handoff_tick);
    }
    /* The bow's movement charge runs outside the standing charge handler. */
    if ((held & PAD_X) && act_st(player) == ACTION_GROUP_BOW &&
            act_no(player) == ACT_MOVE_CHARGE && rd8(player + P_ACTION_PHASE) != 0 &&
            hunter_style(player) == STYLE_ADEPT)
        note_held_bow_charge(player);
    if (g_slide.player != player || !g_slide.evade || !slide_action(player)) return;

    int new_b = (pressed & (u16)g_r_role()) != 0 ||
                (rd32(player + P_BOW_COMMAND) & COMMAND_B) != 0;
    int edge = new_b && !g_slide.b_seen;
    g_slide.b_seen = new_b;

    /* B cancels recovery on its input tick once the chain window opens. */
    float frame = rd8(player + P_ACTION_PHASE) != 0 ? slide_pose_frame(player, P_MOTION_FRAME) : 0.0f;
    int window = rd8(player + P_ACTION_PHASE) != 0 && frame >= SLIDE_CHAIN_START &&
                 (slide_action(player) != ACT_ROLL || rdf(player + P_MOTION_FRAME) > ROLL_JUST_EVADE_END);
    remember_slide_x(pressed | held, frame);
    if (!edge) return;
    if (window) {
        u16 direction = bow_moving(player) ? (u16)(rd16(player + P_MOVE_ANGLE) - 0x4000u) : 0x8000u;
        if (start_slide(player, direction, g_slide.charge, g_slide.charge_time) && g_debug_log)
            forge_log(1, "[bowac] 取消后摇接滑 姿势帧=%u", (unsigned)frame);
    } else if (g_debug_log && frame >= 0.0f) {
        forge_log(1, "[bowac] 接滑窗口未开 丢弃B 姿势帧=%u", (unsigned)frame);
    }
}

static int detour_charge_draw(u32 player, int variant);

static int resume_slide_charge(u32 player)
{
    stop_slide_travel(player);
    face_slide_exit(player);
    /* Match plcmd_w10_0x0010_002b: action 16/2, parameter 1. */
    u8 base_level = g_slide.charge;
    g_slide.charge = (u8)slide_charge_level(player);
    g_slide.resume = 1;
    begin_slide_handoff();
    aim_slide_charge(player);
    g_orig_set_bow_action(player, ACTION_GROUP_BOW, ACT_DRAW_CHARGE, 1);
    if (!at_charge_entry(player)) {
        g_slide.charge = base_level;
        g_slide.resume = 0;
        return 0;
    }
    g_slide.evade = g_slide.fire_queued = 0;
    if (rd8(player + P_ACTION_PHASE) == 0) detour_charge_draw(player, 0);
    return 1;
}

static int fire_slide_shot(u32 player)
{
    int level = slide_charge_level(player);
    stop_slide_travel(player);
    face_slide_exit(player);
    aim_slide_charge(player);
    g_slide.firing = 1;
    begin_slide_handoff();
    g_orig_set_bow_action(player, ACTION_GROUP_BOW, 0, 1);
    if (act_st(player) != ACTION_GROUP_BOW || act_no(player) != 0) {
        g_slide.firing = 0;
        return 0;
    }
    g_slide.evade = g_slide.live_charge = g_slide.exit_pose = g_slide.fire_queued = 0;
    if (rd8(player + P_ACTION_PHASE) == 0) {
        *(volatile float *)(player + P_CHARGE_TIMER) = g_slide.charge_time;
        seed_slide_charge(player, level);
        g_bow_charge_tier(player, g_orig_level(player));
        detour_basic_shot(player, 0);
    }
    if (g_debug_log) forge_log(1, "[bowac] 滑步收尾出箭 tick=%u", g_updates);
    return 1;
}

static int finish_slide_to_bow(u32 player, int holds_x)
{
    if (holds_x) return resume_slide_charge(player);
    return g_slide.fire_queued && fire_slide_shot(player);
}

static int scan_slide_commands(u32 player)
{
    if (!adept_slide_active()) return g_orig_scan_commands(player);
    if (!bow_aim_active(player) || hunter_style(player) != STYLE_ADEPT) {
        if (g_slide.player == player) {
            if (!g_slide.resume) cancel_slide_charge(player);
            clear_slide();
        }
        return g_orig_scan_commands(player);
    }
    if (g_slide.player != player) {
        clear_slide();
        g_slide.player = player;
    }

    if (!slide_idle_followup(player)) g_slide.exit_pose = 0;
    if (g_updates != g_slide.handoff_tick) g_slide.firing = 0;
    u16 held = rd16(player + P_PAD_HELD), pressed = rd16(player + P_PAD_PRESSED);
    int holds_x = (held & PAD_X) != 0;
    u32 commands = rd32(player + P_BOW_COMMAND);
    u32 alternate = rd32(player + P_BOW_COMMAND_ALT);
    int new_b = (commands & COMMAND_B) != 0 || (pressed & (u16)g_r_role()) != 0;
    u16 before = slide_action(player);
    u16 facing = slide_camera_yaw(player);
    u16 direction = bow_moving(player) ? (u16)(rd16(player + P_MOVE_ANGLE) - 0x4000u) : 0x8000u;
    if (g_slide.resume && !at_charge_entry(player)) {
        clear_slide();
        g_slide.player = player;
    }

    u16 group = act_st(player), action = act_no(player);
    int recent_charge = recent_bow_charge(player, group, action);
    int charge_roll = !before && new_b && group == ACTION_GROUP_BOW &&
                      (ground_bow_charge_action(action) || recent_charge) &&
                      rd8(player + P_ACTION_PHASE) != 0;
    int level = charge_roll ? g_orig_level(player) : 0;
    float charge_time = charge_roll ? rdf(player + P_CHARGE_TIMER) : 0.0f;
    if (charge_roll && recent_charge && charge_time < g_held_bow_charge.time) {
        level = g_held_bow_charge.level;
        charge_time = g_held_bow_charge.time;
    }
    if (charge_roll && g_basic_player == player && g_basic_next > level) level = g_basic_next;
    if (charge_roll && start_slide(player, direction, level, charge_time)) {
        inherit_manual_charge();
        return 1;
    }
    if (!before && new_b && (slide_shot_active(player) || shot_move_followup(player))) {
        int full = g_slide_shot.level + 1u >= weapon_stages(player);
        int next_level = full ? 0 : g_slide_shot.level;
        if (!full && g_basic_player == player && g_basic_next > next_level)
            next_level = g_basic_next;
        if (start_slide(player, direction, next_level, 0.0f)) {
            if (full && g_basic_player == player) reset_basic_chain();
            if (g_debug_log) forge_log(1, "[bowac] 离弦接滑 tick=%u", g_updates);
            return 1;
        }
    }

    if (!before && g_slide.evade) {
        if (at_drawn_idle(player)) {
            if (finish_slide_to_bow(player, holds_x)) return 1;
            cancel_slide_charge(player);
            stop_slide_travel(player);
            face_slide_exit(player);
            g_slide.evade = 0;
            if (!g_slide.exit_pose) begin_slide_handoff();
            g_slide.exit_pose = 1;
        } else if (at_charge_entry(player) && holds_x && rd8(player + P_ACTION_PHASE) == 0) {
            g_slide.charge = (u8)slide_charge_level(player);
            g_slide.evade = 0;
            g_slide.resume = 1;
            begin_slide_handoff();
        }
        if (!g_slide.resume && !g_slide.exit_pose) clear_slide();
    }

    if (before) {
        if (!g_slide.evade) {
            u16 travel = (u16)rd32(player + P_BODY_YAW);
            g_slide.player = player;
            /* The native action can enter a roll before the bow command scan. */
            int inherited = recent_bow_charge(player, rd16(player + P_PREV_ACT_ST), rd16(player + P_PREV_ACT_NO));
            int prior_level = inherited ? g_held_bow_charge.level : 0;
            float prior_time = inherited ? g_held_bow_charge.time : 0.0f;
            begin_slide(player, before, prior_level, prior_time, travel, (u16)(travel - facing));
            if (inherited) inherit_manual_charge();
        } else if (before == ACT_JUST_EVADE && g_slide.evade != before) {
            enter_just_evade(player);
        }
        float frame = rd8(player + P_ACTION_PHASE) != 0 ? slide_pose_frame(player, P_MOTION_FRAME) : 0.0f;
        remember_slide_x(held | pressed, frame);
        /* Arm the saved charge once. Its timer stays frozen until the bow resumes. */
        if (!g_slide.live_charge && (holds_x || g_slide.fire_queued)) update_slide_charge(player);
        if (rd8(player + P_ACTION_PHASE) == 2 && frame >= (float)(SLIDE_FRAMES - 1u)) {
            stop_slide_travel(player);
            face_slide_exit(player);
        } else {
            set_slide_heading(player, g_slide.travel_yaw);
        }
        wr32(player + P_BOW_COMMAND, commands & ~(COMMAND_B | COMMAND_X_EDGE));
        wr32(player + P_BOW_COMMAND_ALT, alternate & ~COMMAND_X_HELD);
    }

    u32 prior_scan = g_slide_scan_player;
    if (charge_roll || (g_slide.resume && at_charge_entry(player) && rd8(player + P_ACTION_PHASE) == 2))
        g_slide_scan_player = player;
    int result = g_orig_scan_commands(player);
    g_slide_scan_player = prior_scan;
    if (before) {
        u32 mask = COMMAND_B | COMMAND_X_EDGE;
        wr32(player + P_BOW_COMMAND, (rd32(player + P_BOW_COMMAND) & ~mask) | (commands & mask));
        wr32(player + P_BOW_COMMAND_ALT,
             (rd32(player + P_BOW_COMMAND_ALT) & ~COMMAND_X_HELD) | (alternate & COMMAND_X_HELD));
    }

    u16 after = slide_action(player);
    if (after && !before) {
        u16 travel = new_b ? (u16)(facing + direction) : (u16)rd32(player + P_BODY_YAW);
        clear_slide();
        g_slide.player = player;
        begin_slide(player, after, level, charge_time, travel, (u16)(travel - facing));
        if (charge_roll) inherit_manual_charge();
        else remember_slide_x(held | pressed, 0.0f);
        g_slide.b_seen = new_b;
        if (g_slide.evade) set_slide_heading(player, travel);
    } else if (after && before) {
        /* Keep the native J evade check ahead of an optional recovery cancel. */
        if (after == ACT_JUST_EVADE && g_slide.evade != after) enter_just_evade(player);
        else set_slide_evade(after);
        float frame = slide_pose_frame(player, P_MOTION_FRAME);
        if (!result && after == before && rd8(player + P_ACTION_PHASE) != 0 &&
                (after != ACT_ROLL || rdf(player + P_MOTION_FRAME) > ROLL_JUST_EVADE_END)) {
            if (frame < (float)(SLIDE_FRAMES - 1u)) return result;
            /* The setter commits the pending X before entering native idle. */
            detour_set_bow_action(player, 1, 0, 0);
            if (at_charge_entry(player) || (act_st(player) == ACTION_GROUP_BOW && act_no(player) == 0))
                return 1;
            if (at_drawn_idle(player)) {
                g_slide.evade = 0;
                return 1;
            }
        }
    } else if (before) {
        if (at_drawn_idle(player)) {
            if (finish_slide_to_bow(player, holds_x)) return 1;
        } else if (at_charge_entry(player)) {
            if (holds_x && rd8(player + P_ACTION_PHASE) == 0) {
                g_slide.charge = (u8)slide_charge_level(player);
                g_slide.evade = 0;
                g_slide.resume = 1;
                begin_slide_handoff();
            }
        } else {
            cancel_slide_charge(player);
            clear_slide();
        }
    }
    return result;
}

static int detour_slide_motion_init(u32 player, int channel, u32 motion, u32 flags,
                                    float blend, float start, float rate) __attribute__((pcs("aapcs-vfp")));

static int detour_slide_motion_init(u32 player, int channel, u32 motion, u32 flags,
                                    float blend, float start, float rate)
{
    if (!adept_slide_active()) return g_orig_motion_init(player, channel, motion, flags, blend, start, rate);
    int resuming = g_slide.player == player && g_slide.resume == 1 && at_charge_entry(player);
    if (channel == 0 && motion == CHARGE_CHANNEL && resuming) {
        /* Initialize the native track and its event flags at the held pose. */
        if (bow_aim_active(player)) aim_slide_charge(player);
        start = CHARGE_LOOP_FRAME;
        blend = 0.0f;
        flags &= ~MOTION_RELATIVE_FRAME;
    } else if (channel == 0 && g_slide.player == player && g_slide.exit_pose &&
               slide_handoff_active() && at_drawn_idle(player) && bow_aim_active(player)) {
        /* The custom recovery already reaches the idle pose. */
        blend = 0.0f;
    }
    return g_orig_motion_init(player, channel, motion, flags, blend, start, rate);
}

static int enter_held_charge(u32 player)
{
    if (rd8(player + P_ACTION_PHASE) != 2 || rd16(player + P_BODY_CHANNEL_ID) != CHARGE_CHANNEL ||
            rdf(player + P_LAST_POSE_FRAME) != (float)(CHARGE_CLIP_FRAMES - 1u))
        return 0;
    if (rdf(player + P_MOTION_FRAME) < CHARGE_LOOP_FRAME) {
        /* Some native call paths enter the animator directly. Reinitialize
         * the real channel at the held frame, including its event flags. */
        u32 flags = rd32(player + P_CHANNEL_OPTIONS) & ~MOTION_RELATIVE_FRAME;
        g_orig_motion_init(player, 0, CHARGE_CHANNEL, flags,
                           0.0f, CHARGE_LOOP_FRAME, rdf(player + P_MOTION_RATE));
    }
    *(volatile float *)(player + P_POSE_FRAME) = rdf(player + P_MOTION_FRAME);
    return 1;
}

static void complete_slide_charge(u32 player)
{
    if (!enter_held_charge(player)) return;
    aim_slide_charge(player);
    volatile float *timer = (volatile float *)(player + P_CHARGE_TIMER);
    *timer = g_slide.charge_time;
    seed_slide_charge(player, g_slide.charge);
    g_bow_charge_tier(player, g_orig_level(player));
    g_slide.live_charge = 0;
    g_slide.resume = 2;
    if (g_debug_log)
        forge_log(1, "[bowac] 滑步接蓄力 段位=%d 计时=%u 持续帧=%u", g_orig_level(player) + 1,
                  (unsigned)*timer, (unsigned)rdf(player + P_MOTION_FRAME));
}

static int detour_charge_draw(u32 player, int variant)
{
    if (!adept_slide_active()) return g_orig_charge_draw(player, variant);
    int seed = g_slide.resume == 1 && g_slide.player == player && at_charge_entry(player) &&
               rd8(player + P_ACTION_PHASE) == 0 && bow_aim_active(player);
    u16 previous_group = rd16(player + P_PREV_ACT_ST), previous_action = rd16(player + P_PREV_ACT_NO);
    int standing = (previous_group == 1 && previous_action == 0) ||
                   (previous_group == ACTION_GROUP_BOW && (previous_action == 11 || previous_action == 12));
    int entering = rd8(player + P_ACTION_PHASE) == 0;
    int quick_draw = !seed && (unsigned)variant <= 3u &&
                     entering && local_player_ok(player) && hunter_style(player) == STYLE_ADEPT &&
                     (!standing || bow_moving(player));
    if (seed) aim_slide_charge(player);
    if (entering && g_derived_draw_player == player) g_derived_draw_player = 0;
    if (quick_draw) {
        g_derived_draw_player = player;
        g_derived_draw_action = act_no(player);
    }
    /* 5118 is the stock follow-up draw. Keep both its preparation and its
     * transition into the normal charge loop. Variant 1 has its own table. */
    int derived = g_derived_draw_player == player && act_no(player) == g_derived_draw_action;
    int draw = derived && (variant == 0 || variant == 2) ? 3 : variant;
    int result = g_orig_charge_draw(player, draw);
    if (seed && g_slide.resume == 1) complete_slide_charge(player);
    if (entering && g_held_bow_charge.player == player) g_held_bow_charge.player = 0;
    if (act_st(player) == ACTION_GROUP_BOW && rd8(player + P_ACTION_PHASE) != 0 &&
            (rd16(player + P_PAD_HELD) & PAD_X) && bow_aim_active(player) &&
            local_player_ok(player) && hunter_style(player) == STYLE_ADEPT)
        note_held_bow_charge(player);
    if (quick_draw && g_debug_log)
        forge_log(1, "[bowac] 派生拉弓 act=16/%u 上一动作=%u/%u 槽=%04X 阶段=%u",
                  (unsigned)act_no(player), (unsigned)previous_group, (unsigned)previous_action,
                  (unsigned)rd16(player + P_BODY_CHANNEL_ID), (unsigned)rd8(player + P_ACTION_PHASE));
    return result;
}

static void sample_slide_pose(PoseTrack *track, unsigned direction, unsigned component, float time)
{
    unsigned prev = (unsigned)time;
    unsigned next = prev < SLIDE_FRAMES - 1u ? prev + 1u : prev;
    const int16_t *a = slide_frames[direction][prev][component];
    const int16_t *b = slide_frames[direction][next][component];
    unsigned usage = slide_usages[component];
    float phase = time - (float)prev;
    float scale = usage ? 1.0f / 64.0f : 1.0f / 4096.0f;
    int hemisphere = 1;
    if (!usage) {
        int dot = a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];
        if (dot < 0) hemisphere = -1;
    }
    for (unsigned i = 0; i < 4; ++i)
        track->value[i] = (a[i] + (b[i] * hemisphere - a[i]) * phase) * scale;
    if (!usage) normalize_rotation(track->value);
}

static int load_slide_charge_pose(u32 player)
{
    u32 bank = rd32(player + P_BOW_MOTION_BANK);
    if (!g_sample_rotation || !pose_bank_readable(bank, CHARGE_MOTION_SLOT + 2u)) return 0;
    for (unsigned clip = 0; clip < 3; ++clip) {
        u32 record = g_motion_record(bank, CHARGE_MOTION_SLOT + clip);
        if (!mem_ok(record, 16, MEM_READ) || rd32(record + 8) != CHARGE_CLIP_FRAMES ||
                rd32(record + 12) != CHARGE_LOOP_FRAME)
            return 0;
        u32 tracks = rd32(record), count = rd32(record + 4);
        /* The stock clip also contains its travel track (bone 255). */
        if (count < SLIDE_COMPONENTS || count > 64u || !mem_ok(tracks, count * sizeof(PoseTrack), MEM_READ)) return 0;
        for (unsigned i = 0; i < SLIDE_COMPONENTS; ++i) {
            PoseTrackRef *saved = &g_slide_charge_tracks[clip][i];
            if (pose_track_matches(saved, tracks, count)) continue;
            u32 key = ((u32)slide_bones[i] << 24) | ((u32)slide_usages[i] << 8);
            unsigned j = 0;
            while (j < count && (rd32(tracks + j * sizeof(PoseTrack)) & 0xFF00FF00u) != key) ++j;
            if (j == count || !save_pose_track(saved, tracks + j * sizeof(PoseTrack))) return 0;
        }
    }
    return 1;
}

static void mix_slide_pose(PoseTrack *pose, Rotation target, unsigned usage, float amount)
{
    if (usage) {
        for (unsigned i = 0; i < 3; ++i)
            pose->value[i] += (target.value[i] - pose->value[i]) * amount;
    } else {
        Rotation current;
        for (unsigned i = 0; i < 4; ++i) current.value[i] = pose->value[i];
        mix_rotation(&current, target, amount);
        normalize_rotation(current.value);
        for (unsigned i = 0; i < 4; ++i) pose->value[i] = current.value[i];
    }
}

static unsigned slide_clip(u16 direction)
{
    static const u8 clip_for_direction[4] = {0, 3, 2, 1};
    return clip_for_direction[(u16)(direction + 0x2000u) >> 14];
}

static u32 render_slide_pose(u32 player, u32 (*original)(u32))
{
    if (!adept_slide_active() || player != g_slide.player || !bow_aim_active(player))
        return original(player);
    int sliding = g_slide.evade && slide_action(player);
    int charging = !sliding && g_slide.resume && at_charge_entry(player);
    int settling = !sliding && !charging && slide_exit_pose(player);
    int handoff = (charging || settling) && slide_handoff_active();
    float raw = rdf(player + P_POSE_FRAME);
    int native_charge = charging && g_slide.resume == 2 &&
                        rd16(player + P_BODY_CHANNEL_ID) == CHARGE_CHANNEL &&
                        raw >= CHARGE_LOOP_FRAME && raw < CHARGE_CLIP_FRAMES;
    if (!sliding && !settling && !charging) return original(player);

    float time = sliding ? slide_pose_frame(player, P_POSE_FRAME) : 0.0f;
    if (sliding && rd8(player + P_ACTION_PHASE) == 0) time = 0.0f;

    u16 slot = rd16(player + P_BODY_CHANNEL_ID);
    int keep_last = handoff && g_slide.last_pose_mask && slot == 0xFFFFu;
    u32 map, cache, bones;
    g_slide.pose_tick = g_updates;
    g_slide.pose_tracks = 0;
    if (time < 0.0f || !(keep_last ?
            rd32(player + P_CHANNEL_COUNT) && read_body_cache_storage(player, &map, &cache, &bones) :
            read_body_cache(player, &map, &cache, &bones)))
        return settling ? render_aim_pose(player, original) : original(player);

    if (handoff && !keep_last && g_slide.handoff_pose_tick == ~0u)
        g_slide.handoff_pose_tick = g_updates;

    /* Blend the authored recovery into the actual destination once. */
    float recovery = sliding ?
        slide_ease((time - SLIDE_RISE_START) / (SLIDE_FRAMES - 1u - SLIDE_RISE_START)) : 1.0f;
    int held_pose = (charging || (g_slide.live_charge && recovery > 0.0f)) &&
                    load_slide_charge_pose(player);
    if (charging && !held_pose && !g_slide.last_pose_mask) return original(player);
    float idle = held_pose || keep_last ? 0.0f : recovery;
    float carry = 0.0f;
    if (handoff) {
        carry = keep_last || (charging && !held_pose) ? 1.0f :
            1.0f - slide_ease((float)(g_updates - g_slide.handoff_pose_tick) / SLIDE_HANDOFF_TICKS);
    }
    if (sliding) {
        g_slide.last_pose_mask = 0;
        g_slide.last_pose_slot = slot;
    }
    float pitch_weight = 0.0f;
    unsigned pitch_clip = 0;
    if (idle > 0.0f && (!g_sample_rotation || !load_aim_tracks(rd32(player + P_BOW_MOTION_BANK)))) {
        if (settling) return render_aim_pose(player, original);
        idle = 0.0f;
    }
    if (held_pose || idle > 0.0f) {
        float pitch = 0.0f;
        u32 saved_pitch = rd32(player + P_AIM_PITCH_MIRROR);
        u32 view_pitch = g_aim.pitch, yaw;
        if (held_pose) g_aim_from_camera(player, &view_pitch, &yaw);
        g_seed_aim_pitch(player, view_pitch, &pitch);
        wr32(player + P_AIM_PITCH_MIRROR, saved_pitch);
        pitch_clip = pitch < 0.0f ? 2u : 1u;
        pitch_weight = (pitch < 0.0f ? -pitch : pitch) * 0.01f;
        if (!(pitch_weight >= 0.0f && pitch_weight <= 1.0f)) pitch_weight = 0.0f;
    }

    float idle_upper = sliding && idle > 0.0f ?
        slide_ease((time - SLIDE_RISE_START) / (SLIDE_IDLE_UPPER_END - SLIDE_RISE_START)) : 0.0f;
    unsigned clip = slide_clip(g_slide.direction);
    PosePatch pose[SLIDE_COMPONENTS];
    unsigned count = 0;
    for (unsigned i = 0; i < SLIDE_COMPONENTS; ++i) {
        unsigned joint = slide_bones[i], usage = slide_usages[i];
        u8 bone = rd8(map + joint);
        if (bone == 0xFFu || bone >= bones || (keep_last && !(g_slide.last_pose_mask & (1u << i))))
            continue;
        PosePatch *patch = &pose[count++];
        PoseTrack *target = &patch->track;

        Rotation ready = {{0.0f, 0.0f, 0.0f, 1.0f}};
        if (held_pose || idle > 0.0f) {
            float frame = held_pose ? (native_charge ? raw : CHARGE_LOOP_FRAME) : 0.0f;
            u32 track = held_pose ? g_slide_charge_tracks[0][i].address :
                        (usage ? g_aim_root[0].address : g_aim_tracks[0][joint].address);
            ready = sample_aim_track(track, frame);
            if (pitch_weight > 0.0f) {
                track = held_pose ? g_slide_charge_tracks[pitch_clip][i].address :
                        (usage ? g_aim_root[pitch_clip].address : g_aim_tracks[pitch_clip][joint].address);
                Rotation pitched = sample_aim_track(track, frame);
                if (usage) {
                    for (unsigned j = 0; j < 3; ++j)
                        ready.value[j] += (pitched.value[j] - ready.value[j]) * pitch_weight;
                } else {
                    mix_rotation(&ready, pitched, pitch_weight);
                }
            }
        }
        if (charging || settling) {
            for (unsigned j = 0; j < 4; ++j) target->value[j] = ready.value[j];
            if (carry > 0.0f && (g_slide.last_pose_mask & (1u << i)))
                mix_slide_pose(target, g_slide_last_pose[i], usage, carry);
            else if (!usage)
                normalize_rotation(target->value);
        } else {
            if (idle_upper > 0.0f && !usage && joint <= 12) {
                /* Keep the upper-body blend source fixed as the legs finish rising. */
                sample_slide_pose(target, clip, i, SLIDE_RISE_START);
                mix_slide_pose(target, ready, usage, idle_upper);
            } else {
                sample_slide_pose(target, clip, i, time);
                if (held_pose || idle > 0.0f) mix_slide_pose(target, ready, usage, recovery);
            }
            for (unsigned j = 0; j < 4; ++j) g_slide_last_pose[i].value[j] = target->value[j];
            g_slide.last_pose_mask |= 1u << i;
        }
        replace_pose_cache(patch, cache + bone * BONE_CACHE_STRIDE, joint, usage);
    }

    /* The override already contains the camera pitch. */
    u32 channels = rd32(player + P_CHANNEL_COUNT);
    wr32(player + P_CHANNEL_COUNT, 1u);
    if (keep_last) *(volatile u16 *)(player + P_BODY_CHANNEL_ID) = g_slide.last_pose_slot;
    u32 result = draw_slide_model(player, original);
    if (keep_last) *(volatile u16 *)(player + P_BODY_CHANNEL_ID) = slot;
    wr32(player + P_CHANNEL_COUNT, channels);
    restore_pose_cache(pose, count);
    g_slide.pose_tracks = (u8)count;
    return result;
}

static void install_adept_slide(void)
{
    if (!g_orig_bow_input || !g_orig_scan_commands || !g_orig_level ||
            !g_orig_pose_blend || !g_orig_pose_simple)
        return;
    u32 setter = g_text + OFF_SET_BOW_ACTION;
    u32 slot = g_text + OFF_BOW_VTABLE + 760u;
    u32 ground = g_text + OFF_ROLL_GROUND;
    if (!mem_ok(slot, 4, MEM_READ) || rd32(slot) != setter ||
            !mem_ok(ground, 8, MEM_READ | MEM_EXEC) ||
            rd32(ground) != 0xE92D4070u || rd32(ground + 4) != 0xED2D8B04u)
        return;
    const u32 flash = g_text + OFF_BOW_CHARGE_FLASH;
    const u32 tier = g_text + OFF_BOW_CHARGE_TIER;
    if (!mem_ok(flash, 8, MEM_READ | MEM_EXEC) || rd32(flash) != 0xE92D48F0u || rd32(flash + 4) != 0xE24DD008u ||
            !mem_ok(tier, 8, MEM_READ | MEM_EXEC) || rd32(tier) != 0xE92D4830u || rd32(tier + 4) != 0xE1A05001u)
        return;
    const u32 rotation = g_text + OFF_BODY_ROTATION;
    const u32 draw_slot = g_text + OFF_BOW_VTABLE + 200u;
    if (!mem_ok(rotation, 8, MEM_READ | MEM_EXEC) ||
            rd32(rotation) != 0xE92D4800u || rd32(rotation + 4u) != 0xE1A0B00Du ||
            !mem_ok(draw_slot, 4, MEM_READ) || rd32(draw_slot) != g_text + OFF_DRAW_BODY)
        return;
    g_make_body_rotation = (void *)rotation;
    g_roll_ground = (RollGroundCheck)ground;
    g_bow_charge_flash = (void *)flash;
    g_bow_charge_tier = (void *)tier;
    const u32 start_fx = g_text + OFF_BOW_CHARGE_FX, stop_fx = g_text + OFF_BOW_CHARGE_STOP;
    if (mem_ok(start_fx, 8, MEM_READ | MEM_EXEC) && rd32(start_fx) == 0xE302C634u &&
            rd32(start_fx + 4u) == 0xE790000Cu && mem_ok(stop_fx, 8, MEM_READ | MEM_EXEC) &&
            rd32(stop_fx) == 0xE3510000u && rd32(stop_fx + 4u) == 0xE3A01000u) {
        g_start_charge_fx = (void *)start_fx;
        g_stop_charge_fx = (void *)stop_fx;
    }
    g_orig_set_bow_action = install("滑步收尾面向与派生", OFF_SET_BOW_ACTION, 0xE92D4070u, 0xE1A05002u, detour_set_bow_action);
    g_orig_charge_draw = install("滑步后恢复蓄力", OFF_CHARGE_DRAW, 0xE92D41F0u, 0xED2D8B0Au, detour_charge_draw);
    g_orig_draw_body = install("滑步模型绘制朝向", OFF_DRAW_BODY, 0xE92D4830u, 0xE1A04000u, detour_draw_body);
    g_orig_motion_init = install("滑步交接动画初始化", OFF_MOTION_INIT, 0xE92D4FF0u, 0xE24DD004u, detour_slide_motion_init);
    g_slide_ready = g_orig_set_bow_action && g_orig_charge_draw && g_orig_draw_body && g_orig_motion_init;
}
