/*
 * 任务快速出发 — MHGU（Switch 1.4.0 数据 / MHGURecomp / Forge >= 1.5.1）
 *
 * 作用：接了任务之后，不用走到出发区，按一下键（默认键盘 P / 手柄 ZL）就直接出发。
 *       面板里可切换「直接出发」与「先弹确认框」两种模式。
 *
 * 出发是真的走游戏自己的流程（证据链见下），本插件只代替「站在出发区按 A」那一下：
 *
 *   1) 任务单存在单例 sQuestSelector（全局 main+0x188AE38 存指针）：
 *          +0x0D68  u32  已接任务编号（0 = 没接）
 *          +0x0D65  u8   标志位：bit0 在柜台接好、bit3 出发、bit4 其他
 *          +0x01E0  u32  请求槽：4 = 出发请求（只维持一次 update）
 *
 *   2) 站在出发区按 A 的「出发」，游戏自己做的事只有一件（main.c 1604045 行附近）：
 *          *(_BYTE *)(dword_6188AE38 + 3429) |= 8u;
 *      3429 = 0xD65，8 = bit3。整条链里没有任何一步读玩家坐标。
 *
 *   3) 城镇走动（area mode 1）每帧走 sub_606BD0FC（main+0x6BD0FC）：
 *          - 调 sQuestSelector 的 vtable+28，其中
 *                if ((flags & 0x18) == 8) sel->+0x1E0 = 4;
 *          - 紧接着 if (sel->+0x1E0 == 4) 且已接任务 → 调 sub_606C02A4
 *            （真正的出发：淡出 → 载入 → 进图）
 *
 *   动手条件（全部满足）：
 *          sQuestSelector 指针有效 / +0xD68 != 0 / flags & 0x01 / (flags & 0x18) == 0
 *
 * 确认框：纯 ImDrawList 自绘，复刻游戏自带对话框的框体样式
 *   （深色半透明底 + 青绿双线边框 + 四角折角 + 居中选项），不依赖任何美术资源。
 *   确认 = 当前绑定的触发键（实时显示），取消 = 手柄 B（键盘玩家按映射到 B 的键）。
 *   240 帧（60fps 约 4 秒）无操作自动取消。
 *
 * 设置：ImFile（宿主 stdio），程序目录 quest_depart.ini。
 *       不走 nn::fs 写 savedata：本机会在 commit 阶段被 SDK 以 2002-6454 abort（已实测）。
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

/* Forge 输入（runtime/forge.c）：键盘按 SDL 扫描码，手柄按 Switch 按钮位 */
extern int  forge_input_isKeyPressed(u32 scancode);
extern int  forge_input_isPressed(u32 button);
extern int  forge_input_isKeyDown(u32 scancode);
extern int  forge_input_isDown(u32 button);
extern int  forge_input_getStickL(float *x, float *y);
extern int  forge_input_getStickR(float *x, float *y);
/* 最近按下的那个键的名字（宿主 host_input_key_take 的队列），用于按键录制 */
extern int  forge_input_getKeyPressed(char *out, u32 size);
/* 鼠标：指针位置 + 「按住或本帧按下」的按钮位（1 左 / 2 中 / 4 右 / 8 侧1 / 16 侧2）
 * 鼠标被捕获、Forge 菜单开着、指针不在图内时返回 0 且不写任何东西。 */

/* ImGui（cimgui 导出，宿主 runtime/forge_imgui.c 提供） */
typedef struct { float x, y; } ImVec2_c;
typedef u32 ImFileHandle;

extern int  igCheckbox(const char *label, u8 *v);
extern int  igButton(const char *label, ImVec2_c size);
extern int  igCollapsingHeader_TreeNodeFlags(const char *label, int flags);
extern void igText(const char *fmt, ...);
extern void igSeparator(void);
extern void igTextDisabled(const char *fmt, ...);
extern u32  igGetMainViewport(void);
extern void igCalcTextSize(ImVec2_c *out, const char *text, const char *text_end,
                           int hide_hash, float wrap);
extern u32  igGetForegroundDrawList_Nil(void);
extern u32  igGetFont(void);
extern float igGetFontSize(void);

/* ImDrawList（cimgui 的成员函数导出，r0 = self） */
extern void ImDrawList_AddRectFilled(u32 self, float x1, float y1, float x2, float y2,
                                     u32 col, float rounding, u32 flags);
extern void ImDrawList_AddRect(u32 self, float x1, float y1, float x2, float y2,
                               u32 col, float rounding, float thickness, u32 flags);
extern void ImDrawList_AddLine(u32 self, float x1, float y1, float x2, float y2,
                               u32 col, float thickness);
extern void ImDrawList_AddText_FontPtr(u32 self, u32 font, float font_size, float x, float y,
                                       u32 col, const char *text, const char *text_end,
                                       float wrap_width, const void *clip_rect);

/* ImFile：宿主 fopen 封装（相对路径原样交给宿主） */
extern ImFileHandle igImFileOpen(const char *filename, const char *mode);
extern int   igImFileClose(ImFileHandle file);
extern u64   igImFileRead(void *data, u64 size, u64 count, ImFileHandle file);
extern u64   igImFileWrite(const void *data, u64 size, u64 count, ImFileHandle file);

/* ================================================================== 常用常量 */

/* 鼠标码：与 recomp-src/runtime/config.h 一致 */
#define KEY_MOUSE        0x1000u
#define KEY_WHEEL_UP     (KEY_MOUSE + 0x10u)
#define KEY_WHEEL_DOWN   (KEY_MOUSE + 0x11u)

/* 城镇走动 update（area mode 1）：本插件唯一的 hook 点 */
#define OFF_TOWN_IDLE    0x6BD0FCu

