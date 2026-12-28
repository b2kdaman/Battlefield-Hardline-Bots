// This sample is valid only within brain_tick. It is used for candidate
// selection and flag counts. Final sight checks still query the live soldier.
typedef struct FramePlayer { void *pl; int team; float pos[3]; } FramePlayer;
typedef struct FrameWork {
    FramePlayer players[128];
    int n, scans, urgent, skipped, thought, pressure, backlog;
    unsigned tick;
    double budget;
    unsigned char searched[64];
} FrameWork;
static FrameWork work;

static void frame_start(unsigned frame,int pressure)
{
    work.tick=frame;
    work.pressure=pressure;
    work.n=work.scans=work.urgent=work.skipped=work.thought=work.backlog=0;
    work.budget=0;
    memset(work.searched,0,sizeof work.searched);
    for (int j=0;j<g_playerCount && work.n<128;j++) {
        void *pl=g_players[j];
        if (!pl) continue;
        int team=FIELD(pl,OFF_PLAYER_TEAM,int);
        if (team!=1 && team!=2) continue;
        void *s=bot_soldier(pl);
        if (!s) continue;
        const float *p=soldier_pos(s);
        if (!isfinite(p[0]) || !isfinite(p[1]) || !isfinite(p[2])) continue;
        FramePlayer *a=work.players+work.n++;
        a->pl=pl; a->team=team;
        memcpy(a->pos,p,12);
    }
}

static void flag_population(const float *p,int *counts)
{
    for (int j=0;j<work.n;j++) {
        const FramePlayer *a=work.players+j;
        float x=a->pos[0]-p[0],z=a->pos[2]-p[2];
        if (fabsf(a->pos[1]-p[1])<=9 && x*x+z*z<=45*45) counts[a->team]++;
    }
}

static int frame_think(int i,int seated,int urgent)
{
    if (work.pressure && !seated && !urgent && ((i+work.tick)&1)) {
        work.skipped++; return 0;
    }
    work.thought++; return 1;
}

// Every sixth tick is also a scheduled think tick for this slot. Reserve
// four extra searches per frame for new damage, without consuming those slots.
static int frame_search(int i,int urgent)
{
    if (work.searched[i]) return 0;
    if (work.pressure && work.tick%6!=(unsigned)i%6) {
        if (!urgent || work.urgent>=4) return 0;
        work.urgent++;
    }
    work.searched[i]=1; work.scans++;
    return 1;
}

static double path_slice(int count,int pending)
{
    if (work.pressure) return pending>12?3.5:pending>4?2.5:1.5;
    if (count>40) return pending>12?6.0:pending>4?4.0:2.5;
    return pending>4?6.0:4.0;
}
