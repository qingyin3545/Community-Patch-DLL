# The server's units stage: cost per drawn unit, where it goes, the cuts (ticket 0909, 0867's P2)

Written 2026-11-29 from 04:12 EST by impl-0909 (account B, branch `task-0909-units-stage-cost` from main a629921ce).
Marks: `[C]` read in the code (at the 0.1b5h2 source c44bba594 unless named), `[L]` measured live (machine, build and save
named), `[I]` inferred. Every time is EST. **Current state: section 1.**

## 1. Result in short

Written 2026-11-29 16:1x by impl-0909 (account A, second run); every number below is from sections 5-8.

- **The units stage is the camera-movement frame gap to stock on a server-bound machine** `[L: oldpc, grade A, section
  5]`: 21-civ Large T200, stock 176.5 / 160.2 / 147.2 fps (rest / pan / dense view, 61 units drawn) against the 0.1b5h2
  product 114.7 / 98.5 / 80.2; the frame gap 3.06 / 3.93 / 5.73 ms, the units stage 2.89 / 3.88 / 6.37 ms.
- **The stage is the join's wait for the units job**; the job grows **about 100-109 us a drawn unit** on oldpc (190 us on
  0867's laptop), with a fixed part of about 1.4 ms for about 780 held units.
- **Where a drawn unit's time goes** `[L: the TEST ONLY timer servers, section 6]`: skeleton sampling 40 us (6.5-7.6 us a
  figure, about 6 figures a unit), the rest of the pose calls 18, prepare's own containers 13, Controller::apply 12,
  fillFigures 10, art rows and placement 7. Upload (0.10 ms) and draw submission (0.19 ms) are small; the GPU is not in
  the stage. The second frame-jobs worker is idle (R5: the pool never splits a job).
- **Cuts** (section 7): cut 1, the prepare split over the idle worker, 2.0-2.4 ms at the dense view (needs the Architect:
  frame-jobs R5, then lead-0042); cuts 2-6 in epic 0042's folders, 1.6-2.2 ms together, picture-identical by
  construction; cut 8 (more recording beside the job), the Architect. Each is a proposed ticket for the MC; none is
  implemented here (0042's files).
- **Cut 7, implemented on this branch** (section 8): `models/src/anim_curves.cpp` eval_curve reads the knot vector in
  place, bit-identical (test_anim, 126,576 evaluations). Its saving is small and real `[L: oldpc A/B, 6 per arm]`: the
  skeleton sampling -6 to -8 % (0.10-0.17 ms a drawn frame), the units stage -0.11 to -0.18 ms; the frame rate within
  the noise. Every builder of anim_curves.cpp builds and its tests pass (22 steps).

## 2. What the `units` stage holds `[C: server/src/render/srv_render_scene.cpp, server/src/units/srv_units_scene.cpp]`

The pass's `units` mark (`vp_pacing.h` kStUnits) covers, on the render thread, per drawn frame:

1. `Scene::forkFrameJobs` (ticket 0711 J1): the fog's plot states and plot table handed to the units module, then
   `UnitsHost::beginHead` (readiness, the drawing renderer's open, route S's grid and poll), then the fork of the
   units' frame job;
2. after the record-ahead recording (ticket 0753 J3, the render thread records the terrain, the middle stretch and the
   draw stage's end into command lists while the job runs; that time counts to `draw`), `Scene::unitShadowStep`
   joins the job (`joinUnitsJob`: the render thread WAITS for the worker, or runs the job itself when no worker has
   claimed it) and casts the units into the shadow map (`UnitShadow::apply` with `UnitsHost::drawMask`);
3. `UnitsHost::drawScene`: the scene pass (`UnitRenderer::draw` per wrap copy: the palette and id uploads, then a
   draw call per mesh and palette buffer).

The job's body (`UnitsHost::beginBody`, on a frame-jobs worker) is `UnitsCore::build` (every held unit: fades, checks,
the cull) and the fog filter, the controller's frame (`AnimRunner::apply`: `Controller::apply` over every unit, the
trigger tap, the pose programs of the drawn figures, `fillFigures`), and `UnitRenderer::prepare` per wrap copy (per
drawn unit: the art row, the placement of its figures, the pose rows of every mesh of every figure (`ControllerPose::rows`
-> `ModulePose::rowsProgram` -> `memoRows`: the skeleton's world transforms sampled or taken from the memo, then the
palette rows), the palette blocks and draws). Its time is `units 1s` `job_ms` and `begin_ms` B/A/P (build + fog,
the controller, prepare); the render thread's wait is `join_wait_ms`. The reflection pass of the units
(`drawReflection`) is under the `water` mark, not `units`.

