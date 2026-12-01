# The once-a-second hitch under Proton that comes only with the focus (fork #18, ticket 0945, 2026-11-29)

Fork #18's reporter (Linux, Proton, AMD RX 9070 XT under RADV/DXVK; the machine and the earlier findings are in
[proton-dxvk-frame-rate.md](proton-dxvk-frame-rate.md)) answered on 2026-11-29 17:01 EST:
1. on the 32-bit game (no patch) the 1% lows are the same focused or not;
2. with the patch, the pointer's place (map, panel, top bar) does not change the hitch.

So the once-a-second hitch of about 14 ms that ends when Civ V loses the focus (that file, 2.3) comes with the patch only.
This file is what ticket 0945 found about it. The reporter's files were read in place as data (D323), nothing of theirs is
committed; readers and derived numbers: `server/evidence/0945/` (its README).

Confidence: `[L]` = the reporter's logs (named) or our own runs (named); `[C]` = the code at the reporter's build
(proxy repo c44bba594, 0.1b5h2) and at main 164bee5b9; `[I]` = inferred, with what would confirm it.

**Current state (2026-11-29 19:45 EST): found, and it is not Proton's.**
- **The cause: the EXE's world soundscape asks the DLL about the plots around the view once a second, only while the game
  has the focus, and with the patch every one of those questions crosses to the server.** On oldpc (Windows) at a
  zoomed-out view of 572 tiles that is one burst of 1,891 `GetPlot` and 13,815 crossings a second, and the frame that
  carries it is 8.9 ms longer (median of the frame maxima: 24.96 against 16.11 ms); unfocused there is no burst `[L]`
  (section 3.2). At the default view of 106 tiles the burst is 3,973 crossings and about 2.5 ms, inside oldpc's jitter
  (section 3.1). Stock at the same zoomed-out view has no such frame (3.3).
- **It fits every fact of fork #18** `[L for the logs; I for the size]`: the reporter's hitch follows the focus second for
  second (31 of 31 focused seconds, 1 of 59 unfocused, section 1); their view was 606 tiles; at 0.65-0.72 us a crossing a
  burst of that size is about 14-15 ms; zoomed in (about 102 tiles) step 1 shows no 14 ms frame; the pointer's place does
  not matter; the 32-bit game makes the same queries inside its own process.
- **No counter the patch keeps showed it** `[L]`: the crossings are timed per method in vpproxy-calls.tsv, but no
  per-second line counts them, and the composite's and server's counters do not move with the focus (section 1.3).
