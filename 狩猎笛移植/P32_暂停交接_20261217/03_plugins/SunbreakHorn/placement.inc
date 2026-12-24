// W12 uses one instrument. Only alter the local weapon while a preview clip is playing.
#include "mount.inc"
#include "donors.h"
struct MountPose { float position[3], rotation[4]; };
static Call native_horn_placement;
static struct {
    Word object, actor, previous, joint, assembly, placement;
    Word native_pose[7];
    unsigned slot;
    bool blending;
    enum HornParent parent, outgoing_parent;
    struct MountPose outgoing, previous_pose;
} mount;

// Adapted from Rise Style Charge Blade draw_mount.inc. Both wrists use the same model space.
static const float *wrist_matrix(Word actor, enum HornParent hand)
{
    Call matrix = (Call)(uintptr_t)FIELD(Word, FIELD(Word, actor, 0), 0xd0);
    return (const float *)(uintptr_t)matrix(actor, hand == RIGHT_WRIST ? 12 : 8, 0, 0);
}

static void compose_draw_rotation(float out[4], const float a[4], const float b[4])
{
    float q[4] = {
        a[3]*b[0] + a[0]*b[3] + a[1]*b[2] - a[2]*b[1],
        a[3]*b[1] - a[0]*b[2] + a[1]*b[3] + a[2]*b[0],
        a[3]*b[2] + a[0]*b[1] - a[1]*b[0] + a[2]*b[3],
        a[3]*b[3] - a[0]*b[0] - a[1]*b[1] - a[2]*b[2],
    };
    for (unsigned i = 0; i < 4; ++i) out[i] = q[i];
}
static float draw_mount_root(float value)
{
    float root;
    __asm__("vsqrt.f32 %0, %1" : "=t"(root) : "t"(value));
    return root;
}

static bool change_wrist(Word actor, enum HornParent from, enum HornParent to,
    const struct MountPose *previous, struct MountPose *out)
{
    const float *old = wrist_matrix(actor, from);
    const float *next = wrist_matrix(actor, to);
    if (!old || !next) return false;
    float delta[3], old_length[3], next_length[3], relative[3][3];
    for (unsigned i = 0; i < 3; ++i) {
        float position = old[12 + i];
        for (unsigned k = 0; k < 3; ++k) position += old[4 * k + i] * previous->position[k];
        delta[i] = position - next[12 + i];
        old_length[i] = draw_mount_root(old[4*i]*old[4*i] + old[4*i+1]*old[4*i+1] + old[4*i+2]*old[4*i+2]);
        next_length[i] = draw_mount_root(next[4*i]*next[4*i] + next[4*i+1]*next[4*i+1] + next[4*i+2]*next[4*i+2]);
        if (!(old_length[i] > .001f && next_length[i] > .001f)) return false;
    }
    for (unsigned row = 0; row < 3; ++row) {
        const float *axis = next + 4 * row;
        out->position[row] = (delta[0]*axis[0] + delta[1]*axis[1] + delta[2]*axis[2]) /
            (next_length[row] * next_length[row]);
        for (unsigned col = 0; col < 3; ++col) {
            const float *from = old + 4 * col;
            relative[row][col] = (from[0]*axis[0] + from[1]*axis[1] + from[2]*axis[2]) /
                (next_length[row] * old_length[col]);
        }
    }
    float trace = relative[0][0] + relative[1][1] + relative[2][2];
    float sizes[4] = {1.f + 2.f*relative[0][0] - trace, 1.f + 2.f*relative[1][1] - trace,
        1.f + 2.f*relative[2][2] - trace, 1.f + trace};
    unsigned largest = 3;
    for (unsigned i = 0; i < 3; ++i)
        if (sizes[i] > sizes[largest]) largest = i;
    if (!(sizes[largest] > .001f)) return false;
    float q[4];
    q[largest] = .5f * draw_mount_root(sizes[largest]);
    float scale = .25f / q[largest];
    if (largest == 3) {
        q[0] = (relative[2][1] - relative[1][2]) * scale;
        q[1] = (relative[0][2] - relative[2][0]) * scale;
        q[2] = (relative[1][0] - relative[0][1]) * scale;
    } else {
        unsigned j = (largest + 1) % 3, k = (largest + 2) % 3;
        q[j] = (relative[j][largest] + relative[largest][j]) * scale;
        q[k] = (relative[k][largest] + relative[largest][k]) * scale;
        q[3] = (relative[k][j] - relative[j][k]) * scale;
    }
    compose_draw_rotation(out->rotation, q, previous->rotation);
    return true;
}

