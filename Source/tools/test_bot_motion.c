// Standalone offline checks. Build from Source in an x64 developer prompt:
// cl /nologo /O2 /Gy /Isrc tools\test_bot_motion.c /link /OPT:REF
#include "nav.c"
#include <assert.h>

static float wrap_pi(float a) { return atan2f(sinf(a), cosf(a)); }
#include "drive_speed.inc"
#include "ride_choice.inc"
#include "seat_control.inc"

static float windowBlock,streetBlock;
static int seat_ray(const float *from,const float *to,float *hit,float *normal)
{
    float x=from[0]<to[0]?windowBlock:streetBlock;
    if (x<0) return 0;
    hit[0]=x; hit[1]=hit[2]=0;
    return 1;
}
static void test_seat(void)
{
    float eye[3]={0}, enemy[3]={5,0,0};
    windowBlock=1.5f; streetBlock=-1;
    assert(!seat_clear(seat_ray,eye,enemy,0));
    windowBlock=.4f; streetBlock=1.5f;
    assert(!seat_clear(seat_ray,eye,enemy,0));
    streetBlock=.5f;
    assert(seat_clear(seat_ray,eye,enemy,0));
    windowBlock=4.f;
    assert(!seat_clear(seat_ray,eye,enemy,0));
    assert(seat_clear(seat_ray,eye,enemy,1));
    assert(!seat_aligned(5,.8f,0,0,1,0));
    assert(!seat_aligned(5,.01f,0,0,0,.42f));
    assert(seat_aligned(5,.05f,.02f,0,1,0));
    assert(!seat_aligned(40,.05f,.02f,0,1,0));
    assert(seat_score(15,.1f,0)<seat_score(10,1.5f,0));
    assert(seat_score(15,.1f,1)<seat_score(10,.1f,0));
    assert(!seat_burst(180,200,400,150) && seat_burst(201,200,400,150));
    assert(!seat_burst(600,200,400,150) && seat_burst(760,200,400,150));
    SeatTrack s={0};
    assert(!seat_stalled(&s,100,.2f,0,1.3f,0,0));
    assert(!seat_stalled(&s,580,.2f,0,1.3f,0,0));
    assert(seat_stalled(&s,601,.2f,0,1.3f,0,0));
    assert(!seat_stalled(&s,630,.3f,0,.8f,0,0));
    assert(!seat_stalled(&s,800,.4f,0,.01f,0,1) && !s.sampleAt);
    assert(!seat_stalled(&s,900,.3f,.1f,0,.5f,0));
    assert(seat_stalled(&s,1420,.4f,.1f,0,.5f,0));
}

static void test_ride(void)
{
    assert(veh_seat_guess("COUPE_LE")==2 && veh_seat_guess("COUPE_CR")==2);
    assert(veh_seat_guess("SUV_CR")==4 && veh_seat_guess("TRANSPORT_HELI_LE")==6);
    assert(pickup_ready(0,4000,0,0));
    assert(!pickup_ready(8,4000,0,0));
    assert(!pickup_ready(0,12000,2500,0));
    assert(!pickup_ready(0,12000,0,1));
    assert(!ride_worthwhile(60,5,55,0));
    assert(ride_radius(100)==50 && ride_radius(800)==155);
    assert(ride_worthwhile(480,135,390,0));
    assert(ride_worthwhile(500,65,560,0));
    assert(!ride_worthwhile(160,75,185,0));
    assert(!ride_worthwhile(500,45,500,1));
    assert(ride_cost(450,28,440,1,0)<ride_cost(450,21,440,0,0));
    assert(ride_cost(450,33,440,0,1)<ride_cost(450,26,440,0,0));
    assert(wait_can_step(500,6,1600,0));
    assert(!wait_can_step(500,6,1600,1));
    assert(!wait_can_step(35,6,3000,0));
    assert(!wait_can_step(180,25,2600,0));
}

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
    float lane[]={0,0,-20,0,0,2,0,0,35},offset[]={2,0,0},proj[3];
    assert(drive_bend_limit(offset,lane+3,2,15,16,&bend,&at)<10);
    const float *origin=drive_bend_origin(offset,lane+3,1,.1f,proj);
    assert(drive_bend_limit(origin,lane+3,2,15,16,&bend,&at)==16);
    assert(drive_bend_origin(offset,lane+3,1,.8f,proj)==offset);
    assert(drive_bend_origin(offset,lane,0,0,proj)==offset);
    lane[6]=25;lane[8]=2;
    assert(drive_bend_limit(origin,lane+3,2,15,16,&bend,&at)==4.5f);
    assert(drive_pedal(17.5f,16,1,0,0,0)==0);
    assert(drive_pedal(21.2f,20,1,0,0,0)==0);
    assert(drive_pedal(4.4f,3,1,0,1,0)==0);
    assert(drive_pedal(4.4f,3,1,1,0,0)<0);
    assert(drive_pedal(14,4,1,0,1,250)<0);
    assert(drive_pedal(0,0,1,1,0,0)==0);
    assert(drive_pedal(13,16,0,0,0,110)==1);
    assert(drive_pedal(15,16,0,0,0,110)==0);
    assert(drive_pedal(15,16,1,0,0,110)==1);
    assert(drive_pedal(19,16,1,0,0,0)<0 && drive_pedal(19,16,-1,0,0,100)==0);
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

