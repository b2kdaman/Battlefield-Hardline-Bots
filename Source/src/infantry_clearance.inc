// Visibility can be cached and originates above the barrel. Before an
// attack, check the actual line at weapon height, including the last 60 cm.
static int infantry_attack_clear(NavRayFn ray,const float *p,const float *target,float aimHeight,float muzzle)
{
    float a[]={p[0],p[1]+muzzle,p[2]};
    float b[]={target[0],target[1]+aimHeight,target[2]};
    return ray && !ray(a,b,NULL,NULL);
}

static int confirmed_pane(char kind,float range,float facingError,ULONGLONG retry,ULONGLONG t)
{
    return kind=='b' && range<1.6f && fabsf(facingError)<.32f && t>=retry;
}

// A visible target can still be around a corner from the current aim.
static int barrel_clear(NavRayFn ray,const float *p,float yaw,float elevation,float muzzle,float distance)
{
    if(!isfinite(yaw) || !isfinite(elevation) || distance<=0)return 0;
    float reach=fminf(distance,3.f),flat=reach*cosf(elevation);
    float a[]={p[0],p[1]+muzzle,p[2]};
    float end[]={a[0]+flat*sinf(yaw),a[1]+reach*sinf(elevation),a[2]+flat*cosf(yaw)};
    return !ray(a,end,NULL,NULL);
}
