# Building the 64-bit patch

One command builds the patch's release set from this folder and the DLL source beside it:

| File | What |
|---|---|
| `bin/CvGameCore_Expansion2.dll` | the game DLL, built for x64 |
| `bin/lua51_x64.dll`, `bin/CvGameDatabase_x64.dll`, `bin/CvLocalization_x64.dll` | the x64 builds of the three libraries the DLL links (Lua 5.1.4, the database library over SQLite 3.7.17, the localization library) |
| `bin/server.exe` | the 64-bit server that runs the DLL and draws the world |
| `bin/civ5save.exe` | the save container tool (not shipped to players) |
| `proxy/bin/CvGameCore_Expansion2.dll` | the 32-bit proxy DLL the game loads in place of the DLL |
| `proxy/bin/vp64helper.exe` | the 32-bit helper (config switch, failure popup) |
| `proxy/bin/shell_composite.dll` | the compositor that puts the server's picture into the game's frame, with its `.sha256`, `.ini` and MinHook's licence |

Each comes with its PDB; `SHA256.txt` lists the hash of every `.dll` and `.exe`.

## 1. Prerequisites

Windows 10 or 11, x64. The build scripts open the toolchain at the folders below, so each must be installed **at
its default folder**:

| Tool | Version | Where the build looks | Notes |
|---|---|---|---|
| Visual Studio Community 2022 | 17.13 (tested 17.13.7) | `C:\Program Files\Microsoft Visual Studio\2022\Community` | workload "Desktop development with C++" with MSVC v143 14.4x (tested 14.43.34808) and "C++ CMake tools for Windows" (CMake 3.30, Ninja 1.12); the Build Tools edition installs to another folder and is not found |
| Windows SDK | 10.0.26100.0 | `C:\Program Files (x86)\Windows Kits\10` | the Visual Studio component "Windows 11 SDK (10.0.26100.0)" |
| LLVM | 19.1.7 exactly | `C:\Program Files\LLVM` | `LLVM-19.1.7-win64.exe` from the llvm-project release page `llvmorg-19.1.7` on GitHub |
| Visual C++ 2008 with SP1 (VC9) and Windows SDK v6.0A | VC9 SP1 | `C:\Program Files (x86)\Microsoft Visual Studio 9.0` (`Common7\Tools\vsvars32.bat`), `C:\Program Files\Microsoft SDKs\Windows\v6.0A\bin\mt.exe` | the 32-bit proxy and helper link the game's own C runtime (msvcr90); Visual C++ 2008 Express Edition with SP1 installs both folders. Microsoft no longer offers it as a public download: use a Microsoft source you have (Visual Studio subscription downloads, or your own installation medium) |
| Python | 3.11 or later (tested 3.11.5) | `python` on `PATH` | standard library only |
| Memory and disk | 32 GB RAM recommended (the DLL's whole-program link alone peaks at 13.4 GB), 4 GB free disk | | the output folder holds about 1.5 GB |

The third-party sources, checked by SHA-256 before use (the list and the hashes are in `deps/third-party.lock`):

| File | From | SHA-256 |
|---|---|---|
| `lua-5.1.4.tar.gz` | `https://www.lua.org/ftp/lua-5.1.4.tar.gz` | `b038e225eaf2a5b57c9bcc35cd13aa8c6c8288ef493d52970c9545074098af3a` |
| `sqlite-amalgamation-3071700.zip` | `https://www.sqlite.org/2013/sqlite-amalgamation-3071700.zip` | `022ef41bd83a1333faf40dc8f1f8469205f4a18c30dc5e137889ba7ea924ef30` |
| `zlib-1.2.3.tar.gz` | `https://zlib.net/fossils/zlib-1.2.3.tar.gz` | `1795c7d067a43174113fdf03447532f373e1c6c57c08d61d9e4e9be5e244b05e` |

Put them into one folder and name it with `--third-party`, or let the build download them (no `--offline`).

From your own copy of the game (they are only read; no file of the game is in this source):

- `CivilizationV_DX11.exe` of every game build the patch knows (`tools/exebuild/builds.py`): Steam build 4390913 (the
  2014 EXE, the build the address catalogue is written against) and Steam build 26577625 (the update of
  2026-11-19). The build generates the EXE address tables from them into the output folder.
- The answers for the symbols the matcher cannot carry from build 4390913 to 26577625 by itself (a
  `hand-review.tsv`, `--hand-review 26577625=<file>`): without them that step refuses. See section 4.
- `Civ5DebugDatabase.db` with Vox Populi active (the game writes it into
  `Documents\My Games\Sid Meier's Civilization 5\cache\` when it loads the mods): the DLL's smoke run reads it.

## 2. The folder layout

This folder is `64bit/` at the top of the DLL repository (Community-Patch-DLL), so the DLL source is `..`:

```
Community-Patch-DLL\
  CvGameCoreDLL_Expansion2\   CvGameCoreDLLUtil\   CvGameDatabase\   CvLocalization\   ...   build_vp_clang.py
  64bit\                      <- this folder
```

The 32-bit proxy needs no second, 32-bit DLL source: it compiles against the same DLL source's headers with the
VC9 toolchain.

Whether `deps/dll.lock` is present decides how the DLL source is taken:

- **Without `deps/dll.lock`** (the layout above: this folder built with the DLL source it sits in) the source is
  taken as it is, with no pin; `--unlocked` is not needed and changes nothing. The DLL's version string and the build
  id name the DLL repository's `git describe` and HEAD (`unknown` without git). The proxy's interface model in
  `proxy/model` must match the DLL that is built, so the build first regenerates it from that source's headers (a few
  minutes; a later build of the same inputs reuses the result). When it differs from the committed model, its five
  generated files (`interfaces.json`, `slot-proof.json`, `lua.json`, `model.json`, `policy-table.tsv`) are written
  into `proxy/model` with a loud line in the log: a change to commit together with the DLL change that caused it. The
  audited purity lists (`pure-methods.tsv`, `lua-pure-bindings.tsv`) are never rewritten. When the purity derivation
  at this source drops rows of those lists, each dropped row is listed by name and accepted (that call then goes to
  the server instead of being answered by the proxy), and the proxy's full purity test is skipped and recorded as
  `skipped (upstream source drops N audited rows: re-audit at this source)` in `build-proxy.json`, `cleanbuild.json`
  and `cleanbuild.log`. A row the derivation adds that the lists do not name stops the build. With no row dropped
  the full test runs.
- **With `deps/dll.lock`**, it names the DLL commit this folder was tested with, and the committed model of that
  commit is used; a DLL source at another commit is built with `--unlocked` (which skips the full purity test).

## 3. The command

From `64bit\`, with an output folder outside the repository:

```
python -I tools/export/cleanbuild.py --out C:\vp64-build --exe "<path>\CivilizationV_DX11.exe" --exe "<path of the other build>\CivilizationV_DX11.exe" --db "<path>\Civ5DebugDatabase.db" --hand-review 26577625=<path>\hand-review.tsv --third-party <folder of the three archives> --offline
```

Without `deps/dll.lock` (section 2) the command is used as it stands. With the lock, a DLL source at another commit
than the lock's adds `--unlocked`. A copy without git adds `--repo-commit <sha>` so the build id names it.

It checks the prerequisites (and names every missing one), generates the EXE address tables, regenerates the proxy
model when there is no `deps/dll.lock` (section 2), builds the DLL and its
libraries, the server, the proxy and the helper (`server/build_server.py --config release`), then the compositor
(`shell/build.cmd`), and lays the release set out in `<out>\release\`. The last line is
`cleanbuild: OK <out>\release` or `cleanbuild: FAILED: <reason>`; each step's log is `<out>\<step>.log`. Exit codes:
0 built, 1 failed, 2 usage. `--check-only` stops after the prerequisites and the tables; `--no-composite` leaves the
compositor out. `python -I tools/export/cleanbuild.py --help` lists every option.

The build took 23 minutes on the project's test workstation; most of it is the DLL's whole-program link (8 minutes,
one thread); without `deps/dll.lock` the model's regeneration adds about 2 to 3 minutes. Everything it writes is
under `--out`, except Python's `__pycache__` folders beside the build scripts and, without `deps/dll.lock`, a
regenerated model that differs from the committed one (section 2).

The binaries are reproducible but for two inputs: `__DATE__`/`__TIME__` come from `SOURCE_DATE_EPOCH` (default: the
commit time of the checkout's git HEAD, or 0 without git), and the build id names the repository's commit
(`--repo-commit` for a copy without git). With the same `SOURCE_DATE_EPOCH` in the environment, the DLL's code is
byte-identical to the release build's.

## 4. Local builds of the x64 DLL

A player's installed patch keeps the x64 DLL and its companions in the pack folder (`VP64\` beside the proxy). Its
`manifest.json` names the DLL's file and SHA-256 (`x64_dll`), the purity file's (`purity`), and how it was built
(`built`). At every start the proxy hashes both files against the manifest; any difference and the game runs as the
stock 32-bit game, with "VP64 64-bit patch OFF" in the window title.

To run a DLL you built yourself in an installed patch:

1. **Build the release's DLL.** Each release on GitHub carries the profile its x64 DLL was optimised with,
   `vp64-<x64 commit>.profdata`, with its SHA-256 in `SHA256SUMS.txt`. Check the hash, then build that commit
   with the profile: `python -I tools/x64-dll/build.py --src <the DLL source at that commit> --config release-pgo
   --profile <the .profdata>`. The build takes the profile only when its SHA-256 is the `profile` line of
   `deps/dll.lock` (the release's lock has it); another profile needs `--profile-unlocked` as well. A build without
   a profile (`--config release`) is correct but slower than the release's.
2. **Copy it into the pack** under the name the manifest gives (`x64_dll.file`, `CvGameCore_Expansion2_x64.dll`
   in the installer's layout). Keep a copy of the installed files first.
3. **Rewrite the hashes.** Which ones depends on the source:
   - **The unchanged pinned commit** (the release's x64 commit, nothing edited): rewrite `x64_dll.sha256` in
     `manifest.json` and the `dll_sha256` line of `purity.tsv` to the new DLL's SHA-256, then `purity.sha256` in
     `manifest.json` to the edited `purity.tsv`'s SHA-256. The purity list was audited for that source, so it stays.
   - **A changed source** (any edit, or another commit): give the DLL an empty purity list, three lines:
     ```
     # vp64-purity 1
     dll_sha256	<the new DLL's SHA-256>
     derived_from	-	<your commit or label>
     ```
     (tab-separated, LF line ends), and rewrite `x64_dll.sha256` and `purity.sha256` as above. With an empty list
     every call goes to the server: slower, but nothing the audit has not seen is answered by the proxy. Keeping
     the release's list with a changed source can give wrong game results.
   - Nothing else: the 32-bit DLL hashes (`x86_dlls`) are the player's Vox Populi DLL, not yours.
4. **Mark it as local** in `manifest.json`: add `"origin"` to the `built` object, a string such as
   `"local: <who> <version>"` (one line; the reports keep at most 120 bytes of it). A release's own pack never has
   it.

With the mark, the proxy's log names it at every start (`DLL build local (<origin>)` in its pack line), and every
report says in `[system]` `DLL build: local (<origin>)`: the diagnostic report (`vp64helper report`) and the error
reports of the proxy and the server. Without it they say `DLL build: official`, and a fault of your build is read
as one of the release's: always add the mark. SHA-256 on Windows: `certutil -hashfile <file> SHA256`.

## 5. Known limits

- The toolchain folders are fixed (section 1). Installs elsewhere, the Build Tools edition of Visual Studio and
  other LLVM versions are not found.
- Visual C++ 2008 is needed for the 32-bit pieces and is not publicly downloadable from Microsoft any more.
- The address table of build 26577625 needs hand answers for the symbols the matcher cannot carry; they are not part
  of this source. Builders without them cannot build for that game build yet.
- Both game builds' EXEs are needed, while a player's install holds only one.
