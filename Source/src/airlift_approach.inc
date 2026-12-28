static int transport_approach(int i, void *v, int team, int flag, const float *p,
                              float vx, float vy, float vz, ULONGLONG t)
{
    AirDrop *d = &g_drop[i];
    if (d->vehicle != v || d->flag != flag || d->team != team) {
        memset(d, 0, sizeof *d); d->vehicle = v; d->flag = flag; d->team = team;
    }
    if (flag < 0 || flag >= g_cpCount || !g_fi[flag].ok || g_fi[flag].owner == team) {
        memset(d,0,sizeof *d); return 0;
    }
    d->velocity[0]=vx; d->velocity[1]=vy; d->velocity[2]=vz;
    if (d->active && !drop_motion_ok(d,p,vx,vy,vz)) d->releaseAt=d->stableAt=d->unsafeAt=0;
    if (t < d->scanAt) return d->active;
    d->scanAt = t + 220; d->releaseAt = 0;
    if (d->issued && t - d->issuedAt > 2000) {
        // Keep a shuttle over the checked patch while the remaining troops deploy.
        d->issued = 0;
        if (high_flag(flag) || troop_transport(vehicle_name(v))) d->stableAt=0;
        else { d->active = 0; d->retryAt = t + 18000; }
    }
    int deploySeat = -1;
    if (t < d->retryAt || dist2d(p, g_fi[flag].pos) > (d->active ? 200 : 140) ||
        !drop_manifest(v, team, t, high_flag(flag), &deploySeat)) {
        d->active=d->cursor=d->issued=0; d->unsafeAt=d->stableAt=0;
        return 0;
    }
    if (!d->issued) d->seat = deploySeat;
    if (!d->active) {
        int status=drop_search(d,&g_fi[flag],p,vx,vz,t);
        if (status<=0) {
            if (status<0) { d->retryAt=t+6000; d->retries=0; }
            return 0;
        }
        d->retryAt = 0; d->active = 1; d->started = t; d->stableAt = 0;
        H->log("airlift: %s approaching flag %d at %.0f %.0f %.0f", vehicle_name(v), flag, d->aim[0], d->aim[1], d->aim[2]);
    }
    if (t - d->started > 55000) { d->active = 0; d->retryAt = t + 18000; return 0; }
    if (!drop_motion_ok(d,p,vx,vy,vz)) { d->stableAt=d->unsafeAt=0; return 1; }
    if (!drop_release_safe(d,p,vx,vy,vz)) { drop_obstructed(d,t); return d->active; }
    d->unsafeAt=0;
    if (!d->stableAt) d->stableAt = t;
    if (t-d->stableAt>=450) {
        if (!d->issued) d->issuedAt=t;
        d->releaseAt=t; d->issued=1;
    }
    return 1;
}
