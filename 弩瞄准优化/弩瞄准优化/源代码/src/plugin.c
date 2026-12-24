/*
 * 弩瞄准优化 — MHGU（Switch 1.4.0 数据 / MHGURecomp / Forge >= 1.5.1）
 *
 * 两个功能各自实现、互不改写对方状态：
 *
 *   A. 瞄准视角调整（原「相机距离（双通道）」，总开关 / 三个滑条）
 *      只 hook main+0x1C33C（lookAt）。
 *      位移量每帧都按「游戏本帧算出来的原版几何」实时计算，不锁存任何历史基准：
 *          前后 = 原版 s × (百分比/100 − 1)
 *          横移 = 原版 r × (1 − 百分比/100)        （仅越肩）
 *      所以 100% 时位移精确为 0，camera_apply 在写内存之前就返回，eye 一个字节都不动，
 *      画面与未装 MOD 完全一致（包括原版越肩进入的那段推进动画）。
 *      百分比 < 100 拉近，> 100 拉远；因为位移正比于当帧原版距离，
 *      越肩进入时偏移随 s 连续变化，不会出现「先直后拐」的折线。
 *      设置文件 camdistance_dual.ini。
 *
 *   B. 移除瞄准镜（弩枪自由视角：轻弩 / 重弩）
 *      只 hook main+0x27E774（R 角色长按计时器）。
 *      勾选 → 弩枪拔刀状态下点按 R 直接锁越肩、再点按退出（原版瞄准镜阶段整段跳过）。
 *      不勾选 → 本段完全不介入，held / timer / mode 全部原样交给游戏，即原版逻辑。
 *      进入越肩的那一帧会把「瞄准朝向」对齐到当前相机朝向，复刻原版
 *      「人物转向视角方向」的表现（详见 aim_align_from_camera 的注释）。
 *
 * 两个 hook 打的是两个不同函数，读写的字段也不重叠（A 读 cam+0x40/0x50/0x60/0x85C、
 * cam+0x9DC 与 player+0x40..0x48，只写 cam+0x40 并在原函数返回后立刻还原；
 * B 只写 player+0x13F4/0x13F6/0x13F8/0x13FA/0x144C/0x1454/0x14A0）。
 *
 * 设置：ImGui ImFile（宿主 stdio），文件在程序目录 camdistance_dual.ini。
 * 不走 nn::fs 写 savedata：本机会在 commit 阶段被 SDK 以 2002-6454 abort（已实测）。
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
extern void forge_input_getMouseMove(float *dx, float *dy);

/* ImGui（cimgui 导出，宿主 runtime/forge_imgui.c 提供） */
typedef struct { float x, y; } ImVec2_c;
typedef u32 ImFileHandle;

extern int  igCheckbox(const char *label, u8 *v);
extern int  igSliderFloat(const char *label, float *v, float v_min, float v_max,
                          const char *format, int flags);
extern int  igButton(const char *label, ImVec2_c size);
extern int  igCollapsingHeader_TreeNodeFlags(const char *label, int flags);
extern void igBeginDisabled(int disabled);
extern void igEndDisabled(void);

/* ImFile：宿主 fopen 封装（ig_path 只改写 app:/ 与 rom:/，相对路径原样交给宿主） */
extern ImFileHandle igImFileOpen(const char *filename, const char *mode);
extern int   igImFileClose(ImFileHandle file);
extern u64   igImFileRead(void *data, u64 size, u64 count, ImFileHandle file);
extern u64   igImFileWrite(const void *data, u64 size, u64 count, ImFileHandle file);

/* ================================================================== 共用常量 */

/* 相机 */
#define OFF_LOOKAT      0x1C33Cu   /* lookAt: r0 = 视图矩阵, r1 = 相机 */
#define CAM_EYE         0x40u      /* f32 x3 眼睛位置 */
#define CAM_UP          0x50u      /* f32 x3 上方向 */
#define CAM_TARGET      0x60u      /* f32 x3 注视点 */
#define CAM_PLAYER      0x85Cu     /* u32 该相机跟随的玩家 */
#define CAM_PITCH       0x9D8u     /* u16 俯仰（2π/65536 每单位） */
#define CAM_YAW         0x9DCu     /* u16 偏航，瞄准时 = 玩家瞄准朝向 + 0x8000 */

/* 猎人（玩家对象） */
#define P_POS_X         0x40u
#define P_POS_Y         0x44u
#define P_POS_Z         0x48u
#define P_HELD          0x13F4u    /* u16 本帧 held（计时器与 mapper 都读它） */
#define P_HELD_PREV     0x13F6u    /* u16 上一帧 held                          */
#define P_TRIG          0x13F8u    /* u16 本帧 pressed                         */
#define P_TRIG_PREV     0x13FAu    /* u16 上一帧 pressed                       */
#define P_R_TIMER       0x144Cu    /* f32 R 角色长按累计                       */
#define P_R_MODE        0x1454u    /* u32 0 未进入 / 1 已进入（= 越肩档）      */
#define P_DRAWN         0x114Cu    /* u8  1 = 已拔刀                           */
#define P_LOCAL         0x13CCu    /* u8  bit0 = 本地玩家                      */
#define P_AIM_YAW       0x14A0u    /* u16 瞄准朝向（人物转身时朝这个方向）     */
#define P_YAW           0x0FECu    /* u16 身体朝向                             */
#define P_AIM_PITCH_ANG 0x2714u    /* i16 瞄准俯仰角（mode 0 下 = 相机 pitch） */
#define P_AIM_PITCH_PCT 0x14B8u    /* f32 瞄准俯仰百分比 −100..+100            */
#define P_AIM_PITCH_MIR 0x14BCu    /* f32 上值的镜像（sub_60282420 同步）       */

/* 弩枪 vtable（实测） */
#define OFF_VT_LBG      0x174C694u   /* 轻弩（实测） */
#define OFF_VT_HBG      0x174BDC4u   /* 重弩（实测） */

/* 相机 vtable（DTI + 构造函数双向核对，见 mhgu_dti_dump.h）
 *   uQuestCamera   0x1730D0C —— 任务 / 地图内
 *   uVillageCamera 0x1730E10 —— 城镇、集会所
 * 两张表的第 19 项都是 lookAt（sub_6001C33C），也就是本插件 hook 的入口，
 * 所以直接读相机对象首 DWORD 就能分清「在图上」还是「在城镇」。
 * 「普通视角缩放」只在图上生效，回城按 100% 处理（位移精确为 0）。 */
#define OFF_VT_VILLAGECAM 0x1730E10u

/* R 角色长按计时器（B 段 hook 点） */
#define OFF_AIM_TIMER_FN 0x27E774u
#define OFF_R_ROLE_FN    0x65F93Cu   /* sub_6065F93C  R 角色掩码 */
#define OFF_AIM_PITCH_FN 0x2A1A3Cu   /* sub_602A1A3C  俯仰：相机矩阵 → 0x14B8 */

#define R_ROLE_R        0x40u
#define R_ROLE_ZR       0x800u

/* --------------------------------------------------------------- 读写帮助 */

static inline u32 rd32(u32 a) { return *(volatile u32 *)a; }
static inline u16 rd16(u32 a) { return *(volatile u16 *)a; }
static inline u8  rd8(u32 a)  { return *(volatile u8  *)a; }
static inline void wr32(u32 a, u32 v) { *(volatile u32 *)a = v; }
static inline void wr16(u32 a, u16 v) { *(volatile u16 *)a = v; }
static inline void wr8(u32 a, u8 v)   { *(volatile u8  *)a = v; }

static inline float bits2f(u32 b) { union { u32 u; float f; } t; t.u = b; return t.f; }
static inline u32   f2bits(float f) { union { u32 u; float f; } t; t.f = f; return t.u; }
static inline float rdf(u32 a) { return bits2f(rd32(a)); }
static inline void  wrf(u32 a, float v) { wr32(a, f2bits(v)); }

static inline int ptr_ok(u32 p)
{
    return p >= 0x1000u && p < 0xF0000000u && (p & 3u) == 0u;
}

static inline float fabsf_(float v) { return v < 0.0f ? -v : v; }

/* ============================================== A. 瞄准视角调整（相机距离） */

/* 滑条 */
#define PCT_MIN         40.0f
#define PCT_MAX        300.0f
#define PCT_DEFAULT    100.0f
#define LAT_MIN         0.0f
#define LAT_MAX        200.0f
#define LAT_DEFAULT    100.0f

