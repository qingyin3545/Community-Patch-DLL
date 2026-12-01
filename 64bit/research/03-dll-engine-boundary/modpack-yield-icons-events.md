# VP 5.5 as a modpack: yield icons and the event popup (ticket 0921, fork #16)

impl-0921, 2026-11-29, account A, branch `task-0921-modpack-yield-icons-events`. Fork issue #16 (external reporter,
0.1b5h2 on VP 5.5 laid as a multiplayer modpack, `Assets/DLC/MP_MODSPACK/Mods/(1) Community Patch (v 152)/`,
`vpproxy.ini` `pack=1`): the map's yield icons are missing and the "events button" opens no popup, so the turn cannot
end; in multiplayer (host and client) and in a fresh single-player game on the same modpack. The host's render-fog end
at load is ticket 0915 (`multiplayer-host-fog.md`). Marks: `[C]` read in the files or the reporter's logs by this agent,
`[L]` a live run on the workstation, `[I]` inferred.

## 1. Where the two features live in VP 5.5 `[C, Release-5.5 tree C:/c5-64bit-work/keep/vp-release]`

- **Yield icons** are drawn by CP's Lua `Core Files/Overrides/YieldIconManager.lua` (614 lines; the base game's
  `InGame.xml` loads the context `YieldIconManager` with `Hidden="0"`). It builds its own `WorldAnchor` instances and
  listens to `Events.RequestYieldDisplay` (`USER_ALL_ON` / `USER_ALL_OFF` / AREA / EMPIRE / CITY_*), not to the
  engine's `Events.ShowHexYield`; at load (line 601) it calls `Exe.TryDisableEngineYieldIconManager()`, result unused.
  EUI's own `UI_bc1/Improvements/YieldIconManager.lua` (198 lines, listens to `ShowHexYield`) is the older form; in the
  mods form CP's override wins (mods over DLC), in our modpack CP's file sits in the pack (priority 300 against EUI's
  050).
