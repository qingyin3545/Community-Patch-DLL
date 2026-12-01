# Multiplayer host: the load ends with render-fog, the overlay never arrives (ticket 0915, fork issue #16)

Written 2026-11-29 from 03:55 EST by impl-0915 (account B, branch `task-0915-mp-host-fog` from main 18606db2d).
Continued 2026-11-29 from 07:32 EST by impl-0915a (account A, the same branch).
**Current state (2026-11-29 08:2x):** root cause reproduced [L] (section 4a): a multiplayer host's EXE presents with the
camera OK and executes no command list from the end of its own load until every human has loaded, so the overlay tap
takes no copy, and 0.1b5h2's install wait (0491) counted those Presents and ended the game once the wait passed 10 s.
Fix on the branch (section 5): the composite counts drawn frames and the install waits for them; unit tests and live
checks pass (section 6, 4a arm J-F: a 10.2-s wait, installed). The yield-icon and events symptoms went to ticket 0921
(section 7). (Replaced: "trigger not yet reproduced live [I]; live check of the fix pending".)

## 1. The report

Fork issue #16 (2026-11-29 08:20 UTC, an external tester; files under D323 in `C:/c5-64bit-work/reports/fork16/`, never
committed): 0.1b5h2 (proxy `5d2b9737...`, server `3f53537c...`, x64 DLL `df40f3af...`, all the h2 payload's), VP 5.5 laid
by the reporter as a multiplayer modpack (`Assets/DLC/MP_MODSPACK/Mods/(1) Community Patch (v 152)/`, `vpproxy.ini`
`pack=1`), EXE 26577625, Intel HD Graphics 530, Windows 10 19045, `GraphicsSettingsDX11.ini` `FullScreen = 1`,
`MSAASamples = 8`, `AllowLeaderAA = 0`. Hosting a game with one other human and AI players, the host's game ended before
the world was seen (error report: stage server-death, code render-fog); the other human stayed in. Single player with the
same modpack worked. Also reported: the events button opened no popup (the turn could not end), and yield icons did not
show.

## 2. What the logs show [C]

- `server.log` 25.136 s: `overlay: tap block state NONE (... newest slot 4294967295 generation 0, load seq 0, 0 copies ...)`,
  source ABSENT -> WAITING; 260.322 s `terrain: state HIDDEN -> OK (camera status OK, present 11573 ...)` and `fog: frames
  held from frame 11573: no overlay pair yet (overlay WAITING)`; 270.322 s the fog's install failure: "no overlay pair yet
  (overlay WAITING) 10000 ms ... 576 map frame(s) presented by the EXE in the wait". Every other tap of the load arrived
  (terrain, water, decals, ice, cut); the shadow tap stayed NONE as well. At 260.322 s the load's own whole-map fog reset
  was handled as 0897 intends (not 0865's override): 0897 is not involved.
- `shell_composite.log`, the composite's per-second stats over the whole fog wait (02:45:37-02:45:46, local time):
  `frames=60/61 cam=OK cam_ok=60 lists_pf=0.0 clears_pf=0.0 missed_ins=60 miss_noexec=60 comp_n=0`, i.e. 60 Presents a
  second with the camera block OK and **not one command list executed** in any of them: the EXE presented frames it did
  not draw. The overlay and shadow taps copy only on a map frame (camera OK and the scene-clear list executed,
  `overlay-system.md` 11), so they rightly took no copy.
- The fog's install wait (0491's rule, `srv_fow_scene.cpp` `FowScene::admit`) counts every new camera-block `frameStamp`
  as "a map frame presented by the EXE", and fails once 30 have come and 10 s have passed. The camera block is published at
  every Present with the camera OK, whether or not anything was drawn. That is the failure: 576 Presents of nothing were
  counted as the EXE's progress.
- Not K32 / ticket 0804 (MSAA with `AllowLeaderAA = 1`): there the EXE executes ~47 lists a frame and only the anchor is
  not found (`miss_nomatch`); here no list at all (`miss_noexec`), and the reporter has `AllowLeaderAA = 0`.

## 3. Multiplayer closes the load screen by itself [C, L]

VP 5.5's `LoadScreen.lua` ((3a) EUI compatibility files; the base game's is the same in this respect) at
`Events.SequenceGameInitComplete` (after the DLL's deferred layout): in a multiplayer or hot-seat game it calls
`OnActivateButtonClicked()` itself (`Events.LoadScreenClose()`), in single player it shows "Begin Your Journey" and waits
for the player's click. So in single player the player is in front of the game when the map view starts; in multiplayer
the map view starts whatever the player is doing.

**ARM P1, a lone LAN host [L, 2026-11-29 04:13-04:28 EST, workstation, c5h-55-mpk (C:, modpack55, Goldberg, EXE
26577625), 0.1b5h2's installer laid by `server/evidence/0860/drv_0860.sh install` (proxy `5d2b9737...` = the
reporter's), hidden, windowed 2560x1440]:** MULTIPLAYER > STANDARD > LOCAL NETWORK > Host Game (Continents, Small, Quick),
Fill with AI (5), Ready; the game started by its own countdown. The load screen's frames: 2 lists per frame, camera
INCONSISTENT; the first camera-OK frame (04:22:01) already 82 lists (the map), the load screen closed without any click;
the fog installed **274 ms** after the map's first frame (`fog: installed at frame 8551 ... pair generation 1`). Yield
icons shown in game (DIAGNOSTIC picture, Visual Checks, issue 0915). So a lone multiplayer host does not reproduce.
Restored: `drv_0860.sh remove` (tree diff = logs, caches, run folders and the test game's
`Saves/multi/auto/AutoSave_Initial_0000 BC-4000.Civ5Save`), `provision.py verify --quick` ok, the ini backups equal by
SHA-256, claim released.

**A minimised windowed game still draws [L, same run, 04:24:10-04:24:24]:** the window minimised without activation
(`ShowWindow(SW_SHOWMINNOACTIVE)`): 28 lists per frame, cam OK, every frame composited. So the reporter's state (camera
OK, 0 lists) is not a windowed minimise.

## 4. The trigger: the EXE presents without drawing [I]

Two candidates were tested or weighed (updated 2026-11-29 08:0x by impl-0915a, account A):
1. **Exclusive full screen minimised by alt-tab during the load** (the reporter has `FullScreen = 1`): **refuted on the
   laptop [L, 2026-11-29 05:08-05:11 EST, laptop testbed job `20261129-050703-9098`, instance tb1-55 (VP 5.5 as mods,
   EXE 26577625), 0.1b5h2's payload (proxy `5d2b9737...`, server `3f53537c...`, x64 DLL `df40f3af...`), save copy of
   `REL55-TINY_0008`, single player]:** the composite adopted an exclusive full-screen swap chain (`windowed 0`, 3840x2160);
   the job (`server/evidence/0915/fsjob_0915.py --arm h2 --away`, through `lap0915.sh`) pressed Alt+Tab (keybd_event;
   the window was not iconic after it) and then minimised the window by `ShowWindow` 8 s after `kLoadBegin`, before the
   map's first frame (the job at HEAD minimises only: synthetic keys fail `test_safety_static.py`); the window stayed iconic through the map's first frame and
   the fog's install, and the EXE kept drawing (`lists_pf` 26-29 a frame at 30 frames a second, `miss_noexec=0` every
   second); the overlay tap went ACTIVE and the fog installed after 2635 ms. Evidence (not in git):
   `F:/c5-64bit-work/0915/lap/20261129-050703-9098/out/` (`fs.json`, `shell_composite.log`, `render.log`). The two
   earlier jobs of that series do not count: `20261129-045554-84aa` ended at exit 2 before a launch and
   `20261129-050031-c1b4` read marks from an older run folder's log (fixed in commit 535df7728, a run folder per pid).
   The laptop runs single player: in multiplayer the load screen closes by itself (section 3), the minimised state is
   the same.
