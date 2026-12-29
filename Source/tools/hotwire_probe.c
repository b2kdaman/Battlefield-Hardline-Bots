// Read-only Hotwire experiments. Build from Source (see HOTWIRE-RESEARCH.md).
// Compare controllers on identical flat, unobstructed copies of saved polylines.
// This is a kinematic sensitivity test, not a replay of Frostbite physics.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <windows.h>
#include "nav.h"
static float wrap_pi(float a) { return atan2f(sinf(a),cosf(a)); }
static float dist2d(const float *a,const float *b) { return hypotf(a[0]-b[0],a[2]-b[2]); }
#include "drive_control.inc"
#include "hotwire_control.inc"
#include "drive_speed.inc"

#define CAP 1024
typedef struct { int n; float p[CAP][3], s[CAP]; } Route;
typedef struct { float p[3], yaw, speed, steer; } Car;
typedef struct { int trials, done, outside; double sumPeak, sumSeconds; } Stats;

static float clip(float x,float lo,float hi) { return fmaxf(lo,fminf(hi,x)); }
static float heading(const float *a,const float *b) { return atan2f(b[0]-a[0],b[2]-a[2]); }
static int read_route(char *line,Route *r)
{
    char *p=strtok(line," \t\r\n");
    if (!p || *p=='#') return 0;
    if (strcmp(p,"route")) return -1;
    for (int i=0;i<7;i++) if (!(p=strtok(NULL," \t\r\n"))) return -1;
    int n=atoi(p);
    if (n<2 || n>CAP) return -1;
    r->n=0;
    for (int j=0;j<n;j++) {
        float *q=r->p[r->n];
        for (int k=0;k<3;k++) {
            if (!(p=strtok(NULL," \t\r\n"))) return -1;
            char *end;
            q[k]=strtof(p,&end);
            if (*end || !isfinite(q[k])) return -1;
        }
        float ds=r->n ? dist2d(q,r->p[r->n-1]) : 0;
        if (r->n && ds<.2f) continue;
        r->s[r->n]=r->n ? r->s[r->n-1]+ds : 0;
        r->n++;
    }
    return r->n>=2 ? 1 : -1;
}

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

// Evaluate seven constant commands plus the pursuit proposal every 100 ms.
// Compare progress and error at equal times over a one second horizon.
static float preview(const Route *r,int leg,Car c,float radius,float pursuit,float start)
{
    float best=1e9f, command=pursuit;
    for (int k=-3;k<=4;k++) {
        Car q=c;
        float u=k==4 ? pursuit : k/3.f, cost=.15f*fabsf(u-c.steer), s=start;
        int l=leg;
        for (int step=1;step<=10;step++) {
            advance(&q,u,.1f,radius);
            float cross=project(r,q.p,&l,&s);
            cost+=cross*cross*.1f;
            if (s>=r->s[r->n-1]-.2f) break;
        }
        cost-=.25f*(s-start);
        if (cost<best) {best=cost;command=u;}
    }
    return command;
}

static int selectedLine, tracing;
static void trial(const Route *r,DriveShape shape,int policy,float offset,float factor,Stats *stats)
{
    const float dt=1.f/30;
    Car c={0};
    c.yaw=heading(r->p[0],r->p[1]); c.speed=10;
    c.p[0]=r->p[0][0]+offset*cosf(c.yaw);
    c.p[2]=r->p[0][2]-offset*sinf(c.yaw);
    float last=0, command=0, speed=c.speed, peak=0, end=r->s[r->n-1];
    int leg=1;
    stats->trials++;
    for (int tick=0;tick<(int)(30*(12+end/3));tick++) {
        float s=0,aim[3];
        float cross=project(r,c.p,&leg,&s);
        if (tracing && !(tick%3))
            printf("xy %d %.2f %.2f %.2f %.2f\n",policy,tick*dt,c.p[0],c.p[2],cross);
        peak=fmaxf(peak,cross);
        if (leg==r->n-1 && dist2d(c.p,r->p[leg])<4) {
            stats->done++; stats->sumSeconds+=tick*dt; break;
        }
        if (cross>12) break;
        if (tick%9==0) speed=c.speed;
        float look=fminf(16,4+.4f*shape.turnRadius+.5f*speed);
        if (cross>2) look=fmaxf(3,look-cross*1.4f);
        if (leg+1<r->n) {
            float turn=fabsf(wrap_pi(heading(r->p[leg],r->p[leg+1])-heading(r->p[leg-1],r->p[leg])));
            if (turn>.65f) {
                float entry=drive_turn_entry(shape,turn,speed);
                look=fminf(look,r->s[leg]-s+(r->s[leg]-s>entry ? 0 : fminf(5,.8f*entry)));
            }
        }
        aim_at(r,leg,s+look,aim);
        float err=wrap_pi(heading(c.p,aim)-c.yaw);
        float pursuit=clip(-2*shape.turnRadius*sinf(err)/fmaxf(1,dist2d(c.p,aim)),-1,1);
        if (!policy) command=drive_steer(err,last,c.steer,speed,tick ? dt : 0);
        else if (policy==1) command=pursuit;
        else if (policy==4) command=drive_hybrid_steer(shape,err,last,dist2d(c.p,aim),speed,c.steer,tick?dt:0);
        else if (policy==3) command=hw_steer(shape,err,dist2d(c.p,aim),speed,c.steer,tick?dt:0);
        else if (tick%3==0) command=preview(r,leg,c,shape.turnRadius,pursuit,s);
        last=err;
        float bend, at;
        float limit=drive_bend_limit(c.p,r->p[leg],r->n-leg,speed,16,&bend,&at);
        if (policy==3 || policy==4) limit=fminf(limit,hw_corner_limit(shape,err,dist2d(c.p,aim)));
        if (fabsf(err)>1) limit=fminf(limit,6);
        float accel=speed>limit+1 ? -4 : speed>limit ? -.8f : 3;
        c.speed=clip(c.speed+dt*accel,0,17);
        advance(&c,command,dt,shape.turnRadius*factor);
    }
    stats->sumPeak+=peak;
    stats->outside+=peak>4;
}

