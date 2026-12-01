# Terrain Detail Minimum (TerrainDetailLevel 0) and the interface's black icons: the EXE's texture handle table runs out

Ticket 0871 (2026-11-30, impl-0871 on account A, branch `task-0871-terrain-detail-0-icons`). The symptom was found by
0860's sweep (`research/05-graphics-composition/video-settings-sweep.md` 1.3 and 4): with `TerrainDetailLevel = 0` in
`GraphicsSettingsDX11.ini` the EXE draws unit flags and resource icons as black squares, the top bar's icons as copies of
one icon and the unit portrait as garbage, with the patch and without it. Build 4390913 VAs unless marked; the build
26577625 addresses stay local (D202). Nothing of the EXE is quoted (D83): behaviour only.

**This file is current for the cause.** It supersedes `video-settings-sweep.md` section 4's "cause open" and its guess
(a texture budget or size reduction applied to the icon atlases: wrong, the atlases are not reduced, they get no
texture handle) and answers that section's open question on plain Civilization V (section 4 here). 2026-11-30.
Section 6 (ticket 0984 step 1, 2026-11-30) checks route A live before it is built (levels 1-3 unchanged by the cap, the
EXE never writes the line back, level 0 whole with the cap with the patch off and on) and names the files and the route.

## 1. Result

**Root cause [C + L]: at TerrainDetailLevel 0 the EXE creates about 4,300 more terrain textures than at levels 1 to 3,
and the game then needs more textures than the EXE's texture handle table holds (12,287). Every texture created after
the table is full gets handle 0, which draws as black or as whatever texture was bound before: the interface's icons,
which load last, are the ones that break.** It is the EXE's own fault (Firaxis'), present with and without the patch;
Vox Populi is not part of the mechanism, it only adds the textures that push the count over: plain Civilization V at
level 0 stays 58 handles under the limit at turn 0 (section 4). The pools are made at EXE start-up, before the main
menu and before the patch's DLL loads (section 3), so the fix the patch can make is an ini value, not a memory write
(section 5).

- **The table [C].** The EXE gives every texture it creates a handle from one table (this = `0x413E2C0`, allocator
  `0x8C5CB0`, used by every texture-create path, `0x8C6450`..`0x8C79D0`, among them the render-target create `0x8C6650`).
  A handle comes from the free list when it holds one, else the next never-used number (`[table + 0x40]`); the allocator
  refuses once that number would reach `0x3000`, and **returns 0 without any message or log line**. So at most 12,287
  handles (0..`0x2FFE`) exist at once [C]; live, every number below the next one had a nonzero reference count, handle 0
  included [L], so a failed create shares handle 0's texture [I: which texture that is was not read]. Each handle has a
  reference count at `table + 0x44 + 4 x handle`; the free list's count is at `table + 0x328B8` [C].
- **The pools [C].** The terrain quality switch `0x453F80` (called once at start-up from the settings reader after
  `GraphicsSettingsDX11.ini` is read) sets the terrain's near-cache pool sizes from TerrainDetailLevel (`[0xD90F74]`).
  The ini keys `Terrain64Chunks`, `Terrain128Chunks`, `Terrain256Chunks`, `Terrain512Chunks` (`[0xD90F48]`, `[0xD90F44]`,
  `[0xD90F40]`, `[0xD90F3C]`; the shipped ini has 4096 / 512 / 256 / 64) are the counts of RGBA8 render-target textures
  of 64, 128, 256 and 512 px that the TerrainSystem creates once per game (filled by `0x63BCB0` at TerrainSystem create
  `0x5BCEF0`; `research/05-graphics-composition/terrain-bake-passes.md` 3.x). In array mode (the GPU path of every DX11
  card, `[0xD90F4C]` = 1) the switch sets:

  | TerrainDetailLevel | 64 px | 128 px | 256 px | 512 px | array pool slots | min / max size class |
  |---|---|---|---|---|---|---|
  | 3 (High, the default) | **16** (capped) | 0 | 256 | 64 | 6,144 | 256 / 512 |
  | 2 | **16** (capped) | 0 | 256 | 64 | 4,096 | 256 / 512 |
  | 1 (Low) | **16** (capped) | ini (512) | 256 | 0 | 4,096 | 64 / 256 |
  | 0 (Minimum) | **ini (4,096), not capped** | ini (512) | 0 | 0 | 4,096 | 64 / 128 |

  Levels 1 to 3 end in the branch that caps `Terrain64Chunks` at 16; level 0 jumps past it to the branch meant for the
  non-array path (shader model below 8, where 2,048 small textures are the design) and keeps the ini's 4,096. Level 0
  therefore creates 4,096 + 512 = 4,608 pool textures where level 1 creates 784 and level 3 creates 336 [C; L by the
  globals read live, section 3].
