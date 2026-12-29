#include "passage.inc"
static int yield_passage(Bot *b,int team,int kind,int key,const float *p,const float *gate,ULONGLONG t)
{
    int i=(int)(b-g_bot);
    if(i<0 || i>=MAX_BOTS || !b->alive || b->enemy || b->inVehicle || b->openingUntil ||
       b->takingAt || b->brStage || b->doorCross || g_fight[i].state!=CS_IDLE ||
       (b->buttons&(BTN_FIRE|BTN_JUMP|BTN_INTERACT)) || t<g_mx[i].vaultUntil ||
       fabsf(p[1]-gate[1])>2.4f || team<1 || team>2)return 0;
    float d=dist2d(p,gate);
    if(d>4.5f)return 0;
    for(int j=0;j<H->botCount;j++){
        Bot *m=g_bot+j;
        if(passage[j].until>t && (!m->alive || m->inVehicle || m->enemy || !m->player ||
            m->spawnAt!=passage[j].life || g_fight[j].state!=CS_IDLE ||
            dist2d(m->lastPos,passage[j].gate)>5))passage[j].until=0;
    }
    if(!passage_request(i,team,kind,key,gate,d,b->spawnAt,roundStarted,t,H->botCount))return 0;
    if(!b->queueSince || b->queueSince<=b->spawnAt)b->queueSince=t;
    b->buttons&=~BTN_SPRINT;b->fwd=b->strafe=0;b->why="yielding at passage";
    b->onFootRoute=b->recoveryAllowed=0;
    b->progressAt=t;memcpy(b->progressPos,p,12);
    return 1;
}