/* 位移量 */
#define SHIFT_MAX       8000.0f
#define SHIFT_DEADZONE  0.35f
#define MIN_HUNTER_DIST 80.0f
#define BLEND_SMOOTH    0.25f   /* 总开关勾选后的渐入；稳态严格到 1 */

/* 闸门 */
#define HUNTER_LEN_MIN  30.0f
#define HUNTER_LEN_MAX  2500.0f
#define S_MIN           5.0f
#define S_MAX           4000.0f
#define POS_SANE        200000.0f

/* 设置文件 */
#define INI_NAME        "camdistance_dual.ini"
#define INI_MAX         640u
#define SAVE_DELAY      120u

/* ---- A 段状态 ---- */

static u32  g_text;
static int (*g_orig_lookat)(u32, u32);

static u8    g_enabled = 1;         /* 「瞄准视角调整」总开关 */
static u8    g_sync_aim;            /* 同步瞄准缩放 */

static float g_normal_pct = PCT_DEFAULT;
static float g_aim_pct = PCT_DEFAULT;
static float g_aim_lat = LAT_DEFAULT;

/* 总开关勾选后的渐入系数（0 = 完全不介入，1 = 满额） */
static float g_blend;

/* 平滑后的倍率：达到滑块值后精确吸附，所以 100% 一定是 1.000f → 位移精确为 0。
 * 用倍率而不是绝对位移做平滑，几何量本身仍按当帧原版值实时取，不引入相位差。 */
static float g_scale_n = 1.0f;
static float g_scale_a = 1.0f;
static float g_scale_lat = 1.0f;
static float g_ots_blend;           /* 普通 ↔ 越肩的倍率交叉系数（0 普通 / 1 越肩） */
static u8    g_scale_init;
#define SCALE_SMOOTH 0.25f
#define SCALE_SNAP   0.002f
#define OTS_SMOOTH   0.18f

/* ---- 「同步瞄准缩放」用的普通视角稳态距离 ----
 * 原 camdistance_dual 的语义是：勾选同步后，越肩的前后距离直接对齐到
 * 「普通视角稳态距离」（g_norm_s），而不是把普通滑条的百分比乘到越肩基准上。
 * 所以同步时相机只是横向偏移，不会被按百分比拉近。
 * 这里保存的就是普通视角下「原版几何 s + 已应用的位移」= 玩家实际看到的距离。 */
static float g_norm_s;
static u8    g_norm_s_ok;
static u8    g_ots_lock;            /* 同步模式下越肩期间锁住普通稳态 */
static u32   g_ots_exit;            /* 退出越肩后的收尾计数 */
#define OTS_EXIT_MAX 90u            /* 与原 camdistance_dual 的 EXIT_MAX_FRAMES 一致 */
#define OTS_EXIT_EPS 1.0f           /* 与原 EXIT_EPS 一致 */
#define NORM_S_MIN   5.0f           /* 原 S_MIN：判定稳态距离是否可信 */

/* 本帧实际应用的位移（仅用于日志） */
static float g_back_now;
static float g_lat_now;

/* 上一帧见到的相机 vtable 偏移（仅用于「相机类切换」日志去重，不参与计算） */
static u32   g_cam_vt_seen;

static u32   g_normal_frames;
static u32   g_aim_frames;

/* lookAt 钩子每帧缓存到的相机对象；B 段在越肩入口用它取相机朝向 */
static u32   g_cam_seen;

/* 计数与设置 */
static u32   g_frames;
static u32   g_updates;
static u8    g_save_wait;
static u32   g_save_tick;
static u8    g_ini_loaded;
static u8    g_save_failed;
static u8    g_guard_ok = 1;

/* ---- B 段开关（移除瞄准镜） ---- */

static u8    g_no_scope = 1;        /* 1 = 弩枪自由视角生效；0 = 原版逻辑 */
static u8    g_freeaim = 1;         /* 子选项：同时解锁射击准星（需 g_no_scope 为 1） */

/* ---- B 段状态 ---- */

static int (*g_orig_timer)(u32);
static u8  g_lbg_hold;       /* 0 = A 松手态；1 = B 虚拟按住态 */
static u8  g_lbg_tapped;     /* 上一帧真实 R（来自游戏自己的 held 字） */
static u32 g_lbg_player;
static u32 g_lbg_mask;       /* 缓存的 R 角色掩码（0 = 还没取过） */
static u32 g_lbg_mask_tick;

/* 进入越肩后的观察窗口：抓几帧 yaw，便于核对「人物转向」是否按原版发生 */
static u32 g_ots_watch;
#define OTS_WATCH_FRAMES 60u


/* 掩码缓存：60fps 下约 1 秒刷新一次，稳态每帧零次游戏调用 */
#define MASK_REFRESH_FRAMES 60u

/* timer 只和 0/16/18/999 比较；60.0f 稳定落在「长按」档。写位模式避免软浮点常量池。 */
#define AIM_TIMER_LATCH 0x42700000u

/* ------------------------------------------------------------ 数值小工具 */

static inline int finite_sane(float v)
{
    if (!(v > -POS_SANE)) return 0;
    if (!(v < POS_SANE)) return 0;
    return 1;
}

static float clampf(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* 内存是否映射：svc 0x6 QueryMemory(info, _, addr)。
 * MemoryInfo 布局（runtime/kernel.c query_memory）：u64 addr @0，u64 size @8。 */
static int mem_mapped_raw(u32 addr, u32 size)
{
    static u32 info[10];
    u32 base, sz;

    if (!size) return 0;
    {
        register u32 r0 __asm__("r0") = (u32)info;
        register u32 r1 __asm__("r1") = 0;
        register u32 r2 __asm__("r2") = addr;
        __asm__ volatile("svc #6" : "+r"(r0), "+r"(r1), "+r"(r2) : : "memory");
        if (r0 != 0) return 0;
    }
    base = info[0];
    sz = info[2];
    if (addr < base) return 0;
    return (addr - base) + size <= sz;
}

static inline int mem_ok(u32 addr, u32 size)
{
    if (!ptr_ok(addr)) return 0;
    if (!g_guard_ok) return 1;
    return mem_mapped_raw(addr, size);
}

/* 软件开方（避免解释器分派歧义） */
static float fsqrt(float v)
{
    union { float f; u32 u; } t;
    float x;
    int i;

    if (!(v > 0.0f)) return 0.0f;
    if (v == 1.0f) return 1.0f;

    t.f = v;
    t.u = (t.u >> 1) + 0x1fc00000u;
    x = t.f;
    if (!(x > 0.0f)) x = 1.0f;
    for (i = 0; i < 6; i++) x = 0.5f * (x + v / x);
    return x;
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
    while (*s >= '0' && *s <= '9') { n = n * 10 + (*s - '0'); s++; any = 1; }
    if (!any) return 0;
    *out = n * sign;
    return 1;
}

static int p_float(const char *s, float *out)
{
    int sign = 1, any = 0;
    float v = 0.0f, scale = 0.1f;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { sign = -1; s++; } else if (*s == '+') s++;
    while (*s >= '0' && *s <= '9') { v = v * 10.0f + (float)(*s - '0'); s++; any = 1; }
    if (*s == '.') {
        s++;
        while (*s >= '0' && *s <= '9') { v += (float)(*s - '0') * scale; scale *= 0.1f; s++; any = 1; }
    }
    if (!any) return 0;
    *out = v * (float)sign;
    return 1;
}

static void f_int(char *d, float v, int max)
{
    char tmp[16];
    int i = 0, n = 0, whole;

    if (v < 0.0f) v = 0.0f;
    whole = (int)(v + 0.5f);
    do { tmp[i++] = (char)('0' + whole % 10); whole /= 10; } while (whole > 0 && i < 12);
    while (i > 0 && n + 1 < max) d[n++] = tmp[--i];
    d[n] = 0;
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
        forge_log(1, "[CamDistance2] 没有 %s，用默认值", INI_NAME);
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
            float fv = 0.0f;
            s_trim(line);
            val = line + e + 1;
            s_trim(val);
            if (s_eq(line, "enabled") && p_int(val, &iv)) g_enabled = iv ? 1 : 0;
            else if (s_eq(line, "no_scope") && p_int(val, &iv)) g_no_scope = iv ? 1 : 0;
            else if (s_eq(line, "freeaim") && p_int(val, &iv)) g_freeaim = iv ? 1 : 0;
            else if (s_eq(line, "sync_aim") && p_int(val, &iv)) g_sync_aim = iv ? 1 : 0;
            else if (s_eq(line, "cancel_aim") && p_int(val, &iv)) g_sync_aim = iv ? 1 : 0;  /* 旧键兼容 */
            else if (s_eq(line, "normal_pct") && p_float(val, &fv)) g_normal_pct = fv;
            else if (s_eq(line, "aim_pct") && p_float(val, &fv)) g_aim_pct = fv;
            else if (s_eq(line, "aim_lat") && p_float(val, &fv)) g_aim_lat = fv;
        }
    }

    g_normal_pct = clampf(g_normal_pct, PCT_MIN, PCT_MAX);
    g_aim_pct = clampf(g_aim_pct, PCT_MIN, PCT_MAX);
    g_aim_lat = clampf(g_aim_lat, LAT_MIN, LAT_MAX);

    forge_log(1, "[CamDistance2] 读取 %s：瞄准视角调整=%d 移除瞄准镜=%d 解锁准星=%d 同步=%d 普通=%.0f%% 瞄准=%.0f%% 横移=%.0f%%",
              INI_NAME, (int)g_enabled, (int)g_no_scope, (int)g_freeaim, (int)g_sync_aim,
              (double)g_normal_pct, (double)g_aim_pct, (double)g_aim_lat);
}