So the stage is about **the join's wait plus a small rest**, and the wait is the job's length minus what the render
thread does between the fork and the join (mostly the record-ahead recording).

## 3. The existing data: 0867's laptop jobs, read again `[L: 0867's logs; reader perf/evidence/0909/existing0909.py]`

Laptop (i7-7700HQ, Quadro P3000, 1530 x 835), beta 5 installer-laid on tb1-55, uncapped, VP 5.5, 2026-11-28 14:00-16:3x;
per drawn frame, one launch per row (`perf/evidence/0909/existing-0867-laptop.tsv`; grade B at best):

| save, window | drawn / held | units stage | join wait | stage rest | job | build | controller | prepare | prepare per drawn unit | recording beside the job |
|---|---|---|---|---|---|---|---|---|---|---|
| Large T200 (21 civs), rest, job 4363 | 29 / 914 | 6.83 | 5.99 | 0.84 | 9.94 | 0.75 | 3.63 | 5.57 | 192 us | 3.06 |
| Large T200, pan, job 4363 | 38 / 914 | 7.80 | 6.91 | 0.88 | 11.25 | 0.75 | 4.12 | 6.38 | 166 us | 3.04 |
| Large T200, rest, job 6d47 | 29 / 914 | 6.80 | 5.89 | 0.90 | 9.96 | 0.79 | 3.75 | 5.42 | 187 us | 3.14 |
| Huge T350 (22 civs), rest, job 6451 | 20 / 764 | 0.71 | 0.08 | 0.63 | 5.72 | 0.59 | 2.71 | 2.41 | 121 us | 4.59 |
| Huge T350, pan, job 6451 | 22 / 764 | 0.98 | 0.32 | 0.66 | 6.24 | 0.57 | 2.70 | 2.96 | 132 us | 4.36 |
| Tiny T8, rest, job 5f25 | 2 / 22 | 0.38 | 0.00 | 0.38 | 1.23 | 0.12 | 0.42 | 0.69 | 344 us | 2.29 |

Reading `[L; I where marked]`:
- On the Large T200 the units stage is almost all the join's wait (5.9-6.9 of 6.8-7.8 ms): the job (9.9-11.3 ms) is
  three times the render thread's recording beside it (3.0-3.1 ms). On the Huge T350 the recording (4.4-4.6 ms) nearly
  covers the job (5.7-6.2 ms) and the wait is 0.1-0.3 ms.
