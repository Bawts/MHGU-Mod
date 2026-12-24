#ifndef SUNBREAK_HORN_H
#define SUNBREAK_HORN_H
#include <stdbool.h>
#include <stdint.h>

// IDs 1..51 refer to GU's fueMusicInfData. New IDs never enter GU tables.
enum Song {
    AFFINITY_ONLY = 52, SHARPNESS_RESTORE,
    WAVE_BLUNT, WAVE_FIRE, WAVE_WATER, WAVE_THUNDER, WAVE_ICE, WAVE_DRAGON
};
enum Art { NO_ART, EVADE, READINESS, SLIDE_BEAT, SHOCKWAVE, EARTHSHAKER };
enum Mode { PERFORMANCE, ECHO };
enum FollowUp { TRIO, SLIDE_END, SHOCKWAVE_END, OTHER };
enum Source { WEAPON, ACTION_SOUND, SONG_SOUND, DELAYED_SOUND };
enum { X_NOTE = 1, A_NOTE = 2, XA_NOTE = 4, ALL_NOTES = 7 };

typedef struct {
    uint8_t song[3];
    enum Mode mode;
    enum Art arts[2];
} HornSetup;

typedef struct {
    uint8_t last, pending, colors;
    bool trio_ready, infernal_ready;
    uint16_t gauge, burn;
} HornState;

static inline bool song_allowed(unsigned id) {
    switch (id) {
    case 6: case 8: case 15: // unused
    case 13: case 23: case 24: case 51: // situational
    case 14: case 16: case 17: case 18: case 19: case 45: // healing, including hybrids
    case 5: case 7: case 20: case 21: // max health and recovery speed
    case 42: // extend melodies
        return false;
    default:
        return id > 0 && id <= WAVE_DRAGON;
    }
}

static inline bool setup_valid(const HornSetup *s) {
    for (unsigned i = 0; i < 3; ++i) {
        if (!song_allowed(s->song[i])) return false;
        for (unsigned j = 0; j < i; ++j)
            if (s->song[i] == s->song[j]) return false;
    }
    return (s->mode == PERFORMANCE || s->mode == ECHO) &&
        s->arts[0] >= EVADE && s->arts[0] <= EARTHSHAKER &&
        s->arts[1] >= EVADE && s->arts[1] <= EARTHSHAKER &&
        s->arts[0] != s->arts[1];
}

// Only these original arts pass through to GU. Custom arts have local IDs.
static inline unsigned native_art(enum Art art) {
    return art == EVADE || art == READINESS ? (unsigned)art : 0;
}

// Called once per committed note, independent of collisions. Returns a slot mask.
static inline unsigned play_note(HornState *h, enum Mode mode, unsigned note) {
    if (note != X_NOTE && note != A_NOTE && note != XA_NOTE) return 0;
    h->colors |= note;
    if (h->colors == ALL_NOTES) h->trio_ready = true;
    if (mode == ECHO) {
        h->pending |= note;
        return 0;
    }
    bool pair = h->last == note;
    h->last = pair ? 0 : note;
    return pair ? note : 0;
}

// Self-improvement is separate from the three slots. Call at the effect frame.
static inline unsigned recital(HornState *h) {
    unsigned mask = h->pending;
    h->pending = h->last = 0;
    return mask;
}

static inline unsigned commit_trio(HornState *h) {
    if (!h->trio_ready) return 0;
    h->trio_ready = false;
    h->colors = h->pending = h->last = 0;
    return ALL_NOTES;
}

static inline void charge_infernal(HornState *h,unsigned gain) {
    if(h->burn || h->infernal_ready)return;
    unsigned next=h->gauge+gain;
    h->infernal_ready=next>=100;
    h->gauge=h->infernal_ready?100:next;
}

static inline bool commit_infernal(HornState *h, enum FollowUp from) {
    if (!h->infernal_ready || (from != TRIO && from != SLIDE_END && from != SHOCKWAVE_END))
        return false;
    h->infernal_ready = false;
    h->gauge=0;
    h->burn=1200;
    return true;
}

// The caller must additionally check the original move's hit eligibility.
static inline bool can_trigger_followup(enum Source source) {
    return source == WEAPON || source == ACTION_SOUND;
}

typedef struct { bool custom, hide_original; } HornHud;
static inline HornHud horn_hud(bool style_active, bool visible, bool renderer_ready,
                               bool flute_node_found) {
    bool replace = style_active && visible && renderer_ready && flute_node_found;
    return (HornHud){replace, replace};
}
#endif