static void settings_save(void)
{
    char text[INI_MAX];
    char num[24];
    ImFileHandle f;
    u64 wrote;
    int n;

    if (g_save_failed) return;

    text[0] = 0;
    s_cat(text, "enabled=", (int)sizeof text);
    s_cat(text, g_enabled ? "1" : "0", (int)sizeof text);
    s_cat(text, "\nno_scope=", (int)sizeof text);
    s_cat(text, g_no_scope ? "1" : "0", (int)sizeof text);
    s_cat(text, "\nfreeaim=", (int)sizeof text);
    s_cat(text, g_freeaim ? "1" : "0", (int)sizeof text);
    s_cat(text, "\nsync_aim=", (int)sizeof text);
    s_cat(text, g_sync_aim ? "1" : "0", (int)sizeof text);
    s_cat(text, "\nnormal_pct=", (int)sizeof text);
    f_int(num, g_normal_pct, (int)sizeof num);
    s_cat(text, num, (int)sizeof text);
    s_cat(text, "\naim_pct=", (int)sizeof text);
    f_int(num, g_aim_pct, (int)sizeof num);
    s_cat(text, num, (int)sizeof text);
    s_cat(text, "\naim_lat=", (int)sizeof text);
    f_int(num, g_aim_lat, (int)sizeof num);
    s_cat(text, num, (int)sizeof text);
    s_cat(text, "\n", (int)sizeof text);
    n = s_len(text);

    f = igImFileOpen(INI_NAME, "wb");
    if (!f) {
        g_save_failed = 1;
        forge_log(2, "[CamDistance2] 打不开 %s，设置未保存", INI_NAME);
        return;
    }
    wrote = igImFileWrite(text, 1, (u64)n, f);
    igImFileClose(f);

    if ((int)wrote == n) {
        forge_log(1, "[CamDistance2] 设置已保存：瞄准视角调整=%d 移除瞄准镜=%d 解锁准星=%d 同步=%d 普通=%.0f%% 瞄准=%.0f%% 横移=%.0f%%",
                  (int)g_enabled, (int)g_no_scope, (int)g_freeaim, (int)g_sync_aim,
                  (double)g_normal_pct, (double)g_aim_pct, (double)g_aim_lat);
    } else {
        g_save_failed = 1;
        forge_log(2, "[CamDistance2] 写 %s 只写了 %d/%d 字节", INI_NAME, (int)wrote, n);
    }
}

/* ------------------------------------------------ 相机几何 */

typedef struct {
    float fx, fy, fz;      /* forward：eye -> target（单位向量） */
    float rx, ry, rz;      /* right：fwd × up（单位向量） */
    float s;               /* dot(hunter - eye, fwd) 猎人沿视线的前后距离 */
    float r;               /* dot(hunter - eye, right) 猎人的横向偏移 */
} CamGeo;

static int cam_geo(u32 cam, u32 p, CamGeo *g)
{
    float ex, ey, ez, tx, ty, tz, ux, uy, uz;
    float dx, dy, dz, len, hx, hy, hz, vx, vy, vz;
    float rx, ry, rz, rlen, s, r;

    ex = rdf(cam + CAM_EYE + 0);
    ey = rdf(cam + CAM_EYE + 4);
    ez = rdf(cam + CAM_EYE + 8);
    if (!finite_sane(ex) || !finite_sane(ey) || !finite_sane(ez)) return 0;

    tx = rdf(cam + CAM_TARGET + 0);
    ty = rdf(cam + CAM_TARGET + 4);
    tz = rdf(cam + CAM_TARGET + 8);
    if (!finite_sane(tx) || !finite_sane(ty) || !finite_sane(tz)) return 0;

    dx = tx - ex; dy = ty - ey; dz = tz - ez;
    len = fsqrt(dx * dx + dy * dy + dz * dz);
    if (!(len > 1.0f)) return 0;
    dx /= len; dy /= len; dz /= len;

    /* right = fwd × up；up 不可用或与视线平行时用世界 Z 兜底 */
    ux = rdf(cam + CAM_UP + 0);
    uy = rdf(cam + CAM_UP + 4);
    uz = rdf(cam + CAM_UP + 8);
    if (!finite_sane(ux) || !finite_sane(uy) || !finite_sane(uz)) {
        ux = 0.0f; uy = 1.0f; uz = 0.0f;
    }
    rx = dy * uz - dz * uy;
    ry = dz * ux - dx * uz;
    rz = dx * uy - dy * ux;
    rlen = fsqrt(rx * rx + ry * ry + rz * rz);
    if (!(rlen > 0.0001f)) {
        ux = 0.0f; uy = 0.0f; uz = 1.0f;
        rx = dy * uz - dz * uy;
        ry = dz * ux - dx * uz;
        rz = dx * uy - dy * ux;
        rlen = fsqrt(rx * rx + ry * ry + rz * rz);
        if (!(rlen > 0.0001f)) return 0;
    }
    rx /= rlen; ry /= rlen; rz /= rlen;

    if (!mem_ok(p, P_POS_Z + 4)) return 0;
    hx = rdf(p + P_POS_X);
    hy = rdf(p + P_POS_Y);
    hz = rdf(p + P_POS_Z);
    if (!finite_sane(hx) || !finite_sane(hy) || !finite_sane(hz)) return 0;

    vx = hx - ex; vy = hy - ey; vz = hz - ez;
    s = vx * dx + vy * dy + vz * dz;
    if (!(s > S_MIN && s < S_MAX)) return 0;
    r = vx * rx + vy * ry + vz * rz;

    vx = ex - hx; vy = ey - hy; vz = ez - hz;
    len = fsqrt(vx * vx + vy * vy + vz * vz);
    if (!(len > HUNTER_LEN_MIN && len < HUNTER_LEN_MAX)) return 0;

    g->fx = dx; g->fy = dy; g->fz = dz;
    g->rx = rx; g->ry = ry; g->rz = rz;
    g->s = s; g->r = r;
    return 1;
}

/* 沿 fwd 前后移动 back（>0 = 后退），再沿 right 横向移动 lat。 */
static int camera_apply(u32 cam, u32 p, const CamGeo *g, float back, float lat, u32 *saved)
{
    float ex, ey, ez, nx, ny, nz, hx, hy, hz, vx, vy, vz;
    int guard;

    if (back < SHIFT_DEADZONE && back > -SHIFT_DEADZONE) back = 0.0f;
    if (lat < SHIFT_DEADZONE && lat > -SHIFT_DEADZONE) lat = 0.0f;
    if (back == 0.0f && lat == 0.0f) return 0;

    back = clampf(back, -SHIFT_MAX, SHIFT_MAX);
    lat = clampf(lat, -SHIFT_MAX, SHIFT_MAX);

    ex = rdf(cam + CAM_EYE + 0);
    ey = rdf(cam + CAM_EYE + 4);
    ez = rdf(cam + CAM_EYE + 8);

    if (mem_ok(p, P_POS_Z + 4)) {
        hx = rdf(p + P_POS_X);
        hy = rdf(p + P_POS_Y);
        hz = rdf(p + P_POS_Z);
        if (finite_sane(hx) && finite_sane(hy) && finite_sane(hz)) {
            for (guard = 0; guard < 10; guard++) {
                nx = ex - g->fx * back + g->rx * lat;
                ny = ey - g->fy * back + g->ry * lat;
                nz = ez - g->fz * back + g->rz * lat;
                vx = nx - hx; vy = ny - hy; vz = nz - hz;
                if (fsqrt(vx * vx + vy * vy + vz * vz) >= MIN_HUNTER_DIST) break;
                back *= 0.5f;
                lat *= 0.5f;
            }
            if (back == 0.0f && (lat < SHIFT_DEADZONE && lat > -SHIFT_DEADZONE)) return 0;
        }
    }

    saved[0] = rd32(cam + CAM_EYE + 0);
    saved[1] = rd32(cam + CAM_EYE + 4);
    saved[2] = rd32(cam + CAM_EYE + 8);

    wrf(cam + CAM_EYE + 0, ex - g->fx * back + g->rx * lat);
    wrf(cam + CAM_EYE + 4, ey - g->fy * back + g->ry * lat);
    wrf(cam + CAM_EYE + 8, ez - g->fz * back + g->rz * lat);
    return 1;
}

