# The camera pan of the auto unit cycle: where its time goes (ticket 0904, epic 0686)

Written 2026-11-29 from 02:30 EST by impl-0904 (account B, branch `task-0904-auto-cycle-pan-cost`). Marks: `[C]` read in
the code, `[L]` measured live, `[I]` inferred. Times are EST. **Current state: section 1, with fix 1 measured in
section 8 (ticket 0917, 2026-11-29): the sort's memoisation takes 17.9 ms [13.4, 22.5] off the auto pan's first frame,
+19.3 ms over stock remain (mostly fix 2's action loop); fix 2 measured in section 9 (ticket 0918, 2026-11-29): the
unit panel's actions through one Game.CanHandleActions take another 10.4 ms [7.0, 13.8] off it (65.8 -> 46.7 -> 36.4 ms
from the release through 0917 to 0918), not shipped (needs the fork DLL and the owner's yes).**

The owner's report (2026-11-29 01:2x): "camera panning performance seems particularly bad on the 'auto unit selection
advance' option that automatically pans the camera to the next unit." Related: 0748/0738 (pan start), 0749/0822 (the
idle bakes after a load), 0659/0663 (far camera jumps), 0882/0899 (post-load bakes), frame-rate-phase2.md (epic 0686).

## 1. Answer

- **Reproduced, grade A** `[L]` (laptop, 6 interleaved stock/product launch pairs, 2026-11-29 03:05-04:54, the 0.1b5h2
  release installer's own layout, huge T350, 78 auto pans an arm): every pan the auto unit cycle makes **starts with one
  long frame in the product: 66.7 ms against stock's 29.3 ms, +37.4 ms [+32.9, +42.0]** (per-launch means, n = 6 an arm,
  smallest detectable 6.2 ms). The rest of the pan is also slower (longest later interval +13.5 ms [+12.4, +14.6], 54.2
  against 70.2 frames a second), and the glide lasts longer (868 against 679 ms) because it is counted in frames `[I]`.
- **A manual drag of the same screen vector has no such frame** (first interval +1.4 ms [-1.5, +4.3]); it shows only the
  product's general frame deficit (48.1 against 58.0 frames a second, the known epic 0686 gap). So the "particularly
  bad" pans are the selection, not the camera.
- **Where the time goes** `[L, C]`: in that one EXE frame the unit panel's Lua (VP's EUI `UnitPanel.lua`) runs three
  loops for the new selection, and in the product every DLL call they make crosses to the server: about 8,000 more Lua
  calls than a drag's window and 5,300 more engine calls back (four per `Game.CanHandleAction`). Timed alone (4.3,
  n = 15 an arm): the unit list's distance sort **31.5 against 4.7 ms**, the action loop (553 `CanHandleAction`)
  **16.4 against 4.5 ms**, the promotions loop 8.0 against 6.5 ms. The composite's split agrees: the EXE's own work
  before the insertion peaks at 56.5 ms in an auto pan's window against 19.5 in a drag's; the server's pass (22.6
  against 18.6 ms max) and the lockstep wait (15.8 against 9.1 ms max) are not that frame.
- **The fix, named** (section 5): first, compute each unit's distance once in the unit list's sort (Lua only: the
  memoised pattern measured 1.1 ms in the product instead of 31.5); second, `Game.CanHandleAction`'s four engine calls
  back (a batch Lua call in the DLL, or a product-only answer of three of them in the server). Together about 39 of the
  40 ms the loops cost over stock; what remains of the pan's deficit is epic 0686's general frame gap and the long
  glides' plot queries.

## 2. What the game does when a unit's moves end with the auto unit cycle on `[C]`

- The option is the player's "auto unit cycle" (`UserSettings.ini [InterfaceSettings] AutoUnitCycle`, Lua
  `OptionsManager.Get/SetAutoUnitCycle_Cached`). The DLL asks the EXE for it through `DoAutoUnitCycle()`.
- When the selected unit can no longer be selected (its moves used, a skip, a fortify, its death), the DLL sets the
  EXE's cycle counter (`setCycleSelectionCounter(1)`, `CvUnit.cpp`). The EXE then calls the DLL's
  `CvGame::updateSelectionList` (`CvGame.cpp` 2016-2057). With the option on, that calls `cycleUnits(true)`, which
  selects the next unit (`selectUnit`) and calls the EXE's `lookAtSelectionPlot()` (`CvGame.cpp` about 2650). The EXE
  moves its camera from where it is to the new selection.
- In the product the DLL runs in the server, so each of these calls (`DoAutoUnitCycle`, `GetHeadSelectedUnit`,
  `selectUnit`'s interface calls, `lookAtSelectionPlot`) crosses the process boundary. The new selection also makes
  the EXE's Lua (the unit panel, the plot help, EUI's panels) ask the DLL about the new unit; each such call crosses too
  unless the proxy answers it locally.
- The camera's move itself is the EXE's. Its controller update moves the camera toward its target (camera-and-picking.md
  2, the controller update "glide"); the server draws each EXE frame's camera under exact lockstep (D242).

## 3. The method (both arms alike) `[C: the scripts]`

`perf/evidence/0904/job0904.py` (one headed testbed job = one stock launch and one product launch on the same copy,
after job0867.py) and `meas0904.py` (the measurement):
- **Builds.** Stock: the copy's own VP 5.5 32-bit DLL. Product: the 0.1b5h2 release installer
  (`VP64-Patch-0.1b5h2-for-VP5.5.exe`, SHA-256 `366edec2...`), laid by itself on the copy with its own options, after
  `provision.py set-dll` VP 5.5's own DLL (the player's state).
- **Game.** Laptop copy `tb1-55` (VP 5.5, EXE 4390913), save `VP55-HUGE_0350-B` (huge, turn 350), CP + VP + EUI,
  windowed 1920 x 1080 requested, vsync off, no harness cap, quick movement and combat on.
