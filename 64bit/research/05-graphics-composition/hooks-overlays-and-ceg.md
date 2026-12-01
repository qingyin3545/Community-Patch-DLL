# Hooks, overlays and CEG

What can and cannot be hooked or patched in the shell, learned the hard way on 2026-11-09 (four crashes during the
live Gate 3 run) and from PR #13379's EXE-interop notes.

## 1. The Steam overlay recursion crash

**Symptom:** 3 crashes (stack overflow; dumps in `%LOCALAPPDATA%\CrashDumps`) when the game changed resolution with
the compositor's hooks active. (The fourth crash on the way to the working resolution change was the Lua-channel
deadlock in section 4.)

**Mechanism (GATES.md):**
1. A resolution change makes the game create a **new swap chain** (and window).
2. `gameoverlayrenderer.dll` (Steam overlay) re-hooks `Present` on the new chain and records whatever function it
   finds in the vtable slot as "the original". That function was **our** hook.
3. Our hook chains to whoever re-pointed the slot (by design: "if somebody else re-points a slot the hook chains to
   the new target").
4. From then on: dxgi -> overlay -> our hook -> dxgi -> overlay -> ... recursed **122-178 deep** until the stack
   overflowed.

**Control run:** with the compositor's hooks off, the same resolution change survived. So the overlay alone is fine;
the interaction is the bug.

**Fix (applied live, commits e1934c319 / b9ffe3d99):**
- Hook `IDXGIFactory::CreateSwapChain` / `CreateSwapChainForHwnd`, and **step our swap-chain slots aside while the
  game creates a swap chain**, so the overlay records dxgi's own function as its original.
- Never chain to a foreign module that rewrites our slot.
- Step aside during the original `Present`.

With that, the resolution-change round trip (2560x1440 -> 1920x1080 -> back) passed.

(Superseded 2026-11-10 by issue 3006: the DLL now uses MinHook inline hooks and writes no vtable slot, so the
step-aside is gone; see section 2 for why the recursion cannot recur. Not yet verified live with the overlay.)

Note: the stand-in work had listed "coexistence with the Steam overlay or RenderDoc" as untested; the nofocus
README notes the overlay is "only injected into Steam-launched games".

## 2. The general rule for a product (GATES condition 2)

"Vtable patching fights inline hookers (Steam overlay; likely also RTSS, Discord, capture tools)." The
CreateSwapChain step-aside fixed the one case seen. *(2026-11-28, ticket 0877: RTSS confirmed by a player to break the inline hooks too: the world stays grey; section 7.)* For a product:

- use **inline hooks** (MinHook v1.3.4 source is at `%USERPROFILE%\tools\minhook-v1.3.4`, commit
  c3fcafdc10146beb5919319d0683e44e3c30d537; not built yet), **or**
- put the composite into the **EXE's own render path via the DLL** instead of D3D hooks.

REVIEW.md section 4 lists this as a structural limit that is "Known work, not a research question".

Inline hooks here mean hooks in system modules (d3d11/dxgi/user32), as the focus guard already does in user32;
they are not a licence to patch the EXE (next section).

**Done on the stand-in (2026-11-10/11, issue 3006; not yet verified live):** `shell_composite.dll` no longer writes any
vtable. MinHook v1.3.4 (source copied to `shell/third_party/minhook/`, commit c3fcafdc1, BSD-2-Clause, licence and
NOTICE kept) is built from source by `shell\build.cmd` (x86 static, `hde32` only) and linked into the DLL. What
was learned [L stand-in, RTX 4080, Windows 11 26100, d3d11.dll 10.0.26100, 2026-11-10 23:45-00:00]:

- **Targets come from the vtables of real objects** (`shell/composite/vtable_index.c` gives the slots; the vtables are
  only read). Discovery: a dummy device + blit and flip swap chains + `CreateDXGIFactory` factory + a deferred context
  at load; then at adoption the host's own device, immediate context and a deferred context created on the host's
  device; then every context the host creates (CreateDeferredContext hook). 18 distinct targets on the stand-in.
- **Immediate and deferred contexts have different implementation functions** for `OMSetRenderTargets`,
  `ClearRenderTargetView`, `ClearDepthStencilView` and `ExecuteCommandList`; `FinishCommandList` is one function.
  **The device's feature level changes them too:** a feature-level-10.0 device uses other `OMSetRenderTargets` and
  `ExecuteCommandList` implementations than an 11.x device (probe, `d3d11.dll+0x1B2AB0` vs `+0x1946F0`). So the DLL
  hooks each distinct target once, up to 4 per method, each with its own trampoline. `CreateDeferredContext1` and
  `CreateDeferredContext2` are one function; all four CreateDeferredContext variants share a signature and one hook.
  A `D3D11_CREATE_DEVICE_SINGLETHREADED` device cannot create deferred contexts (the probe crashed on the null
  context), irrelevant for the game, which records on deferred contexts.
- **Device and swap-chain vtables live in the modules** (`d3d11.dll`, `dxgi.dll`); only the context vtable is
  per-object heap memory. Without our patches the immediate context's `ClearRenderTargetView` slot did not change
  across 6 Presents and ExecuteCommandLists (probe): the old "runtime rewrites the slot every Present" was the runtime
  restoring its own value over a patched slot. With inline hooks this is moot: the slot keeps pointing at d3d11's
  function, whose prologue jumps to our detour.
- **Inline hooks also see the runtime's own internal calls**: `ExecuteCommandList(list, FALSE)` resets the immediate
  context's state by calling the `OMSetRenderTargets` implementation (one null bind per executed list in the trace).
  Our handlers ignore them (no back buffer, no deferred context), but every hook body must be cheap and re-entrant.
- **Only `d3d11.dll` and `dxgi.dll` are hooked.** A target in any other module (a wrapper such as RenderDoc's, an
  overlay that replaced the vtable entry), in our own module or in the EXE image is refused and logged (D4).
- **Enabling costs a thread freeze**: each `MH_EnableHook` suspends every other thread; ~100 ms each on this busy
  machine (a system-wide thread snapshot). The DLL queues the enables and applies them in one `MH_ApplyQueued`:
  18 targets in 156 ms at load; at adoption in the game expect one such freeze if the game's device has
  implementations the dummy did not show. *Live 2026-11-11 (3008) [L]: the game's device (FL 11.0) used the same 18 targets as the
  dummy device ("18 targets, 0 changed" at adoption in all three launches), so there was no freeze at adoption; the one
  freeze is the load-time commit, 124.8 ms for 18 hooks at DllGetGameContext (main menu).*
  *Under load (ticket 0494, 2026-11-17, stand-in, workstation beside 6 heavy jobs at about 80 % CPU) [L stand-in]:
  `MH_ApplyQueued` for the 18 load-time hooks took **9,069.6 ms** (`hooks committed (dummy device): 18 enabled in
  9069.6 ms`), and the host's frame that loaded the DLL took 8,926 ms; minutes later on the same machine 165.5 ms
  (6,547 ms on 2026-11-12, verification 9038 V1). So on a loaded machine the commit can hold the loading thread for
  seconds; in the game that is the thread at DllGetGameContext [I: not measured live under load]. Why it takes that
  long (the system-wide thread snapshot, or suspending threads that wait for a core) was not measured [I]. The stand-in
  tests that count host time from the host's start now wait for the commit line (shell/README.md, "Timing checks").*
  *Later the same day, same series, 8 to 11 heavy jobs at 74-86 % CPU [L stand-in]: load-time commits of 5,984.6,
  9,745.2 and 10,667.1 ms; and the lockstep UpdateViews hook's own enable (`lsprobe: hook ENABLED`, a second
  `MH_ApplyQueued` from the control thread) came 5.4 s after its `hook created` line, the host drawing 122 frames in
  those 5.4 s with one frame of 5,137 ms: the freeze holds every other thread of the process, so in the game a slow
  enable would freeze the game once at that moment [I: not measured live under load].*
- **Kill switches**: `hook_present`, `hook_resize`, `hook_create_swapchain`, `hook_create_deferred`, `hook_clear`,
  `hook_clear_dsv`, `hook_omset`, `hook_finish`, `hook_exec` in the ini, applied live with
  `MH_QueueDisableHook/EnableHook` + `MH_ApplyQueued`; `mode=off` disables every hook. The test
  `shell/tests/test_tagged.py::test_kill_switches_and_mode_off` reads the first 5 bytes of every target from the host
  process: with a switch off they equal the original prologue (`8B FF 55 8B EC` on every target here), with it on they
  differ, and only that switch's targets change; with mode=off all 18 are original and no stats are produced.
  Trampolines and detours are never freed (the DLL pins itself), so a thread inside a detour while its hook is
  disabled finishes normally.