2. **The host waiting for the other human's load** in a multiplayer game: **CONFIRMED [L], section 4a.** The reporter's
   `server.log` has no "first Update" line in the 10 s after the map's first frame (260.322 s to 270.333 s), so the EXE
   had not started its first game update; the lone LAN host P1 (section 3) logged `feed: the load's snapshot re-read at
   the first Update` 374 ms after the map's first frame (347.583 s -> 347.957 s) and drew from that first camera-OK frame;
   the laptop's single-player load 2.4 s after it (46.177 s -> 48.589 s). The reporter's host had one other human, and
   that human "stayed in the game" (still loading or waiting, the host's game gone). A multiplayer game does not start
   its turn until every human has loaded; the host's EXE presented 60 frames a second in that wait, the camera block OK,
   no command list executed (section 2). Not reproduced live: two Goldberg instances on one machine do not complete a
   LAN join (0864, `multiplayer-missing-dlc.md` section 5: "JoinRoomFailed ... Error Code: 0"), and the two-PC join
   (laptop + workstation) was dropped by MC-B #22344 (no modpack55 copy on the laptop). What would confirm it: a
   two-PC LAN game, the joiner slower to load than the host, the host's composite showing `miss_noexec` frames with
   `cam=OK` between its map's first frame and its first Update.

Either way the server must not count Presents that draw nothing as the EXE's progress; the fix (section 5) holds for both.

## 4a. Reproduced: a host waiting for a human joiner's load draws nothing [L]

**Two Goldberg instances on one machine join through INTERNET, not LOCAL NETWORK [L, 2026-11-29 07:58-08:01 EST].**
With `server/evidence/0864/gbe_lan.sh` on both (host c5h-55-mpk port 47600, joiner c5h-55-mpk2 port 47601, second
id `76561199869884580` name `joiner0915`), LOCAL NETWORK still ends in "Error joining multiplayer session." (0864's
`JoinRoomFailed ... Error Code: 0`, again 07:58); MULTIPLAYER > STANDARD > **INTERNET** > Host Game > Host Game on the
host, INTERNET > Refresh > the row > Join Game on the joiner: the joiner is in the host's staging room (the joiner's
`net_connection_debug.log`: `Checking Steam lobby migration, lobby owner is (gse orca)`). Clicks (client fractions of a
2560x1440 window): INTERNET 0.500 0.407 in the MULTIPLAYER menu; in the INTERNET staging room the host's buttons are
Back, Invite, Save Game, Fill with AI (**0.542** 0.977, not LOCAL NETWORK's 0.480: that is Save Game there); Ready 0.549
0.269; the list's first row 0.40 0.264, its Join Game 0.643 0.264. This corrects 0864's note that two instances on one
machine cannot join (`multiplayer-missing-dlc.md` section 5: true of LOCAL NETWORK only).

**Arm J-F, the fix [L, 2026-11-29 08:01-08:03 EST, workstation, hidden, windowed 2560x1440]:** host c5h-55-mpk
(C:, NVMe) with 0.1b5h2 + this branch's server.exe (`c857e5a1...`) and composite (`57fda755...`); joiner c5h-55-mpk2 (F:,
USB SSD) with 0.1b5h2 as installed (proxy `5d2b9737...`, composite `799285c5...`); both modpack55, Goldberg, EXE
26577625; Continents, Small, Quick; the host, the joiner and 4 AI. The joiner readied first, the host's Ready started
the game. Host (`render.log`/`server.log`, run `20261129-075607-52780-1`):
- 381.503 s `terrain: state HIDDEN -> OK (camera status OK, present 9710 ...)`, `fog: frames held from frame 9710: no
  overlay pair yet (overlay WAITING)`;