// A partition between two cells with perfectly walkable floor on both
// sides. Its ends leave two exits. The normal can also model a ramp.
static float wallX=1.5f,wallZ=2,wallWidth=.85f,wallTop=3,wallBottom,wallSlope;
static int wall_ray(const float *a,const float *b,float *p,float *n)
{
    if(a[0]==b[0])return 0;
    float t=(wallX-a[0])/(b[0]-a[0]);
    if(t<0 || t>1)return 0;
    float y=a[1]+t*(b[1]-a[1]),z=a[2]+t*(b[2]-a[2]);
    if(y<wallBottom || y>wallTop || fabsf(z-wallZ)>wallWidth)return 0;
    if(p){p[0]=wallX;p[1]=y;p[2]=z;}
    if(n){n[0]=-1;n[1]=wallSlope;n[2]=0;}
    return 1;
}

// Model the 1.02 m descent across 1.2 m at the problematic landing on
// The Beat. The saved grid has endpoints, only physics can confirm steps.
static int landing_ray(const float *a,const float *b,float *p,float *n)
{
    if(a[0]!=b[0] || a[2]!=b[2])return wall_ray(a,b,p,n);
    float height=-.255f*floorf((1.2f-a[0])/.3f+.01f);
    if(a[1]<height || b[1]>height)return 0;
    if(p){p[0]=a[0];p[1]=height;p[2]=a[2];}
    if(n){n[0]=n[2]=0;n[1]=1;}
    return 1;
}

static void test_landing(void)
{
    NavGrid g={0};g.w=2;g.h=1;g.cell=2;g.z0=2;
    float height[2*L]={0};height[0]=-1.02f;height[L]=.33f;
    unsigned char flags[2*L]={0},edges[2*L]={0};
    flags[0]=flags[L]=NAV_WALKABLE;edges[0]=1;edges[L]=16;
    g.height=height;g.flags=flags;g.edges=edges;
    NavRequest q={0};q.grid=&g;q.source[0]=1.2f;q.source[2]=2;
    int start=nearest_node(&g,1.2f,0,2);
    assert(start==L);
    q.ray=wall_ray;assert(request_foot_start(&q,start)<0);
    q.ray=landing_ray;assert(request_foot_start(&q,start)==0);
}

static void test_wall(NavGrid *g)
{
    float a[]={0,0,2},b[]={2,0,2},hit[3];
    assert(nav_foot_wall(wall_ray,a,b,.27f,hit) && hit[0]==wallX && hit[1]==0);
    assert(nav_foot_wall(wall_ray,b,a,0,NULL));
    wallTop=1.5f;assert(!nav_foot_wall(wall_ray,a,b,.27f,NULL));
    wallTop=3;wallBottom=1;assert(!nav_foot_wall(wall_ray,a,b,.27f,NULL));
    wallBottom=0;wallSlope=.8f;assert(!nav_foot_wall(wall_ray,a,b,.27f,NULL));
    wallSlope=0;wallZ=3;
    assert(!nav_foot_wall(wall_ray,a,b,0,NULL));
    assert(nav_foot_wall(wall_ray,a,b,.27f,NULL));
    wallZ=2;
    float via[3];
    // A parallel line fits at an offset of .9 m, but a shoulder still
    // clips the partition during the turn back to the second cell.
    assert(request_door_point(wall_ray,a,b,0,via));
    assert(!request_door_point(wall_ray,a,b,1,via));
    wallTop=1.5f;
    assert(request_door_point(wall_ray,a,b,1,via));
    wallTop=3;
    NavRequest q={0};q.grid=g;q.ray=wall_ray;q.source[0]=1.1f;q.source[2]=2;
    int start=nearest_node(g,1.1f,0,2);
    assert(start==6*L && request_foot_start(&q,start)==5*L);
    // Replanning must leave this row even though the saved grid
    // thinks its straight links still work. No changes to shared edges.
    g->fences[5*L]=1; // saved breakable crossing parallel to the ordinary edge
    nav_walk_loop(3,g,hit);
    nav_set_path_owner(3);
    float path[96];
    assert(!nav_find_path(g,wall_ray,1.1f,0,2,8,0,2,path,32));
    for(int k=0;k<100 && nav_pending_paths();k++)nav_process_paths(5);
    int n=nav_find_path(g,wall_ray,1.1f,0,2,8,0,2,path,32);
    assert(n>=2 && path[3*n-3]==8 && path[3*n-1]==2);
    for(int k=0;k<n;k++){
        assert(!nav_foot_wall(wall_ray,k?path+3*k-3:q.source,path+3*k,.27f,NULL));
    }
    assert(g->edges[5*L]==0xff && g->edges[6*L]==0xff && g->fences[5*L]==1);
    g->fences[5*L]=0;
    nav_cancel_paths();nav_set_path_owner(-1);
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
    test_wall(&g);
    test_landing();
}

