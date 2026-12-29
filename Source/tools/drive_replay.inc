// Offline controller shared by route selection and the saved-file regression.
// Keep the controller and grid checks identical for both passes.
#include "drive_sim.inc"
#include "drive_sample.inc"

typedef struct ReplayStats {
    DriveTotals controls;
    float seconds, peak;
} ReplayStats;
static const char *models[]={"MOTORCYCLE","SEDAN","SUV","TRUCK"};

static int surface(const NavGrid *g,const unsigned char *lane,float x,float y,float z,int wheel)
{
    int c=nav_cell_index(g,x,z);
    if(c<0)return -1;
    int best=-1;float delta=1.55f;
    for(int l=0;l<L;l++){
        int k=c*L+l;
        if((g->flags[k]&NAV_WALKABLE) && !(g->flags[k]&NAV_WATER) &&
           (wheel || lane[k]) && fabsf(g->height[k]-y)<delta){best=k;delta=fabsf(g->height[k]-y);}
    }
    return best;
}
// Bicycle model with finite steering slew, the current hybrid controller,
// and checks at the centre and both wheel tracks on the real layered grid.
static float replay_drive(const NavGrid *g,const unsigned char *lane,const Route *r,
                          int type,int variant,ReplayStats *stats)
{
    DriveSample sample={0};
    DriveShape car=drive_shape(models[type]);
    float offset=.35f*variant,dt=.05f,end=r->s[r->n-1],last=0,peak=0,pedal=0;
    DriveCruise cruise={0};
    Car c={0};
    c.yaw=heading(r->p[0],r->p[1]);c.speed=variant?6.f:0.f;
    c.p[0]=r->p[0][0]+offset*cosf(c.yaw);c.p[2]=r->p[0][2]-offset*sinf(c.yaw);
    int leg=1,previous=-1;
    c.p[1]=r->p[0][1];
    float effort=0,prior=0;
    for(int tick=0;tick<(int)(20*(12+end/3));tick++){
        float s=0,aim[3];
        float cross=project(r,c.p,&leg,&s);
        if(cross>3.5f || !isfinite(cross))return -1;
        peak=fmaxf(cross,peak);
        // Follow the actual mesh height through dips and crests. A long
        // straight segment need not have a constant gradient.
        int node=surface(g,lane,c.p[0],c.p[1],c.p[2],0);
        if(node<0)return -1;
        if(previous>=0 && node!=previous && !straight_walkable(g,previous,node))return -1;
        previous=node;c.p[1]=g->height[node];
        for(int side=-1;side<=1;side+=2){
            float w=side*car.halfWidth;
            if(surface(g,lane,c.p[0]+w*cosf(c.yaw),c.p[1],c.p[2]-w*sinf(c.yaw),side)<0)return -1;
        }
        if(leg==r->n-1 && dist2d(c.p,r->p[leg])<4 && fabsf(c.p[1]-r->p[leg][1])<2.2f){
            if(stats){stats->seconds=tick*dt;stats->peak=peak;}
            return tick*dt+peak*1.8f+effort;
        }
        float look=fminf(16,4+.4f*car.turnRadius+.5f*c.speed);
        if(cross>2)look=fmaxf(3,look-cross*1.4f);
        if(leg+1<r->n){
            float turn=fabsf(wrap_pi(heading(r->p[leg],r->p[leg+1])-heading(r->p[leg-1],r->p[leg])));
            if(turn>.65f){
                float entry=drive_turn_entry(car,turn,c.speed),rem=r->s[leg]-s;
                look=fminf(look,rem+(rem>entry?0:fminf(5,.8f*entry)));
            }
        }
        aim_at(r,leg,s+look,aim);
        float err=wrap_pi(heading(c.p,aim)-c.yaw);
        float command=drive_hybrid_steer(car,err,last,dist2d(c.p,aim),c.speed,c.steer,tick?dt:0);
        last=err;
        float bend,at,proj[3];
        const float *origin=drive_bend_origin(c.p,r->p[leg],1,err,proj);
        float vmax=type==0?20.f:16.f;
        float limit=drive_bend_limit(origin,r->p[leg],r->n-leg,c.speed,vmax,&bend,&at);
        limit=fminf(limit,hw_corner_limit(car,err,dist2d(c.p,aim)));
        if(fabsf(err)>1)limit=fminf(limit,6);
        pedal=drive_cruise_pedal(&cruise,1+tick*50,c.speed,limit,pedal,0,bend>.5f || fabsf(err)>.42f,(tick%6)*50);
        effort+=.035f*fabsf(command-prior)+dt*(pedal<0?.4f:0);
        if(stats)drive_sample(&stats->controls,&sample,1+50*tick,c.speed>=3,command,pedal);
        prior=command;
        c.speed=clip(c.speed+dt*(pedal<0?-8.f:pedal>0?4.f:-1.f),0,vmax+1);
        advance(&c,command,dt,car.turnRadius*(1.f+.1f*variant));
    }
    return -1;
}
