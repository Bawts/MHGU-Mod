struct MedicineDose {
    unsigned item;
    bool gradual;
    bool single_drink, take, sprinkle;
    bool mushroom;
};

enum {
    MEDICINE_NUTRIENTS = 11, MEDICINE_MEGA_NUTRIENTS = 12, MEDICINE_MEGA_DASH_JUICE = 16,
    MEDICINE_MIGHT_PILL = 19, MEDICINE_ADAMANT_PILL = 22,
    MEDICINE_COOL_DRINK = 23, MEDICINE_HOT_DRINK = 24, MEDICINE_PSYCHOSERUM = 26,
    MEDICINE_HUNTER_ART_DRINK = 33, MEDICINE_SUPPLY_HUNTER_ART_DRINK = 1729,
};

static const struct MedicineDose medicine_doses[] = {
    /* PlayerUserDataItemParameter and ItemUserData action types 11/12.
       IDs 1716/1717 are GU's quest supplies for Rise I_0501/I_0502. */
    {.item=9, .gradual=true}, {.item=1716, .gradual=true},
    {.item=10, .gradual=true}, {.item=1717, .gradual=true},
    /* Single drinks of types 13 and 14 settle in MOT 107. */
    {.item=MEDICINE_ANTIDOTE, .single_drink=true},
    {.item=14, .single_drink=true},
    {.item=MEDICINE_DASH_JUICE, .single_drink=true},
    {.item=17, .single_drink=true}, {.item=18, .single_drink=true},
    {.item=20, .single_drink=true}, {.item=21, .single_drink=true},
    {.item=MEDICINE_ENERGY_DRINK, .single_drink=true},
    /* GU-only consumables use the matching drink or swallow pose while
       the original item ID still selects the native buff and stock cost. */
    {.item=MEDICINE_NUTRIENTS, .single_drink=true}, {.item=MEDICINE_MEGA_NUTRIENTS, .single_drink=true},
    {.item=MEDICINE_MEGA_DASH_JUICE, .single_drink=true},
    {.item=MEDICINE_COOL_DRINK, .single_drink=true}, {.item=MEDICINE_HOT_DRINK, .single_drink=true},
    {.item=MEDICINE_PSYCHOSERUM, .single_drink=true},
    {.item=MEDICINE_HUNTER_ART_DRINK, .single_drink=true},
    {.item=MEDICINE_SUPPLY_HUNTER_ART_DRINK, .single_drink=true},
    /* GU ground carrier 85. The original ID preserves the native effect and cost. */
    {.item=248, .single_drink=true}, {.item=256, .single_drink=true},
    {.item=38, .take=true}, {.item=39, .take=true}, {.item=54, .take=true},
    {.item=247, .take=true}, {.item=272, .take=true}, {.item=273, .take=true},
    {.item=282, .take=true}, {.item=283, .take=true}, {.item=363, .take=true},
    {.item=385, .take=true}, {.item=1718, .take=true}, {.item=2098, .take=true},
    /* Take, item action 22. GU dispatches the original item ID. */
    {.item=MEDICINE_HERBAL, .take=true},
    {.item=MEDICINE_MAX_POTION, .take=true},
    {.item=MEDICINE_ANCIENT, .take=true},
    {.item=MEDICINE_SUPPLY_MAX, .take=true},
    {.item=MEDICINE_MIGHT_PILL, .take=true}, {.item=MEDICINE_ADAMANT_PILL, .take=true},
    {.item=MEDICINE_MIGHT_SEED, .take=true}, {.item=MEDICINE_ADAMANT_SEED, .take=true},
    {.item=MEDICINE_NULBERRY, .take=true},
    {.item=292, .take=true, .mushroom=true, .gradual=true},
    {.item=293, .take=true, .mushroom=true}, {.item=294, .take=true, .mushroom=true},
    {.item=295, .take=true, .mushroom=true}, {.item=297, .take=true, .mushroom=true},
    {.item=298, .take=true, .mushroom=true},
    /* I_0009/I_0468 and their quest-supply counterparts I_0504/I_0505. */
    {.item=31, .sprinkle=true}, {.item=1725, .sprinkle=true},
    {.item=32, .sprinkle=true}, {.item=1726, .sprinkle=true},
};

