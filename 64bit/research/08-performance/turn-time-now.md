# Turn time now: the VP 5.5 PGO pin, a late-game AI turn profile, and the next candidates (ticket 0911)

Ticket 0911 (D327: turn time as the second optimization strand, p5), impl-0911 on account A, 2026-11-29. Where a late
AI turn's time goes on the current pins, measured, so the next speedups are picked by measured share and not by the
pre-5.5 lists of epics 0562 and 0647. No DLL change. Marks: `[L]` measured here, `[C]` read in code or from a build
record, `[I]` inferred.

**In brief** (oldpc, quiet, grade A, 2026-11-29): the product's x64 DLL (release-pgo) plays a late AI turn of the VP 5.5
saves **26.5 % (huge G) and 28.2 % (Large L) faster than the 32-bit pin**, the same games; PGO alone is -13.7 % / -14.1 %,
as on 5.4.8. Of a G turn (4.16 s) the path finder is 43 %, the trade-path cache 25 %, unit AI 49 % (homeland 30, tactical
21), the turn start 46 %; the danger maps fell from 13 % (pre-5.5 H) to 3 % (the reach cache of 4807). New since the
pre-5.5 profiles: the policy choice's unit sanity values (PO2) 6.4 % of G, the missionary target search 9 % of L,
diplomacy 13 % of L. Ranked list: section 5; drafts for the MC: section 5.2.

## 1. Builds, games and method

**Builds** (the pins of deps/dll.lock and deps/i0.lock since ticket 0939, 2026-11-29; every hash checked by the job
against `perf/evidence/0911/inputs.json` on the host before the first run) `[C]`:

| Arm | What | Files |
|---|---|---|
| `pgo` | x64 pin 79e4e8100, configuration `release-pgo` with the locked profile `vp64-79e4e8100.profdata` (`8fe13cfb...`): main's shipped form | DLL `9b90c03e...` (0939's step 6), server.exe `8740c8bf...` and the x64 libraries of 0939's build_all |
| `rel` | the same pin and server, plain `release` (no profile) | DLL `2f55b11b...` (0939's step 0) |
| `x86` | 32-bit pin i0-vp55 8f588d2ea, release (clang-cl, LTO) in c5h (the 32-bit headless host, `20261116-0452-landmasses`) | DLL `92d10a26...` |

**Games** (ticket 0771's VP 5.5 saves, `tools/hi/evidence/0771/saves.tsv`; the PGO training windows of 0939):
G = `VP55-HUGE_0350-B` (Continents, Huge 128x80, 8 majors (7 alive), 21 city states, turn 350, Modern era) played
350 -> 355 (5 timed turns); L = `HI-0771-LC21B55-T200` (Communitu_79a, Large 87x59, 21 majors (20 alive), 19 city
states, turn 200, Renaissance) played 200 -> 210 (10 timed turns).

**Configuration** `[C]`: the Release-5.5 descriptor's database `d27ffe6b...` (statistics logging on, D35 pragmas) and
localization `1f40f274...`; the x64 arms read the descriptor's game folder (0764's testdata copy, 7,091 files,
digest `07f76e5a...`) as the PGO training did; the x86 arm reads a copy without the DLC folders the saves' headers do
not list (DLC_SP_Maps, VP_MODPACK_5_5, VT; `run_d10.py` GameDirs.for_save) and the 5.5 mods (CP v152, VP v17) of the
host's VP 5.5 tree (`base/vp-release/vp-Release-5.5/user/MODS`, testbed item `vp55`; 0771's form). AI logging off in
every arm (server `dll_log_flags 0`, c5h `--no-game-logging`), as a player. Server options at their defaults (no
options file: DeferAIDiplomacy 0, the build's defines on).

**Method.** One testbed job, `perf/evidence/0911/job0911.py` (submitted by `submit0911.py`), on `oldpc` (i7-6700K,
4 cores / 8 threads, RTX 2080 driver 32.0.16.1088; RTSS closed since MC #23190): `perf/tbjobs/series.py` per game,
the three arms interleaved with the order rotated each round, one process at a time, seconds per AI turn from the
hosts' own turn files (boot and load excluded), then the sampled runs (perf/sampler, CPU mode: each walked stack
weighted by the cycles its thread used since the last tick; attribution only, never timing). The job's series child
patches three things in its own process only: `hostruns.MODS` (5.4.8's CP v151 -> v152), the start turn (as
`tools/x64-dll/pgo/tbseries.py`) and the x86 arm's game folder. Statistics: `perf/tbjobs/analyze.py`. Profiles: the
sampler attaches at the host's turn line of the window's first turn and stops at the last turn's line (as 4668's
`profile_s3.py`), so the first turn after the load is left out: G samples 351-354, L 201-209.

