# Clean-room rewrite of the SDK library replacements (`tools/x64-dll/closedlib-stubs`, ticket 0933, D332)

The process record of ticket 0933: who saw what, where the kit and the transcripts are, the A/B results. Sibling
notes for the other two clean-room tickets: 0931 (CvGameDatabase) and 0932 (CvLocalization). This note does not
quote the old code.

## 1. Process and roles (D332)

| Step | Who | Saw | Wrote |
|---|---|---|---|
| 1, kit (2026-11-29) | implementer of queue ticket 0933 (account B, Opus) | the old sources of `tools/x64-dll/closedlib-stubs/`, their notes (`SYMBOLS-*.md`), `research/03-dll-engine-boundary/civ5map-format.md`, the SDK headers, black-box outputs of the SDK's 32-bit libraries | the kit (section 2), this note, the tracker entry |
| 1, review | the MC | the kit | the kit review |
| 2, new sources | a fresh agent launched by the MC, never shown the old sources or notes | only the kit | `C:/c5-64bit-work/cleanroom/0933/impl/`; transcript to `C:/c5-64bit-work/keep/cleanroom/0933/` |
| 3, swap-in (2026-11-29) | a fresh implementer of queue ticket 0933 (account B, Opus), not the step 1 or step 2 agent | the new sources, the kit, the build scripts and tests of `closedlib-stubs/` (the old library sources were removed by name, not read) | section 7 |

## 2. The kit: `C:/c5-64bit-work/cleanroom/0933/kit/` (2026-11-29)

| Path | Content |
|---|---|
| `../kit.sha256` | SHA-256 of every kit file (123 files after MC kit review 1; 125 at the first hand-back, 2026-11-29) |
| `README.md` | what the step-2 implementer may read (only the kit, the files its tools write, the map files) and how to run both A/Bs |
| `SPEC.md` | the behavioural specification: 15 sections (FDataStream, FMemoryStream, FCRC, FTimer/FCriticalSection, FStringA/W, host functions and aligned allocation hooks, FAutoArchive, FDebugHelper, CvGameCoreDLLUtil, FLua, CvWorldBuilderMap, what must not be defined, the symbol checklist, how it is checked); every behaviour cites a key of the probe output or the civ5map A/B; product rules (deliberate differences from the 32-bit libraries) are marked |
| `include/` | unchanged copies of the SDK header trees `FirePlace/include`, `CvGameCoreDLLUtil/include`, `CvWorldBuilderMap/include`, `ThirdPartyLibs/Lua51/include`, `CvLocalization/include`, `CvGameDatabase/include` from `keep/pins-5.5-8459e414d/src-x64-8459e414d` (identical to the pin ac472986a in these folders: the fork's compare 8459e414d...ac472986a changes one file, under CvGameCoreDLL_Expansion2; `diff -r` of FirePlace/include clean) |
| `reference/` | the SDK's binary libraries `FireWorksWin32.obj`, `FLuaWin32.lib`, `CvGameCoreDLLUtilWin32.lib`, `CvWorldBuilderMapWin32.obj` and the fork's `clang.cpp` (32-bit link helpers): linked into the 32-bit test programs only |
| `third_party/lua-5.1.4.tar.gz` | stock Lua (sha256 b038e225...af3a, as deps/third-party.lock) |
| `build.py` | `fwprobe` (builds and compares the probe) and `civ5map` (forwards to `harness/civ5map/run_ab.py`) |
| `compare.py` | key-by-key comparison with an allowed-differences file (shell patterns) |
| `harness/common/sdk_prelude.h` | the subset of the DLL's PCH the headers need (written fresh from the DLL's open `CvGameCoreDLLPCH.h`) |
| `harness/fwprobe/` | NEW black-box probe (`fwprobe.cpp`, 456 keys), its host exports (`host_exports.cpp`, `host_control.h`), `reference-output.txt` (dated provenance header), `allowed-differences.txt` |
| `harness/civ5map/` | the `.Civ5Map` A/B adapted from `tools/x64-dll/civ5map/` (`wbdump.cpp`, `wbhost_exports.cpp`, `wbhost_fs.cpp`, `run_ab.py`, `typedesc.py`) with every comment citing the old implementation, the disassembly-derived note or ticket history removed; `types.txt` from the VP 5.4.8 test database |

