#include <stdint.h>
#include <math.h>

enum HornParent { BODY, LEFT_WRIST, RIGHT_WRIST };
struct HornClip { uint16_t start, count; };
struct HornKey { uint8_t parent; uint16_t pose; };
struct HornPose { float v[7]; }; // XYZ in GU units, then XYZW rotation
#include "mount_data.h"

// BODY leaves placement to the native handler. Never mix local poses across parents.
static enum HornParent horn_mount(unsigned slot, float frame, struct HornPose *out)
{
    if (slot >= 256 || !horn_clips[slot].count) return BODY;
    struct HornClip clip = horn_clips[slot];
    if (!(frame > 0)) frame = 0;
    if (frame > clip.count - 1) frame = clip.count - 1;
    unsigned i = (unsigned)frame;
    const struct HornKey *k = &horn_keys[clip.start+i];
    if (k->parent == BODY) return BODY;
    *out = horn_poses[k->pose];
    float t = frame - i;
    if (t && i+1 < clip.count && k->parent == k[1].parent) {
        const float *b = horn_poses[k[1].pose].v;
        float dot = 0, norm = 0;
        for (unsigned j=3; j<7; ++j) dot += out->v[j]*b[j];
        for (unsigned j=0; j<7; ++j) {
            float target = j>=3 && dot<0 ? -b[j] : b[j];
            out->v[j] += t*(target-out->v[j]);
            if (j>=3) norm += out->v[j]*out->v[j];
        }
        float scale = 1.f / __builtin_sqrtf(norm);
        for (unsigned j=3; j<7; ++j) out->v[j] *= scale;
    }
    return (enum HornParent)k->parent;
}

