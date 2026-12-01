# Ticket 0965: the homeland target searches on VP 5.5 (missionary targets, explorer targets)

Ticket 0965 (2026-11-30, impl-0965, account A), from 0911's draft D2 (`turn-time-now.md` section 5.2): 0911's profile
put `CvReligionAI::ChooseMissionaryTargetCity` at 9.1 % of the Large window L (8.9 of it in `CvUnit::GeneratePath`) and
`CvHomelandAI::GetBestExploreTarget` at 4.1 % (G) / 3.4 % (L). Measure first: calls and candidates per turn, an exact
bound, a prototype behind a define with identity G/L/S, a grade A series on oldpc; value floor 0.3 % of a turn. Marks:
`[C]` read in code at the pin, `[L]` measured in a run, `[I]` inferred. Pin: x64 `79e4e8100`
(x64-vp55-defer-render-events, `deps/dll.lock`); line numbers are of that commit.

**In brief** (2026-11-30): on L (Large, 21 majors, turn 200) the missionary target choice is 8.7 % of a turn and 92 %
of that is failed path searches (5.5 per call), each closing the unit's whole reachable region again for the same
unreachable top candidates; on G it costs nothing. The prototype `VP64_SPEED_MISSIONARY` (fork `perf/speed-homeland-0965`
`c0b772a8d`) skips a later candidate whose plot and six neighbours no failed search of the call closed: G, L and S
IDENTICAL, 1,151 skips verified with 0 differences, both negative controls caught, define-off IDENTICAL-EXCEPT-BUILD-ID;
expected about -7 % of an L turn `[I]`, the grade A series is a follow-up (section 7). The explorer target search (4.0 %
G, 2.9 % L) has no exact bound with value (section 4.2).

## 1. What the two searches do `[C]`

**`CvReligionAI::ChooseMissionaryTargetCity`** (`CvReligionClasses.cpp`:6640-6704), called once per missionary per
turn by `CvHomelandAI::ExecuteMissionaryMoves` (`CvHomelandAI.cpp`:5418-5488) and by `CvUnit::CanAutomate` for a human's
automated missionary (`CvUnit.cpp`:5887):

1. scores every city of every living player (only the player's own cities when the religion it spreads is not its
   own), skipping a city whose plot's danger exceeds a quarter of the unit's hit points, a razing city, a city another
   missionary has taken this turn (`vBurnedTargets`), a city further than 37 by `GetCityDistancePathLength`, and a city
   the unit cannot spread to; `ScoreCityForMissionary` (:12000-12157, no path) > 0 makes it a candidate;
2. sorts the candidates by score, best first (`stable_sort` ascending, then `reverse`: equal scores in reverse order of
   the city loop);
3. calls `pUnit->GeneratePath(city plot, NO_ENEMY_TERRITORY | APPROX_TARGET_RING1 | ABORT_IF_NEW_ENEMY_REVEALED,
   INT_MAX turns, &turns)` on the candidates in that order and returns the **first one with a path**.

So the draft's bound ("score first, a path only while it can still change the winner") is already the code: no path is
computed for a candidate scored below the first reachable one. What a call costs is its paths: every candidate before
the winner whose search fails (an unbounded search with no path ends only when everything the unit can reach has been
closed), and the winner's own search. `GeneratePath` (`CvUnit.cpp`:31798-31830) answers without a search when the unit
holds a cached path to that plot with those flags in this turn slice (`HaveCachedPathTo`); a failed search clears the
unit's cached path (`ComputePath`, :30536-30558), a found one is cached and then reused by `ExecuteMoveToTarget` (the
same flags, "same flags as in ChooseMissionaryTargetCity!", :5455).

**`CvHomelandAI::GetBestExploreTarget(pUnit, iMaxTurns, plots)`** (`CvHomelandAI.cpp`:267-476): one
`GetPlotsInReach(unit plot, NO_ENEMY_TERRITORY | MAXIMIZE_EXPLORE, iMaxTurns)` (the A* without a destination, every
closed node within the turn limit that the unit could end its turn on), then a score per reachable plot and a
`stable_sort`. Its caller `ExecuteExplorerMoves` (:2854-3060) asks with 3 turns first (step 1, a high-value target
nearby) and, when the unit has not moved by step 5, with 5, then 12, then 23 turns while the answer is NULL; a land unit
that is neither recon nor gains XP from scouting gets NULL at once for more than 5 turns.

