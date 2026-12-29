// The Beat, both Conquest sizes. The three bin tops in the southeast yard are
// separate landings. Their 2 m grid cells do not encode the wall behind them.
typedef struct BeatLane {
    float approach[3], bin[3], street[3], rim;
} BeatLane;

static int beat_yard(const char *level,const float *p)
{
    return p[0]>=-100 && p[0]<=-74 && p[2]>=80.35f && p[2]<=96 &&
           p[1]>=63.6f && p[1]<66.1f && (!strcmp(level,"xp1_projects_TurfWarSmall0") ||
           !strcmp(level,"xp1_projects_TurfWarLarge0"));
}

static int beat_support(NavRayFn ray,float x,float z,float low,float high,float *out)
{
    float a[]={x,high+.35f,z},b[]={x,low-.25f,z},n[3];
    return ray(a,b,out,n) && n[1]>.68f && out[1]>=low && out[1]<=high;
}

static int beat_lane(NavRayFn ray,float x,BeatLane *r)
{
    if(!beat_support(ray,x,83.45f,63.8f,64.55f,r->approach) ||
       !beat_support(ray,x,81.18f,65.15f,65.95f,r->bin) ||
       !beat_support(ray,x,78.65f,63.8f,64.65f,r->street))return 0;
    float a[]={x,r->bin[1]+.55f,r->bin[2]},b[]={x,a[1],79.3f},face[3],normal[3],top[3];
    if(!ray(a,b,face,normal) || fabsf(normal[1])>.35f ||
       face[2]<79.65f || face[2]>80.68f ||
       !beat_support(ray,x,face[2]-.07f,r->bin[1]+.5f,r->bin[1]+1.65f,top))return 0;
    r->rim=top[1];
    if(r->bin[1]-r->approach[1]>1.65f || r->rim-r->street[1]>3.45f)return 0;
    // Both feet must fit. Avoid balancing on the lip or a narrow prop.
    for(int side=-1;side<=1;side+=2){
        float p[3],sx=x+side*.25f;
        if(!beat_support(ray,sx,r->bin[2],r->bin[1]-.18f,r->bin[1]+.18f,p) ||
           !beat_support(ray,sx,r->street[2],r->street[1]-.25f,r->street[1]+.25f,p))return 0;
    }
    return 1;
}

static int beat_arc_clear(NavRayFn ray,const float *p,const float *to,float rim)
{
    float len=hypotf(to[0]-p[0],to[2]-p[2]);
    if(len<.38f || len>3.35f || rim-p[1]>1.65f || rim-p[1]<.25f)return 0;
    for(int side=-1;side<=1;side++){
        float x=.26f*side;
        float a[]={p[0]+x,p[1]+.25f,p[2]},b[]={a[0],rim+2.1f,p[2]};
        float c[]={to[0]+x,b[1],to[2]},d[]={c[0],to[1]+.23f,c[2]};
        if(ray(a,b,NULL,NULL) || ray(b,c,NULL,NULL) || ray(c,d,NULL,NULL))return 0;
        for(int h=0;h<2;h++){
            b[1]=c[1]=rim+(h?1.05f:.25f);
            if(ray(b,c,NULL,NULL))return 0;
        }
    }
    return 1;
}
