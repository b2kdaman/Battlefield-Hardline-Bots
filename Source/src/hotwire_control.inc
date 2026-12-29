// Ground vehicle and Hotwire decisions shared by the server and offline tests.
// Units: metres, seconds, radians, timestamps in monotonic milliseconds.
typedef struct HotWatch {
    float anchor[3], previous[3], advance, escape[3];
    ULONGLONG since, last;
    int attempts;
} HotWatch;

enum { HW_NORMAL, HW_REPAIR, HW_PICKUP, HW_BUILD, HW_QUEUE, HW_TRAFFIC };
enum { HW_DRIVE, HW_VERIFY, HW_REVERSE, HW_REDIRECT, HW_LEAVE };
static int hw_watch(HotWatch *w,const float *p,float along,int hold,ULONGLONG now)
{
    // Project actual movement onto the active leg. A new waypoint number or
    // a backwards manoeuvre cannot by itself reset this clock.
    float moved=dist2d(p,w->previous);
    if (!w->last || now-w->last>2000 || moved>25 || hold) {
        if (!w->last || now-w->last>2000 || moved>25) {
            memcpy(w->escape,p,12); w->attempts=0;
        }
        w->since=now; w->advance=0; memcpy(w->anchor,p,12);
    } else {
        w->advance+=fminf(moved,fmaxf(-moved,along));
    }
    w->last=now;
    memcpy(w->previous,p,12);
    float net=dist2d(p,w->anchor);
    if (net>=5 && (w->advance>=2 || net>=10)) {
        if (dist2d(p,w->escape)>16) { w->attempts=0; memcpy(w->escape,p,12); }
        w->since=now; w->advance=0; memcpy(w->anchor,p,12);
    }
    if (now-w->since<5000) return HW_DRIVE;
    w->since=now; w->advance=0;
    memcpy(w->anchor,p,12);
    return ++w->attempts>=4 ? HW_LEAVE : w->attempts;
}

static float hw_steer(DriveShape shape,float err,float distance,float speed,float prior,float dt)
{
    // Positive game input reduces yaw. A point behind the vehicle needs
    // a turn-around. Applying sin(pi) here would send it straight on.
    float input=fabsf(err)>=1.5707963f ? (err>0 ? -1.f : 1.f) :
        -2.f*shape.turnRadius*sinf(err)/fmaxf(1,distance);
    if (dt>0 && dt<=.2f) {
        float delta=dt*(speed>10 ? 3.5f : 6.f);
        input=fmaxf(prior-delta,fminf(prior+delta,input));
    }
    return fmaxf(-1,fminf(1,input));
}

// Preserve heading control for manoeuvring. As speed and lookahead
// increase, let the curvature tracker carry the steering load.
static float drive_hybrid_steer(DriveShape car,float err,float prev,float distance,
                                float speed,float last,float dt)
{
    float legacy=drive_steer(err,prev,last,speed,dt);
    // Long-wheelbase vehicles need curvature control even on slow bends.
    float weight=car.turnRadius>=6.f ? (speed-1.f)/2.f : (speed-3.f)/5.f;
    weight=fminf(1.f,fmaxf(0.f,weight));
    if (!weight) return legacy;
    float pursuit=hw_steer(car,err,distance,speed,last,dt);
    return legacy+(pursuit-legacy)*weight;
}

// A waypoint roughly perpendicular to a stopped vehicle can require a
// multi-point turn. Wait for actual lack of motion, even across replans.
static int drive_side_start(const HotWatch *watch,float err,float speed,
                            float distance,float moved,ULONGLONG t)
{
    return watch->last && t-watch->since>=1800 && moved<1.2f && speed<1.5f &&
           fabsf(err)>1.18f && fabsf(err)<=2.2f && distance<13.f;
}

static float hw_corner_limit(DriveShape shape,float err,float distance)
{
    if (fabsf(err)>1.57f) return 3;
    float curvature=2*fabsf(sinf(err))/fmaxf(distance,1);
    float lateral=shape.turnRadius>=8 ? 3.5f : shape.turnRadius>=6 ? 4.2f : 5;
    return sqrtf(lateral/fmaxf(.01f,curvature));
}

// Two successive rounded corners must fit on the segment they share.
static float hw_tangent(DriveShape car,float turn)
{
    return car.turnRadius*tanf(.5f*fminf(3.f,fabsf(turn)));
}
static float hw_bearing(const float *p,const float *q)
{
    return atan2f(q[0]-p[0],q[2]-p[2]);
}
static float hw_projection(const float *a,const float *p,const float *goal)
{
    float dx=goal[0]-a[0], dz=goal[2]-a[2];
    return ((p[0]-a[0])*dx+(p[2]-a[2])*dz)/fmaxf(.1f,hypotf(dx,dz));
}

// Model response under full brake. Conservative defaults until several
// observed decelerations have qualified for this individual driver.
static float hw_brake_default(DriveShape shape)
{
    return shape.turnRadius>=8 ? 3.f : shape.turnRadius>=6 ? 3.5f : 4.f;
}
static float hw_brake_update(float model,float before,float after,float dt,float input)
{
    if (dt<.25f || dt>.6f || input>-.9f || before<5 || after<2) return model;
    float decel=(before-after)/dt;
    if (decel<1 || decel>9) return model;
    return fmaxf(2.5f,fminf(6.f,.8f*model+.2f*decel));
}
static float hw_stop(float speed,float brake,float reserve)
{
    return reserve+.5f*speed+speed*speed/(2.f*brake);
}
static float hw_safe_speed(float room,float brake)
{
    float lag=.5f*brake;
    return fmaxf(0,sqrtf(lag*lag+2.f*brake*fmaxf(0,room))-lag);
}

typedef struct HotDrive {
    HotWatch watch;
    unsigned generation;
    ULONGLONG nextPlan, nextTrace, pending, trafficAt, brakeAt, passCheck, requestAt;
    float recent[6][3], longitudinal, brake, trafficLimit, lastPos[3];
    int visits, reason, hold, queuedFor, avoidSide, active, trafficHold, hybrid;
    ULONGLONG roadRetry;
    unsigned grid;
} HotDrive;
