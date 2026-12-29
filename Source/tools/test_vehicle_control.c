// From Source in an x64 developer prompt:
// cl /nologo /O2 /Gy /Isrc tools\test_vehicle_control.c /link /OPT:REF
#include "nav.c"
#include <assert.h>

static float wrap_pi(float a) { return atan2f(sinf(a),cosf(a)); }
static float dist2d(const float *a,const float *b) { return hypotf(a[0]-b[0],a[2]-b[2]); }
#include "drive_control.inc"
#include "road_memory.inc"

static void shared_roads(void)
{
    float p[]={10,0,0}, from[]={0,0,0}, to[]={20,0,0}, above[]={20,8,0};
    road_report(p,ROAD_TRAFFIC,0,100);
    assert(road_conflict(from,to,1,200) && !road_conflict(from,to,1,15000));
    road_report(p,ROAD_LOOP,1,20000);
    road_report(p,ROAD_LOOP,1,21000);
    assert(!road_conflict(from,to,1,60000));
    road_report(p,ROAD_EDGE,2,24000);
    assert(road_conflict(from,to,1,60000));
    assert(!road_conflict((float[]){0,8,0},above,1,60000));
    FILE *f=tmpfile(); assert(f);
    road_write(f); rewind(f); memset(&roads,0,sizeof roads); road_read(f); fclose(f);
    assert(roads.count==1 && roads.sites[0].confidence==3 && !roads.sites[0].until);
    float trail[][3]={{0,0,0},{10,0,0},{20,0,0}};
    assert(road_shortcut(trail,3) && !road_conflict(from,to,1,70000));
    assert(!road_shortcut(trail,2));
    int waiting[]={1,2,0,-1};
    assert(!road_deadlock(0,waiting,4) && road_deadlock(2,waiting,4));
    waiting[1]=-1; assert(!road_deadlock(2,waiting,4));
}

static float deckWidth, floorY;
static int deck(const float *a,const float *b,float *hit,float *normal)
{
    return fabsf(a[0]) <= deckWidth && a[1] >= floorY && b[1] <= floorY;
}

static void handling(void)
{
    DriveShape bike=drive_shape("MOTORCYCLE"), car=drive_shape("COUPE_CR"), truck=drive_shape("TRUCK");
    assert(bike.halfWidth < car.halfWidth && car.halfWidth < truck.halfWidth);
    assert(drive_turn_entry(truck,1.57f,5)>drive_turn_entry(car,1.57f,5));
    assert(drive_turn_entry(car,1.57f,5)>drive_turn_entry(bike,1.57f,5));
    assert(drive_steer(.7f,0,0,16,.033f)<0);
    assert(fabsf(drive_steer(.7f,0,0,16,.033f))<.12f);
    assert(drive_steer(-.9f,.1f,-1,8,.5f)==1); // stale input after a pause
    assert(drive_steer(.3f,.4f,0,10,.1f)>drive_steer(.3f,.3f,0,10,.1f));

    float carPos[]={0,0,0};
    deckWidth=1.2f; floorY=0;
    assert(drive_supported(deck,carPos,0,6,car.halfWidth,0));
    assert(!drive_supported(deck,carPos,0,6,truck.halfWidth,0));
    carPos[0]=.5f;  // centre still on the bridge, right wheel would leave it
    assert(!drive_supported(deck,carPos,0,6,car.halfWidth,0));
    carPos[0]=0; floorY=-5;
    assert(!drive_supported(deck,carPos,0,-4,car.halfWidth,0));
    floorY=3;
    assert(drive_supported(deck,carPos,0,8,car.halfWidth,3));
    assert(drive_reverse_input(1,.5f,.5f)==0);
    assert(drive_reverse_input(1,.5f,5)<.5f);
    assert(!drive_reverse_done(6,2,1,2,1,car));
    assert(drive_reverse_done(1,2,1,2,1,car));
    assert(drive_reverse_done(6,2,2,.8f,1,car));
    assert(drive_reverse_done(6,2,5,2,0,car));
}

