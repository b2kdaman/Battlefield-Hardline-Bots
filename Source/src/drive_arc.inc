// Constant-curvature rollouts. Input is positive left, engine yaw positive right.
typedef struct LocalArc { float mid[3],end[3],steer,score; } LocalArc;
static int turn_too_tight(DriveShape car,const float *a,const float *b,const float *c)
{
    float u=dist2d(a,b),v=dist2d(b,c);
    if(u<2 || v<2)return 0;
    float dot=((b[0]-a[0])*(c[0]-b[0])+(b[2]-a[2])*(c[2]-b[2]))/(u*v);
    if(dot>.25f)return 0;
    float tangent=car.turnRadius*sqrtf(fmaxf(0,1-dot)/fmaxf(.001f,1+dot));
    return tangent>fminf(u,v)+.35f;
}
static void predict_arc(const float *p,float yaw,float steer,float radius,float length,float rise,float *q)
{
    float w=-steer/radius;
    if(fabsf(w)<.0001f){
        q[0]=p[0]+length*sinf(yaw);q[2]=p[2]+length*cosf(yaw);
    }else{
        q[0]=p[0]+(cosf(yaw)-cosf(yaw+w*length))/w;
        q[2]=p[2]+(sinf(yaw+w*length)-sinf(yaw))/w;
    }
    q[1]=p[1]+rise;
}
// Re-evaluate at 5 Hz. Only the best two candidates cost any physics rays.
typedef int (*ArcClear)(const float *,const float *,float,int);
static int pick_arc(const float *p,float yaw,DriveShape car,float speed,const float *goal,
                    float previous,ArcClear clear,LocalArc *chosen)
{
    float range=dist2d(p,goal);
    if(range<3 || fabsf(p[1]-goal[1])>1+.32f*range)return 0;
    float len=fminf(range,fminf(car.turnRadius*1.15f,3.5f+.38f*speed));
    float rise=(goal[1]-p[1])*len/range;
    LocalArc pool[7];
    for(int k=0;k<7;k++){
        LocalArc *a=pool+k;
        a->steer=(k-3)/3.f;
        predict_arc(p,yaw,a->steer,car.turnRadius,len*.5f,rise*.5f,a->mid);
        predict_arc(p,yaw,a->steer,car.turnRadius,len,rise,a->end);
        float delta=dist2d(a->end,goal),exitYaw=yaw-a->steer*len/car.turnRadius;
        float offset=delta<.5f?0:fabsf(wrap_pi(atan2f(goal[0]-a->end[0],goal[2]-a->end[2])-exitYaw));
        a->score=delta+1.1f*offset+.3f*fabsf(a->steer-previous);
        if(delta>range-.25f)a->score=1e6f;
    }
    for(int trial=0;trial<2;trial++){
        int at=0;for(int k=1;k<7;k++)if(pool[k].score<pool[at].score)at=k;
        LocalArc *a=pool+at;
        if(a->score>=1e6f)break;
        float width=car.halfWidth+.18f;
        if(clear(p,a->mid,width,1) && clear(a->mid,a->end,width,1)){*chosen=*a;return 1;}
        a->score=1e6f;
    }
    return 0;
}