static Stats byRadius[3][5];
static int evaluate(const char *file)
{
    FILE *f=fopen(file,"r");
    if (!f) {perror(file);return 1;}
    static char line[65536];
    Route r;
    const char *cars[]={"SEDAN_CR_HW","UTILITY_VAN_HW","FUEL_TANKER_HW"};
    const char *policies[]={"heading","pursuit","preview","patched","hybrid"};
    Stats results[3][5]={0};
    int routes=0, number=0;
    while (fgets(line,sizeof line,f)) {
        number++;
        int ok=read_route(line,&r);
        if (ok<0) {fprintf(stderr,"Malformed route in %s\n",file);fclose(f);return 1;}
        if (!ok) continue;
        if (selectedLine && number!=selectedLine) continue;
        if (selectedLine) for (int j=0;j<r.n;j++)
            printf("xy -1 %d %.2f %.2f 0\n",j,r.p[j][0],r.p[j][2]);
        routes++;
        for (int i=0;i<3;i++)
            for (int k=0;k<5;k++)
                for (int j=-1;j<=1;j++)
                    for (int m=-1;m<=1;m++) {
                        Stats *a=&results[i][k], *b=&byRadius[m+1][k];
                        int prior=a->outside, done=a->done;
                        tracing=selectedLine && i==2 && !j && !m;
                        trial(&r,drive_shape(cars[i]),k,1.5f*j,1+.2f*m,a);
                        if (!j && !m && done==a->done)
                            printf("Unfinished at nominal radius, zero offset: line %d, %s, %s\n",
                                   number,cars[i],policies[k]);
                        b->trials++;
                        b->outside+=a->outside-prior;
                        b->done+=a->done-done;
                    }
    }
    int bad=ferror(f) || !routes;
    fclose(f);
    if (bad) return 1;
    printf("%s (%d routes)\n",file,routes);
    for (int i=0;i<3;i++) for (int k=0;k<5;k++) {
        Stats a=results[i][k];
        printf("%-16s %-8s %d/%d complete, %d over 4m, mean peak %.2fm, completed mean %.2fs\n",
            cars[i],policies[k],a.done,a.trials,a.outside,a.sumPeak/a.trials,a.sumSeconds/fmax(1,a.done));
    }
    return 0;
}

// Two vehicles on perpendicular roads with equal arrival times. We yield.
// Is there room to stop by a 4 m buffer at the first sampled warning?
static void junctions(void)
{
    const float brakes[]={3,4,6};
    for (int b=0;b<3;b++) for (int v=8;v<=20;v+=4) {
        int cases=0, late=0, predictedLate=0;
        for (int other=8;other<=20;other+=4) for (int phase=0;phase<15;phase++) {
            float needed=4+v*.3f+v*v/(2*brakes[b]);
            int first=1,pred=1;
            // Compare the current warning range to an independent 3 s
            // time horizon. Assume both cars maintain speed until warned.
            for (float t=6-phase*.01f;t>.01f;t-=.15f) {
                if (first && drive_yield_at_crossing(v*t,other*t,(float)v,(float)other,2,1)) {
                    late+=v*t<needed; first=0;
                }
                if (pred && t<=3.f) {
                    predictedLate+=v*t<needed; pred=0;
                }
            }
            cases++; late+=first; predictedLate+=pred;
        }
        printf("Brake %.0f m/s^2, approach %2dm/s: fixed gate late %d/%d, 3s late %d/%d\n",brakes[b],v,late,cases,predictedLate,cases);
    }
}

int main(int argc,char **argv)
{
    if (argc<2) {fprintf(stderr,"Pass one or more .vroutes files\n");return 2;}
    if (argc==4 && !strcmp(argv[1],"--trace")) {
        selectedLine=atoi(argv[2]);
        return selectedLine>0 ? evaluate(argv[3]) : 2;
    }
    for (int i=1;i<argc;i++) if (evaluate(argv[i])) return 1;
    for (int j=0;j<3;j++) for (int k=0;k<5;k++) {
        const Stats *a=&byRadius[j][k];
        printf("Radius %d%%, policy %d: %d/%d complete, %d over 4m\n",
               80+20*j,k,a->done,a->trials,a->outside);
    }
    junctions();
    return 0;
}
