#include <assert.h>
#include "nav.c"
#define MAX_BOTS 64
#define MAX_ROUTES 8
typedef struct SRoute { char from[40],to[40];int n,fails;ULONGLONG retryAt;} SRoute;
static SRoute g_routes[MAX_ROUTES];static int g_routeN,g_routesFull,g_routesDirty;
static float dist2d(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
static float wrap_pi(float a){return atan2f(sinf(a),cosf(a));}
#include "pair_retry.inc"
#include "entrance_memory.inc"
#include "approach_grid.inc"
#include "passage.inc"
#include "alcatraz_stairs.inc"
#include "drive_control.inc"
#include "drive_arc.inc"
#include "crossing.inc"

static int blocked;
static int clear_arc(const float *a,const float *b,float width,int deck)
{
    assert(width>1 && deck && dist2d(a,b)>0);
    return !blocked;
}
static int reject(const float *p){return 0;}
static void policies(void)
{
    for(int reverse=0;reverse<=1;reverse++){
        g_routeN=1+reverse;
        g_routes[0]=(SRoute){"spawn1#9","flag@-33,-2",42,3};
        if(reverse)g_routes[1]=(SRoute){"flag@-33,-2","spawn1#9",44,0};
        remember_route_failure(0,"spawn1#9","flag@-33,-2",500);
        assert(!g_routes[0].n && g_routes[0].retryAt>500 && g_routesDirty);
        if(reverse)assert(g_routes[1].n==44 && !g_routes[1].fails);
    }
    remember_route_failure(-1,"A","B~R",500);
    assert(g_routeN==3 && !strcmp(g_routes[2].to,"B~R"));
    EntranceMemory m={0};
    assert(entrance_choose(&m,3,1000,1)==1);
    assert(entrance_choose(&m,3,2000,1)==2);
    assert(entrance_choose(&m,3,3000,1)==2);
    assert(entrance_choose(&m,3,19500,1)==0);
    float p[]={0,0,0},q[]={0,0,7},back[]={2,0,.3f},right[]={7,0,7};
    assert(!passage_request(0,1,1,8,p,2,1,99,1000,4));
    assert(passage_request(1,1,1,8,p,3,1,99,1010,4));
    assert(!passage_request(2,2,1,8,p,2,1,99,1010,4));
    assert(!passage_request(3,1,1,9,p,2,1,99,1010,4));
    assert(!passage_request(1,1,1,8,p,3,1,99,1500,4));
    assert(!passage_request(0,1,2,0,p,2,1,100,2000,4));
    assert(passage_request(1,1,2,0,p,2,1,100,2100,4));
    assert(!passage_request(0,1,2,0,p,2,1,100,3050,4));
    assert(!passage_request(1,1,2,0,p,2,1,100,3080,4));
    float pc[]={0,0,12},high[]={0,5,12},nearPoint[]={0,0,11},path[]={0,0,7,0,0,14};
    for(int sample=1;sample<=60;sample++){
        passage_watch(0,1,p,100*sample,1,1);
        passage_watch(1,1,pc,100*sample,1,1);
        passage_watch(2,1,nearPoint,100*sample,1,1);
        passage_watch(3,1,high,100*sample,1,1);
        passage_watch(4,2,pc,100*sample,1,1);
        passage_watch(5,1,pc,100*sample,1,1);
    }
    assert(passage_ahead(0,5,p,path,2,6000)==-1);
    assert(passage_ahead(0,6,p,path,2,6000)==1);
    assert(passage_ahead(0,6,p,path,2,7000)==-1);
    passage_watch(5,1,p,6100,1,1);
    assert(passage_ahead(0,6,p,path,2,6100)==-1);
    StairRun run={0};
    float approach[]={-26.3f,100.7f,24.6f},flight[]={-24.6f,102.2f,28.f},upper[]={-18.7f,105.7f,31.4f};
    float trapped[]={-20.8f,100.5f,27.6f},entry[3];
    assert(!flight_step(&run,approach,upper,NULL,0,1,1000,entry));
    assert(flight_step(&run,trapped,upper,flight,1,1,1100,entry)==1 && entry[2]<24);
    assert(flight_step(&run,approach,upper,flight,1,1,1500,entry)==1 && entry[1]>101);
    assert(flight_step(&run,upper,upper,NULL,0,1,2800,entry)==2);
    assert(!flight_step(&run,approach,upper,flight,1,1,3200,entry));
    assert(flight_step(&run,approach,upper,flight,1,2,3400,entry)==1);
    assert(!flight_step(&run,approach,upper,flight,1,2,9500,entry));
    DriveShape sedan=drive_shape("SEDAN"),truck=drive_shape("TRUCK");
    assert(turn_too_tight(sedan,p,q,back) && turn_too_tight(truck,p,q,back));
    assert(!turn_too_tight(sedan,p,q,right) && turn_too_tight(truck,p,q,right));
    LocalArc arc; float left[]={-6,0,9};
    assert(pick_arc(p,0,sedan,10,left,0,clear_arc,&arc) && arc.steer>0 && arc.end[0]<0);
    assert(pick_arc(p,0,truck,12,right,0,clear_arc,&arc) && arc.steer<0 && arc.end[0]>0);
    blocked=1;assert(!pick_arc(p,0,truck,10,right,0,clear_arc,&arc));
    CrossingTrace tr={0};Crossing hop;
    float crest[]={0,1,1},land[]={0,0,2.7f},follow[]={0,.1f,3.5f};
    assert(!crossing_sample(&tr,p,crest,250,0,&hop));
    assert(!crossing_sample(&tr,crest,land,500,1,&hop));
    assert(crossing_sample(&tr,land,follow,750,1,&hop));
    assert(crossing_forward(&hop,p,q,0) && !crossing_forward(&hop,p,q,3.14f));
    assert(!crossing_sample(&tr,p,crest,1000,0,&hop));
    assert(!crossing_sample(&tr,crest,land,1250,0,&hop));
    assert(!crossing_sample(&tr,land,follow,1500,0,&hop));
    assert(!crossing_sample(&tr,follow,q,3400,1,&hop));
    assert(!tr.at);
    puts("PASS retry identity, approach memory, cooperative passages, vehicle arcs, crossing observation");
}

static int walk(NavGrid *g,const float *from,const float *to)
{
    float out[384];
    nav_cancel_path(120);nav_set_path_owner(120);
    for(int k=0;k<500;k++){
        int n=nav_find_path(g,NULL,from[0],from[1],from[2],to[0],to[1],to[2],out,128);
        if(!nav_last_deferred())return nav_last_partial()?1:n?2:0;
        nav_process_paths(10);
    }
    assert(0);return 0;
}
static int grids(const char *dir,const char *cases,const char *report)
{
    FILE *csv=report?fopen(report,"w"):NULL;
    if(report && !csv){perror(report);return 2;}
    if(csv)fputs("code,start,goal,before,after,source_snap,goal_snap,from_x,from_y,from_z,to_x,to_y,to_z\n",csv);
    const char *result[]={"failed","partial","full"};
    FILE *fp=fopen(cases,"r");assert(fp);
    char name[64],file[512];int count,nmaps=0,pairs=0,old[3]={0},current[3]={0},improved=0,regressed=0;
    int height=0,trial=0;
    while(fscanf(fp,"%63s%d",name,&count)==2){
        assert(count>1 && count<=16);
        snprintf(file,sizeof file,"%s\\%s_TurfWarLarge0.v8.nav",dir,name);
        NavGrid *g=nav_load(file);
        if(!g){fprintf(stderr,"Cannot load %s\n",file);return 2;}
        float input[16][3],base[16][3],point[16][3];int id[16],valid[16],orig=0,now=0;
        for(int i=0;i<count;i++){
            float *p=input[i];
            assert(fscanf(fp,"%d%f%f%f",id+i,p,p+1,p+2)==4);
            valid[i]=nav_snap(g,p[0],p[1],p[2],base[i]);if(!valid[i])memcpy(base[i],p,12);
            ApproachSet set;approach_build(g,p,15,NULL,&set);
            memcpy(point[i],set.count?set.point[0]:base[i],12);
            if(!valid[i]){
                ApproachSet check;approach_build(g,p,15,reject,&check);assert(!check.count);
                printf("  flag %d: %.1f -> %.1f (%d entries)\n",id[i],p[1],point[i][1],set.count);
            }
        }
        for(int i=0;i<count;i++)for(int j=0;j<count;j++)if(i!=j){
            int a=walk(g,base[i],base[j]),b=walk(g,point[i],point[j]);
            if(csv)fprintf(csv,"%s,%d,%d,%s,%s,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n",
                name,id[i],id[j],result[a],result[b],valid[i],valid[j],
                point[i][0],point[i][1],point[i][2],point[j][0],point[j][1],point[j][2]);
            old[a]++;current[b]++;pairs++;orig+=a==2;now+=b==2;
            improved+=a<2 && b==2;regressed+=a==2 && b<2;
            if(!valid[i] || !valid[j]){height+=b==2;trial++;}
        }
        printf("%s full %d -> %d of %d\n",name,orig,now,count*(count-1));
        fflush(stdout);nav_cancel_paths();nav_free(g);nmaps++;
    }
    fclose(fp);
    if(csv && fclose(csv)){perror(report);return 2;}
    printf("Grid audit %d maps, %d pairs. Full %d -> %d, partial %d -> %d, failed %d -> %d. Gained %d lost %d. Missing-node recoveries %d/%d\n",
        nmaps,pairs,old[2],current[2],old[1],current[1],old[0],current[0],improved,regressed,height,trial);
    return !(nmaps==25 && pairs==430 && height>=23 && regressed==0 && current[2]>=347 && current[0]==0);
}
int main(int argc,char **argv)
{
    policies();return argc==1?0:(argc==3 || argc==4)?grids(argv[1],argv[2],argc==4?argv[3]:NULL):2;
}
