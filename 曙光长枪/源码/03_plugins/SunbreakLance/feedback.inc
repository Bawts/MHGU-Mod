/* Use the original Lance charge effects and weapon sounds. */
enum { FX_GUARD, FX_CHARGE, LANCE_CHARGE_RED = 500, LANCE_CHARGE_ORANGE = 501,
       VALOR_GUARD_FLASH = 520, VALOR_GUARD_SOUND = 81,
       CHARGE_FLASH_FRAMES = 24, CHARGE_FADE_FRAMES = 12, GUARD_CHARGE_YELLOW_FRAME = 36,
       LANCE_MEDIUM_SHAKE = 12, LANCE_THRUST_SHAKE = 13,
       LANCE_LIGHT_SHAKE = 25, EFFECT_MANAGER = 0x18509e8 };
static Word guard_sound_archive, guard_sound_request;
static struct {
    Word actor, manager, proof;
    uint8_t area;
    float left;
} charge_flash;
static Word guard_charge_actor, guard_charge_proof, guard_charge_manager;
static uint16_t guard_charge_uid;
static uint8_t guard_charge_area;
static Call native_charge_sprite, native_charge_model;

static Word pending_flash_actor;
static unsigned pending_flash_mode;

static bool lance_fx_path(Word object, const char *expected)
{
    const char *name = (const char *)(uintptr_t)(object + 8);
    for (unsigned i = 0; i < 64; ++i) {
        char c = name[i] == '\\' ? '/' : name[i];
        if (c != expected[i]) return false;
        if (!c) return true;
    }
    return false;
}

static Word load_lance_archive(Word *archive, const char *name)
{
    if (!*archive) {
        Word resources = FIELD(Word, base, RESOURCE_MANAGER);
        if (!resources) return 0;
        typedef Word (*Load)(Word, Word, const char *, unsigned);
        Load load = (Load)(uintptr_t)FIELD(Word, FIELD(Word, resources, 0), 0x30);
        *archive = load(resources, base + ARC_TYPE, name, 1);
    }
    return *archive;
}

static Word lance_archive_member(Word archive, Word vtable, const char *name)
{
    if (!archive || (FIELD(uint8_t, archive, 0x50) & 0x51) != 1) return 0;
    Word objects = FIELD(Word, archive, 0x64);
    if (!objects) return 0;
    for (unsigned i = 0; i < FIELD(Word, archive, 0x68); ++i) {
        Word object = FIELD(Word, objects, 4 * i);
        if (object && (FIELD(uint8_t, object, 0x50) & 0x51) == 1 &&
            (!vtable || FIELD(Word, object, 0) == base + vtable) && lance_fx_path(object, name))
            return object;
    }
    return 0;
}

static Word lance_spawn_fx(Word actor, unsigned uid)
{
    Word handle = FIELD(Word, actor, 0x3304);
    if (!handle) return 0;
    uint8_t storage[0x110] __attribute__((aligned(16)));
    Word request = (Word)(uintptr_t)storage;
    call(0x40b10, request, 0, 0, 0);
    FIELD(Word, request, 8) = 2;
    Word table = FIELD(Word, actor, 0);
    FIELD(Word, request, 0x1c) |= 2;
    FIELD(Word, request, 0xd0) = ((Call)(uintptr_t)FIELD(Word, table, 0x130))(actor, 0, 0, 0);
    typedef Word (*Spawn)(Word, Word, Word, Word, Word, Word);
    Word proof = ((Spawn)(uintptr_t)FIELD(Word, table, 0x138))(
        actor, handle, 2, uid, request, 0);
    call(0x40b50, request, 0, 0, 0);
    return proof;
}

static void lance_charge_flash(Word actor)
{
    // w03_000 group 2 UID 501 shares the Hammer's cm001_500 orange group.
    charge_flash.proof = lance_spawn_fx(actor, LANCE_CHARGE_ORANGE);
    charge_flash.actor = actor;
    charge_flash.manager = FIELD(Word, base, EFFECT_MANAGER);
    charge_flash.area = FIELD(uint8_t, actor, 0x1054);
    charge_flash.left = CHARGE_FLASH_FRAMES;
}

