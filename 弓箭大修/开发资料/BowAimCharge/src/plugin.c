/*
 * 弓箭大修 (BowAimCharge) — MHGU Switch 1.4.0 / MHGURecomp 0.21.1 / Forge 2.0.0
 *
 * 瞄准基于原版弓输入、任务相机与弩的瞄准处理。
 * 地面和平射衔接沿用 BowOverhaul 0.0.8-charge，空射按成功出箭计数。
 *
 * 已核实的对象布局（main.c 证据）：
 *   弓弹体（sub_604783C4(36,16) 分配，36 字节）
 *     +0  vtable off_617619E8      +4  弹体类型 52
 *     +8  模式 41=普通/空中        +12 属主玩家
 *     +16 射击阶段 3=空射 2=刚射 5/4/1/0 其它
 *     +17 蓄力索引 ★               +18 箭型辅助
 *   玩家对象
 *     +0x2506 (9478) act_st 动作组
 *     +0x2508 (9480) 上一个 act_st
 *     +0x250A (9482) act_no 动作号
 *     +0x2B74 (11124) f32 蓄力计时（段位 = (int)timer / 60）
 *     +0x2B72 (11122) u16 非本地蓄力索引（低 3 位）
 *     +0x13CC (5068) 状态位，bit0 = 本地玩家
 *
 * 蓄力索引 → 倍率表（projectile_bow_charge_multipliers）：0/1/2/3 = 0.4 / 1.0 / 1.5 / 1.7
 * ⇒ 索引 1 = 2 蓄，索引 2 = 3 蓄，索引 3 = 4 蓄。原版空射把 +17 硬编码成 1，所以"空中固定 2 蓄"。
 */

#include <stdint.h>

typedef unsigned int   u32;
typedef unsigned short u16;
typedef unsigned char  u8;
typedef unsigned long long u64;


/* ---------------------------------------------------------------- Forge ABI */
extern void forge_hook_create(void *out, void *target, void *detour, void **original);
extern void forge_log(int level, const char *fmt, ...);
extern u32  forge_mem_getMainTextAddr(void);

/* ImGui（cimgui 导出，宿主 runtime/forge_imgui.c 提供） */
typedef u32 ImFileHandle;

extern int  igCheckbox(const char *label, u8 *v);
extern int  igSliderInt(const char *label, int *value, int min, int max, const char *format, int flags);
extern int  igColorEdit3(const char *label, float *rgb, int flags);
extern void igIndent(float width);
extern void igUnindent(float width);
extern void igBeginDisabled(u8 disabled);
extern void igEndDisabled(void);
extern int  igCollapsingHeader_TreeNodeFlags(const char *label, int flags);
extern void igText(const char *fmt, ...);
extern ImFileHandle igImFileOpen(const char *filename, const char *mode);
extern int   igImFileClose(ImFileHandle file);
extern u64   igImFileRead(void *data, u64 size, u64 count, ImFileHandle file);
extern u64   igImFileWrite(const void *data, u64 size, u64 count, ImFileHandle file);

/* ================================================================== 地址表 */

/* 弹体创建（_DWORD *CreateObject_call(int *mgr, int *obj, char flag)） */
#define OFF_CREATE_OBJECT   0x48C4F0u
/* 蓄力段位 int f(int player) —— atlas 0x13B88CC */
#define OFF_CHARGE_LEVEL    0x11B88CCu
/* 空射弹体创建 void f(int player, int a2) —— atlas 0x13B5AE8；+17 硬编码 1 */
#define OFF_AIR_SHOT        0x11B5AE8u
/* 刚射/横斩等 unsigned f(int player, int a2) —— atlas 0x13B4D68 */
#define OFF_CHARGE_SHOT     0x11B4D68u
/* 基础射击：a2=0/1 为常规，a2=2/3 为勇气派生的基础射击。 */
#define OFF_BASIC_SHOT      0x11B3018u
#define OFF_BOW_VTABLE      0x174E9E0u
#define OFF_SCAN_COMMANDS   0x2E9D54u  /* 当前玩家的原版输入缓冲与派生扫描 */
#define OFF_READ_COMMAND    0x26D42Cu  /* 读取当前表中一条命令到临时描述符 */

/* ================================================================== 字段 */

#define P_ACTION_PHASE  0x0005u   /* sub_611B5AE8 在阶段 0 创建弹体 */
#define P_POSE_FRAME    0x0514u
#define P_MOTION_FLAGS  0x04B6u   /* 1206 bit 2 为原版动画播放完成 */
#define P_COMMAND_TABLE 0x24A8u   /* 9384 u32 当前启用的命令表 */
#define P_ACT_ST        0x2506u   /* 9478  u16 动作组 */
#define P_PREV_ACT_ST   0x2508u
#define P_ACT_NO        0x250Au   /* 9482  u16 动作号 */
#define P_ACTION_POSTURE 0x2505u   /* Native stance set by sub_60283210. */
#define P_PREV_ACT_NO   0x250Cu
#define P_WEAPON_DRAWN  0x2749u   /* 10057 bit0，sub_602A2444 */
#define P_FLAGS         0x13CCu   /* 5068  u32 bit0 = 本地玩家（sub_6027BCD0: &1） */
#define P_CHARGE_TIMER  0x2B74u   /* 11124 f32 */
#define P_CHARGE_IDX    0x2B72u   /* 11122 u16 低 3 位 */

#define OBJ_TYPE        0x04u
#define OBJ_MODE        0x08u
#define OBJ_OWNER       0x0Cu
#define OBJ_STAGE       0x10u
#define OBJ_CHARGE      0x11u
#define OBJ_KIND        0x12u

#define TYPE_BOW        52
#define MODE_AIR        41
#define STAGE_BASIC     0
#define STAGE_POWER     2
#define STAGE_AIR       3
#define STAGE_VALOR_BASIC 5

#define ACTION_GROUP_BOW 16     /* 弓动作组，包含地面与空中动作 */
#define STYLE_AERIAL     2

#define VT_WEAPON_STAGES 348    /* vtable+348(player, 28) → 武器蓄力阶数 */
#define VT_WEAPON_ARG    28
#define VT_STYLE         360    /* sub_611B1A1C：按该虚函数返回值选择风格别名表 */
#define VT_VALOR_ACTIVE  432    /* 原版段位函数用于勇气特定动作封顶 */

#define CHARGE_DIVISOR  60      /* 段位 = (int)timer / 60 */

/* ================================================================ 开关 */

#define INI_NAME   "bow_aim_charge.ini"
#define INI_MAX    512u
#define RETICLE_MIN_SIZE 50
#define RETICLE_MAX_SIZE 200
#define RETICLE_MIN_WIDTH 50
#define RETICLE_MAX_WIDTH 200
#define CAMERA_ZOOM_MIN 40
#define CAMERA_ZOOM_MAX 300
#define CAMERA_SIDE_LIMIT 200
#define IMGUI_SLIDER_CLAMP_ON_INPUT (1 << 9)

static u8 g_aim_enabled = 1;
static u8 g_reverse_ax;
static u8 g_double_dash_time;
#if BOWAC_SLIDE
static u8 g_adept_slide_enabled = 1;
static u8 g_adept_slide_reset;
#endif
static u8 g_air_progress = 1;   /* 空战蓄力递进 */
static u8 g_basic_progress = 1; /* 地面基础射击蓄力递进 */
static u8 g_debug_log;      /* 探针日志 */
static int g_reticle_size = 100;
static int g_reticle_width = 100, g_reticle_opacity = 100;
static u32 g_reticle_color = 0xFCF2DEu;
static int g_normal_zoom = 100, g_aim_zoom = 100, g_aim_offset = 100;
static u8 g_view_enabled = 1, g_sync_zoom;

/* ================================================================ 全局 */

static u32 g_text;
static u8 g_ready;

static u32 (*g_orig_create)(u32 mgr, u32 obj, char flag);
static int (*g_orig_level)(u32 player);
static void (*g_orig_air)(u32 player, int a2);
static u32 (*g_orig_basic_shot)(u32 player, int a2);
static u32 (*g_orig_power_shot)(u32 player, int a2);
static int (*g_orig_scan_commands)(u32 player);
static int (*g_orig_read_command)(u32 table, u32 command, unsigned index);

typedef struct {
    u32 player;
    int minimum, charge_cap;
    int emitted;
    u8 stage;
} BasicShot;

static BasicShot *g_basic_shot;
static u32 g_basic_player;
static int g_basic_next;
static int g_basic_final_charge;
static u16 g_basic_last_action;
static u32 g_n_basic_shots;
static u32 g_command_player;
static u8 g_command_window_logged;


static u32 g_updates;
static u32 g_save_wait;
static u8  g_ini_loaded, g_save_failed;

/* 探针计数 */
static u32 g_n_create, g_n_bowobj, g_n_air, g_n_level;
static u32 g_n_air_obj;

/* 空战递进状态 */
static u32 g_air_shot_player;
static u32 g_air_player;
static u32 g_air_count;

/* 蓄力探针的上一条本地样本 */
static u32 g_level_player;
static int g_last_timer_frames, g_last_level;

/* --------------------------------------------------------------- 读写帮助 */

static inline u32 rd32(u32 a) { return *(volatile u32 *)a; }
static inline u16 rd16(u32 a) { return *(volatile u16 *)a; }
static inline u8  rd8(u32 a)  { return *(volatile u8  *)a; }
static inline void wr8(u32 a, u8 v)   { *(volatile u8  *)a = v; }
static inline void wr32(u32 a, u32 v) { *(volatile u32 *)a = v; }

static inline float bits2f(u32 b) { union { u32 u; float f; } t; t.u = b; return t.f; }
static inline float rdf(u32 a) { return bits2f(rd32(a)); }
static inline int ptr_ok(u32 p)
{
    return p >= 0x1000u && p < 0xF0000000u && (p & 3u) == 0u;
}

/* QueryMemory 对未映射区域也返回成功，必须检查 MemoryInfo.type 和 perm。 */
enum { MEM_READ = 1, MEM_WRITE = 2, MEM_EXEC = 4 };

