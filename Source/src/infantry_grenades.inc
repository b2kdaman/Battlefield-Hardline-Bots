// A bot throws a grenade (pseudo-player action 12, ThrowGrenade) at an enemy 12 - 35 m away who just ducked out of
// sight, holds a position, or clusters with visible enemies. Faces the spot first; one every 25 s per bot (the
// loadout decides whether it has any - nothing happens when it doesn't).
#define PP_ACT_GRENADE 12
static ULONGLONG g_nadeNext[MAX_BOTS], g_nadeUntil[MAX_BOTS];
static float g_nadeAt[MAX_BOTS][3];
static unsigned g_nades;
static int grenade_tick(int i, Bot *b, void *soldier)
{
    ULONGLONG t = now_ms();
    if (t >= g_nadeUntil[i]) return 0;
    const float *p = soldier_pos(soldier);
    b->turn = turn_input(soldier_yaw(soldier), atan2f(g_nadeAt[i][0] - p[0], g_nadeAt[i][2] - p[2]), 3.0f);
    b->fwd = b->strafe = 0;
    if (g_nadeUntil[i]-t<450) {
        int team=FIELD(b->player,OFF_PLAYER_TEAM,int);
        float angle=atan2f(g_nadeAt[i][0]-p[0],g_nadeAt[i][2]-p[2]);
        if (allies_near(team,g_nadeAt[i]) || !toss_clear(p,g_nadeAt[i])) {
            g_nadeUntil[i]=0; g_nadeNext[i]=t+2200; return 0;
        }
        if (fabsf(wrap_pi(angle-soldier_yaw(soldier)))<.32f) b->action=PP_ACT_GRENADE;
    }
    return 1;
}
static void grenade_consider(int i, Bot *b, Fight *f, void *soldier, int team, int visible)
{
    ULONGLONG t = now_ms();
    if (t<g_nadeNext[i] || !fresh_contact(f,t) || t<f->supportUntil ||
        (visible && t<f->grenadeCheck)) return;
    f->grenadeCheck=t+500;
    const float *p=soldier_pos(soldier),*q=f->threat;
    float d=dist2d(p,q);
    if (d<12 || d>35 || fabsf(q[1]-p[1])>6) return;
    int ducked=!visible && t-f->seenAt<3000;
    if (!ducked && !entrenched(f,t) && !(visible && seen_cluster(team,p,q))) return;
    if (allies_near(team,q) || !toss_clear(p,q)) return;
    for (int j=0;j<H->botCount;j++)
        if (j!=i && t<g_nadeUntil[j] && H->bots[j] && FIELD(H->bots[j],OFF_PLAYER_TEAM,int)==team &&
            dist2d(q,g_nadeAt[j])<9) return;
    g_nadeNext[i] = t + 25000 + (i * 977) % 5000;
    g_nadeUntil[i] = t + 1100;
    memcpy(g_nadeAt[i], q, 12);
    if (g_nades++ < 30) H->log("grenade: %s throws at %.0f m (%s)", (char *)b->player + OFF_PLAYER_NAME, d, ducked ? "it ducked into cover" : entrenched(f,t) ? "holding a position" : "enemies bunched up");
    (void)b;
}
