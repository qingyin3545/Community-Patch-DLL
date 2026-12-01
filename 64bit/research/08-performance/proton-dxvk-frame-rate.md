# The frame rate under Linux/Proton (DXVK): fork #18 (ticket 0924, 2026-11-29)

An external tester reported on the fork (#18, 2026-11-29 05:55 EST) 27 fps with the 64-bit patch against 173 fps on the
32-bit game, same video options, under Proton. Machine: RX 9070 XT, Ryzen 5800X3D, 32 GB, CachyOS/KDE, Proton Wineland; VP 5.5
with EUI as a modpack; 2560 x 1440. The same machine on Windows is fork #13 (100 against 145 fps after 0.1b5h2,
[frame-rate-phase2.md](frame-rate-phase2.md) 4.4).

Every file of the reporter was read as data under D323, in place under `C:/c5-64bit-work/reports/fork18/` (step 1) and
`C:/c5-64bit-work/reports/fork18-2/` (step 2). Nothing from them is committed and no player path is written here. Readers and
derived numbers: `server/evidence/0924/` (README there).

Confidence: `[L]` = the reporter's logs or the reporter's own frame-rate figures (named as such); `[C]` = code at the shipped
build c44bba594 (0.1b5h2); `[I]` = inferred, with what would confirm it.

**Current state (2026-11-29 16:xx EST)** — the cause is found and the cheap fix is measured:
- **The model capture's memcpy of DXVK-mapped memory is the frame** `[L]`. Wine's `VirtualQuery` reports that memory as
  plain `PAGE_READWRITE`, so 0878's write-combined test never passes and every direct map is read with memcpy at 19 MB/s.
- **Streaming loads on every direct map** (`VPSHELL_MODEL_DIRECT_STREAM=all`) take the frame from 38.1 to 11.0 ms. The
  reporter measured 32 -> 88 fps.
- **Adding DXVK's `d3d11.cachedDynamicResources = a`** took the reporter to 133 fps. That is about the server's own chain of
  7.7 ms a frame `[I]`, so the server is the next limit.
- **The 1% lows** (33 and 45 fps) fit a fixed hitch of about 14 ms, about once a second, only while the game has the focus.
  It is not in the patch's lockstep, composite or server counters `[L for the counters; I for the place]`.
- Recommendations: section 2.5.
- **Item 1 is built (ticket 0943, 2026-11-29, not yet merged or released):** under Wine/Proton every direct map now counts
  as write-combined, so the streaming read is the default there without the launch option (section 4). Not live-tested:
  there is no Linux machine here.

## 1. Step 1: the first run folder (impl-0924, account B, 2026-11-29 12:56-13:3x EST; moved here from the ticket 2026-11-29)

**The run** `[L]`. Proxy `repo c44bba594` (0.1b5h2), EXE build 26577625, `ServerRenderer = 1`, `ServerFarmFields = 1`. The
GPU as the server's DXGI sees it: `AMD Radeon RX 9070 XT (RADV GFX1201)`, Mesa's Vulkan driver under DXVK. So the server
also runs on DXVK. 22 major civs, VP 5.5. Load to exit 93 s; in game 18:39:41-18:40:14 (log clock).

