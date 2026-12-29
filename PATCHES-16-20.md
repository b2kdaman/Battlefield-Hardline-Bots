# Patches 16–20 · Bot navigation

These changes build on Patch 15. The stock server, executable, client, Hub and launcher interfaces stay unchanged. The changes ship together in ThugbotCore.dll.

## 16 · Objective floors and route requests

Preserve the server's capture centre and flag identity. Survey the floor again if an early probe fails. Select a separate movement goal inside the capture zone. The automatic survey checks at most one flag per frame, caches successful approaches for 45 seconds and retries a missing set after 3.5 seconds. A new grid or a changed floor invalidates the result. Candidates must be dry and locally connected with physical support, headroom and a valid play area. The 1.45 m general walking tolerance still protects stacked floors.

The builder keeps the requested pair and original slot through a reverse probe. A failed two-way attempt now clears that slot alone and delays another attempt for three minutes. The first flank leg is reset before each new request. A later pair can be tried while a failed pair cools down.

## 17 · Alternative approaches

Inspect up to two candidate surfaces per sector, plus two near the centre. Count bidirectional steps to reject isolated landing spots. This local flood stops at 96 reachable nodes. It cannot certify a complete route from a distant spawn. Keep up to four entrances separated by at least 3.5 m and on the same floor. A failed search or persistent stall can rotate an individual soldier to another entrance. Avoid a failed one for 18 seconds and clear that memory on a new life, objective, grid or updated survey. A queued search is allowed to finish. When choosing saved walking routes, retain the cheapest 16 candidate joins across the whole file and physically test up to eight of them.

## 18 · Shared passages

Mapped local doors and nearby stair approaches use per-bot reservations. Opponents and other floors do not reserve the same stair entrance. The reservation expires after 380 ms without renewal. A stationary holder gives up priority after 1.45 seconds. The individual wait is capped at 950 ms followed by a grace period. Movement through an active door, combat, vaults and immediate interactions take priority.

An approaching bot checks the next 22 m for three or more stationary teammates on its route. Check vertical separation and require 4.5 seconds in the same area. Ignore inactive samples after 850 ms. If a different saved route starts with a clear approach and avoids the bottleneck, switch to it. Otherwise keep walking and apply a temporary local path penalty. No permanent wall is written.

On Alcatraz in Conquest Large, a guide follows the diagonal of the lower flight identified in the recorded climbs. A side approach first returns to the foot of the stairs. An uphill route is required. Each step checks tread support and chest clearance. Combat and interactions take priority. The attempt times out after 5.5 seconds with a 4.5 second cooldown. Reaching the upper landing triggers a fresh route search.

## 19 · Driving

Use the vehicle's turning radius and adjacent segment lengths to screen tight saved departures. For ordinary cars, hand an impractical approach back to the width-aware road planner. Hotwire retains its rolling route and validated prefix. At bends and when off line, simulate seven steering inputs at constant curvature. Check only the two best arcs against live body width and wheel support at the middle and end. Blend a valid suggestion with normal steering at most about five times per second. A failed preview lowers the speed limit. Queue, reverse, collision and road-edge logic retain their overrides.

## 20 · Learning and test coverage

Human trails end on a change of soldier or seat. A short vault demonstration needs a supported landing and a subsequent stable sample. Reject invalid geometry, high walls, missing headroom, water and duplicate crossings. Store only takeoff and landing coordinates for the new crossing feature in `Thugbot_learned/<level>_<mode>.crossings`. Reload and physically check crossings incrementally. Replay requires a matching direction and clear landing. The normal vault controller still checks the live obstacle. The existing door and longer walking-trail systems remain active.

## Regression checks

From an x64 Visual Studio developer PowerShell in the repository root, run the following command with the local server directory.

```powershell
.\Source\tools\Test-Navigation20.ps1 -Server 'E:\games\BFH\BF-Portable\Battlefield_BFH_Server'
```

The script builds the offline tools and reads the installed grids and saved driving lines. It exports `Source/out/navigation20-pairs.csv` with a result for each direction, the old endpoint validity and the new X, Y and Z coordinates. The test requires 25 grids, 430 pairs, at least 347 complete paths, at least 23 recoveries of pairs with missing endpoints, zero lost complete paths and zero failures on this fixture. Recheck these thresholds if the grid data changes. The recorded Conquest Large fixture contains 25 distinct levels covering 27 map entries. Both XP25 variants reuse their base grids. The objective check assumes a 15 m radius when testing saved coordinates. Live play uses the server radius and additional physics checks. A full result means the walk planner returned a complete route. A partial result may require another search.

| Check | Result on the local installation |
|---|---|
| Ordered walks using old versus new endpoints | 278 → 347 complete, 118 → 83 partial, 34 → 0 failures |
| Pairs previously missing an endpoint | 23 of 24 complete, one partial |
| Existing complete pairs lost | 0 |
| Road samples | 3,200 of 3,200 reached, no invalid segments |
| Saved vehicle geometry | 97 lines, 8,494 corners checked for symmetry in both directions |
| Lines with tight turns | 2 for a motorcycle, 17 for a sedan, 55 for a tanker |
| Human crossing integration | Synthetic demonstration, persistence, deduplication, reload, occupied landing, replay and stale geometry checks passed |

