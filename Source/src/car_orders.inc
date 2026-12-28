// Driver orders are short diversions. Preserve the underlying objective.
enum { CAR_ROUTE, CAR_INTERCEPT, CAR_DROP, CAR_WITHDRAW };
typedef struct {
    int order, flag, team, changed, hasCrew, protectedDrop;
    float goal[3], original[3], hp, hostile[3];
    ULONGLONG until, scanAt, evadeUntil, chaseAfter, visibleUntil, turnAt;
} CarOrders;

static int intercept_point(const float *p,const float *enemy,const float *vel,
                           float speed,float *out)
{
    float v=hypotf(vel[0],vel[1]);
    if (!(v>=2 && v<48)) return 0;
    float dx=enemy[0]-p[0], dz=enemy[2]-p[2];
    float range=hypotf(dx,dz);
    if (!(range>18 && range<115) || fabsf(enemy[1]-p[1])>6) return 0;
    float closing=speed-(dx*vel[0]+dz*vel[1])/range;
    float dt=fminf(3.f,fminf(35/v,range/fmaxf(6,closing)));
    out[0]=enemy[0]+vel[0]*dt;
    out[1]=enemy[1];
    out[2]=enemy[2]+vel[1]*dt;
    return dist2d(out,p)>12;
}

static float drop_score(float distance,float occupied,int cover,int gunLine,int riders)
{
    return distance+.2f*fmaxf(0,30-occupied)+(occupied<14?70:0)
        -(cover && riders?36:0)-(gunLine && riders?12:0);
}

static int car_wait(int nearby,int seats,float hp,int underFire,ULONGLONG age)
{
    return nearby && seats>0 && hp>.35f && !underFire && age<8000;
}

static float dodge_input(float left,float right,float heading,float speed,int side)
{
    if (speed<4 || speed>17 || fabsf(heading)>.24f) return 0;
    if (left<12 && right<12) return 0;
    if (left<12) side=-1;
    if (right<12) side=1;
    return side*.19f;
}