/* ---------------------------------------------------- 越肩判定 */

/* 弩枪判定：轻弩与重弩共用同一套越肩 / 瞄准逻辑。
 * 两个 vtable 都是实测值（轻弩 0x174C694、重弩 0x174BDC4）。 */
static int is_bowgun(u32 p)
{
    u32 vt = rd32(p);
    return vt == (u32)g_text + OFF_VT_LBG || vt == (u32)g_text + OFF_VT_HBG;
}

static int lbg_shoulder(u32 p)
{
    if (!mem_ok(p, P_R_MODE + 4)) return 0;
    if (!is_bowgun(p)) return 0;
    if (!rd8(p + P_DRAWN)) return 0;
    if (!(rd8(p + P_LOCAL) & 1u)) return 0;
    return rd32(p + P_R_MODE) == 1u;
}

/* ---------------------------------------------------- 场景（是否在图上）判定 */

/* 取相机对象的 vtable（模块基址 + 偏移），失败返回 0。
 *
 * DTI（mhgu_dti_dump.h）与构造函数双向核对：
 *     uQuestCamera   vftable 0x1730D0C —— sub_6001FA00 里 `*(_DWORD *)a1 = off_61730D0C`
 *     uVillageCamera vftable 0x1730E10 —— sub_6002AB10 里 `*(_DWORD *)v1 = off_61730E10`
 *
 * 全模块只有 3 张 vtable 的第 19 项是 lookAt（sub_6001C33C），即本插件 hook 的入口
 * （decompiled/main.c 里 `&sub_6001C33C` 只出现在 92144 / 92175 / 92207）：
 *     off_61730C28 基类相机、off_61730D0C 任务相机、off_61730E10 城镇相机。
 * 所以「谁在调 lookAt」= 读相机对象首 DWORD 就能确定。 */
static u32 cam_vtable(u32 cam)
{
    if (!ptr_ok(cam)) return 0;
    if (!mem_ok(cam, 4)) return 0;
    return rd32(cam);
}

/* 1 = 可以套用「普通视角缩放」，0 = 城镇/集会所相机（不套用）。
 *
 * 只排除 uVillageCamera：城镇、集会所用它，而它的 lookAt 与任务相机是同一个函数，
 * 这正是「回城后普通视角缩放仍在生效、人物被拉远」的来源。
 * 其它相机（含以后可能新增的类）一律维持原来的行为，不做猜测性拦截。 */
static int is_field_camera(u32 vt)
{
    if (!vt) return 1;                                  /* 读不到就按原样，不改变既有行为 */
    return vt != (u32)g_text + OFF_VT_VILLAGECAM;
}

/* ---------------------------------------------------------- lookAt 钩子 */

static int detour_lookat(u32 out, u32 cam)
{
    u32 saved[3];       /* 只备份 eye；原版横移本来就只搬 eye 不搬 target */
    u32 p = 0;
    int moved = 0, r;

    if (!ptr_ok(cam)) return g_orig_lookat(out, cam);

    g_frames++;
    g_cam_seen = cam;

    if (mem_ok(cam, CAM_PLAYER + 4)) p = rd32(cam + CAM_PLAYER);

    if (g_enabled) {
        CamGeo geo = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
        int shoulder, have, in_quest;
        u32 vt = cam_vtable(cam);

        in_quest = is_field_camera(vt);
        {
            /* 诊断日志：相机类变了就打一次（带 vtable 偏移），便于核对
             * 城镇 = +0x1730E10、图上 = +0x1730D0C。只在变化时打，不刷屏。 */
            u32 vtoff = (vt && vt > g_text) ? (vt - g_text) : 0u;
            if (vtoff != g_cam_vt_seen) {
                g_cam_vt_seen = vtoff;
                forge_log(1, "[CamDistance2] 相机类 -> vtable +0x%X（%s，普通视角缩放%s生效）",
                          (unsigned)vtoff,
                          in_quest ? "图上" : "城镇/集会所",
                          in_quest ? "" : "不");
            }
        }

        shoulder = lbg_shoulder(p);
        have = cam_geo(cam, p, &geo);

        g_blend += (1.0f - g_blend) * BLEND_SMOOTH;
        if (g_blend > 0.98f) g_blend = 1.0f;

        {
            /* 两个通道的倍率各自平滑靠拢自己的目标，到位后精确吸附到目标值：
             * 目标 100% ⇒ 倍率恰好 1.000f ⇒ 位移恰好 0，所以「全部默认」必然等于原版。
             * 勾选同步时，越肩前后距离走 g_norm_s 分支（见下），倍率通道取 1.0 不参与。
             *
             * 「普通视角缩放」只在任务/地图相机（uQuestCamera）上生效：
             * 城镇、集会所用的是 uVillageCamera，挂在同一个 lookAt 上，
             * 所以这里按相机类型把目标倍率压回 1.0，位移精确为 0，
             * 回城后依然看到原版视角。倍率是平滑过去的，切换场景不会跳变。 */
            float tgt_n   = in_quest ? (g_normal_pct / 100.0f) : 1.0f;
            float tgt_a   = g_sync_aim ? 1.0f : (g_aim_pct / 100.0f);
            float tgt_lat = g_aim_lat / 100.0f;

            if (!g_scale_init) {
                g_scale_init = 1;
                g_scale_n = tgt_n;
                g_scale_a = tgt_a;
                g_scale_lat = tgt_lat;
                g_ots_blend = (float)shoulder;
            }
            /* 城镇相机：普通通道立刻归位到 100%（位移精确为 0，一个字节都不写），
             * 这样回城那一帧起就完全没有缩放，不会出现「进城后还在缓慢收回去」的过渡。 */
            if (!in_quest) g_scale_n = 1.0f;
            else if (fabsf_(g_scale_n - tgt_n) < SCALE_SNAP) g_scale_n = tgt_n;
            else g_scale_n += (tgt_n - g_scale_n) * SCALE_SMOOTH;
            if (fabsf_(g_scale_a - tgt_a) < SCALE_SNAP) g_scale_a = tgt_a;
            else g_scale_a += (tgt_a - g_scale_a) * SCALE_SMOOTH;
            if (fabsf_(g_scale_lat - tgt_lat) < SCALE_SNAP) g_scale_lat = tgt_lat;
            else g_scale_lat += (tgt_lat - g_scale_lat) * SCALE_SMOOTH;

            /* 普通↔越肩的交接：两个通道倍率不同时（例如普通 200%、瞄准 100%），
             * 直接切换会看到一次距离跳变。这里用十几帧把两边的倍率交叉过去，
             * 位移本身仍然逐帧乘「当帧原版 s」，所以几何相位不变，只是倍率过渡。 */
            {
                float ots_tgt = shoulder ? 1.0f : 0.0f;
                if (fabsf_(g_ots_blend - ots_tgt) < SCALE_SNAP) g_ots_blend = ots_tgt;
                else g_ots_blend += (ots_tgt - g_ots_blend) * OTS_SMOOTH;
                /* 城镇相机：越肩通道同样直接压到 0，保证回城后一个字节都不写 */
                if (!in_quest) g_ots_blend = 0.0f;
            }
        }

        if (have) {
            /* 全部相对「本帧原版几何」实时计算：
             * 倍率 1.0（滑块 100%）时 back / lat 精确为 0 → camera_apply 不写任何内存 */
            float scale = g_scale_n + (g_scale_a - g_scale_n) * g_ots_blend;
            float back_norm = geo.s * (scale - 1.0f) * g_blend;
            /* 稳态距离还没测得（刚启用就已在越肩）时回落到当帧 s，即不产生位移 */
            float lock_base = g_norm_s_ok ? g_norm_s : geo.s;
            float back_lock = (lock_base - geo.s) * g_blend;
            float back;
            float lat = geo.r * (1.0f - g_scale_lat) * g_ots_blend * g_blend;

            /* 退出收尾的解锁条件：锁定公式与普通公式数值重合（差额小于 1 单位）
             * 或者超过帧上限。这样交回普通公式时不会产生任何跳变。 */
            if (shoulder) {
                g_ots_lock = g_sync_aim ? 1u : 0u;
                g_ots_exit = 0;
            } else if (g_ots_lock && g_sync_aim) {
                float diff = back_lock - back_norm;
                if (diff < 0.0f) diff = -diff;
                if (diff < OTS_EXIT_EPS || g_ots_exit >= OTS_EXIT_MAX) {
                    forge_log(1, "[CamDistance2] 同步退出收尾完成（%u 帧，残差 %.1f，s %.0f / 稳态 %.0f）",
                              g_ots_exit, (double)diff, (double)geo.s, (double)g_norm_s);
                    g_ots_lock = 0;
                    g_ots_exit = 0;
                } else {
                    g_ots_exit++;
                }
            } else {
                g_ots_lock = 0;
                g_ots_exit = 0;
            }

            if (g_ots_lock && g_sync_aim) {
                /* 越肩中：前后距离直接对齐「普通视角稳态距离」，不用百分比缩放，
                 * 所以只剩横向偏移，不会被拉近。
                 * 退出收尾：s 正在从越肩距离恢复成普通距离，这一段必须继续锁住同一个
                 * 稳态距离，否则 back 会在退出那一帧突然归零 → 相机先被拉近，
                 * 再跟着 s 的恢复斜着退回去（就是「跳变 + 非原路」的来源）。
                 * 锁到两个公式重合再交回，交接点数值连续。 */
                back = back_lock;
            } else {
                back = back_norm;
            }

            /* 记录普通视角稳态距离：原版几何 + 本帧应用的位移 = 玩家实际看到的距离。
             * 同步模式下越肩/收尾期间锁住它，避免拿越肩残留的 s 覆盖掉普通值。
             * 城镇相机不记录：两边的距离尺度完全不同，记进去会污染回图后第一次
             * 越肩同步的基准（越肩只在任务里发生）。 */
            if (in_quest && !shoulder && !(g_ots_lock && g_sync_aim)) {
                g_norm_s = geo.s + geo.s * (scale - 1.0f) * g_blend;
                g_norm_s_ok = (u8)(g_norm_s > NORM_S_MIN ? 1 : 0);
            }

            /* 城镇/集会所相机：三个通道一律按 100% 处理，位移强制归零。
             * 这一层是最后一道闸门 —— 即使普通倍率、越肩交叉、同步锁定里有任何残留，
             * 回城后也不会写相机内存，画面与未装 MOD 完全一致。
             * 越肩只可能发生在任务里，所以这里的锁定状态一并清掉。 */
            if (!in_quest) {
                back = 0.0f;
                lat = 0.0f;
                g_ots_lock = 0;
                g_ots_exit = 0;
            }

            g_back_now = back;
            g_lat_now = lat;

            moved = camera_apply(cam, p, &geo, back, lat, saved);
            if (moved) {
                if (shoulder) {
                    g_aim_frames++;
                    if (g_aim_frames == 1)
                        forge_log(1, "[CamDistance2] 越肩位移 %.0f（原版 s %.0f, 倍率 %.2f, 同步 %d, 普通稳态 %.0f）横移 %.0f",
                                  (double)back, (double)geo.s, (double)scale,
                                  (int)g_sync_aim, (double)g_norm_s, (double)lat);
                } else {
                    g_normal_frames++;
                    if (g_normal_frames == 1)
                        forge_log(1, "[CamDistance2] 普通位移 %.0f（原版 s %.0f, 倍率 %.2f）",
                                  (double)back, (double)geo.s, (double)scale);
                }
            }
        } else {
            g_back_now = 0.0f;
            g_lat_now = 0.0f;
        }
    } else {
        /* 总开关关掉：什么都不算、什么都不写，完全回原版 */
        g_blend = 0.0f;
        g_scale_init = 0;
        g_ots_blend = 0.0f;
        g_back_now = 0.0f;
        g_lat_now = 0.0f;
    }

    /* ---- 原函数 ---- */
    r = g_orig_lookat(out, cam);

    /* ---- 立即复原 ---- */
    if (moved) {
        wr32(cam + CAM_EYE + 0, saved[0]);
        wr32(cam + CAM_EYE + 4, saved[1]);
        wr32(cam + CAM_EYE + 8, saved[2]);
    }
    return r;
}

