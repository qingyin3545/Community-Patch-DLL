# CvGameDatabase replacement (issues 1401-1403; clean-room sources since ticket 0931, D332)

An implementation of the closed `CvGameDatabase` library (`Database::Connection`, `Results`, `SingleResult`) over
SQLite 3.7.17, built as a shared DLL plus import library for x64 (the game DLL and the server) and x86 (the A/B
against the closed library). It replaces the 46 logging stubs of issue 1005 (`closedlib-stubs/CvGameDatabase/`,
deleted 2026-11-10).

**Provenance (D332).** The sources in `src/` were written clean-room on 2026-11-29 (ticket 0931): an implementer that
had seen nothing of the earlier implementation worked only from the published SDK headers (`CvGameDatabase/include/`
of the fork) and a behavioural specification drawn from black-box runs of the closed library, until the A/B below
passed. No decompiled or disassembled code was used. The process, the kit, who saw what and the kept transcript are
in `research/06-tooling-and-workflows/cleanroom-closed-libraries.md` section 2. The sources that came before (written
2026-11-10 to 2026-11-14) were removed, not edited; git history keeps them. Confidence marks: `[C]` confirmed by a build
or a file listing; `[L]` verified by running (here: the A/B and the tests).

## Result

- **x86 A/B against the closed library: PASS** `[L]` (2026-11-29, release and debug, `ab/run_ab.py`, pin ac472986a's
  headers). dbquery: 59,599 output lines each, 832 tables dumped completely (45,602 rows, 539,368 cells, every getter),
  plus every error path; **2 differing lines, both explained** (D1 below). Probes: 61, each in its own process, 4
  differing lines (D1), 0 unexplained; on the 9 probes where the closed library crashes, ours does not and prints the
  expected output (`ab/vectors/probes-candidate/`).
- **x86 vs x64 of our library: identical** `[L]` (dbquery and probes, 0 differing lines).
- **Export names** `[C]`: x86 exports every in-scope name of the closed import library and nothing it lacks; x64
  exports exactly the 104 names of `ab/vectors/exports-x64.txt`; no `sqlite3_*` export.
- **Threads** `[L]`: `tests/run_count_threads.py`, 4 threads x 2 s x 5 rounds, x64 and x86, release and debug: 0 wrong
  counts, no crash.
- Game: the x64 game DLL links against it (`build_all.py`), a seeded headless game is identical at turn 50 to one with
  the earlier library, and the product path loads a VP 5.5 save and plays turns (research note, section 2.6).

## Build and use

```
python tools/x64-dll/cvgamedatabase/build_db.py --out DIR [--arch x64|x86] [--config debug|release]
                                                [--src FORK] [--unlocked] [--sqlite-zip PATH]
python tools/x64-dll/cvgamedatabase/ab/run_ab.py --out DIR [--work DIR] --src FORK [--config release|debug]
                                                 [--skip-build] [--only dbquery|probes]
python tools/x64-dll/cvgamedatabase/tests/run_count_threads.py --lib-dir DIR --src FORK --out DIR [--arch x64|x86]
```

`--src` is checked against `deps/dll.lock` like every `--src` here (`tools/x64-dll/build.py` `resolve_src`, issue
1508): a git checkout at the locked commit without tracked changes or a plain copy whose fingerprint matches;
the default (the DLL source setting of `tools/x64-dll/dll_source.py`: `VP_DLL_SRC`, else `src =` in
`deps/dll-source.ini`, else the upstream layout) only while it is at that commit.
`run_ab.py` passes the checked `--src` (and `--unlocked`) to both `build_db.py` runs.

`build_db.py` compiles every `*.cpp` of `src/` and writes `DIR/CvGameDatabase_<arch>.dll`, `.lib` (import library),
`.pdb`, `.map`, `.exports.txt`, `build_db_<arch>.log`; objects in `DIR/obj-db-<arch>-<config>/`, the amalgamation
unpacked to `DIR/sqlite-3.7.17/` (never into the repository). The zip comes from `tools/x64-dll/thirdparty.py`
(`deps/third-party.lock`): `--sqlite-zip`, else the cache root, else a download; wrong hash or missing offline -> exit 2
with the URL, hash and path (issue 1401). About 15-35 s.

For the game DLL: `build_db.py --out <stubs dir> --arch x64 --config <same as the DLL>`; `tools/x64-dll/build.py
--stubs <stubs dir>` links every `*.lib` there, so it picks up `CvGameDatabase_x64.lib`. At run time
`CvGameDatabase_x64.dll` must be beside the game DLL (or on the loader path), like `lua51_x64.dll`. The config must
match the DLL's (VPDEBUG changes layouts; the defines are copied from `closedlib-stubs/build_stubs.py`).

Why a DLL: the server opens the `Connection` and hands it to the game DLL through `SetGameDatabase`; both must use one
copy of the wrapper and one SQLite (one heap, one mutex set) per process. The classes' members are
`__declspec(dllexport)` (`CvGameDatabaseAPI` defined on the command line), so the export names are the ones the game
DLL's `__imp_` references and the closed import library carry. Object layouts are what the headers declare (the game
DLL and the server construct these objects themselves), so state beyond the declared members lives in the DLL's own
static storage.

