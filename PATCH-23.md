# Patch 23 — vehicle route recovery

## Changes

* Restore the Patch 21 road costs for both synchronous and queued searches. Remove the global discount for cells on simulated routes. Keep Patch 22's per-vehicle saved routes and checked joins. Hand-drawn routes still take priority.
* When the nearest road belongs to a parking area with no flag approach within 90 metres, try an exit within 20 metres on the destination's road network. The exit must be visible and supported on the correct deck. A car stuck in its parking bay may change direction after 1.45 seconds if it moved less than 70 cm and the opposite side has at least four metres free.
* Let a non-Hotwire driver use a short local lane while a route is pending or being retried. Evaluate up to five headings with the existing wheel-track, grid, hazard, ground, obstruction and traffic checks. Only move toward a distant goal with a reliable heading. Cap the manoeuvre at 10 metres or 2.3 seconds, whichever is reached first. Leave the path request and destination intact. Resume normal recovery when there is no clear lane.
* At low speed a driver facing the outgoing road can skip a missed grid corner beside the vehicle. Require a clear connection, compatible elevation, no priority conflict and a sensible exit heading. Preserve strict hand-drawn route ordering and the existing Hotwire controller.

## Verification

The standalone vehicle tests cover lane limits, switching direction in a parking bay, traffic on the same deck, and missed-corner recovery. All 14 standalone suites and the navigation regressions passed. The separate route verifier accepted 6,879 aligned starts across 34 local grids. This test uses mocked live collision checks.

The local benchmark ran two 150-second matches per build per map with 63 bots in Conquest Large. Slots 2, 3 and 4 hosted Dust Bowl, Everglades and Derailed. The build order was reversed in the second pair. Both builds started from identical data per slot. Combat, vehicle use and traffic varied.

Stalled time measures nonqueued driver intervals in which all positions stayed within two horizontal metres of one another for at least three seconds. It excludes passengers, boarding waits, repairs, dismount braking and mobile spawn trucks. Time awaiting a route counts. A rapid speed drop from at least 8 m/s to at most 2 m/s in one sample is an abrupt stop. The logs cannot attribute those drops to collisions.

## Local results

| Measure | Patch 21 | Patch 23 |
| --- | ---: | ---: |
| Active driver minutes | 78.00 | 76.67 |
| Stalled time | 14.28% | 11.23% |
| Stalls per 10 driver minutes | 14.36 | 10.96 |
| Stalled time with a five-second threshold | 9.60% | 7.44% |
| Stalled while awaiting a route, share of active time | 4.79% | 2.39% |
| Stalled in driving state, share of active time | 7.76% | 7.68% |
| Average speed | 4.15 m/s | 4.41 m/s |
| Abrupt stops per 10 driver minutes | 10.38 | 9.39 |
| Braking on straight approaches | 8.47% | 10.90% |
| Arrival counter | 5 | 5 |
| Abandoned drives | 33 | 32 |

Stalled time improved in four of six pairs. Both Everglades pairs improved (pooled 25.57% to 12.10%) and both Derailed pairs improved (16.38% to 13.27%). Both Dust Bowl pairs regressed (5.67% to 8.31%). A cluster near world X 66 and Z 198 on Dust Bowl accounted for 37 stalled seconds on Patch 23 and 21 on Patch 21. Check the location and traffic exposure before changing the grid.

The planner recorded 18 short-lane selections and three saved-route joins in the six Patch 23 matches. The new short-lane state remains in the overall stalled-time calculation. The smaller share tagged as waiting can also reflect state changes. Two repeats per map cannot establish a general effect across maps or modes. Compare these figures only within this batch. Patch 22 was tested separately.
