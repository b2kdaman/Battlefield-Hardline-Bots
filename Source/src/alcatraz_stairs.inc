// Lower diagonal flight. Successful traces rose from (-26,100.6,24.6)
// through (-24,102.3,26.8) to (-20.5,105.3,30). A direct approach
// from the side reaches the space underneath the upper landing.
typedef struct StairRun {
    ULONGLONG life,started,cool;
    int active;
} StairRun;
static int flight_step(StairRun *s,const float *p,const float *goal,const float *route,int count,
                       ULONGLONG life,ULONGLONG t,float *aim)
{
    if(s->life!=life){memset(s,0,sizeof *s);s->life=life;}
    if(s->active && p[1]>=105.45f && p[2]>29 && p[0]>-23){
        s->active=0;s->cool=t+2500;return 2;
    }
    if(t<s->cool || goal[1]<104.6f || p[1]<100.1f || p[1]>105.5f ||
       p[0]<-30 || p[0]>-17.5f || p[2]<20 || p[2]>33){
        s->active=0;return 0;
    }
    if(!s->active){
        if(p[1]>103.4f)return 0;
        int toward=0;
        for(int k=0;k<count && k<7;k++){
            const float *q=route+3*k;
            if(q[1]>101.1f && q[1]>p[1]+.3f && q[0]>=-26 && q[0]<=-17 &&
               q[2]>24 && q[2]<34){toward=1;break;}
        }
        if(!toward)return 0;
        s->active=1;s->started=t;
    }
    if(t-s->started>5500){s->cool=t+4500;s->active=0;return 0;}
    float dx=p[0]+26.1f,dz=p[2]-24.65f;
    float along=dx*.715f+dz*.699f,side=dx*.699f-dz*.715f;
    if(p[1]<100.95f && (fabsf(side)>1.05f || along>2.f || along<-.9f)){
        aim[0]=-26.55f;aim[1]=100.5f;aim[2]=23.85f;
    }else{
        float run=fminf(9.7f,fmaxf(1.5f,fminf(along,(p[1]-100.5f)*1.68f+.7f)+2.2f));
        aim[0]=-26.1f+.715f*run;
        aim[2]=24.65f+.699f*run;
        aim[1]=fminf(105.7f,100.55f+.65f*run);
    }
    return 1;
}