/* sQuestSelector：全局变量存指针，偏移相对 main .text 基址 */
#define OFF_SEL_GLOBAL   0x188AE38u
#define SEL_QUEST        0x0D68u
#define SEL_FLAGS        0x0D65u
#define SEL_REQUEST      0x01E0u

#define FLAG_ORDERED     0x01u
#define FLAG_DEPART      0x08u
#define FLAG_OTHER       0x10u
#define FLAG_BUSY        (FLAG_DEPART | FLAG_OTHER)

/* SDL 扫描码 */
#define SCAN_P           19u
#define SCAN_ENTER       40u
#define SCAN_BACKSPACE   42u

/* Switch 手柄按钮位（runtime/hle/input.h） */
#define BTN_A            0u
#define BTN_B            1u
#define BTN_ZL           8u
#define BTN_NONE         0xFFu
#define PAD_COUNT        16u

/* ImGui 窗口标志（保留给面板用） */
#define WN_NO_TITLE      (1 << 0)
#define WN_NO_RESIZE     (1 << 1)
#define WN_NO_MOVE       (1 << 2)
#define WN_NO_SCROLLBAR  (1 << 3)
#define WN_NO_COLLAPSE   (1 << 5)
#define WN_NO_SAVED      (1 << 8)
#define WN_NO_FOCUS_ON   (1 << 12)
#define WN_DIALOG        (WN_NO_TITLE | WN_NO_RESIZE | WN_NO_MOVE | WN_NO_SCROLLBAR | \
                          WN_NO_COLLAPSE | WN_NO_SAVED | WN_NO_FOCUS_ON)

/* 设置文件 */
#define INI_NAME         "quest_depart.ini"
#define INI_MAX          512u
#define SAVE_DELAY       120u

/* 确认框存活帧数（60fps 约 4 秒） */
#define CONFIRM_FRAMES   240u

/* 触发边沿去重：同一次按下可能落在相邻两帧 */
#define TRIGGER_COOLDOWN 20u

/* 置位后等游戏消费的帧数（看门狗） */
#define DEPART_WATCH     12u

/* IM_COL32(r,g,b,a)：ImGui 的 U32 是 ABGR */
#define COL32(r, g, b, a) (((u32)(a) << 24) | ((u32)(b) << 16) | ((u32)(g) << 8) | (u32)(r))

/* ---------------------------------------------------------------- 状态 */

static u32  g_text;
static int (*g_orig_town)(u32);

static u8   g_enabled = 1;
static u8   g_mode = 1;             /* 0 = 直接出发 / 1 = 二次确认框（默认开） */

/* 触发键默认全空：必须手动录入一次才生效。
 *
 * 为什么不能给默认值：g_key_pad 走的是手柄按钮位判定，
 * 而 Forge 的 [Keybinds] 会把键盘/鼠标按键映射成手柄按钮位。
 * 如果默认留 BTN_ZL，而玩家在游戏设置里把 ZL 绑成了某个键，
 * 那按那个键、或者按同样映射到该按钮的鼠标键，都会让 ZL 位置 1 从而触发。
 * 这就是「绑了 Q 之后按鼠标中键也能触发」的原因。
 * 全空之后只有玩家亲手录入的那一个键会生效。 */
static u32  g_key_scan;             /* 键盘/鼠标触发码，0 = 未绑定 */
static u32  g_key_pad  = BTN_NONE;  /* 手柄触发按钮位，BTN_NONE = 未绑定 */

/* 鼠标触发键的上一帧状态（边沿判定用） */

/* 运行期状态 */
static u8   g_confirm;
static u32  g_confirm_tick;
static u8   g_confirm_rearm;
static u32  g_seen_quest;
static u32  g_trigger_tick;
static u32  g_depart_tick;
static u8   g_depart_armed;

static u32  g_frames;
static u32  g_updates;
static u8   g_save_wait;
static u32  g_save_tick;
static u8   g_ini_loaded;
static u8   g_save_failed;

/* 面板快照 */
static u32  g_ui_quest;
static u8   g_ui_flags;
static u8   g_ui_sel_ok;

/* 按键录制：0 = 没在录 / 1 = 录键盘 / 2 = 录手柄 */
static u8   g_rec;
static u32  g_rec_last_pad;         /* 上一帧的手柄位，用于抓 0→1 上升沿 */

/* ImGui（overlay 线程）→ 游戏线程的请求位。
 * ImGui 线程一律不碰游戏内存：只置标志，真正写 flags 由游戏线程完成。 */
static volatile u8 g_ui_depart_req;
static volatile u8 g_ui_cancel_req;

/* --------------------------------------------------------------- 读写帮助 */

static inline u32 rd32(u32 a) { return *(volatile u32 *)a; }
static inline u8  rd8(u32 a)  { return *(volatile u8  *)a; }
static inline void wr32(u32 a, u32 v) { *(volatile u32 *)a = v; }
static inline void wr8(u32 a, u8 v) { *(volatile u8 *)a = v; }

static inline int ptr_ok(u32 p)
{
    return p >= 0x1000u && p < 0xF0000000u && (p & 3u) == 0u;
}

/* 内存是否映射：svc 0x6 QueryMemory(info, _, addr) */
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