## 2. Method

- **Counting DLL** `[C]`: scratch fork branch `count-0965` (`79e4e8100` + `4ec6555f0`, local to
  `C:/c5-64bit-work/0965/fork`, never pushed or merged): behind `VP64_COUNT_0965` (`VP64Count0965.h`), one CSV row per
  call of `ChooseMissionaryTargetCity` (cities looped, candidates with a score, `GeneratePath` calls, failures, calls
  answered without a search, the winner's rank, QPC time of the call, of the failed and of the found searches, the
  nodes each search closed) and of `GetBestExploreTarget` (domain, `iMaxTurns`, early NULL, reachable plots, closed
  nodes, result, time of the call and of its `GetPlotsInReach`), and one row per game turn (time between two turn
  starts, `CvGame::doTurn`). Built `fast` (D107: functional work) with the pin's four marker defines and
  `VP64_COUNT_0965` by `perf/speedkit/kitbuild.py` (`perf/evidence/0965/scripts/kb.sh`): DLL `6a880c60...`. Its times are
  attributions inside a fast build, not timings (COMMON 23).
- **Runs** on `oldpc` through the testbed (`perf/evidence/0965/job0965.py --mode count`, submitted by `tb0965.py`):
  G (`VP55-HUGE_0350-B` 350 -> 355) and L (`HI-0771-LC21B55-T200` 200 -> 210), the saves, test database (`d27ffe6b...`),
  localization and game folder of 0911 (`turn-time-now.md` section 1), AI logging off, hostruns' server command; each
  game also played by the pin's release DLL `2f55b11b...` (server `8740c8bf...`, 0939's build) and the two `stats.db`
  compared (statscmp over every table).

## 3. Counts `[L, oldpc, job 20261130-034236-8af3, 2026-11-30 03:47-03:49 EST]`

The counting DLL plays the pin's games: G 15 tables, 56,752 rows IDENTICAL; L 16 tables, 64,684 rows IDENTICAL (the
row counts of 0939's identity windows). Evidence `perf/evidence/0965/oldpc-8af3/` (the CSVs, `count-G.txt`,
`count-L.txt` by `perf/evidence/0965/count0965.py`). Turns with a whole row: G 351-354, L 201-209. Shares are of the
counting DLL's turn time (fast build, counters on: G 7.0 s, L 3.7 s per turn here).

**Missionary target choice:**

| | G | L |
|---|---|---|
| calls per turn | 4.8 (19) | 26.2 (236) |
| cities looped / candidates with a score, per call | 113 / 10.7 | 83 / 26.8 |
| `GeneratePath` per call / of them failed / answered from the cache | 1.00 / 0 / 0 | 6.29 / **5.48** / 0 |
| share of the turn: the call / its failed searches / the winner's search | 0.20 / 0 / 0.19 % | **8.71 / 8.02** / 0.62 % |
| nodes closed per failed search / per winner's search | - / 1,434 | 1,018 / 515 |
| calls without a target (no candidate at all) | 0 | 45 (19) |