static const struct MedicineDose *medicine_dose(unsigned item)
{
    for (unsigned i = 0; i < sizeof(medicine_doses) / sizeof(*medicine_doses); ++i)
        if (medicine_doses[i].item == item) return &medicine_doses[i];
    return 0;
}

/* These three pills restore the GU health cap through the item dispatcher. */
static bool raises_max_potion_cap(unsigned item)
{
    return item == MEDICINE_MAX_POTION || item == MEDICINE_ANCIENT || item == MEDICINE_SUPPLY_MAX;
}

static bool medicine_can_share(Word actor)
{
    Call status = (Call)(uintptr_t)FIELD(Word, FIELD(Word, actor, 0), 0x1b0);
    return call(0x2864c4, actor, 0xdc, 0, 0) || call(0x2864c4, actor, 0xdb, 0, 0) ||
        call(0x2864c4, actor, 0x10e, 0, 0) || call(0x2864c4, actor, 0x120, 0, 0) ||
        status(actor, 0, 0, 0x800000);
}

static bool single_drink_unneeded(Word actor, unsigned item)
{
    bool unneeded;
    switch (item) {
    case MEDICINE_ANTIDOTE: unneeded = FIELD(int16_t, actor, POISON_REMAINING_TICKS) <= 0; break;
    case 17: unneeded = FIELD(int8_t, actor, 0x2800) >= 5; break;
    case 18: unneeded = FIELD(int8_t, actor, 0x2800) >= 7; break;
    case 20: unneeded = FIELD(int8_t, actor, 0x2801) >= 15; break;
    case 21: unneeded = FIELD(int8_t, actor, 0x2801) >= 25; break;
    default: return false;
    }
    return unneeded && !medicine_can_share(actor);
}

/* GU counterparts of Rise's poison, fireblight and damaging floor. */
static bool medicine_slip_damage(Word actor)
{
    return FIELD(int16_t, actor, POISON_REMAINING_TICKS) > 0 ||
        FIELD(float, actor, FIREBLIGHT_REMAINING) > 0.f ||
        (FIELD(Word, actor, HUNTER_TERRAIN_STATUS) & BURNING_TERRAIN);
}

static bool take_unneeded(Word actor, unsigned item)
{
    const struct MedicineDose *dose = medicine_dose(item);
    if (item == 292 && medicine_can_share(actor)) return false;
    if (item == 293 || item == 294) return single_drink_unneeded(actor, item == 293 ? 17 : 20);
    if (item == MEDICINE_HERBAL && FIELD(int16_t, actor, POISON_REMAINING_TICKS) > 0)
        return false;
    if (item == MEDICINE_NULBERRY) {
        /* GU's five elemental timers, resistance down and Frenzy buildup. */
        return FIELD(float, actor, FIREBLIGHT_REMAINING) <= 0.f &&
            FIELD(float, actor, 0x28f4) <= 0.f && FIELD(float, actor, 0x28f8) <= 0.f &&
            FIELD(float, actor, 0x28fc) <= 0.f && FIELD(float, actor, 0x2900) <= 0.f &&
            FIELD(float, actor, 0x28c0) <= 0.f && FIELD(float, actor, 0x28c4) <= 0.f &&
            FIELD(int16_t, actor, 0x2984) <= 0 &&
            !medicine_can_share(actor);
    }
    if (!dose || (item != MEDICINE_HERBAL && item != 292 && item != 298 &&
        item != MEDICINE_MAX_POTION && item != MEDICINE_SUPPLY_MAX)) return false;
    if ((raises_max_potion_cap(item) || item == 298) && FIELD(int16_t, actor, MEDICINE_MAX_HP) < 150) return false;
    if (FIELD(int16_t, actor, MEDICINE_HP) < FIELD(int16_t, actor, MEDICINE_MAX_HP)) return false;
    if (medicine_slip_damage(actor) ||
        (FIELD(int8_t, actor, BLEEDING_LEVEL) > 0 &&
         !(FIELD(Word, actor, HUNTER_ITEM_STATUS) & BLEEDING_DAMAGE_BLOCKED))) return false;
    Call heat_damage = (Call)(uintptr_t)FIELD(Word, FIELD(Word, actor, 0), 0x1a8);
    Word heat = heat_damage(actor, 0, 0, 0);
    if (heat >= 4 && heat <= 7) return false;
    return item != MEDICINE_HERBAL || !medicine_can_share(actor);
}
