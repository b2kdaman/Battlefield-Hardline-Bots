static int share_foot_route(const Bot *b,const Bot *other,int slot)
{
    return other!=b && other->alive && !other->inVehicle && other->wp<other->npts &&
        other->player && other->player==H->bots[slot] && b->player &&
        FIELD(other->player,OFF_PLAYER_TEAM,int)==FIELD(b->player,OFF_PLAYER_TEAM,int) &&
        fabsf(other->target[1]-b->target[1])<=1.5f;
}

// Keep physics probes bounded even when a spawn wave shares the same route.
static int copy_teammate_route(Bot *b, const float *pos, int stopgap)
{
    enum { MAX_JOINS = 3 };
    struct Join { const Bot *bot; int waypoint; float distance; } best[MAX_JOINS];
    int count = 0;
    const float radius = stopgap ? 25.f : 6.f;
    for (int i = 0; i < H->botCount; ++i) {
        const Bot *mate = &g_bot[i];
        if (!share_foot_route(b, mate, i) || (mate->route < 0 && mate->lroute < 0)) continue;
        if (mate->npts < (stopgap ? 2 : 3) || mate->npts > BRAIN_PATH_MAX || mate->wp < 0) continue;
        if (!stopgap && mate->targetFlag != b->targetFlag) continue;
        if (dist2d(mate->target, b->target) > (stopgap ? 8.f : 4.f)) continue;

        int end = mate->npts;
        if (!stopgap && end > mate->wp + 8) end = mate->wp + 8;
        for (int k = mate->wp > 0 ? mate->wp - 1 : 0; k < end; ++k) {
            const float *q = mate->path + 3*k;
            float d = dist2d(pos, q);
            if (!(d < radius && fabsf(q[1] - pos[1]) < (stopgap ? 2.5f : 2.f))) continue;
            if (count == MAX_JOINS && d >= best[count-1].distance) continue;
            // Several teammates often offer the exact same blocked doorway.
            int j = 0;
            for (; j < count; ++j) {
                const float *other = best[j].bot->path + 3*best[j].waypoint;
                if (dist2d(other, q) < .4f && fabsf(other[1] - q[1]) < .4f) break;
            }
            if (j < count && best[j].distance <= d) continue;
            if (j == count && count < MAX_JOINS) ++count;
            if (j == MAX_JOINS) --j;
            while (j > 0 && best[j-1].distance > d) {
                best[j] = best[j-1];
                --j;
            }
            best[j] = (struct Join){mate, k, d};
        }
    }

    for (int j = 0; j < count; ++j) {
        const Bot *mate = best[j].bot;
        int k = best[j].waypoint;
        const float *join = mate->path + 3*k;
        if (!foot_connector(pos, join)) continue;
        int n = mate->npts - k;
        memcpy(b->path, join, n * 3 * sizeof(float));
        b->route = mate->route;
        b->lroute = mate->lroute;
        return n;
    }
    return 0;
}