#include "route_progress.inc"
static void test_progress(void)
{
    unsigned char flags[24]={0},edges[24]={0};
    NavGrid g={0};g.phase=2;g.w=2;g.h=1;g.flags=flags;g.edges=edges;
    assert(!grid_has_routes(&g));
    memset(flags,NAV_WALKABLE,sizeof flags);
    assert(!grid_has_routes(&g));
    memset(edges,1,sizeof edges);assert(grid_has_routes(&g));
    g.phase=1;assert(!grid_has_routes(&g));
    assert(grid_build_budget(0,0)>grid_build_budget(1,0));
    assert(grid_build_budget(0,1)<grid_build_budget(1,0));
    RouteProgress r={0};float p[3]={0};
    for (int j=0;j<42;j++) {
        p[0]=j%2?.8f:0;
        assert(!local_stall(&r,p,100+j*100,0));
    }
    assert(local_stall(&r,p,4300,0));
    for (int j=0;j<80;j++) {p[0]+=.15f;assert(!local_stall(&r,p,4400+j*100,0));}
    assert(!local_stall(&r,p,18000,0));
    assert(exit_score(1,3,0,1,0)>exit_score(1,3,0,0,1));
}

#include "drive_sample.inc"

static void test_cruise(void)
{
    float prev=20;
    for(int k=0;k<=3100;k++){
        float s=drive_curve_speed(k*.001f,20);
        assert(s<=prev+.00001f && s>=2.99f && prev-s<.08f);
        prev=s;
    }
    DriveCruise c={0};
    assert(drive_cruise_pedal(&c,100,14,16,1,0,0,0)==1);
    assert(drive_cruise_pedal(&c,150,14,5,1,0,1,50)<0);
    assert(drive_cruise_pedal(&c,200,12,16,-1,0,0,100)==0);
    assert(drive_cruise_pedal(&c,250,12,3,0,1,0,150)<0);
    assert(drive_cruise_pedal(&c,300,1,8,0,0,0,0)==1);
    assert(drive_cruise_pedal(&c,600,10,16,0,0,0,0)==1);
    assert(drive_cruise_pedal(&c,625,10,0,1,1,0,0)<0);
    assert(drive_lane_steer(-1,1,12,.2f,.04f)>.85f);
    assert(drive_lane_steer(.03f,0,12,.01f,.04f)==.03f);
    assert(drive_lane_steer(-1,1,1,.2f,.04f)==-1);
    int side=0;
    assert(drive_wall_steer(0,0,5,11,9,10,&side,.05f)>0);
    assert(drive_wall_steer(0,.3f,5,10,9,11,&side,.05f)>0);
    assert(drive_wall_steer(0,.3f,5,4,3,11,&side,.05f)==-1);
    assert(drive_wall_steer(0,.3f,14,8,9,11,&side,.05f)==-1);
    DriveSample sample={0};DriveTotals totals={0};
    drive_sample(&totals,&sample,100,1,1,1);
    drive_sample(&totals,&sample,150,1,-1,0);
    drive_sample(&totals,&sample,200,1,-1,-1);
    drive_sample(&totals,&sample,600,1,1,1);
    assert(totals.samples==2 && totals.changes==2 && totals.brakes==1 &&
           totals.quick==1 && totals.flips==1 && totals.steering==2);
}

int main(void)
{
    test_progress();
    test_seat();
    test_ride();
    test_speed();
    test_cruise();
    test_sharing();
    test_navigation();
    puts("Seat targeting, pickup, speed, team routes, clearance and navigation tests passed");
    return 0;
}
