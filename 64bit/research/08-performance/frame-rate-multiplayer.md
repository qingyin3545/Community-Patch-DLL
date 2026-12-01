# Multiplayer's per-frame cost: single player against multiplayer, stock against the patch (ticket 0910, 0867 P4)

Written 2026-11-29 from 21:47 EST by impl-0910b (account A, branch `task-0910-multiplayer-frame-rate`, after
impl-0910's paused start of 13:27-13:53). Marks: `[C]` read in the code (a decompile is described, never quoted, D83),
`[L]` measured live, `[I]` inferred. Every time is EST. **Current state: section 1.**

## 1. Result in short

1. **Through the proxy a network game adds about 5 calls a frame of ~610 (0.8 %), all slot getters of the kind the
   per-frame slot poll makes, answered from the proxy's mirror** (`slotStatus`, `IsHuman`, `GetPreGame` +2 each,
   `GetGame`, `GetPlayer` +1, `GetActivePlayer`, `GetNumGameTurnActive` -1), the same at rest and panning `[L]` (5.2).
   `slotStatus` 63 -> 65 a frame is more than the poll's 64 slots, so two of them come from a second per-frame caller in
   network games (which one is not read `[open]`); the poll itself grows only with human or connected slots `[C]` (3).
2. **No frame-time cost of multiplayer above noise** on a loaded workstation, with 0.1b5h2: two host-alone network
   launches bracket the single-player one (5.2) `[L]`, indications only (D106, n = 1 a mode). Negative result; no fix
   ticket (6).
3. Not measured: a second human (the pair's instance was 0944's), stock single player against stock network, and any
   quiet-machine series. A mods-form host on the laptop crashed the stock EXE (Intel DXVA driver, 5.1); a multiplayer
   autosave reloads as a network game even through the single-player loader (5.4).

## 2. Why this case and what set-ups exist (2026-11-29)

The first 5x frame-rate report (0867, `frame-rate-triage.md` section 7) came from a multiplayer game; the triage measured
only single player. What a network game adds per frame in the EXE and through the proxy was not known.

Two-human set-ups and where they can run, as of 2026-11-29 21:5x:

