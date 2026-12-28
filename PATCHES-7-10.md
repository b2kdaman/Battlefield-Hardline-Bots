# Thugbot development plan for patches 7–10

Baseline commit `86ec7a5` on `codex/bot-navigation-and-driving`. These patches target the server bot core and the bundled local map viewer. The existing loader, network protocol, game files and live server stay unchanged. No new player data is stored.

## 7. Helicopter navigation and landing intelligence

A transport should approach a usable part of the capture zone, steady itself and release passengers only over an intact landing area. Hardline's existing deployment is a hovering parachute drop. The pilot should remain airborne.

- Search several rings around the objective over multiple updates. Score the actual deck, proximity to the capture center, incoming flight direction and travel distance. Reject water, steep slopes, holes and thin ledges. Avoid overlapping active friendly drops when there is another choice.
- Check the rotor corridor along the velocity vector as well as the intended heading. Brake lateral drift before a tower or crane. Keep existing takeoff, orbit, gunner and attack-pass behavior.
- Validate the current and projected passenger landing columns and require a stable hover. Abort a release immediately if conditions change. If an obstruction persists, avoid that location and search again. Bound retries and clear state on aircraft, objective, team or map changes.
- Exercise flat terrain, water, blocked and split-level roofs, a second aircraft, excessive drift, recovery and exhausted search. In a match compare drop requests, landings inside the radius and confirmed advances on a rooftop and a ground-level flag.

## 8. Team strategy and dynamic objectives

Build one strategic picture for each side in capture-point modes. Use stable ownership, nearby team counts and existing assignment counts. Do not supply enemy transforms to the combat system.

- Identify the most exposed owned flag and a feasible next attack. Increase defense under sustained pressure, release reserves after relief and push harder when behind. Keep the administrator's zero-defense choice, retain attackers while flags remain contested and handle teams with no owned or hostile flags.
- Use hysteresis and a planning interval to prevent momentary crowd changes from redirecting a team. Respond promptly to ownership changes. Spread assignments and limit the focus bonus as reinforcements arrive.
- Keep explicit squad orders, ongoing captures, unreachable-route penalties, vehicle missions and other game modes intact. Surface each team's current priorities in the live view.
- Test pressure, relief, loss of a flag, small and uneven rosters, tied objectives and capped reinforcement. In a match inspect assignment changes and time spent reversing direction near captures.

## 9. Bot personalities and individual skill profiles

Give bots recognizable decisions while keeping the configured difficulty and aggression authoritative.

- Derive a repeatable style and skill variation from the bot's identity. Keep it stable across respawns, independent of scheduler order and free of shared mutable profile state.
- Differentiate cautious, assault, support and mobile play through reaction time, burst pacing, movement, cover and tactical participation. Keep variation bounded at each difficulty. Never grant extra visibility, damage, health, ammunition or equipment.
- Provide a settings switch for uniform legacy behavior. Expose the active role and useful skill values per bot in the live view.
- Test reproducibility, spread across a 63-player roster, all five difficulties, edge cases and the uniform mode. In a match compare visible behavior of different styles with the same kit.

## 10. Performance at 63 bots

Reduce redundant per-frame work while preserving safety checks, response to damage and objective progress.

- Reuse the current frame's player sample for all capture points. Bound broad enemy searches during overload, stagger work and retain first-class checks for the current target. Keep pilots and drivers responsive during load shedding.
- Bound pathfinding work per tick under pressure, preserve queue progress and prevent starvation. Respect the existing load-shedding switch. Expose workload counts and navigation backlog in the live view.
- Run a repeatable synthetic 63-bot stress test. Compare equivalent decisions and operation counts against the original loops. Check fairness, pressure transitions and worst-case populations. Distinguish offline counts from measured server frame time.
- For a live comparison use the same map, bot count, difficulty and duration on both builds. Compare the existing performance log's frame times, rays and overload periods, plus the live queue and delivery outcomes. A lower workload is useful only if bots still reach objectives.

## Integration checks

Compile the x64 core and run existing decision, motion, floor, driving, infantry and saved-road tests alongside the new scenarios. Verify the live viewer with and without the new fields. Check loader exports, package the tested core and viewer on the branch and confirm that the installed server copy has not changed. In-game observations are a separate validation step.

## Implementation and offline verification

The repository package uses `out/ThugbotCore.dll` and `tools/Map3D/index.html`. All four loader exports matched the installed core. The viewer passed a scripted check with old and new snapshots. The live installation was left unchanged.

- **7** — The pilot scores 25 candidates over five scans. Release requires at least 450 ms of steady hover. The rider checks drift again before jumping. Tests covered simultaneous transports, changing drift between scans, unsafe terrain and two retries.
- **8** — Teams normally reconsider priorities every two seconds. Two matching pressure samples trigger reinforcements. Ownership changes prompt immediate reconsideration. Tests covered 1–63 bots, relief, blocked objectives and recovery.
- **9** — `BotPersonalities=1` is the default. Set `BotPersonalities=0` in the bot INI to use uniform profiles. Tests covered all five difficulties and roster changes.
- **10** — At 63 simulated players and eight flags, soldier lookups fell from 504 to 63 with identical counts. Each bot got 100 routine search slots over 600 overload ticks. All 63 simultaneous detours completed. These measurements describe simulated work and scheduling, not live frame time.

All ten x64 regression suites passed. Across 24 saved navigation grids, all 3,072 sampled road routes reached their destinations with zero invalid segments out of 6,523. The remaining grid, `xp1_nights_Hit0.v8.nav`, contained no drivable nodes. Live helicopter approaches, objective play and server timing still need match testing.
