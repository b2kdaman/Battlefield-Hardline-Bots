// A generated drive is a hint for the ordinary road planner. Never add
// these paths to the trusted, bidirectional hand-drawn network.
#define DRIVE_BANK_SIZE 6400
#define DRIVE_BANK_POINTS 131072
typedef struct SimDrive {
    int type,offset,count;
    float cost,length;
} SimDrive;
static SimDrive simLines[DRIVE_BANK_SIZE];
static float simPoints[DRIVE_BANK_POINTS][3];
static int simCount;
static unsigned simSerial;
static int sim_read(FILE *fp,const NavGrid *grid)
{
    char line[16384],name[64];int w,h,n=0,used=0;float x,z,cell;
    simCount=0;
    if(!fp || !fgets(line,sizeof line,fp) ||
       sscanf(line,"TBROAD1 %63s %d %d %f %f %f",name,&w,&h,&x,&z,&cell)!=6 ||
       strcmp(name,grid->level) || w!=grid->w || h!=grid->h ||
       x!=grid->x0 || z!=grid->z0 || cell!=grid->cell)return 0;
    while(fgets(line,sizeof line,fp)){
        if(n>=DRIVE_BANK_SIZE || !strchr(line,'\n'))return 0;
        SimDrive *r=simLines+n;
        char *s=line,*end;
        long type=strtol(s,&end,10);if(end==s || type<0 || type>3)return 0;
        s=end;r->cost=strtof(s,&end);
        if(end==s || !isfinite(r->cost) || r->cost<=0)return 0;
        s=end;long points=strtol(s,&end,10);
        if(end==s || points<2 || points>BRAIN_PATH_MAX || used+points>DRIVE_BANK_POINTS)return 0;
        r->offset=used;r->count=(int)points;r->type=(int)type;r->length=0;
        for(int j=0;j<points;j++){
            float *p=simPoints[used++];
            for(int k=0;k<3;k++){
                s=end;p[k]=strtof(s,&end);
                if(end==s || !isfinite(p[k]) || fabsf(p[k])>100000)return 0;
            }
            int c=nav_cell_index(grid,p[0],p[2]);
            if(c<0)return 0;
            int valid=0;
            for(int k=c*NAV_LAYERS;k<(c+1)*NAV_LAYERS;k++)
                if((grid->flags[k]&NAV_WALKABLE) && !(grid->flags[k]&NAV_WATER) &&
                   fabsf(grid->height[k]-p[1])<.1f){valid=1;break;}
            if(!valid)return 0;
            if(j){
                const float *prev=simPoints[used-2];float d=dist2d(prev,p);
                if(d<.1f || d>160 || fabsf(prev[1]-p[1])>.46f+.4f*d)return 0;
                r->length+=d;
            }
        }
        if(end[strspn(end," \t\r\n")])return 0;
        n++;
    }
    if(ferror(fp))return 0;
    simCount=n;
    return 1;
}

static int sim_class(DriveShape car)
{
    return car.turnRadius<=3?0:car.turnRadius<=5?1:car.turnRadius<=6.5f?2:3;
}