The spec writer's working list (replaced files, review points; derived from the old sources, so kept outside C:/c5-64bit-work/cleanroom/ per the MC's rule #22966): `C:/c5-64bit-work/0933-specwork/REPLACES-and-review.md` (a copy of sections 4 and 5).

Why a new probe: the old `_test/stub_selftest.cpp` covers only Lua and three FLua functions, against the old code,
with no 32-bit reference. `fwprobe.cpp` calls every interface of the census through the headers only and prints
observations; the same source links 32-bit against the SDK libraries (the reference) and 64-bit against the new
sources. The old self-test is not in the kit.

### 2.1 Build facts found while making the 32-bit reference link `[L]` 2026-11-29

- `FireWorksWin32.obj` was built with the VS 2008 headers' exceptions-off setting: its
  `FDataStream::RaiseException` takes `stdext::exception&`. A program built with the default setting (as the DLL is)
  names it with `std::exception&`; a subclass's vtable then fails to link. The kit maps the name with
  `/alternatename:` (build.py `X86_RAISE_ALIAS`). Consequence seen black-box: what the reference throws is caught only
  by `catch (...)` in a default-setting program (probe `*.caught.kind other`). The DLL has one `catch (...)` and no
  typed catch (grep of CvGameCoreDLL_Expansion2, 2026-11-29), so the type does not matter.
- `FireWorksWin32.obj` defines the global `operator new`/`delete` (all forms), routed to the host's small-block
  allocator. A test host whose `FSBAAllocate` hands out a static block therefore corrupts the heap; the probe's host
  answers `GetSmallObjectAllocator` NULL until its allocation test and is a working allocator afterwards
  (`host_control.h`). The 64-bit product must not define these (SPEC 13).
- The probe uses no `std::vector<unsigned char>` of its own: an inline instantiation shared with the 32-bit library
  could be taken from the library's object.
- The reference needs `psapi.lib` and `dbghelp.lib` at link time.
- `CvEnumSerialization.h` declares 82 enum pairs; the reference defines 81 (80 four-byte types and GameTypes);
  `AITacticalMove` and `AIHomelandMove` are declared and not defined (the 32-bit link fails on them).

## 3. A/B results 2026-11-29

### 3.1 fwprobe

Reference (32-bit, `F:/c5-64bit-work/0933/fw1/reference-x86/fwprobe.txt`): 456 keys, exit 0; a second run
identical. Old implementation (copy of `tools/x64-dll/closedlib-stubs` at main 71b79acf7 in
`F:/c5-64bit-work/0933/impl-old`, plus a scratch file defining the 19 enum pairs and the MinorCivTypes writer the old
code lacks, because the DLL does not use them) 64-bit release and debug: identical to each other; against the
reference, after the allowed differences (exception kind and text, `dbg.loadsymbols`), **10 real differences**,
which the new code must not repeat (SPEC follows the reference):

| Key | Reference | Old implementation |
|---|---|---|
| `aa.savedelta.bytes` / `.log` | a delta variable that is not in the archive's list is counted and skipped (no index, its `saveDelta` not called) | its `saveDelta` is called and writes 4 bytes |
| `lua.ctor_nil`, `lua.ctor_none`, `lua.set_nil`, `lua.set_nil.push` | a nil (or absent) stack value is held as `LUA_REFNIL`: `Valid()` true, `Push()` pushes nil | held as `LUA_NOREF`: `Valid()` false, `Push()` fails |
| `lua.set_number`, `lua.nextref.after_destroy` | `Set` releases the old reference before taking the new one (the number is reused) | takes the new one first |
| `lua.ccall.error.text`, `lua.ccall.error_object_not_string.text` | `Runtime Error: <message>`, `(null)` for a non-string error object | `<message>`, `(error object is not a string)` |

