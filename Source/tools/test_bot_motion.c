// Standalone offline checks. Build from Source in an x64 developer prompt:
// cl /nologo /O2 /Gy /Isrc tools\test_bot_motion.c /link /OPT:REF
#include "nav.c"
#include <assert.h>

static float wrap_pi(float a) { return atan2f(sinf(a), cosf(a)); }
#include "drive_speed.inc"

static void test_speed(void)
{
    const float pos[] = {0,0,0};
    const float straight[] = {0,0,2, 0,0,2, 0,0,50};
    const float right[] = {0,0,45, 30,0,45};
    const float nearTurn[] = {0,0,5, 0,0,5, 30,0,5};
    const float arc[] = {0,0,4, 1,0,6, 3,0,8, 5,0,9};
    const float snake[] = {0,0,4, 1,0,6, 1,0,8, 2,0,10};
    float bend, at;
    assert(drive_bend_limit(pos,straight,3,16,16,&bend,&at) == 16 && bend == 0);
    float farLimit = drive_bend_limit(pos,right,2,16,16,&bend,&at);
    assert(farLimit < 16 && farLimit > 12 && bend > 1.5f && at == 45);
    assert(drive_bend_limit(pos,nearTurn,3,16,16,&bend,&at) == 4.5f);
    assert(drive_bend_limit(pos,arc,4,16,16,&bend,&at) == 4.5f && at == 4);
    assert(drive_bend_limit(pos,snake,4,16,16,&bend,&at) == 16);
    assert(drive_follow_limit(9,10,0) == 0);
    assert(drive_follow_limit(12,16,16) < 16);
    assert(drive_follow_limit(30,16,0) < 16);
    assert(drive_follow_limit(25,16,8) > drive_follow_limit(25,16,0));
    assert(drive_follow_limit(25,16,0) < drive_follow_limit(25,5,0));
}

// Stand in for the server player table and collision queries.
#define BRAIN_PATH_MAX 8
typedef struct {
    int *player;
    int alive, inVehicle, wp, npts, targetFlag, route, lroute;
    float target[3], path[BRAIN_PATH_MAX*3];
} Bot;
static Bot g_bot[6];
static struct { int botCount; int *bots[6]; } host, *H = &host;
#define FIELD(player,off,type) (*(player))
static float dist2d(const float *a, const float *b) { return hypotf(a[0]-b[0],a[2]-b[2]); }
static int probes;
static float clearFrom;
static int foot_connector(const float *pos, const float *join)
{
    ++probes;
    return join[0]-pos[0] >= clearFrom;
}
#include "team_route.inc"

static void test_sharing(void)
{
    int team[] = {1,1,1,1,2,1};
    float pos[] = {0,0,0};
    H->botCount = 6;
    for (int i=0; i<6; ++i) {
        Bot *b = g_bot+i;
        b->player = H->bots[i] = team+i;
        b->alive = 1;
        b->route = i;
        b->lroute = -1;
        b->npts = 3;
        b->path[0] = 1; b->path[3] = 20; b->path[6] = 30;
    }
    Bot *b = g_bot;
    b->npts = 0;
    g_bot[3].path[3] = 3; // second join after a doorway shared by three bots
    g_bot[4].path[0] = 2; // enemy
    g_bot[5].path[0] = 2; g_bot[5].target[1] = 4; // other floor
    clearFrom = 2;
    assert(copy_teammate_route(b,pos,0) == 2);
    assert(probes == 2 && b->route == 3 && b->path[0] == 3 && b->path[3] == 30);
    g_bot[1].path[3] = 4; g_bot[2].path[3] = 5;
    probes = 0; clearFrom = 5;
    assert(!copy_teammate_route(b,pos,0) && probes == 3);
    assert(b->route == 3 && b->path[0] == 3);
    g_bot[1].inVehicle = 1;
    g_bot[2].route = -1;
    g_bot[3].path[0] = 10; g_bot[3].path[3] = 12;
    assert(!copy_teammate_route(b,pos,0));
    assert(copy_teammate_route(b,pos,1) == 3 && b->path[0] == 10);
}

static void check_detour(NavGrid *g, int owner)
{
    float out[32*3];
    nav_set_path_owner(owner);
    int n = nav_find_path(g,NULL,0,0,2,8,0,2,out,32);
    if (owner >= 0) {
        assert(n == 0);
        for (int i=0; i<100 && nav_pending_paths(); ++i) nav_process_paths(5);
        assert(!nav_pending_paths());
        n = nav_find_path(g,NULL,0,0,2,8,0,2,out,32);
    }
    assert(n >= 2 && out[3*n-3] == 8 && out[3*n-1] == 2);
    int detour = 0;
    for (int i=0; i<n; ++i) if (out[i*3+2] != 2) detour = 1;
    assert(detour);
    nav_cancel_paths();
    nav_set_path_owner(-1);
}

static void test_navigation(void)
{
    NavGrid g = {0};
    g.w = 5; g.h = 3; g.cell = 2; g.serial = 66;
    float height[15*L] = {0};
    unsigned char flags[15*L] = {0}, edges[15*L] = {0}, fences[15*L] = {0}, mask[15*L] = {0};
    g.height = height; g.flags = flags; g.edges = edges; g.fences = fences;
    for (int i=0; i<15*L; i+=L) {
        flags[i] = NAV_WALKABLE; edges[i] = 0xff; mask[i] = 1;
    }
    nav_set_path_mask(mask);
    mask[L] = mask[5*L] = 0;
    // A narrow diagonal needs a physically open side, even when neither
    // side cell has enough room to centre an entire vehicle.
    assert(route_step(&g,0,1) == 6*L);
    edges[0] = 2;
    assert(route_step(&g,0,1) < 0 && !straight_walkable(&g,0,6*L));
    edges[0] = 3;
    mask[L] = 1;
    assert(route_step(&g,0,1) == 6*L);
    edges[0] = 0xff;
    mask[5*L] = 1;
    mask[7*L] = 0; // median on a straight road, no physics callback
    check_detour(&g,-1);
    check_detour(&g,1);
    mask[7*L] = 1;
    float jam[] = {1,0,0}, a[] = {0,0,0}, b[] = {2,0,0}, escape[] = {-1,0,0};
    nav_set_vehicle_avoid(jam,.75f);
    assert(vehicle_edge_in_jam(&g,0,L) && !nav_direct_route(&g,NULL,a,b));
    jam[1] = 6;
    nav_set_vehicle_avoid(jam,.75f);
    assert(!vehicle_edge_in_jam(&g,0,L));
    jam[1] = 0;
    nav_set_vehicle_avoid(jam,4);
    assert(nav_segment_clear(NULL,a,escape) && !nav_segment_clear(NULL,a,b));
    nav_set_vehicle_avoid(NULL,0);
    nav_set_path_mask(NULL);
    avoidFoot[7*L].grid = &g; avoidFoot[7*L].node = 7*L;
    avoidFoot[7*L].until = now_ms()+10000;
    check_detour(&g,-1);
    check_detour(&g,1);
    memset(avoidFoot,0,sizeof avoidFoot);
}

int main(void)
{
    test_speed();
    test_sharing();
    test_navigation();
    puts("Driver speed, team routes and sync/queued navigation tests passed");
    return 0;
}