- **The stimulus.** Per cycle, the head selected unit A gets the "skip turn" action (`Game.HandleAction` of the
  `MISSION_SKIP` action, as the unit panel's button). The game's own path then selects the next unit B and pans to it.
  When fewer units are ready than cycles, waiting units with moves left are woken first (`COMMAND_WAKE`, a test copy;
  nothing is saved).
- **The comparator.** A left-button drag by the same screen vector (A's plot centre, read by the EXE's camera, to the
  client's centre: the ground follows the cursor, so the camera travels the same ground vector back toward A), over
  `--drag-ms`.
- **Instruments, both arms.** `server/evidence/0748/cam0748.py` (read only: one row per EXE frame with a new camera,
  QPC); the Lua frame hook (`Events.LocalMachineAppUpdate`, `os.clock()` of every EXE frame); meas0867's load sampler.
  **Product only:** the composite's lockstep CSV (`lockstep_csv=1`), the server's `pass long:` lines (TEST ONLY
  `render_pass_long_ms=8`), and a labelled proxy snapshot around each stimulus (`vpproxy-snapshot-methods.tsv`: the
  calls crossed and answered locally per method).
- **Analysis.** `perf/evidence/0904/an0904.py`: per stimulus the latency to the first camera change, the move's
  duration, frames, fps, longest gap, the intervals over 50 ms, the travel; per arm and kind the statistics; product -
  stock and auto - drag with Welch intervals.

## 4. Results

### 4.1 The exploratory pair (job `20261129-024530-1cf5`, 2026-11-29 02:47-03:01, grade C: one launch an arm) `[L]`

Laptop `tb1-55`, order stock then product, 12 skips an arm (`--cycles 12 --csv --pass-long-ms 8`), rc 0, every file
back by hash. Load: `alone=True undisturbed=False foreign_cores=0.292`. Client 3825 x 2087. The scene: turn 350, map 128 x
80, 764 units, 118 cities; the active player has 68 units, 45 of them ready to select. Of the 12 skips, 9 moved the
camera by 112-3,321 world units (plot distances 2-58); 3 selected a unit on the same plot. The same 9 pans in both arms:
travel 1,030.5 against 1,030.6 world units (mean). Means over the 9 pans (an0904.py; camera frames = cam0748's
view-matrix rows):

| metric | stock auto | product auto | product - stock (95 %) | stock drag | product drag | product - stock |
|---|---|---|---|---|---|---|
| first camera interval of the move, ms | **27.6** | **67.6** | **+40.0 [+29.7, +50.3]** | 13.3 | 18.0 | +4.7 [+0.4, +9.0] |
| longest later interval, ms | 20.2 | 38.6 | +18.4 [+8.6, +28.2] | 59.3 | 59.3 | +0.1 [-56, +56] |
| frames a second after the first | 71.8 | 48.7 | -23.1 [-33.1, -13.1] | 58.7 | 48.7 | -10.0 [-31, +11] |
| move duration, ms | 695 | 973 | +278 [+3, +552] | 892 | 968 | +76 |
| camera frames in the move | 49.1 | 45.0 | -4.1 [-16.5, +8.3] | 48.4 | 42.1 | -6.3 |
| EXE frames over 50 ms in the 3 s (Lua hook) | 0 | 1.33 | | 0 | 0 | |

- **The cost is one frame at the start of each auto pan.** In every one of the 9 product pans the camera's second frame
  came 46-84 ms after its first; in stock 23-35 ms. The composite's CSV puts the EXE's own work before the insertion
  (`ins - pub`) at 36-79 ms in the present 37-80 ms after the move's first frame: the EXE's main thread, not the server
  (the server's pass in those windows: 14.2 ms mean, 24.3 ms max; the insertion wait 5.2 ms mean).
- **It is the selection, not the camera.** The drag of the same screen vector shows no long first frame in either arm
  (+4.7 ms) and the same longest interval (59.3 against 59.3 ms; the drags' own hitches are the posted drag's, both arms).
- **What runs in that frame: the unit panel's Lua, every call crossing to the server** (the proxy's labelled snapshots,
  pre<i> -> cyc<i> against prd<i> -> drg<i>):
  - an auto stimulus crossed 9,205 `rt:LuaCall` (UI Lua -> the DLL in the server) against 1,286 for a drag, which is
    8,400 more for about 200 frames;
  - the server served 6,339 engine calls back to the EXE against 1,136; the extra are four a call of
    `Game.CanHandleAction`: `GetHeadSelectedUnit` 1,090, `shiftKey` 1,081, `isCitySelection` 1,081,
    `CanDoInterfaceMode` 1,060, plus `Push(int)` 642 and `CallTestAll` 210 (the Lua hooks VP raises);
  - the run's Lua totals (`proxy-lua-calls.tsv`, the server's time per call): `Game.CanHandleAction` 15,688 calls, about
    1,300 a selection, **18.6 us each** (24 ms a selection); `Unit.IsHasPromotion` 13,605, `Unit.GetX`/`GetY` 13,160
    each, `Player.GetUnitByID` 12,522, `Map.PlotDistance` 11,947 (about 1,000-1,100 a selection each `[I: the totals
    / 12; the rest and drag windows make about 4 Lua calls a frame]`).
- **The Lua that makes them** `[C: VP 5.5's "(3a) VP - EUI Compatibility Files/LUA/UnitPanel.lua", read only]`:
  - `UpdateUnitActions` loops over every row of `GameInfoActions` and calls `Game.CanHandleAction(actionID, plot,
    true)` for each visible one, then again with `false` for those shown. `CvGame::canHandleAction` asks the EXE
    `shiftKey()`, `isCitySelection()`, `GetHeadSelectedUnit()` and `CanDoInterfaceMode()` each time (`CvGame.cpp`
    3190-), so in the product one action costs one crossing out and four back;
  - `UpdateDisplayNow`, when the selected unit changed: `Controls.UnitStack:SortChildren(sortUnitsByDistanceToSelectedUnit)`.
    Each comparison calls `GetUnitByID` twice, `GetX`/`GetY` six times and `Map.PlotDistance` twice: about 10
    crossings a comparison, a few hundred comparisons for 68 units;
  - `UpdateUnitPromotions`: `unit:IsHasPromotion(id)` for every row of `UnitPromotions`.
  - The panel runs them in the next frame after the selection (`ContextPtr:SetUpdate(UpdateDisplayNow)`), so they land
    in one EXE frame.
- **The second, smaller part: long glides.** The pans of 1,957-3,321 world units also have 40-67 ms intervals during
  the move (job pan 6: 13 such intervals). Their windows cross about 3,000 more plot queries than a drag (`GetPlot`,
  `IsRevealed`, `GetActiveFogOfWarMode`, `GetFeatureType`, `GetImprovementType`, `GetTerrainType`, the terrain's
  `GetWorldSoundscapeScriptId`). The plots coming into view are asked for one by one, and the drags travel less (114
  world units mean). The server's long passes in auto windows hold more `predraw` (117 against 58 ms summed) `[L]`.
  Which share is the plot queries and which the server is not split `[I]`.
- **The glide counts frames, not time** `[I: about the same number of camera frames in both arms (49 against 45) over
  695 against 973 ms]`, so a slower frame rate also makes the pan last longer.

### 4.2 The series (6 pair jobs, ABBA-style order sp ps sp ps sp ps, 16 skips an arm)

Jobs `20261129-030419-843c`, `-032110-4612`, `-034046-3b1e`, `-035822-b274`, `-041720-885e`, `-043614-2e8c`
(2026-11-29 03:05-04:54), each rc 0 and restored by hash (stock_restore ok; the DLL, vpproxy.ini and shell_composite.ini
back equal). One process at a time on the laptop: `alone=True undisturbed=False`, foreign cores 0.21-0.23. 16 skips an
arm a launch: 324 stimuli, 288 pans (36 skips selected a unit on the same plot); the same pans in both arms (travel 860.6
against 860.7 world units mean, plot distance 1-58). Run with `--cycles 16 --csv --pass-long-ms 8` (a TEST ONLY
server.cfg line in the product arm). Tables: `F:/c5-64bit-work/0904/series/an.txt` and `an.json` (an0904.py over the
six jobs).

Per-launch means (each launch's mean over its pans; n = 6 an arm; the Welch and the job-paired intervals agree):

| metric | stock | product | product - stock (95 %) | smallest detectable |
|---|---|---|---|---|
| auto: first camera interval, ms | 29.29 | 66.72 | **+37.43 [+32.90, +41.95]** | 6.20 |
| auto: EXE frame max in the 3 s (Lua hook), ms | 31.05 | 65.15 | +34.10 [+29.92, +38.28] | 5.74 |
| auto: EXE frames over 50 ms a pan | 0.01 | 1.21 | +1.19 [+0.94, +1.44] | 0.34 |
| auto: longest later interval, ms | 22.12 | 35.61 | +13.49 [+12.42, +14.56] | 1.48 |
| auto: frames a second after the first | 70.15 | 54.24 | -15.91 [-17.09, -14.72] | 1.64 |
| auto: duration, ms (camera frames) | 679 (47.0) | 868 (44.1) | +189 [+173, +205] | 22 |
| drag: first camera interval, ms | 15.93 | 17.36 | +1.43 [-1.46, +4.32] | 3.94 |
| drag: longest interval, ms | 56.27 | 61.92 | +5.64 [-1.67, +12.96] | 10.09 |
| drag: frames a second | 58.03 | 48.06 | -9.97 [-14.76, -5.19] | 6.67 |
| EXE frame at rest before the input (hook), ms | 13.07 | 15.30 | +2.23 [+1.59, +2.86] | 0.88 |

Within an arm, auto - drag on the first interval: stock +13.4 ms [+10.6, +16.2] (stock has a selection frame too),
product +49.4 ms [+46.3, +52.4] (per pan, n = 78 and 66).

Product only, per pan (78 auto, 66 drag): the EXE's own work before the insertion (`ins - pub`) max 56.5 against 19.5
ms, mean 11.3 against 9.5; the insertion wait max 15.8 against 9.1; the server's pass max 22.6 against 18.6, mean 13.3
against 12.7; the long passes' predraw 72.9 against 52.4 ms summed. Proxy snapshots a stimulus: 94,028 calls out over
202 frames (479 a frame) against 66,268 over 318 (211 a frame); 6,355 served back against 1,032.

Statistics: grade A by PERFORMANCE.md 2.6 for the launch-level rows (6 interleaved launches an arm, quiet testbed jobs,
one process at a time, load recorded), on the laptop only. Builds: the installer `VP64-Patch-0.1b5h2-for-VP5.5.exe`
(SHA-256 `366edec2...`) laid on `tb1-55`; stock = the copy's VP 5.5 DLL. Statistics and AI logging as the copy and the
installer have them; no AI turn is played (the player's turn only).

### 4.3 The three selection loops timed alone (meas0904's LUA_MICRO, jobs 2-6) `[L]`

The same Lua chunk in both arms, in the harness's Lua state, on the head selected unit after the cycles (3 repeats an
arm a job; the Lua clock counts whole milliseconds). Jobs 2-6, n = 15 an arm (the memoised pattern jobs 4-6, n = 9):

| loop (what EUI's unit panel does at a selection) | calls | stock ms | product ms | product - stock |
|---|---|---|---|---|
| `Game.CanHandleAction(i, plot, true)` for every visible action (553 rows) | 553 | 4.47 [3.92, 5.02] | 16.40 [14.97, 17.83] | +11.9 |
| the distance sort's comparison pattern, 536 comparisons (2 `GetUnitByID`, 6 `GetX`/`GetY`, 2 `PlotDistance`) | about 5,400 | 4.67 [4.02, 5.32] | 31.53 [28.72, 34.35] | +26.9 |
| the same 536 comparisons on distances computed once (fix route 1: 68 units x 4 calls) | about 270 | 0.33 | 1.11 [0.65, 1.57] | +0.8 |
| `unit:IsHasPromotion` over 429 `UnitPromotions` rows (the row iteration alone: 5.93 / 6.07 ms) | 429 | 6.53 | 8.00 | +1.5 |

The extras of the panel's three loops add to about 40 ms, the measured extra of the first frame (+37.4 ms
[+32.9, +42.0]). The real panel's comparison
count depends on its sort `[I: about n log n for 68 units, 400-550]`; `CanHandleAction` ran about 1,300 times a
selection in the exploratory run (15,688 / 12), so the panel runs its action loop more than once a selection `[I]`.

## 5. The fix, for the MC (no product code changed in this ticket)

Ranked by the time they remove from the selection's frame (laptop, 4.3; the first frame's extra is +37.4 ms):

1. **The unit list's sort: compute each unit's distance once** (measured by ticket 0917, section 8: **17.9 ms** of the
   first interval [13.4, 22.5]; corrected 2026-11-29, was "about 27 of the 40 ms" from the micro chunk's 536
   comparisons, while the real panel's sort makes about 280: about 2,800 crossings, not 5,400; the memoised pattern
   measured 1.1 ms in the product against 31.5). Done by 0917 (built, shipping pending the owner). A Lua-only change in VP's
   `(3a) VP - EUI Compatibility Files/LUA/UnitPanel.lua`, `UpdateDisplayNow` / `sortUnitsByDistanceToSelectedUnit`: read
   the head unit's position once and each ribbon unit's distance once into a table keyed by its id before
   `Controls.UnitStack:SortChildren`, then compare table entries (68 units: about 270 calls instead of about 5,400). The
   same order, so the same picture. Delivery: an upstream VP pull request, and in the meantime the installer lays VP's
   fixed file where the installed file has the release's exact hash (ticket 0638's route, D225). A product-only
   alternative without a Lua change: the proxy answers `Map.PlotDistance` locally (a pure function of the two plots and
   the map's size and wrap; about 1,070 of the 5,400 crossings) and `Player.GetUnitByID` / `Unit.GetX` / `GetY` from a
   mirror of the active player's unit positions (epic 0042 keeps unit positions for EUI's flags) `[I: that mirror's fit
   not checked]`. Files: `proxy/src/` (the UI-Lua local answers, `ProxyLocal`).
