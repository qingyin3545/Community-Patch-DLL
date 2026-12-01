# Fork #20: the Religion Overview lists a religion founder's pantheon twice (ticket 0952, 2026-11-29)

Report: VP64 0.1b5h2 on VP 5.5, EUI, IGE+ and UI-Promotion-Tree; the Beliefs tab of the Religion Overview shows pantheon
beliefs twice once religions are founded; the reporter asks whether the AI gets the pantheon benefit twice.
Attachments (screenshots, saves, logs) fetched to `C:/c5-64bit-work/reports/fork20/` (untrusted, never committed).
Marks: `[C]` source read, `[I]` inferred, `[N]` not run. No game was started in this session.

## 1. Result

- It is a display duplicate in VP's own Lua, not a doubled benefit, and it is not specific to the 64-bit patch `[C]`.
- Cause `[C]`: `(1) Community Patch/Core Files/Overrides/ReligionOverview.lua`, function `RefreshBeliefs` (identical at tag
  Release-5.5 b0bce8c2f, lines 698-743). The first loop adds, for every religion with a holy city,
  `Game.GetBeliefsInReligion(eReligion)`; the second loop adds, for every player with `HasCreatedPantheon()`, that player's
  `GetBeliefInPantheon()`. A founder's religion is created with a copy of the founder's pantheon belief
  (`CvGameReligions::FoundReligion`, "Copy over belief from your pantheon", `CvReligionClasses.cpp`), and
  `HasCreatedPantheon()` stays true, so the founder's pantheon belief appears once under the religion and once as
  "<Adjective> Pantheon" (or "Unknown Pantheon" for a civ not met). Stock BNW's file avoids it with an if/elseif per player
  (religion beliefs, else pantheon); VP's rewrite (a "register religions founded by the same player" change) lost the elseif.
- Reporter's screenshots fit this `[I]`: Ancestor Worship under Confucianism and Polish Pantheon, God of Fire under Shinto and
  Unknown Pantheon, God of the Expanse under Catholicism and Incan Pantheon, Spirit of the Desert under Hinduism and Indonesian
  Pantheon, Goddess of the Home under Eastern Orthodoxy: each pair is a founded religion plus its founder's pantheon. It shows
  once religions exist, not only "when all are taken". Not checked against the save `[N]`.
- It shows in the 32-bit game too `[I]`: the Lua runs in the EXE's UI and does not touch the patch. Not run side by side `[N]`.

## 2. Benefit is not doubled `[C]`

The DLL guards this: wherever a player's kept pantheon is added on top of a religion (option `BALANCE_PERMANENT_PANTHEONS`),
it first checks `CvReligionBeliefs::IsPantheonBeliefInReligion(...)` ("prevent double counting", e.g.
`CvReligionClasses.cpp` faith from kills; `CvCity.cpp` at the 15114, 16079, 17084, 17394, 18047, 18483, 18587 sites;
`CvBuildingClasses.cpp` 6686; `CvBuilderTaskingAI.cpp` 6429, all on Release-5.5). A city has one majority religion, so a
belief present in both the pantheon and the religion counts once.

## 3. Fix (upstream's file) and what remains

Suggested fix for an upstream report (needs the owner's word before anything is sent, D95/D295): in the second loop skip a player
whose religion already holds the belief, e.g. skip when `pPlayer:HasCreatedReligion()` (or when
`Game.GetBeliefsInReligion(pPlayer:GetOwnedReligion())` contains `iBelief`). Not tested `[N]`.
Not done: loading the reporter's save on a VP 5.5 test copy and reading `GetBeliefInPantheon`/`GetBeliefsInReligion` for each
AI through the Lua channel (patch on and off); it needs MC-B's instance grant and would only confirm sections 1 and 2.

## Upstream's answer (2026-11-30)

On upstream issue LoneGazebo/Community-Patch-DLL#13718 (filed 2026-11-29 on the owner's word), azum4roll (a VP
maintainer) answered on 2026-11-30 04:55 UTC that a pantheon is its own religion: founding a religion does not replace it,
so the overview is right to list it, and skipping it would be wrong. So the second listing is VP's intended display, not a
fault. This file's reading of the code stands (the benefit is not doubled; `IsPantheonBeliefInReligion` guards it). What
changes is the verdict, from "display duplicate" to "intended" [maintainer's word].
