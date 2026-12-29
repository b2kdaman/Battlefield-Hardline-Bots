# Hotwire driving, patches 11–14

The candidate is built in `out/ThugbotCore.dll`. The original four patches apply to the driver of a marked `_HW` ground vehicle during Hotwire. Unmarked cars retain their pursuit and passenger logic. The [research notes](HOTWIRE-RESEARCH.md) describe the original stalls and the planned live comparison.

## Hybrid follow-up

The default `HybridDriving=1` now shares steering and recovery across ordinary ground vehicles and marked Hotwire drivers. Conquest keeps its flag, dismount and interception orders. A marked car starts with a distant forward objective when available, using saved roads or the regular road search. The rolling planner handles missing markers, failed routes and short remaining legs. Predictive traffic remains limited to marked Hotwire drivers.

Heading control handles low speeds. Cars and motorcycles blend into curvature steering between 3 and 8 m/s, vans and trucks between 1 and 3 m/s. After 1.8 seconds of little movement with a close waypoint roughly beside the vehicle, the driver can reverse briefly to line up. This uses the existing rear, side and ground checks. The independent five-second progress check still runs across route changes. The log records the settings on load and recovery actions on ordinary vehicles.

| HybridDriving | HotwireDriving | Ordinary road vehicles | Marked Hotwire cars |
|---|---|---|---|
| 1 | 1 | Hybrid | Hybrid |
| 0 | 1 | Original | Patches 11–14 |
| 1 | 0 | Hybrid | Original |
| 0 | 0 | Original | Original |

These settings belong under `[Thugbot]` in the server's `Thugbot.ini`. An absent setting defaults to 1. Compare fresh rounds with the same map, roster and difficulty.

The Downtown Conquest Small log showed repeated low-speed samples near X 34, Z 13 and X 26, Z −31 with the first target nearly perpendicular. The new tests reproduce the steering angles and the absence of progress. They do not reproduce the server's collision geometry. In 1,107 fixed-route simulations the hybrid and the previous curvature controller each completed 1,095 trials and exceeded 4 m error 45 times. The original heading controller completed 1,092 and exceeded 4 m error 66 times. All 256 sampled road searches on the Downtown and Projects Conquest Small grids succeeded. Live recovery rates still need a match comparison.

## Original patch controls and diagnostics

The new defaults under `[Thugbot]` are `HotwireDriving=1` and `HotwireTrace=0`. Vehicle use still follows the existing `Vehicles` setting. Set `HotwireDriving=0` for the original driver. Compare fresh rounds so both start with empty route and traffic state.

* **11 — Recovery.** A separate clock measures displacement and movement along the current leg across replans and reverse manoeuvres. Confirmed queues, crossing waits, pickups, repairs and map builds suspend the clock. At five-second intervals without progress the driver checks its pose and departure, attempts a clearance-checked reverse, tries a different direction, then exits a stopped vehicle and avoids reboarding it for 45 seconds. The existing rear and side checks can veto reverse.
* **12 — Continuous navigation.** Extend the current route below 50 m with up to six 11 m legs per request. Two drivers per frame can each probe up to 112 candidates. The search favours straight, wide and learned roads and penalizes tight bends, hazards and recent travel. Difficult departures can look beyond a sharp exit. The first join and any borderline wheel support require physical checks. Each request has at most two such checks. Failed extensions leave the committed prefix intact. A saved route or road search toward a forward road point can take over if no local route starts. This works with zero objective markers.
* **13 — Route tracking.** Pure pursuit uses the actual distance to the validated lookahead point, the game's inverted steering sign, class turning radius and input rate limits. The speed controller considers curvature, the existing bend limit, the remaining route and stopping distance. Targets behind the car use turn-around logic. The planner cuts a path short when consecutive turns cannot fit their shared segment.
* **14 — Traffic.** A shared spatial index holds up to 128 vehicle observations per frame. Drivers recheck about every 150 ms. Overlap tests compare oriented footprints at the same time and height. Bot predictions follow waypoints. Other drivers use estimated turn rates. A half-second delay plus braking distance sets the prediction range. Braking estimates start at 3–4 m/s² by class and adapt from sustained deceleration. A pass must fit the road, avoid predicted conflicts and reconnect to the same deck. The existing queue logic still handles stalled leaders.

