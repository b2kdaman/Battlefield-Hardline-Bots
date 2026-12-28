// Contacts are refreshed only after the current sight ray succeeds.
static int player_present(void *pl);
static int squad_leader(int i);
static void remember_contact(Fight *f,void *pl,const float *q,int part,ULONGLONG t)
{
    if (!part) { f->visible=0; return; }
    if (pl!=f->target || t-f->seenAt>1800) {
        f->target=pl; f->firstSeenAt=t;
        f->burstEnd=f->pauseEnd=f->flankUntil=f->supportUntil=0;
        f->anchorAt=t;
        memcpy(f->anchor,q,12);
    }
    if (dist2d(f->anchor,q)>3 || fabsf(f->anchor[1]-q[1])>1.5f) {
        f->anchorAt=t; memcpy(f->anchor,q,12);
    }
    f->visible=1; f->seenAt=t;
    f->aimH=part==2?1.5f:1.15f;
    memcpy(f->threat,q,12);
}

static int fresh_contact(const Fight *f,ULONGLONG t)
{
    return f->target && f->seenAt && t-f->seenAt<4000;
}

// Share only locations actually reported by a nearby friendly. A hunt
// waypoint can outlive the sighting, but it cannot follow a hidden player.
static const float *hunt_contact(int i,int team,const float *p,ULONGLONG t)
{
    const float *best=NULL;
    float score=95;
    for (int k=0;k<H->botCount;k++) {
        Fight *f=&g_fight[k];
        if (!fresh_contact(f,t) || !g_bot[k].alive || !H->bots[k] ||
            FIELD(H->bots[k],OFF_PLAYER_TEAM,int)!=team ||
            (k!=i && dist2d(p,g_bot[k].lastPos)>40)) continue;
        float cost=dist2d(p,f->threat)+2*fabsf(p[1]-f->threat[1])+(k==i?0:8);
        if (cost<score) { score=cost; best=f->threat; }
    }
    return best;
}

static int entrenched(const Fight *f,ULONGLONG t)
{
    return fresh_contact(f,t) && f->visible && t-f->anchorAt>=2600;
}

// Limit the number of alternate angles tested on a frame. A move must be
// traversable right now and lead to a view of the last observed position.
static int flank_point(int i,const float *p,const float *q,float *out)
{
    if (!g_nav || g_navBuilding) return 0;
    float d=dist2d(p,q);
    if (d<14 || d>55 || fabsf(p[1]-q[1])>6) return 0;
    float dx=(q[0]-p[0])/d,dz=(q[2]-p[2])/d;
    for (int k=0;k<4;k++) {
        float side=((i+k)%2?1:-1)*(k<2?9.f:5.f), forward=fminf(7,d*.28f);
        float x=p[0]+forward*dx+side*dz,z=p[2]+forward*dz-side*dx;
        if (!nav_snap(g_nav,x,p[1],z,out) || fabsf(out[1]-p[1])>1.3f ||
            fabsf((out[0]-p[0])*dz-(out[2]-p[2])*dx)<4 ||
            !foot_connector(p,out)) continue;
        float eye[]={out[0],out[1]+1.6f,out[2]};
        if (sees(eye,q)) return 1;
    }
    return 0;
}

// Pair a moving squadmate with one who has a confirmed firing lane.
// Each pair reserves both members for a short bound.
static int squad_bound(int i,Bot *b,Fight *f,void *soldier,int team,ULONGLONG t)
{
    const float *p=soldier_pos(soldier);
    if (!f->visible || f->state!=CS_FIGHT || b->inVehicle || b->brStage ||
        b->doorId || b->openingUntil || b->seatedSince || t-f->hurtAt<1200 ||
        (f->hp>=0 && f->hp<50) || dist2d(p,f->threat)<14) {
        f->flankUntil=f->supportUntil=0;
        return 0;
    }
    if (t>=f->flankUntil && t>=f->supportUntil && t>=f->boundAt &&
        t-f->firstSeenAt>(ULONGLONG)skills[i].flankDelay && dist2d(p,f->threat)<55) {
        f->boundAt=t+900+(i%6)*90;
        int leader=squad_leader(i);
        if (leader>=0) for (int j=0;j<H->botCount;j++) {
            Fight *a=&g_fight[j]; Bot *mate=&g_bot[j];
            if (j==i || !mate->alive || !mate->player || mate->player!=H->bots[j] ||
                mate->inVehicle || a->state!=CS_FIGHT || a->target!=f->target ||
                !a->visible || t-a->seenAt>300 || !a->lastFireAt || t-a->lastFireAt>900 ||
                t<a->flankUntil || t<a->supportUntil || t-a->hurtAt<1200 ||
                dist2d(p,mate->lastPos)>25 || FIELD(mate->player,OFF_PLAYER_TEAM,int)!=team ||
                squad_leader(j)!=leader) continue;
            if (!flank_point(i,p,f->threat,f->flank)) break;
            f->flankUntil=a->supportUntil=t+3200;
            f->boundAt=a->boundAt=t+9500;
            f->partner=j; a->partner=i;
            f->stepAt=0;
            break;
        }
    }
    if (t>=f->flankUntil && t>=f->supportUntil) return 0;
    int moving=t<f->flankUntil;
    if (f->partner<0 || f->partner>=H->botCount) {
        f->flankUntil=f->supportUntil=0; return 0;
    }
    Fight *a=&g_fight[f->partner];
    if (a->partner!=i || a->target!=f->target ||
        a->state!=CS_FIGHT || !g_bot[f->partner].alive || g_bot[f->partner].inVehicle ||
        t>=(moving?a->supportUntil:a->flankUntil)) {
        f->flankUntil=f->supportUntil=0; return 0;
    }
    if (moving) {
        if (dist2d(p,f->flank)<1.3f || (t>=f->stepAt && !foot_connector(p,f->flank))) {
            f->flankUntil=0; a->supportUntil=0; return 0;
        }
        if (t>=f->stepAt) f->stepAt=t+300;
        b->buttons&=~(BTN_FIRE|BTN_ZOOM|BTN_CROUCH);
        steer_towards(b,soldier,f->flank);
        b->why="flanking with covering fire";
        return 1;
    }
    return 0;
}

