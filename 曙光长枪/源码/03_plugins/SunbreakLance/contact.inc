struct PartPose { float center[3], axis[3]; unsigned kind; };

// Rotate relative to the capsule's centerline, without inventing roll about it.
// Spheres and degenerate segments only supply translation.
static void follow_point(float out[4], const float point[4], const struct PartPose *old,
                         const struct PartPose *now)
{
    float a = 0, b = 0, dot = 0;
    for (unsigned i = 0; i < 3; ++i) {
        out[i] = point[i] - old->center[i];
        a += old->axis[i] * out[i];
        b += now->axis[i] * out[i];
        dot += old->axis[i] * now->axis[i];
    }
    float old_len = 0, now_len = 0;
    for (unsigned i = 0; i < 3; ++i) {
        old_len += old->axis[i] * old->axis[i];
        now_len += now->axis[i] * now->axis[i];
    }
    if (!old_len || !now_len) a = b = 0;
    float k = dot > -.9999f ? (a + b) / (1.f + dot) : 0.f;
    for (unsigned i = 0; i < 3; ++i)
        out[i] += now->center[i] + 2.f * a * now->axis[i] - k * (old->axis[i] + now->axis[i]);
    out[3] = point[3];
}
