// Per-driver telemetry. Snapshot controls after every early-return path.
#define HW_SAMPLES 32
typedef struct HotSample {
    ULONGLONG at;
    unsigned generation, age, pending, noPath;
    float p[3], speed, forward, moved, progress, throttle, turn, clear, brake;
    int trusted, markers, queue, hold, reason, wp, count, request, enabled;
} HotSample;
static HotSample hotSamples[MAX_BOTS][HW_SAMPLES];
static unsigned hotCursor[MAX_BOTS], hotGeneration;

static void hw_print(int i,const HotSample *s)
{
    H->log("hotwire: bot=%d gen=%u t=%llu pose=%s xyz=%.1f,%.1f,%.1f v=%.1f longitudinal=%.1f moved=%.2f progress=%.2f input=%.2f,%.2f route=%d/%d age=%u request=%d pending=%u noPath=%u enabled=%d clear=%.1f markers=%d leader=%d hold=%d recovery=%d brake=%.2f",
        i,s->generation,s->at,s->trusted?"engine":"estimated",s->p[0],s->p[1],s->p[2],
        s->speed,s->forward,s->moved,s->progress,s->throttle,s->turn,s->wp,s->count,
        s->age,s->request,s->pending,s->noPath,s->enabled,s->clear,s->markers,s->queue,s->hold,s->reason,s->brake);
}
static void hw_dump(int i)
{
    if (i<0 || i>=MAX_BOTS) return;
    unsigned end=hotCursor[i];
    for (unsigned k=end>HW_SAMPLES?end-HW_SAMPLES:0;k<end;k++)
        hw_print(i,&hotSamples[i][k%HW_SAMPLES]);
}
static void hw_record(int i,Bot *b,Drive *d,void *v,const float *p,ULONGLONG t)
{
    HotDrive *h=&d->hot;
    if (!b->npts && !h->hold && !d->exitFrom && t>=d->reverseUntil) {
        if (!h->pending) h->pending=t;
    } else h->pending=0;
    int request=nav_path_state(i,NULL);
    if (request!=1 && request!=2) h->requestAt=0;
    else if (!h->requestAt) h->requestAt=t;
    if (b->fwd>-.9f || t<d->reverseUntil) h->brakeAt=0;
    else if (!h->brakeAt) h->brakeAt=t;
    if (t<h->nextTrace) return;
    HotSample *s=&hotSamples[i][hotCursor[i]++%HW_SAMPLES];
    s->at=t; s->generation=h->generation; s->trusted=veh_xf_trusted(v);
    memcpy(s->p,p,12); s->speed=d->speed; s->forward=h->longitudinal;
    s->moved=h->nextTrace?dist2d(h->lastPos,p):0;
    memcpy(h->lastPos,p,12); s->progress=h->watch.advance;
    s->throttle=b->fwd; s->turn=b->turn; s->wp=b->wp; s->count=b->npts;
    s->age=b->npts && b->planAt && t>=b->planAt?(unsigned)(t-b->planAt):0;
    s->enabled=g_hotwireDriving;
    s->request=request;
    s->pending=h->requestAt?(unsigned)(t-h->requestAt):0;
    s->noPath=h->pending?(unsigned)(t-h->pending):0;
    if (g_hotwireTrace && g_nav && !g_navBuilding) jobs_scan(t);
    s->clear=d->freeC; s->markers=0;
    for (int k=0;k<jobs.n;k++) if (!jobs.icons[k].kind) s->markers++;
    s->queue=(d->queueing || h->trafficHold)?h->queuedFor:-1; s->brake=h->brake;
    s->hold=h->hold; s->reason=h->reason; h->reason=0; h->nextTrace=t+500;
    if (g_hotwireTrace || s->reason) hw_print(i,s);
}

static int drive_watch_progress(int i,Bot *b,Drive *d,void *v,const float *p,ULONGLONG t)
{
    HotDrive *h=&d->hot;
    int valid=b->wp>=0 && b->wp<b->npts;
    float progress=valid ? hw_projection(h->watch.previous,p,b->path+3*b->wp) : 0;
    if (!g_nav || g_navBuilding) h->hold=HW_BUILD;
    else if (valid && d->queueing && d->queueSince && t<=d->queueAt+200) h->hold=HW_QUEUE;
    else if (h->trafficHold && t<=h->trafficAt+200) h->hold=HW_TRAFFIC;
    int action=hw_watch(&h->watch,p,progress,h->hold,t);
    if (!action) {
        if (!h->active && !h->watch.attempts) d->stuck=0;
        return 0;
    }
    h->reason=action;
    if (!h->active) {
        d->stuck=h->watch.attempts;
        H->log("drive recovery: bot=%d action=%d xyz=%.1f,%.1f,%.1f route=%d/%d speed=%.1f",
               i,action,p[0],p[1],p[2],b->wp,b->npts,d->speed);
    }
    if (action==HW_VERIFY) {
        if (!veh_xf_trusted(v) && !d->xfRejected) {
            d->xfRejected=1; vehicle_xf_reject(v); d->motionAt=0;
            return 1;
        }
        d->exitDone=d->exitOn=d->exitDir=0; d->exitAt=d->exitProbeAt=0;
        return 0;
    }
    if (action==HW_LEAVE && d->speed<2.5f) {
        if (!h->active && d->speed<1) release_stranded_crew(i,v,t);
        b->noVeh=v; b->noVehUntil=t+45000; g_driveGiveUps++;
        vehicle_exit(b,t,d,"vehicle departure exhausted");
        return 1;
    }
    float yaw=drive_yaw(d,v,t);
    float block[3]={p[0]+6*sinf(yaw),p[1],p[2]+6*cosf(yaw)};
    avoid_road(d,block,t);
    nav_cancel_path(i); b->wp=b->npts=0; b->planAt=0;
    h->nextPlan=d->cruiseAt=d->reverseUntil=d->noRouteSince=0;
    h->roadRetry=t+5000;
    if (h->hybrid && !h->active) {
        memcpy(d->failedStart,p,12); d->retryStartUntil=t+5000;
        // Use a different departure even when the drawn lane has no risk entry.
        if (d->alternateRoadUntil<t+6500) d->alternateRoadUntil=t+6500;
        d->journey.count=0;
        if (!d->recoveryAt) { d->recoveryAt=t; memcpy(d->recoveryFrom,p,12); }
    }
    h->avoidSide=action==HW_REVERSE ? (d->freeR>d->freeL ? 1 : -1) : -h->avoidSide;
    if (action==HW_REVERSE && d->speed<3) {
        // reverse_tick checks the rear and side clearances before applying input.
        start_reverse(d,p,t+1600,(float)h->avoidSide,0);
    }
    return 0;
}

#include "hotwire_roll.inc"
