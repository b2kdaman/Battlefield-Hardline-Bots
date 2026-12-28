// Offline regression tests, from Source in an x64 developer prompt:
// cl /nologo /O2 /W3 /Isrc tools\test_bot_decisions.c && test_bot_decisions.exe
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef unsigned long long ULONGLONG;
static float dist2d(const float *a, const float *b)
{
    return hypotf(a[0]-b[0], a[2]-b[2]);
}

// Only roster, map, time and game state are simulated. Use production decisions.
typedef struct {
    int attackFlag, avoidFlag;
    unsigned seed;
    ULONGLONG attackChooseAt, avoidUntil, spawnAt;
} Bot;
typedef struct {
    int ok, owner, attackers[3], enemies[3], friends[3];
    float pos[3];
} FlagInfo;
static Bot g_bot[32];
static FlagInfo g_fi[2];
static int g_eligibleTeam[3] = {0,32,31}, g_flagVoted[32], g_cpCount = 2;
static int leader, dead[2];
static int squad_leader(int i) { return leader; }
static int target_dead(const float *p) { return dead[p == g_fi[1].pos]; }
static int in_area(const float *p, const FlagInfo *f, float scale)
{
    return dist2d(p,f->pos) < 12*scale && fabsf(p[1]-f->pos[1]) < 8;
}
#include "team_plan.inc"
#include "squad_attack.inc"

static void strategy(void)
{
    FlagInfo flags[4]={0};
    for (int j=0;j<4;j++) { flags[j].ok=1; flags[j].owner=j<2?1:2; }
    flags[2].enemies[1]=5;
    team_plan(1,31,.3f,flags,4,1000);
    TeamPlan *p=plans+1;
    assert(p->attack==4 && p->guards==9);
    assert(team_focus(1,3,0,8,0)>0 && team_focus(1,3,8,8,0)==0);
    flags[1].enemies[1]=5;
    team_plan(1,31,.3f,flags,4,3000);
    assert(!p->pressure && p->guards==9);
    team_plan(1,31,.3f,flags,4,5000);
    assert(p->pressure==2 && p->guards>9 && p->defend==2);
    assert(team_focus(1,1,0,0,1)>48 && !team_focus(1,1,p->demand,0,1));
    flags[1].friends[1]=12;
    team_plan(1,31,.3f,flags,4,7000); assert(p->pressure);
    team_plan(1,31,.3f,flags,4,9000); assert(!p->pressure && p->guards==9);
    flags[1].owner=2;
    team_plan(1,31,.3f,flags,4,9010); assert(p->guards<9 && p->attack!=1);
    team_plan(2,32,0,flags,4,9010); assert(!plans[2].guards && plans[2].attack==1);
    flags[0].owner=2;
    team_plan(1,31,.3f,flags,4,9050); assert(!p->guards);
    team_plan(2,32,.3f,flags,4,9050); assert(plans[2].guards==32 && !plans[2].attack);
    flags[0].owner=1;
    for (int n=1;n<=63;n++) {
        team_plan(1,n,.8f,flags,4,10000+3000*n);
        int count=0;
        for (int i=0;i<n;i++) count+=team_guard(i,n,p->guards);
        assert(count==p->guards && count<n);
    }
    memset(plans,0,sizeof plans);
    g_fi[0].ok=g_fi[1].ok=1;
    g_fi[0].owner=g_fi[1].owner=2;
    dead[0]=1;
    team_plan(1,31,.3f,g_fi,2,300000); assert(p->attack==2);
    dead[1]=1;
    team_plan(1,31,.3f,g_fi,2,302000); assert(!p->attack);
    dead[0]=dead[1]=0;
    team_plan(1,31,.3f,g_fi,2,304000); assert(p->attack==1);
    memset(plans,0,sizeof plans);
}

static void reset_flags(void)
{
    memset(g_bot,0,sizeof g_bot);
    memset(g_fi,0,sizeof g_fi);
    leader = 0;
    g_bot[0].attackFlag = 1;
    g_bot[1].seed = 13;
    g_flagVoted[1] = -1;
    for (int k=0; k<2; ++k) {
        dead[k] = 0;
        g_fi[k].owner = 2;
        g_fi[k].ok = 1;
        g_fi[k].pos[0] = k ? 40.f : 150.f;
    }
}

// Keep the other voters fixed and update the follower's own vote each tick.
static int switches(int left, int right, int spawning)
{
    reset_flags();
    const float pos[3] = {0};
    Bot *b = g_bot+1;
    b->spawnAt = spawning ? 100000 : 70000;
    b->attackFlag = 2;
    b->attackChooseAt = 145000;
    int changes = 0;
    for (int frame=0; frame<300; ++frame) {
        int old = b->attackFlag-1, previous;
        g_flagVoted[1] = old;
        g_fi[0].attackers[1] = left + (old==0);
        g_fi[1].attackers[1] = right + (old==1);
        int best = choose_attack_flag(1,b,1,pos,2,100000+33*frame,&previous);
        assert(previous == old && (best==0 || best==1));
        changes += best != old;
        b->attackFlag = best+1;
    }
    return changes;
}

