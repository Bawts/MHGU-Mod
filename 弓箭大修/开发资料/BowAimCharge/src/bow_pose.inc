/* Native animation tracks are evaluated in a temporary body-cache override. */
#define OFF_POSE_BLEND       0x955C84u
#define OFF_POSE_SIMPLE      0x956AA0u
#define OFF_MOTION_RECORD    0xB49E54u
#define OFF_SAMPLE_ROTATION  0xAFE6D4u
#define P_BOW_MOTION_BANK    0xF18u
#define AIM_BONE_LIMIT       20u
#define AIM_ROTATION_MASK    0xFDFFFu  /* 0–12 and 14–19, as in native 5101–5103. */
#define AIM_ROOT_TRACK       0u
#define AIM_IDLE_CLIP        3u
#define P_BONE_COUNT         0x490u
#define P_BONE_MAP           0x498u
#define P_CHANNEL_COUNT      0x4A4u
#define P_BODY_CHANNEL_ID    0x4B4u
#define P_PITCH_CHANNEL_ID   (P_BODY_CHANNEL_ID + 320u)
#define P_PITCH_CHANNEL_WEIGHT (P_PITCH_CHANNEL_ID + 68u)
#define BOW_PITCH_CHANNEL_UP   0x0566u  /* Bow bank 5, slots 102 and 103. */
#define BOW_PITCH_CHANNEL_DOWN 0x0567u
#define P_BODY_CACHE         0x5E0u
#define BONE_CACHE_STRIDE    52u
#define TRACK_CACHE_BYTES    16u
#define BONE_CACHE_FLAGS     48u

typedef struct {
    u32 encoding;        /* LMT track bytes: codec, usage, joint, bone. */
    float weight;
    u32 data_bytes, data;
    float value[4];
    u32 bounds;
} PoseTrack;

typedef struct {
    u32 cache, saved[4], flags;
    PoseTrack track;
} PosePatch;

static u32 (*g_orig_pose_blend)(u32);
static u32 (*g_orig_pose_simple)(u32);

typedef struct { float value[4]; } Rotation;
typedef Rotation (*SampleRotation)(u32 *, float) __attribute__((pcs("aapcs-vfp")));
static u32 (*g_motion_record)(u32, unsigned);
static SampleRotation g_sample_rotation;
typedef struct {
    u32 address, encoding, size, data, bounds;
} PoseTrackRef;

static PoseTrackRef g_aim_tracks[AIM_IDLE_CLIP + 1u][AIM_BONE_LIMIT];
static PoseTrackRef g_aim_root[AIM_IDLE_CLIP + 1u];

#if BOWAC_SLIDE
static int slide_exit_pose(u32 player);
static u32 render_slide_pose(u32 player, u32 (*original)(u32));
#endif

static float rotation_length2(const float q[4])
{
    return q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3];
}

static void normalize_rotation(float q[4])
{
    float len = square_root(rotation_length2(q));
    for (unsigned i = 0; i < 4; ++i) q[i] /= len;
}

