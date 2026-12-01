# The AI phase's client side on VP 5.5 with beta 6's options (ticket 0968, 0911's draft D5)

Ticket 0968 (D327's turn-time strand), impl-0968 on account A, 2026-11-30, branch `task-0968-ai-phase-client-side`.
The question (`turn-time-now.md` 5.2, D5): with a human seat, how much of a late VP 5.5 AI turn does the EXE spend
between two AI Updates, and is the part that ticket 5031's light frame could remove still worth more per turn than
0911's headless ranks 1-4? Method: ticket 5030's (`turn-time-study.md`, "The frame between two AI Updates, with a human
seat"), on a 5.5 save, headed on oldpc. Research only; no product change. Marks: `[L]` measured here, `[C]` read in code
or a record, `[I]` inferred.

**In brief** (oldpc, 0.1b5h3 installed with beta 6's option set, human seat, 3 runs per save, 2026-11-30): the frame
between two AI players is still one 60 Hz frame on VP 5.5. Per turn, the waits between AI players are **0.587 s on L**
(37.5 waits) and **0.646 s on G** (28 waits); their vertical-blank part, what 5031's way (a) could remove at most, is
**0.19 s (L) and 0.23 s (G)**; option 4's end-of-phase drain frame adds 0.84 / 0.93 s that no frame change touches.
Against 0911's ranks 1-4 (section 3): on L 5031 (a)'s bound is above every single rank; on G it is below the trade
package and level with the path finder and PO2. The client's time inside the AI Updates is about twice the headless
turn (L 4.68 s against 2.33 s, G 6.94 s against 4.16 s). Both series were alone on oldpc but disturbed by a VNC server
(section 4).

## 1. Build, options, saves and method `[C, 2026-11-30]`

- **Build: the released beta 0.1b5h3, laid by its own installer** (`VP64-Patch-0.1b5h3-for-VP5.5.exe`, the cut
  `task-0944-h3-cut` 76216dd32 on the pins x64 79e4e8100 (release-pgo) / i0 8f588d2ea) on oldpc's VP 5.5 copy `tb1-55`,
  silently, this copy only (ticket 0867's route, `job0867.install`). Beta 6 is not cut yet; the MC chose the released
  build with only the proxy swapped (#24010). **Only the proxy differs from the release:** 5030's measuring proxy
  (`perf/evidence/5030/proxy_framesplit.cpp.txt` and `proxy_update.diff.txt`, unchanged) applied to the cut's tree and
  built by runbook 1.4 against a plain source copy of the DLL fork at 79e4e8100 (`C:/c5-64bit-work/0968/mproxy`,
  `CvGameCore_Expansion2.dll` a88e3f02b51e513b..., `perf/evidence/0968/build-mproxy.sh`). It times the outermost
  `lua_pcall`/`lua_call`/`lua_cpcall` per thread through the EXE's import slots of `lua51_Win32.dll` (data writes, no
  code byte) and takes QPC at the top and end of every `ICvGame1::Update`, only while `VP64_FRAMESPLIT_DIR` is set. NOT
  a player's build. The installed proxy is kept and put back by SHA-256 before the installer's removal.
- **Options: beta 6's set.** The installer writes the release's option set; it is the same in 0.1b5h3's descriptor
  (`tools/release/evidence/0944/Release-5.5-beta5h3.json`) and in main's `tools/release/releases/Release-5.5.json` that
  beta 6 will be taken from: `[Performance] AiUpdateTickMs = 0, AiSkipVisualDrain = 1, AiDrainUnordered = 1,
  HiddenEmbarks = 1, GameEventsOneCrossing = 0`; `[Renderer] ServerUnits, ServerCombat, ServerCities, ServerLandmarks,
  ServerFarmFields = 1, ServerArc, ServerPath = 0` (and `ServerRenderer = 1` by the helper). Quick Combat and Quick
  Movement both on and read back in every run (D246: options 2 and 4 act only with both on). The installed
  `VP64Options.ini` and `release-options.txt` are copied into each job's `out/`.
- **What main has that 0.1b5h3 does not** (not measured here): the composite's model publication on a worker (0876 step 2),
  its log on its own thread (0898), the RTSS vtable copy (0895), the server's MSAA world (0809), the server's BusyWatch
  (0922 step 2), and others after 76216dd32 `[C, git log 76216dd32..main]`.
- **Saves** (ticket 0771's VP 5.5 saves, 0911's games): L = `HI-0771-LC21B55-T200` (Communitu_79a, Large, 21 majors,
  19 city states, Renaissance), G = `VP55-HUGE_0350-B` (Continents, Huge, 8 majors (7 alive), 21 city states, Modern).
- **The job** (`perf/evidence/0968/job0968.py`, one headed testbed job per save, `submit0968.sh`): capture_job's prep
  (standard files and `VP64Options.ini` backed up by SHA-256, the save copy), `UserSettings.ini` kept by hash and
  `[AutoSave] TurnsBetweenAutosave = 1`, the installer, the proxy swap, `lockstep_probe=1` in the installed
  `shell_composite.ini` (kept and put back by hash), `GraphicsSettingsDX11.ini` 1920 x 1080 windowed, `WaitForVSync = 1`
  (as 5030), the copy's other video keys as they are; per run a launch with `--timing` (no harness frame cap),
  `diplo.py arm`, quick modes on, 4653's turn clock and 4657's per-Update trace in the InGame Lua state, the os.clock()
  tie, the human seat checked; then 5030's human-seat loop (`clientarm.play_human`'s body): the harness ends the human
  turn (`turns.py end`), no channel call until the game's own `AutoSave_<t>` has settled, the human turn t+1 confirmed.
  Window: the AI phases of turns T+1 .. T+turns (T's own, right after the load, is played and not counted). At the end
  every swapped or edited file is put back by hash, the installer removes the patch, the instance's DLL goes back by
  hash and `provision.py verify` runs.
- **Analysis**: `perf/evidence/5030/framesplit.py`, unchanged (the definitions of 5030: a *player wait* runs from an AI
  Update's end to the next AI Update's begin; the *end-of-phase wait* is the one before the turn-change Update, option 4's
  drain frame; holds over 1 s are AI leader screens until the harness's answerer closes them, reported apart).

## 2. Results

### 2.0 The first smoke: a proxy swap without the manifest is refused `[L, oldpc, job 20261130-051210-4745, 2026-11-30 05:12-05:14 EST; C, proxy_shell.cpp at 76216dd32]`

The first smoke (L, one run of 2 turns, functional) swapped the installed proxy for the measuring one and left
`shell_composite.sha256` as the installer wrote it. The game did not reach the menu's load: the proxy ended the 64-bit
path at its boot with `server-start: composite-refused` and the patch's popup (D118, `VP64HelperPopup`) opened. Cause
`[C]`: `CheckComposite` (`proxy/src/proxy_shell.cpp`) reads `shell_composite.sha256` beside the proxy, which pins **the
proxy's own SHA-256** and the composite's; any other proxy bytes fail with "shell_composite.sha256 belongs to another
build of the proxy" and, in a D33 session with `ServerRenderer = 1`, `CompositeGuard` makes it the D125 route (no play,
the report, the popup). 5030 did not meet it because its layout wrote its own manifest (`product_path.py`'s
`shell_manifest.py write`). **Rule: whoever swaps the proxy of an installed layout writes the manifest for the new proxy
and the installed composite (`proxy/tools/shell_manifest.py write --proxy <proxy> --composite <dll>`, then `check
<folder>`), and puts the installed manifest back by hash with the proxy.** `job0968.py` does so since commit 7c8af9364 of
this branch (the step `manifest-write`). The job left tb1-55 with the beta installed and the popup open (exit 8, by
design: a box is never closed by a job that does not own the route); the repair job `fix0968.py` (MC-B's grant #24026)
closes the popup by ticket 0577's route and restores the instance by hash.

### 2.1 Smokes `[L, oldpc, 2026-11-30]`

- 20261130-065537-c343 (L, 1 run x 2 turns): the game loaded with the manifest written (the fix holds); the run stopped
  at the job's own quick-mode check: after `Network.SendGameOptions` `Game.IsOption(GAMEOPTION_QUICK_MOVEMENT)` read
  **false** while PreGame's `quickMovement()` read true (Quick Combat true in both). D246's read is PreGame's
  (`proxy_pacing.cpp` `GlueQuickInner`: `ICvPreGame1::quickCombat()` / `quickMovement()`) `[C]`, so the job now checks
  PreGame and records the game option beside it. Restored, verify rc 0.
- 20261130-070026-11af (the same, fixed): exit 0, 203 of 203 trace Updates matched, restored (DLL equal, verify rc 0).

### 2.2 L, Large, turns 201-206 `[L, oldpc, job 20261130-070539-3526, runs 2026-11-30 07:06:15-07:20:06 EST, 3 of 3 runs exit 0, restored (verify rc 0, DLL equal); instrument runs (grade D for the parts); quiet job, alone, but DISTURBED: foreign 0.503 cores mean (limit 0.10)]`

Series `0968-L`: `HI-0771-LC21B55-T200`, three runs of the window 201-206 (6 AI phases each, turn 200's after the load
played and not counted), one job, the same layout in every run. oldpc: i7-6700K, RTX 2080 driver 32.0.16.1088 (D175, as
5030 and 0911), Steam EXE build of `tb1-55` (sha256 d2ccb491...). 1920 x 1080 windowed, `WaitForVSync = 1`, no harness
frame cap (a 60 Hz present). Statistics logging and AI logging as the copy has them (not changed). The options acted
`[L, vpproxy.log]`: option 2 wrote the next AI player after 248 of 262 scans in run 1 (the rest the human turn, holds,
no turn-active player), option 4 cleared queue B's order at all 7 end-of-phase drains, D246 never found an animation
mode on. **Disturbance** (the quiet proof, `perf/evidence/0968/quiet-L-3526.json`): CPU mean 34.8 %, foreign 418 s of
CPU in 14 min, mostly **two `tvnserver.exe` (TightVNC server) 271 s**, svchost 57 s, Defender 44 s: a VNC session or its
screen polling on oldpc during the job (0975's subject; nothing on oldpc is changed by this ticket). The VNC server
reads the screen the game presents to, so present and update-pass times may be longer than on an unwatched machine
`[I]`.

Per L turn, mean over the 3 runs [95 % CI] (`perf/evidence/0968/analysis-L-3526.{txt,json}`, framesplit.py unchanged):

| | human seat, L (VP 5.5, beta 6's options) |
|---|---|
| AI Updates; time inside them | 42; 4.68 s [4.00, 5.35] |
| **waiting between AI Updates, all** | **1.430 s [1.357, 1.504]** |
| of it: the player waits (37.5 a turn, one frame each) | **0.587 s [0.556, 0.617]** |
| player waits: update pass / render / present (the vertical-blank wait) | 0.346 / 0.053 / **0.188** s |
| player waits: main-thread Lua (inside the update pass) | 0.192 s |
| of it: the end-of-phase wait (option 4's drain frame, 4 frames) | 0.844 s [0.788, 0.899] (Lua 0.186 s) |
| frames in the player waits | 43.6 (median 1 per wait) |
| holds (AI leader screens until the harness's answerer closes them) | 3.5 a turn, 6.22 s |
| AI phase without holds; frames in it | 5.80 s; 290 |
| frame in the AI phase: median (mean) | 16.65 ms (19.4) |
| median frame's parts: update pass / render / present / Lua | 5.77 / 3.44 / 7.21 / 0.13 ms |
| main-thread Lua in the AI phase (holds out); over the whole turn | 0.318 s; 1.34 s |

The spread between runs is small for the waits (CI within 5-7 % of the means); the time inside the Updates varies more
(4.0-5.4 s), because turn 203 is heavier in every run.

### 2.3 G, Huge, turns 351-355 `[L, oldpc, job 20261130-072030-750d, runs 2026-11-30 07:21:07-07:35:01 EST, 3 of 3 runs exit 0, restored (verify rc 0, DLL equal); instrument runs (grade D for the parts); quiet job, alone, DISTURBED: foreign 0.542 cores mean]`

Series `0968-G`: `VP55-HUGE_0350-B`, three runs of the window 351-355 (5 AI phases each, 350's played and not
counted), set-up as 2.2. Every trace Update matched in every run (297-298 per run). Disturbance as on L: CPU mean 36.1 %,
foreign 453 CPU-s in 14 min, two `tvnserver.exe` 299 s, svchost 57 s, Defender 42 s (`quiet-G-750d.json`).

**Turn 353 is not like the others, in all three runs**: its end-of-phase wait is 6.90-6.94 s with 340-342 frames
(the other turns: 0.78-1.27 s, 4 frames). The trace shows the barbarians' AI end (X 63) at the turn's last AI Update and
the turn-change Update 6.9 s later; the EXE presented 60 frames a second meanwhile and did not ask for an Update. What
held it is not read `[I: a game event of that turn that the EXE works off over many frames (an AI's screen, an
animation or a long queue-B dispatch); its frames carry 1-2 s of update pass]`; it is not a frame-pacing wait between AI
players and is left out of the per-turn means below (`turns0968.py --skip 353`; with it: player waits 0.683 s, end-of-phase
2.131 s, `analysis-G-750d.txt`).

Per G turn (turns 351, 352, 354, 355), mean over the 3 runs (sd between runs) (`perf/evidence/0968/turns-G-750d-skip353.txt`):

| | human seat, G (VP 5.5, beta 6's options) |
|---|---|
| AI Updates; time inside them | 31; 6.94 s (sd 0.05) |
| of it: the player waits (28 a turn, one frame each) | **0.646 s (sd 0.009)** |
| player waits: update pass / render / present (the vertical-blank wait) | 0.374 / 0.042 / **0.231** s |
| player waits: main-thread Lua (inside the update pass) | 0.174 s |
| of it: the end-of-phase wait (option 4's drain frame, 4 frames) | 0.933 s (sd 0.025) (Lua 0.150 s) |
| frames in the player waits | 40.9 (median 1 per wait) |
| holds (AI leader screens until the harness's answerer closes them) | 2.0 a turn, 3.50 s |
| AI phase without holds | 7.90 s |
| frame in the AI phase: median (all five turns) | 16.67 ms; parts update pass / render / present 4.90 / 2.21 / 9.35 ms |
| main-thread Lua in the AI phase (holds out) | 0.256 s |

### 2.4 Beside 5030's M and H (VP 5.4.8, oldpc, human seat)

| Figure | 5030 M (5.4.8, 0.1b's pins) | 5030 H (5.4.8) | **L (5.5, 0.1b5h3)** | **G (5.5, 0.1b5h3)** |
|---|---|---|---|---|
| AI Updates a turn; time inside them | 27; 1.57 s | 34; 18.67 s | 42; 4.68 s | 31; 6.94 s |
| player waits a turn; their time | 24.4; 0.475 s | 30.7; 0.652 s | 37.5; **0.587 s** | 28.0; **0.646 s** |
| of it the vertical-blank wait (present) | 0.212 s | 0.244 s | **0.188 s** | **0.231 s** |
| per player wait | 19.5 ms | 21.2 ms | 15.6 ms | 23.1 ms |
| end-of-phase wait | 0.575 s | 1.43 s | 0.844 s | 0.933 s |
| holds a turn | 1.6, 3.89 s | 2.3, 8.2 s | 3.5, 6.22 s | 2.0, 3.50 s |

The shape is 5030's on both 5.5 saves `[L]`: every wait between two AI players is one 60 Hz frame (median 1 per wait),
made of the update pass up to the EXE's next request (0.35-0.37 s a turn, a third to a half of it Lua), almost no render
(0.04-0.05 s: the server draws the world) and the vertical-blank wait inside Present (0.19-0.23 s). The end-of-phase
wait is option 4's single drain frame (4 frames), 0.84-0.93 s, 97-99 % update pass. Unlike 5030's M, the time inside the
AI Updates of the client turn is about twice the headless turn of the same save on the same machine (L 4.68 against
2.33 s, G 6.94 against 4.16 s; 0911) `[L for both numbers; I for the cause: the crossings to the server, the render
events and the client's own work inside CvGame::update; not split here]`.

## 3. Against 0911's ranks 1-4

0911's headless turn on the same saves (oldpc, quiet, release-pgo pin 79e4e8100, `turn-time-now.md` 2.1-2.2) `[L]`: G
4.159 s, L 2.325 s per AI turn. Its ranks 1-4 as expected savings per turn (`turn-time-now.md` 5, all `[I]`):

| Rank | Candidate | G (s per turn) | L (s per turn) |
|---|---|---|---|
| 1 | Trade package | 0.37 | 0.08 |
| 2 | Path finder, quick and kept values (P5, P6) | 0.17-0.33 | 0.07-0.14 |
| 3 | PO2, unit sanity values once per policy choice | 0.17-0.25 (on turns that pick a policy) | ~0 |
| 4 | Tactical analysis map (P4) | 0.06-0.10 | 0.12-0.14 |

What ticket 5031 can reach per turn on the same saves `[L for the parts; I for what each way removes]`:

| 5031 | What it removes | G (s per turn) | L (s per turn) |
|---|---|---|---|
| way (a): no vertical-blank wait between AI Updates (no code write) | at most the present part of the player waits | **0.23** | **0.19** |
| way (b): a light frame (no render, update pass throttled; behind Full EXE Optimizations) | at most all of the player waits | 0.65 | 0.59 |
| neither | the end-of-phase drain frame (option 4's), the holds, the time inside the Updates | (0.93, 3.5, 6.94) | (0.84, 6.2, 4.68) |

**The answer** `[I: 0911's savings are estimates scaled from other pins; 5031's are upper bounds]`:

- **L (21 majors): yes, 5031 is worth more per turn than any one of 0911's ranks 1-4.** Way (a)'s bound, 0.19 s, is above
  every single rank (0.08-0.14 s); way (b)'s 0.59 s is above ranks 1-4 together (about 0.27-0.36 s).
- **G (8 majors, a huge map): no for rank 1, about level with ranks 2-3.** Way (a)'s 0.23 s is below the trade
  package (0.37 s), inside the path finder's range (0.17-0.33 s) and PO2's (0.17-0.25 s on policy turns), above the
  tactical map (0.06-0.10 s). Way (b)'s 0.65 s is above rank 1 alone.
- The two kinds add: 5031 shortens the client's frames, 0911's ranks the DLL's work inside the Updates (which the
  client pays about twice over, section 2.4, so a DLL saving may be worth more in a client turn than its headless
  seconds; not measured).
- Way (a)'s real saving is below its bound: without the vertical-blank wait the next frame's update pass still runs
  before the EXE asks for the next Update; 5031's own series (M, 5.4.8) measures it.
- Measured with the harness's human seat: holds (leader screens) are closed at once here; a person reading them adds
  seconds that no frame change touches.

## 4. Not verified

- Both series ran alone on oldpc but **not undisturbed**: TightVNC's server (`tvnserver.exe`, two processes) took about
  0.33-0.36 of a core through each job (271 and 299 CPU-s in 14 min) (0975's subject). It reads the screen the game presents to; present and update-pass
  times may be shorter on an unwatched machine. The waits' spread between runs is small (sd 1-2 %), but no undisturbed
  pair was run to size the effect.
- Beta 6 itself: 0.1b5h3 was measured (MC #24010); main's composite and server changes since its cut (section 1) are not
  in it.
- The cause of G's turn-353 end-of-phase wait (6.9 s, every run) is not read (2.3).
- Instrument cost (one Lua call per frame for the trace, two QPC reads per outermost Lua call in the proxy): not measured;
  grade D for the parts, as 5030.
- The client's inside-Update time against the headless turn (2x) is not split into its causes.
- One window per save (L 6 turns, G 4 counted turns), three runs each; `WaitForVSync = 1` at 60 Hz on one GPU.
- A person in the seat (reading leader screens, scrolling, selecting during the AI phase) is not modelled.
- Quick Movement: `Game.IsOption(GAMEOPTION_QUICK_MOVEMENT)` read false after the options call while PreGame read true
  (2.1); the patch follows PreGame, so the options acted, but why the game option differs on these saves is not read.

## 5. Commands (for the runbook; runbook.md is not in this ticket's touches: for the MC to add)

```
### 3.x I want the frame split of the AI phase (5030's method) on an installed beta, human seat (oldpc, VP 5.5) (0968, 2026-11-30, [L])
bash perf/evidence/0968/build-mproxy.sh            # the measuring proxy on the beta's cut (edit CUT, PIN), about 2 min
git commit ...                                     # the job runs HEAD
SAVE=HI-0771-LC21B55-T200 NAME="smoke" RUNS=1 TURNS=2 bash perf/evidence/0968/submit0968.sh                    # functional, ~10 min
SAVE=<save> NAME="series" RUNS=3 TURNS=6 QUIET="--quiet --expect-min 30" bash perf/evidence/0968/submit0968.sh  # ~14 min a job (L or G)
python -I -X utf8 tools/testbed/tb.py --host oldpc fetch <job> --out C:/c5-64bit-work/<t>/oldpc-<job> --max-mb 60
python -I -X utf8 perf/evidence/5030/framesplit.py C:/c5-64bit-work/<t>/oldpc-<job>/out --out <dir>        # per run, per turn, series CI
python -I -X utf8 perf/evidence/0968/turns0968.py <dir>/framesplit.json [--skip <turn>]                     # per-turn means without a turn
# a job that ended on a box (exit 8) left the beta installed: fix0968.py --from-job <job> (headed, the installer shipped)
```
TRAP `[L, 2026-11-30, smoke 4745]`: **a proxy swapped into an installed layout must get its own
`shell_composite.sha256`** (`proxy/tools/shell_manifest.py write --proxy <proxy> --composite <dll>`, then `check`), else
the patch ends the 64-bit path at its boot with `server-start: composite-refused` and opens its popup; put the installed
manifest back by hash with the proxy (2.0). TRAP: check the quick modes through PreGame (`PreGame.GetQuickMovement()`),
not `Game.IsOption`, when the point is D246 (2.1). oldpc jobs of account A only with MC-B's grant (START-REQUEST on the
ticket's thread, 'oldpc free' on desk 0136 after).
