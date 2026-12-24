enum {
    ART_EVASION = 1, ART_READINESS = 2, ART_ANCHOR = 53, ART_SPIRAL = 50, ART_SKYWARD = 47, ART_NO_SELECTION = 3,
    ART_SELECTION = 0x2754, ART_POINTS = 0x2758, ART_REQUIRED = 0x275e,
    ART_MEDIUM = 500, ART_LARGE = 830, ART_MEDIUM_GAUGE = 2, ART_LARGE_GAUGE = 1,
};

static const struct {
    uint8_t id, action, gauge;
    uint16_t cost, charge_frames;
    const char *name, *description;
} lance_arts[] = {
    {ART_ANCHOR, 75, ART_LARGE_GAUGE, ART_LARGE, 20 * 60, "锚泊蓄能", "架盾承接攻击，之后突刺反击并短暂强化。"},
    {ART_SPIRAL, 71, ART_MEDIUM_GAUGE, ART_MEDIUM, 15 * 60, "流转突刺", "用摇杆选择突刺方向。第一段后可转向接第二段。"},
    {ART_SKYWARD, 53, ART_MEDIUM_GAUGE, ART_MEDIUM, 15 * 60, "冲天突刺", "持枪向上突刺，随后向下落地连刺。"},
};

static Call original_art_get, original_art_set, original_art_sp, original_art_set_sp;
static Call original_art_entry, original_art_unlocked, original_art_text;
static Call original_art_hud;
static Word hud_art_record;
static bool arts_ready, arts_menu, arts_write, arts_loaded, arts_dirty;
static uint8_t art_picks[CHARACTERS][2] = {
    {ART_ANCHOR, ART_SPIRAL}, {ART_ANCHOR, ART_SPIRAL}, {ART_ANCHOR, ART_SPIRAL},
};
static const char art_save_path[] = "savedata:/rise_lance_arts.bin";
static uint8_t current_art_ids[2];
static float art_charge_carry[2];

static unsigned art_index(unsigned id)
{
    for (unsigned i = 0; i < sizeof(lance_arts) / sizeof(*lance_arts); ++i) {
        if (lance_arts[i].id == id) return i;
    }
    return 3;
}

static bool absolute_art(unsigned id)
{
    return id == ART_EVASION || id == ART_READINESS;
}

static bool selectable_art(unsigned id)
{
    return absolute_art(id) || art_index(id) < 3;
}

static bool arts_style(void)
{
    Word record = local_record();
    return arts_ready && !committing_style && is_lance(record) &&
        !FIELD(uint8_t, record, NATIVE_STYLE) && preview_selected();
}

static bool arts_record(Word equipment)
{
    if (!equipment || !arts_style()) return false;
    return equipment == local_record() + 4 ||
        (bound_actor && equipment == FIELD(Word, bound_actor, EQUIP_RECORD) + 4) ||
        equipment == hud_art_record;
}

static void load_art_picks(void)
{
    if (arts_loaded || !forge_fs_mountSaveData()) return;
    void *file = fopen(art_save_path, "rb");
    if (file) {
        uint8_t saved[CHARACTERS][2];
        unsigned n = fread(saved, 1, sizeof(saved), file);
        fclose(file);
        if (n == sizeof(saved)) {
            for (unsigned i = 0; i < CHARACTERS; ++i) {
                unsigned a = saved[i][0], b = saved[i][1];
                if ((a && !selectable_art(a)) || (b && !selectable_art(b)) || (a && a == b)) continue;
                art_picks[i][0] = a;
                art_picks[i][1] = b;
            }
        }
    }
    forge_fs_unmountSaveData();
    arts_loaded = true;
}

static void save_art_picks(void)
{
    if (!arts_dirty || !forge_fs_mountSaveData()) return;
    void *file = fopen(art_save_path, "wb");
    if (file) {
        unsigned wrote = fwrite(art_picks, 1, sizeof(art_picks), file);
        arts_dirty = fclose(file) || wrote != sizeof(art_picks);
    }
    forge_fs_unmountSaveData();
}

static unsigned equipped_art(unsigned slot)
{
    load_art_picks();
    unsigned mask = character_mask();
    if (!mask || slot >= 2) return 0;
    return art_picks[__builtin_ctz(mask)][slot];
}

