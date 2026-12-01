# CvLocalization replacement

A replacement for the game's closed `CvLocalizationWin32Final Release.dll` (namespace `Localization`: `String`,
`SharedString`, `StringDictionary`, `Lookup`, `Initialize`/`Shutdown`, the `{n_Tag}` text syntax, plural rules,
gender and noun traits, multi-form strings, number/spellout/ordinal/roman/case/textkey transforms), built as
`CvLocalization_<arch>.dll` plus import library for x64 (the game DLL and the server) and x86 (the A/B) from the
same sources. No ICU and no other third-party code.

The sources in `src/` were written clean-room (ticket 0932, D332): by an agent that saw only the published headers
and a behavioural specification with black-box test vectors, never the closed library's code or the earlier
implementation. Each file's first line says so. The process, the kit, the review steps and the A/B results are in
[research/06-tooling-and-workflows/cleanroom-cvlocalization.md](../../../research/06-tooling-and-workflows/cleanroom-cvlocalization.md).

## Build and use

```
python tools/x64-dll/cvlocalization/build_loc.py --out DIR --db-dir DIR_WITH_CvGameDatabase_<arch>.lib
                                                 [--arch x64|x86] [--config debug|release] [--src FORK] [--unlocked]
python tools/x64-dll/cvlocalization/ab/run_ab.py --out DIR [--config release|debug] [--closed-only]
```

`build_loc.py` compiles every `src/*.cpp` and writes `DIR/CvLocalization_<arch>.dll`, `.lib`, `.pdb`, `.map`,
`.exports.txt` and `build_loc_<arch>.log`; objects go to `DIR/obj-loc-<arch>-<config>/`. `--db-dir` holds
`CvGameDatabase_<arch>.lib` (from `cvgamedatabase/build_db.py`, same arch and config): the dictionary reads the
localization database through `Database::Connection` and `Database::Results`. `--src` (the fork's headers) is checked
against `deps/dll.lock` like every script here. Toolchain, defines and flags are those of `build_db.py` (clang-cl
19.1.7, MSVC STL/CRT, `/std:c++14 /MD`, the game DLL's per-config defines, `/W4 /WX` for these sources, the fork's
headers as system includes; `CvLocalizationAPI=__declspec(dllexport)`). About 8 s per architecture. At run time
`CvLocalization_<arch>.dll` sits beside the game DLL with `CvGameDatabase_<arch>.dll`.

## Exports

The x86 DLL exports the closed library's 100 names except the 12 `ParameterTransforms` members (their exported
signatures take an extra `vector<ParameterArgument>` that the header does not declare; nothing calls them) and
`SharedString::operator==` (not declared in the header). It adds the implicit members of the exported
`ParameterArgument` and `StringParameter` classes and `GetLogger`. The game DLL's 16 imports are all present.

## Layout

The published header fixes the layout of `String` (the game DLL builds Strings on its own stack), `SharedString`
and `SingleFormString`; the library uses exactly those members. `Language`, `StringDictionary` and
`StringDictionary::Language` declare no data members: the objects the library hands out are derived classes that
carry the state.

## Differences from the closed library

Each is a required deviation of the specification (its section 12, in the kit named in the research note) and an
`EXPLAINED` entry of `ab/run_ab.py`, which cites them by the numbers below.

| # | Where | Closed library | Here |
|---|---|---|---|
| 1 | "Failed to evaluate parameter", "Missing argument", "Failed to transform argument" messages beyond the closed library's length limit | an invalid-parameter report (the game process ends with 0xC0000417; the harness logs "") | the message is logged |
| 2 | `{KEY << {n_X}}` with argument n missing | access violation | "Missing argument" + "Failed to evaluated injected parameter.", the composition gives "" |
| 3 | self-referencing or cyclic key | stack overflow | nesting stops at 64 compositions: error "Composition nested too deeply (cyclic text key?). %.*s", the innermost part "" |
| 4 | `Lookup` before `Initialize` | access violation | the key |
| 5 | `Initialize` after `Shutdown` (`reinit` corpus, informational) | undefined behaviour | works from a clean state |
| 6 | `Language::SetPluralityRule` | dangling pointer | the old rule is deleted, the new one kept |
| 7 | `String::operator=(NULL)` | access violation | treated as "" (not in the corpus) |
| 8 | parse error of an unterminated parameter in a very long brace string | prints bytes past the end of the text | prints the form (the harness masks that line) |
| 9 | a language type of 34 bytes | invalid-parameter report, type "" | type "", no report |

## Files

| Path | What |
|---|---|
| `build_loc.py` | builds the DLL and import library for x64/x86 |
| `src/loc_internal.h` | the published API plus the shared internal declarations |
| `src/loc_core.cpp` | lifetime, logging, languages, the free functions |
| `src/loc_dictionary.h`, `src/loc_dictionary.cpp` | the string dictionary over the localization database |
| `src/loc_string.cpp` | `SharedString`, argument records, `Localization::String`: forms, plurality, gender, traits |
| `src/loc_compose.cpp` | the text syntax and the composition of a form with its arguments |
| `src/loc_numbers.cpp` | number patterns, spell-out, ordinal, Roman numerals |
| `src/loc_plural.cpp` | plural rules 1 to 16 |
| `src/loc_misc.cpp` | case mapping and date/time helpers |
| `ab/` | the black-box A/B against the closed library ([ab/README.md](ab/README.md)) |