static void test_traffic(void)
{
    assert(drive_avoid_input(.3f,8,14,14)>0);
    assert(drive_avoid_input(-.3f,8,14,14)<0);
    assert(drive_avoid_input(.3f,8,3,14)==0);
    float a[]={0,0,0},b[]={0,0,24},c[]={-12,0,12},d[]={12,0,12},x,y;
    assert(drive_crossing(a,b,c,d,&x,&y) && x==12 && y==12);
    assert(drive_yield_at_crossing(x,y,8,8,2,1));
    assert(!drive_yield_at_crossing(y,x,8,8,1,2));
    assert(!drive_yield_at_crossing(10,20,10,10,2,1));
    assert(drive_yield_at_crossing(20,10,10,10,1,2));
    assert(!drive_yield_at_crossing(6,26,10,5,2,1));
    for(float i=3;i<=30;i++)for(float j=3;j<=30;j++)
        assert(!(drive_yield_at_crossing(i,j,7,10,1,2) && drive_yield_at_crossing(j,i,10,7,2,1)));
    c[1]=d[1]=5;
    assert(!drive_crossing(a,b,c,d,&x,&y));
    assert(!drive_crossing(a,b,a,b,&x,&y));
}

static void detours(void)
{
    DriveBlock blocks[NAV_VEHICLE_AVOIDS]={0};
    DriveShape car=drive_shape("SEDAN");
    float p[]={0,0,0},q[]={8,0,0},r[]={16,0,0},s[]={24,0,0};
    unsigned char mask[]={1};
    nav_set_path_mask(mask);
    drive_remember(blocks,p,1000);
    drive_remember(blocks,q,1100);
    drive_remember(blocks,r,1200);
    drive_apply_blocks(blocks,1300,car);
    assert(!nav_segment_clear(NULL,p,q)); // escaping one jam must respect the next
    assert(!nav_segment_clear(NULL,s,r));
    assert(drive_remember(blocks,p,1400)==46400);
    drive_remember(blocks,s,1500);
    drive_apply_blocks(blocks,1600,car);
    assert(nav_segment_clear(NULL,p,q)); // oldest unrefreshed block evicted
    assert(!nav_segment_clear(NULL,q,p));
    drive_apply_blocks(blocks,46400,car);
    assert(nav_segment_clear(NULL,p,s));

    // Two simultaneous, identical requests with different vehicle constraints.
    NavGrid g={0}; g.w=7; g.h=5; g.cell=2; g.serial=33;
    float height[35*L]={0};
    unsigned char flags[35*L]={0},edges[35*L]={0},fences[35*L]={0},road[35*L]={0};
    g.flags=flags; g.edges=edges; g.height=height; g.fences=fences;
    for (int k=0;k<35*L;k+=L) { flags[k]=NAV_WALKABLE; edges[k]=0xff; road[k]=1; }
    float jam[]={6,0,4},out[96];
    nav_set_path_mask(road);
    unsigned char risk[35*L]={0}; risk[17*L]=20;
    nav_set_road_risk(&g,road,risk);
    int detour=nav_find_path(&g,NULL,0,0,4,12,0,4,out,32);
    assert(detour>1 && out[3*detour-3]==12 && out[3*detour-1]==4);
    // Splitting a straight route at the hazard is insufficient. The
    // queued planner must actually leave the hazardous row, like sync A*.
    for (int k=0;k<detour;k++) assert(out[3*k]!=6 || out[3*k+2]!=4);
    nav_set_path_owner(3);
    assert(!nav_find_path(&g,NULL,0,0,4,12,0,4,out,32));
    for (int k=0;k<100 && nav_pending_paths();k++) nav_process_paths(5);
    detour=nav_find_path(&g,NULL,0,0,4,12,0,4,out,32);
    assert(detour>1 && out[3*detour-3]==12 && out[3*detour-1]==4);
    int changedRow=0;
    for (int k=0;k<detour;k++) {
        assert(out[3*k]!=6 || out[3*k+2]!=4);
        if (out[3*k+2]!=4) changedRow=1;
    }
    assert(changedRow);
    nav_set_road_risk(NULL,NULL,NULL);
    nav_set_path_owner(1); nav_set_vehicle_width(.8f);
    nav_set_vehicle_avoid(p,1); nav_add_vehicle_avoid(jam,1.5f);
    assert(!nav_find_path(&g,NULL,0,0,4,12,0,4,out,32));
    nav_set_path_owner(2); nav_set_vehicle_width(1.75f);
    nav_set_vehicle_avoid(NULL,0);
    assert(!nav_find_path(&g,NULL,0,0,4,12,0,4,out,32));
    for (int k=0;k<100 && nav_pending_paths();++k) nav_process_paths(5);
    assert(!nav_pending_paths());
    assert(nav_find_path(&g,NULL,0,0,4,12,0,4,out,32)==1);
    nav_set_path_owner(1); nav_set_vehicle_width(.8f);
    nav_set_vehicle_avoid(p,1); nav_add_vehicle_avoid(jam,1.5f);
    int n=nav_find_path(&g,NULL,0,0,4,12,0,4,out,32);
    assert(n>1 && out[3*n-3]==12 && out[3*n-1]==4);
    float from[]={0,0,4};
    for (int k=0;k<n;k++) assert(nav_direct_route(&g,NULL,k?out+3*k-3:from,out+3*k));
    nav_cancel_paths(); nav_set_path_owner(-1); nav_set_path_mask(NULL);
    nav_set_vehicle_width(1.5f); nav_set_vehicle_avoid(NULL,0);
}

