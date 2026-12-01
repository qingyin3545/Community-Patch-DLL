# Live terrain: a tile turned into a mountain is drawn only partly, and not at all on a river (ticket 0717)

Written by the 0717 implementer (account B, branch `task-0717-live-mountain-partial`) from 2026-11-23 21:15 EST. This
file extends `live-terrain.md` (epic 0465 and 0615), which was outside the ticket's files: it was being changed by ticket
0631 at the same time. Section numbers there are cited as `live-terrain.md` N.N. Marks: `[C]` checked by this ticket
in the code or by an offline run on recorded inputs named here; `[L]` a live run of this ticket; `[I]` inferred.

## 1. The report

The owner's beta 3 play, 2026-11-23 evening (build 0.1b3-std-only, layout x64-1b87dd18-pd56fbd9, main d56fbd94f; the
owner's own Steam game; `[Performance]` AiDrainUnordered 0, AiSkipVisualDrain 0, AiUpdateTickMs 0,
GameEventsOneCrossing 0, HiddenEmbarks 1): tiles turned into mountains with IGE near rivers did not change at all, and
elsewhere often showed half a mountain and half the earlier tile, not covering most of the hex. Screenshot kept outside
git (D83): `C:/c5-64bit-work/reports/owner-20261123-beta3/ige-mountain-half.png`, SHA-256
8e3eee2dc02061ea93fcb7e50629156fc986c0b9f12056d4a55c909685998a20. Stock shows a flat-to-mountain change only after a
reload (`live-terrain.md` 2.1, 2.3), so the live mountain is the patch's own (epic 0615).

## 2. The cause [C]

The region producer (`render/src/liveterrain/producer.cpp`, `Producer::change`) redraws a changed plot with its own
blend of the new pieces, but keeps from the current field every sample it cannot reproduce, and feathers the new ground
to zero next to them. For a change that keeps every plot's land or water class (flat to hills or mountain, a natural
wonder added), two keeps cut into the changed hex (as built by ticket 4908, `live-terrain.md` 8.9):

1. **The river keep.** Every sample within 60 samples of the centre of any plot whose `riverEdges` is non-zero is kept,
   the changed plot's own included (only a land/water change exempts the changed hex, w7-ridge). A hex reaches about 37
   samples from its centre, so a changed plot with a river on any edge keeps its whole hex: **nothing changes**. A
   neighbour with a river keeps a disc of radius 60 around its own centre, 64 samples away: the disc reaches to within 4
   samples of the changed plot's centre, and the 32-sample feather beside it takes most of the rest: **half a mountain**.
   server.exe makes this worse: the feed carries only "a river on some edge", and `PlotTableFromFeed`
   (`server/src/render/srv_liveterrain.cpp`) gives every such plot all three edge bits (0x7), so every plot touching a
   river is a river-edge plot (ticket 0631 gives the real bits).