// Match a nearby join and an exit close to the current road destination.
// The caller sets the live road mask, vehicle width and blocked regions.
static int sim_pick(const NavGrid *g,const float *p,const float *from,const float *to,
                    float yaw,DriveShape car,float *out,ULONGLONG t)
{
    typedef struct Option {float cost;int i,join;} Option;
    Option ranked[4];int choices=0,type=sim_class(car);
    float range=dist2d(p,to);
    if(range<35 || !isfinite(yaw))return 0;
    for(int i=0;i<simCount;i++){
        SimDrive *r=simLines+i;
        if(r->type!=type)continue;
        const float *dest=simPoints[r->offset+r->count-1];
        float gap=dist2d(dest,to);
        int through=gap>18 || gap>range*.3f;
        if(through){
            // A useful first leg must make substantial forward progress.
            // Leave the real destination intact so the next leg is replanned.
            if(range<85 || range-gap<38 || gap<28 || fabsf(to[1]-dest[1])>35)continue;
        }else if(fabsf(to[1]-dest[1])>3)continue;
        float left=r->length;
        for(int j=0;j<r->count-1;j++){
            const float *a=simPoints[r->offset+j],*b=simPoints[r->offset+j+1];
            float d=dist2d(p,a),remaining=left;
            left-=dist2d(a,b);
            float len=dist2d(a,b);
            float u=((p[0]-a[0])*(b[0]-a[0])+(p[2]-a[2])*(b[2]-a[2]))/(len*len);
            int onLeg=u>=0 && u<1 && (1-u)*len>4 &&
                hypotf(a[0]+u*(b[0]-a[0])-p[0],a[2]+u*(b[2]-a[2])-p[2])<2.5f &&
                fabsf(a[1]+u*(b[1]-a[1])-p[1])<1.8f;
            if(!onLeg && (d>15 || fabsf(a[1]-p[1])>2.2f))continue;
            if(onLeg){remaining-=u*len;d=0;}
            if(remaining>range*2.25f || remaining<20 || (through && range-gap<.70f*remaining))continue;
            int skip=onLeg || d<3;
            const float *first=skip?b:a;
            float err=fabsf(wrap_pi(hw_bearing(p,first)-yaw));
            if(err>1.08f || (!skip && turn_too_tight(car,p,a,b)))continue;
            if(skip && j+2<r->count && turn_too_tight(car,p,b,b+3))continue;
            float cost=r->cost*remaining/r->length+.45f*d+.65f*gap+5*err+(through?1000:0);
            // A nearby cheap line can start behind a wall. Keep alternatives
            // while bounding the number of live collision checks.
            int k=choices;
            while(k>0 && ranked[k-1].cost>cost){
                if(k<4)ranked[k]=ranked[k-1];
                k--;
            }
            if(k<4){
                ranked[k].cost=cost;ranked[k].i=i;ranked[k].join=j+skip;
                if(choices<4)choices++;
            }
        }
    }
    for(int opt=0;opt<choices;opt++){
        int idx=ranked[opt].i,join=ranked[opt].join;
        SimDrive *r=simLines+idx;
        int n=r->count-join;
        const float *start=simPoints[r->offset+join];
        if(road_conflict(p,start,n,t))continue;
        const float *a=from;
        for(int k=0;k<n;k++){
            const float *q=simPoints[r->offset+join+k];
            if(!nav_direct_route(g,NULL,a,q)){a=NULL;break;}
            a=q;
        }
        if(!a)continue;
        // Test the near section with physics. Long segments can cross a
        // crest, so extrapolating a straight ground ray over an entire leg
        // can hit the road itself. Normal rolling checks guard the remainder.
        float u=fminf(1,10.f/fmaxf(.1f,dist2d(p,start))),entry[3];
        for(int k=0;k<3;k++)entry[k]=p[k]+u*(start[k]-p[k]);
        if(!drive_join_clear(p,entry,car.halfWidth,1))continue;
        memcpy(out,start,12*n);
        return n;
    }
    return 0;
}

// A vehicle can start in a parking bay well off the through road. Retain
// the live route out of the lot and try joining at a downstream waypoint.
// Preserve the original exit and destination even for a partial corridor.
static int sim_splice(const NavGrid *g,const float *p,float *path,int count,
                      DriveShape car,ULONGLONG t)
{
    if(count<3)return 0;
    float length[BRAIN_PATH_MAX],leg[BRAIN_PATH_MAX*3];
    length[0]=dist2d(p,path);
    for(int k=1;k<count;k++)length[k]=length[k-1]+dist2d(path+3*k-3,path+3*k);
    float next=5;
    int attempts=0;
    for(int k=0;k<count-1 && attempts<6;k++){
        if(length[k]<next)continue;
        const float *a=path+3*k,*prev=k?a-3:p;
        if(dist2d(prev,a)<2)continue;
        next=length[k]+12;attempts++;
        int n=sim_pick(g,a,a,path+3*(count-1),hw_bearing(prev,a),car,leg,t);
        if(!n || turn_too_tight(car,prev,a,leg))continue;
        const float *end=leg+3*(n-1);
        float meters=dist2d(a,leg);
        for(int j=1;j<n;j++)meters+=dist2d(leg+3*j-3,leg+3*j);
        if(meters<26)continue;
        // Connect back to the route only on the same deck. Never omit a
        // live turn check at either side of the new connector.
        for(int j=count-1;j>k;j--){
            const float *b=path+3*j;
            float gap=dist2d(end,b);
            int same=gap<.1f && fabsf(end[1]-b[1])<.1f;
            if(gap>16 || fabsf(end[1]-b[1])>2 || meters+gap>1.04f*(length[j]-length[k]))continue;
            int keep=count-j-same;
            if(k+1+n+keep>BRAIN_PATH_MAX)continue;
            const float *before=n>1?end-3:a;
            if(!same && (turn_too_tight(car,before,end,b) || !nav_direct_route(g,NULL,end,b) ||
               road_conflict(end,b,1,t) || !drive_join_clear(end,b,car.halfWidth,1)))continue;
            if(j+1<count && turn_too_tight(car,same?before:end,b,b+3))continue;
            if(n==j-k && !memcmp(a+3,leg,12*n))continue;
            memmove(path+3*(k+1+n),path+3*(j+same),12*keep);
            memcpy(path+3*(k+1),leg,12*n);
            return k+1+n+keep;
        }
    }
    return 0;
}
