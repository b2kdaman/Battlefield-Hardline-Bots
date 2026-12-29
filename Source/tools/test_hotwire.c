// From Source in an x64 developer prompt:
// cl /nologo /O2 /W3 /Gy /Isrc tools\test_hotwire.c /link /OPT:REF
// test_hotwire.exe [map.v8.nav ...]
#include "nav.c"
#include <assert.h>
static float wrap_pi(float a) { return atan2f(sinf(a),cosf(a)); }
static float dist2d(const float *a,const float *b) { return hypotf(a[0]-b[0],a[2]-b[2]); }
#define BRAIN_PATH_MAX 128
#include "drive_control.inc"
#include "hotwire_control.inc"
#include "hotwire_road.inc"
#include "hotwire_traffic.inc"

// Exercise the actual rolling planner without a game world, saved routes,
// objective markers or fallback destinations. Substitute only host services.
typedef struct {
    int wp,npts;
    float path[3*BRAIN_PATH_MAX],target[3];
    ULONGLONG planAt;
} Bot;
typedef struct {
    HotDrive hot;
    DriveBlock blocks[NAV_VEHICLE_AVOIDS];
    float roadGoal[3],planGoal[3],yaw;
    int onNet,onLine;
    ULONGLONG noRouteSince,cruiseAt;
} Drive;
static struct { unsigned frame; } host,*H=&host;
static struct { int n; struct { int kind; float p[3]; } icons[2]; } jobs;
static NavGrid *g_nav;
static unsigned char *roadCosts;
static int *g_roadComponent;
static int joinOpen=1, fakeRoad;
static float drive_yaw(Drive *d,void *v,ULONGLONG t) { return d->yaw; }
static int drive_join_clear(const float *a,const float *b,float width,int deck) { return joinOpen; }
static void jobs_scan(ULONGLONG t) {}
static int road_point(const float *p,float radius,int cmp,int start,const float *avoid,float *q,float width)
{
    if (!fakeRoad) return -1;
    memcpy(q,p,12); return 0;
}
#include "hotwire_roll.inc"