- **On L the cost is the failed searches**: 1,293 failed searches in 236 calls, 92 % of the call's time. Failures per
  call: none 72 calls, one 25, six or seven 85, nine or more 54. They come from five of the 21 majors (p9 448 failed
  searches, p17 319, p13 219, p8 126, p11 156): every missionary of such a player fails on the same top-scored cities
  every turn (p9's calls: 7 failures each, about 1,500 closed nodes per failure, the same for every missionary, so each
  failure closes the player's whole reachable region again). One call costs up to 32 ms on L (fast build).
- **Not bursty**: 242-388 ms per L turn in every turn 201-209.
- **G: nothing to gain**: every call finds a path at its first candidate (0.2 % of a G turn, all in the winner's
  search, which the move then reuses).
- No unit is asked twice in a turn.

**Explorer target search:**

| | G | L |
|---|---|---|
| calls per turn | 59 (236) | 238 (2,141) |
| share of the turn: the calls / their `GetPlotsInReach` | **4.00** / 3.42 % | **2.94** / 2.57 % |
| 3 turns: calls, result found, reach plots, share | 105, 45 %, 473, 0.44 % | 1,877, 90 %, 176, 2.45 % |
| 5 turns | 52, 10 %, 1,111, 0.50 % | 121, 33 %, 225, 0.20 % |
| 12 turns | 47 (5 early NULL), 36 %, 3,675, 1.53 % | 81 (11), 27 %, 419, 0.26 % |
| 23 turns | 32 (5 early NULL), 11 %, 5,030, 1.54 % | 62 (11), 0 %, 47, 0.02 % |
| calls by domain | sea 83, land 153 | sea 1,244, land 897 |

- 85-88 % of a call is its `GetPlotsInReach`; the scoring after it is the rest.
- G: a late explorer that finds nothing nearby asks 3, then 5, 12 and 23 turns (32 of 73 unit-turns reached
  23); the 12- and 23-turn reaches are 3.1 % of the turn and the 23-turn one
  finds a target in 11 % of its calls.
- L: naval explorers re-plan after every move with the 3-turn reach (`3,3,3,3` in 228 unit-turns): each call is from
  a new plot, so nothing repeats.

## 4. Exact bounds

### 4.1 Missionary: skip a candidate outside the region a failed search closed

**Why a failed search is expensive, and what it proves** `[C]`: `ChooseMissionaryTargetCity`'s searches have no turn
limit (`INT_MAX`) and no distance limit, and the A* (`CvAStar::FindPathWithCurrentConfiguration`, `CvAStar.cpp`:351-488)
fails only when its open list is empty: it has closed every node the unit can reach from its plot with these flags
(`m_pBest` NULL, the closed list non-empty). Every search of one call starts from the same plot, with the same unit,
flags and game state (the function is `const`; between two searches nothing moves; the danger values a search reads
were brought up to date by the candidate loop's `GetDanger` calls before the first one). A search for candidate T ends
at a node whose plot is one of T's six neighbours (`DestinationReached`, `APPROX_TARGET_RING1`, `CvAStar.cpp`:1157-1170;
the city plot itself never counts, distance 1 only) and whose node the search popped.

**The rule** (fork branch `perf/speed-homeland-0965`, `c0b772a8d`, behind `VP64_SPEED_MISSIONARY`): after a search of
this call has failed and was exhausted, a later candidate is skipped (treated as failed) when neither its city plot nor
any of its six neighbours is among the plots the call's failed searches closed (their union). Not skipped: the call's
first search (the unit's cached path answers it without a search, `HaveCachedPathTo`), and every candidate before the
first exhausted failure. A skip happens only after a failure, which has already cleared the unit's cached path
(`ComputePath` :30536), so the skipped search could not have been answered from the cache, and the unit's path state
after the call is the original's (a winner found later caches its path as before; with no winner the cache is clear
in both). `*piTurns` is `INT_MAX` after the first failure in both.

**How exact it is** `[C for the code paths, I for the conclusion]`: the destination enters a unit search in four
places: (1) `DestinationReached` for the popped node (the ring-1 test above), (2) `PathCost`'s `bIsPathDest`
(`CvAStar.cpp`:1482, 1567-1583: a destination node does not pay the end-turn cost; the attack terms need a unit that
can attack, a missionary cannot), (3) `PathValid`'s exact-destination tests (:1722-1726, the enemy-city entry for a
unit that attacks with its move; :1086-1093 the attack flag, both off in approximate mode or for a missionary), and
(4) the heuristic (`PathHeuristic`, :1271-1278), which changes the order in which nodes are expanded. (1)-(3) differ
between two searches only at the ring-1 nodes of the two targets. (4) is the residual: the A* keeps one state per
node (the cheapest found first, ties to the first found), and a transition's validity can depend on that state (moves
left, the turn), so the set an exhausted search closes is not proven to be the same for every destination; a region
another destination could reach through a node whose cheapest state differs is possible in principle. Hence the verify
define: `VP64_SPEED_MISSIONARY_VERIFY` runs the original search for every skipped candidate, counts a difference when
it finds a path, and plays the original's answer; section 5 gives the counts. The skip uses only the union of the
failed searches' closed plots, so a larger region from any failure makes the rule more conservative, never less.

### 4.2 Explorer: no exact bound with value `[C for the code, L for the counts]`

- **The 5 -> 12 -> 23 chain** (`ExecuteExplorerMoves` step 5, nothing changes between the three calls): when a reach
  is never cut by its turn limit (`CvAStar::LinkChild` :704-707 never refuses a node for `iMaxTurns`), a reach with a
  larger limit runs exactly the same search and gets the same plots, so its scoring gives the same NULL; that would be
  an exact skip. It applies almost never: on G no 12- or 23-turn call had the reach of the call before it (0 of 88), on
  L 116 calls of tiny regions (47 plots on average) worth 6 ms in nine turns. Negative.
