# Frame rate phase 2: the 4-5x reports against what phase 1 measured (epic 0686, D303, D305)

Written 2026-11-28 from 14:00 EST by lead-0686 (account A, branch `lead-0686-phase2`). Marks: `[C]` read in the code at
main `aa80c4e72` by me, `[L]` measured live (by whom is named), `[I]` inferred. This file holds the lead's case list and,
as they land, the ranked causes with measured shares. The measurements themselves are in
[frame-rate-1440p-vsync.md](frame-rate-1440p-vsync.md) (this epic's measurement; it is added when that branch merges)
and `frame-rate-triage.md` (ticket 0867, account B).

## 1. The report and what phase 1 had already measured

- **The first report** (beta 5 player, forwarded by the owner 2026-11-28): AMD Radeon RX 9070 XT, Ryzen 5 5800X3D, 32 GB;
  a multiplayer game mid-game; 2560 x 1440 windowed; every video option High, AA off, VSync on. The in-game overlay: the
  patch at 33 FPS (GPU 18 %, CPU 30 %), stock 32-bit at 140 FPS (GPU 31 %, CPU 49 %), the same view. As GPU time per
  frame `[I: overlay share x frame time]`: the patch 0.18 x 30.3 ms = about 5.5 ms, stock 0.31 x 7.1 ms = about 2.2 ms.
  So the patch's frame is about 25 ms of waiting, not drawing.
- **Phase 1 on the workstation** (RTX 4080, 2554 x 1411 back buffer, the same pixel count as the report): beta 4, exact
  lockstep, vsync OFF, hidden instance, huge T350 save: product 115 fps against stock 170, a constant +3.06 ms per frame
  (`[L]` ticket 0748, [pan-coherence.md](../05-graphics-composition/pan-coherence.md) 5.19). On the laptop at rest
  +5.5 ms (`[L]` 5043). Those are 1.3-1.5x, not 4x.
- **Never measured before 2026-11-28** (so none of phase 1's numbers rules them out):
  1. **VSync ON with exact lockstep (D242) on a visible window.** Every workstation timing ran hidden, where
     `WaitForVSync = 1` does not bind (`[L]` [fog-of-war.md](../05-graphics-composition/fog-of-war.md) 12.6: 160-280 fps
     with vsync set), or with `WaitForVSync = 0` (0748, 0754). The laptop's runs with vsync were capped at 30 fps, and
     stock's own frame there is over 16.7 ms, so both arms sat at the 30-fps cadence and could not differ
     (pan-coherence.md 5.18 Result 1). The owner's own session logs of 2026-11-22 (165 Hz with vsync, about 165
     presents a second, pan-coherence.md 6.1) predate exact lockstep (0691, D242), so they were not waiting for each picture.
  2. ~~Every video quality option at High~~ (corrected 2026-11-28 14:1x: impl-0686m found that the workstation
     instances' `GraphicsSettingsDX11.ini` already hold the options menu's High values, so phase 1's workstation series,
     0748's among them, ran at High `[L, read of the instances' ini; the values in frame-rate-1440p-vsync.md]`; all-High
     alone is not the new factor. The workstation's panel is 2560 x 1440 at 165 Hz.)
  3. **An AMD GPU.** Every machine of the project is NVIDIA (RTX 4080, RTX 2080, Quadro P3000 with Intel HD 630;
     [first-beta-known-issues-and-gaps.md](../06-tooling-and-workflows/first-beta-known-issues-and-gaps.md) C9). Every
     frame-rate or picture report so far that names a GPU names an AMD one (this report; 0858/0860's RX 6800 (XT); fork
     #12's Ryzen 8840HS graphics).
  4. **Network multiplayer.** The harness refuses the multiplayer menu (internet and LAN start network sessions;
     [idea-0400-hot-seat-hi.md](../06-tooling-and-workflows/idea-0400-hot-seat-hi.md) 3.1).
  5. **Beta 5's binaries** in a frame-rate series (phase 1 ran beta 4's cand6).

## 2. How a picture crosses between the processes in the product `[C]`

Corrects my first plan note to the MC (2026-11-28 13:5x, which named the keyed mutex): the keyed-mutex hand-over
(`srv_v3_sink.cpp`, `handover=v3`) is not the product path. Since 0490 the composite's default is `handover=ring`
(`shell_composite.cpp` config, `HO_RING`) with `ring_sync=fence` (`VPSYNC_FENCE`, `shell/common/vp_frame.h`):

- **Fence mode.** The server draws into a ring slot, signals a shared `ID3D11Fence` (`CreateFence(0,
  D3D11_FENCE_FLAG_SHARED)`), flushes and publishes READY at submit (`shell/frame/ring_sink.cpp`). The composite queues
  `ID3D11DeviceContext4::Wait` on that fence in the EXE's own context (`shell/frame/ring_source.cpp`). No CPU waits on a
  GPU. The cross-process GPU wait is resolved by the OS's GPU scheduler (a monitored fence); how long that takes on AMD
  drivers, and with hardware-accelerated GPU scheduling on or off, has not been measured `[I]`.
- **CPU fallback** (`VPSYNC_CPU`): the server publishes READY only after an event query says its GPU finished the frame
  (`ring_sink.cpp`, a `GetData` spin with `SwitchToThread`). Then the server's whole GPU time of the frame is in the
  lockstep chain on the CPU. It is chosen by any one of the following. (Corrected 2026-11-28 by ticket 0875; was: "chosen
  silently ... each writes ONE log line, nothing reaches the player". Since 0875 each writes a "LOUD: ring sync:" line
  with the step and its HRESULT in both logs, the reason crosses the section, and the error report, the diagnostic report
  and "pacing totals:" name it: [shared-texture-and-compositor.md](../05-graphics-composition/shared-texture-and-compositor.md) 18.)
  - the EXE's context has no `ID3D11DeviceContext4` (`ring_source.cpp writeRequest`: `!m_ctx4`);
  - `CreateFence(SHARED)` or `CreateSharedHandle` fails in the server ("ring sink: shared fence unavailable: CPU sync
    only", "CreateFence(SHARED)/CreateSharedHandle failed");
  - the fence handle is not duplicated into the EXE ("fence handle not duplicated into pid ...");
  - `OpenSharedFence` fails in the EXE ("ring source: fence 0x.. for pid .. not opened (..): CPU sync requested").
  The composite's stats line reports the mode in force (`ring_sync=`, `ring_fence_waits=`).
- The lockstep wait itself is on the CPU in both modes: the insertion waits until the server's newest READY frame id
  reaches its own frame (`LkBoundedWait`, no bound under `lockstep_mode=exact`).

## 3. The case list, before measurement (2026-11-28 14:00) `[I]`

Ranked by how well each fits "GPU mostly idle, 4x slower, high-end machine":

| # | Candidate | Why it fits | How it is tested |
|---|---|---|---|
| 1 | VSync on with the serial lockstep frame (head + max(E, S) + tail, M1): each frame rounds up to whole refresh intervals; also whether the EXE's vsync path waits on the GPU | a 9-14 ms chain = 2-3 refreshes, more with a slower S; GPU idle; never measured (1.1) | arm B of frame-rate-1440p-vsync.md: oldpc's visible window, VSync on/off, stock/beta 5 |
| 2 | The cross-process sync on AMD: the fence wait's latency in the OS scheduler, or a silent CPU fallback (section 2) | every GPU-named report is AMD; no AMD machine here | only the reporter's logs: `ring_sync=`, `ring_fence_waits=`, `pacing 1s`, render.log `pass 1s` (asked by the MC through the owner, 2026-11-28 14:0x) |
| 3 | The server's S at every option High and a mid-game multiplayer map (shadows, water reflection, overlay, fog; the `units` stage with many units) | S adds 1:1 to the frame under lockstep | arm A: workstation, hidden, 2554 x 1411, all High, S by stage |
| 4 | Multiplayer per-frame work (EXE -> DLL calls crossing to the server each frame; net state) | the report is multiplayer | not testable through the harness today; a LAN pair of Goldberg instances would be its own ticket |
| 5 | A beta 4 -> beta 5 regression | beta 5 was never in a frame-rate series | no VP 5.5 layout of beta 4 exists (beta 4 was VP 5.4.8): arm A compares beta 5 with stock only, and with 0748's beta 4 numbers across sets (an indication) |

Candidate 3's "every option High" part is weaker since the correction in 1.1 item 2; its mid-game density part stays.

## 4. Ranked causes with measured shares

### 4.1 After this epic's measurement m1440 (2026-11-28 16:1x; 0867 not yet landed)

Source: [frame-rate-1440p-vsync.md](frame-rate-1440p-vsync.md) (impl-0686m; oldpc 13 quiet headed jobs, ABBA; the
workstation in the MC's quiet window 15:10-16:07, grade B, n = 2-3 per arm). All on NVIDIA, beta 5 (0.1b5), VP 5.5.

**What is ruled out on NVIDIA** `[L]`:
- **VSync quantization (candidate 1) at 60 Hz.** oldpc, 1920 x 1080 at 60 Hz, huge T350 at rest: stock and beta 5 both at
  60.00 fps with vsync on. 97-99 % of beta 5's frames are one refresh. The vsync wait sits inside the EXE's Present
  (11.5 ms), and the lockstep wait is 0.11 ms. The chain after Present (E + wait + tail, about 4.6 ms) fits in one
  refresh. At 144/165 Hz it was not measured (no visible high-refresh window allowed on the workstation). By arithmetic
  `[I]`, the measured 7-9 ms chain would take 2 refreshes (72-82 fps), not the report's 33.
- **Every option High (candidate 3, the settings part).** The workstation's instances were already at High in phase 1
  (1.1 item 2).
- **A silent CPU fallback on NVIDIA.** Every product arm ran `ring_sync=fence` with `ring_claim_retries=0`.

**What the patch costs on NVIDIA at the reporter's resolution and settings** `[L]`: 10-30 %, not 4x.

| case | stock fps | beta 5 fps | difference |
|---|---|---|---|
| oldpc huge at rest, vsync off | 184.7 | 165.0 | -19.7 [±4.7] (-10.7 %) |
| workstation Large T200 at rest | 131.2 | 110.6 | -20.6 [±10.9] fps, +1.41 ms a frame |
| workstation Large, dragging | 155.0 | 109.1 | -45.9 [-58.0, -33.8] (-30 %) |
| workstation huge, dragging | 168.9 | 147.3 | -21.6 [-30.0, -13.2] |
| workstation huge at rest | 120.2 | 141.8 | beta 5 not slower (one overlapped launch) |

**Ranked causes with measured shares (NVIDIA; these explain the 10-30 % gap, not the 4x)** `[L]`:

1. **The server's pass on the critical branch** (exact lockstep, D242). On Large T200 at rest S is 6.81 ms against E
   4.98. The frames wait 1.95 ms of the 9.04 ms interval (22 %), and 85 % of presents wait. The largest server
   stage is `units`: 2.90 ms of the 7.61 ms busy time (38 %). This is the Architect's J3 route (record ahead)
   and design 2 (architect-2026-11-25-frame-gap-route.md 5).
2. **The EXE side of the product frame.** head + E + tail is 7.07 ms on Large against stock's whole frame of 7.63 ms.
   The patch's own head and tail (the Present-hook taps, the insertion's take and draw) are 2.1 ms of it. This is the
   frame-gap route's M2/design 6 list.
3. **The CPU fallback, when a driver takes it** (forced on NVIDIA, `ring_sync=cpu`): the `handover` stage goes
   0.23 -> 3.03 ms a frame, S rises by 2.8 ms, and the lockstep wait goes 0.11 -> 2.63 ms. It is silent to the player
   (section 2; since ticket 0875 it is LOUD and in the reports). It does not reach 30 ms on NVIDIA either.

**What stays open for the 4x** `[I]`: the reporters' 30-ms frames with the GPU idle need about 20 ms of waiting that
none of the NVIDIA arms shows. The remaining candidates are AMD's handling of the cross-process fence wait
(candidate 2) and multiplayer per-frame work (candidate 4). In single player, 58-69 EXE->DLL calls a frame cross to the
server at rest (about 7,000-9,600 a second, by the proxy's own snapshots), and 569-575 more are answered locally;
multiplayer's count is unknown. Both are decided by the reporters' diagnostic reports: fork issue #13 attached a
0.1b5h1 report (the MC asks the owner before it is downloaded), and 0869 adds the HAGS state from 0.1b5h2.
(Superseded 2026-11-28 16:3x by 4.2: the report names neither; the cause is the model capture's copy at Unmap.)

### 4.2 The first AMD log: fork issue #13's diagnostic report (read 2026-11-28 16:3x by lead-0686) `[L: the player's logs; I: marked]`

**The report.**
- Made by `vp64helper report` (0861) on the player's own machine. The owner said yes to downloading it (D308).
- It was read as data only. Nothing from it is committed, and no player path is written here.
- The machine: Windows build 26300; AMD Radeon RX 9070 XT, driver 32.0.31044.16; 2560 x 1440 at **170 Hz**; 16 logical
  processors; 32 GB.
- The game: `WaitForVSync = 1`, windowed, back buffer 2554 x 1405, `MSAASamples = 1`. Quality levels (from the ini): overlay 2, shadow 3,
  reflection 1, texture 1, fog 3, terrain detail 3, terrain shadow 3, water 2.
- The builds: proxy build `repo 7ddf644d0` (0.1b5h1), `ServerRenderer = 1`.
- The player's issue reports 30-50 fps with the patch against 140-170 on stock, at the same options.
- The map: the EXE's decal area is 79 x 57 tiles. Whether the game was multiplayer is not in the logs.

**What the logs say.** The composite's run is 17,396 presents; the in-game seconds are 20:58:51-20:59:16 of the log.

1. **The frame is about 20 ms, and VSync is not the limit.** In game `ft_p50` is 19.9 ms and `ft_mean` 19.0, with
   50-51 presents a second.
   - In the front end the same process presented 165-170 a second at 5.9 ms: the 170 Hz vsync cadence, with the same
     hooks installed.
2. **The frame does not wait for the server.**
   - `lockstep 1s` shows `mode=exact` with 0-1 waits a second of 40-58 us.
   - `ring_sync=1` (the fence) in every line: `ring_fence_waits` equals `ring_exact`, `ring_claim_retries=0`, and no
     fallback line anywhere. **No CPU fallback.**
   - The server's `pass 1s` in game: busy mean 2.24-2.26 ms, max 4.1-4.9 ms, with the rest of every pass in `wait`.
     Its largest stages are `prepare` 0.53, `draw` 0.45, `units` 0.36 and `models` 0.31 ms.
   - So the AMD GPU draws the server's picture quickly, and the fence wait is not the cost.
3. **The frame is the EXE's main thread, and most of it is the patch's model capture.** These are the `modelfilter 1s` lines
   (per second, about 50 presents):

   | counter | per second | per present |
   |---|---|---|
   | `copy_ms` (the hook's work at Unmap: forward, copy, tail) | 729-741 ms | **14.3-14.5 ms** |
   | `copy_kb` | 75,364-76,871 KB | about 1,500 KB |
   | `draw_ms` | 66-69 ms | 1.3 ms |
   | `publish_ms` | 25-26 ms | 0.5 ms |
   | `map_direct` / `map_cached` | 202,800-206,856 / 200-204 | about 4,050 / 4 |
   | `tail_kb` | 1,918-1,957 KB | 38 KB |

   - Over the whole run (`modelfilter totals`): copy_ms 200,950 over 16,446 published frames is **12.2 ms a present**.
     copy_kb 20.8 GB is 1,267 KB a present, read at **104 MB/s**. draw 1.12 and publish 0.44 ms a present.
   - The patch's model work is about 16 of the 20 ms frame. Stock's whole frame on this machine is 5.9-7.1 ms (140-170
     fps). The sum fits the report's 4x.
4. **Why it is slow on AMD** `[I: rate match; which buffer kinds were not logged]`.
   - 104 MB/s is the rate of an uncached (write-combined) read. On NVIDIA the uncached tail read measured 129-170 MB/s
     ([frame-cost-exe-side.md](../05-graphics-composition/frame-cost-exe-side.md) 7.1, 1.6).
   - Almost every map here is a **direct map** (about 4,050 a present against 4 cached). A direct map's bytes are copied
     with plain `memcpy` from the driver's pointer (`unit_filter.cpp` `OnUnmap`, 7.1 step 2).
   - The direct path is taken by constant buffers (by design), `WRITE_NO_OVERWRITE` and `WRITE` maps, and a full
     open-map table. Constant buffers were left out of 0719's cached map because "the driver gives them cached memory",
     which was measured on NVIDIA only (1.6: about 881 direct maps a present, cached, 0.22 us each).
   - Reading: the AMD driver hands out write-combined memory for the buffers the copy reads directly, constant buffers
     included most likely. So every direct map's copy is an uncached read: about 3.5 us a map here, against 0.22 on
     NVIDIA.
   - 0758's streaming-load read (`tail_read.h` `TailRead`, 142 MB/s -> 2.3 GB/s on uncached memory, laptop grade A) is
     applied only to the cached maps' tail, not to the direct maps' copy.
   - The player's scene also taps more than ours: `tapped` about 975 draws a present, against 267-343 in 0754's
     workstation views. So there is more to copy.
5. **Another Present hooker is installed** `[L: bytes; I: which program]`.
   - The composite's hook lines show the original first bytes of `IDXGISwapChain::Present`, `Present1`, `ResizeBuffers`
     and both `CreateSwapChain` entry points as `E9 ...`: an inline jump that was already there before our hooks.
   - On a clean system (our c5h-55-c, 2026-11-28 16:28) the same entry points start `8B FF 55 8B EC`.
   - The installer of those jumps is not named in the logs. It could be RTSS/Afterburner (the overlay in the first report
     showed FPS, GPU % and CPU %), the Steam overlay or AMD's own overlay.
   - It does not explain this report's 4x. Our own `copy_ms` (14.3 ms a present, timed inside our Unmap hook) is work
     the frame does whatever hooks Present. The same process presented at 170 fps in the front end with the hooker in
     place.

**Ranked causes, revised** (this replaces 4.1's open question for the AMD reports):

| # | cause | measured share (fork #13, AMD) | status |
|---|---|---|---|
| 1 | The model capture's direct-map copy at Unmap reads write-combined memory on AMD (plain memcpy) | **12.2-14.5 ms of a 19-20 ms frame (65-73 %)** | NEW; fix draft F0 |
| 2 | The model capture's draw and publish on the main thread | 1.3 + 0.5 = 1.8 ms (9 %) | F3 covers the publication |
| 3 | The server's pass and the lockstep wait | 0 here (the server waits 7.9 of each 10 ms pass: busy 2.24 ms); 1.95 ms of 9.04 on NVIDIA Large (4.1) | F2 |
| 4 | The ring's CPU fallback | 0 here (fence in use) | F1 still worth its LOUD line; lower priority |
| 5 | Another Present hooker (RTSS or similar) | not the cost here; a fact for 0877's detection | 0877 |
| 6 | Multiplayer per-frame work | not readable from the logs | F4 waits for a multiplayer report with the same counters |

### 4.3 The ranked list with 0867's triage folded in (2026-11-28 16:4x, lead-0686)

0867 (account B, [frame-rate-triage.md](frame-rate-triage.md)) measured the laptop (Quadro P3000, 1530 x 835) and the
reporter's case list. Its results agree with 4.1 and 4.2:
- **On NVIDIA** `[L]`: the ratio stock / beta 5 is 1.00-1.39 over Tiny, Large T200 (21 civs) and Huge T350, at High and
  0860's Low set, at rest and panning, VSync off and on. The worst case is the many-civ Large map: +4.37 ms a frame at
  rest, +5.18 ms panning.
- **VSync**: 0867 also found no quantization at 60 Hz.
- **The read of mapped dynamic buffers depends on the driver** `[L, mapread bench, 0867 6.1]`. On the laptop, its NVIDIA
  dynamic vertex buffers read at 356-370 MB/s (write-combined) and its constant buffers at 28,494 MB/s (cached). Its
  Intel GPU's buffers read at 11,661-46,812 MB/s.
- 0867 6.1 predicted that an AMD driver's memory could make the copy cost tens of ms (`[I]` there). Fork #13's log
  (4.2) measured it: 12-14 ms a present at 104 MB/s.

**One list** (shares: AMD from fork #13; NVIDIA from m1440 and 0867):

| # | cause | AMD (fork #13) | NVIDIA | ticket |
|---|---|---|---|---|
| 1 | The composite's copy at Unmap reads driver memory on the direct path (constant buffers, `WRITE_NO_OVERWRITE` and `WRITE` maps) and the tail | **12.2-14.5 ms of a 19-20 ms frame** | 0.15-0.73 ms (0867), 0.69-1.04 (0754) | **0878** (F0, p10, hotfix 2). 0867's P3, "no CPU read of driver memory", is F0 step 2 |
| 2 | The wait for the server's picture, growing with the units on screen (`units` stage) | 0 (the frame does not wait) | Large: 56-59 % of the gap on the laptop (units 3.4-3.9 ms a pass); 1.95 of 9.04 ms on the workstation | F2 (0867's P2); design 2 needs the Architect |
| 3 | The EXE side's own work (publication, draw, tail, taps) | 1.8 ms (draw + publish) | 1.6-2.1 ms | F3 (route b) |
| 4 | The ring's CPU fallback | not taken | 2.8-3 ms when forced | 0875 (F1), after 0878 |
| 5 | The post-load idle bakes (about 80 s after a Huge load) | not seen in the log's window | +1.9 ms a frame for about 80 s (laptop) | 0867's P5 (p8): a draft for the MC, not filed by me |
| 6 | Multiplayer per-frame work | not readable | not measured | F4 = 0867's P4, parked until a multiplayer report with the counters |
| 7 | Another Present hooker (RTSS or similar) | present (E9 bytes), not the cost | - | 0877 (detection) |
| - | VSync quantization; the cross-adapter hand-over on hybrid laptops | refuted | refuted at 60 Hz | none |

**Acceptance for the AMD case** (0878): the fork #13 reporter's diagnostic report on the hotfix build, with
`modelfilter` `copy_ms` per present under 1.5 ms and the frame rate near stock's.

**After 0878 (reviewed GOOD by lead-0686, 2026-11-28 18:54):**
- What changed: a direct map on memory that `VirtualQuery` flags `PAGE_WRITECOMBINE` or `PAGE_NOCACHE` is read with
  streaming loads; cached memory keeps memcpy.
- Proven: the same bytes, and NVIDIA is not worse (frame-cost-exe-side.md 9).
- Not measured: the AMD gain. The estimate is 14 -> 2-4 ms a present `[I]`.
- How to read fork #13's next report (`modelfilter` counters and the once-only `direct maps: the first ...` lines):

| report shows | reading | next |
|---|---|---|
| `map_direct_wc` close to `map_direct`, `copy_ms` at most 1.5 ms a present | the fix works on AMD | close the AMD case |
| `map_direct_wc` close to `map_direct`, `copy_ms` above 1.5 ms | flagged and streamed, but the per-map fence and line reads still cost | 0878's step 2: a cached staging for write-combined constant-buffer maps, forwarded whole; it changes the bytes the GPU reads in a map's unwritten part, so it needs the MC's word |
| `map_direct_wc` 0, `copy_ms` still about 12-14 ms | AMD's mapping is write-combined but not flagged | a small follow-up: choose streaming loads by the measured rate (`direct_ms` per `direct_kb` below about 1 GB/s), or `model_direct_stream=all` for that driver |

The h2 report (4.4) is closest to the second row: `map_direct_wc` is half of `map_direct` (not close to all of it), and
`copy_ms` is 3.87 ms a present.

### 4.4 Fork #13 after 0.1b5h2: about 100 against 145 fps, the remaining split (ticket 0919, impl-0919, account A, 2026-11-29) `[L: the player's logs; I: marked]`

The reporter (the same RX 9070 XT machine as 4.2) answered on 2026-11-29: "way better now". They see about 100 fps on the
patch and about 145 on the 32-bit game, in the same view. They also say the 32-bit game draws far fewer farms. Their
`vp64helper report` 20261129-110241 was downloaded under D323 and read as data. Nothing from it is committed, and no
player path is written here.

Commands, per-second tables and the NVIDIA comparison run: `perf/evidence/0919/README.md`. The windowed reader is
`perf/evidence/0919/perpresent0919.py`.

**The report.**
- Build: proxy `repo c44bba594` (0.1b5h2). It has 0878, the streaming read of write-combined direct maps. It has neither
  0876 step 1 (the publication on a worker, 04:11 on 2026-11-29) nor step 2 (the placement merge, 11:23). Checked with
  `git merge-base --is-ancestor`.
- Game settings: windowed, back buffer 2554 x 1405 as in 4.2, and **`WaitForVSync = 0`** (it was 1 in 4.2). The quality
  levels are the same as in 4.2. All `[Renderer]` options are 1, `ServerFarmFields` included.
- Machine: the same driver (32.0.31044.16) at 170 Hz. HAGS is at the default (`HwSchMode` absent). The report lists no
  known overlay program. The composite's hook lines still show `E9` first bytes on `Present`, `Present1`,
  `ResizeBuffers` and both `CreateSwapChain` entry points: another Present hooker is still in place (0877).
- Game: Large map 104 x 64, turn 225. The DLL's player limits are 22 + 41. No line says whether the game is multiplayer.
- What the report keeps: only the first 64 KB and the last 192 KB of each long log. The composite log's in-game part is
  11:01:34-11:01:59: 14 s at rest (11:01:34-47), then 8 s with the camera moving (11:01:48-55, `pacing moving` > 0), then
  the exit.
  - The once-only lines `model_filter: direct maps: the first write-combined/uncached one: protect 0x...` fall in the
    part left out. So the AMD memory's protection value is not in the report.

**The split per present** (`perpresent0919.py`, the `stats`, `lockstep 1s` and `modelfilter 1s` seconds of each window;
thread time summed over the threads that ran it, as in frame-cost-exe-side.md 1.3):

| | AMD h2, at rest | AMD h2, moving | AMD h1 (4.2), at rest | NVIDIA oldpc RTX 2080, at rest |
|---|---|---|---|---|
| window, presents | 11:01:34-47, 1,437 | 11:01:48-55, 1,107 | 20:58:51-20:59:14, 1,159 | 0876 s1 job 025214-5cb0 (arm A), 1,993 |
| frame (`stats` ft_mean) | **9.80 ms (102 fps)** | 7.26 ms (138 fps) | 20.04 ms (50 fps) | 7.55 ms (132 fps) |
| lockstep wait a present | **0.032 ms** (18 % of presents wait) | 0.156 ms (23 %) | 0.001 ms | 1.301 ms (98 %): server-bound |
| draws tapped | 1,236 | 714 | 991 | 450 |
| direct maps / of them write-combined | 4,749 / **2,378 (50.07 %)** | 2,605 / 1,306 (50.13 %) | 4,051 / not counted (before 0878) | 822 / 0 |
| direct read: KB / ms / rate | 1,193 / **2.90** / 412 MB/s (0.61 us a map) | 656 / 1.61 / 408 MB/s | about 1,468 / about 14.3 / about 102 MB/s `[I: copy - tail - forward]` | 206 / 0.17 / 1,244 MB/s (0.20 us a map) |
| tail read: KB / ms / rate | 273 / **0.81** / 337 MB/s | 182 / 0.57 / 321 MB/s | 38 / 0.11 / 355 MB/s | 211 / 0.03 / 7,056 MB/s |
| forward | 0.05 ms | 0.03 | 0.04 | 0.05 |
| `copy_ms` (direct + tail + forward) | **3.87 ms** | 2.31 | 14.48 | 0.29 |
| `draw_ms` (the model tap's draw path) | **1.51 ms** (1.23 us a tapped draw) | 0.85 | 1.32 | 0.84 (1.87 us a tapped draw) |
| `publish_ms` (on the main thread in h1/h2 and in arm A) | **0.60 ms** | 0.35 | 0.49 | 0.38 |
| capture total (copy + draw + publish) | **5.99 ms** | 3.52 | 16.29 | 1.51 |
| server pass (render.log `pass 1s`) | about 205 passes a second, busy 2.61-2.83 ms; prepare 0.59, units 0.56, draw 0.52, models 0.40 | | busy 2.24 ms | |

`an0867.py --report` on the whole report folder prints frame 3.08 ms and copy 0.82 ms. Those figures are diluted: the
tool pools every 1 s line, and the kept head of the log is the menus and the load, at about 860 presents a second. Run on the
at-rest window cut out alone, it prints frame 9.801 ms, `wait_ms` 0.032, `copy_ms` 3.871, `tail_kb` 273.4, server busy
2.755 ms (prepare 0.586, units 0.559, draw 0.521, models 0.401). That is the same as the table. **A player's report must
be read inside an in-game window.**

**What h2 changed** (h1 to h2, both at rest) `[L for the counters; I: two sessions, two views, vsync on in h1]`:
- The direct read went from about 3.5 to 0.61 us a map, and from about 102 to 412 MB/s.
- `copy_ms` went from 14.48 to 3.87 ms a present (-10.61). The whole capture went down by 10.30 ms.
- The frame went from 20.04 to 9.80 ms (-10.24). So **about 1.0 ms of frame per ms of capture**: on AMD the capture is on
  the frame's critical path one for one, even though its counters are thread time.
- 0878's write-combined flag works on AMD: `VirtualQuery` flags the buffers of half the direct maps, and those are now
  read with streaming loads.
  But the streaming read reaches only 337-412 MB/s there. On the RTX 2080 the same instructions read the tail at
  7,056 MB/s, and on the Quadro the bench measured 5-11 GB/s (frame-cost-exe-side.md 7.2).
  - A likely reason `[I, not in the logs]`: the AMD driver puts these dynamic buffers in VRAM that the CPU sees through a
    PCIe BAR (Smart Access Memory / Resizable BAR). There every CPU read crosses the bus. NVIDIA keeps them in system
    memory.
  - Exactly half of the direct maps are flagged in every second (50.07 %, 50.13 %). So one buffer kind of a pair is
    write-combined and the other is cached `[I: which kinds, the once-only lines are cut out]`.

**The remaining gap, by part.** Patch at rest: 9.80 ms. Stock: 145 fps = 6.90 ms (the reporter's figure; it is not in
the logs). Gap: **2.90 ms**.
- The patch's own work on the EXE side is 6.06 ms: capture 5.99, lockstep wait 0.03, the composite's insertion 0.04.
- The rest of the patch's frame is 3.74 ms. Stock's whole frame is 6.90 ms. So the server drawing the world saves the
  EXE about 3.2 ms a frame `[I: residual; it assumes the capture is all on the critical path, as the h1 -> h2 step
  shows]`.
- The gap is therefore the capture's 6.0 ms less that 3.2 ms saving.
- The parts below are in ms a present, each with its share of the 2.90 ms gap. They are not additive to 100 %: each part
  is what its fix would take off.

| # | part | ms a present | share of the 2.90 ms gap | ticket |
|---|---|---|---|---|
| 1 | **The direct maps' read of driver memory, above a cached-memory rate**: 1,193 KB at 412 MB/s against 1,244 MB/s (oldpc's cached constant buffers) | **about 1.94** of the 2.90 `[I: rate difference]` | **about 67 %** | none open: 0878 is done, and its planned step 2 (a cached staging for write-combined constant-buffer maps, forwarded whole; frame-cost-exe-side.md 9.8; it changes the bytes of a map's unwritten part, so it needs the MC's word) has no ticket. **Proposal A** below |
| 2 | **The cached maps' tail read of driver memory** (the unwritten pages, 273 KB at 337 MB/s, against 7,056 MB/s on the RTX 2080) | **about 0.77** of the 0.81 `[I]` | **about 27 %** | none: 0757's route G (forward the staging's bytes instead of reading the driver's; "only on the MC's word; unnecessary with A" on NVIDIA, frame-cost-exe-side.md 7.3). It is necessary on AMD, because route A's streaming read is slow there. **Proposal A** |
| 3 | The model publication on the main thread | 0.60 | about 21 % `[I: 0876 s1 took 0.38 of 0.385 ms off the main thread on oldpc]` | **0876 step 1** (merged 2026-11-29 04:11; in the next build, not in h2) |
| 4 | The placement merge in `ExecuteCommandList` (the tail) | not timed in h2 (no `place_ms`). It was 0.24 ms on oldpc at 450 tapped draws; the constants' dedup was a linear search, so it is likely more at 1,236 `[I]` | at least about 8 % `[I]` | **0876 step 2** (merged 2026-11-29 11:23; oldpc -0.141 ms) |
| 5 | The model tap's draw path | 1.51 | (patch-own work at NVIDIA's cost per draw: 1.23 against 1.87 us a tapped draw; it scales with the 1,236 tapped draws) | none, and not AMD-specific. It is part of what the 3.2 ms saving pays for |
| 6 | The wait for the server's picture (units stage and the rest) | 0.032 at rest; 0.156 in the moving window | 1 % at rest, about 5 % moving | **0909**: small here; the server's 2.7 ms pass is not on the critical path on this machine |
| 7 | EUI unit panel sort and `CanHandleAction` crossings | 0 in these windows (no unit selection: `pacing` ft_max 10-27 ms, no freezes) | 0 for the steady 100 vs 145 | **0917** (done), **0918**: they cut selection hitches, not the steady frame |
| 8 | The post-load bake tap | 0: the windows start about 2.5 min after the load | 0 here | **0899** |
| 9 | EXE->DLL crossing calls | not separable: the h2 proxy log has only whole-run totals (3,852,809 calls out in 15.09 s over load, turn and play) | at most about 0.25 ms a frame `[I: 4.1's 58-69 calls a frame x 3.9 us a call]` | none |

**Prediction for the next build** `[I]`:
- 0876 steps 1-2 take about 0.6-0.9 ms off.
- Proposal A takes about 2.7 ms off.
- Together that is 3.3-3.6 ms, more than the 2.90 ms gap. The patch would then reach about 6.2-6.5 ms (154-161 fps)
  against stock's 145.
- With 0876 alone: about 8.9-9.2 ms (109-112 fps).

**Proposal A for the MC (filed as ticket 0925 on 2026-11-29 and built behind `[Performance] ModelCaptureStaging`: section 4.5; was "not filed"): "AMD: no CPU read of driver memory in the model capture"** (0878 step 2 together
with 0757 route G; 0867 P3's "no CPU read of driver memory"):
- (a) A write-combined (flagged) direct map of a constant buffer is handed a cached staging in `Map` and forwarded whole
  at `Unmap`, as 0719 does for vertex buffers. The read then runs at a cached rate, about 1.2 GB/s or better.
- (b) The cached maps' unwritten tail is forwarded from the staging, not read back from the driver's memory.
- Both change the bytes that the EXE's over-reading draws see in a map's unwritten part. Those bytes are undefined after
  `WRITE_DISCARD` in stock too. Either the MC decides, or it becomes a D255 key with streaming loads as the fallback.
- Acceptance: the reporter's next diagnostic report, read in an in-game window with `perpresent0919.py`. `copy_ms` must
  be at most about 1.0 ms a present at about 1,200 tapped draws, and the frame near stock's.
- Gates: same-bytes checks are not possible for (a) and (b) by design. A picture check on NVIDIA with the key forced, and
  the oldpc A/B for "NVIDIA not worse".

**Smaller proposals (not filed):**
- (B) `vp64helper report` keeps every `model_filter:` once-only line, and the first `direct maps:` lines, from the cut-out
  middle of `shell_composite.log`. Without them the memory kinds an AMD driver hands out cannot be read (0861's
  follow-up).
- (C) `an0867.py --report` takes an in-game window, or skips seconds with `world=0` or over 300 presents. Its
  whole-report figures are diluted as shown above.

**The farms (item 3 of the ticket)** `[L: the h2 logs; L offline and C: farm-fields-layout.md 2.1, 13.1, 18]`:
- **Same farms.** The EXE's farm builder heard 598 improvement events at the load. 172 of them carry the farm's art id and
  pass the builder's flag (`farm_guard: farm-end posts 172`, `failed the builder's tests 426`; farm-builder-calls.log:
  172 `skipped-server-posted`, 426 `skipped-server-post-test-flag`). The server laid out exactly those 172 plots:
  `farmfields totals: plots=172 decals=3763 buildings=172`, 21.9 fields a farm, 172 buildings at a field's centroid.
  Stock lays out the same 172 plots, because its builder acts on the same flagged events (farm-fields-layout.md 1.2). So
  the patch does not draw more farms. (Section numbers in this item are farm-fields-layout.md's.)
- **Fuller farms.** Stock fills less of each farm, for two reasons:
  - The centroid rule drops every field whose centroid falls on a plot that is not a farm. The server keeps that rule
    (0889, 18.3-18.5: confirmed on the product as stock behaviour).
  - On the huge save stock left 37.9 % of farm samples away from block borders without a field, against the server's
    7.6 %, and 15-16 farms a load with the model but no field at all (2.1 class 1, 13.1).
  - Stock also lays farms out anew in a random way each session, and a farm keeps its half-built texture until the next
    load (18.2).
  - So the reporter's "the 32-bit game misdraws a lot of farms" fits stock's known coverage (barer farms and some empty
    ones), not a different farm count `[I: their stock picture is not in the report]`.
- **Cost of the fuller picture: none in this report's frame** `[L wait; I attribution]`.
  - The fields are decals in the server's terrain. The server's pass is not on the critical path here: the lockstep
    wait is 0.032 ms a present.
  - The 172 farm buildings are EXE models in both games. Under `ServerFarmFields = 1` the EXE places them at the
    server's points (0655). They are among the tapped draws, as stock draws them too.
  - The 2.90 ms gap is the capture's AMD read rate (parts 1-2), not the farms.

**Not verified:**
- Stock's 145 fps and its view are the reporter's own figures; there is no stock log.
- h1 and h2 are two sessions with two views, and vsync was on in h1. The one-to-one reading of the capture against the
  frame is an inference across them.
- Head, E and tail cannot be split from this report: the shipped composite runs `lockstep_probe=0`, and h2 has no place
  timer.
- The AMD memory's protection value, and which buffer kinds are the write-combined half, are in the cut-out middle of
  the log.
- Whether Smart Access Memory / Resizable BAR is on is not in the report. The VRAM-over-PCIe reason is a hypothesis.
- No AMD machine here. Proposal A's gain is an estimate from the rates.
- One report, one at-rest window of 14 s and one moving window of 8 s. A launch-level spread cannot be computed. The
  per-second rows at rest vary by less than 4 % (frame 9.66-10.03 ms; `copy_ms` 3.83-3.90 a present).

### 4.5 Proposal A built: no CPU read of driver memory in the model capture (ticket 0925, impl-0925, account B, 2026-11-29/30) `[C: code; L: marked]`

Branch `task-0925-amd-no-cpu-read` from main 6770ffe37. Evidence and scripts: `perf/evidence/0925/`.

**What changed** `[C: shell/composite/unit_filter.cpp, proxy/src/proxy_shell.cpp, options/]`:
- A D255 key, `VP64Options.ini` **`[Performance] ModelCaptureStaging`** (id 48), 0 = off, 1 = on, **default 1 since beta 6**
  (D340, ticket 0980, 2026-11-30: section 4.5.2; was "0 = off (the default until the MC rules on the pictures)"). The proxy
  hands it to the compositor as `VPSHELL_MODEL_CAPTURE_STAGING` before the composite's
  `LoadLibrary` (ProxyShell's boot, beside `VPSHELL_TREAD_FILTER`); a value already in the EXE's environment is kept
  (a test's: the log line `shell: VPSHELL_MODEL_CAPTURE_STAGING already set ... kept`). The compositor's own key is
  `model_capture_staging` (the variable, else `[composite]` of `shell_composite.ini`, where it has no line: a comment
  only; 0 or 1; unset or empty = 1 and anything else a CONFIG ERROR line and 1 since 0980, was unset = 0 and error = 0).
  It acts only with `model_map_cache` 1 or verify; with 0 it logs that it has no effect.
- **(a)** `OnMap`: a `WRITE_DISCARD` map of a `DYNAMIC` constant buffer whose memory counts as write-combined
  (`DirectIsWc`: `VirtualQuery`'s `PAGE_WRITECOMBINE`/`PAGE_NOCACHE`, or every buffer under Wine, 0943's probe) gets a
  cached staging per (buffer, context): `_aligned_malloc`, 64-byte aligned (the EXE may store into a mapped constant
  buffer with aligned SSE stores; the driver's pointer is at least 16-byte aligned), counted in `stage_kb` under 0719's
  64 MB cap. `Unmap` forwards the **whole buffer** (`ByteWidth`) to the driver's pointer before the real `Unmap`, then
  the copy reads the staging. Bytes the EXE did not write in this map reach the GPU as the staging's older bytes (this
  buffer's last map on this context; zeros at the first). Undefined after `WRITE_DISCARD` in stock too.
- **(b)** `OnUnmap`: a cached (0719) map's unwritten pages below the draws' mark (the tail) are **written from the
  staging to the driver's pointer** instead of read from it (0757's route G). The shadow already holds the staging's
  bytes there, so the GPU and the record read the same older bytes. Nothing is read from driver memory in a cached map.
- `WRITE_NO_OVERWRITE` and `WRITE` maps stay direct (0878/0943's streaming read): their unwritten bytes may be in use by
  the GPU, so a staging would first need the driver's bytes, which is the read this avoids.
- Counters on the `modelfilter` lines, after `merge_diff`: `capture_staging` (the key in effect), `map_cb` (constant
  buffer `WRITE_DISCARD` maps the copy wants, any path), `map_cb_staged`, `map_noover` (`WRITE_NO_OVERWRITE`/`WRITE` maps
  the copy wants), `cb_fwd_kb` (inside `fwd_ms`), `tail_fwd_kb` (inside `tail_ms`; `tail_kb` stays the bytes read).
  With `model_map_cache=verify` every new forward is read back (`verify_bad`) and every record read compared (`rec_diff`).

**Offline** `[L, workstation RTX 4080, 2026-11-29 22:5x-23:3x EST, other teams' builds running]`:
- `shell/tests/test_model_filter.py` gained 16 cases (0925 section): off by default with the counters; key on under the
  Wine stub over the five map patterns x `model_map_cache` 1/verify (every constant-buffer map staged, the driver's
  buffers equal what the host wrote, cb1 included (the host's `B` line now checks it), records checked, `tail_kb` 0,
  `map_direct == map_noover`); key on with the stub at Windows (this adapter's constant buffers are cached: none staged;
  the tail forwarded); key 0 under the stub (0943's route); key on with `model_map_cache=0`; a bad value. The stand-in
  suites `test_model_filter.py`, `test_unit_filter.py`, `test_unit_filter_wine.py`, `test_unit_filter_tailread.py`:
  **164 passed** (7 min 40 s); under ASan (`shell/build.cmd asan`) the first, third and fourth: **117 passed** (13 min 48 s), no ASan report. Options `test_options` x86 **1370/1370** (new `TestModelCaptureStaging`); installer
  `test_options_schema.py` 31 OK; `proxy/tools/test_proxy_rt.py` **240/240** (shell unit 585/585 with the env line's
  three cases) against a debug `build_server.py` out of this branch.

**Live, workstation, pictures and counters** `[L, c5h-new-b (mods548, EXE 26577625, VP 5.4.8), 2026-11-29 23:44 -
2026-11-30 00:15 EST, hidden, frame-capped at 30 fps (no timing, D106); this branch's composite, server and proxy built
with C5_VP_RELEASE=5.4.8; a copy of C5H-VP8P-HUGE_0350, the load's camera (the city of Asyut, ships, units, forest), no
input; 3 full-size shots 10 s apart per launch; pictures DIAGNOSTIC (D112)]`. Six launches: off x 3, on x 2, and `wine`
(key on + the TEST ONLY Wine stub, so NVIDIA's constant buffers take route (a) too, + `model_map_cache=verify`).

| launch | presents published | `map_cb` / staged | `map_direct` | `map_noover` | `tail_kb` read | `tail_fwd_kb` | `cb_fwd_kb` | verify |
|---|---|---|---|---|---|---|---|---|
| off1 | 2,560 | 2,085,775 / 0 | 2,085,775 | 0 | 619,027 | 0 | 0 | - |
| on1 | 2,416 | 2,040,240 / 0 | 2,040,240 | 0 | **0** | 581,287 | 0 | - |
| wine | 2,507 | 2,085,461 / **2,085,461** | **0** | 0 | **0** | 618,440 | 522,289 | `verify_bad` 0 over 1,416,901 KB, `rec_diff` 0 over 446,192 KB, `rec_noold` 0, `late_pages` 0, `stage_fail` 0, `stage_kb` 3,075 |
| on2 | 2,553 | - / 0 | - | 0 | **0** | 622,204 | 0 | - |

- **Every direct map of the EXE here is a constant-buffer `WRITE_DISCARD` map** (`map_direct == map_cb`, about 815 a
  present; `map_noover` 0). So on AMD the write-combined half of 4.4's direct maps is constant buffers most likely, all
  of it covered by (a) `[I: one NVIDIA scene; fork #13's report did not count kinds]`. Under Wine the "gap" of
  proton-dxvk-frame-rate.md 2.5 item 3 (`WRITE_NO_OVERWRITE`/`WRITE` direct maps not staged) is empty in this scene `[L]`.
- On NVIDIA (constant buffers cached, `map_direct_wc` 0) the key changes only (b): 240-244 KB of tail a present written
  instead of read.
- Route (a) on a whole live game (the `wine` arm): every constant-buffer map staged, 0 differences between what the
  record read and what the driver holds after the forward, 3 MB of stagings.
- **Pictures:** the scene differs from launch to launch on its own: water, sway, units' idle animation, and the city's
  building variants are chosen anew at each load (off1 against off2: 18-22 % of pixels over a difference of 24, the
  whole frame). Within the pixels two "off" launches agree on (66-72 % of the frame, `stable0925.py`), the third "off"
  launch differs on **7.5-14.6 %** of them; the "on" and `wine` launches on **6.0-8.6 %**. So the key's pictures are
  inside the launch-to-launch noise, and no shot shows a defect (no missing, torn or misplaced model; interface the
  same). `picdiff0925.py` and `stable0925.py` print the numbers; shots and logs in `C:/c5-64bit-work/0925/pic2/` (not
  committed).
- The scene library's replay does not exercise the change: a bundle carries the model tap as recorded, and the server's
  code is unchanged, so rule A replays are the same by construction `[C]`.

**Wine/Proton (acceptance 6)** `[C; L offline]`: the key covers it. Under Wine `DirectIsWc` is true for every buffer (0943),
so with the key every constant-buffer `WRITE_DISCARD` map takes route (a) and every cached map's tail route (b); the stand-in
cases run exactly that through the stub. `WRITE_NO_OVERWRITE`/`WRITE` direct maps stay on 0943's streaming read; there were
none in the live scene above.

**oldpc, NVIDIA not worse (acceptance 4):** 4.5.1 below: not worse, and the copy is 0.018 ms a present shorter.

#### 4.5.1 oldpc: grade A, key 0 against 1 `[L, oldpc RTX 2080, testbed tb1-55 (VP 5.5, EXE 26577625), 2026-11-30 02:24-03:31 EST]`

- Setup: 0876 step 2's job with this key (`perf/evidence/0925/job0925.py`, `series0876.sh`): 1920 x 1080 at 60 Hz,
  visible window, vsync off, every quality option High, `VP55-HUGE_0350-B` at the load's camera, the 60 s idle window.
  The SHIP: this branch's server.exe, proxy and composite (`2c0d073b...`) with 0.1b5h3's x64 DLL (PGO, `c9ee1120...`),
  libraries and purity.tsv (`mkship0925.sh`). The arm is `[Performance] ModelCaptureStaging` 0 (A) or 1 (B) in the
  options file the job writes; each run's composite log shows the key in force (`capture_staging=0/1` on every line,
  the proxy's `VPSHELL_MODEL_CAPTURE_STAGING=<n> set` line), and job5043's restore left every laid file equal to before
  (`restored_equal_before` all true, the options file included).
- 12 quiet headed jobs, one at a time, ABBA x 3 (A B B A A B B A A B B A), 6 an arm; `quiet: alone=True` on each,
  foreign load 0.28-0.50 cores (`undisturbed=False` as on every oldpc job of the night). Split by
  `perf/evidence/0925/an0925.py` (= `an0876.py`), launch means, Welch 95 %: `perf/evidence/0925/oldpc-an.txt`.

| ms a present (launch means) | A (key 0) | B (key 1) | B - A [95 %] |
|---|---|---|---|
| copy at Unmap (`copy_ms`, primary) | 0.283 | 0.266 | **-0.018 [+-0.006]** |
| E (the EXE's frame between the hook's return and the next Present) | 4.523 | 4.454 | -0.069 [+-0.075] |
| wait for the server | 1.864 | 1.890 | +0.026 [+-0.123] |
| interval (the frame) | 7.478 | 7.424 | -0.055 [+-0.120] |
| head / tail | 0.846 / 0.229 | 0.836 / 0.228 | -0.010 [+-0.018] / -0.002 [+-0.002] |
| draw_rec / publish / place | 0.760 / 0.403 / 0.095 | 0.748 / 0.397 / 0.094 | -0.012 [+-0.011] / -0.005 [+-0.005] / -0.001 [+-0.001] |

- **NVIDIA is not worse** `[L, grade A]`: no stretch is longer with the key; the copy is shorter by 0.018 ms a present,
  which is (b) alone on this card (its constant buffers are cached, so (a) does not fire): the tail's streaming read
  (0758) of write-combined memory replaced by a write of the same pages. The frame does not move outside the noise.
- Two earlier jobs (20261130-021349-0d29, -021918-a766) are not counted: the first form of the job set the key in the
  job's own environment, which does not reach the game (the proxy logged it unset and set 0). The harness builds the
  game's environment; a product key goes through the options file.

**Not verified (4.5 and 4.5.1):**
- The AMD gain: no AMD GPU here. Predicted from 4.4: the direct read (1.94 ms) and the tail (0.77 ms) leave the critical
  path for a cached read and a write-combined write, about 2.7 ms a present `[I]`. Fork #13's next report on beta 6 with
  the key on, read with `perpresent0919.py` in an in-game window, decides (`copy_ms` at most about 1.0 ms a present at
  about 1,200 tapped draws). The key ships on by default from beta 6 (D340, 4.5.2), so the report needs no setting.
- Whether AMD's write-combined direct maps are all constant buffers (the counters `map_cb`/`map_cb_staged` against
  `map_direct_wc` in the next report say).
- The forward's cost on AMD: whole constant buffers written to write-combined memory (about 200 KB a present at 815 maps
  here, 1.2 MB at fork #13's 4,749) `[I: posted writes, several GB/s]`.
- Proton live: no Linux machine.
- The workstation pictures ran VP 5.4.8 on EXE 26577625; the oldpc series ran VP 5.5.

#### 4.5.2 On by default from beta 6 (D340, ticket 0980, account B, 2026-11-30) `[C: code; L: offline tests, marked]`

Branch `task-0980-capture-staging-default` from main fa083b05b. D340 (the owner, 2026-11-30 10:1x): the key defaults to 1
from beta 6, on 4.5's pictures and 4.5.1's NVIDIA grade A; fork #13's reporter confirms the AMD gain on beta 6.

**Both defaults agree** `[C]`:
- `options/src/vp64_options.cpp` row 48: default 1 (range 0-1 unchanged). Help text: "1 = on (default)" first, then
  "0 = off"; the default file the proxy writes for a missing `VP64Options.ini` says `; ModelCaptureStaging = 1`.
- The compositor (`shell/composite/unit_filter.cpp`, the `model_capture_staging` read): unset or empty = 1, a bad value =
  CONFIG ERROR and 1 (was 0 and 0), so a compositor started without the proxy's `VPSHELL_MODEL_CAPTURE_STAGING` runs the
  same route as the product. The key has no line in `shell_composite.ini`: unit_filter.cpp reads it itself, and
  `test_config_defaults.py` fails on an ini key the composite's `ReadConfig` does not log; the ini names it in a comment.
- The proxy (`proxy_shell.cpp`) is unchanged: it always sets the variable from the option (1 now unless the file says 0).
- The release option sets (`tools/release/releases/Release-5.4.8.json`, `Release-5.5.json`) do not name the key, so the
  table's default applies; the installer's page starts the box ticked (`options_schema.py`: the table's default overlaid
  by the set) unless the player's file says `ModelCaptureStaging = 0` (`patch64.iss` `OptLoad` reads the player's
  uncommented lines).

**An update from 0.1b5h3** `[C: install.iss P64KeepPlayerValues / P64MergeChoices, patch64.iss OptLoad; options parser]`:
the key is new in beta 6 (0925 merged 2026-11-30 03:44, after 0.1b5h3), so a 0.1b5h3 file has no line for it and takes 1.
The page starts ticked; a ticked box equal to the default is not written into a file that does not set the key, so the
file stays without a line and the proxy takes 1. A file that says `ModelCaptureStaging = 0` (written by hand) keeps 0: the
page starts unticked and writes 0 back. A commented line (`; ModelCaptureStaging = 0`) counts as no line, so 1.
`test_options` checks the three file cases (`TestModelCaptureStaging`).

**Tests** `[L, workstation, 2026-11-30 10:22-10:53 EST, no game, no timing]` (`server/evidence/0980/README.md`):
`test_options` x86 and x64 1401/1401, ASan 1401; installer `test_options_schema.py` 31 OK; server + proxy at the lock's
pin built; `test_proxy_rt.py` 240/240 (shell unit 585/585); `test_options_boot.py` 13/13; stand-in suites (model filter,
unit filter, Wine, tail read, config defaults) 178 passed, under ASan (the first, third and fourth) 118 passed; the
units, unitfeed, units-extras, extras, hidden-embark and defer-AI-diplomacy builders linked and passed.
The stand-in suites written before D340 for the read routes pin `model_capture_staging=0` (0758's tail read in
`test_unit_filter_tailread.py`, 0943's Wine read in `test_unit_filter_wine.py`'s `run_case`): with 1 the tail is forwarded
and under the Wine stub every constant-buffer map is staged, so they would no longer reach the code they test.
`test_model_filter.py`: "on by default" (key empty = 1: `tail_kb` 0, the tail forwarded, one `model_capture_staging=1`
line), "off when set 0" (the old default case), and a bad value now gives 1.

**Not verified:** no live run with the new default (D340 rests on 4.5/4.5.1's runs with the key set to 1 in the options
file, which is the same code path); the AMD gain itself (fork #13's report on beta 6).
