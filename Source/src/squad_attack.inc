// Called after explicit orders and defense. attackFlag is one-based and
// survives combat detours, while targetFlag can be temporarily cleared.
static int choose_attack_flag(int i, Bot *b, int team, const float *pos,
                              int hostile, ULONGLONG t, int *previous)
{
    // flags_survey already counted the roster for this frame.
    int count = g_eligibleTeam[team];
    int share = count / hostile + 1, cap = count / 3 + 1;
    if (share > cap) share = cap;
    int leader = squad_leader(i);
    int preferred = leader >= 0 && leader != i ? g_bot[leader].attackFlag - 1 : -1;
    int best = -1, cur = -1, bestDead = 0, curDead = 0;
    float bestScore = 0, curScore = 0;

    for (int f = 0; f < g_cpCount; ++f) {
        const FlagInfo *fi = &g_fi[f];
        if (!fi->ok || fi->owner == team) continue;
        int mine = b->attackFlag == f + 1;
        if (mine && in_area(pos, fi, 1.f)) {
            *previous = f;
            return f;  // already capturing, even if the approach was marked blocked
        }
        if (hostile > 1 && f == b->avoidFlag && t < b->avoidUntil) continue;

        int dead = target_dead(fi->pos);
        int others = fi->attackers[team] - (g_flagVoted[i] == f);
        float score = dist2d(pos, fi->pos) + (float)((b->seed * 2654435761u + f * 40503u) % 40)
                    + others * 11.f + (others >= share ? 60.f * (others - share + 1) : 0)
                    - (others == 0 ? 70.f : 0)
                    + (fi->owner == 0 ? -25.f : 0)
                    + fi->enemies[team] * 6.f - team_focus(team,f,others,share,0);
        // Score the leader's destination before commitment. A late override
        // could undo the watchdog and flip the vote on every subsequent tick.
        if (f == preferred && !dead && others < share) score -= 110.f;
        if (mine) { cur = f; curScore = score; curDead = dead; }
        // Preserve a fallback when every remaining approach is temporarily blocked.
        if (best < 0 || dead < bestDead || (dead == bestDead && score < bestScore)) {
            best = f; bestScore = score; bestDead = dead;
        }
    }
    *previous = cur;
    if (cur >= 0 && curDead == bestDead && curScore < bestScore + 40.f) best = cur;
    if (b->spawnAt && t - b->spawnAt < 1500) b->attackChooseAt = 0;
    if (cur >= 0 && !curDead && t < b->attackChooseAt &&
        (best == cur || g_fi[cur].attackers[team] <= g_fi[best].attackers[team] + 3))
        return cur;
    if (best >= 0) b->attackChooseAt = t + 45000 + b->seed % 15000;
    return best;
}
