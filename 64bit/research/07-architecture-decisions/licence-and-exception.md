# Licence and the GPLv3 section 7 additional permission

**2026-11-29, ticket 0946 (D336): `docs/LEGAL.md` was removed by D336 and no longer exists; the mentions of it below
(sections on 0936's note and the allow-list) are history. This note is internal analysis, not legal advice.**

Ticket 0935 (D332, 2026-11-29). What the licence problem is, the text that answers it, where it lives, and what is
still open. This note follows the common form of such permissions; **it is not legal advice and the text was not
reviewed by a lawyer.**

## 1. The problem

- VP64 is GPL-3.0-or-later since D22 (2026-11-10), chosen so that code from the GPL-3.0 headless host and the DLL could
  be copied in with its origin named.
- The DLL's sources carry Firaxis's notice ("(c) 1991-2012 Take-Two Interactive ... All rights reserved") in the SDK
  files, while Vox Populi's `License.rtf` puts the project under GPLv3. The SDK code inside the DLL was never licensed
  under the GPL by its owner [C: 2026-11-29, the local fork clone: `CvGameCoreDLL_Expansion2/CvGlobals.h` and the other
  SDK headers carry "(c) 1991-2012 Take-Two Interactive Software and its subsidiaries. Developed by Firaxis Games.";
  the root `License.rtf` is the GNU GPL version 3 text].
- The x64 DLL binary and the server link three kinds of code: Firaxis's (SDK headers compiled in, and the SDK's
  libraries or their replacements), Vox Populi's, and VP64's GPL code. GPLv3 section 5(c) requires the whole of a
  conveyed combination to be under the GPL, which nobody can grant for Firaxis's part, so strictly nobody could convey
  that binary under the GPL alone. The same holds for VP64's code running with the Civilization V EXE and its DLLs,
  which are not System Libraries in the GPL's sense (they are not part of the operating system or the compiler).
- The usual answer, used by projects that link GPL code with proprietary game or system libraries, is an additional
  permission under GPLv3 section 7 from the GPL code's own copyright holders.

## 2. The text (where it lives)

- `LICENSE` at the repository root, at its top, followed by a line of `=` and then the GNU GPL version 3 text
  **unchanged**: the GPL part's SHA-256 (LF form) is still
  `3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986`, the hash D22 recorded [C: computed 2026-11-29].
- The export copies `LICENSE` byte for byte to `64bit/LICENSE` (`tools/export/export.py`, `EXPORT_DIR = "64bit"`;
  `LICENSE` is in `[product]` of `tools/export/allowlist.txt`), so the export carries the permission with no other
  change [C: read 2026-11-29].
- The installer writes `VP64-LICENSE.txt` from the same file (`tools/installer/notices.py` `licence_bytes()`, CRLF), so
  the installed patch carries it too [C: read 2026-11-29].

What the text says, part by part:

| Part | Content |
|---|---|
| Header | VP64's name, "Copyright (C) 2026 VP64 contributors", GPL-3.0-or-later "with the additional permission below" |
| Permission | The FSF's model sentence for GPL-incompatible libraries ("If you modify this Program, or any covered work, by linking or combining it with ... the licensors of this Program grant you additional permission to convey the resulting work"), widened to "and to convey the covered work together with those works", for three lists: (a) Civilization V with expansions and updates, its executables, DLLs and other files; (b) the Civilization V SDK's source, headers and binary libraries (FireWorks, FLua, CvGameCoreDLLUtil, CvWorldBuilderMap, CvGameDatabase, CvLocalization named as examples) and files built from them; (c) the Community Patch / Vox Populi DLL, its source and every 32-bit or 64-bit build, including the SDK parts in it. "Or a modified version of any of them" covers the fork's x64 DLL |
| Not subject to the GPL | The listed works stay under their own terms; Corresponding Source of a combination includes VP64's covered parts but need not include the listed works' source (the FSF model's optional source sentence turned round, because the EXE's and the closed libraries' source is not available) |
| Limit | Given only for the copyright VP64's contributors hold; grants no right in the listed works |
| Removal | May be removed from a conveyed copy or part of it (section 7); a modified version may keep or drop it (the classic "you may extend this exception to your version" sentence) |
| Contributions | "A contribution to VP64 is licensed under the same terms as VP64, this additional permission included" (inbound = outbound, so the permission covers new contributors' code) |
| Firaxis line | Code from Firaxis Games and Take-Two Interactive, including the SDK code in the Community Patch DLL, stays under their terms and is not licensed by VP64 |

The FSF's model wording was written from memory [I]: gnu.org answered HTTP 429 on 2026-11-29 and the GPL FAQ entry
"GPLIncompatibleLibs" could not be read to compare. The MC shows the owner the exact text before beta 6 (D332).

## 3. What the permission does not do

- It does not license Firaxis's or Take-Two's code, the game, or the SDK; their EULA and terms are a separate question
  (ticket 0936's `docs/LEGAL.md`).
- It does not change Vox Populi's own licence; it only relaxes VP64's GPL for combinations with the DLL.
- It binds only VP64's copyright holders who agreed to it. Code copied into VP64 from another GPL project under D22
  (the headless host, the DLL) is under that project's GPL without this permission unless its holders grant one; such
  code should be listed with its origin and checked [I: not inventoried in this ticket].

## 4. Open points (for the MC)

- `README.md` and `docs/LEGAL.md` belong to ticket 0936 (ticket 0935 version 4); the pointer lines are in 0935's
  hand-back. `docs/LEGAL.md` was added to `[product]` of the allow-list so the README pointer resolves in the export.
- The installer notice (`tools/installer/notices.py`, the "Licence:" paragraph) still says only "GNU General Public
  License, version 3 or ... any later version; the text is VP64-LICENSE.txt"; adding "with the additional permission
  at the top of that file" is a one-line change outside 0935's touches.
- `research/06-tooling-and-workflows/upstream-export.md` section 2.1's `[product]` row does not name `docs/LEGAL.md`
  yet.
- GitHub's licence detection matches the whole `LICENSE` file against the GPL text; with the notice on top it may
  show the repository as "Other" instead of "GPL-3.0" [I: not checked]. Moving the permission to a separate file
  (for example `LICENSE.exception`) would keep the detection; the ticket asked for it in `LICENSE`.
- Upstream (D168, the `64bit` folder PR): the upstream repository's maintainers decide whether they accept a folder
  with its own section 7 permission.
