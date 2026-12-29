// Capacity is estimated for automatic invitations and pickups. Both
// coupe variants in the Everglades trace filled at one driver + one rider.
static int veh_seat_guess(const char *nm)
{
    if (strstr(nm,"MOTORCYCLE") || strstr(nm,"ATTACK") || strstr(nm,"COUPE")) return 2;
    return strstr(nm,"TRANSPORT_HELI") ? 6 : 4;
}

static int pickup_ready(float speed, ULONGLONG age, ULONGLONG noRoute, int leaving)
{
    return !leaving && noRoute<2000 && speed<(age<8000?3.f:1.5f);
}

// Distances are metres. Expand the search only when the drive can repay
// the walk to a car, boarding and a short walk at the destination.
static float ride_radius(float trip)
{
    if (trip <= 150) return 50;
    return fminf(155, 80 + .24f * (trip - 150));
}

static int ride_worthwhile(float trip, float walk, float drive, int passenger)
{
    if (trip < 80 || walk > ride_radius(trip)) return 0;
    if (passenger && walk > 40) return 0;
    if (trip <= 150) return drive <= trip + 30;
    // 5 m/s on foot, 13 m/s on the road. Avoid doubling back for
    // something marginally faster than running directly to the flag.
    float overhead = passenger ? 4.f : 7.f;
    return drive <= trip + fminf(90, .2f * trip) &&
           walk / 5 + drive / 13 + overhead < trip / 5;
}

static float ride_cost(float trip, float walk, float drive, int passenger, int reserved)
{
    if (trip <= 150) return walk;
    // A nearby friendly driver saves a vehicle for the next squad.
    return walk + .30f * (drive - trip) - (passenger ? 16 : 0) - (reserved ? 12 : 0);
}

// A distant flag on a different elevation doesn't imply a local drop.
// Local wall and continuous-floor checks still apply to every step.
static int wait_can_step(float trip, float height, ULONGLONG stalled, int pending)
{
    if (pending || trip < 12) return 0;
    return fabsf(height) <= 1.25f || (trip >= 100 && stalled >= 1200 && fabsf(height) <= trip * .10f);
}