static bool blend_mount(struct MountPose *out, const struct MountPose *a,
                        const struct MountPose *b, float weight)
{
    for (unsigned i = 0; i < 3; ++i)
        out->position[i] = a->position[i] + (b->position[i] - a->position[i]) * weight;
    float dot = 0.f, norm = 0.f, length;
    for (unsigned i = 0; i < 4; ++i) dot += a->rotation[i] * b->rotation[i];
    float sign = dot < 0.f ? -1.f : 1.f;
    for (unsigned i = 0; i < 4; ++i) {
        float component = a->rotation[i] + (sign * b->rotation[i] - a->rotation[i]) * weight;
        out->rotation[i] = component;
        norm += component * component;
    }
    __asm__("vsqrt.f32 %0, %1" : "=t"(length) : "t"(norm));
    if (!(length > 0.001f)) return false;
    for (unsigned i = 0; i < 4; ++i) out->rotation[i] /= length;
    return true;
}

static void mount_relink(Word object, Word actor, unsigned joint)
{
    Call link = (Call)(uintptr_t)FIELD(Word, FIELD(Word, object, 0), 0x48);
    link(object, actor, joint, 0);
}

static void restore_mount(Word object, Word actor, bool leaving)
{
    if (mount.object != object || mount.actor != actor) return;
    Word joint = mount.joint;
    bool relink = leaving && joint < 255 && FIELD(Word, object, 0x13cc) != joint;
    for (unsigned i = 0; i < 3; ++i) FIELD(Word, object, 0x40 + 4*i) = mount.native_pose[i];
    for (unsigned i = 0; i < 4; ++i) FIELD(Word, object, 0x50 + 4*i) = mount.native_pose[3 + i];
    FIELD(Word, object, 0x13c8) = mount.previous;
    FIELD(Word, object, 0x13cc) = joint;
    FIELD(Word, object, 0x13d4) = mount.assembly;
    FIELD(Word, object, 0x1408) = mount.placement;
    if (relink) mount_relink(object, actor, joint);
    if (leaving) mount.object = 0;
}

