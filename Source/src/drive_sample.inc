// Accumulate final commands between consecutive driving ticks. The
// one-second live view cannot show a brake tap or a rapid steering flip.
typedef struct DriveSample {
    ULONGLONG at,change;
    int pedal;
    float steer;
} DriveSample;
typedef struct DriveTotals {
    unsigned samples,changes,quick,brakes,flips;
    double seconds,steering;
} DriveTotals;

static void drive_sample(DriveTotals *sum,DriveSample *s,ULONGLONG t,
                         int moving,float steer,float fwd)
{
    if(!moving){s->at=s->change=0;return;}
    int pedal=fwd>.2f?1:fwd<-.2f?-1:0;
    if(s->at && t>s->at && t-s->at<=250){
        sum->samples++;
        sum->seconds+=(t-s->at)*.001;
        sum->steering+=fabsf(steer-s->steer);
        if(steer*s->steer<0 && fabsf(steer)>.3f && fabsf(s->steer)>.3f)sum->flips++;
        if(pedal!=s->pedal){
            sum->changes++;
            if(pedal<0)sum->brakes++;
            if(s->change && t-s->change<300)sum->quick++;
            s->change=t;
        }
    }else s->change=0;
    s->at=t;s->steer=steer;s->pedal=pedal;
}
