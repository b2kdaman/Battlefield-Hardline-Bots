// Route distances and speeds are in metres and m/s. See tools/test_bot_motion.c.
static float drive_bend_limit(const float *pos, const float *path, int n,
                              float speed, float vmax, float *bend, float *bendAt)
{
    // Begin looking far enough ahead to brake from cruising speed at 2.5 m/s^2.
    // Allow for a speed sample (300 ms) before the next steering correction.
    const float margin = 3.f + .3f * speed;
    const float look = margin + vmax * vmax / 5.f;
    float along = 0, heading = 0, sweep = 0, entry = 0, limit = vmax;
    const float *prev = pos;
    *bend = *bendAt = 0;
    for (int k = 0; k < n && along < look; ++k) {
        const float *p = path + 3*k;
        float dx = p[0] - prev[0], dz = p[2] - prev[2];
        float length = hypotf(dx, dz);
        if (length < .2f) continue;  // duplicated route point has no bearing
        float next = atan2f(dx, dz);
        if (along > 0) {
            float delta = wrap_pi(next - heading);
            // A drawn hairpin may consist entirely of small bends. Combine
            // nearby changes in one direction, but keep S-turns separate.
            if (along - entry > 10.f || sweep * delta < 0) sweep = 0;
            if (sweep == 0) entry = along;
            sweep += delta;
            float turn = fabsf(sweep);
            float corner = turn > 1.9f ? 3.f : turn > 1.f ? 4.5f : turn > .5f ? 8.f : vmax;
            float allowed = sqrtf(corner * corner + 5.f * fmaxf(0, entry - margin));
            if (allowed < limit) {
                limit = allowed;
                *bend = turn;
                *bendAt = entry;
            }
        }
        heading = next;
        along += length;
        prev = p;
    }
    return limit;
}

#define DRIVE_QUEUE_REACH 38.f

// Reserve a stopped gap and a reaction interval. Only motion away from
// us counts: a vehicle crossing the road cannot lend us its full speed.
static float drive_follow_limit(float gap, float speed, float lead)
{
    float room = gap - 9.f - .3f * speed;
    // Ease off even behind a matching-speed leader if the gap is shrinking.
    if (room <= 0) return fmaxf(0, lead + room * .7f);
    return fminf(lead + room * .7f, sqrtf(lead * lead + 8.f * room));
}