**Inline-aware attribution** (new tool, `perf/evidence/0911/inline0911.py`) `[C]`: the release-pgo DLL inlines most AI
helpers, so families by physical frame (4668's `families.py`) miss functions such as `CvPathFinder::GetPlotsInReach`.
The tool symbolizes every DLL address of `samples.json` with `llvm-symbolizer --inlining` against the profiled DLL and
its PDB, expands each physical frame into its inline chain, and then applies 4668's family and phase rules unchanged.
The pre-5.5 H profile of 4668 (`F:/c5-64bit-work/4668/runs/h1`, release DLL `29f58e17...`) was re-read the same way,
so the two are compared like with like.

## 2. Turn times (acceptance 1)

Job `20261129-200811-231b` on `oldpc`, quiet (the runner kept it alone), 12 interleaved runs per arm and game, order
rotated per round; evidence `perf/evidence/0911/oldpc-231b/` (series.json, turnbench.json, the statscmp folders, the
ledger run records, machine.txt). Statistics by `perf/tbjobs/analyze.py`. Grade A (PERFORMANCE.md 2.6).

### 2.1 G, huge, turns 350-354 `[L, 2026-11-29 20:09:26-20:26:27 EST]`

```
Metric / tool:        seconds per AI turn (server turn-times.tsv / c5h turn-times.jsonl, boot and load excluded),
                      perf/tbjobs/series.py through perf/evidence/0911/job0911.py
Builds:               pgo = x64 79e4e8100 release-pgo DLL 9b90c03e (profile 8fe13cfb), server.exe 8740c8bf;
                      rel = the same pin's release DLL 2f55b11b, the same server; x86 = i0-vp55 8f588d2ea 92d10a26 in c5h
Game / config:        VP55-HUGE_0350-B 350->355; Release-5.5 test database d27ffe6b (statistics logging on, D35);
                      AI logging off in every arm
Series:               oldpc, 12 interleaved runs per arm, 20:09:26-20:26:27, quiet (alone)
Result:               pgo 4.159 s/turn (sd 0.019, cv 0.47 %, 4.129-4.192, 95 % CI 4.147-4.172)
                      rel 4.822 s/turn (sd 0.021, cv 0.43 %, 4.800-4.873, 95 % CI 4.809-4.835)
                      x86 5.657 s/turn (sd 0.016, cv 0.28 %, 5.633-5.682, 95 % CI 5.647-5.667)
                      pgo - x86 = -1.498 s/turn = -26.5 % (95 % CI -1.513 .. -1.483), detectable ~0.020 s
                      pgo - rel = -0.663 s/turn = -13.7 % (95 % CI -0.680 .. -0.646), detectable ~0.023 s
                      rel - x86 = -0.835 s/turn = -14.8 % (95 % CI -0.851 .. -0.819)
Per turn (s):         pgo 350 4.357, 351 4.201, 352 4.593, 353 3.661, 354 3.984
                      rel 5.037, 4.854, 5.359, 4.253, 4.606; x86 5.914, 5.705, 6.290, 4.968, 5.408
Boot + load:          x64 2.61 s (both), x86 5.89 s
Memory:               peak private x64 286 MB, x86 272 MB; peak working set x64 220 MB, x86 289 MB
Machine load:         total CPU mean 16.0 % (one of 8 logical processors busy), max 19.0 %; other busy: the job's
                      own python (12 s per run), svchost 7 s once
Correctness:          statscmp of round 1: pgo = x86 IDENTICAL (15 tables, 56,752 rows), rel = pgo IDENTICAL
```

### 2.2 L, Large, turns 200-209 `[L, 2026-11-29 20:26:29-20:45:18 EST]`

```
Game / config:        HI-0771-LC21B55-T200 200->210; builds, database and settings as 2.1
Series:               oldpc, 12 interleaved runs per arm, 20:26:29-20:45:18, quiet (alone)
Result:               pgo 2.325 s/turn (sd 0.008, cv 0.35 %, 2.318-2.346, 95 % CI 2.320-2.330)
                      rel 2.706 s/turn (sd 0.014, cv 0.52 %, 2.692-2.742, 95 % CI 2.696-2.715)
                      x86 3.236 s/turn (sd 0.012, cv 0.36 %, 3.222-3.265, 95 % CI 3.229-3.244)
                      pgo - x86 = -0.911 s/turn = -28.2 % (95 % CI -0.920 .. -0.902), detectable ~0.011 s
                      pgo - rel = -0.381 s/turn = -14.1 % (95 % CI -0.391 .. -0.371), detectable ~0.013 s
                      rel - x86 = -0.531 s/turn = -16.4 % (95 % CI -0.542 .. -0.519)
Per turn (s):         pgo 200 2.366, 201 2.005, 202 2.073, 203 2.723, 204 2.243, 205 2.738, 206 2.368, 207 2.223,
                      208 2.233, 209 2.277 (x86: 3.234 ... 3.166, the same shape)
Boot + load:          x64 2.43 s, x86 5.72 s
Memory:               peak private x64 243 MB, x86 230 MB; peak working set x64 184 MB, x86 246 MB
Machine load:         total CPU mean 16.1 %, max 22.8 %; other busy: the job's own python (9-13 s per run),
                      Defender (MsMpEng 5-7 s) in 6 runs, svchost 10 s once
Correctness:          statscmp of round 1: pgo = x86 IDENTICAL (16 tables, 64,684 rows), rel = pgo IDENTICAL
```

### 2.3 Reading `[L for the numbers; I for the reading]`

- **The product's x64 DLL plays a late AI turn 26-28 % faster than the 32-bit pin** on both 5.5 games, and the same
  game (statscmp identical over every table of both windows).
- **PGO on 5.5 gives the same gain as on 5.4.8**: -13.7 % (G) and -14.1 % (L) here against -13.3 % (H) and -15.0 % (M)
  in 4801's grade A series on 5.4.8 (speedup-p1-pgo.md section 7). The 5.5 move, deferred AI diplomacy and the render
  events did not change what the profile buys.
- **Absolute level:** a G turn costs 4.16 s on oldpc. The pre-5.5 H window (Huge Continental Drift 300-305, a different
  map and turn) cost 14.02 s with PGO on the same machine (4801); 0771's G (Continents, 8 majors, turn 350) is another
  game than 0438's H, so the two levels say nothing about 5.5 and are not compared `[I]`.
- The two row counts equal 0939's identity windows (56,752 and 64,684), so the job played the same games as the PGO
  training and identity runs.

Every turn moves by about the same share in both comparisons (a broad gain, as 4801 found on 5.4.8). The x86 arm runs
in c5h, which counts every engine call through a critical section and a string map (PERFORMANCE.md section 4: about
0.2-0.6 us per call, 3 % of a huge turn on the old pin), so `pgo - x86` slightly overstates the x64 gain over the real
EXE's 32-bit DLL; the engine-call counts were not taken here.

## 3. Where a late AI turn's time goes (acceptance 2)

**The sampled runs** `[L, oldpc, 2026-11-29]`: after the timed rounds of job `20261129-200811-231b` (still alone on the
host): G-pgo three runs (20:45-20:46, 4,210 / 4,196 / 4,239 stack walks over turns 351-354), L-pgo two (20:46-20:47,
5,351 / 5,378 walks over 201-209), G-x86 and L-x86 one each (1,855 and 2,392 walks; c5h under WOW64, where a stack walk
costs about 80 % of the wall time, so these two are coarse); then job `20261129-205255-3387` (20:53-20:57, not quiet,
attribution only): G-rel three runs (5,381 / 5,228 / 5,280), L-rel two (7,054 / 7,686). 10 ms tick, CPU mode. The x64
target is slowed by the sampler's walks by about 15 %. One thread holds 98.8-100 % of the cycles in every run. Every
share is of the window's sampled cycles; seconds are a share times the arm's grade A s/turn (section 2), an
attribution, not a measurement of the function's own time. Evidence `perf/evidence/0911/oldpc-231b/profile/`,
`oldpc-3387/profile/` (report.txt, window.json), `perf/evidence/0911/inline/` (top.txt per group, families JSON,
`table.md`, `breakdowns.txt`); raw `samples.json` and `folded.txt` under `C:/c5-64bit-work/0911/` (not committed).

### 3.1 Families, inline-aware (`inline0911.py`; a stack counts once per family; families overlap)

| Family | G pgo % | G pgo s | G rel % | G x86 % | L pgo % | L pgo s | L rel % | L x86 % | pre-5.5 H rel % |
|---|---|---|---|---|---|---|---|---|---|
| unit AI (`AI_unitUpdate`) | 49.3 | 2.05 | 48.7 | 46.0 | 54.7 | 1.27 | 53.8 | 49.0 | 44.3 |
| - homeland AI | 30.2 | 1.26 | 29.8 | 28.1 | 27.4 | 0.64 | 27.9 | 25.6 | 26.0 |
| - tactical AI | 21.4 | 0.89 | 20.8 | 20.5 | 29.7 | 0.69 | 28.2 | 28.3 | 29.2 |
| - - dominance zones | 18.2 | 0.76 | 18.2 | 17.5 | 26.2 | 0.61 | 24.3 | 22.2 | 17.8 |
| - - unit-assignment search | 7.6 | 0.32 | 7.3 | 7.1 | 14.6 | 0.34 | 14.0 | 11.8 | 7.1 |
| - operations | 7.9 | 0.33 | 7.7 | 7.8 | 7.1 | 0.17 | 7.1 | 6.3 | 6.4 |
| **path search** (`FindPathWithCurrentConfiguration`) | **43.0** | 1.79 | 42.8 | 39.2 | **34.7** | 0.81 | 33.3 | 33.0 | 53.3 |
| - single-unit paths (`GetPath`) | 11.1 | 0.46 | 11.2 | 9.2 | 17.4 | 0.40 | 17.3 | 15.4 | 10.3 |
| - reachable sets (`GetPlotsInReach`) | 13.5 | 0.56 | 13.7 | 14.5 | 12.8 | 0.30 | 11.9 | 14.4 | 24.9 |
| - multi-destination (`GetMultiplePaths`) | 24.2 | 1.01 | 23.2 | 20.4 | 8.0 | 0.19 | 6.8 | 6.0 | 24.8 |
| **trade-path cache** (`UpdateTradePathCache`) | **25.2** | 1.05 | 25.0 | 22.8 | 10.4 | 0.24 | 9.9 | 9.9 | 27.2 |
| danger maps (`CvDangerPlots`) | 3.0 | 0.12 | 2.9 | 3.3 | 5.5 | 0.13 | 5.2 | 6.7 | **13.0** |
| - enemy units' reach | 1.4 | 0.06 | 1.2 | 1.9 | 2.1 | 0.05 | 2.1 | 4.4 | 10.2 |
| trade connection values | 4.1 | 0.17 | 4.2 | 3.5 | 3.5 | 0.08 | 3.2 | 2.9 | 8.2 |
| tactical analysis map | 6.6 | 0.27 | 6.0 | 5.4 | **11.0** | 0.26 | 10.3 | 9.7 | 7.3 |
| religion AI | 6.8 | 0.28 | 6.7 | 6.3 | 10.1 | 0.23 | 10.2 | 8.9 | 4.9 |
| diplomacy AI | 4.2 | 0.17 | 4.2 | 4.1 | **13.0** | 0.30 | 14.0 | 15.1 | 9.3 |
| settle-plot search | **5.2** | 0.22 | 4.9 | 4.8 | 3.5 | 0.08 | 3.7 | 3.4 | 1.9 |
| builder AI | **9.5** | 0.40 | 9.5 | 8.6 | 4.2 | 0.10 | 4.6 | 4.8 | 4.2 |
| city production AI | **9.0** | 0.37 | 8.7 | 8.7 | 3.3 | 0.08 | 4.0 | 4.0 | 3.7 |
| economic AI | 5.9 | 0.25 | 6.6 | 6.3 | 9.5 | 0.22 | 9.7 | 8.8 | 4.8 |
| military AI | 6.3 | 0.26 | 6.3 | 4.8 | 4.1 | 0.10 | 4.3 | 4.4 | 6.2 |
| policy / tech AI | **6.4** | 0.27 | 6.3 | 6.2 | 0.1 | 0.00 | 0.1 | 0.1 | 1.0 |
| city governor | 3.5 | 0.15 | 3.6 | 4.1 | 2.6 | 0.06 | 2.5 | 3.0 | 3.0 |
| statistics log (`SqliteLogger`) | 0.9 | 0.04 | 0.7 | 0.5 | 1.2 | 0.03 | 1.1 | 0.4 | 0.7 |
| game database | 1.0 | 0.04 | 0.7 | 0.0 | 1.5 | 0.03 | 1.2 | 0.0 | 0.7 |
| walks | 12,645 | | 15,889 | 1,855 | 10,729 | | 14,740 | 2,392 | 21,011 |

The full table (every family of 4668's list) is `perf/evidence/0911/inline/table.md`. PGO moves no family by more than
about 1 point against rel (the gain is broad, as 4801 found): the pgo and rel columns agree within the sampling noise,
which is what makes the pre-5.5 rel column a fair comparison. The x86 shares agree with x64 within a few points; its
"host" phase is 5-6 % (c5h's own frames: engine-call counting, file-attribute queries) against 0.6-0.8 % for the server.

**Phases** (exclusive, sum 100 %): G pgo unit moves 49.4 %, player turn start 46.3 %, game turn 3.7 %, the server's
own frames 0.6 %; L pgo 55.0 / 41.9 / 2.4 / 0.8 %. The server's own work outside the DLL is under 1 % of a headless
turn. The EXE side between turns is not in a headless profile: section 4.3.

**Self (by physical leaf frame, 4668's `families.py`):** heap allocation and free 3.4 % (G) / 5.5 % (L); the A* core
12.6-17.7 % and its callbacks 18.7-21.8 % (PGO inlines the callbacks into the A* loop, as in 4801); waits 1.0-2.0 %;
file I/O 0.2-0.8 %; the leaf is inside the DLL for 84-90 % of the cycles. Inline-aware self leaders (`top.txt`):
`CvAStar::SiftDownOpenNode` 4.1 % (G), `CvFixedBitfield<64>::GetBit` 3.6 % (G), `PrNodeIsBetter` 2.7 % (G),
`CvEnumMap<PlayerTypes,CvPlayerAI>::checkValidAccess` 1.5 % (G) / 3.0 % (L): the `ASSERT` of every `GET_PLAYER`, compiled
into release by `VPRELEASE_ERRORMSG` (`CvEnumMap.h`:190-196, `CvAssert.h`:41-58, `tools/x64-dll/build.py`:104 [C]);
part of that share is the load of the map's data pointer, which an assert-free build would still do `[I]`.

### 3.2 Inside the two halves of the turn (inline-aware, % of all cycles; `breakdowns.txt`)

| Where | G pgo | L pgo | pre-5.5 H rel |
|---|---|---|---|
| turn start `doTurnPostDiplomacy` > `CvCity::doTurn` | 9.6 | 5.1 | 6.2 |
| > `CvEconomicAI::DoTurn` (of it `LogBuildingYields` 2.3 / 1.4, statistics only) | 5.8 | 8.6 | 4.7 |
| > `CvMilitaryAI::DoTurn` (`UpdateAttackTargets` 4.5 / 2.4) | 5.5 | 3.8 | 6.2 |
| > `CvMinorCivAI::DoTurn` (`TestChangeProtectionFromMajor` > `CanMajorProtect` > `CanCreateTradeRoute` 5.1 / 0.4) | 7.0 | 2.1 | 4.4 |
| > `CvPlayerTrade::DoTurn` | 3.0 | 3.2 | 7.6 |
| > culture: `changeJONSCultureTimes100` > `CheckPolicy` > policy choice | 3.1 | 0.2 | 1.8 |
| > `CvReligionAI::DoTurn` | 2.9 | 0.6 | 1.8 |
| > `UpdateDangerPlots` | 1.1 | 1.9 | 3.4 |
| unit moves: homeland `AssignHomelandMoves` | 21.8 | 23.6 | 22.9 |
| > explorers (`GetBestExploreTarget` 4.1 / 3.4) | 5.2 | 6.5 | 2.1 |
| > trade units | 4.1 | 3.4 | 5.8 |
| > workers | 3.6 | 1.4 | 6.8 |
| > missionaries (`ChooseMissionaryTargetCity` > `GeneratePath` 0.2 / 8.9) | 0.2 | **9.1** | 0.0 |
| > inquisitors | 3.7 | 0.4 | 0.6 |
| homeland `PlanImprovements` (builder AI) | 8.2 | 3.6 | 2.9 |
| tactical `ProcessDominanceZones` | 18.2 | 26.2 | 17.8 |
| > `AssignGlobalHighPrioMoves` | 7.3 | 7.4 | 6.3 |
| > reinforcement / counterattack / flanks / mid-prio | 6.5 | 15.2 | 10.3 |
| tactical analysis map refresh (`CalculateMilitaryStrengths` 2.3 / 7.8) | 4.1 | 10.0 | 5.6 |

**Who asks for trade paths** (callers of `HavePotentialTradePath`, which runs the cache rebuild): trade-route distance
values 4.1 / 3.5 (pre-5.5 8.2); `CanCreateTradeRoute` > `IsValidTradeRoutePath` 7.6 / 1.4 (6.4), of which the city-state
protection test above is most on G; religion's `IsCityConnectedToCity` (pressure, trade-route pressure, spread) 11.6 / 5.1
(10.7). Inside the rebuild, `GetMultiplePaths`' A* is 16.1 / 4.7 (15.6) and `AddTradePathToCache`'s
`IsInEnemyDominatedZone` 2.6 / 2.8 (3.1).

**The policy choice** (G only in this window) `[L share, C code]`: `CvPolicyAI::ChooseNextPolicy` > `WeighBranch` >
`WeighPolicy` > `WeightPolicyAttributes` > `CvUnitProductionAI::CheckUnitBuildSanity` > `CvPlayer::GetBestSettlePlot`
is 4.5 % of G; the policy AI 6.4 % in all. `WeightPolicyAttributes` (`CvPolicyAI.cpp`:3751-3830 at 79e4e8100) calls
`CheckUnitBuildSanity(eUnit, ...)` from the capital for every unit class the player can build, for every policy it
weighs (`:3798`), and uses the value only when that policy makes the class faith-purchasable or is the unit's own
policy; for the settler the sanity check runs a whole-map settle-plot search (`CvUnitProductionAI.cpp`:1101). The value
depends on the player and the unit only, so it is the same for every policy of one decision: the review's row PO2
("unit sanity values once per policy choice", their 6,439 -> 366 calls per decision). It runs only on turns where a
player chooses a policy (bursty); the window's three runs are the same game, so the share is this window's mean.

## 4. What changed since the pre-5.5 profiles

Against 4668's H profile (pre-5.5, Huge Continental Drift 300-305, x64 pin 04b1211b8 release, statistics on; re-read
here inline-aware, which reproduces 4668's physical-frame table within 0.3 points for all 25 families the two define
alike; the release build of that pin inlined less) and speedup-p0-shares.md
(4802) `[L for the shares; I for the reading; G and H are different games, so a family's move can come from the game]`:

- **The danger maps: 13.0 % -> 3.0 % (G) / 5.5 % (L)**, the enemy units' reach 10.2 -> 1.4 / 2.1 %; the reachable sets
  24.9 -> 13.5 / 12.8 %, mostly `TacticalAIHelpers::GetAllPlotsInReachThisTurn` (11.4 -> 2.5 / 3.4 %). This is the
  danger package of 4807 (`VP64_SPEED_DANGER`, the enemy-reach cache), in the pins since 0.1b; the largest pre-5.5 item
  is gone.
- **The trade-path cache is still the largest single family on the huge map**: 27.2 -> 25.2 % (G), and 10.4 % on L
  (fewer cities and routes). Its callers are the same three (route distance values, route validity, religion's
  connections). The trade package (4808) is not in the pins (section 5).
- **Path search** 53.3 -> 43.0 % (G) / 34.7 % (L): the danger reach part went with 4807; single-unit paths are the same
  share (10.3 -> 11.1 %; 17.4 % on L).
- **New or larger on 5.5's games:** the policy choice's settle-plot searches (PO2, 0.6 -> 4.5 % G; the policy AI 1.0 ->
  6.4 %); builder AI 4.2 -> 9.5 % (G); city production AI 3.7 -> 9.0 % (G; 3.0 points of it is the same policy path,
  reached from `doCheckProduction`); city-state protection's trade-route test 3.5 -> 5.1 % (G); explorers'
  `GetBestExploreTarget` 1.5 -> 4.1 % (G); on L the missionary target choice 9.1 % (a single-unit path per candidate
  city) and diplomacy 13.0 % (`DoContactMajorCivs` 3.6, a war declaration 1.9, `DoUpdateGlobalPolitics` 2.2,
  `DoUpdateWarStates` 1.6). Which of these come with VP 5.5's code and which with the saves (5.5's G has 8 majors and a
  Modern era with policies still being picked; L 21 majors in the Renaissance with religions spreading) is not separated
  here `[I]`.
- **Unchanged:** unit AI 44-55 %, homeland 26-30 %, the A* core's self share, heap 3.3-6.4 % of cycles, statistics
  logging 2.4-2.8 % (all its stacks: `SqliteLogger`, `LogBuildingYields`, `LogGameState`).
- **Against 4802's verdicts:** HL9's base (`ScorePlotBuild`) passed the floor then and its family is larger now (builder
  AI 4.2 -> 9.5 % on G); DG8 failed then and the whole danger family is now 3 %; PO2 was not measured by 4802 (P12 was
  left out of epic 0562 by the gate) and now passes the 0.3 % floor on G about fifteen times over. A5 was not re-read.

### 4.1 The player's turn is a little lighter than measured

The Release-5.5 test database has `SQLITE_LOGGING` 1 (the D35 statistics settings every test carries); VP 5.5 ships
it 0 (`(1) Community Patch/Database Changes/NewCustomModOptions.xml`:54 [C]). The statistics stacks are 2.4-2.8 % of the
sampled cycles, so a player's headless-equivalent turn is about 2.5 % shorter than section 2's numbers `[I]`.

### 4.2 The x86 arm and the real EXE

c5h adds its engine-call accounting (5-6 % "host" phase in the x86 profiles, against under 1 % in the server), so the
26-28 % lead of the x64 pin over the 32-bit pin in c5h is a few points larger than against the 32-bit DLL in the real
EXE `[I, PERFORMANCE.md section 4]`.

### 4.3 The EXE side between turns (not measured here)

A headless profile has no EXE. The last measurements of the client's share are pre-5.5: with a human seat and options
2-4 the EXE waits between AI Updates for about 1.05 s per M turn and 2.08 s per H turn (ticket 5030,
`turn-time-study.md` "The frame between two AI Updates"), against a headless M turn of 1.42 s; the client M turn with
options 2+3+4 was 4.63 s (0563). On a 5.5 save the same split needs a headed product-path job (a `game-instance@` place;
this ticket held headless and quiet places only).

## 5. Ranked next candidates (acceptance 3)

Ranked by expected seconds off a late AI turn of the product (release-pgo, oldpc), headless. The expected saving is
`[I]`: the family's measured share here times the fraction the item removed where it was measured before (named), or
the item's own estimate scaled by the share's change. Value floor as epic 0504: 0.3 % of a G or L turn (G 0.012 s,
L 0.007 s). "Where" names the list that holds the item: epic 0562 (its packages from `speedup-epic-proposal.md`, with
5039's additions), epic 0647 (the third list, tickets 5030-5044), or new.

| Rank | Candidate | Share now (G / L) | Expected saving (G / L) | Basis | Where |
|---|---|---|---|---|---|
| 1 | **Trade package**: trade-path answers reused while their plots are unchanged, plus the narrower signature and TR7/TR8 (TR3, TR4, TR7, TR8; `VP64_SPEED_TRADE`, fork `perf/speed-trade` 42ca322ec on the 5.4.8 pin) | trade-path family 25.2 / 10.4 % | **-9 % / -3.5 %** (0.37 / 0.08 s) | 4808: -9.87 % per H turn (PGO arms -10.32 %) where the family was 27 %, grade B, identical games (`speedup-trade.md` 4.5) | 0562 (4808's product code, handed to 0562 by 0504's close); needs the rebase onto 79e4e8100 and a grade A series |
| 2 | **Path finder, quick and kept values** (P5: PF2, PF3, PF4, PF8, PF9, PF11-PF15, TR5, MI7, MI9, MI10; P6: PF1's six parts, PF6) | path search 43.0 / 34.7 % | -4 to -8 % / -3 to -6 % (0.17-0.33 / 0.07-0.14 s) | proposal P5 3-5 % and P6 2.5-6 % of H (not additive) when path search was 53 %, scaled by 0.8 | 0562 (P5, P6) |
| 3 | **PO2: unit sanity values once per policy choice** (and PO1) | policy AI 6.4 / 0.1 %; of it the sanity check's settle searches 4.5 % | -4 to -6 % / ~0 (0.17-0.25 s on G; bursty, on turns where a policy is chosen) | the review's 6,439 -> 366 calls per decision (-94 %); the value depends on player and unit only (section 3.2) | proposal P12 (PO2), not among 0562's kept packages: draft D1 |
| 4 | **Tactical analysis map** (P4: TA4 unit-major strength pass, TA5, TA6, TA7) | 6.6 / 11.0 % (`CalculateMilitaryStrengths` 2.3 / 7.8 %) | -1.5 to -2.5 % / -5 to -6 % (0.06-0.10 / 0.12-0.14 s) | TA4: their pass 2.9x faster (two thirds of `CalculateMilitaryStrengths`) plus TA5-TA7's 1-2 points | 0562 (P4) |
| 5 | **Missionary target choice** (`CvReligionAI::ChooseMissionaryTargetCity` computes a single-unit path per candidate city) | 0.2 / 9.1 % | ~0 / up to -5 to -8 % (0.12-0.19 s on L) | the paths are 8.9 of its 9.1 % on L; a bound that skips paths for candidates that cannot win (exactness to be shown) | new: draft D2 |
| 6 | **Builder AI** (P7: HL1, HL3, HL4, HL7, HL8; HL9's pool decided after a re-profile) | 9.5 / 4.2 % | -2 to -4 % / -1 to -2 % (0.08-0.17 / 0.02-0.05 s) | proposal P7 1.5-2.4 % of H when the family was 4.2 %; scaled | 0562 (P7) |
| 7 | **Asserts compiled into release** (`VPRELEASE_ERRORMSG`; `checkValidAccess` of every `GET_PLAYER` is 1.5 / 3.0 % self) | asserts everywhere; one site 1.5-3 % | **measured 2026-11-30 (0966): -3.53 % G, -4.75 % L** a late turn, identity G/L/S `[L]` (was 'unknown, 1-4 % [I]') | turning them off loses players' assert boxes and reports and the statistics logger's error reports (`turn-time-0966.md`); the owner's call | 0504's P1 (closed): draft D3, measurement only |
| 8 | **Explorer target search** (`CvHomelandAI::GetBestExploreTarget` > `GetPlotsInReach` per explorer) | 4.1 / 3.4 % | -1 to -2 % (0.04-0.08 / 0.02-0.05 s) | late-game explorers still search; a cap or a cached reach is not in any list | new: inside draft D2 |
| 9 | **Allocator** (mimalloc, trial two of 5037) | heap self 3.4 / 5.5 % | up to -1 to -2 % `[I]` | the Segment Heap was +2.7 % (no-go, `server-allocator.md` 5); mimalloc not tried | 0647 (5037, VX5): trial two waits for the MC's word |
| 10 | **Diplomacy AI on a 21-major map** (`DoContactMajorCivs` 3.6, `DoUpdateGlobalPolitics` 2.2, a war declaration 1.9, `DoUpdateWarStates` 1.6 % of L) | 4.2 / 13.0 % | unknown; the families are per pair of majors (21 x 20) | no list row covers them (DI3, DI4 are small); and the extra DeferAIDiplomacy's own turn-time effect is unmeasured | new: draft D4, measurement first |
| 11 | **Danger maps** (P10's DG3, DG4; P13's DG1, DG2) | 3.0 / 5.5 % | under 1 % | the reach cache (4807) took the large part (13 -> 3 %) | 0562 (P10, P13): lower than the proposal assumed |
| - | **The EXE side between AI Updates** (5031: a light frame after an AI Update, EX2) | not in a headless turn | pre-5.5: 1.05 s of waiting per M turn with a human seat, 0.48 s of it frame-bound (5030) | client only; larger than any DLL item per M turn, if it holds on 5.5 | 0647 (5031, ready): draft D5 re-measures the split on a 5.5 save first |

Not candidates: the statistics logging stacks (2.4-2.8 %) run only with `SQLITE_LOGGING` 1, which players do not have
(section 4.1); the city-state protection test's trade-route check (5.1 % of G) is a trigger of the trade-path cache and
already tests the cheap conditions first (`CvMinorCivAI.cpp`:12410-12528 [C]), so rank 1 covers it; the server's own
work is under 1 %.

### 5.2 Ticket drafts for the MC (none filed by the worker)

- **D1 (addition to epic 0562, like 5039): PO2 and PO1, the policy choice's per-decision values.** At 79e4e8100,
  `CvPolicyAI::WeightPolicyAttributes` (`CvPolicyAI.cpp`:3751-3830) calls `CheckUnitBuildSanity(eUnit, false, 10, true,
  true)` from the capital for every buildable unit class of every policy weighed, and reads it only for faith-purchase
  classes and the unit's own policy; the settler's check runs `GetBestSettlePlot(NULL)`. Measured here 4.5 % of a G
  window (6.4 % with the rest of the policy AI). Work: compute it lazily, only when one of the two readers needs it, and
  once per (player, unit) per decision; show `CheckUnitBuildSanity` has no side effect on the path taken (or keep a
  verify define); the 0504 rules (define off byte-identical, identity G/L/S and D24, grade A on oldpc with a window that
  picks policies). Priority as 0562.
- **D2 (new, measure first): homeland target searches on 5.5.** `ChooseMissionaryTargetCity` (9.1 % of L, a path per
  candidate city) and `GetBestExploreTarget` (3.4-4.1 %): count calls and candidates per turn, find an exact bound
  (score first, path only while the path can still change the winner), prototype behind a define with identity; value
  floor 0.3 %.
- **D3 (new, measurement only): the cost of the asserts compiled into release.** A release-pgo DLL of 79e4e8100
  without `VPRELEASE_ERRORMSG` (its own profile or the pin's with the unmatched count read), identity G/L/S, a grade A
  series against the pin's release-pgo on oldpc G and L. Turning asserts off changes the error reports players and
  upstream get: the measurement informs the MC and the owner; it decides nothing.
- **D4 (new, measure first): diplomacy AI on many majors.** L's 13 % by function and by pair count; whether
  `DoUpdateGlobalPolitics` and `DoContactMajorCivs` recompute per-pair values that do not change within a turn; and the
  extra DeferAIDiplomacy's effect on a headless AI turn (job0911 with an options file: hostruns writes none today).
- **D5 (new, before 5031): the AI phase's client side on VP 5.5.** 5030's method (human seat, per-Update frame trace) on
  a 5.5 save (G or the HI large scene) with the beta 6 options, headed on oldpc; it tells whether 5031's light frame is
  still worth more per turn than ranks 1-4.
- Tooling follow-up (not a speedup): `tools/testbed/jobs/hostruns.py` hard-codes 5.4.8's mod versions (CP v151); a 5.5
  x86 run needs v152. job0911.py patches it in its own process; a `--mods-version` option or reading the save's header
  (as `run_d10.py` does) would let every testbed series run 5.5.

## 6. Commands (for the runbook; runbook.md is not in this ticket's touches: for the MC to add, section 5)

```
### 5.x I want seconds per AI turn and a sampled profile on the VP 5.5 pins, headless, on oldpc (0911, 2026-11-29, [L])
python -I -X utf8 perf/evidence/0911/inputs0911.py write      # after a pin move: edit SRC/EXPECT first; checks the hashes, writes inputs.json
git commit ...                                                 # the job runs HEAD
python -I -X utf8 perf/evidence/0911/submit0911.py --host oldpc --name "<t> smoke" -- --smoke        # functional, ~3 min; uploads ~164 MB the first time
python -I -X utf8 perf/evidence/0911/submit0911.py --host oldpc --name "<t> series" --quiet --expect-min 50 -- \
    --runs 12 [--games G,L] [--profiles G-pgo-1,G-rel-1,L-x86-1,...]                                  # arms pgo, rel, x86; ~45 min with 12 runs
python -I -X utf8 tools/testbed/tb.py --host oldpc fetch <job> --out C:/c5-64bit-work/<t>/oldpc-<job>
python -I -X utf8 perf/tbjobs/analyze.py C:/c5-64bit-work/<t>/oldpc-<job>/out/G --ref x86          # and --ref rel; L likewise
python -I -X utf8 perf/evidence/0911/inline0911.py --out C:/c5-64bit-work/<t>/inline --json <f> \
    G-pgo=<out>/profile/G-pgo-1,<out>/profile/G-pgo-2 G-x86=<out>/profile/G-x86-1 ...                # workstation: llvm-symbolizer + PDBs; 2-10 min
python -I -X utf8 perf/evidence/0437/4668/families.py <out>/profile/G-pgo-1 ...                     # physical-frame self table (heap, waits)
```
TRAPS [L, 2026-11-29]: hostruns.py hard-codes 5.4.8's mod versions (CP v151); a 5.5 x86 run needs v152 (job0911's child
patches `hostruns.MODS`). Sampling c5h (WOW64) costs about 80 % of the wall time in stack walks (x64: 15 %): its x86
profile has few walks per turn and its sampled turns are not times. Families by physical frame miss inlined helpers in
the release-pgo DLL: use inline0911.py for inclusive shares.

## 7. Not verified

- Every expected saving in section 5 is `[I]`: scaled from another pin's measurement or the proposal's estimate, not
  measured on 79e4e8100.
- The policy-choice share (PO2) is from one window of one game (three sampled runs of the same turns); how often a late
  game picks policies, and so its mean over a long game, is not measured.
- Profiles: x86 from one run per game and coarse (WOW64 walks); rel from a non-quiet job (attribution only); a profile
  of the client (the EXE and the proxy) on 5.5: not taken (section 4.3).
- G and the pre-5.5 H are different games: which share moves come from VP 5.5's code and which from the saves is not
  separated (section 4).
- The x86 arm's engine-call overhead in c5h was not counted (`series.py --count-arm` was not used).
- The player's statistics-off turn (section 4.1) is inferred from the profile, not timed.
- Memory per turn over a long window (D151) was not measured; the peaks are in section 2.
