// Integration test for persisted demonstrations using synthetic ground, a
// forward obstacle and an occupied or vacant landing. No live game needed.
#include <windows.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <time.h>
#include <string.h>
#define MAX_BOTS 4
#define BTN_FIRE 1
#define BTN_INTERACT 2
#define BTN_JUMP 4
typedef struct {unsigned serial;} Grid;
typedef struct {int onFootRoute,action,takingAt,doorCross,buttons;const char *why;} Bot;
static Grid grid={1},*g_nav=&grid;
static struct {ULONGLONG vaultUntil;}g_mx[MAX_BOTS];
static struct {void (*log)(const char *,...);} logger={0},*H=&logger;
static int g_navBuilding,g_rayCaster=1,g_playerCount,g_humanVaults,links,blocked,learnt;
static float g_lastHitDist,g_lastLand[3],landing[]={0,0,2.7f};
static void *g_players[]={landing},*g_learn;
static char g_levelKey[64];
static int approach_supported(const float *p){return !blocked && fabsf(p[1])<.1f;}
static int nav_fixed_wall_blocks(const float *a,const float *b){return 0;}
static float dist2d(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
static int low_obstacle(const float *a,float dx,float dz,float length,float *h){
    *h=1;g_lastHitDist=1;memcpy(g_lastLand,landing,12);return dz>.9f && length>1;
}
static void nav_add_link(Grid *g,const float *a,const float *b,float cost){links++;assert(b[2]>a[2]);}
static void log_stub(const char *fmt,...){}
#define BL_FOOT 1
static int bl_note_stuck(void *g,int type,const float *a,float *d,long t){return 0;}
static void bl_note_result(void *g,int k,int a,int b,long t){learnt++;}
static void *bot_soldier(void *s){return s;}
static float *soldier_pos(void *s){return s;}
static float soldier_yaw(void *s){return 0;}
static void movement_force_vault(int i,Bot *b,ULONGLONG t){g_mx[i].vaultUntil=t+1300;}
#include "crossing.inc"
#include "crossing_runtime.inc"
int main(void){
    // Never open, truncate or delete a game file. Work inside an exclusively
    // created test directory in the caller's current directory.
    char root[MAX_PATH],tmp[MAX_PATH],file[180];
    DWORD len=GetCurrentDirectoryA(sizeof root,root);assert(len && len<sizeof root);
    snprintf(tmp,sizeof tmp,"crossing-test-%lu-%llu",GetCurrentProcessId(),GetTickCount64());
    assert(CreateDirectoryA(tmp,NULL) && SetCurrentDirectoryA(tmp));
    assert(CreateDirectoryA("Thugbot_learned",NULL));
    strcpy(g_levelKey,"fixture_TurfWarLarge0");H->log=log_stub;
    crossing_tick();
    CrossingTrace tr={0};Crossing c;float a[3]={0},peak[]={0,1,1},after[]={0,0,4};
    assert(!crossing_sample(&tr,a,peak,250,0,&c));
    assert(!crossing_sample(&tr,peak,landing,500,1,&c));
    assert(crossing_sample(&tr,landing,after,750,1,&c));
    crossing_learn(&c);crossing_learn(&c);
    assert(crossingCount==1 && g_humanVaults==1 && learnt==1);
    crossing_path(file,sizeof file);assert(GetFileAttributesA(file)!=INVALID_FILE_ATTRIBUTES);
    crossing_tick();assert(links==1);
    grid.serial++;memset(crossings,0,sizeof crossings);crossing_tick();
    assert(crossingCursor==1 && links==2 && dist2d(crossings[0].b,landing)<.01f);
    Bot bot={1};
    g_playerCount=1;crossing_replay(0,&bot,a,a,after,1000);assert(!g_mx[0].vaultUntil);
    g_playerCount=0;crossing_replay(0,&bot,a,a,after,1250);assert(g_mx[0].vaultUntil==2550);
    blocked=1;grid.serial++;crossing_tick();assert(crossingCount==0 && links==2);
    assert(DeleteFileA(file) && RemoveDirectoryA("Thugbot_learned"));
    assert(SetCurrentDirectoryA(root) && RemoveDirectoryA(tmp));
    puts("PASS crossing confirmation, deduplication, persistence, revalidation, blocked landing and replay");
    return 0;
}
