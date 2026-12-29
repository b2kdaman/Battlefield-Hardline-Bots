// Shared by live planning and the offline vehicle simulator.
static unsigned char *drive_grid(const NavGrid *grid,int **components,int *count)
{
    *components=NULL;*count=0;
    int n = grid->w * grid->h * NAV_LAYERS, open = 0;
    const unsigned char *clear = nav_clearance_table(grid);
    if (!clear) return NULL;
    unsigned char *m = calloc((size_t)n, 1);
    if (!m) return NULL;
    for (int k = 0; k < n; k++) {
        if (!(grid->flags[k] & NAV_WALKABLE) || (grid->flags[k] & NAV_WATER)) continue;
        m[k] = clear[k] >= 2 ? 1 : clear[k] == 1 ? 2 : 0;   // (nav.c drive costs: class 1 x0.5, class 2 x1.0; 0 = not for cars)
        open += m[k] != 0;
    }
    // Keep only the big connected road areas (300+ nodes, 1200 m2): a car parked in a pocket of open ground (Hollywood
    // Heights: 28 nodes) found no way out of it; its route now starts on the real road network next to it.
    {
        int *comp = malloc((size_t)n * sizeof *comp), *queue = malloc((size_t)n * sizeof *queue), kept = 0;
        if (comp && queue) {
            for (int k = 0; k < n; k++) comp[k] = -1;
            int ncomp = 0;
            for (int k = 0; k < n; k++) {
                if (!m[k] || comp[k] >= 0) continue;
                int head = 0, tail = 0; queue[tail++] = k; comp[k] = ncomp;
                while (head < tail) {
                    int cur = queue[head++];
                    for (int d = 0; d < 8; d++) {
                        int nb = nav_step_node(grid, cur, d);
                        if (nb < 0 || !m[nb] || comp[nb] >= 0 ||
                            nav_step_node(grid, nb, (d + 4) & 7) != cur ||
                            fabsf(grid->height[nb] - grid->height[cur]) > grid->cell * (d & 1 ? 0.58f : 0.42f)) continue;
                        comp[nb] = ncomp; queue[tail++] = nb;
                    }
                }
                if (tail < 300) for (int q = 0; q < tail; q++) { m[queue[q]] = 0; comp[queue[q]] = -2; }
                else kept += tail;
                ncomp++;
            }
            open = kept; *components = comp; comp = NULL;
        }
        free(comp); free(queue);
    }
    *count=open;
    return m;
}
