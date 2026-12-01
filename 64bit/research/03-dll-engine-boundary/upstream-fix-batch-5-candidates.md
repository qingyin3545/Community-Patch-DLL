# Upstream AI bugfix PRs #13710-#13713: which hunks are crash fixes, pin candidates (ticket 0938, 2026-11-29)

Ticket 0938 (account B, 2026-11-29 14:34-15:30 EST), branch `task-0938-upstream-ai-fix-candidates`. Read only: no fork
commit, no build, no game run, nothing posted upstream. Not to be confused with `upstream-fix-batch-5.md` (pin batch 5,
ticket 0551, the path finder's node cache): this file is a list of candidates for a later pin change.

## 0. Result

The upstream contributor notque opened four DLL pull requests on LoneGazebo/Community-Patch-DLL on 2026-11-29 (state
OPEN when read, 14:36 EST). They hold 90 diff hunks (20, 20, 31, 19) of AI fixes. **One hunk is a real out-of-bounds read** (#13710,
`CvTacticalAI::ExecuteSpotterMove`, section 2.1), **two are NULL-dereference guards on paths that need a rare or
inconsistent state** (#13711, `CvAIOperation::Move` and `CvAIOperationCityAttackNaval::Init`, 2.2 and 2.3), and **one
is a divide-by-zero guard that cannot be reached at our pins** (#13711, `PlanWorkerDistribution`, 2.4). Every other hunk
is an AI behaviour change (category b, not taken) or other (c). Two hunks that the PR texts present as memory-safety
fixes are not, at our pins: the "stale unit dereference" after an upgrade (#13710, `CvTacticalAI::ReviewUnassignedUnits`:
the old unit is killed with a delay and stays a valid object) and the `hpLimit[5]` "off-by-one" (#13710: the index is in
bounds; it is a value change). **No crash we have seen matches any hunk** (section 3). Proposed: four `fix` rows for the
next pin change after beta 6 (section 4); none is urgent.

## 1. Inputs and method `[C]`

| PR | Title | Head | Base | Size |
|---|---|---|---|---|
| #13710 | Fix Tactical, Danger Plots, and Military AI bugs | 91012928cd | b0bce8c2f (Release-5.5) | +33 -31, 5 files |
| #13711 | Fix Operational, Army, and Homeland AI bugs | 1da7370a16 | b0bce8c2f | +55 -43, 3 files |
| #13712 | Fix Economic, City Specialization, Production, Tech & Policy AI bugs | fc3107e089 | b0bce8c2f | +70 -40, 9 files |
| #13713 | Fix Diplomacy, Deal, Grand Strategy, and Minor Civ AI bugs | c9ff51d3f4 | b0bce8c2f | +90 -29, 5 files |

- Diffs: `gh pr diff <n> -R LoneGazebo/Community-Patch-DLL` (read only). All four are one commit on Release-5.5, the
  base of both our pins.
- Pins: x64 `x64-vp55-defer-render-events` ac472986a (`deps/dll.lock`), i0 `i0-vp55` a7949901d (`deps/i0.lock`).
- **Each whole PR merges onto each pin without a conflict** (`git merge-tree --write-tree --merge-base=Release-5.5 <pin>
  refs/pull/<n>/head`, rc 0 for all eight pairs, git 2.43). The pins themselves touch some of the PRs' files (x64:
  CvDangerPlots.cpp, CvTacticalAI.cpp/.h, CvHomelandAI.cpp, CvDiplomacyAI.cpp, CvMinorCivAI.cpp; i0: CvTacticalAI.h),
  but not the four candidate sites: `ExecuteSpotterMove` is unchanged in both pins (the x64 pin's only CvTacticalAI.cpp
  change is one `max<size_t>`), CvAIOperation.cpp is Release-5.5's in both, and the x64 pin's CvHomelandAI.cpp changes
  are four `make_pair` spellings.
- How to repeat without a fork clone that has the 5.5 pins (the local `Community-Patch-DLL` clone did not have
  ac472986a or a7949901d on 2026-11-29): a blobless bare clone into scratch, then fetch the PR heads.
  `git clone --bare --filter=blob:none <fork_url> C:/c5-64bit-work/<t>/fork.git` (14 MB, under a minute), then
  `git -C .../fork.git fetch --filter=blob:none https://github.com/LoneGazebo/Community-Patch-DLL.git
  refs/pull/13710/head:refs/pr/13710 ...`. `git show <rev>:<path>` then fetches single files. Do NOT run `git grep` on
  a whole revision of a blobless clone: it fetches every blob one by one (stopped after 2 minutes). The worktree guard of
  an isolated session refuses `git -C <scratch clone>` in compound commands; one git call per Bash call, or a Python
  script written with the Write tool that calls git, works.
- STL checks: both builds compile the DLL with `_SECURE_SCL 0` and `_HAS_ITERATOR_DEBUGGING 0`
  (`CvGameCoreDLLPCH.h` lines 110-116 at ac472986a; the x64 clang-cl build uses the MSVC STL in release, no hardening):
  a `std::vector::operator[]` past `size()` is not checked in either build.

## 2. The candidate hunks (category a)

### 2.1 #13710 `CvTacticalAI::ExecuteSpotterMove`: out-of-bounds read of `m_CurrentAirSweepUnits` `[C]`

Site: CvTacticalAI.cpp 3320-3338 at ac472986a (same lines at a7949901d and Release-5.5). The last-resort recon loop
runs `for (unsigned iI ...)` over the air-sweep units and, inside, a second `for (int iI = 0; iI < NUM_DIRECTION_TYPES;
iI++)` that shadows it. When a sweep is pushed and the unit is out of attacks, it calls
`UnitProcessed(m_CurrentAirSweepUnits[iI].GetID())` with the **direction** index 0-5.

- **Reachable in normal AI play.** `FindAirUnitsToAirSweep` (4489) fills the vector with at most
  `max(1, interceptors on the target)` units, so with 0 or 1 interceptors it has one element and any direction 1-5 reads
  past `size()`. The path runs from `ExecuteAttackWithUnits` and `PositionUnitsAroundTarget` when the target plot is not
  visible, no land or sea unit can spot it, and a fighter can sweep a visible neighbour (fighters have one attack, so
  `isOutOfAttacks()` is true after the sweep).
- **What is read.** `CvTacticalUnit` is 7 ints and a pointer: 32 bytes on x86, 40 on x64. The read is 4 bytes at
  32/40 x direction from the buffer start, up to 164 (x86) / 204 (x64) bytes in. Inside the vector's capacity (kept
  over `clear()`) it is a stale ID from an earlier fill this turn, a real unit of this player; past the capacity it is
  heap memory next to the block.
- **Effect.** Read only. The ID goes through `UnitProcessed` -> `m_CurrentTurnUnits.remove(id)` and
  `CvPlayer::getUnit(id)` (`FFreeListTrashArray::Get` checks the slot and the whole ID), so no write goes through a bad
  pointer. A stale real ID marks the wrong unit processed for the turn; the swept fighter is not marked. Garbage IDs
  do nothing. A fault needs the read to cross into an uncommitted page; for a block of a few dozen bytes that is very
  unlikely `[I]`. An ASan or page-heap build would stop here `[I]`.
- **Our builds.** Both have it, identically (no range check, section 1). On the 64-bit path a fault would end the
  server (its dump and the D118 report); on the 32-bit pin the game.
- **The fix** (the hunk): rename the inner index to `iDir`, so `aPlotsToCheck[iDir]` and
  `m_CurrentAirSweepUnits[iI]` index what they mean. **May change game results** when this fallback fires (the right
  fighter is marked processed, the stale-ID unit no longer is): a game-identity reference that passes through it would
  have to be remade. Not measured.

### 2.2 #13711 `CvAIOperation::Move`: uninitialised spread values and a NULL centre of mass `[C]` site, `[I]` reachability

Site: CvAIOperation.cpp 748-783 at both pins. `float fOldVarX, fOldVarY;` are written by
`CvArmyAI::GetCenterOfMass` only when it returns a plot; it returns NULL when no slot of the army resolves to a live
unit (`GetFirstUnit` returns NULL). After the moves, for an army with more than 3 used slots, the code compares
`pNewCOM == pOldCOM` and the spread values and then calls `OutputDebugString(... pNewCOM->getX(), pNewCOM->getY())`.
If both centres are NULL and the uninitialised floats pass the comparison, that is a NULL read.

- Needs an army with 4 or more used slots none of which is a live unit, before and after the moves.
  `UpdateCheckpointTurnsAndRemoveBadUnits` skips slots whose unit is gone (`if (pUnit == NULL) continue;`), so such
  slots can stay; `CvUnit::kill` normally takes the unit out of its army. Rare and not seen `[I]`. The read of
  uninitialised floats is undefined behaviour in both compilers (with clang the optimiser may fold it either way) `[I]`.
- The fix (the hunk): initialise the four floats to 0 and test `pNewCOM` before the debug line. **No game effect**: the
  condition only chooses whether a debug string is written.
- The `case ARMY_TYPE_AIR: break;` in the same hunk is a behaviour change (b): today `Move()` returns false for
  air armies (nuke operations), so they never reach `CheckTransitionToNextStage`. Not part of the candidate row.

### 2.3 #13711 `CvAIOperationCityAttackNaval::Init`: NULL target city `[C]` site, `[I]` reachability

Site: CvAIOperation.cpp 2524-2539 at both pins. When `pTarget` is NULL (or not coastal) and
`GetClosestCoastalCityPair` finds no pair, `pTarget` stays NULL; if `pMuster` is then NULL or not coastal,
`GetClosestFriendlyCoastalCity(m_eOwner, pTarget->plot(), 1)` reads through NULL.

- `CvPlayer::addAIOperation` does not refuse a NULL target (`PreconditionsAreMet` takes `pTarget ? pTarget->plot() :
  NULL`; the naval city attack has no override). `CvMilitaryAI` (around line 1036 at ac472986a) passes
  `pTargetPlot->getPlotCity()` unchecked from a cached attack target, so a target plot whose city is gone at that moment
  would give NULL. Not seen `[I]`.
- The fix (the hunk): `if (pTarget != NULL && (pMuster == NULL || !pMuster->isCoastal()))`. **No game effect** except
  where the old code would fault (with a NULL target and a coastal muster the block was skipped before as well).

### 2.4 #13711 `CvHomelandAI::PlanWorkerDistribution`: divide by zero, not reachable at our pins `[C]`

Site: CvHomelandAI.cpp 1324 at ac472986a (`iGlobalImprovementNeed / iAvailableWorkers`). The function returns early at
1243 when `GetNumUnitsWithUnitAI(UNITAI_WORKER, false, true) == 0`; with `bDefaultAI = true` that counts exactly the
units the later loop counts (default unit AI = worker), except units whose `plot()` is NULL, which the loop skips. So
the divisor is 0 only if every worker has no plot. Defensive guard; **no game effect**. Listed as a low row only
because it costs nothing.

## 3. Does any crash we have seen match? No `[C]`

- `research/06-tooling-and-workflows/known-crash-causes.md` K1-K38 (read 2026-11-29): no row names an AI function, a
  tactical or operational path, a divide by zero other than 0078 (religion AI, fixed in the pins, K20), or an
  `OutputDebugString` site.
- Fork issues (`gh issue list -R <fork>`, 2026-11-29 14:50): #6-#19; the only DLL crash, #19 (2026-11-29, `dll-fatal:
  ePlayer >= 0 && ePlayer < MAX_MAJOR_CIVS at CvDiplomacyAI.cpp:5311`), is a Lua binding given a city-state index
  (ticket 0926), not an AI path.
- Repository grep for `ExecuteSpotterMove`, `CvAIOperation::Move`, `CityAttackNaval`, `PlanWorkerDistribution`,
  `GetCenterOfMass`, `AirSweepUnits`: only profiler reports (`CvAIOperation::Move` as a hot function) and 4813's caller
  list, no fault.

## 4. Proposed pin rows (for the MC's pin ticket; no fork commit made)

All four on branch `i0` (x64 takes them by the i0 merge, as every pin did), after the pins' last rows, in this order.
Each applies alone on both pins (the sites are untouched by our commits, section 1). The commit column is empty
because this ticket makes no fork commit; the upstream column names the PR, so a base that contains the PR drops the
row (`tools/release/series/carry.tsv` contract).

```
fix	i0	<to be made>	Tactical AI: in the recon air sweep, mark the swept unit processed, not the unit at the direction index	#13710
fix	i0	<to be made>	AI operations: initialise the army spread values and check the new centre of mass before the progress warning	#13711
fix	i0	<to be made>	Naval city attack operation: do not read a missing target city when choosing a coastal muster	#13711
fix	i0	<to be made>	Worker distribution: return when no worker is available	#13711
```

Only the hunks of sections 2.1-2.4 go into these commits, not the PRs' other hunks (2.2's `ARMY_TYPE_AIR` case stays
out). Timing: the lock moves at the next pin change after beta 6; none of the four is a crash seen in the wild.
Severity for the MC's batching: 2.1 low-medium (a real out-of-bounds read on a normal AI path, read-only, a fault very
unlikely; may change game results), 2.2 and 2.3 low (NULL reads on rare states, no game effect), 2.4 lowest (not
reachable). D223 asks for known crash fixes before players: none of these four is a crash cause known to happen; the
MC rules whether D223 applies to 2.2/2.3.

## 5. Every other hunk

**(b) AI behaviour changes: not taken; they wait for upstream's merge so our DLL plays as VP does.**

- #13710: `ShouldIgnoreUnit` revealed camp for our team (fog leak); `GetAirUnitDamage` damage direction (and the removed
  kill-trade block); `BuyEmergencyBuilding` returns true when it bought; `UpdateAttackTargets` reverse target score (two
  loops); `UpdateDefenseState` CRITICAL/NEEDED order; `CheckSeaDefenses` checks the coastal plot; `DisbandObsoleteUnits`
  threshold (25 at war, else 75: today any unit under 75 is scrapped); `FindTacticalTargets` sets the unit before the
  civilian priority test (today the first civilian of a plot is tested with a NULL unit, which
  `IsHighPriorityCivilianTarget` handles; later ones with the previous civilian of the same plot, a live unit: no fault
  `[C]`); `PlotEmergencyPurchases` coastal water zones; `PlotNavalEscortMoves` moves in tiles; `ScoreAttackDamage`
  `hpLimit` values (index `eAggLvl` 0-4 into an array of 5, in bounds: `AL_NONE` = 0 reads 70 today, `AL_BRAVEHEART`
  reads the zero-filled fifth entry `[C]`) and garrison damage times the bias; `ExecuteUnitAssignments` `A_USE_POWER`
  pre/postcondition (today the batch returns false and the simulation restarts; no fault); `getNumVisiblePlotsRange3`.
- #13711: `GetGatherTolerance`; citadel guard score; `ARMY_TYPE_AIR` in `Move`; nuke flee plot; `FindClosestBarbarianCamp`
  passes the camp plot (today `GetPath(start, NULL)` returns an empty path, `CvPathFinder::GetPath` checks both plots
  `[C]`, so the function never accepts a camp); `UpdateCheckpointTurnsAndRemoveBadUnits` progress check; garrison
  retention; archaeologist to scrap (the old `end() - 1` is guarded by `!empty()`: no fault `[C]`); worker transfer
  `bEndTurn`; aircraft `break`; `bNewAmplifiesResource`.
- #13712: all of it (treasury buffer sign and era clamp in `DoHurry`/`DoPlotPurchases`, `FindSettlerToScrap`, island
  start count, `FindBestWonderCity` returns the city (today always NULL; callers handle NULL), `SelectProductionSpecialization`,
  `SetSpecialization` flavour update, operation unit production split and skip counter, `AI_chooseProduction` wonder
  interrupt, city-state wonder quests, accomplishment happiness, barbarian strategy order, `PropagateWeights` level (the
  tech and policy trees are acyclic, the recursion ends either way `[C]`), `WeighPolicy` hostility test and culture
  flavour, ideology choice with ruled-out branches).
- #13713: all of it (deal value cache key with `bIsAIOffer`, surrendering peace cost, Netherlands luxury floor, GPT
  inverse duration (`GetOneGPTValue` already returns at least 1: no divide by zero today `[C]`), third-party war value,
  phony-war peace, grand strategy victory checks and ratios, UN vote sign, `GetWarmongerThreat` owner,
  `DoDefection` skips dead and unmet majors).

**(c) Other: state consistency, no fault at our pins.**

- #13710 `CvTacticalAI::ReviewUnassignedUnits`: `continue` after an upgrade. Not a use after free: `CvUnit::DoUpgradeTo`
  ends with `kill(true)` (delayed death), so the old `pUnit` stays a valid object for `canMove()` and
  `SetTurnProcessed` `[C]`, CvUnit.cpp 14362-14475 and 2123.
- #13710 `CvTacticalDominanceZone::Extend`: `+=` instead of `-=` on a Y overflow. Only maps that wrap in Y; the centre
  goes through `CvMap::plot`, whose `coordRange` takes the coordinate modulo the height on a wrapped axis, so it never
  returns NULL for it; the centre is just wrong `[C]`.
- #13711 `CvArmyAI::AddUnit` passes the army ID as the unit ID to `removeFromArmy`, so a unit moved from one army to
  another stays in the old army's slot. Bookkeeping; `GetFirstUnit` already sanitises duplicates (its comment names
  "endless loops"). Wait for upstream.
- #13711 homeland `ReviewUnassignedUnits`: a human's automated sea unit stuck more than 7 turns away from home is
  scrapped or killed today (player-visible unit loss); the PR turns automation off instead, and marks air units
  processed. Not a crash; wait for upstream.
- #13713 `CvMinorCivAI::DoChangeAliveStatus(false)` also clears the rebellion flags. State of a dead city-state; no fault.

## 6. Notes for a later upstream merge

- The x64 pin's `VP64_SPEED_DANGER` keeps each enemy unit's reach for the danger maps; #13710's `ShouldIgnoreUnit` change
  makes the ignore rule depend on our team's revealed camp instead of the unit's own team. The merge is textually clean;
  whether the kept reach needs a new invalidation event for it was not checked.
- `CvPolicyAI::DoChooseIdeology` logs `vIdeologyPriorities[0..2]` without checking the size (three ideology branches in
  VP); unchanged by #13712, not a fault with VP's data.
