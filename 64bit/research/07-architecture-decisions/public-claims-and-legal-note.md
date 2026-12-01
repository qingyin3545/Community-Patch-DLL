# Public claims and the legal note (ticket 0936, D332)

**2026-11-29, ticket 0946 (D336): `docs/LEGAL.md` was removed by D336, with every pointer to it in README.md,
docs/INSTALL.md, the export allow-list and the PR drafts (docs/OPTIONS.md:598's pointer goes at 4987's merge, by the
MC; CONTRIBUTING.md:49's in its own commit on the 0946 branch); the project keeps no formal legal or compliance document and
no sentence that vouches for legality, only plain facts in README.md, docs/INSTALL.md and docs/OPTIONS.md. This note is
internal analysis, not legal advice; where it describes `docs/LEGAL.md` below, that is history.**

Ticket 0936, 2026-11-29, from D332 (the owner, on an outside legal review received that day). What the public texts
claimed, what was changed, the export check's provenance rule, what the game's EULA and Take-Two's terms say, and what
is left for other tickets. Confidence: `[C]` read in the file or source named, `[L]` seen live, `[I]` inferred.

## 1. The claims found (2026-11-29, main at f869efd12)

Searched every tracked text file outside `research/sources/` and `tracker/` for "100% legal", "fully/completely
legal", "nothing of the game", "nothing from the EXE", "no reverse engineering", "not distributing any source",
"clean-room" and similar, and read the public texts (README.md, BUILDING.md, CONTRIBUTING*.md, docs/INSTALL.md,
docs/OPTIONS.md, docs/extras/, the installer's texts, the export drafts) in full where they touch the subject. `[C]`

| Where | Claim | Verdict | Done |
|---|---|---|---|
| `README.md`, "Rules the code keeps" | "Nothing from the EXE or the game's files is in this folder ... no decompiler output is committed" | Files: true. But the three closed-library replacements were written from decompiles/disassembly of the game's DLLs and SDK libraries, and the source carries short EXE byte patterns | Reworded: "No file of the game"; byte patterns named; a new bullet on the library replacements and their clean-room rewrite |
| `README.md`, same | "The EXE is never modified on disk ... only in memory" | True; silent on how | Added: data writes (data, import and object tables), no instruction bytes in the base patch, FullExeOptimizations opt-in |
| `README.md`, "Licence" | "Civilization V ... not part of this folder and are not covered" | True; silent on Firaxis code in the DLL and on the section 7 permission | Added the Firaxis line, a pointer to the section 7 permission (0935) and to `docs/LEGAL.md` |
| `BUILDING.md:41` | "nothing of the game is in this source" | Overbroad in the light of the libraries | "no file of the game is in this source" |
| `CONTRIBUTING.md:24` | "nothing of the game is in this folder" | Same | "no file of the game is in this folder" |
| `CONTRIBUTING.md` G2 | "Nothing from the EXE or the game's files enters this folder" | The rule itself; did not carry D332's extension | Added D332's extension (no code written from a decompile/disassembly of the EXE, the game's DLLs, the SDK's libraries), the libraries' current state, and the check |
| `docs/release-notes/upstream-pr-text.md:113` | "Nothing of the game is included: no EXE code, shader or asset" | As README | Replaced by draft A of `tools/export/drafts/legal/pr-13708-licence-paragraph.md` |
| `tools/export/drafts/pr.md:113` | the same sentence (the template of the PR text) | As README | **Not changed: 0927's file.** The MC applies at merge: replace lines 113-115 (from "The `64bit/` folder is" to "recognise each one.") by the paragraph of section 1a below |
| `tools/installer/notices.py` (VP64-NOTICE.txt) | "Not included: no file of Civilization V or of its EXE" | True | none needed; see 1b for one recommended line |
| `docs/INSTALL.md` | nothing on the subject | - | Added one paragraph: no file of the game, the EXE file unchanged, in-memory changes only on known builds, pointer to LEGAL.md |
| `docs/OPTIONS.md` | nothing on code writes | - | Added a bullet in "Extras": no option changes the EXE's code; FullExeOptimizations not in this release and how it would behave |
| `CONTRIBUTING-extras.md` E10, `docs/extras/roads.md` | "Nothing taken from the game's files or its executable is committed"; "nothing of the EXE's route builder was decoded or ported" | True as written | none |
| `.github/PULL_REQUEST_TEMPLATE/extra.md` E10 | "No game files" | True | none |

No text in the repository said "100% legal" or "no reverse engineering" `[C]` (the owner's forum post is outside the
repository; its correction is the draft in section 5).

### 1a. Replacement for `tools/export/drafts/pr.md` lines 113-115 (the MC applies it; 0927 owns the file)

The paragraph under "## Licence", whole:

```
The `64bit/` folder is GPL-3.0-or-later (`64bit/LICENSE`); third-party code keeps its own licence. No file of the
game is included: no EXE, game DLL, shader or asset. One part is not yet as clean as the rest: the x64 replacements
for the game's closed database and localization DLLs and for the SDK's FireWorks and FLua libraries
(`64bit/tools/x64-dll/`) were written from a study of decompiles and disassembly of those binaries. They are being
rewritten clean-room, from the SDK's published headers, a behavioural specification and black-box tests, by a writer
who never saw the old code, and the new code replaces them as a whole. The folder also names the EXE locations it
uses on the older build, as `Exe/` already does, with short byte patterns that recognise each one; the EXE file is
never changed. `64bit/docs/LEGAL.md` has the details.
```

After 0931-0933 land, the same file takes draft B of `tools/export/drafts/legal/pr-13708-licence-paragraph.md`.

### 1b. Recommended, outside 0936's files

- `tools/installer/notices.py`, the "Source code" block (`source_text`): after "Vox Populi's DLL (Community Patch
  Project, GPL-3.0; its License.rtf) built for 64-bit Windows", one line: "Its source contains code Firaxis published
  with the Civilization V SDK, which stays under Firaxis's and Take-Two's terms." And once 0935 lands, the "Licence:"
  sentence names the section 7 permission. `[I]` (not applied: the installer tests assert the notice text).
- The 19 source files on the 13 temporary 0936 entries of the provenance allow-list (section 2): reword each comment to
  cite the note and section rather than "the decompile" or "the disassembly", and replace the example EXE path that
  names a folder called after the disassembler with a neutral one (`%C5R_EXE%` already exists). A follow-up ticket for
  the MC to file; its touches are exactly those files plus `tools/export/check.py` (to drop the entries).

## 2. The export check's provenance rule

`tools/export/check.py`, rule `provenance` (ticket 0936). `[C]`

- **What is searched:** every file of the `[product]` group that is source, not prose: not `.md`, `.txt`, `.rst`,
  `.rtf`, `.html`, `.svg`, and not named `LICENSE*`, `NOTICE*`, `COPYING*`, `AUTHORS*`, `README*`; not a `[verbatim]`
  third-party file (MinHook's "Hacker Disassembler Engine"); not binary. `[notes]` (research prose) is never searched.
- **The words:** `decompil`, `disassembl`, `Ghidra`, `path for path` (case-insensitive).
- **Allowed phrases** (no finding): "no decompiler ..." (the D83 header statement, also across a comment's line break),
  and the Windows SDK shader compiler's `D3DDisassemble` with our wrappers `d3dDisassemble`, `d3d_disassemble...`,
  `compareWithDisassembly`, `parseDisassembly`.
- **Allowed files** (`PROVENANCE_ALLOW`, each with the date added, the ticket that removes it or none, and a reason):
  temporary, dated 2026-11-29: `tools/x64-dll/cvgamedatabase/` (0931), `tools/x64-dll/cvlocalization/` (0932),
  `tools/x64-dll/closedlib-stubs/` (0933); 13 entries under 0936 for the EXE-citation comments and example paths of
  section 1b (`proxy/src/proxy_minimap_fog.cpp`, `proxy/tests/minimap_fog/layout_check.py`, the heightfield,
  terrainsets, water currents, terrain and landmarks inputs sources in `render/`, `render/tools/quadtest/quadtest.cpp`,
  `render/tools/terrainshot/offline_all.py`, `server/tests/render/**/*.py`); lasting: `render/CMakeLists.txt` and
  `render/{include/c5r,src}/shaders/d3dcheck.*` (the SDK's d3dcompiler disassembler on shader blobs read at run time).
- **Output:** findings print unmasked (`path:line: provenance: <word>`) and fail the check like any other rule, so the
  export (`tools/export/export.py` runs the full check) and the merge gate (`--since`: only new findings) both stop on
  one. On stderr one line counts the hits the temporary entries let through, per entry and with the tickets, so the
  list stays in sight.
- **Measured 2026-11-29 on the branch** (`python -I -X utf8 tools/export/check.py --no-terms --no-env-terms`): before
  the allow-list 88 product files held a word, most of them `D3DDisassemble` or "no decompiler output"; with the rule
  as built: PASS, 0 findings, 44 hits let through by 16 temporary entries (0931 3, 0932 6, 0933 11, 0936 24).
- **Tests:** `tools/export/tests/test_check_provenance.py` (16 tests, 1.5 s): each word fails, line numbers, source
  kinds, prose and non-product groups pass, the negation and SDK phrases pass but a claim beside a negation fails,
  binary skipped, every allow entry is dated and names 4-digit tickets, the three library folders map to 0931-0933, a
  neighbour folder still fails, an end-to-end `--tree` run passes and fails as expected, and every allow entry still
  matches a tracked file (so a landed rewrite that removes the words makes its stale entry visible only through the
  stderr count; the entry is removed by hand with the ticket). `tools/tests/export/test_check.py` 49 OK and
  `tools/export/tests/test_check*.py` 33 OK after the change.
- **When 0931-0933 land:** delete their three entries; the check then fails if any word is left in the new sources.
- **Whole `tools/export/tests/` on the branch, 2026-11-29 14:12-15:22** (212 tests, 4,170 s): 3 failures. One is
  0936's until 0935 lands: `test_package.TestRepositoryTexts.test_readme_links_only_exported_files` ('docs/LEGAL.md'
  not exported); with `docs/LEGAL.md` added under `[product]` in a scratch copy of the allow-list it passes (0.6 s,
  then reverted). Two are not 0936's `[I]`: `test_export_deps ... test_no_reference_to_an_unexported_file` and
  `test_export_suites ... test_contributing_5_1_folders_pass_or_skip_with_a_reason`, both from
  `tools/release/tests/test_instance_arm_0894.py`, an exported test that imports the unexported
  `proxy/tools/live/arm.py` (8 failed tests in the export). `tools/harness/tests/test_safety_static.py` 55 passed.
  Merge gate `check.py --rev HEAD --since origin/main` with the private terms: PASS, 0 new findings.

## 3. The game's EULA and Take-Two's terms (read 2026-11-29)

- **Civilization V EULA** `[C]`: `EULA/eula_english.rtf` in the Steam install (SHA-256
  `06554449af0dc43c4d0635152c9e1f98f261e69ca647443f488848a8b6855ea2`, 75,296 bytes, dated 2025-12-24; read only, not
  copied into the repository). Licensor: Take-Two Interactive Software, Inc. Section I "License conditions" item (h):
  the user agrees not to reverse engineer, decompile, disassemble, prepare derivative works based on, or otherwise
  modify the Software, in whole or in part. No clause permits mods or tools; "User created content" covers content
  created with the Software (maps, scenarios, screenshots, videos) and assigns a licence of it to the licensor. The
  licence ends at once on an attempt to circumvent technical protection measures (section I "License"), which is one
  more reason for D65.
- **Take-Two Terms of Service** `[C, through a summarising web fetch of https://www.take2games.com/legal/en-US]`: "Last
  Updated: February 28, 2025". Section 2.3: no disassembling, decompiling, reverse engineering, modifying or derivative
  works of the Services and Content, except reverse engineering where EU Directive 2009/24 or other applicable law
  permits it, and except under separate, express written terms from Take-Two; the same section forbids using the
  Services, Content, Virtual Items or account to develop, train, enhance, provide source material for, or promote any
  "Generative AI Tools", defined broadly as tools using AI or machine learning. Section 6.4(4) repeats the reverse
  engineering ban with the same exceptions. The page has no clause ranking it against a product EULA. Exact words were
  not read by the agent itself (the fetch tool summarises); quote them only after reading the page.
- **What `docs/LEGAL.md` says from this:** development is a question of the developers' own contracts and the law, not
  of players (installing and playing involves no reverse engineering, and no game file ships); whether the generative
  AI clause applies to coding agents studying the game to write an interoperable program is unsettled, and the project
  claims nothing either way.

## 4. What the code does to the EXE, and FullExeOptimizations (checked 2026-11-29)

- **No `FullExeOptimizations` anywhere in the product** `[C]`: `git grep -i FullExeOpt` on main f869efd12 finds it only
  in AGENTS.md, research notes, the decision log and one evidence file; not in `options/` (no row in `kDefs`, as
  `options-file.md` section 10.1 already said), `tools/installer/`, `proxy/`, `shell/`, `server/` or `docs/OPTIONS.md`.
  So no release has it, and there is no default to check yet. D228's rules (off by default, opt-in, documented,
  in-memory only, off on an unknown build or one with CEG) are what `docs/LEGAL.md` and `docs/OPTIONS.md` now promise
  if it ships.
- **Base product writes** `[C]` by reading: `VirtualProtect` users in `proxy/src/` (keyboard hook, pacing, queue guard,
  wheel) write import slots or a copied table page; `shell/composite/farm_guard.cpp` makes its own stub page
  executable; MinHook in `shell/composite/shell_composite.cpp` hooks only functions in `d3d11.dll`, `dxgi.dll` and
  the `d3dx9_4x.dll` the import slot points into, and refuses the EXE image (`HookTarget`, `LsValidate`). No write to
  the EXE's instruction bytes was found. Not a full audit `[I]`: `server/src/srv_guard.cpp`,
  `server/src/remote/srv_remote_db.cpp` and `srv_liveterrain_exefield.h` also call `VirtualProtect` (server-side,
  64-bit process; not read).
- The installer writes into Vox Populi's folder and the player's `config.ini`, not into the game's program files `[I]`
  (from `docs/INSTALL.md` and `tools/installer/install.iss`; not traced line by line).

## 5. Drafts for the owner (D322, D95-clean, nothing posted by an agent)

`tools/export/drafts/legal/` (private: not in the export allow-list):

- `pr-13708-licence-paragraph.md`: the corrected "Licence" paragraph of upstream PR #13708, version A (now) and B
  (after the clean-room rewrite), an optional section 7 clause for when `64bit/LICENSE` carries it, and a "do not
  write" list.
- `forum-post-correction.md`: a correction of "We are also not distributing any source" (meant: no Firaxis source; the
  patch's own source is public under the GPL), with an optional line if the post also said "100% legal", and a
  one-line edit version. `<source link>` left for the owner.

## 6. `docs/LEGAL.md` and what changes when 0931-0933 land

`docs/LEGAL.md` (new): what VP64 ships, what it never ships, the closed libraries (today and the clean-room method),
what it does to the EXE (never on disk, data writes, FullExeOptimizations), the licence and the section 7 permission,
the EULA and Take-Two's terms, generative AI, "not reviewed by a lawyer". It carries no ticket or decision ids, so it
can be exported as it is.

- **Not exported yet:** `docs/LEGAL.md` is not in `tools/export/allowlist.txt` `[product]` (0935's file):
  dispatcher-B asked impl-0935 to add the line (2026-11-29). Until then the README's links to it point at a file the
  export does not carry.
- **The section 7 lines** in `README.md` and `docs/LEGAL.md` section 5 describe 0935's permission before it lands;
  when 0935's hand-back gives its pointer lines, the MC replaces these with them (MC-B #22764).
- **When 0931-0933 have all landed:** in `docs/LEGAL.md` section 3 replace the paragraphs "**Today:** ..." and
  "**Being replaced by:** ..." by: "The replacements were written clean-room. One writer, who could read the earlier
  replacements, wrote a behavioural specification (the interfaces from the published headers, the observable
  behaviour, the data layouts the save and database formats force, and test vectors; no code, pseudocode or control
  flow). A different writer, who never saw the earlier code or its notes, wrote the new code from that specification
  and the black-box tests alone, and that work is kept as evidence of how it was made. The earlier replacements, which
  had been written from a study of decompiles and disassembly, were replaced as a whole." In `README.md` replace the
  bullet "The replacements for the game's closed libraries are being rewritten clean-room" by "**The replacements for
  the game's closed libraries are clean-room.** ... written from the published SDK headers, a behavioural specification
  and black-box tests by a writer who never saw the earlier code"; in `CONTRIBUTING.md` G2 drop the sentence "The
  replacements in ... do not meet this rule yet ..."; in the PR text use draft B. Remove the three allow-list entries.
