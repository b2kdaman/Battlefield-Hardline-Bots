#include "alcatraz_stairs.inc"
static int follow_flight(int i,Bot *b,void *soldier,const float *p,ULONGLONG t)
{
    static StairRun run[MAX_BOTS];
    StairRun *s=run+i;
    if(b->targetFlag<0 || b->enemy || b->doorId || b->doorCross || b->openingUntil ||
       b->brStage || b->takingAt || b->action || t<g_mx[i].vaultUntil ||
       g_fight[i].state!=CS_IDLE || g_gear[i].kind!=GS_NONE ||
       (b->buttons&(BTN_FIRE|BTN_JUMP|BTN_INTERACT))){
        s->active=0;return 0;
    }
    int n=b->wp>=0 && b->wp<b->npts?b->npts-b->wp:0;
    float aim[3];
    int step=flight_step(s,p,b->target,n?b->path+3*b->wp:NULL,n,b->spawnAt,t,aim);
    if(!step)return 0;
    if(step==2){
        H->log("flight: slot %d reached upper landing",i);
        nav_cancel_path(i);resume_drop(i);b->wp=b->npts=0;b->planAt=b->directAt=0;
        b->route=b->lroute=-1;
        return 0;
    }
    // Check the actual stair tread and chest clearance. No warp, forced
    // vault, route deletion or geometry change on a rejected attempt.
    float top[]={aim[0],aim[1]+.80f,aim[2]},bottom[]={aim[0],aim[1]-.85f,aim[2]},hit[3],normal[3];
    float chest[]={p[0],p[1]+1.2f,p[2]};
    if(!ray_cast(top,bottom,hit,normal) || normal[1]<.55f || last_hit_is_water())return 0;
    top[1]=hit[1]+1.2f;
    if(ray_cast(chest,top,NULL,NULL))return 0;
    if(s->started==t)H->log("flight: slot %d following diagonal",i);
    steer_towards(b,soldier,hit);b->buttons&=~BTN_SPRINT;
    b->why="walking";b->onFootRoute=b->recoveryAllowed=0;
    return 1;
}
