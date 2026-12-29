# Patch 22 — simulated driving routes

## Build from local grids

From Visual Studio x64 Developer PowerShell at the repository root, use a fresh output folder.

```powershell
.\Source\tools\Build-DriveRoutes.ps1 -Server 'E:\games\BFH\BF-Portable\Battlefield_BFH_Server' -Output '.\drive-results'
```

The script builds the offline simulator and its verifier. It reads mode-specific v8 grids under `Thugbot_nav`, recorded vehicle positions under `Thugbot_learned`, and the Conquest Large objective samples in `Source/tools/navigation20.flags`. It writes a per-grid CSV and a `.drives` file, plus `summary.csv` and `verify.csv`. The generated files belong with the local grids. To deploy, copy the nonempty results (stored > 0) to `Thugbot_drives` alongside the server executable and reload the core or change maps. Keep hand-drawn `.vroutes` separate. Remove a grid's `.drives` file and reload to disable its hints. Rebuild after replacing grids or changing the driving model.

## Selection

* Attach observations and objectives to connected roads. Sample additional corridors and departures near recorded headings. Only use objective endpoints on the mode they came from.
* Compare ordinary paths, two clearance preferences and a detour around a middle waypoint. Reject impossible turns before simulating. At 20 Hz, use the bot steering and pedal controllers with a kinematic bicycle model and test the centre and wheel tracks on the layered grid.
* Test the baseline and two perturbed runs with turning radius varied by 10 percent, lateral offsets of 35 cm and a rolling start. Require all three to reach the goal. For each directed trip and vehicle class, keep the lowest worst-case cost across time, tracking error, steering and braking. Failed candidates can stop early.
* Use generated paths as directional hints. Hand-drawn routes take priority. A driver can enter near a waypoint or along a segment, use a section toward the goal, or keep the live departure and reconnect further along the planned road. Check the grid, elevation, turn feasibility, recent hazards and near-entry physics. The regular planner still handles misses and obstacles.
* For trips without an exact match, the planner also prefers directed edges traversed by a winning four-wheel route. On ordinary wide roads the step multiplier drops from 0.50 to 0.42. Painted roads, narrow cells, known hazards and infantry get no discount. The counter records occurrences in candidate A* chains before smoothing and physical checks. It does not count completed drives.
* The header checks map and mode, grid dimensions, origin and spacing. The loader also checks waypoint heights and limits. These checks do not fingerprint every cell. The offline verifier tests selection from aligned starts with mocked live collision and hazard checks, including rejection cases. A successful selection can pick another competing path to the same destination.

## Local baseline

Across 34 map and mode grids, 4,658 directed requests produced 9,676 candidates and 56,929 simulation attempts. There were 6,879 class-specific winners for 1,870 directed endpoint pairs. Of those winners, 1,859 are motorcycle, 1,792 sedan, 1,702 SUV and 1,526 truck. Results depend on the local grids and vehicle observations.

32 grids had at least one winner. Diversion had no connected road near the recorded objectives. Code Blue in Hit mode had no usable road grid. Code Blue Conquest Large produced 46 entries. The XP25 Bank Job and Backwoods variants reuse the base grids.

These results measure simulation coverage. Live traffic, world collision, destruction, actual tyre grip and player actions can invalidate a path. See `drive bank:` messages in the server log to distinguish loading a file from selecting a route.

In 63-bot private tests on Dust Bowl, Everglades and Derailed, each planner reported matching edges in candidate paths. Full end-to-end use and a reduction in stalls were not established by these tests.