static void update_charge_flash(Word actor, float step)
{
    Word proof = charge_flash.proof;
    if (!proof) return;
    if (!actor || actor != charge_flash.actor || charge_flash.manager != FIELD(Word, base, EFFECT_MANAGER) ||
        charge_flash.area != FIELD(uint8_t, actor, 0x1054)) {
        charge_flash.proof = 0;
        return;
    }
    if ((charge_flash.left -= step) > 0.f) return;
    charge_flash.proof = 0;
    if (FIELD(Word, proof, 0) == base + 0x1731578)
        call(0x32a400, proof, 1, 0, 0);
}

/* Type-0 sprites and type-5 models take the native draw opacity in r2. */
static Word charge_draw_opacity(Word generator, Word opacity)
{
    Word proof = charge_flash.proof;
    if (proof && charge_flash.left < CHARGE_FADE_FRAMES &&
        charge_flash.manager == FIELD(Word, base, EFFECT_MANAGER) &&
        FIELD(Word, proof, 0) == base + 0x1731578 &&
        FIELD(Word, generator, 8) == FIELD(Word, proof, 0x150))
        return (Word)(opacity * (charge_flash.left / CHARGE_FADE_FRAMES));
    return opacity;
}

static Word draw_charge_sprite(Word generator, Word render, Word opacity, Word output)
{
    return native_charge_sprite(generator, render,
        FIELD(uint8_t, generator, 0x46) == 0 ? charge_draw_opacity(generator, opacity) : opacity,
        output);
}

static Word draw_charge_model(Word generator, Word render, Word opacity, Word output)
{
    return native_charge_model(generator, render,
        FIELD(uint8_t, generator, 0x46) == 5 ? charge_draw_opacity(generator, opacity) : opacity,
        output);
}

static void update_guard_charge_flash(Word actor)
{
    Word manager = FIELD(Word, base, EFFECT_MANAGER);
    unsigned area = actor ? FIELD(uint8_t, actor, 0x1054) : 0;
    unsigned uid = 0;
    if (actor && ground.actor == actor) {
        if (ground.move == COUNTER)
            uid = FIELD(float, actor, MOTION_FRAME) < GUARD_CHARGE_YELLOW_FRAME ?
                LANCE_CHARGE_RED : LANCE_CHARGE_ORANGE;
        else if (ground.move == POWER_START || ground.move == POWER_LOOP)
            uid = LANCE_CHARGE_ORANGE;
    }
    if (guard_charge_proof && (uid != guard_charge_uid || actor != guard_charge_actor ||
        manager != guard_charge_manager || area != guard_charge_area)) {
        if (actor && actor == guard_charge_actor && manager == guard_charge_manager &&
            area == guard_charge_area && FIELD(Word, guard_charge_proof, 0) == base + 0x1731578)
            call(0x32a400, guard_charge_proof, 0, 0, 0);
        guard_charge_proof = 0;
    }
    if (uid && manager && !guard_charge_proof) {
        guard_charge_proof = lance_spawn_fx(actor, uid);
        guard_charge_actor = actor;
        guard_charge_manager = manager;
        guard_charge_area = area;
        guard_charge_uid = uid;
    }
}

