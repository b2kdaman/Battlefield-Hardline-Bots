// Frozen per-frame occupancy. Distances in metres and durations in seconds.
#define HW_ACTORS 128
#define HW_BUCKETS 257
#define HW_TILE 48.f
typedef struct HotActor {
    void *vehicle;
    float p[3],yaw,rate,speed,width,nose;
    int bot,n;
    float path[BRAIN_PATH_MAX*3];
} HotActor;
typedef struct HotIndex {
    HotActor actors[HW_ACTORS];
    int head[HW_BUCKETS],next[HW_ACTORS],count;
    float fastest;
    unsigned frame;
} HotIndex;
typedef struct HotBox { float p[3],x,z; } HotBox;

static unsigned hw_bucket(int x,int z)
{
    return ((unsigned)x*73856093u ^ (unsigned)z*19349663u)%HW_BUCKETS;
}
static void hw_insert(HotIndex *idx)
{
    int k=idx->count++;
    HotActor *a=idx->actors+k;
    unsigned cell=hw_bucket((int)floorf(a->p[0]/HW_TILE),(int)floorf(a->p[2]/HW_TILE));
    idx->next[k]=idx->head[cell]; idx->head[cell]=k+1;
    idx->fastest=fmaxf(idx->fastest,a->speed);
}
static int hw_neighbours(const HotIndex *idx,const HotActor *me,float horizon,int *ids)
{
    // Include vehicles that can enter the stopping envelope during this sweep.
    float radius=16+(me->speed+idx->fastest)*horizon;
    unsigned char seen[HW_BUCKETS]={0};
    int n=0;
    for (int x=(int)floorf((me->p[0]-radius)/HW_TILE);x<=(int)floorf((me->p[0]+radius)/HW_TILE);x++)
        for (int z=(int)floorf((me->p[2]-radius)/HW_TILE);z<=(int)floorf((me->p[2]+radius)/HW_TILE);z++) {
            unsigned h=hw_bucket(x,z);
            if (seen[h]) continue;
            seen[h]=1;
            for (int id=idx->head[h];id;id=idx->next[id-1]) {
                const HotActor *a=idx->actors+id-1;
                if (a->vehicle!=me->vehicle && dist2d(a->p,me->p)<=16+(a->speed+me->speed)*horizon)
                    ids[n++]=id-1;
            }
        }
    return n;
}
static void hw_forecast(const HotActor *a,float metres,HotBox *box)
{
    float yaw=a->yaw;
    const float *p=a->p;
    if (a->n && metres>.01f) {
        for (int k=0;k<a->n;k++) {
            const float *q=a->path+3*k;
            float length=dist2d(p,q);
            if (length>.05f) {
                yaw=hw_bearing(p,q);
                if (metres<=length) {
                    for (int j=0;j<3;j++) box->p[j]=p[j]+(q[j]-p[j])*metres/length;
                    box->x=sinf(yaw); box->z=cosf(yaw);
                    return;
                }
                metres-=length;
            }
            p=q;
        }
    }
    float angle=a->n?0:a->rate*metres/fmaxf(.1f,a->speed);
    float arc=fabsf(angle)<.001f?metres:metres*2*sinf(angle*.5f)/angle;
    box->p[0]=p[0]+arc*sinf(yaw+.5f*angle); box->p[1]=p[1];
    box->p[2]=p[2]+arc*cosf(yaw+.5f*angle);
    box->x=sinf(yaw+angle); box->z=cosf(yaw+angle);
}
static int hw_overlap(const HotActor *a,const HotBox *u,const HotActor *b,const HotBox *v,float pad)
{
    if (fabsf(u->p[1]-v->p[1])>=2.6f) return 0;
    float x=u->p[0]-v->p[0],z=u->p[2]-v->p[2], reach=a->nose+b->nose+pad+2;
    if (x*x+z*z>reach*reach) return 0;
    float c=fabsf(u->x*v->x+u->z*v->z),s=fabsf(u->x*v->z-u->z*v->x);
    return fabsf(x*u->x+z*u->z)<=a->nose+c*b->nose+s*b->width+pad &&
           fabsf(x*u->z-z*u->x)<=a->width+c*b->width+s*b->nose+pad &&
           fabsf(x*v->x+z*v->z)<=b->nose+c*a->nose+s*a->width+pad &&
           fabsf(x*v->z-z*v->x)<=b->width+c*a->width+s*a->nose+pad;
}
static float hw_horizon(const HotActor *a,float brake)
{
    return fmaxf(2.f,hw_stop(a->speed,brake,a->nose+5)/fmaxf(3,a->speed)+.3f);
}
// Return distance at first shared occupancy, or a negative value if clear.
// Coasting assumes mild drag. Braking begins after input/observation delay.
static float hw_conflict(const HotActor *a,const HotActor *b,float horizon,float decel)
{
    float interval=fminf(.15f,1.8f/fmaxf(1,a->speed+b->speed));
    int steps=(int)ceilf(horizon/interval);
    for (int k=0;k<=steps;k++) {
        float t=horizon*k/steps, moving=fmaxf(0,t-.5f);
        if (decel>0) moving=fminf(moving,a->speed/decel);
        float dist=a->speed*(fminf(t,.5f)+moving)-.5f*decel*moving*moving;
        HotBox u,v;
        hw_forecast(a,dist,&u); hw_forecast(b,t*b->speed,&v);
        if (hw_overlap(a,&u,b,&v,.2f)) return dist;
    }
    return -1;
}
static int hw_yield(const HotActor *a,const HotActor *b,float distance)
{
    float dx=b->p[0]-a->p[0], dz=b->p[2]-a->p[2];
    float along=dx*sinf(a->yaw)+dz*cosf(a->yaw);
    float dot=cosf(b->yaw-a->yaw);
    if (dot>.75f && along<0) return 0; // the trailing car brakes
    if (b->bot<0 || fabsf(dot)>.75f || b->speed<1) return 1;
    // A deterministic tie break, except when the collision is imminent.
    return distance<fmaxf(4,a->speed*.7f) || a->bot>b->bot;
}
