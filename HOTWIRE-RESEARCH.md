# Hotwire driving research

See [patches 11–14](PATCHES-11-14.md) for implementation details, offline results and the remaining live comparison.

**First priority — make a driver recognize a failed departure even if its route keeps changing.** Then test curvature steering and speed-dependent traffic prediction behind a Hotwire-only switch. The server stayed on its existing build during this research.

## What happened in the game

The local Server 1 log contains the following marked-vehicle driver samples from Dec 28–29, 2026. Each row starts at a level load. Downtown was still running at the cutoff.

| Map | Start to last included trace | Samples | Median speed | Below 2 m/s | Heading error over 90° | Stuck counter positive |
|---|---|---:|---:|---:|---:|---:|
| Desert | 23:54:20–23:57:22 | 38 | 3.2 m/s | 15 | 7 | 11 |
| Desert | 23:58:40–00:18:58 | 147 | 4.1 m/s | 58 | 30 | 32 |
| Downtown | 00:19:16–00:35:10 | 233 | 6.0 m/s | 53 | 36 | 29 |

The clearest failure is the utility van at **X 271, Z −116** on Desert. Between 00:05:46 and 00:08:51 the same driver and vehicle class appeared 15 times at the same rounded coordinates, speed 0, waypoint 0, stuck counter 0. The path had 13, 15, 16 or 18 points. The local risk file also records a site at (268.22, 38.02, −115.89). On Downtown a sedan reached about 16 m/s along X 40 at 00:29:53–57. The controls can propel a car at speed in some conditions.

