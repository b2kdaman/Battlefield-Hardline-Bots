// Persist only world geometry. Never persist player identities or inputs.
#define MAX_CROSSINGS 48
static Crossing crossings[MAX_CROSSINGS];
static int crossingCount,crossingCursor;
static unsigned crossingGrid;
static ULONGLONG crossingProbe[MAX_BOTS];
static int crossing_safe(const Crossing *c)
{
    if(!crossing_geometry(c) || !approach_supported(c->a) || !approach_supported(c->b) ||
       nav_fixed_wall_blocks(c->a,c->b))return 0;
    float dist=dist2d(c->a,c->b),h;
    return low_obstacle(c->a,(c->b[0]-c->a[0])/dist,(c->b[2]-c->a[2])/dist,
        fminf(dist,2.8f),&h) && g_lastHitDist<dist-.35f &&
        dist2d(g_lastLand,c->b)<1.6f && fabsf(g_lastLand[1]-c->b[1])<.55f;
}
static int crossing_duplicate(const Crossing *c)
{
    for(int k=0;k<crossingCount;k++){
        Crossing *q=crossings+k;
        if(dist2d(q->a,c->a)<1 && dist2d(q->b,c->b)<1 &&
           fabsf(q->a[1]-c->a[1])<.55f && fabsf(q->b[1]-c->b[1])<.55f)return 1;
    }
    return 0;
}
static void crossing_path(char *file,size_t size)
{
    snprintf(file,size,"Thugbot_learned\\%s.crossings",g_levelKey);
}
static void crossing_tick(void)
{
    if(!g_nav || g_navBuilding || !g_levelKey[0] || !g_rayCaster)return;
    if(crossingGrid!=g_nav->serial){
        crossingGrid=g_nav->serial;crossingCount=crossingCursor=0;
        char path[180];crossing_path(path,sizeof path);
        FILE *fp=fopen(path,"r");
        if(fp){
            Crossing c;
            while(crossingCount<MAX_CROSSINGS && fscanf(fp,"%f%f%f%f%f%f",c.a,c.a+1,c.a+2,c.b,c.b+1,c.b+2)==6){
                if(crossing_geometry(&c) && !crossing_duplicate(&c))crossings[crossingCount++]=c;
            }
            fclose(fp);
        }
    }
    // One validation per sampling interval. A destroyed prop or changed
    // landing must not leave a stale link on the next load.
    if(crossingCursor<crossingCount){
        Crossing *c=crossings+crossingCursor++;
        if(crossing_safe(c))nav_add_link(g_nav,c->a,c->b,3.f);
        else { *c=crossings[--crossingCount];crossingCursor--; }
    }
}
static void crossing_learn(const Crossing *c)
{
    if(!g_nav || g_navBuilding || crossingGrid!=g_nav->serial || crossingCount>=MAX_CROSSINGS ||
       crossing_duplicate(c) || !crossing_safe(c))return;
    crossings[crossingCount++]=*c;
    char file[180];crossing_path(file,sizeof file);
    FILE *fp=fopen(file,"a");
    if(fp){
        fprintf(fp,"%.2f %.2f %.2f %.2f %.2f %.2f\n",c->a[0],c->a[1],c->a[2],c->b[0],c->b[1],c->b[2]);
        fclose(fp);
    }
    float d=dist2d(c->a,c->b),dir[]={(c->b[0]-c->a[0])/d,(c->b[2]-c->a[2])/d};
    int k=bl_note_stuck(g_learn,BL_FOOT,c->a,dir,(long)time(NULL));
    if(k>=0)bl_note_result(g_learn,k,1,1,(long)time(NULL));
    g_humanVaults++;
    H->log("learn: confirmed human crossing at %.1f %.1f",c->a[0],c->a[2]);
}
static void crossing_replay(int i,Bot *b,void *soldier,const float *p,const float *aim,ULONGLONG t)
{
    if(!crossingCursor || !g_nav || g_navBuilding || crossingGrid!=g_nav->serial ||
       !b->onFootRoute || b->action || b->takingAt || b->doorCross || t<g_mx[i].vaultUntil ||
       (b->buttons&(BTN_INTERACT|BTN_FIRE|BTN_JUMP)) || t<crossingProbe[i])return;
    crossingProbe[i]=t+120;
    for(int k=0;k<crossingCursor;k++){
        Crossing *c=crossings+k;
        if(!crossing_forward(c,p,aim,soldier_yaw(soldier)) || !crossing_safe(c))continue;
        for(int j=0;j<g_playerCount;j++){
            void *s=bot_soldier(g_players[j]);
            if(s && s!=soldier && dist2d(soldier_pos(s),c->b)<1.25f &&
                fabsf(soldier_pos(s)[1]-c->b[1])<1.6f)return;
        }
        movement_force_vault(i,b,t);
        if(t<g_mx[i].vaultUntil)b->why="following a learned crossing";
        break;
    }
}