static void update_lance_attack_sound(Word actor, float frame)
{
    enum { THRUST, SWING, STRONG_THRUST, SHIELD_SWING };
    static const struct { uint8_t first, second, kind; } cues[] = {
        [MID] = {20, 0, THRUST}, [HIGH] = {14, 0, THRUST}, [GUARD_POKE] = {5, 0, THRUST},
        [LEAP] = {24, 0, STRONG_THRUST}, [SWEEP] = {20, 0, SWING},
        [BASH] = {8, 0, SHIELD_SWING}, [TACKLE] = {8, 0, SHIELD_SWING},
        [COUNTER_THRUST] = {22, 0, STRONG_THRUST}, [COUNTER_WEAK] = {14, 0, THRUST},
        [RUN_DOUBLE] = {7, 27, STRONG_THRUST}, [TURN_SWEEP] = {24, 0, SWING}, [CROSS] = {14, 47, SWING}, [SHIELD_RUN] = {11, 0, SHIELD_SWING},
        [SHIELD_THRUST] = {8, 0, STRONG_THRUST}, [SHIELD_BASH] = {9, 0, SHIELD_SWING},
        [ANCHOR_THRUST] = {ANCHOR_STRIKE_START, 0, STRONG_THRUST},
        [SPIRAL] = {SPIRAL_FIRST_LUNGE, 0, STRONG_THRUST},
        [SPIRAL_SECOND] = {SPIRAL_SECOND_LUNGE, 0, STRONG_THRUST}, [SPIRAL_FINISH] = {24, 0, STRONG_THRUST},
        [SKY_UP] = {1, 0, STRONG_THRUST}, [SKY_DOWN] = {9, 0, STRONG_THRUST},
    };
    unsigned move = ground.move;
    if (move >= sizeof cues / sizeof *cues || ground.sound_cue >= 2) return;
    unsigned at = ground.sound_cue ? cues[move].second : cues[move].first;
    if (!at || frame < at) return;
    Word manager = FIELD(Word, base, 0x1896f5c);
    if (!manager) return;
    ++ground.sound_cue;

    /* w03 MSS 0x66 routes to the equipped lance or its material bank.
     * 0x64 adds the original matching thrust or sweep air sound. */
    typedef Word (*PlayWeaponSound)(Word, Word, Word, Word, Word, Word, int);
    PlayWeaponSound play = (PlayWeaponSound)(uintptr_t)(base + 0x4f0be8);
    unsigned kind = cues[move].kind;
    if (kind == SHIELD_SWING) {
        play(manager, actor, 91, 6, 2, 4, 0);
    } else {
        play(manager, actor, kind == SWING ? 6 : 1, 2, 3, 4, 1);
        play(manager, actor, kind == THRUST ? 160 : 162, kind == SWING ? 19 : 16, 0, 0, -1);
    }
}

static void lance_guard_flash(Word actor)
{
    float point[4] = {FIELD(float, actor, 0x40), FIELD(float, actor, 0x44),
                      FIELD(float, actor, 0x48), 0.f};
    // Valor LS success uses w07_000 group 2 UID 520. w03_000 has the identical GU binding.
    lance_spawn_fx(actor, VALOR_GUARD_FLASH);
    Word manager = FIELD(Word, base, 0x1896f5c);
    if (!guard_sound_request)
        guard_sound_request = lance_archive_member(guard_sound_archive, 0x1794210,
                                                    "sound/se/pl/wp/swo/com/snd_wp_swo_com");
    if (!manager || !guard_sound_request) return;
    point[1] += 80.f;
    unsigned channel = FIELD(uint8_t, actor, 0x111a) ? 13 : 12;
    typedef void (*Play)(Word, unsigned, Word, unsigned, Word, const float *, Word);
    ((Play)(uintptr_t)(base + 0x4ee980))(manager, channel, guard_sound_request, VALOR_GUARD_SOUND,
                                      actor, point, actor);
}

static void install_lance_feedback(void)
{
    const struct { Word entry, compare; Call draw; Call *native; } charge_draws[] = {
        {0xa7b580, 0xe3530018, draw_charge_sprite, &native_charge_sprite},
        {0xa956d8, 0xe353001e, draw_charge_model, &native_charge_model},
    };
    for (unsigned i = 0; i < sizeof charge_draws / sizeof *charge_draws; ++i) {
        Word entry = base + charge_draws[i].entry;
        Word first = FIELD(Word, entry, 0);
        Word second = FIELD(Word, entry, 4);
        if ((first == 0xe5d03046 && second == charge_draws[i].compare) ||
            (first == 0xe51ff004 && second))
            forge_hook_create((void *)(uintptr_t)entry, (void *)charge_draws[i].draw,
                              (void **)charge_draws[i].native);
    }
}

static void update_lance_feedback(Word actor)
{
    static bool installed_feedback;
    if (actor && !installed_feedback) {
        install_lance_feedback();
        installed_feedback = true;
    }
    if (actor) load_lance_archive(&guard_sound_archive, "arc/weapon/w07/snd/mat");
    float step = actor ? FIELD(float, actor, 28) : 1.f;
    update_charge_flash(actor, step);
    update_guard_charge_flash(actor);
    if (pending_flash_actor) {
        if (pending_flash_actor == actor) {
            if (pending_flash_mode == FX_GUARD) lance_guard_flash(actor);
            else lance_charge_flash(actor);
        }
        pending_flash_actor = 0;
    }
}
