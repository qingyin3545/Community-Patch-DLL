# The diagnostic report on demand (`vp64helper report`, ticket 0861)

*Written 2026-11-28 by impl-0861 (account B), branch `task-0861-diag-report`. Code: `proxy/helper/vp64helper.cpp`
(`CmdReport` and the functions above it). Test: `proxy/tools/test_vp64helper.py` (`report_cases`). The error report it
copies its rules from: `proxy/src/proxy_report.h` / `.cpp` (issue 3521, D119-D124), designed in
`research/07-architecture-decisions/architect-2026-11-14-failure-popup-and-report.md`; the helper's other verbs:
`release-driver.md` W3c.*

## 1. Why

The owner asked on 2026-11-28 whether there is a non-crash form of the error report, for a player whose world draws
wrong (or stutters) but does not fail. There was none: the proxy (`ProxyReport::Write`) and the server write the
report folder only on a failure of the 64-bit path, and players collected the files by hand. Upstream issue 13695
(ticket 0858) showed the cost: the one file with the cause, `shell_composite.log`, was not in the player's report.

## 2. How a player makes it [C, tested 2026-11-28]

- **Double-click** `vp64helper.exe` in the patch's folder (`MODS\(1) Community Patch`, beside the proxy DLL; in the
  modpack form the DLC folder that holds the proxy), after closing the game. Started with no argument and without a
  console (no output handle, `AttachConsole(ATTACH_PARENT_PROCESS)` fails), the helper asks in a message box "Make a
  diagnostic report ...?"; Yes makes it, opens Explorer with the zip selected and says where it is in a second box.
  With a console or an output handle (cmd, a test's pipe) no argument still prints the usage and exits 2, as before.
- **Command**: `vp64helper.exe report [--config <config.ini>] [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>] [--no-ui]`
  from the patch's folder. `--no-ui` opens nothing and prints `open: explorer /select,<zip>` (the tests; COMMON
  rule 14). Exit 0 done; 1 the folder, `report.txt` or the zip could not be written; 2 usage (`--report`, `--pid` or a
  `--no-ui-choice` with `report` are usage errors).
