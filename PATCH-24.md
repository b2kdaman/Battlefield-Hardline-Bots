# Patch 24 — smoother car and motorcycle controls

## What changes in play

* A shallow curve no longer switches instantly between two target speeds. The driver blends corner speeds with bend angle, combines nearby bends and uses distance to the corner to decide when to lift.
* A driver accepts a tighter speed limit immediately. When that limit rises, the cruise target normally climbs by at most 5 m/s per second. One short speed spike has less effect on routine braking. Strong overspeed, hazards, low speed and commands to stop still have a direct path to the pedals.
* Hardline uses distinct power, coast and reverse inputs here. After lifting, the driver normally coasts for at least 160 ms. After a brake request, a 180 ms hold discourages an immediate return to power. A large speed deficit can end the hold early.
* Normal steering keeps its small corrections. A local avoidance arc has an additional steering rate limit. When moderate obstacle scans disagree slightly on which side is clear, the driver remembers the last choice. A blocked side, imminent obstacle or low-speed manoeuvre can override that choice.
* The live driver still checks traffic, terrain and wheel clearance. The saved routes are optional suggestions. The update leaves hand-drawn routes, learned observations, helicopter controls and the planner's fallback paths intact.

## Reproducible checks

1. Run the standalone bot tests and `Source/tools/Test-Navigation20.ps1` from a Visual Studio x64 developer shell.
2. Run `Source/tools/Build-DriveRoutes.ps1 -Server <server> -Output <empty-folder>`. Keep the output separate from live files. The verifier reopens each saved route with the runtime reader and checks that the planner can join it. It also replays the actual saved points with the same simulator used for generation. A missed start fails verification.
3. The new `<grid>.replay.csv` files contain one row per start. Models 0 through 3 are motorcycle, sedan, SUV and truck. Start 0 begins at rest. Starts −1 and +1 begin at 6 m/s with lateral offsets of ±0.35 m and turn radius varied by ±10%. Each tick is 50 ms. Compare the same grid, route index, model and start only when using identical saved route files.
4. In live play the existing bot status dump now includes separate car and bike control totals. Count consecutive updates within 250 ms while in speed-controlled driving at 3 m/s or faster. A rapid switch changes pedal state less than 300 ms after the previous change. Brake applications count entries into negative input. Steering travel sums absolute changes in normalized command. Divide counts by moving time before comparing runs.

## Local simulation

An early prototype discarded small steering corrections and applied a second rate limit during ordinary lane following. It missed at least one start on 298 of the 6,879 existing routes. Removing both restrictions from normal steering reduced that count to 65. This is why the release uses a rebuilt set of routes.

On the original files the previous controller finished all 20,637 starts and the new one finished 20,544. Among those shared finishes, rapid switches fell from 86.84 to 65.08 per moving minute, total trip time rose 0.15%, and average peak deviation went from 1.174 to 1.183 m.

The rebuilt set uses the current spawn observations. Two independent builds produced identical files. All 7,184 routes passed the join test and all 21,552 starts passed replay. The 34 grids yielded 32 nonempty files across 24 maps. No line was saved for `xp1_nights_Hit0` or `xp3_cistern02_TurfWarLarge0`. The simulation checks static geometry and simplified vehicle motion. It cannot reproduce combat or moving traffic.

## Live Conquest Large comparison

Two 150-second runs per build on each of Dust Bowl, Everglades and Derailed with 63 bots. The second pair reverses the order on each map. Both builds used the same navigation grids, learned inputs, hand-drawn roads and settings. Patch 23 was instrumented with the same counters. The comparison includes each build's own generated routes. Traffic and combat varied, with three instances sharing the test machine.

| Measure | Patch 23 | Patch 24 |
| --- | ---: | ---: |
| Active driver minutes | 73.10 | 81.16 |
| Rapid pedal changes per moving minute | 77.45 | 46.29 |
| All pedal changes per moving minute | 145.18 | 113.36 |
| Brake applications per moving minute | 31.62 | 24.13 |
| Steering travel per moving second | 0.787 | 0.703 |
| Abrupt steering reversals per moving minute | 1.036 | 0.491 |
| Speed variation on straight approaches (m/s per second) | 2.856 | 2.712 |
| Sudden stops per 10 moving minutes on straight approaches | 18.76 | 13.77 |
| Average speed across active time (m/s) | 4.05 | 4.31 |
| Stalled time | 12.145% | 10.682% |
| Stalled on straight approaches as a share of active time | 3.43% | 3.66% |
| Stalled time on Dust Bowl | 4.99% | 6.67% |
| Stalled time on Everglades | 20.84% | 11.79% |
| Stalled time on Derailed | 12.44% | 13.71% |

Movement comes from roughly one-second samples of the same active driver and vehicle type, excluding queues and deliberate waits. Stalled time requires at least three seconds within a two-metre area. A sudden stop drops from at least 8 m/s to at most 2 m/s in one sample. A straight approach requires more than 38 m of headway and a near-straight, roughly level path to a waypoint at least 16 m away. These are proxies for movement. No sensor identifies collisions or measures passenger comfort.

Rapid switching and brake applications fell in all six pairs. Steering travel fell in five. Average speed variation on straight approaches fell 5% overall. The sharp stop rate on straight roads fell most on Dust Bowl and rose slightly on Derailed. Overall stalled time benefited from a strong second Everglades run. Longer stalls remain a separate problem on Dust Bowl and Derailed. The logs recorded only five arrivals versus two, with trips cut short by the test window. There is insufficient evidence to claim better destination completion.

One of 1,812 expected position frames was missing on the second Dust Bowl run of Patch 24. The two-second gap was excluded from movement intervals. The server recorded control totals independently. Removing that entire pair still reduced rapid switching from 76.10 to 46.78 per moving minute, but reduced the estimated improvement in sudden stops on straight roads from 27% to 7%. Treat these as small local samples.