static int mem_ok(u32 addr, u32 size)
{
    if (!ptr_ok(addr)) return 0;
    return mem_mapped_raw(addr, size);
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

static void f_int(char *d, int v, int max)
{
    char tmp[16];
    int i = 0, n = 0;

    if (v < 0) v = 0;
    do { tmp[i++] = (char)('0' + v % 10); v /= 10; } while (v > 0 && i < 12);
    while (i > 0 && n + 1 < max) d[n++] = tmp[--i];
    d[n] = 0;
}

/* ------------------------------------------------------ 扫描码 / 按钮位名字 */

/* 扫描码 / 鼠标码 → 名字（短标签，用于界面显示） */
static const char *scan_name(u32 sc)
{
    static char buf[16];

    if (!sc) return "未绑定";

    /* 鼠标：0x1000 + SDL_BUTTON_*，滚轮是 0x1010 / 0x1011
     * （recomp-src/runtime/config.h 的 KEY_MOUSE / KEY_WHEEL_UP / KEY_WHEEL_DOWN） */
    switch (sc) {
    case KEY_MOUSE + 1u: return "鼠标左键";
    case KEY_MOUSE + 2u: return "鼠标中键";
    case KEY_MOUSE + 3u: return "鼠标右键";
    case KEY_MOUSE + 4u: return "鼠标侧键1";
    case KEY_MOUSE + 5u: return "鼠标侧键2";
    case KEY_WHEEL_UP:   return "滚轮上";
    case KEY_WHEEL_DOWN: return "滚轮下";
    default: break;
    }

    if (sc >= 4u && sc <= 29u) {                       /* A-Z */
        buf[0] = (char)('A' + (sc - 4u));
        buf[1] = 0;
        return buf;
    }
    if (sc >= 30u && sc <= 39u) {                      /* 1-9 0 */
        buf[0] = (char)('1' + (sc - 30u));
        if (sc == 39u) buf[0] = '0';
        buf[1] = 0;
        return buf;
    }
    if (sc >= 58u && sc <= 69u) {                      /* F1-F12 */
        int n = (int)(sc - 57u), i = 0;
        buf[i++] = 'F';
        if (n >= 10) buf[i++] = (char)('0' + n / 10);
        buf[i++] = (char)('0' + n % 10);
        buf[i] = 0;
        return buf;
    }
    switch (sc) {
    case 40u: return "Return";
    case 41u: return "Esc";
    case 42u: return "Backspace";
    case 43u: return "Tab";
    case 44u: return "Space";
    case 45u: return "-";
    case 46u: return "=";
    case 47u: return "[";
    case 48u: return "]";
    case 49u: return "\\";
    case 51u: return ";";
    case 52u: return "'";
    case 53u: return "`";
    case 54u: return ",";
    case 55u: return ".";
    case 56u: return "/";
    case 225u: return "LShift";
    case 226u: return "RShift";
    case 224u: return "LCtrl";
    case 227u: return "RCtrl";
    case 228u: return "LAlt";
    case 230u: return "RAlt";
    default: break;
    }
    return "（未知）";
}

/* 按钮位 → 名字 */
static const char *pad_name(u32 bit)
{
    static const char *const names[PAD_COUNT] = {
        "A", "B", "X", "Y", "LStick", "RStick", "L", "R",
        "ZL", "ZR", "+", "-", "左", "上", "右", "下"
    };
    if (bit >= PAD_COUNT) return "未绑定";
    return names[bit];
}

/* 名字 → 扫描码（录制用）。同桌与 scan_name 保持一致。 */
typedef struct { const char *name; u32 code; } NameCode;

static const NameCode g_name_codes[] = {
    {"A", 4u}, {"B", 5u}, {"C", 6u}, {"D", 7u}, {"E", 8u}, {"F", 9u},
    {"G", 10u}, {"H", 11u}, {"I", 12u}, {"J", 13u}, {"K", 14u}, {"L", 15u},
    {"M", 16u}, {"N", 17u}, {"O", 18u}, {"P", 19u}, {"Q", 20u}, {"R", 21u},
    {"S", 22u}, {"T", 23u}, {"U", 24u}, {"V", 25u}, {"W", 26u}, {"X", 27u},
    {"Y", 28u}, {"Z", 29u},
    {"1", 30u}, {"2", 31u}, {"3", 32u}, {"4", 33u}, {"5", 34u},
    {"6", 35u}, {"7", 36u}, {"8", 37u}, {"9", 38u}, {"0", 39u},
    {"Return", 40u}, {"Enter", 40u}, {"Escape", 41u}, {"Esc", 41u},
    {"Backspace", 42u}, {"Tab", 43u}, {"Space", 44u},
    {"Minus", 45u}, {"-", 45u}, {"Equals", 46u}, {"=", 46u},
    {"LeftBracket", 47u}, {"[", 47u}, {"RightBracket", 48u}, {"]", 48u},
    {"Backslash", 49u}, {"\\", 49u},
    {"Semicolon", 51u}, {";", 51u}, {"Apostrophe", 52u}, {"'", 52u},
    {"Grave", 53u}, {"`", 53u}, {"Comma", 54u}, {",", 54u},
    {"Period", 55u}, {".", 55u}, {"Slash", 56u}, {"/", 56u},
    {"F1", 58u}, {"F2", 59u}, {"F3", 60u}, {"F4", 61u}, {"F5", 62u}, {"F6", 63u},
    {"F7", 64u}, {"F8", 65u}, {"F9", 66u}, {"F10", 67u}, {"F11", 68u}, {"F12", 69u},
    {"Left Ctrl", 224u}, {"Right Ctrl", 228u},
    {"Left Shift", 225u}, {"Right Shift", 229u},
    {"Left Alt", 226u}, {"Right Alt", 230u},
    /* 鼠标：名字与 recomp-src/runtime/config.c 的 key_names[] 完全一致，
     * 这样 forge_input_getKeyPressed 返回的名字能直接映射回来。 */
    {"Mouse Left", KEY_MOUSE + 1u}, {"Mouse Right", KEY_MOUSE + 3u},
    {"Mouse Middle", KEY_MOUSE + 2u}, {"Mouse 4", KEY_MOUSE + 4u},
    {"Mouse 5", KEY_MOUSE + 5u},
    {"Wheel Up", KEY_WHEEL_UP}, {"Wheel Down", KEY_WHEEL_DOWN},
};

static u32 name_to_scan(const char *name)
{
    u32 i;
    u32 n = (u32)(sizeof g_name_codes / sizeof g_name_codes[0]);

    if (!name || !*name) return 0;
    for (i = 0; i < n; i++) {
        if (s_eq(name, g_name_codes[i].name)) return g_name_codes[i].code;
    }
    return 0;
}

/* ------------------------------------------------------------------ 设置 */

static void settings_load(void)
{
    char buf[INI_MAX];
    char line[96];
    ImFileHandle f;
    u64 got;
    int i, ln = 0, e;
    int keys_ok = 0;        /* 只有带 keyver=2 的 ini 才认 key_scan / key_pad */

    g_ini_loaded = 1;

    f = igImFileOpen(INI_NAME, "rb");
    if (!f) {
        forge_log(1, "[QuestDepart] 没有 %s，用默认值", INI_NAME);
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
            if (s_eq(line, "enabled") && p_int(val, &iv)) g_enabled = iv ? 1 : 0;
            else if (s_eq(line, "confirm") && p_int(val, &iv)) g_mode = iv ? 1 : 0;
            else if (s_eq(line, "keyver") && p_int(val, &iv)) keys_ok = (iv >= 2);
            else if (s_eq(line, "key_scan") && p_int(val, &iv) && keys_ok) g_key_scan = (u32)(iv < 0 ? 0 : iv);
            else if (s_eq(line, "key_pad") && p_int(val, &iv) && keys_ok) g_key_pad = (u32)(iv < 0 ? (int)BTN_NONE : iv);
        }
    }

    forge_log(1, "[QuestDepart] 读取 %s：启用=%d 模式=%s 键盘=%u(%s) 手柄=%u(%s)",
              INI_NAME, (int)g_enabled, g_mode ? "确认框" : "直接出发",
              (unsigned)g_key_scan, scan_name(g_key_scan),
              (unsigned)g_key_pad, pad_name(g_key_pad));
}

