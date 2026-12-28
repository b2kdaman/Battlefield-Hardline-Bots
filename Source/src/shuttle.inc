// Dedicated transport flights. A pad is a ground point, not the aircraft origin.
// Reservations on foot never count as a passenger for departure.
typedef struct Shuttle {
    void *vehicle, *pilot;
    int team, padKnown, boarding, loaded, riders, flag;
    float pad[3], cover[3];
    int side;
    ULONGLONG coverUntil, contestedAt;
    ULONGLONG seen, next, waiting, firstRider, leg, retry[MAX_CPS], padScan;
} Shuttle;
static Shuttle shuttles[MAX_BOTS];

typedef struct DoorCrew {
    void *vehicle, *player;
    int seat;
    ULONGLONG reading, firing;
} DoorCrew;
static DoorCrew doorCrew[MAX_BOTS];

static void shuttle_reset(void)
{
    memset(shuttles,0,sizeof shuttles);
    memset(doorCrew,0,sizeof doorCrew);
}

// Prefer a working gun with recent aimed fire over a seat still estimating its aim.
static void door_reading(int i,void *v,int seat,ULONGLONG t,int firing)
{
    DoorCrew *c=doorCrew+i;
    if (c->vehicle!=v || c->player!=H->bots[i] || c->seat!=seat || t-c->reading>1500)
        c->firing=0;
    c->vehicle=v; c->player=H->bots[i]; c->seat=seat; c->reading=t;
    if (firing) c->firing=t;
}

static int door_priority(int j,void *v,int seat,ULONGLONG t)
{
    DoorCrew *c=doorCrew+j;
    if (c->vehicle!=v || c->player!=H->bots[j] || c->seat!=seat || t-c->reading>750) return 0;
    return c->firing && t-c->firing<6000 ? 2 : 1;
}

// Seats 1 and 2 operate the door guns. Count only bots we can actually deploy.
// Recompute on exit as well as on approach, since either gunner can die meanwhile.
static int shuttle_manifest(void *v,int team,ULONGLONG t,int *seat)
{
    int riders=0, ledge=0, guns=0, highest=-1;
    int priority[3]={0};
    for (int j=0;j<H->botCount;j++) {
        void *pl=H->bots[j];
        if (!pl || FIELD(pl,OFF_PLAYER_TEAM,int)!=team) continue;
        int n=-1;
        if (player_vehicle(pl,&n)==v && n>=0) {
            if (!n) continue;
            if (n==1 || n==2) {
                guns++;
                priority[n]=door_priority(j,v,n,t);
            }
            if (n>highest) highest=n;
        } else if (player_in_vehicle(pl)==v) ledge++;
        else continue;
        riders++;
    }
    if (guns) riders--;
    if (highest==2 && guns==2 && priority[2]>priority[1]) highest=1;
    *seat=ledge || !riders ? -1 : highest;
    return riders;
}

static int shuttle_goal(Shuttle *s, int order, const float *pos, ULONGLONG t)
{
    int pick=-1;
    float best=1e9f;
    for (int f=0;f<g_cpCount;f++) {
        FlagInfo *fi=&g_fi[f];
        if (!fi->ok || fi->owner==s->team || t<s->retry[f]) continue;
        if (f==order) return f;
        if (s->loaded && f==s->flag) { pick=f; best=-1e8f; continue; }
        float score=dist2d(pos,fi->pos) + 18*fi->friends[s->team] -
                    (plans[s->team].attack==f+1 ? 120 : 0) - (high_flag(f) ? 90 : 0);
        for (int j=0;j<H->botCount;j++) {
            Shuttle *other=&shuttles[j];
            if (other!=s && other->team==s->team && other->loaded && other->flag==f &&
                t-other->seen<1000) score+=180;
        }
        if (score<best) { pick=f; best=score; }
    }
    return pick;
}