Toolchain `[C]`: clang-cl 19.1.7, MSVC 14.43 STL/CRT (vcvars64/vcvars32), SDK 10.0.26100.0, `/std:c++14 /MD`,
`/W4 /WX` for our sources (the fork's headers and `sqlite3.h` are included as system headers, `/imsvc`), lld-link.
SQLite compiled as C inside the DLL.

## SQLite version and compile options

Version 3.7.17 (2013-05-20, source id `118a3b35693b134d56ebd780123b7fd6f1497668`), as the closed library reports when
run (`sqlite_version()`, `sqlite_source_id()`; probe `sqlite_build`). Its `PRAGMA compile_options` are
`OMIT_AUTHORIZATION`, `OMIT_AUTOINIT`, `OMIT_DEPRECATED`, `OMIT_PROGRESS_CALLBACK`, `OMIT_TCL_VARIABLE`, `TEMP_STORE=2`,
`THREADSAFE=1`; `build_db.py` uses exactly these, and the A/B compares the probe's output `[L]`. Effects visible to
callers: temporary tables in memory; a `$name` parameter is not a parameter; SQLite must be initialised explicitly
before first use (`OMIT_AUTOINIT`), which the library does.

## Behaviour

Everything observable matches the closed library except the five deliberate differences below; the A/B checks it
member by member (open flags, selection forms, every getter on every table, every `Bind` overload, conversions,
error paths and their log messages, transactions and savepoints, the count memory, foreign-key validation, `ANALYZE`,
statement listing, the memory report, `Close`). The memory report of `CalculateMemoryStats` is compared by its figures
(16 of them, the last the prepared-statement count), not its wording or values.

## Differences from the closed library

| # | Case | Closed library | Ours |
|---|---|---|---|
| D1 | `SelectAt(R, table, column, double)` | writes 0.0 as `0` and drops the `LIMIT` clause; any other value crashes the process (exit 0xC0000005) | writes the value as `%!.15g` (`0.0`, `2.0`, `1.5`, `-3.0`) and adds `LIMIT 1` for a single result like the other forms; no caller in the game DLL |
| D2 | `CalculateMemoryStats()` on a connection that is not open | crashes | returns and logs a report (global figures from SQLite's counters, lookaside 0, prepared statements 0) |
| D3 | `StatementCount()`, `StatementSQL(i)`, `SetBusyTimeout(ms)` on a connection that is not open | crash | return 0, NULL, false; log nothing |
| D4 | concurrent `Count` / `ClearCountCache` / `Close` on one connection (the server's channel threads, issue 0165) | not guaranteed | safe: no crash, no wrong count (`tests/run_count_threads.py`) |
| D5 | a logged message holding long caller text (`In Query - <sql>` and the like) | crashes (exit 0xC0000417) for a message of about 640 bytes | never crashes |

## The A/B (`ab/`)

- `ab/dbquery.cpp`: one program, compiled once per architecture (`/W4 /WX`), linked against either library.
  Layout-agnostic: objects are placement-new'd into aligned buffers by the library's exported constructors, destroyed
  by the explicit (virtual) destructor, only exported members are called, `sizeof` of the library classes is never
  used (the closed DLL uses another C++ runtime). A test logger puts every logged message into the output. It dumps
  every table of the gameplay database through every getter and exercises every member; the memory report is marked
  `~`. Where one output line holds several library calls as arguments, clang-cl runs them right to left (both
  libraries alike).
- `ab/probes.cpp`: 61 probes of single behaviours, one process each (`probes --list`), so a probe on which the closed
  library crashes is recorded instead of ending the run.
- `ab/vectors/`: `exports-x64.txt` (the x64 export names, listed from an empty-body build of the header declarations)
  and `probes-candidate/` (what ours must print on the 9 probes where the closed library crashes, written by hand from
  the specification); each file starts with a dated `# Provenance:` line, skipped by `run_ab.py`.
- `ab/run_ab.py --out DIR --work DIR`: builds both architectures, copies the closed DLL (SHA-256 checked) and its
  `lua51_Win32.dll` from the release descriptor's game folder into `DIR/run-closed` (the source folder is only read;
  its MSVCR90/MSVCP90 come from WinSxS), compares export names, links the six programs, runs dbquery on a fresh
  writable copy of the database and every probe in a fresh scratch folder, compares closed-x86 with ours-x86 and
  ours-x86 with ours-x64. Every difference must match `EXPLAINED` or, on a closed-library crash, the expected output;
  exit 0 = PASS, 1 = an unexplained difference, 2 = setup error. About 4-6 min including both builds.
- `--work` on an internal drive: on F: (USB) every autocommit write waits for the disk and the probes take hours
  (2026-11-29). The database is the release descriptor's `test_db` (VP 5.4.8 by default, SHA-256 checked); a copy is
  used per run (`copyfile`, not `copy2`: a read-only master copied with its attribute makes every write fail in both
  libraries alike, and the A/B then "passes" while testing nothing).

## Files

| Path | What |
|---|---|
| `build_db.py` | builds the DLL + import library for x64/x86 from every `src/*.cpp` |
| `src/DbInternal.h`, `src/DbInternal.cpp` | shared helpers (SQLite start-up, per-connection locks); nothing exported |
| `src/Connection.cpp` | `Database::Connection` |
| `src/Results.cpp` | `Database::Results`, `Database::SingleResult` |
| `ab/dbquery.cpp`, `ab/probes.cpp` | the A/B programs |
| `ab/run_ab.py` | the one-command A/B and x86/x64 self-test |
| `ab/vectors/` | x64 export names and the expected outputs where the closed library crashes |
| `tests/count_threads.cpp` | N threads `Count("Months")` on one `Connection` |
| `tests/run_count_threads.py` | builds and runs it against a built library: `--lib-dir DIR --src FORK --out DIR [--arch x64\|x86] [--threads 4 --ms 2000 --rounds 5] [--expect pass\|fail]`; exit 0 when the expectation holds |

Licence note: `src/` written clean-room (D332) from the published headers and a behavioural specification; no
decompiled or disassembled code was used; no code from civ5-headless (GPL-3.0, tracker question 0076).