- **One 23-turn reach filtered down to 5 and 12 turns**: not exact by construction. The reach is a Dijkstra (no
  destination: no heuristic, `CvAStar.cpp`:1786) that keeps the first of two equal-cost states of a node; a larger limit
  puts more nodes into the open list, which changes the order among equal costs and so, in some cases, a node's moves
  left and turn, its score and the record order the `stable_sort` breaks ties by. It would also cost a 23-turn reach in
  the 40 % of chains that stop at 5 or 12. Not built.
- **The scoring after the reach** is 12-15 % of a call (section 3); the target set it reads (`CvExplorationPlotSet`,
  goody huts, barbarian camps, exotic goods) decides NULL only together with reachability, so a NULL cannot be
  known before the reach without a second, equally large search.
- **L's 3-turn calls** (2.45 % of L) are a new search after every move from a new plot: nothing repeats.

So the explorer part stays a measurement: 4.0 % of G and 2.9 % of L (fast build), mostly the 12- and 23-turn reaches
of explorers with nothing left to find on G. Reducing it changes behaviour (fewer or shorter searches for an explorer
that found nothing last turn), which is a gameplay decision, not an exact speedup: left for the MC (section 8).

## 5. The prototype: identity and verify `[L, oldpc, job 20261130-040542-593b, 2026-11-30 04:09-04:17 EST]`

Fork branch `perf/speed-homeland-0965` at `c0b772a8d` (`79e4e8100` + one commit: `CvReligionClasses.cpp`, `CvAStar.h`
two accessors, `VP64SpeedVerify.h` the info lines; every block ends with `#line`, checked against the pin's files by
`perf/evidence/0965/scripts/linecheck.py`: every pin line at its own number). Fast builds (D107, functional) by
`perf/speedkit/kitbuild.py` with the pin's four marker defines: `msnv` = `VP64_SPEED_MISSIONARY` + `_VERIFY`
(`5043b626...`), `msnon` = the define alone (`44085ef7...`), `msnsp` = verify + `_SPOIL=3` (`e821a72c...`), `msnse` =
`_SPOIL_EVERY=4` without verify (`2e195f9d...`). Each played G 350-355, L 200-210 and S (Standard Continents fixed
seed, 0-50) beside the pin's release DLL; statscmp over every table. Evidence `perf/evidence/0965/oldpc-593b/`.

