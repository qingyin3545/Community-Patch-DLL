# Clean-room rewrites of the closed-library replacements (D332)

Decision D332 (2026-11-29, `research/07-architecture-decisions/decision-log.md`): the x64 replacements of the game's
closed libraries (`tools/x64-dll/cvgamedatabase`, `tools/x64-dll/cvlocalization`, `tools/x64-dll/closedlib-stubs`)
were written from a decompile or disassembly of the game's 32-bit DLLs and the SDK's binary libraries; they are
rewritten clean-room. D83 now also covers the game's DLLs and the SDK's binary libraries: no shipped or exported code
is written from a decompile or disassembly of them.

This note records the process, who saw what, where each kit and transcript is, and the A/B results. It quotes none
of the old code. Tickets: 0931 (CvGameDatabase), 0932 (CvLocalization), 0933 (closedlib-stubs). Each ticket adds its
own section below.

## 1. The process

1. **Step 1, spec writer** (any agent; may read the old sources, their notes and the research). Writes, outside the
   repository, `C:/c5-64bit-work/cleanroom/<ticket>/kit/`: `SPEC.md` (interfaces from the published headers,
   observable behaviour per input class, error and edge behaviour, the layouts the formats force with the reason,
   test vectors from black-box runs of the closed library; no code, pseudocode, control-flow order, internal helper
   structure, variable names or addresses), the published headers unchanged, the black-box A/B harness with every
   comment citing a decompile, disassembly, address or the old implementation removed, a build script, and
   `README.md` (what the implementer may read, how to run the A/B). Also the list of repository files the new code
   replaces. Hand back for the MC's kit review.
2. **Step 2, implementer** (launched by the MC; a fresh agent that never saw the old sources or notes). Works only in
   `C:/c5-64bit-work/cleanroom/<ticket>/impl/` with only the kit until the A/B passes. Its transcript is kept in
   `C:/c5-64bit-work/keep/cleanroom/<ticket>/` as provenance evidence.
3. **Step 3, replacement** (any agent). The new sources replace the old ones wholesale (old files removed, not
   edited; git history keeps them); each new file carries the D332 header line; builds, the A/B, the library's own
   tests, a D164 identity check at turn 50 and one product-path launch.

Review rules the MC gave while reviewing the 0932 kit (2026-11-29, relayed to 0931): state input -> outcome, never
the old helpers or their call sites; no formulas lifted from old code; limits and buffer sizes measured black-box
(mark `[B]`) or given as "a limit of the implementer's choice, at least N"; no checks that only the old rewrite made;
no internal state names; every vector file carries a dated black-box provenance header; the kit README allows every
file the harness writes.

## 2. CvGameDatabase (ticket 0931)

### 2.1 Step 1 (2026-11-29, impl-0931 on account B; branch task-0931-cleanroom-step1)

Who saw what: the step-1 writer read `tools/x64-dll/cvgamedatabase/` (the old `src/Database.cpp`, README, A/B and
tests), the fork's headers and `research/`. It ran the closed library only as a black box through the kit's
programs. It wrote no implementation; the only build of an implementation it made was of the old sources (and, to
prove the harness can pass, a scratch copy of them with the three D3 guards, in
`C:/c5-64bit-work/0931-specwork/`, outside `cleanroom/0931/`, which holds only `kit/` and later `impl/`).

The kit, `C:/c5-64bit-work/cleanroom/0931/kit/` (`MANIFEST.txt` lists the SHA-256 of every file):

| Path | What |
|---|---|
| `SPEC.md` | the behavioural specification (sections: deliverable, forced layouts and formats, logging rules, Connection, Results, threads, the five deliberate differences D1-D5, vectors) |
| `README.md` | what the implementer may read (only the kit, SQLite and general documentation; the reference DLL only run, never inspected), where to write (`impl/`), how to build and run the A/B and the thread test, the acceptance (A/B release and debug, thread test x64 and x86), the D332 header line |
| `include/` | the 8 published SDK headers of `CvGameDatabase/include/`, byte-identical to the pinned fork commit `ac472986a` (checked against `C:/c5-64bit-work/0895/src-x64-ac472986a`) |
| `closed/CvGameDatabaseWin32.lib` | the reference import library (published in the same repository) |
| `thirdparty/sqlite-amalgamation-3071700.zip` | SQLite 3.7.17, SHA-256 `022ef41b...a924ef30` |
| `build.py` | standalone build of any source folder with the product's flags and defines (same as `build_db.py`, without the lock and reproducibility plumbing); writes only under `--out` |
| `ab/dbquery.cpp` | the existing A/B query program, comments scrubbed (the double-format note no longer cites the decompile) |
| `ab/probes.cpp` | new: 61 black-box probes, one process each, so a probe that crashes the reference is recorded instead of ending the run |
| `ab/run_ab.py` | standalone A/B: export names, dbquery (reference x86 vs candidate x86, candidate x86 vs x64), probes (same comparisons plus exit codes; where the reference crashes, the candidate must not and must match `vectors/probes-candidate/`); `--work` for the scratch databases |
| `tests/count_threads.cpp`, `tests/run_count_threads.py` | the multi-thread Count test (from `tests/`), comments scrubbed (no dump details), runner standalone |
| `vectors/` | reference outputs of dbquery and every probe with exit codes, the candidate expectations for D1-D3 (written by hand from SPEC), the x64 export names (listed from an empty-body build of the header declarations); every file starts with a dated `# Provenance:` line (the harness skips `#` lines where it reads a vector) |