- 391.521 s `fog: the install's wait passed 10000 ms and the EXE has drawn nothing since the first frame of the map (234
  Presents with the camera OK, no command list executed ...)` (the fix's note; 0.1b5h2's rule ends the game here);
- 391.723 s the first Update; 391.748 s `fog: the EXE draws again, 10245 ms of the fog's own wait ...`; 391.773 s overlay
  tap ACTIVE; 391.777 s `fog: installed at frame 9955 after 10274 ms of the fog's own wait`.
- The host's composite seconds: 08:02:26.7 the first camera-OK second (27 frames, 17 `miss_noexec`), then 08:02:27.7
  to 08:02:36.9 every second `frames=30-31 lists_pf=0.0 cam=OK miss_noexec=30-31` (the reporter's signature, section 2),
  08:02:39.6 lists again, from 08:02:40.6 `lists_pf` 22-24, `miss_noexec=0`.
- The joiner's composite: load screen (`cam=INCONSISTENT`, 1-2 lists a frame) until 08:02:36.8, its map's first
  camera-OK second 08:02:39.2 (72 lists a frame); its fog installed 467 ms after its map's first frame.

**Arm J-P, 0.1b5h2 as shipped on the host [L, 2026-11-29 08:05-08:15 EST, the same pair and settings, the host's
server.exe and composite put back by hash (`3f53537c...`, `799285c5...`), driver `server/evidence/0915/join_arm.sh`]:**
the same signature, shorter: host composite 08:14:57.7 first camera-OK second (14 `miss_noexec`), 08:14:58.7 to
08:15:04.8 `lists_pf=0.0 cam=OK miss_noexec=30-31` every second, 08:15:07.0 lists again; `render.log` map's first
frame 397.661 s, first Update 404.385 s, `fog: installed at frame 10174 after 6770 ms of the fog's own wait ... 145
frames held before`. Under 10 s, so 0.1b5h2's rule did not end it: the release fails only when the joiner's load ends
more than 10 s after the host's (J-F: 10.2 s, J-P: 6.8 s on this pair with a Small map). Logs: `.../logs-jP/`.
A second arm with 0.1b5h2 on the host (J-P2, 08:24-08:25 EST, the same settings: the map size is set only on the
staging room's GAME OPTIONS tab, not tried) waited 7543 ms (map's first frame 374.471 s, first Update 382.001 s) and
installed. So the release's render-fog end itself was not reached on this pair [not L]; that 0.1b5h2 ends a wait above
10 s follows from its rule (0491: 30 camera-OK Presents and 10 s, both met in J-F at 10000 ms, 245 ms before the first
drawn frame) and is the reporter's log [C].

So [L]: after the host's own load ends, its EXE shows the map's camera and presents about 30 frames a second (the
harness's frame cap) without executing one command list until every human has loaded; then the game's first Update
runs and the EXE draws from the next frame. The overlay and shadow taps take their copy only on a map frame
(`overlay-system.md` 11), so none comes during that wait, and 0.1b5h2's install rule (0491: 30 camera-OK Presents and
10 s) ends the game when the other humans take more than 10 s longer than the host to load. The reporter's host waited
longer (no Update in the 10 s, section 4 item 2). Single player and a lone host never wait (sections 3, 4).
Pictures (DIAGNOSTIC, Visual Checks, issue 0915): `j13-joiner-joined` (the joiner in the host's INTERNET staging
room), `j16-host-filled`, `j17-host-ingame` (pass: the host in game, the fog draws), `j18-joiner-ingame`. Logs:
`C:/c5-64bit-work/0915/run2/inst-c5h-55-mpk/logs-jF/`, `C:/c5-64bit-work/0915/run2/inst-c5h-55-mpk2/logs-jF/`.

## 5. The fix (branch `task-0915-mp-host-fog`)

- **Composite** (`shell/composite/shell_composite.cpp`, end of the Present hook): two cumulative counters in the frame
  section's publish block, from its reserved bytes (`shell/common/vp_frame.h` `VPFramePublish`; layout and
  `VPFRAME_VERSION` unchanged, offsets asserted): `sceneFrames` (+192, frames that executed the scene-clear list),
  `drawnFrames` (+200, frames that executed at least one command list on the immediate context) and `sceneFramesOn`
  (+208, 1 = this composite keeps them; set when it opens the section, where it also writes both totals for a new
  server's section). One interlocked 64-bit write per such Present.
- **Server** (`srv_render_host.cpp` `CompositeToFow` copies them into `FowCompositeCounts`; `srv_fow_scene.cpp`
  `FowScene::admit`): with `sceneKnown`, the install wait counts **drawn frames** since the wait's start (the base is
  0813's counter snapshot at the first wanted frame). While none has come, the 10-s count does not run; one note when the
  10 s pass ("the EXE has drawn nothing since the first frame of the map ... waiting up to 1800000 ms"); the outer bound
  `kNoDrawBoundMs` = **30 min** of the fog's own time ends it by D118's route (the fatal hook: the error popup and the
  report), text "... and the EXE drew nothing: N Presents with the camera OK and no command list executed, the outer bound
  of 1800000 ms (ticket 0915)". From the first drawn frame the wait is 0491's: 10 s once 30 drawn frames came, else the
  slow-load bound (120 s), the text naming drawn frames, map scenes and camera Presents. A composite without the counters
  (`sceneFramesOn` 0) keeps 0491's rule.
- Frames drawn without a recognised scene (K32's class: lists, no scene-clear list) count as drawn, so such a frame layout
  still fails at 10 s with 0813's no-insertion text, as before.
- Not changed: the decal, shadow and ice install bounds (they did not fire here: decals arrived before the map; the shadow
  section existed); the in-play hold (never fatal).

## 6. Tests and live checks

- **Unit and suite runs on the branch after the merge of main af8267506 [L, 2026-11-29 07:36-07:51 EST,
  workstation, `C:/c5-64bit-work/0915/scripts/suites2.sh shell fow rt` = `server/evidence/0915/suites.sh` with
  `W0915=F:/c5-64bit-work/0915/suites2`]:** composite build + `shell/tests/test_config_defaults.py` 13 passed; fog scene
  `test_fow_scene.py` 3 passed (with `not_drawn_waits`); render host `test_decal_wiring.py` 19 passed. The predecessor's
  runs before the merge (04:29-05:27): the same three plus the fog scene under ASan, 3 passed.
- **Live check F1, the fix on a lone LAN host [L, 2026-11-29 07:42-07:50 EST, workstation, c5h-55-mpk (modpack55,
  Goldberg, EXE 26577625), hidden, windowed 2560x1440]:** 0.1b5h2's installer laid by `drv_0860.sh install`, then this
  branch's `server.exe` (`F:/c5-64bit-work/0915/server-build/bin`, SHA-256 `c857e5a1...`, built from a77b8f380's
  sources) and composite (merged head, `F:/c5-64bit-work/0915/suites2/shell-build/bin`, `57fda755...`) swapped in by
  `drv_0860.sh swap` (originals kept by hash); proxy and x64 DLL the release's. MULTIPLAYER > STANDARD > LOCAL NETWORK >
  Host Game > Host Game (`server/evidence/0864/clicks.sh host`), Fill with AI (client fraction 0.480, 0.977), Ready
  (0.549, 0.269): the game started by itself. `render.log`: map's first frame at present 3690 (178.912 s), first Update
  179.360 s, overlay tap ACTIVE 179.368 s, `fog: installed at frame 3693 after 460 ms of the fog's own wait`. Picture
  `a4-ingame` (DIAGNOSTIC, Visual Checks, issue 0915, result pass): the fog hides the unrevealed plots, yield icons on.
  Logs: `C:/c5-64bit-work/0915/run2/inst-c5h-55-mpk/logs-fixA/`. The fix does not delay a normal multiplayer install.
- **Live check F2, the branch HEAD's server [L, 2026-11-29 08:29-08:35 EST, c5h-55-mpk2 (F:, modpack55, Goldberg, EXE
  26577625), lone LAN host]:** server.exe of commit ad4699fdb (`C:/c5-64bit-work/0915/server-build3/bin`, `30f263c6...`,
  release, the 8459e414d pin, `--no-proxy`) and the composite above swapped onto 0.1b5h2; `fog: installed at frame 6593
  after 754 ms` and the new note `fog: the composite's frame counters at the install (ticket 0915): 2 frame(s) drawn and 2
  map scene(s) since the wait's start (totals 6591 drawn, 2 scenes)`: the counters cross from the composite to the server
  on the product path. Picture `f2-ingame` (DIAGNOSTIC, pass). The fog scene suite at that commit: 3 passed
  (`F:/c5-64bit-work/0915/suites4`). `tools/harness/tests/test_safety_static.py` 55 passed (after `fsjob_0915.py` stopped
  pressing Alt+Tab), `tools/harness/tests/test_launch_fullscreen_off_workstation.py` 10 passed.

