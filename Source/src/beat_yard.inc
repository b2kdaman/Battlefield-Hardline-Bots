#include "beat_exit.inc"

typedef struct BeatExit {
    void *life;
    ULONGLONG round,spawn,check,deadline,until;
    int jumping,active;
    BeatLane lane;
} BeatExit;
static BeatExit beatExit[MAX_BOTS];

static int beat_occupied(int i,const float *spot,ULONGLONG t)
{
    for(int j=0;j<H->botCount;j++){
        BeatExit *other=beatExit+j;
        if(i!=j && other->active && other->round==roundStarted && t<other->deadline &&
           fabsf(other->lane.bin[0]-spot[0])<1.35f)return 1;
    }
    for(int j=0;j<g_playerCount;j++){
        void *s=bot_soldier(g_players[j]);
        if(!s || s==beatExit[i].life)continue;
        const float *p=soldier_pos(s);
        if(fabsf(p[1]-spot[1])<1.4f && dist2d(p,spot)<.88f)return 1;
    }
    return 0;
}

// Reserve a reachable lane briefly. Normal navigation remains available
// when a vehicle, another soldier or debris blocks all three approaches.
static int beat_pick(int i,BeatExit *e,const float *p,int up,ULONGLONG t)
{
    static const float bins[]={-79.8f,-83.8f,-75.8f};
    float best=1e6f;
    for(int k=0;k<3;k++){
        float x=bins[k];
        if(fabsf(p[0]-x)>(up?1.45f:11.f))continue;
        BeatLane r;
        if(!beat_lane(ray_cast,x,&r) || beat_occupied(i,r.bin,t) || beat_occupied(i,r.street,t) ||
           vehicle_near(r.street,1.3f) || !playarea_inside(x,r.street[2],.25f))continue;
        float score=dist2d(p,up?r.bin:r.approach);
        if(score>=best || (up && fabsf(p[1]-r.bin[1])>.35f))continue;
        if(!up && (beat_occupied(i,r.approach,t) || !door_walk(p,r.approach)))continue;
        best=score;e->lane=r;
    }
    return best<1e6f;
}

static int beat_exit_tick(int i,Bot *b,void *life,const float *p,int team,ULONGLONG t)
{
    BeatExit *e=beatExit+i;
    MoveX *m=g_mx+i;
    if(e->life!=life || e->spawn!=b->spawnAt || e->round!=roundStarted){
        memset(e,0,sizeof *e);e->life=life;e->spawn=b->spawnAt;e->round=roundStarted;
    }
    if(e->jumping){
        // Release forward as the carry reaches the bin. Running through
        // the landing would push the bot against the wall before jump two.
        b->fwd=b->strafe=b->turn=b->pitch=0;b->action=0;
        b->why=e->jumping==1?"climbing onto a bin":"vaulting the yard wall";
        if(t<m->jumpUntil){b->fwd=1;b->buttons|=BTN_JUMP|BTN_SPRINT;b->action=PP_ACT_JUMP;}
        if(t<e->until)return 1;
        int first=e->jumping==1;
        e->jumping=0;
        m->vaultUntil=m->jumpUntil=0;memset(m->vaultLand,0,sizeof m->vaultLand);
        int landed=first ? dist2d(p,e->lane.bin)<.9f && fabsf(p[1]-e->lane.bin[1])<.35f :
                         p[2]<79.85f && fabsf(p[1]-e->lane.street[1])<.55f;
        H->log("yard exit: bot %d %s %s at %.1f %.1f %.1f",i,first?"bin":"street",
               landed?"landed":"missed",p[0],p[1],p[2]);
        if(!first || !landed){
            e->active=0;e->check=t+(landed?8000:2200);
            bank_clear_plan(i,b);b->fixedDetourUntil=t+4500;b->directAt=0;
            return 1;
        }
    }
    if(!beat_yard(g_levelKey,p) || b->target[2]>=80 || b->targetFlag<0 ||
       b->enemy || g_fight[i].state!=CS_IDLE || g_gear[i].kind!=GS_NONE ||
       b->doorId || b->doorCross || b->openingUntil || b->brStage ||
       b->takingAt || b->seatedSince || t<m->vaultUntil || t<m->runupUntil){
        e->active=0;return 0;
    }
    int up=p[1]>65.05f && p[2]<82.1f;
    if(!e->active){
        if(t<e->check)return 0;
        e->check=t+700+i%7*40;
        if(!beat_pick(i,e,p,up,t))return 0;
        e->deadline=t+6500;e->active=1;
        bank_clear_plan(i,b);b->retreatUntil=b->unstickUntil=b->exploreUntil=b->slideUntil=0;
    }
    BeatLane *r=&e->lane;
    if(t>=e->deadline || (!up && t>=e->check && !door_walk(p,r->approach))){
        e->active=0;e->check=t+1800;return 0;
    }
    if(t>=e->check)e->check=t+250;
    const float *to=up?r->street:r->bin;
    int approach=!up && dist2d(p,r->approach)>.55f;
    steer_towards(b,life,approach?r->approach:to);
    combat_tick(i,b,life,team);
    if(b->enemy || g_fight[i].state!=CS_IDLE || g_gear[i].kind!=GS_NONE ||
       b->action || (b->buttons&(BTN_FIRE|BTN_INTERACT|BTN_MELEE))){
        e->active=0;return 1;
    }
    b->why="lining up at the yard exit";
    if(approach)return 1;
    b->fwd=b->strafe=0;
    float yaw=atan2f(to[0]-p[0],to[2]-p[2]);
    if(fabsf(wrap_pi(yaw-soldier_yaw(life)))>.35f)return 1;
    BeatLane fresh;
    if(!beat_lane(ray_cast,r->bin[0],&fresh) || beat_occupied(i,to,t) || vehicle_near(to,1.2f) ||
       (up && (dist2d(p,r->bin)>1.4f || fabsf(p[1]-fresh.bin[1])>.35f)) ||
       !beat_arc_clear(ray_cast,p,up?fresh.street:fresh.bin,up?fresh.rim:fresh.bin[1])){
        e->active=0;e->check=t+1200;return 0;
    }
    *r=fresh;
    e->jumping=up?2:1;e->until=t+1180;e->deadline=t+3250;
    m->jumpFrom=t;m->jumpUntil=t+260;m->vaultUntil=e->until;
    m->vaultTop=p[1];m->jumpTop=(up?r->rim:r->bin[1])-p[1];
    m->vaultDir[0]=sinf(yaw);m->vaultDir[1]=cosf(yaw);
    memcpy(m->vaultLand,to,12);memcpy(m->vaultFrom,p,12);
    m->waterJump=m->blind=m->hadZoom=0;m->jumpDist=dist2d(p,to);
    g_jumpUsed[i]=g_jumpMode==3?(int)(m->vaults%3):g_jumpMode;m->vaults++;g_vaultCount++;
    b->buttons=BTN_JUMP|BTN_SPRINT;b->action=PP_ACT_JUMP;b->fwd=1;b->turn=b->pitch=0;
    return 1;
}