static int support_lane(const float *p,const float *q,const float *ally)
{
    float x=q[0]-p[0],z=q[2]-p[2];
    float u=((ally[0]-p[0])*x+(ally[2]-p[2])*z)/fmaxf(.1f,x*x+z*z);
    if (u<=0 || u>=1) return 1;
    return fabsf(ally[1]-p[1]-u*(q[1]-p[1]))>2 ||
           hypotf(ally[0]-p[0]-u*x,ally[2]-p[2]-u*z)>1.4f;
}

// Only recent friendly sightings count. Check a crouched medic's exposure
// at the casualty rather than assuming the nearest patient is safest.
static int revive_risk(int i,int team,const float *q,ULONGLONG t)
{
    Fight *self=&g_fight[i];
    if (self->hurtAt && t-self->hurtAt<1250) return 2;
    int checked=0,risk=0;
    for (int k=0;k<H->botCount && checked<4;k++) {
        int j=(i+k)%H->botCount;
        Fight *f=&g_fight[j];
        if (!fresh_contact(f,t) || t-f->seenAt>2500 || !g_bot[j].alive ||
            !H->bots[j] || FIELD(H->bots[j],OFF_PLAYER_TEAM,int)!=team ||
            dist2d(g_bot[j].lastPos,q)>36 || dist2d(f->threat,q)>48) continue;
        float eye[]={f->threat[0],f->threat[1]+1.55f,f->threat[2]};
        float body[]={q[0],q[1]+.95f,q[2]};
        checked++;
        if (!clear_line(eye,body)) continue;
        if (t-f->seenAt<900 || dist2d(f->threat,q)<12) return 2;
        risk=1;
    }
    return risk;
}

static int allies_near(int team,const float *q)
{
    for (int j=0;j<g_playerCount;j++) {
        void *pl=g_players[j];
        if (!pl || FIELD(pl,OFF_PLAYER_TEAM,int)!=team) continue;
        void *s=bot_soldier_raw(pl);
        if (!s) continue;
        const float *p=soldier_pos(s);
        if (p && fabsf(p[1]-q[1])<4 && dist2d(p,q)<8) return 1;
    }
    return 0;
}

static int seen_cluster(int team,const float *p,const float *q)
{
    float eye[]={p[0],p[1]+1.6f,p[2]};
    int count=0,checks=0;
    for (int j=0;j<g_playerCount && checks<5;j++) {
        void *pl=g_players[j];
        if (!pl || !player_alive_enemy(pl,team)) continue;
        const float *pos=soldier_pos(bot_soldier(pl));
        if (fabsf(pos[1]-q[1])>3 || dist2d(pos,q)>=6) continue;
        checks++;
        if (sees(eye,pos) && ++count>=2) return 1;
    }
    return 0;
}

static int toss_clear(const float *p,const float *q)
{
    float a[]={p[0],p[1]+1.5f,p[2]};
    for (int k=1;k<=4;k++) {
        float u=.25f*k;
        float b[]={p[0]+u*(q[0]-p[0]),p[1]+1.5f+u*(q[1]-p[1]-.9f)+10*u*(1-u),p[2]+u*(q[2]-p[2])};
        if (!clear_line(a,b)) return 0;
        memcpy(a,b,12);
    }
    return 1;
}