// Look for a flat open spot near a friendly spawn with actual foot traffic.
// Limit terrain probes to one candidate per scan and never chase a moving rider.
static int shuttle_pad(Shuttle *s, const float *pos, ULONGLONG t)
{
    int best=-1;
    float value=-1e9f;
    for (int k=0;k<g_spawnN;k++) {
        Spawn *sp=g_spawns+k;
        if (sp->team!=s->team || (s->padKnown && dist2d(sp->p,s->pad)<24)) continue;
        int unsafe=0, nearby=0;
        for (int f=0;f<g_cpCount;f++)
            if (g_fi[f].ok && dist2d(sp->p,g_fi[f].pos)<g_fi[f].radius+25 &&
                (g_fi[f].owner!=s->team || g_fi[f].enemies[s->team])) unsafe=1;
        if (unsafe) continue;
        for (int j=0;j<H->botCount;j++) {
            Bot *b=g_bot+j;
            if (!b->alive || b->inVehicle || !H->bots[j] || b->player!=H->bots[j] ||
                FIELD(b->player,OFF_PLAYER_TEAM,int)!=s->team || b->enemy) continue;
            if (fabsf(b->lastPos[1]-sp->p[1])<4 && dist2d(b->lastPos,sp->p)<38) nearby++;
        }
        if (!nearby && s->padKnown) continue;
        float score=nearby*100+fminf(30,(float)sp->seen)-dist2d(pos,sp->p)*.06f;
        if (score>value) { best=k; value=score; }
    }
    if (best<0) return 0;
    const float *base=g_spawns[best].p;
    float angle=(float)((t/3000)%8)*.78539816f, q[3];
    if (!drop_patch(base[0]+9*sinf(angle),base[2]+9*cosf(angle),base[1],base[1]+45,q)
        || fabsf(q[1]-base[1])>2) return 0;
    for (int k=0;k<8;k++) {
        float a=k*.78539816f,y;
        if (!drop_floor(q[0]+7*sinf(a),q[2]+7*cosf(a),q[1],q[1]+32,1.6f,&y)) return 0;
    }
    for (int j=0;j<H->botCount;j++) {
        Shuttle *o=shuttles+j;
        if (s!=o && o->padKnown && t-o->seen<1000 && dist2d(o->pad,q)<22) return 0;
    }
    memcpy(s->pad,q,12); s->padKnown=1;
    return 1;
}

static int shuttle_pickup_open(void *v,int team,ULONGLONG t)
{
    for (int j=0;j<H->botCount;j++) {
        Shuttle *s=shuttles+j;
        if (s->vehicle==v && s->pilot==H->bots[j] && s->team==team && s->boarding &&
            s->flag>=0 && t-s->seen<750) return 1;
    }
    return 0;
}

static int shuttle_ready(int riders,int coming,ULONGLONG elapsed)
{
    if (!riders) return 0;
    if (riders>=4 || elapsed>=12000) return 1;
    return !coming && elapsed>=(riders>=2 ? 2500ull : 7000ull);
}

static int gun_seat_side(void *v,int prev);
// Only cover a recent delivery. Nearby street traffic below a rooftop and
// pilots above the flag do not count as a fight inside its capture area.
static int shuttle_cover(Shuttle *s,AirDrop *d,const float *pos,ULONGLONG t)
{
    int f=s->flag;
    if (f<0 || f>=g_cpCount || !g_fi[f].ok || s->riders) return 0;
    int starting=!s->coverUntil;
    if (starting && (!s->loaded || d->vehicle!=s->vehicle || d->flag!=f ||
                     !d->issuedAt || t-d->issuedAt>3500)) return 0;
    FlagInfo *fi=g_fi+f;
    if ((!starting && t>=s->coverUntil) || dist2d(pos,fi->pos)>110 ||
        veh_hp_frac(s->vehicle)<.35f) return 0;
    int side=gun_seat_side(s->vehicle,s->side);
    if (!side) return 0;
    int friendly=0,enemy=0;
    for (int k=0;k<work.n;k++) {
        FramePlayer *a=work.players+k;
        if (!in_area(a->pos,fi,1.0f)) continue;
        if (a->team==s->team) friendly=1;
        else enemy=1;
    }
    if (friendly && enemy) s->contestedAt=t;
    // Give the last parachutist time to touch down and debounce a boundary crossing.
    if (!s->contestedAt && (!enemy || t-d->issuedAt>4000)) return 0;
    if (s->contestedAt && t-s->contestedAt>1500) return 0;
    if (starting) {
        s->coverUntil=t+20000;
        s->side=side;
        // Move out toward home, presenting the occupied door to the flag.
        const float *out=s->padKnown ? s->pad : pos;
        float bearing=atan2f(out[0]-fi->pos[0],out[2]-fi->pos[2]);
        float radius=fminf(65,fmaxf(42,fi->radius+18));
        s->cover[0]=fi->pos[0]+radius*sinf(bearing);
        s->cover[1]=fi->pos[1];
        s->cover[2]=fi->pos[2]+radius*cosf(bearing);
        d->active=d->issued=0; d->releaseAt=0;
        H->log("shuttle: %s covering drop at flag %d",vehicle_name(s->vehicle),f);
    }
    return 1;
}

