// One burst can report several pellets and a health change on a later tick.
// Anchor the group to its first hit so sustained fire still counts over time.
static void record_hit(Fight *f, ULONGLONG t, void *giver)
{
    if (!f->hitGroupAt || t - f->hitGroupAt > 300) {
        f->hitGroupAt = t;
        ++f->hitsTaken;
        f->hitBy = giver;
        f->lookAt = 0;  // scan immediately once, then keep the normal sight budget
    } else if (giver) {
        f->hitBy = giver;
    }
    f->hurtAt = t;
}

static void sample_combat_health(Fight *f, float hp, ULONGLONG t)
{
    if (hp >= 0 && f->hpPrev >= 0 && hp < f->hpPrev - .5f &&
        (!f->damageAt || t - f->damageAt > 300))
        record_hit(f, t, NULL);
    f->hp = f->hpPrev = hp;
}

// A damage event widens the search. It does not locate a hidden player.
// Retain only a direction from a recent, verified contact.
static int recall_hit(const Fight *f,ULONGLONG t)
{
    return f->target && f->seenAt && t-f->seenAt<4000 &&
           (!f->hitBy || f->hitBy==f->target);
}

// A frame-budget denial is transient. Only the admitted search costs a cooldown.
enum CoverSlot { COVER_COOLDOWN, COVER_BUSY, COVER_READY };
static enum CoverSlot reserve_cover_search(Fight *f, unsigned frame, ULONGLONG t)
{
    static unsigned searchedAt = ~0u;
    if (t < f->coverNext) return COVER_COOLDOWN;
    if (searchedAt == frame) return COVER_BUSY;
    searchedAt = frame;
    f->coverNext = t + 1500;
    return COVER_READY;
}