static void settings_save(void)
{
    char text[INI_MAX];
    char num[16];
    ImFileHandle f;
    u64 wrote;
    int n;

    if (g_save_failed) return;

    text[0] = 0;
    s_cat(text, "keyver=", (int)sizeof text);
    s_cat(text, "2", (int)sizeof text);
    s_cat(text, "\nenabled=", (int)sizeof text);
    s_cat(text, g_enabled ? "1" : "0", (int)sizeof text);
    s_cat(text, "\nconfirm=", (int)sizeof text);
    s_cat(text, g_mode ? "1" : "0", (int)sizeof text);
    s_cat(text, "\nkey_scan=", (int)sizeof text);
    f_int(num, (int)g_key_scan, (int)sizeof num);
    s_cat(text, num, (int)sizeof text);
    s_cat(text, "\nkey_pad=", (int)sizeof text);
    f_int(num, (int)g_key_pad, (int)sizeof num);
    s_cat(text, num, (int)sizeof text);
    s_cat(text, "\n", (int)sizeof text);
    n = s_len(text);

    f = igImFileOpen(INI_NAME, "wb");
    if (!f) {
        g_save_failed = 1;
        forge_log(2, "[QuestDepart] 打不开 %s，设置未保存", INI_NAME);
        return;
    }
    wrote = igImFileWrite(text, 1, (u64)n, f);
    igImFileClose(f);

    if ((int)wrote == n) {
        forge_log(1, "[QuestDepart] 设置已保存：启用=%d 模式=%s 键盘=%u 手柄=%u",
                  (int)g_enabled, g_mode ? "确认框" : "直接出发",
                  (unsigned)g_key_scan, (unsigned)g_key_pad);
    } else {
        g_save_failed = 1;
        forge_log(2, "[QuestDepart] 写 %s 只写了 %d/%d 字节", INI_NAME, (int)wrote, n);
    }
}

/* ------------------------------------------------------ 任务单（selector） */

static u32 sel_get(void)
{
    u32 slot = (u32)g_text + OFF_SEL_GLOBAL;
    u32 sel;

    if (!mem_ok(slot, 4)) return 0;
    sel = rd32(slot);
    if (!ptr_ok(sel)) return 0;
    if (!mem_ok(sel, SEL_REQUEST + 4)) return 0;
    return sel;
}

static int can_depart(u32 sel, u32 *out_quest)
{
    u32 quest;
    u8 flags;

    if (!sel) return 0;

    quest = rd32(sel + SEL_QUEST);
    flags = rd8(sel + SEL_FLAGS);

    g_ui_quest = quest;
    g_ui_flags = flags;
    g_ui_sel_ok = 1;

    if (!quest) return 0;
    if (!(flags & FLAG_ORDERED)) return 0;
    if (flags & FLAG_BUSY) return 0;
    if (out_quest) *out_quest = quest;
    return 1;
}

static int set_depart(u32 sel, u32 quest)
{
    u8 flags;

    if (!sel) return 0;

    flags = rd8(sel + SEL_FLAGS);
    if (!(flags & FLAG_ORDERED)) return 0;
    if (flags & FLAG_BUSY) return 0;

    wr8(sel + SEL_FLAGS, (u8)(flags | FLAG_DEPART));
    g_depart_tick = g_frames;
    g_depart_armed = 1;
    forge_log(1, "[QuestDepart] 触发出发：任务 %u（flags 0x%02X -> 0x%02X）",
              (unsigned)quest, (unsigned)flags, (unsigned)(flags | FLAG_DEPART));
    return 1;
}

