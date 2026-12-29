#include "approach_grid.inc"
typedef struct FlagAccess {
    ApproachSet set;
    unsigned grid;
    void *cp;
    ULONGLONG retry;
    float groundY;
} FlagAccess;
static FlagAccess accessPoints[MAX_CPS];
static int approach_supported(const float *p)
{
    float a[]={p[0],p[1]+.45f,p[2]},b[]={p[0],p[1]-.45f,p[2]},h[3],n[3];
    if(!playarea_inside(p[0],p[2],0) || !ray_cast(a,b,h,n) || n[1]<.65f || last_hit_is_water())return 0;
    a[1]=h[1]+.16f;b[1]=h[1]+1.9f;
    return !ray_cast(a,b,NULL,NULL);
}
static void access_survey(int f,const FlagInfo *fi)
{
    static unsigned workFrame=~0u;
    FlagAccess *a=accessPoints+f;
    if(!g_nav || g_navBuilding || g_nav->phase!=2 || !g_rayCaster)return;
    ULONGLONG now=now_ms();
    if(a->cp==g_cps[f] && a->grid==g_nav->serial && now<a->retry && fabsf(a->groundY-fi->pos[1])<.35f)return;
    if(workFrame==H->frame)return;
    workFrame=H->frame;
    a->groundY=fi->pos[1];a->cp=g_cps[f];a->grid=g_nav->serial;
    approach_build(g_nav,fi->pos,fi->radius,approach_supported,&a->set);
    a->retry=now+(a->set.count?45000:3500);
    if(a->set.count){
        float *p=a->set.point[0];
        H->log("access: flag %d at %.1f %.1f %.1f has %d approaches, first %.1f %.1f %.1f",f,fi->pos[0],fi->pos[1],fi->pos[2],a->set.count,p[0],p[1],p[2]);
    }
}
static int access_count(int f)
{
    FlagAccess *a=accessPoints+f;
    return g_nav && !g_navBuilding && a->grid==g_nav->serial && a->cp==g_cps[f]?a->set.count:0;
}
static const float *access_target(int f,int index)
{
    int n=access_count(f);
    return n?accessPoints[f].set.point[index%n]:g_fi[f].pos;
}

#include "entrance_memory.inc"
static EntranceMemory entrance[MAX_BOTS];
static EntranceMemory *entrance_state(Bot *b,int f)
{
    EntranceMemory *m=entrance+(b-g_bot);
    if(m->life!=b->spawnAt || m->flag!=f || m->serial!=g_nav->serial || m->survey!=accessPoints[f].retry){
        memset(m,0,sizeof *m);
        m->life=b->spawnAt;m->flag=f;m->serial=g_nav->serial;m->survey=accessPoints[f].retry;
    }
    return m;
}
static const float *foot_entry(Bot *b,int f)
{
    if(b->inVehicle || access_count(f)<2)return access_target(f,0);
    return access_target(f,entrance_state(b,f)->choice);
}
static int change_entrance(Bot *b,const float *p,ULONGLONG t)
{
    int f=b->targetFlag;
    if(f<0 || f>=g_cpCount || b->inVehicle || b->takingAt || !g_fi[f].ok ||
       access_count(f)<2 || in_area(p,g_fi+f,.75f))return 0;
    EntranceMemory *m=entrance_state(b,f);
    const float *old=access_target(f,m->choice);
    if(dist2d(old,b->target)>1 || fabsf(old[1]-b->target[1])>1)return 0;
    int before=m->choice,idx=entrance_choose(m,access_count(f),t,1);
    if(idx==before)return 0;
    memcpy(b->target,access_target(f,idx),12);
    b->planAt=0;b->fixedDetourUntil=t+4200;
    static unsigned count;
    if(count++<60)H->log("access: alternate entrance %d for flag %d, slot %d",idx,f,(int)(b-g_bot));
    return 1;
}