The trace at [drive.inc](Source/src/drive.inc#L1788) is capped at 30 lines per minute across drivers and skips many early returns. These are sampled observations. The van could have moved between observations, or its transform could have gone stale. The trace lacks a persistent vehicle ID and post-decision control inputs. It cannot establish exact time stopped, map-wide failure rates or a single cause. The 2 m/s band is a diagnostic cutoff. [Hotwire rewards maintaining speed](https://primagames.com/news/battlefield-hardline-hotwire-game-play-trailer-new-screens-10-tips), but the scoring threshold on this installation remains unverified.

## Findings in the implementation

| Location | Observed behavior | Consequence to test |
|---|---|---|
| [Hotwire leg selection](Source/src/drive.inc#L1342) | Scores other objective markers heavily by distance, with a rotating bonus. At 52 m, expiry, or the end of a road goal it can clear the current path immediately. | A moving objective can generate a poor continuation, including a U-turn. The scoring function has no entry-heading or turn-radius cost. |
| [No eligible marker](Source/src/drive.inc#L1363) | A driver without points can return before planning or recovery. The 1.2-second retry timestamp does not prevent the proximity condition from triggering again. | A short or empty marker list can repeatedly suppress movement. The logs do not record whether the van took this branch. |
| [Path wait](Source/src/drive.inc#L1592) and [reverse](Source/src/drive.inc#L1225) | Both refresh the position and time used by the [three-second progress test](Source/src/drive.inc#L1739). The separate [journey detector](Source/src/drive.inc#L1086) skips idle commands and requires a usable waypoint to act. | Replanning and failed reversing can postpone recovery despite no physical progress. Normal queues and intentional waits still need exemptions. |
| [Route tracking](Source/src/drive.inc#L1661) and [steering](Source/src/drive_control.inc#L26) | The driver already has speed-dependent lookahead, bend limits, wheel support checks and damped heading feedback. | Compare curvature steering with the existing logic under identical approach conditions. |
| [Crossings](Source/src/drive.inc#L2043) | Predicted bot routes use up to three segments per driver, at most 30 m along each route and a 43 m pair search. Traffic checks run about every 150 ms. | Fast approaches and dense waypoint spacing can leave too little braking distance. Vehicles without a bot route need a separate short-term motion estimate. |

## Offline experiments

Both Hotwire grids passed the existing [saved-road test](Source/tools/test_road_routes.c). Desert reached 128/128 selected endpoints across 186 segments. Downtown reached 128/128 across 324. The test selects reachable destinations 30–120 m away and checks the smoothed path on the grid. It excludes moving obstacles, saved driving lines, wheel tracks and vehicle dynamics.

### Steering on 41 saved routes

[The simulator](Source/tools/hotwire_probe.c) uses the local 16 Desert routes and 25 Downtown routes. For each route it tests sedan, van and tanker, three initial offsets (−1.5, 0, +1.5 m) and turning radii of 80%, 100% and 120% of the configured 5, 6.5 and 9 m planning radii. Each controller ran 1,107 scenarios, or 3,321 total. Saved routes share sections, so these are paired engineering checks.

| Controller | Finished | Runs exceeding 4 m from path | Desert tanker over 4 m | Downtown tanker finished |
|---|---:|---:|---:|---:|
| Current heading feedback in simulator | 1,092 | 66 | 36/144 | 216/225 |
| Curvature-based pure pursuit | 1,095 | 45 | 21/144 | 216/225 |
| One-second steering preview | 1,084 | 99 | 60/144 | 216/225 |

Pure pursuit reduced runs with excursions by 21 out of 66 (32% relative) and added three completions. Its excursion count was lower at each radius multiplier (6 vs 9, 12 vs 18, 27 vs 39). The one-second preview evaluates eight constant steering alternatives at 10 Hz, trades projected progress against lateral error and ignores braking changes during its prediction. Its results argue against shipping that particular controller.

![Three simulated tanker paths at the Downtown turn](hotwire-turn.svg)

Line 18 of the Downtown file has turns of approximately 79° and 72° separated by 6 m at X 206.68, Z 112.44–118.44. At a 9 m turning radius even the first turn's tangent length is about 7.4 m. All 27 tanker cases on this line missed the final 4 m acceptance circle. At nominal radius and centered start, all three simulated controllers circled the endpoint. The sedan finished all 27. **Test a wider approach or a different continuation before committing a tanker.** This isolated endpoint test does not establish that a live driver runs the complete segment before switching legs.

The experiment uses a [kinematic vehicle approximation](https://nuhuo08.github.io/control/IV_KinematicMPC_jason.pdf) with normalized steering mapped to curvature, 30 Hz integration, an initial 10 m/s and a speed sample every 300 ms. It calls production shape, turn-entry, heading and bend helpers. All policies share simplified ordered projection, steering slew, acceleration (+3), coasting (−0.8) and braking (−4 m/s²). The 4 m excursion threshold measures centerline error, not collisions. It stops at success, 12 m deviation or a time budget of 12 seconds plus route length divided by 3 m/s. No game physics, tire slip, ramp dynamics, traffic, reverse maneuvers or live waypoint handoffs are simulated in this test. The radius and braking values require calibration in the game.

### Moving vehicles at a crossing

A separate experiment gives two vehicles perpendicular routes, equal arrival times, and deterministic priority to the other driver. For each test speed the other car travels at 8, 12, 16 or 20 m/s, with 15 different scan phases. Compare the first warning from the existing yield helper with a hypothetical three-second prediction. A warning is late if remaining distance is below **4 m + speed × 0.30 s + speed² / (2 × braking deceleration)**.

| Approach speed | Minimum warning distance at 4 m/s² | Late at current 30 m gate | Late at 3 s prediction |
|---|---:|---:|---:|
| 8 m/s | 14.4 m | 23/60 | 0/60 |
| 12 m/s | 25.6 m | 30/60 | 0/60 |
| 16 m/s | 40.8 m | 60/60 | 0/60 |
| 20 m/s | 60.0 m | 60/60 | 60/60 |

The faster vehicle can be outside the 30 m gate even when the slower one needs to brake. At 16 m/s with weaker braking of 3 m/s², even three seconds was late in 60/60. The 20 m/s case is a stress test above the usual 16 m/s car target. These counts measure warning room under assumed dynamics. They do not predict crashes or unnecessary stops. The gate check assumes perfect route knowledge and omits other sensors that could independently trigger braking.

## Proposed Hotwire patch sequence

1. **Observe and recover.** Sample each marked driver twice per second in a bounded buffer. Record vehicle generation, pose source, observed displacement, longitudinal velocity, final applied throttle and steer, path age, pending time, lane clearance, marker count, queue leader, recovery reason and mode score state if available. Measure net displacement and ordered route progress across replans. Exempt a confirmed queue, repair, map rebuild or deliberate pickup. On repeated failure verify pose, check rear clearance and take a different safe departure. Preserve the original waypoint when a fresh route is merely pending. Exit or abandon a bad departure after a bounded number of distinct attempts.
2. **Plan a continuous drive.** Keep a short rolling route in front of the marked vehicle. Score reachable outgoing lanes by alignment, usable straight distance, width, curve feasibility, risk memory and recent travel. Preserve a clear prefix until the new path joins it on the correct deck. If markers go missing, use an available road continuation. Keep pursuit of enemy cars a separate task for unmarked vehicles. Use [heading-aware search](https://ai.stanford.edu/~ddolgov/papers/dolgov_gpp_stair08.pdf) only for difficult departures and switchbacks, with a shared search budget.
3. **Track the chosen route.** Test [pure pursuit](https://publications.ri.cmu.edu/storage/publications/pub_files/pub3/coulter_r_craig_1992_1/coulter_r_craig_1992_1.pdf) using curvature 2 × sin(heading error) / distance to the lookahead point. Keep the game's inverted input sign. Reject a behind-the-car target before applying this formula. Retain wheel support, speed limits and emergency braking. Borrow [Nav2’s curvature regulation](https://github.com/ros-navigation/navigation2/blob/main/nav2_regulated_pure_pursuit_controller/README.md) while preserving the existing turn-entry constraints.
4. **Predict traffic online.** Use a spatial index and cache nearby vehicles once per tick. Sweep oriented vehicle footprints over time along each bot's route and estimate short constant-turn arcs for human drivers. Filter by height and overlap in time, following [CARLA’s staged traffic architecture](https://carla.readthedocs.io/en/0.9.10/adv_traffic_manager/). Expand proximity and path limits together to cover calibrated braking distance plus observation delay. Compare a few brake, coast or verified bypass options. Reject choices without clearance to stop, borrowing the [dynamic window principle](https://publications.ri.cmu.edu/the-dynamic-window-approach-to-collision-avoidance). Avoid turning every passing car into a permanent road closure.

**Live validation before rollout.** Repeat Desert and Downtown with the same bot count and difficulty, alternating current and candidate builds. Track stationary episodes over 5 s outside planned waits per marked-car minute, capture-active seconds, unplanned reversals, collisions, abandoned cars, time waiting for paths and p95 bot tick cost. Reproduce the van location, the Downtown bend, a temporarily missing marker feed, two crossing vehicles, a stopped queue, and a bridge over another road. Require a reduction in unintended stops without an increase in contacts or frame overruns. Compare scoring time directly when possible.

## Reproduction

From an x64 Visual Studio developer PowerShell in `Source`, set `$server` to the local server folder. These commands only read game data and write test binaries under `out`.

```powershell
New-Item -ItemType Directory -Force out | Out-Null
python .\tools\hotwire_log.py "$server\Thugbot_25200.log"
cl /nologo /O2 /Gy /W3 /D_CRT_SECURE_NO_WARNINGS /Isrc /Foout\ /Fe:out\test_road_routes.exe tools\test_road_routes.c /link /OPT:REF
.\out\test_road_routes.exe "$server\Thugbot_nav\mp_desert05_Hotwire0.v8.nav" "$server\Thugbot_nav\mp_downtown_Hotwire0.v8.nav"
cl /nologo /O2 /Gy /W3 /D_CRT_SECURE_NO_WARNINGS /Isrc /Foout\ /Fe:out\hotwire_probe.exe tools\hotwire_probe.c /link /OPT:REF
.\out\hotwire_probe.exe "$server\Thugbot_learned\mp_desert05.vroutes" "$server\Thugbot_learned\mp_downtown.vroutes"
.\out\hotwire_probe.exe --trace 18 "$server\Thugbot_learned\mp_downtown.vroutes"
```

The trace emits policy, time, X, Z and lateral error after the `xy` tag. Policy −1 identifies a route waypoint with its index in the time column. Policies 0 through 4 are heading, pursuit, preview, the patched controller and the hybrid. The log tool reads all Hotwire sessions present at run time, so a growing log will change the totals.
