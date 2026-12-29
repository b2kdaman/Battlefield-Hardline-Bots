static void remember_route_failure(int slot,const char *from,const char *to,ULONGLONG t)
{
    if(slot<0){
        if(g_routeN>=MAX_ROUTES){g_routesFull=1;return;}
        slot=g_routeN++;
        memset(&g_routes[slot],0,sizeof g_routes[slot]);
        strcpy(g_routes[slot].from,from);strcpy(g_routes[slot].to,to);
    }
    SRoute *r=g_routes+slot;
    r->n=0;r->fails=3;
    // Give later pairs a chance, even on a cold map with many missing pairs.
    // A manual rebuild or map transition resets the negative cache.
    r->retryAt=t+180000;
    g_routesDirty=1;
}