static Word horn_placement(Word object, Word actor, Word type, Word d)
{
    if (!actor || !object || (actor != bound_actor && actor != mount.actor) ||
        object != FIELD(Word, actor, 0x23a0))
        return native_horn_placement(object, actor, type, d);
    unsigned slot = FIELD(uint16_t, actor, MOTION) - 0x500u;
    bool active = actor == bound_actor && slot < 256 && donors[slot] && FIELD(Word, actor, MOTION_BANK) == preview &&
                  (slot == MOT_2 || slot == MOT_3 || (FIELD(uint8_t, actor, DRAWN) & 1));
    struct HornPose local;
    float frame = FIELD(float, actor, MOTION_FRAME);
    unsigned sample = active ? samples[slot] : 0;
    if (active && slot == MOT_109 && frame >= 60.f) {
        sample = samples[MOT_110];
        frame -= 60.f;
    }
    enum HornParent parent = active ? horn_mount(sample, frame, &local) : BODY;
    bool continuing = mount.object == object && mount.actor == actor;
    restore_mount(object, actor, parent == BODY);
    Word result = native_horn_placement(object, actor, type, d);
    if (parent == BODY || FIELD(Word, object, 0x30) != actor) return result;
    struct MountPose pose;
    for (unsigned i=0; i<3; ++i) pose.position[i]=local.v[i];
    for (unsigned i=0; i<4; ++i) pose.rotation[i]=local.v[3+i];
    if (!continuing || mount.slot != slot)
        forge_log(1, "[rise-horn] GU=%u MOT=%u wrist=%u",slot, donors[slot],parent);
    if (!continuing || mount.slot != slot) {
        mount.blending = continuing;
        mount.outgoing = mount.previous_pose;
        mount.outgoing_parent = mount.parent;
    }
    if (mount.slot == slot && mount.parent != parent) mount.blending = false;
    mount.parent = parent;
    float previous_weight = FIELD(float, actor, 0x510);
    if (mount.blending && previous_weight > 0.f && previous_weight <= 1.f) {
        // Rebase once: re-solving from two moving wrists can reverse the rotation arc mid-blend.
        struct MountPose outgoing = mount.outgoing;
        if (mount.outgoing_parent != parent)
            mount.blending = change_wrist(actor, mount.outgoing_parent, parent, &mount.outgoing, &outgoing);
#ifdef HORN_TEST
        if (mount.outgoing_parent != parent)
            forge_log(1,"[handoff] %u %u %u %u",slot,(unsigned)frame,(unsigned)(previous_weight*1000),mount.blending);
#endif
        if (mount.blending && mount.outgoing_parent != parent) {
            mount.outgoing = outgoing;
            mount.outgoing_parent = parent;
        }
        if (mount.blending && !blend_mount(&pose, &pose, &outgoing, previous_weight)) return result;
    } else {
        mount.blending = false;
    }
#ifdef HORN_TEST
    if (slot!=MOT_1 && slot!=MOT_2 && slot!=MOT_3) {
        Call matrix=(Call)(uintptr_t)FIELD(Word,FIELD(Word,actor,0),0xd0);
        for(unsigned j=0;j<=19;j+=(j==16?3:4)){
            const float *b=(const float *)(uintptr_t)matrix(actor,j,0,0);
            if(!b)continue;
            forge_log(1,"[basis] %u %u %u %d %d %d %d %d %d %d %d %d",donors[slot],(unsigned)frame,j,
                (int)(b[12]*10),(int)(b[13]*10),(int)(b[14]*10),
                (int)(b[0]*1000),(int)(b[1]*1000),(int)(b[2]*1000),
                (int)(b[4]*1000),(int)(b[5]*1000),(int)(b[6]*1000));
        }
        forge_log(1,"[local] %u %d %d %d %d %d %d %d",parent,(int)(pose.position[0]*10),(int)(pose.position[1]*10),(int)(pose.position[2]*10),
            (int)(pose.rotation[0]*1000),(int)(pose.rotation[1]*1000),(int)(pose.rotation[2]*1000),(int)(pose.rotation[3]*1000));
    }
#endif
    // RCOL group 0 runs along weapon Z. During the double swing the
    // instrument spins independently of the wrist, including at hitstop.
    if(slot==MOT_168 || slot==MOT_169){
        float x=pose.rotation[0],y=pose.rotation[1],z=pose.rotation[2],w=pose.rotation[3];
        float axis[3]={2.f*(x*z+w*y),2.f*(y*z-w*x),1.f-2.f*(x*x+y*y)};
        for(unsigned i=0;i<3;i++){
            FIELD(float,swing_shape,0x10+4*i)=pose.position[i]+40.f*axis[i];
            FIELD(float,swing_shape,0x20+4*i)=pose.position[i]+190.f*axis[i];
        }
    }
    mount.object = object;
    mount.actor = actor;
    mount.slot = slot;
    mount.previous_pose = pose;
    mount.previous = FIELD(Word, object, 0x13c8);
    mount.joint = FIELD(Word, object, 0x13cc);
    mount.assembly = FIELD(Word, object, 0x13d4);
    mount.placement = FIELD(Word, object, 0x1408);
    for (unsigned i = 0; i < 3; ++i) {
        mount.native_pose[i] = FIELD(Word, object, 0x40 + 4*i);
        FIELD(float, object, 0x40 + 4*i) = pose.position[i];
    }
    for (unsigned i = 0; i < 4; ++i) {
        mount.native_pose[3 + i] = FIELD(Word, object, 0x50 + 4*i);
        FIELD(float, object, 0x50 + 4*i) = pose.rotation[i];
    }
    unsigned wrist = parent == RIGHT_WRIST ? 12 : 8;
    FIELD(Word, object, 0x13c8) = mount.joint;
    FIELD(Word, object, 0x13cc) = wrist;
    FIELD(Word, object, 0x13d4) = parent == RIGHT_WRIST ? 4 : 1;
    FIELD(Word, object, 0x1408) = 0;
    mount_relink(object, actor, wrist);
    return result;
}


