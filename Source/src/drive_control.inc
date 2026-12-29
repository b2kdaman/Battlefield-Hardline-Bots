// Offline geometry and decisions for ground vehicles. Distances in metres,
// speeds in m/s, heading measured from +Z toward +X. Positive input reduces yaw.
typedef struct DriveShape {
    float halfWidth, turnRadius;
} DriveShape;

// Conservative planning clearances, not measurements of the game meshes.
static DriveShape drive_shape(const char *name)
{
    if (strstr(name,"MOTORCYCLE")) return (DriveShape){.8f, 3.f};
    if (strstr(name,"TANKER") || strstr(name,"TRUCK") || strstr(name,"MSP"))
        return (DriveShape){1.75f, 9.f};
    if (strstr(name,"VAN") || strstr(name,"SUV") || strstr(name,"PICKUP"))
        return (DriveShape){1.5f, 6.5f};
    return (DriveShape){1.3f, 5.f};
}

static float drive_turn_entry(DriveShape car, float angle, float speed)
{
    // Distance from a corner to the tangent of a rounded turn. Never aim
    // through a distant corner just because the route doubles back.
    float tangent = car.turnRadius * tanf(fminf(angle,1.8f)*.5f);
    return fminf(9.f, fmaxf(2.f, tangent + .12f*speed));
}

static float drive_steer(float err, float prevErr, float last, float speed, float dt)
{
    // Rate-limit corrections on straights. Drop the old error after a pause
    // (reverse, queue, new route) and suppress derivative spikes at waypoints.
    float demand = -err * (speed > 10 ? 1.4f : 1.8f);
    if (dt > 0 && dt <= .2f && speed > 2) {
        float rate = wrap_pi(err-prevErr) / fmaxf(.01f,dt);
        demand -= fmaxf(-.22f, fminf(.22f, rate*.08f));
        float step = dt * (speed > 10 ? 3.5f : 6.f);
        demand = fmaxf(last-step, fminf(last+step, demand));
    }
    return fmaxf(-1, fminf(1, demand));
}

static float drive_avoid_input(float relative, float distance, float left, float right)
{
    // Never swerve toward the obstacle or toward a nearby wall.
    float sign = relative > 0 ? 1.f : -1.f;
    if (fabsf(relative) < .03f) sign = left > right ? 1.f : -1.f;
    if ((sign > 0 ? left : right) < 6) return 0;
    return sign * fmaxf(0, 1.f - distance/14.f);
}

// Intersect the upcoming legs, even if neither route has a waypoint at
// the crossing. Interpolate road heights to distinguish overpasses.
static int drive_crossing(const float *a, const float *b, const float *c, const float *d,
                          float *mine, float *theirs)
{
    float x=b[0]-a[0], z=b[2]-a[2], u=d[0]-c[0], v=d[2]-c[2];
    float det=x*v-z*u;
    if (fabsf(det)<.01f || det*det < .12f*(x*x+z*z)*(u*u+v*v)) return 0;
    float dx=c[0]-a[0], dz=c[2]-a[2];
    float s=(dx*v-dz*u)/det, t=(dx*z-dz*x)/det;
    if (s<0 || s>1 || t<0 || t>1) return 0;
    if (fabsf(a[1]+s*(b[1]-a[1])-c[1]-t*(d[1]-c[1])) >= 2.5f) return 0;
    *mine=s*hypotf(x,z);
    *theirs=t*hypotf(u,v);
    return 1;
}

static int drive_yield_at_crossing(float mine, float theirs, float speed, float otherSpeed,
                                   int me, int other)
{
    if (mine < 3 || mine > 30 || theirs > 30) return 0;
    if (theirs < 3) return 1;
    float eta = mine/fmaxf(speed,3), otherEta = theirs/fmaxf(otherSpeed,3);
    if (otherEta > 4 || fabsf(eta-otherEta)>1.8f) return 0;
    if (fabsf(eta-otherEta)<.65f) return me > other;
    return eta > otherEta;
}

typedef struct DriveBlock {
    float point[3];
    ULONGLONG until;
} DriveBlock;