- **The event popups** are CP `InGameUIAddin` entry points (`(1) Community Patch (v 152).modinfo` lines 1003-1044):
  Destination, GlobalCityBombardRange, EventChoicePopup, EventPopup, EventChoicePopupCity, CityEventPopup,
  EventOverview, EspionageChoicePopup, CameraView, WorkerPlanner; VP adds seven more (CBP_IncaFunctions,
  GlobalArchaeologistDigSites, CorporationsOverview, OverlayAntiquities, OverlayAntiquities_MiniMapOverlayHook,
  RandomVCPopup, VassalageOverview). CP's `Overrides/InGame.lua` loads them (lines 1338-1359) through a table whose
  `__newindex` calls `ContextPtr:LoadNewContext(file)`: first every activated mod's `InGameUIAddin`
  (`Modding.GetActivatedModEntryPoints`), then the lines a modpack maker appends ("Modpacks will add
  `g_uiAddins[#g_uiAddins + 1] = fileName` lines below"). A modpack has no activated mod, so without those appended
  lines no add-in is loaded: no event choice popup (`EventChoicePopup.lua` opens on `SerialEventGameMessagePopup`
  `BUTTONPOPUP_MODDER_10`), while the DLL still blocks the turn with `ENDTURN_BLOCKING_EVENT_CHOICE` (26) [I, from the
  code].
- **Our modpack55** (VP's own `(5) Modpack Maker for VP`, ticket 0779) has `VP_MODPACK/UI/InGame.lua` = CP's
  `Overrides/InGame.lua` plus the 17 add-in lines (diff: lines 1360-1393 only), beside CP's unchanged copy in
  `Mods/(1) Community Patch/Core Files/Overrides/InGame.lua`. The maker copies every file that two mods both define
  into `UI/` the same way (`CityView.lua`, `LeaderHeadRoot.lua` from the EUI compatibility files, `MapGenerator.lua`,
  `MiniMapPanel.lua` from CP).
- Add-ins are loaded with no ID, so `ContextPtr:LookUpControl("/InGame/EventChoicePopup")` finds nothing; a Lua state
  named after the file (`lua.py --states`) shows that the add-in was loaded, and `lua.py --state EventChoicePopup`
  reads its `ContextPtr:IsHidden()` `[L]`.

## 2. The reporter's logs `[C, C:/c5-64bit-work/reports/fork16/x, untrusted, never committed]`

`vpproxy.log`: the proxy replaced the DLL's `Exe` table at both registrations (11 of 11 functions) and answered
`Exe.TryDisableEngineYieldIconManager: false, not_implemented` at 253.6 s, so `YieldIconManager.lua` ran at least to
its line 601. The D33 session turned the EXE's own `YieldIcons` system off (rule keys Decal, Forest, FOW, FluidFOW,
YieldIcons, DistanceFog), as in every patched game. No Lua.log was sent.

## 3. Arms (2026-11-29, EXE 26577625, Goldberg instances, 0.1b5h2's installer `VP64-Patch-0.1b5h2-for-VP5.5.exe`)

Driver `server/evidence/0921/drv_0921.sh` (install, remove, launch, stop and collect through
`server/evidence/0860/drv_0860.sh`; `check TAG "ARM"` = `yields.lua`, the add-in states, `ev_start.lua`,
`ev_open.lua`, `ev_state.lua`, two DIAGNOSTIC pictures in the Visual Checks feed, Lua.log's error lines). The event
check starts `PLAYER_EVENT_COMET` for the human with `Player:DoStartEvent` and activates the blocking notification as
the end-turn button does (`UI.ActivateNotification(Player:GetEndTurnBlockingNotificationIndex())`). Before the start
no event has a valid choice at turn 0 (`IsEventChoiceValid` is false for every choice) [L]; `Player:IsEventActive` does
not exist [L].

| Arm | instance | save | yield icons | add-in states | event popup | Lua.log errors |
|---|---|---|---|---|---|---|
| mods form, patch on | c5h-55-c (mods55, the release DLL fd2fc01f for the installer) | HI-0766-BASIC55-T0 (turn 0) | show on every revealed plot [L] | all 17 add-ins and YieldIconManager [L] | blocking 3 -> 26 after the start; "Comet sighted!" SHOWN, end-turn button MAKE EVENT CHOICE [L] | none |
| our modpack (VP_MODPACK, modpack55), patch off | c5h-55-mpk (the -ia DLL 63e997c1, config.ini's six D33 keys 0) | MPK55-STD-T0019 (loads at turn 20) | show on every revealed plot [L] | all 17 add-ins and YieldIconManager [L] | COMET: 0 valid choices before the start, 2 after; blocking 26; "Comet sighted!" SHOWN [L] | none |
| our modpack (VP_MODPACK, modpack55), patch on | c5h-55-mpk, 0.1b5h2 installed (`pack=1`, proxy 5d2b9737 = the reporter's, D33 keys 1) | MPK55-STD-T0019 | show on every revealed plot [L] | all 17 add-ins and YieldIconManager [L] | the same: blocking 26, "Comet sighted!" SHOWN [L] | none |

The patch-on modpack run's `vpproxy.log` has the reporter's lines: `purity: loaded (pack=1)`, the `Exe` table replaced at
both registrations, `Exe.TryDisableEngineYieldIconManager: false, not_implemented` at 45.1 s [L]. Ticket 0915's
implementer found the same on modpack55 with 0.1b5h2 (yield icons show, an event's popup opens on one click;
`server/evidence/0915/acceptance.txt` (4), merged ff3b3f4a1).

## 4. Result

**Not reproduced on our modpack form, with or without the patch** (2026-11-29 [L], single player, EXE 26577625): the
yield icons and the event choice popup work in the mods form with the patch on, and in VP's own modpack form
(VP_MODPACK, made by `(5) Modpack Maker for VP`) with the patch off and on, with the reporter's payload (0.1b5h2,
`pack=1`). The patch's modpack path, the UI bridge and the proxy's `Exe` answers are therefore not the cause. The
likely cause is the reporter's own modpack build [I]: it is laid as `MP_MODSPACK/Mods/(1) Community Patch (v 152)/`,
the folder naming of a generic multiplayer modpack maker rather than VP's own maker (which writes `VP_MODPACK/Mods/(1)
Community Patch/`). Both symptoms match what a modpack loses when the `InGameUIAddin` entry points are not appended to
the `InGame.lua` the game loads (section 1): no `EventChoicePopup` context, so the DLL's `ENDTURN_BLOCKING_EVENT_CHOICE`
can never be answered and the turn cannot end. For the yield icons a candidate is a pack that loads EUI's
`YieldIconManager.lua` or CP's without its `CPK.lua` include [I, not checked: the reporter's modpack was not downloaded,
the MC's word 2026-11-29 08:4x]. What would confirm it: the reporter's `Lua.log` (logging on) from one turn of that pack,
or the pack's `UI/InGame.lua` and the location of its `YieldIconManager.lua` files; or a new pack made with VP's own
`(5) Modpack Maker for VP`, which should show both features.

**Fork #15 (ticket 0900) does not share the cause [I]:** 0900's reporter ran the mods form (Community Patch only with
the 43-civ files, no modpack), and its symptoms are wrong or black icon images on unit flags and notifications, not a
missing UI context; 0900's own arms showed every add-in path working in the mods form.

## 5. One modpack for 32-bit and 64-bit (for replies to players)

A modpack's own files are the same for 32-bit and 64-bit: one made with VP's own `(5) Modpack Maker for VP` on the
32-bit game is what the patch uses. But the patch must be installed INTO the pack: the installer puts its proxy DLL in
the DLL slot of the VP form it finds (mods form: `MODS\(1) Community Patch\`; modpack form: the pack's own
`Mods\(1) Community Patch\`). So a pack made from unpatched mods runs VP's own 32-bit DLL until the patch is installed
into it. Up to beta 5 the installer refused VP found twice (the mods and a modpack), so that needed the VP mods moved
out of `MODS` first; from ticket 0955 (2026-11-30, beta 6 if it ships there) it asks which one gets the patch (the page
"Which Vox Populi", silent `/VPFORM=modpack`; installer-notes.md 19). A pack made from mods that already carry the
patch holds a full copy of the patch (the Modpack Maker's `CopyModFiles` copies every file of the mod folder); the
installer sees it as a patch without a record, names it, and replaces it with a recorded install when the modpack is
chosen (installer-notes.md 19.1). (Corrected 2026-11-30 after fork #16's reporter found both; was "the patch's files
sit beside the EXE and in the pack's DLL slot, not in the mods", which held only for the modpack form; and, the same
day by 0955, "a copy the installer does not track" and "needs the VP mods moved out of MODS first".) Records
that show it [L]:
- section 3 of this file: the same modpack55 (VP_MODPACK) with the patch off and on, 2026-11-29;
- multiplayer-host-fog.md arm P1 and multiplayer-missing-dlc.md 0864's arms: modpack55 hosts with 0.1b5h2 installed;
- the release gate's modpack-form stage (validation-tiers-m2.md section 6, ticket 5021): every intermediate tier installs
  the patch over such a pack, loads, plays a turn and removes it (0.1b5h3's tier, 2026-11-29, on c5h-55-mpk).

What no gate ran before 0879 (2026-11-29) is the Modpack Maker itself while the patch is installed: it built nothing and
reported success (multiplayer-missing-dlc.md section 8; fixed in the server, beta 6). Until beta 6, a player makes the
pack with the patch removed (or before installing it), then installs the patch. (Added 2026-11-29 by the MC after fork
#16, where the owner gave players this answer.)
