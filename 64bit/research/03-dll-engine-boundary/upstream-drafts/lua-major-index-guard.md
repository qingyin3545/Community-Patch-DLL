# Upstream: the city-state Lua bindings stop the game on a non-major index (draft for the owner, nothing sent)

Written 2026-11-29 for ticket 0902. Rules: D27 and D130 (nothing is sent without the owner's yes to the exact text) and
D95 (nothing sent upstream carries internal bug or decision ids, project names or cherry-pick lines). What the text
rests on: `../player-limits.md` sections 9 and 9.1, and the binding list in ticket 0902.

## Checked first (2026-11-29 02:05 EST)

- Upstream `master` is `b0bce8c2f` ("5.5 Release", committed 2026-11-24). `lCanMajorBullyGold` there still reads the
  index with `lua_tointeger(L, 2)` and calls `CanMajorBullyGold` unchecked, and the binding search finds the same 46
  bindings as at our pins.
- The patch applies to `master` without conflict: fork copy branch `up-0902-lua-major-index-guard` = `b0bce8c2f` +
  `f7fcedbb1` + `34b0f7448` (the second commit moves the log's caller lookup to stack level 2; local, not pushed).
  Neither message carries a cherry-pick line. Squash the two into one commit with the first one's message before a
  pull request (impl-0902b, 2026-11-29).
- `gh search issues` for `CanMajorBullyGold` finds nothing. `gh search prs` for `MAX_MAJOR_CIVS` finds nothing on the
  Lua bindings: #13690 and #13705 (both open) are about saves and espionage tables.

## Proposed form

A pull request with the one commit, after the beta like the other upstream drafts (D130). An issue text is not needed:
the pull request text says what goes wrong. The owner's decision: send this pull request, yes or no (recommended: yes,
once the h3 build has played with it).

## Text (D95-clean)

> **Title:** Lua: refuse a non-major player index in the city-state bindings
>
> Many `CvMinorCivAI` functions take the index of a major civ and start with `PRECONDITION(ePlayer < MAX_MAJOR_CIVS)`.
> That check is live in release builds: `CvPreconditionFailedFormat` shows its dialog and then traps. Their Lua
> bindings pass the Lua argument through unchecked. So any script that asks, for example,
> `Player.CanMajorBullyGold(cityState, otherCityStateID)`, or passes `-1`, ends the game. A player's game stopped
> exactly this way, in `CanMajorBullyGold` with the first city-state slot as the index. The calling script is not known.
>
> This PR makes the 36 bindings that reach such a check test the index first. Outside `[0, MAX_MAJOR_CIVS)` they make
> no call and return what the function itself returns for a major it has no record of: `false`, `0`, `-1`
> (`NO_QUEST_DATA`, `NO_TURN`, the contest value, the pledge turns, the spawn counter's reset value) or an empty
> string. The setters do nothing. A valid index takes exactly the old path.
>
> The first 20 refusals are written to `CustomMods.log` with the binding's name, the index and the Lua caller's
> position (`luaL_where`), so the script that made the call can be found.
>
> The 36 bindings:
> - With the check in the called function:
>   - friendship: `GetMinorCivFriendshipAnchorWithMajor`, `GetRestingPointChange`, `ChangeRestingPointChange`,
>     `SetRestingPointChange`
>   - quests: `IsMinorCivActiveQuestForPlayer` (and `GetActiveQuestForPlayer`), `GetMinorCivNumActiveQuestsForPlayer`,
>     `IsMinorCivDisplayedQuestForPlayer`, `GetMinorCivNumDisplayedQuestsForPlayer`, `GetQuestData1/2/3`,
>     `GetQuestTurnsRemaining`, `GetRewardString`, `GetExplorePercent`, `GetXQuestBuildingRemaining`,
>     `GetQuestSpyMissionString`, `QuestSpyActionsRemaining`, `IsMinorCivContestLeader`,
>     `GetMinorCivContestValueForPlayer`
>   - unit spawning: `IsMinorCivUnitSpawningDisabled`, `GetUnitSpawnCounter`, `SetUnitSpawnCounter`
>   - pledges: `GetTurnLastPledgedProtectionByMajor`, `GetTurnLastPledgeBrokenByMajor`
>   - bullying: `CanMajorBullyGold`, `GetMajorBullyGoldDetails`, `CanMajorBullyUnit`, `GetMajorBullyUnitDetails`,
>     `GetMajorBullyAnnexDetails`
>   - other: `IsMinorCivRouteEstablishedWithMajor`, `CanMajorGiftTileImprovement`
> - With the check further down:
>   - `GetMinorCivFriendshipWithMajor`, `GetPledgeProtectionInvalidReason` (both through
>     `GetEffectiveFriendshipWithMajor`)
>   - `SetMinorCivActiveQuestForPlayer` (`AddQuestForPlayer` indexes `m_QuestsGiven` before the check)
>   - `GetFriendshipFromGoldGift` (through `IsActiveQuestForPlayer`)
>   - `DoMinorLiberationByMajor` (it changes state first, then reaches `GetBaseFriendshipWithMajor`)
>
> Not changed, because the binding or the function already returns early outside the range:
> `ChangeMinorCivFriendshipWithMajor`, `GetFriendshipChangePerTurnTimes100`, `CanMajorProtect`,
> `CanMajorStartProtection`, `CanMajorWithdrawProtection`, `GetMinorCivBullyGoldAmount`, `GetMajorBullyValue`,
> `CanMajorGiftTileImprovementAtPlot`, `AddMinorCivQuestIfAble`, `Unit.IsUnitValidGiftForCityStateQuest`.
>
> Found by listing every `CvMinorCivAI` function that bounds a parameter by `MAX_MAJOR_CIVS` in a `PRECONDITION`,
> following the calls inside `CvMinorCivAI` that pass it on, and reading each binding that passes a Lua value into it.
>
> Built for x86 (release, clang) and x64. Each binding was called on a live city state with a city-state ID,
> `MAX_MAJOR_CIVS`, `-1` and `100`: each returned the value above, and the game went on.

The last sentence holds: the probe games ran on 2026-11-29 on x86 and x64 release builds and an x64 build with 43
majors, each PASS (`../player-limits.md` 9.1, "Probe games"). (Replaced: "holds only once the probe games have run".)
Note for the text's reader, not for the PR: the log line reads the caller at stack level 2 because every binding is
registered behind `protectedWrapperAux`; the squashed commit carries the comment that says so.

## Related, not in the text

`Player.GetQuestSpyMissionString(major, quest)` for a major without that spy quest stops the game too: `GetQuestData1`
returns -1, and `GC.getCityEventChoiceInfo(-1)` fails its own `PRECONDITION(e > -1)`. The index is valid there, so
this is a different defect. It could be a second small PR if the owner wants one; no text is drafted.
