static HotIndex hotIndex;
static struct HotHeading {
    void *v;
    ULONGLONG at;
    float yaw,rate;
} hotHeading[HW_ACTORS];

static void hw_actor(HotActor *a,void *v,const char *name,const float *p,int bot,float yaw,float speed)
{
    a->vehicle=v; a->bot=bot; memcpy(a->p,p,12); a->yaw=yaw;
    a->speed=fminf(48,speed); a->rate=0;
    a->width=drive_shape(name).halfWidth; a->nose=veh_nose(name);
    a->n=0;
    if (bot>=0 && g_drv[bot].veh==v) {
        Bot *b=g_bot+bot;
        if (b->wp>=0 && b->wp<b->npts && b->npts<=BRAIN_PATH_MAX) {
            a->n=b->npts-b->wp;
            memcpy(a->path,b->path+3*b->wp,12*a->n);
        }
    }
}
static void hw_cache(ULONGLONG t)
{
    HotIndex *idx=&hotIndex;
    if (idx->frame==H->frame) return;
    idx->frame=H->frame; idx->count=0; idx->fastest=0;
    memset(idx->head,0,sizeof idx->head);
    for (int j=0;j<g_playerCount && idx->count<HW_ACTORS;j++) {
        int seat=-1,bot=-1;
        void *pl=g_players[j],*v=player_vehicle(pl,&seat);
        if (!v || seat || name_is_air(vehicle_name(v))) continue;
        const float *p=veh_pos(v);
        if (!p) continue;
        for (int k=0;k<H->botCount;k++) if (H->bots[k]==pl) { bot=k; break; }
        float w[2]; veh_velocity(v,p,t,w);
        float speed=hypotf(w[0],w[1]);
        float yaw=speed>1?atan2f(w[0],w[1]):veh_yaw(v);
        HotActor *a=idx->actors+idx->count;
        hw_actor(a,v,vehicle_name(v),p,bot,yaw,speed);
        if (bot>=0 && (g_drv[bot].reverseUntil>t || g_drv[bot].veh!=v)) a->n=0;
        // Derive angular velocity from consecutive velocity headings. A
        // teleport, stale observation or a reused slot invalidates the fit.
        int slot=-1;
        for (int k=0;k<HW_ACTORS;k++) {
            if (hotHeading[k].v==v) { slot=k; break; }
            if (slot<0 && (!hotHeading[k].v || t-hotHeading[k].at>2000)) slot=k;
        }
        if (slot>=0) {
            struct HotHeading *h=hotHeading+slot;
            float dt=(t-h->at)*.001f;
            if (h->v!=v || dt>1 || speed<1 || speed>48) *h=(struct HotHeading){v,t,yaw,0};
            else if (dt>=.3f) {
                h->rate=fmaxf(-.65f,fminf(.65f,wrap_pi(yaw-h->yaw)/dt));
                h->at=t; h->yaw=yaw;
            }
            a->rate=h->rate;
        }
        hw_insert(idx);
    }
    for (int j=0;j<g_knownVehN && idx->count<HW_ACTORS;j++) {
        KnownVeh *kv=g_knownVeh+j;
        if (kv->occupied || t-kv->seenAt>3000 || name_is_air(kv->name)) continue;
        int k=0;
        while (k<idx->count && idx->actors[k].vehicle!=kv->v) k++;
        if (k<idx->count) continue;
        hw_actor(idx->actors+k,kv->v,kv->name,kv->pos,-1,0,0);
        hw_insert(idx);
    }
}

