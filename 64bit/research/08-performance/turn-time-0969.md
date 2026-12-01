# Ticket 0969: the testbed's x86 host runs take their mods from the save's header

Ticket 0969 (2026-11-30, impl-0969), from 0911's tooling draft (`turn-time-now.md` section 5.2). Tooling only: no DLL,
EXE or game change, no live run. Marks: `[C]` read in code or checked offline against files, `[I]` inferred.

## 1. What was wrong

`tools/testbed/jobs/hostruns.py` (the run of every testbed headless series: `headless_series.py`, `capacity.py`,
`perf/tbjobs/series.py`, `addrspace_ab.py --headless`, `tools/x64-dll/pgo/tbseries.py`) gave c5h a fixed mod list,
`MODS = [CP d1b6328c...:151, VP 8411a7a8...:17]`, VP 5.4.8's versions `[C]`. A VP 5.5 save lists CP **v152**, so an
x86 run of a 5.5 save needed the caller to patch `hostruns.MODS` in its own process (0911's `job0911.py` did:
`MODS55`, `turn-time-now.md` Method) `[C]`.

## 2. What hostruns.py does now (branch `task-0969-hostruns-55`)

The x86 run's `--mod ID:VER` list is `mods_for(opts)` `[C]`:

1. `opts["mod_ids"]` when the caller gives one (a list of `"<id>:<version>"`; `[]` = no mods) -> source `opts`;
2. else the mod list in the save's header -> source `header` (`save_mods(path)`: reads at most 1 MiB of the file and
   walks the header fields in the order of `tools/d10/savecmp.py` `header()`, which `tools/d10/run_d10.py` uses for
   the same purpose; Python 3.8 standard library, so the job copy needs nothing from `tools/d10`);
3. else `MODS` (still 5.4.8's pair) -> source `fallback: <why>` (file missing, not a `CIV5` file, header cut short).

An empty list (a save without mods, e.g. a DLC-VP new-game save) gives c5h `--no-mods` and no `--mods-dir` /
`--no-addins`, the form of `run_d10.py` `Hosts.c5h`; before 0969 such a save was run with 5.4.8's two mods. The x86 run
record gains `"mods": {"ids": [...], "source": "header" | "opts" | "fallback: ..."}` (absent for `series.py`'s
`SpecRun`, which does not call `Run.__init__`). The x64 arm is unchanged (the server reads the save itself).

Callers need no change: a 5.5 series is the 5.4.8 command with the 5.5 save, mods tree, database, localization and game
folder. A caller that patches `hostruns.MODS` (job0911.py) keeps working: for 0911's saves the header gives the same
list, and the patched list is the fallback. No caller passes `mod_ids` yet; wiring a `--mod` option into
`headless_series.py` / `capacity.py` / `series.py` was left out (outside the ticket's files and not needed while the
header is readable).

## 3. Checks (2026-11-30, workstation, offline)

- `save_mods` against `savecmp.header` on the project's saves `[C]`: `F:/c5-64bit-work/0771/saves/` (six VP 5.5 saves:
  VP55-HUGE_0350(-B), HI-0771-LC21B55-T200, HI-0771-L30M43-55-T200, HI-0580-LARGE-M43-SCENE-55,
  HI-4506-LARGE-SCENE-55) all give `[CP:152, VP:17]`; `F:/c5-64bit-work/reference-saves/` Release-5.4.8-HUGE_0350
  gives `[CP:151, VP:17]`, Release-5.5-HUGE_0350 `[CP:152, VP:17]`. Every header is 884-905 bytes.
- 34 DLC-VP saves (each with a DLC list, none with mods), read only: `save_mods` equals `savecmp.header`'s list on all
  34 (all empty) `[C]`.
- Unit tests `tools/testbed/tests/test_hostruns_mods.py` (7 tests, synthetic headers, no game file read): header of a
  5.5 save, agreement with `savecmp.header` on four header shapes, the x86 command's `--mod` list, `--no-mods` for a
  save without mods, `mod_ids` winning, the fallback on a bad, short or missing file, a patched `MODS` as fallback.
  `test_jobs.py` (11) still passes.

Run: `python -I -X utf8 -m unittest discover -s tools/testbed/tests -p test_hostruns_mods.py`.

## 4. Not covered

- No live testbed run was made with the change (none needed for the command line; a 5.5 x86 series on oldpc would
  confirm it end to end) `[I]`.
- The 5.5 x86 arm still needs a game folder without the DLC folders the save's header does not list (DLC_SP_Maps,
  VP_MODPACK_5_5, VT; `run_d10.py` `GameDirs.for_save`), which job0911.py also patched in. That is the caller's
  `--game-dir`, not hostruns' mod list; a later ticket could derive it from the same header (its `dlc` field).