/* ========================================== B. 移除瞄准镜（弩枪自由视角） */

/* ==================================================================
 * C. 同时解锁射击准星（原「弩后座自由瞄准 v1.3.0」，作为 B 的子选项）
 *
 * 后座期（射出 → 下一发就绪）准星完全不能动。本段在后座窗口内接管鼠标输入。
 *
 * 实现与 v1.3.0 完全一致，与 A/B 两段互不干扰：
 *   · 判据：main+0x2A1738（俯仰应用）本帧没跑
 *           且 player+0x14A0 / 0x14B8 自上一帧末尾未被他人改动（写入冲突检测）
 *   · 输入：forge_input_getMouseMove，换算照抄宿主 mousecam.c 的 aim_turn
 *   · 写入：player+0x14A0 / 0x14B8 / 0x14BC / 0x2714，与相机眼睛角 0x9D8 / 0x9DC
 *           目标角 0x9E8 / 0x9EC 一律不碰
 *
 * 与 A 段共存：A 段只临时改 cam+0x40..0x48（眼睛位置），调原函数后立刻还原，
 * 且不改任何角度字段；C 段只改角度字段，不改位置。两组字段不重叠。
 * 与 B 段共存：B 段只写 player 的按钮位与越肩档位，不碰角度字段。
 *
 * 界面：勾选「移除瞄准镜」后才显示「同时解锁射击准星」。
 * ================================================================== */

/* ---- C 段状态（g_freeaim 已在 B 段上方定义） ---- */
static float g_fa_rest_yaw;            /* 鼠标残差，照抄宿主的 g_rest_yaw */
static float g_fa_rest_pitch;
static u32 g_fa_apply_calls;           /* 本帧 0x2A1738 调用计数（传感器） */
static int (*g_orig_pitch_apply)(u32 p, u32 mode, u32 yaw, u32 flag);

/* 冲突检测快照 */
static u8  g_fa_snap_valid;
static u32 g_fa_snap_p;
static u16 g_fa_snap_yaw;
static u32 g_fa_snap_pct_bits;

/* 后座窗口统计 */
static u8  g_fa_prev;
static u32 g_fa_frames;
static u32 g_fa_total;
static u32 g_fa_sessions;
static u32 g_fa_yield_write;
static u32 g_fa_yield_chain;
static u32 g_fa_log_act_w;
static u32 g_lbg_act;

/* 派生角 0x2714（公式与反编译 sub_602A1738 case 0 一致，已逐样本核对） */
static void fa_write_derived(u32 p, float pct)
{
    int whole = (int)pct;
    float base = (float)whole / 100.0f;
    float k = (base >= 0.0f) ? 45.0f : 30.0f;
    int der = (int)(base * k * 182.04f + 0.5f);
    wr16(p + P_AIM_PITCH_ANG, (u16)(short)der);
}

static void fa_snapshot(u32 p)
{
    g_fa_snap_valid = 1;
    g_fa_snap_p = p;
    g_fa_snap_yaw = rd16(p + P_AIM_YAW);
    g_fa_snap_pct_bits = rd32(p + P_AIM_PITCH_PCT);
}

static int fa_conflict(u32 p)
{
    if (!g_fa_snap_valid || g_fa_snap_p != p) return 0;
    if (rd16(p + P_AIM_YAW) != g_fa_snap_yaw) return 1;
    if (rd32(p + P_AIM_PITCH_PCT) != g_fa_snap_pct_bits) return 1;
    return 0;
}

/* 读游戏自己的瞄准反转位（options +0x66），与宿主同一地址 */
static u32 fa_invert_bits(void)
{
    if (!mem_ok(0x1A8CA48u, 4)) return 0;
    {
        u32 opts = rd32(0x1A8CA48u);
        if (!opts || !mem_ok(opts + 0x66u, 1)) return 0;
        return rd8(opts + 0x66u);
    }
}