/* 看门狗：置了 bit3 却迟迟没被游戏消费，收回标志，免得下一次触发被 FLAG_BUSY 拦掉 */
static void depart_watchdog(u32 sel)
{
    if (!g_depart_armed) return;
    if (!sel) { g_depart_armed = 0; return; }
    if (!(rd8(sel + SEL_FLAGS) & FLAG_DEPART)) { g_depart_armed = 0; return; }
    if (rd32(sel + SEL_REQUEST) == 4u) { g_depart_armed = 0; return; }
    if (g_frames - g_depart_tick < DEPART_WATCH) return;

    g_depart_armed = 0;
    wr8(sel + SEL_FLAGS, (u8)(rd8(sel + SEL_FLAGS) & (u8)~FLAG_DEPART));
    forge_log(2, "[QuestDepart] %u 帧内没有被消费，已收回出发标志（当前不是城镇走动状态？）",
              (unsigned)DEPART_WATCH);
}

/* ------------------------------------------------------------ 输入判定 */

/* 本帧按下的那个键的名字。
 *
 * 为什么用这个名字队列而不是 forge_input_getMouse：
 * 宿主 runtime/forge.c 的 input_frame 每帧执行
 *     pressed_key = host_input_key_take();
 * 注释写明它是 "the first key, mouse button or wheel notch pressed since the last frame"
 * —— 键盘键、鼠标按钮、滚轮都在这里面，而且**不受鼠标是否被游戏捕获影响**。
 *
 * 相比之下 forge_input_getMouse 在鼠标被捕获（游戏里默认就是捕获的）、
 * Forge 菜单开着、或指针不在图内时返回 0，所以拿它做触发检测永远不灵
 * （录制能成功是因为录制走的正是 getKeyPressed 这条队列，检测却走了 getMouse）。
 *
 * 现在两者统一：每帧取一次名字存下来，检测时把名字映射回码和 g_key_scan 比。 */
static char g_pressed_name[64];

static void pressed_name_poll(void)
{
    g_pressed_name[0] = 0;
    if (!forge_input_getKeyPressed(g_pressed_name, (u32)sizeof g_pressed_name)) {
        g_pressed_name[0] = 0;
    }
}

static int trigger_pressed(void)
{
    /* 键盘 / 鼠标 / 滚轮：同一条名字队列，和录制路径完全一致 */
    if (g_key_scan && g_pressed_name[0]) {
        u32 code = name_to_scan(g_pressed_name);
        if (code && code == g_key_scan) return 1;
    }

    /* 手柄 */
    if (g_key_pad < PAD_COUNT && forge_input_isPressed(g_key_pad)) return 1;
    return 0;
}

/* 触发键是否还按着（开框后等松手用）。
 * 名字队列给的是「按下」不是「按住」，所以键盘这边只能靠 isKeyDown；
 * 鼠标按钮没有「按住」接口可用（getMouse 在捕获时返回 0），
 * 这种情况直接算已松手 —— 确认键是 A/B，不会被同一次点击误确认。 */
static int key_down(void)
{
    u32 code = g_key_scan;

    if (!code) return 0;
    if (code < KEY_MOUSE && code < 512u) return forge_input_isKeyDown(code);
    return 0;
}

/* 确认 = 手柄 A / 键盘 Enter；取消 = 手柄 B / 键盘 Backspace。
 *
 * 开框时 g_confirm_rearm = 0，要求这一帧没有按键按着（说明开框那一按已经松开）
 * 才允许确认/取消，避免同一次按键既开框又立刻确认。 */
static int confirm_pressed(void)
{
    if (forge_input_isPressed(BTN_A)) return 1;
    if (forge_input_isKeyPressed(SCAN_ENTER)) return 1;
    return 0;
}

static int cancel_pressed(void)
{
    if (forge_input_isPressed(BTN_B)) return 1;
    if (forge_input_isKeyPressed(SCAN_BACKSPACE)) return 1;
    return 0;
}


static int trigger_ok_this_frame(void)
{
    if (g_frames - g_trigger_tick < TRIGGER_COOLDOWN) return 0;
    g_trigger_tick = g_frames;
    return 1;
}

/* 按键录制：键盘读宿主按键队列，手柄轮询 16 个位抓上升沿。
 * 两者都在游戏线程调用（本函数由 detour_town 驱动），不碰 ImGui。 */
static void record_poll(void)
{
    if (!g_rec) { g_rec_last_pad = 0xFFFFFFFFu; return; }

    if (g_rec == 1u) {
        /* 直接用本帧开头取到的名字，不再自己调 forge_input_getKeyPressed ——
         * 那条队列是「取一次就清」的，多调一次会互相抢。 */
        if (g_pressed_name[0]) {
            u32 sc = name_to_scan(g_pressed_name);
            if (sc) {
                g_key_scan = sc;
                g_rec = 0;
                forge_log(1, "[QuestDepart] 键盘/鼠标触发键 -> %s（码 %u）",
                          scan_name(sc), (unsigned)sc);
                g_save_wait = 1;
                g_save_tick = g_updates;
            } else {
                forge_log(1, "[QuestDepart] 这个键没有可用码：%s", g_pressed_name);
            }
        }
        return;
    }

    if (g_rec == 2u) {
        u32 bit, now = 0;
        for (bit = 0; bit < PAD_COUNT; bit++) {
            if (forge_input_isDown(bit)) now |= (1u << bit);
        }
        if (g_rec_last_pad == 0xFFFFFFFFu) { g_rec_last_pad = now; return; }
        {
            u32 up = now & ~g_rec_last_pad;
            g_rec_last_pad = now;
            if (up) {
                for (bit = 0; bit < PAD_COUNT; bit++) {
                    if (up & (1u << bit)) {
                        g_key_pad = bit;
                        g_rec = 0;
                        forge_log(1, "[QuestDepart] 手柄触发键 -> %s（位 %u）", pad_name(bit), (unsigned)bit);
                        g_save_wait = 1;
                        g_save_tick = g_updates;
                        break;
                    }
                }
            }
        }
    }
}

