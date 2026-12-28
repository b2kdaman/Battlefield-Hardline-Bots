static void veh_velocity(void *v,const float *q,ULONGLONG t,float *w);
static int veh_seat_guess(const char *nm);
static int veh_occupants(void *v);

static int car_destination(const float *want,int component,float *out)
{
    return road_point(want,11,component,0,NULL,out,0)>=0 &&
        fabsf(out[1]-want[1])<3 && dist2d(want,out)<12 &&
        !road_conflict(want,out,1,now_ms());
}

// Reserve distinct approaches. A waist-high barrier can conceal passengers
// on foot while leaving a roof gun a sightline to the objective.
static int car_drop(int i,CarOrders *c,const float *p,const float *flag,int component,ULONGLONG t)
{
    float angle=atan2f(p[0]-flag[0],p[2]-flag[2]), best=1e6f;
    int others=0;
    for (int j=0;j<H->botCount;j++) {
        CarOrders *o=&g_drv[j].orders;
        if (j!=i && g_drv[j].veh && o->team==c->team && o->flag==c->flag &&
            o->order==CAR_DROP && t<o->until) others++;
    }
    if (!others && !c->hasCrew) {
        for (int j=0;j<H->botCount;j++) {
            CarOrders *o=&g_drv[j].orders;
            if (j!=i && g_drv[j].veh && o->team==c->team && o->flag==c->flag &&
                t<o->scanAt+1000) { others++; break; }
        }
        if (!others) return 0;
    }
    for (int k=0;k<5;k++) {
        float a=angle+(k%2?1:-1)*((k+1)/2)*.74f;
        float want[]={flag[0]+20*sinf(a),flag[1],flag[2]+20*cosf(a)}, q[3];
        if (!car_destination(want,component,q) || dist2d(q,flag)>29 || dist2d(q,flag)<10) continue;
        float gap=100;
        for (int j=0;j<H->botCount;j++) {
            CarOrders *o=&g_drv[j].orders;
            if (j!=i && g_drv[j].veh && o->team==c->team && o->flag==c->flag &&
                o->order==CAR_DROP && t<o->until) gap=fminf(gap,dist2d(q,o->goal));
        }
        float low[]={q[0],q[1]+1,q[2]}, high[]={q[0],q[1]+2.5f,q[2]};
        float source[]={flag[0],flag[1]+1.5f,flag[2]};
        int cover=!clear_line(low,source), gunLine=clear_line(high,source);
        float score=drop_score(dist2d(p,q),gap,cover,gunLine,c->hasCrew);
        if (score<best) {
            best=score; memcpy(c->goal,q,12);
            c->protectedDrop=cover;
        }
    }
    return best<1e6f;
}

static int car_retreat(CarOrders *c,const float *p,const float *front,int component)
{
    float yaw=atan2f(p[0]-front[0],p[2]-front[2]);
    float best=-1e6f;
    for (int k=0;k<5;k++) {
        float a=yaw+(k%2?1:-1)*((k+1)/2)*.55f;
        float want[]={p[0]+42*sinf(a),p[1],p[2]+42*cosf(a)}, q[3];
        if (!car_destination(want,component,q)) continue;
        float gain=dist2d(q,front)-dist2d(p,front);
        if (gain<14) continue;
        float eye[]={q[0],q[1]+1.3f,q[2]}, src[]={front[0],front[1]+1.5f,front[2]};
        float score=gain+(clear_line(eye,src)?0:35);
        if (score>best) { best=score; memcpy(c->goal,q,12); }
    }
    return best>0;
}