| arm | G (56,752 rows) | L (64,684 rows) | S (20,249 rows) | verify on L |
|---|---|---|---|---|
| `msnon` | IDENTICAL | IDENTICAL | IDENTICAL | - |
| `msnv` | IDENTICAL | IDENTICAL | IDENTICAL | **1,151 skips checked, 0 differences** (turns 200-207; the last turn's totals are not written, speedup-test-kit.md 4) |
| `msnsp` (verify negative control) | IDENTICAL | IDENTICAL | IDENTICAL | 1,152 checks, **1 difference, caught**: turn 200, player 9, unit 1310803, plot 513, candidate rank 6 (the spoilt skip would have found a path) |
| `msnse` (identity negative control) | IDENTICAL | **DIFFERENT** (11 of 16 tables; `civ_turn_era` first at 208) | IDENTICAL | 57 wrong skips of 231 searched-after-a-failure |

- **The define-on game is the pin's** on all three windows, and the 1,151 candidates the rule skipped on L would all
  have failed. The two negative controls show both checks can see a wrong skip.
- **Coverage**: the rule acts only on L. G's missionaries find their first candidate (section 3: no failed search),
  S has no missionary before turn 50; the verify files hold no MISSIONARY row there. Where it acts: 1,151 skipped,
  143 searched after a failure (the `msnse` counts: 231 by turn 208 including the spoilt ones), so about 89 % of the
  searches after a call's first failure are skipped.
- **The G and S rows of `msnse`** are IDENTICAL for the same reason (no failure, so no skip and no spoil there); job0965
  exits 1 because it expects the negative control to differ on every window it names.

## 6. Define off: the pin's DLL `[L, workstation, 2026-11-30 04:19-04:45 EST]`

`perf/evidence/0965/scripts/defineoff.sh` (by hand, because `perf/speedkit/defineoff.py` compares with
`deps/dll.lock` `release`, which at this pin still names the a2627c8a layout, not on disk): plain copies of the branch
`c0b772a8d` and of the pin `79e4e8100`, each built by `perf/speedkit/build_as_pin.py` (release, the pin's version
string, `SOURCE_DATE_EPOCH` 1795654662, the same stubs at the same relative path, the pin's four marker defines in
`CL`), then `perf/speedkit/dllcmp.py --allow-build-id`: branch `05cd5a52...`, pin `48b18703...`, both 16,679,936 B,
**IDENTICAL-EXCEPT-BUILD-ID** (the PE and debug-directory time stamps and the PDB GUID, 20 bytes, speedup-test-kit.md
2; every byte of code and data equal). Evidence `perf/evidence/0965/defineoff/`. So with the define off the branch is
the pin; its `#line` directives hold (`linecheck.py`).

The define-on release-pgo DLL for timing: `perf/evidence/0965/scripts/buildpgo.sh` (build.py `--config release-pgo
--unlocked --shorten`, the locked profile `vp64-79e4e8100.profdata` `8fe13cfb...`, `CL=-DVP64_SPEED_MISSIONARY`, marker
defines by build.py): `29336a4d...`, 19,141,632 B; PGO diagnostics: **one** function with a hash mismatch (the changed
`ChooseMissionaryTargetCity` compiles without profile data; every other function as the pin's release-pgo); narrowing
0 new; link 416 s.

## 7. Timing: not run in this ticket (the grade A series is a follow-up)

The oldpc places of 2026-11-30 night went to 0964, 0966, 0967, 5031 and 0975 first (MC-B's order); the MC's answer on
the ticket (entry 24030): hand back, the MC files the series as a follow-up. Everything it needs is committed:

```
python -I -X utf8 perf/evidence/0965/tb0965.py submit --name "0965 grade A pinpgo vs msnpgo G L" --quiet --expect-min 40 \
    --timeout 7200 -- --mode series --arms pinpgo,msnpgo --ref pinpgo --games G,L --runs 12 \
    --profiles L-pinpgo-1,L-msnpgo-1,L-pinpgo-2,L-msnpgo-2
# before it, when a coverage check is wanted (functional, ~6 min): --mode identity --arms pin,msnv --ref pin --games L40,H
python -I -X utf8 perf/tbjobs/analyze.py <out>/G --ref pinpgo        # and <out>/L
python -I -X utf8 perf/evidence/0911/inline0911.py --out <dir> L-pin=<out>/profile/L-pinpgo-1,<out>/profile/L-pinpgo-2 \
    L-msn=<out>/profile/L-msnpgo-1,<out>/profile/L-msnpgo-2 \
    --dll pinpgo=F:/c5-64bit-work/0939/deps-pgo/dll/CvGameCore_Expansion2.dll \
    --dll msnpgo=F:/c5-64bit-work/0965/msn-pgo/CvGameCore_Expansion2.dll
```

Arms (`perf/evidence/0965/inputs.json`, files under `F:/c5-64bit-work/0965/arms/`): `pinpgo` = 0939's release-pgo pin
DLL `9b90c03e...`, `msnpgo` = the candidate `29336a4d...` (section 6), both with server.exe `8740c8bf...` and the pin's
libraries; round 1's `stats.db` of the two is compared (the release-pgo identity, D107's one release confirmation).

**Expected** `[I]`: on L the failed searches are about 92 % of the missionary choice (section 3), which 0911 measured at
9.1 % of an L turn on release-pgo, so about 8.4 %; the rule skipped about 87-89 % of the searches after a call's first
failure (sections 3 and 5), so **about -7 % of an L turn (about 0.16 s of 2.33 s on oldpc)**; on G nothing (no failed
search: the arms must be equal within noise). The value floor of the ticket (0.3 % of a turn) is passed on L by about
twenty times if this holds. The fast builds' wall times in section 5 are not timings (shared single runs, a verify arm
that searches more): no number is claimed from them.

## 8. Not verified, and what is left for the MC

- **Timing**: the grade A series and the before/after profile (section 7) were not run here.
- **Exactness** is shown, not proven: 1,151 skips verified on L 200-207 with 0 differences, the define-on game
  IDENTICAL on G, L and S; section 4.1 names the residual (the A*'s one-state-per-node and heuristic order). G and S
  exercise no skip. More coverage: the windows L40 (L to 240) and H (0771's other 5.5 huge game, 350-370) are in
  `job0965.py` and not yet run; a long verify game (0 to 300+ with verify on, the Architect's form for kept values in
  speedup-test-kit.md 7) was not made.
- **Release form**: identity was run on fast builds (D107); the release-pgo candidate's identity comes with the series'
  round-1 compare. D24's save test, the HI journeys and a windowed (two-thread) run of the define were not made; the
  change touches only a const AI function on the game thread (no new shared state: a local vector per call).
- **PGO**: the candidate uses the pin's profile, in which the changed function no longer matches (one hash mismatch):
  it is compiled without profile data, a small handicap to the candidate; a retrain at the next pin removes it.
- **Into the product**: the define is not set in any build; setting it (the x64 release configuration, at a pin batch)
  is the MC's (0504 rule 6). The fork branch `perf/speed-homeland-0965` (`c0b772a8d`, on the fork as that branch only)
  carries it; `perf/evidence/0965/speed-homeland-0965.patch` is the same diff.
- **Explorer target search** (4.0 % of G, 2.9 % of L in the counting build): no exact speedup with value (4.2). A
  behaviour change could take most of G's part (for example, an explorer that found nothing at 23 turns not asking
  again for some turns, or one shared reach per explorer per turn); that is a gameplay decision for the MC, not this
  ticket's.
- The counting build is a fast build with counters: its shares (section 3) are attributions; 0911's release-pgo
  profile gave the same picture (9.1 % L, 0.2 % G; explorer 3.4-4.1 %).

## 9. Commands (for the runbook; runbook.md is not in this ticket's touches: for the MC to add)

```
### I want a counting or speed DLL of a fork branch at the VP 5.5 pin, its identity on G/L/S and a timing series on oldpc (0965, 2026-11-30, [L])
git clone --shared --no-checkout "$USERPROFILE/Documents/GitHub/Community-Patch-DLL" C:/c5-64bit-work/<t>/fork   # perf/evidence/0965/scripts/mkfork.sh
git -C <fork> fetch origin x64-vp55-defer-render-events; git -C <fork> checkout -B <branch> 79e4e8100            # edit, commit
bash perf/evidence/0965/scripts/kb.sh <name> <branch> fast <DEFINE...>     # perf/speedkit/kitbuild.py; ~2 min; ADDS the pin's four
                                                                        # marker defines (build_as_pin.py turns build.py's off)
bash perf/evidence/0965/scripts/buildpgo.sh <name> <commit> <DEFINE...>    # release-pgo with the locked profile, build.py --unlocked on a
                                                                        # detached worktree, defines in CL; ~9 min (link 416 s)
python -I -X utf8 perf/evidence/0965/tb0965.py arm <arm> --dll <dll>   # an arm = 0939's pin server bin with this DLL
python -I -X utf8 perf/evidence/0965/tb0965.py inputs; git commit ...   # the job runs HEAD
python -I -X utf8 perf/evidence/0965/tb0965.py submit --name "<t> ..." -- --mode count|identity|series --arms a,b,... \
    --ref pin [--games G,L,S] [--expect-diff <negative control>] [--runs 12] [--profiles L-a-1,L-b-1]
python -I -X utf8 tools/testbed/tb.py --host oldpc fetch <job> --out C:/c5-64bit-work/<t>/oldpc-<job>
python -I -X utf8 perf/evidence/0965/count0965.py <out>/count/<game>-<arm>      # the counting CSVs as tables
bash perf/evidence/0965/scripts/defineoff.sh                                 # define-off byte check by hand (two LTO links, ~15 min)
```
TRAPS [L, 2026-11-30]: `perf/speedkit/kitbuild.py` builds without the marker defines (build_as_pin.py sets
VP64_MARKER_DEFINES=0), so code reading the danger package's `VP64ClosedNodes` fails to compile unless the four marker
defines are given as `--define`; `perf/speedkit/defineoff.py` compares with deps/dll.lock `release`, which still names
the a2627c8a layout (not on disk) at the 79e4e8100 pin: build the pin's copy the same way and use `dllcmp.py`;
`python -I -c "import job0965"` from the job's folder finds nothing (-I drops the folder): drop -I for that check;
oldpc places are granted by MC-B (desk 0136): one job at a time, post 'oldpc free' after each.
