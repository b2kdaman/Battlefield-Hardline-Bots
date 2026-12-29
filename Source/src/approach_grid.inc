// Capture centre and movement targets are different concepts. Only consider
// dry surfaces in the inner zone. A one-way drop is not an entrance.
typedef struct ApproachSet { float point[4][3]; int count; } ApproachSet;
typedef int (*ApproachCheck)(const float *);
static int approach_connected(const NavGrid *g,int first)
{
    int queue[96],head=0,n=1;
    queue[0]=first;
    while(head<n && n<96){
        int at=queue[head++];
        for(int d=0;d<8 && n<96;d++){
            int v=nav_step_node(g,at,d);
            if(v<0 || (g->flags[v]&NAV_WATER) || nav_step_node(g,v,(d+4)&7)!=at)continue;
            int k=0;while(k<n && queue[k]!=v)k++;
            if(k==n)queue[n++]=v;
        }
    }
    return n;
}
static void approach_build(const NavGrid *g,const float *centre,float radius,ApproachCheck check,ApproachSet *out)
{
    out->count=0;
    if(!g || g->phase!=2 || radius<2 || g->cell<=0)return;
    int c=nav_cell_index(g,centre[0],centre[2]);if(c<0)return;
    float reach=fminf(12,radius*.78f);
    int span=(int)ceilf(reach/g->cell);
    // Retain two options per sector and two at the centre before testing connectivity.
    int ids[18];float cost[18];for(int i=0;i<18;i++){ids[i]=-1;cost[i]=1e9f;}
    for(int z=c/g->w-span;z<=c/g->w+span;z++)for(int x=c%g->w-span;x<=c%g->w+span;x++){
        if(x<0 || x>=g->w || z<0 || z>=g->h)continue;
        float dx=g->x0+x*g->cell-centre[0],dz=g->z0+z*g->cell-centre[2],r=hypotf(dx,dz);
        if(r>reach)continue;
        int s=r<2.5f?0:1+((int)((atan2f(dx,dz)+3.141593f)*1.2732395f)&7);
        for(int l=0;l<NAV_LAYERS;l++){
            int node=(z*g->w+x)*NAV_LAYERS+l;
            if(!(g->flags[node]&NAV_WALKABLE) || (g->flags[node]&NAV_WATER) || !g->edges[node])continue;
            float dy=fabsf(g->height[node]-centre[1]);if(dy>3.5f)continue;
            float score=r+dy*2.2f;
            int ix=2*s;
            if(score<cost[ix]){cost[ix+1]=cost[ix];ids[ix+1]=ids[ix];}
            else if(score<cost[ix+1])ix++;else continue;
            cost[ix]=score;ids[ix]=node;
        }
    }
    for(int tries=0;tries<18 && out->count<4;tries++){
        int best=-1;
        for(int j=0;j<18;j++)if(ids[j]>=0 && (best<0 || cost[j]<cost[best]))best=j;
        if(best<0)break;
        int v=ids[best];ids[best]=-1;
        float p[3];nav_node_pos(g,v,p);
        if(out->count && fabsf(p[1]-out->point[0][1])>1.45f)continue;
        int nearOther=0;
        for(int j=0;j<out->count;j++)
            if(hypotf(p[0]-out->point[j][0],p[2]-out->point[j][2])<3.5f)nearOther=1;
        if(nearOther || approach_connected(g,v)<96 || (check && !check(p)))continue;
        memcpy(out->point[out->count++],p,12);
    }
}