/* ----------------------------------------------------- 城镇 update 钩子 */

static int detour_town(u32 area)
{
    u32 sel = 0;
    int r;

    g_frames++;

    /* 每帧最开始取一次「本帧按下的键名」。
     * 必须在本帧任何 trigger_pressed() 判定之前取，否则会被下一次取队列清掉。 */
    pressed_name_poll();
    record_poll();

    if (g_enabled) {
        sel = sel_get();

        if (sel) {
            u32 quest = 0;
            int ok = can_depart(sel, &quest);

            if (quest != g_seen_quest) {
                g_seen_quest = quest;
                if (!ok) g_confirm = 0;
            }

            if (g_ui_depart_req) {
                u32 q = 0;
                g_ui_depart_req = 0;
                g_confirm = 0;
                if (can_depart(sel, &q)) set_depart(sel, q);
            }
            if (g_ui_cancel_req) {
                g_ui_cancel_req = 0;
                g_confirm = 0;
            }

            if (!g_confirm && trigger_pressed() && trigger_ok_this_frame()) {
                u32 q = 0;
                if (can_depart(sel, &q)) {
                    if (g_mode) {
                        g_confirm = 1;
                        g_confirm_tick = 0;
                        g_confirm_rearm = 0;
                        forge_log(1, "[QuestDepart] 确认框打开：任务 %u（A 确认 / B 取消）", (unsigned)q);
                    } else {
                        set_depart(sel, q);
                    }
                }
            }

            if (g_confirm) {
                u32 q = 0;
                g_confirm_tick++;

                if (g_confirm_rearm) {
                    if (confirm_pressed()) {
                        g_confirm = 0;
                        if (can_depart(sel, &q)) set_depart(sel, q);
                    } else if (cancel_pressed()) {
                        g_confirm = 0;
                        forge_log(1, "[QuestDepart] 确认框取消");
                    }
                } else if (confirm_pressed() || cancel_pressed() || key_down()) {
                    /* 开框那一下的按键（或鼠标）还按着：等松手再接受输入 */
                } else {
                    g_confirm_rearm = 1;
                }

                if (g_confirm && !can_depart(sel, &q)) {
                    g_confirm = 0;
                    forge_log(1, "[QuestDepart] 确认框关闭：任务状态已变");
                }
            }
        } else {
            g_ui_sel_ok = 0;
            g_confirm = 0;
        }
    }

    if (g_depart_armed) depart_watchdog(sel);

    r = g_orig_town(area);

    return r;
}

/* ------------------------------------------------------------ Forge 入口 */

__attribute__((visibility("default"))) void forge_onLoad(void *params);
__attribute__((visibility("default"))) void forge_onInit(void);
__attribute__((visibility("default"))) void forge_onUpdate(float dt);
__attribute__((visibility("default"))) void forge_onImGuiRender(void);
__attribute__((visibility("default"))) void forge_onImGuiFreeRender(void);

void forge_onLoad(void *params)
{
    volatile u16 *ver;
    char *dst;
    static const char name[] = "任务快速出发";
    u32 i;

    if (!params) return;

    /* 填「要求的 Forge 最低版本」，u16 major/minor/patch 三个字段。
     *
     * 加载器的判定（runtime/forge.c）：
     *     if (major > FORGE_MAJOR || (major == FORGE_MAJOR && minor > FORGE_MINOR))
     *         → 拒绝加载
     * 也就是「只有要求的版本高于加载器才拒绝」，等价于 >= 语义。
     * 所以这里填 1.5.1 = 要求 Forge >= 1.5.1，高于此版本的加载器都能跑。 */
    ver = (volatile u16 *)params;
    ver[0] = 1;      /* major */
    ver[1] = 5;      /* minor */
    ver[2] = 1;      /* patch */
    dst = (char *)params + 6;
    for (i = 0; i + 1 < sizeof(name) && name[i]; i++) dst[i] = name[i];
    dst[i] = 0;
}

void forge_onInit(void)
{
    u32 hook[6];
    void *orig = 0;

    g_text = forge_mem_getMainTextAddr();
    if (!g_text) {
        forge_log(3, "[QuestDepart] 取不到 main 基址，功能不启动");
        return;
    }

    forge_hook_create(hook, (void *)(g_text + OFF_TOWN_IDLE), (void *)detour_town, &orig);
    if (!orig) {
        forge_log(3, "[QuestDepart] 城镇 update 钩子失败（功能不生效）");
    } else {
        g_orig_town = (int (*)(u32))(u32)orig;
    }

    if (g_orig_town) {
        forge_log(1, "[QuestDepart] 就绪（main+0x%X，默认%s）",
                  (unsigned)OFF_TOWN_IDLE, g_mode ? "确认框" : "直接出发");
    }
}

void forge_onUpdate(float dt)
{


    (void)dt;
    g_updates++;

    if (!g_ini_loaded && g_updates >= 30u) settings_load();

    if (g_save_wait && g_ini_loaded && g_updates - g_save_tick > SAVE_DELAY) {
        g_save_wait = 0;
        settings_save();
    }

}

/* ------------------------------------------------------------- ImGui 面板 */

static void mark_save(void)
{
    g_save_wait = 1;
    g_save_tick = g_updates;
}

