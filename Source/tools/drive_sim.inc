#define CAP 1024
typedef struct { int n; float p[CAP][3], s[CAP]; } Route;
typedef struct { float p[3], yaw, speed, steer; } Car;
typedef struct { int trials, done, outside; double sumPeak, sumSeconds; } Stats;

static float clip(float x,float lo,float hi) { return fmaxf(lo,fminf(hi,x)); }
static float heading(const float *a,const float *b) { return atan2f(b[0]-a[0],b[2]-a[2]); }
// Project onto the active leg and its successor only. No jumps across a loop.
static float project(const Route *r,const float *p,int *leg,float *along)
{
    int j=*leg;
    float best=1e9f;
    for (int k=j;k<=j+1 && k<r->n;k++) {
        const float *a=r->p[k-1], *b=r->p[k];
        float dx=b[0]-a[0], dz=b[2]-a[2], len=r->s[k]-r->s[k-1];
        float u=clip(((p[0]-a[0])*dx+(p[2]-a[2])*dz)/(len*len),0,1);
        float e=hypotf(p[0]-a[0]-u*dx,p[2]-a[2]-u*dz);
        if (e<best) { best=e; *leg=k; *along=r->s[k-1]+u*len; }
    }
    return best;
}
static void aim_at(const Route *r,int leg,float distance,float *aim)
{
    while (leg<r->n-1 && r->s[leg]<distance) leg++;
    float u=clip((distance-r->s[leg-1])/(r->s[leg]-r->s[leg-1]),0,1);
    for (int k=0;k<3;k++) aim[k]=r->p[leg-1][k]+u*(r->p[leg][k]-r->p[leg-1][k]);
}

// Curvature-limited bicycle approximation, normalized right/left input.
static void advance(Car *c,float command,float dt,float radius)
{
    float slew=dt*(c->speed>10 ? 3.5f : 6.f);
    c->steer+=clip(command-c->steer,-slew,slew);
    float ds=dt*c->speed, turn=-c->steer*ds/radius;
    c->p[0]+=ds*sinf(c->yaw+.5f*turn);
    c->p[2]+=ds*cosf(c->yaw+.5f*turn);
    c->yaw=wrap_pi(c->yaw+turn);
}