The run folder had **no `shell_composite.log`**. The proxy points the composite at `VPSHELL_OUT_DIR` =
`Documents\My Games\Sid Meier's Civilization 5\Logs\` (vpproxy.log), not the run folder, and the helper that would collect it
does not run under Wine. The reporter sent that log in step 2. The idea of collecting it without the helper is ticket 0930.

**CPU sync is in force, as fork PR #7 planned** `[L]`. render.log 18:39:01.049: `ring sink: generation 1: 4 slots 2560x1440
sync cpu (fence handle 0x0 in pid 0)`. The EXE asked for CPU sync (`ring_source.cpp`, `ring::UnderWine()`) `[C]`. There is no
LOUD line: h2 predates 0875 (0875 is not an ancestor of c44bba594). Step 2's run shows the same line (20:13:24.436).

**The server's split** (render.log `pass 1s` and `host 1s`, per drawn frame = stage mean x passes / `submit_n`;
`server_split.py`; the EXE frame rate from the model publications, about one a present):

| window (log clock) | what the logs show | server drawn frames/s | server busy per drawn frame | server waiting per drawn frame | of which handover (CPU-sync GPU wait) |
|---|---|---|---|---|---|
| 18:39:47-49 | zoomed in (102 visible tiles), no unit or model tap yet | **200.7** | 4.99 ms (2.76 of it post-load bakes) | 0.01 ms: **server-bound** | 0.69 ms |
| 18:39:59-18:40:04 | zoomed out (581-602 tiles), units and models taps live, bakes still running | 38.7 | 12.91 ms (7.09 bakes) | 13.05 ms | 1.09 ms |
| 18:40:08-12 | same view, bakes done | **26.2** | **6.25 ms** | **32.47 ms (84 % of the frame)** | 1.02 ms |

- In the slow window, the server's stages per drawn frame were: prepare 1.67, draw 1.12, handover 1.02, models 0.93,
  forest 0.40, terrain 0.39, predraw 0.38, water 0.21 and units 0.09 ms. `submit_ms` (the scene draw through the sink's end,
  CPU wait included) was 4.59 ms.
- The wake delay, from the EXE's camera publish to the server running, was a mean of 1.07-1.38 ms and a max of 1.66-2.02 ms.
  There were no wait timeouts.
- **The server's chain is about 6.3 + 1.3 = 7.6 ms a frame.** It then waits about 32 ms for the EXE's next camera. The 38 ms
  frame is the EXE side.
- The drop from about 200 to about 27 fps starts in the same second as the model tap's start (18:39:53) and the zoom out
  (102 -> 581 tiles). In step 1 the two were confounded. Step 2 separates them: the cost is the model capture, by bytes
  (2.1).

**Against fork #13 on Windows** (same machine, h2; frame-rate-phase2.md 4.4) `[L both; I attribution]`:

| | Windows (fork #13 h2, at rest) | Proton (fork #18, 18:40:08-12) |
|---|---|---|
| frame | 9.80 ms (102 fps) | 38.1 ms (26 fps) |
| ring sync | fence (`ring_sync=1`) | CPU |
| server busy per frame | 2.6-2.8 ms x 2 passes = about 5.4 ms | 6.25 ms |
| handover per frame | 0.09 x 2 = 0.17 ms | 1.02 ms (+0.85: the CPU-sync GPU wait) |
| server wake delay | 0.55-0.80 ms | 1.07-1.38 ms (step 2: 1.40) |
| direct maps, of them flagged write-combined | 4,749, 2,378 (50 %) | 2,431, **0** (step 2) |
| capture `copy_ms` a present | 3.87 ms | **34.19 ms** (step 2) |

## 2. Step 2: the reporter's A/B (answered 2026-11-29 19:22 UTC; read by impl-0924, account A, 2026-11-29 15:37-16:xx EST)

**What the reporter sent** (fork #18, 2026-11-29): three attachments, fetched each into its own folder under `fork18-2/`.
- `shell_composite.20261129-184015.log`: the composite log of step 1's session (arm 1, as shipped).
- `20261129-201305-300-1.zip` and `shell_composite.log`: the run folder and the composite log of a session with Steam launch
  options `VPSHELL_MODEL_DIRECT_STREAM=all %command%` (arm 2).

Their figures, at the same zoomed-out view `[L, the reporter's overlay]`:

| arm | fps | 1% low |
|---|---|---|
| 1: as shipped | 32 | - |
| 2: `VPSHELL_MODEL_DIRECT_STREAM=all` | 88 | 33 |
| 3: arm 2 plus a `dxvk.conf` next to `CivilizationV_DX11.exe` with `d3d11.cachedDynamicResources = a` | 133 | 45; **110 when Civ5 is not the focused window** |

- The camera still stutters when moving in arm 3, but not while Civ5 is not the focused window.
- No logs were sent for arm 3.

Both logged arms ran the same build: proxy `repo c44bba594` (0.1b5h2), CPU sync, RADV GFX1201. They also show the same view
load: tapped draws 1,329 against 1,320 a present, direct maps 2,431 against 2,425 a present.

### 2.1 (a) What direct-stream removes `[L]`

`perpresent0919.py` (frame-rate-phase2.md 4.4), ms a present:

| | arm 1 zoomed in (18:39:47-50) | **arm 1 zoomed out** (18:40:04-13) | **arm 2 zoomed out, at rest** (20:14:30-20:15:15, 46 s) | Windows AMD h2 at rest (4.4) |
|---|---|---|---|---|
| frame (`stats` ft_mean) | 5.00 ms (200 fps) | **38.14 ms (26.2 fps)** | **10.98 ms (91.1 fps)** | 9.80 ms |
| lockstep wait | 2.39 ms (99.6 % of presents): server-bound | 0 | 0 | 0.032 |
| tapped draws | 350 | 1,329 | 1,320 | 1,236 |
| direct maps / flagged write-combined | 123 / 0 | 2,431 / **0** | 2,425 / **0** | 4,749 / 2,378 |
| direct read: KB / ms | 31 / 1.19 | 614 / **33.06** | 612 / **7.22** | 1,193 / 2.90 |
| direct read rate, per map | 26 MB/s, 9.7 us | **19 MB/s, 13.6 us** | **85 MB/s, 2.98 us** | 412 MB/s, 0.61 us |
| tail read: KB / ms (rate) | 0 | 273 / 1.04 (263 MB/s) | 274 / 0.77 (354 MB/s) | 273 / 0.81 (337 MB/s) |
| forward | 0.04 | 0.07 | 0.06 | 0.05 |
| `copy_ms` | 1.23 | **34.19** | **8.07** | 3.87 |
| `draw_ms` | 0.60 | 3.21 | 3.36 | 1.51 |
| `publish_ms` | 0.27 | 0.73 | 0.72 | 0.60 |
| capture (copy + draw + publish) | 2.10 | **38.13** | **12.15** | 5.99 |

- **Direct-stream removes the memcpy of the direct maps**: 33.06 -> 7.22 ms a present (-25.84), the same 612-614 KB, 4.6x
  the rate. The tail is read with streaming loads in both arms (`tail_read=avx2`), so it moves little (1.04 -> 0.77). The
  forward, draw and publish do not move.
- The frame fell by 27.16 ms and the capture by 25.98 ms. That is again about 1 ms of frame per ms of capture, as on Windows
  AMD (4.4). The capture is on the frame's critical path.
- In arm 2 the capture's thread time (12.15 ms) is above the frame (10.98 ms). Part of it runs on other threads than the
  present's `[I]`: the counters are summed over the threads that ran them, as in frame-cost-exe-side.md 1.3.
- **Why 0878's test cannot see it** `[L]`: the composite's once-only line in both arms is `model_filter: direct maps: the
  first cached one: protect 0x4 type 0x20000 region 6524 KB, 352 bytes read; read with memcpy` (arm 2: `read with avx2`,
  forced). So `VirtualQuery` under Wine reports DXVK's mapping as `PAGE_READWRITE`, `MEM_PRIVATE`, and `map_direct_wc` is 0 in
  every second of both logs. This confirms step 1's `[I]`.
- **What memory it is** `[I]`. A plain read costs 13.6 us for 252 bytes, about 0.4 us per 8-byte load. A streaming read
  costs 2.98 us, about 0.7 us per 64-byte line. That is the pattern of uncached reads across PCIe, one bus round trip per
  load. So DXVK/RADV most likely places these dynamic buffers in VRAM through the BAR: host-visible device-local memory, with
  Resizable BAR on.
  - Windows' AMD driver gave 102 MB/s (memcpy) and 412 MB/s (streaming) on the same card, with half the maps cached.
  - The DXVK option that moves them to cached system memory is what arm 3 sets.
  - Would confirm it: the memory type DXVK picks (`DXVK_LOG_LEVEL=debug`), or a `mapread0867` run under Proton.
- **Zoomed in** (arm 1, 18:39:47-50): the capture is 2.10 ms and the frame 5.0 ms (200 fps). The EXE waits 2.39 ms a present
  for the server. Zoomed in, the frame is the server's chain (step 1's table).

