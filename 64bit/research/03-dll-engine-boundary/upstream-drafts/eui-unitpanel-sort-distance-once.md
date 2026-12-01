# Upstream: EUI's unit panel sorts the unit list with each distance computed once (draft for the owner, nothing sent)

Written 2026-11-29 for ticket 0917. Rules: D27 and D130 (nothing is sent without the owner's yes to the exact text) and
D95 (nothing sent upstream carries internal bug or decision ids, project names or cherry-pick lines). What the text
rests on: `../../08-performance/auto-cycle-pan-cost.md` sections 4.3 and 5 (the cost, 0904) and section 8 (the fix
measured, 0917); `../upstream-lua-fixes.md` section 9 (the edits, the tests); `tools/installer/vp_own_fixes.py` (the
exact edits, `unitpanel-sort`).

## Checked first (2026-11-29 08:03 EST)

- Upstream `master` is `b0bce8c2f` ("5.5 Release", 2026-11-24) in the project's clone (`upstream/master`, not fetched
  again here). `(3a) VP - EUI Compatibility Files/LUA/UnitPanel.lua` there is byte for byte Release-5.5's (same blob);
  its last change is 51527f033 ("Fix build turns bug in EUI unit panel").
- EUI's own copy `UI_bc1/UnitPanel/UnitPanel.lua` (in the same repository) has the same comparator and call (lines
  1397-1406 and 1911 at Release-5.5); the same two edits apply to it unchanged [C: `vp_own_fixes.apply` on that blob].
- `gh search prs` for `sortUnitsByDistanceToSelectedUnit` and for "UnitPanel performance", and `gh search issues` for
  "UnitPanel sort distance" in LoneGazebo/Community-Patch-DLL: nothing.

## Proposed form

A pull request with one commit that makes the two edits in both files (`(3a)` and `UI_bc1`), after the beta like the
other upstream drafts (D130). The commit can be made on a fork branch from `master` with the edits of
`vp_own_fixes.py` (the `(3a)` file's result is the patch installer's file, SHA-256 `806f7cb2...` in its installed CRLF
form). The owner's decision: send this pull request, yes or no (recommended: yes; it helps every 32-bit player with
many units too, and if upstream takes it the installer's row can go once the release carries it).

## Text (D95-clean)

> **Title:** EUI unit panel: compute each unit's distance once when sorting the unit list
>
> When the selection changes, the unit panel sorts its unit list by distance to the selected unit
> (`sortUnitsByDistanceToSelectedUnit`). The comparator asks the game for both units, the selected unit, four
> positions and two plot distances in every comparison: about ten game calls each, and a few hundred comparisons for a
> late-game army. With 68 units on a huge map at turn 350 that is about 3,000 calls each time a unit is selected, which
> adds to the long frame at the start of every camera pan of the automatic unit cycle.
>
> This PR reads the selected unit's plot once per sort and each unit's distance once (into a table keyed by unit ID,
> filled on first use), and the comparator compares the table's entries: about 270 calls for the same 68 units. Every
> comparison returns what the old comparator returned in the same state (a comparison of the two distances, or `nil`
> when either unit or the selected unit is missing), so the list is sorted into the same order. The state is cleared
> after the sort.
>
> Checked: both comparators run under Lua 5.1 against a simulated game over 60 random unit lists (equal distances,
> missing units, no selected unit, 0 to 70 units) give the same answer on every ordered pair, and on a real turn-350
> save the old and new comparators agree on every pair of the active player's units (4,761 pairs). Timed on that save,
> all those pairs took 30-38 ms with the old comparator and 2 ms with the new one.
>
> Same change in `UI_bc1/UnitPanel/UnitPanel.lua` (EUI's own copy, used when the compatibility files are not).

(What the sentences rest on, all laptop, stock 32-bit VP 5.5, `VP55-HUGE_0350-B`: "about 3,000 calls" = the 2,827
fewer Lua calls per selection measured with the fix plus the fix's own about 270 (`auto-cycle-pan-cost.md` 8.2);
"4,761 pairs ... 30-38 ms ... 2 ms" = LUA_EQUIV in the stock arms, all 19 launches with 0 differences (8.2). The
64-bit patch is not named, D95.)