Each driver slot keeps 32 samples, about 16 seconds at two samples per second. The core command `hotwirestats 3` dumps the ring for zero-based bot slot 3 on the next tick. `HotwireTrace=1` writes all samples to the server log. With tracing off only recovery samples are logged automatically. A generation identifies a drive within the session. Position and distance use metres, velocity uses m/s and age fields use milliseconds. `pending` measures queued/searching time, while `noPath` measures time without a route outside explicit holds or reverse. `leader=-1` means there is no known bot leader. The marker count comes from the objective scan. The current host exposes no verified capture-active flag for the driver.

| Code | Hold | Recovery |
|---|---|---|
| 0 | Normal | None |
| 1 | Repair | Verify pose and departure |
| 2 | Pickup | Reverse if clear |
| 3 | Grid rebuild | Redirect |
| 4 | Queue | Abandon if stopped |
| 5 | Moving traffic | — |

## Offline verification

All 12 x64 C suites passed. The existing road tests reached 512 of 512 endpoints across four grids. These are separate from the local Hotwire departure tests below.

| Saved Hotwire grid | Departures without markers or fallback goals |
|---|---|
| Desert | 233 / 240 |
| Downtown | 221 / 241 |
| Eastside | 239 / 241 |

The planner found six legs at the Desert van's logged X 271, Z −116 and heading −2.50 radians using an estimated height of 38 m. For Downtown route 18, it rejected the tanker's short double turn and found two alternate legs from X 196.68, Z 110.44. The test uses recorded navigation surfaces and substitutes the physical join result. It tests both accepted and rejected joins. The result establishes a possible route, not a successful in-game manoeuvre.

The fixed-route controller comparison used 41 saved lines, three vehicle classes, three offsets and three turning radii. Completion rose from 1,092 to 1,095 of 1,107 trials. Runs exceeding 4 m lateral error fell from 66 to 45. The tanker still failed all nine trials on Downtown line 18 when forced to follow the original geometry. The traffic tests warned before the modelled stopping distance in 960 of 960 synchronized crossings. Separate checks cover a bridge, different arrival times, a turning vehicle, a stopped queue and an occupied passing lane.

From an x64 developer PowerShell in `Source`, with `$server` set to the server directory and an existing `out` folder, run the following checks.

```powershell
cl /nologo /O2 /Gy /W3 /D_CRT_SECURE_NO_WARNINGS /Isrc /Foout\ /Fe:out\test_hotwire.exe tools\test_hotwire.c /link /OPT:REF
.\out\test_hotwire.exe "$server\Thugbot_nav\mp_desert05_Hotwire0.v8.nav" "$server\Thugbot_nav\mp_downtown_Hotwire0.v8.nav" "$server\Thugbot_nav\mp_eastside_Hotwire0.v8.nav"
cl /nologo /O2 /Gy /W3 /D_CRT_SECURE_NO_WARNINGS /Isrc /Foout\ /Fe:out\hotwire_probe.exe tools\hotwire_probe.c /link /OPT:REF
.\out\hotwire_probe.exe "$server\Thugbot_learned\mp_desert05.vroutes" "$server\Thugbot_learned\mp_downtown.vroutes"
```

## Live comparison still pending

Alternate the two settings on Desert and Downtown at matched difficulty and bot count. Use continuous tracing on both runs. Compare unplanned stationary episodes over 5 seconds per marked-car minute, actual contacts, recoveries, abandoned cars, waiting time and p95 bot tick duration. Check scoring on the game HUD until a reliable capture signal is available. Grid tests cannot establish the live frame cost, physical steering response, collisions or score.
