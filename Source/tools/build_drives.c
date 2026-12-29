// Offline only. Run Build-DriveRoutes.ps1 with the local server directory.
#include "nav.c"
static float wrap_pi(float a){return atan2f(sinf(a),cosf(a));}
static float dist2d(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
#include "drive_grid.inc"
#include "drive_control.inc"
#include "hotwire_control.inc"
#include "drive_speed.inc"
#include "drive_arc.inc"
#include "drive_replay.inc"

typedef struct Anchor {float p[3]; int component; char label[24];} Anchor;
static Anchor anchors[40];
static int count,flags,starts,*components,objectives;
static float centres[16][3];
static unsigned char *lane,*wide,*centre;
static int trials,candidates,saved[4],requests,links;
static FILE *bank,*details;

// Attach objectives and actual spawn observations to the same deck.
static void attach(const NavGrid *g,const float *p,int spawn,int number)
{
    int cell=nav_cell_index(g,p[0],p[2]),best=-1;
    if(cell<0 || count>=24)return;
    float cost=1e8f,q[3],range=spawn?18.f:40.f;
    int r=(int)ceilf(range/g->cell);
    for(int dz=-r;dz<=r;dz++)for(int dx=-r;dx<=r;dx++){
        int x=cell%g->w+dx,z=cell/g->w+dz;
        if(x<0 || z<0 || x>=g->w || z>=g->h)continue;
        for(int l=0;l<L;l++){
            int k=(z*g->w+x)*L+l;
            if(!lane[k])continue;
            node_pos(g,k,q);
            float d=dist2d(q,p),dy=fabsf(q[1]-p[1]);
            if(d>range || dy>(spawn?2.4f:8.f))continue;
            float s=d+dy+5*(4-nav_clearance_table(g)[k]);
            if(s<cost){best=k;cost=s;}
        }
    }
    if(best<0)return;
    node_pos(g,best,q);
    for(int i=0;i<count;i++)
        if(components[best]==anchors[i].component && dist2d(q,anchors[i].p)<(spawn?20.f:2.f))return;
    Anchor *a=anchors+count++;
    memcpy(a->p,q,12);a->component=components[best];
    snprintf(a->label,sizeof a->label,"%s%d",spawn?"spawn":"flag",number);
}
// Sample within the field of play around recorded flags and spawns.
// Some maps also contain enormous, disconnected sky or background meshes.
static void sample_roads(const NavGrid *g,int open)
{
    int nodes=g->w*g->h*L;
    const unsigned char *clear=nav_clearance_table(g);
    int *pool=malloc(open*sizeof(int)),size=0;
    if(!open || !pool){free(pool);return;}
    for(int k=0;k<nodes;k++){
        if(!lane[k])continue;
        float q[3];node_pos(g,k,q);
        int nearby=0;
        for(int j=0;j<objectives+starts;j++){
            const float *p=j<objectives?centres[j]:anchors[j-objectives].p;
            if(fabsf(p[1]-q[1])<=16 && dist2d(q,p)<105){nearby=1;break;}
        }
        if(nearby)pool[size++]=k;
    }
    for(int i=0;i<10 && count<40;i++){
        int pick=-1;float best=0,q[3];
        for(int k=0;k<size;k++){
            int nd=pool[k];node_pos(g,nd,q);
            float d=1e6f;
            for(int j=0;j<count;j++)d=fminf(d,dist2d(q,anchors[j].p));
            float score=fminf(d,95.f)*(1+.45f*clear[nd]);
            if(d>20 && score>best){pick=nd;best=score;}
        }
        if(pick<0)break;
        Anchor *a=anchors+count++;
        a->component=components[pick];node_pos(g,pick,a->p);
        snprintf(a->label,sizeof a->label,"road%d",i);
    }
    // Urban maps often have isolated street blocks. Add a shorter lead-in
    // along a real open street when no other anchor covers that approach.
    for(int j=0;j<starts && count<40;j++){
        float best=0,q[3];int pick=-1;
        for(int k=0;k<size;k++){
            int nd=pool[k];if(components[nd]!=anchors[j].component)continue;
            node_pos(g,nd,q);
            float range=dist2d(q,anchors[j].p);
            if(range<45 || range>98 || fabsf(q[1]-anchors[j].p[1])>10)continue;
            float score=range+clear[nd]*12;
            if(score<=best)continue;
            int nearOther=0;
            for(int l=0;l<count;l++)if(dist2d(anchors[l].p,q)<22){nearOther=1;break;}
            if(nearOther || !nav_direct_route(g,NULL,q,anchors[j].p))continue;
            pick=nd;best=score;
        }
        if(pick<0)continue;
        Anchor *a=anchors+count++;
        a->component=components[pick];node_pos(g,pick,a->p);
        snprintf(a->label,sizeof a->label,"access%d",j);
    }
    free(pool);
}
static float simulate(const NavGrid *g,const Route *r,int type,int variant)
{
    trials++;
    return replay_drive(g,lane,r,type,variant,NULL);
}

static int plan(NavGrid *g,const float *a,const float *b,int mode,Route *r,const Route *first)
{
    float raw[3*128];
    nav_set_path_mask(mode==1?wide:mode==3?centre:lane);
    if(mode==2 && first->n>2)nav_set_vehicle_avoid(first->p[first->n/2],6);
    if(mode==1 || mode==3){
        int from=nearest_node(g,a[0],a[1],a[2]);float firstPoint[3];
        if(from<0)return 0;
        node_pos(g,from,firstPoint);if(dist2d(a,firstPoint)>.1f || fabsf(a[1]-firstPoint[1])>.1f)return 0;
    }
    int n=nav_find_path_sync(g,NULL,a[0],a[1],a[2],b[0],b[1],b[2],raw,127);
    nav_set_vehicle_avoid(NULL,0);nav_set_path_mask(lane);
    if(n<1 || dist2d(raw+3*(n-1),b)>.1f || fabsf(raw[3*n-2]-b[1])>.1f)return 0;
    r->n=1;memcpy(r->p,a,12);r->s[0]=0;
    for(int k=0;k<n;k++){
        float *q=raw+3*k,*prev=r->p[r->n-1];
        float length=dist2d(prev,q);
        if(length<.1f)continue;
        if(fabsf(q[1]-prev[1])>.45f+.4f*length || !nav_direct_route(g,NULL,prev,q))return 0;
        r->s[r->n]=r->s[r->n-1]+length;
        memcpy(r->p[r->n++],q,12);
    }
    return r->n>=2 && r->s[r->n-1]<dist2d(a,b)*2.25f;
}
static void compare_trip(NavGrid *g,Anchor *a,Anchor *b)
{
    if(a->component!=b->component || dist2d(a->p,b->p)<35)return;
    requests++;
    Route routes[4];int valid[4]={0};
    for(int m=0;m<4;m++){
        if(m==2 && (!valid[0] || routes[0].n<3))continue;
        if(!plan(g,a->p,b->p,m,routes+m,routes))continue;
        valid[m]=1;
        for(int j=0;j<m;j++)if(valid[j] && routes[j].n==routes[m].n &&
             !memcmp(routes[j].p,routes[m].p,12*routes[m].n))valid[m]=0;
        candidates+=valid[m];
    }
    nav_set_path_mask(lane);
    for(int type=0;type<4;type++){
        float best=1e8f;int win=-1;
        for(int m=0;m<4;m++)if(valid[m]){
            Route *r=routes+m;
            int ok=1;
            for(int j=1;j<r->n-1;j++)if(turn_too_tight(drive_shape(models[type]),r->p[j-1],r->p[j],r->p[j+1])){ok=0;break;}
            if(!ok)continue;
            float worst=0;
            for(int run=-1;run<=1;run++){
                float score=simulate(g,r,type,run);
                if(score<0){ok=0;break;}
                worst=fmaxf(worst,score);
            }
            if(ok && worst<best){best=worst;win=m;}
        }
        if(win<0)continue;
        Route *r=routes+win;
        fprintf(bank,"%d %.6f %d",type,best,r->n);
        for(int j=0;j<r->n;j++)fprintf(bank," %.9g %.9g %.9g",r->p[j][0],r->p[j][1],r->p[j][2]);
        fprintf(bank,"\n");
        fprintf(details,"%s,%s,%s,%s,%d,%d,%.1f,%.2f\n",g->level,a->label,b->label,models[type],win,r->n,r->s[r->n-1],best);
        saved[type]++;links++;
    }
}

// Broad coverage alone can miss the first street outside a depot. Probe
// three exits per observed vehicle, including vehicles in the same lot.
// The heading is only a seed. Live selection checks the actual heading.
static void departures(NavGrid *g,const char *folder,const char *map)
{
    char path[2048],line[512],name[96];int id=0,used=0;
    snprintf(path,sizeof path,"%s\\%s.vehicles",folder,map);
    FILE *fp=fopen(path,"r");if(!fp)return;
    while(used<64 && fgets(line,sizeof line,fp)){
        float p[3],yaw;id++;
        if(sscanf(line,"veh %95s%f%f%f%f",name,p,p+1,p+2,&yaw)!=5 ||
           strstr(name,"HELI") || strstr(name,"BOAT") || strstr(name,"Boat") ||
           strstr(name,"JETSKI") || strstr(name,"PLANE") || !isfinite(yaw))continue;
        nav_set_path_mask(lane);
        int node=nearest_node(g,p[0],p[1],p[2]);
        if(node<0 || !lane[node])continue;
        Anchor a,b;
        node_pos(g,node,a.p);
        if(dist2d(a.p,p)>9 || fabsf(a.p[1]-p[1])>2.2f)continue;
        a.component=b.component=components[node];used++;
        snprintf(a.label,sizeof a.label,"vehicle%d",id);
        int last[3]={-1,-1,-1};
        for(int k=0;k<3;k++){
            float best=0;
            for(int angle=-4;angle<=4;angle++){
                float h=yaw+(k-1)*.58f+angle*.0625f;
                for(int d=94;d>=36;d-=4){
                    float x=a.p[0]+d*sinf(h),z=a.p[2]+d*cosf(h);
                    int cell=nav_cell_index(g,x,z);
                    if(cell<0)continue;
                    for(int l=cell*L;l<(cell+1)*L;l++){
                        if(!lane[l] || components[l]!=a.component)continue;
                        float score=d+4*nav_clearance_table(g)[l]-2*abs(angle);
                        if(score<=best)continue;
                        node_pos(g,l,b.p);
                        if(fabsf(a.p[1]-b.p[1])>12 || !nav_direct_route(g,NULL,a.p,b.p))continue;
                        last[k]=l;best=score;
                    }
                }
            }
            if(last[k]<0)continue;
            node_pos(g,last[k],b.p);
            snprintf(b.label,sizeof b.label,"exit%d-%d",id,k);
            compare_trip(g,&a,&b);
        }
    }
    fclose(fp);
}

int main(int argc,char **argv)
{
    if(argc!=6){fprintf(stderr,"Expected grid, map name, flags, learned folder, output directory\n");return 2;}
    NavGrid *g=nav_load(argv[1]);if(!g)return 3;
    char path[2048],expected[128];
    snprintf(expected,sizeof expected,"%s_TurfWarLarge0",argv[2]);
    if(strncmp(g->level,argv[2],strlen(argv[2])) || g->level[strlen(argv[2])]!='_')return 4;
    int open=0;lane=drive_grid(g,&components,&open);
    if(!lane || !components)return 5;
    int nodes=g->w*g->h*L;
    wide=malloc(nodes);centre=malloc(nodes);if(!wide || !centre)return 6;
    const unsigned char *clear=nav_clearance_table(g);
    for(int k=0;k<nodes;k++)wide[k]=!lane[k]?0:clear[k]>=3?1:clear[k]>=2?2:0;
    for(int k=0;k<nodes;k++)centre[k]=lane[k] && clear[k]>=3 ? 1 : 0;
    g_syncMaxExpanded=130000;
    FILE *fp=fopen(argv[3],"r");if(!fp)return 7;
    char name[96];int num,id;float p[3];
    while(fscanf(fp,"%95s%d",name,&num)==2){
        if(num<1 || num>16)return 8;
        for(int i=0;i<num;i++){
            if(fscanf(fp,"%d%f%f%f",&id,p,p+1,p+2)!=4)return 9;
            if(!strcmp(name,argv[2]) && objectives<16){
                memcpy(centres[objectives++],p,12);
                if(!strcmp(expected,g->level))attach(g,p,0,id);
            }
        }
    }
    fclose(fp);flags=count;
    snprintf(path,sizeof path,"%s\\%s.vehicles",argv[4],argv[2]);
    fp=fopen(path,"r");
    if(fp){
        char line[512];int index=0;
        while(fgets(line,sizeof line,fp)){
            index++;
            if(sscanf(line,"veh %95s%f%f%f",name,p,p+1,p+2)!=4 || strstr(name,"HELI") ||
               strstr(name,"BOAT") || strstr(name,"Boat") || strstr(name,"JETSKI") || strstr(name,"PLANE"))continue;
            attach(g,p,1,index);
        }
        fclose(fp);
    }
    starts=count;nav_set_path_mask(lane);sample_roads(g,open);
    snprintf(path,sizeof path,"%s\\%s.drives",argv[5],g->level);
    bank=fopen(path,"w");if(!bank)return 10;
    fprintf(bank,"TBROAD1 %s %d %d %.9g %.9g %.9g\n",g->level,g->w,g->h,g->x0,g->z0,g->cell);
    snprintf(path,sizeof path,"%s\\%s.csv",argv[5],g->level);
    details=fopen(path,"w");if(!details)return 11;
    fprintf(details,"level,start,goal,model,planner,points,length_m,cost\n");
    for(int i=0;i<count;i++)for(int j=0;j<count;j++){
        if(i==j)continue;
        // Flag-to-flag trips, departures from observed spawn areas and
        // directed road corridors. Hotwire needs different exit headings.
        float distance=dist2d(anchors[i].p,anchors[j].p);
        if((i>=starts+10 || j>=starts+10) && distance>125)continue;
        if(j<flags || (j>=starts && (i>=starts || !flags || distance<130)))compare_trip(g,anchors+i,anchors+j);
    }
    if(open)departures(g,argv[4],argv[2]);
    if(!count && open){
        // Exercise disconnected grids as a diagnostic. Without an anchor
        // near a real objective or vehicle, these trials cannot be exported.
        for(int k=0;k<nodes;k++)if(lane[k]){
            float a[3],b[3];node_pos(g,k,a);
            for(int j=k+1;j<nodes;j++)if(lane[j] && components[j]==components[k]){
                node_pos(g,j,b);if(dist2d(a,b)<40)continue;
                Route test;
                if(plan(g,a,b,0,&test,NULL)){
                    requests++;candidates++;
                    for(int type=0;type<4;type++)for(int v=-1;v<=1;v++)simulate(g,&test,type,v);
                    break;
                }
            }
            break;
        }
    }
    if(fclose(bank) || fclose(details))return 12;
    printf("%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",g->level,open,flags,starts-flags,requests,candidates,trials,saved[0],saved[1],saved[2],saved[3],links);
    nav_set_path_mask(NULL);free(lane);free(wide);free(centre);free(components);nav_free(g);
    return 0;
}
