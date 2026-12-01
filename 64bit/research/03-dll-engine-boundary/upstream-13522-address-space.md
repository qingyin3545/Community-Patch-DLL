# Upstream #13522 (shared zero block for empty 2D database tables): what it does for our routes, measured

Ticket 0461 (account B, 2026-11-17). Follows `upstream-fix-batch-1.md` section 3 (one-off 9020: the PR read, the
writer check, a measurement plan) and `upstream-fix-batch-2.md` 2.8 item 3 (one-off 9075: "worth a measurement ticket
for i0"). Scope: whether the PR applies to the stock route (the 32-bit `-ia` pin DLL in the 32-bit EXE) and to the
product path (the proxy in the EXE, the DLL in the 64-bit server), one A/B measurement on a test machine, and a
recommendation for the next pin batch.

## 1. What the PR changes [C, PR text and diff read 2026-11-17]

- **State**: open, head `85b2e7bc4` on base `ac3b46ec2` (after 5.4.8), last updated 2026-10-31; two review comments,
  no review decision. Fetched into the fork clone as `refs/pr/13522` (no branch, nothing pushed). The diff
  `ac3b46ec2..85b2e7bc4`: 11 files, +269 lines, SHA-256 `2B6E80B4...58E5` (19,816 B, kept as
  `F:/c5-64bit-work/0461/pr13522-ac3b46ec2-85b2e7bc4.patch`).
- **Mechanism**: `CvDatabaseUtility::Initialize2DArray` gives every database entry a dense `[rows][columns]` block
  for each of 92 yield tables (building, belief, policy, trait, corporation, event choice, improvement, feature,
  terrain, tech, unit). The PR calls a new `CvDatabaseUtility::Share2DArrayIfZero` at the end of the 12
  `CacheResults` functions that fill them: a table whose values are all 0 is freed and pointed at one shared,
  reference-counted all-zero block of the same shape. The shared block is made with `VirtualAlloc` (zeroed pages; only
  the row pointers are written) and then set `PAGE_READONLY` with `VirtualProtect`, so a later write through a shared
  table faults at once instead of changing every entry that shares it. `SafeDelete2DArray` releases one reference;
  the last one frees the block.
- **Values**: the shared block has `Initialize2DArray`'s layout (row pointers, then rows), so every read returns the
  same value as the dense zero block, row-pointer getters included. No save-format change, no game-result change
  expected (the PR's 64-bit check: 0 mismatches over 91.8 million values; reviewer JohnsterID: game state equal to
  master on the turns compared).
- **Upstream's numbers** (not ours): PR author, VP + EUI files: 44.7 MB dense, 41.5 MB freed; VP + 24 mods: 389 MB
  freed. Reviewer JohnsterID on the 32-bit DLL (VC9 Release, huge map, 12 AI, CP + VP only): private bytes about 48 MB
  lower at the first turn after loading a turn-100 save, about 55 MB lower 30 turns later; right after loading a
  turn-150 save free address space +46 to +48 MB, largest free block +53 to +56 MB, committed -42 MB; after 15-30
  turns of play the free address space was the same as master's while committed stayed 45-55 MB lower (the CRT heap
  keeps the freed blocks reserved and reuses them). Reviewer schnetziomi5 proposed a lazy variant (allocate a table only
  on its first non-zero write) and `const` members; not in the PR.

## 2. Does it apply to our routes [C unless marked]

- **Cherry-pick onto the pins**: `git merge-tree --write-tree --merge-base ac3b46ec2 <pin> 85b2e7bc4` (a simulated
  cherry-pick of the single commit) is clean on the i0 pin `26234371e` and on the x64 pin `04b1211b8` (2026-11-17).
  `git apply` of the PR diff onto `git archive 26234371e` + `ia-ee893bc18-440878983.patch` is clean (arm B below).
- **Writer check on the current i0 pin** (the 9020 script's method, on the pin + ia + PR tree): the 55 member names the
  PR shares are written 96 times, all inside a `CacheResults` function, as on 5.4.8 and on the PR's base. So the pin
  batches since 9020 (batch 1, batch 2, the -ia instruments) added no writer [C, regex over `CvGameCoreDLL_Expansion2/
  *.cpp`; writes through a returned row pointer are not covered by the regex; the PR's own check says the 22 row-pointer
  getters only read].
- **Stock route** (the 32-bit DLL in the 32-bit EXE): applies. These tables live in the DLL's heap inside the EXE's
  4 GB (LARGEADDRESSAWARE) address space, which is the stock route's main crash limit (`upstream-fix-batch-2.md` 2.8;
  9074's Marathon T1100 failures, `research/08-performance/marathon-stress-t2000.md` 4.1). Measured in section 3.
- **Product path**: the DLL runs in the 64-bit server, where address space is not short; the PR would still cut the
  server's commit by the freed tables (8-byte row pointers there, so somewhat more than in 32-bit) [I, not measured].
  The proxy in the EXE builds no database tables: `proxy/` has no `CvDatabaseUtility`, `Initialize2DArray` or
  `CacheResults` (grep, 2026-11-17), so the EXE's address space on the product path is unchanged by the PR [C].

## 3. Measurement

**Builds.** Arm A = the pin's instance-aware build `i0ship-26234371-ia` (SHA-256 `3C2F47DA...A06C`, 17,475,584 B,
`deps/i0.lock` `instance`; what the testbed instances carry). Arm B = the same recipe plus the PR: `git archive
26234371e`, `git apply` of `ia-ee893bc18-440878983.patch`, `git apply` of the PR diff, version stub
`Release-5.4.8-39-g26234371e+ia440878983+pr13522-85b2e7bc4 Copy`, `build_vp_clang.py --config release` (clang-cl
19.1.7, LTO; 2026-11-17 02:19-02:27 EST on the workstation under `quietlock.py run`): SHA-256 `692DD774...AA1F`,
17,478,656 B (+3,072 B), kept in `F:/c5-64bit-work/0461/armB/` (with its PDB) (build script
`server/evidence/0461/build_arm_b.py`; not repeatable byte for byte, as every 32-bit build). A was not rebuilt:
the two builds differ also in the embedded source path and build time (`headless-and-parallel-testing.md` 6.1b), which
does not move memory by megabytes.

