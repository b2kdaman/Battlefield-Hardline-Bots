// Route distances and speeds are in metres and m/s. See tools/test_bot_motion.c.
// A small change in angle at a waypoint should cause a small change
// in target speed. Keep the original limits at established corners.
static float drive_curve_speed(float turn,float vmax)
{
    float x;
    if(turn<.72f){
        x=fmaxf(0,(turn-.47f)/.25f);
        return vmax+(8-vmax)*x*x*(3-2*x);
    }
    if(turn<1.10f){
        x=fmaxf(0,(turn-.82f)/.28f);
        return 8-3.5f*x*x*(3-2*x);
    }
    x=fmaxf(0,fminf(1,(turn-1.72f)/.38f));
    return 4.5f-1.5f*x*x*(3-2*x);
}

static float drive_bend_limit(const float *pos, const float *path, int n,
                              float speed, float vmax, float *bend, float *bendAt)
{
    // Begin looking far enough ahead to brake from cruising speed at 2.5 m/s^2.
    // Allow for a speed sample (300 ms) before the next steering correction.
    const float margin = 3.f + .3f * speed;
    const float look = margin + vmax * vmax / 5.f;
    float along = 0, heading = 0, sweep = 0, entry = 0, limit = vmax;
    const float *prev = pos;
    *bend = *bendAt = 0;
    for (int k = 0; k < n && along < look; ++k) {
        const float *p = path + 3*k;
        float dx = p[0] - prev[0], dz = p[2] - prev[2];
        float length = hypotf(dx, dz);
        if (length < .2f) continue;  // duplicated route point has no bearing
        float next = atan2f(dx, dz);
        if (along > 0) {
            float delta = wrap_pi(next - heading);
            // A drawn hairpin may consist entirely of small bends. Combine
            // nearby changes in one direction, but keep S-turns separate.
            if (along - entry > 10.f || sweep * delta < 0) sweep = 0;
            if (sweep == 0) entry = along;
            sweep += delta;
            float turn = fabsf(sweep);
            float corner = drive_curve_speed(turn,vmax);
            float allowed = sqrtf(corner * corner + 5.f * fmaxf(0, entry - margin));
            if (allowed < limit) {
                limit = allowed;
                *bend = turn;
                *bendAt = entry;
            }
        }
        heading = next;
        along += length;
        prev = p;
    }
    return limit;
}

#define DRIVE_QUEUE_REACH 38.f

// Reserve a stopped gap and a reaction interval. Only motion away from
// us counts: a vehicle crossing the road cannot lend us its full speed.
static float drive_follow_limit(float gap, float speed, float lead)
{
    float room = gap - 9.f - .3f * speed;
    // Ease off even behind a matching-speed leader if the gap is shrinking.
    if (room <= 0) return fmaxf(0, lead + room * .7f);
    return fminf(lead + room * .7f, sqrtf(lead * lead + 8.f * room));
}

// Estimate the next bend from the lane, not the diagonal back to a nearby
// waypoint. Only project onto the current segment when already tracking it.
static const float *drive_bend_origin(const float *p,const float *q,int hasPrevious,
                                      float err,float *out)
{
    if(!hasPrevious || fabsf(err)>.36f)return p;
    const float *a=q-3;
    float x=q[0]-a[0],z=q[2]-a[2],len=hypotf(x,z);
    if(len<1)return p;
    float remain=((q[0]-p[0])*x+(q[2]-p[2])*z)/len;
    if(remain<.25f || remain>len || remain>12)return p;
    out[0]=q[0]-x*remain/len;out[1]=p[1];out[2]=q[2]-z*remain/len;
    return hypotf(out[0]-p[0],out[2]-p[2])<=2.6f ? out : p;
}