#if BOWAC_SLIDE
static inline int read_body_cache_storage(u32 player, u32 *map, u32 *cache, u32 *bones)
{
#else
static int read_body_cache(u32 player, u32 *map, u32 *cache, u32 *bones)
{
    if (!rd32(player + P_CHANNEL_COUNT) || rd16(player + P_BODY_CHANNEL_ID) == 0xFFFFu) return 0;
#endif
    *bones = rd32(player + P_BONE_COUNT);
    *map = rd32(player + P_BONE_MAP);
    *cache = rd32(player + P_BODY_CACHE);
    return *bones && *bones <= 256u && mem_ok(*map, 20u, MEM_READ) &&
           mem_ok(*cache, *bones * BONE_CACHE_STRIDE, MEM_READ | MEM_WRITE);
}

#if BOWAC_SLIDE
static int read_body_cache(u32 player, u32 *map, u32 *cache, u32 *bones)
{
    if (!rd32(player + P_CHANNEL_COUNT) || rd16(player + P_BODY_CHANNEL_ID) == 0xFFFFu) return 0;
    return read_body_cache_storage(player, map, cache, bones);
}
#endif

static void replace_pose_cache(PosePatch *p, u32 base, unsigned bone, unsigned usage)
{
    p->cache = base + usage * TRACK_CACHE_BYTES;
    for (unsigned i = 0; i < 4; ++i) p->saved[i] = rd32(p->cache + i * 4u);
    p->flags = rd32(base + BONE_CACHE_FLAGS);
    p->track.encoding = (usage ? 1u : 2u) | (usage << 8) | (bone << 24);
    p->track.weight = 1.0f;
    p->track.data_bytes = p->track.data = p->track.bounds = 0;
    wr32(p->cache, (u32)&p->track);
    wr32(p->cache + 4, 0);
    wr32(p->cache + 8, 0);
    wr32(p->cache + 12, 0x3F800000u);
    wr32(base + BONE_CACHE_FLAGS, p->flags | (0x11u << usage));
}

static void restore_pose_cache(PosePatch *patches, unsigned count)
{
    /* One bone can have a rotation and translation override. Reverse order
     * restores its shared native flags as well as both individual caches. */
    while (count) {
        PosePatch *p = &patches[--count];
        u32 usage = (p->track.encoding >> 8) & 0xFFu;
        for (unsigned i = 0; i < 4; ++i) wr32(p->cache + i * 4u, p->saved[i]);
        wr32(p->cache - usage * TRACK_CACHE_BYTES + BONE_CACHE_FLAGS, p->flags);
    }
}

static int pose_bank_readable(u32 bank, unsigned last_slot)
{
    if (!g_motion_record || !mem_ok(bank, 104u, MEM_READ)) return 0;
    u32 list = rd32(bank + 100u);
    return mem_ok(list, 8u + (last_slot + 1u) * 4u, MEM_READ) &&
           rd32(list) == 0x00544D4Cu && rd16(list + 4u) == 67u &&
           rd16(list + 6u) > last_slot;
}

/* The bank address can be reused. Re-resolve the current clip and compare its
 * selected descriptors before trusting the saved track addresses. */
static int pose_track_matches(const PoseTrackRef *saved, u32 tracks, unsigned count)
{
    u32 track = saved->address;
    return track >= tracks && track - tracks < count * sizeof(PoseTrack) &&
           (track - tracks) % sizeof(PoseTrack) == 0 &&
           rd32(track) == saved->encoding && rd32(track + 8u) == saved->size &&
           rd32(track + 12u) == saved->data && rd32(track + 32u) == saved->bounds;
}

static int save_pose_track(PoseTrackRef *saved, u32 track)
{
    PoseTrackRef ref = {track, rd32(track), rd32(track + 8u),
                        rd32(track + 12u), rd32(track + 32u)};
    unsigned codec = ref.encoding & 0xFFu;
    if (!codec || codec > 15u) return 0;
    if (codec > 2u && (!ref.size || !mem_ok(ref.data, ref.size, MEM_READ) ||
                       (codec != 6u && !mem_ok(ref.bounds, 32u, MEM_READ))))
        return 0;
    *saved = ref;
    return 1;
}

static int load_aim_tracks(u32 bank)
{
    if (!pose_bank_readable(bank, 103u)) return 0;

    for (unsigned clip = 0; clip <= AIM_IDLE_CLIP; ++clip) {
        unsigned slot = clip == AIM_IDLE_CLIP ? 1u : 101u + clip;
        u32 record = g_motion_record(bank, slot);
        if (!mem_ok(record, 16u, MEM_READ) || rd32(record + 8u) != (slot == 1u ? 201u : 121u)) return 0;
        u32 tracks = rd32(record), count = rd32(record + 4u);
        if (count < 20u || count > 64u || !mem_ok(tracks, count * sizeof(PoseTrack), MEM_READ)) return 0;
        int current = pose_track_matches(&g_aim_root[clip], tracks, count);
        for (unsigned bone = 0; current && bone < AIM_BONE_LIMIT; ++bone)
            if (AIM_ROTATION_MASK & (1u << bone))
                current = pose_track_matches(&g_aim_tracks[clip][bone], tracks, count);
        if (current) continue;

        unsigned found = 0;
        PoseTrackRef root = {0};
        g_aim_root[clip].address = 0;
        for (unsigned i = 0; i < count; ++i) {
            u32 track = tracks + i * sizeof(PoseTrack), encoding = rd32(track);
            u32 bone = encoding >> 24, codec = encoding & 0xFFu;
            u32 usage = (encoding >> 8) & 0xFFu;
            int root_translation = bone == AIM_ROOT_TRACK && usage == 1;
            if (bone >= AIM_BONE_LIMIT || !(AIM_ROTATION_MASK & (1u << bone)) ||
                    (encoding & 0x00FF0000u) || (usage && !root_translation)) continue;
            if (root_translation ? codec != 5u : codec < 2u) return 0;
            PoseTrackRef *saved = root_translation ? &root : &g_aim_tracks[clip][bone];
            if (!save_pose_track(saved, track)) return 0;
            if (!root_translation) found |= 1u << bone;
        }
        if (found != AIM_ROTATION_MASK || !root.address) return 0;
        g_aim_root[clip] = root;
    }
    return 1;
}

static Rotation sample_aim_track(u32 track, float frame)
{
    u32 sampler[4] = {track, 0, rd32(track + 12u), rd32(track + 4u)};
    return g_sample_rotation(sampler, frame);
}


static void mix_rotation(Rotation *from, Rotation to, float amount)
{
    float dot = 0.0f;
    for (unsigned i = 0; i < 4; ++i) dot += from->value[i] * to.value[i];
    float sign = dot < 0.0f ? -1.0f : 1.0f;
    for (unsigned i = 0; i < 4; ++i)
        from->value[i] += (sign * to.value[i] - from->value[i]) * amount;
}

static u32 render_aim_pose(u32 player, u32 (*original)(u32))
{
    u32 map, cache, bones;
    if (!g_sample_rotation || !read_body_cache(player, &map, &cache, &bones) ||
            !load_aim_tracks(rd32(player + P_BOW_MOTION_BANK)))
        return original(player);

    float pitch = 0.0f;
    u32 saved_pitch = rd32(player + P_AIM_PITCH_MIRROR);
    g_seed_aim_pitch(player, g_aim.pitch, &pitch);
    wr32(player + P_AIM_PITCH_MIRROR, saved_pitch);
    unsigned clip = pitch < 0.0f ? 2u : 1u;
    float blend = (pitch < 0.0f ? -pitch : pitch) * 0.01f;
    if (!(blend >= 0.0f && blend <= 1.0001f)) blend = 0.0f;
    float progress = g_aim.pose_ticks / BOW_POSE_TICKS;
    float idle = 1.0f - progress * progress * (3.0f - 2.0f * progress);

    u8 root = rd8(map + AIM_ROOT_TRACK);
    if (root == 0xFFu || root >= bones) return original(player);

    /* Blend directly between the rooted ready and correctly pitched aim
     * poses. Rotation and translation always use the same progress. */
    Rotation position = sample_aim_track(g_aim_root[0].address, 0.0f);
    if (blend > 0.0f) {
        Rotation target = sample_aim_track(g_aim_root[clip].address, 0.0f);
        for (unsigned i = 0; i < 3; ++i)
            position.value[i] += (target.value[i] - position.value[i]) * blend;
    }

    if (idle > 0.0f) {
        Rotation stand = sample_aim_track(g_aim_root[AIM_IDLE_CLIP].address, g_aim.idle_pose_frame);
        for (unsigned i = 0; i < 3; ++i)
            position.value[i] += (stand.value[i] - position.value[i]) * idle;
    }

    PosePatch patches[AIM_BONE_LIMIT + 1u];
    for (unsigned i = 0; i < 3; ++i) {
        if (!(position.value[i] > -400.0f && position.value[i] < 400.0f))
            return original(player);
        patches[0].track.value[i] = position.value[i];
    }
    patches[0].track.value[3] = 0.0f;
    replace_pose_cache(&patches[0], cache + root * BONE_CACHE_STRIDE, AIM_ROOT_TRACK, 1);
    unsigned count = 1;
    for (unsigned joint = 0; joint < AIM_BONE_LIMIT; ++joint) {
        if (!(AIM_ROTATION_MASK & (1u << joint))) continue;
        u8 bone = rd8(map + joint);
        if (bone == 0xFFu || bone >= bones) continue;
        Rotation a = sample_aim_track(g_aim_tracks[0][joint].address, 0.0f);
        if (blend > 0.0f) mix_rotation(&a, sample_aim_track(g_aim_tracks[clip][joint].address, 0.0f), blend);
        if (idle > 0.0f)
            mix_rotation(&a, sample_aim_track(g_aim_tracks[AIM_IDLE_CLIP][joint].address, g_aim.idle_pose_frame), idle);
        float length2 = rotation_length2(a.value);
        if (!(length2 > 0.5f && length2 < 1.5f)) continue;
        normalize_rotation(a.value);
        PosePatch *patch = &patches[count++];
        for (unsigned i = 0; i < 4; ++i) patch->track.value[i] = a.value[i];
        replace_pose_cache(patch, cache + bone * BONE_CACHE_STRIDE, joint, 0);
    }
    /* The native bow raise can also install its own pitch overlay. The
     * patched body already contains that pitch, including the transition. */
    u16 overlay = rd16(player + P_PITCH_CHANNEL_ID);
    int duplicate_pitch = rd32(player + P_CHANNEL_COUNT) > 1 &&
        (overlay == BOW_PITCH_CHANNEL_UP || overlay == BOW_PITCH_CHANNEL_DOWN);
    u32 pitch_weight = 0;
    if (duplicate_pitch) {
        pitch_weight = rd32(player + P_PITCH_CHANNEL_WEIGHT);
        wr32(player + P_PITCH_CHANNEL_WEIGHT, 0);
    }
    u32 result = original(player);
    if (duplicate_pitch) wr32(player + P_PITCH_CHANNEL_WEIGHT, pitch_weight);
    restore_pose_cache(patches, count);
    return result;
}

static u32 render_bow_pose(u32 player, u32 (*original)(u32))
{
    if (!bow_aim_active(player) &&
            !(g_aim_enabled && g_aim.lowering && player == g_aim.player && rd8(player + P_DRAWN)))
        return original(player);
#if BOWAC_SLIDE
    if (slide_exit_pose(player)) return render_slide_pose(player, original);
#endif
    if (!bow_moving(player) && bow_standing_pose(player))
        return render_aim_pose(player, original);
#if BOWAC_SLIDE
    return render_slide_pose(player, original);
#else
    return original(player);
#endif
}

static u32 detour_pose_blend(u32 player) { return render_bow_pose(player, g_orig_pose_blend); }
static u32 detour_pose_simple(u32 player) { return render_bow_pose(player, g_orig_pose_simple); }

static void install_bow_pose(void)
{
    if (!g_orig_bow_input) return;
    const u32 record = g_text + OFF_MOTION_RECORD, sampler = g_text + OFF_SAMPLE_ROTATION;
    if (mem_ok(record, 8, MEM_READ | MEM_EXEC) && mem_ok(sampler, 8, MEM_READ | MEM_EXEC) &&
            rd32(record) == 0xE5902064u && rd32(record + 4) == 0xE3A00000u &&
            rd32(sampler) == 0xE92D47F0u && rd32(sampler + 4) == 0xED2D8B02u) {
        g_motion_record = (void *)record;
        g_sample_rotation = (SampleRotation)sampler;
    } else {
        forge_log(3, "[bowac] 原版举弓姿势入口校验失败");
    }
    g_orig_pose_blend = install("原版举弓姿势混合", OFF_POSE_BLEND, 0xE92D4FF0u, 0xE28DB01Cu, detour_pose_blend);
    g_orig_pose_simple = install("原版举弓姿势取样", OFF_POSE_SIMPLE, 0xE92D4FF0u, 0xE28DB01Cu, detour_pose_simple);
}