The road sampler chooses connected endpoints. The vehicle geometry checks and mock crossing test do not simulate a human game session. Live testing uses isolated server copies and real bot movement. The detector flags limited movement with movement intent for at least 10 seconds. A flagged episode may include tactical stops.

## Research and design choices

- [Silver, Cooperative Pathfinding](https://cdn.aaai.org/AIIDE/2005/AIIDE05-020.pdf) describes reserving space over time. Here, short reservations cover individual bottlenecks to keep the frame cost low. There is no team-wide schedule.
- [Karpov, Schrum and Miikkulainen, Believable Bot Navigation via Playback of Human Traces](https://nn.cs.utexas.edu/downloads/papers/karpov.believablebots12.pdf) uses recorded movement segments. Here, a confirmed crossing supplies local entry and landing points. Live physics checks still decide whether to vault.
- [Dolgov and colleagues, Practical Search Techniques in Path Planning for Autonomous Driving](https://ai.stanford.edu/~ddolgov/papers/dolgov_gpp_stair08.pdf) considers vehicle motion constraints in route planning. Patch 19 uses a bounded local arc preview alongside the existing road planner. It does not implement the full search in the paper.

## Live validation

The comparison uses one Patch 15 run and one release run per map, about 198 seconds each with a peak of 63 bots on Conquest Large. The detector follows one bot life and role at a time, with a maximum 2.4 second gap between samples. It requires movement intent in at least 70% of a window spanning at least 10 seconds, at most 2.5 m of vertical range and a horizontal bounding box diagonal up to 3.5 m on foot or 6 m driving. The percentages use time on foot and in the driver seat. Passenger and pilot time are excluded.

Four Patch 15 maps started with an uncached grid. The release used saved grids. The second comparison starts 78 seconds in, after all grids were ready. Both captures use the same list of movement states. Server order, encounters and spawns varied. A single sample per build cannot establish an average effect.

| Map | Full sample, % stalled | From 78 s, % stalled | Episodes |
|---|---:|---:|---:|
| Derailed | 17.32 → 7.78 | 22.23 → 9.55 | 99 → 45 |
| Riptide | 8.72 → 7.7 | 10.75 → 11.51 | 58 → 48 |
| The Beat | 12.62 → 7.37 | 15.8 → 8.1 | 72 → 49 |
| Precinct 7 | 14.47 → 14.62 | 15.82 → 19.3 | 87 → 68 |
| Pacific Highway | 5.23 → 4.44 | 5.79 → 5.6 | 30 → 35 |
| Alcatraz | 8.55 → 12.33 | 9.86 → 15.65 | 67 → 80 |
| All maps | 11.19 → 8.94 | 13.33 → 11.68 | 413 → 325 |

Across these six samples, infantry stall time went from 11.04% to 8.78% and driver stall time went from 12.84% to 10.78%.

- Derailed flag 3 moved from a test height of 79.8 to a supported approach at 82.3 m. Both teams held the flag during the release test. It remained neutral for all 199 baseline samples. The 3 to 2 walk is still partial.
- The repeated builder failures from the flag near (−33, −2) to spawn 1 slot 9 on Alcatraz and from (−556, −521) to spawn 2 slot 13 on Precinct 7 dropped from 88 and 47 attempts to one apiece. The attempts count individual builder requests. A cooldown does not create a missing route.
- At the lower Alcatraz stairs, 20 bot slots visited the area and none had a qualifying stall centred there. The previous trial without the guide had 13 stalled slots out of 16 visitors. The release logged 17 upper landing arrivals by 16 slots. The area covers a 6 m radius centred at X −21.4 and Z 27.3 within 2.5 m of Y 100.6. Other parts of Alcatraz still had substantial queues.
- The test used bots only. Human vault learning was checked with simulated observations and mocked geometry. Hotwire was covered by the offline suite. Live movement comparisons here are for Conquest Large only.
- On The Beat, the yard exit controller logged 15 street landings. These are events and a bot can land more than once. The offline planner still returned 11 partial paths out of 20 on this map.
- On Pacific Highway a bot repeatedly failed to find a goal node at (428, 248, −243), away from the recorded flag centres. The shared builder cooldown only handles saved route pairs. Individual off-grid requests can still recur.

### Largest remaining cluster per map

The coordinates identify the longest episode in a cluster of stops within 12 m. Review the nearby path and local geometry before editing a saved line. The most frequent state describes bot intent and does not prove the cause.

| Map | Role | X, Y, Z | Bot slots | Bot-seconds | Most frequent state |
|---|---|---|---:|---:|---|
| Precinct 7 | foot | -551.5, 61.2, -498.2 | 9 | 264.6 | walking |
| Alcatraz | foot | 47.2, 94.6, 117.8 | 6 | 226.8 | walking |
| Derailed | foot | 10.5, 79.7, -67.1 | 4 | 134.3 | walking |
| Riptide | foot | -524.5, 77.6, 78.7 | 5 | 174.2 | walking |
| The Beat | foot | -24.8, 67.2, -31.9 | 2 | 89.5 | waiting for a route |
| Pacific Highway | foot | -260.8, 279.5, -30.0 | 6 | 74.0 | walking |