2. **The water keep.** Without the land/water step's region fill, the samples of coast and ocean hexes and every
   material-37 sample are kept, with the same 32-sample feather on the land side. A changed hex beside the coast is
   feathered across its whole width towards the water (the hex's inradius is 32 samples).

The river keep stood in for the river carve (`live-terrain.md` 7.4 step 7, 8.15 item 8: the EXE carves the river beds
after the coast strips; not ported). Its 60-sample radius was a first choice, marked `[I]` and "not measured"
(`live-terrain.md` 8.11).

### 2.1 Reproduced offline [C, 2026-11-23 21:26-21:45 EST, workstation, an indication for times]

`server/evidence/0717/cases.py` on 4902's recorded Tiny inputs (save `C5H-0301-4901-LT_0008`, Tiny 56 x 36, turn 9;
the prepared inputs of the kept folder `C:/c5-64bit-work/keep/liveterrain-derived-4903/tiny`, plot table with the
DLL's own river bits; map seed 0x3DFC9816; piece library of c5h-c's install, SHA-256 86faac1e...ce4c1c7a; coast styles
from that install's `TerrainModels.fpk`). Six flat land plots per class (seed 717), each turned into a mountain on a
fresh producer of the load, land/water on as in the product. The weight is the share of the new ground each sample of
the changed plot's own hex takes (1 = the new mountain, 0 = the old ground); "raised > 1000" is the share of the hex
whose height rose by more than 1000 u16 (about 0.8 world units).

| class | river bits | mean weight in the hex | hex at weight 1 | hex kept | hex raised > 1000 |
|---|---|---|---|---|---|
| the plot has a river on an edge | as server.exe gives them (0x7) | 0.00 | 0.00 | 1.00 | 0.00 |
| the plot has a river on an edge | the DLL's own | 0.04 | 0.01 | 0.91 | 0.08 |
| a neighbour has a river, no water within 1 | 0x7 | 0.25 | 0.03 | 0.48 | 0.48 |
| a neighbour has a river, no water within 1 | the DLL's own | 0.39 | 0.19 | 0.38 | 0.58 |
| a water neighbour, no river within 1 | either | 0.63 | 0.31 | 0.05 | 0.89 |
| no river within 1, no water within 2 | either | 0.95 | 0.90 | 0.01 | 0.98 |

The first rows are the owner's [reworded for privacy] report that nothing changes near rivers, the next ones the report of a half mountain.

## 3. How far the EXE's river step reaches [C, offline, 2026-11-23 21:30-21:36 EST]

`server/evidence/0717/carve_reach.py`: the producer's own whole-map blend (no river carve) with several seeds; where they
agree within 1 (the piece choice does not matter, D194) the blend stands for the EXE's blend before the carve, and the
tap minus it is the river step's work. Land samples away from water, marsh and natural wonders, binned by their
distance in world units (sample columns 1.0, rows 0.866) to the nearest real river edge (the DLL's bits: W of river =
a river on the plot's east edge, NW of river = south-east edge, NE of river = south-west edge; `CvPlot::IsRiverSide`
[C, the DLL fork]).

| distance to the river edge | Tiny: tap below the blend by > 1 | Tiny: median lowering (u16) | huge: below by > 1 | huge: median lowering |
|---|---|---|---|---|
| 0-2 | 61.7 % | 1,032 | 68.1 % | 459 |
| 4-6 | 49.7 % | 953 | 63.7 % | 103 |
| 8-10 | 37.0 % | 110 | 49.0 % | 38 |
| 12-14 | 25.2 % | 54 | 33.2 % | 20 |
| 16-20 | 10.3 % | 13 | 14.6 % | 15 |
| 20-24 | 2.6 % | 4 | 5.3 % | 20 |
| 24-28 | 0.2 % | 2 | 2.8 % | 59 |
| 32-64 | 0.0-0.1 % | - | 2.7-3.1 % | - |

(Tiny: 447,327 samples, five seeds; huge: 3,583,620 samples, three seeds, so its mask is weaker and its background is
the 2.7 % of the residual named in `live-terrain.md` 7.7 and 8.3.) Material 37 lies on 37 % of the samples at 0-2 and
none beyond 16 (the river's water material, `live-terrain.md` 8.10).

- **The carve reaches about 24 world units from the river edge, not 60 samples from a plot's centre.** Of the samples
  within 40 of an IsRiver plot's centre, only 30 % lie within 16 of a real river edge.
- Inputs: the Tiny tap `tiny_t0008_field.npz` e3023bfa...f2fdfda04c and huge `huge_field.npz` 0d2433e4...3a45cb05a
  (`F:/c5-64bit-work/0465/4902/`), seeds 00000001, 12345678, CAFEBABE, 0BADF00D, 7FFFFFFF (huge the first three).

## 4. The fix (as built)

In `Producer::change` (`render/src/liveterrain/producer.cpp`, constants and options in `producer.h`):

1. **The river band in place of the disc.** For each river edge (a segment between two hex corners) a band: within
   `kRiverCoreWorld` (2 world units, from the reload's own profile in 7.1; *corrected 2026-11-23 23:4x, was 6, chosen
   where the median lowering on flat land is about 1,000 u16*) the current ground is kept,
   and from there to `kRiverReachWorld` (24, section 3) the new ground rises in linearly. The band scales a raise only:
   a lowering is drawn as the change gives it, because the carve only lowers ("never above the old height",
   `community-lake-victoria-thick-river.md` 5). Materials take the new value where the scaled weight is at least 0.5,
   so the river's material-37 line stays. The band does not seed the 32-sample feather and is not applied on water
   hexes. **A land/water change keeps the 4908 disc** with its w7-ridge exemptions: that rule was validated by epic
   0615 (I3, the owner's known difference 1) and its keep is ticket 0631's; the band is only for the changes that keep
   every plot's class.
2. **Edges from the feed's flag.** `Options::riverEdgesFromAnyFlag`: the plot table's river bits are the feed's
   any-edge flag; an edge counts when both plots beside it carry the flag (every real river edge does; an edge between
   a river plot and a plot with no river does not). *Corrected 2026-11-24 (0717 finishing, after 0631 merged at
   105f4708d): server.exe passes it only for a table with records that carried no edges (`PlotTableIn::oldRuleRecords`
   > 0, a journal recorded before 0631); the live server's tables carry the DLL's own bits and the band lies on the
   plots' real river edges. Was: "server.exe passes it until ticket 0631 gives the DLL's own bits".*
3. **Land changes through the land/water step.** With land/water on (`enableLandWater`, the product), a change that
   keeps every plot's land or water class (`Options::landRegion`) is drawn as a land/water change whose coast lines did
   not change: the region bytes of the current lines, the blend that gives land pieces only land samples, and the coast
   strips of the load's meshes. The water keep and its feather are not used; `ChangeResult::landRegion` says so and
   `landWater` stays false (no coast moved: no `Waves_Reload`, no ice reload).
4. `Options::riverKeepDisc` restores the 4908 disc; with `landRegion` off it is the producer before 0717 (the runner's
   `--river-disc 1 --land-region 0`; with those options the cases above come out identical, [C]).

### 4.1 Results offline [C, 2026-11-23 21:43-21:50 EST, the cases of 2.1, the same inputs]

`cases.py --rule new` (the runner's defaults, `--river-any-flag 1` for the server-style table, as server.exe passes
it) against `--rule old` (`--river-disc 1 --land-region 0`, which reproduces 2.1's numbers exactly). "Water-region
samples changed" counts window samples whose region byte is water and whose height moved by more than 1 against the
tap (the old rule keeps them by construction).

| class | river bits | mean weight, old -> new | hex raised > 1000, old -> new | mean rise in the hex (u16), old -> new | water-region samples changed > 1 (new) |
|---|---|---|---|---|---|
| the plot has a river on an edge | 0x7 (server) | 0.00 -> 0.45 | 0.00 -> 0.70 | 0 -> 10,026 | 0 of 52,051 |
| the plot has a river on an edge | the DLL's own | 0.04 -> 0.62 | 0.08 -> 0.80 | 848 -> 12,512 | 0 of 52,051 |
| a river neighbour | 0x7 (server) | 0.25 -> 0.91 | 0.48 -> 0.97 | 4,163 -> 16,359 | 0 of 87,794 |
| a river neighbour | the DLL's own | 0.39 -> 0.98 | 0.58 -> 0.99 | 6,554 -> 17,395 | 0 of 87,794 |
| a water neighbour | either | 0.63 -> 0.93 | 0.89 -> 0.91 | 12,812 -> 16,080 | 2,342 of 223,741 (max 1,074; one case, (36,10)) |
| inland | either | 0.95 -> 0.95 | 0.98 -> 0.98 | 18,323 -> 18,359 | 0 of 167,926 |

- A plot with a river now rises as a mountain except along its river edges (the band's core and rise), as a reload
  carves it [I: the reload's own picture is the live check of section 7]. With the server's flag the band also lies on
  edges between two river plots that carry no river; ticket 0631's real bits remove that (the "DLL's own" rows).
- Beside the coast the weight is below 1 near the water because the strips (the beach) draw there, as in a reload.
- The one case with water-region changes, (36, 10): the re-match replaced a coast piece next to the changed plot (the
  producer's own seed, way 3, `live-terrain.md` 8.3), up to 1,074 u16 (about 0.8 world units) under the water.

## 5. Rule A and the bundles [C]

- None of the 16 scene-library bundles (`C:/c5-64bit-work/scene-library/bundles`) holds a live-terrain job: 14 carry a
  `render_live_terrain_journal` with 0 jobs and 0 generations, 2 carry none (`server/evidence/0717/journal_jobs.py`,
  2026-11-23). The producer's `create` is unchanged, so their replay cannot move.
- Bundles recorded with a land-only live change before this ticket (evidence of 4906, 4912, I3; not library members)
  would replay with the new rule and refuse on their generation hash. The MC's decision (#12300, 2026-11-23 21:5x): a
  journal mark that selects the old rule (`riverKeepDisc` on, `landRegion` off) for journals without it, written in
  `srv_liveterrain.cpp` (the journal's trailers) after ticket 0631 merges there; no gap note. Built 2026-11-24: section 8.
- The rule for class-keeping changes moved; land/water changes keep the 4908 disc exactly, so 4912's and I3's land/water
  numbers in `live-terrain.md` 8.17 and 11 stay valid.

## 6. Not verified / open

- **Both items closed 2026-11-24 by the finishing implementer** (branch `task-0717-finish` = this branch + main
  105f4708d): (2) the journal mark, section 8; (1) rule A 15:20-16:23 `[L]` (`allb_0717.sh 3`: run_all render-host
  213 passed, scenebundle-programs 4, scenebundle-py 30, offline-equals-live 17 of 17 on the C: library copy, no
  0xC0000142), and every builder again after the main merge and the mark (phases 1, 2, 5 plain; 6 and 7 under MSVC
  ASan: render ctest -R liveterrain 4 of 4 with the canary caught, test_liveterrain + icewaves 6 passed, run_all --asan
  render-host 213 passed, scenebundle-programs 4 of 4 with `sceneshot_test` run alone at `--timeout 3600`, 284 checks,
  after it hit the 1,500 s bound in the suite as runbook 2.3 says it does); phase 4 in the issue's log. The text below
  is the state at the first hand-back.
- **Open at the hand-back (2026-11-24 01:2x, MC-B #12503 answer):** (1) the rule A run (`bash server/evidence/0717/allb_0717.sh
  3`, run_all render-host + scenebundle-programs + scenebundle-py + offline-equals-live, about 60 min, in MC-B's rule A
  order); (2) the journal mark of section 5 once 0631 is on main (srv_liveterrain.h joins the files then, MC #12434
  answer). All builders other than rule A passed (allb phases 1, 2 and 5, 2026-11-24 00:07-00:22; phase 2's first
  liveterrain build failed on the test stub of the producer, which then took `Options`). Phase 4 (run_all's scene suites)
  was not run.
- The live check against a reload (the ticket's IGE run): section 7. It ran with core 6; core 2 is checked offline only.
- The core width 6 is a choice from section 3's medians; the carve's exact cross-section (a sine across the river,
  `community-lake-victoria-thick-river.md` 5) is not ported.
- With the server's any-edge flag the band also lies on edges between two river plots that carry no river (ticket 0631
  gives the DLL's own bits; it then drops `riverEdgesFromAnyFlag` in `srv_liveterrain_c5r.cpp`). *Done 2026-11-24
  (section 8): the flag is now set only for tables recorded before 0631.*

## 7. The live check (runbook) [I until run]

Product route, Tiny `c5h-9029-tiny-t0008` (SHA-256 b2ceb663...c29163, the save of 4902's inputs), a build-26577625 pool
instance (the owner's EXE build), server.exe, proxy and composite of this branch on the 0.1b pins (the owner's beta 3
DLL pin x64-1b87dd185), laid by `lay.py` with the installer's config.ini form. Four plots, each flat land turned into a
mountain by the test mod's `set --pt PLOT_MOUNTAIN` (CvPlot::setPlotType through Lua, as IGE does), chosen by
`server/evidence/0717/pick_live.py` inside the area `setup` makes visible: A (51,15) a river on its own edge, B (46,14)
a river neighbour, C (49,10) a coast neighbour, D (51,18) inland. Process 1 makes the four changes live (a capture
before and 2 s after each: the EXE's field, which holds the server's live windows (8.13), and a picture with the camera
on the plot); its save is reloaded in process 2, the reference.

```
bash server/evidence/0717/live_0717.sh build            # ~15 min, gated
bash server/evidence/0717/live_0717.sh dry
bash server/evidence/0717/live_0717.sh check <inst>     # after the claim by START-REQUEST to MC-B
bash server/evidence/0717/live_0717.sh prep <inst>
bash server/evidence/0717/live_0717.sh run <inst>       # three loads, about 25 min
bash server/evidence/0717/live_0717.sh end <inst>
bash server/evidence/0717/live_0717.sh compare          # regioncmp live vs reload per plot (inside, ring 1, ring 2)
```

### 7.1 Results [L, 2026-11-23 23:16-23:31 EST, workstation, c5h-new-a, EXE build 26577625]

Layout of branch `task-0717-live-mountain-partial` @2e33c8cd2 with the band's first core (6 world units): server.exe
2c6358e5..., proxy 6e9f97c9..., composite 24732b48..., x64 DLL b84aa3e9... (the 0.1b pins); laid by `lay.py` (backup by
SHA-256; restore ok, `provision.py verify --quick` rc 0, saves put back by hash). Save copy `C5H-0615-4912-K17PL_0008` of
b2ceb663... Captures and bundles on `F:/c5-64bit-work/0717/live1/` (outside git). No dialog box, no LOUD line.

- **All four changes went live** (server.log, load seq 3, changes 1-4): windows of 65,536-112,640 samples, producer
  127-158 ms, applied in about 20 ms on the render thread.
- **The hex fills, live as after the reload.** Share of the changed plot's own hex raised by more than 1000 u16 against
  the state before, and its mean height (`live_0717.py compare`, the `fill` block):

  | plot | class | raised > 1000: live / reload | raised > 10000: live / reload | mean height: live / reload |
  |---|---|---|---|---|
  | A (51,15) | a river on its own east edge | 0.71 / 0.95 | 0.44 / 0.69 | 26,776 / 32,199 |
  | B (46,14) | a river neighbour | 0.81 / 0.83 | 0.56 / 0.32 | 33,049 / 28,381 |
  | C (49,10) | a coast neighbour | 0.86 / 0.93 | 0.59 / 0.71 | 29,768 / 31,758 |
  | D (51,18) | inland | 1.00 / 1.00 | 0.86 / 0.86 | 35,660 / 35,680 |

  Before the fix the offline equivalents of A and B were 0.00 and 0.48 (2.1). Sample by sample live and reload still
  differ inside every hex (3,994-4,095 of 4,096 samples above tol 1, `compare.json`): the reload re-rolls the pieces
  (`live-terrain.md` 2.3, 8.5) and the producer uses its own seed (way 3); D, the inland case, has the same mean height
  live and reloaded to within 20 u16.
- **Pictures** (Visual Checks issue 0717, DIAGNOSTIC, D112: the product path laid by `lay.py`, 1080p-scale harness
  shots, camera on the plot): A before / live / reload `01_A_51_15_{before,live,reload}.png`, and the same for B, C, D.
  A live shows a whole mountain on the plot with the river along its east side, as the reload does; the owner's [reworded for privacy] reports of no change near a river and of a half mountain do not occur.
  *Corrected 2026-11-29 (ticket 0888, section 9): in these same stills, B and D are drawn half in the old plot's
  colours. B's half is the old wheat resource's ground decal, which the EXE keeps (9.3); D's was not reproduced on beta
  4 or 5 (9.4). The text above was written about the heights only.* *Corrected 2026-11-29 (ticket 0908, section 10):
  D's look is the near-pair up-res pass starving at a middle camera (zoom 13-14.26); reproduced on beta 5.*
- **The band against the reload's own profile** (`band_profile.py`, plot A, the mean rise by distance to the real river
  edge, u16): reload 764 / 2,186 / 5,326 / 10,293 / 15,310 / 19,747 / 23,167 at 0-3 / 3-6 / 6-10 / 10-14 / 14-18 / 18-24
  / 24-32, plateau 22,746 beyond; live with core 6: 0 / 0 / 1,080 / 4,210 / 8,344 / 13,831 / 17,727, plateau 16,446.
  As fractions of each plateau the reload rises as `(d - 2) / 22` (0.03, 0.10, 0.23, 0.45, 0.67, 0.87, 1.0 against
  0.0, 0.11, 0.27, 0.45, 0.64, 0.86, 1.0), so **the core was set to 2** (from 6) after this run; the reach 24 stays. The
  lower live plateau is the producer's own pieces, not the band. The run with core 2 is offline only (7.2); a second
  live run was not made.

### 7.2 Offline with core 2 [C, 2026-11-23 23:4x EST, the cases and inputs of 2.1]

`cases.py --rule new` with the build of core 2 (`C:/c5-64bit-work/0717/new2_tiny`): hex raised > 1000 u16 on a plot
with a river 0.70 -> 0.80 (server-style bits) and 0.80 -> 0.86 (the DLL's own bits) against core 6; a river neighbour
0.97 -> 0.99 (server) and 0.99 (own bits, unchanged); coast 0.91 and inland 0.98 unchanged. Plot A live at core 6 had
0.71, the reload 0.95: with core 2 the offline share for that class moves by +0.10; the rest of the gap is the
server's any-edge flag (bands on edges between two river plots that carry no river; ticket 0631) and the producer's own
pieces. The producer suite passes (4 of 4 suites, 0 skipped) with the core-test sample moved to 1 world unit from the
edge.

## 8. The journal mark (rule A) [C, 2026-11-24, branch `task-0717-finish`]

Built by the 0717 finishing implementer (account B) after ticket 0631 merged (main 105f4708d), as the MC decided
(#12300, #12435).

- **Form.** An 8-byte trailer `"RBND"`, u32 1 (`kJournalRiverBandTag` 0x444E4252) right after the journal's feature
  names, before the map seed's (`"SEED"`, `live-terrain.md` 6.9) and the land/water mark's (`"LWAT"`). It is written
  only when `Journal::riverBand` is true, so a journal before 0717 is unchanged byte for byte. The seed's and the land/
  water mark's trailers stay the journal's last bytes, so a tool that finds them from the end
  (`render/evidence/0615/4912/scenes_4912.py`) reads new journals as before.
- **Who sets it.** The live scene always: `LoadIn::riverBand` is true by default and `LiveTerrain::onField` copies it
  into the journal. The player: `Replay::init` sets `LoadIn::riverBand` from the decoded journal.
- **What it selects** (`srv_liveterrain_c5r.cpp`, `C5rProducer::change`): with the mark, the band and the land region
  (section 4); without it, `riverKeepDisc = true` and `landRegion = false`, the producer before 0717 bit for bit
  (section 4 item 4). Independent of the mark, `riverEdgesFromAnyFlag` is on only for a table whose records carried no
  edges (before 0631); it does nothing with the disc.
- **Decoder.** After the names: if at least 8 bytes remain and the next tag is `RBND`, its version must be 1 (another
  version is refused, "river band mark has version N"); any other tag is left for the seed's trailer, whose rules are
  unchanged (a second `RBND`, or a cut one, is refused as not the seed's trailer). The bundle checker
  (`CheckLiveTerrainConfig`) takes both forms.
- **Test.** `test_liveterrain river_band_mark` (on the producer stub, whose `Options` gained `riverKeepDisc` and
  `landRegion`): the live change's options, the bytes with and without the mark, with the seed and land/water marks
  after it, the refusals, the checker, and a replay of each form (`s_lastOptions` legacy without the mark, the band
  with it; the replayed field equals the live one), plus a table from before 0631 (`riverEdgesFromAnyFlag` on).
- **Rule A** `[L]` 2026-11-24 15:20-16:23 on `task-0717-finish` @5b3d955d6: offline-equals-live 17 of 17 (none of the
  library's bundles holds a live-terrain job, section 5, so the mark changes no library replay); the bundle programs and
  the Python bundle suite pass with the new decoder.
- **Not verified:** a replay of the evidence bundles with land-only live jobs (4906, 4912, I3; on F:, not library
  members) through the mark; a live run with the DLL's own edge bits (7.1 ran with the any-edge flag, before 0631); the band on
  real edges is covered by the producer suite's own-bit cases (2.1's "own bits" rows, 7.2) only.

## 9. Ticket 0888: half of a live mountain keeps the old plot's look on 0.1b5h1 (2026-11-29)

Written by the 0888 implementer (account B, branch `task-0888-ige-mountain-half-drawn`). The owner's report on 0.1b5h1
(2026-11-28): when IGE raises a mountain on a grassland plot, half of the mountain does not render correctly, and the
owner calls it a regression. The owner's picture was not read for this section: the dispatcher's rule keeps
`C:/c5-64bit-work/reports/` closed to implementers. Section 9.6 asks the question that the picture answers.

### 9.1 Setup [L, 2026-11-29 01:33-02:24 EST, workstation, c5h-a, EXE build 4390913]

- **Builds: the shipped payloads, not rebuilds.** `server/evidence/0888/live_0888.sh mklayout` turns an installer
  payload's `std` folder (`VP64/*` to `bin/`, the proxy and `vp64helper.exe` to `proxy/bin/`, the composite and its
  ini) into a `lay.py` layout. Beta 4 is `0.1b4-std-only` (server.exe 6c75d7fa..., proxy 48524398..., composite
  fc01cafa...). Beta 5 is `0.1b5-std-only-VP5.4.8` (server.exe 607386af..., proxy 7515bf49..., composite a75bc875...).
  Both are on VP 5.4.8, and both carry the address tables of builds 4390913 and 26577625. The layouts and their
  `SHA256.txt` are in `C:/c5-64bit-work/0888/{b4,b5}/layout`.
- **h1 is represented by beta 5 [C, by the cut's composition].** The h1 cut is C5 7b58a8214 plus 0844, 0736 (fog),
  9081 (installer), 0850, 0858 (overlay tap) and 0861 (helper). It changes no bake, live-terrain, decal or landmark code
  (tracker 0853's log). h1 itself ships only for VP 5.5, which needs a mods55 instance; all of those were claimed.
- **Save and plots.** The save is a copy of Tiny `c5h-9029-tiny-t0008` (b2ceb663..., the save of 0717's section 7),
  named `C5H-0615-4912-0888b{4,5}*`. The plots are 0717's four, A (51,15), B (46,14), C (49,10) and D (51,18); the
  beta 5 run adds E (50,17, grass), F (45,14, desert), G (53,15, plains with wheat) and H (50,15, forest). Each change is
  `lt.py set --pt PLOT_MOUNTAIN`, which is CvPlot::setPlotType through Lua, the call IGE makes.
- **Stills per plot (`live_0888.py case`).** `before`, `live` (2 s after the change), `late` (about 30 s), `far` (wheel
  -12, beta 5 only) and `zoom` (wheel +12). From beta 5 on, every plot starts at the closest camera (wheel +8).
  `cam_0888.sh` takes extra stills at chosen wheel steps on a running game.
- **Records.** DIAGNOSTIC stills (D112) in `F:/c5-64bit-work/0888/{b4,b5,b5g}/`, each with the EXE field dump
  (`*_field.npz`) taken before it. The run logs were collected by `lay.py collect` into
  `C:/c5-64bit-work/0888/{b4,b5}/work/pp/logs`. The layouts were laid with a backup by SHA-256 and restored by hash
  after each build (`restore ok`, `verify_ok`). No dialog box opened.

### 9.2 What each plot shows [L]

| plot | before | 0717's build (2026-11-23, default camera) | beta 4 | beta 5 |
|---|---|---|---|---|
| A (51,15) | plains by a river | whole mountain | whole | whole |
| B (46,14) | plains with **wheat** | west half yellow, east rock | west half yellow, east rock (also at the farthest camera and after a zoom cycle) | the same |
| C (49,10) | coast plains | whole | whole | whole |
| D (51,18) | grass, no decal | mostly green, rock on the east side | whole (closest camera, far camera) | whole (closest, far and two middle cameras) |
| E (50,17) | grass | - | - | whole |
| F (45,14) | desert | - | - | whole |
| G (53,15) | plains with **wheat** | - | - | west and top part yellow streaks, east rock |

- **The half-drawn look is reproducible, and only on the plots that carried wheat** (B in three builds, G in beta 5).
  It does not change with time: `late`, 30 s after the change, matches `live`. It survives the farthest camera and a zoom
  cycle, so it is not a 512 near pair kept from before the change (the 0667 case of `live-terrain.md` 11.11).
- **The same picture in beta 4 and beta 5.** B's stills match, and the field dumps of B and D are byte-identical in
  0717's run, beta 4 and beta 5 (`tiles_0888.py`: the same samples moved per residency tile). So nothing regressed
  between beta 4, beta 5 and h1; the look is the same as on the 0717 build of 2026-11-23.

### 9.3 Cause: the EXE's model-ground decal of the old resource stays [L, C]

- **The decal.** The EXE's decal tap from before the change (`K17P01_*/decals/load0003.dtap` of 0717's run, read with
  `render/evidence/0366/tile_decals.py`) holds a `Wheat_Random_D.dds` model-ground decal on B: rectangle columns
  2945.8-3006.1, rows 983.9-1064.2, which is the west and centre part of B's hex (centre sample (2976, 1024)). G has
  the same decal at (3425.8-3486.1, 1047.9-1128.2), centred on G's centre (3456, 1088). D, E and F have no
  model-ground decal.
- **The reload has no such decal.** The tap recorded after the reload of the changed game (`K17P01R_*/decals/load0003.dtap`)
  has no `Wheat_Random_D` on B's tiles (46,15) and (46,16). ~~The EXE lays no wheat ground for a mountain plot.~~
  *Corrected 2026-11-29 (ticket 0907, 9.7): after the reload the plot carries no wheat at all (the DLL's
  CvPlot::Validate clears it on load); the EXE lays a full wheat landmark on a mountain plot when it is given one.*
- **Live, the EXE keeps its decals.** In the beta 5 run's render.log, the EXE's tap published generations 1 and 2 at
  the load and none after the changes. Every later decal generation is the server's own: the forest's tree shadows,
  generations 0xF0000003 and up. So after a plot-type change through Lua the EXE neither removes the resource's ground
  decal nor lays a new one. The server bakes the EXE's decal set as it is (`terrain-decals.md`). Decals are drawn into
  the blend's targets after the blend, so the wheat field covers the new mountain wherever its rectangle reaches: the
  west half on B.
- **The field and the bake are right [L].** The EXE field dumped with each still holds mountain material 18 over the
  hex. Steep samples (nz <= 0.9, the slope rule of `buildLayerList`) cover 88 % of B's west half live, against 76 %
  after the reload, so the inputs ask for rock there. Beta 4's change A shows the bake following at once. The region
  step compared 36 tiles and changed 29. The next 1 s line had nothing pending (`pending=0`, `failed=0`), and the near
  pass baked its held pairs again in place (`upres` 84 -> 87).
- **Also left from the old plot:** a small tuft of the wheat model on B's peak (the server-drawn resource landmark).
  The reload does not show it either [L, 0717's reload still; I for the cause: the landmark layer follows the EXE's
  model list, which does not change].
- **Stock has no live counterpart.** Stock changes nothing until a reload (`live-terrain.md` 2.1). The mixed look comes
  from the patch's live terrain (epic 0615, 0717) drawn together with the EXE's unchanged decal set.

### 9.4 Not reproduced: 0717's plot D [L]

0717's run of 2026-11-23 (server.exe 2c6358e5..., default camera) drew D, a grass plot with no decal, mostly in the
old green with rock on the east side. Its field equals beta 4's and beta 5's byte for byte. Beta 4 and beta 5 draw D
whole at the closest, the farthest and two middle cameras, and also draw E (grass) and F (desert) whole. That look
belonged to 0717's build or to its camera. It was not seen on the betas, and no later ticket that changed it was
traced. *Corrected 2026-11-29 (ticket 0908, section 10): it was the camera. Every change of 0888's runs was made at
the closest camera (zoom 11.0; the middle cameras were set after the change). Made at zoom 13 or 14.26, the same change
on beta 5 draws D green inside the mountain's outline: the near-pair up-res pass never serves the changed tiles
(10.3, 10.4).*

### 9.5 The fix: files and the rule it needs [I, the design; not built] (*superseded 2026-11-29 by 9.7: the cause is the DLL's game state, not a missing EXE rule; the fix as built is 9.7.3*)

The server should stop baking the EXE's model-ground decals of a plot that a live change has made into a type for
which the reload lays no such decal. It should do the same for the plot's resource or improvement landmark model.

- **Where.** The live change knows the changed plots and their new plot type:
  `server/src/render/srv_liveterrain_scene.cpp` (the apply) and `srv_liveterrain.cpp` (the plot table). The decal set
  the bake uses is assembled in `server/src/render/srv_residency_source.cpp` (the set in force, the tile raises), with
  the decal records in `render/src/decal/`. The landmark models are in
  `server/src/render/landmarks/srv_model_layer_c5r.cpp`.
- **Which decals.** A model-ground decal is centred on its plot's centre (B and G above [L]). The plot's resource,
  improvement or wonder lays it, as listed under "model grounds" in `terrain-decals.md` 8.2; `Wheat_Random_D/_H` is
  one of them.
- **The rule to port.** For each landmark type, which plot types get a ground decal. Wheat on a mountain gets none
  [L, B's reload]. Reading this from the EXE's landmark layout is the open research step. A simpler first rule: a plot
  that became a mountain keeps no model-ground decal and no resource or improvement model, unless the reload's tap
  shows one. Checked so far only for wheat.
- **Engine-reuse alternative (D85, D136).** Have the EXE lay the plot's landmark again (its own remove and add through
  0x4387D0, `terrain-decals.md` P8) after a live plot-type change. This route needs an EXE call or data write and the
  MC's approval of the route (D228).

### 9.6 Open (2026-11-29 02:25)

- Whether the owner's grassland plot carried a resource, improvement or other model ground: the picture would show it.
  On the test save, grass plots without one draw whole on beta 4 and beta 5. The question is with the MC (thread 0888).
  *Answered 2026-11-29: the plot carried none (MC #22096); that case is section 10's (ticket 0908).*
- No fix is built here: the ticket's scope is the root cause and the fix's files. The rule in 9.5 needs the landmark
  layout read first. *Answered 2026-11-29 by ticket 0907 (9.7): no landmark rule is needed.*

### 9.7 Ticket 0907: the cause is the DLL's state until a reload, and the fix (2026-11-29)

Written by the 0907 implementer (account A, branch `task-0907-stale-resource-decal`). Route approved by the MC before
building (#23030): the EXE's own `ICvEngineUtility::GameplayPlotStateChange` through the existing crossing, no code or
data write (D136/D228). The finding note is #23076.

#### 9.7.1 The Lua-only proof [L, 2026-11-29 16:02-16:18 EST, workstation, c5h-a, EXE build 4390913, beta 5 for VP 5.4.8]

- **Setup.** 0888's: the shipped payload `0.1b5-std-only-VP5.4.8` laid by lay.py (`server/evidence/0907/live_0907.sh
  mklayout b5 ...`, layout `C:/c5-64bit-work/0907/b5/layout`), the Tiny save b2ceb663... copied as
  `C5H-0615-4912-0907b5*`, `lt.py setup`, then plot B (46,14), plains with wheat, raised by `lt.py set --pt
  PLOT_MOUNTAIN` (CvPlot::setPlotType through Lua). Stills at the closest camera (wheel +8): `before`, `live` (2 s),
  then the Lua re-lay in two Updates: `SetResourceType(-1, 0)` (still `cleared`), `SetResourceType(6, 1)` (still
  `relaid`); then a save and its reload (`look`, still `reload`). DIAGNOSTIC (D112: stills of a test layout), Visual
  Checks issue 0907, `F:/c5-64bit-work/0907/b5/`; the side-by-side crop `C:/c5-64bit-work/0907/b5/strip_B2.png`
  (`server/evidence/0907/strip_0907.py`).
- **What each still shows.** `live`: the server's mountain with the yellow wheat ground in its west half and a wheat
  tuft on the peak (0888's look). `cleared`: the whole mountain, no yellow ground, no wheat model. `relaid`: the wheat
  landmark laid again in full over the mountain (stalks across the hex). `reload`: the whole mountain, no wheat; the
  plot's tooltip says "Mountain", no resource.
- **The EXE's decal tap followed both calls [L, render.log of run 20261129-160647-11600-1].** Generation 4 at the clear
  (16:09:54, 613 decals, one changed rectangle, 6 tiles re-baked) and generation 5 at the re-add (16:12:26, 614 decals,
  one changed rectangle): the EXE removes the landmark's model-ground decal and lays it again through its own decal
  add and remove, and the server's tap and re-bake follow within 20 ms.
- **So the EXE has no plot-type rule for the wheat landmark:** given wheat on a mountain plot it lays the full field.
  The clear-then-relay of 9.5's engine-reuse alternative would draw a whole wheat field over the mountain, not the
  reload's look.

#### 9.7.2 The cause [C, the DLL at 8459e414d; L, Lua after the reload]

- Live, the plot really carries wheat: `CvPlot::setPlotType` keeps the resource and the terrain (plains); the tooltip
  after the change reads "Resource: Wheat, Mountain".
- On load, `CvPlot::Validate` (CvPlot.cpp 14809-14815 at 8459e414d) turns a plot whose plot type is `PLOT_MOUNTAIN`
  and whose terrain is not `TERRAIN_MOUNTAIN` into terrain mountain, clears its feature (unless a natural wonder) and
  clears its resource. Lua after the reload of P01: `GetResourceType()` -1, terrain 7 (`TERRAIN_MOUNTAIN`), plot type 0.
  (The mirror rule, terrain mountain on a non-mountain plot, makes the plot a mountain and clears the resource too.)
- So the live picture (the EXE's wheat landmark, laid for the plains plot, over the server's new mountain) shows a
  game state that the next load changes. Stock never shows it: stock draws no plot-type change before a reload. The
  0888 look is live terrain drawing the new plot type while the EXE is still given the resource the reload removes.

#### 9.7.3 The fix as built [C for the code and the unit test; L in 9.7.4]

`server/src/remote/srv_remote_feed.{h,cpp}` and `srv_remote_objects.cpp`:

- **The resource the reload will have.** `SrvRemoteFeed::ReloadResource(plot, resource)`: -1 for a plot whose type is
  `PLOT_MOUNTAIN` and whose terrain is not `TERRAIN_MOUNTAIN` (Validate's rule; pure getters `GetPlotType`,
  `GetTerrainType`), else the resource. `RemoteEngineUtility::GameplayPlotStateChange` (the override every layout
  pass of the DLL goes through) forwards that value to the EXE and to the feed. After `setPlotType(..., true)` (IGE,
  the test mod) the DLL's layout pass for the plot thus gives the EXE no resource: the EXE removes the landmark and its
  model ground, as in `cleared`. Every later layout pass for the plot gives the same, so it never comes back before
  the reload. A loaded game is never touched: Validate has already cleared such resources.
- **A change no layout pass reports.** `setPlotType` without `bRebuildGraphics` sets no layout flag. When a refresh of
  the feed (the dirty plots, the rolling refresh, a turn change) finds a plot's type changed into Validate's state on
  a plot whose recorded layout (known bit 1) still carries a resource, the feed sends that layout once through the
  override (`SetLayoutRelay`, registered by the engine utility), so the rule applies and the record follows.
- **When.** On while the server draws (`render=1`), live terrain is on (`C5_RENDER_LIVE_TERRAIN` not 0) and server.cfg
  `live_terrain_relay_layout` is not 0 (default 1); decided at each snapshot, one plain line `feed: the EXE gets the
  reload's resource on a raised mountain (ticket 0907): on|off (...)`. Off: the resource is forwarded unchanged with no
  DLL call (without live terrain the server draws the old plot, and the old wheat belongs on it).
- **Lines and totals.** `feed: resource R withheld from the EXE on plot P: ...` per withheld forward (first 20, then
  every 100th); `feed: plot X,Y became a mountain at turn T (terrain N): its layout sent to the EXE without resource
  R ...` per relay; a relay that cannot be sent is LOUD (at most 5); server-report.txt `feed reload resource (0907): on;
  resources withheld W, plots relayed N, relays not sent F`.
- **The picture and the game state (MC #23087).** Until a reload, the live DLL plot still carries the resource (its
  yields, the tooltip's "Resource: Wheat") while the picture shows none. The picture matches the reload: the state the
  game will hold after CvPlot::Validate. The rule also covers Validate's mirror case (mountain terrain on a plot that is
  not a mountain plot; that plot loses its resource on a reload too).
- **Unit test.** `server/tests/feed/test_remote_feed.cpp` `TestLayoutRelay` (run by `run_remote_feed_test.py`):
  ReloadResource on both of Validate's rules and its passes (no resource, no plot, mountain terrain on a mountain);
  the relay by the plot message, the rolling refresh and a turn change, sent once with the layout's fields, the record
  then without the resource; negatives: hills, a mountain on mountain terrain, no layout seen, an improvement without a
  resource, a relay that fails (LOUD, counted), and the rule off by server.cfg, `render=0`,
  `C5_RENDER_LIVE_TERRAIN=0` and no relay (the resource then passed through); the totals line. 340 checks, 0 failed;
  the runner's negative (`-DFEED_TEST_INJECT_FAIL`) exits 1 [L, 2026-11-29 16:27, on the 8459e414d source copy].
- **Rule A.** The server draws nothing new: the change is in what the EXE is given, and the EXE's decal tap (recorded
  in a scene bundle as before) carries the result, so the offline player replays it from the bundle's tap. No bundle
  member, render_config key or gap note is needed. Builders of the changed sources: `run_remote_feed_test.py` (above,
  plain and `--asan`) and `server/build_server.py` (release at the 8459e414d pin, `server/evidence/0907/build_0907.sh`,
  server.exe bf5f4509...).

#### 9.7.4 Live [L, 2026-11-29 16:31-17:1x EST, workstation, c5h-55-c (mods55, EXE build 26577625), VP 5.5]

- **Setup.** `bash server/evidence/0907/chain_0907.sh c5h-55-c both`: arm `h2fix` = the payload of 0.1b5h2 (DLL pin
  8459e414d) laid by lay.py with this branch's server.exe (bf5f4509..., `build_0907.sh server`, swapped by
  `live_0907.sh swap`), then arm `h2` = 0.1b5h2 as shipped (server.exe 3f53537c...). The save: a copy of
  `keep/vp55-saves/REL55-TINY_0008` (6d1f3a10..., Tiny Continents, turn 8). After `lt.py setup`, `live_0907.py find`
  took the first two flat wheat plots revealed to the active team, with no river, city or improvement: W (51,12) and X
  (36,21). Each raised by `lt.py set --pt PLOT_MOUNTAIN` (setPlotType with bRebuildGraphics). Stills before, 2 s, about
  30 s, after a zoom cycle, then a reload of the saved state (`look`). DIAGNOSTIC (D112: a test layout), Visual Checks
  issue 0907, `F:/c5-64bit-work/0907/{h2fix,h2}/`; crops `C:/c5-64bit-work/0907/h2fix/strip_*.png`. The instance's user
  VP64 folder (helper reports of an earlier run, 2026-11-28/29) was moved aside for the runs and put back
  (`server/evidence/0907/keepvp64_0907.sh`).
- **The fix arm.** Both plots draw the whole mountain at 2 s, 30 s and after the zoom cycle: no yellow wheat ground, no
  wheat model, no resource icon; the DLL's tooltip still says "Resource: Wheat, Mountain" (the state until the reload).
  The reload draws both plots as mountains without wheat, the tooltip "Mountain" with no resource. The live and reload
  mountains differ in shape (the region producer's pieces against the load's matcher, live-terrain.md P5), not in wheat.
- **The server's lines (run 20261129-164538-55828-1).** Per plot: the relay first (`plot 51,12 became a mountain or left
  one at turn 8 (terrain 1): its layout sent to the EXE without resource 6`, at 124.562 s), then the DLL's own layout
  pass, withheld too (124.598 s); the same for 36,21 at 276.87 s. server-report.txt: `feed reload resource (0907): on;
  resources withheld 4, plots relayed 2, relays not sent 0`. The EXE's decal tap: 685 decals at the load, 684 (16:47:43)
  and 683 (16:50:15), one changed rectangle each; the reload's tap has 683. No LOUD line in any run of the chain
  (`bash server/evidence/0907/logs_0907.sh h2fix|h2`, seven server processes 16:34-17:14, the first two of an
  attempt stopped by its own STOP file); no dialog box; `lay.py restore` restore ok and the saves put back
  (verify_ok) after each arm.
- **The shipped arm (the before), the same save and plots.** W and X keep the yellow wheat ground and the wheat icon
  over the mountain at 2 s, 30 s and after the zoom cycle; the EXE's tap stays at 685 decals after both changes (run
  20261129-170242-44392-1: no generation after the load's), the reload's has 683 and draws no wheat. So the bug of 0888
  reproduces on VP 5.5 and build 26577625, and the fix removes it.
- **Visual Checks (DIAGNOSTIC):** vc-20261129-171855-workstation-8648 (the Lua proof, b5), -0b37 and -8bb2 (the fix, W
  and X, pass), -a31b and -a78b (shipped 0.1b5h2, W and X, fail).

#### 9.7.5 Open (2026-11-29)

- **Not verified:** an IGE change by hand (the test mod's setPlotType with bRebuildGraphics was used; IGE's own call
  was not read); a change through `setPlotType` without bRebuildGraphics live (the relay path ran live, but found the
  change ahead of the layout pass; a change with no layout pass at all is covered by the unit test only); server.exe at
  main's pin ac472986a (built and run at 8459e414d); VP 5.4.8 with the fix (run on VP 5.5 only); an ACCEPTANCE picture
  on the installer-laid build (D112).

- **The feature part of Validate.** A forest or jungle on a plot raised to a mountain stays in the DLL until the reload
  clears it; live, the server's forest layer still draws it there [I: not run]. Outside 0907 (the server's own layer).
- **Hills, and other resources.** Validate has no rule for hills: wheat on a plot raised to hills stays after a reload,
  and the EXE lays it there as at a load. The landmark's placement on the new hill was not compared live and reload.
- **A mountain lowered again in the same session.** The plot's record then says "no resource" while the DLL has the
  resource again valid; the DLL's layout pass (bRebuildGraphics) gives it back to the EXE, a change without one does
  not until the reload [C, the code].

## 10. Ticket 0908: a grass plot with no resource, half drawn as grass (2026-11-29)

Written by the 0908 implementer (account A, branch `task-0908-ige-mountain-half-grass`). The owner's picture on h1
(read by the MC, thread 0888 #22096): a grass plot with no resource, improvement or farm raised to a mountain by IGE;
its south half drawn as green grass inside the mountain's outline, the north half rock and snow. Section 9's decal cause
does not apply (no model ground on the plot).

### 10.1 The lead [L, from the stills of sections 7 and 9]

- 0717's plot D (51,18), grass with no decal, was drawn mostly green with rock on its east side 2 s after the change
  (`F:/c5-64bit-work/0717/live1/04_D_51_18_live.png`). That run had EXE build 26577625 (c5h-new-a) and the camera at
  the load's zoom (`zoom_level` 14.26 in `04_D_51_18_live_cam.json`).
- 0888 drew D whole on beta 4 and beta 5 with EXE build 4390913 (c5h-a), every change made at the closest camera
  (`zoom_level` 11.0); the later cameras of 9.2 were set after the change.
- The EXE field around D is byte-identical in the three runs (9.2). So the look is in the drawing (bake, residency,
  near pairs) or in what the EXE build changes, not in the field the producer writes.

### 10.2 Run 1: beta 5 (VP 5.4.8) on build 26577625 at the load's zoom [L, results below]

`server/evidence/0908/live_0908.sh` (0888's driver with its own names and a camera option `C5_0908_CAM`;
`live_0908.py case --cam default|closest|N`). Layout `C:/c5-64bit-work/0908/b5n/layout` from the payload
`0.1b5-std-only-VP5.4.8/payload/std` (server.exe 607386af..., composite a75bc875...), c5h-new-a (EXE build 26577625,
mods548), save copy of b2ceb663 (`C5H-0615-4912-0908b5n*`), plots D (51,18), I (54,15), K (52,20), L (50,16), all
flat grass with no feature in 4902's plot table; stills `before`, `live` (2 s), `late` (30 s), `far` (wheel -12),
`back` (+12) in `F:/c5-64bit-work/0908/b5n/` (DIAGNOSTIC, D112), run logs by `lay.py collect` in
`C:/c5-64bit-work/0908/b5n/work/pp/logs`.

Results [L, 2026-11-29 08:31-08:39 EST, workstation, c5h-new-a]:

| plot | camera at the change (`zoom_level`) | live (2 s) | late (30 s) | after the zoom cycle (camera at 11.0) |
|---|---|---|---|---|
| D (51,18) | 14.26 (the load's zoom, as 0717) | mostly green, a rock wedge on the south-east side | the same | whole rock |
| I (54,15) | 11.0 (the cycle before ends at the closest) | whole | whole | whole |
| K (52,20) | 11.0 | whole | whole | whole |
| L (50,16) | 11.0 | whole | whole | whole |

- **Reproduced on a grass plot with no resource**: the DLL's answer to the change names D `resource -1, improvement -1,
  feat NONE, ter TERRAIN_GRASS` (`01_D_51_18_set.json`). The look holds for 30 s at a still camera and goes with a
  camera move, as the 0667 case did (`live-terrain.md` 11.11).
- **The EXE build is not the factor**: the same build 26577625 draws I, K and L whole when the change is made at the
  closest camera. **The camera's distance at the change is**: 0888 made every change at 11.0.
- render.log at the load's zoom (14.26): `near 1s ... held256=27 held512=39 free256=206 free512=1`, `short` rising
  about 60 per second before and after the change (failed takes); after the change `held256=22 held512=38 free512=0`,
  `upres` 92 -> 99, and the residency's `rebakes` 365 -> 428 with `pending=0` within 1 s: the BC1 pairs of every
  changed tile were baked again, and 7 near pairs were made or baked in place.
- Every plot's centre sample lies on a 64-sample tile row edge (row = (y + 2) x 64; D: column 3296, row 1280, from
  `centres.txt` and the dump's grid origin), so a hex is always split into a south half (tile row y + 1) and a north
  half (tile row y + 2) [C, arithmetic]. A tile drawn from an old bake shows as half a hex.

### 10.3 Runs 2-4: the camera's distance and the near pairs [L, 2026-11-29 08:39-09:12 EST, the setup of 10.2]

Later processes on the same save P00 (`live_0908.sh arm`), each change made with the camera at wheel +8 then -N (zoom
11 + 2N: one tick is 2 zoom units), the stills as before; arm `z13off` with `render_bake_near=0` in the run's
`server_cfg_extra` (TEST ONLY, unset after the launch; render.log says `near pairs off`). render.log's `near 1s` lines
one second before and one to two seconds after the first change of each process (29 tiles changed in each:
`residency: field region ... 29 changed`):

| process | zoom at the change | D (51,18) | K (52,20) | near up-res after the change (`upres`) | `short` (failed takes) |
|---|---|---|---|---|---|
| run 1 | 14.26 | grass in the outline | - (made at 11.0: whole) | 92 -> 99 (+7) | +60 per second |
| `nearon` | 17.0 | whole | - | 227 -> 281 (+54) | +60 per second |
| `z15on` | 15.0 | whole | whole | 132 -> 157 (+25) | +60 per second |
| `z13on` | 13.0 | grass in the outline (live and 30 s) | grass in the outline (live and 30 s) | 71 -> 75 (+4) | +60 per second |
| `z13off` (near pairs off) | 13.0 | whole | whole | - | - |

- **The near pairs are the cause [L]**: at the same zoom and save, the same change draws whole with near pairs off.
- Where the look shows, the up-res pass serves almost none of the changed tiles after the change (+4, +7 of 29); where
  it does not, it serves many (+25, +54). The pass fails two takes per frame in every process (`short` +60 per second
  at about 30 frames per second, before and after the change).

### 10.4 The mechanism: unmet size requests take both up-res places [C, `nearcache.cpp`; offline check below]

The near-pair machine (`render/src/bakeresidency/nearcache.cpp`, `NearCaches::frame`; the EXE's rule as
`terrain-bake-passes.md` 3.5.1 and 3.5.3 describe it, plus 0667's in-place rule):

1. A tile in state 5 (holding a pair) gets request 2 when its content generation is ahead of its pair's (a live
   change), **or when its held size differs from the wanted one and the wanted pool has more than one free texture**.
2. Nothing sets request 2 back. When the take fails and the content did not change, the tile keeps request 2 (the EXE's
   +0x314 stays as well: it is set to 5 only on success). So a tile that asked for a 512 pair while the 512 pool had
   two free textures, and lost them to another tile, asks again every frame and fails every frame.
3. The up-res pass serves the first two tiles (`upresSettled`) of the list sorted by request, state, +0x1BC (0) and
   distance from the near plane, **the farthest first**. Tiles with an unmet request 2 and tiles whose content changed
   are the same class (request 2, state 5), so two unmet requests farther from the camera than a changed tile take both
   places every frame, and the changed tile never gets its pair baked again: it goes on drawing its pair of the plot
   before the change, over the new heights. 0667's in-place rule never runs for it, because it is never a candidate.
4. The look lasts until the camera moves: then the wanted sizes change, the unmet requests are met or go, and the
   changed tiles get their turn (the zoom cycle's `back` stills).

Why the camera's distance matters [I, from 10.3]: at 13-14.26 the visible tiles hold a mix of 256 and 512 pairs and the
512 pool sits at 0-1 free textures, so tiles that want 512 are left with unmet requests whenever two textures come free
and one tile takes both. At 11.0 every near tile holds or wants 512 and the pool is full (`free512=0`): no request on a
size change (more than one free texture is needed), and the failing candidates are tiles in state 3 (request 3), which
sort after request 2. At 15-17 most tiles want 256 and that pool has free textures.

Why half a hex [C, arithmetic; I for the owner's case]: a plot's centre lies on a tile-row edge (10.2), so the hex's
south half is in the tile row nearer to the camera and its north half in the row farther away. With the farthest
first, the north row can be served while the south row is still behind the unmet requests: the owner's "south half
green, north half rock". Which rows starve depends on how many unmet requests are farther than each row (D at 14.26:
nearly the whole hex; the owner: the south half).

**Offline check [C, 2026-11-29 09:0x EST]:** `server/evidence/0908/near_starve.cpp` links `nearcache.cpp` as it is
(the two helpers it calls are the same rule / a size-only stand-in) and drives the machine with four tiles
(`cmd //c server\evidence\0908\near_starve.bat C:\c5-64bit-work\0908\near`, under `quietlock.py run`). Case 1: four
tiles hold 256 pairs with a t8; three come to want 512 while the 512 pool has two textures; the farthest takes both,
the other two keep request 2; the nearest tile's content changes. Result: it is never baked again in 300 frames (600
failed takes, two per frame, as live), `contentBehind` stays true and it draws its old pair. Case 2, the same with a
512 pool of 16: the changed tile is baked again in the first frame. Output `RESULT: as described`.

The near-pair code is the same in beta 5 (tools commit a19254566), in h2 (c44bba594) and on main (a3021353e):
`git diff` of `render/src/bakeresidency/` and `render/include/c5r/bake/residency.h` between them is empty [C].

### 10.5 The fix's files and the rule (for the MC) [I when written; built in 10.7]

- **File:** `render/src/bakeresidency/nearcache.cpp` (`NearCaches::frame`), with a unit test beside 0667's in
  `render/tests/bakeresidency/residency_test.cpp`; `near_starve.cpp`'s case 1 is the scenario.
- **Rule, smallest deviation from the EXE (0667's kind):** a held tile whose content is behind its pair goes ahead of
  every other request in the up-res pass's order (a first sort key, `bakedGen < gen`), so that a live change's tiles are
  served two per frame whatever else is waiting. Nothing else of the EXE's order changes, and the stock state machine
  is unchanged when no content changes.
- **Alternative:** drop request 2 at the cull when neither reason holds any more (the size request is re-asked only
  while the wanted pool has more than one free texture). This also stops the two failed takes per frame, but it
  changes which tiles get pairs as pools free up, a deviation from the EXE in every frame, not only after a change.
- Both only move the order; the in-place bake of 0667 and the drop to BC1 stay as they are.
- **Rule A [C]:** this ticket changes no product code (drivers, an offline check and research only), so no bundle,
  render_config key or gap note is needed here. A fix in `nearcache.cpp` changes what a replay draws only where a
  bundle's near state holds a changed tile behind unmet requests: the library's bundles hold no live-terrain job
  (section 5), but `near.bin` restores held pairs (0495), so the fix's ticket replays the library
  (offline-equals-live) to show it.

### 10.6 Not verified / open (2026-11-29 09:2x)

- **h2 itself was not run live.** h2's payload is VP 5.5 only and both mods-form VP 5.5 instances were claimed; the
  modpack instances draw no server world on this machine (runbook trap of 0865). h2's near-pair code is byte-for-byte
  beta 5's (10.4), so beta 5 on build 26577625 stands for it (the MC's answer on thread 0908, #22453).
- The live counters show the up-res pass starving (10.3); which exact tiles held the unmet requests in the live runs was
  not logged (the server has no per-tile near log). The offline check shows the mechanism on the code as built.
- The owner's case is matched by its look and the code; the owner's save and camera were not run.

### 10.7 The fix as built (ticket 0908 step 2, branch `task-0908s2-uprez-changed-first`, 2026-11-29)

- **Code [C]:** `render/src/bakeresidency/nearcache.cpp`, `NearCaches::frame`: the up-res sort's first key is now
  "content behind" (`(state 5 or 2) and entry[0] >= 0 and bakedGen < gen`, the same test as `contentBehind`); a tile
  that is behind sorts before every tile that is not, and the EXE's keys (request, state, +0x1BC, distance farthest
  first, list order) order the rest and the behind tiles among themselves. Nothing else changed: the cull's request
  rule, the candidates' filter, the budget, 0667's in-place bake and the drop to BC1 are as before. With no content
  change no tile is behind, so the order and every state are the EXE's (10.5's first rule; not the alternative).
- **Unit test [C]:** `near_content_change_goes_ahead_of_unmet_size_requests` in
  `render/tests/bakeresidency/residency_test.cpp`, `near_starve.cpp`'s case 1 (four tiles hold 256 pairs with a t8,
  three come to want 512 with a 512 pool of two textures, tile 2 takes it, tiles 0 and 1 keep request 2): with no change
  two failed takes per frame and no up-res (the EXE's order); after the nearest tile's content changes it is baked again
  in the first frame (a new 256 pair) and the second place still goes to the farther unmet request (one failed take);
  the next frame is the EXE's again; two changed tiles at once are both served in one frame, the farther first (one of
  them by 0667's in-place bake).
- **Red on main, green with the fix [L, workstation, 2026-11-29, `C5R_EXE` = the pure_vp copy (build 4390913)]:**
  `c5r_bakeresidency_test` with main's `nearcache.cpp` (d3a63c109~1, the test file of the fix) fails only the new test,
  at its first post-change check (`r.upres` holds no tile 3; 7 FAIL lines, 11:48-11:49); with the fix 45 run, 0 failed
  checks, 0 skipped, 0667's `near_content_change_with_an_empty_pool_rebakes_in_place` passing in both. Logs:
  `server/evidence/0908/step2/` (`main-arm.txt`, `bakeres_fix.txt`). Render ctest whole with the fix: 110/110 passed
  (`render/build.py --test`, 11:37-11:47).
- **`near_starve.cpp` on the fix [L, 11:51]:** case 1 now prints `tile 3 baked again: yes; failed takes in 300 frames: 1`
  and `RESULT: FAIL` (its expectations describe main, 10.4); case 2 unchanged. The script stays as step 1's record of
  main's behaviour.

#### 10.7.1 Live on build 26577625: the A/B with step 1 [L, 2026-11-29 12:03-13:57 EST, workstation, c5h-new-a]

- **Build (TEST, not a release):** beta 5's shipped payload `0.1b5-std-only-VP5.4.8` with only `VP64/server.exe`
  replaced (and its hash in the copy's `manifest.json`): server.exe `ffe91b0c...` built from beta 5's tools commit
  a19254566 + this branch's `nearcache.cpp` (the only difference, checked by diff) against the x64 pin e11d5b9ef
  (`deps/vp-5.4.8/dll.lock`; the source copy = `keep/pins-0.1b` 1b87dd185 + the six files the seven picks changed, read
  from the fork with `gh api`, fingerprint ef45a7cf... 479 files = the lock's; `build_all` 794 s, `build_server` 248 s).
  The payload's own x64 DLL, proxy and composite stay. Scripts: `server/evidence/0908/step2/` (`mksrc548.sh`,
  `p548.sh`, `live.sh`; `live.sh go` runs step 1's `live_0908.sh` with label `fix`). Same save copy (b2ceb663), plots
  D (51,18), I (54,15), K (52,20), L (50,16) and cameras as step 1 (10.2-10.3), so step 1's b5n runs are the "before".
- **Results** (stills DIAGNOSTIC, D112, `F:/c5-64bit-work/0908s2/live/fix/`; near counters by
  `server/evidence/0908/step2/nearcount.py` from each process's render.log: the last `near 1s` line before the change and
  the first after it):

| process | zoom at the change | D (51,18) | K (52,20) | `upres` after the change (step 1, same zoom) | `short` |
|---|---|---|---|---|---|
| run | 14.26 (the load's) for D; 11.0 for I, K, L | whole rock, live and 30 s | whole | +25 within 1 s (+7) | +60 per second, as before the change |
| `z13` (wheel +8 -1) | 13.0, every plot | whole rock, live and 30 s | whole, live and 30 s | +27 (+4, `z13on`) | the same |
| `z15` (+8 -2) | 15.0, every plot | whole | whole | +44 (+25, `z15on`) | the same |
| `z17` (+8 -3) | 17.0, every plot | whole | whole | +43 (+54, `nearon`) | the same |
| `z11` (+8, closest) | 11.0, every plot | whole | whole | +33 (run 1's I, K, L at 11.0: whole) | the same |

  `upres` counts the near up-res of the whole frame (the changed tiles' re-bakes plus the pass's other work); step 1's
  values are from its arms at the same camera (10.3). The later plots of each process (I, K, L) show the same: +8 to +53
  in the first second after each change.

- The picture: `F:/c5-64bit-work/0908s2/live/D_live_fix_vs_b5n.png` (left the fix, right step 1's b5n still of the same
  change at 14.26; Visual Checks `vc-20261129-122546-workstation-93a2`).
- **The unmet requests stay [L]:** `short` keeps rising about 60 per second before and after each change with the fix
  (two failed takes per frame): the stock machine is unchanged, only a changed tile now goes ahead of them.
- **Result:** with the fix the grass plot raised to a mountain is whole at zoom 13 and 14.26 at a still camera (live 2 s
  and late 30 s), as at 11, 15 and 17; the same change on beta 5's own server drew it green at 13 and 14.26 (step 1).
  The end restored c5h-new-a by hash (`lay.py restore ok`, saves put back) and released it. Run logs:
  `C:/c5-64bit-work/0908s2/fix/work/pp/logs/`.

#### 10.7.2 Builders and rule A [L, 2026-11-29, workstation, pure_vp copy (build 4390913), C: scene library 17 bundles]

- render ctest whole 110/110; `server/build_server.py` (main's pins ac472986a, `--no-proxy`, release) OK in 237 s;
  `test_liveterrain_build.py` OK and `test_liveterrain.py` + `test_icewaves.py` 6 passed (`p2.sh`, 11:49-11:56).
- `run_all.py --only scenebundle-programs --only scenebundle-py --only offline-equals-live --sb-timeout-scale 2`
  (builds c5render, rt, sb, sceneshot --smoke: all OK; 11:56-13:39): scenebundle-programs 4/0/0 (sceneshot_test
  included); scenebundle-py 39/1/0, the one failure `test_recorder_host.py::test_keys_absent_no_recorder` ("fake_consumer
  did not open the texture", the known start-up failure under load of pan-coherence.md, 0749's note; the workstation
  ran a live game and other owners' builds), and `test_recorder_host.py` alone afterwards 24/24 passed (14:00).
- **offline-equals-live 17/1/0: the fix changes one bundle's picture [L].** `C5H-0742-OVERTAKE_0009_20261125-041228_workstation`
  (W142's overtaking fight, 0742 step A): frame 1475 differs in 18,450 pixels, frames 1525-1875 in 176,532-178,691 of
  3,603,694 (colour up to 98, depth EQUAL in all 9). Attribution (`server/evidence/0908/step2/attr.sh`, 13:42-14:09):
  the fix's sceneshot replays it the same again (deterministic); a sceneshot whose c5render has main's `nearcache.cpp`
  (every other input the same, run_all's common objects) replays it **EQUAL in 9 of 9 frames** (`sceneshot: OK 9
  shot(s)`). So the change is the fix's: the bundle's replay feeds 174 plot changes (1 passed, 4 re-bakes) while near
  pairs are held, and with the fix a changed tile's pair is re-baked ahead of the waiting requests, where the live
  recording (main's rule) kept the old order. Which picture is closer to stock was not looked at [I: the fix's, by
  10.4]. The other 16 bundles are equal. Rule A's form (MC #22816, 14:1x): a gap note, not a TEST key (the fix is
  the intended order); written as `offline-scene-harness.md` section 45; the bundle is recorded again with the next live
  bundle refresh. (2026-11-30, ticket 0978: the bundle was recorded again on main with the fix, `C5H-0742-OVERTAKE_0009_20261130-064308_workstation`, byte-equal offline 9/9; the old one is in the library's `retired/`; offline-scene-harness.md 45.)