2. **`Game.CanHandleAction`'s four engine calls back** (about 12 ms a pass of the action loop). Done by 0918 with
   route (a) (section 9, 2026-11-29: -10.4 ms [7.0, 13.8] on the first interval against 0917; built, not shipped; route
   (b) would have removed only about 3 of the 8 crossings a call, 9.1). Each call asks the EXE
   `shiftKey`, `isCitySelection`, `GetHeadSelectedUnit` and `CanDoInterfaceMode` (`CvGame::canHandleAction`). Two
   routes: (a) a batch Lua function in the DLL, `Game.CanHandleActions(plot, bTestVisible)` returning the whole list in
   one call (fork: `CvGameCoreDLL_Expansion2/Lua/CvLuaGame.{h,cpp}`, `CvGame.cpp`), used by the same UnitPanel.lua when
   present: one crossing instead of about 2,700 (in and out) a pass, and faster on the 32-bit DLL too; (b) product-only:
   the proxy sends the EXE's `shiftKey`, `isCitySelection` and the head selected unit with each UI Lua call, and the
   server answers those three from the call's values while the EXE's UI thread is blocked in that call (`proxy/src/`
   the Lua call path, `server/src/` the engine stub) `[I: correct only while the EXE cannot change them during the
   call; three of the four calls back]`.