/*
 * 照抄宿主 runtime/hle/mousecam.c 的 aim_turn：
 *   目标角与眼睛角同步加同一增量 → 眼睛不需要追，零延迟
 *   浮点残差 + (int) 截断 → 慢速不丢步，与原生逐单位一致
 */
static void fa_take_mouse(u32 p, u32 cam)
{
    float dx = 0.0f, dy = 0.0f;
    float s = 0.08f * (65536.0f / 360.0f);
    float yaw, pitch;
    int iy, ip;
    u32 invert;

    forge_input_getMouseMove(&dx, &dy);
    invert = fa_invert_bits();

    yaw = -dx * s;
    pitch = -dy * s;
    if (invert & 1u) pitch = -pitch;
    if (invert & 2u) yaw = -yaw;

    yaw += g_fa_rest_yaw;
    pitch += g_fa_rest_pitch;
    iy = (int)yaw;
    ip = (int)pitch;
    g_fa_rest_yaw = yaw - (float)iy;
    g_fa_rest_pitch = pitch - (float)ip;

    if (iy) {
        wr16(p + P_AIM_YAW, (u16)((rd16(p + P_AIM_YAW) + (u16)(short)iy) & 0xFFFF));
        wr16(cam + CAM_YAW, (u16)((rd16(cam + CAM_YAW) + (u16)(short)iy) & 0xFFFF));
    }

    if (ip) {
        float was = rdf(p + P_AIM_PITCH_PCT);
        float aim = was + (float)ip / 102.4f;
        int moved;

        if (aim > 100.0f) aim = 100.0f;
        if (aim < -100.0f) aim = -100.0f;
        moved = (int)((aim - was) * 102.4f);

        wrf(p + P_AIM_PITCH_PCT, aim);
        wrf(p + P_AIM_PITCH_MIR, aim);
        fa_write_derived(p, aim);

        if (moved) wr16(cam + CAM_PITCH, (u16)((rd16(cam + CAM_PITCH) + (u16)(short)moved) & 0xFFFF));
    }
}

/* 每帧末（forge_onUpdate 里）做后座判定与接管 */
static void freeaim_tick(void)
{
    u32 p, cam;
    int chain_ran, conflict, take;

    if (!g_freeaim || !g_no_scope) {
        /* 子选项关掉、或父选项「移除瞄准镜」没勾：完全不介入 */
        if (g_fa_prev) {
            forge_log(1, "[freeaim] 后座窗口结束（开关关闭）：%u 帧", g_fa_frames);
            g_fa_prev = 0;
            g_fa_frames = 0;
        }
        g_fa_snap_valid = 0;
        return;
    }

    cam = g_cam_seen;
    if (!ptr_ok(cam) || !mem_ok(cam, CAM_PLAYER + 4)) { g_fa_snap_valid = 0; return; }

    p = g_lbg_player;
    if (!mem_ok(p, P_AIM_PITCH_ANG + 2)) {
        p = rd32(cam + CAM_PLAYER);
        if (!mem_ok(p, P_AIM_PITCH_ANG + 2)) { g_fa_snap_valid = 0; return; }
    }

    /* 拔刀 + 越肩档位 1 + 持弩 */
    if (!rd8(p + P_DRAWN) || rd32(p + P_R_MODE) != 1u || !is_bowgun(p)) {
        if (g_fa_prev) {
            forge_log(1, "[freeaim] 后座窗口结束（退出越肩）：%u 帧", g_fa_frames);
            g_fa_prev = 0;
            g_fa_frames = 0;
        }
        g_fa_snap_valid = 0;
        return;
    }

    chain_ran = (g_fa_apply_calls > 0u) ? 1 : 0;
    conflict = chain_ran ? 0 : fa_conflict(p);
    take = (!chain_ran && !conflict) ? 1 : 0;

    g_lbg_act = ((u32)rd16(p + 0x2506u) << 16) | rd16(p + 0x250Au);

    if (!take) {
        if (g_fa_prev) {
            forge_log(1, "[freeaim] 后座窗口结束：%u 帧", g_fa_frames);
            g_fa_prev = 0;
            g_fa_frames = 0;
        }
        if (chain_ran) g_fa_yield_chain++;
        else {
            g_fa_yield_write++;
            if (g_lbg_act != g_fa_log_act_w) {
                g_fa_log_act_w = g_lbg_act;
                forge_log(1, "[freeaim] 让开(别人在写) act=%08X", g_lbg_act);
            }
        }
        fa_snapshot(p);
        return;
    }

    if (!g_fa_prev) {
        g_fa_prev = 1;
        g_fa_frames = 0;
        g_fa_sessions++;
        forge_log(1, "[freeaim] 后座窗口开始：pct=%.1f yaw=%d",
                  (double)rdf(p + P_AIM_PITCH_PCT), (int)(short)rd16(p + P_AIM_YAW));
    }
    g_fa_frames++;
    g_fa_total++;

    fa_take_mouse(p, cam);
    fa_snapshot(p);
}

/* 俯仰应用传感器（只计数，原样放行） */
static int detour_pitch_apply(u32 p, u32 mode, u32 yaw, u32 flag)
{
    g_fa_apply_calls++;
    return g_orig_pitch_apply(p, mode, yaw, flag);
}

/* ================================================================== */

static u32 mask_fetch(void)
{
    u32 (*fn)(void) = (u32 (*)(void))((u32)g_text + OFF_R_ROLE_FN);
    u32 m = fn();
    if (m != R_ROLE_R && m != R_ROLE_ZR) m = R_ROLE_R;
    return m;
}

static inline u32 mask_get(void)
{
    if (g_lbg_mask == 0u || ++g_lbg_mask_tick >= MASK_REFRESH_FRAMES) {
        g_lbg_mask = mask_fetch();
        g_lbg_mask_tick = 0;
    }
    return g_lbg_mask;
}

static void lbg_state_reset(void)
{
    g_lbg_hold = 0;
    g_lbg_tapped = 0;
}

/* 进入越肩的那一帧，把「朝向」对齐到当前相机，复刻原版表现。
 *
 * 复刻目标（原版长按 R 进越肩时的表现）：人物转过来面朝视角方向，视角本身不动。
 *
 * 依据（sub_60023EBC 的相机分支，逐分支核对过）：
 *     mode 0（无镜越肩）：cam+0x9DC(yaw) = player+0x14A0(瞄准朝向) + 0x8000
 *     mode 1/2（瞄准/镜内）：cam+0x9DC(yaw) = player+0x0FEC(身体朝向) + 0x8000
 * 这两行都是直接赋值、没有插值，所以是硬关系。
 *
 * 本 MOD 跳过瞄准镜阶段时，原版那次对齐也就被跳过了，0x14A0 还是旧值，
 * 相机立刻跳过去 —— 就是实测到的「人物不动、视角转到人物面向」。
 * 所以按下沿这一帧把两个字段都写成 cam_yaw + 0x8000：
 *     cam_yaw = (cam_yaw + 0x8000) + 0x8000 = cam_yaw   → 视角方向原样不动
 *     朝向    = cam_yaw + 0x8000 = 相机朝向           → 人物面朝视角方向
 *
 * 只写这一帧，之后右摇杆正常改朝向、相机按原版关系跟随。
 *
 * ---- 俯仰（pitch）----
 * mode 0 下 cam+0x9D8(pit) = (i16)player+0x2714，而 0x2714 是派生值，
 * 每帧被 sub_602A1738 用 player+0x14B8（百分比）重算。
 * 0x14B8 的正规写法只有一条路径 —— 原版进越肩时调的 sub_602A1A3C：
 *     从相机视图矩阵算出俯仰 → 归一化 → 写 a1[1326](0x14B8)
 *     → sub_60282420 把 0x14BC 同步成同一个值
 *
 * 我们自己算百分比再写回去，等于在「相机方向 → 0x14B8」这条链上又插了一个
 * 增益环节：写进去的值被相机读走、再被反算回百分比，误差每轮放大一点，
 * 就是「反复进出越肩偏移越来越大」的来源。量化也压不住，因为环还在。
 *
 * 所以这里**不写任何俯仰字段**，只调用游戏自己的 sub_602A1A3C 一次。
 * 它读的是当帧相机视图矩阵、按原版系数换算，等价于补上原版本来就会做的那一次，
 * 不构成新的反馈环，也就不会累积。 */