static int mem_ok(u32 addr, u32 size, u32 permissions)
{
    struct {
        u64 base, size;
        u32 type, attributes, permissions, ipc_refs, device_refs, padding;
    } info;
    u64 offset;

    if (!ptr_ok(addr)) return 0;
    {
        register u32 r0 __asm__("r0") = (u32)&info;
        register u32 r1 __asm__("r1") = 0;
        register u32 r2 __asm__("r2") = addr;
        __asm__ volatile("svc #6" : "+r"(r0), "+r"(r1), "+r"(r2) : : "memory");
        if (r0 != 0) return 0;
    }
    if (!info.type || (info.permissions & permissions) != permissions || addr < info.base) return 0;
    offset = (u64)addr - info.base;
    return offset <= info.size && size <= info.size - offset;
}

static int local_player_ok(u32 p)
{
    return mem_ok(p, P_CHARGE_TIMER + 4u, MEM_READ) && (rd32(p + P_FLAGS) & 1u);
}

static inline u16 act_st(u32 p) { return rd16(p + P_ACT_ST); }
static inline u16 act_no(u32 p) { return rd16(p + P_ACT_NO); }
static inline int timer_pc(u32 p) { return (int)rdf(p + P_CHARGE_TIMER) / CHARGE_DIVISOR; }

/* 调用者先验证 player；虚表和函数入口分别检查权限。 */
static u32 player_method(u32 p, u32 slot)
{
    u32 vt = rd32(p);
    u32 fn;

    if (!ptr_ok(vt) || !mem_ok(vt + slot, 4, MEM_READ)) return 0;
    fn = rd32(vt + slot);
    return mem_ok(fn, 4, MEM_EXEC) ? fn : 0;
}

static u32 weapon_stages(u32 p)
{
    int (*fn)(u32, int) = (int (*)(u32, int))player_method(p, VT_WEAPON_STAGES);
    int n = fn ? fn(p, VT_WEAPON_ARG) : 0;
    return n >= 2 && n <= 4 ? (u32)n : 0;
}

static int hunter_style(u32 p)
{
    int (*fn)(u32) = (int (*)(u32))player_method(p, VT_STYLE);
    return fn ? fn(p) : -1;
}

/* ---------------------------------------------------------- 字符串与数字 */

static int s_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

static void s_cat(char *d, const char *s, int max)
{
    int n = s_len(d), i = 0;
    while (s[i] && n + i + 1 < max) { d[n + i] = s[i]; i++; }
    d[n + i] = 0;
}

static int s_eq(const char *a, const char *b)
{
    while (*a && *b) { if (*a != *b) return 0; a++; b++; }
    return *a == 0 && *b == 0;
}