static void watchdog(void)
{
    float p[3]={271,38,-116};
    HotWatch w={0};
    // Desert van: replans change the waypoint count but nothing physically moves.
    for (int k=0;k<=200;k++) {
        int action=hw_watch(&w,p,0,0,100+k*100);
        assert(action==(k%50==0?k/50:0));
    }
    memset(&w,0,sizeof w);
    for (int k=0;k<300;k++) assert(!hw_watch(&w,p,0,1,100+k*100));
    for (int k=0;k<52;k++) {
        p[0]=271+(k%2)*2.f;
        int action=hw_watch(&w,p,k%2?2.f:-2.f,0,30100+k*100);
        assert(action==(k==49?HW_VERIFY:0));
    }
    for (int k=0;k<100;k++) {
        p[2]+=1; assert(!hw_watch(&w,p,1,0,35300+k*100));
    }
    assert(w.attempts==0);
    assert(drive_reverse_done(.8f,0,0,3,0,drive_shape("VAN")));
    assert(!drive_reverse_done(7,0,0,3,0,drive_shape("VAN")));
}
static void hybrid_checks(void)
{
    DriveShape car=drive_shape("SEDAN");
    float old=drive_steer(.25f,.25f,0,2,0);
    float curve=hw_steer(car,.25f,14,10,0,0);
    assert(drive_hybrid_steer(car,.25f,.25f,14,2,0,0)==old);
    assert(fabsf(drive_hybrid_steer(car,.25f,.25f,14,10,0,0)-curve)<.001f);
    float mid=drive_hybrid_steer(car,.25f,.25f,14,5,0,0);
    assert(old<mid && mid<curve);

    // Downtown Conquest Small. The route length changes while the first
    // waypoint stays almost perpendicular to a stationary vehicle.
    float positions[][3]={{34,0,13},{26,0,-31}};
    float errors[]={-1.45f,1.62f};
    for (int j=0;j<2;j++) {
        HotWatch w={0};
        for (int k=0;k<=200;k++) {
            int action=hw_watch(&w,positions[j],0,0,100+k*100);
            assert(action==(k%50==0?k/50:0));
            if (k==18) {
                assert(drive_side_start(&w,errors[j],0,7,0,1900));
                assert(!drive_side_start(&w,errors[j],4,7,0,1900));
                assert(!drive_side_start(&w,.3f,0,7,0,1900));
            }
        }
        assert(!hw_watch(&w,positions[j],0,1,20200));
        assert(!drive_side_start(&w,errors[j],0,7,0,20200));
    }
    Drive d={0}; Bot b={0}; float from[3]={0};
    fakeRoad=1; jobs.n=2;
    jobs.icons[0].p[2]=-190; jobs.icons[1].p[2]=100;
    assert(hw_long_goal(&b,&d,from,0,car,200));
    assert(b.target[2]==100 && d.cruiseAt==4200);
    jobs.n=0; fakeRoad=0;
    assert(!hw_long_goal(&b,&d,from,0,car,300) && b.target[2]==100);
    puts("Hybrid steering, Downtown side starts and Hotwire destination checks passed");
}
static void controls(void)
{
    DriveShape sedan=drive_shape("SEDAN"),truck=drive_shape("TANKER");
    assert(hw_steer(sedan,0,10,15,0,0)==0);
    assert(hw_steer(sedan,.4f,10,15,0,0)<0);
    assert(hw_steer(truck,-.4f,10,15,0,0)>.6f);
    assert(hw_steer(truck,3.14f,10,15,0,0)==-1);
    assert(fabsf(hw_steer(sedan,1,4,15,0,.05f))<.18f);
    assert(hw_corner_limit(truck,.8f,8)<hw_corner_limit(sedan,.8f,8));
    float p[]={196.68f,104.54f,110.44f};
    float downtown[]={206.68f,103.39f,112.44f,206.68f,103.39f,118.44f,200.68f,103.39f,120.44f};
    assert(hw_prefix(p,hw_bearing(p,downtown),truck,downtown,3)==1);
    assert(hw_prefix(p,hw_bearing(p,downtown),sedan,downtown,3)<3);
    assert(hw_prefix(p,-1.8f,sedan,downtown,3)==0);
    assert(hw_brake_update(3,14,12,.4f,-1)>3);
    assert(hw_brake_update(3,14,12,.4f,0)==3);
    assert(hw_brake_update(3,14,3,.4f,-1)==3);
    assert(fabsf(hw_safe_speed(hw_stop(16,3,0),3)-16)<.001f);
}
static HotIndex idx;
static void traffic_checks(void)
{
    HotActor *a=idx.actors,*b=a+1;
    a->vehicle=a; a->width=1.3f; a->nose=2.7f; a->speed=16; a->bot=2;
    a->n=1; a->path[2]=100;
    hw_insert(&idx);
    b->vehicle=b; b->width=1.5f; b->nose=3.2f; b->bot=1;
    b->p[0]=-48; b->p[2]=48; b->speed=16; b->yaw=1.5707963f;
    hw_insert(&idx);
    int nearby[HW_ACTORS];
    float horizon=hw_horizon(a,3);
    assert(hw_neighbours(&idx,a,horizon,nearby)==1 && nearby[0]==1);
    float hit=hw_conflict(a,b,horizon,0);
    assert(hit>39 && hit<48 && hw_yield(a,b,hit) && !hw_yield(b,a,hit));
    assert(hw_conflict(a,b,horizon,4)<0);
    b->bot=-1; assert(hw_yield(a,b,hit));
    b->p[1]=6; assert(hw_conflict(a,b,horizon,0)<0);
    b->p[1]=0; b->speed=8; assert(hw_conflict(a,b,horizon,0)<0);
    b->speed=16; b->rate=.5f; assert(hw_conflict(a,b,horizon,0)<0);
    b->n=1; b->path[0]=48; b->path[2]=48;
    assert(hw_conflict(a,b,horizon,0)>0);
    b->n=0; b->p[0]=0; b->p[2]=50; b->speed=b->yaw=b->rate=0;
    assert(hw_conflict(a,b,horizon,0)>0);
    b->p[2]=18;
    assert(hw_conflict(a,b,horizon,3)>=0);
    float pass[]={4.6f,0,10,4.6f,0,26,0,0,44};
    memcpy(a->path,pass,sizeof pass); a->n=3;
    assert(hw_conflict(a,b,horizon,0)<0);
    b->p[0]=4.6f; assert(hw_conflict(a,b,horizon,0)>0);
    b->p[1]=6; assert(hw_conflict(a,b,horizon,0)<0);
    a->n=0; b->p[1]=0;
    for (int v=8;v<=20;v+=4) for (int decel=3;decel<=6;decel++) {
        a->speed=(float)v;
        for (int speed=8;speed<=20;speed+=4) for (int phase=0;phase<15;phase++) {
            b->speed=(float)speed; b->yaw=1.5707963f;
            float time=7-phase*.01f;
            for (;time>0;time-=.15f) {
                b->p[0]=-speed*time; b->p[2]=v*time;
                if (hw_conflict(a,b,hw_horizon(a,(float)decel),0)>=0) break;
            }
            assert(v*time>=hw_stop((float)v,(float)decel,4));
        }
    }
    puts("960 timed crossings warned before stopping distance");
}