### 2.2 Arm 3 (`cachedDynamicResources = a`, 133 fps): the server is the next limit `[I: no logs for that arm]`

- With every dynamic buffer in cached memory, the capture's reads run at cache speed. On Windows NVIDIA's cached constant
  buffers that is 1,244 MB/s or more (4.4). So the direct read would fall from 7.22 to about 0.5 ms, the tail to about 0.1 ms,
  and the capture to about 4.7 ms of thread time.
- Arm 2's server chain per drawn frame, at rest (`server_split.py`, 20:14:30-20:15:15) `[L]`:
  - busy 6.27 ms: prepare 1.72, draw 1.14, **handover 0.99** (the CPU-sync GPU wait), models 0.94, forest 0.40, terrain 0.39,
    predraw 0.35, water 0.22, units 0.10;
  - plus the wake delay of 1.40 ms;
  - = **7.67 ms**, or about 130 fps.
- That is the reporter's 133 fps (7.5 ms). Once the capture's reads are cached, **the server's chain under Proton is the
  frame** `[I]`, as step 1 foresaw.
- Against Windows (4.4), the chain under Proton carries +0.8 ms of handover (CPU sync instead of a shared fence) and
  +0.6-0.85 ms of wake. Its `prepare` is 1.72 ms against about 1.2 ms (0.59 x 2) on Windows.