**Why the Steam-overlay recursion cannot recur with inline hooks [I, not verified live: no overlay on the stand-in].**
The recursion needed our hook to find "the original" by reading the vtable slot at call time and to chain to whoever
had re-pointed it. A MinHook detour never reads a vtable: it calls its own trampoline, which holds the copied first
instructions of the d3d11/dxgi function and jumps back into its body. Cases: (a) the overlay hooks the vtable after
us: the slot still holds dxgi's function (we never changed it), the overlay records that as its original, and the call
goes overlay -> dxgi entry -> our detour -> our trampoline -> dxgi body; (b) the overlay inline-hooks the same
prologue after us: its trampoline contains our jump, so overlay -> our detour -> our trampoline -> dxgi; (c) it hooked
before us: MinHook relocates its jump into our trampoline, so us -> overlay -> dxgi. No path re-enters a hook from its
own trampoline. The step-aside of the swap-chain slots during CreateSwapChain is therefore removed. One residual
case: disabling our hook (kill switch) after another hooker patched over our prologue makes MinHook write the original
bytes back over the other hooker's jump, silently unhooking it; to be checked live with the overlay.

## 3. CEG: no code-byte patches in the EXE

*Note 2026-11-19 (ticket 0582): this section describes build 4390913. Firaxis' build 26577625 (2026-11-19) has no CEG
at all and nothing in its place (`../02-exe-internals/new-exe-build-26577625.md` B.3, static analysis): the reason below no longer applies
to that build; whether `.text`/`.rdata` writes are then used is the owner's decision (D200), and a live check is still to run.*

- PR #13379's EXE-interop notes (LoneGazebo/Community-Patch-DLL, open, by vaderkos) report that **Steam's CEG hashes
  ~80% of `.text` and two thirds of `.rdata`** in the loaded image, and that a mismatch **crashes the game later, far
  from the change**.
- Consequence (REVIEW.md section 4): "everything must be data patches, import slots and vtables". Every instrument
  built so far follows that:
  - `MemoryImports`, `EngineAllocTrace`: chained thunks in the EXE's msvcr90 import slots;
  - `EngineQueueGuard`: the EXE's `kernel32!InterlockedExchangeAdd` import slot;
  - the camera read path: swap a heap object's vtable pointer (CAMERA.md);
  - the River/Arrows stub: one heap write to a render mask (STUBS.md);
  - the focus guard: inline hooks in the process' copy of **user32**, "never the CEG-protected EXE image".
- A second reason against an inline hook at an EXE function entry (alloc-trace-README): a 5-byte jump over a
  function whose first instruction is 1 byte (`push esi` at 0x82c090) cannot be written atomically for a thread
  between the first and second instruction.
- Patched-byte checks: the instruments verify the EXE build by PE TimeDateStamp (DX11 0x546CD0A8, DX9 0x546CCB59,
  Tablet 0x546CD5F8) and byte patterns before touching any slot, and leave other builds alone.

## 4. The Lua-channel deadlock (CommitResolutionOptions)

- To drive the game's own resolution change, `OptionsManager.CommitResolutionOptions()` was first called through
  the DLL's Lua channel. **That hung the game for good**: the channel runs chunks on the game-core thread while it
  holds the engine lock; the call does `SetWindowPos`, which waits on the window's (main) thread, which was waiting
  on that same lock. Diagnosed with cdb `!cs` (`!cs -o` per the civ5-game-ui memory note). The only way out was to
  kill the game.
- Not a compositor bug. Rule: window-touching engine calls must run **on the main thread** - register a one-shot
  `Events.LocalMachineAppUpdate` handler from the channel and make the call there. That is how the successful round
  trip was done ("via OptionsManager on the main thread").
- Side effect: it persisted 1920x1080 and MSAA into `GraphicsSettingsDX11.ini`; back that file up first (it was
  restored at the end of the session).

## 5. The 2 s retarget gap (GATES condition 3)

After a resolution change the game presents on a new swap chain; the compositor only adopts it after the old
target has been silent for 2 s, so the world shows **black for two seconds**. Fix proposed: adopt the new swap chain
directly from the CreateSwapChain hook. The server side is not the bottleneck: it delivered the new size in 0.25 s.

**Implemented 2026-11-10 (issue 3006) [L stand-in; not yet verified live]:** the `CreateSwapChain` /
`CreateSwapChainForHwnd` hooks mark the new swap chain, and it becomes the target at its own first Present (decided
on the render thread, so the creating thread touches no state). `adopt_on_create=1` (default) / `0` (old rule).
`test_host --recreate-at 4` destroys its window and swap chain and creates new ones;
`test_tagged.py::test_swap_chain_adopted_at_creation` (asserts < 0.3 s resp. 1.8-3 s): with 1 the new chain was adopted
in the same millisecond as the host's recreation log line (00:01:16.531, its first Present) and the following stats show
0 missed insertions; with 0 the old rule switched 1.984 s later (2026-11-11 00:01).