void forge_onImGuiRender(void)
{
    /* 复选框表示「取消二次确认」，所以它的状态是 g_mode 的**反**：
     * g_mode = 1（二次确认开）→ 复选框不勾；g_mode = 0 → 勾上。
     * 上一版直接拿 g_mode 当复选框的值，结果二次确认开着时反而显示为已勾选，
     * 而点一下又把 g_mode 设回 1，所以看起来「点了没用」。 */
    u8 cancel = g_mode ? 0u : 1u;
    ImVec2_c sz;

    if (!igCollapsingHeader_TreeNodeFlags("任务快速出发", 0x20 /* DefaultOpen */)) return;

    if (igCheckbox("取消二次确认", &cancel)) {
        g_mode = cancel ? 0u : 1u;      /* 勾上 = 不弹框 */
        g_confirm = 0;
        forge_log(1, "[QuestDepart] 二次确认 -> %s", g_mode ? "开" : "关（直接出发）");
        mark_save();
    }

    igSeparator();

    /* 触发键状态：未绑定时明确写出来，避免玩家以为坏了 */
    if (!g_key_scan && g_key_pad >= PAD_COUNT) {
        igText("触发键：（未绑定）");
        igTextDisabled("先点下面的「录入」按钮，按一次想用的键");
    } else {
        igText("触发键：%s / %s", scan_name(g_key_scan), pad_name(g_key_pad));
    }

    sz.x = 0.0f; sz.y = 0.0f;
    if (igButton(g_rec == 1u ? "取消录入" : "录入键盘/鼠标键", sz)) {
        g_rec = (g_rec == 1u) ? 0u : 1u;
        g_rec_last_pad = 0xFFFFFFFFu;
    }
    sz.x = 0.0f; sz.y = 0.0f;
    if (igButton(g_rec == 2u ? "取消录入" : "录入手柄键", sz)) {
        g_rec = (g_rec == 2u) ? 0u : 2u;
        g_rec_last_pad = 0xFFFFFFFFu;
    }

    sz.x = 0.0f; sz.y = 0.0f;
    if (igButton("恢复默认（全空）", sz)) {
        g_key_scan = 0;
        g_key_pad = BTN_NONE;
        g_rec = 0;
        g_confirm = 0;
        forge_log(1, "[QuestDepart] 触发键已清空，需重新录入");
        mark_save();
    }

    if (g_rec) {
        igTextDisabled(g_rec == 1u ? "正在录入……按任意键盘键或鼠标键"
                                   : "正在录入……按手柄上任意键");
    }
}
/* ------------------------------------------------------- 对话框（纯自绘） */

/* 内部元素缩放：上一版为了让框体「放大一倍」把它设成 2，
 * 现在框体缩回一半，这里也跟着回到 1，字号/间距/图标半径才和框体配平。 */
#define SCALE       1.0f

/* 配色：按游戏对话窗口的观感取。
 * 参考图：半透明深底、单层青绿细描边、四角折角、正文白字。 */
#define C_BG        COL32(12, 22, 18, 205)
#define C_BORDER    COL32(120, 214, 166, 230)
#define C_CORNER    COL32(150, 226, 186, 255)
#define C_TEXT      COL32(240, 246, 242, 255)
#define C_TEXT_DIM  COL32(170, 184, 176, 235)
#define C_KEY_RING  COL32(228, 236, 232, 255)
#define C_KEY_FILL  COL32(52, 68, 60, 235)
#define C_KEY_TEXT  COL32(246, 250, 247, 255)

/* 框体：半透明底 + 单层描边 + 四角折角（游戏原生框体就是一条细线 + 四个短角标） */
static void draw_frame(u32 dl, float x0, float y0, float x1, float y1)
{
    float c = 22.0f * SCALE;   /* 折角长度 */
    float t = 2.5f * SCALE;    /* 折角粗细 */

    ImDrawList_AddRectFilled(dl, x0, y0, x1, y1, C_BG, 0.0f, 0);
    ImDrawList_AddRect(dl, x0, y0, x1, y1, C_BORDER, 0.0f, 1.5f, 0);

    ImDrawList_AddLine(dl, x0, y0, x0 + c, y0, C_CORNER, t);
    ImDrawList_AddLine(dl, x0, y0, x0, y0 + c, C_CORNER, t);

    ImDrawList_AddLine(dl, x1 - c, y0, x1, y0, C_CORNER, t);
    ImDrawList_AddLine(dl, x1, y0, x1, y0 + c, C_CORNER, t);

    ImDrawList_AddLine(dl, x0, y1, x0 + c, y1, C_CORNER, t);
    ImDrawList_AddLine(dl, x0, y1 - c, x0, y1, C_CORNER, t);

    ImDrawList_AddLine(dl, x1 - c, y1, x1, y1, C_CORNER, t);
    ImDrawList_AddLine(dl, x1, y1 - c, x1, y1, C_CORNER, t);
}

/* 一行字的宽度（按当前默认字号量） */
static float text_w(const char *s)
{
    ImVec2_c t;

    if (!s || !*s) return 0.0f;
    t.x = 0.0f; t.y = 0.0f;
    igCalcTextSize(&t, s, (const char *)0, 0, -1.0f);
    return t.x;
}

/* 一行字在指定字号下的宽度。
 * igCalcTextSize 量的是当前 ImGui 默认字号的宽度，没有字号参数，
 * 所以按 size / 当前字号 等比换算。 */
static float text_w_sized(u32 font, const char *s, float size)
{
    float base = igGetFontSize();

    (void)font;
    if (!s || !*s) return 0.0f;
    if (base <= 0.0f) base = 14.0f;
    return text_w(s) * (size / base);
}

/* 在 (x,y) 画一行字 */
static void draw_text(u32 dl, u32 font, float size, float x, float y, u32 col, const char *s)
{
    if (!s || !*s) return;
    ImDrawList_AddText_FontPtr(dl, font, size, x, y, col, s, (const char *)0, 0.0f, (const void *)0);
}

