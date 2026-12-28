// Offline road checks. Build in Source from a Visual Studio x64 developer prompt:
// cl /nologo /O2 /Gy /Isrc tools\test_road_routes.c /link /OPT:REF
// test_road_routes.exe path\to\map.v8.nav [more maps...]
// Uses the saved grid only. No server, custom driving lines or physics rays.
#include "nav.c"
// Choose reachable endpoints using the original 8-neighbour grid, without smoothing.
static unsigned seed;
static unsigned pick(unsigned n)
{
    seed = 1664525u * seed + 1013904223u;
    return (unsigned)(((uint64_t)seed * n) >> 32);
}

static int target(const NavGrid *g, const unsigned char *mask, int start, int *seen, int stamp)
{
    int queue[8192], head=0, tail=1, range=30+(int)pick(91);
    int sx=start/L%g->w, sz=start/L/g->w;
    queue[0]=start;
    seen[start]=stamp;
    while (head<tail) {
        int cur=queue[head++];
        if (hypotf((float)(cur/L%g->w-sx),(float)(cur/L/g->w-sz))*g->cell>=range) return cur;
        for (int d=0; d<8 && tail<8192; ++d) {
            int nb=step_node(g,cur,d);
            if (nb<0 || !mask[nb] || seen[nb]==stamp) continue;
            if ((d&1) && step_node(g,cur,(d+7)&7)<0 && step_node(g,cur,(d+1)&7)<0) continue;
            queue[tail++]=nb;
            seen[nb]=stamp;
        }
    }
    return -1;
}

static int check_map(NavGrid *g, const unsigned char *mask)
{
    enum { TRIALS = 128 };
    int size = g->w*g->h*L, len = 0, stamp = 0;
    int *nodes = malloc(size*sizeof(int)), *seen = calloc(size,sizeof(int));
    int reached = 0, legs = 0, invalid = 0, partial = 0, missing = 0;
    int ok = 0;
    if (!nodes || !seen) goto done;
    for (int i=0; i<size; ++i) if (mask[i]) nodes[len++] = i;
    if (!len) goto done;
    nav_set_path_mask(mask);
    nav_set_path_owner(1);
    seed = 987;
    for (int i=0; i<TRIALS; ++i) {
        float a[3], b[3], out[NAV_MAX_OUT*3];
        int start, goal;
        do {
            if (++stamp>10000) {
                fprintf(stderr,"Too few connected road cells for this test\n");
                goto done;
            }
            start = nodes[pick(len)];
            goal = target(g,mask,start,seen,stamp);
        } while (goal<0);
        node_pos(g,start,a);
        node_pos(g,goal,b);
        nav_find_path(g,NULL,a[0],a[1],a[2],b[0],b[1],b[2],out,NAV_MAX_OUT);
        for (int j=0; j<500 && nav_pending_paths(); ++j) nav_process_paths(5);
        if (nav_pending_paths()) {
            fprintf(stderr,"Search timed out on nodes %d -> %d\n",start,goal);
            goto done;
        }
        int n = nav_find_path(g,NULL,a[0],a[1],a[2],b[0],b[1],b[2],out,NAV_MAX_OUT);
        if (n<=0) { ++missing; continue; }
        if (nav_last_partial() || memcmp(out+3*(n-1),b,sizeof b)) { ++partial; continue; }
        ++reached;
        // A* can succeed even when smoothing sends the car across a median.
        for (int k=0; k<n; ++k) {
            const float *from = k ? out+3*(k-1) : a;
            ++legs;
            if (!nav_direct_route(g,NULL,from,out+3*k)) ++invalid;
        }
    }
    printf("%d sampled, %d reached, %d segments, %d invalid, %d partial, %d missing\n",
           TRIALS,reached,legs,invalid,partial,missing);
    ok = reached==TRIALS && !invalid;
done:
    nav_cancel_paths();
    nav_set_path_owner(-1);
    nav_set_path_mask(NULL);
    free(seen);
    free(nodes);
    return ok;
}

int main(int argc, char **argv)
{
    int failed = 0;
    if (argc<2) {
        fprintf(stderr,"Usage: test_road_routes <map.nav> [more maps...]\n");
        return 2;
    }
    for (int i=1; i<argc; ++i) {
        NavGrid *g = nav_load(argv[i]);
        if (!g) { fprintf(stderr,"Cannot load %s\n",argv[i]); return 2; }
        int count = 0;
        unsigned char *mask = nav_drive_mask(g,&count);
        printf("%s (%d drivable nodes)\n",argv[i],count);
        if (!mask || !check_map(g,mask)) failed = 1;
        nav_release(mask);
        nav_free(g);
    }
    return failed;
}
