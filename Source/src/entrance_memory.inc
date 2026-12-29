// Failed approaches belong to one bot, one life, one target and one grid.
// A replaced flag survey invalidates the indices as well.
typedef struct EntranceMemory {
    ULONGLONG until[4],life,survey;
    unsigned serial;
    int flag,choice;
} EntranceMemory;
static int entrance_choose(EntranceMemory *m,int count,ULONGLONG t,int failed)
{
    if(count<2)return 0;
    if(m->choice>=count)m->choice=0;
    if(failed)m->until[m->choice]=t+18000;
    if(m->until[m->choice]<=t)return m->choice;
    for(int k=1;k<count;k++){
        int q=(m->choice+k)%count;
        if(m->until[q]<=t)return m->choice=q;
    }
    // All approaches recently failed. Avoid rapid cycling.
    return m->choice;
}