### 2.2 Files the new code replaces (step 3)

Also written to `C:/c5-64bit-work/0931-specwork/REPLACES.txt` (outside `cleanroom/0931/`).


- `tools/x64-dll/cvgamedatabase/src/Database.cpp`: the only source file of `src/`; removed and replaced by the new
  sources wholesale.

Other files in `tools/x64-dll/cvgamedatabase/` that cite the decompile and step 3 must also deal with (not "the new
code", but they would keep the old provenance in the tree): `README.md` (line 6 and the member-by-member section,
the licence line), `build_db.py` (the comment on the compile options cites strings of the closed DLL; strings are not
a decompile, but the comment can point to `PRAGMA compile_options` instead), `ab/dbquery.cpp` and `ab/run_ab.py`
(the double-format comment and EXPLAINED text cite the decompile: replace them with the kit's versions, which also
bring `probes.cpp`), `tests/count_threads.cpp` (the header comment describes the old implementation's internals;
replace with the kit's). The kit's harness needs `--work` on an internal drive (2.4).

### 2.3 What the black-box runs showed (2026-11-29)

Reference DLL `CvGameDatabaseWin32Final Release.dll` SHA-256 `f9563739...96949563` (headless toolkit's game copy,
VP_MODPACK_5_4_8_NEUTRALS), database VP 5.4.8 `bd9b8aa1...addfadd6f`, toolchain clang-cl 19.1.7, MSVC 14.43, release.

- `[L]` The old implementation matches the reference on all 832 tables of dbquery (2 explained lines, D1) and on every
  probe where the reference does not crash. It fails only the new D3 requirement (it crashes like the reference).
- `[L]` Harness check: the old sources plus three guards for D3 (scratch copy in `C:/c5-64bit-work/0931-specwork/old-d3/`, never in the
  kit) give `RESULT: PASS` on the kit's full A/B in release and in debug (dbquery 59,599 lines, 2 explained; 61 probes, 4 explained
  D1 lines, 0 unexplained; export names exact) and the kit's thread test passes (3 rounds x 4 threads, x64). So a
  correct new library can pass, and the A/B has no unexplained noise.
- `[L]` The reference crashes (0xC0000005) on: `SelectAt(..., double)` with any value but 0.0; `CalculateMemoryStats`,
  `StatementCount`, `StatementSQL`, `SetBusyTimeout` on a connection that is not open. It crashes with 0xC0000417 (the
  CRT's invalid-parameter exit) when a logged message carrying SQL text is long (a 600-byte column name in
  `SelectAt`). The kit makes all of these "must not crash" requirements (SPEC D1, D2, D3, D5).
- `[L]` Black-box facts found on the way, all in SPEC: the selection SQL is cut at 1023 bytes; a `Results::Reset`
  after a failed step returns false and leaves the bindings; `TryReset` clears them; `Open` on an open connection
  leaks the first database (its file stays locked even after `Close`); `Release` keeps `SingleQuery`; the copy
  constructor prepares a fresh statement and does not step it; a `$name` parameter does not prepare
  (`OMIT_TCL_VARIABLE`); run failures of `Execute(sql)`-style calls log the message twice, prepare failures once.

### 2.3a MC kit review 1 (2026-11-29, FIX) and what changed

