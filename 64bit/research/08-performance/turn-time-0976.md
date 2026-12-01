# Ticket 0976: the missionary-target speedup of 0965, its grade A series (VP 5.5)

Ticket 0976 (2026-11-30, impl-0976, account A), the follow-up of 0965 (`turn-time-0965.md` sections 7-8): time 0965's
prototype `VP64_SPEED_MISSIONARY` (fork `perf/speed-homeland-0965` `c0b772a8d`, behind a define) as a release-pgo build
against the pin's release-pgo build on oldpc, grade A by `docs/briefs/PERFORMANCE.md`; add the coverage windows L40 and
H to its identity; run the D24 save test of the candidate. Marks: `[C]` read in code or a dump, `[L]` measured in a run,
`[I]` inferred.

**In brief** (2026-11-30, oldpc job `20261130-131902-ac83`, grade A): the candidate makes the **Large late turn
(L 200-210) 6.4 % faster, -0.150 s of 2.341 s** (95 % CI -7.7 .. -5.1 %; -6.8 %, CI -7.1 .. -6.5 %, with the seven
runs of a background burst left out); **G (Huge 350-355) unchanged** (+0.20 %, not significant, detectable 0.37 %), as
0965 predicted (about -7 % on L, nothing on G). The profile shows why: `ChooseMissionaryTargetCity` drops from 14.4 to
3.3 G cycles (8.8 % -> 2.2 % of the sampled L turns), 95 % of the whole drop of 11.7 G. The game is the pin's: the
release-pgo candidate IDENTICAL on G, L (round 1), L40 (L to 240, 285,191 rows) and H (the other huge game 350-370,
292,120 rows); the verify build checked 2,893 more skips on L40 with 0 differences; D24 PASS (tiny, standard).

## 1. Builds and inputs `[C]`

