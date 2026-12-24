/* The Lance and shield use wrist sockets in Rise. GU places the two
 * equipment models separately, after evaluating the hunter's pose. */
struct MountPose { float position[3], rotation[4]; };
struct MountClip { uint16_t offset, end; };
#include "weapon_mount_data.h"

static Call native_lance_placement, native_attack_shape;
static struct {
    Word object, actor, previous, joint, assembly, placement;
    Word native_pose[7];
    unsigned slot;
    bool blending;
    struct MountPose outgoing, previous_pose;
} mounts[2];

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

static void restore_mount(Word object, Word actor, unsigned part, bool leaving)
{
    if (mounts[part].object != object || mounts[part].actor != actor) return;
    Word joint = mounts[part].joint;
    bool relink = leaving && joint < 255 && FIELD(Word, object, 0x13cc) != joint;
    for (unsigned i = 0; i < 3; ++i) FIELD(Word, object, 0x40 + 4*i) = mounts[part].native_pose[i];
    for (unsigned i = 0; i < 4; ++i) FIELD(Word, object, 0x50 + 4*i) = mounts[part].native_pose[3 + i];
    FIELD(Word, object, 0x13c8) = mounts[part].previous;
    FIELD(Word, object, 0x13cc) = joint;
    FIELD(Word, object, 0x13d4) = mounts[part].assembly;
    FIELD(Word, object, 0x1408) = mounts[part].placement;
    if (relink) mount_relink(object, actor, joint);
    if (leaving) mounts[part].object = 0;
}

static Word lance_placement(Word object, Word actor, Word type, Word d)
{
    if (!actor || !object || (actor != bound_actor && actor != mounts[0].actor && actor != mounts[1].actor))
        return native_lance_placement(object, actor, type, d);
    bool shield = object == FIELD(Word, actor, 0x23a4);
    if (!shield && object != FIELD(Word, actor, 0x23a0))
        return native_lance_placement(object, actor, type, d);
    unsigned part = shield;

    unsigned slot = FIELD(uint16_t, actor, MOTION) - 0x500u;
    const struct MountClip *clip = actor == bound_actor && slot < 256 &&
        FIELD(Word, actor, MOTION_BANK) == preview &&
        mount_clips[slot].end ? &mount_clips[slot] : 0;
    float frame = clip ? FIELD(float, actor, MOTION_FRAME) : 0.f;
    if (!(frame > 0.f)) frame = 0.f;
    if (clip && frame > clip->end) frame = clip->end;
    if (clip && mount_frames[clip->offset + (unsigned)frame][part] == 65535) clip = 0;
    bool continuing = mounts[part].object == object && mounts[part].actor == actor;
    restore_mount(object, actor, part, !clip);

    Word result = native_lance_placement(object, actor, type, d);
    if (!clip || FIELD(Word, object, 0x30) != actor) return result;
    unsigned index = clip->offset + (unsigned)frame;
    const struct MountPose *a = &mount_poses[mount_frames[index][part]];
    const struct MountPose *b = (unsigned)frame < clip->end && mount_frames[index+1][part] != 65535 ? &mount_poses[mount_frames[index + 1][part]] : a;
    struct MountPose pose;
    if (!blend_mount(&pose, a, b, frame - (unsigned)frame)) return result;

    if (!continuing || mounts[part].slot != slot) {
        mounts[part].blending = continuing;
        mounts[part].outgoing = mounts[part].previous_pose;
    }
    float previous_weight = FIELD(float, actor, 0x510);
    if (mounts[part].blending && previous_weight > 0.f && previous_weight <= 1.f) {
        if (!blend_mount(&pose, &pose, &mounts[part].outgoing, previous_weight)) return result;
    } else {
        mounts[part].blending = false;
    }
    mounts[part].object = object;
    mounts[part].actor = actor;
    mounts[part].slot = slot;
    mounts[part].previous_pose = pose;
    mounts[part].previous = FIELD(Word, object, 0x13c8);
    mounts[part].joint = FIELD(Word, object, 0x13cc);
    mounts[part].assembly = FIELD(Word, object, 0x13d4);
    mounts[part].placement = FIELD(Word, object, 0x1408);
    for (unsigned i = 0; i < 3; ++i) {
        mounts[part].native_pose[i] = FIELD(Word, object, 0x40 + 4*i);
        FIELD(float, object, 0x40 + 4*i) = pose.position[i];
    }
    for (unsigned i = 0; i < 4; ++i) {
        mounts[part].native_pose[3 + i] = FIELD(Word, object, 0x50 + 4*i);
        FIELD(float, object, 0x50 + 4*i) = pose.rotation[i];
    }
    unsigned wrist = part ? 12 : 8;
    FIELD(Word, object, 0x13c8) = mounts[part].joint;
    FIELD(Word, object, 0x13cc) = wrist;
    FIELD(Word, object, 0x13d4) = part ? 4 : 1;
    FIELD(Word, object, 0x1408) = 0;
    mount_relink(object, actor, wrist);
    static bool logged[2];
    if (!logged[part]) {
        logged[part] = true;
        forge_log(1, "[rise-lance] applied %s wrist socket (native part %u)", shield ? "shield" : "lance", type);
    }
    return result;
}

