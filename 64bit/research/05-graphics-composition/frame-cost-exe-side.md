# The EXE's side of a lockstep frame: head, E, wait, tail (ticket 0715, M1 of epic 0686)

Ticket 0715 (impl-0715, account B, started 2026-11-23 20:22 EST) answers the Architect's M1
(`research/07-architecture-decisions/architect-2026-11-23-frame-overlap.md` section 5): under exact lockstep (D242) a
product frame is **head + max(E, S) + tail**, and on the quiet workstation about 4.5 ms of the 7.6 ms gap to stock was
on the EXE's side, never split. This file splits it. Marks: `[C]` read in the code, `[L]` measured live, `[I]` inferred.

**Result (2026-11-23, workstation, one launch per arm: an indication) [L for the timed rows]:** against a stock-like
EXE frame measured with the same probe (6.96 ms), the product's EXE side is 9.18 ms (+2.22: E +1.30, head +0.62, tail
+0.30), plus the lockstep wait 2.56 ms. E does not depend on the server (S +7 ms leaves E unchanged). Named: the model
capture's Unmap copy on the main thread **1.82 ms** (an uncached read of dynamic vertex buffers, 170-250 MB/s on the
RTX 4080; ticket 0719), Place 0.29 ms, the Present hook's taps and publication 0.48 ms, the insertion's own work in
the tail 0.30 ms; the product's own savings in the EXE (about -0.8 ms) are a remainder. Section 3 has the table.

**Current figures on beta 4 and EXE 26577625 (M2, ticket 0754, 2026-11-25, section 6; 3 launches an arm):**
- Workstation, moving: the gap of +2.98 ms is the wait 2.05 + the EXE side +0.83.
- Workstation, at rest: +2.54 = wait 1.03 + EXE side +1.48.
- Laptop at rest: the whole gap is the wait. The EXE side is 0.65-1.46 ms below stock's frame.
- E's launch spread is a machine-wide speed state: stock's own frame spreads 0.87 ms.

The M1 figures above are kept as measured on EXE 4390913 before 0719.

**0757 (2026-11-25, section 7, design):** after 0719 most of the copy is the uncached tail read of the pages a map did
not write: 0.42 of 0.77 ms per present, and 0.68 ms at rest, at 129 MB/s. Streaming loads (`VMOVNTDQA` / `MOVNTDQA`)
read the same memory 5-30x faster with the same bytes (bench). Route A, that read done in place, is recommended to the
MC.

**0758 (2026-11-25, section 8): route A built.** Same bytes offline, in the stand-in and live (1.92 GB of tail compared on
the laptop, 0 differences). Laptop grade A, at rest: copy at Unmap 2.18 -> 0.64 ms per present, E -1.23 ms, interval
unchanged (server-bound). The workstation series is owed.

**0878 (2026-11-28, section 9): the direct maps' read.** Fork #13's AMD report: about 4,050 direct maps a present read
with memcpy from write-combined memory, 12-14 ms. Now a direct map on memory `VirtualQuery` flags write-combined or
uncached is read with streaming loads (same bytes: 2.16 GB compared live, 0 differences); cached memory keeps memcpy.
NVIDIA not worse (oldpc grade A: copy -0.002 [-0.017, +0.012] ms); write-combined direct maps on the laptop: copy -1.23 ms
a present. AMD not measured.

**0876 step 1 (2026-11-29, section 12): the model publication runs on a worker thread** (`model_publish_async=1`, the
default; a diagnostic key). oldpc grade A, huge at rest: head -0.380 [+-0.013] ms (hook + Present 0.539 -> 0.158); the
interval -0.10 [+-0.12] ms only, because that layout is server-bound at rest (the wait grows by 0.30). The tail's
placement work is now timed: 0.24 ms a present, the target of step 2 (12.5).

Definitions (per Present N of the target swap chain, all QPC on one clock; `shell/evidence/0715/split0715.py`) `[C:
shell/composite/shell_composite.cpp at e7dc4b12c]`:

| Stretch | = | What runs in it |
|---|---|---|
| head | `pub(N) - present(N-1)` | the previous Present hook's work (`OnPresent`: the farm guard, the probe row, twelve taps, the unit/model filter's latch and the model publication, 4595-4732), the real `Present` call, the message pump, up to `UpdateViews` |
| E | `ins(N) - pub(N)` | the EXE's own frame from the camera's publish (`LkPublishAtUv`, at `UpdateViews`) to the insertion after the scene-clear list (`CompositeSource` stamps `ins` first, before any wait, 3470-3475) |
| wait | `wait1 - wait0` | the lockstep wait for the server's frame (0 when the frame was ready; `wait0 - ins` is 0.01 ms p50) |
| tail | `present(N) - max(ins, wait1)` | the composite's take and draw of the server frame, the EXE's 3D lists and interface list, up to the Present hook's entry (`present_qpc` is taken at `OnPresent`'s start, 4600, before the taps: the taps are in the next frame's head) |

`interval = head + E + (wait0 - ins) + wait + tail` exactly; the script checks it (the means add to the interval's mean
to 0.01 ms).

## 1. Step 1: the quiet pair's product run, read again (no build, no game) [L: the run's files; I: marked]

Inputs: lead-0673's quiet pair (`pan-coherence.md` 5.15 on lead-0673's branch at `d60ba2d9a`): the workstation in a held
quiet hour, EXE 4390913, huge save C5H-VP8P-HUGE_0350 (turn 350), uncapped (`launch --timing`), hidden, product build
`acc-0691b` (exact lockstep, ring hand-over, the reporter's `[Renderer]` set: ServerRenderer, Units, Cities, Landmarks,
FarmFields, Combat = 1), drive `drive0691.py` 3 repeats (key and drag pans), 2026-11-23 19:50-19:54 EST. Files:
`C:/c5-64bit-work/0673/quietpair/product-shell_composite.lockstep.csv`, `product-shell_composite.log`,
`marks-product.tsv` (the analysis window = first mark - 2 s .. last mark + 1 s: 5,584 presents, every one `exact`).
Command and full output: `shell/evidence/0715/README.md`, `shell/evidence/0715/step1.txt`. **One launch: an indication,
not a grade-A figure.**

### 1.1 The stretches per present (ms)

| Moving camera (1,748 presents) | p50 | p90 | p99 | mean |
|---|---|---|---|---|
| head | 1.82 | 2.63 | 4.29 | 1.94 |
| **E** | **8.37** | 14.06 | 18.20 | **8.96** |
| wait, all presents (0 when ready) | 1.79 | 5.96 | 9.40 | 2.36 |
| wait, the 63.1 % that waited | 3.13 | 6.55 | 9.98 | 3.74 |
| tail | 0.46 | 0.73 | 1.00 | 0.49 |
| present interval | 13.45 | 17.45 | 22.28 | 13.75 |
| S (server publish -> ready, same frame) | 10.40 | 13.07 | 16.88 | 10.23 |

| Still camera (3,836 presents) | p50 | p90 | p99 | mean |
|---|---|---|---|---|
| head | 1.71 | 2.41 | 3.88 | 1.78 |
| E | 8.11 | 10.45 | 14.82 | 8.07 |
| wait, all presents | 1.84 | 5.40 | 7.93 | 2.31 |
| tail | 0.45 | 0.69 | 0.92 | 0.47 |
| present interval | 12.62 | 15.29 | 19.40 | 12.65 |
| S | 10.19 | 12.50 | 14.92 | 9.91 |

Over the whole window (5,584 presents) the means are **head 1.83 + E 8.35 + wait 2.34 + tail 0.48 = 13.00 ms**, against
stock's whole frame of **5.85 ms** (the game's own per-frame Lua hook, same drive, `pan-coherence.md` 5.15; the
product's hook gave 13.01, the CSV 13.00). So the gap is 7.15 ms at the mean: **2.34 ms the wait, 4.81 ms the EXE's
side** (head + E + tail = 10.66 against 5.85) `[L for both sums, one launch each]`.

Correction of the note's reading (section 1 of the Architect's note, `[I]` there): the 3.13 ms "composite wait" of
5.15 is the median over the frames that waited (63 % moving); over all presents the wait's median is 1.79 ms and its
mean 2.36 ms. The head + tail remainder the note estimated at "about 2 ms" is 2.3-2.4 ms (head 1.8-1.9, tail 0.5).

### 1.2 E does not move with S `[L]`

Within the run, frame by frame, E and S of the same frame are uncorrelated: Pearson r = -0.007 moving, 0.151 still
(Spearman -0.007 / 0.140); E against the S of the frame before: 0.044 / 0.082. E by quartile of S, moving: S p50 7.28 /
9.22 / 11.10 / 12.77 ms -> E p50 8.44 / 8.35 / 8.14 / 8.47 ms. So the server's longer passes do not lengthen the
EXE's work through cores, memory or GPU at this load; contention, the Architect's third suspect, is not visible at
the frame level `[L]`. (E is longer in frames that did not wait, 10.68 against 7.28 ms p50 moving: that is the
selection, not a cause: a long E leaves the server time to finish.) Step 3's arms with the server idle and slowed
test the same thing by intervention.

### 1.3 The model capture, per present, from the `modelfilter 1s:` lines `[L: the counters; I: what they mean for E]`

The composite's per-second counters divided by the CSV's presents in the same second (74 seconds in the window; the
log clock anchored to QPC by 157 `qpc_now` lines, residual at most 1.2 ms). They are thread time summed over the
threads that ran them, not wall time (`unit_filter.cpp` 1082-1100 for the copy).

| Per present | moving | still |
|---|---|---|
| draws tapped (cities + landmarks + kept) | 369 | 373 |
| copy at `Unmap` (ms / KB) | **2.58 / 464** | **3.10 / 524** |
| draw path on the recording threads (ms) | 1.13 | 1.17 |
| publication at Present (ms; in the head) | 0.41 | 0.43 |
| sum (ms) | **4.12** | **4.70** |
| unit filter: draws seen by the hooks / dropped | 1,833 / 62 | 2,005 / 72 |

- **The copy reads at 170-180 MB/s here, against 540 MB/s on oldpc** (`city-renderer.md` 12.8: 596 KB in 1.10 ms,
  camera 1, idle). The workstation is the faster machine. The copy is a `memcpy` out of the pointer `Map` returned for
  a dynamic buffer; a read at this rate is the rate of uncached (write-combined) memory `[I]`. That the RTX 4080's
  driver hands the EXE write-combined or device-local memory for these buffers, where oldpc's RTX 2080 does not or
  less so, is a hypothesis, not checked `[I]`. It is the Architect's first idea for after M1 (the `Map` hook hands the
  EXE ordinary memory and the `Unmap` hook copies it forward once).
- **The capture grows with E across the seconds** `[L, I]`: bucketed by tapped draws per present (14 seconds each),
  269 / 284 / 321 / 376 / 496 / 845 tapped -> copy + draw 3.48 / 3.50 / 3.70 / 3.85 / 4.35 / 7.47 ms -> E mean 7.96 /
  8.11 / 8.51 / 8.32 / 8.88 / 8.49 ms. From the first to the fifth bucket the capture adds 0.87 ms and E 0.92 ms,
  consistent with the capture on E's critical path about one to one; the views with more draws are also more work
  for the EXE itself, so this is not a split `[I]`. Per-second Pearson r(E, copy + draw) = 0.13 over 74 seconds.
- The composite's own `comp_mean` (the `stats` line, the insertion from its entry to its end) is 2.48 ms per frame:
  2.34 of it the wait, so the take and the draw are about 0.13 ms `[I: difference of means]`, in the tail.

### 1.4 First reading of the 4.81 ms `[I]` (SUPERSEDED 2026-11-23 23:1x by section 3)

*Corrected by the arms (2.1, 3): the copy runs mostly on the immediate context, i.e. the EXE's main thread (1.69-1.96 of
1.97-2.25 ms), not "on the recording threads"; the draw path stays on the workers; and stock's whole frame is not the
right reference: a stock-like frame with the same probe is 6.96 ms of EXE side, and the product's excess over it is
+2.22 ms, named in section 3. The step-1 reading below is kept as it was written.*

| Part of the EXE side's excess over stock | ms per present | Mark |
|---|---|---|
| the model capture's copy at `Unmap`, on the recording threads (E, if on the critical path) | 2.6-3.1 | L counter, I placement |
| the model capture's draw path, recording threads (E, same caveat) | 1.1-1.2 | L counter, I placement |
| the model publication in the Present hook (head) | 0.41 | L counter |
| the composite's take and draw (tail) | about 0.13 | I |
| sum of the timed composite parts | 4.3-4.8 | |
| still unexplained: the other eleven taps, the farm guard and the Present call (head), `Place`'s untimed constant scan (E and tail), the unit filter's 1,833 hooked draws, the proxy's round trips | the rest | open |

If the timed capture lies wholly on E's critical path, it alone names 4.1-4.7 ms of the 4.81 ms, more than two
thirds. That is the open question for step 2: stock's own head, E and tail on the same drive were never measured (9039
measured D33, not stock; its city view gave UpdateViews -> scene clear 3.0-3.4 ms and previous Present -> UpdateViews
0.36-0.42 ms), so the step-1 table compares the product's stretches with stock's whole frame only.

### 1.5 The laptop arm: 0691's acceptance run read the same way `[L: the run's files; I: marked]`

lead-0673's laptop run `20261123-112740-fd80` (`pan-coherence.md` 5.9: build `acc-0691b`, TB-HUGE_0350 t350, the
reporter's `[Renderer]` set, **the 30 fps cap with vsync**, the same key and drag pans plus the wide hold), files
`F:/c5-64bit-work/0673/cap/acc0691b-20261123-112740-fd80/out/` and `marks.tsv`; output `shell/evidence/0715/step1-laptop.txt`.
11,127 presents in the window.

| Laptop, means (ms) | head | E | wait | tail | interval | S |
|---|---|---|---|---|---|---|
| moving (1,724) | 6.12 | 15.47 (p50 14.24) | 6.48 | 5.94 | 34.03 | 20.58 |
| still (9,403) | 3.93 | 13.41 (p50 11.67) | 4.81 | 11.25 | 33.43 | 17.09 |

- **Under the cap the stretches are not the EXE's work alone**: the tail (p50 11-12 ms still) and part of the head hold
  the cap's and vsync's waits, so only E and S are comparable with the workstation `[I: where the cap sleeps was not read]`.