- **Installer**: the finished page (`tools/installer/patch64.iss` `DiagReportText`) names both ways and the folder;
  `tools/installer/README.md` "Where players find the reports". No Start-menu shortcut: the installer has none
  (`DisableProgramGroupPage=yes`, no `[Icons]`, `Uninstallable=no`), and one would need its own removal step in
  `install.iss` and the removal tests; the double-click covers the same need. `docs/INSTALL.md` (the player's page) is
  not changed by 0861 (outside its touches): a follow-up line there should name the double-click.

## 3. What it writes [C, tested 2026-11-28]

`<folder of config.ini>\VP64\reports\<yyyymmdd-hhmmss>-diagnostic[-n]\` (the error reports' root, so the removal's
`/REMOVELOGS=1` deletes both kinds and players look in one place; the `-diagnostic` suffix keeps the name apart from
an error report of the same second) and the same files in `<that folder>.zip` beside it: a stored zip (no
compression: the helper has no compression library and its imports stay kernel32, user32, gdi32, shell32), UTF-8
names (flag bit 11), CRC-32 per entry; Python's `zipfile.testzip()` reads it back clean. GitHub issues take a `.zip`,
not a folder.

| File | Source | Rule that finds it |
|---|---|---|
| `report.txt` | made here | sections `[patch]` (the helper's path, the newest run's `vpproxy.log` first line = the proxy's build id, the x64 folder), `[switch]` (what `vp64helper status` reads: config.ini off/on/partial and the keys that differ, VP64Options.ini's state and ServerRenderer, vpproxy.ini `mode`/`failed`), `[runs]` (the run root and why, the run attached, up to 10 run names newest first, the composite log's path), `[system]`, `[attachments]`, `[not attached]` (each file that could not be read, with the Windows error), `[server minidump]` (named, never copied), `[left out]` |
| `vpproxy.ini` | `--options`, else beside the helper | as the other verbs |
| `VP64Options.ini` | `--vp64-options`, else `cfgini::OptionsIniPath` (VP64_OPTIONS, else beside config.ini) | as the other verbs |
| `GraphicsSettingsDX11.ini` | beside config.ini | the EXE's own file |
| `manifest.json` | `<x64 dir>\manifest.json`; x64 dir = `x64_dir=` of vpproxy.ini resolved against the helper's folder, else `VP64` | `proxy_rt_logic.cpp` ParseSettings |
| `shell_composite.log` | `<player>\Logs\shell_composite.log`, player = the folder before the last `MODS` of `<helper dir>\shell_composite.dll`, or config.ini's folder when an `Assets\DLC` pair is on the path; else beside the helper | `proxy_shell.cpp` OutDirFor (the proxy sets VPSHELL_OUT_DIR so) |
| `shell_composite.<x>.log` | the newest `shell_composite.*.log` in the same folder, only when it was written after `shell_composite.log`: a process whose rename of the older log was refused writes `shell_composite.<pid>.log` (ticket 0385); older kept logs (`shell_composite.<stamp>.log`) are not attached | `shell_composite.cpp` PrepareDefaultLog |
| every `*.log`, `*.txt` of the newest run folder (at most 40) | `run_root=` of vpproxy.ini, else `<player>\Logs\VP64\run` by the same player rule applied to `<x64 dir>\run`, else `<x64 dir>\run`; the newest run = the last by name among names of the form `<8 digits>-<6 digits>-<pid>-<n>` (they start with the time) | `proxy_rt.cpp` MakeRunFolder, `proxy_rt_logic.cpp` UserLogsDir, IsRunFolderName |
| `vpproxy-outside-run.log` | `<player>\Logs\VP64\vpproxy.log` (a boot without a run folder: mode=off) | `proxy_rt.cpp` OpenLog |
| `vpproxy-log-key.log` | `log=` of vpproxy.ini | `proxy_rt.cpp` OpenLog |

A file up to 256 KB is copied whole; a larger one keeps its first 64 KB and its last 192 KB, each cut at a line
start, with one line between them naming the bytes left out (the start of a log holds the build and set-up lines,
e.g. the overlay tap's description at the first load, its end the last frames and the pacing totals). The error
report keeps only a 64 KB tail of each log (`kTailBytes`). A name already taken in the folder gets `<n>-` in front.

**Privacy** (the error report's rules, D119/D122: reports go to public issues): every text, `report.txt` included,
goes through `ScrubText`, a copy of `ProxyReport::Scrub` in the same order (the profile folder in UTF-8 and ANSI, with
either separator and JSON's doubled backslashes, becomes `%USERPROFILE%`; USERNAME, COMPUTERNAME, USERDOMAIN as whole
words become `<user>` / `<computer>`; a SteamID64 becomes `<steamid>`). The helper does not link the proxy's sources
(`build_proxy.py` step 5b compiles two files), so the scrub is a copy; a change to one must go to the other (both
files name each other). Never read or copied: saves, config.ini itself (its patch keys are summed up under
`[switch]`), the run folder's `db\` and any other subfolder, `*.dmp` (named with its size only), the EXE's own logs.
The [system] lines are `SystemText`'s without the EXE-process lines (address space, the process's memory): the helper
is not the EXE.

## 4. An in-game key: not worth it now (decided 2026-11-28, from the error report's code) [C]

`ProxyReport::Write` runs inside the EXE (the proxy DLL) and its `Input` is filled by the boot and failure paths of
`proxy_rt.cpp`, `proxy_pacing.cpp`, `proxy_route_s.cpp` and others. A key in the game could call it with an
"on-demand" stage and would add what only the running EXE knows: the SHA-256 lines of the DLLs and server.exe, the
`[session]` masks, the `[exe]` build line, the `[mods]` list from the mods database, and the live process's memory and
address-space lines. Against it:

1. The problems the report is for are in the logs after the game: a wrong picture's cause is in
   `shell_composite.log` and the server's logs, a stutter's numbers in the pacing lines, and the pacing totals are
   written only at the process's end (ticket 0697). A mid-game report would miss them.
2. A key needs an input path in the EXE (the proxy's keyboard hook work, ticket 0720, is about the EXE's own hook),
   a binding that does not clash with the game's or EUI's keys, and words for the player; or an in-game button, which
   is front-end Lua outside the patch's DLL path.
3. Writing a megabyte of copies on the game's thread during a stutter adds a hitch to what the player reports.
4. The extra sections are mostly in `vpproxy.log` already (the boot lines name the pack check, the purity check and
   the build id), which the helper's report carries.

Revisit when a report case needs the live process state (memory, address space): the cheapest form is then a Lua
channel command or key that calls `ProxyReport::Write` with stage `on-demand`, proxy-side, in its own ticket.

## 5. The error report and the two files (acceptance 2 of 0861)

The error report's `shell_composite.log` tail and a whole copy of `GraphicsSettingsDX11.ini` go into
`proxy_report.cpp` (one place for every caller) by ticket 0858 (impl-0858b, branch `task-0858-fix`), on MC-B's word
of 2026-11-28 (#20450/#20453): 0861 does not touch that file. Until 0858 merges, an error report lacks both; the
diagnostic report carries both.

## 6. Tests [L, 2026-11-28, workstation]

`python -I proxy/tools/test_vp64helper.py --scratch C:/c5-64bit-work/0861/scratch3 --asan` -> `test_vp64helper:
517/517 checks passed` (under 2 min with `--asan`). 28 checks per build are the report's: two layouts,
MODS and the modpack form, under a fake `%USERPROFILE%` with fake user and computer names and a SteamID64 planted in
the logs and settings; the zip against the folder byte for byte; the files present and left out (an older run, a
folder that is not a run, an older kept composite log, the dump, a save, the run's database); a newer
`shell_composite.<pid>.log`; no name, id or profile path in any file; the head-and-tail cut; report.txt's sections; a
second report's own folder and a missing file under `[not attached]`; three usage errors. The ASan build runs every
case with no AddressSanitizer report; the build step (`build_proxy.py` step 5b) checks the imports stay kernel32,
user32, gdi32, shell32. The installer: `test_installer.py -k test_finished_page` passes (the i3 fixture build with the
new paragraph), and a scratch check of the same fixture's finished page found the new paragraph's words.
Not verified: the double-click's message boxes and the Explorer call (no window on the workstation, COMMON rule 14),
and a report on a real player install.

## 7. The HAGS line in both reports (ticket 0869, 2026-11-28)

*impl-0869 (account B), branch `task-0869-hags-line`. Code: `proxy/src/proxy_hags.h` (header only), called at the end
of `proxy_report.cpp` SystemText (the error report) and of `vp64helper.cpp` SystemLines (this report).*

**Why.** lead-0686's request of 2026-11-28 (D303): the product's ring hand-over waits on a cross-process GPU fence that
the OS GPU scheduler resolves, and Hardware-accelerated GPU scheduling (HAGS) changes that scheduler; every frame-rate
report with the 5x slowdown so far is on AMD. A report without the HAGS state cannot be read against it. Changing HAGS
is a system setting plus a restart of Windows, which agents never do (AGENTS.md section 4); reading it is harmless.

**What is read [C, the code and its tests].** `HKLM\SYSTEM\CurrentControlSet\Control\GraphicsDrivers`, value
`HwSchMode` (REG_DWORD), the value the Settings switch "Hardware-accelerated GPU scheduling" (System > Display >
Graphics) writes: absent = the OS and driver default, 1 = off, 2 = on. The key is opened with `KEY_QUERY_VALUE` only
(a standard user may read it; no administrator rights, nothing written). The meaning of 1 and 2 is Microsoft's
documented one `[I]` (not checked against a Windows source here). WOW64 does not redirect `HKLM\SYSTEM`, so the 32-bit
EXE and the 32-bit helper read the same value as a 64-bit process `[I]`.

**The line** (last line of `[system]`, after the display lines, in both reports):
```
gpu scheduling (HAGS): <state>; HKLM\SYSTEM\CurrentControlSet\Control\GraphicsDrivers, as set (in effect after a restart of Windows)
```
`<state>` is one of: `HwSchMode absent = the OS and driver default` (no value, or no key); `HwSchMode 1 = off`;
`HwSchMode 2 = on`; `HwSchMode <n> = not a value Windows documents (1 off, 2 on)`; `HwSchMode not a DWORD (type <t>,
<b> bytes)` (also a value longer than 4 bytes, ERROR_MORE_DATA); `not readable (the key's open: error <e>)`;
`not readable (HwSchMode: error <e>)`; `not readable (advapi32 not available)`.

**Reading a report against it.** The value is the setting as stored, not proof that the scheduler runs in that mode:
a change takes effect only after a restart of Windows, and a GPU or driver without HAGS support runs without it
whatever the value says. "Absent" is common: Windows writes the value only once the player moves the switch, and the
default then depends on the Windows version and the driver. If a report case needs the mode in effect, the next step
is `D3DKMTQueryAdapterInfo` with `KMTQAITYPE_WDDM_2_7_CAPS` (fields `HwSchSupported`, `HwSchEnabled`) from gdi32 by
name; not done by 0869 (outside its acceptance) `[I]`.

**Tests [L, 2026-11-28, workstation].** `proxy/tools/rt_tests/session_unit.cpp` TestHags (run by
`python -I proxy/tools/test_proxy_session.py`): a fake registry for the three values of the acceptance (absent, 1, 2),
the key, value name and access asked for (HKLM, the GraphicsDrivers key, `KEY_QUERY_VALUE` only) and the key closed;
negatives: no key, the open refused, the query refused, a string value, a value longer than a DWORD, the values 0 and 3,
no advapi32; and SystemText on the real registry has exactly one such line, last *(2026-11-28, ticket 0877: no longer last: the two overlay lines of section 8 follow it; the check now asks for them right after it)*. `proxy/tools/test_vp64helper.py`
(report cases): report.txt holds one HAGS line of a known form under `[system]`. Results (2026-11-28 14:30):
`test_proxy_session.py --only unit --asan` 15/15 (session_unit 177/177 in the clang-cl -m32 build and under MSVC
ASan, no AddressSanitizer report); `test_vp64helper.py --asan` 533/533, the helper's imports still kernel32, user32,
gdi32, shell32. The workstation's value: `HwSchMode absent = the OS and driver default` `[L]`. Evidence:
`proxy/evidence/0869/acceptance0869.txt`. Not verified: the full proxy DLL build (`build_proxy.py`), an error report
from a real failure, a machine with the value 1 or 2 (only the fake).

## 8. Overlays in both reports and in `vp64helper status` (ticket 0877, 2026-11-28)

Fork issue #14's grey world was RivaTuner Statistics Server (RTSS) hooking the game's Present
(`../05-graphics-composition/hooks-overlays-and-ceg.md` section 7). Neither report could name it: the helper's report
showed only the compositor's raw hook bytes. Now, from `shell/common/vp_overlays.h` (no path in any line):

- **The error report** (`proxy/src/proxy_report.cpp` SystemText, in the EXE) and **the server's report**
  (`server/src/remote/srv_exe_crash.cpp` SystemText): after the HAGS line, `overlays in this process (the EXE)` /
  `(server.exe): <modules or "none of the known ones">` and `overlay programs running: <programs or "none of the known
  ones">`.
- **server.log** at kRt_Boot: `overlay: in server.exe: ...` and `overlay: in the EXE (pid N): ...` (the EXE's modules
  through a module snapshot of its pid), and the LOUD line when RTSS is in either.
- **`vp64helper status`**: `status: overlay programs running: ...`, one `status: last game (shell_composite.log): <line>`
  per distinct `LOUD: overlay` line of the last game's compositor log (at most 4; the compositor writes them since 0877
  step 2, 2026-11-28: the scan's line, a lost hook, command lists with no Present; research/05
  hooks-overlays-and-ceg.md section 7), and one `status: WARNING: ...` naming RTSS with the way out. The exit
  code stays the switch's.
- **`vp64helper report`**: the programs line in `[system]`, then `overlay lines of the last game (shell_composite.log):
  <n or none>` with the lines, and the same WARNING; it is also said to the player first (after 0872's grey-world
  warning), in the message box and the console lines.

The player's message: "RivaTuner Statistics Server (RTSS) is running: with it the 64-bit patch's world stays grey.
Close RivaTuner Statistics Server (and MSI Afterburner, which starts it) before you start the game, or set RTSS's
Application detection level to None for CivilizationV_DX11.exe and server.exe." (from the compositor's line instead:
"In the last game RivaTuner Statistics Server (RTSS) or another overlay was hooked into the game ..."). The RTSS
setting is the product's per-program switch, from its documentation, not tried `[I]`.