static const FlagInfo *door_objective(void *v,int team,ULONGLONG t)
{
    for (int i=0;i<H->botCount;i++) {
        const Shuttle *s=shuttles+i;
        if (s->vehicle==v && s->team==team && s->pilot==H->bots[i] && t-s->seen<750 &&
            s->flag>=0 && s->flag<g_cpCount && g_fi[s->flag].ok &&
            ((s->coverUntil>t && s->contestedAt) || (s->loaded && g_drop[i].active)))
            return g_fi+s->flag;
    }
    return NULL;
}

static void shuttle_tick(int i,Bot *b,void *v,int team,const float *pos,ULONGLONG t)
{
    Shuttle *s=shuttles+i;
    AirDrop *d=g_drop+i;
    if (s->vehicle!=v || s->pilot!=b->player || s->team!=team || t-s->seen>1500) {
        memset(s,0,sizeof *s);
        memset(d,0,sizeof *d);
        s->vehicle=v; s->pilot=b->player; s->team=team; s->flag=-1;
        s->leg=t;
        float h=air_below(pos);
        if (h<3.3f) {
            memcpy(s->pad,pos,12); s->pad[1]-=h; s->padKnown=1;
        }
    }
    s->seen=t;
    if (t<s->next) return;
    s->next=t+250;
    flags_survey();
    int seat;
    s->riders=shuttle_manifest(v,team,t,&seat);
    if (shuttle_cover(s,d,pos,t)) return;
    if (s->coverUntil) {
        H->log("shuttle: %s ending cover at flag %d",vehicle_name(v),s->flag);
        s->coverUntil=s->contestedAt=0; s->side=0;
        memset(d,0,sizeof *d);
    }
    if (s->loaded && s->flag>=0 && (t-s->leg>100000 ||
        (d->vehicle==v && d->flag==s->flag && d->retryAt>t))) {
        s->retry[s->flag]=t+18000;
    }
    int order=ordered_flag(b,team,pos,t) ? b->targetFlag : -1;
    int goal=shuttle_goal(s,order,pos,t);
    if (s->loaded && (!s->riders || goal<0)) {
        H->log("shuttle: %s returning for pickup (%d bot riders)",vehicle_name(v),s->riders);
        s->loaded=0; s->leg=t;
    }
    if (s->flag!=goal || !s->loaded) {
        memset(d,0,sizeof *d);
        if (s->flag!=goal && s->loaded) s->leg=t;
        s->flag=goal;
    }
    if (s->loaded) return;
    float height=air_below(pos);
    int atPad=s->padKnown && dist2d(pos,s->pad)<5 && fabsf(pos[1]-s->pad[1])<3.3f && height<3.3f;
    if (atPad && !s->boarding) {
        s->boarding=1; s->waiting=t; s->firstRider=0;
        H->log("shuttle: %s boarding at %.1f %.1f %.1f",vehicle_name(v),pos[0],pos[1],pos[2]);
    }
    if (!atPad) s->boarding=0;
    if (s->riders && goal>=0) {
        if (!s->firstRider) s->firstRider=t;
        int coming=0;
        for (int j=0;j<H->botCount;j++) {
            Bot *r=g_bot+j;
            if (j!=i && r->alive && !r->inVehicle && !r->seatedSince &&
                r->boardHeli==v && t-r->boardHeliAt<2000 && dist2d(r->lastPos,pos)<45) coming++;
        }
        // A mid-flight spawn is already aboard. No reason to land with it.
        if ((!atPad && height>6) || shuttle_ready(s->riders,coming,t-s->firstRider)) {
            s->boarding=0; s->loaded=1; s->firstRider=0; s->leg=t;
            H->log("shuttle: %s delivering %d bot riders to flag %d",vehicle_name(v),s->riders,goal);
        }
        return;
    }
    s->firstRider=0;
    if (t>=s->padScan && (!s->padKnown || (s->boarding && t-s->waiting>18000 && goal>=0) ||
                          (!s->boarding && t-s->leg>60000))) {
        s->padScan=t+3000;
        if (shuttle_pad(s,pos,t)) {
            s->boarding=0; s->leg=t;
        }
    }
}
