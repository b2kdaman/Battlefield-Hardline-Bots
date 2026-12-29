// Build from Source with cl /O2 /W3 /Isrc tools/test_yard.c
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
typedef unsigned long long ULONGLONG;
typedef int (*NavRayFn)(const float*,const float*,float*,float*);
#define MAX_BOTS 4
enum {BTN_JUMP=1,BTN_SPRINT=2,BTN_MELEE=4,BTN_INTERACT=8,BTN_FIRE=16,PP_ACT_JUMP=2,GS_NONE=0,CS_IDLE=0};
typedef struct Bot {
    ULONGLONG spawnAt,retreatUntil,unstickUntil,exploreUntil,slideUntil,fixedDetourUntil,directAt;
    float fwd,strafe,turn,pitch,target[3];int action,buttons,targetFlag,enemy,doorId,doorCross,
        openingUntil,brStage,takingAt,seatedSince;
    const char *why;
} Bot;
typedef struct MoveX {
    ULONGLONG vaultUntil,jumpUntil,jumpFrom,runupUntil;
    float vaultLand[3],vaultFrom[3],vaultTop,jumpTop,vaultDir[2],jumpDist;
    int waterJump,blind,hadZoom,vaults;
} MoveX;
static MoveX g_mx[MAX_BOTS];
static struct {int state;} g_fight[MAX_BOTS];
static struct {int kind;} g_gear[MAX_BOTS];
static int g_jumpUsed[MAX_BOTS],g_jumpMode=1,g_vaultCount,g_playerCount;
static void *g_players[MAX_BOTS];
static struct {int botCount;int (*log)(const char*,...);} host={4,printf},*H=&host;
static const char *g_levelKey="xp1_projects_TurfWarSmall0";
static ULONGLONG roundStarted=100;
static float dist2d(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
static void *bot_soldier(void *s){return s;}
static const float *soldier_pos(void *s){return s;}
static int vehicle_near(const float *p,float r){return 0;}
static int playarea_inside(float x,float z,float r){return 1;}
static int door_walk(const float *a,const float *b){return 1;}
static void bank_clear_plan(int i,Bot *b){}
static void combat_tick(int i,Bot *b,void *s,int team){}
static void steer_towards(Bot *b,void *s,const float *p){b->fwd=1;}
static float soldier_yaw(void *s){return 3.14159f;}
static float wrap_pi(float x){return atan2f(sinf(x),cosf(x));}
static int hazard;
// Synthetic bin, wall and street at the saved map's heights.
static int ray_cast(const float *a,const float *b,float *hit,float *n){
    float z=a[2],y=a[1],wall=hazard==1?68.5f:67.f;
    if(a[2]==b[2]){
        if(hazard==2 && z<79)return 0;
        y=z>=80.0f && z<=80.41f?wall:z>80.41f && z<82.22f?65.6f:64.15f;
        if(hazard==3 && z>80.41f && z<82.22f && a[0]>-79.65f)y=64.15f;
        if((a[1]-y)*(b[1]-y)>0)return 0;
        if(n){n[0]=n[2]=0;n[1]=1;}
    }else{
        if(hazard==4 && y>67.5f)return 1;
        if((a[2]-80.41f)*(b[2]-80.41f)>0 || y>wall)return 0;
        z=80.41f;
        if(n){n[0]=n[1]=0;n[2]=1;}
    }
    if(hit){hit[0]=a[0];hit[1]=y;hit[2]=z;}
    return 1;
}
#include "beat_yard.inc"
#include "infantry_clearance.inc"

int main(void){
    BeatLane r;
    assert(beat_lane(ray_cast,-79.8f,&r));
    assert(beat_yard(g_levelKey,r.approach) && !beat_yard(g_levelKey,r.street));
    assert(!beat_yard("xp1_projects_Hostage0",r.approach));
    assert(!beat_yard("xp1_sawmill_TurfWarLarge0",r.approach));
    g_levelKey="xp1_projects_TurfWarLarge0";
    assert(beat_yard(g_levelKey,r.approach) && !beat_yard(g_levelKey,r.street));
    for(hazard=1;hazard<=3;hazard++)assert(!beat_lane(ray_cast,-79.8f,&r));
    hazard=0;assert(beat_lane(ray_cast,-79.8f,&r));
    assert(beat_arc_clear(ray_cast,r.approach,r.bin,r.bin[1]));
    assert(beat_arc_clear(ray_cast,r.bin,r.street,r.rim));
    assert(!beat_arc_clear(ray_cast,r.approach,r.street,r.rim));
    hazard=4;assert(!beat_arc_clear(ray_cast,r.bin,r.street,r.rim));hazard=0;

    Bot b={0};float p[3];memcpy(p,r.approach,12);
    b.spawnAt=300;
    assert(beat_exit_tick(0,&b,p,p,2,1000));
    assert(beatExit[0].jumping==1 && g_mx[0].vaultLand[1]==r.bin[1]);
    assert(beat_occupied(1,r.bin,1100));
    memcpy(p,r.bin,12);b.buttons=0;
    assert(beat_exit_tick(0,&b,p,p,2,1700) && !b.fwd && !b.action);
    assert(beat_exit_tick(0,&b,p,p,2,2200) && beatExit[0].jumping==2);
    assert(g_mx[0].vaultLand[2]==r.street[2]);
    memcpy(p,r.street,12);
    assert(beat_exit_tick(0,&b,p,p,2,3400) && !beatExit[0].active && g_vaultCount==2);
    memcpy(p,r.approach,12);b.spawnAt=3600;b.buttons=0;
    assert(beat_exit_tick(0,&b,p,p,2,4000));
    assert(beat_exit_tick(0,&b,p,p,2,5200) && !beatExit[0].active && g_vaultCount==3);
    b.spawnAt=5800;b.enemy=1;
    assert(!beat_exit_tick(0,&b,p,p,2,6000));
    assert(!confirmed_pane('?',1,0,0,1000) && !confirmed_pane('o',1,0,0,1000));
    assert(!confirmed_pane('n',1,0,0,1000) && !confirmed_pane('b',1,0,2000,1000));
    assert(confirmed_pane('b',1,0,0,1000));
    assert(!confirmed_pane('b',1,.6f,0,1000));
    // Wall starts at z=80.41. Check the 3 m barrel probe on either side of its limit.
    assert(barrel_clear(ray_cast,p,3.14159f,0,1.4f,12));
    p[2]=82.f;
    assert(!barrel_clear(ray_cast,p,3.14159f,0,1.4f,12));
    assert(barrel_clear(ray_cast,p,0,0,1.4f,12));
    float enemy[]={-79.8f,64.2f,80.31f};
    assert(!infantry_attack_clear(ray_cast,p,enemy,1.2f,1.4f));
    assert(!infantry_attack_clear(ray_cast,p,enemy,1.1f,1.1f));
    enemy[2]=83.f;assert(infantry_attack_clear(ray_cast,p,enemy,1.2f,1.4f));
    puts("Yard exit, landing confirmation, lane reservation and attack checks passed");
    return 0;
}