- **Windows players have it too** at zoomed-out views (section 3.2); fork #13's Windows 1% lows were not asked.
- **Fixed offline-built and measured on oldpc (ticket 0951, 2026-11-30, section 6)**: the plot block answers the soundscape from one batched call per run of plots under the epoch rule; on oldpc zoomed out the once-a-second long frame is gone (0.03-0.27 frames >= mean+10 ms a second focused, stock 0.03-0.17; before 1.0-1.25) and the crossings of the burst fall from 13,815 to about 170. Branch task-0951-soundscape, not merged; fork #18 not yet tested.
- **What the patch could do** (section 4; the MC's to file): answer the soundscape's plot queries without a crossing.
- **The dips to 26 fps zoomed in on 0.1b5h3 (ticket 0982, 2026-11-30, section 7)** are a different thing: single frames
  about 31 ms longer, on a 5 s clock, in the front end too and focused or not, outside everything the patch times; not
  shown to be the patch's, most likely the system's `[I]`. The zoomed-in 1% low that is lower with the focus has the
  soundscape burst's shape (one frame a second about 0.5 ms longer), which 0951 removes.
- **The A/B for the reporter** (section 4): the 1% low focused, zoomed fully in against fully out. The two switches first
  thought of (`KeyboardHookThread`, `WindowTitlePrefix`) are not needed for it. The draft reply is in the ticket.

## 1. The focus in the reporter's logs `[L]`

### 1.1 Where the focus is logged

The EXE asks for its low-level keyboard hook in its `WM_ACTIVATE` handler when the window is activated and releases it when
it is deactivated ([keyboard-hook-and-hangs.md](../02-exe-internals/keyboard-hook-and-hangs.md) section 3, `[C]`). With
`[Proxy] KeyboardHookThread = 1` (the default) both calls reach the proxy's thunks, and `ProxyKbHook::OnUpdate` logs into
vpproxy.log, at most once per 10 s, `kbhook: the EXE asked for its hook N time(s) and released it M time(s) (request now
on|off; ...)` (`proxy/src/proxy_kbhook.cpp` `UpdateOn`, `[C]`). "request now on" = the game's window has the focus.

- The line comes from the game-core thread's Update (about 5.5 a second in that session: 656 Updates in 120 s), so one
  change after a quiet 10 s is placed to within one Update; several changes, or one inside the 10 s limit, leave the
  state unknown between two lines.
- vpproxy.log's clock is seconds since the proxy loaded. The offset to the wall clock of shell_composite.log and render.log
  is taken at the server's stop: the proxy's `sending kRt_Shutdown` against render.log's `state READY -> STOPPED`
  (`focus0945.py`). For step 2's run: wall = proxy + 20:13:05.571 (proxy 168.218 s, render.log 20:15:53.789).

### 1.2 Step 2's run (arm 2: `VPSHELL_MODEL_DIRECT_STREAM=all`; run folder 20261129-201305, its composite log)

The focus lines, in wall-clock time:

| proxy s | wall | the EXE's requests (asked / released) | focus after it |
|---|---|---|---|
| 0.798 | 20:13:06.4 | boot: "the game was in front" | on |
| 78.306 | 20:14:23.9 | 0 / 1 | off |
| 88.403 | 20:14:34.0 | 2 / 3: four changes in 10 s | off (unknown in 20:14:23.9-20:14:34.0) |
| 130.845 | 20:15:16.4 | 3 / 3 | on |
| 141.763 | 20:15:27.3 | 3 / 4 | off |
| 160.715 | 20:15:46.3 | 4 / 4 | on (until the exit at 20:15:53) |

Per second of the composite's `stats` lines, 20:14:04-20:15:47 (`derived-focus.txt`; "hitch" = `ft_max` >= `ft_mean` + 10 ms):

| focus state over the second | seconds | with a hitch | `ft_max` in them |
|---|---|---|---|
| focused (20:14:04-23, 20:15:17-26, 20:15:47) | 31 | **31** | 24.7-26.6 ms; 43.5 ms once (20:14:15) |
| not focused (20:14:35-20:15:15, 20:15:28-45) | 59 | **1** | 11.5-13.5 ms; the one: 42.5 ms at 20:14:35 |
| changing or unknown | 14 | 2 | 20:14:29 (25.9 ms, inside the unknown span) and 20:15:27 (42.8 ms, the second of the change) |

- *(Added 2026-11-30, ticket 0982, section 7.1:)* the 43.5 ms (20:14:15), 42.5 ms (20:14:35) and 42.8 ms (20:15:27)
  frames are not this hitch but a separate stall of about 31 ms on a 5 s clock, focused or not, also in the front end
  (section 7).
- The stretches that proton-dxvk-frame-rate.md 2.3 called "a periodic hitch in other stretches" (20:14:08-24, 20:15:17-27)
  are the focused ones; its 46 s "at rest" (20:14:30-20:15:15) was the reporter in another window. *(Its text said "at
  rest" only; the focus is added here, 2026-11-29, 0945. That file is 0943's; the MC links the two.)*
- The seconds of a change (20:15:16 and 20:15:46, off -> on) have a smaller maximum (17.2 and 17.6 ms) and the next second
  the full one, so the first hitch comes within about a second of the activation `[L]`.
- Each focused second has one such frame: `ft_p99` stays at 12-16 ms with about 89 frames a second.
- The world age `age_max` (pacing 1s) moves with it: 24.5 ms focused against 10.9 ms unfocused, so the frame shown after
  the long one is the server's last frame; the server is not late (its pass is the same, 1.3).

### 1.3 What moves with the focus, counter by counter `[L]`

`keydiff0945.py` (every numeric key of every per-second line, focused seconds 20:15:17-26 against the adjacent unfocused
20:15:28-45, both after the post-load bakes; the counters that only count up are ignored):

| log | key | focused | not focused |
|---|---|---|---|
| shell_composite.log `stats` | `ft_max` | 25.55 ms | 12.14 ms |
| `stats` | `ft_p99` | 13.01 ms | 11.83 ms |
| `pacing 1s` | `age_max` / `wui_max` | 24.46 / 25.55 ms | 10.85 / 12.15 ms |
| `lockstep 1s` | `uv_us_p99` | 4.75 us | 3.86 us |
| render.log `pass 1s` | `wait` (the server waiting for the EXE) | 20.60 | 6.03 |
| `pass 1s` | `fog`, `units`, `terrain` | 0.09 / 0.16 / 0.67 ms | 0.04 / 0.23 / 0.50 ms |

- Everything else is within 5 %: the composite's own time (`comp_mean` 0.012 ms both, `comp_max` 0.025 / 0.020 ms), the
  lockstep (0 waits both), the model capture (`modelfilter 1s` direct and tail reads, copy, publish), the unit filter, the
  server's busy time, prepare, draw, handover and wake per pass.
- So the extra ~14 ms is inside the EXE's frame outside every part the patch times: the EXE's own code, its Present
  (DXVK), or the process being held by something else `[L for the counters; I for the place]`. The server's longer
  `wait` is the effect (it waits for the late EXE), not the cause.

### 1.4 Step 1's run (arm 1, as shipped; one session, the game in front the whole time) `[L]`

No focus change is logged (only the boot line: "the game was in front"). Zoomed in, before the model tap started, the
seconds 18:39:48, 49, 50 and 52 (about 200 frames a second, `ft_mean` 4.7-8.1 ms) have `ft_max` 6.8-12.2 ms: no 14 ms
hitch in those 4 s. From the zoom out on (18:39:53) every second's `ft_max` is 10-28 ms over a 25-41 ms mean; arm 1's frames
vary too much to single out the hitch. Whether the hitch needs the zoomed-out view (or the model tap) is open: 4 s right
after a load are too few to say `[I]`.

## 2. The parts of the patch that act about once a second or depend on the focus `[C]`

Searched at main 164bee5b9 and read at the reporter's build where it matters: `proxy/src`, `proxy/helper`,
`shell/composite`, `shell/frame`, `shell/common`, `server/src`, for `GetForegroundWindow`, `GetActiveWindow`, `WM_ACTIVATE`,
`focus`, `IsIconic`, hooks, timers (`SetTimer`, waitable timers, `timeBeginPeriod`), message pumps and 1000 ms periods.

| part | what it does, how often | depends on the focus | in the reporter's session |
|---|---|---|---|
| **keyboard-hook helper** (`proxy_kbhook.cpp`, ticket 0720) | a proxy thread that only pumps `GetMessageW`; it installs its own `WH_KEYBOARD_LL` hook while the EXE's request is on and removes it when it goes off; the hook procedure runs only on key events | **yes**: the EXE's requests follow its `WM_ACTIVATE`, so the hook exists exactly while the game is in front (stock keeps its hooks on the main thread whether in front or not: keyboard-hook-and-hangs.md 3) | on; 4 activations, 4 releases, 9 key events in 168 s |
| **window-title keeper** (`proxy_pack.cpp` `KeeperThread`, ticket 0680) | a proxy thread, **every 1000 ms**: `EnumWindows` over every top-level window, for each `GetWindowThreadProcessId`, `GetWindow(GW_OWNER)` and `GetClassNameA` (and `GetWindowRect` for the EXE's class), then `InternalGetWindowText` of the game window; `WM_SETTEXT` (SendMessageTimeout 250 ms) only when the title lost the prefix | no, in the code | 167 ticks, 1 title change, 0 re-applications, 12 failed sends at the start (error 1460 before the window answered) |
| smooth wheel (`proxy_wheel.cpp`, 0755) | the EXE's `PeekMessageW` import slot; calls `GetForegroundWindow` only while a wheel remainder is held (at most 400 ms after a partial notch) | only then | 7 wheel messages in the session |
| view-mask watcher (`proxy_shell.cpp`) | a proxy thread every 10 ms (high-resolution waitable timer) | no | on |
| farm guard watcher (`proxy_farm_guard.cpp`) | a proxy thread on its own tick | no | on |
| composite control thread (`shell_composite.cpp`) | every 500 ms: the ini's file time and `VPSHELL_SECTION`; every 2 s (ticket 0877, if in the build): the module scan, the hook bytes, `IsIconic` of the game window; `pacing 1s` and `vidmem 10s` lines | no | `pacing 1s` every second in both states |
| composite per-second lines on the EXE's main thread | `stats`, `unitfilter 1s`, `modelfilter 1s`, `lockstep 1s` (and their totals) | no | written in the unfocused seconds too, which have no hitch: not the hitch `[L]` |
| proxy pacing (`proxy_pacing.cpp`) | the game-core thread's Update; its counter lines every 60 s | no | on |
| server 1 s lines (render.log `pass 1s`, `host 1s`, ...) | the server process | no | the server's busy time is the same in both states `[L]` |
| focus guard (`tools/harness/native/focus_guard.cpp`), the server's guard (`CIVBG_GUARD=1`) | harness only: never in a player's game | - | absent |
| vp64helper.exe | started only for a failure report or a popup; does not run under Wine for the run folder (0924 step 1) | no | not running |
| Steam overlay | under Proton a Vulkan layer and `LD_PRELOAD` in every process the game starts, server.exe included (a DXVK device without a swap chain) `[I]`; no part of the patch talks to Steam once a second `[C]` | - | - |

There is no `SetTimer`, `timeBeginPeriod` or `MsgWaitForMultipleObjects` in the product's EXE-side code `[C]`.

## 3. The same pattern on Windows: not seen at the default view, seen zoomed out `[L]`

*(Heading corrected 2026-11-29 by 0945 itself, after 3.2: it said "not seen", true only at the save's default view; 3.2.)*

oldpc, 2026-11-29 18:32-18:55 EST, jobs `20261129-183211-1832` (P, 0.1b5h2's product) and `20261129-184122-9d77` (S,
stock), each with blocks N30, F40, N40, F40, N40 (`an0945.py`, `derived-oldpc.txt`). Every focus call took, and every 2 s
sample saw the intended window in front (F: the game 20 of 20; N: the decoy 14-19 of 14-19). In the product the EXE saw
each change: the proxy's kbhook lines show "request now on" at each F block and "off" at each N block.

| arm | block | frames (Lua) | mean | max | frames >= mean + 10 ms | composite seconds with `ft_max` >= `ft_mean` + 10 |
|---|---|---|---|---|---|---|
| P | N1 (30 s) | 3,612 | 8.36 ms | 25 ms | 2 | 1 of 28 |
| P | F2 (40 s) | 5,085 | 7.87 ms | 23 ms | 1 | **0 of 38** |
| P | N3 (40 s) | 5,041 | 7.94 ms | 24 ms | 7 | 3 of 38 |
| P | F4 (40 s) | 5,012 | 8.01 ms | 21 ms | 5 | **4 of 38** |
| P | N5 (40 s) | 5,030 | 7.97 ms | 34 ms | 18 | 5 of 38 |
| S | N1 / F2 / N3 / F4 / N5 | 4,965-6,616 | 6.08-6.11 ms | 14-24 ms | 2 / 1 / 3 / 0 / 2 | - |

- No once-a-second long frame while focused, in either arm, at this view (106 visible tiles); the focused blocks are not
  worse than the unfocused ones.
- A finer look at the product's per-frame lockstep CSV (frames 2, 3 or 5 ms over the block's median, folded on periods
  0.95-1.05 s) finds no 1 Hz component that the focused blocks have and the unfocused ones lack (scratch script; the best
  fold of each block is 2-4 times the random level in every block alike, the look-elsewhere level of a 201-period scan).
- **One EXE behaviour does follow the focus** `[L]`: the proxy's per-block counters show the plot queries of the EXE's
  world soundscape (the ambient sound of the plots in view: `ICvMap1::GetPlot`, `ICvPlot1::IsRevealed`,
  `GetImprovementType`, `GetFeatureType`, `GetActiveFogOfWarMode`, `GetTerrainType`, `IsRiver`,
  `ICvGameContext1::GetTerrainInfo` and `ICvTerrainInfo1::GetWorldSoundscapeScriptId`, the feature's too) at about 505
  `GetPlot` a second focused against 170 unfocused, the same group at the same ratio (the unfocused share is an
  artefact: a block's snapshot also counts the seconds between the block before and its own focus change; the 100 ms
  probe of 3.1 sees none unfocused). In stock they are calls inside the
  EXE's process; with the patch each one but the two info getters crosses to the server (plots are not canonical:
  [proxy-design.md](../03-dll-engine-boundary/proxy-design.md) 16.1). Per call 0.55-0.73 us on oldpc and 0.65-0.72 us in
  the reporter's session (vpproxy-calls.tsv `seconds` / `calls`, both builds 0.1b5h2; the reporter's totals include the
  load, so their focused rate is not known). Whether the group comes as one burst a second, and how many plots a burst
  holds at the reporter's zoomed-out 1440p view: section 3.1.

### 3.1 The soundscape's once-a-second burst `[L]`

Job `20261129-185546-e9b5` (P, blocks N30, F40, f20, n20, N40, F40; in the probe blocks f3 and n4 the job takes the proxy's
counter snapshot every 100 ms; `burst0945.py`):
- **Focused (f3): one burst every second, nothing between.** 19 of 183 snapshots hold the whole group, spaced 0.995 s
  (median; 0.86-1.14 s on the proxy's snapshot clock); the others hold none of it. **Not focused (n4): no call of the
  group** in 151 snapshots.
- **One burst, at this view** (the server's `visible=106` tiles, the camera where the save's load puts it): `GetPlot` 505,
  `IsRevealed` 545, `GetImprovementType` 505, `GetFeatureType` 505, `GetActiveFogOfWarMode` 505, `GetTerrainType` 467,
  the terrain's `GetWorldSoundscapeScriptId` 467, `IsRiver` 252, the feature's `GetWorldSoundscapeScriptId` 46, all
  crossings; `GetTerrainInfo` 467 and `GetFeatureInfo` 46 answered locally. With the lock syncs and mirror misses it
  brings: **3,973 crossings more than a 100 ms snapshot without it.** So the EXE asks about 5 plots for each visible tile.
- **Its cost on Windows**: at 0.55-0.73 us a crossing, about 2.5 ms in one frame. The burst snapshots' `frame_ms_max` is
  10.17 ms (median) against 9.39 ms in the others: inside oldpc's own jitter, which is why section 3 sees no hitch.
- In stock the same queries are calls inside the EXE's process into the 32-bit DLL (no crossing).

**At the reporter's view** `[I]`: step 2's server saw `visible=606` tiles at 20:15:2x, 5.7 times oldpc's 106. *(Corrected
2026-11-29 by 3.2's measurement: this paragraph scaled the burst in proportion, "about 2,900 plots and 22,600
crossings, about 15 ms"; at 572 tiles oldpc measured 1,891 plots, 13,815 crossings and +8.9 ms.)* Zoomed in (step 1, 18:39:48-52, about 102 visible tiles) it would
be about 2.7 ms, and those seconds show no 14 ms frame (1.4). Their two sessions' totals agree in size: step 2 has 24,084
more terrain `GetWorldSoundscapeScriptId` and 26,536 more `GetPlot` than step 1, for about 18 more focused seconds in
game, about 1,340 and 1,470 a second against oldpc's 467 and 505 `[I: the loads' shares assumed equal]`. Section 3.2
measures the zoomed-out burst on Windows.

### 3.2 Zoomed out on Windows: the hitch is there `[L]`

Job `20261129-191222-fdbd` (P, 0.1b5h2; 30 wheel ticks toward the player at the client's centre before the blocks, as
capture_job's wide case; blocks N20, F30, f20, n20, F30; oldpc 19:12-19:22 EST). The server's view: `visible=572` tiles
(the reporter's step 2: 606).

| block | frames (Lua) | mean | max | frames >= median + 10 ms (lockstep CSV) | composite seconds with a 10 ms frame |
|---|---|---|---|---|---|
| N1 (20 s, the first after the zoom) | 1,308 | 15.46 ms | 49 ms | 24 (1.33 a second) | 10 of 18 |
| **F2** (30 s) | 2,052 | 14.93 ms | 43 ms | **28 (1.00 a second)** | **13 of 27** |
| **f3** (20 s, the probe) | 1,352 | 14.87 ms | 41 ms | **18 (1.00 a second)** | 11 of 18 |
| n4 (20 s, the probe) | 1,353 | 14.94 ms | 36 ms | 7 (0.39 a second) | 5 of 17 |
| **F5** (30 s) | 2,053 | 14.94 ms | 38 ms | **35 (1.25 a second)** | **14 of 27** |

- **The burst** (f3, `burst0945.py`): 18 of 181 snapshots, spaced 1.001 s (median), each **1,891 `GetPlot` and 13,815
  crossings** more than the others; n4: none in 150 snapshots.
- **Its frame**: the burst snapshots' `frame_ms_max` is **24.96 ms** (median; mean 26.71) against **16.11 ms** (mean
  16.74) in the others, and n4's is 16.13 ms: **+8.9 ms once a second**, 0.64 us a crossing. Their `frame_ms_mean` is
  17.31 against 14.67 ms.
- So the EXE asks 3.3 plots per visible tile here (505 for 106 tiles at the default view: 4.8); the burst grows with the
  view but less than in proportion.
- N1 is noisier than n4 (the zoom's own settling, the bakes of the new view); it is not used.
- Stock at the same view: section 3.3.

At the reporter's 606 tiles the burst would be a little larger than oldpc's 1,891 plots, and the hitch 14 ms rather than
9 ms fits a crossing that costs a little more under Proton or a larger burst at 1440p `[I]`.

### 3.3 Stock zoomed out: no hitch `[L]`

Job `20261129-192209-0d16` (S, the same 30 wheel ticks and blocks, oldpc, ended 19:41 EST; Lua frame histogram):

| block | frames | mean | max | frames >= mean + 10 ms |
|---|---|---|---|---|
| N1 | 1,811 | 11.11 ms | 30 ms | 1 (0.05 a second) |
| **F2** | 2,995 | 10.23 ms | 25 ms | **2 (0.07 a second)** |
| **f3** | 1,981 | 10.21 ms | 21 ms | **1 (0.05 a second)** |
| n4 | 1,990 | 10.28 ms | 26 ms | 6 (0.30 a second) |
| **F5** | 2,942 | 10.26 ms | 24 ms | **1 (0.03 a second)** |

Stock makes the same queries inside its own process and has no once-a-second long frame focused; the product at the same
view has one a second (3.2: 1.00-1.25 a second focused). Stock unzoomed with probe blocks (job `20261129-190937-3051`):
0-0.27 a second in every block.

### 3.4 The job

The job: `server/evidence/0945/job0945.py` (perf/evidence/0686/m1440/job_m1440.py's quiet headed job with the windows
replaced by focus blocks), submitted by `server/evidence/0945/submit0945.sh` with the 0.1b5h2 payload laid by
`mkship0945.sh`:
```
SHIP=C:/c5-64bit-work/0945/ship-b5h2 bash server/evidence/0945/mkship0945.sh
SHIP=C:/c5-64bit-work/0945/ship-b5h2 OUT=C:/c5-64bit-work/0945/oldpc ARMS="P S P S" bash server/evidence/0945/submit0945.sh
# the probe (3.1) and the zoomed-out probe (3.2, 3.3): lower-case blocks take the proxy snapshot every 100 ms
SHIP=... OUT=... ARMS="P S" N0=2 BLOCKS="N30,F40,f20,n20,N40,F40" bash server/evidence/0945/submit0945.sh
SHIP=... OUT=... ARMS="P S" N0=10 WHEEL=-30 BLOCKS="N20,F30,f20,n20,F30" LOG=<OUT>/series-zoom.log bash server/evidence/0945/submit0945.sh
bash server/evidence/0945/derive_oldpc.sh "$PWD"          # every number of section 3 -> derived-oldpc.txt
```
About 10-12 min a job on the huge save (load about 2.5 min), plus the quiet queue. TRAP `[L]`: editing `submit0945.sh`
while a series of it runs breaks that series' tail (bash reads the script as it goes; 2026-11-29 the final fetch loop of
one series died with a syntax error, every job had been fetched already).
- oldpc, VP 5.5 copy tb1-55, save VP55-HUGE_0350-B, the camera where the load puts it, every quality key High, AA off,
  `WaitForVSync = 0`; P = 0.1b5h2's product with no input (job5043's `idle` arm), S = stock.
- Blocks `N30,F40,N40,F40,N40`: F = the game's window brought to the foreground (`tools/hi/realinput.py` `focus_game`, no
  key sent), N = the foreground handed to a decoy window of the job; the foreground sampled every 2 s. The harness's focus
  guard is switched off for the blocks (`guard.enabled = 0`, as the real-input lane does), else the EXE never sees an
  activation.
- Per block: the composite's per-second `stats` (product), the Lua frame-time histogram (both arms), the proxy's counter
  snapshot at each block boundary (product: per-function call counts focused against not focused).

## 4. It is not a Wine path; what would remove it, and the A/B

**Not Wine's** `[L]`: the same burst and the same once-a-second long frame show on Windows at a zoomed-out view (3.2).
Proton only made it more visible: the reporter plays at 1440p zoomed out on a huge map, and their other frames are short
(7.5-11 ms), so a 9-14 ms frame once a second sets the 1% low.

**Why it follows the focus** `[L for the calls; I for the reason]`: the EXE makes the soundscape's plot queries only while
its window is active (3.1: none in 151 unfocused snapshots). The EXE's audio work while inactive is not read. The test
instances have every audio slider at 0 ([exe-audio.md](../02-exe-internals/exe-audio.md) section 1); if oldpc's copy does
too (not checked), a muted game still pays `[I]`.

**The two parts first suspected are not it** `[I, by elimination]`: the keyboard-hook helper's hook only runs on key
events (9 in the reporter's session); the title keeper runs on its own thread every second focused or not. Neither
explains a burst of crossings on the EXE's main thread. Their A/B (`[Proxy] KeyboardHookThread = 0`,
`[Shell] WindowTitlePrefix = ""`) is no longer needed.

**What would remove it** (for the MC to file; no code here): answer the soundscape's plot questions without crossing.
- The group per plot is `GetPlot`, `IsRevealed`, `GetImprovementType`, `GetFeatureType`, `GetActiveFogOfWarMode`,
  `GetTerrainType` and `IsRiver` (3.1). All are plot state the EXE already reads for drawing.
- Routes, cheapest first `[I]`: a plot-state mirror for these getters on the EXE side (plots are not canonical today,
  proxy-design.md 16.1; the mirror would need the server to publish the changes of these fields), or one batched call
  for a burst (the proxy sees `GetPlot` with consecutive coordinates; the EXE's code that makes them is not changed, D228).
- The gain: up to 9 ms once a second on Windows at a 572-tile view, 14 ms under Proton at 606; the 1% low of every
  zoomed-out focused game.
- The EXE function that makes the burst is not identified (no decompile here); an EXE-side read of its cadence and plot
  range would size the mirror.

**The A/B for the reporter** (no switch turns the soundscape off today): the game in front, everything else as in their
last test, the 1% low **zoomed fully in** against **zoomed fully out**. Expected: zoomed in the 1% low rises close to the
average (step 1's zoomed-in seconds had no 14 ms frame, 1.4); zoomed out it stays where it is. A result the other way would
mean another cause.

The reply is drafted in the ticket (D295: no internal ids).

## 5. Not verified

- That the reporter's 14 ms is this burst: shown on Windows only; on their machine it rests on the match in focus,
  cadence, view and size `[I]`. The zoom A/B confirms or refutes it.
- Why 14 ms there against 9 ms on oldpc: the burst at 1440p and 606 tiles, or the crossing's cost under Proton in a
  burst (their mean 0.65-0.72 us is over all calls) `[I]`.
- The EXE's reason for querying only while active, and the burst's plot range (about 3-5 plots per visible tile here).
- Arm 3 (`cachedDynamicResources = a`): no logs; its 45 fps 1% low fits the same 14 ms (0924 2.3) `[I]`.
- The keyboard-hook line's `largest hook lag 410984 ms` in step 2 (`k->time` against `GetTickCount`): Wine's event time
  is on another base than its tick count `[I]`; it does not bear on the hitch.

## 6. The fix: the plot block (ticket 0951, 2026-11-29)

Route (MC-B #23401, 2026-11-29): answer the soundscape's plot queries from one batched call per run of plots under the
proxy's existing epoch rule (D30), not from a persistent plot mirror (the early `plots` row of proxy-design stays unbuilt,
because its invalidation by the DLL's plot notifications is unverified). Branch `task-0951-soundscape` (not merged).
Design and invalidation table: [proxy-design.md](../03-dll-engine-boundary/proxy-design.md) section 16.1 ("The plot block").

**What it does** `[C]`:
- `kRt_PlotBatch` (`proxy/include/vp_wire.h`, `server/src/remote/srv_remote_objects.cpp` `PlotBatch`): args plot generation,
  x, y, step (dx, dy), count (at most 48; the proxy asks 1, 4 or 32), team; returns for each plot along the step until the
  first NULL its permanent object and `GetTerrainType`, `GetFeatureType`, `GetImprovementType`, `GetActiveFogOfWarMode`,
  `IsRiver`, `IsRevealed(team, false)`. The object is registered on the server once per plot (index) per plot generation.
- Proxy (`proxy/src/proxy_local.cpp`, section "Ticket 0951", hooks in `proxy_hooks_local.cpp`): `ICvMap1::GetPlot` answers
  a new wrapper over that object once the (x, y) is known; the six getters answer from the block while the epoch is the one
  of the read; on a stale block the first getter reads the run that starts at that plot in one call. The step and the
  ramp come from the last two `GetPlot` calls of the thread (a random access pattern pays one plot per call). The two
  `GetWorldSoundscapeScriptId` getters use the plain epoch mirror.
- Why answers are identical: the values are what the DLL gave at the read; they answer only while the epoch is unchanged
  and nothing impure is in flight, and are dropped if an impure call began during the read or the server made a DLL -> engine
  call while serving it (the `MirrorPut` bracket). The plot objects stay valid until the plot generation changes: the plot
  array is allocated only in `CvMap::InitPlots` (from `CvMap::init` <- `CvGame::init` <- `ICvGame1::Init`, and from
  `CvMap::Read`) and freed in `CvMap::uninit` (`reset`), so the generation is bumped at the start and the end of
  `ICvGame1/2::Init/Uninit/Read`, `ICvMap1::Init/Uninit/Read` and the four calls of the canonical generation `[C]`
  (CvMap.cpp 974, 1177, 1218, 2206 at the 79e4e8100 pin). No EXE write (D228); no key, on with `local_answers=1`.
- The batch is `pure` in `kPureRt`; it does not bump the epoch.

**Offline evidence** `[L-offline]`, 2026-11-29, builds from commit ee48645eb on the 79e4e8100 pin, debug server build, no LTO:
- hutest (`proxy/tools/hutest/build_hutest.py`): PASS, 67 checks. New check `plot_block_identity`: the fake DLL serves 40
  plots with getters that depend on a version its impure `ICvMap1::RecalculateLandmasses` bumps; the host walks the row
  forward three times (the version bumped after the second), backward, 200 times at random, and straight after another
  bump, comparing nine answers a plot with the expected ones (also `IsRevealed` for another team and with `bDebug`, which
  cross), and checks that `GetPlot` outside the row is NULL: 0 mismatches. The proxy's shutdown line shows the walk used the
  block: `plot block (ticket 0951): GetPlot calls 404, getter hits 2406, batches 803` (the random part is one-plot batches).
- `--break` (the fake DLL perturbs answers): PASS, 21 expected failures including `plot_block_identity`.
- Negative test of the rule, new switch `--local-test frozen` (the epoch never moves): only `plot_block_identity` fails,
  with 280 mismatches (first: x=0 version 1 terrain): the check sees a block that outlives an impure call.
- `proxy/tools/test_proxy_rt.py --build <server out>`: 240/240; `test_strictness.py` 45/45; `test_policy_table.py` 13/13;
  the proxy build's purity test passed from its cache (the model and the purity files are untouched).
- Traps met: (1) `build_server.py` at a VP 5.5 pin needs `C5_RELEASE_TEST_DB` (the runbook's trap) or the smoke ends
  `FAILED at step smoke`; (2) `deps/dll.lock` had moved to 79e4e8100 on main, an older pin copy fails the source check;
  (3) the generator scans for hooks by their literal definition: a hook made by a macro (`VP_PLOT_GETTER`) gets no
  `ProxyFwd_` forwarder (compile error "undeclared ProxyFwd_..."), write each hook out.

**On oldpc, 2026-11-30 03:33-04:05 EST `[L]`** (series C: jobs `20261130-033348-51cc` P, `-034025-82f6` S, `-034703-03e8` P,
`-035535-cf26` S, interleaved, one at a time; oldpc, tb1-55, VP 5.5 copy, save VP55-HUGE_0350-B, zoomed out as 3.2: 30 wheel
ticks, `visible=572`, blocks N20,F30,f20,n20,F30; P = a RELEASE (LTO) build of commit ee48645eb on the 79e4e8100 pin: server,
x64 DLL, proxy, composite from the same tree, composite ini and DLL as 0.1b5h2's; S = stock). Numbers: `server/evidence/0951/derived-C.txt`
(derive0951.sh = derive_oldpc.sh of 0945 with its own output name):

| arm, block | frames (Lua) | mean | max | frames >= mean + 10 ms | per second |
|---|---|---|---|---|---|
| P F2 (30 s), job 1 / job 3 | 2,278 / 2,213 | 13.22 / 13.78 ms | 26 / 29 | 1 / 8 | 0.03 / 0.27 |
| P F5 (30 s), job 1 / job 3 | 2,237 / 2,172 | 13.47 / 13.86 ms | 27 / 32 | 4 / 5 | 0.13 / 0.17 |
| P f3 (20 s probe), job 1 / job 3 | 1,564 / 1,481 | 13.28 / 13.60 ms | 21 / 26 | 0 / 1 | 0.00 / 0.05 |
| S F2, job 2 / job 4 | 2,887 / 2,991 | 10.42 / 10.21 ms | 27 / 25 | 4 / 3 | 0.13 / 0.10 |
| S F5, job 2 / job 4 | 2,811 / 2,955 | 10.74 / 10.18 ms | 23 / 22 | 5 / 1 | 0.17 / 0.03 |

- **The once-a-second long frame is gone.** Before (3.2, 0.1b5h2's product, and this night's own run of it, `derived-B.txt`:
  0.63-0.70 a second of frames >= mean + 10 ms, composite `ft_max` median 24-26 ms) the focused blocks had 1.0-1.25 a
  second (0945) and `ft_max` median about 30 ms; now the composite's `ft_max` median is 17-18 ms focused and unfocused
  alike, 0-2 composite seconds of 28 carry a 10 ms frame (0945: 13-14 of 27), and the focused counts are inside stock's
  (0.03-0.17 a second). The focused/unfocused difference of the product is no longer there.
- **Crossings in the probe block f3** (20 s, 20 bursts; `vpproxy-snapshot-methods.tsv` summed over the f3 snapshots): all
  crossings 65,229 (job 1) against 374,027 for 0.1b5h2's product in the same kind of job (`B/20261130-020453-6909`);
  `GetPlot` 37,820 calls, all local; `IsRevealed`, the five getters and `GetWorldSoundscapeScriptId` 0 to 160; `rt:PlotBatch`
  3,260, that is about 163 batches for a burst of 1,891 plots (0.1b5h2: 13,815 crossings); what is left (13.7 k) is the slot
  poll's `IsHuman`/`slotStatus`, the same in both. Whole-job counters (job 1): `GetPlot calls 395,976, getter hits 1,618,247,
  batches 45,502 (614,593 plots, dropped by the bracket 0, failed 0, refused 0)`.
- **Not like-with-like, stated**: P's frames average 13.3-13.9 ms against S's 10.2-10.7 ms; that gap is the patch's own
  cost elsewhere (0.1b5h2 zoomed out: 14.9 against 10.2 ms, 3.2 and 3.3), not this ticket's.
- **TRAP, my first run (series A/B, 02:00 EST) was invalid**: the ship's `purity.tsv` came from the build's `derive-at-pin` folder,
  which binds to the PROXY dll's hash; the proxy refused it (`boot: purity: not loaded (pack=0): ... refused: bound to another x64
  DLL`), no call was pure, every getter crossed, the epoch mirror (IsHuman, slotStatus) was dead and the hitch stayed (1.0-1.2 a
  second). The correct file: `python -I proxy/tools/derive_purity.py --src <x64 src> --dll <the x64 CvGameCore_Expansion2.dll of the
  ship> --out <dir>` (the hash in line 2 must equal that DLL's SHA-256). Check `vpproxy.log` for `boot: purity` before reading any
  timing. `derived-A.txt` is that invalid series; kept as the trap's evidence.
- Shell build of the composite from the same tree (`C5_SHELL_BUILD`, `shell\build.cmd`) and a fresh worktree needs
  `tools/harness/native/build.bat` first (`submit0945.sh` stops with `tools/harness/native/bin missing`).

**Not verified** `[I]`:
- On fork #18's machine (Proton): the reporter's A/B and a build of theirs; the Windows result carries over only by the
  argument that the cause is the same crossings.
- Runs on other saves and views (a zoomed-in view was not re-measured: its burst was 2.5 ms before and is now smaller).
- The soundscape's visiting order is still unread: it walks plots in steps (batches of 32 along a row, the ramp 1, 4, 32), as
  the 163 batches a burst show: at 1,891 plots that is about 12 plots per batch, so the order is mostly runs, with a restart
  at each row end.
- The 0.1b5h2 arm of series B has other code than P (main moved since): used as a reference only.
- Not run: `test_vp64helper`, the remote crash-report suites (the change is in `proxy_local.cpp`, `proxy_rt.cpp`,
  `proxy_hooks_local.cpp`, `vp_wire.h` and the server's `srv_remote_objects.cpp`/`main.cpp`, none of which they cover).

## 7. The dips to 26 fps zoomed in (fork #18 on 0.1b5h3, ticket 0982, 2026-11-30)

The reporter's comment of 2026-11-30 11:42 EST (fork issue #18, comment 7285089754): 0.1b5h3, their `dxvk.conf` and the
launch option still in place; zoomed fully in 298 fps on average, a 1% low of 200 fps with the game in front and 230 fps
when it is not, "sometimes dips to 26 fps while the average doesn't change a lot", and the gap between average and 1% low
smaller zoomed in than zoomed out with the focus. Their two attachments (the run folder `20261130-171754-300-1` as a zip,
841,163 B, SHA-256 a1900424...db867a; `shell_composite.log`, 11,219,382 B, SHA-256 9e656b8c...6906ea1ebb) were read as data
(D323) in the work folder's `reports/fork18-1130/` (`dl/` as fetched, `x/` the zip extracted with a member-path check);
nothing of theirs is committed. Readers and every number below: `server/evidence/0982/` (`derive0982.sh` ->
`derived-0982.txt`, with 0945's `focus0945.py` and `keydiff0945.py`).

**Result: two different things.** (a) The dips to 26 fps are single frames about 31 ms longer than the rest, on a 5 s
clock, in the front end as in the game, focused or not; nothing the patch times takes part in them, and the patch has no
5 s period: they are not shown to be the patch's, most likely the system's `[L for the frames; I for the owner]`. (b) The
1% low that is lower with the focus zoomed in is one frame a second about 0.5 ms longer, the shape of section 1's
soundscape burst at a 41-48-tile view, which 0951's plot block removes (beta 6) `[L for the shape; I for the cause]`. No
fix proposal: the dips are not the patch's as far as these logs show.

The session `[L]`: build line `build: repo 76216dd32 ... dll_pin 79e4e8100 ... release` (0.1b5h3; `boot: purity: loaded
(pack=1)`; no `plot block` line: 0951 is not in it). Front end 17:17:55-17:31:36 at 3,700-3,900 frames a second; load to
17:31:50; in game to the exit at 17:43:11. The server's view (render.log `terrain 1s` `visible=`): about 580 tiles
17:31:58-17:32:18, 17:32:55-17:34:30 and 17:35:00-03; 41-48 tiles (zoomed fully in) 17:32:20-54, 17:34:31-58 and from
17:35:04 to the end. The focus (kbhook lines, section 1.1): on 17:31:47-17:33:03, off to 17:33:42, changing to 17:34:35,
**on 17:34:35-17:36:04**, changing to 17:36:24, **off 17:36:24-17:37:19**, changing to 17:37:53, **off 17:37:53-17:43:07**.

### 7.1 What the dips are `[L]`

`stall0982.py` (a "stall" second: `ft_max` >= `ft_mean` + 20 ms and < 100 ms, from the composite's `stats` lines):

| part of the session | seconds | stalls | a second | the long frame's extra over the second's mean |
|---|---|---|---|---|
| front end (no world, frames 0.26 ms) | 789 | 20 | 0.025 | 30.8 ms median (22.8-32.0; 18 of 20 in 30.8-32.0) |
| in game, zoomed in (17:35:04 on) | 485 | 14 | 0.029 | 31.4 ms median (30.6-34.7); `ft_max` 34.1-38.2 ms over a 3.3-3.6 ms mean |
| in game, all | 679 | 36 | 0.053 | 31.1 ms median (the zoomed-out and load seconds add 20-70 ms ones) |

- **The 26 fps is these frames**: 1000 / 38.2 ms = 26.2 fps (17:35:10). Outside them the zoomed-in seconds' longest frame
  has a median of 4.1-4.6 ms.
- **A fixed length**: about 31 ms whether the frames around it take 0.26 ms (front end), 3.4 ms (zoomed in) or 7-12 ms
  (zoomed out): not work that scales with the view or the frame.
- **On a 5 s clock**: the gap between two stalls is a whole number of 5 s far more often than chance (each stats window is
  about 1.0015 s, so the gap in windows is exact): front end 11 of 19 gaps (chance 20 %, binomial p = 0.0003), zoomed in
  8 of 13, among them six stalls in a row exactly 5.005-5.011 s apart (17:35:05-17:35:30). Not every 5 s tick has one
  (about 1 in 8 in the front end).
- **Focused or not**: in game, focused 14 in 155 s (0.09 a second, the run of six included), not focused 8 in 417 s
  (0.019 a second). Both states have them; the front end's focus is not logged (the kbhook lines start in game). One
  session and one run of six are too little to call the rate a focus effect `[I]`.
- **Already in the 0.1b5h2 session** of 2026-11-29 (section 1.2): its frames of 43.5 ms (20:14:15), 42.5 ms (20:14:35) and
  42.8 ms (20:15:27) are this stall, 31 ms over an 11.5 ms mean; the first two are 20.1 s apart.
- **They do not set the 1% low**: 14 frames in 485 s at about 300 fps is one frame in about 10,000; a 1% low counts the
  worst 100 in 10,000. They are what an overlay's instant reading shows as a dip `[L for the count; I for how the
  reporter's overlay counts]`.

### 7.2 What each one waits on `[L]`

In each zoomed-in stall second, against the 470 ordinary seconds from 17:35:06 on (the last row: `keydiff0945.py`, 14
stall seconds against 207):

| the patch's part | in a stall second | ordinary |
|---|---|---|
| the composite's own time a Present (`stats` `comp_max`) | 1.57-1.81 ms | median 1.68, 99th percentile 2.79 ms |
| the lockstep's longest wait for the server (`lockstep 1s` `wait_max_us`) | 1.56-1.79 ms (bound 8 ms, 0 give-ups) | median 1.66, 99th percentile 2.78 ms |
| world age: the shown frame's camera publish to its Present (`pacing 1s` `age_max`) | 3.4-5.2 ms | median 3.53, 99th percentile 5.49 ms |
| the server's pass (render.log `pass 1s`, the stall second and the next) | `long=0`, `busy_max` 3.10-3.72 ms, `wake_max` <= 0.61 ms | the same |
| every other counter of the composite's per-second lines | no key rises; the counts fall with the frame count | - |

- So the 31 ms lies **outside every part the patch times**. It is not between the EXE's world draw (the camera publish)
  and its Present, where section 1's soundscape hitch lay (there `age_max` rose with `ft_max`); it is either in the EXE's
  frame before the world draw (the EXE's own code, its message pump, a DLL call) or inside the real Present (DXVK, the
  driver, the compositor) `[L for the bounds; I for which]`. The composite logs per second only; a per-frame CSV
  (`lockstep_csv=1`, a developer key) would place it.
- The front end's stalls have the same length with no world, no lockstep and the composite at 0.01-0.19 ms a Present.
- The proxy's call table (vpproxy-calls.tsv) has no method with a mean above 2 ms other than load-time calls (database
  caching, `Read`s, `Init`) `[L]`; one 31 ms call every 5-100 s would not show in totals, so this does not exclude a slow
  crossing, but a crossing would not give the front end's stalls the same length `[I]`.

### 7.3 Whose they are

- **The patch has no 5 s period in the EXE's process** `[C]`, searched at main 9bdec5ce2 (`proxy/src`, `proxy/helper`,
  `shell/composite`, `shell/common`, for 5000 ms timers, waits and periods): the composite's control thread wakes every
  500 ms (ini time, trigger files, its log lines), its overlay check every 2 s is `GetModuleHandleW` only, its `vidmem 10s`
  is off the main thread; the title keeper ticks every 1 s, the view-mask watcher every 10 ms, the farm-guard watcher
  every 2 ms (section 2). The server's 10 s memory line (`QueryVideoMemoryInfo`) is in another process at a fixed phase
  (x7.69-x7.94 s on the wall clock, drifting slowly), which the zoomed-in stalls (stats windows ending x5.5-x5.6 and
  x0.5-x0.6) do not share `[L]`.
- **Windows, our own runs** `[L]` (0945's oldpc jobs of 0.1b5h2's product, same reader): the default view (P-1, 227 s in
  game) and the probe job (P-3, 238 s) have 4 stall seconds each, two of them in the load's first seconds and two later
  with extras of 21-29 ms, no run on a 5 s clock; the zoomed-out job (P-11) has 12 in 166 s with lockstep waits of 5-63 ms
  in them (the server late after the zoom: another kind). None has the fixed 31 ms on a 5 s
  clock. Their front ends are not logged (the harness loads straight into the save).
- **Verdict** `[I]`: not the patch's as far as its logs show, most likely the system's: something on the reporter's machine
  on a 5 s clock (the Proton/Wine layer, DXVK's presentation, the driver or the compositor, or another program such as a
  monitoring overlay or sensor poller) that holds the game's main thread or its Present for about 31 ms. The EXE itself
  under Proton is not excluded: no log of the 32-bit game without the patch exists. No fix proposal.

### 7.4 The 1% low with and without the focus, zoomed in `[L for the numbers; I for the cause]`

`span0982.py` (stall seconds and seconds with camera movement left out):

| span | focus | seconds | fps | `ft_mean` | `ft_p99` median | `ft_max` median | `ft_max` - `ft_p99` median |
|---|---|---|---|---|---|---|---|
| 17:32:24-54 | on | 28 | 291 | 3.447 ms | 4.010 ms | 4.816 ms | 0.81 ms |
| 17:35:06-17:36:03 | on | 45 | 295 | 3.394 ms | 3.973 ms | 4.638 ms | 0.65 ms |
| 17:36:26-17:37:18 | off | 51 | 298 | 3.363 ms | 3.862 ms | 4.087 ms | 0.22 ms |
| 17:37:55-17:43:06 | off | 306 | 310 | 3.236 ms | 3.752 ms | 4.056 ms | 0.30 ms |

- With the focus, one frame a second is about 0.4-0.55 ms longer than the rest; the mean of the adjacent spans differs by
  0.03 ms. That is the shape of the soundscape's once-a-second burst (section 3.1: only while focused), here at 41-48
  visible tiles: on Windows it was 2.5 ms at 106 tiles, so about 1 ms or less here `[I]`. 0951's plot block (section 6)
  removes the burst's crossings; 0.1b5h3 does not have it. Expected on beta 6: the focused 1% low close to the unfocused
  one `[I]`.
- The reporter's other remark, the gap between average and 1% low larger zoomed out with the focus, is section 1's hitch:
  in this log the zoomed-out focused seconds have one frame of 18-21 ms a second over a 6.3-7.3 ms mean (17:32:55-17:33:03,
  17:34:03-13), the unfocused ones 8-10 ms (17:33:05-42) `[L]`.

### 7.5 What would tell the system from the EXE (for the MC's reply; no reply on GitHub from here)

1. The reporter's frame-time graph in the **main menu** with the patch: a spike of about 31 ms every 5 s (or a multiple)?
   The main menu has no world, so the patch's renderer is out of it.
2. The same main menu in the **32-bit game without the patch**: the same spike means the system's (or the EXE's under
   Proton), not the patch's.
