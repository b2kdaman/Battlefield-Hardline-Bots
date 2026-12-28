// cl /O2 /W3 /Isrc tools\test_shuttle.c
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
typedef unsigned long long ULONGLONG;
#define MAX_BOTS 8
#define MAX_CPS 3
typedef struct { int team, seat; void *v; } Player;
typedef struct {
    void *player,*boardHeli;
    int alive,inVehicle,seatedSince,enemy,targetFlag;
    ULONGLONG boardHeliAt;
    float lastPos[3];
} Bot;
typedef struct { int team; float p[3]; int seen; } Spawn;
typedef struct { int ok,owner; float pos[3],radius; int friends[3],enemies[3]; } FlagInfo;
typedef struct { void *vehicle; int flag,active,issued; ULONGLONG retryAt,issuedAt,releaseAt; } AirDrop;
static void quiet(const char *fmt,...) {}
static struct { int botCount; void (*log)(const char*,...); void *bots[MAX_BOTS]; } host={6,quiet},*H=&host;
static Bot g_bot[MAX_BOTS];
static AirDrop g_drop[MAX_BOTS];
static Spawn g_spawns[2];
static int g_spawnN,g_cpCount=2,order=-1,unsafe;
static FlagInfo g_fi[MAX_CPS]={{1,2,{200,0,0},20},{1,2,{600,75,0},20}};
static struct { int attack; } plans[3];
#define FIELD(p,o,type) (((Player*)(p))->team)
static void *player_vehicle(Player *p,int *seat) { *seat=p->seat; return *seat<0 ? NULL : p->v; }
static void *player_in_vehicle(Player *p) { return p->v; }
static float dist2d(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
static int high_flag(int f){return f==1;}
static float air_below(const float *pos){return pos[1];}
static void flags_survey(void){}
static int ordered_flag(Bot *b,int team,const float *p,ULONGLONG t){b->targetFlag=order;return order>=0;}
static const char *vehicle_name(void *v){return "TRANSPORT_HELI_LE";}
static int drop_patch(float x,float z,float y,float top,float *q)
{q[0]=x;q[1]=y;q[2]=z;return !unsafe;}
static int drop_floor(float x,float z,float y,float top,float tol,float *out){*out=y;return 1;}
static float wrap_pi(float a){return atan2f(sinf(a),cosf(a));}
typedef struct { int team; float pos[3]; } FramePlayer;
static struct { int n; FramePlayer players[3]; } work;
static int gunSide=1;
static int gun_seat_side(void *v,int prev){return gunSide;}
static float hp=1;
static float veh_hp_frac(void *v){return hp;}
static int in_area(const float *p,const FlagInfo *fi,float scale)
{return dist2d(p,fi->pos)<fi->radius*scale && fabsf(p[1]-fi->pos[1])<8;}
#include "shuttle.inc"
#include "door_gun.inc"

int main(void)
{
    int heli,seat;
    Player p[]={{1,0,&heli},{1,1,&heli},{1,2,&heli},{1,5,&heli},{1,-1,&heli},{2,4,&heli}};
    for(int j=0;j<6;j++) g_bot[j].player=H->bots[j]=p+j;
    assert(shuttle_manifest(&heli,1,1000,&seat)==3 && seat==-1);
    p[4].v=NULL;
    assert(shuttle_manifest(&heli,1,1000,&seat)==2 && seat==5);
    p[3].v=NULL;
    assert(shuttle_manifest(&heli,1,1000,&seat)==1 && seat==2);
    door_reading(2,&heli,2,950,1);
    door_reading(1,&heli,1,950,0);
    assert(shuttle_manifest(&heli,1,1000,&seat)==1 && seat==1);
    assert(shuttle_manifest(&heli,1,2000,&seat)==1 && seat==2);
    p[1].v=NULL;
    assert(!shuttle_manifest(&heli,1,1000,&seat) && seat==-1);
    assert(!shuttle_ready(0,0,90000));
    assert(!shuttle_ready(1,0,6999) && shuttle_ready(1,0,7000));
    assert(!shuttle_ready(2,1,9000) && shuttle_ready(2,1,12000));
    assert(shuttle_ready(4,1,100));

    float pad[]={0,2,0},air[]={120,35,0};
    Shuttle *s=shuttles;
    for(int t=1000;t<32000;t+=250) shuttle_tick(0,g_bot,&heli,1,pad,t);
    assert(s->boarding && !s->loaded && !s->riders);
    assert(shuttle_pickup_open(&heli,1,32000) && !shuttle_pickup_open(&heli,2,32000));
    p[3].v=p[4].v=&heli;
    for(int t=32000;t<=34500;t+=250) shuttle_tick(0,g_bot,&heli,1,pad,t);
    assert(!s->boarding && s->loaded && s->flag==0 && s->riders==2);
    order=1;
    shuttle_tick(0,g_bot,&heli,1,air,35000);
    assert(s->flag==1);
    order=-1;
    shuttle_tick(0,g_bot,&heli,1,air,35500);
    assert(s->flag==1);
    g_fi[1].owner=1;
    shuttle_tick(0,g_bot,&heli,1,air,36000);
    assert(s->flag==0);
    p[3].v=p[4].v=NULL;
    shuttle_tick(0,g_bot,&heli,1,air,36500);
    assert(!s->loaded && !s->boarding && s->padKnown && s->pad[0]==0);
    shuttle_tick(0,g_bot,&heli,1,pad,37000);
    assert(s->boarding && !s->loaded);
    p[4].v=&heli;
    shuttle_tick(0,g_bot,&heli,1,air,37500);
    assert(s->loaded);
    g_drop[0].vehicle=&heli;g_drop[0].flag=0;g_drop[0].retryAt=40000;
    shuttle_tick(0,g_bot,&heli,1,air,38000);
    assert(!s->loaded && s->flag==-1);
    g_fi[0].owner=1;
    shuttle_tick(0,g_bot,&heli,1,pad,38500);
    assert(s->boarding && !shuttle_pickup_open(&heli,1,38500));
    g_spawnN=1;g_spawns[0].team=1;g_spawns[0].p[0]=110;
    g_bot[3].alive=1;g_bot[3].lastPos[0]=110;
    unsafe=1;assert(!shuttle_pad(s,pad,39000));
    unsafe=0;assert(shuttle_pad(s,pad,40000));
    shuttle_reset();
    assert(!s->vehicle && !s->boarding && !s->padKnown);

    // A just-completed rooftop drop. Players downstairs must not trigger support.
    float roof[]={600,100,0};
    g_fi[1].owner=2;
    p[4].v=NULL;
    work.n=2;
    work.players[0].team=1;work.players[1].team=2;
    work.players[0].pos[0]=work.players[1].pos[0]=600;
    AirDrop *drop=g_drop;
    s->team=1;s->pilot=p;s->vehicle=&heli;s->flag=1;s->loaded=1;s->leg=50000;s->seen=50000;
    drop->flag=1;drop->vehicle=&heli;drop->issuedAt=49900;drop->active=1;
    assert(!shuttle_cover(s,drop,roof,50000));
    work.players[1].pos[1]=75;
    shuttle_tick(0,g_bot,&heli,1,roof,50000);
    assert(s->coverUntil==70000 && !s->contestedAt && !drop->active);
    work.players[0].pos[1]=75;
    shuttle_tick(0,g_bot,&heli,1,roof,50500);
    assert(s->contestedAt && door_objective(&heli,1,50500)==g_fi+1);
    assert(!door_objective(&heli,2,50500));
    assert(dist2d(s->cover,g_fi[1].pos)>=41 && s->side==1);
    gunSide=0;assert(!shuttle_cover(s,drop,roof,50600));gunSide=1;
    hp=.30f;assert(!shuttle_cover(s,drop,roof,50600));hp=1;
    s->riders=1;assert(!shuttle_cover(s,drop,roof,50600));s->riders=0;
    work.n=1;
    assert(shuttle_cover(s,drop,roof,51000));
    assert(!shuttle_cover(s,drop,roof,52500));
    work.n=2;
    for(int t=51000;t<=70000;t+=500) shuttle_tick(0,g_bot,&heli,1,roof,t);
    assert(!s->coverUntil && !s->loaded && !door_objective(&heli,1,70000));
    assert(!shuttle_cover(s,drop,roof,70250));

    DoorTrack d={0};
    assert(door_cost(&d,0,.1f,.1f,100)<door_cost(&d,0,1.8f,0,100));
    assert(!door_stalled(&d,p,1.9f,.1f,3.1f,1000));
    assert(!door_stalled(&d,p,1.3f,.1f,3.1f,1800)); // making progress
    assert(!door_stalled(&d,p,1.3f,.1f,3.1f,2200));
    assert(door_stalled(&d,p,1.3f,.1f,3.1f,2800));
    assert(door_cost(&d,-3.1f,.1f,.1f,3000)>1000);
    assert(door_cost(&d,1,.1f,.1f,3000)<100);
    assert(door_cost(&d,-3.1f,.1f,.1f,5100)<100);
    puts("Shuttle loads, gunner retention, repeat trips, contested rooftop cover, retasking, pad checks and door gun tracking passed");
    return 0;
}
