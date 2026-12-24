#include <stdint.h>

typedef uint32_t Word;
typedef Word (*GameFn)(Word, Word, Word, Word);
#define FIELD(type, obj, offset) (*(type *)((uintptr_t)(obj) + (offset)))
#define GAME(offset) ((GameFn)(base + (offset)))
#define EXPORT __attribute__((visibility("default")))

extern Word forge_mem_getMainTextAddr(void);
extern void forge_hook_create(void *, void *, void *, void **);
extern void forge_log(int, const char *, ...);

enum { HOME, WORKSHOP, UPGRADE, LIST };
enum { CONFIRM = 0x2000, CANCEL = 0x4000 };
enum { ALCHEMY_TICK = 0x6dd228, CURSOR = 160, MENU_DATA = 304 };

typedef struct {
    Word flags;
    const char *label;
} Row;

typedef struct {
    Word header;
    Row rows[3];
} Menu;

static Word base;
static Word (*original_tick)(Word);
static Word owner;
static Menu menu;
static unsigned page;

static void help_text(const char *text)
{
    Word help = GAME(0x65e580)(0, 0, 0, 0);
    if (help) {
        // Invalidate the stock message ID so returning to Receive redraws its help.
        FIELD(uint16_t, help, 90) = 0;
        // Match sub_606429A4: the village dialogue window uses a different text node.
        Word vtable = FIELD(Word, help, 0);
        GameFn set_text = FIELD(GameFn, vtable, 100);
        set_text(help, (Word)text, 0, 0);
    }
}

static void describe(unsigned row)
{
    static const char *const workshop[] = {
        "合成两枚护石，继承技能。", "消耗护石，尝试增加一个孔位。", "选择安全强化或风险强化。"
    };
    static const char *const upgrade[] = {
        "随机提升技能点，可能维持原值。", "固定提升技能点，封顶强化失败可能碎石，可选强化保护"
    };
    const char *text = "使用护石进行合成、增幅或强化。";
    if (page == WORKSHOP)
        text = workshop[row];
    else if (page == UPGRADE)
        text = upgrade[row];

    help_text(text);
}

static void workshop_pointer(int on);

static void show_page(Word ui, unsigned next, unsigned selected)
{
    // Component 11 is cUIOAlchemyLow, independent of the signboard and help.
    if (page == HOME && next == WORKSHOP)
        GAME(0x65cbc4)(ui, 11, 0, 0);
    else if (page == WORKSHOP && next == HOME)
        GAME(0x65cba0)(ui, 11, 0, 0);
    workshop_pointer(next != HOME);
    page = next;
    unsigned count = page == UPGRADE ? 2 : 3;
    GAME(0x54edec)(ui + CURSOR, count, 1, 0);
    FIELD(uint8_t, ui, CURSOR + 13) = selected;
    if (page == HOME) {
        const Menu *stock = (const Menu *)(ui + MENU_DATA);
        menu.header = stock->header;
        menu.rows[0] = stock->rows[0];
        menu.rows[1] = stock->rows[1];
        menu.rows[2] = (Row){1, "护石工坊"};
    } else if (page == WORKSHOP) {
        menu.rows[0] = (Row){1, "护石合成"};
        menu.rows[1] = (Row){1, "护石增幅"};
        menu.rows[2] = (Row){1, "护石强化"};
    } else {
        menu.rows[0] = (Row){1, "安全强化"};
        menu.rows[1] = (Row){1, "风险强化"};
    }
    if (page != HOME || selected == 2)
        describe(selected);
    forge_log(1, "[CharmWorkshop] page=%u row=%u", page, selected);
}

#include "rules.inc"
#include "browse.inc"
#include "mouse.inc"
#include "preview.inc"