3. If it is there: closing, one at a time, the overlay and monitoring tools (MangoHud's sensor readings, the Steam
   overlay, GPU control panels) and anything else that runs on a 5 s clock.

### 7.6 Not verified

- Where in the frame the 31 ms lies (before the world draw or inside Present): per-second logs only.
- Whether the stall rate depends on the focus (one session, one run of six).
- The 32-bit game without the patch under the reporter's Proton.
- The soundscape share of the zoomed-in focus gap: inferred from its shape, not counted (the session has no counter
  snapshots, section 1.3).

### 7.7 The reporter's answer (fork #18 comment of 2026-11-30 13:25 EST) `[L, the reporter's overlay readings]`

- Main menu with the patch: 1% lows of 550-600 fps against an average of 3,000+ (the reporter is not sure these are the 5 s
  stalls); **the main menu of the 32-bit game without the patch shows the dips too.** So the main-menu dips are not the
  patch's: this answers 7.5's question 2 and supports 7.3 (the system's) `[L for the readings; I that they are the same
  stalls]`.
- In game, zoomed in at the same place: 64-bit (0.1b5h3) 300 fps average, 1% low 210, rare dips to 129 just after zooming,
  then stable; "the 26 fps dips seem gone" in that run. 32-bit without the patch: 500 average, 1% low 300, rare dips to 149.
  The reporter: both playable; 32-bit about 50-60 % faster zoomed in, 30-40 % faster zoomed out.
- Reading `[I]`: 300 against 500 fps is 3.33 against 2.00 ms a frame, +1.33 ms: the size of the patch's constant cost a
  frame measured at rest (frame-rate-triage.md: +1.41 ms on the Large T200 at rest, +3.06 ms workstation before beta 5),
  which weighs most at very high frame rates. Not a new fault; the frame-rate work (epic 0686) owns it.