The review (`C:/c5-64bit-work/cleanroom/0931-review-1.md`, kept outside the ticket folder because it names the old
sources) passed the spec text, headers, import library, SQLite, harness, binaries and README scope, and asked for:
(1) the spec writer's work folder and the replaced-files list out of `cleanroom/0931/` (moved to
`C:/c5-64bit-work/0931-specwork/`; MC rule #22966: `cleanroom/<ticket>/` holds only `kit/` and later `impl/`);
(2) `exports-x64.txt` regenerated from a throwaway source with an empty body for every `CvGameDatabaseAPI` member
(same 104 names); (3) the five D1/D2 candidate vectors rewritten by hand from SPEC (they had been the output of a
harness-check build of the old code); (4) the README provenance clause no longer names an earlier implementation;
(5) "(SQL IN comparison)" dropped from the foreign-key rule (no probe separates IN from =); (6) MC ruling: the memory
report of `CalculateMemoryStats` need not match byte for byte. SPEC 4.12 now lists the 16 figures in order and leaves
the wording free (no digits outside the figures); the A/B compares the number of figures and the last one (the
prepared-statement count); dbquery and the probes mark the report by a flag set around the call instead of by its
heading text.

### 2.4 Pitfalls (each cost time on 2026-11-29)

- **Scratch databases on F: (USB SSD) are about 500 times slower**: every autocommit write waits for the disk. One
  probe took 1 min 42 s on F: and 0.22 s on C:; a full probe pass did not finish in 15 min. `run_ab.py --work` puts
  the database copies and probe scratch on C: while build output stays on F:.
- **Argument evaluation order**: `dbquery.cpp` prints several library calls as arguments of one `printf`-style call;
  clang-cl evaluates them right to left, so such lines show calls out of order (both libraries alike, so the A/B is
  unaffected, but a reader of the vectors is misled). The first probe version had the same fault; `probes.cpp` now
  sequences its calls. `dbquery.cpp` keeps its lines (vectors unchanged) and says so in its header.
- The A/B of the kit (both architectures built) takes about 4 to 6 minutes on the workstation; the probes alone
  about 3 minutes (the busy probe waits on purpose).

### 2.5 Step 2 (2026-11-29 16:00-16:20 EST, launched by the MC; provenance copied from `impl/REPORT.md`)

(Replaced 2026-11-29 by step 3: "Not started at the hand-back of step 1.")