static int car_intercept(CarOrders *c,void *v,const float *p,const float *goal,
                         int component,ULONGLONG t,float *result)
{
    float best=115;
    int found=0, rays=0;
    for (int j=0;j<g_playerCount && rays<5;j++) {
        void *pl=g_players[j];
        int team=FIELD(pl,OFF_PLAYER_TEAM,int), seat=-1;
        if (!team || team==c->team) continue;
        void *other=player_vehicle(pl,&seat);
        if (!other || other==v || seat || name_is_air(vehicle_name(other)) || is_boat_name(vehicle_name(other))) continue;
        const float *q=veh_pos(other);
        if (!q) continue;
        float gap=dist2d(p,q);
        if (gap<18 || gap>=best || fabsf(p[1]-q[1])>6) continue;
        float dx=(q[0]-p[0])/gap,dz=(q[2]-p[2])/gap;
        float eye[]={p[0]+dx*3,p[1]+1.8f,p[2]+dz*3}, end[]={q[0]-dx*2,q[1]+1.4f,q[2]-dz*2};
        rays++;
        if (!clear_line(eye,end)) continue;
        memcpy(c->hostile,q,12); c->visibleUntil=t+850;
        float vel[2],want[3],out[3];
        veh_velocity(other,q,t,vel);
        if (!intercept_point(p,q,vel,16,want) ||
            (c->flag>=0 && dist2d(want,goal)>dist2d(p,goal)+15) ||
            !car_destination(want,component,out)) continue;
        // Offer a gunner a lateral firing position rather than driving
        // into the target's rear bumper. Test both verges on this deck.
        if (c->hasCrew) {
            float len=hypotf(vel[0],vel[1]);
            for (int side=-1;side<=1;side+=2) {
                float flank[]={want[0]-vel[1]*side*13/len,want[1],want[2]+vel[0]*side*13/len};
                float lane[3];
                if (!car_destination(flank,component,lane) || dist2d(lane,want)<9 ||
                    dist2d(lane,p)<12 || dist2d(lane,p)>dist2d(out,p)+10) continue;
                float gun[]={lane[0],lane[1]+2.4f,lane[2]};
                if (clear_line(gun,end)) { memcpy(out,lane,12); break; }
            }
        }
        best=gap; memcpy(result,out,12); found=1;
    }
    return found;
}

static void car_change(int i,Bot *b,Drive *d,int order,ULONGLONG until)
{
    CarOrders *c=&d->orders;
    c->order=order; c->until=until;
    b->npts=b->wp=0; b->planAt=0;
    nav_cancel_path(i);
    d->onNet=d->onLine=d->finalRun=d->queueing=d->journey.count=0;
    d->roadGoal[0]=0; d->queueSince=d->watchAt=d->noRouteSince=d->previewAt=0;
    roadWait[i]=-1;
}

static void car_tactics(int i,Bot *b,Drive *d,void *v,const float *p,int team,ULONGLONG t,int special)
{
    CarOrders *c=&d->orders;
    float hp=veh_hp_frac(v);
    if (c->hp>hp+.005f) c->evadeUntil=t+2400;
    c->hp=hp;
    int old=c->order;
    if (old && (special || t>=c->until || c->team!=team ||
        (old!=CAR_WITHDRAW && c->flag!=b->targetFlag) ||
        (old==CAR_INTERCEPT && (t>=c->visibleUntil || dist2d(p,c->goal)<11)) ||
        (old==CAR_WITHDRAW && hp>.55f))) {
        if (old==CAR_INTERCEPT) c->chaseAfter=t+10000;
        car_change(i,b,d,CAR_ROUTE,0);
        c->scanAt=t+800;
    }
    if (special) return;
    if (t>=c->scanAt && g_nav && !g_navBuilding) {
        c->scanAt=t+500+(i%5)*30;
        c->team=team; c->flag=b->targetFlag; c->hasCrew=veh_occupants(v)>1;
        float range=dist2d(p,b->target);
        if (c->order!=CAR_WITHDRAW && (hp<.28f || (c->order!=CAR_DROP &&
            ((c->flag>=0 && range>30 && range<105) || c->hasCrew || jobs_mode()==MJ_HOT)))) {
            float start[3],next[3];
            int node=road_point(p,9,-1,0,NULL,start,0);
            int component=node>=0 && g_roadComponent?g_roadComponent[node]:-1;
            if (node>=0 && hp<.28f) {
                const float *front=t<c->visibleUntil?c->hostile:b->target;
                if (car_retreat(c,p,front,component)) car_change(i,b,d,CAR_WITHDRAW,t+17000);
            } else if (node>=0 && c->flag>=0 && range>30 && range<105 &&
                car_drop(i,c,p,b->target,component,t)) {
                car_change(i,b,d,CAR_DROP,t+24000);
            } else if (node>=0 && hp>.45f && t>=c->chaseAfter &&
                (range>55 || c->flag<0) && (c->hasCrew || jobs_mode()==MJ_HOT) &&
                car_intercept(c,v,p,b->target,component,t,next)) {
                if (c->order!=CAR_INTERCEPT || (dist2d(next,c->goal)>16 && t>=c->turnAt)) {
                    ULONGLONG until=c->order==CAR_INTERCEPT?c->until:t+10000;
                    memcpy(c->goal,next,12); c->turnAt=t+1800;
                    car_change(i,b,d,CAR_INTERCEPT,until);
                }
            }
        }
    }
    if (!c->order) return;
    memcpy(c->original,b->target,12); c->changed=1;
    memcpy(b->target,c->goal,12);
    b->why=c->order==CAR_WITHDRAW?"withdrawing damaged car":
        c->order==CAR_DROP?(c->protectedDrop?"covered drop-off":"separate flag approach"):"intercepting vehicle";
}
