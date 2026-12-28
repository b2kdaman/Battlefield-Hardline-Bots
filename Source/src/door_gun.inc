// A transport can turn while the gun is stuck. Track lack of progress toward
// a target, even when the barrel's world heading keeps changing with the hull.
typedef struct DoorTrack {
    void *target;
    float error;
    ULONGLONG since;
    struct { float bearing; ULONGLONG until; } blocked[4];
    unsigned next;
} DoorTrack;

static int door_stalled(DoorTrack *d,void *target,float yawError,float pitchError,
                        float bearing,ULONGLONG t)
{
    float error=fmaxf(fabsf(yawError),fabsf(pitchError));
    if (target!=d->target || error<.35f || error<d->error-.09f || !d->since) {
        d->target=target; d->error=error; d->since=t;
        return 0;
    }
    if (t-d->since<950) return 0;
    // Skip this narrow direction briefly, including other occupants of the same vehicle.
    unsigned k=d->next++%4;
    d->blocked[k].bearing=bearing;
    d->blocked[k].until=t+2200;
    d->target=NULL; d->since=0;
    return 1;
}

static float door_cost(const DoorTrack *d,float bearing,float yawError,float pitchError,ULONGLONG t)
{
    for (int k=0;k<4;k++)
        if (t<d->blocked[k].until && fabsf(wrap_pi(bearing-d->blocked[k].bearing))<.18f)
            return 10000;
    // Prioritize what this gun can cover, with a particularly high cost for
    // traversing across the cabin. Keep distant, aligned enemies in range.
    return 65*fabsf(yawError)+45*fabsf(pitchError)+(fabsf(yawError)>1.65f ? 60 : 0);
}
