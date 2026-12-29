// Use the original long-distance road router for a new Hotwire trip.
// Do not discard a drivable prefix just because an icon moved. The
// local planner can still depart without icons or extend a short route.
static int hw_long_goal(Bot *b,Drive *d,const float *p,float yaw,DriveShape car,ULONGLONG t)
{
    jobs_scan(t);
    if (!jobs.n) return 0;
    float from[3],goal[3]={0},best=0;
    int start=road_point(p,20,-1,1,NULL,from,car.halfWidth);
    if (start<0) return 0;
    int component=g_roadComponent?g_roadComponent[start]:-1;
    for (int k=0;k<jobs.n;k++) {
        float q[3];
        if (jobs.icons[k].kind || dist2d(p,jobs.icons[k].p)<70 ||
            road_point(jobs.icons[k].p,40,component,0,NULL,q,0)<0) continue;
        float range=dist2d(p,q),forward=cosf(hw_bearing(p,q)-yaw);
        if (range<60 || forward<-.2f) continue;
        float score=fminf(250,range)+100*forward;
        for (int j=0;j<6 && j<d->hot.visits;j++)
            if (dist2d(q,d->hot.recent[j])<30) score*=.25f;
        if (score>best) { best=score; memcpy(goal,q,12); }
    }
    if (best<=0) return 0;
    memcpy(b->target,goal,12);
    b->planAt=0; d->cruiseAt=t+4000;
    return 1;
}

// Leave the committed prefix alone on budget deferral or a failed join.
// When the local planner cannot depart, give the existing road search
// a stable, forward-biased destination, even in the absence of icons.
static int hw_roll(int i,Bot *b,Drive *d,void *v,const float *p,DriveShape car,
                   const unsigned char *mask,ULONGLONG t)
{
    static unsigned frame;
    static int builds;
    HotDrive *h=&d->hot;
    if (h->grid!=g_nav->serial) {
        h->grid=g_nav->serial; h->visits=0; h->roadRetry=0;
        b->wp=b->npts=0; b->planAt=d->cruiseAt=h->nextPlan=0;
        nav_cancel_path(i);
    }
    if (!h->visits || dist2d(p,h->recent[(h->visits-1)%6])>12) {
        memcpy(h->recent[h->visits%6],p,12); h->visits++;
    }
    if (b->wp>=b->npts || b->wp<0) b->wp=b->npts=0;
    float length=0, yaw=drive_yaw(d,v,t);
    const float *tail=p;
    for (int k=b->wp;k<b->npts;k++) {
        const float *q=b->path+3*k;
        length+=dist2d(tail,q); tail=q;
    }
    if (length>=50 || (h->hybrid && d->onNet && length>=30)) return 1;
    if (frame!=H->frame) { frame=H->frame; builds=0; }
    int request=nav_path_state(i,NULL);
    if (t<h->nextPlan || builds>=2) return b->npts || d->cruiseAt;
    // Poll a queued search with exactly the same destination, including
    // when it completes just after the fallback target expires.
    if (!b->npts && request>0 && d->cruiseAt) return 1;
    builds++; h->nextPlan=t+250+(i%5)*17;
    if (h->hybrid && !b->npts && !d->cruiseAt && t>=h->roadRetry &&
        hw_long_goal(b,d,p,yaw,car,t)) return 1;
    HotRoad road={g_nav,mask,roadCosts,h,car,112,nav_clearance_table(g_nav)};
    HotLeg leg={0};
    memcpy(leg.p,tail,12); leg.yaw=yaw;
    if (b->npts) {
        const float *prev=b->npts>1?tail-3:p;
        if (dist2d(prev,tail)>1) {
            leg.yaw=hw_bearing(prev,tail);
            float entry=b->npts>2?hw_bearing(prev-3,prev):yaw;
            leg.tangent=hw_tangent(car,wrap_pi(leg.yaw-entry))
                         +fmaxf(0,HW_STEP-dist2d(prev,tail));
        }
    }
    float add[HW_HORIZON][3];
    int n=0,physical=0;
    nav_set_path_mask(mask); nav_set_vehicle_width(car.halfWidth);
    drive_apply_blocks(d->blocks,t,car);
    while (length<65 && n<HW_HORIZON && b->npts-b->wp+1+n<BRAIN_PATH_MAX) {
        HotLeg q;
        if (!hw_next(&road,&leg,&q,!n && !b->npts,!n?h->avoidSide:0)) break;
        if (!n || q.checkTracks) {
            if (++physical>2 || !drive_join_clear(leg.p,q.p,car.halfWidth,1)) break;
        }
        memcpy(add[n++],q.p,12); leg=q; length+=HW_STEP;
    }
    nav_set_vehicle_avoid(NULL,0); nav_set_vehicle_width(1.5f); nav_set_path_mask(NULL);
    if (n) {
        int drop=b->wp>0?b->wp-1:0;
        if (drop) {
            b->npts-=drop; b->wp-=drop;
            memmove(b->path,b->path+3*drop,12*b->npts);
        }
        memcpy(b->path+3*b->npts,add,12*n); b->npts+=n;
        memcpy(b->target,leg.p,12); memcpy(d->roadGoal,leg.p,12); memcpy(d->planGoal,leg.p,12);
        d->onNet=d->onLine=0; d->noRouteSince=d->cruiseAt=0;
        h->avoidSide=0; b->planAt=t; nav_cancel_path(i);
        return 1;
    }
    if (b->npts || (d->cruiseAt && t<d->cruiseAt)) return 1;
    float from[3],goal[3]={0},best=0;
    int start=road_point(p,20,-1,1,NULL,from,car.halfWidth);
    int component=start>=0 && g_roadComponent ? g_roadComponent[start] : -1;
    jobs_scan(t);
    for (int k=-3;k<jobs.n;k++) {
        float angle=yaw+(k+2)*.85f;
        float probe[3]={p[0]+90*sinf(angle),p[1],p[2]+90*cosf(angle)},q[3];
        if (k>=0 && jobs.icons[k].kind) continue;
        if (road_point(k<0?probe:jobs.icons[k].p,35,component,0,NULL,q,0)<0) continue;
        float dist=dist2d(p,q), turn=wrap_pi(hw_bearing(p,q)-yaw);
        float score=50*cosf(turn)+fminf(90,dist)*.5f+12*h->avoidSide*sinf(turn);
        if (dist>=35 && score>best) { best=score; memcpy(goal,q,12); }
    }
    if (!best) { d->cruiseAt=0; return 0; }
    memcpy(b->target,goal,12); d->cruiseAt=t+4000; b->planAt=0;
    return 1;
}