3. **The promotions loop** (about 1.5 ms): leave it.
4. **The long glides' plot queries and the server's predraw** (section 4.1, the second part): not split here; a
   follow-up measurement if the first frame's fix does not bring the pans to stock's.

Epic 0686 (frame pacing): this is a new item for its list, apart from F0-F4 (frame-rate-phase2.md 4.3): an
EXE-main-thread cost per selection, from UI Lua crossing call by call.

## 6. Not verified

- The micro chunk runs in the harness's Lua state, not in the unit panel's; the crossing cost of a call is the same on
  either channel `[I]`.
- How often the unit panel runs its action loop per selection (more than once, 4.3) was not traced.
- Only the laptop (Quadro P3000, i7-7700HQ, EXE 4390913), the huge T350 save, quick modes on, vsync off. A player with
  fewer units has a shorter sort (it grows with the units: n log n).
- The first frame's cost in the owner's own session was not read (no report of theirs was used).
- No fix was built or run: the gains in section 5 are the timed patterns of 4.3, not a patched unit panel.
- The real panel's loop counts in that frame (its sort's comparisons, the action loop's passes) are inferred from
  the proxy's totals and the code, not counted inside the panel.
- The long glides' extra (the longest later interval +13.5 ms, against +5.6 ms not significant on the shorter drags)
  is not split between the plot queries crossing and the server's predraw.
- The meas0904 skip uses `Game.HandleAction` through the Lua channel, as the unit panel's button does; the owner's
  pans follow a move that used the unit's moves. Both end in the same `updateSelectionList` path `[C]`.

## 7. Commands

```
# offline checks
python -X utf8 -m unittest discover -s perf/evidence/0904 -p test_an0904.py
python -I -X utf8 perf/evidence/0904/job0904.py --save VP55-HUGE_0350-B --dry-run
# the laptop series (in the background, inside MC-B's grant; the job runs the submitting HEAD: commit first)
# (the harness natives first: cmd //c "$(cygpath -w "$PWD/tools/harness/native/build.bat")")
ORDERS="sp ps sp ps sp ps" OUT=F:/c5-64bit-work/0904/series JOBARGS="--cycles 16 --csv --pass-long-ms 8" \
  bash perf/evidence/0904/series0904.sh          # about 17 min a pair job on the huge T350 save
# the tables (plain python: drag0738's helpers import OpenCV from the user site)
python -X utf8 perf/evidence/0904/an0904.py F:/c5-64bit-work/0904/series/2026* --json <f> --tsv <f>
```

## 8. Fix 1 measured: the unit panel's sort with each distance computed once (ticket 0917, 2026-11-29)

Written 2026-11-29 10:3x by impl-0917 (account A, branch `task-0917-unitpanel-distance-memo`). The change:
`tools/installer/vp_own_fixes.py` `unitpanel-sort` (`../03-dll-engine-boundary/upstream-lua-fixes.md` section 9).

### 8.1 Method `[C: the scripts]`

`perf/evidence/0917/job0917.py`: 0904's job with arms by letter, one launch each on the same copy: s = stock (the
copy's VP 5.5), p = product (the 0.1b5h2 installer laid, as 0904), f = product with the fixed `UnitPanel.lua` laid by
copy over VP's after the installer (VP's file kept, its SHA-256 `fbf8cab0...` checked before and put back by hash after
the stop), t = stock with the fixed file (acceptance (5)). Everything else is 0904's (save `VP55-HUGE_0350-B`, 16
skips, `--csv --pass-long-ms 8`, quick modes on, vsync off, meas0904's measurement). Each arm also runs LUA_EQUIV after
its cycles: the release's comparator and the fixed one (the very text of the edits, in the harness's InGame Lua state,
the same game calls) over every ordered pair of the active player's 68 units plus one missing ID, and an insertion
sort with each. Analysis `perf/evidence/0917/an0917.py` (an0904's per-stimulus metrics, the arm named by its folder;
launches as the runs, Welch and job-paired intervals; the Lua crossings per stimulus window from the proxy's labelled
snapshots). On 0904's own series an0917 gives 0904's numbers (product - stock first interval +37.43 [32.90, 41.95]).

Series: laptop `tb1-55` (EXE 4390913), 6 quiet headed jobs, orders `spft fps pfs sfp psf fsp` (each of s, p, f once
in each position twice), jobs `20261129-074912-2140`, `-082232-bfc7`, `-084743-5802`, `-091254-36b4`,
`-093829-2d59`, `-100439-a4b6`, 2026-11-29 07:49-10:30, each rc 0, `alone=True undisturbed=False`, foreign cores
0.25-0.27; every arm's file and DLL back by hash. About 8 min a launch. Tables `perf/evidence/0917/an0917-series.tsv`
(and `F:/c5-64bit-work/0917/series/an0917.json`).

