static int enter_cover(int i,Bot *b,Fight *f,const float *p,ULONGLONG t)
{
    if (dist2d(p,f->goal)>=1.3f || fabsf(p[1]-f->goal[1])>=.9f) return 0;
    fight_set(i,f,CS_COVER_HOLD);
    f->peekNext=t+(ULONGLONG)(bot_skill(i)->coverHold*1000);
    b->fwd=b->strafe=0;
    b->buttons&=~(BTN_SPRINT|BTN_FIRE);
    b->buttons|=BTN_CROUCH;
    return 1;
}

static int after_peek(int i,Bot *b,Fight *f,void *soldier,ULONGLONG t)
{
    if (!f->firedPeek || t<f->peekEnd) return 0;
    f->relocateUntil=t+1700;
    int result=go_cover(i,f,soldier,"moving after a peek");
    b->buttons|=BTN_CROUCH;
    if (result<0) return 1;
    f->firedPeek=0;
    if (!result) return 0;
    b->npts=0;
    b->why="moving after a peek";
    return 1;
}
