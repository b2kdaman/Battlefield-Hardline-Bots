// A level transition may leave a ray caster but no ground. Do not
// replace a good cached grid with a scan of an empty world.
static int grid_has_routes(const NavGrid *g)
{
    if (!g || g->phase!=2 || !g->flags || !g->edges) return 0;
    size_t count=(size_t)g->w*g->h*NAV_LAYERS;
    int found=0;
    for (size_t k=0;k<count;k++)
        if ((g->flags[k]&NAV_WALKABLE) && g->edges[k] && ++found>=16) return 1;
    return 0;
}

static int grid_build_budget(int human, int pressure)
{
    if (pressure) return 3;
    return human ? 4 : 10;
}

// Track progress in world space, even when a planner replaces a waypoint
// or a bot alternates between waiting and pushing against geometry.
typedef struct RouteProgress {
    float origin[3];
    ULONGLONG since, last;
} RouteProgress;
static int local_stall(RouteProgress *p,const float *pos,ULONGLONG now,int slot)
{
    if (!p->last || now-p->last>1800 || dist2d(pos,p->origin)>2.35f ||
        fabsf(pos[1]-p->origin[1])>1.1f) {
        memcpy(p->origin,pos,12); p->since=now;
    }
    p->last=now;
    if (now-p->since<4200+(unsigned)(slot%9)*110) return 0;
    p->since=now;
    return 1;
}

// Keep the first failed approach out of the next couple of attempts.
static float exit_score(float angle,float distance,float elevation,float prior,int repeated)
{
    float score=distance+1.35f*cosf(angle)-fabsf(elevation);
    if (repeated && cosf(prior)>.55f) score-=4;
    return score;
}