- Would confirm it: arm 3's run folder and composite log, which should show lockstep waits on most presents.

### 2.3 (b) Why the 1% lows stay low

`spikes.py` per second (the `stats`, `pacing 1s` and `lockstep 1s` lines) and render.log's `pass 1s` and `pass long` `[L]`:

1. **At rest, the patch's frame is even.** In arm 2's 46 s at rest (20:14:30-20:15:15) `ft_p99` is 11.4-12.7 ms. `ft_max`
   is at most 14.0 ms, except one frame of 42.5 ms (20:14:35). There are 0 lockstep waits, `comp_max` is at most 0.04 ms,
   and the server's busy time per frame stays at 6.27 ms.
2. **A periodic hitch in other stretches.** In 20:14:08-24 and 20:15:17-27 every second holds a frame of 24.7-26.6 ms, about
   the 11 ms frame plus about 14 ms. `ft_p99` mostly stays at 12-16 ms, so this is about one frame a second.
   - Those seconds show no lockstep wait long enough for it (0-18 waits a second, the longest 1.8 ms; none in 20:15:17-27).
     `comp_max` is at most 1.9 ms (at most 0.04 ms in 20:15:17-27). The
     server's pass is no longer (20:15:17-27: busy 6.25 ms a frame, no pass over 20 ms).
   - The same seconds in the quiet stretches carry the same composite logging, so the 1 s log writes are not the hitch.
   - So the extra ~14 ms is in the EXE's own frame or its present, outside every counter the patch keeps `[L for the
     counters; I for the place]`.
   - The arithmetic fits the reporter's 1% lows in both arms and the focus effect `[I]`:
     - arm 2: 11 + 14 = 25 ms, about 40 fps (reported 33);
     - arm 3: 7.5 + 14 = 21.5 ms, about 46 fps (reported 45);
     - unfocused: 110 fps = 9.1 ms, so no hitch.
   - **A fixed hitch of about 14 ms, about once a second, while the game has the focus.** Whether the 32-bit game shows it
     too under Proton is not known. That is the next question (2.6).
3. **Camera moves.** In the one moving stretch of arm 2 (20:14:01-07, `moving` 20-60 a second, just after the load):
   - `ft_p99` is 24-53 ms and the EXE waits for the server: up to 116 waits a second, the longest 8.3 ms.
   - The server's pass grows while the camera moves (the max of `polls` 6.3, `prepare` 7.3 and `predraw` 12.7 ms) and the
     lockstep makes the EXE wait for it.
   - One 141.7 ms pass at 20:14:02.829 is the units controller's first frame after the load (`units` 137 ms, once per load).
   - Under Proton the server's chain is already about 7.7 ms, so at 133 fps any growth of the server's pass is on the
     critical path `[I: one short stretch, overlapping the post-load bakes]`.
4. **Shader compiles.** No server pass is over 20 ms after the load's units start (`pass long` lines: only 20:13:51-20:14:03).
   The composite counts no freezes. DXVK compile stalls would show as single long frames at new content, not as a regular
   once-a-second pattern.
   - Not ruled out for the camera stutter in arm 3 (no logs) `[I]`.
   - Would confirm it: a DXVK state cache or `DXVK_HUD=compiler` while panning.

Arm 1 (as shipped) shows the same kind of spikes: `ft_max` 45-67 ms on a 37 ms mean.

### 2.4 Corrections to step 1 (2026-11-29, impl-0924 step 2)

- "Wine does not report it as write-combined `[I]`" is now `[L]` (2.1).
- "Copy rate up about 4x, frame well under 20 ms `[I]`" is now `[L]`: 4.6x on the direct read, frame 11.0 ms.
- "The two are confounded" (the model tap against the zoom out): the bytes settle it. At the same zoom the frame follows the
  capture one for one (2.1).

### 2.5 (c) Recommendations (for the MC; nothing filed here, ids are the MC's)

1. **Make the direct-stream read the default under Wine/Proton, detected** (`ring::UnderWine`, ntdll's `wine_get_version`).
   Do not make it the default for all. **DONE by ticket 0943 (2026-11-29; section 4)**: built and offline-tested on the
   stand-in with the probe stubbed both ways; not live-tested under Proton.
   - Change: `DirectIsWc` in `shell/composite/unit_filter.cpp` returns true under Wine. Step 1's fix file, one function and
     a test.
   - The bytes are the same: streaming loads read the same memory (0878's same-bytes checks). So no D255 key is needed, as
     with 0878.
   - Measured gain on fork #18's machine `[L]`: 38.1 -> 11.0 ms in the log, 32 -> 88 fps by the reporter.
   - Not for all: on Windows the direct maps that `VirtualQuery` does not flag are cached memory (NVIDIA: 0.20-0.22 us a
     map). Streaming loads on cached memory were never measured "not worse" (0878 proved that only for the flagged route).
     Windows AMD already streams the half it flags.
   - Small enough for the next hotfix.
2. **The `dxvk.conf` line in the Linux notes: yes, as an optional step until 0925 lands.**
   - The line: `d3d11.cachedDynamicResources = a`, in a file `dxvk.conf` next to `CivilizationV_DX11.exe`.
   - Measured by the reporter on top of direct-stream: 88 -> 133 fps.
   - Caveats for the note:
     - It moves the EXE's dynamic buffers to system memory for the GPU too, so a GPU-bound machine may lose. Remove the file
       if it does not help.
     - It is measured only with `a` (all bind flags).
     - Where Proton's DXVK looks for the file (the working directory) and whether it also reaches the server is not verified.
       The server reads no mapped memory back, so it gains nothing from it.
   - The installer should not write it: a player's own `dxvk.conf` would be overwritten.
   - The release-notes text is the MC's.
3. **How this joins 0925** (no CPU read of driver memory).
   - 0925's acceptance (6) already says every direct map counts as write-combined under Wine, so the staging route also runs
     there. That is the full fix for Proton: it does without the player's `dxvk.conf`, and the GPU keeps the buffers where
     DXVK puts them.
   - Recommendation 1 is its cheap first step, and the same Wine test serves both.
   - **One gap to check in 0925's design.** Its staging covers flagged *constant-buffer* direct maps. Under Wine every
     direct map is unflagged, and the direct path also takes `WRITE_NO_OVERWRITE` and `WRITE` maps
     (frame-rate-phase2.md 4.2). Their share of the 2,425 direct maps a present is not in the logs. Those stay on streaming
     loads (about 3 us a map here) unless 0925 widens.
   - The ceiling with every read cached is arm 3: about 133 fps, server-bound.
4. **Next limit: the server's chain under Proton** (7.7 ms a frame; 2.2). This is a follow-up for the MC's ordering, below
   0925. It has three parts:
   - the CPU-sync handover, 0.99 ms. A cross-process GPU wait that Wine supports would take most of it; Wine cannot import a
     shared fence (fork PR #7). It needs research, as step 1 said: `shell/frame/ring_sink.cpp` `RingSink::end` and
     `shell/frame/ring_source.cpp`.
   - the wake delay, 1.40 ms against 0.55-0.80 on Windows: Wine's event wake.
   - `prepare`, 1.72 ms against about 1.2.
   - The stock 32-bit frame on that machine is 5.8 ms (173 fps, the reporter's figure). So even with the capture fixed, the
     patch stays below stock under Proton until this chain shrinks `[I]`.
5. **The focused-window hitch** (2.3 item 2): ask before any work. If the 32-bit game shows the same 1% lows with the focus
   under Proton, it is not the patch's.

### 2.6 (d) Draft reply for the MC

The draft (D295: context, no internal ids) is in the ticket, section "Draft reply (step 2)".

## 4. Ticket 0943: the streaming read by default under Wine/Proton (impl-0943, account B, 2026-11-29)

Recommendation 1 of 2.5, built on branch `task-0943-proton-direct-stream` from main 867d6cc14 `[C]`.

**What changed** (`shell/composite/unit_filter.cpp`):
- `g_directWine` is chosen once at the composite's init: `vpframe::ring::UnderWine()` (`shell/frame/ring_common.h`, ntdll's
  `wine_get_version`; the same probe the ring source uses for CPU sync).
- `DirectIsWc` returns true under Wine whatever `VirtualQuery` says. So every direct map is read with the CPU's best
  streaming level (`tail_read.h`) instead of memcpy. These are the same bytes as 0878's route, so there is no VP64Options
  key (D255).
- Windows is unchanged: the probe is false there, and the read is 0878's (streaming only where `VirtualQuery` flags
  `PAGE_WRITECOMBINE`/`PAGE_NOCACHE`, memcpy on cached memory).
- **`model_direct_stream` still overrides** (`[composite]` or `VPSHELL_MODEL_DIRECT_STREAM`): `0` = memcpy on every direct
  map, Wine too; `sse41`/`avx2` = that level, on every direct map under Wine; `all`/`verify` as before.
- **TEST ONLY stub of the probe**: `model_direct_wine` (`[composite]` or `VPSHELL_MODEL_DIRECT_WINE`): `1` = as under Wine,
  `0` = as on Windows, unset/`auto` = the probe; any other value is a CONFIG ERROR line and the probe. A stubbed run logs
  `model_filter: model_direct_wine=<0|1> - TEST ONLY: the Wine probe stubbed (as ...; the probe says ...)`.

**What a player's log shows under Wine** (for the next Proton report):
- At the first Present: `model_filter: direct read: avx2 (this CPU: avx2); on every direct map: under Wine/Proton every
  direct map counts as write-combined`.
- Once: `model_filter: direct maps: the first cached one: protect 0x4 type 0x20000 ...; read with avx2 (under Wine: read as
  write-combined)`.
- In `modelfilter 1s:` / `totals:`, `direct_read=avx2/wine`.
- **`map_direct_wc` still counts only the maps `VirtualQuery` flagged** (bit 0 of the shadow's `rgnWc`; bit 1 is the read
  choice). Under Proton it stays 0, as in 2.1. It reports the memory's real protection, so frame-rate-phase2.md 4.2's
  decision table still reads the same.

**Tests** (`shell/tests/test_unit_filter_wine.py`, stand-in host of `test_model_filter.py`):
- stubbed to Wine over four map patterns and three `model_map_cache` values: the drops, records and driver bytes are the
  direct path's (`rec_diff` 0, `--map-check` ok), and `direct_read` = the CPU's best + `/wine`;
- unstubbed, stubbed to Windows, and `auto`: unchanged, no Wine text;
- the same frames stubbed each way: the same `map_direct`, `map_direct_wc`, `direct_kb`, `copy_kb` and `direct_vq`;
- `model_direct_stream=0`/`sse41` still forces the level under the stub;
- a bad value.
- Command (Git Bash, with the shell build of runbook 1.5): `C5_SHELL_BUILD=<shell build> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1
  python -I perf/quietlock/quietlock.py run --who <t> --what "0943 wine" -- python -X utf8 -m pytest -q -p
  no:cacheprovider shell/tests/test_unit_filter_wine.py` (11 cases, 25 s on 2026-11-29 16:18 `[L]`).
- Results and the other suites: the ticket's issue file, section "Implementation".
- Found on the way (2026-11-29) `[C]`: `shell/tests/test_landmark_box.py::test_composite_wires_the_landmark_box` fails
  on main 867d6cc14. It looks for `LandmarkBox_TapBox(&bf, bx, &bc);`, which 0876 step 2 (91dfedecc) changed to
  `LandmarkBox_TapBox(&bf, j.box, &bc);`. The latch-timing cases of `test_unit_filter.py` and `test_model_filter.py`
  (`test_path2_*`, `test_switch_*`, `test_ring_live_latches_and_drops`) fail at random under heavy load on main's
  composite too: 1 and 2 in 108 case-runs in an interleaved A/B.

**The expected effect** `[I]`, from 2.1: on fork #18's machine this is arm 2 without the launch option, about 38.1 -> 11.0 ms a
frame (the reporter's 32 -> 88 fps). It is not measured with this build: there is no Linux machine here. The next Proton
report's `direct_read=.../wine` and `direct_ms` confirm it.

### 4.1 Optional Linux note (text for the MC to place; the docs and release notes are the MC's)

> **Linux / Proton (optional):** if the frame rate is low, create a text file named `dxvk.conf` in the game folder, next
> to `CivilizationV_DX11.exe`, holding this one line:
>
> `d3d11.cachedDynamicResources = a`
>
> It tells DXVK to keep the game's dynamic buffers in cached system memory, which the 64-bit patch reads every frame. On one
> Linux machine (RX 9070 XT, Proton) it raised the frame rate from 88 to 133 fps. It can cost GPU time on other machines:
> if it does not help, delete the file. The installer never creates or changes this file, so any `dxvk.conf` you already
> have stays as it is (add the line to it instead).

Not verified for the note: whether every Proton build reads `dxvk.conf` from the game folder (the working directory) or
needs `DXVK_CONFIG_FILE`; the measurement is the reporter's, with `a` only (2.5 item 2).

## 5. Not verified

- Arm 3's split: no logs. The server-bound reading is `[I]`.
- The memory type DXVK/RADV gives these buffers on this machine, and the Resizable BAR state `[I]`.
- The cause of the once-a-second ~14 ms hitch, and whether stock 32-bit under Proton has it.
- Which buffer kinds make up the 2,425 direct maps a present (constant buffers against `WRITE_NO_OVERWRITE`/`WRITE`).
- The reporter's fps and 1% low figures: their overlay, not our logs. Our logs' frame times agree with their fps for arms 1
  and 2 (26-27 against 32; 91 against 88).
- Nothing was run on Linux or AMD here: there is no such machine.

> 2026-11-29 (MC): the focus-only hitch of 2.3 item 2 is explained in [proton-focus-hitch.md](proton-focus-hitch.md): the EXE's soundscape plot queries crossing to the server once a second while focused; not Proton's.
