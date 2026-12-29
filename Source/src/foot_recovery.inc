typedef struct FootRecovery {
    MotionMemory movement;
    RouteProgress progress;
    float previousAngle;
    ULONGLONG avoidUntil;
    void *soldier;
    ULONGLONG life, round, probeAt, escapeUntil, blockedUntil;
    float escape[3], blockedHeading;
} FootRecovery;
static FootRecovery footRecovery[MAX_BOTS];

static int foot_step_floor(const float *pos, float heading, float distance, float *out)
{
    float start[3]={pos[0]+distance*sinf(heading),pos[1]+1.2f,pos[2]+distance*cosf(heading)};
    float end[3]={start[0],pos[1]-1.05f,start[2]}, normal[3];
    return ray_cast(start,end,out,normal) && normal[1]>0.62f && !last_hit_is_water();
}

static void foot_recovery_tick(int i, Bot *b, void *soldier, ULONGLONG t)
{
    FootRecovery *state=footRecovery+i;
    if (state->soldier!=soldier || state->life!=b->spawnAt || state->round!=roundStarted) {
        memset(state,0,sizeof *state);
        state->soldier=soldier;state->life=b->spawnAt;state->round=roundStarted;
    }
    if ((beatExit[i].active && t<beatExit[i].deadline && beatExit[i].life==soldier) ||
        (!b->onFootRoute && !b->recoveryAllowed && t>=state->escapeUntil) || b->enemy || g_fight[i].state!=CS_IDLE ||
        g_gear[i].kind!=GS_NONE || b->doorId || b->openingUntil || b->brStage ||
        b->inVehicle || b->seatedSince || b->takingAt || b->doorCross || b->action ||
        (b->buttons & (BTN_JUMP|BTN_INTERACT|BTN_FIRE)) || t<g_mx[i].vaultUntil ||
        (b->targetFlag>=0 && b->targetFlag<g_cpCount && in_area(soldier_pos(soldier),&g_fi[b->targetFlag],0.75f))) {
        state->movement.count=0;state->escapeUntil=state->blockedUntil=0;
        return;
    }
    const float *pos=soldier_pos(soldier);
    if (g_nav && !g_navBuilding && nav_is_water(g_nav,pos[0],pos[1],pos[2])) {
        state->movement.count=0;state->escapeUntil=state->blockedUntil=0;
        return;
    }
    if (t<state->escapeUntil) {
        int canContinue=dist2d(pos,state->escape)>0.85f && fabsf(pos[1]-state->escape[1])<1.6f;
        if (canContinue && t>=state->probeAt) {
            state->probeAt=t+330;
            canContinue=foot_connector(pos,state->escape);
        }
        if (canContinue) {
            steer_towards(b,soldier,state->escape);
            b->buttons &= ~BTN_SPRINT;
            b->why="walking clear of an obstruction";
            return;
        }
        state->escapeUntil=state->progress.last=0;
        nav_cancel_path(i);resume_drop(i);b->npts=b->wp=0;b->planAt=0;
    }
    int moving=fabsf(b->fwd)+fabsf(b->strafe)>=.22f;
    if (!moving && !b->recoveryAllowed) return;
    float goal=atan2f(b->target[0]-pos[0],b->target[2]-pos[2]);
    float movement=moving ? soldier_yaw(soldier)+atan2f(b->strafe*g_strafeSign,b->fwd) : goal;
    int stalled=b->recoveryAllowed && local_stall(&state->progress,pos,t,i);
    if (stalled || (moving && motion_record(&state->movement,pos,t,1))) {
        if(stalled && change_entrance(b,pos,t)){
            if(b->route>=0)route_note_stuck(b->route);
            nav_cancel_path(i);resume_drop(i);b->wp=b->npts=0;
            b->route=b->lroute=-1;b->directAt=0;
        }
        // A short retreat can fit where a full stride crosses a wall.
        // Rank exits by progress and clearance, penalizing the last failed side.
        static const float angles[]={.75f,-.75f,1.5f,-1.5f,2.25f,-2.25f,3.14159f,0};
        float best=-1e6f,heading=0;
        for (int j=0;j<8;j++) {
            int side=j<6 && (i&1) ? j^1:j;
            float a=movement+angles[side],point[3];
            for (int nearStep=0;nearStep<2;nearStep++) {
                float len=nearStep?1.55f:3.3f;
                if (!foot_step_floor(pos,a,len,point) || !playarea_inside(point[0],point[2],0) ||
                    !foot_connector(pos,point) || (tdm_mode() && !tdm_segment_inside(pos,point))) continue;
                float score=exit_score(a-goal,len,point[1]-pos[1],a-state->previousAngle,t<state->avoidUntil);
                if (j==7 && moving) score-=3;
                if (score>best) { best=score; heading=a; memcpy(state->escape,point,12); }
                break;
            }
        }
        if (best>-1e5f) {
            state->previousAngle=heading;state->avoidUntil=t+13500;
            state->escapeUntil=t+2400;state->probeAt=t+250;
            state->progress.last=state->movement.count=0;
            if (g_nav && !g_navBuilding && b->wp>=0 && b->wp<b->npts &&
                dist2d(pos,b->path+3*b->wp)<6) nav_walk_loop(i,g_nav,b->path+3*b->wp);
            nav_cancel_path(i);resume_drop(i);b->npts=b->wp=0;b->planAt=b->directAt=0;
            b->route=b->lroute=-1; b->fixedDetourUntil=t+3500;
            steer_towards(b,soldier,state->escape);b->buttons&=~BTN_SPRINT;
            b->why="walking clear of an obstruction";
            bot_outcome(i,"Infantry detour after repeated blockage",t);
            return;
        }
    }
    if (!moving) return;
    if (t>=state->probeAt) {
        float floor[3];
        state->probeAt=t+230+(i%5)*35;
        int safe=foot_step_floor(pos,movement,1.65f,floor);
        if (safe && tdm_mode()) safe=tdm_segment_inside(pos,floor);
        if (!safe) { state->blockedHeading=movement;state->blockedUntil=state->probeAt; }
        else state->blockedUntil=0;
    }
    if (t<state->blockedUntil && fabsf(wrap_pi(movement-state->blockedHeading))<0.70f) {
        b->fwd=b->strafe=0;
        b->buttons &= ~BTN_SPRINT;
    }
}