// uUIAlchemy owns one shop panel. Keep its two original records intact.
static Word tick(Word ui)
{
    uint8_t state = FIELD(uint8_t, ui, 4);
    if (state == 0 || (owner == ui && state != 1)) {
        book_open=0;
        workshop_pointer(0);
        owner = 0;
    }
    if (state != 1 || owner != ui) {
        Word result = original_tick(ui);
        if (state <= 3 && FIELD(uint8_t, ui, 4) == 1) {
            Word panel = GAME(0x65cb3c)(ui, 0, 0, 0);
            if (panel && FIELD(Word, panel, 76) == ui + CURSOR &&
                FIELD(Word, panel, 84) == ui + MENU_DATA &&
                FIELD(uint8_t, ui, CURSOR + 14) == 2) {
                owner = ui;
                show_page(ui, HOME, FIELD(uint8_t, ui, CURSOR + 13));
                FIELD(Menu *, panel, 84) = &menu;
            }
        }
        return result;
    }

    Word pad = FIELD(Word, base, 0x188c670);
    if (!pad || GAME(0x65d9e8)(0, 0, 0, 0))
        return 1;
    Word pressed = FIELD(Word, pad, 0x6bfc);
    if (page != HOME) {
        int entering = entry_click;
        Word mouse = pointer_input(ui);
        if (entering && (held || !entry_click)) pressed &= ~CONFIRM;
        if (mouse && !(pressed & (CONFIRM | CANCEL))) pressed = mouse;
    }
    // Use the same configurable help action as the native alchemy menu.
    if (page!=HOME && (pressed & GAME(0x65f830)(0,0,0,0))) {
        book_open=!book_open;
        book_page=0;
        return GAME(0x54f260)(0,book_open ? 1 : 2,0,0);
    }
    if (book_open) {
        if (pressed&CANCEL) {
            book_open=0;
            return GAME(0x54f260)(0,2,0,0);
        }
        Word keys=pressed | FIELD(Word,pad,0x6c34);
        if (keys&0x3a0) {
            book_page=(book_page+((keys&0x180) ? CHAPTERS-1 : 1))%CHAPTERS;
            GAME(0x54f260)(0,0,0,0);
        }
        return 1;
    }
    if (page==LIST) return browse(ui,pressed,pressed | FIELD(Word,pad,0x6c34));
    uint8_t row = FIELD(uint8_t, ui, CURSOR + 13);
    if (page == HOME && ((pressed & CANCEL) || (row < 2 && (pressed & CONFIRM)))) {
        Word panel = GAME(0x65cb3c)(ui, 0, 0, 0);
        FIELD(Menu *, panel, 84) = (Menu *)(ui + MENU_DATA);
        GAME(0x54edec)(ui + CURSOR, 2, 1, 1);
        owner = 0;
        return original_tick(ui);
    }

    if (pressed & CANCEL) {
        show_page(ui, page == UPGRADE ? WORKSHOP : HOME, 2);
        return GAME(0x54f260)(0, 2, 0, 0);
    }
    if (pressed & CONFIRM) {
        if (page == HOME)
            show_page(ui, WORKSHOP, 0);
        else if (page == WORKSHOP && row == 2)
            show_page(ui, UPGRADE, 0);
        else {
            mode=page==WORKSHOP ? row : SAFE+row;
            read_box();
            page=LIST;
            enter(ui,BASE_STONE);
        }
        return GAME(0x54f260)(0, 1, 0, 0);
    }
    if (page == HOME) {
        Word result = original_tick(ui);
        if (row != 2 && FIELD(uint8_t, ui, CURSOR + 13) == 2)
            describe(2);
        return result;
    }
    Word moved = GAME(0x54ee98)(ui + CURSOR, pressed | FIELD(Word, pad, 0x6c34), 0, 0);
    if (moved)
        describe(FIELD(uint8_t, ui, CURSOR + 13));
    return moved;
}


EXPORT void forge_onLoad(void *params) { (void)params; }
EXPORT void forge_onUpdate(float dt) { (void)dt; }
EXPORT void forge_onImGuiRender(void) {}

EXPORT void forge_onInit(void)
{
    static Word hook[6];
    base = forge_mem_getMainTextAddr();
    if (!base || FIELD(Word, base, ALCHEMY_TICK) != 0xe92d4bf0 ||
        FIELD(Word, base, ALCHEMY_TICK + 4) != 0xe24dd008) {
        forge_log(3, "[CharmWorkshop] unexpected alchemy tick; disabled");
        return;
    }
    void *original = 0;
    forge_hook_create(hook, (void *)(base + ALCHEMY_TICK), tick, &original);
    original_tick = (Word (*)(Word))original;
    if (original)
        forge_log(1, "[CharmWorkshop] native menu P2.5 installed");
    else
        forge_log(3, "[CharmWorkshop] hook failed");
}
