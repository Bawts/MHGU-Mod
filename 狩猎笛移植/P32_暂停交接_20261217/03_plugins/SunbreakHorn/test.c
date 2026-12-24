#include "horn.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    HornSetup s = {{2,25,WAVE_BLUNT}, PERFORMANCE, {EVADE,SHOCKWAVE}};
    int pairs = 0;
    for (int a = 1; a <= 5; ++a)
        for (int b = 1; b <= 5; ++b) {
            s.arts[0] = a;
            s.arts[1] = b;
            assert(setup_valid(&s) == (a != b));
            pairs += setup_valid(&s);
        }
    assert(pairs == 20);
    assert(native_art(EVADE)==1 && native_art(READINESS)==2 && !native_art(SLIDE_BEAT));
    unsigned banned[] = {0,5,6,7,8,13,14,15,16,17,18,19,20,21,23,24,42,45,51,255};
    for (unsigned i=0; i<sizeof banned/sizeof *banned; ++i) assert(!song_allowed(banned[i]));
    for (int n=AFFINITY_ONLY; n<=WAVE_DRAGON; ++n) assert(song_allowed(n));
    for (unsigned a=1;a<=4;a*=2) for (unsigned b=1;b<=4;b*=2) {
        if (a==b) continue;
        HornState h={0};
        play_note(&h,PERFORMANCE,a);
        play_note(&h,PERFORMANCE,b);
        assert(!commit_trio(&h));
        play_note(&h,PERFORMANCE,7^a^b);
        assert(h.trio_ready && commit_trio(&h)==7 && !commit_trio(&h));
    }
    HornState h={0};
    assert(!play_note(&h,PERFORMANCE,X_NOTE));
    assert(play_note(&h,PERFORMANCE,X_NOTE)==X_NOTE);
    play_note(&h,ECHO,A_NOTE);
    play_note(&h,ECHO,A_NOTE);
    play_note(&h,ECHO,XA_NOTE);
    assert(recital(&h)==6 && !recital(&h));
    for (int i=TRIO;i<=SHOCKWAVE_END;i++) {
        h.burn=0;
        charge_infernal(&h,99);
        assert(!commit_infernal(&h,TRIO) && h.gauge==99);
        charge_infernal(&h,8);
        assert(h.gauge==100 && h.infernal_ready);
        assert(!commit_infernal(&h,OTHER));
        assert(commit_infernal(&h,i) && !commit_infernal(&h,i));
        charge_infernal(&h,8);
        assert(!h.infernal_ready && !h.gauge && h.burn==1200);
    }
    assert(!can_trigger_followup(SONG_SOUND) && !can_trigger_followup(DELAYED_SOUND));
    for (int i=0;i<16;i++) {
        HornHud hud=horn_hud(i&1,i&2,i&4,i&8);
        assert(hud.hide_original==(i==15) && hud.custom==hud.hide_original);
    }
    puts("OK: 20 ordered art pairs, 6 trio orders, songs, recitals, infernal, waves, 16 HUD states");
}

