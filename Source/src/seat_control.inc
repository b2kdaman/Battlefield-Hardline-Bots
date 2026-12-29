// Passenger aim limits are local to a rider. Different windows can all
// report entry zero, so a single learned arc would block the wrong side.
typedef struct SeatTrack {
    ULONGLONG sampleAt;
    float heading, pitch, error;
} SeatTrack;

static int seat_stalled(SeatTrack *s, ULONGLONG t, float heading, float pitch,
                        float yawError, float pitchError, int aligned)
{
    float y=fabsf(yawError), p=fabsf(pitchError), error=fmaxf(y,p);
    if (aligned || error<.025f) { s->sampleAt=0; return 0; }
    if (!s->sampleAt || error<s->error-.025f) {
        s->sampleAt=t; s->heading=heading; s->pitch=pitch; s->error=error;
        return 0;
    }
    int still=y>=p ? fabsf(wrap_pi(heading-s->heading))<.025f : fabsf(pitch-s->pitch)<.02f;
    return t-s->sampleAt >= (still ? 500 : 1400);
}

static float seat_score(float distance, float turn, int holding)
{
    return distance+14*fabsf(wrap_pi(turn))-(holding?10:0);
}

static int seat_aligned(float d, float yaw, float pitch, int vehicle, int pitchKnown, float elevation)
{
    float width=vehicle?1.25f:.44f, height=vehicle?.92f:.58f;
    if (!pitchKnown) pitch=elevation; // Assume level only for near-level shots.
    return fabsf(yaw)<fminf(.16f,atanf(width/d)) && fabsf(pitch)<fminf(.18f,atanf(height/d));
}

static int seat_burst(ULONGLONG elapsed, unsigned reaction, unsigned burst, unsigned pause)
{
    if (elapsed<reaction || !burst) return 0;
    return (elapsed-reaction)%(burst+pause)<burst;
}

// Test from the rider first. Only retry a contact within arm's reach
// (e.g. own window), checking back from the target to the window.
static int seat_clear(NavRayFn ray, const float *eye, const float *q, int vehicle)
{
    float hit[3],d2=0;
    for (int a=0;a<3;a++) d2+=(eye[a]-q[a])*(eye[a]-q[a]);
    if (!isfinite(d2) || d2<4) return 0;
    if (!ray(eye,q,hit,NULL)) return 1;
    float from=0,to=0;
    for (int a=0;a<3;a++) {
        from+=(eye[a]-hit[a])*(eye[a]-hit[a]);
        to+=(q[a]-hit[a])*(q[a]-hit[a]);
    }
    if (to<=fminf(vehicle?4.f:.25f,.09f*d2)) return 1;
    if (from>.64f) return 0;
    if (!ray(q,eye,hit,NULL)) return 1;
    float back=0;
    for (int a=0;a<3;a++) back+=(eye[a]-hit[a])*(eye[a]-hit[a]);
    return back<=.64f;
}