static void aim_align_from_camera(u32 p)
{
    u32 cam = g_cam_seen;
    u32 yaw;
    u16 old_aim, old_body, cam_yaw, old_pitch;
    int have_body;

    if (!cam || !mem_ok(cam, CAM_YAW + 2)) return;
    if (!mem_ok(p, P_AIM_YAW + 4)) return;      /* 下面按 DWORD 整写，验证 4 字节 */
    /* 只认跟随这名玩家的那台相机；不是同一个就不动，宁可保持原样 */
    if (!mem_ok(cam, CAM_PLAYER + 4)) return;
    if (rd32(cam + CAM_PLAYER) != p) return;

    have_body  = mem_ok(p, P_YAW + 4);
    cam_yaw    = rd16(cam + CAM_YAW);
    yaw        = (u32)(u16)(cam_yaw + 0x8000u);
    old_aim    = rd16(p + P_AIM_YAW);
    old_body   = have_body ? rd16(p + P_YAW) : 0u;
    old_pitch  = mem_ok(p, P_AIM_PITCH_ANG + 2) ? rd16(p + P_AIM_PITCH_ANG) : 0u;

    /* 游戏写这两个字段都是整 DWORD 覆盖、高 16 位补零，这里照做 */
    wr32(p + P_AIM_YAW, yaw);
    if (have_body) wr32(p + P_YAW, yaw);

    /* 俯仰：借游戏自己的算法，不自己算、不自己写 */
    ((void (*)(u32))((u32)g_text + OFF_AIM_PITCH_FN))(p);

    g_ots_watch = OTS_WATCH_FRAMES;

    forge_log(1, "[lbg] 越肩进入：对齐相机 yaw %u → 瞄准 %u->%u 身体 %u->%u | 俯仰 %d->%d",
              (unsigned)cam_yaw, (unsigned)old_aim, (unsigned)yaw,
              (unsigned)old_body, (unsigned)(have_body ? yaw : 0u),
              (int)(short)old_pitch,
              (int)(short)(mem_ok(p, P_AIM_PITCH_ANG + 2) ? rd16(p + P_AIM_PITCH_ANG) : 0u));
}

/* 把「虚拟按住」收回成原版松手：held 清位、prev 置位，让游戏自己走退出越肩路径 */
static void lbg_release(u32 p)
{
    u32 m = mask_get();
    wr16(p + P_HELD,      (u16)(rd16(p + P_HELD) & ~m));
    wr16(p + P_HELD_PREV, (u16)(rd16(p + P_HELD_PREV) | m));
    lbg_state_reset();
}

static int detour_aim_timer(u32 p)
{
    u32 mask, m_stop;
    int is_lbg, drawn, is_local, raw_down, r;
    u16 raw;

    if (!ptr_ok(p)) return g_orig_timer(p);

    /* 开关未勾选：本段完全不介入（原版逻辑）。
     * 只有在「刚取消勾选、虚拟按住还没收回」这一种情况下补一帧松手，之后每帧零写入。 */
    if (!g_no_scope) {
        if (g_lbg_hold && p == g_lbg_player) lbg_release(p);
        else if (g_lbg_hold) lbg_state_reset();
        return g_orig_timer(p);
    }

    is_lbg   = is_bowgun(p);
    drawn    = rd8(p + P_DRAWN) != 0;
    is_local = (rd8(p + P_LOCAL) & 1u) != 0;

    /* 不是弩枪 / 没拔刀 / 不是本地 → 整段跳过；
     * 若上一帧还在虚拟按住，先补一帧「松手」，免得越肩卡在别的武器或收刀状态里 */
    if (!is_lbg || !drawn || !is_local) {
        if (g_lbg_hold) {
            m_stop = mask_get();
            wr16(p + P_HELD,      (u16)(rd16(p + P_HELD) & ~m_stop));
            wr16(p + P_HELD_PREV, (u16)(rd16(p + P_HELD_PREV) | m_stop));
            forge_log(1, "[lbg] hold -> A (%s)",
                      !is_lbg ? "not LBG" : (!drawn ? "sheathed" : "not local"));
            lbg_state_reset();
        }
        return g_orig_timer(p);
    }

    if (p != g_lbg_player) {           /* 换玩家对象：标记复位 */
        g_lbg_player = p;
        lbg_state_reset();
    }

    mask = mask_get();
    raw  = rd16(p + P_HELD);           /* 本帧游戏刚从手柄复制进来的真实值 */
    raw_down = (raw & mask) ? 1 : 0;

    /* 物理按下边沿：与游戏同源同帧，不受上帧注入影响（+0x13F4 每帧被覆盖） */
    if (raw_down && !g_lbg_tapped) {
        g_lbg_hold ^= 1u;
        forge_log(1, "[lbg] R tap -> hold=%s mask=0x%x act=%x/%x",
                  g_lbg_hold ? "B(hold)" : "A(release)", mask,
                  (unsigned)rd16(p + 0x2506), (unsigned)rd16(p + 0x250A));
        /* 只在「进入」这一帧补上朝向对齐；俯仰在下面置好 mode 之后再补 */
        if (g_lbg_hold) aim_align_from_camera(p);
    }
    g_lbg_tapped = (u8)raw_down;

    if (g_lbg_hold) {
        /* B 态：held 一直为真；prev 同步置位 → 不产生新的按下边沿。
         * trigger 字一律清掉：长按判定只看 held，清掉可避免误派生射击/攻击。 */
        wr16(p + P_HELD,      (u16)(raw | mask));
        wr16(p + P_HELD_PREV, (u16)(rd16(p + P_HELD_PREV) | mask));
    } else {
        /* A 态：held 清零、prev 置位 → 游戏看到「松手」。
         * 物理点按被这一行吃掉，所以不会再进瞄准镜；由 B 翻回 A 的当帧同样走这里，
         * 于是原版退出越肩的路径被触发。 */
        wr16(p + P_HELD,      (u16)(raw & ~mask));
        wr16(p + P_HELD_PREV, (u16)(rd16(p + P_HELD_PREV) | mask));
    }
    wr16(p + P_TRIG,      (u16)(rd16(p + P_TRIG) & ~mask));
    wr16(p + P_TRIG_PREV, (u16)(rd16(p + P_TRIG_PREV) & ~mask));

    /* 先跑原计时器（它负责 mode 0→1 与累加），再把累计值钉到「长按」档：
     * 本帧随后的武器 mapper 读到的就是钉住后的 timer。 */
    r = g_orig_timer(p);

    if (g_lbg_hold) {
        wr32(p + P_R_MODE, 1u);
        wr32(p + P_R_TIMER, AIM_TIMER_LATCH);

        /* 俯仰播种：必须在 P_R_MODE=1 之后，且要等一两帧。
         * 1) sub_602A1A3C 内部第一件事是 sub_6027BCD0(p) == 1（是否瞄准中），
         *    mode 没置好它直接 return，等于白调。
         * 2) 它读的是 dword_6184D750+84 的视图矩阵，进入那一帧这个矩阵还是
         *    普通视角的，再等 2 帧矩阵才更新成越肩机位 —— 但那时相机俯仰
         *    已经由 0x2714 决定了，播种就不起作用了。
         *    所以这里用「进入前的相机俯仰」直接给 0x14B8，不依赖矩阵，
         *    矩阵那条路留给原版自己每帧维护。 */
    }

    /* 进入后的观察窗口：只读，抓几帧 yaw 方便核对朝向是否一次到位 */
    if (g_ots_watch) {
        u32 cam = g_cam_seen;
        g_ots_watch--;
        if ((g_ots_watch % 15u) == 0u)
            forge_log(1, "[lbg] 越肩观察 剩余%2u 瞄准yaw %u 身体yaw %u 相机yaw %u 相机pitch %u",
                      g_ots_watch,
                      (unsigned)(mem_ok(p, P_AIM_YAW + 2) ? rd16(p + P_AIM_YAW) : 0u),
                      (unsigned)(mem_ok(p, P_YAW + 2) ? rd16(p + P_YAW) : 0u),
                      (unsigned)((cam && mem_ok(cam, CAM_YAW + 2)) ? rd16(cam + CAM_YAW) : 0u),
                      (unsigned)((cam && mem_ok(cam, CAM_PITCH + 2)) ? rd16(cam + CAM_PITCH) : 0u));
    }
    return r;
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
    static const char name[] = "弩瞄准优化";
    u32 i;

    if (!params) return;
    ver = (volatile u16 *)params;
    /* 声明需要 Forge >= 1.5.1。宿主只在「要求版本高于自身」时拒绝，
     * 所以 1.5.1 及以上（含 2.0.0）都能正常加载。 */
    ver[0] = 1;
    ver[1] = 5;
    ver[2] = 1;
    dst = (char *)params + 6;
    for (i = 0; i + 1 < sizeof(name) && name[i]; i++) dst[i] = name[i];
    dst[i] = 0;
}