**Job.** `tools/testbed/jobs/addrspace_ab.py` (new, this ticket): for each arm in an interleaved order, the arm's DLL,
the save `TB-HUGE_0350` (Huge Continents, turn 350, SHA-256 `C499D3C6...88C3`; testbed database `BD9B8AA1...DD6F`), and an address-space trace of the 32-bit
process every second with `shell/tools/addrspace.py` (private bytes, committed, reserved, free, free below 2 GB, the
largest free block). Two modes: in the game (`--headed`: set-dll in the job's instance, launch, in game, snapshots at
load and after each group of AI turns, stop, restore by hash) and `--headless` (the 32-bit headless host c5h through
`hostruns.py`, AI logging off, the save continued to `--to-turn`). Summary: `server/evidence/0461/summarize.py`.

### 3.1 Headless host (c5h), oldpc, 2026-11-17 [L]

oldpc had no logged-on session from at least 02:03 EST, so headed jobs were held; the DLL side was measured first in
the 32-bit headless host, which loads the same DLL, database and save without the EXE. Job `20261117-023038-bbe0`
(02:30-02:41 EST; GPU driver 32.0.16.1088 since 01:40, not relevant to a headless run), order A,B,B,A,A,B, turn 350 ->
360, one sample per second; evidence `server/evidence/0461/headless-20261117-023038-bbe0/`, summary
`server/evidence/0461/headless-summary.txt`. Mean of 3 runs per arm (sd, range):