/* 居中画一行字，cy 是文字垂直中心 */
static void draw_text_centered(u32 dl, u32 font, float size, float cx, float cy,
                               u32 col, const char *s)
{
    float w = text_w(s);
    draw_text(dl, font, size, cx - w * 0.5f, cy - size * 0.5f, col, s);
}

/* 画一个手柄按键图标：圆环 + 字母（A / B）。
 * 游戏自己的按钮图标来自 button_festa_00_ID.tex 这张图集（A 在 72,0、B 在 48,0，
 * 每格 24x24，见 recomp-src/runtime/hle/prompts.c），但那是 NVN 纹理，
 * 插件拿不到句柄，所以按它的观感自绘：圆底 + 描边圈 + 中间字母。
 *
 * 字母要落在正圆心：水平用 lg*0.5 量宽（不是 label_size，两者不一定相等），
 * 垂直按字形中心对齐 —— ImGui 的 DrawText 以左上角为准，且字的下方留白比上方多，
 * 所以再往上提一点，视觉上才在圆心。 */
static void draw_pad_button(u32 dl, u32 font, float cx, float cy, float r,
                            const char *label, float label_size)
{
    float lw;

    ImDrawList_AddRectFilled(dl, cx - r, cy - r, cx + r, cy + r, C_KEY_FILL, r, 0);
    ImDrawList_AddRect(dl, cx - r, cy - r, cx + r, cy + r, C_KEY_RING, r, 2.0f, 0);

    lw = text_w_sized(font, label, label_size);
    draw_text(dl, font, label_size, cx - lw * 0.5f, cy - label_size * 0.5f - label_size * 0.06f,
              C_KEY_TEXT, label);
}

/* 确认框：纯 drawlist 绘制，不创建窗口、不调用任何 style API。
 *
 *   ┌────────────────────────────────────────────┐
 *   │            确定要出发任务吗？                │   ← 居中
 *   │   (A) 确认                      (B) 返回     │   ← 左下 / 右下
 *   └────────────────────────────────────────────┘
 */
void forge_onImGuiFreeRender(void)
{
    ImVec2_c vp_pos, vp_size;
    u32 vp, dl, font;
    float fs, w, h, x0, y0, x1, y1, cx, cy;
    float pad, br, icon_gap;
    float bw2, yopt;

    if (!g_enabled || !g_confirm || !g_mode) return;

    /* 主视口 Pos/Size：ImGuiViewport 的 Pos 在 +8、Size 在 +16。
     * 只做指针范围粗判，不调 svc #6（QueryMemory 用静态缓冲区，跨线程会撞车）。 */
    vp_pos.x = 0.0f; vp_pos.y = 0.0f;
    vp_size.x = 1280.0f; vp_size.y = 720.0f;
    vp = igGetMainViewport();
    if (vp >= 0x1000u && vp < 0xF0000000u) {
        float px = *(volatile float *)(vp + 8);
        float py = *(volatile float *)(vp + 12);
        float sw = *(volatile float *)(vp + 16);
        float sh = *(volatile float *)(vp + 20);
        if (sw > 1.0f && sh > 1.0f) {
            vp_pos.x = px; vp_pos.y = py;
            vp_size.x = sw; vp_size.y = sh;
        }
    }

    dl = igGetForegroundDrawList_Nil();
    if (!dl) return;

    font = igGetFont();
    fs = igGetFontSize();
    if (fs < 14.0f) fs = 14.0f;

    /* 尺寸：在上一步（宽 3/8 屏宽、高 132）的基础上，
     * 宽再乘 0.75、高再乘 1.25。位置仍然严格居中。 */
    w = vp_size.x * 0.375f * 0.75f;
    h = 132.0f * 1.25f;

    cx = vp_pos.x + vp_size.x * 0.5f;
    cy = vp_pos.y + vp_size.y * 0.5f;
    x0 = cx - w * 0.5f;
    x1 = cx + w * 0.5f;
    y0 = cy - h * 0.5f;
    y1 = y0 + h;

    draw_frame(dl, x0, y0, x1, y1);

    /* 标题：水平居中，垂直放在框体上部 */
    draw_text_centered(dl, font, fs * 1.18f * SCALE, cx, y0 + 42.0f * SCALE, C_TEXT,
                       "确定要出发任务吗？");

    /* 选项行：图标 + 文字，分别贴左下 / 右下 */
    pad = 34.0f * SCALE;
    br = fs * 0.62f * SCALE;      /* 图标半径 */
    icon_gap = 8.0f * SCALE;
    yopt = y1 - 34.0f * SCALE;    /* 图标中心线 */

    /* 左下：A 确认 */
    {
        float bx = x0 + pad + br;
        draw_pad_button(dl, font, bx, yopt, br, "A", fs * 1.05f * SCALE);
        draw_text(dl, font, fs * 1.05f * SCALE, bx + br + icon_gap,
                  yopt - fs * 1.05f * SCALE * 0.5f, C_TEXT, "确认");
    }

    /* 右下：B 返回（右对齐到框内边距）
     * 量宽用和绘制相同的字号，否则右对齐会偏。 */
    bw2 = text_w_sized(font, "返回", fs * 1.05f * SCALE);
    {
        float right = x1 - pad;
        float bx = right - bw2 - icon_gap - br;
        draw_pad_button(dl, font, bx, yopt, br, "B", fs * 1.05f * SCALE);
        draw_text(dl, font, fs * 1.05f * SCALE, bx + br + icon_gap,
                  yopt - fs * 1.05f * SCALE * 0.5f, C_TEXT_DIM, "返回");
    }
}