### 8.2 Results `[L]` (per-launch means, n = 6 an arm, 78 auto pans and 60 drags an arm)

| metric | stock | product | product + fix | fix - product (95 %) | fix - stock (95 %) |
|---|---|---|---|---|---|
| auto: first camera interval, ms | 24.59 | 61.85 | **43.91** | **-17.94 [-22.47, -13.42]** (paired -17.94 [-21.60, -14.29]; mdd 6.3) | +19.32 [+16.64, +22.01] |
| auto: EXE frame max in the 3 s (Lua hook), ms | 28.32 | 60.40 | 43.03 | -17.37 [-21.54, -13.20] | +14.71 [+11.75, +17.66] |
| auto: EXE frames over 50 ms a pan | 0.03 | 1.08 | 0.28 | -0.79 [-1.07, -0.52] | +0.26 [+0.12, +0.40] |
| auto: the EXE's own work before the insertion, max (composite CSV), ms | - | 56.34 | 37.91 | -18.44 [-22.47, -14.40] | - |
| auto: longest later interval, ms | 18.28 | 28.36 | 29.65 | +1.29 [-1.36, +3.94] | +11.37 |
| auto: frames a second after the first | 82.16 | 67.21 | 65.79 | -1.42 [-5.25, +2.41] | -16.37 |
| auto: duration, ms | 593 | 746 | 738 | -8 [-43, +26] | +144 |
| drag: first camera interval, ms | 14.10 | 14.83 | 15.57 | +0.74 [-1.89, +3.36] | +1.47 [-4.08, +7.01] |
| drag: longest interval, ms | 37.71 | 45.05 | 46.02 | +0.96 [-5.82, +7.75] | +8.31 |
| Lua crossings (`rt:LuaCall`) per auto stimulus window | - | 7,010 | 4,184 | -2,827 | - |
| Lua crossings per drag window | - | 414 | 420 | +6 | - |

- The product's deficit reproduces 0904's: product - stock first interval **+37.27 [+32.87, +41.66]** (0904: +37.43).
- **The fix takes 17.9 ms off the first frame of every auto pan and leaves +19.3 ms over stock** (the ticket's
  expectation was "toward about +10 ms"). Nothing else moves: the rest of the pan, the drag (+0.7 ms [-1.9, +3.4]) and
  the frame at rest are unchanged within their intervals. The EXE frames over 50 ms fall from 1.08 to 0.28 a pan.
- **Why it moved, and why less than 0904 expected** `[L]`: the fixed arm crosses 2,827 fewer Lua calls per auto
  stimulus (7,010 -> 4,184; drags unchanged), so the real panel's sort made about 3,100 calls with the release's
  comparator (about 280 comparisons of 68 entries plus its own calls, against 0904's micro chunk of 536 comparisons
  and 5,400 calls). 17.9 ms / 2,827 = 6.3 us a crossing, the per-call cost 0904 measured ((31.5 - 4.7) ms / 5,400 =
  5.0 us). So the sort's share of the deficit was about 18 ms, not 27.
- **What remains of the +19.3 ms** `[I from 4.3 and these rows]`: the action loop's `Game.CanHandleAction` with its four
  engine calls back (micro 13.5 against 4.9 ms in this series, and the panel runs it more than once a selection, 4.3),
  the promotions loop (+1.7 ms), and the product's general frame gap (+2.4 ms at rest). Fix 2 of section 5 is the next
  step for the auto pan's first frame.
- **Same order** `[L]`: LUA_EQUIV in all 19 arms: 68 units, 4,761 ordered pairs, **0 pairs where the two comparators
  differ**, the same insertion-sort order; the release's comparator over the 4,761 pairs took 30-38 ms in stock and
  about 210 ms in the product, the fixed one 2-4 ms (the Lua clock, whole ms). The 16 selections of the auto cycle
  chose the same 16 units in the same order in all 19 launches (one distinct sequence). No `UnitPanel` line in
  `Lua.log` in any arm.
- **The 32-bit game with the fixed file** (arm t, job 1, one launch) `[L]`: the same 16 selections and pans, LUA_EQUIV
  0 differences, first interval 20.90 ms against the same job's stock 22.56 ms (one launch: a smoke, not a
  statistic); micro sort pattern 4.0 / memoised 0 ms.

Statistics: grade A by PERFORMANCE.md 2.6 for the s/p/f rows (6 interleaved launches an arm in rotating order, quiet
testbed jobs, one process at a time, load recorded), laptop only; arm t is one launch.

### 8.3 Not verified

