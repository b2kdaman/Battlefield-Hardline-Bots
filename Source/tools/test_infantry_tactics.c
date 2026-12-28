// Production combat decisions against a mock roster, grid and physics.
#include <math.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
typedef unsigned long long ULONGLONG;
enum { MAX_BOTS=4, CS_FIGHT=1, CS_COVER_HOLD=3,
       BTN_CROUCH=1,BTN_FIRE=2,BTN_ZOOM=4,BTN_SPRINT=8,OFF_PLAYER_NAME=0 };
typedef struct {
    int visible,state,partner;
    ULONGLONG seenAt,firstSeenAt,burstEnd,pauseEnd,flankUntil,supportUntil,anchorAt,
        hurtAt,boundAt,stepAt,lastFireAt,grenadeCheck,peekNext,firedPeek,peekEnd,relocateUntil;
    void *target;
    float anchor[3],threat[3],flank[3],goal[3],aimH,hp;
} Fight;
typedef struct {
    void *player;
    int inVehicle,brStage,doorId,openingUntil,seatedSince,alive,buttons,npts,action;
    float lastPos[3],turn,fwd,strafe;
    const char *why;
} Bot;
typedef struct {int team; float p[3];} Player;
static Player roster[]={{1,{0,0,0}},{1,{5,0,0}},{2,{0,0,24}},{2,{1,0,24}}};
static void *g_players[]={roster,roster+1,roster+2,roster+3};
static void output(const char *s,...){}
static struct {int botCount; void *bots[2]; void (*log)(const char *,...);} host={2,{roster,roster+1},output},*H=&host;
#include "bot_skill.inc"
static Bot g_bot[MAX_BOTS];
static Fight g_fight[MAX_BOTS];
static int g_nav=1,g_navBuilding,g_playerCount=4;
static int clear=1,walk=1,sight=1,grouped=1,cover=1;
static ULONGLONG clockMs;
#define FIELD(p,o,type) (*(type*)(p))
static ULONGLONG now_ms(void){return clockMs;}
static float dist2d(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
static int squad_leader(int i){return grouped?0:i;}
static int nav_snap(int g,float x,float y,float z,float *p){p[0]=x;p[1]=y;p[2]=z;return 1;}
static int foot_connector(const float *a,const float *b){return walk;}
static int sees(const float *a,const float *b){return sight;}
static int clear_line(const float *a,const float *b){return clear;}
static void *bot_soldier_raw(void *p){return p;}
static void *bot_soldier(void *p){return p;}
static int player_alive_enemy(void *p,int team){return ((Player*)p)->team!=team;}
static int player_present(void *p){return !!p;}
static const float *soldier_pos(void *s){return ((Player*)s)->p;}
static float soldier_yaw(void *s){return 0;}
static float wrap_pi(float a){return atan2f(sinf(a),cosf(a));}
static float turn_input(float a,float b,float k){return (a-b)*k;}
static void steer_towards(Bot *b,void *s,const float *q){b->fwd=1;}
static void fight_set(int i,Fight *f,int state){f->state=state;}
static int go_cover(int i,Fight *f,void *s,const char *why){return cover;}
#include "infantry_tactics.inc"
#include "infantry_cover.inc"
#include "infantry_grenades.inc"

static void contacts(void)
{
    Fight f={0};
    Player enemy=roster[2];
    remember_contact(&f,&enemy,enemy.p,1,1000);
    enemy.p[2]=12;
    remember_contact(&f,&enemy,enemy.p,0,1300);
    assert(!f.visible && f.threat[2]==24 && f.seenAt==1000);
    assert(fresh_contact(&f,4999) && !fresh_contact(&f,5000));
    remember_contact(&f,&enemy,enemy.p,2,5100);
    assert(f.visible && f.threat[2]==12 && f.firstSeenAt==5100 && f.aimH==1.5f);
}
static void pair(void)
{
    for(int i=0;i<2;i++) {
        Bot *b=g_bot+i; Fight *f=g_fight+i;
        b->alive=1; b->player=roster+i; memcpy(b->lastPos,roster[i].p,12);
        f->hp=100; f->state=CS_FIGHT;
        remember_contact(f,roster+2,roster[2].p,1,1000);
        remember_contact(f,roster+2,roster[2].p,1,2500);
        f->lastFireAt=2400;
    }
    Fight *f=g_fight; Bot *b=g_bot;
    assert(hunt_contact(0,1,roster[0].p,2600)==f->threat);
    assert(!hunt_contact(0,2,roster[0].p,2600));
    assert(!hunt_contact(0,1,roster[0].p,6600));
    f->seenAt=0;
    assert(hunt_contact(0,1,roster[0].p,2600)==g_fight[1].threat);
    f->seenAt=2500;
    grouped=0; assert(!squad_bound(0,b,f,roster,1,2500));
    grouped=1; f->boundAt=0; walk=0;
    assert(!squad_bound(0,b,f,roster,1,2500));
    walk=1; f->boundAt=0; b->buttons=BTN_FIRE;
    assert(squad_bound(0,b,f,roster,1,2500) && fabsf(f->flank[0])>=5 && !(b->buttons&BTN_FIRE));
    assert(f->flankUntil==g_fight[1].supportUntil && f->flankUntil>2500);
    assert(!squad_bound(1,b+1,f+1,roster+1,1,2500));
    assert(support_lane(roster[0].p,roster[2].p,roster[1].p));
    float crossing[]={0,0,10};
    assert(!support_lane(roster[0].p,roster[2].p,crossing));
    walk=0; assert(!squad_bound(0,b,f,roster,1,2850));
    assert(!f->flankUntil && !g_fight[1].supportUntil); walk=1;
}
static void reviving(void)
{
    float casualty[]={1,0,2};
    assert(revive_risk(0,1,casualty,2600)==2);
    clear=0; assert(!revive_risk(0,1,casualty,2600));
    clear=1; assert(revive_risk(0,1,casualty,4000)==1);
    assert(!revive_risk(0,1,casualty,6000));
    g_fight[0].hurtAt=5500; assert(revive_risk(0,1,casualty,6000)==2);
}
static void grenades(void)
{
    Fight *f=g_fight;
    clockMs=3700;
    remember_contact(f,roster+2,roster[2].p,1,clockMs);
    assert(entrenched(f,clockMs));
    sight=0; assert(!seen_cluster(1,roster[0].p,f->threat));
    sight=1; assert(seen_cluster(1,roster[0].p,f->threat));
    g_playerCount=3;
    clear=0; grenade_consider(0,g_bot,f,roster,1,1); assert(!g_nadeUntil[0]);
    clear=1; clockMs+=550; grenade_consider(0,g_bot,f,roster,1,1);
    assert(g_nadeUntil[0]>clockMs && g_nadeAt[0][2]==24);
    clockMs+=800;
    assert(grenade_tick(0,g_bot,roster) && g_bot[0].action==PP_ACT_GRENADE);
    g_bot[0].action=0; roster[1].p[2]=23;
    assert(!grenade_tick(0,g_bot,roster) && !g_bot[0].action && !g_nadeUntil[0]);
}
static void peeking(void)
{
    Fight f={0}; Bot b={0}; b.buttons=BTN_FIRE|BTN_SPRINT;
    float p[]={0,5,0};
    assert(!enter_cover(0,&b,&f,p,1000));
    p[1]=0; assert(enter_cover(0,&b,&f,p,1000));
    assert(f.state==CS_COVER_HOLD && f.peekNext==5000 && b.buttons==BTN_CROUCH);
    f.firedPeek=5150; f.peekEnd=6400; b.npts=2;
    assert(!after_peek(0,&b,&f,roster,6200));
    cover=-1; assert(after_peek(0,&b,&f,roster,6500) && f.firedPeek);
    cover=1; assert(after_peek(0,&b,&f,roster,6600) && !f.firedPeek && !b.npts && f.relocateUntil>6600);
}
int main(void)
{
    for (int j=0;j<MAX_BOTS;j++) skill_update(j,NULL,2,0);
    contacts(); pair(); reviving(); grenades(); peeking();
    puts("Sight memory, squad fire and movement, revive safety, throws and cover transitions passed");
    return 0;
}
