static int troop_transport(const char *name)
{
    return name && (strstr(name,"TRANSPORT_HELI") || strstr(name,"HELI_TRANSPORT"));
}

typedef struct AirDrop {
    void *vehicle;
    int team, flag, seat, active, issued;
    float aim[3], candidate[3], failed[3], best;
    float velocity[3];
    int cursor, retries, reserved;
    ULONGLONG unsafeAt, issuedAt;
    ULONGLONG scanAt, started, retryAt, stableAt, releaseAt;
} AirDrop;
static AirDrop g_drop[MAX_BOTS];
static int drop_floor(float x, float z, float y, float top, float tolerance, float *floorY)
{
    float a[3] = {x, top, z}, end[3] = {x, y - tolerance - 0.5f, z}, hit[3], normal[3];
    if (!ray_cast(a, end, hit, normal) || last_hit_is_water() || !isfinite(hit[1]) || !(normal[1]>=.80f) || fabsf(hit[1] - y) > tolerance) return 0;
    *floorY = hit[1];
    return 1;
}

static int drop_patch(float x, float z, float y, float top, float *point)
{
    static const float edge[][2] = {{3,3},{-3,3},{3,-3},{-3,-3},{3,0},{-3,0},{0,3},{0,-3}};
    float floorY, sample;
    if (!drop_floor(x, z, y, top, 7.5f, &floorY)) return 0;
    for (int k = 0; k < 8; k++)
        if (!drop_floor(x + edge[k][0], z + edge[k][1], floorY, top, 1.4f, &sample) || fabsf(sample-floorY) > 1.4f) return 0;
    point[0] = x; point[1] = floorY; point[2] = z;
    return 1;
}

static int drop_reserved(const AirDrop *d,const float *q,ULONGLONG t)
{
    for (int j=0;j<H->botCount;j++) {
        const AirDrop *other=&g_drop[j];
        if (other==d || !other->active || other->team!=d->team || t>other->scanAt+1000) continue;
        if (fabsf(q[1]-other->aim[1])<8 && dist2d(q,other->aim)<12) return 1;
    }
    return 0;
}

// Five sites per scan plus one final confirmation, at most 54 floor rays.
// Keep the best candidate across scans and recheck it before committing.
static int drop_search(AirDrop *d,const FlagInfo *flag,const float *p,float vx,float vz,ULONGLONG t)
{
    if (!d->cursor) d->best=1e9f;
    for (int n=0;n<5 && d->cursor<25;n++) {
        int k=d->cursor++;
        float r=k?fminf(18,flag->radius*.78f)*(1+(k-1)/8)/3:0;
        float a=k*.78539816f+((k+7)/8)*.31f;
        float x=flag->pos[0]+r*sinf(a), z=flag->pos[2]+r*cosf(a), q[3];
        if (!drop_patch(x,z,flag->pos[1],flag->pos[1]+48,q) || !in_area(q,flag,.86f)) continue;
        if (d->retries && dist2d(q,d->failed)<5) continue;
        float length=dist2d(q,p), speed=hypotf(vx,vz);
        float along=((x-p[0])*vx+(z-p[2])*vz)/fmaxf(1,length*speed);
        float dy=fabsf(q[1]-flag->pos[1]);
        float score=dy*5+r*.55f+length*.22f-5*along+(dy>2?35:0);
        int reserved=drop_reserved(d,q,t);
        if (reserved) score+=60;
        if (score<d->best) { d->best=score; d->reserved=reserved; memcpy(d->candidate,q,12); }
    }
    if (d->cursor<25) return 0;
    d->cursor=0;
    // Two pilots can finish scans in the same frame. Rescore after the
    // first reservation rather than accepting a now crowded center.
    if (d->best<1e9f && !d->reserved && drop_reserved(d,d->candidate,t)) return 0;
    if (d->best>=1e9f || !drop_patch(d->candidate[0],d->candidate[2],d->candidate[1],
        flag->pos[1]+48,d->aim) || fabsf(d->aim[1]-d->candidate[1])>1.4f) return -1;
    return 1;
}

static int drop_motion_ok(const AirDrop *d,const float *p,float vx,float vy,float vz)
{
    float h=p[1]-d->aim[1];
    return h>=13 && h<=40 && hypotf(vx,vz)<=5 && fabsf(vy)<=4 && dist2d(p,d->aim)<=8;
}

static int drop_release_safe(const AirDrop *d,const float *p,float vx,float vy,float vz)
{
    if (!drop_motion_ok(d,p,vx,vy,vz)) return 0;
    float horizon=fminf(2.2f,fmaxf(1.2f,sqrtf((p[1]-d->aim[1])*.15f)));
    for (int step=0;step<=1;step++) {
        float foot[3];
        if (!drop_patch(p[0]+step*horizon*vx,p[2]+step*horizon*vz,d->aim[1],p[1]-5,foot) ||
            fabsf(foot[1]-d->aim[1])>2.5f || !in_area(foot,&g_fi[d->flag],.9f)) return 0;
        if (hypotf(vx,vz)<.1f) break;
    }
    return 1;
}

// The aircraft can start drifting between terrain scans and a rider's exit tick.
static int drop_exit_safe(const AirDrop *d,const float *p)
{
    return drop_release_safe(d,p,d->velocity[0],d->velocity[1],d->velocity[2]);
}

static void drop_obstructed(AirDrop *d,ULONGLONG t)
{
    d->stableAt=d->releaseAt=0;
    if (!d->unsafeAt) d->unsafeAt=t;
    if (t-d->unsafeAt<3400) return;
    memcpy(d->failed,d->aim,12);
    d->active=d->issued=d->cursor=0;
    d->unsafeAt=0;
    if (++d->retries>2) {
        d->retryAt=t+18000; d->retries=0;
    }
}

// Brake along actual travel, even when the nose is pointed away from drift.
static void flight_brake(float yaw,float vx,float vz,float *pitch,float *roll)
{
    float f=vx*sinf(yaw)+vz*cosf(yaw),side=vx*cosf(yaw)-vz*sinf(yaw);
    *pitch=fmaxf(-.21f,fminf(.25f,f*.045f));
    *roll=fmaxf(-.18f,fminf(.18f,side*.04f));
}

// Feed forward the pitch needed to counter forward drag. The observed
// transport settled near 21 m/s at 0.46 rad. Ease into the old approach
// at 85 m and reserve braking distance before the hover controller takes over.
static float flight_transit(float dist,float yawErr,float forward,float base,
                            float agl,float vy,int pursuing)
{
    float room=dist-(pursuing?165.f:85.f);
    if(room<=0 || agl<27 || vy< -4 || fabsf(yawErr)>.60f)return base;
    float target=fminf(pursuing?22.f:28.f,sqrtf(49.f+3.4f*room));
    float desired=.035f*(forward-target)-.0215f*target;
    float weight=fminf(1,room/40.f)*fminf(1,(agl-27.f)/5.f)*
                 fminf(1,(.60f-fabsf(yawErr))/.34f);
    return base+weight*(fmaxf(-.58f,fminf(.22f,desired))-base);
}