- The job grows with BOTH counts: the controller with the held units (2.7 ms for 764, 3.6-4.1 ms for 914: about 4 us a
  held unit on this laptop, with the drawn units' graphs on top), prepare with the drawn units, and per drawn unit the
  Large T200's units cost more (166-192 us against 121-132 us on the Huge) `[I: different unit types or more figures
  per unit; section 5 measures the figures and poses]`.
- The stage's rest (the plot copies, the head, the cast, the scene pass) is 0.6-0.9 ms on both saves.

## 4. Method of this ticket's series

- **Kit** (`perf/evidence/0909/`): `job0909.py` (job0867's stock and installer-laid product arms on one VP 5.5 copy,
  plus an optional server.exe swapped in after the install and put back by SHA-256 before the removal, and TEST ONLY
  server.cfg lines through vpproxy.ini `server_cfg_extra`), `meas0909.py` (meas0867's frame hook and windows `rest`
  and `pan` at the load's capital view after a 60 s settle, then the most units-dense view the active team sees:
  every drawable unit counted in a box of +-6 x +-4 plots around each such unit's plot, the best plot looked at with
  the one-argument `UI.LookAt`, 20 s, windows `rest_d` and `pan_d`), `series0909.sh` (one quiet headed testbed job at a
  time, fetched), `an0909.py` (per window: fps of each arm as an0867, and the product's units stage per drawn frame
  against the units drawn from render.log; with the diagnostic server the split of section 2 by part).
- **The diagnostic server** (`perf/evidence/0909/diag0909.diff`, TEST ONLY, never merged, built from c44bba594 with
  runbook 1.2's command and `--no-proxy`): steady_clock timers summed per second and written as a render.log line
  `units diag0909 1s:` (its own line: `units 1s` is near RLog's 1536-byte body): the head, the fork, the join, the
  shadow step, the mask, scene and reflection passes on the render thread; in the job prepare's art rows, placement and
  pose rows (in them the checks and memo search, the world transforms on a memo miss, the palette rows), with counts of
  units, figures, poses, static meshes, palette blocks and draws, the memo's hits and samples; the controller's
  `Controller::apply`, trigger tap and programs; in each `UnitRenderer::draw` by pass kind the whole call, the uploads
  (Map, memcpy, Unmap), the draw calls, maps and bytes.

## 5. Set A: stock against the product, the units stage against the units drawn `[L: oldpc, grade A]`

oldpc (the quiet testbed, RTX 2080, logged on), testbed instance tb1-55 (VP 5.5, Vibrant Textures), save
`HI-0771-LC21B55-T200` (21 civs, Large, turn 200; copy `TBCAP-...`), 1920 x 1080 windowed, vsync off, uncapped, the
instance's High settings (shadows 3, reflections 1). Stock = the 32-bit EXE with VP 5.5's own DLL; product = the 0.1b5h2
installer (SHA-256 366edec2..., source c44bba594) laid by the installer on the same copy. Six jobs, arms interleaved sp,
ps, sp, ps, sp, ps, 2026-11-29 04:15-05:47 EST (jobs in `perf/evidence/0909/setA-jobs.txt`; each job ran alone,
`quiet: alone=True`, the runner's other-core share 0.51-0.56 as every oldpc job of the day). Per window 30 s (rest, pan
at the capital view) and 20 s settle + the windows `rest_d`, `pan_d` at the most units-dense view of the active team.
Means of 6 launches, sd, 95 % interval (`setA-oldpc-sum.txt`, `setA-oldpc-an.txt`; reader `an0909.py` then `sum0909.py`):

| window | units drawn / listed | stock fps (ft ms) | product fps (ft ms) | frame gap ms (95 % CI) | units stage ms | join wait | job | build | controller | prepare | recording beside |
|---|---|---|---|---|---|---|---|---|---|---|---|
| rest | 29 / 779 | 176.5 (5.67) | 114.7 (8.73) | 3.06 [2.72, 3.41] | 2.89 +-0.12 | 2.54 | 4.42 | 0.42 | 1.55 | 2.46 | 1.43 |
| pan | 38.7 / 781 | 160.2 (6.24) | 98.5 (10.17) | 3.93 [3.51, 4.34] | 3.88 +-0.16 | 3.46 | 5.45 | 0.43 | 1.83 | 3.19 | 1.48 |
| rest_d | 61 / 805 | 147.2 (6.79) | 80.2 (12.52) | 5.73 [4.82, 6.64] | 6.37 +-0.48 | 5.84 | 7.79 | 0.43 | 2.33 | 5.03 | 1.50 |
| pan_d | 61.8 / 808 | 144.9 (6.90) | 78.2 (12.85) | 5.95 [4.84, 7.06] | 6.34 +-0.50 | 5.80 | 7.79 | 0.43 | 2.34 | 5.02 | 1.50 |

(ms per drawn frame; build, controller and prepare are the job's parts, `begin_ms` B/A/P.)

Reading `[L; I where marked]`:
- On oldpc the product is server-bound (frame-rate-phase2.md: lockstep wait 1.3 ms a present, 98 % of presents wait), and
  **the units stage is about the whole frame gap to stock**: 2.89 of 3.06 ms at rest, 6.37 of 5.73 at the dense view
  (the rest of the server's pass and the EXE-side work overlap) `[I: the stage is on the critical path one for one]`.
- **The stage is the join's wait** (2.54-5.84 ms) plus 0.35-0.54 ms of its own; the wait is the job (4.4-7.8 ms) less
  the render thread's recording beside it (1.4-1.5 ms) less the head and fork.
- **Per drawn unit** (rest 29 -> dense 61, the same save): the stage +109 us, the job +105 us, of it prepare +80 us
  and the controller +24 us; build does not move (0.42-0.43 ms). At zero units drawn the job would be about 1.4 ms
  (controller about 0.84 ms for about 780 held units, about 1.1 us a held unit; prepare about 0.13 ms) and the stage
  about 0 `[I: linear extrapolation of two points; the pan point (38.7 drawn) lies on the line within 0.1 ms]`.
- The spread of the product's dense windows (sd 0.45 ms) is the launch-to-launch spread of the job (sd 0.46): oldpc's
  frame rate there is the job's length.
- On 0867's laptop runs (section 3) the same save cost 190 us a drawn unit in prepare: oldpc's CPU does it at about half.

## 6. Set B and the A/B's base arm: where the time goes, by part `[L: oldpc, the TEST ONLY timer servers]`

Set B: product-only jobs with the TEST ONLY timer server (`diag0909.diff` on c44bba594, server.exe d2bc3049...), frame
jobs `auto` (2 workers), `fj1` (1 worker) and `fj0` (no worker: the job runs inline at the join), 2026-11-29 12:13-13:35
on oldpc, the save and windows of section 5. **Two of its six jobs are set aside** (20261129-130133-4897 fj0 and
-132348-67c3 auto: RTSS was opened on oldpc for 0895 meanwhile, MC 13:36, D309; the second one's quiet proof lists RTSS
and a VNC server). Kept: auto 1, fj0 1, fj1 2 (`setB-jobs.txt`, `setB-oldpc-sum.txt`). The A/B's base arm (section 8,
`diag0909b.diff` on top: the controller's own parts) gives the controller's split. The timers cost little: the job
with them is within 0.15 ms of set A's without (7.67-7.93 against 7.79 ms at the dense view).

Per drawn frame, ms (auto and fj1 together, n = 3 launches, unless named) `[L]`:

| part | rest (29 drawn of 779) | dense (61 drawn of 805) | per added drawn unit |
|---|---|---|---|
| **the job** | 4.42-4.58 | 7.67-7.93 | 102 us |
| build (UnitsCore::build + the fog filter) | 0.41-0.43 | 0.42-0.43 | 0 |
| **controller** (begin A) | 1.53-1.58 | 2.30-2.41 | 25 us |
| - the feed's close (AnimFeed::close) `[A/B base, n=1]` | 0.15 | 0.17 | |
| - AnimRunner::apply before Controller::apply (players, walk facings, the fights' hold, motions) `[n=1]` | 0.13 | 0.13 | 0 |
| - **Controller::apply** (events, settle, clocks and steps of the drawn units, collect) | 0.94-0.95 | 1.31-1.36 | 12 us |
| - programs handed to ControllerPose, statuses | 0.05 | 0.12 | |
| - **fillFigures + mergeWalkTurns** (per wrap copy) `[n=1]` | 0.28 | 0.59 | 10 us |
| **prepare** (UnitRenderer::prepare per wrap copy) | 2.45-2.57 | 4.91-5.18 | 79 us |
| - art rows (rowOf, loadRow) | 0.10 | 0.18-0.19 | 3 us |
| - placement | 0.11 | 0.21-0.22 | 3.5 us |
| - **pose rows** (ControllerPose::rows -> ModulePose::rowsProgram -> memoRows), 235 / 539 poses | 1.84-1.89 | 3.74-3.88 | 61 us |
| -- **skeleton sampling** (sampleWorld or programWorld on a memo miss), 167-169 / 374-381 samples of 189 / 416 figures | 1.23-1.27 (7.3-7.6 us a sample) | 2.48-2.56 (6.5-6.8 us a sample) | 40 us |
| -- palette rows (paletteOf, copyRows) | 0.27-0.28 | 0.54-0.57 | 9 us |
| -- the checks, the clip and memo search | 0.09 | 0.19-0.20 | 3 us |
| -- the rest of a pose call (identity rows twice, the program look-up, allocations) | about 0.35 | about 0.55 | 6 us |
| - prepare outside those parts (per-unit maps, the palette blocks pushed and copied, draws) | about 0.36 | about 0.78 | 13 us |
| render thread: fork (plot copies, head) | 0.01 | 0.01 | |
| render thread: the cast into the shadow map (shadow step without the join) | 0.15 | 0.23 | |
| render thread: scene pass (UnitRenderer::draw), 84 / 197 draw calls | 0.11 | 0.19-0.21 | |
| reflection pass (under the `water` mark, not `units`) | 0.10 | 0.18-0.19 | |
| the palette upload in each of the three passes (Map + memcpy + Unmap), 369,612 / 847,500 B each | 0.05 | 0.10 | |

Counts per dense frame `[L]`: 61 units prepared, 416 figures, 539 poses (all skinned, no static mesh), 162-165 memo
hits (a figure's second and third mesh on the same skeleton), 374-381 skeleton samples, 197 draw calls a pass.

Reading:
- **Per drawn unit about 100 us of job on oldpc**: skeleton sampling 40, the rest of the pose calls 18, prepare's own
  13, Controller::apply 12, fillFigures 10, art row and placement 7. The fixed part is about 1.4 ms (build 0.42, the
  controller's per-held-unit work about 0.6 ms in Controller::apply for about 780 units not drawn, the feed and the
  rest).
- **The skeleton sampling is 6.5-7.6 us a figure** (a skeleton's bones: three curve evaluations, the compose, the world
  product). Figures of one unit play the same clip at different times, so the memo only catches a figure's other meshes.
- **Upload and draw submission are small**: 0.10 ms of upload and 0.19 ms of scene pass at 61 units; the GPU side is not
  in the units stage.
- **The frame jobs save about 1.4-1.5 ms here** `[L, n=1 each]`: inline (fj0) the job is 0.3-0.4 ms shorter (4.00
  against 4.42, 7.36 against 7.67 ms) but the units stage is 4.26 / 7.81 ms against 2.90 / 6.26 and the frame rate 105 /
  74 against 116 / 82 fps. One worker (fj1) and auto (2 workers) are the same within the spread: the second worker is
  idle (R5: the pool never splits a job).

## 7. The cuts, ranked by the saving at the dense view `[I from section 6's parts, unless marked]`

While the job is longer than the render thread's work beside it (always on this save: the wait is 2.5-5.8 ms), a
millisecond off the job is a millisecond off the wait, the units stage and, on a server-bound machine (oldpc, section 5),
the frame. Savings below are per drawn frame at the dense view (61 drawn, about 805 held, oldpc); at rest (29 drawn)
the per-drawn-unit parts are about half.

| # | cut | what it takes off (section 6) | expected saving, dense (rest) | picture | where, and who |
|---|---|---|---|---|---|
| 1 | **Prepare split over the second frame-jobs worker** (auto starts 2 workers, the second is idle): the drawn units of a wrap copy in two halves, each with its own pose memo and scratch, merged in unit order | about half of prepare (4.9-5.2 ms) | **2.0-2.4 ms** (1.0-1.2) | identical if the halves' rows are byte-equal (the memo only shares, never changes, a result `[C: pose.cpp 4466 note]`) | render/src/units/draw.cpp, pose.cpp (ModulePose's memo and clip caches are not thread-safe `[C]`), server/src/units/srv_units_scene.cpp, server/src/render/srv_frame_jobs.*: **R5 of the frame-jobs design says the pool never splits a job: the Architect first**, then lead-0042 |
| 2 | **fillFigures indexes the programs once per frame**, not once per wrap copy (3 copies: a std::map with every single-sample program's clip string copied, three times) | most of fillFigures' 0.59 ms | 0.3-0.4 ms (0.15-0.2) | identical (same inputs per copy) | server/src/units/srv_units_anim.cpp: epic 0042 |
| 3 | **Controller::apply skips the quiet units with nothing to do** (an index of units with a settle pending or a figure whose program may fail, kept by the events), instead of walking all about 805 held units and looking each up in the drawn set twice (apply and collect) | the fixed about 0.6 ms of Controller::apply | 0.4-0.5 ms (0.4-0.5) | identical when the index is exact (the settle and the quiet program checks still run for those units) | render/src/unitanim/controller.cpp: epic 0042 |
| 4 | **Pose calls without the repeated work**: the identity rows written once (ControllerPose::rows and ModulePose::rowsProgram both fill 96 rows), checkProgram once per figure not per mesh, no std::vector per call in paletteOf (skin + rows) and sampleWorld (local + world), rows written straight into the Float4 block | palette 0.54-0.57 + checks 0.19 + the rest about 0.55 | 0.4-0.6 ms (0.2-0.3) | identical if the float operations keep their order (test_pose's byte-equal rows) | render/src/units/pose.cpp, render/src/unitanim/controller_pose.cpp: epic 0042 |
| 5 | **Prepare's per-unit containers**: figIn and drawOf std::maps per unit, the warnings copy, the palette blocks pushed per pose (98 Float4) and then copied again into the plan (out.palette.insert): about 845 KB copied twice a frame | about 0.78 ms outside the parts | 0.3-0.5 ms (0.15-0.25) | identical | render/src/units/draw.cpp: epic 0042 |
| 6 | **One palette upload a frame**: the mask, reflection and scene passes each upload the same 847,500 B palette (0.10 ms each) | 0.20 ms of the 0.30 | 0.2 ms on the render thread (0.1) | identical | render/src/units/draw.cpp: epic 0042 |
| 7 | **eval_curve without the copy of the padded knot vector** (this ticket, done: section 8) | a part of the skeleton sampling | measured in section 8 | bit-identical `[L: test_anim]` | models/src/anim_curves.cpp (not 0042's) |
| 8 | **More of the pass recorded beside the job** (J3's record ahead, extended: the models stage's set-up, the water's CPU part) while the wait is above 0 | up to the wait | 0.3-0.5 ms `[I, not measured]` | identical (recorded, not changed) | server/src/render/srv_render_scene.cpp (0753's design): the Architect |

Cuts 2-6 together: **about 1.6-2.2 ms of the job at the dense view, 0.9-1.2 ms at rest**, all in epic 0042's folders,
all picture-identical by construction; cut 1 alone takes as much and more, but needs a design change of the frame jobs.
After cuts 1-6 the dense view's job would be about 3.7 ms against about 1.5 ms of recording beside it: the wait would
still be about 2.2 ms; the units stage reaches 0 only when the job fits beside the render thread's own work `[I]`.
Not cuts: drawing fewer units or figures, a lower animation rate, skipping the shadow cast: each changes the picture.

## 8. Cut 7, implemented: eval_curve reads the padded knot vector in place

**The change** `[C]` (`models/src/anim_curves.cpp`, commit 84af67dfa): `c5m::eval_curve` (de Boor on the clamped knot
vector T = [0 x (k+1), K(k) .. K(n-1), K(n-1) x k]) built T on every call by copying all n + k + 1 values into a stack
array (a heap vector above 264), then used about 2k + log2(n) of them. It now reads T[x] in place (0 for x <= k, K(x-1)
up to n, K(n-1) above): the same floats in the same operations, so the same bits.

**Identity** `[L, 2026-11-29]`: `models/tests/test_anim.cpp` test_eval_curve_in_place_equals_copy compares it with the
copying version kept in the test, bit for bit: 126,576 evaluations over degrees 0-3, 0-300 knots (past the old 264-value
array), repeated knots, a first knot of one quantum, t below, on, inside and past the knots, dims 3, 4 (quaternion) and
9: 0 differ; the whole test 1,520 checks, 0 failures, also under MSVC ASan. Mutation check: with `x < k` in place of
`x <= k`, 6,169 evaluations differ and the test fails (205 failures). NaN t is not a case: `clip_time` and the pose checks
hand eval_curve finite times only (both versions read out of range on a NaN `[C]`).

**Builders** `[L]` (`perf/evidence/0909/allb0909.sh`, main + the cut at main's pin ac472986a; `tools/exebuild/compiled_by.py`
lists the builders of anim_curves.cpp): **all 22 steps exit 0**, 2026-11-29 16:21-18:19 EST on the workstation, branch
at 9c0a5043c (main 093478acc merged), fresh build folders `F:/c5-64bit-work/0909/builders-a` (log
`F:/c5-64bit-work/0909/allb3/allb.log`): server (build_server, release, offline, DLL archive of ac472986a), models +
test_anim (1,520 checks, 0 failures), render ctest `pose|unit|anim` (44 of 44), units (build + 7 pytest passed), units
extras (14 of 14), unitfeed, unit shadow, sceneshot (--smoke), render tests, farm, forest, fow, overlay, scene shadow,
scene bundle, trigger scene, effect routes (0 failing), walk effects (0 failing). (An earlier try at 16:18 with the
predecessor's build folders failed at configure: section 9's second trap.)

**Before/after** (A/B of two TEST ONLY timer servers from one source, c44bba594 + diag0909.diff + diag0909b.diff, the
cut the only difference: base2 server.exe bcf219dd..., cut2 1db47403...; `ab0909.sh`, product-only jobs in the order
BAAB x 3 on oldpc): `[L, oldpc, 2026-11-29]` **6 launches per arm**, all rc 0, `quiet: alone=True` (other-core share
0.50-0.76, as every oldpc job of the day); the arms interleaved in one order (ab/jobs.txt) but run in two sittings: 2
jobs 12:39-13:05 (base 125502-fbd7, cut 123900-91ad), 10 jobs 17:43-19:38 after RTSS was closed (MC #23190); the 3 jobs
of the RTSS hours are set aside (`F:/c5-64bit-work/0909/ab-rtss`: 131534-4191 done with RTSS open, 132828-ead3
cancelled, 133605-e9d3 failed at its provision verify). Readers: `an0909.py F:/c5-64bit-work/0909/ab --json
F:/c5-64bit-work/0909/ab.json`, `sum0909.py ... --diff product-diag-base,product-diag-cut`
(`perf/evidence/0909/ab-oldpc-an.txt`, `ab-oldpc-sum.txt`). Cut minus base, ms per drawn frame, Welch 95 % interval:

| window | skeleton sampling (d_world) | pose rows (d_rows) | prepare | job | units stage | frame time | fps |
|---|---|---|---|---|---|---|---|
| rest (29 drawn) | -0.104 [-0.150, -0.057] (-8.0 %) | -0.113 [-0.195, -0.031] | -0.138 [-0.266, -0.010] | -0.174 [-0.383, +0.035] | -0.159 [-0.336, +0.018] | -0.30 [-0.93, +0.33] | +3.4 [-3.3, +10.1] |
| pan (38.8) | -0.105 [-0.156, -0.055] (-6.5 %) | -0.098 [-0.189, -0.007] | -0.116 [-0.250, +0.018] | -0.124 [-0.328, +0.080] | -0.113 [-0.290, +0.063] | -0.05 [-0.55, +0.45] | +0.4 [-4.1, +4.9] |
| rest_d (61) | -0.155 [-0.216, -0.093] (-6.0 %) | -0.120 [-0.215, -0.025] | -0.117 [-0.258, +0.024] | -0.127 [-0.313, +0.060] | -0.116 [-0.301, +0.069] | -0.09 [-0.48, +0.31] | +0.5 [-1.9, +2.9] |
| pan_d (61.6) | -0.172 [-0.236, -0.107] (-6.7 %) | -0.151 [-0.255, -0.047] | -0.177 [-0.323, -0.031] | -0.199 [-0.389, -0.010] | -0.184 [-0.364, -0.003] | -0.20 [-0.56, +0.16] | +1.2 [-0.9, +3.3] |

(base: d_world 1.30 / 1.63 / 2.56 / 2.55 ms, units stage 3.06 / 4.03 / 6.48 / 6.46 ms.)

Reading: **the cut takes 6-8 % off the skeleton sampling (0.10-0.17 ms a drawn frame, about 0.4 us of the 6.5-7.6 us
a sample), every window's interval below zero** `[L]`; the whole of it reaches the job and the units stage (-0.11 to
-0.18 ms, the same size as the sampling's change, the interval below zero at pan_d and touching zero in the others).
**The frame rate does not move measurably** (+0.4 to +3.1 %, every interval across zero; oldpc's launch-to-launch sd of
1-6 fps is larger than a 0.15 ms change). Why it moved: eval_curve no longer writes the n + k + 1 knot values (and, above
264, allocates) on every one of the three curve evaluations per bone per sample; what is left of a sample is the de
Boor arithmetic, the compose and the world product. Grade: A by PERFORMANCE.md's count (one machine, one interleaved
order, 6 per arm, quiet and alone), with the two sittings noted; it is a small, real saving, not a frame-rate change.

## Sources

0867's jobs `F:/c5-64bit-work/0867/laptop*` (not in git); this ticket's jobs `F:/c5-64bit-work/0909/setA`, `setB`, `ab`
(set aside: `setB-rtss`, `ab-rtss`; not in git); `research/08-performance/frame-rate-triage.md` 5, 8;
`research/05-graphics-composition/pan-coherence.md` 5.12b, 5.16, 5.20; `unit-server-scene.md` 20; the frame-jobs rules
`server/src/render/srv_frame_jobs.h` (R1-R9).

## 9. Testbed trap met: a cancelled job0909 leaves the product laid

A testbed cancel kills job0909.py without its restore. 2026-11-29 13:34 the MC cancelled 20261129-132828-ead3 in its
product arm (to let 0895 run): tb1-55 kept the beta laid (VP64, vpproxy.ini, the x86 DLL), VP 5.5's DLL set and the
swapped server.exe; the next job stopped at its provision verify (exit 7, nothing run). Repair `[L]`: one functional
job, `perf/evidence/0909/fix0909.py --instance tb1-55 --from-job <the cancelled job>` with the installer shipped
(runbook 4.36): the kept server.exe back, the installer's remove, the DLL back by SHA-256 from the job's work folder, the
standard backup restored, provision verify 0 (job 20261129-134013-5e1a, about 1 min).

**Second trap `[L, 2026-11-29 16:18]`: a CMake build folder belongs to the worktree that configured it.** The resumed
sweep (`allb0909.sh` with the predecessor's `B=F:/c5-64bit-work/0909/builders`, now run from another worktree) stopped
at once: `CMake Error: The source ".../agent-.../render/CMakeLists.txt" does not match the source
"C:/c5-64bit-work/0909/wt/render/CMakeLists.txt" used to generate cache` (server, models and render tests), and the
step `test_anim` "passed" by running the stale binary left in that folder. A take-over of a ticket gives `allb0909.sh` a
new `B=` (here `builders-a`), a full build; an exit 0 of a step that only runs a binary means nothing when the build
step before it failed.