- **Live [L, section 3]**: the table at load + 8 s on the same VP 5.4.8 Tiny save: level 3 10,484 handles, level 1 8,871,
  **level 0 12,287 of 12,287 (full)**, level 0 with `Terrain64Chunks = 16` 8,615. The level-0 picture has black flags,
  resource icons, top-bar icons, the city banner's parts and unit portraits; the capped one is whole. At the main menu
  (no game): level 3 8,978, level 0 11,202, level 0 capped 7,122.
- **Build 26577625 [C]**: the allocator, the render-target create and the quality switch are byte-equal outside
  relocations in the current Steam build, and their references name the same table and globals
  (`server/evidence/0871/build_check.py`, PASS, 2026-11-30). 0860's live runs were on 26577625 (c5h-55-*), 0871's on
  4390913: same behaviour.

## 2. How it was read

- Ghidra 12.1.4 headless, read only, on a copy of the analysed 4390913 project (runbook "A headless Ghidra read"),
  items `d:453F80`, `r:D90F74`, `d:5D84DC` (the settings reader), `d:6CCA90` (the pool release, which names the five pool
  arrays and their counts at TS+0x629F4..+0x62A04), `d:63BCB0`, `d:5BCEF0`, `d:8C6650`, `d:8C5CB0`, `d:5E8DF0` (the
  handle release: count down, back on the free list at zero). Output in `C:/c5-64bit-work/0871/out/` (scratch, never
  committed).
- The cross-build check: `python -I server/evidence/0871/build_check.py --old <4390913 EXE> --new <26577625 golden EXE>`
  (about 20 s; `F:/c5-64bit-work/golden/civ5-steam-build26577625-ws/CivilizationV_DX11.exe` against c5h-a's EXE).
- The live read: `python -I server/evidence/0871/handles.py --pid <game pid> [--json OUT]` (build 4390913 only; it checks
  the allocator's limit constant before reading; `ReadProcessMemory` only, the EXE is relocated, so it takes the module
  base as `shell/evidence/0655/farm_pending.py` does). Driver: `server/evidence/0871/drv_0871.sh` (phases in its
  header; runbook 3.5 "The EXE's texture handle table").
- Not traced: which code copies the four `TerrainNNChunks` globals into the TerrainSystem's counts (TS+0x629F4..; no
  direct or block reference was found besides the settings reader and the switch); the main-menu counts (section 3)
  settle the timing that mattered.

## 3. Live runs [L, 2026-11-30]

