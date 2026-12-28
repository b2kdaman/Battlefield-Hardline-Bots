// Reconnect to a drawn road after a local obstruction.
static int bypass_blocked(const float *a,const float *z,const float *block,float radius)
{
    float dx=z[0]-a[0],dz=z[2]-a[2],len=dx*dx+dz*dz;
    float u=len>0.001f?fmaxf(0,fminf(1,((block[0]-a[0])*dx+(block[2]-a[2])*dz)/len)):0;
    if (len>.001f && u<=0) return 0;  // permit escape from inside the blocked area
    return fabsf(a[1]+u*(z[1]-a[1])-block[1])<2.8f &&
        hypotf(a[0]+u*dx-block[0],a[2]+u*dz-block[2])<radius;
}
static int drawn_bypass(Bot *b, const float *pos, const float *block, float yaw, float width)
{
    if(!g_vgN || !g_vgLinks || b->wp<0 || b->wp>=b->npts)return 0;
    int rejoin=b->wp;
    while(rejoin<b->npts && (dist2d(pos,b->path+3*rejoin)<dist2d(pos,block)+7 ||
          bypass_blocked(b->path+3*rejoin,b->path+3*rejoin,block,5)))rejoin++;
    if(rejoin>=b->npts)return 0;
    const float *goal=b->path+3*rejoin;
    int end=-1;float endDist=2.2f;
    float forwardX=sinf(yaw), forwardZ=cosf(yaw);
    int joins[6];float costs[6];
    for (int j=0;j<6;j++) { joins[j]=-1;costs[j]=24; }
    for(int k=0;k<g_vgN;k++){
        const float *p=g_vgP[k];float d=dist2d(pos,p),e=dist2d(goal,p);
        if(e<endDist && fabsf(goal[1]-p[1])<1.5f){end=k;endDist=e;}
        if (d > 18 || fabsf(p[1]-pos[1]) >= 2 || bypass_blocked(pos,p,block,2.7f+width)) continue;
        float forward=(p[0]-pos[0])*forwardX+(p[2]-pos[2])*forwardZ;
        if (forward < -2) continue;
        float score=d + (d > 0.5f ? 6.0f*(1.0f-forward/d) : 1.0f);
        for (int j=0;j<6;j++) if (score < costs[j]) {
            for (int q=5;q>j;q--) { joins[q]=joins[q-1];costs[q]=costs[q-1]; }
            joins[j]=k;costs[j]=score;break;
        }
    }
    if (end<0 || bypass_blocked(g_vgP[end],goal,block,2.7f+width)) return 0;
    static int parent[VG_MAX],open[VG_MAX];
    for(int k=0;k<g_vgN;k++)parent[k]=-1;
    // The nearest entrance may be a dead end. Seed all reachable entrances
    // in cost order, still visiting each road node at most once.
    int n=0;
    for (int j=0;j<6 && joins[j]>=0;j++) {
        int k=joins[j];
        if (k!=end && drive_join_clear(pos,g_vgP[k],width,1)) {
            parent[k]=k;
            open[n++]=k;
        }
    }
    for(int qi=0;qi<n && parent[end]<0;qi++){
        int a=open[qi];
        for(int e=g_vgLinkStart[a];e<g_vgLinkStart[a+1];e++){
            int z=g_vgLinks[e];
            if(parent[z]>=0 || bypass_blocked(g_vgP[a],g_vgP[z],block,2.7f+width))continue;
            parent[z]=a;open[n++]=z;
        }
    }
    if(parent[end]<0 || !drive_join_clear(g_vgP[end],goal,width,1))return 0;
    int rev[BRAIN_PATH_MAX],count=0,k=end;
    while(parent[k]!=k && count<BRAIN_PATH_MAX-1){rev[count++]=k;k=parent[k];}
    if(parent[k]!=k)return 0;
    rev[count++]=k;
    int tail=b->npts-rejoin;if(count+tail>BRAIN_PATH_MAX)return 0;
    memmove(b->path+3*count,goal,12*tail);
    for(int j=0;j<count;j++)memcpy(b->path+3*j,g_vgP[rev[count-j-1]],12);
    b->wp=0;b->npts=count+tail;return 1;
}