**Tests [L, 2026-11-28, workstation].** `proxy/tools/rt_tests/session_unit.cpp` TestOverlays (through
`test_proxy_session.py --only unit`): the tables (RTSS grave in any case, the Steam overlay not), Describe and the LOUD
text, the jump decoding with the bytes of the player's report (E9 to 0x0AE56570 and 0x70ED004A), EB, FF 25 through a
reader, push/ret, an unhooked prologue; live: this process has none, a stand-in `RTSSHooks.dll` (a copy of the test
program mapped with `DONT_RESOLVE_DLL_REFERENCES`, nothing run) is found by GetModuleHandleW and by the snapshot and
gone after FreeLibrary, a pid that does not exist gives its error. `proxy/tools/test_vp64helper.py` overlay cases: no
warning on the workstation, a copy of Windows' PING.EXE named `RTSS.exe` running for a few seconds named in status
and report with one WARNING each, not named once it ended, the compositor's LOUD line shown once (repeats folded) with
its warning, the report's section and no fake user name. `server/tests/remote/test_exe_crash_report.py` and
`test_dll_fatal_report.py` (part 1, the unit): both server.log lines and both SystemText lines, the 64-bit unit reading
its 32-bit stand-in EXE's modules without an error. Results: session_unit 201/201 (and under `--asan`: 15/15, no
AddressSanitizer report), test_vp64helper 295/295 (585/585 with `--asan`), test_exe_crash_report 108/108,
test_dll_fatal_report 45/45. Evidence: `server/evidence/0877/`. Not verified: the full proxy DLL and server.exe builds
(`build_proxy.py`, `build_server.py`; the changed files compiled by the tests' own builders), real RTSS (never run on
our machines). The compositor's part: step 2 (`shell/tests/test_overlay_hooks.py` 5/5, research/05
hooks-overlays-and-ceg.md section 7).