// Change lanes only along an open, nearly straight portion of the route.
// Rejoin a specific waypoint and verify the entire manoeuvre before commit.
static int hw_bypass(HotActor *me,Bot *b,Drive *d,DriveShape car,const int *ids,int n,int oncoming,ULONGLONG t)
{
    if (!me->n || d->speed>12 || d->speed<3 || t<d->passUntil ||
        !g_nav || g_navBuilding || !g_driveMask || g_driveMaskSerial!=g_nav->serial) return 0;
    float x=sinf(me->yaw),z=cosf(me->yaw);
    int k=0;
    for (;k<me->n;k++) {
        float *q=me->path+3*k,dx=q[0]-me->p[0],dz=q[2]-me->p[2];
        if (fabsf(dx*z-dz*x)>2 || fabsf(q[1]-me->p[1])>1.6f) return 0;
        if (dx*x+dz*z>=36) break;
    }
    if (k>=me->n || me->n-k+2>BRAIN_PATH_MAX || dist2d(me->p,me->path+3*k)>47) return 0;
    HotActor alt=*me;
    alt.n=me->n-k+2;
    memcpy(alt.path+6,me->path+3*k,12*(me->n-k));
    for (int side=1;side>=(oncoming?1:-1);side-=2) {
        for (int j=0;j<2;j++) {
            float u=j?26.f:10.f, shift=side*4.6f;
            alt.path[3*j]=me->p[0]+u*x+shift*z;
            alt.path[3*j+1]=me->p[1];
            alt.path[3*j+2]=me->p[2]+u*z-shift*x;
        }
        // Verify the rejoin turn and the next bend as well as the lane change.
        int check=alt.n<5?alt.n:5;
        if (hw_prefix(me->p,me->yaw,car,alt.path,check)!=check) continue;
        int safe=1;
        for (int j=0;j<n && safe;j++)
            if (hw_conflict(&alt,hotIndex.actors+ids[j],50/me->speed,0)>=0) safe=0;
        if (!safe) continue;
        nav_set_path_mask(g_driveMask); nav_set_vehicle_width(car.halfWidth);
        drive_apply_blocks(d->blocks,t,car);
        for (int j=0;j<3 && safe;j++) {
            const float *a=j?alt.path+3*(j-1):me->p,*q=alt.path+3*j;
            safe=nav_direct_route(g_nav,NULL,a,q) && drive_join_clear(a,q,car.halfWidth,1);
        }
        nav_set_path_mask(NULL); nav_set_vehicle_width(1.5f); nav_set_vehicle_avoid(NULL,0);
        if (!safe) continue;
        memcpy(b->path,alt.path,12*alt.n); b->npts=alt.n; b->wp=0; b->planAt=t;
        d->onNet=d->queueing=0; d->passUntil=t+1200;
        d->previewAt=d->laneUntil=d->queueSince=d->blockStillSince=d->watchAt=0;
        d->queueGap=99; b->why="passing on verified lane";
        return 1;
    }
    return 0;
}

static void hw_traffic(int i,Bot *b,Drive *d,void *v,const float *p,ULONGLONG t)
{
    HotDrive *h=&d->hot;
    if (!g_vehQueue || !h->active || h->hold==HW_REPAIR || h->hold==HW_PICKUP ||
        !g_nav || g_navBuilding || d->exitFrom || t<d->reverseUntil ||
        b->wp<0 || b->wp>=b->npts || (d->exitOn && !d->exitDone)) {
        h->trafficAt=0; h->trafficHold=0; return;
    }
    if (t>=h->trafficAt) {
        hw_cache(t);
        h->trafficAt=t+150; h->trafficLimit=99; h->trafficHold=0;
        HotActor me;
        hw_actor(&me,v,vehicle_name(v),p,i,drive_yaw(d,v,t),fmaxf(3,d->speed));
        int ids[HW_ACTORS];
        float horizon=hw_horizon(&me,h->brake);
        int n=hw_neighbours(&hotIndex,&me,horizon,ids);
        int blocker=-1; float room=1e6f;
        for (int j=0;j<n;j++) {
            HotActor *other=hotIndex.actors+ids[j];
            float hit=hw_conflict(&me,other,horizon,0);
            if (hit<0 || !hw_yield(&me,other,hit)) continue;
            if (hit<room) { blocker=ids[j]; room=hit; }
            float limit=hw_safe_speed(hit-1,h->brake);
            if (limit>=me.speed && hw_conflict(&me,other,horizon,.8f)<0)
                limit=me.speed; // coast clears the crossing
            else if (hw_conflict(&me,other,horizon,h->brake)>=0) limit=0;
            h->trafficLimit=fminf(h->trafficLimit,limit);
        }
        if (blocker>=0) {
            HotActor *other=hotIndex.actors+blocker;
            int oncoming=other->speed>1 && cosf(other->yaw-me.yaw)<-.8f;
            if ((other->speed<1 || oncoming) && room>=9 && room<=17 && t>=h->passCheck &&
                !d->edgeSlow && !d->laneBlocked && !d->yield && b->fwd>=0) {
                h->passCheck=t+1000;
                n=hw_neighbours(&hotIndex,&me,50/me.speed,ids);
                if (hw_bypass(&me,b,d,drive_shape(vehicle_name(v)),ids,n,oncoming,t)) {
                    h->trafficLimit=me.speed; h->trafficAt=t; b->fwd=0; // re-evaluate on new route
                }
            }
            if (h->trafficLimit<2 && other->speed>=1 && !oncoming) {
                h->trafficHold=1; h->queuedFor=other->bot;
            }
        }
    }
    if (h->trafficHold) h->hold=HW_TRAFFIC;
    else if (h->hold==HW_TRAFFIC) h->hold=0;
    if (d->speed>h->trafficLimit+.25f || h->trafficLimit<2) {
        b->fwd=d->speed>2.5f?-1.f:0;
    } else if (d->speed>=h->trafficLimit && b->fwd>0) b->fwd=0;
}
