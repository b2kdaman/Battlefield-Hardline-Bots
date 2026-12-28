// Exercise the driver's actual order transitions with a flat road and mock sight lines.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef unsigned long long ULONGLONG;
static float dist2d(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
#include "car_orders.inc"
typedef struct {int npts,wp,targetFlag; float target[3]; ULONGLONG planAt; const char *why;} Bot;
typedef struct {
    CarOrders orders; void *veh;
    int onNet,onLine,finalRun,queueing; struct {int count;} journey;
    float roadGoal[3]; ULONGLONG queueSince,watchAt,noRouteSince,previewAt;
} Drive;
static Drive g_drv[3];
static int roadWait[3],g_nav=1,g_navBuilding, *g_roadComponent;
static struct { int botCount; } host={3},*H=&host;
static int team=2,visible=1,boarded=2,reach=1;
static float hp=1,enemy[]={45,0,0};
static void *g_players[]={&team};
static int g_playerCount=1;
#define FIELD(pl,o,type) (*(type*)(pl))
#define MJ_HOT 1
static int jobs_mode(void){return 0;}
static void nav_cancel_path(int i){}
static int veh_seat_guess(const char *s){return 4;}
static int veh_occupants(void *v){return boarded;}
static float veh_hp_frac(void *v){return hp;}
static ULONGLONG now_ms(void){return 1200;}
static int road_conflict(const float *a,const float *b,int n,ULONGLONG t){return 0;}
static int road_point(const float *p,float r,int c,int d,const float *a,float *out,float w)
{memcpy(out,p,12); return reach?0:-1;}
static int clear_line(const float *p,const float *q){return visible && (p[1]>1.1f || p[2]>1);}
static void *player_vehicle(void *pl,int *seat){*seat=0;return enemy;}
static const char *vehicle_name(void *v){return "CAR";}
static int name_is_air(const char *s){return 0;}
static int is_boat_name(const char *s){return 0;}
static const float *veh_pos(void *v){return v;}
static void veh_velocity(void *v,const float *q,ULONGLONG t,float *w){w[0]=0;w[1]=8;}
#include "car_tactics.inc"
int main(void)
{
    assert(car_wait(1,1,1,0,7000) && !car_wait(1,0,1,0,1) && !car_wait(1,1,1,1,1));
    assert(!car_wait(1,1,.25f,0,100) && !car_wait(1,1,1,0,8100));
    assert(dodge_input(6,14,0,10,1)<0 && !dodge_input(4,6,0,10,1));
    assert(!dodge_input(14,14,.5f,10,1) && !dodge_input(14,14,0,18,1));
    float p[]={0,0,0}, objective[]={160,0,0};
    Bot b={4,0,1,{160,0,0}};
    Drive *d=g_drv;
    d->veh=d;
    car_tactics(0,&b,d,d,p,1,1000,0);
    assert(d->orders.order==CAR_INTERCEPT && b.target[2]>0 && fabsf(b.target[0]-enemy[0])>=9 && !b.npts);
    visible=0; memcpy(b.target,objective,12);
    car_tactics(0,&b,d,d,p,1,2000,0);
    assert(!d->orders.order);
    visible=1; hp=.2f;
    car_tactics(0,&b,d,d,p,1,3000,0);
    assert(d->orders.order==CAR_WITHDRAW && b.target[0]<0 && d->orders.evadeUntil>3000);
    car_tactics(0,&b,d,d,p,1,3100,1);
    assert(!d->orders.order);
    hp=1; objective[0]=75;
    for(int i=0;i<2;i++) {
        memcpy(b.target,objective,12); g_drv[i].veh=g_drv+i;
        car_tactics(i,&b,&g_drv[i],g_drv+i,p,1,5000,0);
        assert(g_drv[i].orders.order==CAR_DROP && dist2d(b.target,objective)<30);
    }
    assert(d->orders.protectedDrop && dist2d(d->orders.goal,g_drv[1].orders.goal)>13);
    assert(drop_score(20,50,1,1,1)<drop_score(20,50,1,0,1));
    // Two solo drivers targeting the same flag can also split approaches.
    memset(g_drv,0,sizeof g_drv); boarded=1;
    for (int k=0;k<3;k++) {
        int i=k%2;
        g_drv[i].veh=g_drv+i;
        memcpy(b.target,objective,12);
        car_tactics(i,&b,g_drv+i,g_drv+i,p,1,6000+400*k,0);
    }
    assert(d->orders.order==CAR_DROP && g_drv[1].orders.order==CAR_DROP);
    assert(dist2d(d->orders.goal,g_drv[1].orders.goal)>13);
    reach=0; hp=.15f;
    car_tactics(2,&b,g_drv+2,g_drv+2,p,1,8000,0);
    assert(!g_drv[2].orders.order);
    puts("Crew waits, intercept, lost contact, retreat, evasion and coordinated drops passed");
    return 0;
}