static void sync_art_slots(Word actor)
{
    for (unsigned slot = 0; slot < 2; ++slot) {
        unsigned id = equipped_art(slot), idx = art_index(id);
        if (current_art_ids[slot] != id) {
            FIELD(uint16_t, actor, ART_POINTS + 2*slot) = 0;
            art_charge_carry[slot] = 0.f;
        }
        // GU hunterArtsData.hta, non-SP costs. Native arts only gain charge through GU.
        unsigned cost = idx < 3 ? lance_arts[idx].cost : 0;
        if (absolute_art(id)) cost = id == ART_EVASION ? 250 : 420;
        FIELD(uint16_t, actor, ART_REQUIRED + 2*slot) = cost;
        current_art_ids[slot] = id;
    }
}

static void update_art_charge(Word actor)
{
    if (!actor || !arts_ready || style_box || (FIELD(uint8_t, actor, 0x13cc) & 5) != 1) return;
    float step = FIELD(float, actor, 28);
    if (step <= 0.f) return;

    for (unsigned slot = 0; slot < 2; ++slot) {
        unsigned idx = art_index(current_art_ids[slot]);
        if (idx == 3) continue;
        unsigned offset = ART_POINTS + 2 * slot;
        unsigned points = FIELD(uint16_t, actor, offset), cost = lance_arts[idx].cost;
        if (points >= cost) {
            art_charge_carry[slot] = 0.f;
            continue;
        }
        unsigned duration = lance_arts[idx].charge_frames;
        float charge = art_charge_carry[slot] + cost * step;
        unsigned added = (unsigned)(charge / duration + .00001f);
        art_charge_carry[slot] = charge - added * duration;
        FIELD(uint16_t, actor, offset) = points + added < cost ? points + added : cost;
    }
}

static Word art_get(Word record, Word slot, Word c, Word d)
{
    if (arts_record(record)) return equipped_art(slot);
    return original_art_get(record, slot, c, d);
}

static Word art_set(Word record, Word slot, Word art, Word d)
{
    if (!arts_write || !arts_record(record)) return original_art_set(record, slot, art, d);
    unsigned mask = character_mask();
    if (!mask || slot >= 2 || (art && !selectable_art(art))) return record;
    load_art_picks();
    uint8_t *picks = art_picks[__builtin_ctz(mask)];
    if (picks[slot] != art) {
        if (art && picks[slot ^ 1] == art) picks[slot ^ 1] = 0;
        picks[slot] = art;
        arts_dirty = true;
    }
    return record + 2 * slot;
}

static Word art_sp(Word record, Word slot, Word c, Word d)
{
    return arts_record(record) ? 0 : original_art_sp(record, slot, c, d);
}

static Word art_set_sp(Word record, Word slot, Word c, Word d)
{
    return arts_write && arts_record(record) ? record : original_art_set_sp(record, slot, c, d);
}

static Word art_unlocked(Word options, Word id, Word c, Word d)
{
    if (arts_menu) return selectable_art(id);
    return original_art_unlocked(options, id, c, d);
}

static Word art_entry(Word manager, Word id, Word c, Word d)
{
    Word result = original_art_entry(manager, id, c, d);
    unsigned idx = art_index(id);
    if (!result || idx == 3 || !arts_style()) return result;
    static Word entries[3][8];
    Word clone = (Word)(uintptr_t)entries[idx];
    for (unsigned i = 0; i < 8; ++i) FIELD(Word, clone, 4 * i) = FIELD(Word, result, 4 * i);
    FIELD(Word, clone, 8) = lance_arts[idx].cost;
    FIELD(uint8_t, clone, 24) = lance_arts[idx].gauge;
    FIELD(uint8_t, clone, 25) = lance_arts[idx].gauge;
    FIELD(uint16_t, clone, 26) = lance_arts[idx].cost;
    return clone;
}