| Set-up | Where | State |
|---|---|---|
| Goldberg modpack55 pair, INTERNET join (0915, runbook 3.20a) | workstation, c5h-55-mpk (C:) host + c5h-55-mpk2 (F:) joiner | proven 2026-11-29 07:58 (0915) `[L]`; the only working two-client join; workstation numbers are indications only (D106); `perf/evidence/0910/ws0910.sh` drives it (written by impl-0910); c5h-55-mpk was granted to 0944 (h3 take) until 02:30 on 2026-11-30 (MC-B #23567), so the pair was not run in this session |
| a modpack55 pair on the laptop | laptop | **none**: no modpack55 copy there (MC-B #22344), and no disk for one (13 GB free; a copy needs 8.2 GB and the floor is 30 GB, `../06-tooling-and-workflows/multi-client-without-emulator.md` 9.2) |
| two clients of one real Steam account (0934 design (ii)) | laptop, oldpc | a join between them is not expected to work (one Steam ID; `multi-client-without-emulator.md` 5.3), and two in-game clients exceed the laptop's commit floor on the huge save (9.3 L2) |
| a host-alone multiplayer game, mods form | laptop, `tb1-55` (VP 5.5 mods form, Goldberg) | tried first (the same save hosted as a LAN game from the front end's Lua): the stock EXE crashed at the host (5.1); the mods form has no multiplayer in its UI |
| **a host-alone multiplayer game, modpack** | workstation, `c5h-55-mpk2` (F:, modpack55, Goldberg, EXE 26577625), MC #23564, MC-B #23567 (22:2x-00:30) | the route measured (sections 4, 5.2): an INTERNET game hosted through the real UI, every other civilization AI, against the same game's initial autosave loaded in single player; measures what the network game mode itself adds per frame (the EXE's session, the DLL's multiplayer branches, the proxy's crossings), not a remote peer's traffic; workstation numbers are indications (D106) |

A remote peer's traffic during the windows measured here (the human's own turn, the camera at rest or panned, nobody
acting) is small by construction `[I]`: the EXE's lockstep sends commands when a player acts and the turn-end
handshake once a turn; what a second human adds per frame is one more human slot in the EXE's per-frame slot poll
(section 3) and whatever the session's keep-alive costs. That part is only measured by the two-client set-up.

## 3. The EXE's per-frame slot poll in multiplayer `[C]`

Decompile of `0x6A1DC0` (build 4390913, headless Ghidra read of the project copy, 2026-11-29 22:0x; the poll is the
per-frame player-slot loop of `../03-dll-engine-boundary/interfaces-and-traffic.md` section 5). Described, not quoted:

- It runs only in one game state (a field of the app object equal to 9) and only when a session check
  (`0x59F470`, two virtual calls on a session object) is true; single player passes it too (the poll is counted every
  frame in single player, interfaces-and-traffic 5).
- Before the loop it builds the active player's wrapper and calls one method on it (the turn-timer check).
- Per slot 0-63: the slot's `IsHuman` (the player wrapper's +0x18). For a slot that is not human it asks the pre-game
  for the slot status (+0x2FC) and, when that equals 4, asks the network session whether that slot has a connection
  (`0x558ED0`, a session object call); a slot that answers yes is treated like a human slot. For a human (or connected)
  slot it reads a flag (+0xF), checks a short list (`0x681230`), calls a game method (+0x3F4) and the player's +0x104;
  when all agree it runs the per-slot handler `0x61D540` (the turn timer's end for that slot).
- So multiplayer changes the poll only by the number of human or connected slots: each adds a handful of
  EXE-to-DLL calls a frame (the flag, the game's +0x3F4, the player's +0x104). Nothing in the poll walks the network
  each frame. With the patch every such DLL call is a proxy crossing or a mirror answer (`proxy-design.md` table of the
  24 slot-poll getters).

## 4. Method

### 4.1 Workstation, host-alone, modpack (the route measured; runbook 3.20c)

- Copy `c5h-55-mpk2` (F:, modpack55, Goldberg, EXE 26577625), hidden, windowed 2560x1440, every video option as the
  copy has them (OverlayLevel 2, ShadowLevel 3, MSAA 1) with WaitForVSync 0, the host launched `--timing` (no harness
  frame cap). Goldberg networking on for every arm (`ws0910.sh lan on`), back by hash at the end.
- Arms per build: **mp** = MULTIPLAYER > STANDARD > INTERNET > Host Game > Host Game > Fill with AI > Ready (a new game:
  Continents, Small, Quick, 6 majors, 12 city-states, Hybrid turns: the copy's saved MP settings), measured at turn 0;
  **sp** = that game's `AutoSave_Initial` (written by the EXE as the game starts) copied under its own name and loaded
  through the harness front end in single player. So sp and mp of one build see the same map, units and view; stock and
  product games are different maps (each mp arm generates its own).
- Builds: stock (the copy's instance-aware VP 5.5 DLL `63e997c1...`, nothing laid), product = 0.1b5h2 laid by its
  installer (`drv_0860.sh install`, SHA-256 `366edec2...`), removed after.
- Measurement `perf/evidence/0910/meas0910.py` (MP-safe): the game's own frame hook (`Events.LocalMachineAppUpdate`,
  `os.clock()`), a look-at of the active player's settler, 20 s settle, rest 30 s, pan 30 s of posted left-button drags;
  the proxy's counter snapshots (`<window>-start/-end`) around each window in the product arms.
- Analysis `perf/evidence/0910/an0910.py` (hook fps; per-interface and per-method calls per frame; the product's split
  from the composite's and the server's logs through `an0867.split`).
- Every number is an indication: the workstation is not the quiet testbed (D106) and 0944's suites and whole games ran
  on it during the arms (the quiet lock's job list is in the series log before each arm).

### 4.2 Laptop, host-alone, mods form (tried; crashed, 5.1)

- Job `perf/evidence/0910/job0910.py` (headed testbed job, laptop, `tb1-55`): per arm BUILD-MODE, stock (the copy's
  own instance-aware VP 5.5 DLL) or product (0.1b5h2 laid by its installer into this instance, silently, as in
  0867/0904), single player (the harness's load) or multiplayer (the prepared front end's MainMenu.lua hosts the same
  save copy as a LAN game and launches it: what LoadMenu.lua's multiplayer Start and the staging room's Launch do).
  Goldberg networking on for the whole job (every arm alike), its file put back by hash.
- Measurement `perf/evidence/0910/meas0910.py` (MP-safe): the game's own frame hook, a look-at of the active player's
  first unit, settle, a rest window and a pan window of posted drags; the proxy's counter snapshots around each window.
- Analysis `perf/evidence/0910/an0910.py`.

## 5. Results

### 5.1 The host-alone route on the laptop's mods-form copy crashes the stock EXE at the host `[L]`

Probe job `20261129-220821-ff67` (laptop, `tb1-55`, VP 5.5 mods form, EXE build 4390913 with the laptop's own CEG EXE,
STOCK: the copy's own instance-aware VP 5.5 DLL, nothing of the patch laid; Goldberg networking on for the job;
REL55-TINY_0008 copied as `TBCAP-REL55-TINY_0008`), 2026-11-29 22:09-22:11:
- The prepared MainMenu.lua activated CP, VP and EUI, found the save by its absolute path (header GameType 0 = single
  player, Tiny, turn 8, 4 active slots), set game type network multiplayer and LAN, `PreGame.SetLoadFileName` and
  called `Matchmaking.HostLANGame("c5h0910", 4)` (22:10:2x; the call's return was never printed).
- Right after it the EXE's net log shows `NetRegister` sent; the front end re-read every map script (VP's
  `AssignStartingPlots.lua:217` "attempt to index local 'VP'" for each, the known VPUI-less include error), the DLL
  logged `!VPDLL: Received event: shutdown` and a new DLL instance started (the instruments line at 22:10:29: the EXE
  reloaded the game DLL). The Lua channel never answered again.
- **The EXE crashed at 22:11:02**: Windows' "has stopped working" box (WerFault.exe, "Close program"). WER report
  (`ReportArchive\AppCrash_CivilizationV_DX_bee0cd48..._1ebda52e-...`, copied to
  `C:/c5-64bit-work/0910/laptop/20261129-221704-3e03/out/wer/`): **`CivilizationV_DX11.exe` 1.0.3.279 (time stamp
  546cd0a8), fault module `igd9dxva32.dll_unloaded` (Intel's DXVA user-mode driver, 27.20.100.9320, already unloaded),
  offset 0x0320D420, exception c0000005, exception data 8 (an execute fault)**: code ran at an address inside the Intel
  video-decode DLL after that DLL had been unloaded.
- Box closed by the claim's owner on the MC's coordinator override (#23556, 22:16; dismiss 22:18), copy put back by
  hash (job `20261129-221923-df8e`: front end by the install manifest, save copy removed, standard files and
  VP64Options.ini, the Goldberg `configs.main.ini`, the DLL as before, `provision.py verify` 0).

What it means `[I]`: the mods form has no multiplayer in the UI (the shipped `ModsMenu.lua` hides its Multiplayer
button: `Controls.MultiPlayerButton:SetHide(true)`, `[C]`), so hosting a mods-form game is a path players cannot take;
the crash came on the EXE's own reaction to the host (the DLL reload and the front end's rebuild), in a driver module the
EXE had loaded for video decoding (the menu's background movie) and released; something still called into it. The
laptop is a hybrid (an Intel iGPU, whose driver this is, and the Quadro P3000; `frame-rate-triage.md` 6.1); the workstation's INTERNET host on the modpack pair (NVIDIA only, 0915)
did not crash. Whether the stock EXE does the same when a player hosts through the UI on an Intel-hybrid machine is not
known: confirm with a modpack copy on the laptop hosting through MULTIPLAYER > LAN > Host. Not caused by the patch
(nothing of it was laid). So the laptop has no host-alone multiplayer route without a modpack copy.

**Classed by the MC (#23564, 2026-11-29 22:24) as a stock-route fault**: `igd9dxva32.dll_unloaded`, execute fault
c0000005 at offset 0x0320D420, after `Matchmaking.HostLANGame`'s DLL reload, Intel driver 27.20.100.9320, nothing of the
patch laid, one occurrence, not reachable by a player in the mods form. No further work on it unless it shows with
the patch (D185).

### 5.2 Workstation, product: single player against a host-alone network game `[L]`, indications (D106)

c5h-55-mpk2, 0.1b5h2 laid by its installer, 2026-11-29 23:38-2026-11-30 00:37, three launches, each at turn 0 (6 majors,
Small 66x42, 3 units, the camera on the settler), rest 30 s and pan 30 s; the machine carried 0944's suites and whole
games and 5073's scene shots throughout (the series log lists them before each arm). Arm folders under
`C:/c5-64bit-work/0910/ws2/` (not in git), table `an0910.tsv` there; `an0910.py` as in runbook 3.20c.

| arm | mode | window | hook fps | mean ms | p50 / p95 ms | frames > 100 ms | mean of frames <= 100 ms | crossings / frame | local answers / frame | composite frame ms | wait for the server ms | EXE side ms | server busy ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| P1-spn | single player (new game, same settings) | rest | 266.3 | 3.75 | 3 / 7 | 3 | 3.63 | 36.7 | 573.7 | 3.77 | 0.29 | 3.48 | 1.09 |
| P1-spn | single player | pan | 226.9 | 4.41 | 3 / 9 | 1 | 4.37 | 78.2 | 554.4 | 4.43 | 0.46 | 3.97 | 1.25 |
| P1 | network, host alone (new game) | rest | 199.5 | 5.01 | 3 / 8 | 11 | 3.93 | 40.3 | 583.2 | 4.44 | 0.74 | 3.70 | 1.18 |
| P1 | network, host alone | pan | 256.7 | 3.90 | 3 / 9 | 0 | 3.90 | 78.2 | 571.2 | 3.86 | 0.58 | 3.28 | 1.17 |
| P1-sp | network (P1's autosave reloaded) | rest | 314.3 | 3.18 | 2 / 5 | 4 | 2.62 | 33.5 | 585.6 | 3.33 | 0.80 | 2.52 | 0.97 |
| P1-sp | network | pan | 302.1 | 3.31 | 3 / 5 | 8 | 2.87 | 99.8 | 532.5 | 3.31 | 0.47 | 2.84 | 0.92 |

- **Frame time: no multiplayer cost shows above this machine's noise.** The two network launches bracket the single-player
  one (mean of frames <= 100 ms: 2.62-3.93 at rest against 3.63; 2.87-3.90 panning against 4.37), and the 0.2-2.3 s
  stalls (frames over 100 ms, the hook's top bin is 2000) came in all three launches, single player too, on a workstation
  running three other teams' heavy jobs `[I]: contention, not the mode`. n = 1 a mode; maps differ between P1 and P1-spn.
- **The proxy's calls per frame: multiplayer adds about five slot getters, nearly all answered locally** `[L]`. Per frame, network minus single player, the same in rest and pan and in both network launches:
  `ICvPreGame1::slotStatus` +2.0 (63 -> 65), `ICvPlayer1::IsHuman` +2.0 (65 -> 67), `ICvGameContext1::GetPreGame`
  +2.0, `ICvGameContext1::GetGame` +1.0, `ICvGame1::GetPlayer` +1.0, `ICvGame1::GetActivePlayer` -1.0,
  `ICvGame1::GetNumGameTurnActive` -1.0 (single player only: 1 a frame; network: 0); net **+5 calls of ~610** (0.8 %).
  `slotStatus` at 65 a frame exceeds the poll's 64 slots (single player: 63 = the 63 non-human slots), so a second
  per-frame caller asks about two slots in a network game `[open]: not read which`.
  The slot-poll getters are mirror answers (local, `proxy-design.md` epoch mirror), so they cross nothing.
  `ICvUserInterface1::IsMPAutoEndTurnEnabled` occurs in the network launches only, less than once in 500 frames. Every
  other difference (`GetPlot`, `IsRevealed`, `GetActiveFogOfWarMode`, `IsRiver`) follows the view (P1-sp's pan moved over
  other plots than P1's) and changes sign between the two network launches. Crossings per frame: 36.7 single player
  against 40.3 and 33.5 at rest; 78.2 against 78.2 and 99.8 panning: the same spread.
- **The split**: the EXE side and the server's busy time per pass are within the same bracket; the wait for the server's
  picture was 0.29 ms in single player against 0.74 and 0.80 at rest in the network launches (0.46 against 0.58 and 0.47
  panning) `[I]: one launch each on a loaded machine; a quiet series would say whether the rest-window wait is real`.
- So the multiplayer-only per-frame work through the proxy is a handful of slot getters: about 5
  calls a frame, ~0.8 % of the calls, answered from the mirror; its time share is far below the noise here
  `[I]: a local answer costs well under a microsecond (no IPC), so five are below 5 microseconds a frame`.

### 5.3 Stock, network host alone (one launch) `[L]`, indication

c5h-55-mpk2, stock (the copy's instance-aware VP 5.5 DLL, nothing laid), host-alone INTERNET game at turn 0, 2026-11-29
22:45-22:47 (driver run 1, hosted by hand after the clicks missed): rest **261.3 fps, mean 3.83 ms, max 30 ms**; pan
**187.3 fps, mean 5.34 ms, max 46 ms** (from the driver's log: meas.json was lost, its folder had been moved under the
running driver; no histogram). No stock single-player launch fitted in the instance's grant: stock single player
against stock network is **not measured**. The stock arm had no frame over 46 ms where every product launch had some
over 100 ms, but the hours differ (22:45 against 23:57-00:33) and so did the machine's load.

### 5.4 What did not work, and why

- Two later stock host-alone launches (22:50-23:10, 23:10-23:33) never reached the game: on the loaded workstation
  `frontend.py menu-ready` passed about 9 min before the front end had really come up, so the clicks went to the start-up
  screen. `ws0910.sh` `menu()` now waits for the menu's own Lua.log line (`MainMenu: Restoring MainMenu UI`).
- **A multiplayer game's `AutoSave_Initial` loads as a network game again through the harness's single-player loader**
  `[L]` (P1-sp: `Game:IsNetworkMultiPlayer()` true, one human): the save's own game type wins. So the "same map in single
  player" arm needs another route (a single-player save of the same seed, which the game's Lua cannot set); `spnew`
  starts a new single-player game with the same settings instead (another map).
- The two-client pair was not run (c5h-55-mpk granted to 0944 until 02:30).

## 6. Answer to the ticket (acceptance 3)

**Negative result, as indications:** a network game (host alone) adds no per-frame cost that shows above the noise of a
loaded workstation, with the patch; through the proxy it adds about five slot-poll calls a frame, answered locally. No
fix ticket is proposed. What is still open: (a) the same on a quiet machine with n >= 3 a mode (a modpack pair or copy on
the laptop or oldpc, which needs disk on the laptop; PERFORMANCE.md statistics); (b) a second human (the pair on
c5h-55-mpk + mpk2, `ws0910.sh mp`), which adds one more human slot to the poll and the session's keep-alive; (c) stock
single player against stock network. The reporter's 5x (0867) is not explained by multiplayer per-frame work `[I]`.

## 7. Not verified

- Every frame time here: n = 1 a mode on a loaded workstation (D106), no PERFORMANCE.md series; the stalls' cause.
- A second human; stock single player; the pair's LOCAL NETWORK route (fails on one machine, 0864).
- Which caller adds the two extra `slotStatus`/`IsHuman` a frame in a network game; the cost of a local mirror answer
  (no microbenchmark was run).
- Whether the laptop crash (5.1) also happens on a UI host of a modpack copy on an Intel-hybrid machine.
