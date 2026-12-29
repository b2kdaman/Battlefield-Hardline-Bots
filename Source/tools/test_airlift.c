#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
typedef unsigned long long ULONGLONG;
#define MAX_BOTS 64
typedef struct {float pos[3],radius; int ok,owner;} FlagInfo;
static FlagInfo g_fi[]={{{0,0,0},22,1,2}};
static int g_cpCount=1;
static void quiet(const char *s,...){}
static struct {int botCount; void (*log)(const char*,...);} host={2,quiet},*H=&host;
static int terrain,rays;
static float dist2d(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
static int in_area(const float *p,const FlagInfo *f,float k){return dist2d(p,f->pos)<f->radius*k && fabsf(p[1]-f->pos[1])<8;}
static int last_hit_is_water(void){return terrain==1;}
static int ray_cast(const float *a,const float *b,float *hit,float *normal)
{
    rays++;
    if (terrain==2 && a[0]>6) return 0;
    hit[1]=(terrain==3 && a[0]>1)?5.f:0.f;
    normal[1]=terrain==4?.45f:1;
    return 1;
}
static int high_flag(int flag){return 0;}
static int drop_manifest(void *v,int team,ULONGLONG t,int high,int *seat){*seat=3;return 1;}
static const char *vehicle_name(void *v){return "TRANSPORT_HELI_CR";}
#include "airlift.inc"
#include "airlift_approach.inc"

static int search(AirDrop *d,float *p)
{
    int status=0;
    for (int i=0;i<5;i++) {
        rays=0;
        status=drop_search(d,g_fi,p,0,0,1000);
        assert(rays<=54);
        if(i<4) assert(!status);
    }
    return status;
}
int main(void)
{
    float pos[]={0,23,0},foot[3];
    AirDrop *d=g_drop; d->team=1;
    for (int j=0;j<4;j++) assert(!drop_search(d,g_fi,pos,0,0,1000));
    g_drop[1].active=1; g_drop[1].team=1; g_drop[1].scanAt=1000;
    assert(!drop_search(d,g_fi,pos,0,0,1000));
    assert(search(d,pos)==1 && dist2d(d->aim,pos)>=12);
    g_drop[1].active=0;
    terrain=1; assert(search(d,pos)<0);
    terrain=4; assert(search(d,pos)<0);
    terrain=3; assert(!drop_patch(0,0,0,48,foot));
    assert(search(d,pos)==1 && d->aim[0]<-2 && d->aim[1]==0);
    terrain=0; assert(search(d,pos)==1 && dist2d(pos,d->aim)<.1f);
    d->active=1; d->scanAt=1000;
    g_drop[1].team=1;
    assert(search(g_drop+1,pos)==1 && dist2d(d->aim,g_drop[1].aim)>=12);
    assert(!drop_release_safe(d,pos,6,0,0) && !drop_release_safe(d,pos,0,-6,0));
    terrain=2; assert(!drop_release_safe(d,pos,4,0,0));
    terrain=0; assert(drop_release_safe(d,pos,4,0,0));
    // Long flights should keep accelerating at the previous cruise speed.
    assert(flight_transit(450,.14f,21,-.45f,40,0,0)<-.55f);
    assert(flight_transit(130,0,25,-.45f,40,0,0)>-.1f);
    assert(flight_transit(300,0,1,0,45,0,1)<-.45f);
    assert(flight_transit(160,0,1,0,45,0,1)==0);
    assert(flight_transit(80,0,1,.1f,45,0,0)==.1f);
    assert(flight_transit(450,0,1,0,20,0,0)==0);
    assert(flight_transit(450,1,1,0,45,0,0)==0);
    assert(flight_transit(450,0,1,0,45,-6,0)==0);
    float pitch,roll;
    flight_brake(0,8,0,&pitch,&roll); assert(roll>.1f && fabsf(pitch)<.01f);
    flight_brake(0,0,-10,&pitch,&roll); assert(pitch<-.1f && fabsf(roll)<.01f);
    memset(g_drop,0,sizeof g_drop);
    for(int t=1000;t<=2750;t+=250) {
        transport_approach(0,pos,1,0,pos,0,0,0,t);
        if (t<2500) assert(!d->releaseAt);
    }
    assert(d->releaseAt && d->issued);
    // Multiple drops at a low objective must not force an 18-second orbit.
    transport_approach(0,pos,1,0,pos,0,0,0,5000);
    assert(d->active && !d->retryAt && !d->releaseAt);
    transport_approach(0,pos,1,0,pos,0,0,0,5500);
    assert(d->releaseAt && d->issued);
    terrain=2;
    assert(drop_exit_safe(d,pos));
    transport_approach(0,pos,1,0,pos,4,0,0,5505);
    assert(d->releaseAt && !drop_exit_safe(d,pos));
    terrain=0;
    transport_approach(0,pos,1,0,pos,8,0,0,5510);
    assert(!d->releaseAt && !d->stableAt);
    transport_approach(0,pos,2,0,pos,0,0,0,5750);
    assert(!d->active && !d->releaseAt);
    for(int k=0;k<3;k++) {
        d->active=1;
        drop_obstructed(d,4000+k*4000);
        assert(d->active);
        drop_obstructed(d,7500+k*4000);
        assert(!d->active);
        if (!k) assert(search(d,pos)==1 && dist2d(d->aim,d->failed)>=5);
    }
    assert(d->retryAt>15500);
    puts("Airlift terrain, candidate budget, separation, drift, stable release and retries passed");
    return 0;
}