static Word lance_attack_shape(Word mode, Word actor, Word shape, Word bounds)
{
    Word result = native_attack_shape(mode, actor, shape, bounds);
    if (!result || !ground_active(actor) || ground.move != ANCHOR_THRUST ||
        !in_carrier(actor) || !ground.hit_live || !FIELD(uint8_t, actor, HIT_ENABLE) ||
        FIELD(uint16_t, actor, HIT_ID) != ground.hit_id ||
        mounts[0].actor != actor || mounts[0].slot != M_ANCHOR_THRUST ||
        FIELD(uint16_t, shape, 0) != 8 || FIELD(uint16_t, shape, 4) != 3 ||
        FIELD(uint8_t, shape, 48) != 0)
        return result;

    float frame = FIELD(float, actor, MOTION_FRAME);
    const struct Hit *hit = &ground_motions[ANCHOR_THRUST].hits[0];
    if (frame < hit->start || frame >= hit->end) return 0;

    Call joint_matrix = (Call)(uintptr_t)FIELD(Word, FIELD(Word, actor, 0), 0xd0);
    Word matrix = joint_matrix(actor, 8, 0, 0);
    if (!matrix) return result;

    /* The original HTS shape places both ends along a fixed GU wrist angle. Transform
     * the same distances down the actual mounted lance's local +Z axis. */
    const struct MountPose *pose = &mounts[0].previous_pose;
    const float *q = pose->rotation;
    float forward[3] = {2.f * (q[0] * q[2] + q[1] * q[3]),
                        2.f * (q[1] * q[2] - q[0] * q[3]),
                        1.f - 2.f * (q[0] * q[0] + q[1] * q[1])};
    for (unsigned end = 0; end < 2; ++end) {
        float length = FIELD(float, shape, 32 + 8 * end);
        for (unsigned axis = 0; axis < 3; ++axis) {
            float point = FIELD(float, matrix, 48 + 4 * axis);
            for (unsigned local = 0; local < 3; ++local)
                point += FIELD(float, matrix, 16 * local + 4 * axis) *
                    (pose->position[local] + forward[local] * length);
            FIELD(float, bounds, 16 * end + 4 * axis) = point;
        }
    }
    return result;
}

static bool install_lance_placement(void)
{
    Word address = base + 0x3078b8;
    Word first = FIELD(Word, address, 0), second = FIELD(Word, address, 4);
    if ((first != 0xe92d4bf0 || second != 0xe28db018) &&
        (first != 0xe51ff004 || !second)) {
        forge_log(3, "[rise-lance] unsupported weapon placement entry");
        return false;
    }
    forge_hook_create((void *)(uintptr_t)address, (void *)lance_placement, (void **)&native_lance_placement);
    if (!native_lance_placement) return false;
    address = base + 0x16de70;
    first = FIELD(Word, address, 0);
    second = FIELD(Word, address, 4);
    if ((first == 0xe92d4ff0 && second == 0xe28db01c) || (first == 0xe51ff004 && second))
        forge_hook_create((void *)(uintptr_t)address, (void *)lance_attack_shape, (void **)&native_attack_shape);
    if (!native_attack_shape) forge_log(3, "[rise-lance] could not attach Anchor Rage hit shape");
    forge_log(1, "[rise-lance] lance and shield wrist attachments ready");
    return true;
}