Implementer: a fresh Opus subagent with no repository context and the clean-room rules in its prompt (prompt kept as
`C:/c5-64bit-work/keep/cleanroom/0931/prompt-template.txt`), working only in `cleanroom/0931/kit/` (read) and
`cleanroom/0931/impl/` (write). Transcript: `C:/c5-64bit-work/keep/cleanroom/0931/transcript-step2.jsonl`, SHA-256
`c79682bee32bb66cba9cf744d0dc2092e2a3521bf7c7ca8e7ce944dc5c0d042e` (with `agent-a10d54081152073bd.meta.json`). The MC
audited every tool call: paths only inside `kit/` and `impl/` (plus the agent's own tool-output spill file), 17
commands, none touching git, the repository, the old sources, the spec work folder or a disassembler.

Files it wrote (`impl/src/`, each with the D332 header line): `DbInternal.h`, `DbInternal.cpp`, `Connection.cpp`,
`Results.cpp`. Its runs: `kit/build.py` x64; `kit/ab/run_ab.py` release and debug: `RESULT: PASS` (exports x86 and x64
complete; dbquery 59,599 lines, 2 differing lines = D1; x86 = x64; probes 61 x 3, 4 differing lines = D1; the 9
reference-crash probes do not crash and match `vectors/probes-candidate/`; memory report 16 figures); thread test 5
rounds x 4 threads x 2 s for x64 and x86, release and debug, 0 wrong counts. All four builds clean under `/W4 /WX`, 104
exports, no `sqlite3_*`.

Free choices it made where no vector decides (from its report): memory figures 9-15 mapped to SQLite counters of its
choice; `Open(NULL)` opens `":memory:"`; the foreign-key check against the parent's primary key or rowid, in child rowid
order; `GetBool` tests the 64-bit value; out-of-range getters return defaults without calling SQLite;
`Count(bCache=false)` reuses a held count statement; `Open` on an open connection leaves the old handle; a
per-connection recursive lock in a table keyed by the connection's address (never freed); messages as `std::string`,
never cut (D5 satisfied by not cutting).

### 2.6 Step 3: the swap-in (2026-11-29 16:26-17:35 EST, impl-0931s3 on account B, branch task-0931-step3)

Who saw what: the step-3 agent read the kit, the new sources, the ticket, this note and the earlier README/harness
files it replaced; it did not read the old `src/Database.cpp` (removed with `git rm`, not edited).

Repository changes (`tools/x64-dll/cvgamedatabase/`):

| Path | Change |
|---|---|
| `src/Database.cpp` | removed (git history keeps it) |
| `src/DbInternal.h`, `src/DbInternal.cpp`, `src/Connection.cpp`, `src/Results.cpp` | copied unchanged from `impl/src/`; SHA-256 `0720337f...02988306`, `b0e6d509...0a2c3ff5`, `b972eb72...6faf730`, `8145fbf4...2adb7` (identical to impl) |
| `build_db.py` | still compiles every `src/*.cpp` (no list to change); docstring and the compile-options comment now cite `PRAGMA compile_options` of a black-box run (probe `sqlite_build`) instead of strings of the closed DLL |
| `ab/dbquery.cpp`, `ab/probes.cpp`, `tests/count_threads.cpp` | the kit's versions (scrubbed comments; `probes.cpp` new) |
| `ab/vectors/exports-x64.txt`, `ab/vectors/probes-candidate/*.txt` | from the kit's `vectors/` (their provenance headers kept). Not brought in: `dbquery-reference-x86.txt` (29 MB) and `probes-reference/` (outputs of the closed library: the repository's A/B runs the closed DLL live and needs neither) |
| `ab/run_ab.py` | the kit's comparison logic (probes, `REFERENCE_CRASHES`, the two D1 `EXPLAINED` entries, export check against `exports-x64.txt` and for `sqlite3_*`, memory report by figures, `--work`, `--only`) on the repository's plumbing (`build_db.py` with the checked `--src`, the release descriptor's game folder and database, the 0856 no-descriptor warning); labels `closed`/`ours` |
| `tests/run_count_threads.py` | docstring only (no dump or old-implementation details); `--src` and `--expect` kept |
| `README.md` | rewritten: provenance, results, SQLite options from the probe, the differences D1-D5 as black-box behaviour; the member-by-member section of the old implementation removed |

Results (all 2026-11-29, workstation, pin ac472986a headers from the plain copy `C:/c5-64bit-work/0895/src-x64-ac472986a`,
clang-cl 19.1.7, MSVC 14.43, VP 5.4.8 test database `bd9b8aa1...`, closed DLL `f9563739...96949563`):

- `[L]` repository `ab/run_ab.py --config release` (output `F:/c5-64bit-work/0931s3/ab-rel`, work on C:): `RESULT: PASS`.
  Exports: x86 104 (missing 0, extra 0), x64 104 = `exports-x64.txt`, `sqlite3_*` 0. dbquery closed vs ours x86:
  59,599 lines each, 832 tables, 45,602 rows, 539,368 cells, 2 differing lines (D1), 0 unexplained; ours x86 vs x64: 0
  differing lines. Probes: 61 x 3 builds, 4 differing lines (D1), 0 unexplained. New x64 release DLL SHA-256
  `73e32778d9daa41b2267f6998c27b1abc6506485a2c02c23a232d8921a6faea4`.
- `[L]` the same with `--config debug` (`F:/c5-64bit-work/0931s3/ab-dbg`): `RESULT: PASS`, the same counts.
- `[L]` `tests/run_count_threads.py` (4 threads x 2000 ms x 5 rounds): x64 and x86, release and debug: PASS, 0 of 5
  rounds failed each.
- Builders of the sources (runbook 2.10; `tools/exebuild/compiled_by.py` names only `build_db.py`, whose callers are
  `build_all.py`, `cvgamedatabase/ab/run_ab.py`, `cvlocalization/ab/run_ab.py`, `perf/speedkit/defineoff.py`;
  `build_loc.py` and `smoke-host/build_host.py` link its import library): `[L]` `build_all.py --config debug --offline`
  (`C5_RELEASE=Release-5.5`, `C5_RELEASE_TEST_DB` = the 5.5 test database; MC-B: debug, no LTO) `build_all: OK in
  1176 s` (stubs 645 s, cvgamedatabase 65 s, cvlocalization 31 s, dll 177 s, host 70 s, smoke 186 s; the smoke loads the
  5.5 database through the new library: "Supporting 22 major civilizations", "Release-5.5-40-gac472986a8 Copy"),
  output `F:/c5-64bit-work/0931s3/deps-debug`; `cvlocalization/ab/run_ab.py --config release` (builds the new library
  x86 and x64 and runs the closed and our CvLocalization over it): `RESULT: PASS` (its own explained differences only;
  ours x86 = x64 in every section), `F:/c5-64bit-work/0931s3/locab-rel`. `defineoff.py` was not run: it calls
  `build_db.py --arch x64 --config release` with the same arguments the A/B's release build used, then an LTO link of
  a fork branch (no LTO without MC-B's word). A release `build_all` (LTO) was not run.
- `[L]` D164 identity, headless (`run_server.py`, `C5_RELEASE=Release-5.5`, the fixed-seed Standard spec
  `continents-standard-fixed-seed.json`, turns 0 -> 51, compared 0..50 by `perf/evidence/0438/idtrace.py`): two copies of
  0914's release layout `F:/c5-64bit-work/0914/srv/bin` (game DLL `3dfbcfd9...`, server.exe `902c46d0...`) that differ
  only in `CvGameDatabase_x64.dll`/`.pdb` (old `9c37b39e...` against new `73e32778...`): both runs `result: passed;
  turns 0 -> 51`, Lua errors 0; **IDENTICAL**, 16 tables, 20,440 rows compared (20,439 in the 15 per-turn tables, the
  same count per turn). Output `F:/c5-64bit-work/0931s3/ident/` (`idtrace.txt`, `layout-hashes.txt`). The runs' wall
  times (autoplay 49.0 s old, 61.4 s new) are not a measurement: the workstation was loaded (a `build_all` and other
  teams' builds ran at the same time) and no timing is taken there (D106); the library's speed is not verified.
  Script: `C:/c5-64bit-work/0931/scripts/ident_0931.sh` (scratch).
- `[L]` product path on `c5h-55-mpk` (C:, VP 5.5 modpack form, EXE build 26577625), MC-B's grant 16:3x-17:15, 16:46-16:54:
  the layout laid by `server/evidence/0865/laympk.py prep` (bin = 0914's release layout with only the clean-room
  `CvGameDatabase_x64.dll`/`.pdb`; proxy `F:/c5-64bit-work/0895/srv/proxy/bin`, same pin and deps; composite
  `C:/c5-64bit-work/0895/shell-build`), helper on; a copy of `keep/vp55-saves/MPK55-STD-T0019.Civ5Save` (`fefe04b7...`)
  as `IMPL0931S3-MPK55-T0019` loaded hidden at turn 20, then `turns.py end` + `wait` three times: turns 21 -> 22 -> 23 ->
  24 (one end before the scripted three made 20 -> 21), about 3 s each, server.exe alive, no box, server.log: "write
  recording installed: 21 of 23 import slots of CvGameDatabase_x64.dll hooked, 45 imports in all, 0 not covered".
  `cli.py stop` rc 0, leftovers clean, `laympk.py restore` ok (provision verify ok), the save copy removed by hash, the
  instance released 16:54. Logs: `C:/c5-64bit-work/0931/pp2/` (collect) and `C:/c5-64bit-work/0931/pplive/server.log`.

Pitfalls of step 3 (each cost time on 2026-11-29):

- `server/evidence/0600/lay.py prep` on a modpack instance fails after `set-proxy` has already run (it copies the
  helper to `<user>/MODS/(1) Community Patch/`, which a modpack instance does not have), leaving the instance proxied:
  run `server/evidence/0865/laympk.py restore` with the same `--work` (it restored cleanly here), then `laympk.py prep`
  in a new work folder. Use `laympk.py` for every `profile modpack55` instance.
- 0914's server layout was built with `--no-proxy`; a product-path lay needs a `build_server.py` out with
  `proxy/bin`: 0895's `F:/c5-64bit-work/0895/srv` is at the same pin with the same deps.
- A fresh worktree has no `tools/harness/native/bin` (runbook section 0 trap): the first launch failed with
  `bg_helper32.exe is missing`; build it first.
- `turns.py wait` needs the turn the wait starts from as a positional argument (`turns.py wait --instance I <turn>`).

After this merges: 0932's kit `deps/` holds builds of the old CvGameDatabase; they are to be rebuilt from the new sources
(the MC's note on the ticket). Files outside this ticket's touches that still name `src/Database.cpp` (a dead path now;
the behaviour they describe holds for the new library unless noted): `server/src/feed/srv_feed_dbcopy.h` line 12 (the
busy handler's 30 x 2 ms retries: the new library has the same, `Connection.cpp`), `research/03-dll-engine-boundary/
proxy-design.md` 20a (the 0165 lock: the new library keeps the guarantee with per-connection locks),
`research/03-dll-engine-boundary/upstream-fix-batch-2.md`, `research/06-tooling-and-workflows/d10-save-identity-test.md`.