static void test_squads(void)
{
    assert(switches(10,7,0) == 0); // used to switch on all 300 decisions
    for (int left=1; left<=14; ++left)
        for (int right=0; right<=14; ++right)
            for (int spawn=0; spawn<=1; ++spawn)
                assert(switches(left,right,spawn) <= 1);

    reset_flags();
    Bot *b = g_bot+1;
    float pos[3] = {0};
    int previous;
    g_fi[0].attackers[1] = 1;
    g_fi[1].attackers[1] = 3;
    assert(choose_attack_flag(1,b,1,pos,2,100000,&previous) == 0);
    leader = -1;
    assert(choose_attack_flag(1,b,1,pos,2,100000,&previous) == 1);
    // A new leader cannot pull a committed bot away on the next frame.
    b->attackFlag = 1;
    leader = 2;
    g_bot[2].attackFlag = 2;
    assert(choose_attack_flag(1,b,1,pos,2,100033,&previous) == 0);
    assert(choose_attack_flag(1,b,1,pos,2,160000,&previous) == 1);
    b->attackFlag = 0;
    b->attackChooseAt = 0;
    leader = 0;
    b->avoidFlag = 0;
    b->avoidUntil = 130000;
    assert(choose_attack_flag(1,b,1,pos,2,129999,&previous) == 1);
    assert(choose_attack_flag(1,b,1,pos,2,130000,&previous) == 0);
    b->attackFlag = 1;
    dead[0] = 1;
    g_fi[1].pos[0] = 700; // a long reachable detour beats a dead approach
    assert(choose_attack_flag(1,b,1,pos,2,130001,&previous) == 1);
    dead[1] = 1;
    assert(choose_attack_flag(1,b,1,pos,2,130002,&previous) >= 0);
    reset_flags();
    b->attackFlag = 2;
    b->avoidFlag = 1;
    b->avoidUntil = 150000;
    pos[0] = 40;
    assert(choose_attack_flag(1,b,1,pos,2,130000,&previous) == 1);
    pos[0] = 0;
    g_fi[0].owner = 1; // the only hostile flag must remain selectable
    assert(choose_attack_flag(1,b,1,pos,1,130000,&previous) == 1);
}

typedef struct {
    ULONGLONG hurtAt, hitGroupAt, damageAt, lookAt, coverNext;
    void *hitBy,*target;
    ULONGLONG seenAt;
    int hitsTaken;
    float hp, hpPrev;
} Fight;
typedef struct { int team; float pos[3]; } Player;
#include "combat_response.inc"

static void test_reaction(void)
{
    Player far={2,{70,0,0}},nearBy={2,{7,0,0}};
    Fight f={0};
    assert(!recall_hit(&f,1000));
    f.target=&nearBy; f.seenAt=800;
    assert(recall_hit(&f,1000) && !recall_hit(&f,4800));
    f.hpPrev = 100;
    f.lookAt = 1200;
    f.damageAt = 1000;
    record_hit(&f,1000,&far);
    assert(!f.lookAt && f.hitsTaken == 1 && !recall_hit(&f,1000));
    f.lookAt = 1180;
    sample_combat_health(&f,90,1033);
    assert(f.hitsTaken == 1 && f.lookAt == 1180 && f.hitBy == &far);
    f.target=NULL; // source disconnected
    assert(!recall_hit(&f,1100));
    sample_combat_health(&f,80,1433);
    assert(f.hitsTaken == 2 && !f.hitBy && !f.lookAt);
    f.lookAt = 1700;
    record_hit(&f,1600,&far);
    assert(f.hitsTaken == 2 && f.lookAt == 1700);
    record_hit(&f,1750,&far); // sustained damage still registers
    assert(f.hitsTaken == 3 && !f.lookAt);
    assert(!recall_hit(&f,1800));

    // Continuous damage plus HP samples must neither starve nor flood rescans.
    memset(&f,0,sizeof f);
    f.hpPrev = 100;
    int rescans = 0;
    for (int tick=0; tick<45; ++tick) {
        ULONGLONG t = 10000 + 33*tick;
        f.lookAt = t+180;
        f.damageAt = t;
        record_hit(&f,t,&far);
        sample_combat_health(&f,99.f-tick,t);
        rescans += f.lookAt == 0;
    }
    assert(f.hitsTaken == 5 && rescans == 5);
}

static void test_cover(void)
{
    Fight f[8] = {0};
    for (unsigned frame=0; frame<45; ++frame) {
        int searches = 0;
        for (int i=0; i<8; ++i) {
            enum CoverSlot slot = reserve_cover_search(f+i,frame,100000+33*frame);
            if (slot == COVER_READY) ++searches;
            if (slot == COVER_BUSY) assert(f[i].coverNext == 0);
        }
        assert(searches == (frame<8));
    }
    assert(reserve_cover_search(f,45,101499) == COVER_COOLDOWN);
    assert(reserve_cover_search(f,46,101500) == COVER_READY);
}

int main(void)
{
    strategy(); test_squads();
    test_reaction();
    test_cover();
    puts("420 squad scenarios, flag transitions, damage, threat and cover checks passed");
    return 0;
}