| point | metric | A (pin -ia) | B (+ #13522) | B - A |
|---|---|---|---|---|
| after load (last sample before play) | private bytes | 271.0 MB (sd 23.9) | 228.1 MB (sd 24.6) | **-42.9 MB** |
| | free address space | 3635.7 MB | 3683.0 MB | **+47.3 MB** |
| turn 360 (10 AI turns later) | private bytes | 339.1 MB (sd 24.5, 322.8-367.3) | 269.1 MB (sd 3.3) | **-70.0 MB** |
| | free address space | 3565.7 MB | 3627.5 MB | **+61.7 MB** |
| whole run | peak private (tbmon, 0.5 s) | 368.0 MB (366.2-369.9) | 315.3 MB (312.9-319.3) | **-52.7 MB** |
| | min free address space | 3535.2 MB (3534.0-3536.2) | 3624.1 MB (3624.1-3624.2) | **+88.9 MB** |
| | seconds per AI turn | 7.3 | 7.3 | 0.0 |

- The saving at load matches upstream's count for CP + VP (41.5 MB) and JohnsterID's EXE numbers at load (+46 to
  +48 MB free) [L]. The "after load" point is noisy (sd 24 MB in both arms): it falls on whatever sample preceded the
  first turn; the ranges of A and B overlap there, the means differ by the expected amount. At turn 360 and over the
  whole run every B run is better than every A run (ranges apart).
- In the headless host the free-space gap did **not** close over 10 turns (+62 MB at turn 360, +89 MB at the run's
  worst point), unlike JohnsterID's EXE runs, where free address space was equal to master's after 15-30 turns. The
  host's heap is not the EXE's, so this does not settle the EXE question [I].
- **50 turns** (job `20261117-024419-e245`, 02:44-03:13 EST, order A,B,B,A, turn 350 -> 400, one sample every 2 s;
  evidence `server/evidence/0461/headless-20261117-024419-e245/`, summary `headless-50turns-summary.txt`) [L]. At each
  ten-turn checkpoint, mean of 2 runs per arm (every run of an arm within 1 MB of the other except B's free space, sd 11):

  | turn | private B - A | free address space B - A |
  |---|---|---|
  | 360 | -43.7 MB | +47.3 MB |
  | 370 | -54.3 MB | +39.4 MB |
  | 380 | -52.1 MB | +39.4 MB |
  | 390 | -51.9 MB | +39.4 MB |
  | 400 | -53.5 MB | +39.4 MB |

  So in the headless host the saving holds for 50 turns: about 52 MB less private memory and 39 MB more free address
  space; the heap did not hand the freed space back to later allocations within that time, contrary to what
  JohnsterID saw in the EXE. Whole-run extremes say little here: B's highest private and lowest free sample came after
  the turn-400 checkpoint, in the host's teardown (s 427 of 429, the moment of the exit crash below), and A's came during play
  (s 155 and 300 of 431); tbmon's 0.5 s peak private is -49.8 MB (A 387.4, B 337.6). The 2 s trace's "load" point
  is not usable in this job (one A sample fell inside the load). Turn time 8.3 s per AI turn in both arms.
- The largest free block in c5h is the untouched region above 2 GB (about 1.9 GB) in both arms: it says nothing here.
  In the EXE the largest block is the number that matters (the stock route's crashes end at 1-3 MB, upstream #13254;
  9074's T1100 probes 32-45 MB above 2 GB): only the game run (3.2) measures it.
- Turn time is unchanged (7.3 s per AI turn in both arms; not a timing claim, the job was not quiet).
- **Side finding [L]: c5h with the `-ia` pin DLL ends every run with host exit 0xC0000005 after the target turn's
  checkpoint** (11 of 11 runs over the three jobs, both arms: `"failed", "error": "host exit 3221225477"` 1-2 s after the turn-360
  checkpoint). All 10 turns were played and timed in every run, so the measurement stands; the testbed's headless series
  use the plain pin DLL, not the `-ia` one. Cause (ticket 0484, 2026-11-17, [C, dump]): MemoryImports of the `-ia` build
  leaves the allocator import slots pointing into the game DLL, and c5h's `FreeLibrary` at shutdown makes the next allocation
  call freed code; the reports written after it are lost, play outputs are not; fixed in `hostruns.py` with
  `--keep-dll-loaded` (`headless-host.md` section 5). *Corrected 2026-11-17; it read "Cause not investigated (the `-ia`
  instruments at the host's teardown are the first suspect [I])".* Each run also logged one assert, `CvGame.cpp:6003 "Failed to generate diplo response query"`, in
  both arms alike.

### 3.2 In the game (the EXE), oldpc

*(2026-11-29, ticket 0929: measured since; the result of this job is in `upstream-fix-batch-4.md` section 5: at load
private -46.0 MB, free +66.3 MB, largest free block +60.3 MB; after 10 turns -42.9 / +48.1 / +26.8 MB. The paragraph
below is the state of 2026-11-17.)* **Not measured yet.** oldpc was restarted by Windows Update at 02:04 EST (MC, 2026-11-17) and nobody was logged on, so
headed jobs were held. The job is queued as `20261117-031426-7498` (submitted 03:14 EST at commit 0b0c33105, `--headed`,
order A,B,B,A, the save loaded, 30 s rest, a snapshot, then 5 AI turns + snapshot twice; the trace every 5 s; the
instance's DLL restored by `set-dll` and the standard files by hash at the end). The first attempt
`20261117-024112-afc6` was cancelled before it started, to keep one job per queue place while the 50-turn headless job
ran. The MC runs it once the owner logs on to oldpc; read its `out/addrspace_ab.json` with
`python -I server/evidence/0461/summarize.py <file>` (labels `load`, `turns-1`, `turns-2`). It answers the two things
the headless host cannot: the largest free block of the EXE (the stock route's real limit) and whether the EXE's heap
gives the freed space to later allocations (JohnsterID: free equal after 15-30 turns, committed still 45-55 MB lower).

## 4. Recommendation for the next pin batch

MC reading, not a decision [I]:

- **Take #13522 into the next i0 pin batch, on both pins** (`i0-ship` and `x64`, one cherry-pick `-x` of `85b2e7bc4`,
  clean on both, section 2), provided the EXE job of 3.2 shows the same direction (no less free address space or largest
  free block with B at load or after 10 turns). It costs nothing in game results (values identical, writer check holds on
  the pin), nothing measurable in turn time, and gives the stock route about 43-54 MB less private memory and 39-47 MB
  more free address space in the DLL's host with CP + VP alone (3.1), more with mod sets (upstream: 389 MB with 25
  mods). The x64 pin takes it for one source (the x64 branch takes every i0 commit) and saves commit in the server; it
  changes nothing for the EXE on the product path.
- **Checks in the batch**: the save test (`run_d10.py`, x86 = x64; values are read identically, so it should pass
  unchanged); one stock-route game of a few turns on a late save in the EXE (the read-only pages fault at once on any
  write we missed); a grep of every new pin commit for writes to the 55 shared names (`writercheck.py`'s regex, kept in
  `server/evidence/0461/`).
- **Risks**: (a) a future commit of ours or upstream's that writes one of these tables crashes at once (by design; the
  writer check in each batch guards it); (b) upstream may merge a different form (schnetziomi5's lazy allocation and
  `const` members): then replace ours with upstream's at the following pin change, which conflicts only in these 11
  files; (c) the PR is open and unreviewed by the maintainers: carrying it is our choice, not upstream's.
- **Not a reason to wait**: the `-ia` DLL's exit crash in c5h (3.1) happens in both arms and is not caused by the PR.

## 5. Not verified

- ~~The EXE (3.2): the largest free block and private bytes of `CivilizationV_DX11.exe` with each arm; queued, not run.~~
  Measured 2026-11-17 by ticket 0497 (`upstream-fix-batch-4.md` section 5; pointer added 2026-11-29, ticket 0929).
- Game results with B: no save test or game-result comparison was run (the values are read identically by construction
  and by upstream's 64-bit check; the turn times matched to 0.1 s).
- The headless numbers rest on 3 runs per arm (10 turns) and 2 runs per arm (50 turns), one save, CP + VP only, AI
  logging off; larger mod sets were not tried.
- ~~The cause of c5h's exit crash with the `-ia` DLL (3.1).~~ Found by ticket 0484 (`headless-host.md` section 5).
- The x64 server's commit with the PR (the product path's only effect) was not measured.

Files: `tools/testbed/jobs/addrspace_ab.py` (the job), `server/evidence/0461/` (results of both headless jobs,
`summarize.py`, the summaries, and the ticket's helper scripts `build_arm_b.py`, `mergecheck.py`, `writercheck.py` with
`members.txt`; they name the workstation's scratch paths of 2026-11-17).

## 6. The revised #13522 (upstream e789f930d, `Lazy2DArray`) against our pinned form (ticket 0929, 2026-11-29)

Ticket 0929 (account A, impl-0929, branch `task-0929-revised-13522-eval`). On upstream PR #13708 schnetziomi5 proposed a
lazy form of #13522 (point each table at a global zero block from the start, allocate on the first non-zero write,
const members); msw1age rewrote #13522 that way the same day. This section compares the rewrite with the form our pins
carry (5.4.8 pick 71381245e of `85b2e7bc4`; on VP 5.5 the i0 commit **9a28b7cf2**, on both 5.5 pins: i0 8f588d2ea,
x64 79e4e8100).

### 6.1 What the revised PR is [C, fetched 2026-11-29 21:30 EST]

- `refs/pull/13522/head` = **e789f930da69b7c082f9d2acbe95aa25d15706b6** (msw1age, 2026-11-29 12:59 -0800), ONE commit
  on upstream's `Release-5.5` b0bce8c2f (the old 5.4.8-based `85b2e7bc4` is no longer the PR head). 22 files, +350
  -475; `git show` SHA-256 `2d4215db...8e13` (95,509 B; kept outside git at
  `C:/c5-64bit-work/0929/inspect/pr13522-rev-e789f930d.patch`).
- **Mechanism.** A class `Lazy2DArray` (declared in `CvInfos.h`, defined in `CvDatabaseUtility.cpp`) replaces the
  `int**` member of each per-entry yield table (93 fill sites, 56 member names, in building, belief, policy, trait,
  corporation, event choice, improvement, feature, terrain, tech and unit entries). `CvDatabaseUtility::Initialize2DArray(Lazy2DArray&, ...)`
  (same call shape as before) calls `Init(rows, cols)`, which points the table at a zero table shared by every table of
  that shape (a `std::map<pair<rows, cols>, int**>`, allocated on first use with the old dense layout,
  `Initialize2DArray(int**&)`, which is now `static`). `Set(i, j, v)` ignores a 0 while the table has no block of its
  own; the first non-zero value allocates the table's own dense block (same layout) and repoints it. `Add` covers the
  `+=` sites. Reads go through `operator const int* const*()`, so `table[i][j]` and the row getters (now returning
  `const int*`) read exactly as before. The destructor frees the own block (the 93 `SafeDelete2DArray` calls and the
  `NULL` initialisers go); `CvGlobals::uninit` frees the zero tables once (`Lazy2DArray::FreeZeroTables`, after the
  last info container). Private copy constructor and assignment (declared, never defined).
- **Differences from the pinned form that matter to us** [C, by reading both]:
  - No dense block is ever made for an all-zero table, so there is no allocate-then-free at load: the pinned form makes
    every table dense first and frees about 92 % of them at the end of each `CacheResults` (0461: about 45 MB made,
    41.5 MB freed on CP + VP 5.4.8). In the 32-bit EXE the freed blocks stay with the CRT heap (section 1, JohnsterID's
    15-30 turn observation); the lazy form never takes them.
  - **Write protection is by the compiler only.** The pinned form's shared blocks are `VirtualAlloc` pages set
    `PAGE_READONLY`: a missed writer faults at once. The revised zero tables are ordinary heap blocks; a write that gets
    past `const` (a `const_cast`, a C cast) would silently change every table of that shape. Today no such write exists
    (6.2), and `Set` is the only way to write.
  - One-row tables are covered too (the pinned form skipped tables of fewer than 2 rows: their row length cannot be read
    back from the layout), and the zero tables are not reference counted but live until `CvGlobals::uninit`.
  - Per table the member grows from one pointer to four words (16 B on x86, 32 B on x64); with the 93 tables of a few
    thousand entries that is well under 1 MB [I, not counted].
  - The read path is unchanged: the conversion operator is inline and returns the one stored pointer, as the `int**`
    member was read [I, codegen not compared]; the x64 release DLL is 5,120 B smaller (6.3).

### 6.2 On our pins: branches and static checks [C, 2026-11-29 21:3x EST]

Own `--shared` fork clone `C:/c5-64bit-work/0929/fork` (`server/evidence/0929/fork_setup.sh`); local branches, handle
identity (D329), **not pushed**:

| Branch | Base | Commits | Result |
|---|---|---|---|
| `zero-lazy-0929-i0` | i0 pin 8f588d2ea | `git revert 9a28b7cf2` (b60ca0255), `git cherry-pick e789f930d` (1e1c52b05) | clean, no hand edit |
| `zero-lazy-0929-x64` | x64 pin 79e4e8100 | the same: revert ccf6d1a08, pick **0823c18f0** | clean (auto-merge in 6 files), no hand edit |

(`server/evidence/0929/make_branches.sh`.) Static checks on both trees (`server/evidence/0929/sitecheck.py`,
`compare_sets.sh`): 93 `Initialize2DArray` calls outside `CvDatabaseUtility`, every one on a `Lazy2DArray` member (56
names); no `Share2DArrayIfZero` left; no `const_cast` in the PR's diff and none on a table or row getter in the tree; no
subscript write (`m_x[i][j] =`, `+=`, `++`) to a `Lazy2DArray` member; the only `int**` members left are the zero/own
pointers inside the class and five game-state tables of `CvTeam` (not database tables). Every member name the pinned form
shares (94 `Share2DArrayIfZero` calls, 84 file/member pairs) is a `Lazy2DArray` now; the revised form adds
`m_ppiGreatPersonExpendedYieldEraScaling`.

### 6.3 Check 1: every value equal over VP 5.5's whole database [L, 2026-11-29 21:51 EST]

Neither 0461 nor upstream left a compare we could run (upstream's 91.8-million-value check is described in the PR, not
published), so this ticket wrote one. Two local scratch branches add a test-only registry and dump to
`CvDatabaseUtility.cpp` (never pushed; the hunks are `server/evidence/0929/dump-0929-pin.patch` and
`dump-0929-lazy.patch`): every 2D table registers when it is initialised (pinned form: both
`Initialize2DArray(int**&)` overloads, keyed by the member's address, removed in `SafeDelete2DArray`; revised form:
`Lazy2DArray::Init`, removed in the destructor), and at the first `CvGame::doTurn` the DLL writes, in fill order, each
table's shape and every non-zero value, read through the member itself (pinned: the `int**`, shared block or not;
revised: the class's `const int* const*` conversion). Equal shapes, order and non-zero values mean every value is equal.
Builds: x64 `fast` (`build.py --unlocked --config fast`), pin + dump `970967d3...`, revised + dump `22845b29...`, each in
the pin's server layout (0939's `srv/bin`, server.exe `8740c8bf...`). Games (`server/evidence/0929/run_dumps.sh`,
`server/run_server.py`, `C5_RELEASE=Release-5.5`, the descriptor's test database `d27ffe6b...` = CP + VP + EUI of the
5.5 tag): a new game (Continents Tiny fixed seed, 1 turn) and the huge save `VP55-HUGE_0350-B` (`87fbdfec...`, 350 ->
351).

| Game | Tables | Values | Non-zero | Null tables | Pinned = revised |
|---|---|---|---|---|---|
| new game | 10,048 | 10,689,365 | 1,991 | 0 | **IDENTICAL** (12,040 lines) |
| huge save | 10,048 | 10,689,365 | 1,991 | 0 | **IDENTICAL** |

All four dump files are byte-equal (SHA-256 `ba721542...bf32`), so the loaded save reads the same tables as the new
game. 443 of the 10,048 tables hold a value (4.4 %); 14 shapes (rows x 17 yields mostly, two x 8);
`server/evidence/0929/out/check1-*.txt` has the outputs and the shape histogram (`dbcount.py`). At 4 B a value the
dense tables are 42.8 MB of values on VP 5.5 (plus row pointers), the size 0461 and upstream gave for 5.4.8.
Negative tests of the compare (`dumpcmp_negative.sh`): one value changed, one table line dropped -> DIFFERENT (exit 1);
no END line -> exit 2.

### 6.4 Check 2: game identity, x64 release against the pin's release [L, 2026-11-29 21:53-21:57 EST]

Builds: the pin = 0939's plain release DLL of 79e4e8100 (`2f55b11b...`, copied by hash into this ticket's folder); the
revised form = `tools/x64-dll/build.py --src <zero-lazy-0929-x64 worktree> --unlocked --config release --shorten`
(release, LTO, link 330.7 s, peak 9.6 GB, narrowing 799 sites, 0 new; **`8f3055d01a4738f21071c58e6b0330def6f0e1b5cc342c488f4201653a5570f6`,
16,674,816 B**, 5,120 B smaller than the pin's 16,679,936 B; version "Release-5.5-43-g0823c18f0a Clean"). Both in a
copy of the pin's server layout. `tools/x64-dll/pgo/identity.py --sets G,L,S --release Release-5.5` (the PGO identity
windows, seeded or fixed saves; `server/evidence/0929/out/check2-identity.log`):