// The closest entrance dead-ends. Only the second entrance reaches the road.
#define VG_MAX 4
#define BRAIN_PATH_MAX 16
typedef struct { int wp,npts; float path[BRAIN_PATH_MAX*3]; } Bot;
static float g_vgP[4][3]={{0,0,1},{6,0,1},{6,0,22},{0,0,30}};
static int g_vgN=4,g_vgLinkStart[]={0,0,1,2,2},links[]={2,3},*g_vgLinks=links;
static int drive_join_clear(const float *a,const float *b,float width,int checkDeck)
{
    return width<=1.5f;
}
#include "drive_bypass.inc"

static void bypass(void)
{
    Bot b={0,2,{0,0,30,0,0,50}};
    float pos[]={0,0,0},block[]={0,0,10};
    assert(!drawn_bypass(&b,pos,block,0,1.75f) && b.npts==2);
    assert(drawn_bypass(&b,pos,block,0,1.3f));
    assert(b.path[0]==6 && b.path[3*b.npts-1]==50);
    for (int j=0;j<b.npts;j++)
        assert(!bypass_blocked(j?b.path+3*j-3:pos,b.path+3*j,block,4));
}

static void test_departures(void)
{
    assert(drive_roll_allowed(4,100,2,600));
    assert(!drive_roll_allowed(8,100,2,600));
    assert(!drive_roll_allowed(4,55,2,600));
    assert(!drive_roll_allowed(4,100,10,600));
    assert(!drive_roll_allowed(4,100,1,2300));
    assert(drive_slot_direction(1,3,6,0,.2f,1500,0)==-1);
    assert(drive_slot_direction(1,3,6,0,.2f,1500,1)==1);
    assert(drive_slot_direction(1,3,2,0,.2f,1500,0)==1);
    assert(drive_slot_direction(1,3,6,3,.2f,1500,0)==1);
    float p[]={0,0,0},side[]={4,0,-1},next[]={1,0,10};
    assert(drive_corner_rejoin(p,side,next,0,2));
    assert(!drive_corner_rejoin(p,side,next,0,6));
    assert(!drive_corner_rejoin(p,side,next,1.6f,1));
    assert(drive_roll_occupied(p,next,(float[]){1,0,6},2));
    assert(!drive_roll_occupied(p,next,(float[]){1,0,-6},2));
    assert(!drive_roll_occupied(p,next,(float[]){5,0,6},2));
    assert(!drive_roll_occupied(p,next,(float[]){1,6,6},2));
    next[1]=5;
    assert(!drive_corner_rejoin(p,side,next,0,2));
}

int main(void)
{
    test_departures(); shared_roads(); handling(); test_traffic(); detours(); bypass();
    puts("Vehicle handling, deck clearance, traffic, route isolation and bypass tests passed");
    return 0;
}