| Arm | What | DLL SHA-256 | Server |
|---|---|---|---|
| `pinpgo` | 0939's release-pgo build of the x64 pin `79e4e8100` (the reference) | `9b90c03e...` | `8740c8bf...` (0939's build) |
| `msnpgo` | the candidate: `79e4e8100` + `c0b772a8d`, release-pgo with the pin's locked profile `vp64-79e4e8100.profdata` (`8fe13cfb...`), `CL=-DVP64_SPEED_MISSIONARY`; one function without profile data (the changed `ChooseMissionaryTargetCity`, hash mismatch) | `29336a4d...` (19,141,632 B) | the same |
| `pin` | 0939's release build of the pin (identity reference) | `2f55b11b...` | the same |
| `msnv` | fast build, define + `VP64_SPEED_MISSIONARY_VERIFY` (every skipped candidate searched again; the original's answer played) | `5043b626...` | the same |

All four are 0965's arm folders (`F:/c5-64bit-work/0965/arms/<arm>/bin`, `perf/evidence/0965/tb0965.py arm`), shipped
unchanged and checked against `perf/evidence/0965/inputs.json` (database `d27ffe6b...`, localization `1f40f274...`,
saves G `87fbdfec...`, L `3a660ea8...`, H `b3338aa7...`, 0764's 5.5 game folder 7,091 files `07f76e5a...`).
No build was made in this ticket.

## 2. Method

- **One oldpc job** (`perf/evidence/0976/job0976.py`, a thin driver over `perf/evidence/0965/job0965.py`, submitted by
  `perf/evidence/0976/tb0976.py submit --quiet`): (1) identity: `pin`, `msnv`, `msnpgo` each play L40 (L 200 -> 240)
  and H (`VP55-HUGE_0350` 350 -> 370) once, AI logging off, statscmp of every table against `pin`; the verify arm's
  `VP64SpeedTotals.csv` gives the skips it checked and the differences; (2) series: `perf/tbjobs/series.py` on G
  (350 -> 355) and L (200 -> 210), `pinpgo` and `msnpgo` interleaved, order rotated per round, 12 rounds, AI logging
  off, statistics logging on (the pin's D35 settings), round 1's stats.db of `msnpgo` compared with `pinpgo` (the
  release-pgo identity); (3) four sampled L runs (`perf/sampler`, 10 ms; attribution only).
- **Metric**: seconds per AI turn = the mean of the server's `turn-times.tsv` over the turns played (boot and load
  excluded); statistics by `perf/tbjobs/analyze.py` (mean, sd, median, min, max, 95 % interval, Welch difference and
  its interval, smallest detectable difference); the quiet proof of the job (runner) and 0975's per-window check
  (`perf/quietlock/windowcheck.py series` and `proof`; the runner on oldpc does not yet carry 0975's windows, so the
  proof is estimated from `samples.tsv`).
- **D24** (`perf/evidence/0976/d24.sh`): `tools/d10/run_d10.py --games tiny,standard --allow-subset` of the candidate
  DLL in a copy of the pin's server bin against the 32-bit pin `92d10a26` (i0-vp55 `8f588d2ea`), the form of 0964's
  and 0926's D24 runs on 5.5; workstation (no testbed form of run_d10.py).

## 3. Results `[L, oldpc, job 20261130-131902-ac83, 2026-11-30]`

Submitted 13:19:02 EST on MC-B's grant; the runner (0983.1, deployed that hour) held it for Defender's 13:00 scan
until MsMpEng had been quiet 60 s and started it at 13:21:13 (**held about 2 min**); identity 13:21-13:34, series G
13:34:35-13:44:00, L 13:44:02-13:54:10, profiles 13:54-13:56, exit 0. Evidence `perf/evidence/0976/oldpc-ac83/`.

### 3.1 Timing, grade A

Per PERFORMANCE.md: release-pgo both arms, the same server `8740c8bf...`, AI logging off, statistics logging on (the
pin's D35 settings), 12 interleaved runs per arm, order rotated per round, one process at a time, quiet job alone on
oldpc (logged on), seconds per AI turn = the mean of the server's per-turn times (boot and load, 2.4-2.6 s, excluded).
`perf/tbjobs/analyze.py` (`analyze-G.txt`, `analyze-L.txt`):

| Window | pinpgo s/turn (sd, cv, 95 % CI) | msnpgo s/turn (sd, cv, 95 % CI) | msnpgo - pinpgo (95 % CI) | detectable |
|---|---|---|---|---|
| G 350-355 (Huge) | 4.145 (0.007, 0.17 %, 4.141-4.150) | 4.153 (0.017, 0.42 %, 4.142-4.165) | +0.0082 s, **+0.20 %** (-0.0037 .. +0.0201), not significant | 0.0152 s (0.37 %) |
| L 200-210 (Large, 21 majors) | 2.341 (0.034, 1.44 %, 2.320-2.363) | 2.191 (0.039, 1.77 %, 2.166-2.216) | -0.1501 s, **-6.41 %** (-0.1811 .. -0.1192), significant | 0.0416 s (1.8 %) |

Medians: G 4.146 / 4.151, L 2.325 / 2.168; min-max G 4.135-4.158 / 4.128-4.196, L 2.316-2.402 / 2.160-2.249.
Per turn on L (s, pinpgo / msnpgo): 200 2.381/2.230, 201 2.029/1.817, 202 2.088/1.921, 203 2.732/2.579, 204 2.249/2.074,
205 2.776/2.618, 206 2.377/2.235, 207 2.244/2.106, 208 2.250/2.154, 209 2.289/2.179: every turn faster, by 0.096-0.212 s.

**Machine load and the quiet proof** (0975's checks, `windowcheck-series-*.txt`, `windowcheck-proof.txt`,
`quiet/summary.json`, `quiet/windows.tsv`, the runner's measured 30-s windows):

- The job: `alone: true`, `undisturbed: false`, **`foreign_cores_mean` 0.074** (limit 0.10; MsMpEng 75.9 CPU s,
  svchost 16.7, explorer 12.5, WTabletServicePro 10.5, AGMService 7.7 over 2,083 s); 60 windows, **2 over** the
  bound (0.15 cores over the baseline 0.14): 13:27:38-13:28:08 (+0.37 cores, during the identity part, no timing) and
  **13:46:57-13:50:24 (+0.81 cores, inside L rounds 4-8)**, most of it in no named process (MsMpEng 0.06, System
  0.05), like 0966's 8eb0 burst (quiet-testbed.md 35.1). No VNC viewer showed (no tvnserver load). Free commit
  7.05-7.11 GB at every run's start and end (oldpc's normal level).
- Machine CPU per run: G 15.2-17.8 % (one run, msnpgo r2, flagged at +0.18 cores: MsMpEng 17 %, OVRServer 11 %); L
  15.0-16.4 % outside the burst, **24.1-26.7 % in it** (pinpgo r5-r7, msnpgo r5-r8: +0.70-0.90 cores, each about +3 %
  slower than its arm's median). The burst hit both arms (3 and 4 runs).
- **The difference without the disturbed runs** (`windowcheck.py series`, per-run machine CPU, bound 0.15 cores): L
  pinpgo n 9, 2.3230 s, cv 0.24 %; msnpgo n 8, 2.1654 s, cv 0.32 %; **-0.1576 s, -6.78 % (95 % CI -7.08 .. -6.49 %)**.
  Leaving out the nine runs that only touch the burst window (`windowcheck.py proof`, pinpgo r4-r8, msnpgo r5-r8):
  2.3239 against 2.1654 s, -6.82 %. G without msnpgo r2: +0.11 % (-0.11 .. +0.32 %), not significant.
- So the claim is **-6.4 % (all 24 runs) to -6.8 % (quiet runs) of an L turn**; both intervals exclude zero by far,
  and the burst made the saving look smaller, not larger.

### 3.2 Why it moved: the profile before and after `[L, oldpc, the same job]`

Four sampled L runs after the timed rounds (`perf/sampler`, 10 ms, CPU mode; attribution only, never timing), two per
arm, turns 201-209 each, symbolized inline-aware against each DLL and its PDB (`perf/evidence/0911/inline0911.py`,
`inline-L.txt`, `top-L-*.txt`; shares by `perf/evidence/0976/share0976.py`, `share-L.txt`):

| Inclusive (cycles of the sampled turns) | L-pin (pinpgo) | L-msn (msnpgo) | change |
|---|---|---|---|
| all sampled cycles | 163.7 G | 152.0 G | **-11.7 G (-7.1 %)** |
| `CvReligionAI::ChooseMissionaryTargetCity` | 14.40 G (8.8 %) | 3.30 G (2.2 %) | **-11.1 G** |
| `CvHomelandAI::ExecuteMissionaryMoves` | 14.54 G (8.9 %) | 3.39 G (2.2 %) | -11.2 G |
| religion AI family (`CvReligionAI::`) | 16.19 G (9.9 %) | 4.73 G (3.1 %) | -11.5 G |
| `CvUnit::GeneratePath` | 24.51 G (15.0 %) | 13.36 G (8.8 %) | -11.2 G |
| single-unit paths (`CvPathFinder::GetPath`) | 17.7 % | 12.2 % | |

The missionary target choice falls by 77 % (its failed path searches are skipped, `turn-time-0965.md` 4.1) and
accounts for 95 % of the drop of the whole sampled turn; everything else together moves by -0.6 G (the other
families' shares rise because the total fell; in absolute cycles the largest other move is heap allocation, 9.3 ->
11.4 G, two profiles per arm, not a timing). 0965's estimate: failed searches about 8.4 % of an L turn,
87-89 % of them skipped -> about -7 %; measured -7.1 % of sampled cycles and -6.4 / -6.8 % of the timed turn. The 2.2 %
left is the winner's search and the scoring, as in 0965's counts (0.62 % winner's search on the fast counting build;
the rest the candidate loop and the searches before the first failure, which the rule does not skip).

### 3.3 Identity and coverage `[L, oldpc, the same job]`

statscmp over every table of stats.db (`cmp-*/compare.txt`, `*-cmp-msnpgo-pinpgo/compare.txt`):

| Window | Compare | Result |
|---|---|---|
| G 350-355, series round 1 | msnpgo (release-pgo) vs pinpgo | **IDENTICAL**, 15 tables, 56,752 rows |
| L 200-210, series round 1 | msnpgo vs pinpgo | **IDENTICAL**, 16 tables, 64,684 rows |
| L40 (L 200-240) | msnv (fast, verify) vs pin | **IDENTICAL**, 16 tables, 285,191 rows |
| L40 | msnpgo vs pin | **IDENTICAL**, 16 tables, 285,191 rows |
| H (`VP55-HUGE_0350` 350-370) | msnv vs pin | **IDENTICAL**, 15 tables, 292,120 rows |
| H | msnpgo vs pin | **IDENTICAL**, 15 tables, 292,120 rows |

- **Verify on L40**: `VP64SpeedTotals.csv` MISSIONARY: **2,893 skips checked, 0 differences** (turns 200-238; the
  last turn's totals are not written, speedup-test-kit.md 4). With 0965's 1,151 on L 200-207 this is about 2.5 times
  the earlier coverage, over 30 more turns of the same game.
- **H**: the verify arm wrote no `VP64Speed*` file at all, so no skip was made there `[I: the logger writes its files at
  the first check; H's missionaries, like G's, find a path at their first candidate, turn-time-0965.md 3]`; H is
  identity coverage of a second huge game, not coverage of the rule.
- The release-pgo candidate's identity (D107's one release confirmation) is shown on all four windows.

### 3.4 D24 save test `[L, workstation, 2026-11-30 12:24-12:42 EST]`

`perf/evidence/0976/d24.sh`: `tools/d10/run_d10.py --games tiny,standard --allow-subset --jobs 2` of the candidate DLL
`29336a4d...` in a copy of the pin's server bin (`F:/c5-64bit-work/0976/layout-msn/bin`) against the 32-bit pin
`92d10a26...` (i0-vp55 `8f588d2ea`): **PASS**, tiny and standard, all three parts (writer identity, behaviour
identity, cross-load); huge not run (the 5.5 form of 0926 and 0964); AI logging off in both arms (D49). Report
`perf/evidence/0976/d24-report.txt` (full run folder `F:/c5-64bit-work/0976/d24-msn`).

## 4. Not verified

- **Other games and machines**: two windows timed (G, L) on oldpc only. The saving is where missionaries fail to
  reach their top-scored cities (0965: 5 of L's 21 majors); a game without such players gains nothing (G, H), a game
  with more of them may gain more. Not measured on the workstation, the laptop or a 32-bit build (the define is in the
  x64 fork branch only).
- **Exactness** remains shown, not proven (`turn-time-0965.md` 4.1, the A*'s one state per node and its heuristic
  order): 1,151 + 2,893 skips verified with 0 differences, six identity windows; no long verify game (0 to 300+).
- **PGO**: the candidate was built with the pin's profile, in which `ChooseMissionaryTargetCity` has no matching
  profile data (one hash mismatch); a profile retrained at the next pin may change the number slightly in either
  direction.
- **Headed and windowed**: no headed game, no HI journey, no two-thread (windowed) run of the define; the change is
  in a const AI function on the game thread with a per-call local vector (0965 section 8).
- **Into the product**: the define is not set in any build; setting it at a pin batch (x64 release configuration) is
  the MC's decision (0504 rule 6). Fork branch `perf/speed-homeland-0965` `c0b772a8d`.
- The burst in L rounds 4-8 (13:46:57-13:50:24) is mostly unattributed; its cause is not known (see quiet-testbed.md 35).

## 5. Commands

```
python -I -X utf8 perf/evidence/0976/tb0976.py check                           # every input against 0965's inputs.json
python -I -X utf8 perf/evidence/0976/job0976.py --dry-run                      # imports and the series commands
python -I -X utf8 perf/evidence/0976/tb0976.py submit --name "0976 ..." --quiet --expect-min 55 -- --runs 12
bash perf/evidence/0976/analyze0976.sh <job>      # fetch, analyze.py per game, windowcheck series and proof, the
                                                   # compares, the ledger records, inline0911.py on the L profiles
                                                   # (about 5 min, most of it llvm-symbolizer)
python -I -X utf8 perf/evidence/0976/share0976.py C:/c5-64bit-work/0976/oldpc-<job>/inline L-pin L-msn
bash perf/evidence/0976/d24.sh                     # D24, workstation, about 18 min with D24_JOBS=2 (default)
```
The fetched job's results are under `<fetch dir>/out/` (not `results/`), the quiet proof under `<fetch dir>/quiet/`
(`windows.tsv` with runner 0983.1). Ledger run records (`c5-run/1`): `oldpc-ac83/ledger-G/`, `ledger-L/`, series ids
`0976 G 350-355/20261130-131902-ac83` and `0976 L 200-210/20261130-131902-ac83`.