| Window | Rows | pin = revised |
|---|---|---|
| G `VP55-HUGE_0350-B` 350-355 | 56,752 in 15 tables | **IDENTICAL** |
| L `HI-0771-LC21B55-T200` 200-210 | 64,684 in 16 tables | **IDENTICAL** |
| S Continents Standard fixed seed 0-50 (new game) | 20,249 in 16 tables | **IDENTICAL** |

The row counts equal 0939's pin runs (section 15 of `../08-performance/speedup-p1-pgo.md`). Like with like (D164):
headless x64 against headless x64. The 32-bit side's identity is not run separately: the dumps (6.3) show the DLL
reads the same values, and x86 = x64 is the save test's job at the pin move.

### 6.5 Upstream's own numbers agree with ours [C, PR text read 2026-11-29 22:0x EST]

The revised PR's description (state open, base master, `mergeable_state` clean, 1 commit; schnetziomi5's review comment
of 2026-11-30 00:14 UTC: "Now it looks good to me") counts, on VP 5.5 CP + VP, **443 of 10,048 tables** holding a value
(42.1 MB of 45.5 MB in 32-bit never allocated), the same counts as our dump (6.3), and with 24 more mods 1,349 of 31,536
tables (434.8 MB never allocated). Its tests: clang-cl `-m32` release and VC9 compile; a 64-bit dense-copy compare
over 109.7 million values per pass with 25 mods; a seeded-fault check. It says: **"Not tested: the 32-bit DLL in a
game. I have not measured the heap or the address space for this version either."** That gap is what 6.6 measures.

