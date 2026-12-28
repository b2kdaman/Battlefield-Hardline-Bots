// Roles are computed once per team after all current assignments are counted.
// Keep indices one-based here so a cleared plan is neutral.
typedef struct TeamPlan {
    unsigned ownedMask, hostileMask, neutralMask;
    int count, attack, defend, guards, pressure, pending, evidence, demand;
    ULONGLONG next;
} TeamPlan;
static TeamPlan plans[3];

static void team_plan(int team,int count,float share,const FlagInfo *flags,int n,ULONGLONG now)
{
    TeamPlan *p=&plans[team];
    unsigned ours=0,hostile=0,neutral=0;
    int owned=0,total=0;
    for (int j=0;j<n;j++) if (flags[j].ok) {
        total++;
        if (flags[j].owner==team) { ours|=1u<<j; owned++; }
        else { hostile|=1u<<j; if (!flags[j].owner) neutral|=1u<<j; }
    }
    int changed=ours!=p->ownedMask || hostile!=p->hostileMask || neutral!=p->neutralMask;
    if (!changed && count==p->count && now<p->next) return;
    if (changed) { p->pressure=p->pending=p->evidence=0; }
    p->ownedMask=ours; p->hostileMask=hostile; p->neutralMask=neutral;
    p->count=count; p->next=now+2000;
    int reinforce=0,attack=0,need=0,best=-100000;
    for (int j=0;j<n;j++) {
        const FlagInfo *f=flags+j;
        if (!f->ok) continue;
        int allies=f->friends[team], enemies=f->enemies[team], assigned=f->attackers[team];
        if (f->owner==team) {
            int deficit=2*enemies-allies;
            if (deficit>0 && (deficit>need || (deficit==need && p->defend==j+1))) {
                need=deficit; reinforce=j+1;
            }
        } else {
            if (target_dead(f->pos)) continue;
            // Finish a viable push, but don't keep sending reinforcements
            // into a flag that is already over-subscribed.
            int score=(!f->owner?12:0)+3*(allies>4?4:allies)-4*enemies-
                      2*assigned+(p->attack==j+1?7:0);
            if (score>best) { best=score; attack=j+1; }
        }
    }
    p->attack=attack;
    int crisis=need>=3?reinforce:0;
    if (crisis!=p->pending) { p->pending=crisis; p->evidence=1; }
    else if (p->evidence<3) p->evidence++;
    if (p->evidence>=2) p->pressure=crisis;
    p->defend=p->pressure?p->pressure:reinforce;
    p->demand=p->pressure ? 2+(need>10?10:need)/2 : 1;
    int guards=0;
    if (owned && count>0 && !hostile) guards=count;
    else if (owned && count>1 && share>0) {
        float fraction=share;
        if (owned*2<total) fraction*=.65f;
        if (owned*2>total) fraction=fmaxf(fraction,.38f);
        if (p->pressure) fraction=fminf(.8f,fraction+.20f);
        guards=(int)(count*fraction+.5f);
        if (p->pressure && guards==0) guards=1;
        if (guards>=count) guards=count-1;
    }
    p->guards=guards;
}

static int team_guard(int rank,int count,int guards)
{
    // Interleave the roster. Adding one guard never swaps out an existing one.
    int priority=rank/2+((rank&1)?(count+1)/2:0);
    return priority<guards;
}

static float team_focus(int team,int flag,int assigned,int share,int defense)
{
    const TeamPlan *p=&plans[team];
    if (defense) {
        if (p->defend!=flag+1 || assigned>=p->demand) return 0;
        return p->pressure ? 100.f : 24.f;
    }
    if (p->attack!=flag+1 || assigned>=share) return 0;
    return 45.f*(share-assigned)/share;
}
