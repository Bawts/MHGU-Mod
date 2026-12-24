#include <assert.h>
#include <stdio.h>
#include "mount.inc"

int main(void) {
    struct HornPose pose;
    unsigned counts[3] = {0}, switches = 0;
    for (unsigned s=0; s<256; s++) {
        const struct HornClip c = horn_clips[s];
        if (!c.count) { assert(horn_mount(s,0,&pose)==BODY); continue; }
        for (unsigned i=0; i<c.count; i++) {
            unsigned p = horn_mount(s,i,&pose);
            counts[p]++;
            unsigned next = horn_mount(s,i+1,&pose);
            switches += p!=next;
            assert(horn_mount(s,i+.5f,&pose)==p);
            if (!p) continue;
            float norm=0;
            for (int j=3; j<7; j++) norm+=pose.v[j]*pose.v[j];
            assert(fabsf(norm-1.f)<1e-5f);
            if (p!=next) {
                struct HornPose exact;
                horn_mount(s,i,&exact);
                for (int j=0;j<7;j++) assert(pose.v[j]==exact.v[j]);
            }
        }
    }
    assert(counts[0]==77 && counts[1]==10443 && counts[2]==1301);
    assert(horn_mount(50,-1,&pose)==BODY);
    assert(horn_mount(50,12,&pose)==RIGHT_WRIST);
    assert(horn_mount(50,70,&pose)==LEFT_WRIST);
    assert(horn_mount(191,4,&pose)==RIGHT_WRIST);
    assert(horn_mount(191,14,&pose)==LEFT_WRIST);
    assert(horn_mount(256,0,&pose)==BODY);
    printf("OK body=%u left=%u right=%u switches=%u\n",counts[0],counts[1],counts[2],switches);
}

