// From Source in an x64 developer prompt:
// cl /O2 /Gy /Isrc tools\test_frame_work.c /link /OPT:REF
#include "nav.c"
#include <assert.h>
typedef struct { int team,up; float pos[3]; } PlayerSample;
static PlayerSample roster[128];
static void *g_players[128];
static int g_playerCount,reads;
#define FIELD(ptr,off,type) (((PlayerSample*)(ptr))->team)
static void *bot_soldier(void *p)
{
    reads++;
    return ((PlayerSample*)p)->up?p:NULL;
}
static const float *soldier_pos(void *p){return ((PlayerSample*)p)->pos;}
#include "frame_work.inc"

static void population(int n,int flags)
{
    g_playerCount=n;
    for(int i=0;i<n;i++) {
        g_players[i]=&roster[i];
        roster[i]=(PlayerSample){1+i%2,i%11!=5,{(float)((i*7)%103),(float)(i%17),(float)(i%9)}};
    }
    reads=0;
    frame_start(1,0);
    int cached=reads;
    reads=0;
    for(int k=0;k<flags;k++) {
        float p[]={(float)(k*9),0,0};
        int expected[3]={0},actual[3]={0};
        for(int j=0;j<n;j++) {
            PlayerSample *a=bot_soldier(g_players[j]);
            if (a && hypotf(a->pos[0]-p[0],a->pos[2]-p[2])<=45 &&
                fabsf(a->pos[1]-p[1])<=9) expected[a->team]++;
        }
        flag_population(p,actual);
        assert(actual[1]==expected[1] && actual[2]==expected[2]);
    }
    assert(cached==n && reads==n*flags);
    printf("%d players, %d flags, identical counts, soldier lookups %d -> %d\n",n,flags,reads,cached);
}
static void scheduling(void)
{
    int scans[64]={0},thinks[64]={0},peak=0,maxDue=0;
    for (unsigned frame=0;frame<600;frame++) {
        frame_start(frame,1);
        for(int i=0;i<63;i++) {
            int seated=i<4;
            if (!frame_think(i,seated,0)) continue;
            thinks[i]++;
            if (frame_search(i,0)) scans[i]++;
            assert(!frame_search(i,0));
        }
        assert(work.scans<=11 && work.thought+work.skipped==63);
        if(work.scans>peak)peak=work.scans;
        assert(work.thought>=31);
    }
    for(int i=0;i<63;i++) {
        assert(scans[i]==100);
        assert(thinks[i]==(i<4?600:300));
    }
    for (unsigned k=0;k<12;k++) {
        frame_start(k,1);
        for (int i=0;i<64;i++) {
            assert(frame_think(i,0,1));
            frame_search(i,1);
        }
        if(work.scans>maxDue)maxDue=work.scans;
        assert(work.scans<=15 && work.urgent==4);
    }
    frame_start(1,0);
    for (int i=0;i<63;i++) assert(frame_think(i,0,0) && frame_search(i,0));
    assert(work.scans==63 && !work.skipped && path_slice(63,16)==6);
    printf("600 overload ticks, 100 scan slots per bot, peak %d routine / %d with damage\n",peak,maxDue);
}
static void queue_test(void)
{
    enum { W=44,Z=30,N=W*Z*L };
    static float y[N],out[128*3];
    static unsigned char flags[N],edges[N],fences[N],mask[N];
    NavGrid g={0};g.w=W;g.h=Z;g.cell=2;g.serial=79;
    g.height=y;g.flags=flags;g.edges=edges;g.fences=fences;
    for (int k=0;k<N;k+=L) {
        flags[k]=NAV_WALKABLE;edges[k]=0xff;
        mask[k]=(k/L%W==22 && k/L/W<23)?0:1;
    }
    nav_set_path_mask(mask);
    frame_start(4,1);
    for(int i=0;i<63;i++) {
        nav_set_path_owner(i);
        assert(!nav_find_path(&g,NULL,0,0,2.f*(i%14),84,0,10,out,128));
    }
    assert(nav_pending_paths()==63);
    int slices=0;
    while(nav_pending_paths() && slices<500) {
        double ms=path_slice(63,nav_pending_paths());
        assert(ms>=1.5 && ms<=3.5);
        nav_process_paths(ms); slices++;
    }
    assert(!nav_pending_paths());
    for(int i=0;i<63;i++) {
        nav_set_path_owner(i);
        int n=nav_find_path(&g,NULL,0,0,2.f*(i%14),84,0,10,out,128);
        assert(n>=2 && !nav_last_partial() && out[3*n-3]==84 && out[3*n-1]==10);
    }
    nav_cancel_paths();nav_set_path_owner(-1);nav_set_path_mask(NULL);
    printf("All 63 overlapping queued detours completed in %d planner slices\n",slices);
}
int main(void)
{
    population(63,8); population(128,32); population(0,0);
    g_playerCount=63;
    scheduling();queue_test();
    return 0;
}