static Word art_text(Word table, Word offset, Word c, Word d)
{
    if (table && table == FIELD(Word, base, 0x1896b9c)) {
        unsigned idx = art_index(offset >> 2);
        if (idx != 3 && arts_style()) {
            if ((offset & 3) < 2) return (Word)(uintptr_t)lance_arts[idx].name;
            return (Word)(uintptr_t)lance_arts[idx].description;
        }
    }
    return original_art_text(table, offset, c, d);
}

static void art_menu_begin(bool write)
{
    arts_menu = arts_style();
    arts_write = arts_menu && write;
}

static void art_menu_end(void)
{
    if (arts_dirty && bound_actor && arts_menu) sync_art_slots(bound_actor);
    arts_menu = arts_write = false;
    save_art_picks();
}

static Word art_hud(Word ui, Word b, Word c, Word d)
{
    static struct {
        Word widget, actor;
        unsigned slot, art;
        bool custom;
    } labels[13];
    unsigned node = FIELD(Word, ui, 192), slot = FIELD(Word, ui, 136);
    Word manager = FIELD(Word, base, PLAYER_MANAGER);
    Word actor = manager ? call(0x276278, manager, 0, 0, 0) : 0;
    if (!actor || slot >= 3 || node < 35 || node > 47)
        return original_art_hud(ui, b, c, d);

    unsigned layout = node - 35;
    Word record = FIELD(Word, actor, EQUIP_RECORD);
    // The training area can hide the HUD while swapping the menu and field hunters.
    if (!record || (FIELD(uint8_t, actor, 0x13cc) & 4)) {
        labels[layout].actor = 0;
        return original_art_hud(ui, b, c, d);
    }

    bool custom = is_lance(record) && arts_style();
    if (custom) hud_art_record = record + 4;
    unsigned id = art_get(record + 4, slot, 0, 0);
    if ((custom || labels[layout].custom) &&
        (labels[layout].widget != ui || labels[layout].actor != actor ||
         labels[layout].slot != slot || labels[layout].art != id || labels[layout].custom != custom ||
         (FIELD(uint8_t, ui, 229) != 0) != (id == 0))) {
        Word hud = FIELD(Word, base, 0x1899458);
        if (hud) {
            unsigned active_slot = FIELD(uint8_t, hud, 509);
            call(0x64cc34, ui, slot, 0, 0);
            FIELD(uint8_t, hud, 509) = active_slot;
            call(0x56e528, ui, node, id != 0, 0);
        }
    }
    labels[layout].widget = ui;
    labels[layout].actor = actor;
    labels[layout].slot = slot;
    labels[layout].art = id;
    labels[layout].custom = custom;
    Word result = original_art_hud(ui, b, c, d);
    hud_art_record = 0;
    return result;
}

static bool install_arts(void)
{
    const struct { Word entry, first, second; Call detour; Call *original; } hooks[] = {
        {0xe79c8, 0xe1a02000, 0xe3a00000, art_get, &original_art_get},
        {0xe79b4, 0xe3510002, 0x90800081, art_set, &original_art_set},
        {0xe7a6c, 0xe1a02000, 0xe3a00000, art_sp, &original_art_sp},
        {0xe7a20, 0xe3510002, 0x812fff1e, art_set_sp, &original_art_set_sp},
        {0x524040, 0xe1a022a1, 0xe201101f, art_unlocked, &original_art_unlocked},
        {0x4cf2d0, 0xe590001c, 0xeafffce4, art_entry, &original_art_entry},
        {0xb84114, 0xe5902088, 0xe1520001, art_text, &original_art_text},
        {0x64cfc0, 0xe92d47f0, 0xe24dd028, art_hud, &original_art_hud},
    };
    for (unsigned i = 0; i < sizeof(hooks) / sizeof(*hooks); ++i) {
        Word address = base + hooks[i].entry;
        Word first = FIELD(Word, address, 0), second = FIELD(Word, address, 4);
        if ((first != hooks[i].first || second != hooks[i].second) && (first != 0xe51ff004 || !second))
            return false;
    }
    for (unsigned i = 0; i < sizeof(hooks) / sizeof(*hooks); ++i) {
        forge_hook_create((void *)(uintptr_t)(base + hooks[i].entry),
            (void *)hooks[i].detour, (void **)hooks[i].original);
        if (!*hooks[i].original) return false;
    }
    return arts_ready = true;
}