// Per driver, bounded and temporary. Repeated failures at one spot extend
// its lifetime instead of overwriting the other exits the driver has tried.
static ULONGLONG drive_remember(DriveBlock *blocks, const float *point, ULONGLONG t)
{
    int slot=0;
    for (int k=0; k<NAV_VEHICLE_AVOIDS; ++k) {
        if (blocks[k].until>t && fabsf(blocks[k].point[1]-point[1])<3 &&
            dist2d(blocks[k].point,point)<5) {
            blocks[k].until=t+45000;
            return blocks[k].until;
        }
        if (blocks[k].until<blocks[slot].until) slot=k;
    }
    memcpy(blocks[slot].point,point,sizeof blocks[slot].point);
    blocks[slot].until=t+20000;
    return blocks[slot].until;
}

static void drive_apply_blocks(const DriveBlock *blocks, ULONGLONG t, DriveShape car)
{
    nav_set_vehicle_avoid(NULL,0);
    for (int k=0; k<NAV_VEHICLE_AVOIDS; ++k)
        if (blocks[k].until>t)
            nav_add_vehicle_avoid(blocks[k].point,3.2f+car.halfWidth);
}

// Probe the centre and both wheel tracks. On a ramp each sample can rise
// or fall with the road. Test a short interval so a lower deck is not ground.
static int drive_supported(NavRayFn ray, const float *pos, float yaw,
                           float distance, float halfWidth, float rise)
{
    float x=sinf(yaw), z=cosf(yaw);
    for (int k=-1; k<=1; ++k) {
        float side = k * halfWidth * .77f;
        float top[3]={pos[0]+x*distance+z*side,pos[1]+rise+1.8f,pos[2]+z*distance-x*side};
        float low[3]={top[0],pos[1]+rise-1.8f,top[2]};
        if (!ray(top,low,NULL,NULL)) return 0;
    }
    return 1;
}

static float drive_reverse_input(float requested, float left, float right)
{
    // Reversing swings the nose into the opposite side of the rear's path.
    if (left < 1.4f && right < 1.4f) return 0;
    if (left < 1.4f || right < 1.4f) return requested * .25f;
    return requested;
}

static int drive_reverse_done(float room, float speed, float distance, float err,
                              int turning, DriveShape car)
{
    if (room < 1.4f + speed*.35f) return 1;
    if (turning && fabsf(err)<1.2f) return 1;
    return distance >= (turning ? fminf(7.f,car.turnRadius) : 4.5f);
}

// While waiting for the main planner, limit both time and distance. A
// failed route is not permission to keep following a local heading.
static int drive_roll_allowed(float speed,float goal,float moved,ULONGLONG age)
{
    return speed>=0 && speed<=7 && goal>60 && moved<10 && age<2300;
}

// A short alignment correction can clear a parking bay. Never swap
// direction at speed, or reverse on a track without rear clearance.
static int drive_slot_direction(int dir,float ahead,float behind,float speed,
                                float moved,ULONGLONG age,int tried)
{
    if(!dir)return ahead+1.2f>=behind?1:-1;
    if(speed>1.2f)return dir;
    float room=dir>0?ahead:behind,other=dir>0?behind:ahead;
    if(other>2.5f && (room<1.1f || (!tried && age>=1450 && moved<.7f && other>=4)))
        return -dir;
    return dir;
}

// A missed entry beside the bumper can force a full turn even when
// the driver is already facing the outgoing road. Only one corner at a time.
static int drive_corner_rejoin(const float *p,const float *corner,const float *exit,
                               float yaw,float speed)
{
    if(speed>4 || dist2d(p,corner)>6 || fabsf(p[1]-corner[1])>1.7f ||
       dist2d(p,exit)<5 || dist2d(p,exit)>16 || fabsf(p[1]-exit[1])>2.2f)return 0;
    float miss=wrap_pi(atan2f(corner[0]-p[0],corner[2]-p[2])-yaw);
    float next=wrap_pi(atan2f(exit[0]-p[0],exit[2]-p[2])-yaw);
    float lane=wrap_pi(atan2f(exit[0]-corner[0],exit[2]-corner[2])-yaw);
    return fabsf(miss)>1.1f && fabsf(next)<.46f && fabsf(lane)<.78f;
}

static int drive_roll_occupied(const float *p,const float *end,const float *q,float margin)
{
    if(fabsf(p[1]-q[1])>3.5f)return 0;
    float dx=end[0]-p[0],dz=end[2]-p[2],len=hypotf(dx,dz);
    if(len<1)return 1;
    float x=q[0]-p[0],z=q[2]-p[2],along=(x*dx+z*dz)/len;
    return along>=0 && along<len+margin && fabsf(x*dz-z*dx)<margin*len;
}
