// Per-round observations. Only repeated, independent failures survive a reload.
#define ROAD_SITES 64
enum { ROAD_TRAFFIC, ROAD_LOOP, ROAD_EDGE };
typedef struct {
    float p[3];
    ULONGLONG until, last;
    int driver, strikes, confidence;
} RoadSite;
typedef struct {
    RoadSite sites[ROAD_SITES];
    int count, dirty;
    unsigned loops, jams, recovered, timedOut, repairs;
    float travel, advance;
} RoadBook;
static RoadBook roads;

static int site_near(const RoadSite *s,const float *p)
{
    return fabsf(s->p[1]-p[1])<2.4f && dist2d(s->p,p)<6;
}
static int site_cost(const RoadSite *s, ULONGLONG t)
{
    return (s->until>t ? 9 : 0) + (s->confidence>=2 ? s->confidence*3 : 0);
}
static void road_report(const float *p,int kind,int driver,ULONGLONG t)
{
    if (!isfinite(p[0]) || !isfinite(p[1]) || !isfinite(p[2])) return;
    int k=0, replace=0;
    for (;k<roads.count;k++) {
        RoadSite *a=&roads.sites[k], *b=&roads.sites[replace];
        if (site_near(a,p)) break;
        if (site_cost(a,t)<site_cost(b,t) ||
            (site_cost(a,t)==site_cost(b,t) && a->last<b->last)) replace=k;
    }
    if (k==roads.count) {
        if (k==ROAD_SITES) k=replace;
        else roads.count++;
        roads.sites[k]=(RoadSite){0};
        memcpy(roads.sites[k].p,p,12);
    }
    RoadSite *s=&roads.sites[k];
    ULONGLONG until=t+(kind==ROAD_TRAFFIC?14000:30000);
    if (until>s->until) s->until=until;
    // A single driver repeatedly reversing at the same spot is one report.
    if (kind!=ROAD_TRAFFIC && (!s->last || s->driver!=driver || t-s->last>=45000)) {
        s->driver=driver; s->last=t;
        if (++s->strikes>=2 || s->confidence) {
            if (s->confidence<6) s->confidence+=s->confidence?1:2;
        }
        if (kind==ROAD_EDGE && s->confidence>=2 && s->confidence<6) s->confidence++;
    }
    roads.dirty=1;
}

// A human traversing the site can reopen it. Ignore creeping, loops, jumps
// and floor changes. Normal .roads learning gives the shortcut its low cost.
static int road_shortcut(const float (*pts)[3],int n)
{
    if (n<2) return 0;
    float len=0;
    for (int i=1;i<n;i++) {
        float d=dist2d(pts[i-1],pts[i]);
        if (!isfinite(d) || d>20 || !(fabsf(pts[i][1]-pts[i-1][1])<=1+d*.65f)) return 0;
        len+=d;
    }
    if (len<15 || dist2d(pts[0],pts[n-1])<.65f*len) return 0;
    for (int j=0;j<roads.count;j++) {
        RoadSite *s=&roads.sites[j];
        if (!s->until && !s->confidence && !s->strikes) continue;
        for (int i=1;i<n-1;i++) {
            if (!site_near(s,pts[i]) || dist2d(pts[0],pts[i])<5 || dist2d(pts[n-1],pts[i])<5) continue;
            s->until=s->last=0; s->strikes=0;
            s->confidence=s->confidence>2?s->confidence-2:0;
            roads.dirty=1; roads.repairs++;
            break;
        }
    }
    return 1;
}

static void road_read(FILE *f)
{
    char line[128];
    while (roads.count<ROAD_SITES && fgets(line,sizeof line,f)) {
        RoadSite s={0};
        if (sscanf(line,"risk %f %f %f %d",&s.p[0],&s.p[1],&s.p[2],&s.confidence)!=4 ||
            s.confidence<2 || s.confidence>6 || !(fabsf(s.p[0])<50000) ||
            !(fabsf(s.p[1])<50000) || !(fabsf(s.p[2])<50000)) continue;
        roads.sites[roads.count++]=s;
    }
}
static void road_write(FILE *f)
{
    for (int k=0;k<roads.count;k++) {
        const RoadSite *s=&roads.sites[k];
        if (s->confidence>=2)
            fprintf(f,"risk %.2f %.2f %.2f %d\n",s->p[0],s->p[1],s->p[2],s->confidence);
    }
}

// Follow current wait relationships. Only the highest numbered participant
// yields its route, so the rest can keep moving.
static int road_deadlock(int me,const int *waiting,int count)
{
    int j=me;
    for (int k=0;k<count;k++) {
        j=waiting[j];
        if (j<0 || j>me) return 0;
        if (j==me) return k>0;
    }
    return 0;
}
// Prefer the grid planner when an authored route crosses a known hazard.
// Preserve the original route if there is no usable grid alternative.
static int road_conflict(const float *p,const float *path,int n,ULONGLONG t)
{
    for (int k=0;k<roads.count;k++) {
        const RoadSite *s=&roads.sites[k];
        if (!site_cost(s,t) || site_near(s,p)) continue;
        const float *a=p;
        for (int j=0;j<n;j++) {
            const float *b=path+3*j;
            float x=b[0]-a[0], z=b[2]-a[2];
            float u=((s->p[0]-a[0])*x+(s->p[2]-a[2])*z)/fmaxf(.01f,x*x+z*z);
            u=fminf(1,fmaxf(0,u));
            float q[]={a[0]+x*u,a[1]+(b[1]-a[1])*u,a[2]+z*u};
            if (site_near(s,q)) return 1;
            a=b;
        }
    }
    return 0;
}