static void s_trim(char *s)
{
    int n, i = 0, k, len;
    len = s_len(s);
    while (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n') i++;
    if (i) { for (k = 0; k + i <= len; k++) s[k] = s[k + i]; }
    n = s_len(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
}

static int p_int(const char *s, int *out)
{
    int sign = 1, n = 0, any = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { sign = -1; s++; } else if (*s == '+') s++;
    while (*s >= '0' && *s <= '9') {
        int digit = *s++ - '0';
        if (n > (INT32_MAX - digit) / 10) return 0;
        n = n * 10 + digit;
        any = 1;
    }
    if (!any) return 0;
    *out = n * sign;
    return 1;
}

static int clamp_int(int value, int min, int max)
{
    return value < min ? min : value > max ? max : value;
}

static void save_number(char *text, const char *key, int value)
{
    unsigned n = value < 0 ? (unsigned)-value : (unsigned)value;
    char digits[] = {'0' + n / 100u, '0' + n / 10u % 10u, '0' + n % 10u, 0};
    s_cat(text, key, INI_MAX);
    if (value < 0) s_cat(text, "-", INI_MAX);
    s_cat(text, digits + (n < 100u) + (n < 10u), INI_MAX);
}

static int parse_rgb(const char *s, u32 *color)
{
    if (*s == '#') ++s;
    u32 rgb = 0;
    for (unsigned i = 0; i < 6; ++i) {
        unsigned digit = (unsigned char)*s++;
        if (digit >= '0' && digit <= '9') digit -= '0';
        else if ((digit | 0x20u) >= 'a' && (digit | 0x20u) <= 'f') digit = (digit | 0x20u) - 'a' + 10u;
        else return 0;
        rgb = (rgb << 4) | digit;
    }
    if (*s) return 0;
    *color = rgb;
    return 1;
}

/* ------------------------------------------------------------------ 设置 */

static void settings_load(void)
{
    char buf[INI_MAX];
    char line[96];
    ImFileHandle f;
    u64 got;
    int i, ln = 0, e;

    g_ini_loaded = 1;
    f = igImFileOpen(INI_NAME, "rb");
    if (!f) {
        forge_log(1, "[bowac] 没有 %s，用默认值", INI_NAME);
        return;
    }
    got = igImFileRead(buf, 1, (u64)(INI_MAX - 2), f);
    igImFileClose(f);
    if ((int)got <= 0) return;
    buf[(int)got] = 0;

    for (i = 0; i <= (int)got; i++) {
        char c = (i < (int)got) ? buf[i] : '\n';
        if (c != '\n') {
            if (ln < (int)sizeof line - 1) line[ln++] = c;
            continue;
        }
        line[ln] = 0;
        ln = 0;
        s_trim(line);
        if (line[0] == 0 || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        for (e = 0; line[e] && line[e] != '='; e++) { }
        if (!line[e]) continue;
        line[e] = 0;
        {
            char *val;
            int iv = 0;
            s_trim(line);
            val = line + e + 1;
            s_trim(val);
            if (s_eq(line, "reticle_color")) {
                parse_rgb(val, &g_reticle_color);
                continue;
            }
            if (!p_int(val, &iv)) continue;
            if (s_eq(line, "aim_toggle")) g_aim_enabled = iv ? 1 : 0;
            else if (s_eq(line, "air_progress")) g_air_progress = iv ? 1 : 0;
            else if (s_eq(line, "basic_progress")) g_basic_progress = iv ? 1 : 0;
#if BOWAC_SLIDE
            else if (s_eq(line, "adept_slide")) g_adept_slide_enabled = iv != 0;
#endif
            else if (s_eq(line, "reverse_ax")) g_reverse_ax = iv != 0;
            else if (s_eq(line, "double_dash_time")) g_double_dash_time = iv != 0;
            else if (s_eq(line, "debug_log")) g_debug_log = iv ? 1 : 0;
            else if (s_eq(line, "reticle_size"))
                g_reticle_size = clamp_int(iv, RETICLE_MIN_SIZE, RETICLE_MAX_SIZE);
            else if (s_eq(line, "reticle_width"))
                g_reticle_width = clamp_int(iv, RETICLE_MIN_WIDTH, RETICLE_MAX_WIDTH);
            else if (s_eq(line, "reticle_opacity"))
                g_reticle_opacity = clamp_int(iv, 0, 100);
            else if (s_eq(line, "camera_normal_zoom"))
                g_normal_zoom = clamp_int(iv, CAMERA_ZOOM_MIN, CAMERA_ZOOM_MAX);
            else if (s_eq(line, "camera_aim_zoom"))
                g_aim_zoom = clamp_int(iv, CAMERA_ZOOM_MIN, CAMERA_ZOOM_MAX);
            else if (s_eq(line, "camera_aim_offset"))
                g_aim_offset = clamp_int(iv, -CAMERA_SIDE_LIMIT, CAMERA_SIDE_LIMIT);
            else if (s_eq(line, "camera_adjustment")) g_view_enabled = iv != 0;
            else if (s_eq(line, "camera_sync_zoom")) g_sync_zoom = iv != 0;
        }
    }
    forge_log(1, "[bowac] 读取 %s：点按瞄准=%d 空战递进=%d 基础射击递进=%d 调试日志=%d",
              INI_NAME, (int)g_aim_enabled, (int)g_air_progress, (int)g_basic_progress, (int)g_debug_log);
#if BOWAC_SLIDE
    forge_log(1, "[bowac] 武士道滑步 %s", g_adept_slide_enabled ? "开启" : "关闭");
#endif
}

static void settings_save(void)
{
    char text[INI_MAX];
    ImFileHandle f;
    u64 wrote;
    int n;

    if (g_save_failed) return;
    text[0] = 0;
    s_cat(text, "aim_toggle=", (int)sizeof text);
    s_cat(text, g_aim_enabled ? "1" : "0", (int)sizeof text);
    s_cat(text, "\nair_progress=", (int)sizeof text);
    s_cat(text, g_air_progress ? "1" : "0", (int)sizeof text);
    s_cat(text, "\nbasic_progress=", (int)sizeof text);
    s_cat(text, g_basic_progress ? "1" : "0", (int)sizeof text);
#if BOWAC_SLIDE
    s_cat(text, "\nadept_slide=", (int)sizeof text);
    s_cat(text, g_adept_slide_enabled ? "1" : "0", (int)sizeof text);
#endif
    s_cat(text, "\nreverse_ax=", (int)sizeof text);
    s_cat(text, g_reverse_ax ? "1" : "0", (int)sizeof text);
    s_cat(text, "\ndouble_dash_time=", (int)sizeof text);
    s_cat(text, g_double_dash_time ? "1" : "0", (int)sizeof text);
    s_cat(text, "\ndebug_log=", (int)sizeof text);
    s_cat(text, g_debug_log ? "1" : "0", (int)sizeof text);
    char rgb_text[7];
    static const char hex[] = "0123456789ABCDEF";
    for (unsigned i = 0; i < 6; ++i)
        rgb_text[i] = hex[(g_reticle_color >> (20 - i * 4)) & 15u];
    rgb_text[6] = 0;
    save_number(text, "\nreticle_size=", g_reticle_size);
    save_number(text, "\nreticle_width=", g_reticle_width);
    save_number(text, "\nreticle_opacity=", g_reticle_opacity);
    save_number(text, "\ncamera_normal_zoom=", g_normal_zoom);
    save_number(text, "\ncamera_aim_zoom=", g_aim_zoom);
    save_number(text, "\ncamera_aim_offset=", g_aim_offset);
    save_number(text, "\ncamera_adjustment=", g_view_enabled);
    save_number(text, "\ncamera_sync_zoom=", g_sync_zoom);
    s_cat(text, "\nreticle_color=", (int)sizeof text);
    s_cat(text, rgb_text, (int)sizeof text);
    s_cat(text, "\n", (int)sizeof text);
    n = s_len(text);

    f = igImFileOpen(INI_NAME, "wb");
    if (!f) {
        g_save_failed = 1;
        forge_log(2, "[bowac] 打不开 %s，设置未保存", INI_NAME);
        return;
    }
    wrote = igImFileWrite(text, 1, (u64)n, f);
    igImFileClose(f);
    if ((int)wrote != n) {
        g_save_failed = 1;
        forge_log(2, "[bowac] 写 %s 只写了 %d/%d 字节", INI_NAME, (int)wrote, n);
    }
}

static void mark_save(void)
{
    g_save_wait = 1;
}

/* ================================================================= 探针日志 */

/* 只在开关打开时打；前 8 次全打，之后每 240 次打一次，避免刷盘拖帧 */
static int want_log(u32 n)
{
    if (!g_debug_log) return 0;
    return n <= 8u || (n % 240u) == 0u;
}

static int obj_is_arrow(u32 obj)
{
    if (!mem_ok(obj, 36u, MEM_READ)) return 0;
    if (rd32(obj + OBJ_TYPE) != TYPE_BOW) return 0;
    return rd32(obj + OBJ_MODE) == MODE_AIR;
}

/* 五组准备/射击动作，见 atlas 的 projectile_bow_air_action_routes。 */
static int air_chain_active(u32 p)
{
    u16 action = act_no(p);
    return act_st(p) == ACTION_GROUP_BOW &&
           ((action >= 21 && action <= 26) || (action >= 63 && action <= 66));
}

static void reset_air_chain(void)
{
    g_air_player = 0;
    g_air_count = 0;
}

/* sub_602731B4 和 sub_6026D018 写入的 32 字节临时命令描述符。 */
enum {
    CMD_GROUP = 0, CMD_ACTION = 2, CMD_TYPE = 6, CMD_INPUT = 8,
    CMD_START = 24, CMD_END = 26, CMD_PRE = 28
};

static int power_followup_action(u16 action)
{
    return action == 20 || action == 37 || action == 50 || action == 54 || action == 55;
}

#if BOWAC_SLIDE
static int slide_keeps_basic_chain(u32 player);
#endif

static int basic_chain_active(u32 player)
{
    u16 action = act_no(player);
    if (rd32(player) != g_text + OFF_BOW_VTABLE || !(rd8(player + P_WEAPON_DRAWN) & 1u)) return 0;
#if BOWAC_SLIDE
    if (slide_keeps_basic_chain(player)) return 1;
#endif
    if (act_st(player) != ACTION_GROUP_BOW) return 0;
    if (g_basic_final_charge) return action == g_basic_last_action || power_followup_action(action);
    return action <= 7 || action == 13 || (action >= 51 && action <= 53);
}

static void reset_basic_chain(void)
{
    g_basic_player = 0;
    g_basic_next = 0;
    g_basic_final_charge = 0;
    g_basic_last_action = 0;
    g_n_basic_shots = 0;
    g_command_window_logged = 0;
}

#if BOWAC_SLIDE
static int scan_slide_commands(u32 player);
static void allow_charge_roll(u32 table, u32 command);
#endif

static int detour_scan_commands(u32 player)
{
    u32 previous = g_command_player;
    int result;

    g_command_player = 0;
    if (g_basic_progress && g_orig_read_command && player == g_basic_player && local_player_ok(player) &&
            act_st(player) == ACTION_GROUP_BOW && act_no(player) == g_basic_last_action &&
            rd8(player + P_ACTION_PHASE) == 1)
        g_command_player = player;
#if BOWAC_SLIDE
    result = scan_slide_commands(player);
#else
    result = g_orig_scan_commands(player);
#endif
    g_command_player = previous;
    return result;
}

static int detour_read_command(u32 table, u32 command, unsigned index)
{
    int result = g_orig_read_command(table, command, index);
#if BOWAC_SLIDE
    if (result == 1) allow_charge_roll(table, command);
#endif
    u32 player = g_command_player;
    u16 group, action, type, start, earlier;
    int next_draw;

    if (result != 1 || !player || player != g_basic_player || rd32(player + P_COMMAND_TABLE) != table ||
            act_st(player) != ACTION_GROUP_BOW || act_no(player) != g_basic_last_action)
        return result;
    group = rd16(command + CMD_GROUP);
    action = rd16(command + CMD_ACTION);
    type = rd16(command + CMD_TYPE);
    next_draw = group == ACTION_GROUP_BOW && type == 8 && rd32(command + CMD_INPUT) == 0 &&
                (action == 2 || action == 5 || action == 53);

    /* 顶蓄后拦住下一次拉弓和自动回到蓄力的别名，刚射等命令照旧扫描。 */
    if (g_basic_final_charge && !(rd8(player + P_MOTION_FLAGS) & 4u) &&
            (next_draw || (group == 0x8010u && action == 241 && type == 19))) {
        if (g_debug_log && !g_command_window_logged) {
            g_command_window_logged = 1;
            forge_log(1, "[bowac] 顶蓄收势 act=16/%u 等待原版动画完成", (unsigned)g_basic_last_action);
        }
        return 0;
    }

    if (!g_basic_next || !next_draw || rd16(command + CMD_END) != 0) return result;
    start = rd16(command + CMD_START);
    if (start != 22 && start != 40) return result;
    earlier = start == 22 ? 16 : 28;
    *(volatile u16 *)(command + CMD_START) = earlier;
    if (rd16(command + CMD_PRE) < 12u) *(volatile u16 *)(command + CMD_PRE) = 12;
    if (g_debug_log && !g_command_window_logged) {
        g_command_window_logged = 1;
        forge_log(1, "[bowac] 连射输入 act=16/%u 拉弓=%u→%u 预输入=%u",
                  (unsigned)g_basic_last_action, (unsigned)start, (unsigned)earlier,
                  (unsigned)rd16(command + CMD_PRE));
    }
    return result;
}

static u32 detour_power_followup(u32 player, int variant)
{
    u16 action, previous_action;
    BasicShot shot;
    BasicShot *previous;
    u32 result;

    if (!g_basic_final_charge || player != g_basic_player || !local_player_ok(player) ||
            rd8(player + P_ACTION_PHASE) != 0 || act_st(player) != ACTION_GROUP_BOW ||
            rd16(player + P_PREV_ACT_ST) != ACTION_GROUP_BOW)
        return g_orig_power_shot(player, variant);
    action = act_no(player);
    previous_action = rd16(player + P_PREV_ACT_NO);
    if (!((variant == 1 && action == 37) || (variant == 2 && action == 50) || (variant == 3 && action == 55)) ||
            (previous_action != g_basic_last_action && previous_action != 20 && previous_action != 54))
        return g_orig_power_shot(player, variant);

    shot.player = player;
    shot.minimum = g_basic_final_charge;
    shot.charge_cap = 3;
    shot.emitted = -1;
    shot.stage = STAGE_POWER;
    previous = g_basic_shot;
    g_basic_shot = &shot;
    result = g_orig_power_shot(player, variant);
    g_basic_shot = previous;
    if (g_debug_log && shot.emitted >= 0)
        forge_log(1, "[bowac] 顶蓄接刚射 act=16/%u 出箭=%d", (unsigned)action, shot.emitted + 1);
    reset_basic_chain();
    return result;
}

static u32 detour_basic_shot(u32 player, int variant)
{
    BasicShot shot;
    BasicShot *previous;
    u32 result, stages;
    u16 action;

    if (!g_basic_progress || !g_orig_level || !g_orig_create || (unsigned)variant > 3u ||
            !local_player_ok(player) || act_st(player) != ACTION_GROUP_BOW)
        return g_orig_basic_shot(player, variant);

    action = act_no(player);
    if (action != (u16)(variant < 2 ? variant : variant + 49))
        return g_orig_basic_shot(player, variant);
    if (rd8(player + P_ACTION_PHASE) != 0) {
        if (player == g_basic_player && g_basic_next && (rd8(player + P_MOTION_FLAGS) & 4u))
            reset_basic_chain();
        return g_orig_basic_shot(player, variant);
    }

    if (action == 51) {
        int (*valor_active)(u32) = (int (*)(u32))player_method(player, VT_VALOR_ACTIVE);
        if (!valor_active) return g_orig_basic_shot(player, variant);
        stages = valor_active(player) ? 4u : 3u;
    } else {
        stages = weapon_stages(player);
        if (!stages) return g_orig_basic_shot(player, variant);
    }

    if (g_basic_player != player) reset_basic_chain();
    shot.player = player;
    shot.charge_cap = (int)stages - 1;
    shot.minimum = g_basic_next < shot.charge_cap ? g_basic_next : shot.charge_cap;
    shot.emitted = -1;
    shot.stage = variant < 2 ? STAGE_BASIC : STAGE_VALOR_BASIC;
    previous = g_basic_shot;
    g_basic_shot = &shot;
    result = g_orig_basic_shot(player, variant);
    g_basic_shot = previous;

    if (shot.emitted >= 0) {
        g_basic_player = player;
        g_basic_last_action = action;
        g_basic_final_charge = shot.emitted == shot.charge_cap ? shot.emitted : 0;
        g_basic_next = g_basic_final_charge ? 0 : shot.emitted + 1;
        g_command_window_logged = 0;
        if (g_debug_log && (++g_n_basic_shots <= 24u || g_n_basic_shots % 240u == 0u))
            forge_log(1, "[bowac] 基础射击 第%u箭 act=16/%u 风格=%d 连射下限=%d 出箭=%d 下一箭=%d 上限=%u",
                      g_n_basic_shots, (unsigned)action, hunter_style(player), shot.minimum + 1,
                      shot.emitted + 1, g_basic_next + 1, stages);
        if (g_basic_final_charge) g_n_basic_shots = 0;
    }
    return result;
}

/* 在原版读取弹体参数前更新蓄力索引。计数在创建成功后推进。 */
static u32 detour_create_object(u32 mgr, u32 obj, char flag)
{
    u32 owner, stages;
    u8 stage, index;
    int style, log_air;

    g_n_create++;
    if (!g_debug_log && !g_air_shot_player && !g_basic_shot) return g_orig_create(mgr, obj, flag);
    if (!obj_is_arrow(obj)) return g_orig_create(mgr, obj, flag);

    g_n_bowobj++;
    owner = rd32(obj + OBJ_OWNER);
    stage = rd8(obj + OBJ_STAGE);
    index = rd8(obj + OBJ_CHARGE);
    BasicShot *shot = g_basic_shot;
    if (shot && owner == shot->player && stage == shot->stage) {
        u32 created = g_orig_create(mgr, obj, flag);
        if (created && shot->emitted < 0 && index <= shot->charge_cap) shot->emitted = index;
        return created;
    }
    if (stage != STAGE_AIR) {
        if (want_log(g_n_bowobj) && local_player_ok(owner)) {
            forge_log(1, "[bowac] 其它弓弹体 owner=%08X act=%u/%u stage=%u 索引=%u 模式=%u",
                      owner, (unsigned)act_st(owner), (unsigned)act_no(owner),
                      (unsigned)stage, (unsigned)index, (unsigned)rd32(obj + OBJ_MODE));
        }
        return g_orig_create(mgr, obj, flag);
    }
    if (!local_player_ok(owner)) return g_orig_create(mgr, obj, flag);

    ++g_n_air_obj;
    log_air = g_debug_log && (g_n_air_obj <= 24u || g_n_air_obj % 240u == 0u);
    if (!log_air && owner != g_air_shot_player) return g_orig_create(mgr, obj, flag);
    stages = weapon_stages(owner);
    style = hunter_style(owner);
    if (log_air) {
        forge_log(1, "[bowac] 空射弹体 owner=%08X act=%u/%u stage=%u 索引=%u 箭型=%u 计时=%d 阶数=%u 风格=%d",
                  owner, (unsigned)act_st(owner), (unsigned)act_no(owner), (unsigned)stage,
                  (unsigned)index, (unsigned)rd8(obj + OBJ_KIND), timer_pc(owner), stages, style);
    }

    if (owner == g_air_shot_player && style == STYLE_AERIAL && air_chain_active(owner) &&
            index == 1u && stages && mem_ok(obj, 36u, MEM_WRITE)) {
        u32 shot, level, created;

        if (g_air_player != owner) reset_air_chain();
        shot = g_air_count < 3u ? g_air_count + 1u : 3u;
        level = shot < stages ? shot : stages - 1u;
        if (level != index) wr8(obj + OBJ_CHARGE, (u8)level);
        created = g_orig_create(mgr, obj, flag);
        if (created) {
            g_air_player = owner;
            g_air_count = shot;
            if (log_air)
                forge_log(1, "[bowac] 空战递进 第%u箭 索引=%u→%u 阶数=%u",
                          shot, (unsigned)index, level, stages);
        }
        return created;
    }
    return g_orig_create(mgr, obj, flag);
}

/* ============================================================ 蓄力段位函数 */

/*
 * 指针 vtable+2024 == 本函数，每帧被 HUD / 状态机调用。
 * 连射保底只在基础射击的原函数内生效，手动蓄力计时和其他射击路径照旧。
 */
static int detour_charge_level(u32 player)
{
    int r = g_orig_level(player);

    g_n_level++;
    if (g_basic_shot && player == g_basic_shot->player && r >= 0 && r < g_basic_shot->minimum)
        return g_basic_shot->minimum;
    if (g_debug_log && local_player_ok(player)) {
        int frames = (int)rdf(player + P_CHARGE_TIMER);
        int step = frames / CHARGE_DIVISOR;
        u16 group = act_st(player), action = act_no(player);
        if (player != g_level_player || step != g_last_timer_frames / CHARGE_DIVISOR || r != g_last_level)
            forge_log(1, "[bowac] 段位=%d 计时=%d act=%u/%u 非本地索引=%u",
                      r, step, (unsigned)group, (unsigned)action,
                      (unsigned)(rd16(player + P_CHARGE_IDX) & 7u));
        g_level_player = player;
        g_last_timer_frames = frames;
        g_last_level = r;
    }
    return r;
}

/* ================================================================= 各射击点 */

static void detour_air_shot(u32 player, int a2)
{
    g_n_air++;
    if (want_log(g_n_air_obj + 1u) && local_player_ok(player) && rd8(player + P_ACTION_PHASE) == 0u)
        forge_log(1, "[bowac] 空射入口 a2=%d act=%u/%u 计时=%d",
                  a2, (unsigned)act_st(player), (unsigned)act_no(player), timer_pc(player));
    u32 previous_shot_player = g_air_shot_player;
    g_air_shot_player = g_air_progress ? player : 0;
    g_orig_air(player, a2);
    g_air_shot_player = previous_shot_player;
}


/* ------------------------------------------------------------ Forge 入口 */

__attribute__((visibility("default"))) void forge_onLoad(void *params);
__attribute__((visibility("default"))) void forge_onInit(void);
__attribute__((visibility("default"))) void forge_onUpdate(float dt);
__attribute__((visibility("default"))) void forge_onImGuiRender(void);

void forge_onLoad(void *params)
{
    volatile u16 *ver;
    char *dst;
    static const char name[] = "弓箭大修";
    u32 i;

    if (!params) return;
    ver = (volatile u16 *)params;
    /* 声明 Forge >= 1.5.1：宿主只在「要求高于自身」时拒绝，2.0.0 正常加载 */
    ver[0] = 1;
    ver[1] = 5;
    ver[2] = 1;
    dst = (char *)params + 6;
    for (i = 0; i + 1 < sizeof(name) && name[i]; i++) dst[i] = name[i];
    dst[i] = 0;
}

static void *install(const char *label, u32 off, u32 first, u32 second, void *detour)
{
    u32 target = g_text + off;
    u32 slot[6];
    void *original = 0;

    if (!mem_ok(target, 8, MEM_READ | MEM_EXEC) || rd32(target) != first || rd32(target + 4u) != second) {
        forge_log(3, "[bowac] %s 入口指令与 MHGU 1.4.0 不符（main+0x%X）", label, off);
        return 0;
    }
    forge_hook_create(slot, (void *)target, detour, &original);
    if (!original) {
        forge_log(3, "[bowac] %s 钩子失败（main+0x%X）", label, (unsigned)off);
        return 0;
    }
    forge_log(1, "[bowac] %s 就绪（main+0x%X）", label, (unsigned)off);
    return original;
}

#define OFF_SET_DASH_TIMER  0x2A70D0u
#define OFF_DASH_ITEM_CALL  0x2FBBF0u

typedef u32 (*SetDashTimer)(u32 player, int apply, float duration) __attribute__((pcs("aapcs-vfp")));
static SetDashTimer g_orig_set_dash_timer;

static u32 __attribute__((pcs("aapcs-vfp"))) detour_set_dash_timer(u32 player, int apply, float duration)
{
    /* The two potions share this call site. Food, mushrooms and other
     * effects also use the setter, but arrive through different callers. */
    if (g_double_dash_time &&
            (u32)__builtin_return_address(0) == g_text + OFF_DASH_ITEM_CALL + 4u &&
            local_player_ok(player))
        duration *= 2.0f;
    return g_orig_set_dash_timer(player, apply, duration);
}

#define OFF_PLAYER_INPUT    0x27CA28u
#define OFF_BOW_INPUT       0x11B1DC8u
#define OFF_R_ROLE          0x65F93Cu
#define OFF_AIM_INPUT       0x2A07A8u
#define OFF_NATIVE_CAN_AIM  0x2A784Cu
#define OFF_TURN_TO_HEADING 0x298E64u
#define OFF_AIM_ANGLES      0x2A740Cu
#define OFF_AIM_FROM_CAMERA 0x2A02C4u
#define OFF_SEED_AIM_PITCH  0x2A1970u
#define OFF_QUEST_CAMERA    0x2225Cu
#define OFF_CAMERA_LOOKAT   0x1C33Cu
#define OFF_GUIDE_EFFECT    0x456D00u
#define OFF_EFFECT_OWNER    0x4A1B6Cu
#define OFF_HUD_HIDDEN      0x552F00u
#define OFF_OPTIONS_PTR     0x188CA48u
#define OFF_CAMERA_MGR_PTR  0x184D750u
#define OFF_QUEST_CAMERA_VT 0x1730D0Cu

#define OPT_AIM_CAMERA      0x69u
#define OPT_BOW_CONTROLS    0x6Cu
#define CAM_MGR_ACTIVE      0x54u
#define CAM_EYE             0x40u
#define CAM_UP              0x50u
#define CAM_TARGET          0x60u
#define CAM_FOLLOW_PLAYER   0x85Cu
#define CAM_PITCH_TARGET    0x9E8u
#define CAM_YAW_TARGET      0x9ECu
#define CAM_AIM_ACTIVE      0xA98u
#define CAM_AIM_KIND        0xA9Cu
#define CAM_AIM_BOW         1u
#define CAM_GAME_TICK       28u
#define SHOULDER_TICKS      16.0f
#define SHOULDER_DISTANCE   320.0f
#define SHOULDER_OFFSET     80.0f
#define AIM_FOCUS_DISTANCE  1400.0f
#define P_BODY_YAW          0x0FECu
#define P_MOVE_ANGLE        0x140Cu
#define P_MOVE_MAGNITUDE    0x1410u
#define P_BOW_COMMAND       0x1414u
#define P_BOW_COMMAND_EDGE  0x141Cu
#define P_BOW_COMMAND_ALT   0x1424u
#define P_AIM_YAW           0x14A0u
#define P_AIM_PITCH         0x14B8u
#define P_AIM_PITCH_MIRROR  0x14BCu
#define BOW_COMMAND_AIM     (1u << 28)
#define BOW_COMMAND_AIM_EDGE (1u << 5)  /* Native command 0x45 in its third word. */
#define BOW_COMMAND_LOWER   (1u << 19)
#define AIM_INPUT_BOW       3u
#define BOW_POSE_TICKS      8.0f
#define P_WORLD_POSITION    0x40u
#define P_DRAWN             0x114Cu
#define ACT_ROLL            6
#define ACT_JUST_EVADE      171
#define ACT_GROUP_HIT       64
#define P_PAD_HELD          0x13F4u
#define P_PAD_PREVIOUS      0x13F6u
#define P_PAD_PRESSED       0x13F8u
#define P_PAD_STATE         0x13FCu
#define P_PAD_PREV_STATE    0x1400u
#define P_PAD_NEW_STATE     0x1404u
#define PAD_X               0x0020u
#define PAD_A               0x0100u
#define PAD_WEAPON_R        0x8000u  /* MHGURecomp's split WeaponR binding */
#define BOW_GUIDE_LINE      4u
#define BOW_ARC_RING_FIRST  5u
#define BOW_ARC_RING_LAST   7u
#define EFFECT_VISIBLE      449u

typedef struct { float x, y; } AimPoint;
extern int igButton(const char *label, AimPoint size);
typedef struct {
    u32 id, flags;
    AimPoint position, size;
} AimViewport;

extern const AimViewport *igGetMainViewport(void);
extern void *igGetForegroundDrawList_Nil(void);
extern void ImDrawList_PathArcTo(void *list, AimPoint center, float radius, float start, float end, int segments);
extern void ImDrawList_PathStroke(void *list, u32 color, float thickness, int flags);
extern void ImDrawList_AddCircleFilled(void *list, AimPoint center, float radius, u32 color, int segments);

static u32 (*g_orig_player_input)(u32);
static u32 (*g_orig_bow_input)(u32);
static u32 (*g_orig_quest_camera)(u32, int);
static u32 (*g_orig_camera_lookat)(u32, u32);
static u32 (*g_orig_guide_effect)(u32, u32, u32, u32);
static u32 (*g_r_role)(void);
static int (*g_native_can_aim)(u32 player);
static u32 (*g_orig_aim_input)(u32, int, u32, int);
static u32 (*g_orig_aim_angles)(u32, u32 *, int);
static void (*g_aim_from_camera)(u32, u32 *, u32 *);
static void (*g_seed_aim_pitch)(u32, u32, float *);
static u32 (*g_turn_to_heading)(u32);
static u32 (*g_effect_owner)(u32);
static int (*g_hud_hidden)(void);

static struct {
    u32 player, camera, camera_tick, yaw, pitch;
    u16 entry_camera_pitch;
    float pose_ticks, idle_pose_frame;
    u8 latched, down, camera_seen, hold_entry_pitch, lowering;
} g_aim;

static u32 g_aim_shot_player, g_aim_shot_pitch, g_aim_shot_yaw;


static struct {
    u32 camera, player;
    float shoulder_ticks, normal_depth;
} g_view;

static u32 bow_quest_camera(u32 player)
{
    u32 manager = rd32(g_text + OFF_CAMERA_MGR_PTR);
    if (!mem_ok(manager, CAM_MGR_ACTIVE + 4u, MEM_READ)) return 0;
    u32 camera = rd32(manager + CAM_MGR_ACTIVE);
    if (!mem_ok(camera, CAM_YAW_TARGET + 4u, MEM_READ) ||
            rd32(camera) != g_text + OFF_QUEST_CAMERA_VT || rd32(camera + CAM_FOLLOW_PLAYER) != player)
        return 0;
    return camera;
}

static int option_is_type_one(u32 field)
{
    u32 options = rd32(g_text + OFF_OPTIONS_PTR);
    return mem_ok(options, field + 1u, MEM_READ) && rd8(options + field) == 0;
}

#if BOWAC_SLIDE
static int slide_keeps_aim(u32 player, u16 group, u16 action);

static int bow_aim_terrain_action(u16 group, u16 action)
{
    /* Common airborne fall, landing and roll-off-ledge jump. */
    if (group == 4) return action == 1 || action == 2 || action == 14;
    if (group != 1) return 0;
    /* Common ledge moves in sub_602CBFCC: the step, fall, climb and landing
     * handlers, plus the drawn weapon variants of the same fall handlers. */
    return action == 4 || action == 5 || (action >= 8 && action <= 11) ||
           (action >= 29 && action <= 31) || (action >= 122 && action <= 140);
}

static int bow_aim_terrain_return(u32 player, u16 group, u16 action)
{
    return ((group == 1 && action == 0) || (group == 2 && action == 0)) &&
           (rd8(player + P_WEAPON_DRAWN) & 1u) &&
           bow_aim_terrain_action(rd16(player + P_PREV_ACT_ST), rd16(player + P_PREV_ACT_NO));
}
#endif

static int bow_aim_knocked_down(u32 player, u16 group)
{
    /* Native hit handlers set posture 4 when the hunter lands prone. */
    return group == ACT_GROUP_HIT && rd8(player + P_ACTION_POSTURE) == 4u;
}

static int bow_aim_kept_action(u32 player, u16 group, u16 action)
{
    if (group == ACT_GROUP_HIT)
        return !bow_aim_knocked_down(player, group);
#if BOWAC_SLIDE
    if (bow_aim_terrain_action(group, action)) return 1;
#endif
    if (group != 1) return 0;
    /* Common roll variants (sub_602CF8A4) and Adept's successful evade. */
    switch (action) {
        case ACT_ROLL: case 7: case 27: case 158: case 170: case ACT_JUST_EVADE:
        case 172: case 173: case 197: case 232: case 266: case 267:
        /* Aerial take-off and vault variants share the flag used by the hit check. */
        case 166: case 169: case 187: case 188: case 236: case 237:
            return 1;
        default:
            return 0;
    }
}

static int bow_aim_active(u32 player)
{
    return g_aim_enabled && g_aim.latched && player == g_aim.player &&
           rd32(player) == g_text + OFF_BOW_VTABLE &&
           !bow_aim_knocked_down(player, act_st(player)) &&
           (rd8(player + P_DRAWN) || bow_aim_kept_action(player, act_st(player), act_no(player))
#if BOWAC_SLIDE
            || slide_keeps_aim(player, act_st(player), act_no(player))
            || bow_aim_terrain_return(player, act_st(player), act_no(player))
#endif
           );
}

static int bow_moving(u32 player)
{
    return (int16_t)rd16(player + P_MOVE_MAGNITUDE) >= 50;
}

static int bow_standing_pose(u32 player)
{
    u16 group = act_st(player), action = act_no(player);
    /* Both weapon actions dispatch to the native 5101 bow raise. */
    return (group == 1 && action == 0) ||
           (group == ACTION_GROUP_BOW && (action == 11 || action == 12));
}

static u32 detour_aim_input(u32 player, int motion, u32 mode, int update_yaw)
{
    if (mode != AIM_INPUT_BOW || !bow_aim_active(player))
        return g_orig_aim_input(player, motion, mode, update_yaw);
    u16 action = act_no(player);
    if (act_st(player) == ACTION_GROUP_BOW && action >= 2 && action <= 7) {
        u32 pitch, yaw;
        g_aim_from_camera(player, &pitch, &yaw);
        g_seed_aim_pitch(player, pitch, (float *)(player + P_AIM_PITCH));
        if (update_yaw) wr32(player + P_AIM_YAW, yaw);
    }
    return 0;
}

#if BOWAC_SLIDE
static void update_slide_input(u32 player, u16 pressed);
#endif

static u32 reverse_ax_bits(u32 buttons)
{
    return (buttons & ~(PAD_A | PAD_X)) | ((buttons & PAD_A) >> 3) | ((buttons & PAD_X) << 3);
}

static u32 detour_player_input(u32 player)
{
    if (g_reverse_ax && local_player_ok(player) && rd32(player) == g_text + OFF_BOW_VTABLE &&
            (rd8(player + P_WEAPON_DRAWN) & 1u)) {
        /* The player update fills these from the gameplay pad each tick.
         * Remap before the common chord parser and the weapon mapper. */
        static const u16 pad_words[] = {P_PAD_HELD, P_PAD_PREVIOUS, P_PAD_PRESSED};
        for (unsigned i = 0; i < sizeof pad_words / sizeof pad_words[0]; ++i) {
            u32 address = player + pad_words[i];
            *(volatile u16 *)address = (u16)reverse_ax_bits(rd16(address));
        }
        for (u32 offset = P_PAD_STATE; offset <= P_PAD_NEW_STATE; offset += 4u)
            wr32(player + offset, reverse_ax_bits(rd32(player + offset)));
    }
    return g_orig_player_input(player);
}

static u32 detour_bow_input(u32 player)
{
    if (!g_aim_enabled || !local_player_ok(player))
        return g_orig_bow_input(player);

    u16 group = act_st(player), action = act_no(player);
    int same_player = player == g_aim.player;
    int keep = bow_aim_kept_action(player, group, action);
#if BOWAC_SLIDE
    if (!keep) keep = slide_keeps_aim(player, group, action) ||
                      bow_aim_terrain_return(player, group, action);
#endif
    int preserve = same_player && g_aim.latched && keep;
    int can_aim = option_is_type_one(OPT_BOW_CONTROLS) && (rd8(player + P_DRAWN) || preserve);
    u32 camera = can_aim ? bow_quest_camera(player) : 0;

    /* Group 256 is the native faint sequence. Other hit reactions keep aim
     * through the stagger or flight until the hunter actually lands prone. */
    int interrupted = bow_aim_knocked_down(player, group) || group == 256;
    int changed_camera = camera && g_aim.camera && camera != g_aim.camera;
    if (!same_player || !can_aim || interrupted || (changed_camera && !preserve)) {
        if (same_player && g_aim.latched && interrupted)
            forge_log(1, "[bowac] 瞄准 受击取消");
        g_aim.player = player;
        g_aim.camera = camera;
        g_aim.latched = g_aim.down = g_aim.camera_seen = 0;
        g_aim.hold_entry_pitch = g_aim.lowering = 0;
        g_aim.pose_ticks = g_aim.idle_pose_frame = 0.0f;
    }
    /* A temporary camera detach is separate from sheathing the bow. */
    if (!camera) {
        g_aim.camera_seen = 0;
        return g_orig_bow_input(player);
    }
    if (camera != g_aim.camera) {
        g_aim.camera = camera;
        g_aim.camera_seen = 0;
    }

    u16 mask = (u16)(g_r_role() | PAD_WEAPON_R);
    u16 held = rd16(player + P_PAD_HELD), pressed = rd16(player + P_PAD_PRESSED);
    int moving = bow_moving(player);
    u16 camera_pitch_target = rd16(camera + CAM_PITCH_TARGET);
    int edge = !interrupted && (pressed & mask) && !g_aim.down;
    int entering = edge && !g_aim.latched;
    u32 entry_pitch = 0, entry_yaw = 0;
    if (entering) g_aim_from_camera(player, &entry_pitch, &entry_yaw);

    wr32(player + P_BOW_COMMAND, rd32(player + P_BOW_COMMAND) & ~BOW_COMMAND_AIM);
    u32 result = g_orig_bow_input(player);
    /* The two common draw variants run sub_602CD978. Check native
     * eligibility only here, while the mapper's aim command is present. */
    int drawing = group == 1 && (action == 1 || action == 22);
    if (entering && drawing && g_native_can_aim(player) != 1) edge = entering = 0;

    /* Suppress native Quick Aim without taking R away from chords. */
    wr32(player + P_BOW_COMMAND, rd32(player + P_BOW_COMMAND) & ~BOW_COMMAND_AIM);
    wr32(player + P_BOW_COMMAND_ALT, (rd32(player + P_BOW_COMMAND_ALT) & ~BOW_COMMAND_AIM) | BOW_COMMAND_LOWER);
    wr32(player + P_BOW_COMMAND_EDGE, rd32(player + P_BOW_COMMAND_EDGE) & ~BOW_COMMAND_AIM_EDGE);

    if (edge) {
        if (entering) {
            g_aim.pitch = entry_pitch;
            g_aim.yaw = entry_yaw;
            if (!g_aim.lowering && !moving && act_st(player) == 1 && act_no(player) == 0) {
                float frame = rdf(player + P_POSE_FRAME);
                g_aim.idle_pose_frame = frame >= 0.0f && frame < 201.0f ? frame : 0.0f;
            }
        }
        g_aim.lowering = !entering && g_aim.pose_ticks > 0.0f;
        g_aim.camera_seen = 0;
        g_aim.hold_entry_pitch = entering && !moving;
        g_aim.entry_camera_pitch = camera_pitch_target;
        g_aim.latched = entering;
        forge_log(1, "[bowac] 瞄准 %s", entering ? "开启" : "关闭");
    }
    g_aim.down = ((held | pressed) & mask) != 0;
    /* Keep the pre-toggle pose pitch while the camera settles. Once
     * vertical input changes, follow the live ray through its full motion. */
    if (moving || camera_pitch_target != g_aim.entry_camera_pitch) g_aim.hold_entry_pitch = 0;

    int standing = !moving && bow_standing_pose(player);
    if (g_aim.latched) {
        if (!entering) {
            u32 pitch;
            g_aim_from_camera(player, &pitch, &g_aim.yaw);
            if (!g_aim.hold_entry_pitch) g_aim.pitch = pitch;
        }
        if (standing) {
            wr32(player + P_AIM_YAW, g_aim.yaw);
            if ((u16)rd32(player + P_BODY_YAW) != g_aim.yaw)
                g_turn_to_heading(player);
        }
    }
    if (!standing) {
        g_aim.pose_ticks = g_aim.latched ? BOW_POSE_TICKS : 0.0f;
        g_aim.lowering = 0;
    } else if (g_aim.latched || g_aim.lowering) {
        float dt = rdf(player + 28u);
        if (dt > 0.0f) g_aim.pose_ticks += g_aim.latched ? dt : -dt;
        if (g_aim.pose_ticks > BOW_POSE_TICKS) g_aim.pose_ticks = BOW_POSE_TICKS;
        if (g_aim.pose_ticks <= 0.0f) {
            g_aim.pose_ticks = 0.0f;
            /* The physical R tap can still be inside the native raise.
             * Keep the lowered pose until that action returns to idle. */
            if (act_st(player) == 1) g_aim.lowering = 0;
        }
    }
#if BOWAC_SLIDE
    update_slide_input(player, pressed);
#endif
    return result;
}

static u32 detour_quest_camera(u32 camera, int native_arg)
{
    u32 result = g_orig_quest_camera(camera, native_arg);
    u32 player = rd32(camera + CAM_FOLLOW_PLAYER);
    if (camera != g_view.camera || player != g_view.player) {
        g_view.camera = camera;
        g_view.player = player;
        g_view.shoulder_ticks = g_view.normal_depth = 0.0f;
    }

    int aiming = camera == g_aim.camera && player && bow_aim_active(player);
    if (aiming) {
        g_aim.camera_tick = g_updates;
        g_aim.camera_seen = 1;
    }

    /* Native Quick Aim Type 1 starts sub_6001C5FC with 16 game ticks
     * and mode 0, which linearly blends the eye and target vectors. */
    if (option_is_type_one(OPT_AIM_CAMERA) && !rd8(camera + CAM_AIM_ACTIVE)) {
        float dt = rdf(camera + CAM_GAME_TICK);
        if (dt > 0.0f) {
            g_view.shoulder_ticks += aiming ? dt : -dt;
            if (g_view.shoulder_ticks < 0.0f) g_view.shoulder_ticks = 0.0f;
            if (g_view.shoulder_ticks > SHOULDER_TICKS) g_view.shoulder_ticks = SHOULDER_TICKS;
        }
    } else {
        g_view.shoulder_ticks = 0.0f;
    }
    return result;
}

#if BOWAC_SLIDE
static int keep_slide_charge_fx(u32 player);
#endif

static u32 detour_guide_effect(u32 effect, u32 index, u32 arg, u32 particle)
{
#if BOWAC_SLIDE
    /* sub_60456D00 returns 3 to remove this hand slot during a normal roll. */
    if (index <= 3u && arg == 0 && keep_slide_charge_fx(g_aim.player) &&
            g_effect_owner(effect) == g_aim.player)
        return 0;
#endif
    if ((index == BOW_GUIDE_LINE || (index >= BOW_ARC_RING_FIRST && index <= BOW_ARC_RING_LAST)) &&
            g_aim_enabled && g_aim.latched && g_effect_owner(effect) == g_aim.player &&
            bow_aim_active(g_aim.player)) {
        wr8(particle + EFFECT_VISIBLE, 0);
        return 0;
    }
    return g_orig_guide_effect(effect, index, arg, particle);
}

static u32 detour_aim_angles(u32 player, u32 *angles, int mode)
{
    u32 result = g_orig_aim_angles(player, angles, mode);
    if (player == g_aim_shot_player && (mode == 0 || mode == 8)) {
        /* Bow projectile initialization adds its native pitch correction
         * after this call. Subtract it here so the central arrow uses the
         * view pitch and the original spread is still added by the game. */
        float pitch = rdf(player + P_AIM_PITCH);
        float magnitude = (pitch < 0.0f ? -pitch : pitch) / 100.0f;
        int correction = (int)((magnitude * 5.0f - 5.0f) * 182.04f + 0.5f);
        angles[0] = (u16)(g_aim_shot_pitch - (u16)correction);
        angles[1] = g_aim_shot_yaw;
        return g_aim_shot_yaw;
    }
    return result;
}

#if BOWAC_SLIDE
static void note_slide_shot(u32 player, unsigned stage, unsigned level);
#endif

static u32 detour_create_with_aim(u32 mgr, u32 obj, char flag)
{
    u32 player = g_aim.player;
    if (!g_aim_enabled || !g_aim.latched || g_aim_shot_player || !obj_is_arrow(obj) ||
            rd32(obj + OBJ_OWNER) != player || !bow_aim_active(player) ||
            bow_quest_camera(player) != g_aim.camera)
        return detour_create_object(mgr, obj, flag);

    u8 stage = rd8(obj + OBJ_STAGE);
    if (stage != STAGE_BASIC && stage != STAGE_POWER && stage != STAGE_VALOR_BASIC)
        return detour_create_object(mgr, obj, flag);

    g_aim_from_camera(player, &g_aim_shot_pitch, &g_aim_shot_yaw);
    wr32(player + P_BODY_YAW, g_aim_shot_yaw);
    wr32(player + P_AIM_YAW, g_aim_shot_yaw);
    g_aim_shot_player = player;
#if BOWAC_SLIDE
    unsigned level = rd8(obj + OBJ_CHARGE);
#endif
    u32 created = detour_create_object(mgr, obj, flag);
    g_aim_shot_player = 0;
#if BOWAC_SLIDE
    if (created) note_slide_shot(player, stage, level);
#endif
    return created;
}

static float square_root(float value)
{
    float result;
    __asm__("vsqrt.f32 %0, %1" : "=t"(result) : "t"(value));
    return result;
}

static u32 detour_camera_lookat(u32 out, u32 camera)
{
    u32 player = 0;
    if (mem_ok(camera, CAM_FOLLOW_PLAYER + 4u, MEM_READ) && rd32(camera) == g_text + OFF_QUEST_CAMERA_VT)
        player = rd32(camera + CAM_FOLLOW_PLAYER);
    if (!player || !local_player_ok(player) || rd32(player) != g_text + OFF_BOW_VTABLE ||
            bow_quest_camera(player) != camera) {
        return g_orig_camera_lookat(out, camera);
    }
    if (!option_is_type_one(OPT_AIM_CAMERA)) return g_orig_camera_lookat(out, camera);

    if (!mem_ok(camera, CAM_AIM_KIND + 4u, MEM_READ)) return g_orig_camera_lookat(out, camera);
    int native_aim = rd8(camera + CAM_AIM_ACTIVE) != 0;
    if (native_aim && rd32(camera + CAM_AIM_KIND) != CAM_AIM_BOW)
        return g_orig_camera_lookat(out, camera);
    int current = camera == g_view.camera && player == g_view.player;
    float shoulder = current && !native_aim ? g_view.shoulder_ticks / SHOULDER_TICKS : 0.0f;
    if (!g_view_enabled && shoulder == 0.0f) return g_orig_camera_lookat(out, camera);
    float eye[3], forward[3], to_player[3], up[3], length2 = 0.0f;
    u32 saved[3];
    for (unsigned i = 0; i < 3; ++i) {
        u32 off = i * 4u;
        saved[i] = rd32(camera + CAM_EYE + off);
        eye[i] = bits2f(saved[i]);
        forward[i] = rdf(camera + CAM_TARGET + off) - eye[i];
        up[i] = rdf(camera + CAM_UP + off);
        to_player[i] = rdf(player + P_WORLD_POSITION + off) - eye[i];
        length2 += forward[i] * forward[i];
    }
    if (!(length2 > 1.0f && length2 < 1.0e12f))
        return g_orig_camera_lookat(out, camera);
    float norm = 1.0f / square_root(length2);
    float depth = 0.0f;
    for (unsigned i = 0; i < 3; ++i) {
        forward[i] *= norm;
        depth += to_player[i] * forward[i];
    }
    if (!(depth > 5.0f && depth < 4000.0f))
        return g_orig_camera_lookat(out, camera);

    int normal_zoom = g_view_enabled ? g_normal_zoom : 100;
    int aim_zoom = g_view_enabled ? g_aim_zoom : 100;
    int aim_offset = g_view_enabled ? g_aim_offset : 100;
    int sync = g_view_enabled && g_sync_zoom;
    float normal_depth = depth * ((float)normal_zoom / 100.0f);
    float desired = normal_depth;
    if (native_aim) {
        desired = depth * ((float)aim_zoom / 100.0f);
        if (sync) desired = current && g_view.normal_depth > 0.0f ? g_view.normal_depth : depth;
    } else {
        if (current) g_view.normal_depth = normal_depth;
        if (!sync && shoulder > 0.0f) {
            float near_depth = depth > SHOULDER_DISTANCE ? SHOULDER_DISTANCE : depth;
            float aim_depth = near_depth * ((float)aim_zoom / 100.0f);
            desired += (aim_depth - normal_depth) * shoulder;
        }
    }
    if (desired < 40.0f && desired < depth) desired = depth < 40.0f ? depth : 40.0f;
    float back = desired - depth;
    float side = 0.0f;
    float right[3] = {0.0f, 0.0f, 0.0f};
    if (shoulder > 0.0f || (native_aim && aim_offset != 100)) {
        right[0] = forward[1] * up[2] - forward[2] * up[1];
        right[1] = forward[2] * up[0] - forward[0] * up[2];
        right[2] = forward[0] * up[1] - forward[1] * up[0];
        float right_len2 = right[0]*right[0] + right[1]*right[1] + right[2]*right[2];
        if (right_len2 > 0.0001f && right_len2 < 100.0f) {
            float right_norm = 1.0f / square_root(right_len2);
            for (unsigned i = 0; i < 3; ++i) {
                right[i] *= right_norm;
                side += right[i] * to_player[i];
            }
            float offset = (float)aim_offset / 100.0f;
            side = native_aim ? side * (1.0f - offset)
                              : (side + SHOULDER_OFFSET * offset) * shoulder;
        } else {
            right[0] = right[1] = right[2] = 0.0f;
        }
    }
    if (back == 0.0f && side == 0.0f && shoulder == 0.0f) return g_orig_camera_lookat(out, camera);

    /* Aim the render camera at a distant point on the same quest-camera ray.
     * Restore both vectors before the engine reads them for movement or shots. */
    u32 saved_target[3];
    for (unsigned i = 0; i < 3; ++i) {
        u32 off = 4u * i;
        saved_target[i] = rd32(camera + CAM_TARGET + off);
        union { float f; u32 u; } position = {eye[i] - forward[i] * back + right[i] * side};
        wr32(camera + CAM_EYE + off, position.u);
        if (shoulder > 0.0f) {
            float target = bits2f(saved_target[i]);
            float aim_target = eye[i] + forward[i] * (depth + AIM_FOCUS_DISTANCE);
            union { float f; u32 u; } focus = {target + (aim_target - target) * shoulder};
            wr32(camera + CAM_TARGET + off, focus.u);
        }
    }
    u32 result = g_orig_camera_lookat(out, camera);
    for (unsigned i = 0; i < 3; ++i) {
        wr32(camera + CAM_EYE + 4u * i, saved[i]);
        if (shoulder > 0.0f) wr32(camera + CAM_TARGET + 4u * i, saved_target[i]);
    }
    return result;
}

__attribute__((visibility("default"))) void forge_onImGuiFreeRender(void)
{
    u32 player = g_aim.player;
    if (!g_reticle_opacity || !g_aim.latched || !g_aim.camera_seen || g_updates - g_aim.camera_tick > 2u ||
            !local_player_ok(player) || !bow_aim_active(player) ||
            bow_quest_camera(player) != g_aim.camera || g_hud_hidden())
        return;

    const AimViewport *viewport = igGetMainViewport();
    void *draw = igGetForegroundDrawList_Nil();
    if (!viewport || !draw || viewport->size.x <= 0.0f || viewport->size.y <= 0.0f) return;

    float scale = viewport->size.y / 1080.0f;
    if (scale < 0.7f) scale = 0.7f;
    if (scale > 2.2f) scale = 2.2f;
    float size = scale * (float)g_reticle_size / 100.0f;
    float width = 1.45f * scale * (float)g_reticle_width / 100.0f;
    AimPoint center = {viewport->position.x + viewport->size.x * 0.5f,
                       viewport->position.y + viewport->size.y * 0.5f};
    /* Screen Y increases downward: the arcs face upper right, bottom and upper left. */
    static const float starts[] = {-70.0f, 50.0f, 170.0f};
    const float radians = 0.01745329252f;
    const u32 rgb = g_reticle_color;
    const u32 alpha = (u32)((g_reticle_opacity * 255 + 50) / 100);
    const u32 ink = (alpha << 24) | ((rgb & 0xFFu) << 16) | (rgb & 0xFF00u) | (rgb >> 16);
    for (unsigned i = 0; i < sizeof(starts) / sizeof(starts[0]); ++i) {
        ImDrawList_PathArcTo(draw, center, 18.0f * size, starts[i] * radians, (starts[i] + 80.0f) * radians, 0);
        ImDrawList_PathStroke(draw, ink, width, 0);
    }
    ImDrawList_AddCircleFilled(draw, center, 1.8f * size, ink, 12);
}

static void install_bow_aim(void)
{
    static const struct { u32 offset, first, second; } calls[] = {
        {OFF_R_ROLE,       0xE59F001Cu, 0xE304146Eu},
        {OFF_NATIVE_CAN_AIM, 0xE92D4830u, 0xE1A05000u},
        {OFF_AIM_FROM_CAMERA, 0xE92D4830u, 0xED2D8B0Cu},
        {OFF_SEED_AIM_PITCH,  0xE92D4830u, 0xED2D8B04u},
        {OFF_TURN_TO_HEADING, 0xE30114A4u, 0xE3A02016u},
        {OFF_EFFECT_OWNER, 0xE301136Cu, 0xE7901001u},
        {OFF_HUD_HIDDEN,   0xE92D4800u, 0xE59F0028u},
    };
    if (!mem_ok(g_text + OFF_OPTIONS_PTR, 4, MEM_READ) ||
            !mem_ok(g_text + OFF_CAMERA_MGR_PTR, 4, MEM_READ))
        return;
    g_orig_camera_lookat = install("弓瞄准视角类型 1 缩放", OFF_CAMERA_LOOKAT, 0xE92D4800u, 0xE281C040u, detour_camera_lookat);
    for (u32 i = 0; i < sizeof(calls) / sizeof(calls[0]); ++i) {
        u32 address = g_text + calls[i].offset;
        if (!mem_ok(address, 8, MEM_READ | MEM_EXEC) || rd32(address) != calls[i].first ||
                rd32(address + 4) != calls[i].second) {
            forge_log(3, "[bowac] 弓准星入口校验失败 main+0x%X", calls[i].offset);
            return;
        }
    }
    g_r_role = (void *)(g_text + OFF_R_ROLE);
    g_native_can_aim = (void *)(g_text + OFF_NATIVE_CAN_AIM);
    g_aim_from_camera = (void *)(g_text + OFF_AIM_FROM_CAMERA);
    g_seed_aim_pitch = (void *)(g_text + OFF_SEED_AIM_PITCH);
    g_turn_to_heading = (void *)(g_text + OFF_TURN_TO_HEADING);
    g_effect_owner = (void *)(g_text + OFF_EFFECT_OWNER);
    g_hud_hidden = (void *)(g_text + OFF_HUD_HIDDEN);
    g_orig_quest_camera = install("准星跟踪任务镜头", OFF_QUEST_CAMERA, 0xE92D4010u, 0xE1A04000u, detour_quest_camera);
    g_orig_guide_effect = install("隐藏黄线和曲射圈", OFF_GUIDE_EFFECT, 0xE92D4FF0u, 0xE28DB01Cu, detour_guide_effect);
    g_orig_aim_input = install("弓瞄准随镜头取角", OFF_AIM_INPUT, 0xE92D41F0u, 0xED2D8B04u, detour_aim_input);
    g_orig_aim_angles = install("瞄准出箭方向", OFF_AIM_ANGLES, 0xE92D4C70u, 0xE28DB010u, detour_aim_angles);
    if (g_orig_create && g_orig_quest_camera && g_orig_guide_effect &&
            g_orig_aim_input && g_orig_aim_angles)
        g_orig_bow_input = install("弓模式 1 点按瞄准", OFF_BOW_INPUT, 0xE92D48F0u, 0xE24DD008u, detour_bow_input);
}

#include "bow_pose.inc"
#if BOWAC_SLIDE
#include "adept_slide.inc"
#endif

void forge_onInit(void)
{
    g_text = forge_mem_getMainTextAddr();
    if (!mem_ok(g_text, 4, MEM_READ | MEM_EXEC)) {
        forge_log(3, "[bowac] main 基址不可读或不可执行，插件不启动");
        return;
    }
    g_ready = 1;
    forge_log(1, "[bowac] base=%08X guard=1", g_text);

    g_orig_create = install("弹体创建", OFF_CREATE_OBJECT, 0xE92D41F0u, 0xE24DD008u, detour_create_with_aim);
    g_orig_level = install("蓄力段位", OFF_CHARGE_LEVEL, 0xE92D4830u, 0xED2D8B02u, detour_charge_level);
    g_orig_air = install("空射入口", OFF_AIR_SHOT, 0xE92D4FF0u, 0xE24DD004u, detour_air_shot);
    g_orig_basic_shot = install("基础射击入口", OFF_BASIC_SHOT, 0xE92D47F0u, 0xE1A07000u, detour_basic_shot);
    g_orig_power_shot = install("顶蓄刚射承接", OFF_CHARGE_SHOT, 0xE92D4FF0u, 0xE24DD004u, detour_power_followup);
    g_orig_read_command = install("基础射击派生窗口", OFF_READ_COMMAND, 0xE5903008u, 0xE1530002u, detour_read_command);
    if (g_orig_read_command)
        g_orig_scan_commands = install("基础射击派生扫描", OFF_SCAN_COMMANDS, 0xE92D4FF0u, 0xE28DB01Cu, detour_scan_commands);
    g_orig_player_input = install("反转AX", OFF_PLAYER_INPUT, 0xE92D4BF0u, 0xE24DD008u, detour_player_input);
    if (rd32(g_text + OFF_DASH_ITEM_CALL) == 0xEBFEAD36u)
        g_orig_set_dash_timer = install("强走时间翻倍", OFF_SET_DASH_TIMER, 0xE92D4010u,
                                       0xE1A04000u, detour_set_dash_timer);
    install_bow_aim();
    install_bow_pose();
#if BOWAC_SLIDE
    install_adept_slide();
#endif
}

void forge_onUpdate(float dt)
{
    static u32 last_log;

    (void)dt;
    if (!g_ready) return;
    g_updates++;

    if (!g_ini_loaded && g_updates >= 30u) settings_load();
#if BOWAC_SLIDE
    if (g_adept_slide_reset) {
        g_adept_slide_reset = 0;
        reset_adept_slide();
    }
#endif
    if (g_save_wait && g_ini_loaded) {
        g_save_wait = 0;
        settings_save();
    }

    /* 地面弓动作也属于组 16，退出准备/射击动作链即清空计数。 */
    if (g_air_player && (!local_player_ok(g_air_player) || !air_chain_active(g_air_player)))
        reset_air_chain();
    if (g_basic_player && (!local_player_ok(g_basic_player) || !basic_chain_active(g_basic_player)))
        reset_basic_chain();

    if (g_debug_log && g_updates - last_log > 1800u) {
        last_log = g_updates;
        forge_log(0, "[bowac] 更新 %u 弹体 %u/%u 空射 %u 段位 %u 空中计数 %u",
                  g_updates, g_n_bowobj, g_n_create, g_n_air, g_n_level, g_air_count);
    }
}

/* ------------------------------------------------------------- ImGui 面板 */

static int camera_slider(const char *label, const char *reset_label, int *value,
                         int min, int max, int disabled)
{
    igBeginDisabled(disabled != 0);
    int changed = igSliderInt(label, value, min, max, "%d%%", IMGUI_SLIDER_CLAMP_ON_INPUT);
    igEndDisabled();
    if (igButton(reset_label, (AimPoint){0, 0}) && *value != 100) {
        *value = 100;
        changed = 1;
    }
    return changed;
}

void forge_onImGuiRender(void)
{
    if (!igCollapsingHeader_TreeNodeFlags("弓箭大修", 0)) return;

    if (!g_ready) {
        igText("初始化失败，请查看 log.txt 中的 [bowac] 日志。");
        return;
    }
    if (g_orig_bow_input) {
        u8 aim = g_aim_enabled;
        if (igCheckbox("优化瞄准与准星", &aim)) {
            g_aim_enabled = aim ? 1 : 0;
            g_aim.latched = g_aim.down = g_aim.camera_seen = 0;
            g_aim.hold_entry_pitch = g_aim.lowering = 0;
            g_aim.pose_ticks = 0.0f;
            mark_save();
        }
        if (g_aim_enabled) {
            igIndent(0.0f);
            if (igCollapsingHeader_TreeNodeFlags("准星设置", 0)) {
                if (igSliderInt("准星大小", &g_reticle_size, RETICLE_MIN_SIZE, RETICLE_MAX_SIZE, "%d%%", IMGUI_SLIDER_CLAMP_ON_INPUT))
                    mark_save();
                if (igSliderInt("准星线宽", &g_reticle_width, RETICLE_MIN_WIDTH, RETICLE_MAX_WIDTH, "%d%%", IMGUI_SLIDER_CLAMP_ON_INPUT))
                    mark_save();
                if (igSliderInt("准星不透明度", &g_reticle_opacity, 0, 100, "%d%%", IMGUI_SLIDER_CLAMP_ON_INPUT))
                    mark_save();
                float color[] = {
                    (float)(g_reticle_color >> 16) / 255.0f,
                    (float)((g_reticle_color >> 8) & 255u) / 255.0f,
                    (float)(g_reticle_color & 255u) / 255.0f
                };
                if (igColorEdit3("准星颜色", color, 0)) {
                    u32 rgb = 0;
                    for (unsigned i = 0; i < 3; ++i) {
                        float component = color[i];
                        if (!(component >= 0.0f)) component = 0.0f;
                        if (component > 1.0f) component = 1.0f;
                        rgb = (rgb << 8) | (u32)(component * 255.0f + 0.5f);
                    }
                    g_reticle_color = rgb;
                    mark_save();
                }
            }
            igUnindent(0.0f);
        }
    } else {
        igText("优化瞄准与准星不可用，请查看 log.txt 中的 [bowac] 日志。");
    }
    if (g_orig_camera_lookat) {
        if (igCheckbox("视角调整", &g_view_enabled)) mark_save();
        if (g_view_enabled) {
            igIndent(0.0f);
            int changed = igCheckbox("同步瞄准缩放", &g_sync_zoom);
            changed |= camera_slider("普通视角缩放", "恢复普通缩放默认", &g_normal_zoom,
                                     CAMERA_ZOOM_MIN, CAMERA_ZOOM_MAX, 0);
            changed |= camera_slider("瞄准视角缩放", "恢复瞄准缩放默认", &g_aim_zoom,
                                     CAMERA_ZOOM_MIN, CAMERA_ZOOM_MAX, g_sync_zoom);
            changed |= camera_slider("瞄准左右偏移", "恢复偏移默认", &g_aim_offset,
                                     -CAMERA_SIDE_LIMIT, CAMERA_SIDE_LIMIT, 0);
            if (changed) mark_save();
            igUnindent(0.0f);
        }
    }
    if (g_orig_basic_shot && g_orig_create && g_orig_level &&
            g_orig_power_shot && g_orig_read_command && g_orig_scan_commands) {
        u8 basic = g_basic_progress;
        if (igCheckbox("平射升蓄", &basic)) {
            g_basic_progress = basic ? 1 : 0;
            reset_basic_chain();
            mark_save();
        }
    } else {
        igText("平射升蓄不可用，请查看 log.txt 中的 [bowac] 日志。");
    }
    if (g_orig_air && g_orig_create) {
        u8 air = g_air_progress;
        if (igCheckbox("空战升蓄", &air)) {
            g_air_progress = air ? 1 : 0;
            reset_air_chain();
            forge_log(1, "[bowac] 空战升蓄 -> %s", g_air_progress ? "开" : "关（原版固定 2 蓄）");
            mark_save();
        }
    } else {
        igText("空战升蓄不可用，请查看 log.txt 中的 [bowac] 日志。");
    }
#if BOWAC_SLIDE
    if (g_slide_ready) {
        if (igCheckbox("武士道滑步", &g_adept_slide_enabled)) {
            if (!g_adept_slide_enabled) g_adept_slide_reset = 1;
            forge_log(1, "[bowac] 武士道滑步 %s", g_adept_slide_enabled ? "开启" : "关闭");
            mark_save();
        }
    } else {
        igText("武士道滑步不可用，请查看 log.txt 中的 [bowac] 日志。");
    }
#endif
    if (g_orig_player_input) {
        if (igCheckbox("反转AX", &g_reverse_ax)) {
            forge_log(1, "[bowac] 反转AX %s", g_reverse_ax ? "开启" : "关闭");
            mark_save();
        }
    } else {
        igText("反转AX不可用，请查看 log.txt 中的 [bowac] 日志。");
    }
    if (g_orig_set_dash_timer) {
        if (igCheckbox("强走时间翻倍", &g_double_dash_time))
            mark_save();
    } else {
        igText("强走时间翻倍不可用，请查看 log.txt 中的 [bowac] 日志。");
    }
}
