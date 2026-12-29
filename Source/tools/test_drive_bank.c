// Reopen generated files with the exact runtime reader. No Frostbite hooks.
#include "nav.c"
#include <assert.h>
#define BRAIN_PATH_MAX 128
#define MAX_BOTS 64
static float wrap_pi(float a){return atan2f(sinf(a),cosf(a));}
static float dist2d(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
#include "drive_grid.inc"
#include "drive_control.inc"
#include "hotwire_control.inc"
#include "drive_arc.inc"
#include "drive_speed.inc"
#include "drive_replay.inc"
static int hazard,blocked;
static int road_conflict(const float *p,const float *path,int n,ULONGLONG t){return hazard;}
static int drive_join_clear(const float *a,const float *b,float width,int deck){return !blocked;}
#include "drive_bank.inc"

int main(int argc,char **argv)
{
    if(argc!=3 && argc!=4)return 2;
    FILE *report=argc==4?fopen(argv[3],"w"):NULL;
    if(argc==4 && !report)return 3;
    if(report)fprintf(report,"grid,idx,model,run,passed,seconds,deviation,moving,steering,changes,quick,brakes\n");
    NavGrid *g=nav_load(argv[1]);assert(g);
    FILE *fp=fopen(argv[2],"r");assert(fp);
    assert(sim_read(fp,g));int stored=simCount;
    int *groups=NULL,open=0;
    unsigned char *mask=drive_grid(g,&groups,&open);assert(mask);
    nav_set_path_mask(mask);
    int joined=0,linked=0;
    int misses=0;
    for(int i=0;i<stored;i++){
        SimDrive *r=simLines+i;
        DriveShape car=drive_shape(models[r->type]);
        assert(sim_class(car)==r->type);
        float *a=simPoints[r->offset],*b=simPoints[r->offset+r->count-1];
        for(int k=1;k<r->count;k++){
            int j=r->offset+k;
            assert(nav_direct_route(g,NULL,simPoints[j-1],simPoints[j]));
            if(k+1<r->count)assert(!turn_too_tight(car,simPoints[j-1],simPoints[j],simPoints[j+1]));
        }
        // Simulate the actual saved points. A successful join alone can
        // select a neighbouring route and never exercise this one.
        Route route={0};
        assert(r->count<=CAP);
        route.n=r->count;
        for(int k=0;k<route.n;k++){
            memcpy(route.p[k],simPoints[r->offset+k],sizeof route.p[k]);
            if(k)route.s[k]=route.s[k-1]+dist2d(route.p[k-1],route.p[k]);
        }
        for(int v=-1;v<=1;v++){
            ReplayStats stats={0};
            int ok=replay_drive(g,mask,&route,r->type,v,&stats)>=0;
            misses+=!ok;
            DriveTotals *c=&stats.controls;
            if(report)fprintf(report,"%s,%d,%d,%d,%d,%.3f,%.4f,%.3f,%.4f,%u,%u,%u\n",
                g->level,i,r->type,v,ok,stats.seconds,stats.peak,
                c->seconds,c->steering,c->changes,c->quick,c->brakes);
        }
        float out[BRAIN_PATH_MAX*3],yaw=hw_bearing(a,simPoints[r->offset+1]);
        int n=sim_pick(g,a,a,b,yaw,car,out,1);
        if(n){
            assert(n<=BRAIN_PATH_MAX && dist2d(out+3*(n-1),b)<=18);
            joined++;
        }
        // A synthetic parking approach and a detour. The live route must
        // survive a failed splice unchanged, including its destination.
        if(!linked && r->count==2){
            float p[]={a[0]-8*sinf(yaw),a[1],a[2]-8*cosf(yaw)};
            float plan[3*BRAIN_PATH_MAX],original[9];
            memcpy(plan,a,12);memcpy(plan+6,b,12);
            plan[3]=(a[0]+b[0])*.5f+10*cosf(yaw);
            plan[4]=(a[1]+b[1])*.5f;
            plan[5]=(a[2]+b[2])*.5f-10*sinf(yaw);
            memcpy(original,plan,sizeof original);
            hazard=1;assert(!sim_splice(g,p,plan,3,car,1));hazard=0;
            assert(!memcmp(plan,original,sizeof original));
            int size=sim_splice(g,p,plan,3,car,1);
            if(size){
                assert(size<=BRAIN_PATH_MAX && !memcmp(a,plan,12));
                assert(dist2d(b,plan+3*(size-1))<.1f);
                linked++;
            }
        }
        if(!i){
            hazard=1;assert(!sim_pick(g,a,a,b,yaw,car,out,1));hazard=0;
            blocked=1;assert(!sim_pick(g,a,a,b,yaw,car,out,1));blocked=0;
            float roof[]={b[0],b[1]+500,b[2]};
            assert(!sim_pick(g,a,a,roof,yaw,car,out,1));
        }
    }
    rewind(fp);g->w++;assert(!sim_read(fp,g) && !simCount);g->w--;fclose(fp);
    assert(!sim_read(NULL,g) && !simCount);
    printf("%s,%d,%d\n",g->level,stored,joined);
    nav_set_path_mask(NULL);free(mask);free(groups);nav_free(g);
    if(report && (ferror(report) || fclose(report)))return 4;
    if(misses)fprintf(stderr,"%d of %d saved starts failed replay\n",misses,3*stored);
    return joined!=stored || misses;
}