void forge_onInit(void)
{
    u32 hook_a[6];      /* 每个 hook 用自己的返回槽，互不覆盖 */
    u32 hook_b[6];
    u32 hook_c[6];
    void *orig = 0;

    g_text = forge_mem_getMainTextAddr();
    if (!g_text) {
        forge_log(3, "[CamDistance2] 取不到 main 基址，两个功能都不启动");
        return;
    }

    g_guard_ok = (u8)(mem_mapped_raw(g_text, 4) ? 1 : 0);

    /* ---- A：相机 lookAt ---- */
    orig = 0;
    forge_hook_create(hook_a, (void *)(g_text + OFF_LOOKAT), (void *)detour_lookat, &orig);
    if (!orig) {
        forge_log(3, "[CamDistance2] lookAt 钩子失败（瞄准视角调整不生效）");
    } else {
        g_orig_lookat = (int (*)(u32, u32))(u32)orig;
        forge_log(1, "[CamDistance2] 瞄准视角调整就绪（main+0x%X，内存守卫%d）",
                  (unsigned)OFF_LOOKAT, (int)g_guard_ok);
    }

    /* ---- B：R 长按计时器 ---- */
    orig = 0;
    forge_hook_create(hook_b, (void *)(g_text + OFF_AIM_TIMER_FN),
                      (void *)detour_aim_timer, &orig);
    if (!orig) {
        forge_log(3, "[CamDistance2] 瞄准计时器钩子失败（移除瞄准镜不生效）");
    } else {
        g_orig_timer = (int (*)(u32))(u32)orig;
        lbg_state_reset();
        g_lbg_player = 0;
        g_lbg_mask = 0;
        g_lbg_mask_tick = 0;
        forge_log(1, "[CamDistance2] 移除瞄准镜就绪（main+0x%X，默认%s）",
                  (unsigned)OFF_AIM_TIMER_FN, g_no_scope ? "开" : "关");
    }

    /* ---- C：俯仰应用（只作后座判据的传感器，原样放行） ---- */
    orig = 0;
    forge_hook_create(hook_c, (void *)(g_text + 0x2A1738u), (void *)detour_pitch_apply, &orig);
    if (!orig) {
        forge_log(3, "[CamDistance2] 俯仰应用钩子失败（同时解锁射击准星不生效）");
    } else {
        g_orig_pitch_apply = (int (*)(u32, u32, u32, u32))(u32)orig;
        forge_log(1, "[CamDistance2] 同时解锁射击准星就绪（main+0x2A1738，默认%s）",
                  g_freeaim ? "开" : "关");
    }
}

void forge_onUpdate(float dt)
{
    static u32 last_log;

    (void)dt;
    g_updates++;

    if (!g_ini_loaded && g_updates >= 30u) settings_load();

    /* 勾选「同步瞄准缩放」期间瞄准通道直接用普通滑条的值（相机侧同一份计算），
     * 这里不改 g_aim_pct，取消同步后用户原来的瞄准值原样回来。 */

    if (g_save_wait && g_ini_loaded && g_updates - g_save_tick > SAVE_DELAY) {
        g_save_wait = 0;
        settings_save();
    }

    /* C 段：同时解锁射击准星（每帧判定后座窗口） */
    freeaim_tick();

    if (g_updates - last_log > 1800u) {
        last_log = g_updates;
        forge_log(0, "[CamDistance2] 更新 %u lookAt %u 普通 %u 越肩 %u 瞄准视角调整 %d 同步 %d 位移 %.0f/%.0f 移除瞄准镜 %d 解锁准星 %d(后座%u帧/让开%u+%u)",
                  g_updates, g_frames, g_normal_frames, g_aim_frames,
                  (int)g_enabled, (int)g_sync_aim, (double)g_back_now, (double)g_lat_now,
                  (int)g_no_scope, (int)g_freeaim,
                  g_fa_total, g_fa_yield_write, g_fa_yield_chain);
    }

    g_fa_apply_calls = 0;
}

/* ------------------------------------------------------------- ImGui 面板 */

static void mark_save(void)
{
    g_save_wait = 1;
    g_save_tick = g_updates;
}

void forge_onImGuiRender(void)
{
    ImVec2_c sz;
    u8 on = g_enabled;
    u8 sync = g_sync_aim;
    u8 scope = g_no_scope;
    u8 freeaim = g_freeaim;

    if (!igCollapsingHeader_TreeNodeFlags("弩瞄准优化", 0x20 /* DefaultOpen */)) return;

    /* ---- 第一项：移除瞄准镜（弩枪自由视角）。与下面的瞄准视角调整互不影响 ---- */
    if (igCheckbox("移除瞄准镜", &scope)) {
        /* 只翻开关位；残留的「虚拟按住」由下一帧 detour 在游戏线程里自己收回，
         * 不在 ImGui 线程里写玩家内存。 */
        g_no_scope = scope ? 1 : 0;
        forge_log(1, "[lbg] 移除瞄准镜 -> %s", g_no_scope ? "开" : "关（原版逻辑）");
        mark_save();
    }

    /* ---- 「移除瞄准镜」的子选项：同时解锁射击准星 ----
     * 只有勾选移除瞄准镜时才显示。父项关掉时本段完全不介入（freeaim_tick 里已判断），
     * 但保留用户原来的子项选择，下次勾回父项自动恢复。 */
    if (g_no_scope) {
        if (igCheckbox("同时解锁射击准星", &freeaim)) {
            g_freeaim = freeaim ? 1 : 0;
            if (!g_freeaim) {
                g_fa_prev = 0;
                g_fa_frames = 0;
                g_fa_snap_valid = 0;
                g_fa_rest_yaw = g_fa_rest_pitch = 0.0f;
            }
            forge_log(1, "[freeaim] 同时解锁射击准星 -> %s", g_freeaim ? "开" : "关（后座期不能移动准星）");
            mark_save();
        }
    }


    /* ---- 第二项：瞄准视角调整（总开关） ---- */
    if (igCheckbox("瞄准视角调整", &on)) {
        g_enabled = on ? 1 : 0;
        if (!g_enabled) {
            /* 取消勾选：立刻停止介入，下一帧 lookAt 就是一个字节都不写 */
            g_blend = 0.0f;
            g_back_now = 0.0f;
            g_lat_now = 0.0f;
        }
        forge_log(1, "[CamDistance2] 瞄准视角调整 -> %s", g_enabled ? "开" : "关（原版视角）");
        mark_save();
    }

    /* 未勾选总开关：它下属的设置一律不显示 */
    if (!g_enabled) return;

    if (igCheckbox("同步瞄准缩放", &sync)) {
        g_sync_aim = sync ? 1 : 0;
        /* 勾选时把瞄准缩放恢复原版，避免残留值造成不一致；取消勾选则解锁收尾窗口 */
        if (g_sync_aim) g_aim_pct = PCT_DEFAULT;
        else { g_ots_lock = 0; g_ots_exit = 0; }
        mark_save();
    }

    if (igSliderFloat("普通视角缩放", &g_normal_pct, PCT_MIN, PCT_MAX, "%.0f%%", 0)) mark_save();
    sz.x = 0.0f; sz.y = 0.0f;
    if (igButton("恢复普通默认", sz)) {
        g_normal_pct = PCT_DEFAULT;
        mark_save();
    }

    /* 同步时瞄准缩放不参与计算：置灰并固定原版 100% */
    igBeginDisabled(g_sync_aim ? 1 : 0);
    if (igSliderFloat("瞄准视角缩放", &g_aim_pct, PCT_MIN, PCT_MAX, "%.0f%%", 0)) mark_save();
    sz.x = 0.0f; sz.y = 0.0f;
    if (igButton("恢复瞄准默认", sz)) {
        g_aim_pct = PCT_DEFAULT;
        mark_save();
    }
    igEndDisabled();

    if (igSliderFloat("瞄准视角横移", &g_aim_lat, LAT_MIN, LAT_MAX, "%.0f%%", 0)) mark_save();
    sz.x = 0.0f; sz.y = 0.0f;
    if (igButton("恢复横移默认", sz)) {
        g_aim_lat = LAT_DEFAULT;
        mark_save();
    }
}