### 6.6 Check 3: memory

**Method.** Like with like, interleaved pin, revised, revised, pin; memory only (MC #23550: on the workstation, each arm
after a quiet `quietlock.py check` until 23:30 EST, then labelled "workstation, not quiet (memory only)"; private bytes,
commit and address space compared, working set only reported).
- *Product route (the server):* `server/evidence/0929/srvmem.py`: `run_server.py --load VP55-HUGE_0350-B --turns 360`
  with each x64 release DLL in the pin's layout, psutil every 0.05 s on server.exe, phases from the server's own time
  stamps ("loaded game at turn", "turn loop: reached turn"): the peak while the database is cached and the save loads,
  the value right after the load, the peak while 10 AI turns play, and the value at the last turn.
- *Stock route (the EXE):* `server/evidence/0929/exe_ab.sh` on a VP 5.5 mods-form instance (hidden launch): the -ia
  pair of 6.7a in the instance's Community Patch mod (`provision.py set-dll`, back by hash), a copy of the save,
  `frontend.py prepare --mods cp,vp,eui --load`, in game, 30 s, `shell/tools/addrspace.py --json` snapshot; then
  `Game.SetAIAutoPlay(5, active player)` on the main thread (`autoplay.lua`) twice, each followed by 30 s and a
  snapshot; a trace every 5 s (`addrspace.py --csv`); `cli.py stop` with the human-turn hook. 0461's points (load,
  +5, +10 turns), autoplay in place of the testbed's turn ends (VP 5.5's leader screens stall `turns.py`, runbook 3.5).