// Hardline applies reverse input as a strong brake. Coasting is sufficient
// for ordinary cruise corrections. Keep traction through low speed turns
// and release a brake tap before the next 300 ms speed sample.
static float drive_pedal(float speed,float limit,float last,int hazard,int corner,
                         unsigned sampleAge)
{
    float over=speed-limit;
    if(hazard || limit<2.5f){
        if(speed>2.5f && over>1)return -1;
        if(over>=0 || limit<.5f)return 0;
        return 1;
    }
    if(over>1 && speed>2.5f && corner && (over>4 || speed>10))return -1;
    if(over>2.5f && speed>6 && sampleAge<85)return -1;
    if(speed<2.f)return 1;
    // Keep the current pedal in the dead band. Ease off before the next
    // sample during acceleration, leaving a smaller margin on slow bends.
    float margin=fminf(.6f,.10f*limit);
    return over<-(last>0 ? margin : margin+.65f) ? 1.f : 0.f;
}

// Cruise with the full-power / coast / reverse inputs Hardline accepts.
// Track a soft acceleration target separately from the actual safety limit.
// Only the latter can demand a brake. A bend clearing briefly must not
// turn the throttle straight back on between two nearby corners.
typedef struct DriveCruise {
    ULONGLONG at,coastUntil;
    float pace,speed;
} DriveCruise;

static float drive_cruise_pedal(DriveCruise *s,ULONGLONG now,float speed,float limit,
                                float last,int hazard,int corner,unsigned sampleAge)
{
    int fresh=s->at && now>=s->at && now-s->at<=250;
    float dt=fresh?(now-s->at)*.001f:0;
    if(!fresh || speed<3 || hazard || limit<2.5f){
        s->pace=limit;s->speed=speed;s->coastUntil=0;
    }else{
        s->pace=fminf(limit,fmaxf(4,s->pace)+dt*5.f);
        float alpha=dt/(dt+.10f);
        s->speed+=alpha*(speed-s->speed);
    }
    s->at=now;
    if(hazard || limit<2.5f || speed<3)
        return drive_pedal(speed,limit,last,hazard,corner,sampleAge);
    // Sudden overspeed needs immediate braking. For ordinary corrections,
    // require the filtered reading to agree before applying reverse.
    float measured=speed>limit+3.f?speed:fminf(speed,s->speed+.35f);
    if(drive_pedal(measured,limit,last,0,corner,sampleAge)<0){
        s->coastUntil=now+180;
        return -1;
    }
    float margin=last>0?.55f:1.45f;
    float estimate=fmaxf(s->speed,speed-.35f);
    if(estimate+margin>=s->pace){
        if(last>0)s->coastUntil=now+160;
        return 0;
    }
    if(now<s->coastUntil && speed>s->pace-3)return 0;
    return 1;
}

// Limit only the extra local arc correction. The base controller already
// limits slew. Clipping it again or dropping small corrections makes
// drivers weave back and forth on long, shallow bends.
static float drive_lane_steer(float command,float last,float speed,float err,float dt)
{
    if(speed<3 || dt<=0 || dt>.2f || fabsf(err)>1.1f)return command;
    float rate=fabsf(err)>.45f?6.f:5.f-2.5f*fminf(1,fmaxf(0,(speed-4)/8));
    return fmaxf(last-rate*dt,fminf(last+rate*dt,command));
}

// Commit to an open side when successive 150 ms scans are nearly tied.
// A blocked escape, a close wall or a low-speed manoeuvre overrides it.
static float drive_wall_steer(float command,float last,float speed,float left,
                              float middle,float right,int *side,float dt)
{
    int open=left>right?1:-1;
    if(middle<6 || speed<3 || middle<2.5f+speed*speed/12.f){*side=open;return (float)open;}
    if(!*side || fabsf(left-right)>1.5f || (*side>0?left:right)<6)*side=open;
    float amount=.36f+.16f*(10-middle);
    float want=*side>0?fmaxf(amount,command):fminf(-amount,command);
    if(dt<=0 || dt>.2f)return want;
    float step=dt*7;
    return fmaxf(last-step,fminf(last+step,want));
}
