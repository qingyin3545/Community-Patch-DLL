# Turn time: the cost of the asserts compiled into the release DLL (`VPRELEASE_ERRORMSG`) (ticket 0966)

Ticket 0966 (0911's draft D3, D327 turn-time strand), impl-0966 on account A, 2026-11-30. **Measurement only**: turning
the asserts off changes the error reports players and upstream get, so this informs the MC and the owner and decides
nothing. No DLL change is proposed and none is committed; the asserts-off build is a measurement build, never pinned or
shipped. Marks: `[C]` read in code or from a build record, `[L]` measured here, `[I]` inferred.

**In brief** (oldpc, quiet, grade A, 2026-11-30): the pin's release-pgo DLL built without `VPRELEASE_ERRORMSG`, so
without every `ASSERT` (with its own PGO profile, since the pin's profile leaves 3.77 % of the functions unmatched), plays
a late AI turn **3.53 % faster on G (huge, 4.189 -> 4.041 s) and 4.75 % faster on L (Large, 21 majors, 2.325 -> 2.214 s)**,
the same games (G, L, S identical), and is 1.88 MB (9.8 %) smaller. The price is every assert box and log line that
players and upstream get from a failed `ASSERT`, the dialog and log line of a failed `PRECONDITION` (it still traps), and
the statistics logger's error reports (section 5). Measurement only: the decision is the MC's and the owner's.

## 1. What the define does `[C, source of x64 79e4e8100]`

- `CvGameCoreDLLUtil/include/CvAssert.h`:41-45: `CVASSERT_ENABLE` is defined when `!FINAL_RELEASE || VPDEBUG ||
  VPRELEASE_ERRORMSG`. The release line (`tools/x64-dll/build.py` PREDEFS `release`, and `fast`, `pgo-instr`,
  `release-pgo` copied from it) defines `FINAL_RELEASE` and `VPRELEASE_ERRORMSG`, so in the shipped DLL every `ASSERT()`
  is compiled in: a per-site `static bool bIgnoreAlways`, the test of the expression, and a call of
  `CvAssertFailedFormat` (noinline, cold) when it fails. Without the define, `ASSERT(expr, ...)` expands to nothing (the
  expression is not evaluated) and `ASSERT_DEBUG` likewise.
- `PRECONDITION()` (`CvGameCoreDLLPCH.h`:83) does not depend on the define: it always tests and traps through
  `CvPreconditionFailedFormat`. Without `CVASSERT_ENABLE` only its dialog and its `CvAssert.log` line are compiled out
  (`CvGameCoreUtils.cpp` `CvPreconditionDlg`); the crash handler's `crashes.log` and dump stay.
- What a player loses with the define off: the "An error in the code has occurred ... report the issue at
  LoneGazebo/Community-Patch-DLL" box of a failed `ASSERT` (OK continues, Cancel exits), the network-game chat report of
  it, and the box and `CvAssert.log` line of a failed `PRECONDITION` (the game still ends there).
- Sites at the pin: about 2,120 lines with `ASSERT(` and 4,870 with `PRECONDITION(` in `CvGameCoreDLL_Expansion2`
  (`grep -c`, lines, not expansions). The hottest single site in 0911's profile is `CvEnumMap<>::checkValidAccess`
  (`CvEnumMap.h`:190-196, `ASSERT(m_values != NULL, ...)`), inlined into every `GET_PLAYER`: 1.5 % (G) / 3.0 % (L) of the
  sampled cycles as inline-aware self (`turn-time-now.md` 3.1).

## 2. Builds

The asserts-off arm is the pin's source built by `perf/evidence/0966/build0966.py`: `tools/x64-dll/build.py` with
`VPRELEASE_ERRORMSG` taken out of PREDEFS in that process only (the compile line in `build-summary.json` shows it).
Source: a plain copy of 79e4e8100 (`perf/evidence/0966/src_0966.sh`), fingerprint v1 4d54e47a... 493 files = the
lock's `[L, 2026-11-30 03:36]`. Stubs: a copy of 0939's `deps-pgo/stubs`. Output on F: (`F:/c5-64bit-work/0966/`).

**The pin's profile does not fit the asserts-off source** `[L, 2026-11-30 03:40-03:44, workstation]`: a
`release-pgo --compile-only` of the asserts-off source with the locked profile `vp64-79e4e8100.profdata` (`8fe13cfb...`)
reports `hash_mismatch 1781, missing_function 5` in 111 translation units: **1,786 of 47,428 profiled functions
unmatched (3.77 %)**, over the retrain rule's 1 % (`F:/c5-64bit-work/0966/cmp-pinprof/build-summary.json`). Removing
the asserts changes the control flow of every function that inlines one, so its CFG hash no longer matches and it
compiles without profile data. An arm built that way would lose PGO on those functions and would mix the asserts' cost
with a stale profile's; the arm therefore gets its own profile, trained the way the pin's was (runbook 1.8 steps 1-6).

| Step | When (EST, 2026-11-30) | Result |
|---|---|---|
| compile-only, pin's profile | 03:40-03:44 | 1,786 of 47,428 unmatched (above) |
| (1) pgo-instr, asserts off (`build0966.py --config pgo-instr --shorten --jobs 8`, `quietlock.py run`) | 03:41-03:48 | DLL 38,779,392 B, `8b777d69d9acba2524e6b43ef19fc28bd0e1c647c60515113769d08d10ade2f4` (the pin's pgo-instr: 39,104,512 B); compile 64 s, link 315.8 s; repeatability OK (188 inputs) |
| (3) training (`train.py`, sets G,L,S, Release-5.5, template bin = 0939's `srv/bin`, server.exe `8740c8bf...`; `--lock` to the work folder, never the repository's `pgo.lock`) | 03:48:53-03:50:42 | G passed (8.70 s/turn instrumented), L passed (4.03), S passed (0.198); every window "passed", Lua errors 0 |
| merge | 03:50:42 | `vp64-79e4e8100.profdata` (asserts-off), 11,174,896 B, **`1800d09e1b25abd4680da71dc32cc5720403e789c7791b15d73be8fb8d2b82ff`**, 47,342 functions (the pin's 47,428: 86 fewer, the functions that existed only for the asserts) |
| (4) `check_profile.py` | 03:50 | findings, none private: the two known e-mail false positives of the binary form (`_N@Z.d`, `_N@Z.p`, as speedup-p1-pgo.md 12.2) and, in the text form, "provenance: disassembl" on the DLL function name `CvPlayer::disassembleSpaceship`. The profile is a measurement input, not kept in `keep/pgo` and not committed |
| (6) release-pgo, asserts off, own profile (`build0966.py --config release-pgo --profile <it> --profile-unlocked --shorten --jobs 8`) | 03:54-04:01 | DLL **17,259,520 B, `222f9c535090cb052f347f08e3cb900bce195ee01ee861efb44cc81e504e24db`** (the pin's release-pgo 9b90c03e: 19,140,608 B, so -1,881,088 B, -9.8 %); PGO diagnostics all 0, 0 of 47,342 unmatched; `profile.locked false` (by design); marker defines as the pin (HiddenEmbark, SpeedDanger, DG7, DeferAIDiplomacy), render events on; narrowing 0 new; compile 69 s, link 350 s, peak private 10,082 MB; repeatability OK (187 inputs); `for_timing true` |

Checks that the arm is what it claims `[C, 2026-11-30]`: the pin's `compile.log` (0939) carries `/DVPRELEASE_ERRORMSG`,
this build's logs do not; the strings "An error in the code has occurred", "Assertion Failed" and the `CvEnumMap`
assert's message are in the pin's DLL (2, 1, 1 hits) and in none of the asserts-off DLL (0, 0, 0). Everything else of the
two arms is the same: source 79e4e8100, compile flags, marker defines, server.exe `8740c8bf...` and the x64 libraries of
0939's template bin, and a profile trained on the same three windows by the same tool.

The size: the asserts and their message strings are about a tenth of the release-pgo DLL (-1.88 MB of 19.14 MB).

## 3. Identity G / L / S

How: in the testbed job (section 4), `perf/tbjobs/series.py --compare pgo,noa` (statscmp of round 1's `stats.db` of
both arms, `tools/d10/statscmp.py` via `longgames.compare`) on each window; S is played as a new game from the spec
`continents-standard-fixed-seed.json` 0 -> 50 (runs.py's S window) on the Release-5.5 database and game folder.
AI logging off, as a player.

| Window | Rows | pgo = noa | Where |
|---|---|---|---|
| S 0-50 | 20,249 in 16 tables | **IDENTICAL** | job `20261130-040419-1a41` on oldpc, 04:08:30-04:08:49 (the job was then cancelled to keep the oldpc grant order; its S part had finished), and again in job `20261130-044925-8eb0` `[L]` |
| G 350-355 | 56,752 in 15 tables | **IDENTICAL** | job `20261130-044925-8eb0`, round 1 `[L]` |
| L 200-210 | 64,684 in 16 tables | **IDENTICAL** | job `20261130-044925-8eb0`, round 1 `[L]` |

The row counts equal 0939's identity windows and 0911's series (speedup-p1-pgo.md 15; turn-time-now.md 2), so the same
games were played: **taking the asserts out changes no game result in these windows.** No `ASSERT` expression in the
code these windows run has a side effect on the game, or none whose effect reaches the statistics tables `[I for the
general claim; L for these three windows]`.

## 4. Turn times, oldpc

Job `20261130-044925-8eb0` on `oldpc` (i7-6700K, 4 cores / 8 threads; RTX 2080 driver 32.0.16.1088), quiet (the runner
kept it alone; granted by MC-B after 0964's 'oldpc free'), 12 interleaved runs per arm and game, order rotated per round.
Evidence `perf/evidence/0966/oldpc-8eb0/` (series.json, turnbench.json, the statscmp folders, the ledger run records,
job.log, machine.txt, the quiet proof's summary and samples). Statistics by `perf/tbjobs/analyze.py --ref pgo`.

### 4.1 L, Large, turns 200-209: grade A `[L, 2026-11-30 05:00:41-05:10:48 EST]`

```
Metric / tool:        seconds per AI turn (server turn-times.tsv, boot and load excluded), perf/tbjobs/series.py through
                      perf/evidence/0966/job0966.py
Builds:               pgo = x64 79e4e8100 release-pgo DLL 9b90c03e (locked profile 8fe13cfb), server.exe 8740c8bf;
                      noa = the same source and flags without VPRELEASE_ERRORMSG, release-pgo with its own profile
                      1800d09e, DLL 222f9c53, the same server and libraries
Game / config:        HI-0771-LC21B55-T200 200->210; Release-5.5 test database d27ffe6b (statistics logging on, D35);
                      AI logging off in both arms; server options at their defaults
Series:               oldpc, 12 interleaved runs per arm, 05:00:41-05:10:48, quiet (alone); machine CPU 15.0-16.8 %
                      per run (one of 8 logical processors), otherBusy only the job's own python
Result:               pgo 2.325 s/turn (sd 0.007, cv 0.29 %, 2.316-2.336, 95 % CI 2.320-2.329)
                      noa 2.214 s/turn (sd 0.004, cv 0.20 %, 2.206-2.223, 95 % CI 2.211-2.217)
                      noa - pgo = -0.1105 s/turn = -4.75 % (95 % CI -0.1154 .. -0.1056), detectable ~0.006 s
Per turn (s):         pgo 200 2.360, 201 2.020, 202 2.079, 203 2.723, 204 2.229, 205 2.742, 206 2.368, 207 2.223,
                      208 2.235, 209 2.267
                      noa 2.254, 1.899, 1.961, 2.590, 2.148, 2.621, 2.238, 2.116, 2.122, 2.194 (every turn 4.4-6.0 % less)
Boot + load:          pgo 2.35 s, noa 2.36 s
Memory:               peak private pgo 240-252 MB, noa 241-248 MB (the same within the run-to-run spread)
Correctness:          statscmp of round 1: noa = pgo IDENTICAL (16 tables, 64,684 rows)
```

The pin arm reproduces 0911's L number on the same machine and build (2.325 s/turn today, 2.325 on 2026-11-29: 0911's
section 2.2), so the series is consistent with the earlier one; the comparison itself is only inside this set.

### 4.2 G, huge, turns 350-354: NOT grade A in this job (machine disturbed) `[L, 2026-11-30 04:50:49-05:00:39 EST]`

```
Result:               pgo 4.284 s/turn (sd 0.150, cv 3.50 %); noa 4.311 s/turn (sd 0.409, cv 9.49 %)
                      noa - pgo = +0.027 s/turn (+0.62 %), 95 % CI -0.247 .. +0.301, not significant
Correctness:          statscmp of round 1: noa = pgo IDENTICAL (15 tables, 56,752 rows)
```

Per round (noa - pgo, the two runs of a round adjacent in time) and the machine's load:

| Rounds | Time | noa - pgo per round | Machine CPU per run | otherBusy (CPU s in the run) |
|---|---|---|---|---|
| 1-4 | 04:50:49-04:53:56 | -4.17, -3.47, -3.50, -3.32 % (mean -3.62 %) | 15.4-17.1 % | the job's python only |
| 5-9 | 04:53:56-04:57:59 | +2.80, -2.76, -2.00, -2.94, -1.08 % | 22.9-29.8 % | SearchIndexer.exe 7 (round 5), Memory Compression 19 (round 9) |
| 10-11 | 04:58:00-04:59:50 | +9.32, +16.11 % | 27.8-84.0 % (max 99 %) | Memory Compression 31 and 34, MsMpEng.exe 6 (round 11) |
| 12 | 04:59:51-05:00:39 | +0.61 % | 19.5-28.9 % | the job's python only |

In the clean rounds 1-4 the asserts-off arm was 3.3-4.2 % faster on every round (pgo 4.13-4.17, noa 4.00-4.01 s/turn);
from 04:54 the machine's load rose and both arms slowed by different amounts. A G-only rerun was granted by MC-B
(after B's 0967, about 05:55): section 4.3.

**The quiet check did not see it** `[L]`: the runner's quiet proof for this job says `alone: true`, `undisturbed: true`,
`foreign_cores_mean 0.08` (limit 0.1), `foreign_cpu_s 98.5` (MsMpEng.exe 39.9, svchost.exe 11.3, Memory Compression 10.6,
explorer.exe 7.1, WTabletServicePro.exe 6.2, AGMService.exe 4.5, ... SearchIndexer.exe 1.3), cpu_pct_max 100, free
memory 7.8-8.3 GB. The proof's samples (`quiet/samples.tsv`, one every ~2 s) show the machine at 14-19 % until 04:54,
then 27-32 % 04:55-04:57, 51 % at 04:58:29 and 100 % at 04:59:39, back to 14-17 % from 05:00:48 to the end. The foreign
load is averaged over the whole 21-minute job, so a 6-minute burst that confounds one game's series stays under the
0.1-core limit. For the quiet testbed's owners (`research/06-tooling-and-workflows/quiet-testbed.md`, not in this
ticket's touches): a per-series or per-run check (series.py already records `cpuTotalMean` and `otherBusy` per run)
would have flagged rounds 5-11. MC-B put this to the MC on desk 0136 (#24017, 2026-11-30 05:12) and names it 0975
(the runner's quiet check misses Windows' own background work). The patch's popup that 0968's stray smoke left on oldpc
came at 05:12, after this job had ended (05:10:48).

### 4.3 G, huge, turns 350-354: grade A (the rerun) `[L, 2026-11-30 05:40:02-05:49:22 EST]`

Job `20261130-053850-d955` (granted by MC-B after 0967's 'oldpc free'; G only, `--games G --s-runs 0`), evidence
`perf/evidence/0966/oldpc-d955/`.

```
Game / config:        VP55-HUGE_0350-B 350->355; builds, database and settings as 4.1
Series:               oldpc, 12 interleaved runs per arm, 05:40:02-05:49:22, quiet (alone); machine CPU 16.1-18.2 % per
                      run; otherBusy: the job's python and MsMpEng.exe 5-7 s in 10 of 24 runs (5 per arm)
Result:               pgo 4.189 s/turn (sd 0.021, cv 0.49 %, 4.161-4.224, 95 % CI 4.176-4.202)
                      noa 4.041 s/turn (sd 0.018, cv 0.44 %, 4.008-4.067, 95 % CI 4.030-4.053)
                      noa - pgo = -0.1479 s/turn = -3.53 % (95 % CI -0.1643 .. -0.1316), detectable ~0.022 s
Per turn (s):         pgo 350 4.381, 351 4.220, 352 4.634, 353 3.683, 354 4.027
                      noa 4.228, 4.067, 4.475, 3.543, 3.893 (every turn 3.3-3.8 % less)
Boot + load:          pgo 2.56 s, noa 2.53 s
Memory:               peak working set 220 / 219 MB
Correctness:          statscmp of round 1: noa = pgo IDENTICAL (15 tables, 56,752 rows)
```

Every one of the 12 rounds has noa faster (by 3.0-4.2 %); the clean rounds 1-4 of job 8eb0 said -3.62 %, the same. The
pin arm is 0.7 % slower than 0911's G (4.189 against 4.159 s/turn, 2026-11-29); Defender's 5-7 s in some runs of both
arms is the likely part of it `[I]`; the comparison is only inside this set.

## 5. Reading `[L for the numbers; I for the reading]`

- **What the asserts cost the shipped DLL:** 4.75 % of a late AI turn on L (0.11 s of 2.33 s), grade A, and
  3.53 % on G (0.15 s of 4.19 s), grade A (section 4.3). That is more than the one site 0911 named
  (`checkValidAccess`, 3.0 % / 1.5 % self): the other ~2,100 `ASSERT` sites each test a condition and keep a static flag,
  and the DLL is 1.88 MB (9.8 %) smaller without them, so more of the hot code fits the caches. Which of those parts
  gives how much was not separated (no profile of the noa arm was taken).
- **L gains more than G**, as 0911's `checkValidAccess` share (3.0 % on L, 1.5 % on G) predicted: L has 21 majors, and
  `GET_PLAYER` (with its assert) is called per pair of players in diplomacy and per player in many loops.
- **No game changes** (G, L, S identical), so the define is a pure cost/benefit question, not a correctness one.
- **What the define buys** (section 1): the player's "An error in the code has occurred ... please report" box for a
  failed `ASSERT` (continue or exit), the network-game chat report of it, the box and `CvAssert.log` line of a failed
  `PRECONDITION`; and, for this project's tools, every statistics-logger error (`SqliteLogger.cpp` reports them only
  through `ASSERT`) and every check that reads `CvAssert.log` (`hostruns.py`'s `sqliteLoggerFailures`). Upstream ships
  its release DLL with the define (it is in build_vp_clang.py's release defines, which build.py copies), so a 64-bit
  DLL without it would send upstream fewer reports than the 32-bit one for the same faults.
- **Ways between all and nothing** (not measured; for the MC and the owner if the cost matters): keep the define and
  make only the hottest accessor asserts cheaper (for example `CvEnumMap::checkValidAccess`, whose null test the
  following access would fault on anyway), or compile the asserts out only in named hot headers. Each would need its
  own build, identity and series; the full-off number above is their upper bound.
- This measurement decides nothing (the ticket's words): the choice is the MC's and the owner's.

## 6. Commands

For the runbook (runbook.md is not in this ticket's touches; for the MC to add, section 1.8 "a build without a define of
the release line" and section 5 next to 0911's line) `[L, 2026-11-30]`:

```
### A release-line DLL without one of build.py's PREDEFS (here VPRELEASE_ERRORMSG), with its own PGO profile (0966)
bash perf/evidence/0966/src_0966.sh                    # plain source copy of 79e4e8100 in C:/c5-64bit-work/0966, seconds
python -I perf/quietlock/quietlock.py run --who <t> --what "..." -- python -I -X utf8 perf/evidence/0966/build0966.py \
    --config release-pgo --compile-only --src <src> --stubs <stubs> --out <out> --shorten --jobs 8
    # ~4 min: the pin profile's match count (build-summary.json pgo_diagnostics, pgo_retrain)
python -I perf/quietlock/quietlock.py run ... -- python -I -X utf8 perf/evidence/0966/build0966.py --config pgo-instr \
    --src <src> --stubs <stubs> --out F:/c5-64bit-work/<t>/instr --shorten --jobs 8           # 7 min, one LTO link
bash perf/evidence/0966/train_build.sh   # train.py G,L,S with --lock in the work folder (2 min), check_profile
                                         # (findings read, not a stop), release-pgo with --profile-unlocked (8 min)
python -I -X utf8 perf/evidence/0966/inputs0966.py write       # hashes into inputs.json; commit (the job runs HEAD)
python -I -X utf8 perf/evidence/0966/submit0966.py --host oldpc --name "<t> smoke" -- --smoke            # ~3 min
python -I -X utf8 perf/evidence/0966/submit0966.py --host oldpc --name "<t> series" --quiet --expect-min 35 -- --runs 12
python -I -X utf8 tools/testbed/tb.py --host oldpc fetch <job> --out C:/c5-64bit-work/<t>/oldpc-<job> --all
python -I -X utf8 perf/tbjobs/analyze.py C:/c5-64bit-work/<t>/oldpc-<job>/out/G --ref pgo      # and L
```

TRAPS `[L, 2026-11-30]`:
- `build.py` has no option to drop a define; `build0966.py` loads it as a module and edits PREDEFS in its own process.
  `CL`/`_CL_` would also reach clang-cl but are not recorded in `build-summary.json`.
- `train.py` rewrites the repository's `tools/x64-dll/pgo/pgo.lock` unless `--lock` names another file: always pass
  `--lock <work>/<name>.lock` for a measurement profile.
- `perf/tbjobs/series.py` with `--game spec:...` (a new game) fails on every run since ticket 0488: `SpecRun` starts the
  host with `subprocess.Popen`, and `hostruns.Run.finish` reads `p.jobcap` (`AttributeError: 'Popen' object has no
  attribute 'jobcap'`). `job0966.py` sets `p.jobcap = None` in its child; the fix in series.py (start SpecRun's host
  with `hostruns.jobcap.popen`, or set the attribute) is a tooling follow-up for the MC.
- `hostruns.Run.finish` counts statistics-logger failures ("SqliteLogger:") in `CvAssert.log`; the statistics logger
  reports every SQLite error through `ASSERT(false, "SqliteLogger: ...")` (`SqliteLogger.cpp`:37, 172, 322, 344, 428, 456,
  502, 514 [C]), so a DLL without asserts neither logs nor shows them and that check sees nothing in such an arm. The
  same holds for every test tool that reads `CvAssert.log`: the asserts are also the test harness's error detector.

## 7. Not verified

- The two arms differ in two ways: the define, and the profile (each arm its own, trained on the same three windows by
  the same tool). How much two trainings of one source differ in speed (the profile's run-to-run noise) was not
  measured; a pin arm built with a second training of the pin's profile would bound it.
- Where the 4.75 % comes from inside the DLL (the accessor asserts, the other sites, the smaller code): no profile of
  the asserts-off arm was taken.
- Only the release-pgo configuration and only headless AI turns; the client (EXE, proxy, server's renderer) was not
  timed, and the 32-bit DLL's asserts were not measured.
- Identity over three windows only (G 5 turns, L 10, S 50); an `ASSERT` with a side effect in code these windows do not
  run would not show.
- The player's turn has statistics logging off (VP 5.5 ships `SQLITE_LOGGING` 0; turn-time-now.md 4.1); both arms here
  run with it on, as every test does (D35).