**A crash on the first try** [L, C, 2026-11-29 22:31 EST]: the driver's test run (run 0, the PIN arm, so today's pin,
not the change) on c5h-55-c crashed while the in-game UI loaded the Huge save: "Game Crash" 0xC0000005 at
`CivilizationV_DX11.exe+0x11F54D` (file offset; VA 0x52014D; EXE build 26577625; read of 0xd9c0d318 in free address
space, through an EXE function called from Lua), below-2 GB free 41 MB, private 2,002 MB. Filed as
`tracker/issues/0956-exe-crash-ui-load-huge55.md` (placeholder, COMMON 26); evidence `F:/c5-64bit-work/0929/crash-run0/`
(full dump). Not root-caused here (D185: open, see the bug). At the fault the process was NOT out of address space
(free 1,354 MB, largest free block 1,293 MB), but below 2 GB only 41 MB were free (largest 10.9 MB): an allocation the
EXE needs below 2 GB is the next suspect [I] (MC #23591). The next three loads of the same save (below) reached the map.

**The EXE (stock route)** [L, 2026-11-29 23:00-23:38 EST, c5h-55-c lent by MC-B until 23:50 (#23603), EXE 26577625,
VP 5.5 mods form + EUI, `VP55-HUGE_0350-B` copy, hidden launch; "workstation, not quiet (memory only)": 5-7 heavy jobs
of other teams registered at each arm]. Runs: 1 pin (-ia `c90f8bc6...`), 2 revised (-ia `1045e5af...`), 3 revised; the
fourth (pin) was dropped to keep MC-B's stop, so pin n = 1. Run 1's +5-turn snapshot was taken at once after the
autoplay end (no 30 s rest: the driver had a parse bug, fixed before run 2). In game after 202-238 s; 5 autoplay turns
176-191 s. MB (`server/evidence/0929/out/exe/summary.txt`):

| Point | Metric | pin (run 1) | revised (runs 2, 3) | revised - pin |
|---|---|---|---|---|
| load (turn 350) | private | 2,049.2 | 2,059.6 / 2,030.5 | -4.1 |
| | largest free block | 1,185.4 | 1,167.0 / 1,223.3 | +9.8 |
| | free below 2 GB | 32.0 | 39.4 / 40.8 | +8.1 |
| +5 turns (355) | private | 2,132.8 | 2,127.0 / 2,121.5 | -8.6 |
| | largest free block | 1,065.9 | 1,049.8 / 1,106.0 | +11.9 |
| +10 turns (360) | private | 2,145.3 | 2,140.1 / 2,146.7 | -1.9 |
| | largest free block | 1,033.9 | 1,049.8 / 1,081.8 | +31.8 |
| | free below 2 GB | 33.9 | 38.7 / 39.5 | +5.2 |
| whole trace | peak private | 2,176.7 | 2,171.4 / 2,166.2 | -7.9 |
| | lowest largest free block | 1,033.9 | 1,033.6 / 1,049.8 | +7.7 |

Reading [L for the numbers, I for the reading]: **no difference beyond the noise**: every revised - pin difference
in private bytes and the largest free block is smaller than the spread between the two revised runs themselves (29 MB
private at load, 56 MB largest block at load). So the revised form keeps the saving the pinned form has over the dense
tables (0497: -43 to -46 MB private, +27 to +60 MB largest block against no #13522, on 5.4.8); it does not add a
measurable one in steady state, which is what the design predicts (both end with the same 443 own tables and one zero
table per shape; the pinned form's extra is a transient dense allocation that the heap reuses). Free address space below
2 GB was 5-8 MB higher in every revised sample (37-43 MB against 30-34 MB): a hint, not a result (pin n = 1).

**The server (product route)** [L, 2026-11-29 23:40-23:53 EST, workstation, not quiet, 5 heavy jobs registered],
`srvmem.py`, huge save 350 -> 360, order pin, revised, revised, pin (`server/evidence/0929/out/srvmem/`). MB:

| Metric | pin (2 runs) | revised (2 runs) | revised - pin |
|---|---|---|---|
| peak private while 10 turns play | 288.6 / 289.4 | 289.4 / 289.6 | +0.5 |
| private at the last turn | 277.3 / 273.6 | 276.3 / 287.5 | +6.5 |
| private right after the load | 171.5 / 152.9 | 192.6 / 138.3 | +3.3 |

The load phase was disturbed (the save loaded in 4 s in run 0 and in 44-58 s in runs 1-3 on the loaded machine, so the
load-point values vary by 50 MB inside each arm); the play peaks agree within 1 MB. **No difference in the server**
either [L]; the dense-then-free transient of the pinned form (about 43 MB on x64 at 4 B a value, plus row pointers) does
not raise the process's peak, which comes later in play. Not measured: the instant right after the database caching
(a counter in the DLL would be needed), larger mod sets (upstream: 434.8 MB never allocated with 24 more mods, where
the transient matters most in 32-bit).

### 6.7 Check 4 and 5: const correctness and the builds

- **Const.** The PR turns 23 row getters (`int* Get...Array(int i) const` -> `const int* ...`) and their six callers
  in `CvCity.cpp` (`GetPlotsBoostedByBuilding`) const; no `const_cast` is added (upstream master and our x64 pin both
  have 26, none on a table or getter: 6.2). Nothing our pins add on top of Release-5.5 (the carried i0 commits, the
  x64 layer, 0902/0926's Lua guards) takes a row as `int*`: the x64 release of 0823c18f0 compiled with 0 errors and 0
  new narrowing sites [C, 2026-11-29 21:44]; the 32-bit build: 6.7a.
- **No save-format change**: the tables are rebuilt from the database at every load and never serialised; the huge
  save loads to identical tables and identical games in both forms (6.3, 6.4).
- **"The DLL's unit tests"**: the fork has none (no test target in `CvGameCoreDLL_Expansion2` or `scripts/`); the DLL-side
  tests we have are build_all's smoke run (the DLL's info counts against the database), the identity windows (6.4) and
  the save test (D10) of a pin move. The smoke run: 6.7a.

### 6.7a The builds and the smoke run [L, 2026-11-29 21:38-22:20 EST, workstation, each through quietlock and the link place]

| Build | Tree | SHA-256 | Size | Notes |
|---|---|---|---|---|
| x64 release, revised | zero-lazy-0929-x64 0823c18f0 | `8f3055d01a4738f21071c58e6b0330def6f0e1b5cc342c488f4201653a5570f6` | 16,674,816 | `build.py --unlocked --config release --shorten`, stubs of `keep/pins-5.5`; link 330.7 s; narrowing 799 (0 new); "Release-5.5-43-g0823c18f0a Clean" (pin's 0939 build: 16,679,936) |
| x86 release, revised | zero-lazy-0929-i0 1e1c52b05 | `f0c09d973f5fdf558c8d7d6798228a03a6c20989ab3d3e7282f1dd92e6a47f67` | 13,479,424 | `build_vp_clang.py --config release` (clang-cl, LTO, link 340.6 s, `server/evidence/0929/x86_rel_linkplace.py`); **0 warnings**; "Release-5.5-30-g1e1c52b05e Clean" (pin's: 13,475,840) |
| x86 release -ia, pin | 8f588d2ea + `tools/release/ia/ia-8f588d2ea.patch` | `c90f8bc63bacb4b80bc0beca76c5524930837c1f75064b2369f88c68bb0fbe24` | 13,804,544 | for the EXE A/B only (Lua channel) |
| x86 release -ia, revised | 1e1c52b05 + the same patch | `1045e5af7276ea46fbd2622ca624498e4fdee4e0e1f7b07eb952e841c187aed5` | 13,808,128 | the same; the -ia patch applies unchanged on the revised tree |
| x64 fast + dump hooks | pin / revised | `970967d3...` / `22845b29...` | | check 1 only (6.3) |

Smoke run (`server/evidence/0929/smoke.sh`: `tools/x64-dll/smoke-host/run_smoke.py` with 0939's smoke host and stubs of
79e4e8100 and the 5.5 test database) on the pin's and the revised x64 release: both rc 0, 43 playable civilizations, 120
minor civs, every info count equal; the two outputs differ only in paths and pointer values
(`server/evidence/0929/out/check5-*`). Trap: `run_smoke.py --host` takes the host's folder, not `smoke_host.exe`
(FileNotFoundError otherwise).
Trap (2026-11-29 [L]): 0766's instruments patch `tools/d10/evidence/0766/ia-b0bce8c2f-0766.patch` (runbook 3.5b) does
not apply on the 5.5 i0 pin 8f588d2ea (CvGame.cpp, Lua/CvLuaSupport.cpp/.h; `git apply -3` finds no blobs in a
`--shared` clone and fails on every file, `server/evidence/0929/ia_apply3.sh`); the pin's own -ia patch is
`tools/release/ia/ia-8f588d2ea.patch` (ticket 0825, `tools/release/iapatch.py` picks it), applied with
`git apply --whitespace=nowarn` (MC #23545).

### 6.8 Pin-move proposal for the MC (after beta 6; not done by this ticket)

Recommendation [I]: move both pins to the revised form at the next pin change. It reads every value the pinned form
reads (6.3), plays identical games (6.4), compiles clean in both toolchains with the stricter const (6.7), needs no save
change, is the form upstream's reviewer has accepted (6.5), and (6.6) does not give back any of the saving. Steps, in the
order the earlier pin moves ran them (0939's for 79e4e8100, `upstream-fix-batch-2.md` section 4.6, and 0914's):

1. **Fork.** Push (MC, after the D329 author check) the two local branches of 6.2 or re-make them on the then-current
   pins with `server/evidence/0929/make_branches.sh` (revert of 9a28b7cf2, pick of e789f930d; both clean today; the
   pick keeps msw1age as author, the revert is ours). Alternatively, when the pins are rebuilt from Release-5.5 anyway,
   carry e789f930d in 9a28b7cf2's place (then no revert). If upstream merges #13522 before the move, take master's
   merge commit instead (D292's credited row becomes a plain upstream base).
2. **Locks.** `deps/i0.lock` and `deps/dll.lock` (commit, describe, the dll fingerprint by `src_fingerprint.py --git`;
   the x64 tree changes 22 files); `tools/release/series/carry.tsv` row 94 (`71381245e ... 85b2e7bc4 #13522`) to the new
   pick and upstream e789f930d; the i0 commit list of `deps/i0.lock` (line "batches 4-5: shared zero block (#13522)").
3. **-ia patch.** `tools/release/ia/ia-8f588d2ea.patch` applies unchanged on the revised i0 tree (6.7a): copy it as
   `ia-<new pin>.patch` with its README row (ticket 0825's rule).
4. **Model, purity, PGO.** `proxy/gen/regen_model.py --write` (the 23 getters are not engine interfaces; expected
   EQUAL [I]); the purity re-audit as 0923 did (the row getters' signatures change); the PGO retrain at the new pin as
   0914/0939 did (runbook 1.8; 22 changed files make the profile stale for the changed functions).
5. **Checks of the move.** The save test (D10, x86 = x64), the identity windows against the old pin (6.4's form),
   the smoke run; the dump compare of 6.3 needs no repeat unless the pick changes.
6. **Export.** Row 17 of `tools/export/evidence/0927/series.tsv` (`17 credit 9a28b7cf2 17-credit-shared-zero-block.txt
   #13522`) names the old pick and its credit text: see 6.9.

### 6.9 Upstream PR #13708 and the note for the owner

- #13708's DLL part (`pr-dll`, D292) carries #13522 as a credited commit, the old form (9a28b7cf2, export row 17). That
  form is no longer #13522: the PR head is now e789f930d, mergeable on master alone, with the reviewer's approval.
  **Recommendation [I]:** at the next pr-dll push (D314, with the x64 push) carry e789f930d in row 17's place with
  its credit text updated (msw1age's PR, schnetziomi5's design), so that #13708 shows the version upstream will review;
  or leave #13522 out through `leave-out.tsv` as D331 did for #13395, since #13522 no longer needs #13708 to land.
  The owner decides (the PR is the owner's, D322). Our pins and pr-dll keep the same tree either way only if the pins
  move as 6.8.
- A note the owner may post (on #13522 or #13708), D95-clean (no internal ids, project names or cherry-pick lines):
  `server/evidence/0929/upstream-note-draft.txt`. Nothing was sent.

### 6.10 Not verified (ticket 0929)

- The EXE A/B has pin n = 1 (run 0 of the pin crashed in the UI load, run 4 dropped for the instance's window) and ran on
  a busy workstation; a quiet n = 2 + 2 (or the testbed's `addrspace_ab.py` on oldpc with the -ia pair of 6.7a) would
  settle the 5-8 MB below-2 GB hint.
- Larger mod sets (where upstream counts 434.8 MB never allocated) and the instant right after the database caching
  were not measured; 0461's pre-#13522 arm was not rerun on 5.5.
- The x86 = x64 save test (D10) on the revised trees, the PGO retrain, the model and purity steps: the pin move's
  (6.8), not run here. The 32-bit identity was not run separately (the dumps of 6.3 are x64).
- The crash of 6.6 (bug placeholder `0956-exe-crash-ui-load-huge55.md`, 0956 at the merge) is not root-caused.
- Nothing pushed to the fork; the branches of 6.2 and the scratch trees live in `C:/c5-64bit-work/0929/fork` (6.8 step 1).