- **On the laptop E does move with S**: Pearson r(E, S) 0.43 moving, 0.58 still (Spearman 0.54 / 0.71); by quartile
  of S (moving) 11.6 / 18.4 / 22.4 / 28.2 ms -> E p50 8.1 / 11.2 / 14.8 / 18.3 ms. Two readings, not separated: contention
  for the laptop's cores, memory or GPU with the server's pass (the Architect's third suspect), or views that cost both
  sides alike `[I]`. On the workstation r is about 0 (1.2). Step 3's slow and light arms test it on the workstation only.
- The model capture per present: copy 2.10 / 2.47 ms for 463 / 653 KB (moving / still: 220-260 MB/s), draw 1.14-1.19
  ms, publication 0.63-0.67 ms (in the head); across seconds E follows the capture (r 0.64, 366 s; the bucket of 753
  tapped draws a present has copy + draw 6.8 ms and E 17.8 ms, the others 2.4-3.0 ms and 11.3-14.0 ms) `[L counters, I
  causation]`. The log clock's anchors fit QPC only to 149 ms on this run (laptop log), so the per-second matching is
  approximate.

### 1.6 Why the copy is slow: reading back mapped dynamic vertex buffers (bench `mapread`, 2026-11-23 21:02-21:04) `[L: bench; I: that the EXE's buffers are of this kind]`

`shell/evidence/0715/mapread/mapread.cpp` (x86, VS 2022, `build.cmd`; output outside git): a D3D11 device on the
default adapter, a `D3D11_USAGE_DYNAMIC` buffer with `CPU_ACCESS_WRITE`, each of 300 rounds `Map(WRITE_DISCARD)`,
write the buffer, then `memcpy` it out (what the composite's `OnUnmap` does), `Unmap`; median MB/s. Workstation through
`quietlock.py run` (not quiet: other teams' builds running; a bandwidth figure, little moved by CPU load `[I]`);
oldpc by testbed job `20261123-210337-0eb3` (quiet, alone, headed). Outputs `shell/evidence/0715/mapread/*.txt`.

| Read out of the mapped pointer (MB/s) | workstation, RTX 4080 | oldpc, RTX 2080 |
|---|---|---|
| heap -> heap (control, 256 KB) | 18,461 | 40,960 |
| constant buffer 4 KB / 64 KB, immediate or deferred | 13,653-17,712 | 36,409-40,960 |
| **vertex buffer 256 KB, immediate / deferred** | **249 / 238** | **501 / 501** |
| vertex buffer 4 MB, immediate | 118 | 485 |
| (write into the mapped vertex buffer, 256 KB) | 3,158 / 1,720 | 478 / 483 |

- **The driver gives dynamic constant buffers cached memory and dynamic vertex buffers uncached (write-combined or
  device) memory**; both drivers report driver command lists. Reading a vertex buffer back runs at 118-249 MB/s on the
  workstation and about 500 MB/s on oldpc `[L]`.
- These rates are the live copy's own: the workstation's live `copy_ms` reads 170-180 MB/s (1.3), oldpc's 540 MB/s
  (`city-renderer.md` 12.8: 596 KB in 1.10 ms). So the tapped buffers the copy reads are, by their rate, of the vertex
  (instance) kind and the copy's time is the uncached read, not the amount of data `[I: rate match; which buffers the
  interest table holds was not listed]`. The faster card is the slower reader: 0.98 ms on oldpc, about 2 ms on the
  workstation for 480 KB.
- Consequence for the Architect's first idea `[I]`: if the `Map` hook handed the EXE ordinary (cached) memory and the
  `Unmap` hook wrote it forward to the driver's pointer once, the read would cost about 0.03 ms instead of 2.6-3.1 ms
  per present on the workstation, at the price of one more write of the same bytes (480 KB at 1.7-3.2 GB/s: about 0.15-
  0.3 ms) and the EXE writing cached memory instead of write-combined. A fix ticket, not this one.

## 2. Steps 2-3: the arms of the quiet hour

Plan written before the run (kept as written). Run 2026-11-23 22:01-22:59 EST in the quiet hour MC-B granted (B QUIET
21:58, #12316; D247 moved it to 22:00). Commands:
`shell/evidence/0715/README.md`. Build of this branch at `70fe07d3d` with `shell/evidence/0715/m1-diag.diff` applied
(diagnostic timers and test switches only, never merged). One launch per arm on c5h-a (product) and c5h-b (stock), the
quiet pair's save, drive and hook. Arms and what each answers:

| Arm | Change from `base` | Answers |
|---|---|---|
| base | the reporter's set, `lockstep_csv=1`, `lockstep_probe=1` | the product's head / E / wait / tail again, now split by the probe (ret -> UV, UV -> first record, -> first execute, -> scene clear, scene clear -> Present, the hook against the call) and with Place's time |
| stockp | stock `config.ini`, every model key 0, composite `mode=passthrough camera=0`, all taps and the unit/model hooks off, the Terrain bit kept (`crashlogs\m1_keep_terrain`) | **stock's own stretches** with the same probe; its frame time checked against `stock` |
| stock | the stock instance | the reference frame time (5.15 repeated) |
| nolandmarks, nocities | one model key 0 | the capture's share of E by its two families (the EXE draws them itself again) |
| nounits, nofarm, nocombat | one key 0 | the unit filter's and the other keys' share |
| slow / spin | server pass + 6 ms (sleep / spin) | does E move when S grows (wait, or contention) |
| light | server forest, water, shadow, decals off | does E move when S shrinks |

Expected `[I]`: stockp's UV -> scene clear about 4-5 ms (stock's frame 5.85 minus a 0.4 ms head and a short tail);
base minus nolandmarks minus nocities near the capture's 4 ms if it lies on E's critical path; slow raising the wait
by about 6 ms and E by nothing (the workstation's r of 1.2).

### 2.1 Results `[L, workstation, 2026-11-23 22:01-22:59 EST; one launch per arm, base twice]`

Inputs: EXE 4390913, C5H-VP8P-HUGE_0350 t350, uncapped, hidden, drive0691 3 repeats; product c5h-a (server.exe
`1e0887eeb55f2376`, proxy `1245b1dfb284017b`, composite `0b8cb1b6d2cd3cfb`, x64 DLL of pin 1b87dd185), stock c5h-b.
**Machine:** the quiet hour held every account-B job, but one `CivilizationV_DX11.exe` of the owner's own logon (pid
44488, not ours, untouched) ran through the whole hour (MC-B #12316); stock ran at 128.5 fps here against 171.0 in 5.15,
so the hour was not as quiet as 5.15's. Output `shell/evidence/0715/arms-an.txt` / `arms-an.json` (`an0715.py`).
Spread between the two identical `base` launches (first and last arm): E mean 7.36 / 6.73 ms, interval 11.99 / 11.49
ms: **single-arm differences under about 0.7 ms are not resolved by this series** `[L]`.

| Arm | hook frame mean (ms) / fps | head | E | wait | tail | interval | S |
|---|---|---|---|---|---|---|---|
| 1 base | 12.00 / 83.3 | 1.68 | 7.36 | 2.45 | 0.49 | 11.99 | 9.29 |
| 2 stockp (stock-like, probe) | 6.95 / 143.9 | (probe below) | | | | | |
| 3 stock | 7.78 / 128.5 | | | | | | |
| 4 slow (server pass +6 ms sleep) | 19.24 / 52.0 | 1.70 | 7.34 | 9.61 | 0.55 | 19.22 | 16.91 |
| 5 light (server forest, water, shadow, decals off) | 14.64 / 68.3 | 2.66 | 9.42 | 2.05 | 0.51 | 14.65 | 10.20 |
| 6 nounits | 10.06 / 99.4 | 1.70 | 7.79 | 0.14 | 0.42 | 10.05 | 5.27 |
| 7 nocities | 15.43 / 64.8 | 2.08 | 10.70 | 2.05 | 0.46 | 15.30 | 11.10 |
| 8 nolandmarks | 12.15 / 82.3 | 1.75 | 7.66 | 2.38 | 0.39 | 12.19 | 9.37 |
| 9 nofarm | 13.26 / 75.4 | 2.08 | 8.77 | 1.90 | 0.51 | 13.27 | 9.68 |
| 10 nocombat | 11.31 / 88.4 | 1.72 | 7.25 | 2.01 | 0.42 | 11.41 | 8.57 |
| 11 spin (server pass +6 ms spin, one core) | 17.75 / 56.3 | 1.52 | 6.54 | 9.24 | 0.47 | 17.79 | 15.75 |
| 12 base (repeat) | 11.46 / 87.2 | 1.63 | 6.73 | 2.66 | 0.46 | 11.49 | 9.00 |

The probe (lockstep-probe.md 1.2), means, ms: `ret->uv` = previous Present returned -> UpdateViews; `uv->rec` -> the
first deferred record; `uv->exec` -> the first ExecuteCommandList; `uv->sc` = UpdateViews -> scene-clear list executed
(**E** in the product); `sc->pres` -> the Present hook's entry (the product's wait and tail); `pres->ret` = the Present
hook and call.

| Arm | ret->uv | uv->rec | uv->exec | uv->sc (E) | sc->pres | pres->ret | Present hook / call (`m1diag`) |
|---|---|---|---|---|---|---|---|
| base (1 / 12) | 1.02 / 0.93 | 5.99 / 5.42 | 7.17 / 6.54 | **7.36 / 6.73** | 2.96 / 3.13 | 0.65 / 0.69 | 0.53 + 0.13 / 0.50 + 0.19 |
| **stockp** | **0.87** | **4.86** | **5.58** | **5.75** | **0.18** | **0.16** | **0.03 + 0.13** |

The composite's counters per present, ms (`modelfilter 1s:` with the diagnostic timers):

| Arm | Unmap copy (all / on the immediate context) | KB | draw path | publication (head) | OnExecuteList (Place) | tapped draws |
|---|---|---|---|---|---|---|
| base 1 / 12 | **2.25 / 1.96** ; **1.97 / 1.69** | 471 / 472 | 1.16 / 1.14 | 0.43 / 0.42 | 0.29 / 0.28 | 412 / 425 |
| nolandmarks | 2.24 / 1.93 | 454 | 0.84 | 0.24 | 0.16 | 119 |
| nocities | 3.00 / 3.00 | 236 | 0.87 | 0.36 | 0.25 | 258 |
| slow / spin | 2.02 / 1.74 ; 1.79 / 1.52 | 466 / 465 | 0.99 / 0.87 | 0.36 / 0.33 | 0.28 / 0.24 | 343 / 325 |

What the arms say:
- **E does not depend on the server** `[L]`: with the server's pass 6-7 ms longer (slow: S 16.9, spin: S 15.8 with one
  core spinning) E stays 7.34 / 6.54 ms, inside the two base launches (7.36 / 6.73); only the wait grows (9.6 / 9.2 ms).
  With the units off (S 5.3 ms, below E) the wait falls to 0.14 ms and the interval to 10.05 ms. On the workstation
  the frame is head + max(E, S) + tail with E fixed: the Architect's model, confirmed by intervention.
- **The Unmap copy runs mostly on the main thread** `[L]`: 1.69-1.96 of its 1.97-2.25 ms per present is on the immediate
  context (the EXE maps the instance buffers on its own thread), so it lies in the main thread's frame, not on the
  recording workers. The copy's KB do not follow the tapped draws: without the landmarks 119 draws remain and still
  454 KB are copied in 2.24 ms (the instance buffers are the cities' and the shared ones) `[L; I for the reason]`.
- **The arms that turn a model key off make the EXE draw that family itself**, so their E is not "the capture's
  share": nocities E 10.70 ms (the EXE draws its cities again), nofarm 8.77; nolandmarks and nocombat stay inside the
  base spread. Read as one launch each with the owner's game beside them `[L numbers; I reading]`.
- **light did not lighten the server** (S 10.20) and E rose to 9.42 ms: not explained; one launch, not used `[L]`.
- **stockp stands in for stock**: its frame (6.95 ms) is shorter than the stock instance's in the same hour (7.78 ms):
  the stock-like arm runs the DLL in the server, stock runs the 32-bit DLL on the EXE's threads `[I for the reason]`.
  So stockp's stretches are a stock-like EXE frame with the DLL's per-frame work out of the EXE, not stock's exactly.

## 3. Step 4: the table (E minus stock's same stretch, and head and tail) `[L rows; I where marked]`

Reference for "stock's same stretch": the stockp arm's probe (section 2.1), the only stock-like EXE frame with
UpdateViews, the scene clear and the Present timed. Product: the mean of the two base launches.

| Stretch | product (base, mean of 2) | stock-like (stockp) | excess |
|---|---|---|---|
| head (ret -> UV + the Present hook and call) | 0.98 + 0.67 = 1.65 | 0.87 + 0.16 = 1.03 | **+0.62** |
| E (UV -> scene clear executed) | 7.05 | 5.75 | **+1.30** |
| tail (scene clear -> Present, without the wait) | 0.48 | 0.18 | **+0.30** |
| EXE side | 9.18 | 6.96 | **+2.22** |
| wait (all presents) | 2.56 | - | +2.56 |

| Named cause, per present | ms | Where | Mark | Share of its stretch's excess |
|---|---|---|---|---|
| Unmap copy of the tapped instance buffers on the main thread (uncached read, 1.6) | **1.82** (1.96 / 1.69) | E | L timer; I that all of it falls between UV and the scene clear | 140 % of E's +1.30 |
| OnExecuteList (Place: the tap's constants scanned per list) | 0.29 | E (lists before the scene clear) and tail | L timer | 22 % |
| what the product takes out of the EXE's frame (terrain, water waves, decals, forest, fog: the patch's `[DisableSystems]` and the view mask; the dropped model and unit draws) | about -0.8 or more | E | I: remainder (E excess minus the two timed rows) | - |
| **E named** | 2.11 timed against +1.30 | | | **> 100 % (with an unmeasured saving)** |
| the Present hook's own work (twelve taps, the unit/model latch, the model publication 0.42) | **0.48** (0.53 - 0.03 / 0.50 - 0.03) | head | L timer | 77 % of head's +0.62 |
| ret -> UpdateViews (0.98 against 0.87) | +0.11 | head | L probe | 17 % |
| the composite's take and draw at the insertion, Place on the 3D lists | +0.30 | tail | I: the stretch itself | 100 % of tail's +0.30 (unsplit) |
| the model draw path on the recording threads | 1.15 thread time | in parallel with the main thread; E only if the recording waits on it | L timer, I placement | not counted |
| the proxy's round trips | at most 0.27 (turn-350 proxy table over the whole run, the load included) | E | I: upper bound | not counted |

**Result: the EXE side's +2.22 ms over the stock-like frame is named to more than two thirds** `[L for the timed rows]`:
the main-thread copy alone (1.82 ms) exceeds E's +1.30 ms, so E also holds savings of at least 0.8 ms from what the
product switches off in the EXE `[I]`; the Present hook's taps and the model publication give 0.48 of the head's +0.62;
the tail's +0.30 is the insertion's own work. The largest single item is the uncached copy: ticket 0719's before is
**1.97-2.25 ms per present (1.69-1.96 on the main thread), 471 KB**, on this build and machine.

Against the quiet pair (5.15): there the product's EXE side was 10.66 ms against stock's whole frame of 5.85 (+4.81). In
this hour the product's EXE side is 9.18 ms and the stock-like frame 6.96 ms. The two differ because the build is newer
(base 12.0 / 11.5 ms against 13.0) and stock's whole frame also holds the 32-bit DLL's work, which the stock-like
arm's server takes off the EXE; the quiet pair's +4.81 therefore over-states the EXE side's excess by stock's DLL work
`[I: stock 7.78 against stockp 6.95 in the same hour]`.

## 4. Not verified

- One launch per arm (base twice: 0.6 ms apart in E); the owner's own game ran beside the hour; grade A needs
  interleaved runs on a quiet machine (PERFORMANCE.md). The direction of each named row rests on its own timer, not
  on arm differences.
- That the immediate-context copy falls between UpdateViews and the scene clear rather than in the head is inferred
  (the head's other parts are timed and small).
- The saving the product makes in the EXE (about -0.8 ms) is a remainder, not measured; the D33 arms of 3207 (stock
  5.38 against D33 + terrain 4.32 ms) are the closest measurement.
- stockp is stock-like, not stock: the DLL runs in the server; its frame is 0.8 ms shorter than stock's in the same hour.
- The light arm's rise and the nocities / nofarm arms' E are not explained beyond one launch each.
- The laptop: only 0691's capped run (1.5); no uncapped laptop arm.

## 5. Ticket 0719: the cached map (the copy reads cached memory) (impl-0719, account B, 2026-11-23/24)

The fix for section 1.6 and section 3's largest row (the Architect's idea 1). Branch `task-0719-cached-map`; evidence and
commands `shell/evidence/0719/README.md`.

### 5.1 What changed `[C: shell/composite/unit_filter.cpp at ff9c8413d]`

The composite's own `Map`/`Unmap` hooks (import-slot hooks, a data path; D228 confirmed by the MC, #12293). With the
optional key `model_map_cache=1` (the default; `[composite]` of `shell_composite.ini` or `VPSHELL_MODEL_MAP_CACHE`, not
in the shipped ini):

- A `Map(WRITE_DISCARD)` of a buffer the copy wants (the interest table: 1.3) that is `D3D11_USAGE_DYNAMIC` and not a
  constant buffer hands the EXE a staging of ordinary memory instead of the driver's pointer: one per (buffer, context),
  `VirtualAlloc(MEM_WRITE_WATCH)`, 64 KB granular, every page touched once and the watch reset at allocation; all
  stagings together at most 64 MB (past it: the direct path, `stage_fail`). Live huge 350: 1.1-1.2 MB of stagings.
- Its `Unmap`, before the real one: (1) forwards to the driver's pointer every page the EXE wrote since the `Map`
  (`GetWriteWatch` with `WRITE_WATCH_FLAG_RESET`), whole 4 KB pages clipped to `ByteWidth`. **What is forwarded:** the
  pages the EXE wrote in this map, whole; a forwarded page's bytes the EXE did not write carry the staging's older bytes
  (after `WRITE_DISCARD` they are undefined in stock too); pages the EXE did not write are not touched, so the driver's
  memory there is what stock has. (2) The copy reads `[0, want)` from the staging (cached), **except the pages the map
  did not write below the draws' high-water mark `need`, which it reads from the driver's memory as before** (`tail_kb`;
  5.3 says why). (3) The record path is unchanged.
- Every other map is the direct path, unchanged: `WRITE_NO_OVERWRITE` and `WRITE` maps (the EXE writes the driver's
  memory itself, so no staging byte is ever written over data the GPU may be using), read maps (never hooked), constant
  buffers (the driver gives them cached memory: 1.6), a full open-map table.
- A cached map's `Unmap` forwards even when the model filter went off between the two calls (`g_cachedOpen`).
- `model_map_cache=0`: every map direct (the path before 0719). `model_map_cache=verify` (TEST ONLY): cached, and every
  forwarded page read back from the driver's pointer and compared (`verify_bad`); pages written into a staging between
  two maps counted (`late_pages`); a direct map whose pointer lies in its staging logged; and every read of a copy into
  a record compared with the direct path's copy of the same Unmap (the driver's memory read after the forward: `rec_kb`,
  `rec_diff`, `rec_noold`, the first 24 differences logged with their page and path).
- Counters on the `modelfilter` lines (before ` progs`): `map_cache`, `map_cached`, `map_direct`, `fwd_kb`, `fwd_ms`
  (inside `copy_ms`, which since 0719 is the hook's whole work: forward, copy and tail), `unwritten_kb` (bytes of
  `[0, want)` in pages the map did not write), `tail_kb`, `stage_kb`, `stage_fail`, `ww_fail`, `verify_kb`,
  `verify_bad`, `late_pages`, `rec_kb`, `rec_diff`, `rec_noold`.

### 5.2 Stand-in and bench `[L]`

- `shell/tests/test_model_filter.py` (unit_filter_host `--map-check`: after each frame's command list ran, the instance,
  ids and palette buffers are copied to a staging buffer and compared with what the host wrote): five map patterns
  (whole; split = `WRITE_DISCARD` of the first half then `WRITE_NO_OVERWRITE` of the rest; noover = initial data and only
  `WRITE_NO_OVERWRITE`; pad = 64 KB written past the copy's mark; def = the deferred context's own `WRITE_DISCARD` maps)
  x the three key values, plus the constant-buffer case and the bad key value. **Final code (ff9c8413d), 2026-11-24
  01:1x: plain 101 passed, ASan 101 passed with no ASan report** (`test_model_filter.py` + `test_unit_filter.py`). Before
  (cd7137c8b) one ASan timeout: def with key 0, the old path, the host logged `exit 0` but its process did not end within
  90 s; passed when rerun alone: an exit-time flake under load.
- **Negative result** `[L, stand-in, 2026-11-23 23:2x]`: a never-touched page of a `MEM_WRITE_WATCH` region counts as
  written when it is first touched, **even by a read** (the demand-zero fault): the copy's read of `[0, want)` past a
  partial map made two pages "written outside a map" once (split case, `late_pages=2`). Harmless after `WRITE_DISCARD`;
  removed by touching every page and resetting the watch at allocation.
- Bench `shell/evidence/0719/cachedmap` (x86, a DYNAMIC vertex buffer, `Map(WRITE_DISCARD)`, the EXE's write plus the
  hook's work, medians of 300; workstation RTX 4080, 2026-11-24 00:0x, under `quietlock.py run` without a hold:
  an indication; oldpc RTX 2080: testbed job 20261124-020710-5909, quiet place, disturbed by foreign load of 1.98 cores):
  `GetWriteWatch` on 64 KB with nothing written 5.2 us / 3.1 us. Outputs `shell/evidence/0719/cachedmap/*-run1.txt`. On
  oldpc the forward of 64-128 KB costs about as much as the write it replaces (the write-combined write is the slow part
  there), so the saving is the read alone; on both machines the saving grows with the buffer `[L]`.

| Buffer, written | workstation direct: write + read (ms) | workstation cached: write + watch + forward + read (ms) | oldpc direct | oldpc cached |
|---|---|---|---|---|
| 64 KB, all | 0.032 + 0.515 = 0.547 | 0.027 + 0.020 + 0.031 + 0.004 = 0.082 | 0.292 | 0.185 |
| 128 KB, all | 0.053 + 0.654 = 0.707 | 0.055 + 0.022 + 0.055 + 0.007 = 0.139 | 0.566 | 0.353 |
| 256 KB, all | 0.019 + 1.158 = 1.178 | 0.105 + 0.023 + 0.020 + 0.011 = 0.159 | 0.553 | 0.119 |
| 512 KB, all | 0.064 + 3.264 = 3.328 | 0.298 + 0.043 + 0.050 + 0.045 = 0.437 | 1.130 | 0.240 |
| 512 KB, 1/8 written | 0.009 + 6.385 = 6.395 | 0.042 + 0.048 + 0.005 + 0.126 = 0.221 | 1.124 | 0.059 |

### 5.3 Live: the verify launches on c5h-c `[L, workstation, 2026-11-24, EXE 4390913, C5H-VP8P-HUGE_0350, uncapped, hidden, keys + drags + 30 s wide; shell/evidence/0719/ab0719_ws.sh ARMS=verify]`

- verify2 (00:11, b6a664148's build): 1,046,476 KB forwarded in 13,195 cached maps (4.4 per present), **verify_bad 0**,
  late_pages 0; 3.86 M direct maps (the constant buffers, about 1,330 per present).
- verify3/4 (00:2x-00:37, the record check added): **rec_diff 247 / 465** reads out of about 0.8 GB of record reads.
  Every logged one: one deferred context (slot 8), two buffers in turn, a read of `[175104, 176640)` where the last
  map wrote 43 pages (`[0, 176128)`): **the EXE's draws read up to 512 bytes past what the map wrote**; the GPU reads
  the driver's older bytes there (in stock too: those pages are neither written by the EXE nor forwarded), the
  staging held the context's previous map's bytes `[L]`. Whether those instances are visible in the EXE's picture is
  not known `[I: older floats on both sides, e.g. BEA2F222 against BF74D458]`.
- Fix (ff9c8413d): pages the map did not write below `need` are read from the driver as before. verify5 (00:43):
  **850,312 KB forwarded, verify_bad 0; 870,159 KB of record reads, rec_diff 0**, late_pages 0; tail 166,629 KB against
  1.67 GB copied (about 8 % of the copy's bytes still read uncached; unwritten bytes in `[0, want)` 284,354 KB).

### 5.4 Live: oldpc arm pair `[L, oldpc RTX 2080, 2026-11-24 00:25-00:47, testbed quiet place, TB-HUGE_0350, 30 fps cap with vsync, keys + drag, one launch per arm; jobs 20261124-002519-0889 (key 0) and 20261124-003148-0e88 (key 1)]`

The laptop was down (MC #12394). Composite of 6a2576896 (before the tail read of 5.3; the tail adds about 8 % of the
copy's bytes at oldpc's 560 MB/s, about 0.06 ms `[I]`). Windows = the recordings' spans (frames.csv).

| Per present | key 0 (direct) | key 1 (cached) |
|---|---|---|
| copy at Unmap (ms) / KB | 0.773 / 435 | 0.189 (forward 0.036) / 436 |
| E (UpdateViews -> insertion), mean (ms) | 5.78 | 5.22 |
| interval (ms) | 33.40 (cap) | 33.40 (cap) |
| cached / direct maps | 0 / 821 | 3.05 / 817 |

One launch per arm under the cap: an indication (grade B at best), not a grade-A figure. E fell by 0.56 ms, the copy by
0.58 ms.

### 5.5 The grade-A series on the laptop `[L, laptop, 2026-11-24 12:45-13:51 EST; impl-0719s]`

*(Rewritten 2026-11-24 14:0x by impl-0719s; it was "5.5 The grade-A series: not run (follow-up)": the workstation
series never started, the oldpc series of 02:07-02:16 ended rc 3 at launch on oldpc's commit floor, all 12 jobs. Those
two attempts stand as history below.)*

**Result.** The copy at Unmap falls by 1.04 ms per present (-43 %), confirmed. E does not fall by a detectable amount,
and neither does the frame interval. The 1 ms saved on the EXE's side goes into the composite's wait for the server's
frame (+0.90 ms): on the laptop an exact-lockstep frame is bound by the server, so a faster EXE only waits longer.
**Owed bar:** the copy's ms per present before and after is met at grade A on the laptop. E before and after was
measured, but the improvement is not shown there. The acceptance's quiet-workstation interleaved arm is still not
measured (5.6).

**Set-up.** One interleaved set of 12 launches, ABBA x 3 (`0 1 1 0 0 1 1 0 0 1 1 0`, the key
`VPSHELL_MODEL_MAP_CACHE`), on the laptop's quiet place: each launch is its own `--quiet --headed` capture_job.py
product job (`--cases keys,drag --repeats 1`: 4 key and 4 drag recordings). Save TB-HUGE_0350 t350; the composite's
lockstep set of the job (`lockstep_mode=exact`, `lockstep_csv=1`, `pacing=1`); the reporter's `[Renderer]` set; no
frame cap (interval about 42 ms). Machine: i7-7700HQ, the server on the Quadro P3000 (render.log `using adapter`), the
display on Intel HD 630 (dupcap); which adapter the EXE draws on was not read. Builds of main `0f7465dd2` (0719
included), made by this session: server.exe `bce5160b...`, x64 DLL `b84aa3e9...`, proxy `5728f805...`, composite
`0d3704bd...`; the EXE `ba0c491b...` (the laptop's tb1, build 4390913). The probe `20261124-124354-61b4` passed before
the set. Jobs (in arm order): `20261124-124507-38fb` (cache0-1), `-124558-8d5b` (1-2), `-124636-43f0` (1-3),
`-124717-e2fa` (0-4), `-124759-409f` (0-5), `-124845-49aa` (1-6), `-125017-f633` (1-7), `-125100-bb69` (0-8),
`-125142-e7a5` (0-9), `-125225-f600` (1-10), `-125306-55bf` (1-11), `-125508-62b6` (0-12). All 12 ended rc 0, and none
was refused or retried. Windows: the recordings' spans (frames.csv) -2 s / +1 s, 1,605-1,684 presents per launch.
Counters in every launch: `verify_bad`, `stage_fail`, `ww_fail` and `late_pages` all 0; the cached launches 3.02-3.03
cached maps and about 746 direct maps per present.

**Load.** Every job's quiet proof says `alone=True undisturbed=False`. Foreign load was 0.24-0.52 cores against the
0.1 limit (cache0 mean 0.305, cache1 0.373), and Defender (`MsMpEng.exe`, 29-72 CPU s per job) was the top foreign
process every time. Next came `sshd`/`python` from the submissions and fetches (the first 3 jobs overlapped the
remaining submissions until 12:56), then `audiodg` and `SearchIndexer`. The machine's own CPU averaged 40-50 %, and its
lowest available memory was 2.5-4.0 GB. Defender's CPU was higher in the cache1 launches of blocks 1-2 (70 / 65 s
against 51 / 41 s) and equal in block 3 (33 / 32 s); whether the arm causes it is not known `[I]`. E rises about 11 ms
per foreign core across launches, so the table also gives the arm effect with the foreign load taken out (OLS).

| Per present (ms), launch means | cache0 (n=6) | cache1 (n=6) | cache1 - cache0, Welch 95 % | detectable | load-adjusted arm effect, 95 % | per ABBA block |
|---|---|---|---|---|---|---|
| copy at Unmap (forward included) | 2.444 (sd 0.101) | 1.399 (sd 0.077; forward 0.132) | **-1.044 [-1.162, -0.927]** | 0.23 | -1.074 [-1.196, -0.952] | -1.00 / -1.03 / -1.10 |
| E (UpdateViews -> insertion), mean | 17.397 (sd 0.711) | 17.937 (sd 1.402) | +0.540 [-0.978, +2.058] | 3.04 | -0.230 [-1.024, +0.565] | +1.38 / +1.15 / -0.91 |
| E, p50 | 14.334 | 14.103 | -0.231 [-1.121, +0.658] | 1.78 | | |
| head | 13.714 | 13.353 | -0.361 [-1.197, +0.475] | 1.67 | -0.063 [-0.745, +0.619] | -0.37 / -1.17 / +0.46 |
| composite wait (wait1 - wait0) | 7.637 | 8.533 | **+0.897 [+0.446, +1.347]** | | +0.720 [+0.340, +1.101] | +0.90 / +1.15 / +0.65 |
| tail (present - insertion - wait) | 3.165 | 3.033 | -0.132 [-0.567, +0.304] | | -0.065 [-0.548, +0.419] | |
| interval | 41.912 (sd 0.560) | 42.856 (sd 0.943) | +0.944 [-0.089, +1.976] | 2.07 | +0.363 [+0.002, +0.724] | +1.50 / +1.06 / +0.27 |
| server ready - insertion | 5.639 | 6.154 | **+0.515 [+0.160, +0.870]** | | +0.546 [+0.175, +0.918] | +0.39 / +0.63 / +0.52 |
| server pass (ready - wake) | 17.537 | 18.945 | +1.409 [-0.587, +3.405] | | +0.602 [-0.961, +2.165] | +2.12 / +2.79 / -0.69 |
| server busy per drawn frame (render.log `pass 1s`) | 27.629 | 28.386 | +0.757 [-1.087, +2.601] | | | +1.34 / +1.83 / -0.90 |
| model capture draw / publish | 1.249 / 0.936 | 1.263 / 0.952 | +0.014 / +0.016 (within +-0.11) | | | |
| copied / forwarded KB | 411.3 / 0 | 411.5 / 115.7 | | | | |

**Why the numbers moved.**
- **The copy** `[L]`. In the cached arm, about 3 maps per present (the instance, ids and palette buffers) are read from
  the staging. The rest of `[0, want)` is still read from the driver's memory: about 110 KB of unwritten pages per
  present (`unwritten_kb`, the 5.3 tail read). That is why the copy keeps 1.27 ms of reads plus a forward of 0.13 ms
  for 116 KB, against oldpc's 0.19 ms (5.4, the build before the tail read). On the laptop's mapped memory the leftover
  uncached read is the larger part `[I: the tail's share of copy_ms was not timed separately]`.
- **E and the wait** `[L numbers, I reading]`. In exact lockstep the EXE waits at the insertion for the server's frame
  of its camera. On the laptop that frame is ready later than the EXE's own work. Per launch (split0689),
  ready - publish has a p50 of 19.7-28.3 ms against insertion - publish at 12.6-17.4 ms (all 12 launches, moving and
  still). So a
  shorter Unmap moves the insertion earlier and lengthens the wait by the same amount, and the interval stays bound by
  the server. Block 3 shows it with Defender's load equal in both arms: E -0.91, wait +0.65, interval +0.27. In blocks
  1-2 the cache1 launches carried more foreign load, and the server's pass rose there in every stage (units +0.5-0.7,
  predraw +0.4, draw +0.1-0.2 ms per frame) with E: a machine-wide slowdown, not a composite cost `[I]`. The
  load-adjusted E effect (-0.23, interval [-1.02, +0.57]) does not exclude the full -1.0 ms reaching E, and does not
  show it either.
- **The server ready - insertion +0.5 ms** and the wait +0.7-0.9 ms are significant even after the load adjustment.
  The arm makes the EXE wait longer for the server; that is the lockstep reading above. A cost the arm puts on the
  server is not excluded: srv_cpu +0.05 ms per frame [-0.00, +0.10] `[L]`, and the stage table shows no stage that
  rises in all three blocks.

**On the laptop's product path, the cached map does not make frames faster** at this set's power: interval detectable
about 2 ms, the load-adjusted interval +0.36 [+0.00, +0.72]. Its saving is on the EXE's side and would show where the
EXE, not the server, sets the frame (the workstation, 1.2: E does not move with S there) `[I]`.

Commands (Git Bash, a checkout whose HEAD has `oldpc_series0719.sh` with `HOST`; builds of 1.2/1.5 of the runbook,
`tools/harness/native/build.bat` and `tools/capture/build.cmd` first; a SHIP folder as below):
```
HOST=laptop AFTER_NAME=now BENCH_JOB=0 SHIP=<ship: bin/ (no PDBs), proxy/CvGameCore_Expansion2.dll, composite/shell_composite.dll> OUT=<fetch root> bash shell/evidence/0719/oldpc_series0719.sh   # background; 12 jobs, about 5-6 min each, 67 min in all
python -I -X utf8 shell/evidence/0719/ab0719.py --run cache<a>-<n>=<OUT>/<job>/out/shell_composite.lockstep.csv=<OUT>/<job>/out/shell_composite.log=<OUT>/<job>/out/cap ... --json <f>
python -I -X utf8 shell/evidence/0719/split0719.py --run <the same arguments> --json <OUT>/split0719.json   # wait, tail, server ready / pass per launch
tb.py --host laptop fetch <job> --out <OUT>/<job> --max-mb 0 --include out/render.log                      # per job, for the stage table
python -I -X utf8 server/evidence/0689/split0689.py --log <OUT>/<job>/out/render.log --csv <OUT>/<job>/out/shell_composite.lockstep.csv --marks <OUT>/marks.tsv --tag <label>. --json <OUT>/s0689-<label>.json
python -I -X utf8 shell/evidence/0719/series0719.py <OUT> --json <f>                                         # load-adjusted arm effect, blocks, stages
```
`marks.tsv` columns are `tag series t0_qpc t1_qpc`, one row per recording, with tag `<label>.`; split0689 matches the
tag as a prefix, so without the dot `cache0-1` would also match `cache0-12`. The outputs of this set are in
`shell/evidence/0719/laptop-series-20261124.txt`. Fetched files were kept until the hand-back in
`C:/c5-64bit-work/0719-series/laptop-series` (deleted at the hand-back).

History (the earlier attempts):
- Workstation (c5h-c, 2026-11-24 00:50-01:10): never started: the rule A run_alls of 0704, then 0707 and 0712 kept the
  machine busy (nine heavy jobs registered at 01:10), so no quiet hold fitted before c5h-c's end (02:30).
- oldpc (MC-B's choice, #12505): `shell/evidence/0719/oldpc_series0719.sh` submitted the bench and 12 product jobs (ABBA
  x 3) right after 0712's series (02:07-02:16); **all 12 ended rc 3 at launch**: `launch gate: free commit 5.7 GB (floor
  6 GB) for game instance tb1` (job 20261124-021252-7d5e). No game ran; each job restored by hash. oldpc's free commit
  stayed below the game floor from about 02:07 (reported to the MC by MC-B; the machine is the owner's, nothing changed).

### 5.6 Not verified

- **The workstation's grade-A before/after is not measured.** The laptop set (5.5, 2026-11-24) is grade A for the copy
  (-1.04 ms per present). It shows no E or interval gain there, because the laptop's frames are server-bound. Every job's
  quiet proof says disturbed (Defender, 0.24-0.52 foreign cores). Whether E falls where the EXE sets the frame needs the
  acceptance's quiet-workstation interleaved arm, in a window the MC schedules. *(Corrected 2026-11-24 by impl-0719s;
  was "No grade-A timing (5.5): ... rest on one launch per arm on oldpc ...")*
- Why Defender's load was higher in the cache1 launches of blocks 1-2, and how much of the copy's remaining 1.27 ms is
  the tail read of unwritten pages on the laptop (5.5).
- Ledger run records (`c5-run/1`) were not written for the laptop set.
- Rule A (offline equals live) on this branch: not run before the hand-back (MC-B's rule A queue); the offline bundles do
  not run the composite's capture path `[I]`.

- Whether the 512-byte over-read of 5.3 shows in the EXE's picture.
- The tail read bounds the records to the direct path's bytes only below `need`; a draw reading between `need` and
  `want` on the frame it first does so reads the staging's older bytes there (it raises `need` for the next frame).

## 6. M2 (ticket 0754): M1's table again on beta 4 and EXE 26577625, and the laptop's split, uncapped (impl-0754, account B, 2026-11-25)

This is the Architect's second ticket beside J3 (`research/07-architecture-decisions/architect-2026-11-25-frame-gap-route.md`
section 6). It is a measurement only, with no product code. Commands and scripts: `shell/evidence/0754/README.md`. Outputs:
`shell/evidence/0754/ws-an.txt` (the M1 table, per launch), `ws-an0748.txt` (0748's drag windows on this series),
`laptop-an.txt` (the laptop's split). Marks: `[L]` measured, `[I]` inferred.

**Result [L for the rows; I where marked].**
- **Workstation, moving** (3 launches per arm, launch means, Welch 95 %): the product's frame is 9.36 ms (107 fps)
  against the stock-like frame's 6.38 ms with the same probe (stock's own is 6.00 ms). The gap is **+2.98 [+-0.85] ms =
  the lockstep wait 2.05 [+-0.61] + the EXE side +0.83 [+-0.59]** (head +0.48 [+-0.16], E +0.10 [+-0.46], tail +0.25
  [+-0.04]). So about 70 % of the moving gap is the wait for the server, and 28 % is the EXE side.
- **Workstation, at rest** (30 s still, no input): 8.33 against 5.79 ms, **+2.54 [+-0.21] = wait 1.03 [+-0.50] + EXE
  side +1.48 [+-0.37]** (head +0.52 [+-0.13], E +0.77 [+-0.41], tail +0.19 [+-0.02]). At rest the EXE side is the
  larger half.
- **Against M1** (EXE 4390913, before 0719): the EXE side's excess fell from +2.22 ms to +0.83 ms (moving) and +1.48 ms
  (rest), and the wait fell from 2.56 ms to 2.05 / 1.03 ms. The copy at Unmap fell from 1.97-2.25 ms to 0.69 (moving) /
  1.04 (rest) ms per present: that is 0719's cached map (5.5).
- **The EXE side's excess is named to more than two thirds** `[L timers; I placement]`.
  - Moving: the publication in the Present hook is 0.37 ms. It is the whole of the hook's own work: the probe's
    `pres->ret` is 0.59 against 0.23 ms. Add return to UpdateViews +0.12 and the composite's take and draw in the tail
    +0.25: 0.74 of +0.83 ms (89 %). The copy (0.69 ms) is inside E. There it is offset by what the product switches off
    in the EXE, so E is only +0.10.
  - At rest: publication 0.31 + return to UpdateViews +0.18 + tail +0.19 + copy 1.04 = 1.72 against +1.48 ms. That is
    over 100 %, with the same savings.
- **E does not depend on the server's load** `[L]`. Per launch, E and S, the head, the copy's ms and the server's units
  job all move together (Pearson over 6 product launches, with 0748's p2/p4/p6: r(E, head) 1.00, r(E, copy_ms) 0.98,
  r(E, job_ms) 0.96, r(E, S) 0.88). The copied KB stay at 461 in every launch (r -0.11), and the tapped draws vary by
  7 % (r 0.58). Within a launch, E against the tapped draws per second is r -0.34 to 0.03 while moving.
- **E's launch-to-launch spread (1.7 ms in 0748) is a machine-wide speed state, not the EXE's load** `[L numbers; I
  cause]`.
  - In this held hour the product's E spread is 0.30 ms (5.11 / 5.21 / 5.41 moving; sd 0.15) and the stock-like arm's
    is 0.38 ms. **Stock's own frame spread is 0.87 ms** (s1 6.46, s5 5.59, s9 5.94 ms moving).
  - 0748's three product launches spread 1.40 ms in E (4.38 to 5.78) under disturbed holds (`--overlap`).
  - In those launches the work of both processes (E, head, copy, the server's job) scaled together at the same copied
    KB, and the stock arm moves as much. So the spread comes from how fast the machine runs that launch: other load,
    clocks and P/E-core placement on the i9-13900KS.
  - Which of those it is was not separated. Per-thread core placement is not readable without ETW, and the sampler gives
    only the busy cores per kind (`research/08-performance/cpu-time-and-affinity.md` 1-2: an E-core runs the same work
    about 1.9x slower).
  - Bound: 0.30 ms (product) to 0.87 ms (stock) in a held hour, 1.4 ms in a disturbed one.
- **Laptop at rest, uncapped, vsync off, with the pack's purity.tsv: the gap is all wait, and the EXE side is below
  stock's whole frame.** Product: 3 launches per save. Stock TB-HUGE_0350: 3 launches in this series. Stock
  TS0438-H-T300: 5043's 6 launches of the same morning (`research/03-dll-engine-boundary/proxy-design.md` 37.5).
  - TB-HUGE_0350: stock 12.71 ms, product 15.63 ms, gap +2.93 [+-0.35] = wait 3.58 [+-0.42] + EXE side -0.65 [+-0.33].
  - TS0438-H-T300 (5043's view): stock 16.45 ms, product 22.04 ms, gap +5.60 [+-0.76] = wait 7.05 [+-0.53] + EXE side
    -1.46 [+-0.21].
  - The product waits in 98 to 100 % of presents. S is 11.53 / 18.15 ms against E 8.05 / 11.10 ms.
  - This confirms the Architect's reading of 2026-11-25 (section 3 of that note): on the laptop a saving on the EXE's
    side goes into the wait.
  - The server per drawn frame: units 3.95 / 7.17 ms is the largest stage, then draw 1.92 / 1.98 and predraw
    1.59 / 2.06 ms.

### 6.1 Method `[C: the scripts; L: the runs]`

- **Workstation** (`ws0754.sh`):
  - Instance and run conditions: c5h-new-b, EXE 26577625, mods548, hidden, `launch --timing` (uncapped), and
    `GraphicsSettingsDX11.ini WaitForVSync = 0` (backed up and restored by SHA-256).
  - Save: a copy of C5H-VP8P-HUGE_0350 (T350, the load's view at the capital) under its own name.
  - Binaries: beta 4's cand6 layout as 0748 laid it (server 6c75d7fa, x64 DLL 4c5da20e, proxy 48524398, composite
    fc01cafa), the owner's VP64Options.ini copy, and the pack's `purity.tsv` beside the x64 DLL. Every product and
    stock-like launch logs `purity: loaded (pack=0) ... 140 method keys, 29 Lua names; bound to the x64 DLL 4c5da20e`.
  - Arm `stock`: the instance's own 32-bit VP DLL.
  - Arm `stockp` (stock-like with the probe):
    - The product layout, the stock config.ini (prep's backup) and `[Renderer] ServerRenderer = 0`.
    - Beta 4's composite is loaded by the test switch `crashlogs\shell.helper` from a copy outside the MODS tree. Its ini
      is at `mode=passthrough camera=0`, with every tap and the unit/model hooks off and `lockstep_probe=1`.
    - With ServerRenderer = 0 the proxy writes no view mask, so the EXE draws everything, terrain included
      (`proxy_shell.cpp` OnBoot at dc259f0: the Terrain bit is cleared only with option 1). The server runs the DLL and
      renders nothing (0.08 cores).
    - **This replaces M1's arm, which needed a diagnostic proxy** (`m1-diag.diff`, `crashlogs\m1_keep_terrain`) and kept
      ServerRenderer = 1.
    - Every stockp launch logs `ServerRenderer = 0: no composite, no view-mask write, no render keys (the test switch
      crashlogs\shell.helper is honoured at the boot)`.
    - The proxy also writes `crashlogs\shell.log` (one line per load). It was moved out after the series.
  - Arm `product`: the composite ini with `lockstep_csv=1 lockstep_probe=1`, and the TEST ONLY server.cfg
    `render_pass_long_ms=8`.
- **Per launch**:
  - The game's own per-frame Lua hook (`ft_hook.lua`) runs over `ws0748.py`'s set-up and 10 fast drags (with the camera
    sampler `cam0748.py`), then over 30 s still.
  - `cpu0754.py` runs beside it: busy cores per core kind, the EXE's and the server's CPU and their hottest threads, and
    from p4 on also the five busiest other processes.
  - Windows: the drags run from the first posted move - 2 s to the last release + 1 s; the still window is `still.tsv`.
  - `an0754.py` reads the lockstep CSV (head / E / wait / tail, as defined at the top of this file), the probe
    (`ret->uv`, `uv->sc` = E, `sc->pres`, `pres->ret`), the composite's `modelfilter 1s:` counters and render.log's
    `units 1s` / `pass long:` lines.
- **Order and machine** `[L]`:
  - Latin square s1 k2 p3 p4 s5 k6 k7 p8 s9, each launch under its own quietlock take, in MC-B's quiet hour (#14592).
  - s1, k2 and p3 (09:51-10:09) had account A's 0729 timing series takes around them, never during a take.
  - p4 to s9 (10:18-10:52) ran back to back after 0729 paused (MC #14649).
  - No heavy job was registered in any take.
  - Other load on the machine in every launch, by the sampler (p4 on): python.exe 1.9-2.4 cores (in all arms the camera
    sampler reads every 0.5 ms, plus the harness and other sessions' pollers), dwm 0.7-0.9, MedalEncoder 0.4-0.5,
    SearchIndexer 0.8-1.1 (p4, p8), Defender 1.1-1.2 (p8).
  - With 3 launches an arm this is a workstation indication, not grade A (PERFORMANCE.md).
- **Laptop** (`job0754.py`, `series0754.sh`):
  - `job0754.py` is 5043's `job5043.py` with three changes: the save is chosen, `lockstep_csv=1 lockstep_probe=1` are
    set, and the composite's files are copied out.
  - 9 quiet headed jobs on tb1, 09:14-10:09, interleaved: the product (arm `idle`: no input) and stock at TB-HUGE_0350's
    load view, and the product at TS0438-H-T300's dense view. Each job has a 60 s idle window.
  - The pack's [Renderer] and [Performance] sets. EXE 4390913.
  - All jobs ended rc 0 and were restored by hash. Every quiet proof says `alone=True undisturbed=False` (Defender,
    MemCompression; 0.16-0.19 foreign cores).

### 6.2 The workstation table `[L: launch means, n = 3 an arm; Welch 95 %]`

| Moving (the drags) | product | stock-like (probe) | product - stock-like |
|---|---|---|---|
| frame (the hook) | 9.36 | 6.38 | **+2.98 [+-0.85]** |
| head (`ret->uv` + `pres->ret`) | 0.85 + 0.59 = 1.44 | 0.73 + 0.23 = 0.96 | +0.48 [+-0.16] |
| E (UpdateViews -> scene clear executed; the CSV's E is 5.24) | 5.25 | 5.15 | +0.10 [+-0.46] |
| tail, the wait out (CSV / `sc->pres`) | 0.41 | 0.16 | +0.25 [+-0.04] |
| EXE side | 7.10 | 6.27 | **+0.83 [+-0.59]** |
| lockstep wait (all presents; 80 % waited) | 2.05 | - | **+2.05 [+-0.61]** |
| S (the server's frame taken) | 7.05 | - | |
| stock's own frame | 6.00 (stock - stock-like -0.38 [+-0.98]) | | |

| At rest (30 s still) | product | stock-like | difference |
|---|---|---|---|
| frame | 8.33 | 5.79 | **+2.54 [+-0.21]** |
| head | 0.80 + 0.54 = 1.34 | 0.62 + 0.20 = 0.82 | +0.52 [+-0.13] |
| E | 5.57 | 4.80 | +0.77 [+-0.41] |
| tail | 0.34 | 0.15 | +0.19 [+-0.02] |
| EXE side | 7.26 | 5.77 | **+1.48 [+-0.37]** |
| wait (62 % waited) | 1.03 | - | +1.03 [+-0.50] |
| S | 6.24 | | |

The composite's counters per present after 0719 (moving / rest):
- copy at Unmap 0.69 / 1.04 ms (the forward's 0.05 ms included);
- 461 / 461 KB copied, and a tail read of unwritten pages of 41 / 86 KB;
- the model draw path on the recording threads 0.99 / 0.75 ms;
- the publication (head) 0.37 / 0.31 ms;
- tapped draws 362 / 266.

Not timed on this build: `Place` (OnExecuteList) and the copy's share on the immediate context. M1's diagnostic timers
are not in beta 4. M1 had 0.29 ms and 87 % for them `[L, M1]`.

0748's drag windows on this series (`ws-an0748.txt`, later drags, n = 27 an arm):
- new pictures a second in W1: stock 161.6 against product 109.6, **-52.0 [-59.7, -44.3]**; in W3 -49.7
  [-56.7, -42.7];
- longest gap +4.85 [+3.78, +5.91] ms;
- mean gap 6.29 against 9.41 ms.

This repeats 0748's result (-53.6 there) in a held hour.

**0753's "before" (J3, record ahead)** `[L, product arm p3 p4 p8]`, moving / rest:
- `units 1s` job_ms 2.85 / 2.75;
- mean join wait 2.17 / 2.10 ms (max 5.8-9.4 / 4.7);
- the share of presents that wait for the server 80 % (75-84) / 62 % (54-70);
- `pass long` lines (8 ms) 14.2 / 10.1 a second, top stage units (472-548 of 750-830 moving; 266-343 of 275-360 at
  rest), then idle;
- new pictures a second 109.6 (W1).

J3's step-0 bar (a mean join wait of at least 1.0 ms on the workstation) is met. The launch folders (lockstep CSV,
render.log, composite log, probe CSV) are kept in `C:/c5-64bit-work/keep/0754-before/` for 0753.

### 6.3 Route (b) candidates: the EXE-side rows on this build `[L rows; I the reading]`

Two rows reach 0.3 ms, the copy and the publication. Two smaller rows follow for completeness.

| Row | ms per present (moving / rest) | Where | Note |
|---|---|---|---|
| the copy at Unmap, after 0719 | 0.69 / 1.04 | E (main thread, M1: 87 %) | mostly the 461 KB read and the uncached tail read of pages the map did not write (41 / 86 KB); larger at rest |
| the model publication in the Present hook | 0.37 / 0.31 | head | the whole of the hook's own work |
| the composite's take and draw at the insertion | 0.25 / 0.19 | tail | below 0.3 |
| return -> UpdateViews | 0.12 / 0.18 | head | below 0.3 |

On the laptop no EXE-side row shortens the frame while S is over E (6, 5.5). On the workstation, route (a) (J3) addresses
the larger half while moving: the wait, 2.05 ms. At rest the EXE side is the larger half (1.48 against 1.03 ms).

### 6.4 Not verified

- Workstation: 3 launches an arm in one hour, with up to about 5 cores of other load (the camera sampler included) in
  every arm. This is an indication, not grade A. s1, k2 and p3 had 0729's takes around them.
- The stock-like arm differs from M1's (ServerRenderer = 0, no server rendering). Its frame equals stock's within the
  interval (-0.38 [+-0.98] ms).
- `Place` and the copy's split by context were not timed on beta 4 (diagnostic timers only). Their placement in E uses
  M1's shares.
- What makes a launch fast or slow on the workstation (clocks, P/E placement, other load) was not separated. Per-thread
  core placement needs ETW or affinity runs.
- The laptop's TS0438-H-T300 stock reference is 5043's jobs (the same morning, the same machine and layout, a 30 s idle
  window), not this series.
- No screenshots were taken. The windows are hidden on the workstation, and the laptop jobs record no pictures.

## 7. Ticket 0757: taking the copy at Unmap off the critical path, same bytes (design, step 1) (impl-0757, account B, 2026-11-25)

Step 1 of 0757 is a design with no product code: the routes that keep the captured bytes identical while shortening or
hiding the copy, each with its cost, its risk to D242's exact lockstep and the measurement that proves it. Two things
were measured for it: the copy's parts, from 0754's own logs (no game), and a bench of the read. Evidence and commands:
`shell/evidence/0757/README.md`. Marks: `[C]` read in the code (`shell/composite/unit_filter.cpp` at 50357b16a), `[L]`
measured, `[I]` inferred.

**Result.**
- **The tail read is most of what is left of the copy** `[L]`. 0719's read of the pages a cached map did not write,
  below the draws' mark, still comes from the driver's write-combined memory. It costs about 7.9 us per KB (129 MB/s)
  in 0754's launches: **0.42 of the 0.77 ms mean, 0.68 of the 1.03 ms in the seconds with an 86 KB tail.**
- **A streaming-load read (SSE4.1 `MOVNTDQA`, AVX2 `VMOVNTDQA`) reads the same memory 5-30x faster than `memcpy`, with
  the same bytes** `[L, bench]`.
  - On the RTX 4080: 2.4-8.3 GB/s against memcpy's 0.15-0.63 GB/s.
  - On the laptop's Quadro P3000: 5.1-11.6 GB/s against 0.37-0.39 GB/s.
  - Every round of every method compared equal with memcpy's bytes of the same map.
  - An 84 KB tail takes 8-30 us instead of 150-225 us in the bench, and about 0.68 ms live.
- **Recommendation to the MC: route A**, the streaming-load read of the tail runs, done in place. It moves no work to
  another thread, changes no order and no byte, and stays inside `OnUnmap`.
  - Expected `[I]`: the copy falls from 0.69 / 1.04 ms to about 0.37 / 0.39 ms per present (moving / at rest) on the
    workstation.
  - Proof: a TEST ONLY compare of every tail run, then an ABBA series on the workstation.
- Route B (a worker reads the tail while the map is open) also takes the read off the main thread in the bench, but only
  if A is not enough. The other routes the ticket names are rejected (7.3).
- As 0719 showed on the laptop, a saving on the EXE's side shortens the frame only where the EXE sets it. On the
  workstation that is the 38 % of presents at rest that did not wait for the server, and the 20 % moving (0754's
  waited share) `[I]`. A change ticket follows only on the MC's word, after J3 (0753) step 0.

### 7.1 What the copy is made of after 0719 `[C; L: 0754's counters]`

`OnUnmap` (one call per `Unmap` of a buffer in the interest table) does, in order:
1. For a cached map: the forward of the written pages (`Forward`, `fwd_ms`).
2. `memcpy` of `[0, want)` into the shadow, from the staging (cached map) or from the driver's pointer (direct map).
3. For a cached map: the **tail**. It copies the pages of `[0, min(need, want))` that the map did not write, in page
   runs, from the driver's pointer (the map's `real`) into the shadow (`tail_kb`). These are the bytes the GPU reads
   there: the EXE's draws read up to 512 B past what a map wrote (5.3).
4. Counters. `copy_ms` times all of it.

`split0757.py` fits `copy_ms` per present over every second of 0754's three kept product launches (p3, p4, p8:
416 seconds, R² 0.90). Output: `shell/evidence/0757/split-0754.txt`.

| Part, per present | coefficient [95 %] | at the mean (ms) | seconds with tail < 60 KB | tail >= 60 KB |
|---|---|---|---|---|
| tail read (uncached) | 7.94 [+-0.28] us per KB (129 MB/s) | **0.415** (52 KB) | 7.7 KB | 85.7 KB |
| direct maps (881 a present: the constant buffers, cached; about 250 B each) | 0.22 [+-0.17] us per map | 0.19 | 872 | 888 |
| bytes read from cached memory (stagings, constant buffers) | 0.39 [+-0.33] us per KB | 0.15 | | |
| constant | 0.01 [+-0.08] ms | 0.01 | | |
| **copy_ms** | | **0.77** | **0.42** | **1.03** |

- The tail is bimodal. About 8 KB in the seconds with more tapped draws (343 a present: the drags and the wide view),
  about 86 KB in the quieter ones (267: at rest) `[L]`. The mark `need` is a high-water mark over the run (it only
  grows, `InterestNeed`). At rest the EXE writes fewer instances than the busiest view did, so more pages below `need`
  stay unwritten and are read uncached `[C, I]`. 0754's "moving 41 KB / rest 86 KB" are window means over this mix.
- The 129 MB/s live is the SSE2 16-byte-load rate of the bench (130-190 MB/s), not the bench's memcpy rate
  (150-630 MB/s, 64-byte-aligned destination). The shadow's `realloc`'d destination is 8-byte aligned on x86. That
  the CRT's memcpy then takes its 16-byte-load path is a hypothesis, not checked `[I]`.
- The forward (0.05 ms) and the constant buffers' direct maps are cached work. They are not the uncached problem.
  The direct maps' cost is mostly per call: two `QpcNow`, `ShadowMake`'s probe, two or three interlocked adds `[I]`.
  `OnMap`'s own work (`InterestCopyBytes`, and `CacheableBytes`' `GetType` / `GetDesc` for each `WRITE_DISCARD`) is
  outside `copy_ms` and was never timed `[C]`.

### 7.2 Bench `tailread` (2026-11-25) `[L]`

`shell/evidence/0757/tailread/tailread.cpp` is x86 and D3D11. A `DYNAMIC` vertex buffer is mapped `WRITE_DISCARD`, its
first half is written (the EXE's part), then `[half, half + tail)` is read: the pages the map did not write, as the tail
does. Median of 300 or 600 rounds. Every method's bytes are compared with memcpy's of the same map.
- Workstation: RTX 4080, 11:15-11:20, under `quietlock.py run` without a hold. Other teams' render suites were running,
  so this is an indication.
- Laptop: testbed jobs `20261125-111727-6a1a` (adapter 0, Intel HD 630) and `20261125-111739-9435` (adapter 1, Quadro
  P3000), quiet headed, `undisturbed=True`.
- The EXE on the laptop draws on the P3000: 0719's live copy there read 168 MB/s (5.5), which is uncached memory.

**A. The tail read by instruction (us for the tail / MB/s)**

| Tail | 4 KB | 16 KB | 40 KB | 84 KB | 128 KB | bytes |
|---|---|---|---|---|---|---|
| RTX 4080 memcpy (runs 1-2) | 8.7 / 470 | 27-33 / 500-610 | 65-259 / 160-630 | **155-156 / 550** | 218-240 / 550-600 | |
| RTX 4080 SSE2 16-byte loads | 23-32 / 130-180 | 101-109 / 150-160 | 287 / 140 | 528-631 / 140-160 | 852-984 / 130-150 | equal |
| RTX 4080 SSE4.1 `MOVNTDQA` | 1.5-1.7 / 2,400-2,700 | 4.9-5.3 / 3,100-3,300 | 11.5-12.9 / 3,200-3,600 | **22-30 / 2,900-3,900** | 33-42 / 3,100-4,000 | equal |
| RTX 4080 AVX2 `VMOVNTDQA` | 1.1-1.2 / 3,400-3,700 | 2.7-4.5 / 3,600-6,100 | 5.5-6.7 / 6,100-7,400 | **13.7-16.3 / 5,300-6,300** | 21.5-27.8 / 4,700-6,100 | equal |
| RTX 4080, 1 MB / 4 MB buffer, AVX2 | 0.8-1.0 | 2.1-3.5 | 5.3-6.4 | 12.0-13.5 | 15.8-19.6 | equal |
| P3000 memcpy | 11.2 / 366 | 42.7 / 384 | 105 / 390 | **224 / 384** | 352 / 372 | |
| P3000 SSE4.1 | 0.8 / 5,100 | 2.3 / 7,100 | 5.2 / 7,900 | **10.4 / 8,300** | 16.0 / 8,200 | equal |
| P3000 AVX2 | 0.8 / 5,100 | 1.8 / 9,100 | 3.8 / 10,800 | **7.6 / 11,300** | 11.3 / 11,600 | equal |
| HD 630 memcpy (cached memory) | 0.1 / 41,000 | 0.4 | 1.1 | 2.5 / 34,000 | 4.2 / 31,000 | |
| HD 630 SSE4.1 / AVX2 | 0.2 | 0.6-0.9 | 1.5-2.3 | 3.5-4.9 / 17,500-24,600 | 5.6-7.6 | equal |

- **On write-combined memory a streaming load fills a 64-byte streaming buffer per line, and an ordinary load does not.**
  This is the instruction's documented purpose `[I: documentation; L: the rates]`. The rate holds for 256 KB, 1 MB
  and 4 MB buffers on the RTX 4080, where mapread's memcpy fell from 249 to 118 MB/s with size (1.6).
- On cached memory (the HD 630's dynamic buffers, and the product's stagings and constant buffers) streaming loads are
  slower than memcpy: 17-25 against 31-41 GB/s. **So the route uses them only for the driver's pointer of a DYNAMIC
  non-constant buffer**, the memory 1.6 found uncached.

**B. A worker reads the 84 KB tail while the map is open** (the main thread "writes" for W us, then at Unmap reads the
pages the worker has not claimed from one atomic page cursor, and waits for the page in flight):

| Main thread's us at Unmap, median / p90 | W 0 | W 50 | W 100 | W 200 | W 800 |
|---|---|---|---|---|---|
| RTX 4080, memcpy worker | 105 / 196 | 101 / 319 | 43 / 137 | 0.1 / 252 | 0.1 / 0.2 |
| RTX 4080, SSE4.1 worker | 10.5 / 14.5 | 0.1 / 0.2 | 0.1 / 0.2 | 0.1 / 0.2 | 0.1 / 0.2 |
| P3000, memcpy worker | 140 / 161 | 111 / 131 | | | |

- The worker wakes 6-10 us after `SetEvent` on the workstation, and 5-37 us on the laptop. Bytes were equal in every
  round.

### 7.3 The routes `[C for what each changes; L bench; I the live gains]`

The bytes are identical when every byte a record or the server reads is the byte it reads today.

| Route | What changes | Main-thread gain per present (ws, moving / rest) | Same bytes | Risk to D242's exact lockstep | Verdict |
|---|---|---|---|---|---|
| **A. streaming-load tail read** | the tail's page runs (and a direct map's read of a DYNAMIC non-constant buffer) read with `VMOVNTDQA` (AVX2), else `MOVNTDQA` (SSE4.1), else memcpy; CPUID once at init; `_mm_mfence` before; the unaligned remainder by memcpy; unaligned stores into the shadow | about **0.32 / 0.65 ms** `[I: 7.9 us per KB down to 0.2-0.4 us per KB]` | yes: a load is a load; bench equal in every round | none: same thread, same order, same place in the frame | **recommended** |
| B. worker reads the tail while the map is open | the Map hook wakes a worker with the driver's pointer and the predicted unwritten pages (the last map's); the Unmap hook claims the rest, waits for the page in flight, then forwards | A's gain plus the rest of the read (about 0.02 ms more after A) | yes: the read is complete before the forward and the real `Unmap`, and pages that turn out written are overwritten by the staging copy | low to medium: a thread, a wake (5-37 us), more CPU. On the laptop the server's pass slows with load (1.5, 5.5). The Map-to-Unmap window per buffer was never measured | only if A leaves too much |
| C. lighter per-call work for the ~880 constant-buffer Unmaps | no `QpcNow` pair per call (time 1 call in N), per-context counters instead of interlocked ones, the shadow found once per open map | at most about 0.1 of the 0.19 ms `[I: the coefficient's interval is wide]` | yes | none | a later small ticket, after a split timer shows the share |
| D. zero-copy staging (the shadow reads the staging until the next `Map` of that buffer) | the cached memcpy of about 215 KB goes; the shadow must not be overwritten before the records that read it are placed (`ResolveRefs` at `ExecuteCommandList`) | 0.02-0.15 ms `[I]` | yes, if the next `Map` copies first or rotates stagings. A rotation changes the older bytes in written pages for both the GPU and the record (still equal to each other) | medium: lifetime across deferred lists | not worth it now |
| E. defer the copy to the publication or to `Place` | - | - | **no**: the driver's pointer is invalid after `Unmap`, the staging is handed out again at the next `Map`, and the renamed driver memory may be reused | - | rejected |
| F. a smaller captured set: a decaying mark | reads fewer tail pages | up to A's gain | **no**: a deferred draw's reference is resolved at `Place`, after its drop. A read past the copy would give `place_miss` zeros in a dropped draw's record. `sh->bytes` never shrinks, so the draw-time check cannot see it | high | rejected |
| G. forward the tail pages instead of reading them (write the staging's bytes into the driver's unwritten pages) | a 0.03 ms write instead of the read | about A's gain | **no**: the GPU and the record then hold the staging's older bytes in place of the driver's, a change in what the EXE's over-read draws see (undefined after `WRITE_DISCARD` in stock too) | low for lockstep, but a picture change | only on the MC's word; unnecessary with A |
| H. a GPU copy (`CopySubresourceRegion` to a staging buffer, read back) | - | - | yes | **high**: the read-back waits for the GPU inside the frame | rejected |

### 7.4 The measurement that proves route A (for the change ticket)

1. **Same bytes, offline**: `shell/tests/test_model_filter.py`, all map patterns x the three key values, plain and ASan.
   Add a stand-in case with a tail of unwritten pages below the mark (the split and pad patterns have one).
2. **Same bytes, live**, on the workstation, verify launches like 5.3:
   - A TEST ONLY key (`model_tail_stream=verify`) reads each tail run both ways and counts `tail_diff` (must be 0).
   - `model_map_cache=verify`'s `rec_diff` and `verify_bad` must also be 0.
   - Bar: over at least 50 MB of tail on huge T350 (moving, wide and at rest).
3. **Cost**:
   - Add a `tail_ms` counter (inside `copy_ms`).
   - On the workstation, an interleaved ABBA x 3 series, with the key switching streaming loads off (0) and on (1), in a
     held hour, n = 6 an arm, Welch 95 % (PERFORMANCE.md).
   - Primary metric: `copy_ms` per present, moving and at rest. Expected about -0.3 / -0.65 ms; detectable at 0754's
     launch sd (0.05-0.09 ms).
   - Secondary: E, the wait and the interval, at rest and moving, read as 5.5 reads them. At rest a share of the saving
     should reach the interval on the presents that did not wait. On the laptop it should become wait.
4. **CPUs without AVX2 or SSE4.1** (Civ V's minimum spec has them without):
   - The fallback is memcpy, today's path.
   - A unit test forces each level by a TEST ONLY key.

### 7.5 Not verified

- The live gain of A. The bench reads one 256 KB to 4 MB buffer alone. The live tail is read in page runs, out of the
  EXE's buffers, while the GPU and the EXE run. The live 129 MB/s is below the bench's memcpy (7.1).
- The tail coefficient comes from seconds that differ in other ways too (view, draws), not from an arm. Its interval is
  narrow (+-0.28 us per KB), but a cost correlated with the tail would be counted in it.
- The workstation bench ran beside other teams' render suites, so it is an indication. The laptop jobs were undisturbed.
- Whether the store-to-load ordering on write-combined memory needs the fence before the streaming loads. The tail
  pages are ones this CPU did not write in this map, but the forward wrote other pages of the same buffer just before.
  The fence is in the design because it costs well under 1 us.
- The Map-to-Unmap window of the EXE's three cached maps (route B's budget). It was never timed.
- Oldpc (RTX 2080, 500 MB/s memcpy) was not benched for 0757 (busy with 5041's smoke).

## 8. Ticket 0758: route A built: the tail read with streaming loads (impl-0758, account B, 2026-11-25)

The change: `shell/composite/tail_read.h` (new) and `OnUnmap`'s tail runs in `shell/composite/unit_filter.cpp`. Evidence
and commands: `shell/evidence/0758/README.md`. Marks: `[C]` read in the code, `[L]` measured, `[I]` inferred.

**Result.**
- **Same bytes** `[L]`: offline over 2358 cases (8.2), in the stand-in at every key value (8.3), and live on the laptop:
  1.92 GB of tail read both ways with `tail_diff` 0 (8.4).
- **Laptop, grade A** (12 interleaved jobs, 6 an arm, at rest, 235 KB of tail per present) `[L]`:
  - The copy at Unmap: 2.18 -> 0.64 ms per present, **-1.53 ms [-1.59, -1.47]**.
  - The tail read inside it: 1.65 -> 0.10 ms (142 MB/s -> 2.3 GB/s).
  - E: -1.23 ms [-1.59, -0.88]. The interval does not move (+0.41 [-0.18, +1.00]): those frames wait for the server.
- **Workstation: owed** (8.5). The window was cancelled for beta 5's tier saves. Offline on the RTX 4080, an 84 KB tail
  reads in 11-15 us (avx2) instead of 389-407 us (memcpy) `[L, indication]`.
- No VP64Options key (D255). The fallback is today's memcpy, chosen once at the init from CPUID.

### 8.1 What changed `[C: unit_filter.cpp and tail_read.h on branch impl-0758]`

- **The tail run's read only.** In `OnUnmap`, each page run of a cached map's tail (7.1 step 3) is read by
  `TailRead(g_tailLevel, shadow + runAt, driver + runAt, len)` instead of `memcpy`. Same thread, same order, same place
  in the Unmap hook. The cached copy of `[0, want)` from the staging, the forward and the direct maps keep `memcpy`
  (they read cached memory, where streaming loads are slower: 7.2 A).
- **The level, once at the init** (`InitOnce`, beside `model_map_cache`): `TailReadLevel()` reads CPUID leaf 1 (SSE4.1:
  ECX bit 19; OSXSAVE bit 27, AVX bit 28) and leaf 7 (AVX2: EBX bit 5) and `XGETBV(0)` (XMM and YMM state saved by the
  OS), only when OSXSAVE is set. AVX2 -> `VMOVNTDQA` 32-byte loads, else SSE4.1 -> `MOVNTDQA` 16-byte loads, else memcpy.
- **The copy:** `MFENCE`; the bytes up to the source's 16- (32-) byte alignment by memcpy; four 64-byte lines in flight
  per loop with the loads of a line one after the other (0757's bench order), unaligned stores into the shadow (it is
  `realloc`'d, 8-byte aligned on x86); the last bytes by memcpy; `VZEROUPPER` after the AVX2 loop, before the memcpy. No
  load reaches outside `[src, src + n)`. The tail's source is page aligned (`runAt` is a page multiple) and its runs are
  whole pages except the last, which ends at `need`.
- **The TEST ONLY key `model_tail_stream`** (`[composite]` or `VPSHELL_MODEL_TAIL_STREAM`): unset / `auto` / `1` = the
  CPU's best; `0` = memcpy (the read before 0758: the A/B's base arm); `sse41`, `avx2` = that level, at most the CPU's
  best (a capped request is noted); `verify` = the CPU's best, and every tail run read again with memcpy into a 4 KB
  stack buffer and compared (`tail_diff` counts the runs that differ, the first eight are logged). A bad value is a
  CONFIG ERROR line and the default. One line at the first Present names the level and the CPU's best:
  `model_filter: tail read: avx2 (this CPU: avx2)`.
- **Counters** in `modelfilter 1s:` / `totals:`: `tail_read` (the level's name), `tail_ms` (the tail reads' QPC time,
  inside `copy_ms`; two `QpcNow` per run), `tail_vkb`, `tail_diff`.
- **No VP64Options key** (D255): the output is the same bytes and nothing is added. The server's input does not change,
  so rule A does not apply. The fallback on a CPU without SSE4.1 is today's memcpy.

### 8.2 Same bytes, offline `[L, workstation RTX 4080, 2026-11-25 11:51, under other teams' builds]`

`unit_filter_host.exe --tailread 300` (`shell/tests/unit_filter_host.cpp TailReadBench`): a 256 KB DYNAMIC vertex buffer
mapped `WRITE_DISCARD`, the first half written, then `[half + soff, +n)` read at every level the CPU has into a guarded
destination at offset `doff`. Three sources: the map with its tail unwritten (the product's case), the map written whole
(the tail holds the host's bytes: also checked against them), and ordinary memory. The bench's five tails at `soff 0`,
`doff` 0 and 8, 300 rounds each; 252 edge cases once each (source offsets 0, 4, 16, 20, 36, 4084; lengths 1 to 86116
around 16, 32, 64 bytes and a page; `doff` 0, 1, 8). **2358 cases: every read equal to memcpy's of the same map, no byte
written outside the destination, the host's bytes where it wrote them.**

| Tail (median us, the unwritten half; doff 0 / 8) | 4 KB | 16 KB | 40 KB | 84 KB | 128 KB |
|---|---|---|---|---|---|
| memcpy | 26 / 29 | 112 / 112 | 309 / 272 | **389 / 407** | 489 / 549 |
| sse4.1 | 1.4 / 1.4 | 6.0 / 5.7 | 14.6 / 10.3 | **33 / 23** | 42 / 37 |
| avx2 | 1.2 / 1.2 | 4.6 / 3.7 | 7.1 / 8.4 | **15 / 11** | 22 / 26 |
| memcpy, ordinary memory | 0.2 / 0.3 | 0.8 / 0.5 | 2.0 / 2.2 | 4.3 / 4.3 | 6.7 / 7.3 |
| avx2, ordinary memory | 0.2 / 0.3 | 0.8 / 0.8 | 1.7 / 1.8 | 3.3 / 3.5 | 6.7 / 7.0 |

- The host's memcpy into a `std::vector` destination ran slower than the bench's (155 us for 84 KB into 64-byte aligned
  memory, 7.2): 210-230 MB/s, near the live 129 MB/s. The streaming reads do not care about the destination's alignment.
- Log: `shell/evidence/0758/tailread-ws1.txt`.

### 8.3 Same bytes in the composite `[L, stand-in]`

`shell/tests/test_unit_filter_tailread.py` (new, 9 cases): the offline cases above at 40 rounds, then the model stand-in
(test_model_filter.py's host) in its `split` map pattern, whose cached map leaves the instance buffer's second half
unwritten below the draws' mark (27 KB of tail in 8 frames), with each key value: auto (with `model_map_cache` 1 and
verify), 0, sse41, avx2, verify (with `model_map_cache` verify and 1), and a bad value. Each run: the drops and records
of the direct path, the driver's buffers as written (`--map-check`), `rec_diff` 0 (every record read equal to the direct
path's copy), the level named as asked, and with verify `tail_diff` 0 over every tail byte. Checks run with the plain
build: test_unit_filter, test_model_filter, test_farm_guard and the new file, **121 passed** (300 s); ASan build: the new
file and test_model_filter, **63 passed** (162 s).

### 8.4 Laptop: the grade-A set `[L, laptop, Quadro P3000, EXE 4390913, 2026-11-25 12:18-13:33 EST]`

- **Method.** `series0758.sh`: 12 quiet headed testbed jobs, one at a time, ABBA x 3 (`0 auto auto 0 0 auto auto 0 0 auto
  auto 0`), `--env VPSHELL_MODEL_TAIL_STREAM=0|auto`; job `job0758.py --arm idle` on TB-HUGE_0350 at the load's view.
  Beta 4's cand6 layout (server, x64 DLL, proxy, cand6's composite ini) with **this ticket's composite (ffe95ab6)**, the
  pack's purity.tsv (`purity: loaded` in all 12 vpproxy.logs), uncapped, vsync off, every job restored equal by hash. The
  window is the job's 60 s `idle` window (no input); `an0758.py --jobs`. Every quiet proof `alone=True undisturbed=False`
  (0.17-0.30 foreign cores). Output: `shell/evidence/0758/laptop-an.txt`.
- **No tail without a camera move** `[L]`. 0754's idle job unchanged (jobs 20261125-120420-d615 key 0 and -121004-8cdf
  auto, kept out of the set) logged `tail_kb=0` for the whole run: the draws' mark `need` only grows, and a view that
  never changes writes every page below it each frame. `job0758.py` therefore zooms out 30 wheel ticks for 8 s and back
  before the windows (15.4-15.8 s). The tail at rest is then 235 KB per present. On the workstation the still window
  follows drags, and 0754 measured 86 KB there.

| At rest (60 s idle window), per present, 6 jobs an arm | key 0 (memcpy) | auto (avx2) | auto - 0, Welch 95 % | detectable |
|---|---|---|---|---|
| copy at Unmap `copy_ms` | 2.179 (sd 0.031) | 0.645 (sd 0.054) | **-1.534 [-1.595, -1.474]** | 0.12 |
| tail read `tail_ms` | 1.653 (sd 0.022) | 0.104 (sd 0.005) | **-1.550 [-1.573, -1.526]** | 0.05 |
| tail `tail_kb` | 235.4 | 235.3 | -0.1 [-0.3, +0.1] | |
| E (lockstep CSV) | 9.22 (sd 0.16) | 7.99 (sd 0.33) | **-1.23 [-1.59, -0.88]** | 0.72 |
| interval | 13.58 (sd 0.24) | 13.99 (sd 0.54) | +0.41 [-0.18, +1.00] | 1.19 |
| whole job (load, zoom, idle): `copy_ms` | 1.911 | 0.593 | -1.319 [-1.405, -1.232] | 0.17 |

- **Why it moved** `[L rates; I mechanism]`: the tail's 235 KB were read from the P3000's write-combined memory at 142 MB/s
  by memcpy (7.0 us per KB) and at 2.3 GB/s by `VMOVNTDQA` (0.44 us per KB). The bench's 8-11 GB/s (7.2) is not reached
  live: the read is in page runs between the EXE's other work. The copy's other parts (the staging copy, the forward,
  the direct maps) did not change (copy minus tail: 0.53 against 0.54 ms).
- **E falls by about the saving, the interval does not** `[L; I]`: the laptop's lockstep frames wait for the server
  (0719 5.5, 0754 6.4), so the EXE's 1.2-1.5 ms become wait. The gain reaches the frame only where the EXE sets it.
- **Live same bytes** `[L]`: job 20261125-133451-93c5 (13:35-13:40, `model_tail_stream=verify`, same layout): avx2,
  **1,920,361 KB of tail read both ways, `tail_diff` 0**; `rec_diff` 0, `verify_bad` 0, `place_miss` 0, restored equal.

### 8.5 Workstation: owed

The held window MC-B booked for 2026-11-25 16:00-17:15 was cancelled at 15:11 (#15162): beta 5's VP 5.5 tier saves took
the workstation's CPU. The series is ready to run in the next window: `shell/evidence/0758/ws0758.sh` (c5h-new-b, EXE
26577625, beta 4's cand6 layout with this composite, purity.tsv, the verify launch `v0` then five pairs
`z1 a2 a3 z4 z5 a6 a7 z8 z9 a10`), analysis `an0758ws.py` (dry-run on copies of 0754's launch folders). The 2026-11-25
11:51 offline figures (8.2) are its only workstation numbers, taken beside other teams' builds: an indication.

### 8.6 Not verified

- **The workstation's live gain** (8.5). Expected `[I]` from 0754's 41 / 86 KB tails and the laptop's live rate ratio:
  most of the 0.42 / 0.68 ms tail read (moving / at rest) goes; the interval moves only on the presents that did not wait.
- A CPU without SSE4.1 (the memcpy path) and one with SSE4.1 but not AVX2 were not run live. The SSE4.1 path ran offline
  (8.2) and in the stand-in (`model_tail_stream=sse41`, 8.3), both on the workstation's CPU.
- Whether the fence before the streaming loads is needed (7.5): it stays, and it is not timed apart.
- Oldpc was not run.


## 9. Ticket 0878: the direct maps' read at Unmap with streaming loads (impl-0878, account B, 2026-11-28)

The cause (lead-0686, fork #13's diagnostic report; `research/08-performance/frame-rate-phase2.md` 4.2) `[L: the player's
counters; I: the mechanism]`: on an RX 9070 XT the model capture's Unmap work is 12.2-14.5 ms a present, about 4,050
**direct** maps a present (against 4 cached) read with plain `memcpy` from the driver's pointer at 104 MB/s. A direct map is
one the EXE writes into the driver's memory itself: constant buffers (left out of 0719's cached map because NVIDIA gives
them cached memory), `WRITE_NO_OVERWRITE` and `WRITE` maps, a full open-map table, and every map with
`model_map_cache=0`. 0758's streaming read covered only the cached maps' tail. Evidence and commands:
`perf/evidence/0878/README.md`. Marks: `[C]` read in the code, `[L]` measured, `[I]` inferred.

**Result.**
- A direct map whose memory `VirtualQuery` reports write-combined or uncached is now read with 0758's streaming loads;
  cached memory keeps memcpy (9.1). **Same bytes** `[L]`: 216 offline cases on three adapters, the stand-in at every key value, and live on
  the laptop 2.16 GB of direct reads compared with memcpy's, 0 differences (9.2-9.6).
- **NVIDIA not worse** `[L, grade A]`: oldpc RTX 2080, 6 jobs an arm: copy at Unmap 0.202 -> 0.200 ms a present,
  -0.002 [-0.017, +0.012]; E -0.019 [-0.050, +0.013]. All of NVIDIA's direct maps are cached constant buffers, so they
  are read as before (9.7).
- **The write-combined case** `[L, grade B]`: the laptop with `model_map_cache=0` (vertex buffers read directly from
  write-combined memory): copy 1.73 -> 0.50 ms a present (-1.23 [-1.33, -1.14]), E -1.12 [-1.63, -0.60] (9.7).
- **AMD is not measured**: no AMD GPU here. Fork #13's next diagnostic report decides (9.8).
- No VP64Options key (D255); TEST ONLY switch `model_direct_stream`.

### 9.1 What changed `[C: shell/composite/unit_filter.cpp, tail_read.h on branch task-0878-direct-map-copy]`

- **A direct map's read** in `OnUnmap` (`memcpy(sh->data, m.data, m.bytes)` when `m.data` is the driver's pointer) is now
  `TailRead(level, ...)`: 0758's streaming-load copy (`MFENCE`, `VMOVNTDQA` / `MOVNTDQA`, unaligned stores, the ends by
  memcpy), on the same thread, in the same order and place in the hook. The cached maps' staging copy keeps memcpy.
- **Chosen per map by the memory's protection** (`DirectIsWc`): `VirtualQuery`'s `Protect` has `PAGE_WRITECOMBINE`
  (0x400) or `PAGE_NOCACHE` (0x200) -> streaming loads; otherwise memcpy. Asked once per buffer and context (the
  answer is kept on its shadow: a buffer's memory kind is fixed when the driver creates it, and its renames come from the
  same kind `[I]`); `direct_vq` counts the calls. A wrong answer can only cost time: both reads give the same bytes on any
  memory. (A per-region cache was the first form; it missed about 14 times a present live, 9.5.)
  Why not streaming loads everywhere (the ticket's step 1 as written): on cached memory they are slower than memcpy for
  the small maps that dominate on NVIDIA (9.2: 150-156 against 24-51 ns for a 256-352 B constant buffer, about 881 maps
  a present on the workstation, 7.1), so "everywhere" would add about 0.1 ms a present there `[I: bench x count]`.
- **The level once at the init**, the CPU's best (0758's `TailReadLevel`). TEST ONLY key `model_direct_stream`
  (`[composite]` or `VPSHELL_MODEL_DIRECT_STREAM`): unset / `auto` / `1` = the default above; `0` = memcpy everywhere
  (the read before 0878: the A/B's base); `sse41`, `avx2` = that level on write-combined memory (at most the CPU's best);
  `all` = streaming loads on every direct map, cached ones too (step 1's literal form); `verify` = as `all`, and every
  direct read read again with memcpy into a 4 KB stack buffer and compared (`direct_diff`). A bad value is a CONFIG ERROR
  line and auto. The 0758 parse is shared (`StreamKey`); `model_tail_stream` is unchanged.
- **Counters** in `modelfilter 1s:` / `totals:` after `tail_diff`: `map_direct_wc` (direct maps on write-combined or
  uncached memory), `direct_kb` (bytes read from the driver's pointer by direct maps), `direct_ms` (the direct maps' whole
  Unmap work, inside `copy_ms`, from the same two clock reads: no extra `QpcNow`), `direct_read` (the level; `/all` with
  `all` or `verify`), `direct_vq`, `direct_vkb`, `direct_diff`. Lines logged once: `model_filter: direct read: <level>
  (this CPU: <best>); ...` at the first Present, and `model_filter: direct maps: the first write-combined/uncached one:
  protect 0x...` / `the first cached one: ...` at the first direct map of each kind, so a player's report shows which
  memory its driver hands out.
- **No VP64Options key** (D255): the same bytes, nothing added; the switches are TEST ONLY diagnostics. The server's input
  does not change, so rule A does not apply. A CPU without SSE4.1 reads with memcpy as before.

### 9.2 Bench `--directread` (workstation, 2026-11-28 17:05, RTX 4080, CPU avx2; an indication: other teams' builds ran) `[L]`

`unit_filter_host.exe --directread 300` (`shell/tests/unit_filter_host.cpp DirectReadBench`): each direct kind written
whole by the host in the map, then `[0, n)` read at each level into a guarded destination (doff 0 and 8), 300 rounds,
the read timed by TSC. **72 cases, every read equal to memcpy's and to the host's bytes, nothing written outside the
destination.** `perf/evidence/0878/directread-ws-2026-11-28.txt`.

| Kind (median ns, doff 0) | protect | memcpy | sse4.1 | avx2 |
|---|---|---|---|---|
| constant buffer 256 B, WRITE_DISCARD | 0x4 (cached) | 24 | 156 | 150 |
| constant buffer 352 B | 0x4 | 51 | 156 | 155 |
| constant buffer 4 KB | 0x4 | 158 | 355 | 254 |
| constant buffer 64 KB | 0x4 | 1,879 | 4,261 | 2,556 |
| vertex buffer, NO_OVERWRITE, 256 B written and read | 0x404 (write-combined) | 24 | 142 | 134 |
| same, 4 KB | 0x404 | 11,900 | 835 | 497 |
| same, 64 KB | 0x404 | 181,796 | 12,414 | 8,925 |
| same, 256 KB | 0x404 | 739,779 | 48,811 | 38,651 |
| vertex buffer, WRITE_DISCARD, 4 KB / 64 KB / 256 KB | 0x404 | 10,979 / 185,649 / 704,868 | 976 / 14,685 / 54,080 | 777 / 7,577 / 35,288 |

- **VirtualQuery tells the two memories apart on NVIDIA** `[L]`: the constant buffers are `PAGE_READWRITE` (0x4), the
  dynamic vertex buffers `PAGE_READWRITE | PAGE_WRITECOMBINE` (0x404). One call costs 0.6-20 us (larger with more
  regions in the process: the 7 MB rename ring of the discard maps), so it is cached, never made per map.
- **A small write-combined read straight after the CPU wrote it is fast with memcpy on this Intel CPU** (24 ns for 256 B):
  the loads are served while the lines are still in the core's write-combining buffers `[I]`; the `MFENCE` first drains
  them (134-142 ns). From 4 KB on the streaming read is 14-24x faster. The fork #13 player's direct maps cost about
  3.5 us each for about 370 B (1.5 MB over 4,050 maps a present) `[L: their counters]`: their reads are not served that
  way, which is where the streaming read pays `[I]`.

### 9.3 Same bytes in the stand-in `[L, workstation RTX 4080, 2026-11-28 17:0x-17:2x]`

`shell/tests/test_unit_filter_tailread.py` (14 new cases beside 0758's 9): the offline bench at 40 rounds (9.2's checks),
then the model stand-in (test_model_filter.py's host, `--map-check`: the driver's buffers checked against what the host
wrote) with `model_direct_stream` unset, `0`, `sse41`, `avx2`, `all`, `verify` and a bad value, crossed with
`model_map_cache` 1 / verify / 0 and the map patterns whole, noover (WRITE_NO_OVERWRITE only), split and def (the deferred
context's maps). Each run: the drops and records as before, `rec_diff` 0 with cache verify (every record read equal to the
direct path's memcpy copy), with key verify `direct_diff` 0 and `direct_vkb` = `direct_kb`, the level and mode named,
`direct_vq` between 1 and `map_direct`. What the stand-in's logs show on the RTX 4080: its constant buffers are
`protect 0x4` (read with memcpy by default), its vertex buffers' direct maps `0x404` (read with avx2); with
`model_map_cache=0` 18-32 of 37-51 direct maps are write-combined; 3-5 `VirtualQuery` calls a run. Checks, plain build:
test_unit_filter, test_model_filter, test_farm_guard and the tail/direct file, **139 passed** (314 s); ASan build, the
tail/direct file and test_model_filter, **81 passed** (214 s), no ASan report; the other tests that build the changed
sources (`tools/exebuild/compiled_by.py`: test_cpu_meshes, test_model_programs_table, test_landmark_box), **42 passed**.
On the final build (one `VirtualQuery` per buffer, commit 0d2c27c27) all seven files together: **181 passed** (331 s),
and under ASan the tail/direct file with test_model_filter **81 passed** (203 s), no ASan report.

### 9.4 The bench on the laptop's two adapters (quiet testbed jobs 20261128-172545-fc04 HD 630 and -172616-39a4 Quadro P3000, 17:25-17:26 EST, `undisturbed=True`) `[L]`

`perf/evidence/0878/laptop/directread-{hd630,quadro}-2026-11-28.txt`; i7-7700HQ, avx2. **72 cases each, every read equal.**

| Median ns (doff 0) | HD 630 protect | HD 630 memcpy / avx2 | Quadro protect | Quadro memcpy / sse4.1 / avx2 |
|---|---|---|---|---|
| constant buffer 256 B | 0x4 | 22 / 39 | 0x4 | 17 / 62 / 36 |
| constant buffer 4 KB | 0x4 | 114 / 164 | 0x4 | 122 / 302 / 206 |
| vertex buffer NO_OVERWRITE 256 B | 0x4 | 17 / 41 | 0x404 | 22 / 42 / 103 |
| vertex buffer NO_OVERWRITE 4 KB | 0x4 | 128 / 171 | 0x404 | 6,737 / 555 / 379 |
| vertex buffer NO_OVERWRITE 256 KB | 0x4 | 7,889 / 10,814 | 0x404 | 596,112 / 30,422 / 21,951 |
| vertex buffer DISCARD 4 KB / 256 KB | 0x4 | 104 / 7,864 (memcpy) | 0x404 | 7,446 / 588,999 (memcpy), 397 / 22,055 (avx2) |

- **The integrated GPU's driver hands out cached memory for every kind, and says so** (`protect 0x4`): the default reads
  it with memcpy, the fastest there. The discrete NVIDIA GPU's dynamic vertex buffers are `0x404`, its constant buffers
  `0x4`, as on the RTX 4080. 0867 6.1's 80x between the two adapters is this protection flag `[L]`.
- `VirtualQuery` costs 1.3-42 us a call on this CPU (the most where the 7 MB rename ring makes many regions) `[L]`: the
  composite keeps its answers (9.1) and counts its calls (`direct_vq`).

### 9.5 Live: the verify job on the laptop `[L, laptop Quadro P3000, testbed job 20261128-172748-d6fe, 2026-11-28 17:28-17:33 EST]`

`series0878.sh` arm V: 0.1b5h1's layout (server, x64 DLL, proxy, the shipped composite ini, purity.tsv) with the h1+0878
composite (`mksrc_h1.sh`), VP 5.5 copy tb1-55, VP55-HUGE_0350-B, every quality option High, AA off, vsync off,
`model_direct_stream=verify`, `model_map_cache=verify`, `model_tail_stream=verify`; restored by hash (rc 0).
- **Same bytes** `[L]`: 4,339,381 direct maps, **1,088,097 KB read by streaming loads and again by memcpy, `direct_diff`
  0**; `rec_diff` 0 over 1,583,672 KB of record reads, `verify_bad` 0 over 924,436 KB forwarded, `late_pages` 0,
  `place_miss` 0, 5,821 frames published.
- **Every direct map on this NVIDIA GPU is cached memory** (`map_direct_wc` 0; the first one `protect 0x4`, a 9,968 KB
  region): about 750 maps and 190 KB a present (about 250 B each) in game `[L]`. So on NVIDIA the default reads them
  with memcpy exactly as before 0878; only the classification is new.
- **The first classification (a per-region cache, 16 regions a context, emptied every second) missed about 14 times a
  present** (`direct_vq` 467-808 a second at 36-59 presents a second, 5 contexts) `[L]`: at 1.3-42 us a call (9.4) up to
  about 0.1-0.5 ms a present. Replaced the same day by one `VirtualQuery` per buffer and context (`DirectIsWc` on the
  shadow), which this job did not run; the job of 9.6 did.

### 9.6 Live: the verify job on the final build `[L, laptop, testbed job 20261128-174119-2a43, 2026-11-28 17:41-17:46 EST]`

The same arm V as 9.5 on the build with one `VirtualQuery` per buffer (commit 0d2c27c27's composite diff on h1; the
composite of 9.7's sets):
- **Same bytes**: 4,272,427 direct maps, **1,071,300 KB read both ways, `direct_diff` 0**; `rec_diff` 0 over 1,570,860 KB,
  `verify_bad` 0 over 907,796 KB, `late_pages` 0, `place_miss` 0, 5,717 frames published; restored by hash (rc 0).
- **`direct_vq` 16 for the whole run** (0 a second in game), against 467-808 a second in 9.5. The direct maps' Unmap
  work over the run fell from 5,279 to 1,857 ms (both with every read done twice by verify): the region cache's misses
  had cost about 0.6 ms a present on this laptop `[L: the two runs' totals; I: that the rest is equal]`.
- Over the 1.5 GB of the two live verify jobs and the stand-in, no byte has differed.

### 9.7 The two timed sets `[L: oldpc and laptop, 2026-11-28; quiet headed testbed jobs, one at a time]`

**Method** (`perf/evidence/0878/series0878.sh`, `an0878.py`): each job is `job_m1440.py --arm idle` on the host's VP 5.5
copy tb1-55 with VP55-HUGE_0350-B at the load's view, every quality option High, AA off, `WaitForVSync` 0, the 60 s idle
window (no input), statistics logging and AI logging as job5043 sets them; the layout is 0.1b5h1's payload by SHA-256 with
the h1+0878 composite (9.6's build) and the shipped composite ini; every job restored by hash and `provision.py verify`
rc 0. The arm is the composite's key in the job's environment: `D0`/`N0` = `VPSHELL_MODEL_DIRECT_STREAM=0` (memcpy on
every direct map: the read before 0878), `DA`/`NA` = no key (the product default); `N*` also
`VPSHELL_MODEL_MAP_CACHE=0`. Per job, the composite's `modelfilter 1s:` seconds inside the idle window are summed and
divided by the lockstep CSV's presents in them; E and interval are the CSV's means over the window (0754's definitions).
Arms by launch means, Welch 95 %. Foreign load 0.14-0.29 cores (`undisturbed=False` in every job: the owner's logged-on
session, D64); runs by job ids in `perf/evidence/0878/series/`.

**Set 1, NVIDIA not worse: oldpc, RTX 2080, ABBA x 3 (`D0 DA DA D0 ...`), 6 jobs an arm, 17:45-18:46 EST, grade A**

| At rest, per present | D0 (memcpy) | DA (default) | DA - D0, Welch 95 % | detectable |
|---|---|---|---|---|
| copy at Unmap `copy_ms` | 0.2020 (sd 0.0007) | 0.1999 (sd 0.0027) | **-0.0021 [-0.0165, +0.0123]** | 0.029 |
| the direct maps' share `direct_ms` | 0.1476 (sd 0.0007) | 0.1467 (sd 0.0015) | -0.0009 `[I: about +-0.0016]` | |
| direct maps / KB / write-combined | 821 / 205.8 / 0 | 822 / 205.9 / 0 | | |
| `direct_vq` a present | 0 | 0 | | |
| E | 4.188 (sd 0.014) | 4.170 (sd 0.029) | -0.019 [-0.050, +0.013] | 0.063 |
| interval | 6.131 (sd 0.061) | 6.161 (sd 0.031) | +0.030 [-0.036, +0.096] | 0.132 |

- **Not worse, and by construction** `[L; C]`: every direct map on this NVIDIA GPU is cached memory (`map_direct_wc` 0,
  as on the laptop, 9.5), so the default reads them with memcpy as before; the classification costs one `VirtualQuery` per
  buffer at the start and nothing after. No difference was detected at 0.03 ms (copy) and 0.06 ms (E). (The
  script's Welch line for `direct_ms` printed nan, not looked into; the bound in the table is by hand: se 0.00068,
  Welch df about 7, t 2.365.)

**Set 2, the AMD stand-in: the laptop, Quadro P3000, `model_map_cache=0` (every map direct, the dynamic vertex buffers
read from the driver's write-combined memory), ABBA x 2 (`N0 NA NA N0 N0 NA NA N0`), 4 jobs an arm, 17:47-18:35 EST,
grade B (4 an arm)**

| At rest, per present | N0 (memcpy) | NA (default) | NA - N0, Welch 95 % | detectable |
|---|---|---|---|---|
| copy at Unmap `copy_ms` (= `direct_ms`: every map direct) | 1.733 (sd 0.062) | 0.499 (sd 0.011) | **-1.234 [-1.334, -1.135]** | 0.20 |
| direct maps / KB / write-combined | 758 / 380.6 / 3 | 758 / 380.3 / 3 | | |
| E | 11.40 (sd 0.27) | 10.28 (sd 0.30) | **-1.12 [-1.63, -0.60]** | 1.03 |
| interval | 16.27 (sd 0.41) | 15.84 (sd 0.33) | -0.43 [-1.11, +0.25] | 1.36 |

- **Why it moved** `[L counters; I mechanism]`: of the 758 direct maps a present, 3 are the instance and vertex buffers
  the cached map would have staged (write-combined, about 190 of the 380 KB); the other 755 are cached constant buffers,
  read with memcpy in both arms. Those 3 maps' memcpy read is about 1.2 ms (about 155 MB/s, the uncached rate of 7.1 and
  1.6); with `VMOVNTDQA` it is a few tenths of a ms. The copy falls by 1.23 ms, and E by about the same (-1.12): the EXE
  sets these frames' E; the interval does not move significantly, as in 0758 (8.4) the laptop's frames wait for the server.
- This is the nearest local form of fork #13's case (direct maps from write-combined memory), not AMD's: there 4,050
  small maps a present were write-combined (about 370 B each), here 3 large ones are.

### 9.8 Not verified

- **AMD: nothing here measures an AMD GPU.** The project has none (workstation RTX 4080, oldpc RTX 2080, laptop Quadro
  P3000 and HD 630). What AMD's driver hands out for constant buffers and whether `VirtualQuery` reports it as
  `PAGE_WRITECOMBINE` / `PAGE_NOCACHE` is inferred `[I]` from the rate in fork #13's report (104 MB/s) and from Windows
  mapping every vendor's CPU-visible allocations through the same kernel path; on NVIDIA and Intel the flag matched the
  measured rate in every case (9.2, 9.4). If AMD's memory were write-combined but not flagged, the default would read it
  with memcpy as before: no gain, no loss. `model_direct_stream=all` would then be the test (step 1's literal form).
  The player's next diagnostic report settles it: the line `model_filter: direct maps: the first write-combined/uncached
  one: protect 0x...` and the counters `map_direct_wc`, `direct_ms`, `copy_ms` (acceptance (6): `copy_ms` under 1.5 ms a
  present).
- **The expected AMD gain** `[I]`: 4,050 maps of about 370 B (6 lines) each; streaming loads fill a line per bus read
  where memcpy's 16-byte loads make about 23 uncached reads, plus a fence per map (100-130 ns on Intel, 9.2). Roughly
  14 ms -> 2-4 ms a present; whether it reaches 1.5 ms is not known. If not, the ticket's step 2 (a cached staging for
  write-combined constant-buffer maps, forwarded whole) is next; it changes the bytes the GPU reads in a map's unwritten
  part, so it needs the MC's word (as route G of 7.3).
- Small write-combined maps read right after the CPU wrote them are slower with the fence on Intel (256 B: 24 -> 134 ns,
  9.2). Not seen live on NVIDIA (no such direct maps there); on AMD the report's 3.5 us a map says the memcpy read is not
  served from the write-combining buffers there `[I]`.
- The workstation (RTX 4080) live series was not run (no workstation timing for this ticket); the oldpc set stands for
  NVIDIA. A CPU without SSE4.1 or without AVX2 was not run live (the levels ran offline and in the stand-in).
- A moving camera was not timed (the idle window only); the direct maps are per draw and do not depend on the tail.

## 10. Ticket 0876 step 0: the 2.1 ms of head + tail split by part (impl-0876, account B, 2026-11-28)

The ticket's figure (frame-rate-1440p-vsync.md 4.2, the workstation's Large T200 at rest, beta 5): head 1.53 + tail 0.56 =
2.1 ms, called "the patch's own EXE-side work". This section splits it with the timers beta 5 already has.

### 10.1 What each stretch holds `[C: shell_composite.cpp, unit_filter.cpp at 5105e4f95]`

Per present N, on the definitions at the top of this file:

- **head = pub(N) - present(N-1)**, in two parts the probe separates (`t_prev_ret` is stamped in `Do_Present` after the
  real `Present` returns):
  - **hook + Present** = ret(N-1) - present(N-1). `OnPresent`'s work in this order: the camera read, the farm guard, the
    probe row, the height-field tap, the bake tap (off), the water, overlay, decal, shadow, ice and cut taps, the forest
    tap (off), the fog mask for the EXE's models, the landmark box, the unit/model filter's latch and the **model
    publication** (`Publish`: `MapViewOfFile` of a 4 MB slot, a header, four `memcpy`s of the frame's draws, rows,
    constants and targets, an FNV-1a hash of the whole image, `UnmapViewOfFile`, the control block), `LkTapsDone`
    (`SetEvent`), the stats; then the real `Present` call.
  - **return -> UpdateViews** = pub(N) - ret(N-1): the EXE's message pump and its frame up to `UpdateViews` (where the
    camera is published). The patch's code there is the proxy's EXE->DLL calls and the publish itself (5 us).
- **tail = present(N) - max(ins, wait1)**:
  - **take** = t_ins_end(N) - max(ins, wait1): the composite's take and draw of the server's picture at the insertion;
  - **after** = present(N) - t_ins_end(N): every list the EXE executes after the scene clear (its 3D lists and the
    interface), each through the composite's `ExecuteCommandList` hook (the model tap's `Place` on the 3D lists).
- The composite's own timers: `publish_ms` (the publication, inside hook + Present), `copy_ms` (the copy at Unmap with
  its forward, inside E), `draw_ms` (the model tap on the recording threads, not the main thread), `pacing self_us`
  (the instruments), `cam_us_mean`, `uv_us_mean`.

### 10.2 Results `[L]`

oldpc (i7-6700K, RTX 2080, 1920 x 1080 at 60 Hz, visible window, vsync OFF, every option High), tb1-55, VP 5.5, EXE
build of the copy, save VP55-HUGE_0350-B at the load's view, the 60 s window at rest; beta 5 (0.1b5) as laid by
`mkship_m1440.sh` (composite `a0435a2e...`, server `5bda9674...`; `ring_sync=fence`, exact lockstep). Launch means,
t 95 %, ms per present:

Jobs 2026-11-28 16:44-17:44 EST, order P N N P P N (`series0876.sh`; the two failed N jobs of 9.5 not counted), every
one rc 0, restored by SHA-256 (`restored_equal_before` true), the quiet proof `alone=True` (foreign cores 0.15-0.20).
P = the shipped ini; N = decal, shadow, ice, water and cut taps, the fog mask for the EXE's models and the landmark box
off (the overlay tap stays: 9.5). `oldpc-an.txt`:

| stretch | P (n = 3) | N, taps off (n = 3) | N - P (Welch 95 %) |
|---|---|---|---|
| **head** | **1.133 [+-0.005]** | 1.134 | +0.001 [+-0.018] |
| - hook + Present | 0.504 [+-0.005] | 0.498 | -0.006 [+-0.007] |
| -- the model publication (`publish_ms`) | **0.367 [+-0.007]** | 0.380 | +0.013 [+-0.009] |
| -- the rest: the taps, the farm guard, the filter latch, the stats, the real Present call | 0.137 [+-0.003] | 0.117 | **-0.020 [+-0.003]** |
| - return -> UpdateViews | 0.629 [+-0.003] | 0.637 | +0.007 [+-0.022] |
| **tail** | **0.309 [+-0.002]** | 0.321 | +0.012 [+-0.003] |
| - take (the composite's take and draw) | 0.023 [+-0.001] | 0.023 | 0 |
| - after (the EXE's lists after the scene clear, through the hook) | 0.286 [+-0.002] | 0.297 | +0.011 [+-0.004] |
| head + tail | 1.442 [+-0.005] | 1.455 | +0.013 [+-0.017] |
| E / wait / interval | 4.160 / 0.455 / 6.067 | 4.138 / 0.330 / 5.931 | |

Stock's whole frame in the same place on the same day: 5.414 [+-0.021] ms (m1440's S0, n = 3). m1440's three P0
launches (14:36-15:33, the same layout) give the same split to 0.01 ms (`existing-an.txt`): head 1.132 = 0.503 + 0.629,
tail 0.309 = 0.023 + 0.286, publication 0.367. Instruments 0.001, camera read 0.0005, the UpdateViews publish 0.005 ms a
present.

The workstation's Large T200 and huge T350 at rest (lead-0686's m1440 window-tier launches, read again with no new
run; that series had no probe, so hook + Present and return -> UpdateViews, take and after are not separated there):

| save | head | of it the publication | tail | E | wait | interval |
|---|---|---|---|---|---|---|
| Large T200 (n = 3) | 1.533 [+-0.099] | **0.665 [+-0.043]** (43 %) | 0.564 [+-0.039] | 4.981 | 1.951 | 9.037 |
| huge T350 (n = 2) | 1.252 [+-0.176] | 0.434 [+-0.085] (35 %) | 0.392 [+-0.120] | 4.063 | 1.181 | 6.895 |

The EXE->DLL calls at rest (oldpc P0, the proxy's per-method seconds over the whole run times the calls per frame in the
window): about 20 crossing calls a frame, about **0.06 ms a frame** `[I: whole-run mean time per call]`, most of it
`rt:LockSync` (9.9 a frame, 2.4 us each) and `ICvGame1::Update` (0.04 a frame, 359 us).

### 10.3 Reading

1. **Most of head + tail is the EXE's own frame, not the patch's code** `[L split; I for stock's share]`. On oldpc's
   1.44 ms: return -> UpdateViews 0.63 ms and the lists after the scene clear 0.29 ms are work stock's frame has too
   (0754's stock-like arm on the workstation at rest: 0.62 and 0.15 ms, 6.2). The patch's code inside them is small:
   the EXE->DLL calls about 0.06 ms a frame `[I]`, and the `ExecuteCommandList` hook on the later lists (`Place`), not
   timed in beta 5 (at most the 0.1-0.2 ms excess of `after` over stock-like `[I]`). The composite's take and draw at
   the insertion is 0.023 ms on the CPU.
2. **The model publication is the one large part of the patch's own work, and it grows with the models drawn** `[L]`:
   0.37 ms on oldpc's huge save, 0.43 ms on the workstation's huge save, **0.67 ms on the workstation's Large T200 (43 %
   of its head)**. It is `Publish` on the main thread (9.1): a map and unmap of a 4 MB slot view per present, four
   copies, and an FNV-1a hash of the whole image.
3. **The Present hook's taps cost 0.020 [+-0.003] ms a present at rest on the main thread** `[L]` (six taps, the fog
   mask for the EXE's models and the landmark box together). Moving them off the main thread can save at most that much
   at rest. Not measured while the camera moves (the water, decal and cut taps work on change).
4. What is left in N's hook + Present (0.117 ms) is the real Present call, the farm guard, the overlay tap, the filter
   latch, `LkTapsDone` and the stats. The stock-like `pres->ret` on the workstation was 0.20 ms (beta 4, 6.2), so most
   of it is the Present call `[I]`.
5. **For step 1 and the ticket's target** `[I]`: on the workstation's Large T200 the movable patch-own parts are the
   publication (0.67 ms), the taps (about 0.02-0.03 ms) and some of the tail's excess over stock-like (0.56 against
   0.15 ms, the hook's `Place` on the later lists, not split). Taking the publication off the main thread is worth
   about 0.6 ms of head there; the 1 ms target needs the tail's `Place` work too, and that first needs a timer in
   beta 5's `ExecuteCommandList` hook. The taps are not worth a move for the frame at rest.
6. N's side effects: its publication is 0.013 ms longer and its `after` 0.011 ms longer than P's (the fog mask and the
   landmark box off change which models the EXE draws and taps `[I]`); its wait is shorter (the server draws no water,
   decals, shadows or ice).

### 10.5 Two traps met on the way `[L]`

- **`overlay_tap=0` ends the game on purpose.** The server's fog needs the overlay pair, so with the tap off it writes
  `server-fatal` code `render-fog` ("render_fow=1 needs the overlay pair (the mask shares its window), but the overlay
  tap is OFF") and ends the game (job `20261128-165141-97b1`, 16:54). `srv_fow_scene.cpp` does it by design (D118).
  The decal, shadow, ice and cut taps only log a LOUD line when off. A diagnostic arm keeps the overlay tap.
- **capture_job's in-game wait polls a closed game until its 1500 s timeout.** In that job the game had ended at 16:54,
  and the loop kept polling ("Lua channel silent") until 17:17, then restored cleanly. That cost 23 min of oldpc.
- Beta 5's shipped `shell_composite.ini` has no `landmark_box` line (the code's default is 1). `job0876.py` appends the
  key to the ini's only section.

### 10.4 Not verified

- No stock-like probe arm on oldpc. Which part of return -> UpdateViews, the Present call and `after` stock's own frame
  has too is taken from 0754's workstation `stockp` at rest (beta 4: return -> UpdateViews 0.62, `pres->ret` 0.20,
  `sc->pres` 0.15 ms, section 6.2) `[I]` for this build and machine.
- The publication's parts (map, copies, hash, unmap) are not timed apart: one timer covers `Publish`. The frame image's
  size is not logged.
- `Place` and the other `ExecuteCommandList` hook work inside `after` are not timed in beta 5 (M1's diagnostic timers
  only).
- The overlay tap could not be switched off (9.5): its cost stays inside N's hook + Present.
- Moving camera: not run (the frame at rest only, as the ticket's target).
- The workstation Large T200 split is by the CSV and the counters only (no probe in that series), and the workstation was
  not timed for this ticket (D106). oldpc ran the huge save only.
- No screenshots were taken (the jobs record none).

(Copied at 0878's merge from perf/evidence/0876/README.md section 9, renumbered 10.)

## 11. Ticket 0898: the composite's log lines leave the EXE's main thread (impl-0898, account B, 2026-11-28)

**Cause (from 5076 step 2a, `[L]` w1964, EXE 4390913, c5h-c, C: under heavy write load, 2026-11-28):** the stall
sampler's 45/45 main-thread samples of a 0.278 s EXE frame lay in KERNELBASE `WriteFile` under the CRT's
`write_text_ansi_nolock`, under a composite log line; the composite log's own next line came 0.275 s late. `[C]` before
0898, `shell_composite.cpp` `Log()` wrote and `fflush`ed every line on the calling thread under `g_logLock`, and the
per-interval `stats` line (and every other line of `OnPresent`) is written from the EXE's main thread. Any slow or busy
disk put its wait into a frame. Evidence and readers: 5076's ticket ("Step 2a results", "FOLLOW-UP DRAFT"),
`server/evidence/0042/5076/stall5076.py` and `logburst_w196.py` (on 5076's branch).

### 11.1 What changed `[C: shell/composite/log_queue.h, shell_composite.cpp on branch task-0898-composite-log-queue]`

- `Log()` formats on the caller as before (same stamp, same text, at most 2047 characters, then `\n`) and copies the line
  into a pending buffer (512 KB, fixed, allocated at load) under an SRW lock that is held only for that copy or a swap,
  never across a write. A full buffer counts the line as dropped and returns: no caller waits for the disk.
- One writer thread (started in `DllMain` after the log opens) wakes on the first line into an empty buffer (or every
  100 ms), takes `g_logLock` (now the file's lock), swaps the pending buffer with its own, writes it, writes one
  `LOUD: log: N lines (B bytes) dropped over T ms ...` line when lines were dropped since its last write, flushes, and
  releases the lock. A write of 50 ms or more gets a `log writer: a write of N lines took X ms` line (at most 16, then
  one "more slow writes are not logged").
- A line that contains `LOUD:` is written by its own thread under `g_logLock`, after everything queued (the order
  stays), and flushed before the caller goes on: such lines cost what every line cost before 0898.
- The exit paths: `VPShell_FlushTotals` (the proxy's `Fatal` calls it before `TerminateProcess`) and
  `DLL_PROCESS_DETACH` take `g_logLock`, switch the queue to final (every later line synchronous; the writer stops),
  write what is queued, then their own lines, then one `log writer: at the end (why=...)` line with the counters (lines
  queued, written by the writer, written by their own thread, dropped and episodes, queue peak, writes, slow writes, the
  slowest). The queue lock is taken there with a bounded try (a thread ended inside a copy would hold it).
- What can still be lost: on a hard crash that neither path sees, the lines queued since the writer's last wake (it is
  woken at once; normally microseconds to a write's length). `g_logLock` held by a writer that the process's end killed
  mid-write: nothing more is written at `DLL_PROCESS_DETACH`, as before 0898.
- Test seam, TEST ONLY (environment, never set by the product): `VPSHELL_LOG_TEST_DELAY_MS=N` sleeps N ms before every
  physical write (the writer's batch or a synchronous line) with `g_logLock` held, as a slow `WriteFile` does;
  `VPSHELL_LOG_TEST_SYNC=1` starts no writer (the composite before 0898).
- Header only (`log_queue.h`, included by `shell_composite.cpp`): no builder changes. The design is the server's log
  writer (`srv_render_common.cpp`, ticket 5054) reduced to one file and a byte buffer.
- Not changed (other file writes, checked for their thread `[C]`): `LsFlush` / `LkFlush` (the lsprobe and lockstep CSVs)
  run on the composite's control thread; `PcFlush`'s pacing lines too. `overlay_tap.cpp`'s trace (flushed every
  250 ms), `fow_models.cpp`'s and `farm_guard.cpp`'s traces were outside this ticket's files: which thread writes them
  is not checked here `[I]`.
- DLL_PROCESS_DETACH runs after the process's end has killed the other threads. When the writer died inside a write it
  holds `g_logLock` (and maybe the CRT's lock of the file), so the old `TryEnterCriticalSection` gave up and the exit
  lines were lost. Since 0898 the composite then writes the queue's rest and every later line by the file's OS handle
  (`WriteFile` at the end of the file, `\r\n` as the CRT's text mode writes), with one line saying so; the batch the
  writer had in flight may be missing or cut. Under the test seam (writer in a 300 ms write most of the time) this path
  ran at every exit `[L]`.

### 11.2 The stand-in test `[L: workstation, stand-in test_host.exe, 2026-11-28 22:38-22:39 EST, other teams' builds running]`

`shell/tests/test_log_queue.py` (3 cases, 33 s; build F:/c5-64bit-work/0898/shell-build from 1725de552): stats lines
every 200 ms (`stats_ms=200`), vsync 0, `--fake-exe`, the seam `VPSHELL_LOG_TEST_DELAY_MS=300` from the first stats line
on. The first stats row (the hooks' start) and the second are not judged.

| Arm | stats rows judged | ft_max of the rows | Writer counters at the end |
|---|---|---|---|
| writer + 300 ms writes | 34 | max 1.8 ms, median 0.4 | 332 queued, 327 by the writer, 8 own thread (LOUD), 0 dropped, peak 12.7 KB, 84 writes, 24 slow, slowest 314 ms; end lines by the file's handle |
| no writer (`VPSHELL_LOG_TEST_SYNC=1`) + 300 ms writes | 5 | 1,848-2,151 ms (every row) | 136 lines by their own thread |
| writer, no seam | 36 | max 3.8 ms | 315 queued, 314 by the writer, 7 own thread, 0 dropped, slowest write 4.1 ms |

So the seam reproduces 5076's stall without the writer (each 200 ms interval carries about six main-thread lines, each
300 ms: 1.85-2.15 s frames) and the writer removes it (no frame over 1.8 ms while every write takes 300 ms). Each
thread's lines come in their order and no stats line is written twice (the test checks both).

The ticket's other "fails before" check, `stall5076.py --check` and `logburst_w196.py` re-run on w1964's raw logs, could
not be run: the raw logs (C:/c5-64bit-work/0042/w196/) were removed at 5076's merge (dispatcher-B #21780, 2026-11-28
22:4x). Their recorded result stays the before: `server/evidence/0042/5076/tables/logburst_S5076p-w1964.txt` (main
7ce098343): one main-thread delay of 0.275 s after a stats line, the 0.278 s stretch at frame 3345. w1964's original run folder on the test copy c5h-c (Logs/VP64/run/20261128-215228-52612-1, copied to
F:/c5-64bit-work/0898/w1964/) holds no shell_composite.log: W196's launches wrote it to their out folder under the removed
w196/, and c5h-c's Logs/ holds no composite log of 2026-11-28 `[L]` (impl-0898 #21789).

### 11.3 Product path, live `[L: workstation, c5h-55-a (mods55, EXE 26577625, on F:), 2026-11-28 23:01-23:12 EST, F: busy with other teams' work]`

Layout: lay.py prep of this branch's server build (F:/c5-64bit-work/0898/server-build, 5.5 pins 8459e414d, no LTO) and
shell build (composite ddacbdf9...), helper on, the beta's `[Renderer]` set; driver `shell/frame/evidence/0898/smoke_0898.sh`,
reader `check_0898.py`.

- **r1 (the game at its main menu, about 10 min):** the front end refused the copy's `C5H-VP8P-HUGE_0350`
  (`CanLoadSavedGame = 4`, the save needs mods that are not installed: not a VP 5.5 save), so the game sat at the main
  menu with the composite and the server up. On the busy F: the writer logged 16 slow writes (then "more ... not logged"),
  the slowest five 147, 218, 327, 436 and 468 ms. The stats lines of the same span: 610, ft_max median 33.8 ms, p90 34.4
  (the 30 fps cap); one interval over 150 ms, the start's first one (2 frames, 2,200 ms, at 23:02:09, before the first
  slow write at 23:02:20). Before 0898 those writes were on the thread that logged, the stats line's thread being the
  EXE's main thread. No end line: the harness's stop ends the process by terminate, so neither DLL_PROCESS_DETACH nor
  VPShell_FlushTotals runs (lines still queued then are lost; before 0898 every line was on disk when the terminate came).
- **r2 (in game, 23:13-23:20):** a copy of `C:/c5-64bit-work/keep/vp55-saves/HI-KIT-MEDIEVAL-LARGE-55-T200` (VP 5.5,
  Large, turn 200), mods cp, vp, eui; load, settle, key pans, wheel zooms, about 50 s of drags, the harness's stop.
  1,451 composite lines, 0 dropped, 2 LOUD lines (both at the load's end, written synchronously). The writer logged 16
  slow writes, each of ONE line, of 258 to 1,466 ms (352, 333, 1083, 1025, 547, 339, 1466, 669, 739, 785, 1442, 402, 511,
  977, 825, 258 ms), then "more ... not logged": on that F: every composite line written from the EXE's main thread before
  0898 could have held a frame that long. In-game EXE frames over 150 ms still came (9 stats intervals of 156-1,531 ms
  after the load); none overlaps a composite write, and the lockstep wait in those seconds stayed under 15 ms, so they are
  the EXE's own (its other logs are on the same busy F:; not sampled) `[I]`. A second driver ran in parallel for these
  3 min (the r1 driver's children, see the trap below), doubling the inputs: an indication, not a timing series.
- **Trap `[L]`:** TaskStop of a background `bash script.sh` stops the wrapper only; the script's children (here the
  ingame loop) go on, and a script file edited while bash runs it is read at shifted offsets: r1's driver went on into
  r2's game and ran one broken line of its end phase (exit 127, no effect). Stop drivers with a stop file
  (EFFECTIVENESS 7), never edit a running driver.

### 11.4 Not verified

- No stall sampler run on the product path (5076's sampler; the MC allowed it for 5076's series only): that no EXE frame waits on a
  composite write is shown by the code `[C]` and the stand-in seam test, not by stacks of the live game.
- The hard-crash and harness-terminate paths lose the queued lines (normally the last few ms; under a slow disk the lines
  queued behind the write in flight); a proxy `Fatal` and a normal exit write them (`VPShell_FlushTotals`, DETACH).
- Other main-thread file writes of the composite's sibling files (`overlay_tap.cpp` trace, `fow_models.cpp`,
  `farm_guard.cpp` traces) were not checked for their thread (outside 0898's files).
- No NVIDIA frame series before/after: the hot path changed from a write+fflush per line to a copy under an SRW lock;
  the stand-in's frames with the writer and no seam stay at 0.2-3.8 ms ft_max (no before arm without the seam was run).

## 12. Ticket 0876 step 1: the model publication leaves the Present hook (impl-0876s1, account B, 2026-11-29)

Step 0 (section 10) found the model publication (`Publish` in `unit_filter.cpp`) to be the one large part of the patch's own
work in the Present hook: 0.37 ms a present on oldpc's huge save, 0.67 ms on the workstation's Large T200. Step 1 moves it
to a worker thread and adds a timer for the tail's placement work. Marks as above.

### 12.1 What changed `[C: shell/composite/unit_filter.cpp, unit_filter.h, shell_composite.cpp on branch task-0876-step1-publication-off-present]`

- **The split.** `Publish` is now `PubPrepare` (main thread: the frame number `g_frameSeq`, the present count, the latched
  and wanted bits, the identity set's generation, key count, result and reads, the landmark box with its incomplete flag;
  the data section is created there once) and `PubWrite` (the slot's view mapped, the header, the four copies, the
  FNV-1a hash, the view unmapped, the control block under its seqlock: unchanged bytes and order). With
  `model_publish_async=1` (the default) the main thread swaps the frame's lists (`g_frame`) with the worker's
  (`g_pubList`; both keep their capacity, so no allocation per present), stores the job and sets the worker's event; the
  worker runs `PubWrite` under SEH (an exception turns the filter off as any detour's does). With
  `model_publish_async=0` (`[composite]` of `shell_composite.ini` or `VPSHELL_MODEL_PUBLISH_ASYNC`; not in the shipped
  ini) the main thread runs `PubWrite` in the hook as before 0876. A worker that cannot be created logs LOUD once and the
  main thread publishes. The worker: `CreateThread` with a 64 KB stack reservation at the first hand-off (not in
  `DllMain`).
- **The order the server relies on is kept.** (1) The taps-done mark (ticket 0713: `tapPresent` in the publish block and
  `<base>.Tap`) was set by `LkTapsDone` right after `UnitFilter_OnPresent`. It is now passed to
  `UnitFilter_TapsDone(LkTapsDone, g_camPresents)`, a count-down of two (the main thread after its last tap, the worker
  after its write): whichever ends last sets the mark, so a server that prepares at `<base>.Tap` finds this Present's
  model frame and every other tap written. (2) The composite waits for the worker (`UnitFilter_PublishJoin`) before it
  writes the next camera: at the top of `CamOnPresent` (the Present-path camera) and in `LkPublishAtUv` before
  `CamWriteBlock`. Without (2) a server could reach the next camera with `tapPresent` still equal to its prepared number
  and go straight to decide on the older model frame. `CloseFrameSection` also joins first (the worker's `LkTapsDone`
  uses `g_fs` and `g_fsTap`). The next `Publish` joins too (normally long idle by then).
- **Counters** (the "modelfilter" lines, before `progs`): `pub_async` (1 = the worker in use), `pub_async_n` (hand-offs),
  `pub_kb` (frame images written), `pub_main_ms` (the main thread's publication step: the Present's own `Place` of the
  immediate context's records, the hand-off, or the whole write with `model_publish_async=0`), `pub_join_ms` and
  `pub_join_waits` (the main thread's waits for the worker), `place_ms` and `place_n` (the `ExecuteCommandList` hook's
  model-record placements: `OnExecuteList`, the tail's part of the model tap, untimed before). `publish_ms` stays the
  time in the write wherever it ran.
- **Test seam:** `VPShell_ModelPublishWait` (an export of `shell_composite.dll`): the stand-in `unit_filter_host.exe`
  reads the tap right after its Present, so it waits there for the worker, as the EXE's next camera publish does.

### 12.2 Stand-in `[L: workstation, 2026-11-29 02:45-03:02 EST, other teams' builds and games running]`

`shell/tests/test_model_filter.py`, `test_unit_filter.py`, `test_cpu_meshes.py` on the branch's build (composite
`f0662712`): **122 passed** (16.6 min), among them `test_publication_on_its_worker_or_the_main_thread[default|1|0]` (one
new frame a Present with the same drops and checked records on both paths; `pub_async`, `pub_async_n`, the log lines;
`place_n` > 0) and `test_bad_key_values[model_publish_async-2-...]` (a CONFIG ERROR line, the default 1 kept). The host
reads each frame after `VPShell_ModelPublishWait`. A composite before 0876 has no such export: the host logs `publish
wait export absent` and reads as before.

### 12.3 oldpc: the timed set `[L]`

Arms, one composite (this branch), oldpc's visible window, vsync off, every option High, tb1-55, VP 5.5, the huge save
`VP55-HUGE_0350-B` at the load's view, 60 s at rest, `perf/evidence/0876/job0876s1.py` through
`perf/evidence/0876/series0876.sh` (`JOB=perf/evidence/0876/job0876s1.py STEP=1`): A = `model_publish_async=0` (the
publication in the hook), B = `model_publish_async=1`. Payload 0.1b5h1 (server, proxy, shipped ini) with this composite
(`perf/evidence/0878/mkship0878.sh`). Expected: hook + Present and head down by about the publication (0.37 ms) less the
hand-off; `pub_join_ms` near 0 (the worker ends well inside the 0.63 ms the EXE takes from the Present's return to
UpdateViews); E and the tail unchanged.

Jobs 2026-11-29 02:44-03:56 EST, order B A A B B A A B B A A B (job 1 was also the product-path smoke), all 12 rc 0,
quiet `alone=True` (foreign cores 0.39-0.46, `undisturbed=False` on every job, both arms alike), composite
`f0662712...` in both arms. `perf/evidence/0876/oldpc-s1-an.txt` (`an0876.py`, launch means, t 95 %, Welch for B - A):

| ms per present | A (main thread, n = 6) | B (worker, n = 6) | B - A (Welch 95 %) |
|---|---|---|---|
| **head** | 1.218 [+-0.010] | **0.838** [+-0.011] | **-0.380 [+-0.013]** |
| - hook + Present | 0.539 [+-0.006] | 0.158 [+-0.002] | **-0.382 [+-0.006]** |
| - return -> UpdateViews | 0.679 | 0.681 | +0.002 [+-0.010] |
| tail | 0.355 [+-0.002] | 0.364 [+-0.006] | +0.009 [+-0.006] |
| - after (the lists after the scene clear) | 0.326 | 0.334 | +0.008 [+-0.005] |
| E | 4.643 | 4.616 | -0.028 [+-0.074] |
| wait (for the server's frame) | 1.288 | 1.589 | **+0.301 [+-0.099]** |
| **interval** | 7.521 [+-0.063] | 7.425 [+-0.116] | **-0.096 [+-0.122]** (not significant) |
| `pub_main_ms` (main thread's publication step) | 0.385 | 0.006 | -0.379 [+-0.005] |
| `publish_ms` (the write, wherever it ran) | 0.385 | 0.409 | +0.024 [+-0.010] |
| `pub_join_ms` (main thread's waits for the worker) | 0 | 0.0002 | joins that waited: 0.2 % of the presents |
| `place_ms` (the `ExecuteCommandList` placements) | 0.243 | 0.247 | +0.004 [+-0.004] |
| frame image | 329 KB | 331 KB | +1.3 [+-3.8] |

Lockstep exact in every job (`exact` = `pub_uv` - 4, `older` 0, `none` 2 per run, both arms). The server's model tap
(`render: totals models`): every frame accepted, `refused=0 skipped=0`, the pairing `older`, `max_lag=1` in both arms: the
server draws the dropped models from the same Present's frame as before.

**Why the numbers moved** `[L for the stretches, C for the cause]`: the publication's 0.38 ms left the main thread's
Present hook (`pub_main_ms` -0.379 = hook + Present -0.382), so head is 0.38 ms shorter. On the worker the write is
0.024 ms slower (its lists were written on the main thread's core and are read from another). The joins almost never
wait: the worker ends within the 0.68 ms the EXE takes from the Present's return to UpdateViews. **The interval at rest
moves only -0.10 ms, within noise, because this layout is server-bound at rest:** the EXE now reaches the insertion 0.38
ms sooner and waits 0.30 ms longer for the server's frame (wait +0.301). The saving shows in the frame only where the
EXE's side is the longer one (the workstation's moving camera, section 6, and frames whose server part is short).
The tail's placement work is now timed: 0.243 ms a present over 49 lists, three quarters of `after`; it is step 2's
target (12.5).

This layout's frame differs from step 0's beta 5 set (interval 7.5 against 6.07 ms, wait 1.3 against 0.46, E 4.64
against 4.16): another payload (0.1b5h1's server and proxy) and main's composite, and the machine's foreign load 0.40
against 0.15-0.20. Not investigated here; only the arms of this one set are compared (COMMON 23).

### 12.4 Not verified

- The workstation (the ticket's Large T200 target of 1 ms less head + tail): not timed (D106: timing off the workstation;
  a window is the MC's). From step 0's 0.67 ms publication there, about 0.6 ms of head is expected to go `[I]`; with
  step 2's merge the target may be in reach `[I]`.
- A moving camera: not run (rest only, as step 0).
- The laptop and AMD: not run. The worker's cost on a 4-core CPU with the EXE's threads busy is not measured.
- `undisturbed=False` on every job (both arms): the testbed's disturbance check saw foreign load 0.39-0.46 cores; the arms
  alternated, so it is in both.
- The frame bytes are equal by construction (`PubWrite` is the old body with the job's fields) and by the checks (the
  stand-in's record check, the server's hash and bounds checks: 0 refused); no byte-for-byte comparison of one frame
  written both ways.
- The worker's exception path (SEH in `PubThreadMain` turns the filter off) and the thread-creation failure path are
  not exercised by a test.

### 12.5 Step 2, planned: the placement merge onto the worker (MC-B #22214: yes, a branch stacked on step 1) `[C for the code read; I for the gain]`

The step-1 timer shows the tail's model work: `OnExecuteList` (each `ExecuteCommandList` of the immediate context: `Place` of
the immediate context's records so far, then of the executed list's) at **0.245 ms a present over 49 lists on oldpc's huge
save at rest** (job 20261129-024441-5cb9), most of the tail's `after` (0.33 ms). `Place(l)` does two things:

1. `ResolveRefs(l)`: copies the instance-id and palette rows (skinned draws) and the deferred copies out of the shadow
   buffers (`ShadowFind(res, g_immCi)`). It must stay at the execution: a later Map of the same buffer in the frame
   replaces the shadow's bytes.
2. The merge into `g_frame`: `Grow` of the frame's arrays, a `memcpy` of the list's rows, the constants' dedup (for each
   constant of the list a `VPModelHash64` of its rows and a **linear search over every constant already in the frame**,
   `f.kh[j] == h && rows equal && memcmp`: O(constants in the frame x constants in the list)), the targets' merge and
   the draws' remap (`instRow`, `vsCb1`/`psCb1`, `target`, `order`).

Plan: with `model_publish_async=1` keep (1) at each `OnExecuteList` and at the Present's `Place(g_immList)`, and queue the
resolved lists in execution order (the immediate list handed over and `g_immList` set to null: the draw path makes a new
one on demand; deferred lists are owned already); at the Present hand the queue to the worker, which merges them into
`g_pubList` in order, then runs `PubWrite`, then frees them. The publish condition `g_frame.nd || ...` becomes the queue's
draw count. With `model_publish_async=0` nothing changes (the A arm stays the code before 0876). A hashed dedup (open
addressing on `kh`, rebuilt per frame; with linear probing and no deletions the first equal entry found for a hash is the
lowest index, so the chosen constant `j` and therefore the frame bytes equal the linear search's). Check: the stand-in
tests (the host checks every record against what it drew) and the server's own hash and bounds checks live; its own oldpc
A/B. Expected `[I]`: `after` lower by the merge's share of the 0.245 ms; the worker's time grows by it (it must still end
before the UpdateViews join, about 0.7 ms after the Present on oldpc: watch `pub_join_ms`).
Done in section 13 (2026-11-29). One correction to the reasoning above: a frame's constants are pairwise different (each
is added only after a search of all before it), so at most one entry matches. Any lookup that finds a match therefore
finds the linear search's `j`, and the "lowest index" argument is not needed.

## 13. Ticket 0876 step 2: the placement merge runs on the publication's worker (impl-0876s2 on account B, then impl-0876s2a on account A, 2026-11-29)

Step 1's timer (12.5) put the tail's model work at 0.245 ms a present over 49 lists on oldpc's huge save at rest. Step 2
leaves only the reference resolution at each `ExecuteCommandList`. It moves the merge (row copies, the constants' dedup,
the targets' merge, the draws' remap) to the publication's worker, with a hashed dedup. Marks as above.

**Result** (oldpc, grade A, 6+6, huge save at rest, 13.3):
- tail -0.141 [+-0.004] ms a present: the hook's placement went from 0.253 to 0.096 ms;
- head unchanged; the frame interval -0.10 [+-0.17] ms, not significant, because that layout is server-bound at rest;
- the frame bytes are the same (13.2's image-hash test, `merge_diff` 0 live).

**The server's pairing** (13.4, the MC's ask): no frame is drawn from a tap two Presents old while the camera pans or
zooms, in either arm. One such frame appeared at the load in B. The server now counts them (`lag2`).

Steps 1 and 2 together take 0.38 + 0.14 = 0.52 ms a present off the EXE's main thread on oldpc's huge save. The
ticket's target is 1 ms on the workstation's Large T200, and it is not timed there (13.5).

### 13.1 What changed `[C: shell/composite/unit_filter.cpp on branch task-0876-step2-placement-merge-on-worker]`

- **The queue.** With `model_publish_async=1` and `model_merge_async=1` (both the default) `OnExecuteList` calls
  `EnqueueImm` and then `Enqueue(l)` for the executed command list's records. `EnqueueImm` hands over the immediate
  context's list so far if it holds draws: `g_immList` becomes null, and the draw path takes a new list on demand.
  `Enqueue` runs `ResolveRefs(l)` then and there, because a later Map of the same buffer in the frame replaces the
  shadow's bytes. It then appends `l` to `g_placeQ` in execution order. The Present does the same for its last immediate
  draws. `Publish` swaps `g_placeQ` with the worker's `g_mergeQ`, beside step 1's swap of the frame lists. The worker runs
  `MergeQueue` (each list goes `MergeInto` its frame `g_pubList`, in order) and then `PubWrite`, both under its SEH. Then
  come the taps-done count-down and `QRecycle(g_mergeQ)`. The publish condition is `g_frame.nd || g_placeQ.nd || tap
  bits`. A queue that is not handed over (nothing to publish, the filter off) is recycled on the main thread.
- **The list pool.** Merged lists come back cleared, with their capacity, to a pool of 96 (`ListRecycle`, under an SRW
  lock). `ListNew` takes from it first, so the immediate context's per-placement lists and the deferred contexts' lists
  are no longer `calloc`'d and regrown each frame. With `model_merge_async=0` nothing is recycled, and `ListNew` is the
  old `calloc` behind an uncontended lock.
- **The hashed dedup.** `MergeInto(f, l, dedup)` is the old `Place` body without `ResolveRefs`. The `dedup` values:
  - 0: the linear search (`KhLinear`, the old loop).
  - 1: `KhFind`, open addressing with linear probing on `f.ht`. The table holds indices into `f.k`; the slot is
    `(kh * 0x9E3779B97F4A7C15) >> 32`; the load is at most 1/2, with at least 256 slots. It is rebuilt from `k[0..nk)`
    when the frame was cleared (`nht != nk`) or when it grows. A frame's constants are pairwise different, so the table
    and the linear search choose the same `j`, and the frame bytes are the same.
  - 2: the table, checked against the linear search for every constant (`merge_diff`).
- **Keys.** Set in `[composite]` of `shell_composite.ini` or as `VPSHELL_<KEY>`; not in the shipped ini, as step 1's.
  - `model_merge_async`: 1 (default); 0 (step 1's path: `Place` with the linear dedup at each placement); verify (TEST
    ONLY). It is used only with `model_publish_async=1`: with 0 the code before 0876 runs.
  - `model_merge_selftest=1` (TEST ONLY): at the first Present, synthetic frames are merged both ways and compared byte
    for byte, with one log line. The frames are 397 lists, up to 3,169 distinct constants a frame, the table up to 8,192
    slots, and frames cleared between.
- **If the worker cannot be made** (at the first hand-off), the lists queued before that are merged on the main thread
  (hashed) and written there. From then on `MergeQueued()` is false and `Place` runs as with 0.
- **Counters** (the "modelfilter" lines, before `progs`): `merge_async` (0; 1 or 2 while the queue is in use),
  `merge_ms` (the merge's time, on the worker), `merge_n` (lists merged), `merge_diff`. `place_ms` and `place_n` keep
  their meaning, the `ExecuteCommandList` hook's time on the main thread; with the queue that is `ResolveRefs` plus the
  queue append only.
- **Test seams.** The stand-in `unit_filter_host.exe` writes one line per tap frame read: `K <frame> fnv=<image hash>
  bytes= rows= consts= targets=`. The hash covers every byte after the header, as the composite's `fnv1a64` does.
  `perf/evidence/0876/an0876.py` reads `merge`, `merge_lists` and `merge_diff`. `perf/evidence/0876/job0876s2.py` has arm
  A (`model_merge_async=0`) and arm B (1), with `model_publish_async=1` in both.
- **`shell_composite.cpp` is not changed.** Step 1's joins (the camera publish, `CloseFrameSection`, the next `Publish`)
  also cover the longer worker.

### 13.2 Stand-in `[L: workstation, 2026-11-29, other teams' builds and games running]`

The cases of 13.1 in `shell/tests/test_model_filter.py`:
- `test_merge_on_the_worker_same_frame_bytes[()|--defer-early|--map-def]`. Four runs each: the code before 0876
  (`model_publish_async=0`), step 1 (`model_merge_async=0`), step 2 (1) and verify. Every tap frame's image hash (the
  host's K line), size and counts must be the same frame by frame, and `merge_diff` must be 0. A warm-up frame (before the
  drops start) may take other draw decisions from run to run, whatever the keys. On 2026-11-29 frame 1 of `--defer-early`
  dropped three cells in two of four runs, one with each merge; cause not investigated. Such a frame records other draws,
  so the test compares only frames with the same decisions, and every frame from the first dropped one on.
- `test_merge_self_test` (`model_merge_selftest=1`).
- `test_bad_key_values[model_merge_async-2-...]`.

Runs (composite `69965230`, `F:/c5-64bit-work/0876s2/shell-build`):
- **pt0** (04:41-04:53, impl-0876s2): 11 passed, 2 failed. (1) `test_publication_on_its_worker_or_the_main_thread[default]`:
  `KeyError: 'pub_async'`. The test read a "modelfilter totals" line cut off at the host's exit (the log writer ended in
  the middle of the line; `shell/composite/log_queue.h`, ticket 0898). Fixed in the test (e3ed8b3e8): `mtotals` reads only
  whole lines. (2) The same-bytes test, `--defer-early`, frame 1: the warm-up difference above. Fixed in the test
  (e3ed8b3e8).
- **pt1** (04:56-05:29, impl-0876s2): 147 passed, 3 failed:
  - `test_models_and_units_together`: the units' cells dropped from frame 2, not 1;
  - `test_map_cache_keeps_buffers_and_records[noover-0]`: a frame at or after the first dropped one with a cell passed;
  - `test_path2_refusals[device-...]`: a frame with `latched` 0.

  All three are the timing of a latch, not the records' bytes.
- **Rerun of those three** (impl-0876s2a, 09:12-09:18, `C:/c5-64bit-work/0876s2/rerun3.log`): **27 of 27 cases passed in
  each of 3 rounds**. Reading `[I]`: the pt1 failures are load-timing flakes of the stand-in's latch: the workstation
  was busy. What would confirm it: the same three failing on step 1's composite under the same load. Not run.
- **pt2** (impl-0876s2a, from 09:19, `test_model_filter.py`, `test_unit_filter.py`, `test_cpu_meshes.py`,
  `test_unit_filter_tailread.py`, 09:18-09:28, `C:/c5-64bit-work/0876s2/pt2.log`): **150 passed** in 10.0 min. The same 150
  cases as pt1, so pt1 ran these four files too. The three cases of pt1 passed. Every builder's program was used:
  `compiled_by.py` names `shell/build.cmd` as the only builder of `unit_filter.cpp` and `unit_filter_host.cpp`, and these
  four files are the host's readers.
- **pt3**: `test_lockstep.py`, `test_lsprobe.py` with a frame build: the taps-done mark and the camera joins with the
  longer worker (frame build `F:/c5-64bit-work/0876s2/frame-build`).
  - pt3, 09:29-09:49: 57 passed, 4 failed:
    - `test_publish_at_updateviews_exact[26577625-...]`: the screen's frame id was not among the taken ids;
    - `test_exact_long_stall_no_reentry`: two gaps over 1 s;
    - `test_exact_held_frames_are_not_waited_for`: a held frame's wait of 1,622 ms;
    - `test_ring_record_carries_the_unbaked_count[frame]`: 22 frames taken, not over 200.

    The workstation held other teams' ASan build, two games and a proxy suite at the time.
  - Rerun of the four (09:49-09:54, two rounds): 6 of 7 passed, then 7 of 7.
  - `test_publish_at_updateviews_exact` alternated between step 1's composite (`f0662712`) and step 2's (`69965230`), the
    same frame build, 9 rounds: step 1 passed 18 of 18 cases, step 2 16 of 18. With pt3 and the reruns, step 2's
    composite failed this case 4 times in about 24, step 1's 0 in 18 (Fisher p about 0.12: not significant).
  - **The model path does not run in that test** `[L: the failing runs' composite logs]`: `modelfilter totals`
    `off=1 tap_bits=0x0 published=0 merge_n=0 place_n=4`. The lockstep test's fake server wants no models, so step 2's
    queue never merges anything there. The failures are the test's screen-against-CSV timing under load `[I]`.

### 13.3 oldpc: the timed set `[L]`

The arms run one composite (this branch, `69965230`) with `model_publish_async=1` in both. A = `model_merge_async=0` (step
1 as merged); B = `model_merge_async=1`. Everything else as 12.3: oldpc's visible window, vsync off, every option High,
tb1-55, VP 5.5, the huge save `VP55-HUGE_0350-B` at the load's view, 60 s at rest. The payload is 0.1b5h1 with this
composite (`perf/evidence/0878/mkship0878.sh`, `F:/c5-64bit-work/0876s2/ship2`).
Command: `perf/evidence/0876/series0876.sh` with `JOB=perf/evidence/0876/job0876s2.py STEP=2`.
Order: B A A B B A A B B A A B. Job 1 is also the product-path smoke. Jobs from 2026-11-29 09:14 EST.

Expected `[I]`:
- `place_ms` (the `ExecuteCommandList` hook on the main thread) down from 0.245 ms to the reference resolution alone;
- `after` and the tail down by about the same;
- `merge_ms` on the worker below A's `place_ms` (the hashed dedup);
- `pub_join_ms` near 0: the worker still ends before UpdateViews, about 0.68 ms after the Present's return;
- head unchanged.

Jobs 2026-11-29 09:14-10:47 EST, all 12 rc 0, quiet `alone=True` (foreign cores 0.41-0.49, `undisturbed=False` on every
job, both arms alike), composite `69965230...` in both arms, every job's files restored equal by hash.
`perf/evidence/0876/oldpc-s2-an.txt` (`an0876.py`, launch means, t 95 %, Welch for B - A); the per-job checks are in
`oldpc-s2-checks.txt`:

| ms per present | A (merge on the main thread, n = 6) | B (merge on the worker, n = 6) | B - A (Welch 95 %) |
|---|---|---|---|
| head | 0.855 [+-0.011] | 0.857 [+-0.011] | +0.002 [+-0.013] |
| - hook + Present | 0.162 | 0.160 | -0.002 [+-0.003] |
| - return -> UpdateViews | 0.693 | 0.697 | +0.003 [+-0.011] |
| **tail** | 0.372 [+-0.003] | **0.232** [+-0.004] | **-0.141 [+-0.004]** |
| - after (the lists after the scene clear) | 0.341 | 0.200 | **-0.141 [+-0.003]** |
| E | 4.656 | 4.592 | -0.064 [+-0.068] |
| wait (for the server's frame) | 1.706 | 1.806 | +0.100 [+-0.153] |
| **interval** | 7.607 [+-0.065] | 7.505 [+-0.167] | -0.102 [+-0.171] (not significant) |
| `place_ms` (the `ExecuteCommandList` hook, main thread) | 0.253 | 0.096 | **-0.157 [+-0.003]** |
| `merge_ms` (the merge, on the worker) | 0 | 0.170 | over 11.8 lists a present |
| `publish_ms` (the write, on the worker) | 0.417 | 0.400 | -0.017 [+-0.011] |
| draw records (`draw_rec`) | 0.857 | 0.758 | -0.099 [+-0.016] |
| `pub_join_ms` (the main thread's waits for the worker) | 0.000 | 0.005 | +0.005; joins that waited: 0.2 % -> 6.8 % of the presents |
| the UpdateViews camera publish (`uv_publish`) | 0.006 | 0.012 | +0.005 [+-0.001] (the join in it) |
| frame image | 331 KB | 332 KB | +1.0 [+-3.6] |

Every job: `merge_diff` 0, `truncated` 0, `lost` 0, `place_miss` 0, no `model_filter` LOUD and no EXCEPTION. The server
accepted every frame with `refused=0`, pairing `older`. Lockstep was exact: every 1 s line has `exact` = `pub_uv`, with
`older` and `none` 0. `max_lag` was 2 in B jobs 1 and 4 at the load (13.4).

**Why the numbers moved** `[L for the stretches, C for the cause]`:
- **The tail.** The merge left the `ExecuteCommandList` hook: `place_ms` -0.157 is `after` -0.141 is tail -0.141. What
  stays on the main thread is the reference resolution and the queue append, 0.096 ms over 49 lists.
- **The worker.** It takes the merge, 0.170 ms over the 11.8 queued lists a present. The hashed dedup does not make the
  merge cheaper than A's in-hook share. The worker's merge plus write (0.57 ms) now ends about when the EXE reaches
  UpdateViews (0.69 ms after the Present's return). So the camera publish's join waits in 6.8 % of the presents, but only
  0.005 ms a present on average.
- **Draw records** -0.099: the list pool hands the draw path recycled lists with their capacity, in place of a `calloc`
  and regrowth of each placement's list `[I]`: the draw path's own timer, inside E.
- **The interval at rest** moves -0.10 ms, within noise: this layout is server-bound at rest (wait +0.10), as in step
  1's set (12.3).
- **Head** is unchanged: step 2 moves nothing in the Present hook.

### 13.4 The server's model pairing with the merge on the worker: lag 2 at the load, none while moving `[L]`

**What was seen at rest** (13.3's set, the 0.1b5h1 server). The server's `render: totals models` line has a
`max_lag` field. It was 2 in arm B's first two jobs and 1 in every A job (and in step 1's whole set). The per-second
`models:` lines of `render.log` (cumulative) date it: 2 already at the first 3 to 7 paired frames after the model layer
opened, then unchanged; the third B job never reached 2. So it is a load-time pairing.

The server's prepare counters (`prepare 1s:`, render.log) differ by arm at rest, in the steady seconds:

| per second | A | B |
|---|---|---|
| `cam_hits` - `prepare_passes` | 0.1 | 7.8 |
| the composite's join waits | 0.3 | 9.5 |

That is about 6 % of frames in B. Reading `[I]`: when the worker still runs at the camera publish (UpdateViews), the
main thread waits in the join. The taps-done mark and the camera then arrive together, and the server takes an extra
camera pass that goes straight to decide. No pairing changes: in every B job after the load, `older` counts one per
frame, as in A.

**The counter (the MC's ask, #22496).** `srv_models_scene.cpp` counts frames drawn from a tap two or more Presents
older than the frame: `lag2`, `lag2_share` (of exact + older + newer) and `lag2_last` (the Present of the newest such
frame), in the 1 s `models:` line and the totals. The first 8 such frames are logged:
`models: the frame of Present P is drawn from the tap of Present T (lag L; N taps held, the newest of Present X; ticket
0876)`. For the live arms it is built into 0.1b5h1's own server source (tools 7ddf644d0, pins a2627c8ac), with only these
hunks added (`perf/evidence/0876/mksrv_h1.sh`; server.exe `592184fe...`, ship3 = ship2 with that server.exe).

**The moving camera** (`perf/evidence/0876/job0876s2m.py`, `series0876m.sh`; analysis `an0876m.py`, `camcheck0876.py`):
- the same arms, payload and save, with job5043's windows idle 20 s, then pan 40 s, then zoom 40 s;
- pan: left-button drags on the ground at 55 % height, 30 % to 70 % of the width and back, 900 ms each, 100 ms apart;
- zoom: the wheel at the centre, 6 ticks toward the player then 6 away, one tick every 250 ms;
- the camera moved in both windows: job 1 (B) had 437 distinct camera positions in the pan's 5,737 frames (10 drags)
  and 3,504 in the zoom's 4,215 (145 ticks).

**Results** (6 jobs, B A A B B A, 2026-11-29 09:54-10:47 EST, all rc 0, quiet `alone=True`, restored by hash; server
`592184fe`, composite `69965230`). Outputs: `perf/evidence/0876/oldpc-s2-moving-an.txt`, `oldpc-s2-moving-cam.txt` and
`oldpc-s2-moving-checks.txt`. The table sums the 3 jobs of each arm:

| window (40 s each, idle 20 s) | paired frames A | lag-2 frames A | paired frames B | lag-2 frames B |
|---|---|---|---|---|
| idle | 7,858 | 0 | 7,566 | 0 |
| pan (9-10 drags; 276-437 distinct camera positions a job) | 16,066 | **0** | 16,460 | **0** |
| zoom (144-147 ticks; 3,249-3,504 distinct positions a job) | 11,802 | **0** | 12,131 | **0** |
| whole run (load included) | | 0 | | **1** (job 4, Present 147) |

- The one lag-2 frame is the load. The model layer opened at the frame of Present 139, and Present 147's frame was drawn
  from Present 145's tap, with 4 taps held. The server log says: `models: the frame of Present 147 is drawn from the tap
  of Present 145 (lag 2; 4 taps held, the newest of Present 145)`.
- Every frame of every window, in both arms, was drawn from the tap one Present older (`older`), as in step 1.
- The 13.3 rest jobs had `max_lag=2` in two of six B jobs. They ran the 0.1b5h1 server, which has no counter, and the
  per-second lines date both at the load.
- **So with the merge on the worker no frame is drawn two Presents late while the camera moves** `[L]`. The MC's
  condition (3) for a fix does not arise.
- Frame time (the Lua hook) in the moving windows, B - A: pan +0.07 [+-0.31] ms, zoom -0.21 [+-1.09] ms. Neither is
  significant.
- The joins wait more in B: pan 80 against 8 per window, zoom 861 against 273. The zoom rebuilds more draw lists, so
  the worker ends later.

### 13.5 Not verified

- **The workstation's Large T200 target** (head + tail at least 1 ms less): not timed (D106; a window is the MC's).
  - On oldpc's huge save steps 1 and 2 take 0.52 ms off the main thread `[L]`.
  - The workstation's publication was 0.67 ms at step 0 (section 10); its placement work is not timed there.
  - Whether the two reach 1 ms there is `[I]`, with no number.
- **The interval at rest is not significant on oldpc** (server-bound at rest). The saving shows in frame time only
  where the EXE's side binds `[I]`. The moving windows' frame time (n = 3 per arm) cannot detect a 0.14 ms change.
- **The cause of the load-time lag-2 frame** `[I]`: frame 147's pass read the taps before tap 146 was written or read.
  Near the model layer's open the prepare stage (ticket 0713) may not yet pace the passes. What would confirm it: the
  pass kind (tap, camera hit, camera poll) logged with the counter's first lines.
- **The extra camera passes in B at rest** (`cam_hits` - `prepare_passes` 7.8 a second, 13.4): the mechanism is `[I]`.
  They change no pairing.
- **The pan is not continuous**: 9-10 drags of 0.9 s in a 40 s window, with 276-437 distinct camera positions. The zoom
  moves the camera in most frames.
- The laptop, AMD and a 4-core CPU: not run.
- `undisturbed=False` on every oldpc job, both arms alike (foreign load 0.41-0.62 cores).
- **The timed composite is the pre-merge build** (`69965230`, branch base decf48b38). The branch was then merged with
  main fcb0bdb2b. The merged composite was built and its step-2 stand-in cases were run on it (acceptance-s2, "after
  the merge"); it was not run live.
- **The live server with the counter is 0.1b5h1's own source plus the counter** (`mksrv_h1.sh`), not the branch's
  server. The branch's server (main's pin) was built and links: all builders, before and after the merge.