static void site_test(const char *file,unsigned char *mask)
{
    int desert=strstr(file,"desert05")!=NULL;
    if (!desert && !strstr(file,"downtown")) return;
    float van[]={271,38,-116}, downtown[]={196.68f,104.54f,110.44f};
    float *origin=desert?van:downtown;
    DriveShape car=drive_shape(desert?"UTILITY_VAN_HW":"FUEL_TANKER_HW");
    Drive d={0}; Bot b={0};
    d.hot.hybrid=1; d.yaw=desert?-2.5f:1.57f;
    host.frame++;
    int ok=hw_roll(0,&b,&d,NULL,origin,car,mask,1000);
    host.frame++;
    hw_roll(0,&b,&d,NULL,origin,car,mask,1500);
    host.frame++;
    hw_roll(0,&b,&d,NULL,origin,car,mask,2000);
    printf("%s departure from log/route: %d points",desert?"Desert":"Downtown",b.npts);
    for (int k=0;k<b.npts;k++) printf(" (%.1f %.1f %.1f)",b.path[3*k],b.path[3*k+1],b.path[3*k+2]);
    puts("");
    assert(ok && b.npts>=2);
    assert(hw_prefix(origin,d.yaw,car,b.path,b.npts)==b.npts);
    if (!desert) assert(b.path[3]>origin[0] && b.path[5]>origin[2]+7);
}
static void test_grid(const char *file)
{
    g_nav=nav_load(file); assert(g_nav);
    int nodes=g_nav->w*g_nav->h*NAV_LAYERS;
    const unsigned char *clear=nav_clearance_table(g_nav); assert(clear);
    unsigned char *mask=calloc(nodes,1); assert(mask);
    for (int k=0;k<nodes;k++) if ((g_nav->flags[k]&NAV_WALKABLE) && !(g_nav->flags[k]&NAV_WATER))
        mask[k]=clear[k]>=2?1:clear[k]==1?2:0;
    site_test(file,mask);
    int sampled=0,started=0,extended=0;
    for (int k=0;k<nodes;k+=37) {
        if (mask[k]!=1) continue;
        sampled++;
        Bot b={0}; Drive d={0}; float p[3];
        d.hot.hybrid=1;
        nav_node_pos(g_nav,k,p); d.yaw=(k%31)*.2f;
        DriveShape car=drive_shape("UTILITY_VAN_HW");
        host.frame++;
        if (!hw_roll(0,&b,&d,NULL,p,car,mask,1000)) continue;
        assert(b.npts>0 && b.npts<=HW_HORIZON); started++;
        // Saturate both planning slots. A third fresh departure must
        // defer even when there is a known valid leg on this exact grid.
        Bot deferred={0}; Drive busy={0}; busy.yaw=d.yaw;
        assert(hw_roll(1,&deferred,&busy,NULL,p,car,mask,1100));
        memset(&deferred,0,sizeof deferred); memset(&busy,0,sizeof busy); busy.yaw=d.yaw;
        assert(!hw_roll(2,&deferred,&busy,NULL,p,car,mask,1100));
        assert(!deferred.npts && !busy.hot.nextPlan);
        assert(hw_prefix(p,d.yaw,car,b.path,b.npts)==b.npts);
        if (b.npts<3) continue;
        b.wp=b.npts-2;
        memcpy(p,b.path+3*(b.wp-1),12);
        float prefix[6]; memcpy(prefix,b.path+3*b.wp,sizeof prefix);
        int prior=b.npts;
        joinOpen=0; host.frame++;
        assert(hw_roll(0,&b,&d,NULL,p,car,mask,1500));
        assert(b.npts==prior && !memcmp(prefix,b.path+3*b.wp,sizeof prefix));
        joinOpen=1; host.frame++;
        assert(hw_roll(0,&b,&d,NULL,p,car,mask,2000));
        assert(!memcmp(prefix,b.path+3*b.wp,sizeof prefix));
        extended+=b.npts-b.wp>2;
        if (sampled>=240) break;
    }
    printf("%s: marker-free departures %d/%d, extensions %d\n",file,started,sampled,extended);
    assert(started>0 && extended>0);
    free(mask); nav_free(g_nav); g_nav=NULL;
}
int main(int argc,char **argv)
{
    watchdog(); controls(); hybrid_checks(); traffic_checks();
    for (int i=1;i<argc;i++) test_grid(argv[i]);
    puts("Hotwire checks passed");
    return 0;
}