## 9. The frame hand-over's sync in both reports (ticket 0875, 2026-11-28)

Epic 0686 F1: a CPU-sync fallback of the ring costs about +2.8 ms a frame on NVIDIA and was silent before 0875. Design and
the reason codes: research/05 [shared-texture-and-compositor.md](../05-graphics-composition/shared-texture-and-compositor.md)
section 18.
- **Error report** (`proxy_report.cpp` `SystemText`): the last `[system]` line, `frame hand-over: ...` (the ring's
  generation and sync, and for a fallback the step and its HRESULT), from the compositor's export `VPShell_RingSync`;
  `frame hand-over: no compositor in this process` when none is loaded.
- **`vp64helper report`**: after the overlay lines, `frame hand-over of the last game (shell_composite.log): <the last
  ring generation line, or "no ring generation in the log">`, the `ring_*` keys of the log's last `pacing totals:` line,
  and `CPU-sync fallback lines (LOUD: ring sync): <n or none>` with up to 3 distinct lines.
- Tests: session_unit (the no-compositor line ends `SystemText`), test_vp64helper `ring_sync_cases` (2 cases). Results:
  section 18.5 of the research/05 file.

## 10. The patch's own x64 DLL is not "another game DLL" (ticket 0903, 2026-11-29)

**Symptom** [L, MC-B #21947, 0875's smoke on main 16c74cb27, c5h-55-a, VP 5.5 mods form]: `[game DLL]` said
`game DLL also in MODS: ...\MODS\(1) Community Patch\VP64\CvGameCore_Expansion2.dll` and the report's first line was
the WARNING "Another game DLL is in your MODS folder (...)", about the patch's own 64-bit DLL. 0872's `FindGameDlls`
(installer-notes.md section 18) left out only the helper's own folder, and the x64 folder `VP64\` sits under it.

**Which layouts it hits** [C: `tools/release/pack.py` `X64_DLL_PACK`; L: the smoke's prep log, MC-B #21984]:
- The installer's layout: **no**. The pack names the x64 DLL `CvGameCore_Expansion2_x64.dll` (issue 2606,
  2026-11-17, installer-notes.md section 15), and the search matches only the exact name `CvGameCore_Expansion2.dll`.
  The real 0.1b5h2 installer laid on c5h-55-c gave `game DLL also in MODS: none` (impl-0868, #21982) [L]. The premise
  that every player's report carried the warning was an [I] and is withdrawn (MC-B #21984).
- It does hit any `VP64\` that holds the build's name `CvGameCore_Expansion2.dll`: (a) `tools/instances/provision.py
  set-proxy` without `--x64-name` (the default; the 0875 smoke's layout: "VP64\: server.exe, CvGameCore_Expansion2.dll,
  ..."), so every test instance laid that way; (b) a pack built before 2606; (c) a hand copy of a build's `bin\`.
- The installer's own Checks page (`tools/installer/patch64.iss` `OtherGameDlls`, CpDir left out) has the same shape
  and the same three cases; it is not changed by 0903 (outside its touches; reported to the MC on thread 0903).

**Fix** [C, `proxy/helper/vp64helper.cpp`]: `CheckGameDll` takes vpproxy.ini and resolves the x64 folder by the
proxy's rule (`x64_dir=`, quotes dropped, relative to the helper's folder, a leading `.\` dropped; default `VP64`: the
same `ResolveW` the report's `x64 folder:` line uses); `FindGameDlls` leaves out both folders (full paths, case-blind).
A `CvGameCore_Expansion2.dll` anywhere else under MODS (two levels) is still named and still warns. Status and report
both go through it.

**Tests** [L, workstation, 2026-11-29]: `proxy/tools/test_vp64helper.py` `gamedll_cases`, layout `mods-vp64` (the
installer's vpproxy.ini text, `x64_dir=VP64`): the pack's `_x64` name gives MODS none; the build's name in `VP64\`
gives MODS none and no WARNING in status and in report.txt; another mod's DLL beside it is named and warns, the VP64
one not; layout `mods-x64dir` (`x64_dir=".\Pack64"`): its DLL left out, and then a DLL in `VP64\` is named (negative).
`python -I perf/quietlock/quietlock.py run --who <t> --what "test_vp64helper" -- python -I proxy/tools/test_vp64helper.py
--scratch F:/c5-64bit-work/<t>/scratch --asan` -> 605/605 (clang and ASan; buildstep included). Against the source before
the fix (main 3b69ce67b) the five checks on the build's name fail and the other 299 pass (299/304, no ASan).
Not verified: the fixed helper on a real installer-laid install (that layout never matched; the next take after
0.1b5h2 carries it).

## 11. The DXGI adapters and each process's adapter in all three reports (ticket 0942, 2026-11-29)

*impl-0942 (account A), branch `task-0942-report-adapters`. Code: `shell/common/vp_adapters.h` (header only, by
relative path, like `vp_overlays.h`), called by `proxy/src/proxy_report.cpp` (`AdapterText`, the error report, in the
EXE), `proxy/helper/vp64helper.cpp` (`CmdReport`, the diagnostic report) and `server/src/remote/srv_exe_crash.cpp`
(`SystemText`, the server's report). Test: `proxy/tools/test_vp_adapters.py` with `proxy/tools/rt_tests/adapters_unit.cpp`.*

**Why.** Fork issue #14's second reporter (ticket 0940; research/05
[hooks-overlays-and-ceg.md](../05-graphics-composition/hooks-overlays-and-ceg.md) section 8): on a hybrid-graphics
laptop the EXE drew on the integrated GPU and the server on the discrete one, every shared-texture open failed
0x80070057, and the game ended with `render-fog`. The reports named the displays (`EnumDisplayDevices`, which on such a
laptop lists only the GPU the panel hangs on) but not the DXGI adapters, nor which one each process used; the
composite's `host adapter` line had been pushed out of the 64 KB log tail by the held-frame lines. 0940's report-gap
list item 1 is this ticket.

**The lines** (the last lines of `[system]` in all three reports; the error report after `SystemText`'s ring line, the
diagnostic report after the frame hand-over lines, the server's report after the overlay lines) [C, the code and its
tests]:
```
dxgi adapters: <n> (as DXGI lists them when this report was made; a LUID is new at each start of Windows)
dxgi adapter <i>: <name>; LUID <16 hex>; dedicated video memory <m> MB[ or more (the most a 32-bit process is told)]; display outputs: <\\.\DISPLAYk (display <j>, on the desktop)>, ... | none
renders on, the EXE (its composite device): dxgi adapter <i>, <name>, LUID <hex> (from shell_composite.log's "host adapter" line)
renders on, the server (its device): ... (from server.log's "using adapter" line)
rendering adapters: the EXE and the server draw on the same adapter | DIFFERENT: the EXE draws on X (LUID ..), the server on Y (LUID ..); shared textures cannot cross adapters (...) | not compared (not both known)
```
- **The list**: `CreateDXGIFactory1` (else `CreateDXGIFactory`) from dxgi.dll by name, `EnumAdapters` /
  `GetDesc` / `EnumOutputs` (DXGI 1.0 types only: the proxy's and the helper's toolchain has the SDK v6.0A `dxgi.h`,
  which has no DXGI 1.1). No device is made, no window. The output's display index `j` is the `EnumDisplayDevicesA`
  index the reports' `display <j>` lines count, so a reader sees which adapter the panel hangs on (on an Optimus
  laptop the discrete GPU has `display outputs: none`). An adapter whose `GetDesc` fails is listed as `(not readable:
  0x...)`; a factory that cannot be made gives `dxgi adapters: not readable (...)`.
- **Each process's adapter** comes from the logs every report already reads, so each report names both: the
  compositor's `host adapter '<name>' LUID <hex>` (shell_composite.cpp, at the device's adoption) and the render host's
  `using adapter '<name>' LUID <hex> (...)` (srv_render_host.cpp `PickAdapter`, again after a follow or a re-created
  device: the last line wins). The file is read whole, in 64 KB pieces (constant memory, at most 512 MB), not from the
  64 KB tail, so the held-frame lines no longer hide it. The LUID is matched against the live list; a LUID that is not
  in it (Windows started again since the game, or the adapter is gone) is named with its log name and said so.
- **Which files.** Error report (in the EXE): `ShellCompositeLog()` (0858's rule: VPSHELL_LOG, VPSHELL_OUT_DIR, the
  compositor's folder; the `.<pid>.log` of a refused rename) and `<run folder>\server.log`. Diagnostic report: the
  same `shell_composite.log` path the report attaches (`CompositeLogPath`) and the newest run folder's `server.log`.
  Server's report: VPSHELL_LOG, else `VPSHELL_OUT_DIR\shell_composite.log` (inherited from the EXE when the proxy set
  it before the server's start), else `<player>\Logs\shell_composite.log` (`PlayerDir`, the proxy's `OutDirFor` rule);
  the EXE's `shell_composite.<pid>.log` is not looked for there; and its own run folder's `server.log`.
- **Privacy**: adapter names, LUIDs, memory sizes, `\\.\DISPLAYn` names. No vendor or device id (the unit test plants
  both in the fake and checks neither reaches a line), no serial, no path. The helper's lines go through `ScrubText`
  like every other line.
- **A 32-bit process is told at most 3072 MB** of dedicated video memory [L, 2026-11-29, workstation]: the RTX 4080
  reads as 16048 MB in the x64 build of the unit test and as 3072 MB in the x86 builds (clang-cl VC9 and MSVC ASan).
  The EXE's and the helper's lines therefore say `3072 MB or more (the most a 32-bit process is told)` at the cap; only
  the server's report has the full size. Which adapter the server picks (the largest) is in its own `using adapter`
  line, not in the 32-bit lists.

**Not done here (0941's item 2, moved to 0942's log by the MC).** The server's fatal reason naming both adapters when a
tap open fails with 0x80070057 needs `srv_render_scene.cpp`, `srv_render_host.cpp` or `srv_overlay_tap.cpp`, held by
0042, 0886 and 0922 on 2026-11-29: a follow-up once they merge. The reports' `rendering adapters: DIFFERENT` line
already names both after such a failure.

**Tests [L, 2026-11-29, workstation].** `python -I perf/quietlock/quietlock.py run --who <t> --what test_vp_adapters --
python -I proxy/tools/test_vp_adapters.py --scratch <dir> --asan` -> `test_vp_adapters: 11/11 checks passed`
(about 1 min): `adapters_unit` 48/48 in each of three builds, x86 (clang-cl -m32, VC9 headers, SDK v6.0A), x64
(clang-cl -m64, VS 2022) and MSVC x86 `/fsanitize=address` (its canary caught, no AddressSanitizer report). The unit:
the LUID form; the log lines (the compositor's, the server's last after a follow, lower-case hex, CRLF, a marker
without a LUID, a LUID on the next line, empty text); the file reader (a line across a 64 KB piece, a last line
without a line end, a cap and a line after it, a missing file, no path); the list, use and verdict lines exactly, the
callers' no-file reasons (no log name then: 0858's negative check in session_unit asks that a report without a
compositor never names `shell_composite.log`); a
fake DXGI factory (four adapters: outputs with and without a display index, none, two, a `GetDesc` failing
0x8007000E, a LUID with a high part; `EnumAdapters` failing 0x887A0001; zero adapters; the factory failing
0x887A0004; every fake object released); and the real dxgi.dll once (at least one adapter, all named, LUIDs unique).
This machine: `dxgi adapter 0: NVIDIA GeForce RTX 4080; LUID 000000000000E08C; ... display outputs: \\.\DISPLAY1
(display 0, on the desktop), \\.\DISPLAY2 (display 1, ...), \\.\DISPLAY3 (display 2, ...)`, `dxgi adapter 1: Microsoft
Basic Render Driver; LUID 0000000000010680; dedicated video memory 0 MB; display outputs: none` `[L]`.
The suites of the three callers, each through `quietlock.py run` (runbook 2.6, the 0877 set): `test_proxy_session.py --only
unit --asan` 15/15 (session_unit 202/202, under ASan too; its SystemText and Write cases now carry the adapter lines);
`test_vp64helper.py --asan` 617/617 (new: in both layouts and both builds, the live list with one line per adapter and
both processes "not known" with fake logs that have no adapter line; then a compositor line with this machine's
adapter 0 and a server.log whose last of two `using adapter` lines has a LUID not on this machine: `dxgi adapter 0`
named for the EXE, the server's "not among the adapters above", `DIFFERENT` with both); `test_exe_crash_report.py`
109/109 (new: the crash case with planted lines, both from the logs, the same adapter); `test_dll_fatal_report.py`
45/45; `test_savemods.py` 25/25 (another builder of `srv_exe_crash.cpp`). The link of server.exe, the proxy and the
helper: `server/build_server.py` on a git copy of `keep/pins-5.5-8459e414d` with `--unlocked` (runbook 1.1's older-pin
route; no keep folder at ac472986a) -> `build_proxy: OK in 46 s`, `build_server: OK in 151 s`, the helper's imports
unchanged. On that build `test_proxy_session.py --build <it>` 206/206 (139 s): the built proxy DLL's error report read the
built server.exe's real server.log, `renders on, the server (its device): dxgi adapter 0, NVIDIA GeForce RTX 4080, LUID
000000000000E08C (from server.log's "using adapter" line)`, and said `not known (no compositor in this process)` for the
loader `[L]`. Evidence: `server/evidence/0942/acceptance0942.txt`.
Not verified: a report from a real hybrid-graphics machine (none here; the laptop's EXE and server share the P3000),
an error report written by a real failure in the EXE with a compositor, and the server's report in a real crash (the
units only).

## 12. The DLL build's origin in all three reports and in the boot's pack line (ticket 0953, 2026-11-29)

*impl-0953 (account A), branch `task-0953-local-build-origin`. Decision D338 (2026-11-29, decision-log.md): every VP64
release carries its PGO `.profdata`, so collaborators may build the x64 DLL locally and lay it into an installed pack;
such a pack marks itself in `manifest.json` with an optional string `built.origin`. Code: `shell/common/vp_build_origin.h`
(header only, by relative path, like `vp_overlays.h`), `proxy/src/proxy_pack.cpp` (`ParseManifest`, `Check`),
`proxy/src/proxy_report.cpp` (`Write`), `proxy/helper/vp64helper.cpp` (`CmdReport`), `server/src/remote/srv_exe_crash.cpp`
(the report body). The player-facing rules for a local build (which hashes to rewrite): `BUILDING.md` section 4.*

**The rule [C, the code and its tests].** `built.origin` a non-empty string (after cleaning) = a local build; absent,
empty or blank = official (`tools/release/pack.py` never writes it: the packpy stage of `test_proxy_pack.py` checks a
release pack has none); present but not a string (a number, null, an array, an object) = not known. Cleaning: control
characters (below 0x20, and 0x7F) become spaces, so the origin is one line; leading and trailing spaces dropped; at most
120 bytes, cut before a UTF-8 continuation byte, then `...`. The field is optional and never fails the pack check: a
local DLL passes or fails on its hashes like any other.

**The boot's pack line** (`Check`'s `Result::why`, logged by the boot in vpproxy.log):
`pack <dir> ok: release ..., purity ... (held open read-only; built from fork <c>, tools <c>; DLL build official|local
(<origin>)|not known (built.origin is not a string); checked in <t> ms)`. A failure after the manifest parsed
(no-fallback, other-dll, file-missing, hash-mismatch, an unreadable x64 DLL or purity file) carries `; manifest: DLL build
local (<origin>)` when the manifest is not official, so a local DLL whose hash was not rewritten is named as such.
`ProxyPack::Manifest` has `origin` (cleaned) and `buildOrigin` (`VpBuildOrigin::State`). `proxy_rt.cpp` is not changed
(it logs `why` as before).

**The report line**, the first line of `[system]` in all three reports (before `windows:`):
```
DLL build: official
DLL build: local (<origin>)
DLL build: not known (manifest.json's built.origin is not a string)
DLL build: not known (manifest.json is not a JSON object)
DLL build: not known (no manifest.json in the pack folder)
DLL build: not known (manifest.json cannot be opened, error <e>)
DLL build: not known (manifest.json cannot be read or is larger than 64 KiB)
DLL build: not known (no pack folder known, so no manifest.json read)
```
Which manifest: the error report (in the EXE) the copy it attaches (the caller lists `<x64 dir>\manifest.json` among
`Input::copies`; the line follows the first copy named `manifest.json`); the diagnostic report `<x64 dir>\manifest.json`
(the same `x64_dir=` rule as its attachment); the server's report (exe-crash and dll-fatal) `manifest.json` beside
server.exe. Each reads the file at report time (any share mode, at most 64 KiB), not the boot's copy: a manifest edited
after the boot is reported as it is then. The JSON scan in the header finds `built.origin` at the top level only (a key
`origin` elsewhere is not it), first key wins (the boot's reader refuses duplicate keys), nesting bounded at 32. No path
is ever in the line; every report scrubs its whole text as before, so a user name in the origin becomes `<user>`. A known
gap `[I]`: the 120-byte cut happens before the scrub, so a profile path cut in the middle in an origin could escape the
scrub in part; collaborators are told to write `local: <who> <version>`, no path.

**Tests [L, 2026-11-29, workstation].** Each through `quietlock.py run` (runbook 2.6):
- `proxy/tools/test_proxy_pack.py --only unit --asan` -> 8/8 (pack_unit 128/128 in clang-cl x86 and under MSVC ASan; new
  `TestOrigin`: parse official / local / blank / a number / control characters / the 120-byte cut at a character; the boot
  line official, local, not a string (pack still ok); a local DLL with its hash not rewritten -> hash-mismatch naming the
  origin; a release pack's failure line naming none; the header's rule on 13 texts (escapes and a surrogate pair, an origin
  outside `built`, five malformed forms), the nesting bound, the two exact lines, and `FileLine` on files: local, read
  while held without write sharing, official, not a string, not JSON, over 64 KiB, missing, no path, open refused
  (error 32)). `--only packpy` -> 22/22 (new: a release pack has no `built.origin`).
- `proxy/tools/test_proxy_session.py --only unit --asan` -> 15/15 (session_unit 206/206, ASan too): the error report's
  `[system]` starts with `DLL build: official` for the test's manifest; a local manifest whose origin holds the seeded
  user name and a `\n` -> `DLL build: local (local: <user> 0.1b6 second)`; a listed manifest that is missing; no
  manifest among the copies.
- `proxy/tools/test_vp64helper.py --asan` -> 625/625: in both layouts the first report says official; the second (mods)
  a local origin with the fake user name scrubbed, (dlc) `built.origin: 7` -> not known.
- `server/tests/remote/test_exe_crash_report.py --asan` -> 194/194: the crash case (no manifest beside the unit's exe)
  -> `no manifest.json in the pack folder`; the second crash with a local manifest -> `DLL build: local (local: <user>
  0.1b6)`. The other builders of `srv_exe_crash.cpp`: `test_dll_fatal_report.py` 45/45, `test_savemods.py` 25/25.
Not verified: the full proxy DLL, helper and server.exe links (`build_proxy.py`, `build_server.py`; the changed files were
compiled by the tests' own builders), a real local build laid into an installed pack, and the boot line in a live game.
