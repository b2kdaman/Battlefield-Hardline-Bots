// The peak is evidence of a vault, never a destination. Wait for feet on
// a real surface and another sample beyond the obstacle before teaching.
typedef struct CrossingTrace {
    float start[3],peak,land[3];
    ULONGLONG at,landed;
} CrossingTrace;
typedef struct Crossing {float a[3],b[3];} Crossing;
static int crossing_geometry(const Crossing *c)
{
    for(int k=0;k<3;k++)if(!isfinite(c->a[k]) || !isfinite(c->b[k]) ||
        fabsf(c->a[k])>50000 || fabsf(c->b[k])>50000)return 0;
    float d=dist2d(c->a,c->b),dy=c->b[1]-c->a[1];
    return d>=1.1f && d<=5 && dy>=-1 && dy<=1.6f;
}
static int crossing_sample(CrossingTrace *tr,const float *prev,const float *p,ULONGLONG t,
                           int supported,Crossing *out)
{
    if(!tr->at){
        if(p[1]-prev[1]<.18f || dist2d(prev,p)>2.8f)return 0;
        memcpy(tr->start,prev,12);tr->peak=p[1];tr->at=t;tr->landed=0;
        return 0;
    }
    tr->peak=fmaxf(tr->peak,p[1]);
    if(t-tr->at>2000 || dist2d(prev,p)>3 || fabsf(p[1]-tr->start[1])>2.4f){
        tr->at=0;return 0;
    }
    if(!supported){tr->landed=0;return 0;}
    if(tr->landed && t-tr->landed>=160 && fabsf(p[1]-tr->land[1])<.35f &&
       dist2d(p,tr->land)<2.8f && dist2d(p,tr->start)>=dist2d(tr->land,tr->start)-.35f){
        memcpy(out->a,tr->start,12);memcpy(out->b,tr->land,12);
        tr->at=0;return crossing_geometry(out);
    }
    tr->landed=0;
    if(tr->peak-tr->start[1]>.46f && dist2d(tr->start,p)>1.1f &&
       (tr->peak-p[1]>.12f || p[1]-tr->start[1]>.42f)){
        memcpy(tr->land,p,12);tr->landed=t;
    }
    return 0;
}
static int crossing_forward(const Crossing *c,const float *p,const float *aim,float yaw)
{
    if(dist2d(p,c->a)>1.15f || fabsf(p[1]-c->a[1])>.48f)return 0;
    float dx=c->b[0]-c->a[0],dz=c->b[2]-c->a[2],len=hypotf(dx,dz);
    if(len<1 || dx*sinf(yaw)+dz*cosf(yaw)<.94f*len)return 0;
    return (aim[0]-p[0])*dx+(aim[2]-p[2])*dz>.68f*len*fmaxf(1,dist2d(p,aim));
}
