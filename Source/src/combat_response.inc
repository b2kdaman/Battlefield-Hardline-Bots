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

// Only dereference a remembered attacker if still on the current roster.
// Without a live source, consider every eligible contact within 80 m.
static void *unseen_attacker(const Fight *f, const float *pos, int team)
{
    if (f->hitBy) {
        // The known source is usually still present. Compare pointers first
        // to avoid reading every other soldier on each tick of the reaction.
        for (int j = 0; j < g_playerCount; ++j)
            if (g_players[j] == f->hitBy && player_alive_enemy(f->hitBy, team))
                return f->hitBy;
    }
    void *nearest = NULL;
    float best = 80.f;
    for (int j = 0; j < g_playerCount; ++j) {
        void *pl = g_players[j];
        if (!pl || !player_alive_enemy(pl, team)) continue;
        float d = dist2d(pos, soldier_pos(bot_soldier(pl)));
        if (d < best) { best = d; nearest = pl; }
    }
    return nearest;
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