## 7. The other two symptoms (split into ticket 0921 by the MC, 2026-11-29 07:4x)

The reporter's answers on the fork thread (2026-11-29): the joining human also had no yield icons and a dead events
button, and a new single-player game on the same modpack has no yield icons either. So both come with the reporter's
modpack in any game, not with the multiplayer load; 0915 keeps only the host's render-fog end.

- **Yield icons** on this project's modpack55 with 0.1b5h2 (+ the fix's server and composite): shown, in multiplayer
  (P1, section 3; F1's picture `a4-ingame`) [L]. Yield icons are UI-side (Lua `YieldIconManager`), not the D33 key
  `YieldIcons` (`research/05-graphics-composition/overlay-system.md` 6 and the table "Yield and resource icons on").
- **The events button** on modpack55 with the same build [L, F1, 2026-11-29 07:48 EST]: `Player:DoStartEvent` of
  `PLAYER_EVENT_COMET` (id 0, 4 choices by `Event_ParentEvents`) through the Lua channel; the end-turn blocking type became
  `ENDTURN_BLOCKING_EVENT_CHOICE` (26) and the end-turn button read MAKE EVENT CHOICE (picture `a5-event-blocker`); one
  click on it opened the event's choice popup ("Comet sighted!", picture `a6-event-popup`). The DLL's path: the
  notification `NOTIFICATION_EVENT_CHOICE` (hash 419811917, `CvPlayer::DoStartEvent`) is activated as
  `BUTTONPOPUP_MODDER_10` (`CvNotifications.cpp`), drawn by VP's UI.
- So with the patch, both work on modpack55 (VP 5.5 release modpack with `(3a) VP - EUI Compatibility Files` and VPUI)
  [L]; the reporter's own modpack (`MP_MODSPACK/Mods/(1) Community Patch (v 152)/`) was not available (a third-party
  download, not taken). Whether they fail without the patch on that modpack is 0921's question [I: a modpack whose UI
  additions do not load would show both].