- The fixed file was laid by copy over the installer-laid product, not by an installer carrying the row (the
  installer's handling is proved by the hermetic suites, `../03-dll-engine-boundary/upstream-lua-fixes.md` 9.3).
- Laptop only (Quadro P3000, i7-7700HQ), the huge T350 save with 68 units; a player with fewer units has a shorter sort.
- The split of the remaining +19.3 ms between the action loop, the promotions loop and the general gap is inferred,
  not measured with fix 1 in place.

### 8.4 Commands

```
# the fixed file once (vp_own_fixes.apply on the clone's Release-5.5 file, CRLF): C:/c5-64bit-work/0917/UnitPanel.fixed.lua
ORDERS="spft fps pfs sfp psf fsp" OUT=F:/c5-64bit-work/0917/series FIXED=C:/c5-64bit-work/0917/UnitPanel.fixed.lua \
  FIXED_SHA=806f7cb2b276d61e485021e5c97800b3b0c1778bc778ecd6187ee5a6292c336b JOBARGS="--cycles 16 --csv --pass-long-ms 8" \
  bash perf/evidence/0917/series0917.sh            # in the background; about 25 min a 3-letter job
python -X utf8 perf/evidence/0917/an0917.py F:/c5-64bit-work/0917/series/2026* --tsv <f> --json <f>
```

## 9. Fix 2: the unit panel's actions through one batch call, Game.CanHandleActions (ticket 0918, 2026-11-29)

Written 2026-11-29 from 14:14 EST by impl-0918 (account A, branch `task-0918-canhandleaction-crossings`). Route (a) of
section 5 item 2, approved by the MC (#22865, 14:4x): a batch Lua function in the DLL, used by the unit panel only when
the DLL has it. Shipping waits for the owner's yes with the measured gain; not in beta 6.

### 9.1 Why route (a), not (b) `[L: 0917's fixed-arm snapshots; C: CvGame.cpp]`

In 0917's fixed arm (job `20261129-100439-a4b6`, out/fixed, `vpproxy-snapshot-methods.tsv`, window cyc02, 201 frames)
one auto stimulus served `GetHeadSelectedUnit` 1,128, `isCitySelection` 1,120, `shiftKey` 1,120 and
`CanDoInterfaceMode` 1,099 times back to the EXE, and crossed `ICvPlayer1::GetUnit(int)` 1,504,
`ICvUnit1::IsDelayedDeathExported() const` 1,501 and `ICvUnknown::Destroy()` about 1,500 times to the server. The EXE's
`GetHeadSelectedUnit` turns the selection's head (an IDInfo) into a unit object by asking the DLL for it, so each
`Game.CanHandleAction` is about 8 crossings: the Lua call, four calls back, and three calls forward nested in the
`GetHeadSelectedUnit` callback. Route (b) (the proxy sends shiftKey, isCitySelection and the head unit with the Lua call)
removes three calls back but not the nested three: the proxy too can get the head unit only by that same EXE call, so
about 3 of 8 crossings (`[I]` about 40 %). Route (a) makes the whole loop one Lua crossing plus the four callbacks once
(and `CanDoInterfaceMode` once per interface mode met). `proxy-calls.tsv` of that run times the EXE's side of each
callback: `GetHeadSelectedUnit` 10.4 us a call (it holds the three nested crossings), `CanDoInterfaceMode` 1.8 us,
`shiftKey` 1.0 us, `isCitySelection` 0.95 us.

### 9.2 The change

- **DLL** (fork, local clone `C:/c5-64bit-work/0918/fork`, handle identity D329; not pushed until the hand-back): one
  commit, the same patch-id `b7cc450f2f65` on three branches: `x64-0918-canhandleactions-on-8459e414d` 3a3ebeac1 (on
  8459e414d, 0.1b5h2's x64 DLL commit, for the laptop A/B), `x64-0918-canhandleactions` 9bbfe1907 (on ac472986a, main's
  x64 pin) and `i0-0918-canhandleactions` 63003af46 (on a7949901d, main's i0 pin). (Two earlier forms, amended before
  any push: 7ed916c89 failed the narrowing gate, 366dbf991 tested hidden actions too, see 9.4.) `CvGame::canHandleAction(iAction, pPlot,
  bTestVisible)` is unchanged in behaviour: it calls a new overload with a `CvGame::ActionTestCache*` of NULL. The
  overload reads the shift key, the city selection, the head selected unit and `CanDoInterfaceMode(mode, bTestVisible)`
  through the cache when one is given; the cache asks the engine for each at most once while it lives (the head unit's
  engine reference is kept until the cache ends, as canHandleAction keeps it until it returns). Lua:
  `Game.CanHandleActions(pPlot, bTestVisible [, aiActions])` makes `canHandleAction` for every VISIBLE action
  (`CvActionInfo::isVisible`, the `Visible` of `GameInfoActions`, the rows a unit panel tests) or for the IDs in the
  array, with one cache, and returns a table with `[actionID] = true` for each action allowed. Hidden actions are not
  tested by default because one of them stops the game (9.4). `canDoControl`'s own
  engine reads (`isFocused`, `getSelectionPlot`) stay per action (about 20 control actions).
- **Why the cache is exact inside one call** `[C: CvGame.cpp canHandleAction, CvLuaGame.cpp; I: the EXE side]`: the
  batch is one DLL call; the EXE's UI thread is blocked in it (in the product: in the proxy's wait, which pumps no
  window messages, `proxy_rt.cpp` has no PeekMessage/GetMessage on that path; in the 32-bit game: in the DLL), and
  nothing in canHandleAction selects, presses, opens or changes the interface. So the four values cannot change between
  two actions of the batch. `[I]` A GameEvents hook raised from CanStartMission/canDoCommand runs Lua in the EXE's
  state; a mod whose hook changed the selection in the middle of the loop would see the old selection in the batch
  where the release's loop would see the new one. No such hook is known.
- **Unit panel** (`tools/installer/vp_own_fixes.py` `unitpanel-actions`, `'shipped': False`, so out of
  `for_release`, the fix table and every installer): the visible-actions loop takes `Game.CanHandleActions(plot, true)`
  once; the shown actions are tested with `Game.CanHandleActions(plot, false, <their IDs>)` once; where the DLL has no
  such function (VP's own DLL, the player's 32-bit DLL) the release's calls are made, unchanged. The edits do not touch
  0917's lines and apply with or without them. Shipping: the installer replaces a file by one table row, so the two
  fixes become one row of the file then (vp_lua_fixes.tsv regenerated; a touch outside this ticket).
- **Tests**: `tools/installer/tests/test_vp_own_fixes_actions.py` (6/6, 2026-11-29): the release's whole
  `UpdateUnitActions` and the fixed one, run under Lua 5.1 (lupa) on 120 random scenes, give the same buttons, order,
  enabled state and panel state; with the batch the panel calls `CanHandleAction` 0 times and `CanHandleActions` 1-2
  times; without it, exactly the release's calls; a batch wrong on one action is caught (>= 35 of 40); the fix is not
  shipped; it compiles; release + sort + actions in CRLF is the file the series measured (`d7a0f171...`).

### 9.3 Method (laptop, `perf/evidence/0918/job0918.py`, `series0918.sh`, `an0918.py`) `[C: the scripts]`

0917's job with arms by letter on the laptop's `tb1-55` (VP 5.5, EXE 4390913), save `VP55-HUGE_0350-B`, 16 skips,
`--csv --pass-long-ms 8`, quick modes on, vsync off: o = the 0.1b5h2 installer as is (0904's baseline), f = o + 0917's
UnitPanel.lua (`806f7cb2...`, 0917's arm), c = f + the x64 DLL of 3a3ebeac1 laid over the installer's (`df40f3af...`)
with `VP64/manifest.json`'s `x64_dll.sha256` set to it (both kept and put back by hash), b = c with 0918's
UnitPanel.lua (`d7a0f171...`), u = stock with the 32-bit DLL of 63003af46 (provision.py set-dll) and 0918's panel. The
x64 DLL is built `release-pgo` with 0.1b5h2's own profile (`keep/pgo/vp64-8459e414d.profdata`; 1 hash mismatch and 8
missing functions of 47,427, the new code), so c differs from f only in canHandleAction's code and the new function. In
c, b and u LUA_IDENT runs after the cycles: 12 units selected in turn (UI.SelectUnit), each on its plot, on nil and on a
plot two away, with bTestVisible true and false, every VISIBLE action's `Game.CanHandleAction` against
`Game.CanHandleActions` (the default, and the list form); then the visible-action loop against one batch call on the
head unit (5 repeats, the Lua clock). Recovery of an arm left by a failed job: `perf/evidence/0918/recover0918.py`.

### 9.4 Two smoke failures and what they taught `[L, C]`

- **Job 20261129-152445-50ae (15:28, arm b): "pack: hash-mismatch".** The proxy checks the x64 DLL against
  `VP64/manifest.json`'s `x64_dll.sha256` (`proxy/src/proxy_pack.cpp`, kHashMismatch) and the job had laid the DLL
  alone; the patch ended the game and showed its D118 popup, as designed. A swap of the x64 DLL into an installed
  layout must rewrite that hash (job0918's `lay_x64` now does, by hash both ways). Recovered by job
  20261129-153417-5b45 (rc 0, every file back by hash).
- **Job 20261129-153853-a788 (15:41, arm b): the server's dll-fatal `check: iData1 != NO_PLAYER
  (CvUnitMission.cpp:1017)`** during LUA_IDENT, after the 16 cycles had run with the batch panel. Root cause `[C:
  CvUnitMission.cpp CanStartMission, CvGameCoreUtils.cpp CvPreconditionFailedFormat; L: the D119 report
  `VP64/reports/20261129-154735`, "the Lua call that led there: Game.CanHandleActions(a Plot object, true, a table (640
  entries)) on the core channel"]`: LUA_IDENT asked the list form for every row of `GameInfoActions`, 640 rows of which
  553 are visible (the "553" of 4.3 is the visible ones), so 87 hidden actions were tested (the default form, meant to
  test every action, in fact tested none: the third bullet; the per-action loop would have met the same check next);
  for the hidden action of
  `MISSION_MOVE_TO_UNIT` the action's mission data is no player, and `CvUnitMission::CanStartMission` meets
  `PRECONDITION(iData1 != NO_PLAYER)`, which shows its dialog and traps in every build, stock VP's release DLL
  included (`CvPreconditionFailedFormat` ends in `BUILTIN_TRAP`). So `Game.CanHandleAction(<that action>)` from any
  Lua stops stock VP as well; the unit panels never reach it because they test only `action.Visible` rows. Fix: the
  batch's default is the visible actions (3a3ebeac1); LUA_IDENT tests the visible rows only. The game was ended by the
  server's fatal path and the patch's popup shown (D118, as designed). Recovered by job 20261129-160515-999d (rc 0).
- **Job 20261129-170028-8f72 (17:01, arms b, u): LUA_IDENT diff 488 of 39,816 tests**, every one "single true,
  list form true, default form false". Root cause `[C: CvLuaGame.cpp lCanHandleActions; L: proxy-lua-calls.tsv]`: the
  binding pushed its result table before it asked `lua_istable(L, 3)`, so with two arguments it found its own empty
  table at index 3, took the list path over 0 IDs and returned an empty table (the UI's calls: 36, 11 us and 16 bytes
  out each; the same in smoke 2's build). So the panel showed no action buttons in that arm and the crossing counts of
  smoke 2 (9.4 first lines of the issue log) measured a panel that tested nothing: they are void. The identity check
  did its job. Fixed in 0b3e5312d (the argument read first), heads `x64-0918-canhandleactions-on-8459e414d` 0b3e5312d,
  `x64-0918-canhandleactions` 00e33b6b8, `i0-0918-canhandleactions` 751942871, patch-id `ac8545d52aec` (this
  replaces the heads named in 9.2). The u arm (32-bit) never got in game: the harness's Lua channel needs the
  instance-aware build, and 0766's IA patch does not apply to i0-vp55's tree with 0902's Lua commits
  (CvLuaSupport.cpp/.h); the 32-bit arm was dropped from the series. All of the job's files were put back by its own
  restore (exit 10 is the identity's).

### 9.5 Results `[L]` (laptop series, grade A, 2026-11-29 18:02-21:32)

Six quiet headed jobs on `tb1-55`, one launch an arm each, orders `ofcb fcbo cbof bofc bcfo fobc`
(`F:/c5-64bit-work/0918/series3`, jobs `20261129-180213-56d9`, `-183758-be43`, `-191250-5199`, `-194740-3d83`,
`-202220-ac0d`, `-205748-88a7`), every job rc 0 and every file back by hash, `alone=True undisturbed=False`, foreign
cores 0.21-0.24; about 34 min a 4-arm job. Builds: the 0.1b5h2 installer (`366edec2...`; its x64 DLL `df40f3af...`,
release-pgo); the x64 DLL of 0b3e5312d `d2cd7662...` (release-pgo, the same profile). Smoke job `20261129-175237-30c7`
(arm b alone) is not in the tables. Tables `perf/evidence/0918/an0918-series.tsv` (an0918.py; JSON in the series
folder). Per-launch means, n = 6 an arm (78 auto pans and 60 drags an arm):

| metric | o: release | f: + 0917's sort | c: f + the batch DLL | b: c + the batch panel |
|---|---|---|---|---|
| auto: first camera interval, ms | 65.81 [61.54, 70.09] | 46.74 [43.77, 49.72] | 44.32 [42.79, 45.85] | **36.36 [33.84, 38.89]** |
| auto: EXE frame max in the 3 s (Lua hook), ms | 64.54 | 47.54 | 44.17 | 38.54 |
| auto: the EXE's own work before the insertion, max (composite CSV), ms | 59.88 | 40.73 | 38.17 | 29.98 |
| auto: EXE frames over 50 ms a pan | 1.26 | 0.59 | 0.42 | 0.32 |
| auto: frames a second after the first | 56.30 | 58.27 | 57.51 | 56.33 |
| drag: first camera interval, ms | 17.18 | 15.71 | 16.17 | 15.50 |

| comparison (auto: first camera interval) | Welch 95 % | paired by job | smallest detectable |
|---|---|---|---|
| b - o (against 0904's baseline) | **-29.45 [-33.89, -25.01]** | -29.45 [-33.10, -25.80] | 6.16 |
| b - f (against 0917) | **-10.38 [-13.78, -6.99]** | -10.38 [-13.49, -7.27] | 4.73 |
| b - c (the panel alone, same DLL) | -7.95 [-10.59, -5.32] | -7.95 [-9.87, -6.04] | 3.66 |
| c - f (the DLL build alone) | -2.43 [-5.46, +0.61] (not significant) | -2.43 [-4.94, +0.09] | 4.20 |
| f - o (0917 again) | -19.07 [-23.66, -14.48] | -19.07 [-22.62, -15.52] | 6.38 |

- **The batch takes 10.4 ms off the first frame of every auto pan against 0917's panel** (29.5 ms against the
  release); the EXE's own work before the insertion falls by 10.75 ms [7.65, 13.85] against f. f - o reproduces 0917
  (-19.1 against 0917's -17.9). The drag is unchanged (b - f +-0.2 ms [-2.2, +1.8]), as are the frame at rest and the
  glide's duration; the frame rate after the first frame is 1.9 fps lower in b than f, not significant
  (-1.94 [-5.00, +1.12]; at rest -3.14 [-6.23, -0.04] Welch, paired [-6.83, +0.56]) `[I: noise; nothing in the batch runs after the selection's frame]`.
- **The DLL build alone (c - f) is not a significant difference**: -2.4 ms [-5.5, +0.6]. With the same DLL, the panel's
  batch is worth 7.95 ms [5.3, 10.6]; the rest of b - f (about 2.4 ms) is c - f, inside its interval of zero. The
  claim of this ticket is the b - f and b - c rows.
- **Why it moved** (the proxy's labelled snapshots, mean an auto stimulus's window, n = 6): f against b:
  `rt:LuaCall` 4,255 -> 3,120 (-1,135: about 1,120 CanHandleAction calls become 2-3 CanHandleActions a selection);
  calls back to the EXE `shiftKey` 1,123 -> 6, `isCitySelection` 1,123 -> 6, `GetHeadSelectedUnit` 1,132 -> 16,
  `CanDoInterfaceMode` 1,100 -> 40 (once per interface mode met); nested in GetHeadSelectedUnit, `ICvPlayer1::GetUnit`
  1,541 -> 415 and `ICvUnit1::IsDelayedDeathExported` 1,548 -> 422. About 7,800 crossings fewer a selection for
  10.4 ms: 1.3 us each on average, the callbacks being cheaper than 0917's Lua crossings (6.3 us) `[I]`. c's counts
  equal f's (the DLL alone changes no call). In the harness's Lua state (LUA_IDENT micro, the Lua clock, 5 repeats):
  the 553 visible actions one call each 6.4-15.0 ms, one batch call 0.8-1.6 ms.
- **Identity** `[L]`: LUA_IDENT in all 12 arms with the batch DLL (c and b) and in the smoke: 12 units selected in
  turn, 553 visible actions, 3 plots (the unit's, nil, two away), bTestVisible true and false, the default and the list
  form: **0 differences in 39,816 tests each** (488 allowed), 517,608 tests in all. No `UnitPanel` error line in
  `Lua.log` in any arm. The panel's own tests: 9.2.
- **What remains**: b's first interval 36.4 ms; stock's was 24.6 ms in 0917's series (another set: not comparable at
  grade A, `[I]` about +12 ms). Of it the promotions loop (+1.5 ms, 4.3), the general frame gap (+2.4 at rest, 8.2),
  and the rest of the selection's Lua (the 3,120 remaining Lua calls a window: plot queries of the panel's other
  updates) `[I]`.

### 9.6 Not verified

- The 32-bit DLL with the function (751942871, release build `2f1d786f...`, it links) was not run: the laptop's
  instance needs the instance-aware build for the harness's Lua channel, and 0766's IA patch conflicts with i0-vp55's
  Lua commits (9.4). (Since 2026-11-29 evening main has `tools/release/ia/ia-a7949901d.patch`, ticket 0825: an IA patch
  for exactly that pin, which would make the u arm of job0918 runnable.) The 32-bit argument is code only: canHandleAction's behaviour is unchanged (a NULL cache), and the
  panel keeps the release's loop where the function is missing (the lupa test).
- The batch DLL was laid by copy over the installer's (with the manifest's hash), not built by a release take; it is
  not in any installer. The panel row is not shipped (`'shipped': False`); shipping needs the fork branch in the
  release's DLL, one row for the file with 0917's edits, and the owner's yes.
- Laptop only, the huge T350 save, quick modes on, vsync off. EUI's panel only; VP's and CP's own unit panels
  (`(2) Vox Populi/LUA/UnitPanel.lua`, `(1) Community Patch/LUA/UnitPanel.lua`) have the same loops and are not changed.
- The GameEvents caveat of 9.2 (a hook that changes the selection in the middle of the batch) is not tested.
- No D10 run: canHandleAction is reached only from UI paths (Lua, handleAction, GetAction for keys) `[C]`, so no
  game state can change.

### 9.7 Commands

```
# the fork branches (pushed at the hand-back): x64-0918-canhandleactions (ac472986a), i0-0918-canhandleactions
# (a7949901d), x64-0918-canhandleactions-on-8459e414d (8459e414d, the A/B's DLL)
python -I perf/quietlock/quietlock.py run --who <t> --what "x64 DLL" -- python -I -X utf8 tools/x64-dll/build.py \
  --src <fork tree at the -on-8459e414d branch> --unlocked --config release-pgo \
  --profile C:/c5-64bit-work/keep/pgo/vp64-8459e414d.profdata --profile-unlocked \
  --stubs C:/c5-64bit-work/keep/pins-5.5-8459e414d/deps-x64-release/stubs --out <out> --shorten --jobs 8 --clean
python -I perf/evidence/0918/mkfixed0918.py C:/c5-64bit-work/0917/UnitPanel.fixed.lua <out>/UnitPanel.batch.lua
python -X utf8 tools/installer/tests/test_vp_own_fixes_actions.py -v
ORDERS="ofcb fcbo cbof bofc bcfo fobc" OUT=<fetch root> FIXED=C:/c5-64bit-work/0917/UnitPanel.fixed.lua \
  BATCH=<UnitPanel.batch.lua> X64=<the x64 DLL> JOBARGS="--cycles 16 --csv --pass-long-ms 8" \
  bash perf/evidence/0918/series0918.sh            # in the background; about 34 min a 4-arm job; stops on a failed job
python -X utf8 perf/evidence/0918/an0918.py <fetch root>/2026* --tsv <f> --json <f>
# a job that stopped with a box open (exit 8) left its arm on the copy: put it back
python -I -X utf8 tools/testbed/tb.py --host laptop submit --headed --name "0918 recover <job>" --timeout 3600 \
  --file tools/harness/native/bin=native --file <installer .exe>=inst/installer.exe -- \
  "%TESTBED_PYTHON%" perf/evidence/0918/recover0918.py --job <job> --instance tb1-55 --dismiss-patch-popup
```
