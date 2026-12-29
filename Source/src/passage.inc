// Short reservations at mapped doors and stair entries. One slot per bot.
// Never wait inside a threshold or keep a stationary owner indefinitely.
typedef struct Passage {
    ULONGLONG life,round,until,began,wait,bypass;
    int team,kind,key;
    float gate[3];
} Passage;
static Passage passage[MAX_BOTS];
static int same_passage(const Passage *a,int kind,int key,const float *gate)
{
    return a->kind==kind && (kind==1 ? a->key==key :
        fabsf(a->gate[1]-gate[1])<1.2f && hypotf(a->gate[0]-gate[0],a->gate[2]-gate[2])<2.35f);
}
static int passage_request(int i,int team,int kind,int key,const float *gate,float distance,
                           ULONGLONG life,ULONGLONG round,ULONGLONG now,int count)
{
    Passage *me=passage+i;
    if(me->life!=life || me->round!=round || me->team!=team){
        memset(me,0,sizeof *me);me->life=life;me->round=round;me->team=team;
    }
    if(now<me->bypass || distance<.85f || distance>4.5f)return 0;
    if(!same_passage(me,kind,key,gate) || (now>me->until+400 && !me->wait)){
        me->until=me->began=me->wait=0;
        me->kind=kind;me->key=key;memcpy(me->gate,gate,12);
    }
    for(int j=0;j<count;j++){
        Passage *a=passage+j;
        if(i==j || a->round!=round || a->team!=team || a->until<=now || !same_passage(a,kind,key,gate))continue;
        if(!me->wait)me->wait=now;
        if(now-me->wait<950)return 1;
        me->bypass=now+2200;me->wait=me->until=me->began=0;return 0;
    }
    me->wait=0;
    if(!me->began)me->began=now;
    if(now-me->began>=1450){me->until=me->began=0;me->bypass=now+1700;return 0;}
    me->until=now+380;
    return 0;
}

// Track the same patch of ground across waypoint changes. A moving group
// is not a blockage. Never merge different floors at a stairwell.
typedef struct PassageWatch {
    float p[3];int team;
    ULONGLONG life,round,since,last,inspect;
} PassageWatch;
static PassageWatch passageTraffic[MAX_BOTS];
static void passage_watch(int i,int team,const float *p,ULONGLONG t,ULONGLONG life,ULONGLONG round)
{
    PassageWatch *w=passageTraffic+i;
    if(w->life!=life || w->round!=round || w->team!=team)w->inspect=0;
    if(w->life!=life || w->round!=round || w->team!=team || t>w->last+850 ||
       fabsf(p[1]-w->p[1])>1.25f || hypotf(p[0]-w->p[0],p[2]-w->p[2])>2.5f){
        memcpy(w->p,p,12);w->since=t;w->team=team;w->life=life;w->round=round;
    }
    w->last=t;
}
static int passage_ahead(int i,int count,const float *p,const float *path,int n,ULONGLONG t)
{
    const PassageWatch *me=passageTraffic+i;
    float length=0;
    const float *a=p;
    for(int k=0;k<n && k<10 && length<22;k++){
        const float *b=path+k*3;
        float x=b[0]-a[0],z=b[2]-a[2],l2=x*x+z*z;
        if(l2<.04f){a=b;continue;}
        float len=sqrtf(l2);
        int jam=-1,stopped=0;
        for(int j=0;j<count;j++){
            const PassageWatch *w=passageTraffic+j;
            if(i==j || w->team!=me->team || w->round!=me->round || t>w->last+850 || t<w->since+4500)continue;
            float u=fmaxf(0,fminf(1,((w->p[0]-a[0])*x+(w->p[2]-a[2])*z)/l2));
            float forward=length+u*len;
            if(forward<5 || forward>22 || fabsf(w->p[1]-a[1]-u*(b[1]-a[1]))>1.8f ||
               hypotf(w->p[0]-a[0]-u*x,w->p[2]-a[2]-u*z)>3.2f)continue;
            if(jam<0)jam=j;
            if(fabsf(w->p[1]-passageTraffic[jam].p[1])<1.8f &&
               hypotf(w->p[0]-passageTraffic[jam].p[0],w->p[2]-passageTraffic[jam].p[2])<4.5f && ++stopped>=3)return jam;
        }
        length+=len;a=b;
    }
    return -1;
}
