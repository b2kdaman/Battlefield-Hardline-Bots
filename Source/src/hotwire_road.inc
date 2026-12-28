// A rolling lane is independent of the objective icon list. Each proposal
// lives outside Bot.path until connected to the last committed waypoint.
typedef struct HotRoad {
    const NavGrid *grid;
    const unsigned char *mask, *risk;
    const HotDrive *driver;
    DriveShape shape;
    int probes;
    const unsigned char *clearance;
} HotRoad;
typedef struct HotLeg {
    float p[3], yaw, score, tangent;
    int checkTracks;
} HotLeg;
#define HW_STEP 11.f
#define HW_HORIZON 6

static int hw_cell(const HotRoad *road,float x,float y,float z,float tolerance)
{
    int cell=nav_cell_index(road->grid,x,z);
    if (cell<0) return -1;
    int pick=-1;
    for (int k=cell*NAV_LAYERS;k<(cell+1)*NAV_LAYERS;k++) {
        float h=road->grid->height[k];
        if (!road->mask[k] || road->mask[k]==5 || !(fabsf(h-y)<tolerance)) continue;
        tolerance=fabsf(h-y); pick=k;
    }
    return pick;
}

static int hw_step(HotRoad *road,const HotLeg *a,float offset,HotLeg *q)
{
    if (road->probes<=0) return 0;
    --road->probes;
    q->tangent=hw_tangent(road->shape,offset);
    if (a->tangent+q->tangent>HW_STEP-.5f) return 0;
    float yaw=q->yaw=wrap_pi(a->yaw+offset), x=sinf(yaw),z=cosf(yaw);
    q->checkTracks=0;
    float y=a->p[1], merit=12*cosf(offset)-3*q->tangent;
    // Sample the centre and both wheel tracks on this surface. The final
    // connectivity test follows grid edges, including on a slope.
    for (int k=1;k<=5;k++) {
        float u=k*(HW_STEP/5);
        q->p[0]=a->p[0]+x*u; q->p[2]=a->p[2]+z*u;
        int node=hw_cell(road,q->p[0],y,q->p[2],k==1 ? 2.2f : 1.45f);
        if (node<0) return 0;
        y=q->p[1]=road->grid->height[node];
        for (int side=-1;side<=1;side+=2) {
            float w=side*road->shape.halfWidth;
            float sx=q->p[0]+z*w,sz=q->p[2]-x*w;
            if (hw_cell(road,sx,y,sz,1.15f)>=0) continue;
            // The centre mask is already eroded for a whole vehicle.
            // A wheel may touch a walkable boundary cell, but only with
            // an additional physical check of both tracks before commit.
            int cell=nav_cell_index(road->grid,sx,sz), supported=0;
            if (cell<0 || !road->clearance) return 0;
            for (int j=cell*NAV_LAYERS;j<(cell+1)*NAV_LAYERS;j++) {
                unsigned flags=road->grid->flags[j];
                if ((flags&NAV_WALKABLE) && !(flags&NAV_WATER) && road->clearance[j]==0 &&
                    road->mask[j]!=5 && fabsf(road->grid->height[j]-y)<.8f) supported=1;
            }
            if (!supported) return 0;
            q->checkTracks=1; merit-=2;
        }
        merit+=road->mask[node]==6 ? 6.f : road->mask[node]==2 ? -2.f : 0.f;
        if (road->risk) merit-=road->risk[node]*1.5f;
    }
    for (int k=0;k<6 && k<road->driver->visits;k++)
        if (fabsf(q->p[1]-road->driver->recent[k][1])<3 && dist2d(q->p,road->driver->recent[k])<9)
            merit-=30;
    if (fabsf(q->p[1]-a->p[1])>4.5f || !nav_direct_route(road->grid,NULL,a->p,q->p)) return 0;
    q->score=merit;
    return 1;
}

// One-step steering choices in open lanes. Spend the extra look-ahead
// only on departures, blocked straights and tight corners.
static int hw_next(HotRoad *road,const HotLeg *from,HotLeg *out,int difficult,int bias)
{
    static const float turns[]={0,.22f,-.22f,.4f,-.4f,.085f,-.085f,.78f,-.78f,1.06f,-1.06f,1.2f,-1.2f,1.4f,-1.4f};
    static const float exits[]={0,.4f,-.4f,.78f,-.78f,1.4f,-1.4f,1.2f,-1.2f};
    float best=-1e9f;
    int found=0;
    for (int k=0;k<(difficult ? 15 : 5) && road->probes>0;k++) {
        HotLeg candidate;
        float turn=turns[k]*(bias<0 ? -1.f : 1.f);
        if (!hw_step(road,from,turn,&candidate)) {
            if (k==0) difficult=1;
            continue;
        }
        float merit=candidate.score+(bias && turn*bias>.2f ? 9.f : 0.f);
        if (difficult) {
            float exit=-70;
            for (int j=0;j<9 && (j<5 || exit<0);j++) {
                HotLeg next;
                if (!hw_step(road,&candidate,exits[j],&next)) continue;
                float value=10+next.score*.55f;
                // A sharp exit uses most of the shared segment. Look one
                // step beyond it to avoid committing to a dead-end bend.
                if (j>=5) {
                    HotLeg beyond;
                    int clear=0;
                    for (int m=0;m<5 && !clear;m++)
                        clear=hw_step(road,&next,exits[m],&beyond);
                    value+=clear ? 18 : -30;
                }
                exit=fmaxf(exit,value);
            }
            merit+=exit;
        }
        if (merit>best) { best=merit; *out=candidate; found=1; }
    }
    return found && best>-42;
}

// Return the safe prefix. A sharp second turn on a short connecting road
// can make even individually reachable waypoints impossible for a tanker.
static int hw_prefix(const float *pos,float yaw,DriveShape shape,const float *path,int n)
{
    const float *a=pos;
    float prev=0, previousLength=0;
    for (int k=0;k<n;k++) {
        const float *p=path+3*k;
        float len=dist2d(a,p);
        if (fabsf(a[1]-p[1])>.65f+.4f*len) return k;
        if (len<.5f) continue;
        float direction=hw_bearing(a,p);
        float turn=fabsf(wrap_pi(direction-yaw));
        if (!previousLength && turn>1.6f) return 0;
        float tangent=hw_tangent(shape,turn);
        if (previousLength && prev+tangent>previousLength+.25f) return k-1;
        prev=tangent; previousLength=len; yaw=direction; a=p;
    }
    return n;
}