The FLua nil difference is the only one that could change game behaviour (header inline code that tests `Valid()`
after taking a stack value). The step 3 gate (seeded headless game identical at turn 50 to the current build, D164)
will show it; if it differs, the cause is this item and the choice is the MC's (SPEC 11.2/11.3 or an allowed
difference).

### 3.2 civ5map

`[L]` 2026-11-29, the kit's `run_ab.py` (release configuration), the same old sources as 3.1 (no scratch file needed),
types from the VP 5.4.8 test database, maps from the golden 4390913 install copy and the two MODS map packs:

| Run | Maps | Loads | Differing maps (3 passes) | Re-saves identical / allowed / differing (game, noscenario, notypes) |
|---|---|---|---|---|
| 14:15-15:13, `Assets/Maps`, `Assets/DLC`, `Maps`, Hormigas v1, PTWE v3 | 93 + 11 negative | 93 of 93 | 0, 0, 0 | 462/3/0, 475/0/0, 460/5/0 |
| 15:16-15:48, `Tutorials` | 7 + 11 negative | 7 of 7 | 0, 0, 0 | 30/5/0, 45/0/0, 30/5/0 |

PASS in both: 100 maps, the count of 0343/0326's runs (`civ5map-format.md` sections 6 and 9). The allowed re-save
differences are the version 6-11 bytes without a source and the version 9 visibility tail (SPEC 12.4, 12.11). The
first run's folder list missed the root `Tutorials` folder (the kit's README now names it). Timings on the loaded
workstation, F: output: about 2-5 min per program and pass for 93 maps; the whole A/B about 60 min;
the time between runs (not measured apart) goes to the re-saved files on F: and the Python byte comparison [I].

### 3.3 MC kit review 1 (MC #23084, 2026-11-29 16:2x): FIX, applied the same day

Ten text items from `C:/c5-64bit-work/cleanroom-notes/0933-review-1.md` (not copied into the kit): the exception
messages became "of your choice, naming the class and the error"; "makes room" wording, the type-group offset rule,
the bit-remap formula and "(in place)" were replaced by layouts and results; the partial-file deletion of Save became a
product rule (12.11); the Load refusals were split into observed ones (the A/B's negatives) and product rules, with
versions 0-5 and 8 of the implementer's choice; "(routing to the host's allocator)" dropped; the `__pycache__` files
removed and `sys.dont_write_bytecode` set in build.py and run_ab.py; a provenance line on `sdk_prelude.h` (the fork's
`CvGameCoreDLLPCH.h` at 8459e414d); README names the fork commit of the headers. Re-checks after the edits: fwprobe
reference identical to `reference-output.txt` and the old code's same 10 differences (`F:/c5-64bit-work/0933/fw3`);
civ5map A/B PASS on the golden `Maps` folder (1 map + 11 negatives, `F:/c5-64bit-work/0933/wb3`); no `.pyc` left;
`kit.sha256` regenerated (123 files).

## 4. The files the new code replaces (step 3 list, item (c))

Replaced wholesale (removed; git history keeps them):

