# Clean-room rewrite of the CvLocalization replacement (ticket 0932, D332)

The process, who saw what, where the kit and the transcripts are, and the A/B results for the clean-room rewrite of
`tools/x64-dll/cvlocalization/src/` (the replacement of the game's closed `CvLocalizationWin32Final Release.dll`).
Decision D332 (research/07-architecture-decisions/decision-log.md): the old sources' comments say they were written
from a decompile and disassembly of the closed library, so the library is rewritten by an agent that never saw them,
from a behavioural specification and the black-box A/B. This note quotes no old code. Sibling notes: 0931
(CvGameDatabase) `cleanroom-closed-libraries.md`, 0933 (closedlib stubs).

## Process and roles

| step | who | saw | output |
|---|---|---|---|
| 1 spec and kit | implementer of 0932 step 1 (worker account, 2026-11-29 13:53-15:00 EST) | the old sources, their README and the A/B notes, the published headers, the closed library's black-box outputs | the kit, this note |
| kit review | the MC | the kit | go / changes |
| 2 implementation | a fresh agent started by the MC | only the kit (`C:/c5-64bit-work/cleanroom/0932/kit/`) | new sources in `C:/c5-64bit-work/cleanroom/0932/impl/src/`; transcript kept in `C:/c5-64bit-work/keep/cleanroom/0932/` |
| 3 replace | any agent | the new sources | the old files removed, the new ones in `tools/x64-dll/cvlocalization/src/` |

The step-1 writer did not split the kit in two (the ticket allowed a dictionary/formatting split): the formatting
part needs the String and dictionary semantics anyway, and one agent building against one A/B avoids an internal
interface that would have to be invented and specified. SPEC.md is sectioned so a second agent could take sections
8-11 if the MC wants a split.

## The kit (`C:/c5-64bit-work/cleanroom/0932/kit/`, 7.0 MB, outside the repository)

Manifest: `C:/c5-64bit-work/cleanroom/0932/kit.sha256` (57 files, SHA-256 of the manifest `5e679146b80fdf1b...`,
2026-11-29 15:45 EST, after kit review 1; was 56 files, `31f7a0ca...`, 14:40). Contents:
- `README.md`: what the implementer may read (only the kit; the closed DLLs only run through the harness, never
  opened), where the code goes, the build and A/B commands, what to hand back.
- `SPEC.md` (936 lines): interfaces of the published header and the exports (the game DLL's 16 imports, the
  server's calls, the closed library's 100 exports minus the 12 `ParameterTransforms` members and
  `SharedString::operator==`); layouts the headers force; the database tables and row selection with and without
  fallback; lifetime and logging with every message, its type and the black-box minimum length it must be logged
  in full; languages and the 16 plural rules as tables; the dictionary and its tag cache; strings, forms, plurality
  and gender; the `{...}` grammar, the messages of truncated forms and every parse error; composition and
  evaluation; the transforms; number formatting as ICU 4.4 DecimalFormat behaviour, spell-out, ordinal, roman; the
  nine required deviations from the closed library
  (each an EXPLAINED entry of the harness); free choices; test vectors. No code, pseudocode, addresses, internal
  names or decompile-derived structure.
- `include/`: `CvLocalization.h`, `ILocalizationLogger.h`, `UTF8Helper.h` and the eight `CvGameDatabase` headers,
  byte-identical to the fork (SHA-256 checked at copy; the fork's `CvLocalization/` and `CvGameDatabase/include/`
  were last changed in the Firaxis base commits, so they are the same at the deps/dll.lock commit ac472986a).
- `lib/sdk/`: the SDK's `CvLocalizationWin32.lib` and `CvGameDatabaseWin32.lib` (the closed arm's import libraries).
- `deps/<release|debug>/<x86|x64>/CvGameDatabase_<arch>.dll|.lib`: built 2026-11-29 from the current
  `tools/x64-dll/cvgamedatabase/` (main 71b79acf7's tree) with `build_db.py --unlocked` against the fork headers.
  When 0931 replaces CvGameDatabase, step 3 links the new one; the localization library only uses the published
  `Database` API.
- `tools/build_loc.py`, `tools/kit_env.py`: a standalone build (clang-cl 19.1.7, the same flags and defines as the
  repository's `build_loc.py`, no `deps/dll.lock` check because the headers are in the kit).
- `ab/`: the repository's A/B (`run_ab.py`, `gen_corpus.py`, `locquery.cpp`) with every comment that cited the old
  implementation or a fact taken from the decompile rewritten (EXPLAINED texts now cite SPEC section 12, the
  message-overflow entry states the black-box threshold instead of the closed library's buffer function), inputs in
  `ab/inputs.json` (paths with `%USERPROFILE%`), the build pointed at the kit, `--impl-src` for the source folder.
  Kit review 1 added corpus cases to `gen_corpus.py`: four en_US keys with 7- and 8-character Plurality values
  (`TXT_KEY_AB_EDGE_PL_LEN7`, `_PL_LEN8`, `_PL_LEN7_TWO`, `_PL_LEN8_TWO`) and a probe language with the 34-character
  type `zz_LONG_TYPE_0123456789_ABCDEFGHIJ` (two switches to it after the plural probe); EXPLAINED gained the
  12.9 wording for the closed library's invalid-parameter line.
- `vectors/` (3.5 MB): the closed library's outputs of the post-review 2026-11-29 run joined with their corpus
  inputs (messages reordered after their command), plus two raw extracts of the 2026-11-10 reference with a
  provenance header.

## Kit review 1 (MC, 2026-11-29 15:0x: FIX) and what changed

Applied 15:05-15:45: the truncated-form rules (SPEC 8.3) restated as input -> message outcomes, without the old
parser's helper name or call-site list; the quoted number pattern (11.1) described by results with vectors instead
of a substring formula; the message length table (4.6) replaced by black-box minimums measured on the corpus
(longest logged in full: `Missing argument` 1,019 bytes, `Failed to evaluate parameter` 511, `Failed to transform
argument` 505, `Expected argument(...)` 420, all others under 140) with any longer cut left free (section 13); the
untested 4 GiB clause dropped; the language-object model restated as "which plural rule applies to the texts a
switch loads" and "preload" renamed "cache rebuild"; the 31-byte type and the 7/8-byte Plurality limits given a
black-box source (the new corpus cases); the two 2026-11-10 vector files given provenance headers and named as
such in SPEC 14.9; the README allows the harness's `exports-compare.txt`.

Black-box results of the new cases `[L]`, 2026-11-29:
- A language type of 34 characters: the closed library raises an invalid-parameter report (in the game the process
  would end with 0xC0000417) and `GetType()` returns ""; a second switch to the same type makes a new language
  object (the stored "" never matches). The old SPEC line "stored in at most 31 bytes (a longer type is cut)" was
  wrong, and so was the current sources' behaviour (they cut to 31): it is now SPEC 5.3 and deviation 12.9 (keep
  "", no report). Step 3 note: the current sources fail the extended A/B on exactly these two `LANG` blocks.
- Plurality `0000002` (7 bytes) sets 2, `00000002` (8 bytes) leaves 1; per form the same (`1|0000002` sets form 2
  to 2, `1|00000002` leaves it at 1). No message.

## Kit validation (2026-11-29, workstation, release config)

`run_ab.py --out F:/c5-64bit-work/0932/ab-kit-old --impl-src <worktree>/tools/x64-dll/cvlocalization/src`, run
through `perf/quietlock/quietlock.py run` while other heavy jobs ran: `RESULT: PASS` in 1,247.8 s `[L]`. Closed vs
the current sources (x86): main 252,229 blocks each, aligned, 369 differing, all explained (the same count as the
2026-11-10 end-to-end run); nofallback 2, dictinit 2, cycles 6 differing, explained; reinit informational (47).
x86 vs x64: 0 differing in all five corpora. Exports: closed 100, current 100 (13 + 13 different, as listed in
SPEC 1.4). This shows the kit (headers, deps, build script, scrubbed harness, inputs) is complete; the old sources
were read from the worktree and are not in the kit.

After review 1 (extended corpus): the current sources give `RESULT: FAIL` with only the two long-type `LANG` blocks
unexplained (`F:/c5-64bit-work/0932/ab-kit2/run_ab.log`, 1,109.7 s); a scratch copy of the current sources with the
12.9 behaviour (type of 32 bytes or more kept as "") gives `RESULT: PASS` (`F:/c5-64bit-work/0932/ab-kit3/
run_ab.log`, 1,101.6 s `[L]`): main 252,235 blocks, aligned, 371 differing, all explained; nofallback 2, dictinit 2,
cycles 6 explained; x86 vs x64 0 in all corpora. The scratch copy is outside the repository and the kit.

Black-box facts found while writing the vectors `[L]`, 2026-11-29:
- In the harness's raw output an `F` (composition) or `LANG` line is printed after the call, so its library messages
  stand before it; a `K` line's messages follow it. Reading the raw `out-*.txt` without this attributes every
  message to the previous command. SPEC 14.2 and the vectors (reordered) say so.
- The number-pattern leak is visible in ordinary corpus order: after `{1_TotalGold: number "#,###"}` fails on a
  string argument, the next unstyled `{1_Turns:number}` in en_US gives `1,235` for 1234.5678 and `-2` for -1.5.

## Files the new code replaces (step 3)

`tools/x64-dll/cvlocalization/src/`: `LocCore.cpp` (447 lines), `LocDictionary.cpp` (285), `LocFormat.cpp`
(1,230), `LocInternal.h` (121), `LocNumber.cpp` (684), `LocString.cpp` (704): 3,471 lines, all six files
(`C:/c5-64bit-work/0932/replaces.txt`, kept out of the clean-room folder). Also for step 3, outside `src/`: `tools/x64-dll/cvlocalization/
README.md` (lines 8-9 and 143 cite the decompile and disassembly; its member list is written from the old code) is
to be rewritten from SPEC.md, and `ab/run_ab.py` line 96 (EXPLAINED text naming the closed library's internal
formatting call) is to take the kit's wording; `ab/README.md`, `gen_corpus.py`, `locquery.cpp` and `build_loc.py`
cite nothing from the decompile.

## Status

2026-11-29 15:00 EST: step 1 done, kit handed back for the MC's review (ticket 0932). 15:0x review 1: FIX.
15:50 EST: review 1 applied, kit re-validated, back for the MC's re-review. Re-review: FIX, three lines; 16:1x
applied by making the untested cases free (SPEC section 13) rather than probing them: language types of 11 to 33
bytes (kept up to 10 bytes and "" at 34 are `[B]`), the plural rule of the first rebuild after a dictionary restart
when a non-first language was current, and number styles with more than one character before the first quote.
Only SPEC.md changed (manifest `a79b3b78d889bd2a...`, 57 files); harness, vectors and tools are byte-identical to
the ab-kit3 PASS run. Re-review 2: PASS, with one step before step 2: 17:55-18:20 EST `kit/deps/` rebuilt from
main's clean-room CvGameDatabase (0931, dbb082fda; `build_db.py`, SQLite 3.7.17, release and debug, x86 and x64;
the import libraries came out byte-identical, the four DLLs changed). With exactly the final kit files the full A/B
(scratch copy of the current localization sources with the 12.9 behaviour) gives `RESULT: PASS` in 916 s `[L]`:
main 252,235 blocks, aligned, 371 differing, all explained; x86 vs x64 0 in all corpora
(`F:/c5-64bit-work/0932/ab-kit4/run_ab.log`). The closed arm's outputs are byte-identical to the review-1 run except
the masked 300-brace line (nondeterministic by nature), so the vectors and SPEC 14.9's facts hold; the vectors were
regenerated from this run anyway. Final manifest: 57 files, `9f8fa5a5946de19e...`. Step 2 not started.

## Step 2 provenance (copied from `C:/c5-64bit-work/cleanroom/0932/impl/REPORT.md`, written by the MC 2026-11-29 19:2x)

Implementer: a fresh Opus subagent, 2026-11-29 18:45-19:20 EST, only `cleanroom/0932/kit` and `impl/`. Transcript:
`C:/c5-64bit-work/keep/cleanroom/0932/transcript-step2.jsonl` (SHA-256 `1061a3bbfd305c1936eb...`). The MC audited all 33
commands and every tool path: all inside `kit/` and `impl/`; no git, repository, old source, spec-work folder or
binary-reading tool. Files (`impl/src/`, each with the D332 header): `loc_internal.h`, `loc_core.cpp`,
`loc_dictionary.h`/`.cpp`, `loc_string.cpp`, `loc_compose.cpp`, `loc_numbers.cpp`, `loc_plural.cpp`, `loc_misc.cpp`; also
`tools/quick_ab.py` (a development helper, not taken over) and `NOTES.md`. Build: kit `build_loc.py` x64 and x86, clang-cl
19.1.7, MSVC 14.43, clean under `/W4 /WX`, links kernel32 only. Kit A/B 2026-11-29 19:16, 237 s: PASS, main 371 differing
blocks, 0 unexplained; x86 = x64. Not verified by any corpus: real concurrency, `Language::SetPluralityRule`,
`String::Parse` with NUL bytes, `String::SetLanguage`.

## Step 3: the swap-in (2026-11-29 19:30-, impl-0932s3 on account B, branch `task-0932s3-swapin`)

Who saw what: the step-3 agent read the kit's harness and README, the ticket, the sibling note and the files it
replaced (README, `ab/`); it never read the old `src/*.cpp` (removed with `git rm`, not edited).

| Path (`tools/x64-dll/cvlocalization/`) | Change |
|---|---|
| `src/LocCore.cpp`, `LocDictionary.cpp`, `LocFormat.cpp`, `LocInternal.h`, `LocNumber.cpp`, `LocString.cpp` | removed (git history keeps them) |
| `src/loc_*.cpp`, `loc_*.h` (9 files) | copied unchanged from `impl/src/` (byte-identical; Git normalises line ends on commit) |
| `build_loc.py` | unchanged: it compiles every `src/*.cpp` |
| `README.md` | rewritten from SPEC.md: behaviour, exports, deviation table 1-9 (SPEC 12.1-12.9 numbering), file list |
| `ab/gen_corpus.py`, `ab/locquery.cpp` | the kit's versions (adds the 7/8-byte Plurality keys and the 34-byte language type; comments scrubbed) |
| `ab/run_ab.py` | the repository plumbing (release descriptor, `--src` lock check) with the kit's EXPLAINED wording: `WHY_OVERFLOW` (the black-box length limit instead of the internal formatting call, old line 96), new `WHY_IPH` for the closed library's invalid-parameter lines (12.1 and 12.9), the 12.2-12.4 texts |

Results `[L]`, 2026-11-29 (workstation, clang-cl 19.1.7, pin 79e4e8100 copy `C:/c5-64bit-work/0939/src-x64-79e4e8100`;
runs through `perf/quietlock/quietlock.py`, no LTO, no timing taken):
- `build_loc.py --arch x64 --config release`: 7 sources, 105 exports, 8 s; x64 DLL SHA-256 `f93db7205958590d...`.
- Game DLL: `build.py --config fast --stubs <the folder with this Loc>`: OK, 0 unresolved symbols, 94.5 s, SHA-256
  `4bf897942c6a94fc...` (`F:/c5-64bit-work/0932s3/dll-fast`).
- `ab/run_ab.py --config release`: `RESULT: PASS` in 285.9 s (`F:/c5-64bit-work/0932s3/ab`). Closed vs new x86: main
  252,235 blocks each, aligned, 371 differing, 0 unexplained; nofallback 2, dictinit 2, cycles 6 differing, all
  explained; reinit informational. New x86 vs x64: 0 differing in all five corpora. Exports: closed 100, new 105 (18
  extra, 13 closed names not exported: SPEC 1.4).
- D164 identity, headless (`ident_0932.sh`, copy in `F:/c5-64bit-work/0932s3/`): two copies of 0914's release layout
  `F:/c5-64bit-work/0914/srv/bin` differing only in `CvLocalization_x64.dll/.pdb` (old `35863ede...` against new
  `f93db720...`), fixed-seed Standard spec `continents-standard-fixed-seed.json`, turns 0 -> 51, compared 0..50 by
  `perf/evidence/0438/idtrace.py`: both runs rc 0; **IDENTICAL**, 16 tables, 20,440 rows (20,439 per-turn rows in 15
  tables). Output `F:/c5-64bit-work/0932s3/ident/`.
- `[L]` product path on `c5h-55-mpk` (C:, VP 5.5 modpack form, EXE build 26577625), MC-B's grant 2026-11-29 19:50-21:15
  (hidden, one watcher): layout laid by `server/evidence/0865/laympk.py prep` with `F:/c5-64bit-work/0932s3/pp-build`
  (0931's layout, whose `bin/` holds 0914's release server and game DLL and the clean-room `CvGameDatabase_x64.dll`,
  plus only the new `CvLocalization_x64.dll` `f93db720...`; proxy and composite of the 0895 build), `C5_HARNESS_BIN`
  pointing at another checkout's `tools/harness/native/bin` (a fresh worktree has none: `bg_helper32.exe is missing`).
  A copy of `keep/vp55-saves/MPK55-STD-T0019.Civ5Save` as `IMPL0932S3-MPK55-T0019` loaded at turn 20; `turns.py end` +
  `wait` three times: 20 -> 21 -> 22 -> 23 (about 7 s each), no box; server.log: "localization: ...\VP64\CvLocalization_x64.dll",
  "delay-loaded imports of CvLocalization_x64.dll bound up front", "write recording installed: 21 of 23 import slots of
  CvGameDatabase_x64.dll hooked, 0 not covered"; the stop ended the EXE with the harness's 0xF, no crash report. Text and
  numbers in the running game (Lua `Locale`, `probe.lua` in `F:/c5-64bit-work/0932s3`): `ToNumber(1234567.891, "#,###.##")`
  = `1,234,567.89`, `ToNumber(0.5, "#%")` = `50%`, `TXT_KEY_BUILD_NUM_TURNS` with 1 and 5 = `1 Turn | 5 Turns`,
  `TXT_KEY_ANARCHY_BEGINS` 2 = "... will last for 2 Turns.", `TXT_KEY_ART_STOLEN` 1 and 4 = Great Work / Great Works
  (plural transform and number transform work in the game). `lay.py restore` ok (config.ini back by hash), the save copy
  removed, the instance released.
- Not verified `[I]`: a **non-English language in the running game**. The modpack instance's `Languages` table holds only
  `en_US` (install has `EN_US` text only); with `config.ini` `Language = de_DE` the game stayed en_US (checked with
  `Locale.GetCurrentLanguage`). Non-English text and numbers are covered by the A/B: its test database enables 28
  languages (en/de/fr/es/it/pl/ru/ja/ko/zh and probe languages 0..17), the new x86 output equals the closed library's
  except the explained entries, and the new x64 output equals x86 in every corpus. A live German game needs a
  localization database with German text laid on an instance (not done).
- `tools/export/check.py`: the `PROVENANCE_ALLOW` entry for `tools/x64-dll/cvlocalization/` is removed (as 0931's was in
  dbb082fda); `tests/test_check_provenance.py` now expects only the 0933 entry, checks that the localization sources are
  scanned like the database sources, and uses the 0933 folder in the allowed-file and fixture tests (18 tests OK).