Instance c5h-a (build 4390913, mods548: VP 5.4.8 in MODS, cp + vp + eui), claimed by impl-0871; DLL the current 32-bit
pin `i0ship-e96457fd-ia` (3eaa3290...; the instance's 3c2f47da put back by hash after); no proxy, no server, no
composite (stock). `GraphicsSettingsDX11.ini` backed up (SHA-256 f1d9cf01...) and put back by hash; every arm is the
backup with only its keys changed. Saves: copies `C5H-0871-TINY_0008` (of `C5H-0167-TINY_0008`, Tiny turn 9) and
`C5H-0871-HUGE-T418` (of `9036-HUGE-T418`), removed by hash after. 2554 x 1411 windowed, RTX 4080. Table read 8-10 s
after the load screen was closed. Pictures DIAGNOSTIC (stock, D112), in Visual Checks under 0871.

| Arm | ini keys | handles used (of 12,287) | interface | Visual Checks |
|---|---|---|---|---|
| base | TerrainDetailLevel 3 (the instance's) | 10,484 | whole | vc-20261130-113703-workstation-3ac1 |
| tdet0 | TerrainDetailLevel 0 | **12,287: full** | **broken**: black unit flags, resource and improvement icons, top-bar advisor buttons, city banner parts, unit portraits; 0860's picture | vc-20261130-114002-workstation-0c2f |
| tdet0c16 | TerrainDetailLevel 0, Terrain64Chunks 16 | 8,615 | **whole**; terrain coarse as at level 0 | vc-20261130-114306-workstation-f5ed |
| tdet1 | TerrainDetailLevel 1 | 8,871 | (not pictured; 0860: clean) | - |
| huge-base | TerrainDetailLevel 3, huge save at turn 418 | 10,838 (1 free for reuse) | whole | vc-20261130-115106-workstation-8b8a |

Read with the pool globals: level 0 has 64 px 4,096 and 128 px 512 (as the table above); with the cap 16. At level 0 the
game asked for at least 8,615 - 16 + 4,096 = 12,695 handles, about 400 more than exist.

**When the pools are made [L]: at EXE start-up, before the main menu.** The same instance launched to the main menu only
(no prepare, no game; stopped there): level 3 8,978 handles, level 0 **11,202**, level 0 with `Terrain64Chunks = 16`
**7,122** (= 11,202 - 4,080, exactly the 64 px pool's difference). So the TerrainSystem's pool textures exist before
any mod is activated, i.e. before the patch's proxy DLL is loaded in the mods form; a game adds about 1,500 handles on
top (Tiny turn 9: level 3 +1,506, level 0 capped +1,493).

**Headroom at the default level [L]**: 1,803 handles left on the Tiny save, 1,449 on the huge turn-418 save (read at the
load, before any screen was opened). Whether a long Vox Populi game at TerrainDetailLevel 3 ever needs that many more
textures (late-era models, every screen opened) was not measured: open.

## 4. Plain Civilization V (no Vox Populi) [L, 2026-11-30]

c5h-a with no mods (the base game's own DLL, `install/Assets/DLC/Expansion2`; the front end prepared for a new game
without mods: Continents, Tiny, 3 AIs, Prince; the Maya), `TerrainDetailLevel = 0`, same ini backup. No Lua channel in
that DLL, so the game was driven by clicks and keys only (Begin Your Journey, B to found the capital, F6, F5, F1) and
ended by the game's own menu (Exit to Windows, Yes): no terminate. Its initial autosave was removed after.

| Moment | handles used (of 12,287) | interface |
|---|---|---|
| load screen | 12,127 | - |
| in game, turn 0 | 12,131 | whole (vc-20261130-115517-workstation-0485) |
| capital founded, city screen | 12,188 | whole |
| tech tree open | 12,220 | whole (vc-20261130-115613-workstation-974a) |
| policies, Civilopedia (civilisations page) | 12,229 high-water, 12,223 live | whole |

**Plain Civilization V does not break at turn 0, but sits 58 handles below the limit** after a few screens: the same
fault follows as soon as the game needs about 60 more textures [I: a longer game loads more unit, building and era
textures; not played]. Vox Populi's interface and art add enough textures that it breaks from the first frame. So the
fault is Firaxis' (the uncapped pool at level 0 and a fixed table that fails silently); Vox Populi only makes it
certain.

## 5. What the patch can do (a proposal to the MC; no fix made)

The stock picture without the fault needs the 64 px pool capped at level 0 as the EXE caps it at levels 1 to 3, before
the EXE creates its pools. With the patch the EXE's terrain is not drawn (the server draws it), so the pool's size has
no visible effect there; without the patch (stock, or `GuardsWhenOff`, D225) a cap of 16 at level 0 means fewer small
tiles drawn from RGBA8 near caches instead of their BC1 caches [I: not compared by picture; tdet0c16 looks like level 0].

| Route | What | Approved means? | Works? | Cost |
|---|---|---|---|---|
| **A (recommended)** | `Terrain64Chunks = 16` in the player's `GraphicsSettingsDX11.ini`: the installer sets it (keeping the player's old value for its removal) and the proxy, at each start, sets it again when the line differs (the EXE reads it at its next start; a missing ini is created by the game at its first start, so the first start after an install may still have the fault) | yes: a data file, no EXE byte | **[L]: tdet0c16 is whole, 8,615 handles** | about 3-5 h: installer state + removal, a proxy ini step, tests (an ini edit is a change to a player's settings file: the MC's or the owner's call) |
| B | A data write to `[0xD90F48]` (and the 26577625 twin) from the proxy | yes (`.data`) | **no in the mods form [L]**: the pools exist at the main menu, before the proxy loads; only a start-up hook that runs before the settings reader could do it, and the product has none | - |
| C | Release the surplus 64 px pool textures after start-up (count down the pool, hand its handles back with the EXE's own release `0x5E8DF0`) | calls into EXE internals plus data writes: beyond D228's base means; Architect | not tried; risky while the EXE's terrain system still bakes into the pool [I] | high |
| D | Tell players: Terrain Detail Low (1) or higher (the options menu's Minimum is the only setting that breaks) | nothing to build | yes | a line in the release notes or the installer |

Recommendation: A, with D in the notes until A ships. A's cap is the EXE's own value for levels 1-3, so levels 1-3 are
unchanged (the EXE caps them at 16 anyway) and only Minimum changes. Not covered by any route: the default level's small
headroom (section 3), which a separate measurement on a long late game would settle.

## 6. Route A before building: the files, the route and the live checks (ticket 0984 step 1, 2026-11-30)

impl-0984 (account A, branch `task-0984-terrain-detail-0-cap`). Step 1 of 0984 names the files and the route for the MC;
no product code is changed. Drivers: `server/evidence/0984/` (`drv_0984.sh` phases; `menu_series.sh`, `commit_series.sh`,
`pair_series.sh`); work folder `C:/c5-64bit-work/0984/run` (not committed). Pictures DIAGNOSTIC, in Visual Checks under 0984.

### 6.1 Where the patch writes the player's graphics ini today: nowhere [C, 2026-11-30, `git grep` at main f527397ba]

No product code writes `GraphicsSettingsDX11.ini`. It is copied whole into the error report and the on-demand report
(`proxy/src/proxy_report.cpp` about line 666; `proxy/helper/vp64helper.cpp` `report` verb, about line 1927), read by the
server for the fog level (`server/src/render/srv_render_host.cpp` `render_fow_level`, about line 973) and by the composite
for OverlayLevel and MSAA (`shell/composite/overlay_tap.cpp`, `shell_composite.cpp`). The installer (`tools/installer/*.iss`)
does not name it. The player-file edits the patch does make all go through `vp64helper.exe` (the proxy never writes
`config.ini` itself, D125): `on` / `off` / `status` with a side file per file (`proxy/helper/proxy_cfgini.{h,cpp}`:
config.ini's D33 keys with `vp64-config-side.ini`, VP64Options.ini's ServerRenderer with `vp64-options-side.ini`), unit
tests in `proxy/tools/rt_tests/cfgini_unit.cpp` and `proxy/tools/test_cfgini.py`, the helper's end-to-end tests in
`proxy/tools/test_vp64helper.py`. The installer runs the helper (`install.iss` `P64RunHelper`, `on` at step 6 of
`P64Install`, `off` in `P64HelperOff` before a removal, skipped when no side file exists) and records the files the helper
may change as `saved` entries for a rollback (`P64Install` step 4).

### 6.2 Live checks [L, 2026-11-30]

**(a) Levels 1-3 are unchanged by the cap [L].** c5h-a (build 4390913, VP 5.4.8 mods form, the 32-bit pin
`i0ship-e96457fd-ia` 3eaa3290 in for the runs, the instance's 3c2f47da put back by hash), stock, launched to the main menu
only (no game), the texture handle table read with `server/evidence/0871/handles.py` once its count held still for 20 s
(`menu_series.sh`). `GraphicsSettingsDX11.ini` backup SHA-256 f1d9cf01..., each arm the backup with its keys changed, put
back by hash.

| TerrainDetailLevel | handles used, ini's 4,096 | handles used, `Terrain64Chunks = 16` | EXE's Terrain64Chunks global |
|---|---|---|---|
| 1 | 7,378 | 7,378 | 16 / 16 |
| 2 | 6,930 | 6,930 | 16 / 16 |
| 3 | 8,978 | 8,978 | 16 / 16 |
| 0 (0871, section 3) | 11,202 | 7,122 | 4,096 / 16 |

("handles used" = the next never-used handle number; 0871's menu numbers are the same reading.) So the cap changes the
EXE's state only at level 0, as section 1's table says [C + L].

**(b) The EXE does not write the line on a plain start and stop [L]:** after each of the six menu arms the ini's SHA-256 was the
one the arm set, and its time stamp was the arm's own write (`inistate.txt`).

### 6.3 The options menu's Accept keeps the line [L, 2026-11-30]

c5h-a as in 6.2, one load each of a copy of `C5H-0167-TINY_0008` (Tiny, turn 9, AI autoplay set to 0 first), then what the
options menu does when a player picks Terrain Detail Minimum and presses Accept (`Assets/UI/Options/OptionsMenu.lua`:
`SyncGraphicsOptionsCache`, `SetTerrainDetailLevel_Cached`, `CommitGraphicsOptions`), sent through the Lua channel
(`server/evidence/0984/commit_tdet.lua`, InGame state; it answered "terrain detail before 3, set 0, after commit 0"):

| Arm | ini before | right after the commit | after the safe stop |
|---|---|---|---|
| c-4096 | TerrainDetailLevel 3, Terrain64Chunks 4096 | **only `TerrainDetailLevel = 0` changed** (diff: one line), Terrain64Chunks 4096 | the same bytes (SHA-256 017506df...) |
| c-100 | TerrainDetailLevel 3, Terrain64Chunks 100 | TerrainDetailLevel 0, **Terrain64Chunks 100 kept** | the same bytes (e8767674...) |

So the commit writes the file at once and leaves the `Terrain64Chunks` line as it was: it writes neither the EXE's capped
global (16 at level 3, 6.2 a) nor a default; and the game's exit writes nothing. With 6.2 (b) this means **a cap of 16
stays in the file across starts, exits and the player's graphics changes** [L]. Two ways it can still be lost [I]: the
player deletes the ini (a common piece of advice) and the game makes a new one with the default 4096, or the player edits
the line by hand. A fresh ini's default value was not checked here; the instances' and 0871's files hold 4096.

**Consequence for 6.5 item 5 (the proxy at each start):** not needed for the EXE's own writes. A per-start step in the proxy
(read the line; when above 16 with no side file, start `vp64helper terrain-cap on` through `ProxySession::StartHelper`,
effective from the next start because the pools exist before the proxy loads, section 3) would only cover a deleted or
hand-edited ini. Proposal: leave it out of step 2 and name the case in the player notes; the MC may ask for it (about 1 h
more with its test).

### 6.4 The live pair: level 0 with the cap, patch off and on [L, 2026-11-30]

c5h-55-c (EXE build 26577625, VP 5.5 mods form), MC-B's GO #24407, one load each of a copy of `REL55-TINY_0008` (Tiny,
Polynesia, turn 8), 2554 x 1411 windowed, picture about 12 s after the load screen closed (`pair_series.sh`). The ini
backup f1d9cf01... put back by hash after; config.ini equal to its backup 3f8363be... after the installer's removal.

| Arm | Patch | ini | Interface | Visual Checks |
|---|---|---|---|---|
| off-c16 | off: VP 5.5's -ia DLL (63e997c1), stock | TerrainDetailLevel 0, Terrain64Chunks 16 | **whole** (top bar, unit flags, resource icons, city banner, unit portrait); terrain coarse as level 0 | vc-20261130-132432-workstation-62e7 (pass) |
| off-uncapped (control) | off, the same | TerrainDetailLevel 0, Terrain64Chunks 4096 | **broken**: every top-bar advisor button shows the same icon, no unit flags, no city banner back, blank research and unit-panel icons | vc-20261130-132659-workstation-c69c (fail) |
| on-c16 | on: the 0.1b5h3 release installer (2254f531...) laid by `run_installer.py`, removed after (exit 0) | TerrainDetailLevel 0, Terrain64Chunks 16 | **whole**; the server's world at full detail (server.log: attached, render up) | vc-20261130-132944-workstation-dda5 (pass) |

So on the current EXE build, with the patch off and on, the cap alone turns Minimum from broken to whole [L]. The 0.1b5h3
installer and its removal do not touch `GraphicsSettingsDX11.ini` (the removal's tree diff outside the run outputs named
only the ini as the arm had set it) [L]. Not checked here: levels 1-3 by picture (6.2 a shows the EXE's state is the same
with and without the cap, so the pictures cannot differ by it [I]); the handle count on 26577625 (handles.py reads build
4390913 only).

### 6.5 The route proposed to the MC (step 2 waits for the MC's word)

The line sits in `[GraphicsDetailSettings]` under the comment `; Terrain Page in Rate`, as `Terrain64Chunks = 4096` in
the shipped and the instances' files (CRLF) [C, the instances' files].

1. **The helper does the edit, as it does for config.ini** (one tested code path for every player-file edit; the proxy
   never writes a player's settings file itself, D125's rule carried over). A new verb `vp64helper terrain-cap
   on|off|status [--graphics <GraphicsSettingsDX11.ini>] [--config <config.ini>]` (default: the file beside config.ini,
   the report verb's path rule), new functions in `proxy/helper/proxy_cfgini.{h,cpp}` (`TerrainCapOn/Off/Status`; they reuse
   its reader, line splitter and atomic write, so the builders of the helper and of `cfgini_unit` keep their source
   lists) and the verb in `proxy/helper/vp64helper.cpp`.
   - `on`: when the deciding `Terrain64Chunks` line in `[GraphicsDetailSettings]` holds a whole number above 16, record the
     player's line in a side file `vp64-graphics-side.ini` beside the ini (written first, atomically), then write
     `Terrain64Chunks = 16` in its place, every other byte kept (line ends as found). 16 or below, no line, or no file:
     nothing written, exit 0, the output line says why. Refused, nothing changed: read-only, UTF-16, NUL bytes, over
     64 KB, an unusable side file. Idempotent: a second `on` with the side file in place keeps the recorded value.
   - `off`: the side file's value back only where the line still reads 16 (a value the player or the EXE wrote since is
     kept and named); then the side file goes. No usable side file: nothing written (as `cfgini::Off`, issue 0378).
   - `status`: on (side file and 16), off (no side file), partial (anything between), nofile.
2. **The installer** (`tools/installer/install.iss`): `terrain-cap on` after the record, in every configuration, thin
   included (the fault is the stock EXE's and hits the 32-bit game with the patch off too); the ini and the side file
   recorded as `saved` entries for the rollback; a failed `terrain-cap on` is a log line and a finished-page note, not a
   failed install [I: the MC's call]. The removal runs `terrain-cap off` before the files go (a function beside
   `P64HelperOff`, skipped when the side file is absent).
3. **The off switch keeps the cap (recommended; the MC's call).** `vp64helper off` (the player's off switch, D240's
   "Remove 64bit patch") does not touch the line: the 32-bit game has the same fault (sections 1, 4), so the cap helps
   there too, in the spirit of D225's guards with the patch off. Only the installer's removal puts the player's value back.
4. **No options key** is proposed (nothing for `docs/OPTIONS.md` or the installer's schema): the cap is the EXE's own
   value at levels 1-3 and changes nothing a player can see at those levels (6.2 a).
5. **No step in the proxy at each start** (6.3: the EXE never writes the line back; only a deleted or hand-edited ini
   loses the cap). Optional, the MC's call: a per-start re-check through the helper, about 1 h more.
6. **Tests (step 2):** `cfgini_unit.cpp` cases (above 16, exactly 16, below 16, no line, two lines, no section, no file,
   LF and CRLF, read-only, UTF-16, a player's change after `on`, an unusable side file; each negative case checks the file
   bytes and the result after the failure), `test_vp64helper.py` cases for the verb (exit codes, output lines, usage exit
   2), the installer's `tools/installer/tests/test_install_removal.py`: install sets 16 and the side file, removal gives
   the player's value back, a player's later change is kept. Merge checks: every builder of `proxy_cfgini.cpp` links
   (runbook 1.2, 2.10), the installer test suite.
7. **Notes.** Release notes until it ships (route D): "Terrain Detail 'Minimum' breaks the interface's icons (black
   unit flags and resource icons, wrong top-bar icons) in the unpatched game too, because the game runs out of texture
   slots; use 'Low' or higher." Player notes when it ships: "The installer sets Terrain64Chunks = 16 in
   GraphicsSettingsDX11.ini (the value the game itself uses at Low and above), so Terrain Detail 'Minimum' no longer
   breaks the interface's icons; the removal puts your value back."