**Live in the game 2026-11-11 (issue 3008, c5h-b, D33, huge save) [L]:** three windowed resolution changes
(2554x1411 -> 1914x1051 -> 130x10 (a 0x0 "back" target, see below) -> 2554x1411) through `OptionsManager` on the main
thread: each `CreateSwapChain` was followed by adoption at the new chain's first Present 35-67 ms later, the previous
server texture drawn (stretched) from 55-93 ms, the right-size server texture from 311-349 ms; one missed insertion per
change (the first frame's lists were recorded before adoption). **The 2 s black gap is gone.** The game reused its
window (same hwnd) for the new swap chain. No `ResizeBuffers` call was seen. Pitfall: this instance's
`GraphicsSettingsDX11.ini` holds windowed resolution 0x0 (= desktop size), so "restore the cached value" set 0x0 and
the game made a 130x10 swap chain; the round trip was finished with an explicit 2560x1440. `GraphicsSettingsDX11.ini`
was restored by hash afterwards.

## 6. Not tested (GATES condition 4 and compositor-README limitations)

| Case | Why not | Notes from the sources |
|---|---|---|
| Exclusive fullscreen | would take the foreground; `civ_bg launch` refuses `FullScreen != 0` | code path `SetFullscreenState -> WM_SIZE -> ResizeBuffers` uses the release/re-acquire path the resize tests passed; host supports it (`--allow-fullscreen`, F2) |
| Alt-tab with the real focus | only minimise/restore without activation was possible without stealing the owner's focus | |
| Multi-monitor moves | not run | a cloaked window stays invisible wherever it lands (nofocus README) |
| A second GPU / hybrid laptop | not run | server logs a LUID MISMATCH; start it with `--luid` = the LUID the DLL logs |
| Drawing with the game's real camera matrices | server draws a test scene | matrices readable by static analysis (CAMERA.md) |
| D3D debug layer, RenderDoc alongside | not run | do not combine RenderDoc and the helper in one session |
| `ResizeBuffers1`, `ClearView`, `OMSetRenderTargetsAndUnorderedAccessViews`, `ResolveSubresource` insertion; UAV / stream-out state restore | not implemented | still not implemented after 3006: a back-buffer bind through `OMSetRenderTargetsAndUnorderedAccessViews` is not tagged |
| Inline hooks (3006) next to the Steam overlay, RenderDoc, other hookers | stand-in only; live 2026-11-11 (3008) only next to the harness's focus guard (user32/win32u inline hooks): no conflict in three launches; the Goldberg test instances have no Steam overlay. **Steam overlay, thin client (no compositor), issue 0323 [L, 2026-11-15, laptop's own Steam install, `installer-notes.md` 10.3]:** in a game Steam itself started, the overlay is injected into the EXE (`GameOverlayRenderer.dll`) **and into `server.exe`** (`GameOverlayRenderer64.dll`; Steam's `logs\gameoverlay_renderer.txt`: "Current process: server.exe ... GameID = 8930"), and `gameoverlayui64.exe` connects to the EXE's pid. 10 turns, save, load and exit ran with both injected, no crash, no FALLBACK, no D125 report. **Shift+Tab opened and closed the overlay once at the main menu (mods active) and once in game**: the overlay was drawn, and after it closed the picture was normal; no crash, no D125 report (`installer-notes.md` 10.4; DIAGNOSTIC pictures in the laptop's Visual Checks store, issue 0323). This is the live overlay check that 0031 waits for, **for the thin client only** | RenderDoc's wrapper objects would put targets outside d3d11/dxgi: refused and logged, so expect no composite under RenderDoc. The compositor (`ServerRenderer = 1`) next to the Steam overlay is still not run |

## 7. RivaTuner Statistics Server (RTSS) leaves the world grey (fork issue #14, ticket 0877, 2026-11-28)

**What happened [C from the player's report; L by the reporter].** Fork issue #14 (0.1b5h1, VP 5.5 with EUI, NVIDIA RTX
4070 Ti SUPER, driver 32.0.16.1088, Windows 10 19045, two 2560x1440 displays at 60 Hz and 144 Hz): with the patch on,
every new game showed a plain grey world. The reporter found the cause: RTSS was running; with it closed the game draws
normally. A CivFanatics player met the same. The report's newest run (`20261128-123427-...`, 91 s) is the grey world
itself, not a menu-only run: the proxy's Update hook saw its first `ICvGame1::Update` at 65 s and 198 Updates after it,
so a game was running. In the same game:

- `shell_composite.log`: the compositor adopted the game's swap chain at its first Present (2560x1440, windowed, flip
  flags 0x2) and logged `Present #0`, then **no other Present for the rest of the game**: about 79,000
  `ExecuteCommandList` calls in 72 s on the main thread with the frame trace never closed (`frame list full`), and the
  end line `pacing totals: why=exit presents=1 world_updates=0`. So the EXE went on drawing and presenting (the player
  saw a picture), but its Presents no longer reached the compositor's detour: no insertion of the server's world, no
  camera after the first frame (`camera: status - -> INCONSISTENT` at Present #0, never again), and the server drew
  nothing (`render.log`: `terrain state=NO_CAMERA`, server-report `render: ... draws 0`). With the EXE's own world draws
  switched off by the patch, what is left is the grey of the cleared frame under the interface.
- **The hooks found someone there first [C].** The compositor's hook lines give each target's first five bytes before
  MinHook wrote its own jump. Every d3d11 target began `8B FF 55 8B EC` (or `68 ..`, unhooked), but dxgi's
  `IDXGISwapChain::Present` (`dxgi.dll+0x70950`), `Present1` (`+0x70810`) and `ResizeBuffers` (`+0x2DFA0`) already
  began with `E9` jumps, to `0x0AE56570`, `0x0AE55EF0` and `0x0AE56F00`: three functions within 0x1100 bytes of each
  other, one foreign module, hooking exactly the three calls an on-screen display needs. `IDXGIFactory::CreateSwapChain`
  (`+0x65A20`) and `CreateSwapChainForHwnd` (`+0x66280`) began with jumps to `0x70ED004A` and `0x70ED008A`: 0x40 apart at
  the start of a 64 KB allocation, the relay page of a second hook engine (which product it is: not known [I]). The
  destinations are decoded from the logged bytes (`VpOverlays::JumpDest`, checked by session_unit's case "E9 rel32
  decoded as in the report").
- **How RTSS takes the Present back [L on oldpc with real RTSS 2026-11-28: run (a2) of "The live check" below saw
  RTSS write its own five bytes back over our jump 0.9 s after the swap chain's first Present].** (Corrected 2026-11-28
  20:5x: this said "I, not reproduced: no RTSS on our machines".) MinHook over an `E9` prologue
  copies the foreign jump into our trampoline (case (c) of section 2: game -> our detour -> RTSS -> dxgi), and that
  worked for Present #0. After that first Present the game's Presents bypassed our detour, which fits RTSS rewriting
  its own jump over the prologue (re-installing its hook once it sees the swap chain present), so the chain became
  game -> RTSS -> dxgi. A vtable hook would show the same symptom; the bytes say inline. Whether RTSS also injects
  into `server.exe` (RTSSHooks64.dll) is not known [I]; the server presents nothing, so it would not change the picture.
- **The old run folders** (5 more, 11:54-12:30 player time) would hold the same `presents=1` pattern if RTSS was
  running each time; the report attaches only the newest (0861's rule), and the newest was enough here.

**Detection (ticket 0877) [C by test, 2026-11-28; the shell part is step 2, below].** Header `shell/common/vp_overlays.h`
(included by path in every part; kernel32 only, the snapshot functions by name; no path in any line):
- tables of the known hook modules (RTSSHooks.dll / RTSSHooks64.dll grave; the Steam overlay, Discord, OBS, NVIDIA,
  Epic, Special K, ReShade, Fraps, Bandicam, Nahimic named; file names from the products' public documentation, not
  each checked on a machine [I]) and programs (RTSS.exe, RTSSHooksLoader(64).exe grave; MSIAfterburner.exe named), and a
  graphics DLL (d3d11, dxgi, d3d9, d3d10*) loaded from outside the Windows system folder named as a wrapper;
- `LoadedModules` (this process, GetModuleHandleW), `LoadedModulesOf(pid)` (a module snapshot with 32-bit modules: the
  64-bit server reads the EXE's; live on the stand-in 2026-11-28 [L]), `RunningPrograms` (a process snapshot);
- `NoteText` (ticket 0895, 2026-11-29; it replaced 0877's `LoudText`): `overlay: note: RivaTuner Statistics Server (RTSS)
  is loaded in <process> (<module>); not an error by itself: the compositor keeps the game's Present and writes an alarm line
  into shell_composite.log only if RTSS takes it; if the world stays grey, close RivaTuner Statistics Server ... or set
  RTSS's Application detection level to None for CivilizationV_DX11.exe (fork issue #14)`. *(Corrected 2026-11-29, 0895:
  was `LoudText`, "LOUD: overlay: ... is hooked into <process> ...: with it the 64-bit patch's world stays grey; ... None
  for CivilizationV_DX11.exe and server.exe": keyed on the module alone it was a false alarm for players who had set the
  exclusion (0877 (b) [L]), and server.exe needs no profile.)* `Describe`'s mark for a grave entry is now `known to take
  the game's Present back, fork issue #14` (was `known to leave the patch's world grey`);
- `JumpDest` / `JumpChain` / `FirstForeignModule`: where a function's first instruction jumps (E9, EB, FF 25, push/ret,
  mov rax/jmp rax) and into which module, for the compositor's hook lines and a check that our Present jump is still
  ours.

Where it is used now: `server.log` at kRt_Boot (`overlay: in server.exe: ...`, `overlay: in the EXE (pid N): ...`, the
note line when RTSS is in either (was the LOUD line until 0895); `srv_exe_crash.cpp` NoteBoot), the server's and the proxy's error reports
(`[system]`: `overlays in this process (...)`, `overlay programs running: ...`), and `vp64helper status` / `report`
(`research/06-tooling-and-workflows/diagnostic-report.md` section 8), and the compositor (step 2 below).
(Corrected 2026-11-28 19:3x: this paragraph said "Not yet: the compositor"; step 2 added it.)

**The compositor's part (ticket 0877 step 2, 2026-11-28, `shell_composite.cpp`) [L on the stand-in, test file
`shell/tests/test_overlay_hooks.py`, 5/5; real RTSS not used].** All lines go to `shell_composite.log`; the helper's
report copies the first four distinct `LOUD: overlay` lines (diagnostic-report.md section 8).
- **Scan** (`OverlayScan`): at load (control thread, after the config lines), at each adoption (Present thread, after
  `CommitHooks("adoption")`) and at the 2 s tick when the set changed: `overlay: <at load|at adoption|now>: overlays in
  this process (the EXE): <VpOverlays::Describe>` and, with RTSS's module in, the `NoteText` line ending `(found at
  load)` / `(found at adoption)` (a LOUD `LoudText` line until 0895: see `NoteText` above).
- **Hook lines** end with `; first bytes: no jump (no other hooker)` or `; first bytes: a jump to RTSSHooks.dll+0x71C0
  (foreign module RTSSHooks.dll: another hooker was here first)` (`JumpChain` up to 4 hops, `FirstForeignModule`
  excluding the target's own module and the composite). Only appended: `test_tagged.py`'s `HOOK_LINE` regex still
  matches.
- **2 s check** (`OverlayTick`, control thread, under `g_hookLock` as MinHook's writes are): each enabled target's
  chain must reach its own detour (`kDetours[id][var]`; on x86 MinHook's E9 goes straight to it). When not: one line
  per target `LOUD: overlay: hook <name> var <v> (dxgi.dll) no longer jumps to this DLL's detour: its first bytes E9 ..
  now jump to RTSSHooks.dll+0x71C0 (foreign module RTSSHooks.dll); another program took the function back ...`, and
  `overlay: hook <name> var <v> jumps to this DLL's detour again` if the bytes come back. A disabled hook (kill switch,
  mode=off) is not checked. *Since 0895 (2026-11-29): for Present, Present1 and ResizeBuffers while the target's vtable
  copy is in place the line is plain, `overlay: hook <name> var <v> (dxgi.dll) taken back: its first bytes E9 .. now jump
  to RTSSHooks.dll+0x.. (foreign module RTSSHooks.dll); the swap chain's vtable copy still brings the EXE's calls to this
  DLL first, then to that program (ticket 0895)`; LOUD (as above, with "(no vtable copy on the target: vtable_hook=0 or
  refused)" or "(and the swap chain's vtable copy was replaced too)") only without the copy. The no-Present line also
  names the vtable route's state and the player's advice. See "The vtable route" below.*
- **Command lists with no Present**: counters `g_ovExecTotal` (every ExecuteCommandList through the hook outside the
  composite's own calls) and `g_ovPresentTotal` (Present/Present1 through the hooks, DXGI_PRESENT_TEST and other chains
  included). A 2 s window with no Present and >= 100 lists gives one `LOUD: overlay: command lists run with no Present
  through this DLL's hooks: N ExecuteCommandList calls in the last 2.0 s, P Presents seen in all; the Present hooks:
  <lost ones or "every one still jumps to this DLL's detour">; overlays in this process: ... (run k)`, and at its end
  `overlay: Presents through this DLL's hooks again after about S s without one (L command lists meanwhile; run k)`.
  Not counted: while the target window is minimized (`IsIconic`), and before the first Present and before a swap chain
  made through the hooked factory (the EXE's start-up). In the stand-in after the take-back the rate was 71,000-74,000
  lists in 2 s (`--game --vsync 0`); the reporter's log had about 1,100 a second.
- **The stand-in hooker** (`shell/tests/fake_hooker.cpp`, built by `shell/build.cmd` as `bin/fakehook/RTSSHooks.dll`
  with its own MinHook copy; test program only): `test_host.exe --fake-hooker <dll>` hooks dxgi's Present, Present1
  and ResizeBuffers right after the swap chain is made, before the composite loads; `--fake-hooker-retake S` writes its
  jump over the start again (MinHook disable then enable: what RTSS is inferred to do), `--fake-hooker-restore S` writes
  the composite's bytes back. With the retake the stand-in shows the fork #14 symptom exactly: the composite's Present
  detour no longer runs while the host goes on presenting through the other hooker [L 2026-11-28]. That makes the
  take-back mechanism in the bullet "How RTSS takes the Present back" a working explanation, still `[I]` for RTSS itself.
- **On this workstation** NVIDIA's `nvspcap.dll` (named, not grave) is loaded in every D3D11 process, test_host's
  included (2026-11-28 [L]); it leaves no jump on any hooked function. Tests compare only the grave part of the scan.

Commands: runbook 2.2 (the overlay checks).

**The live check with real RTSS (0877 step 3, D309: RTSS on oldpc only), 2026-11-28 20:2x-21:xx EST, oldpc.**
(Corrected 2026-11-28 20:5x: this paragraph said the check was blocked: the official sites answered HTTP 403 to an
automated fetch (19:59 EST) and RTSS needs elevation, so nothing was downloaded or installed by an agent. The owner then
installed RTSS on oldpc and started it themselves, about 20:17-20:18. Agents did not start, exit, install or set anything RTSS.)

- **What runs on oldpc [L, read only over SSH, 2026-11-28 20:2x].** RTSS 7.3.5.28314 (`RTSS.exe` file and product
  version) under `C:\Program Files (x86)\RivaTuner Statistics Server` (files dated 2025-09-28; `RTSSHooks.dll` 1,410,440 B,
  `RTSSHooks64.dll` 1,771,400 B; the uninstaller written 2026-11-28 20:17). Running in session 1, the owner's logged-on
  session, since 20:18:24: `RTSS.exe`, `RTSSHooksLoader64.exe` (64-bit injection) and `EncoderServer.exe`. No MSI
  Afterburner. **Autostart off**: `Profiles\Config` `[Settings] StartWithWindows=0`, and no RTSS entry in the Run keys
  (HKCU, HKLM, WOW6432Node), the Startup folders or the scheduled tasks. The installer's SHA-256 is not known to us (the
  owner's download). `Profiles\Global` as installed: `EnableOSD=1`, `EnableHooking=1`, `HookDXGI=1`, `InjectionDelay=15000`
  (15 s after a process starts), `UseDetours=0`, Direct3D 11 `Implementation=2`. The profile folder is writable only by
  administrators (Users: ReadAndExecute), so every profile change is the owner's (RTSS's own window runs elevated).
- **RTSS's offset cache names exactly the functions the reporter's log found jumped [C].** `Profiles\Config`
  `[FnOffsetCache]` (RTSS's 32-bit list, written at its start) holds `IDXGISwapChain::Present=00070950`,
  `IDXGISwapChain1::Present1=00070810`, `IDXGISwapChain::ResizeBuffers=0002DFA0`, `IDXGIFactory::CreateSwapChain=00065A20`,
  `IDXGIFactory2::CreateSwapChainForHwnd=00066280`: the same dxgi offsets as fork #14's hook lines (oldpc's SysWOW64
  `dxgi.dll` 10.0.19041.5794, Windows 10 19045 as the reporter's).
- **The jump pattern is RTSS's, byte for byte [L, C].** With RTSS running, the composite's hook lines (both runs below)
  found `E9` jumps already on dxgi's Present (`E9 BB 6E 7B 9B` -> 0x09E07810), Present1 (-> 0x09E07190) and ResizeBuffers
  (-> 0x09E081A0), and on d3d11's `ClearRenderTargetView` var 0 (-> 0x09E06790); the CreateSwapChain pair began
  `8B FF 55 8B EC` (not hooked here). Present minus Present1 = 0x680 and ResizeBuffers minus Present = 0x990, the same
  distances as the reporter's three destinations (0x0AE56570 - 0x0AE55EF0 = 0x680, 0x0AE56F00 - 0x0AE56570 = 0x990): the
  same hook code, so the reporter's foreign module is RTSS's 32-bit `RTSSHooks.dll` [C by the distances; the module name
  itself is not in an h1 log]. Differences from the report [I, settings or version]: the reporter's CreateSwapChain and
  CreateSwapChainForHwnd jumps (a relay page) and no jump on ClearRenderTargetView. The control on the same machine and
  instance 6 h earlier without RTSS (0686 job 20261128-143051-4f10, beta 5's composite): Present `8B FF 55 8B EC`,
  ResizeBuffers `68 AC 00 00 00`, ClearRenderTargetView `8B FF 55 8B EC`, 6,542 Presents through the detour.
- **(a1) fork #14 REPRODUCED with the shipped 0.1b5h1 payload [L].** Job `20261128-203448-b4cf` (`product_path.py
  --instance tb1-55 --save VP55-HUGE_0350-B --turns 2`, mods cp, vp, eui; the h1 payload by SHA-256 against its
  build-record.json through `perf/evidence/0878/mkship0878.sh` with the shipped composite: server.exe 4ad7b0d9...,
  x64 DLL 8ffaa9d1..., proxy bb72eb88..., composite 093f2f8d...; harness frame cap off, `C5_TIMING=1`, see the trap
  below; not a timing series). The game reached the map (165 s) and played both AI turns (32.8 s, 28.4 s). In
  `shell_composite.log`: our MinHook went over RTSS's jumps (chain game -> ours -> RTSS -> dxgi), the swap chain was
  adopted at its first Present (20:36:58, 1914x1051 windowed), `camera: status - -> INCONSISTENT (present 1 ...)`, and
  then **no other Present through the detour for the remaining 3 min 12 s**: every later line still says `present 1`
  (the camera's first OK read at 20:37:48 included), no periodic `pacing totals` line (they come from the Present path),
  no back-buffer dump on the shot trigger (`no back-buffer dump appeared`: the dump is made in the Present detour). The
  server drew nothing: `render.log` `terrain 1s: state=NO_FIELD drawn=0`, `host 1s: ... draws=0 published=0` to the end.
  That is the report's signature exactly (presents=1, world_updates=0, terrain NO_FIELD, draws 0). Also new:
  `EXCEPTION 0xC0000096 in OMSetRenderTargets hook - composite disabled` three times (20:38:14 thread 16840, 20:39:15
  the render thread, 20:39:52), a privileged-instruction fault inside the composite's own OMSetRenderTargets code
  (`Do_OMSet`'s `__try`: OnOMSet / OnDefOMSet / OverlayTap_OnOMSet), caught; never seen without RTSS (0 in the 14 oldpc
  logs of 0686's runs today) [L]; why RTSS causes it is not known [I: perhaps a jump into a function RTSS rewrote while it
  ran]. Picture: the harness shot is black (PrintWindow with the window parked off screen, quiet-testbed.md 19.2), so the
  grey world is shown by the logs, not by a picture; Visual Checks vc-20261128-203928-oldpc-94e8 (amended fail, flat).
  The h1 layout has no overlay lines (step 1 and 2 came after it). Restored: set-proxy --original, the backup by
  SHA-256 (15 files equal), `provision.py verify` rc 0, the save copy removed.
- **TRAP for every testbed or workstation run beside a foreign hooker: the harness's frame cap hides the composite's
  Present [L].** The first run, job `20261128-202727-a7b4` (the same layout, frame cap on, the harness default), never
  hooked Present at all: `hook IDXGISwapChain::Present: target 6CF98A20 is in focus_guard.dll, not in d3d11.dll/dxgi.dll
  - NOT hooked`, then `WARNING: hooks installed 120 s ago but no Present seen` and no adoption. Cause [L, the guard's log]:
  the focus guard's frame cap (`tools/harness/native/src/focus_guard.cpp`, issue 0157) writes its `LimitPresent` into
  dxgi's swap chain vtable slot only after `C5_FRAME_CAP_AFTER=shell_composite.dll` is loaded **and Present's entry
  byte is `E9`** (the composite's hook); RTSS's own `E9` was already there, so the guard wrote the slot at once
  (`shell_composite.dll loaded; Present implementation entry e9 after 0 ms`, 20:29:37.184), 13 ms before the composite's
  discovery read the slot and refused a target outside dxgi. So with any inline hooker on Present a capped harness
  launch shows a no-Present composite that a player never has: launch with `C5_TIMING=1` (`tb.py submit --env
  C5_TIMING=1`, or `cli.py launch --timing`) for overlay checks. Not changed here (no code in this step).
- **(a2) every detection line fires with real RTSS, and the take-back is seen live [L].** Job `20261128-204913-0ae4`,
  the same job and save with builds from main a356fb6ec (= 247b9960e + research) on the 8459e414d pins
  (`build_server.py --config release --offline`, server.exe ccf5b526..., x64 DLL 0976a1b7..., proxy 175900d7...;
  `shell/build.cmd`, composite dedb4f4e...), frame cap off. In order:
  - `server.log` at boot (0.81 s): `overlay: in server.exe: none of the known ones`, `overlay: in the EXE (pid 2220):
    RTSSHooks.dll (RivaTuner Statistics Server (RTSS); known to leave the patch's world grey)` and the `LOUD: overlay:
    ... hooked into the EXE (RTSSHooks.dll) ...` line. Whether RTSS later injects `RTSSHooks64.dll` into server.exe is
    still not known [I]: the server's scan runs once at 0.8 s, before RTSS's 15 s `InjectionDelay`.
  - `shell_composite.log` at load (20:51:20) and at adoption (20:51:39): `overlay: at load: overlays in this process
    (the EXE): RTSSHooks.dll (...)` and the LOUD line ending `(found at load)` / `(found at adoption)`.
  - The hook lines: Present `first bytes: a jump to RTSSHooks.dll+0x67810 (foreign module RTSSHooks.dll: another hooker
    was here first)`, Present1 `+0x67190`, ResizeBuffers `+0x681A0`, ClearRenderTargetView var 0 `+0x66790`.
  - **0.9 s after the adoption** (20:51:40.223, the first 2 s check after it): `LOUD: overlay: hook
    IDXGISwapChain::Present var 0 (dxgi.dll) no longer jumps to this DLL's detour: its first bytes E9 BB 6E 76 9B now jump
    to RTSSHooks.dll+0x67810`: exactly the five bytes RTSS had there before our hook. So RTSS writes its own jump back
    over ours once the game's swap chain presents, and from then the EXE's Presents go game -> RTSS -> dxgi. **The
    take-back mechanism of fork #14 is now [L]** (the bullet "How RTSS takes the Present back" above). Only Present was
    taken back: Present1 and ResizeBuffers kept our jumps (no LOUD line for them); the EXE presents with Present.
  - 20:52:32, when the map came up: `LOUD: overlay: command lists run with no Present through this DLL's hooks: 3678
    ExecuteCommandList calls in the last 2.0 s, 1 Presents seen in all; the Present hooks: IDXGISwapChain::Present var 0
    lost to RTSSHooks.dll; ...`. No "again" line followed: RTSS kept the function to the end (3 min).
  - The picture side as in (a1): `present 1` in every later line, server `terrain state=NO_FIELD drawn=0` to the end,
    one `EXCEPTION 0xC0000096 in OMSetRenderTargets hook - composite disabled` (20:52:40). 4 LOUD lines in the composite
    log, all overlay lines. Restored by SHA-256, verify rc 0. Visual Checks vc-20261128-205407-oldpc-bf97 (flat, black:
    PrintWindow off screen). The helper's report (`vp64helper report`) was not run here (product_path does not run it;
    its lines are the same scanner's, step 1's tests) [I].
- **(b) RTSS's per-program exclusion, the player's way round [L].** The steps (written for the owner, done by the owner
  in RTSS's own window; agents only read the profile folder): Add (+), choose the game's program file, Open; with the
  new profile selected set *Application detection level* to *None*. RTSS stores it as `Profiles\<program file
  name>.cfg` with `[Hooking] EnableHooking=0` (read 2026-11-28 21:10). **The profile must name `CivilizationV_DX11.exe`**:
  the first attempt made `CivilizationV.exe.cfg` (the DirectX 9 program's name, written 21:09:33), and run
  `20261128-211107-9ce5` (main builds, as (a2)) showed RTSS injecting as before: `overlay: in the EXE (pid 18452):
  RTSSHooks.dll` at the server's boot, the composite's LOUD lines at load and adoption, the jumps into RTSSHooks.dll on
  all four functions, Present taken back 0.8 s after adoption, then command lists with no Present, terrain NO_FIELD
  draws 0, and four `EXCEPTION 0xC0000096 in OMSetRenderTargets hook` lines. So a profile for `CivilizationV.exe` does
  not cover `CivilizationV_DX11.exe` [L]: RTSS matches the profile name against the end of the program's path [I, the
  file name rule]. A second trap: adding the profile leaves it at the global level (`EnableHooking=1`, read 21:30); the
  level is set for the profile selected in the list, and only then does the file say `EnableHooking=0` (21:35:27).
- **(b) with `CivilizationV_DX11.exe.cfg` at detection level None: THE WORLD DRAWS beside a running RTSS [L].** Job
  `20261128-213550-713b` (main builds as (a2), frame cap off): every hook line `first bytes: no jump` (45 lines), no
  take-back, no no-Present line, no exception; `pacing totals ... presents=2829 world_updates=2745` at the end (against
  `present 1` with RTSS hooking), server `terrain 1s: state=OK drawn=24`, the overlay tap installed; the composite's
  back-buffer dump shows the map under the interface (diagnostic picture, Visual Checks vc-20261128-214040-oldpc-8a29,
  not in git). Restored by SHA-256, verify rc 0. **But RTSS still loads `RTSSHooks.dll` into the excluded program**
  (it only does not hook), so step 1's server.log line `overlay: in the EXE (pid 13824): RTSSHooks.dll` with its LOUD
  line, and the composite's LOUD lines at load and adoption, fire although nothing is hooked: a false alarm for exactly
  the players who followed the LOUD line's advice [L]. The jump-based lines are right (no hook line names RTSS, no
  take-back line). Making the LOUD line depend on a foreign jump on Present rather than on the module is code: a new
  step for the MC (reported on desk 0136, #21626; the MC made it ticket 0895's acceptance (6), 2026-11-28 21:5x).
- **The player's steps (for the LOUD text, the patch notes and the fork #14 reply) [L on oldpc, RTSS 7.3.5]:** *(2026-11-29,
  ticket 0895: with the vtable route these steps are needed only for builds before 0895; with 0895's composite the world
  is drawn beside a running RTSS without them [L, "0895 live, RTSS running" below].)*
  1. Open RivaTuner Statistics Server's window (its icon in the notification area; with MSI Afterburner, RTSS is the
     separate program Afterburner starts).
  2. Click **Add** (the + button at the bottom left) and choose the game's program **`CivilizationV_DX11.exe`** in
     Civilization V's install folder (`...\steamapps\common\Sid Meier's Civilization V\`). Not `CivilizationV.exe`:
     that profile does not cover the DirectX 11 game, which the 64-bit patch needs.
  3. With **CivilizationV_DX11.exe** selected in the list, set **Application detection level** to **None**.
  4. Start the game as usual; RTSS can stay open for other games. (RTSS's frame counter will not show in Civilization V.)
  `server.exe` needs no profile: it presents nothing, and in these runs RTSS's module was not in it at the server's boot
  scan (0.8 s; whether it arrives after RTSS's 15 s injection delay is not known [I]). Closing RTSS (and MSI Afterburner)
  before starting the game is the other way.

**Coexistence with RTSS, proposal only (0877 step 3 (c), 2026-11-28) [I: reasoning from the bytes and the stand-in;
not tried on RTSS].**
- *Re-hook over the foreign jump when the 2 s check fires* (MinHook disable then enable). It would put us in front again,
  and our trampoline still holds RTSS's first jump, so the chain would be game -> ours -> RTSS -> dxgi and RTSS's display
  would keep working. Weak points: if RTSS re-installs its jump on its own schedule (the inferred cause of fork #14), the
  two programs take turns rewriting five live bytes that the render thread is running through, with up to 2 s of lost
  insertions (grey frames) after every RTSS rewrite, and the write races a Present in flight. A stop-gap at best.
- *A per-object vtable hook of the game's swap chain* (recommended to try first). The EXE calls Present, Present1 and
  ResizeBuffers through its swap chain object's vtable. Give that one object a private copy of its vtable (a data write
  to a heap block and to the object's vtable pointer, nothing in dxgi's or the EXE's code; outside D228's scope, which is
  about the EXE) whose three slots point at our detours, which call the original slot values. RTSS's inline jump sits in
  the function the original slot points at, so a later RTSS rewrite changes nothing on our side: chain game -> ours ->
  (RTSS's inline jump) -> dxgi. Risks: a program that also swaps the vtable pointer (RTSS is not known to), a new swap
  chain needs the same at adoption (the adoption path already sees each new chain), and Present through
  another interface pointer of the same object (QueryInterface to IDXGISwapChain1 can return a different vtable: each
  interface's pointer needs the copy).
- *Leave RTSS first and add nothing* is today's state: detection and the LOUD line, the player closes RTSS or turns off its
  detection for the two programs.
Which one works can be decided only with RTSS running (the live check above). (2026-11-28 21:0x, after runs (a1) and (a2): the take-back is RTSS rewriting its own Present jump about 1 s after
the swap chain's first Present, and it holds the function from then on; the 2 s check sees it at once. What the live
runs add to the choice [I]: RTSS restores its bytes after seeing a Present, so a re-hook may be answered by another
rewrite (how often RTSS checks is not known: a re-hook test is the way to find out); the per-object vtable copy does not
depend on those five bytes at all, so it stays the first to try. The harness's own vtable frame cap (the trap above)
shows the other side: a vtable writer that comes BEFORE the composite's discovery makes the composite refuse Present, so
the vtable copy must be the composite's own, made at adoption. Both need code: a new step for the MC.)
*(2026-11-29: the vtable copy is implemented by ticket 0895, below; the re-hook is not built, kept as the fallback only if
the vtable route fails live.)*

**The vtable route (ticket 0895, D315, 2026-11-29; `shell_composite.cpp` "ticket 0895", ini `vtable_hook=1`, the shipped
default) [L on the stand-in, Windows 11 26100's dxgi; live with RTSS: see "0895 live" below].**
- **What it does.** At each adoption (`AdoptTarget`, render thread, inside the target's first Present, after
  `CommitHooks("adoption")`), `VtInstall` gives the target's interface pointer a private copy of its vtable: a heap block
  of this DLL with the old `vt[-1]` (MSVC's object locator, so RTTI through the copy still works) and up to 160 slots
  (bounded by the readable region of the old vtable; the class's vtable is longer than IDXGISwapChain4's 41 public
  methods and dxgi may call later slots through `this`); slots 8 (Present), 13 (ResizeBuffers) and, when the object answers
  IDXGISwapChain1 with the same pointer, 22 (Present1) point at `V_Present` / `V_Resize` / `V_Present1`. Then one aligned
  store sets the object's vtable pointer to the copy. The detours call the slot's OLD value (dxgi's function entry, with
  whatever jump another hooker keeps there) through the usual bodies (`Do_Present` etc.), whose `t_inPresent` /
  `t_inResize` make the inline detour reached through that entry pass straight on. Chain: EXE -> V_Present -> (our inline
  jump or RTSS's jump at dxgi's entry) -> RTSS's detour (its OSD) -> dxgi. A rewrite of dxgi's first bytes by RTSS no
  longer removes the composite, and RTSS stays behind it. Every other interface pointer of the object with a vtable of its
  own (QueryInterface for IDXGISwapChain, ..1, ..2, ..3, ..4 returning a different pointer) gets its own copy; on the
  stand-in none did (`0 other interface pointers`). Copies are never freed and the vtable pointer is never written back.
- **No code write.** Only heap data: this DLL's block and the dxgi object's first pointer. Nothing in dxgi's, d3d11's or
  the EXE's code or `.rdata` (D228 untouched); the inline MinHook hooks stay as before (discovery, other chains, the
  device and context methods).
- **Switches.** `vtable_hook=0` (re-read live): no copy at the next adoption, and existing copies pass straight to the
  old slot value (the inline hooks alone, the composite before 0895). `hook_present=0` / `hook_resize=0` and `mode=off`
  make the copies pass straight too.
- **Lines** (`shell_composite.log`): at adoption `vtable route: the target <p>: vtable <vt> (dxgi.dll+0x20EC) copied to
  <copy> (160 slots); Present -> dxgi.dll+0xB1170 (first bytes: a jump to shell_composite.dll+0x1030), Present1 -> ...,
  ResizeBuffers -> ... now pass through this DLL first (ticket 0895)` and `vtable route: swap chain <p>: the target's
  interface pointer has this DLL's copy; N other interface pointers ...` (stand-in 2026-11-29 [L]); every 30 s while the
  count moves `vtable route: N Present, M Present1, K ResizeBuffers calls through the copies so far; P Presents through
  this DLL in all; the target's copy in place`. The 2 s check reads the target's vtable pointer (an SEH-guarded read):
  replaced by another program gives once `LOUD: overlay: the game's swap chain <p> no longer uses this DLL's vtable copy:
  its vtable pointer is now <vt> (<module>), Present -> <module+off>; another program replaced it ... (the world may stay
  grey; <advice>)`, and `overlay: the game's swap chain <p> uses this DLL's vtable copy again` if it comes back.
- **The LOUD lines now (acceptance (5), (6)).** The composite is the one LOUD source, keyed on a lost lead: the vtable copy
  replaced, a Present/Present1/ResizeBuffers take-back WITHOUT the copy (vtable_hook=0 or refused), and the run of command
  lists with no Present (unchanged rule). RTSS's module being loaded is a plain `overlay: note:` line in the composite and
  in server.log (`VpOverlays::NoteText`). The helper's player warning (`vp64helper.cpp CheckOverlays`: "RTSS is running:
  with it the 64-bit patch's world stays grey") stays as it is until the live check shows the world drawn with RTSS
  running and no profile for the game (MC #22551, 2026-11-29: 0.1b5h2's notes tell players to exclude the game); its second
  branch fires on any `LOUD: overlay` line of the last game's composite log, which now means a lost lead.
- **Stand-in evidence [L, 2026-11-29 12:00, workstation RTX 4080, test_host --game --vsync 0, `shell/tests/
  test_overlay_hooks.py` 10/10 in 101 s].** With the stand-in hooker taking Present, Present1 and ResizeBuffers back at 3 s:
  three plain "taken back" lines, no LOUD line, no run without Present; the stand-in hooker's own Present detour ran 25,801
  times by the retake and 64,735 by 9 s (so an OSD behind the composite keeps running); the composite counted 92,837
  Presents of the target to the end (`pacing totals: why=exit`). The same retake with `vtable_hook=0` gives 0877's LOUD lost
  lines and one no-Present run (the old behaviour, kept as the negative). A take-back from inside the first Present that
  reaches the hooker after the composite hooked on top (`FAKEHOOK_RETAKE_AFTER=1`, RTSS's timing) keeps the world with the
  route; a hooker that also replaces the object's vtable pointer (`FAKEHOOK_VTABLE=1`) gives the vtable LOUD line once and
  the no-Present run naming "the target's copy replaced by another program". Not covered on the stand-in [I]: a dxgi that
  checks its objects' vtable pointers (none seen on Windows 11 26100; Windows 10 19045's dxgi is the live check's).
  ASan build: the same 11 cases pass, no report.
- **0895 live, RTSS closed (the regression arm) [L, oldpc, Windows 10 19045, SysWOW64 dxgi 10.0.19041.5794, 2026-11-29
  12:30-12:45; tb1-55, VP55-HUGE_0350-B copy, 3 AI turns, product_path.py with C5_TIMING=1, branch server/proxy/x64 DLL on
  main's pins ac472986a; `server/evidence/0895/acceptance-0895.txt`].** The copy works in the EXE: `vtable route: the target
  21D6DEC8: vtable 6CF349B0 (dxgi.dll+0x49B0) copied ... (160 slots); Present -> dxgi.dll+0x70950 (first bytes: a jump to
  shell_composite.dll+0x1030)`, `0 other interface pointers`; 3,025 of the 3,026 Presents that reached the composite came
  through the copy (the first one, the adoption, through the inline detour); Present1 and ResizeBuffers 0 calls (the EXE
  uses Present only, as 0877 found). World drawn (`terrain 1s: state=OK drawn=30`, world_updates 3,380 of 3,492 presents).
  Against main's composite in the next job (same files otherwise): frame interval p50 34.9 vs 34.8 ms, p99 175 vs 168 ms,
  insertion cost (`comp_mean`, per-second median) 0.0270 vs 0.0270 ms, turn times 34.1/30.1/36.8 vs 33.8/30.3/36.4 s: no
  visible cost (one functional run each: indicative, not a quiet series). The extra call per Present is one indirect call
  and a table lookup of at most 32 entries.
- **0895 live, RTSS running (the owner's RTSS 7.3.5 started by the owner at 13:31, no profile for CivilizationV_DX11.exe;
  OSD as installed) [L, oldpc, 2026-11-29; tb2-55, VP55-HUGE_0350-B copy, product_path.py, C5_TIMING=1; frame cap off].**
  - L1 (job 20261129-133646-0349, 15 AI turns, 9.5 min on the map; composite 10c8bd71, the first version): RTSS's jumps
    on Present, Present1 and ClearRenderTargetView var 0 at load; Present taken back 0.7 s after the adoption (the plain
    `taken back` line); 11,744 of 11,745 Presents through the copy; `terrain 1s: state=OK` in every map second; 0 overlay
    LOUD. One `EXCEPTION 0xC0000096 ... at dxgi.dll+0x68DB2` (the Release race, below); that version stopped looking at
    the faulting context and from then on about a third of the frames missed the insertion (32.7 % in all): replaced.
  - L2 (job 20261129-134932-dc1d, `VPSHELL_VTABLE_HOOK=0`, 3 turns): fork #14 exactly, as before 0895 (Present taken back,
    the no-Present LOUD run naming "no copy on the target", terrain NO_FIELD drawn=0), and the 0xC0000096 twice at the
    same dxgi+0x68DB2.
  - L3 (job 20261129-135917-0252, 15 turns, composite a157d031: the route plus the Release-race fix, holding version):
    **the world is drawn beside RTSS**: 0 EXCEPTION, 11,839 of 11,840 Presents through the copy, world_updates 11,880 of
    12,143 presents, terrain OK in all 502 map seconds, missed insertions 2.13 % (the RTSS-closed arms: 2.76-2.97 %, the
    load and turn changes), every turn played, 0 overlay LOUD, restore ok. That build held a reference on each listed
    back-buffer view; the final build lists them without one (the stand-in's recreate cases), checked in L4 below.
  - L4 (job 20261129-150301-c44d, 8 turns, the FINAL build: composite d7e0096b, server 6b0539bd, proxy c61c5cb3):
    0 EXCEPTION, 7,629 of 7,630 Presents through the copy, terrain OK in all 315 map seconds, missed insertions 2.41 %,
    0 overlay LOUD, server.log's plain RTSS note, every turn played, restore ok. **With 0895 the 64-bit patch draws its
    world beside a running RTSS with no profile for the game [L]**; the exclusion of 0877 (b) is no longer needed for the
    picture (whether the helper's player warning and the patch notes change is the MC's decision).
  - Not done live: camera pans (product_path plays AI turns), a resolution change with RTSS running, RTSS with MSI
    Afterburner, other RTSS versions or settings (`InjectionDelay`, `UseDetours=1`, Direct3D 11 `Implementation` other than
    2) [I: the route does not depend on them as long as RTSS hooks dxgi's functions inline and not the object's vtable].
  - RTSS's own display behind the composite: RTSS's Present detour is reached every frame (the copy calls dxgi's entry,
    whose first bytes jump into RTSSHooks.dll after the take-back), so its OSD is drawn [I: no picture: product_path parks
    the window off screen and its PrintWindow shot is black; the composite's back-buffer dump is taken before RTSS draws].
- **Interplay with other vtable writers [I, not run]:** a program that writes dxgi's SHARED swap chain vtable slot AFTER the
  adoption (an old-style overlay) is bypassed for the adopted chain, because the object no longer uses that table; one that
  writes it BEFORE the adoption (the harness's frame cap, `focus_guard.cpp LimitPresent`, which writes the slot as soon as
  Present's entry byte is E9) is kept: the copy records the slot's value at adoption and calls it. *[L for the frame cap,
  oldpc job 20261129-124938-2ef7, RTSS closed, frame cap on: `Present -> focus_guard.dll+0x9410 (first bytes: no jump)`,
  2,530 of 2,531 Presents through the copy, the world drawn.]* The Steam overlay hooks inline (0323), so it stays behind
  the copy as RTSS does [I].

**The EXCEPTION 0xC0000096 in the OMSetRenderTargets hook (0877 (a1)/(a2)/(b first try); 0895 (7)) [L, the cause, oldpc
2026-11-29 with the owner's RTSS 7.3.5 running; C, the address by a disassembly of oldpc's SysWOW64 dxgi.dll
10.0.19041.5794].** The three (a1) lines, one (a2) and four (b first try) came only in runs with RTSS hooking. 0895's line
with the fault's address (L1 job 20261129-133646-0349 once, L2 job 20261129-134932-dc1d twice, all on deferred contexts'
binds of a back-buffer view): `EXCEPTION 0xC0000096 in OMSetRenderTargets hook (another context 24DE08D8, 1 views, dsv
0ED20C10) at 6CF98DB2 (dxgi.dll+0x68DB2) ... first view 0ED1FF50, its vtable 6BA553E8 (d3d11.dll+0x53E8)`. dxgi+0x68DB0 is
the start of a function `6A 1C / B8 C3 FD 03 10 / E8 ...` (push 1Ch; mov eax, imm32; call: a frame setup), and the only
reference to its address in the DLL is the dword at dxgi+0x49B8, i.e. slot 2 (IUnknown::Release) of the swap chain vtable
at dxgi+0x49B0 that the composite's vtable route copies (its line: `vtable 6CF349B0 (dxgi.dll+0x49B0)`). So the fault is 2
bytes into the swap chain's Release, inside the 5 bytes a hooker's `E9 rel32` covers: a thread had run `push 1Ch` when
RTSS wrote its jump over the function, and went on into the jump's displacement bytes. The thread was ours: the
deferred-context handler (`OnDefOMSet` -> `IsBackBuffer`) called `GetResource` and `Release` on every bound view, and
the back buffer's reference count is the swap chain's (its Release runs dxgi's swap chain Release) [L: the fault's
address]. Any caller of that Release races RTSS's rewrite; the handler made hundreds of such calls a second on several
threads, so the race was hit a few times a game. Why RTSS rewrites the swap chain's Release during the game is not known
[I: to see the chain go away; RTSS's 32-bit offset cache lists only Present, Present1, ResizeBuffers and the two
CreateSwapChain functions]. **Fix (code, 0895):** (1) `IsBackBuffer` holds each back-buffer view it has identified once
(one AddRef of the view, at most 8, released with everything else at a resize or retarget, `g_bbRes` cleared first so no
view is added after the release) and answers later binds of it without `GetResource`: no swap chain AddRef/Release per bind
any more (`back buffer view <p> of <bb> held (n now): its binds are known without GetResource (ticket 0895)`). (2) A fault
in the OMSetRenderTargets handlers no longer disables the composite: only 5 within 10 s do; the line names the address and
module, the context and the first view's vtable (at most 20 lines). (A first version stopped looking at the faulting
deferred context instead: live in L1 about a third of the frames then missed the insertion, `missed_ins` 5-13 of 20-30
frames a second from the fault on, against 0 before; removed.) (3) Separately, the trace window (`trace_frames=2` in the
shipped ini, so in players' games such as fork #14's; the oldpc runs had `trace_frames=0`) was closed only by Presents, so
with Present taken back it stayed open for the whole game (fork #14's log: `frame list full` trace lines to the end), with
the same GetResource/Release on every bind: it now ends after 4000 trace lines without a Present of the target, and a
fault inside a trace call ends only the trace. Stand-in [L, 2026-11-29]: `test_a_fault_in_the_omset_handler_keeps_the_composite`
(`fault_test=omset`), `test_back_buffer_views_are_held_not_looked_up` (with `--recreate-at`: views held anew for the new
chain, the old ones released), `test_the_trace_ends_when_presents_stop`. Live with the fix: see "0895 live, RTSS running".


Sources: `research/sources/shell-gates/GATES.md` (Gate 3: bugs found and fixed live, verdict conditions 2-4,
Gate 1 instrument notes), `compositor-README.md` (Composite DLL, limitations), `alloc-trace-README.md` ("Why not the
inline hook"), `nofocus-README.md` (guard design, residual case 7), `TOOLING.md` (MinHook),
`research/sources/memory-notes/civ5-game-ui-skill.md` lesson 12, `research/sources/REVIEW.md` section 4.

## 8. Hybrid graphics: the server on another adapter than the EXE leaves the world grey (fork issue #14, second reporter, ticket 0940, 2026-11-29)

**Result.** A second player on fork issue #14 ("exact same problem", no RTSS, Vox Populi only, two error reports from
back-to-back runs on 0.1b5h2) has a different cause from section 7: a laptop with hybrid graphics where the server
draws on the NVIDIA GPU and the EXE on the Intel GPU. Every texture the EXE side shares with the server fails to open
across the two adapters, the fog of war never gets its overlay pair, and 10 s after the map's first frame the server
ends the game with the patch's error popup (`render-fog`, D118). The player sees a grey world for those 10 s. The
reports and the derivation: `server/evidence/0940/findings-0940.txt`. The reports themselves stay outside git
(D323).

**What the reports show [C, read 2026-11-29 from both reports; build 0.1b5h2: proxy repo c44bba594, DLL pin
8459e414d, EXE build 26577625].**
- `report.txt`: stage `server-death`, code `render-fog`, server exit 5: "fog of war: no overlay pair yet (overlay
  ACTIVE) 10001 ms ... 999 map frame(s) presented by the EXE in the wait" (run B: 1408 frames). The EXE presented
  normally. That is not section 7's RTSS case, where Present stopped reaching the composite.
- `report.txt` [system]: `display 0 (primary): Intel(R) UHD Graphics` (1920x1080, 144 Hz), Windows 10 19045. Overlays
  in the EXE: the Steam overlay only. Known overlay programs running: none.
- `server.log`: `render: using adapter 'NVIDIA GeForce RTX 3050 Ti Laptop GPU' LUID 000000000000FC05 (largest
  dedicated video memory)`. Then every slot and generation of the overlay tap and the shadow tap is refused:
  `OpenSharedResourceByName('Local\VPShellOverlayTex.<pid>.0') failed 0x80070057; by handle ... failed 0x80070057` (64
  such lines in each 64 KB tail). There is no `the composite's adapter LUID ... differs` line, so the server never
  followed the EXE's adapter.
- Both runs fail the same way, run A at high and run B at low graphics settings.
- The EXE's own adapter is not in the attached tails (see the gaps below). That the EXE draws on the Intel GPU is
  therefore `[I]`, though a strong one: 0x80070057 on every open, by name and by handle, is the cross-adapter failure
  that shared-texture-and-compositor.md (Adapter row) describes, and the same opens succeed wherever both processes
  share one adapter. With no GPU preference set for a program, a hybrid laptop runs it on the adapter the display
  hangs on.

**Why the server did not follow the EXE [C, code at origin/main 9d60b9b8e].**
- The design (renderer-in-server-design.md, "Adapter") picks `render_luid`, else the composite's `clientLuid` from the
  version-3 header, else the most dedicated video memory. The render loop re-creates the device once for each new
  LUID when `clientLuid` differs (`srv_render_host.cpp`, `CreateDevice` and the loop's "the composite moved to another
  adapter" block).
- The composite writes `VPShellHeader::clientLuid` only in `PollServer()` (`shell_composite.cpp`). That runs only on
  the version-3 path: `Composite()` without a frame source, `AcquireOnly()` for the inlist rule, and the v3 source's
  `poll()`.
- The product runs `render_handover=ring`: `proxy_shell.cpp` writes it into server.cfg, and the reports' lockstep
  lines say `src=ring`. The ring source's `poll` (`shell/frame/ring_source.cpp`) never calls `PollServer`.
  `CamOnPresent` maps the same section but writes only the camera block.
- So in the shipped layout `clientLuid` stays 0, and the server keeps the largest-VRAM adapter whatever the EXE
  uses. The ring source compares the ring's `adapterLuid` with its own and refuses a mismatch (`ring source: server
  adapter ... is not ours ...: refused`, logged once). Nothing tells the server.
- The follow was written and tested for the version-3 handover. The ring handover dropped the only writer.

**Not covered by 0895.** Ticket 0895 keeps the composite's Present hook in front of RTSS (section 7). Here Present
works. 0895's branch does not touch `clientLuid`.

**Why the project's machines never showed it [C/I].** The workstation and oldpc have one GPU each. The laptop
(Intel HD 630 + Quadro P3000) runs the EXE on the P3000 (frame-cost-exe-side.md 7.2: 0719's live copy there read
168 MB/s, uncached memory), the adapter the server also picks. So no test ever ran the EXE on an integrated GPU
beside a discrete one. Fork #14's first report (RTX 4070 Ti SUPER, the RTSS case) had the server and the composite on
the same LUID 0000000000011050 `[C]`. That machine lists the same card twice (adapters 0 and 2, LUIDs 11050 and
18E85) beside an AMD integrated GPU. The largest-VRAM rule took the first by order, which happened to be the EXE's: a
tie that could fall the other way `[I]`.

**Fix candidates (not built in 0940; `shell_composite.cpp` is ticket 0895's file until it merges).** *(2026-11-29:
candidate 1 is built by ticket 0941; see "Fix candidate 1 built" at the end of this section. Candidates 2 and 3 are
ticket 0942.)*
1. **The composite publishes its adapter on the ring path too** (small): write `g_hdr->clientLuid = g_clientLuid`
   (and `clientPid`) where the ring path already maps the section, for example in `CamOnPresent` after
   `EnsureSection`, or once at adoption. The server's existing follow then re-creates its device and scene on the
   EXE's adapter once, a few seconds after the server starts and long before a map loads. Test: a stand-in or unit
   case where the composite's LUID differs from the server's first pick (the follow's own test from the v3 days,
   re-run with `handover=ring`), plus a live run on the laptop with the EXE forced onto the HD 630 (the per-program GPU
   preference, a per-user Windows setting; ask before setting it, AGENTS.md section 4).
2. **A clear failure line when it happens anyway** (an adapter that cannot be opened, or a mismatch with no follow).
   The server names both adapters when a tap open fails with 0x80070057 and `clientLuid` differs from its own, and the
   fatal reason says "the EXE draws on adapter X, the server on Y". Today it says "fog of war: no overlay pair", which
   points away from the cause.
3. **Report gaps (research/06 diagnostic-report.md, for the helper's owner).**
   - `report.txt` names displays, not DXGI adapters, and not which adapter the EXE and the server each use.
   - The `shell_composite.log` tail is the last 64 KB. While the fog holds frames, the per-frame `LOUD: lockstep:
     held_skip` line (about 110 a second) fills it in about 1.5 s, which pushes out the composite's `host adapter`
     line and the ring source's refusal.
   - The `render.log` tail no longer holds the `adapter N:` list.
   Attach the head of each log too, or rate-limit the held_skip line.
- After candidate 1 the server draws on the integrated GPU whenever the EXE does. That works, but the frame rate
  will be the integrated GPU's. The player's better setting is still the GPU preference below.

**Player workaround [I, to be confirmed by the reporter].** Run the EXE on the NVIDIA GPU, so that both processes use
one adapter:
- Windows: Settings > System > Display > Graphics settings > "Desktop app" > Browse > `CivilizationV_DX11.exe` in the
  game folder > Options > "High performance" > Save.
- Or NVIDIA Control Panel > Manage 3D settings > Program settings > add `CivilizationV_DX11.exe` > "High-performance
  NVIDIA processor".
The server already picks the NVIDIA GPU, so nothing is needed for server.exe.

**Open [I].** The EXE's adapter is read from the reporter's full `shell_composite.log` (its `host adapter` line) or
confirmed by the workaround. Whether the composite's ring source logged its refusal is in the same file.

**Fix candidate 1 built: the composite publishes its adapter on the ring path (ticket 0941, 2026-11-29) [C code, L on
the workstation's stand-in].**
- `shell_composite.cpp` `PublishClient()` is called from `CamOnPresent` after `EnsureSection`, at every Present of the
  target and on every handover. It writes `VPShellHeader::clientPid` and `clientLuid` (the adapter of the swap chain's
  device, which `AdoptTarget` reads) only when a value differs. It logs once per LUID: `published the host adapter LUID
  <16 hex> in section '<name>' (the server re-creates its device on this adapter when its own differs, ticket 0941)`.
  `PollServer` (the version-3 path) is unchanged. A cleared field, for example from a server that re-created its
  section, is written again at the next Present.
- The server side is unchanged (`srv_render_host.cpp`, out of 0941's touches). Its existing rules now apply on the
  ring:
  - At `CreateDevice` the adapter is `render_luid`, else `clientLuid`, else the most dedicated video memory.
  - A wanted LUID that no adapter has falls back to the largest adapter, with the LOUD line `no adapter with the
    wanted LUID`.
  - In the loop, a `clientLuid` that differs from the device's adapter re-creates the device once for each LUID
    (`the composite's adapter LUID X differs from ours Y: device re-created on its adapter`).
  - `render_luid` turns the follow off.
- In the product the composite adopts the swap chain at the main menu, long before the DLL starts the server. The
  section exists from the render host's start (`Scene::attach`, before the first device), and the composite maps it
  within a second (`EnsureSection` retries once a second). So the field is set before the server's first device, or
  within about a second after it, and either way before a map loads. The follow costs one release and init of the
  device and scene (scene init: shaders and residency set-up, about 1.2 s on the reporter's laptop and 2-3 s on WARP)
  `[I]` from the server.log timings.
- Tests: `server/tests/render/fow/test_fow_adapters.py`, 5 cases, 5 passed on the workstation on 2026-11-29 (RTX 4080
  plus DXGI's `Microsoft Basic Render Driver`; render_host_test.exe and the shell built from the 0941 branch). The
  software adapter stands in for the integrated GPU: it is the only second adapter a one-GPU machine has, and
  `PickAdapter` takes it when it is asked for by LUID.
  - `follow_on_ring`: `clientLuid` set after the first device. The follow line appears once, then `using adapter
    'Microsoft Basic Render Driver' LUID 0000000000010680 (asked for)`, then READY, with no second follow.
  - `asked_before_start`: the first device is on the asked adapter, with no follow.
  - `unknown_luid_no_loop` (negative): a LUID no adapter has. The server falls back twice (start, one follow
    attempt), stays READY and does not loop.
  - `render_luid_wins` (negative): no follow.
  - `composite_publishes_on_ring`: test_host.exe with shell_composite.dll on `handover=ring`. The section's
    `clientLuid` and `clientPid` equal the host's adapter LUID and pid. The composite logs it once and writes it again
    after the field is cleared.
  Before 0941 no test of the follow existed for either handover.
- What the stand-in cannot show: real cross-adapter shared textures. On WARP the test's ring has no consumer, so the
  ring's and the taps' textures are never opened across adapters. A hybrid-graphics live check needs a laptop with
  the EXE forced onto the integrated GPU (the per-program Windows GPU preference: ask first, AGENTS.md section 4). The
  project's laptop runs the EXE on its P3000 today. The reporter can confirm with a build that carries 0941.
- Items still open after 0941:
  - The failure line naming both adapters (candidate 2) cannot be built in the fog's files alone. The fog
    (`srv_fow_scene.cpp`) gets only the overlay reader's state enum from the scene. `clientLuid` and the 0x80070057
    text live in the scene's section mapping (`srv_render_scene.cpp`) and in `OverlayTapReader` (`srv_overlay_tap.cpp`).
    The section's name is the proxy's. A route is 2-3 lines in `srv_render_scene.cpp`: pass `m_hdr->clientLuid` and the
    reader's `lastWhy()` into `FowScene::admit` or the fog's options. That file is epic 0042's, so the line moved to
    ticket 0942 (MC-B, 2026-11-29).
  - The report's adapter list (candidate 3) is ticket 0942 too.