| File | Lines | Library |
|---|---|---|
| `FireWorks/fw_prelude.h` | 62 | (the PCH subset; the kit's `sdk_prelude.h` replaces it) |
| `FireWorks/FDataStream.cpp` | 212 | FireWorks |
| `FireWorks/FMemoryStream.cpp` | 162 | FireWorks |
| `FireWorks/FString.cpp` | 217 | FireWorks |
| `FireWorks/FExeExports.cpp` | 208 | FireWorks |
| `FireWorks/FMisc.cpp` | 110 | FireWorks |
| `FireWorks/FAutoArchive.cpp` | 141 | FireWorks |
| `FLua/FLuaValue.cpp` | 95 | FLua |
| `lua51/FLua_luastate.cpp` | (all) | FLua: **not Lua's own source** despite the folder (Lua 5.1.4 is fetched by `build_stubs.py`); its three FLua functions are in the spec (SPEC 11.2, 11.3, 11.8). Recommend replacing it too |
| `CvGameCoreDLLUtil/CvEnumSerialization.cpp` | 160 | CvGameCoreDLLUtil |
| `CvGameCoreDLLUtil/CvStringUtils.cpp` | 27 | CvGameCoreDLLUtil (with `FStringW::CopyToUTF8`, which is FireWorks) |
| `CvWorldBuilderMap/CvWorldBuilderMapStubs.cpp` | 172 | CvWorldBuilderMap |
| `CvWorldBuilderMap/CvWorldBuilderMapReader.cpp` | 1,325 | CvWorldBuilderMap: written from `civ5map-format.md`, itself from the disassembly, so in scope |
| `CvWorldBuilderMap/CvWorldBuilderMapWriter.cpp` | 437 | CvWorldBuilderMap: as the reader |

About 3,330 lines, not the ticket title's 1,500 (the title did not count the reader and writer).

Not replaced: `common/stublog.cpp`, `common/stublog.h` (the project's own call logger, no library behaviour),
`build_stubs.py`, `_test/run_selftest.py`, `_test/wx_check.py`. Need attention in step 3:

- `_test/stub_selftest.cpp` checks the old FLua nil behaviour (`!Valid()` after setting nil) and defines
  `FLua::Details::Error` itself: update it to the new behaviour or retire it in favour of the kit's probe.
- `SYMBOLS-fireworks-dllutil-worldbuilder-flua.md` (and the FLua/FireWorks parts of
  `SYMBOLS-database-localization-lua.md`) describe the old code's x86 evidence; they are notes, not code, but name
  disassembly details: the MC decides whether they stay in `tools/` (the upstream export carries `tools/x64-dll`).
- `build_stubs.py` groups sources by folder (`lua51` builds Lua and the FLua functions in that folder): the new FLua
  sources need one home, so that no symbol is defined twice.
- `tools/x64-dll/civ5map/run_ab.py` and its sources stay (the project's A/B); the kit's copy is the clean one.

## 5. Points for the MC's kit review

1. FLua nil semantics (3.1): the spec follows the reference; the current product differs.
2. Product rules kept from the current 64-bit product: exceptions as `std::exception` with a message (SPEC 2.6);
   `LoadSymbols` false (SPEC 9); a missing host export aborts with a message (SPEC 7.3); `.Civ5Map` files opened with
   Win32 (SPEC 12.11); zero bytes where a converted map record has no source (SPEC 12.11) and in the version 9
   visibility tail (SPEC 12.4).
3. Enum serializers: the spec asks for all 81 pairs the reference defines, not only the 60/61 the DLL uses today.
4. Limits taken from the disassembly were left out of the spec (map section totals, scenario block size, the FLua
   error buffer): they are "of the implementer's choice" with a black-box floor, per the MC's review guidance for 0932.

## 6. Commands (2026-11-29)

```
python -I perf/quietlock/quietlock.py run --who 0933 --what "kit fwprobe" -- python -I C:/c5-64bit-work/cleanroom/0933/kit/build.py fwprobe --impl <impl> [--include <dir>] --out F:/c5-64bit-work/0933/fw1
python -I perf/quietlock/quietlock.py run --who 0933 --what "kit civ5map" -- python -I C:/c5-64bit-work/cleanroom/0933/kit/build.py civ5map --impl <impl> --out F:/c5-64bit-work/0933/wb1 --maps <golden>/Assets/Maps <golden>/Assets/DLC <golden>/Tutorials <golden>/Maps "<MODS>/Hormigas Enhanced Map Pack (43 Civs) (v 1)" "<MODS>/Play The World Extended (Brave New World Edition) (v 3)"
```

`<golden>` = `F:/c5-64bit-work/golden/civ5-steam-build4390913-ws`. The old sources need `--include
<impl>/common` (they include the stub logger). Timings: fwprobe reference build 2-3 min (clang-cl about 5 s a file on
a loaded workstation; build.py compiles 8 in parallel), each 64-bit configuration 2-4 min, the probe runs in under
1 s (release) to 2 min (debug: the 40,000-write growth test). The civ5map A/B: section 3.2.

## 7. Step 3: the swap-in (2026-11-29, branch `task-0933-step3`)

Done by a fresh implementer (account B, Opus) who had not worked on steps 1 or 2. It read the kit, the step 2 report,
the new sources, the build scripts and tests of `closedlib-stubs/` and this note. It removed the old library sources
by name (the list in section 4) without reading their contents.

### 7.1 Provenance of the new sources (copied from `C:/c5-64bit-work/cleanroom/0933/impl/REPORT.md`)

Report written by the MC from the step 2 implementer's final message, 2026-11-29 17:3x. The implementer's own Write of
the report was refused by its tool rules.

- Implementer: a fresh Opus subagent, 2026-11-29 16:42-17:19 EST, working only in `cleanroom/0933/kit` and `impl/`.
  Transcript: `C:/c5-64bit-work/keep/cleanroom/0933/transcript-step2.jsonl` (SHA-256 `eda2323acd12190d3bbe...`).
- MC audit of the transcript: every tool path was inside `kit/` and `impl/`, plus two of the implementer's own
  tool-output spill files. Paths outside them that appeared in commands: the game's map folders on the golden copy,
  which the kit names as A/B input; one refused attempt to write an output folder on F:; and `/tmp/hdr_enums.txt`, a
  list of enum type names taken from the kit's headers. The transcript shows no git, no repository file, no old
  source, no specwork file and no binary-reading tool.
- Files (`impl/src/`, each with the D332 header): `fw_datastream.cpp`, `fw_crc_timer_lock.cpp`, `fw_string.cpp`,
  `fw_host.cpp`, `fw_autoarchive.cpp`, `util_enums.cpp`, `flua.cpp`, `wbm_types.cpp`, `wbm_map.cpp`.
- Results: fwprobe release and debug PASS (456 keys, 16 allowed differences, 0 failures); civ5map release and debug
  PASS (100 maps + 11 negative inputs, 3 passes, 0 differing maps; re-saves identical or allowed).
- A/B history: three mismatches were found and fixed from observed behaviour. `ClearScenarioData` sets only the
  first byte of the default speed; `SetWorldType` copies the name and its NUL only; the `OldPlayer` strings are copied
  up to the NUL.
- Free choices: refusals of malformed or out-of-range data; FMemoryStream grows by doubling from 256; alignment
  rounding; an FLua error text of up to 8,192 characters; exception messages that name the class and the error.

### 7.2 What changed in the repository `[C]`

| Removed (git history keeps them) | Added (copied unchanged from `impl/src/`) |
|---|---|
| `FireWorks/` `FDataStream.cpp`, `FMemoryStream.cpp`, `FString.cpp`, `FExeExports.cpp`, `FMisc.cpp`, `FAutoArchive.cpp`, `fw_prelude.h` | `FireWorks/` `fw_datastream.cpp`, `fw_crc_timer_lock.cpp`, `fw_string.cpp`, `fw_host.cpp`, `fw_autoarchive.cpp` |
| `FLua/FLuaValue.cpp`, `lua51/FLua_luastate.cpp` | `FLua/flua.cpp` (every FLua member now lives in the FLua group) |
| `CvGameCoreDLLUtil/` `CvEnumSerialization.cpp`, `CvStringUtils.cpp` | `CvGameCoreDLLUtil/util_enums.cpp` |
| `CvWorldBuilderMap/` `CvWorldBuilderMapStubs.cpp`, `CvWorldBuilderMapReader.cpp`, `CvWorldBuilderMapWriter.cpp` | `CvWorldBuilderMap/` `wbm_types.cpp`, `wbm_map.cpp` |
| | `common/sdk_prelude.h`: the kit's `harness/common/sdk_prelude.h`, which the new sources include first. Its own provenance header names the open DLL PCH it was written from |

- The 9 committed blobs equal the `impl/src/` files byte for byte (`git hash-object --no-filters` gives the same
  object ids). `sdk_prelude.h` equals the kit's copy after CRLF to LF. Every new `.cpp` starts with the D332 line
  "Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code
  was used (D332)." All 9 already carried it, so nothing in them was edited. In all: 3,540 lines of `.cpp`.
- `build_stubs.py`: `lua51` is always a group, even without a folder (git keeps no empty folder). `lua51.lib` now holds
  only the stub logger; `lua51_x64.dll` is built as before. The other groups are still found by folder glob.
- `_test/stub_selftest.cpp` and `run_selftest.py`: link `FLua.lib`, `FireWorks.lib` and `lua51.lib`. The test no
  longer defines `FLua::Details::Error` itself: it catches the library's text through `FLua::SetErrorHandler`. It
  expects the reference behaviour: nil is held as `LUA_REFNIL` and is `Valid()`, `Push()` pushes nil, and errors read
  `Runtime Error: <message>`. No library source calls `STUB_CALL` any more, so the test logs through a test site of its
  own. Without one, the logger writes no exit flush, by its own rule `FlushLocked(false)`.
- `_test/wx_check.py`: its fork-header probe includes `sdk_prelude.h` and `FireWorks/FFastVector.h`.
- `tools/x64-dll/civ5map/`: `wbdump.cpp` and `wbhost_fs.cpp` include `sdk_prelude.h`. `run_ab.py` drops the `ours-x86`
  leg and `wbhost_stublog.cpp` (the x86 stub-log shim), because the new sources are C++14 and do not build with the VS
  2008 headers (`std::unordered_map` in `wbm_types.cpp`, seen 2026-11-29 18:41). The reference `closed-x86` is now
  compared with `ours-x64` and `ours-x64-asan`.
- Consequence: the product DLL no longer contains any `STUB_CALL` site, so a run writes no `stubcalls.log` `[L]`: the
  build_all smoke report says "Empty or missing (open error 2; no stub was called, or the DLL was linked without the
  stub logger)", and the smoke passed. `humanplay.py` copies the file only if it exists `[C]`.

### 7.3 Results `[L]` 2026-11-29 (workstation, pin x64 `ac472986a`, `C5_RELEASE=Release-5.5`)

- **x64 DLL, release (LTO; one link on MC-B's word, entry 23188):** `build_all.py --config release --offline` with
  `C5_RELEASE_TEST_DB=C:/c5-64bit-work/keep/release-5.5-db/Civ5DebugDatabase.db`: `build_all: OK in 1328 s` (stubs
  271 s, cvgamedatabase 77 s, cvlocalization 52 s, dll 687 s including 135 s waiting for the link place, host 91 s,
  smoke 150 s). The smoke loaded the 5.5 database: "Supporting 22 major civilizations", "Release-5.5-40-gac472986a8
  Copy". The new stub groups compiled with `/WX` and no warning. DLL SHA-256
  `b3817fc03e94d0e130dd6b7f99b6f19f883735e8e62badd44580cd590a945671` (16,682,496 B). `lua51_x64.dll`,
  `CvGameDatabase_x64.dll` and `CvLocalization_x64.dll` are byte-identical to 0914's (`30724d6d...`, `9c37b39e...`,
  `35863ede...`), so only the game DLL differs from the baseline. Output `F:/c5-64bit-work/0933s3/deps`. Source: a
  `git archive` of `ac472986a` from a `--shared` clone (`C:/c5-64bit-work/0933s3/src-x64-ac472986a`, fingerprint
  `c3fad8ae...` = the lock's). The owner's fork clone does not have `ac472986a`: fetch `x64-vp55-defer-render-events`
  from the fork_url first.
- **Kit fwprobe on the committed files** (a copy of the 9 sources in `F:/c5-64bit-work/0933s3/impl-from-repo`):
  `build.py fwprobe: PASS`, release and debug each "456 keys, 16 allowed differences, 0 failures"
  (`F:/c5-64bit-work/0933s3/fw`).
- **Stub self-test** (`_test/run_selftest.py`): release and debug `SELFTEST PASSED`, exit flush written (`flush 2`).
  `wx_check.py`: PASS (all three probes as expected).
- **Project civ5map A/B** (`tools/x64-dll/civ5map/run_ab.py --config release`): golden `Maps` folder (1 map + 11
  negative inputs), PASS; 0 differing maps in all 3 passes, re-saves 5/15/5 byte-identical
  (`F:/c5-64bit-work/0933s3/wbq2`). The full default map set with `--asan`: section 7.4.
- **D164 identity, headless, Standard** (the 0931 step 3 recipe: `run_server.py`, `continents-standard-fixed-seed.json`,
  turns 0 to 51, compared 0..50 by `perf/evidence/0438/idtrace.py`): two copies of 0914's release layout
  `F:/c5-64bit-work/0914/srv/bin` (game DLL `3dfbcfd9...`, server.exe `902c46d0...`) that differ only in
  `CvGameCore_Expansion2.dll`/`.pdb` (old `3dfbcfd9...` against new `b3817fc0...`). Both runs rc 0; **IDENTICAL**,
  16 tables, 20,440 rows (the same 20,439 per-turn rows as 0931 step 3's run of the same layout). Output
  `F:/c5-64bit-work/0933s3/ident/`; script `C:/c5-64bit-work/0933s3/scripts/ident_0933.sh` (scratch). The FLua nil
  change (3.1) moved nothing in this game.
- **D164 identity on a world-builder map:** the same with `earth-small-fixed-seed.json` (`Assets/Maps/Earth_Small.Civ5Map`,
  80 x 52), turns 0 to 21, compared 0..20: **IDENTICAL**, 16 tables, 6,801 rows (`F:/c5-64bit-work/0933s3/ident-wb/`).
  The headless host sets the `.Civ5Map` as the pregame map script (`isWBMapScript`), and the DLL's world-builder loader
  then reads it through `CvWorldBuilderMap` `[I]` (call path not traced).
- Wall times are not measurements: the workstation was loaded and no timing is taken there (D106).

### 7.4 The full civ5map A/B with AddressSanitizer, and the product-path launch

- `[L]` 2026-11-29 18:45-18:51: `tools/x64-dll/civ5map/run_ab.py --config release --steam-install
  F:/c5-64bit-work/golden/civ5-steam-build4390913-ws --asan` (the default map set: the golden install's maps and the
  Hormigas and Play The World Extended map packs) gave `PASS: 100 maps + 11 negative inputs, 3 passes, reference loads
  100 of 100`, with 0 differing maps in every comparison (closed-x86 against ours-x64 in all three passes, and against
  ours-x64-asan in the game pass). Re-saves: game 494/500 byte-identical and 6 explained, the same for ASan;
  noscenario 510/510; notypes 490/500 with 10 explained; 0 differing. The explained differences are the reference's
  undefined bytes (SPEC 12.4, 12.11). No AddressSanitizer report. Output `F:/c5-64bit-work/0933s3/wbfull`.
- `[L]` **Product path PASS** on `c5h-55-mpk`, which MC-B granted 2026-11-29 18:5x-20:30 (C:, VP 5.5 in the modpack
  form, profile modpack55, EXE build 26577625). Timeline 18:58-19:12. The layout was laid by
  `server/evidence/0865/laympk.py prep` from the build folder `F:/c5-64bit-work/0933s3/pp-build`: `bin` = 0914's
  release layout with only the clean-room DLL, laid as `VP64/CvGameCore_Expansion2_x64.dll` `b3817fc0...`;
  `proxy/bin` = 0895's proxy `c61c5cb3...` and helper `bc7cc914...` (same pin and deps); composite =
  `C:/c5-64bit-work/0895/shell-build/bin/shell_composite.dll` `d7e0096b...`. Then the helper was turned on.
  - A copy of `keep/vp55-saves/MPK55-STD-T0019.Civ5Save` (`fefe04b7...`) was put in as `IMPL0933S3-MPK55-T0019` and
    loaded hidden: turn 20, the server's save variant check "22 major civilizations ... loads".
  - `turns.py end` + `wait` three times: turns 20 -> 21 -> 22 -> 23, about 3 s each.
  - `UI.SaveGame("IMPL0933S3-T23")` wrote 395,858 B (`1c71f764...`).
  - A safe stop (`cli.py stop` rc 0, leftovers clean), then a new launch loading `IMPL0933S3-T23`. The server read
    the save body as "Release-5.5-40-gac472986a8 Copy", so this save was written by the new DLL. The game was at turn
    23; one more turn was played to 24, then a safe stop (rc 0).
  - Both runs: the EXE ended with exit code 15 (the harness's stop; "not a crash code; no exe-crash report"), scratch
    Lua errors 0, no box.
  - Clean-up: `laympk.py restore` "restore ok", full `provision.py verify` ok, front-end files original, both save
    copies removed (kept in `C:/c5-64bit-work/0933s3/pp/keep-*.Civ5Save`). The game's own autosaves of turns 20-23
    (`Saves/single/auto/AutoSave_00{20..23}`, `AutoSave_Post_00{20..23}`) stay, as after 0931's run.
  - The instance was released at 19:12. Logs: `C:/c5-64bit-work/0933s3/pp/lay/pp/runs-Logs-VP64/run/20261129-185944-31604-1`
    and `.../20261129-190434-48508-1`. Driver: `C:/c5-64bit-work/0933s3/scripts/pp_0933.sh` (scratch; a cut-down copy
    of `server/evidence/0865/drv_0865.sh`).
  - The load reads the save through FDataStream and FAutoArchive in the new DLL, and the in-game save writes through
    them.
  - Trap `[L]`: the at-rest proxy layout names the x64 DLL `VP64/CvGameCore_Expansion2_x64.dll`, not
    `VP64/CvGameCore_Expansion2.dll`.
- A world-builder map start on the product path was not run (a modpack instance with the grant's time window). The
  headless Earth_Small identity run (7.3) covers loading a `.Civ5Map` through the DLL.

### 7.5 Notes for the MC (outside this ticket's files)

- `tools/export/check.py` (2026-11-29, `--rev HEAD --since 33c3fcb44`): before 0931 step 3 reached main, the
  `tools/x64-dll/closedlib-stubs/` temporary entry let through 18 hits. They were exactly the D332 header lines of the
  9 new files ("no decompiled or disassembled", 2 hits each); nothing else in the folder matched. After the rebase onto
  main with 0931 step 3, which accepts the D332 header as a negation, the check gives `PASS: 0 new findings` and the
  entry lets through 0 hits. The entry (`check.py` lines 335-337 at the time of writing) can now be removed; this
  branch leaves `check.py` alone (not in the ticket's files).
- Still in `closedlib-stubs/`, left as they were: the `SYMBOLS-*.md` notes, which describe the removed code's x86
  evidence (section 4: the MC decides whether they stay in `tools/`), and `build_stubs.py`'s `LUAC_PATCH` comment.
  That comment states how the game's `lua51_Win32.dll` rounds numbers to integers by naming a function address and its
  x87 instructions. It is the stock Lua build's behaviour, not a closed library, but it reads like a disassembly
  citation.
- `proxy/src/proxy_hooks_human.cpp:194` cites the removed `FExeExports.cpp` in a comment, for the
  `GetProcAddress(GetModuleHandle(NULL), ...)` lookup. The new `fw_host.cpp` does the same lookup (SPEC 7).
- `ops/effectiveness/coverage.md` and closed tracker issues name the old file names (history; left alone).
