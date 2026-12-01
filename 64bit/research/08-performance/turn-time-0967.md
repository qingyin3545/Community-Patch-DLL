# Turn time, measure first: the diplomacy AI on many majors (ticket 0967)

Ticket 0967 (from ticket 0911's draft D4, `turn-time-now.md` 5.2), impl-0967 on account B, 2026-11-30. The 13 % of a
late Large 21-major AI turn that 0911 put on the diplomacy AI, split by function and by what it scales with; whether
`DoUpdateGlobalPolitics` and `DoContactMajorCivs` recompute per-pair values that do not change within a turn; and what
`[Extras] DeferAIDiplomacy` does to a headless AI turn. No DLL change; every fix is a draft for its own ticket.
Marks: `[L]` measured here, `[C]` read in the code at the x64 pin 79e4e8100 (`CvGameCoreDLL_Expansion2/`, line
numbers of that commit), `[I]` inferred.

**In brief.** On the Large save L (20 living majors, 19 city states, turns 201-209) the diplomacy AI's 13.0 % (0.30 s
of a 2.33 s turn, release-pgo, oldpc) is three things: **war and peace events 4.3 %** (0.10 s per turn on average; a
new war pair costs about 0.13 s, and both of the window's declarations brought two defensive-pact partners in, so turns
203 and 205 are the window's two slowest, about +0.4 s), more than half of it tactical analysis map rebuilds inside
the re-evaluations every met major runs after each war pair; **the approach selection 1.9 %** (0.044 s; 2.15 % with four runs), about 60 us
per call on both saves and two calls per ordered pair of met majors per turn, so it grows with the square of the
majors (760 calls per L turn, 86 per G turn); and **the turn-start updates after an event** (danger plots and own
tactical map rebuilt in `DoUpdateWarStates`, then rebuilt again in `doTurnPostDiplomacy`) 1.8 %. Per-pair values that
do not change within a turn: yes, in the approach selection (`IsPotentialMilitaryTargetOrThreat` for every third
major inside every pair's call, the gold lost from a war five times per pair per turn); not materially in
`DoContactMajorCivs`, whose 3.6 % is mostly war declarations made by statements (2.2 %). Ranked fixes, all exact in
intent and each needing a verify define: section 7. **DeferAIDiplomacy does nothing to a headless AI turn** (L +0.5 %,
G -0.1 %, neither significant, games IDENTICAL; the autoplay observer leaves no human to contact): section 5.

## 1. Data and method

**Profiles** `[L, oldpc, 2026-11-29]`: 0911's sampled runs of job `20261129-200811-231b` (quiet) and
`20261129-205255-3387` (rel, not quiet), CPU mode, 10 ms tick, expanded inline-aware by `inline0911.py`
(`turn-time-now.md` 1, 3): L-pgo two runs (10,729 walks over turns 201-209), L-rel two runs (14,740), G-pgo three runs
(12,645 over 351-354). Builds: the x64 pin 79e4e8100 release-pgo DLL `9b90c03e...` (profile `8fe13cfb...`) and its
plain release `2f55b11b...`, server.exe `8740c8bf...`; the Release-5.5 test database `d27ffe6b...` (statistics logging
on); AI logging off. Games: L = `HI-0771-LC21B55-T200` (Communitu_79a, Large, 21 majors, 20 alive, 19 city states,
turn 200), G = `VP55-HUGE_0350-B` (Continents, Huge, 8 majors, 7 alive, 21 city states, turn 350). Seconds below are
a share times the arm's grade A seconds per AI turn from 0911 (L pgo 2.325, rel 2.706, G pgo 4.159): an attribution,
not a timing of the function. The +- is the 95 % sampling error of a share (`1.96 sqrt(p(1-p)/walks)`).

**The split** (`perf/evidence/0967/diplo0967.py`, output `perf/evidence/0967/diplo-0911-profiles.txt`) `[L]`: the
family is 0911's (any stack with a `CvDiplomacyAI::` frame); each stack goes to exactly one part: **E** a war or peace
event (the stack holds `CvTeam::DoDeclareWar` or `CvTeam::DoMakePeace`, whoever started it), **T.f** inside
`CvDiplomacyAI::DoTurn` by DoTurn's child f, **O.c** elsewhere by the caller of the outermost diplomacy frame. The same
file has every event's cost by origin, the tactical map rebuilds by who started them, the approach selection's
children and part T three frames deep.

**Two more L runs and a def run** `[L, oldpc, 2026-11-30]`: job0967's sampled runs (job `20261130-051440-4a04`, after
its timed rounds, alone on the host) L-pgo-3 and L-pgo-4 (5,427 and 5,407 walks) were merged with 0911's two into
"L pgo, 4 runs" (21,563 walks; seconds by the series' pgo 2.348 s/turn), and L-def-1 (5,378) is the def arm's
(section 5); output `perf/evidence/0967/diplo-l4-def.txt`, symbolized by `inline0911.py` against the same DLL and PDB.
The four-run shares agree with the two-run ones within the sampling error; the tables give both.

**Counts** `[L, workstation, 2026-11-30, functional runs, no timing]`: the same DLL and server, L 200-210 and G
350-355 played with the DLL's AI logging on (`dll_log_flags` 15, `dll_logs=1`); met major pairs per turn from
`diplomacyai_log_*.csv`, war declarations from `militaryailog_*.csv` ("War Declared!"), peace from
`diplomacyai_messages_log_*.csv`. Evidence `perf/evidence/0967/counts-ws.txt`. The logs of 17 of L's 20 AIs were
written (none for Denmark, the Maya, the Netherlands; not chased); the 17 meet 19.1 majors each, so all 20 meet all
`[I]`. G: 7 AIs, 6.1 met majors each.

## 2. The 13 % by part (acceptance 1, by function)

% of all sampled cycles of the window; s = seconds per AI turn attributed (pgo, 0911's two L runs and three G runs);
the last column is the four-run L profile.

| Part | L pgo | L s | L rel | G pgo | G s | L pgo, 4 runs |
|---|---|---|---|---|---|---|
| **diplomacy family, all** | **12.99 +- 0.64** | 0.302 | 14.04 | **4.22 +- 0.35** | 0.176 | **13.34 +- 0.45** |
| E: war and peace events | **4.27 +- 0.38** | 0.099 | 4.15 | 0.87 | 0.036 | 4.19 +- 0.27 |
| - of it tactical map rebuilds | 2.15 +- 0.27 | 0.050 | 2.03 | 0.43 | 0.018 | 2.13 +- 0.19 |
| T: `DoUpdateGlobalPolitics` | 2.18 +- 0.28 | 0.051 | 3.06 | 0.12 | 0.005 | 2.41 +- 0.20 |
| - approach selection `SelectBestApproachTowardsMajorCiv` | 1.90 +- 0.26 | 0.044 | 2.57 | 0.12 | 0.005 | 2.15 +- 0.19 |
| T: `DoUpdateWarStates` | 1.56 +- 0.23 | 0.036 | 1.49 | 0.49 | 0.021 | 1.67 +- 0.17 |
| - danger plot rebuild (`IsInDangerFromPlayers` > `GetPlotDanger` > `UpdateDanger`) | 1.09 +- 0.20 | 0.025 | 0.87 | 0.22 | 0.009 | 1.10 +- 0.14 |
| - tactical map rebuild (`GetZoneByCity` > `RefreshIfOutdated`) | 0.47 +- 0.13 | 0.011 | 0.55 | 0.28 | 0.012 | 0.54 +- 0.10 |
| T: `DoContactMajorCivs` (no war declared in the stack) | 1.41 +- 0.22 | 0.033 | 1.48 | 0.00 | 0.000 | 1.50 +- 0.16 |
| T: `DoUpdatePlayerStrengthEstimates` | 0.94 +- 0.18 | 0.022 | 1.22 | 0.09 | 0.004 | 0.92 +- 0.13 |
| T: `DoContactMinorCivs` (`DoUpdateMinorCivProtection` > `CanMajorStartProtection` > trade-route path test) | 0.61 +- 0.15 | 0.014 | 0.58 | **1.01** | 0.042 | 0.62 +- 0.11 |
| O: `CvPlayer::acquireCity` (re-evaluations after a city changes hands) | 0.48 +- 0.13 | 0.011 | 0.44 | 0.62 | 0.026 | 0.49 +- 0.09 |
| T: `MakeWar` (no declaration in the stack: `RequestBullyingOperation`, city attacks) | 0.11 | 0.003 | 0.19 | 0.62 | 0.026 | 0.10 |
| the rest (sane targets 0.22, land disputes 0.08, peace willingness 0.11, opinions 0.05, `GetUnfriendlyMajors` 0.19, building grand-strategy value 0.25, `makeHasMet` 0.17, ...) | 1.4 | 0.03 | | 0.4 | | 1.5 |

**Reading `[L for the shares, C for the structure]`:**

- **0911's "DoContactMajorCivs 3.6 %" is mostly war**: 2.2 points of it are declarations made through statements
  (`DoContactPlayer` > `DoSendStatementToPlayer` > `DeclareWar`, a cooperative-war or a defensive-pact path) and are
  in E here. What stays is 1.41 %: denouncements (`DoSendStatementToPlayer` without a war, 0.55, which re-evaluate the
  denounced player), luxury and strategic trades (0.19 each), third-party war and peace trades (0.17, 0.03-0.14).
- **Every war or peace costs the whole field**: E is 0.87 % of G but 4.27 % of L. The window's events (counts):
  L 201-209 two declarations, each bringing two defensive-pact partners in (turn 203 Russia on France, joined by the
  Netherlands and Venice; turn 205 Spain on England, joined by Siam and the Celts: 6 new war pairs), five peace
  treaties between majors and three with city states; G 351-354 one declaration (turn 352, Ethiopia on Persia), one
  peace between majors. `MakeWar` / statement declarations are 3.74 % of L (0.78 s over the 9 turns: **0.13 s per new
  war pair**) and 0.73 % of G (0.12 s for its one pair). 0911's per-turn times show it: L turns 203 and 205 are 2.723
  and 2.738 s against 2.005-2.368 s for the other seven.
- **`DoUpdateWarStates`' cost is not its own**: 1.56 % of L, of which 1.09 is the danger plots and 0.47 the tactical
  maps it is the first to read after a war or peace made them dirty (section 4.3).
- **The city-state protection test is G's largest diplomacy part** (1.01 % of G, 0.6 % of L): `CanMajorStartProtection`
  > `CanMajorProtect` > `CvGameTrade::CanCreateTradeRoute` > `IsValidTradeRoutePath`, one per (major, city state) pair
  per turn; it is the trade-path cache's caller that 0911's rank 1 (the trade package) already covers.

## 3. By pair count (acceptance 1, by pair count)

| What | Runs per turn | L per turn | G per turn | Cost per unit `[I: share x s/turn / count]` |
|---|---|---|---|---|
| approach selection, steady (`DoUpdateGlobalPolitics`: two passes, strategic `:14362` and normal `:14366`, one call per met major not a vassal `:14577-14580`) | 2 x AIs x met majors | 2 x 20 x 19 = 760 | 2 x 7 x 6.1 = 86 | 58 us per call on L (0.044 s / 760; 67 us from the four runs, 0.051 s) and on G (0.005 s / 86, +-50 %) |
| `IsPotentialMilitaryTargetOrThreat` inside each approach call (`:18542-18587`, "DANGEROUS NEIGHBORS", every other major) | 2 x AIs x met majors x majors | about 760 x 19 = 14,400 | about 86 x 6 = 520 | 1.2 us per call on L (0.017 s, 0.75 %); G 0.00 % (the cheap proximity test ends most calls `[I]`) |
| `CalculateGoldPerTurnLostFromWar` (`:18377`, again inside `IsWarWouldBankruptUs` `:20678` -> `:13544`, and in `DoUpdateSaneDiplomaticTargets` `:13518`) | 5 x AIs x met majors | 1,900 | 215 | about 8 us per call on L (0.69 % + 0.08 %, 0.018 s) |
| contacts (`DoContactMajorCivs` > `DoContactPlayer`, once per met AI major `:35571` (humans `:35588`), about 40 statement and offer tests each) | AIs x met majors | 380 | 43 | 87 us per pair on L (0.033 s / 380); G about 0 |
| strength estimates (`DoUpdatePlayerStrengthEstimates`, per met player: `GetDefensiveWarAllies` / `GetOffensiveWarAllies` both ways `:11223-11246`, each a loop over every player) | AIs x players x players | n^3 | | 0.022 s on L, 0.004 s on G |
| a war declaration (`CvTeam::DoDeclareWar`: every met major re-evaluates, `:2058-2076`) | per new war pair x met majors | 6 pairs in 9 turns | 1 pair in 4 turns | 0.13 s per war pair on L (19 majors re-evaluate: about 7 ms each), 0.12 s on G (6 majors: about 20 ms each; G's maps are twice the plots) |

So the steady part grows with the number of ordered major pairs (n^2), the approach selection's inner threat test with
n^3, and each war pair with n. **On the 43-civilisation build** (D146, 42 majors) the same per-call costs give
`[I, extrapolated, not measured]`: approach selection 2 x 42 x 41 = 3,444 calls, about 0.20 s per turn; its inner
threat test 3,444 x 41 = 141,000 calls, about 0.17 s; a war pair about 42 re-evaluations, about 0.3 s.

## 4. Per-pair values recomputed within a turn (acceptance 2)

### 4.1 `DoUpdateGlobalPolitics`: yes `[C; values L-pgo]`

`CvDiplomacyAI::DoTurn` (`:9285-9380`) runs, in order, the military updates, the opinion update and then
`DoUpdateGlobalPolitics` (`:14359-14370`): `DoUpdateMajorCivApproaches` strategic, competitors, pairing, league ally,
`DoUpdateMajorCivApproaches` normal, planning exchanges, league ally again, minor approaches. Each
`DoUpdateMajorCivApproaches` calls `SelectBestApproachTowardsMajorCiv(ePlayer, ...)` (`:15228-21115`, about 5,900
lines) for every met major. Inside one call, values that depend on us and a third player only, or on one player only,
and that nothing in the pass writes:

| Value | Where | Recomputed | Share of L (pgo) | If computed once |
|---|---|---|---|---|
| `IsPotentialMilitaryTargetOrThreat(eLoopPlayer, true)` for every major eLoopPlayer | `:18546`, the deterrence loop `:18542-18587`; the rest of that loop's terms read us and eLoopPlayer only, except the halving when we are at war with ePlayer and not with eLoopPlayer (`:18568`) and the team test against ePlayer's team (`:18546`) | n - 1 times per (pass, eLoopPlayer) | 0.75 % (0.017 s) | once per pass and eLoopPlayer: about -0.71 % |
| `CalculateGoldPerTurnLostFromWar(ePlayer)` | `:18377`; inside `IsWarWouldBankruptUs` `:20678` (-> `:13544`); `DoUpdateSaneDiplomaticTargets` `:13518` earlier in the same DoTurn | 5 per pair per turn | 0.33 + 0.36 + 0.08 % | once per pair per DoTurn: about -0.6 % |
| our and their `IsCloseTo{WorldConquest,DiploVictory,SpaceshipVictory,CultureVictory}` | `:15263-15271` | 8 per call | about 0.1 % | per player per pass |
| `CvLeagueAI::EvaluateAlignment(ePlayer, true)` | `:16767` | 2 per pair (two passes) | 0.11 % | once per pair: -0.05 % |

Why they are constant through a pass: `SelectBestApproachTowardsMajorCiv`'s own body writes only
`SetCivApproach`, `SetCivStrategicApproach`, `SetPlayerApproachValue` and `SetPlayerStrategicApproachValue` (every
`Set*(` call in `:15228-21115`; the callees were not followed) `[C]`, and nothing the gold, trade or league values
read. The threat test reads our own approach only where `bFromApproachSelection` makes it skip it (`:32486`,
`:32500`; `AvoidExchangesWithPlayer(..., bIgnoreSelfApproach = true)` `:32457`, `:32493` -> `:22872`); its
`GetOffensiveWarAllies(ePlayer, false, /*bReverseMode*/ true)` (`:32465`) runs `GetWarAllies`' reverse branch
(`:1595-1834`), which reads their team's friendships, liberations, coop-war states, vassals and pacts and no approach,
opinion or `AvoidExchangesWithPlayer` `[C]`. Teammates' approaches are read, but a teammate's pass does not run inside
ours. Between the two passes `DoUpdateMajorCompetitors`, `DoRelationshipPairing` and `DoUpdatePrimeLeagueAlly` run, so
the safe cache scope for the threat test is one pass `[I]`; for the gold lost it is the DoTurn from
`DoUpdateSaneDiplomaticTargets` (`:9334`) to the end of `DoUpdateGlobalPolitics` (`:9339`): contacts, deals and war
declarations, which do change it, come after (`MakeWar` `:9349`, the contacts `:9350-9351`) `[C for the order; I that
nothing between writes trade routes or deals]`. A fix keeps a verify define that recomputes and compares.

### 4.2 `DoContactMajorCivs`: not materially `[C; values L-pgo]`

`DoContactMajorCivs` (`:35472-35593`) calls `DoContactPlayer` (`:35595`) once per valid AI major, then once per human
(single player). `DoContactPlayer` runs about 40 statement and offer tests in a fixed order, each on (us, ePlayer);
each can make a deal or a statement that changes what the next test sees, so a test's inputs are not constant through
the loop. The only per-pair value computed in more than one test is `AvoidExchangesWithPlayer(ePlayer)` (once at the
top, `:35652`, then again inside some offers `[I, not read for every offer]`). The measured steady part (1.41 %) is
the tests themselves; 2.2 points of the inclusive 3.6 % are war declarations, section 4.4.

### 4.3 Rebuilt at a player's turn start, rebuilt again moments later `[C; values L-pgo / G-pgo]`

A war or peace ends in `CvPlayerManager::Refresh(true)` (`CvPlayerManager.cpp:16-42`, from `CvTeam::declareWar`
`CvTeam.cpp:1237` and `DoNowAtWarOrPeace` `:2185`): every living player's danger plots are marked dirty and its
tactical analysis map invalidated. Each player who plays after that in the same turn then:

1. in its diplomacy `DoTurn`, `DoUpdateWarStates` (`:9311` -> `:10657`) reads every own city's tactical zone
   (`:10699-10700`) and enemies' (`:10768-10769`), and the plot danger (`CvCity::IsInDangerFromPlayers` ->
   `CvPlayer::GetPlotDanger`, `CvPlayer.cpp:47709-47726`: `UpdateDanger` when dirty): **both rebuilt**;
2. in `doTurnPostDiplomacy` (`CvPlayer.cpp:10382-10395`): `UpdateCityThreatCriteria` (`:10388`) reads the own map
   (a rebuild if still invalid), `UpdateDangerPlots` (`:10391` -> `:9802`) **rebuilds the danger plots
   unconditionally**, and `GetTacticalAnalysisMap()->Invalidate()` (`:10393`) **drops the own map**, which the tactical
   AI rebuilds at its first read.

Measured: danger 1.09 % + own and enemies' maps 0.47 % in step 1, 0.20 % in `UpdateCityThreatCriteria` before its
Invalidate = **1.76 % of L (0.041 s)**, 0.80 % of G (0.033 s). Only the own map's and the danger plots' first build
is redone; the enemies' maps built in step 1 stay valid (an AI's map is "up to date" while it is not the active player,
`CvTacticalAnalysisMap.cpp:584-604`). The danger rebuilds are not identical operations: `UpdateDanger`
(`CvDangerPlots.cpp:131-180`) runs in turn-change mode when `m_iTurnBuilt` is an older turn (step 1) and in war-change
mode when it is this turn (step 2). Whether step 2 reproduces step 1's contents when no unit or war changed between
them is the fix's proof `[I]`. The tactical map reads units, visibility, war states and cities' danger-of-falling
(`CvTacticalAnalysisMap.cpp:405-1022`); the four `Update*` calls between step 1 and the Invalidate are not seen to
write them `[I]`.

### 4.4 A war declaration re-evaluates every met major per war pair `[C; values L-pgo]`

`CvTeam::declareWar` (`CvTeam.cpp:1230-1238`) -> `DoDeclareWar` (`:1241`): `DoNowAtWarOrPeace` for both teams
(`:1778-1779`, each ending in `Refresh(true)`), then every major notes the declaration (`DoPlayerDeclaredWarOnSomeone`)
and a second loop (`:2058-2076`) runs `DoReevaluatePlayers(..., bMajorEvent = true)` in every major that has met the
attacker (`DoReevaluateEveryone` on the attacker's team): war damage, `DoUpdateWarStates` (map and danger rebuilds),
strength estimates, warmonger threats, easy and sane targets, one opinion per re-evaluated player, both approach
passes for the attacker's team, peace willingness (`CvDiplomacyAI.cpp:14387-14491`). City-state allies then join
(`DoDeclareWar` each, with their own Refresh), a defensive pact partner's war is another `DoDeclareWar` with its own
re-evaluation loop, and `declareWar` ends with one more `Refresh(true)`, which invalidates every map the loops rebuilt.
Measured: 0.13 s per new war pair on L, of which 57 % map rebuilds (E.map 2.15 of E 4.27 %). The rebuilds are read by
the re-evaluations themselves (each major's war state is computed on maps that include the new war), so dropping them
changes results; no identity-preserving cut was found `[I]`. Options that change the AI's results (one re-evaluation
per major after a whole defensive-pact cascade instead of one per war pair; war states from the previous maps) are
gameplay changes for upstream or the owner, not speedups under the 0504 identity rule.

## 5. DeferAIDiplomacy on a headless AI turn (acceptance 3)

**Result: no effect, and none possible.** A headless AI turn with `[Extras] DeferAIDiplomacy = 1` plays the same game
in the same time as without it (L +0.0124 s, CI -0.024..+0.049, not significant; G -0.0041 s, CI -0.044..+0.036; both
statscmp IDENTICAL), because the server's autoplay moves the human to the observer slot, so no AI contact has a human
target and the queue never fills (queued 0 in every run). Its saving, the human's wait on leader screens during the AI
turn (`deferred-ai-deals-spec.md` 2.1, 4 risk 5), exists only with a human seat and needs a headed run.

**Method** `[L, oldpc, 2026-11-30 05:15:49-05:32:44 EST]`: job `20261130-051440-4a04` (`perf/evidence/0967/job0967.py`,
submitted by `submit0967.py` after MC-B's grant, quiet: alone, no other job; 446 samples with the owner's interactive
session, D64), 0911's inputs unchanged (`perf/evidence/0911/inputs.json`, checked by SHA-256 on the host). Arms, the
same files (release-pgo DLL `9b90c03e`, server.exe `8740c8bf`): **pgo** = no options file (every option at its
default); **def** = server.cfg `options_file=` an options file with `[Extras] EnableGameplayChanges = 1` and
`DeferAIDiplomacy = 1` (hostruns writes no options file; the job adds the key for the def arm's runs). Interleaved, order
rotated each round, AI logging off, `perf/tbjobs/analyze.py`. Before it, smoke job `20261130-051203-bc68` (2 turns per
game, not quiet) and a workstation functional run (`count0967.py --def`) checked the arm.

```
Metric / tool:        seconds per AI turn (server turn-times.tsv, boot and load excluded), perf/tbjobs/series.py
                      through perf/evidence/0967/job0967.py; perf/tbjobs/analyze.py --ref pgo
Builds:               pgo and def = x64 79e4e8100 release-pgo DLL 9b90c03e (profile 8fe13cfb), server.exe 8740c8bf;
                      def adds options_file= [Extras] EnableGameplayChanges = 1, DeferAIDiplomacy = 1
Game / config:        L = HI-0771-LC21B55-T200 200->210, G = VP55-HUGE_0350-B 350->355; Release-5.5 test database
                      d27ffe6b (statistics logging on, D35); AI logging off
Series:               oldpc (i7-6700K 4C/8T, RTX 2080 driver 32.0.16.1088), L 12 and G 8 interleaved runs per arm
Result L:             pgo 2.348 s/turn (sd 0.029, cv 1.25 %, 95 % CI 2.329-2.367)
                      def 2.361 s/turn (sd 0.052, cv 2.19 %, 95 % CI 2.327-2.394)
                      def - pgo = +0.0124 s/turn (+0.53 %), 95 % CI -0.0242..+0.0490 (Welch), not significant,
                      detectable ~0.048 s; paired by round +0.0124 (CI -0.0051..+0.0298); without rounds 3-4
                      (Defender 8-15 s and a python process 42-88 s of CPU in those four runs, both arms) paired
                      +0.0015 s (+0.06 %, CI -0.0064..+0.0094, n 10)
Result G:             pgo 4.222 (sd 0.045, cv 1.06 %), def 4.217 (sd 0.025, cv 0.58 %);
                      def - pgo = -0.0041 s/turn (-0.10 %), 95 % CI -0.0444..+0.0361, not significant
Per turn L (s):       pgo 200 2.396, 201 2.029, 202 2.104, 203 2.735, 204 2.278, 205 2.762, 206 2.386, 207 2.242,
                      208 2.246, 209 2.304; def within 0.05 s of it on every turn
Memory:               peak working set L 185 / 185 MB, G 220 / 220 MB; peak private L 252 / 252, G 287 / 287 MB
Machine load:         total CPU mean 17.5 % (job), 18.2-18.7 % per arm
Correctness:          statscmp def vs pgo, round 1: L IDENTICAL (16 tables, 64,684 rows), G IDENTICAL (15 tables,
                      56,752 rows): the row counts of 0911's and 0939's windows
Server lines:         every def run: "defer-ai-diplomacy: [Extras] DeferAIDiplomacy: in effect (...); told the DLL on"
                      and "on (source: the server), in effect in this game yes; queued 0, shown at turn start 0,
                      withdrawn 0, shown as stock 0; AI turn holds skipped 0, turn handover holds skipped 0";
                      every pgo run "off ... in effect in this game no; queued 0, ..." (defer-lines.json, 43 runs)
Grade:                A for G; L A by the job's rules (alone), with rounds 3-4 disturbed as above
```

The four sampled runs agree: the diplomacy family is 13.34 % +- 0.45 of L in pgo (four runs) and 13.40 % +- 0.91 in
def (one run), the same split (`diplo-l4-def.txt`) `[L]`. Why nothing can change `[C]`: in DoTurn the only site that
`IsDeferred()` changes without a human target is the end-of-contacts cancel (`CvDiplomacyAI.cpp:9358`:
`CancelProposedDealsWithAIs` instead of `DoCancelAllProposedDealsWithPlayer`, the same deals when no human holds one);
the others are hot seat (`CvGame.cpp:9314`, `CvPlayer.cpp:10338`), network multiplayer (`CvGame.cpp:8478`) and the
request queue (`CvDiplomacyRequests.cpp:179`, reached only for a human target). The server's `ARM:` line shows the
autoplay's observer: `Game.SetAIAutoPlay(N, 0); active player 21` on L. This agrees with 0786's AI-only identity runs
(`deferred-ai-deals-spec.md` 7.8 P3: every counter 0, IDENTICAL).

Evidence: `perf/evidence/0967/oldpc-4a04/` (series.json, turnbench.json, analysis.txt and compare-def-pgo.txt per
game, defer-lines.json, job0967.json, machine.txt, queue-record.json, the three profiles' report.txt and window.json);
ledger run records under the job's `out/<game>/ledger` (fetched to `C:/c5-64bit-work/0967/oldpc-4a04`, not
committed); raw samples under `C:/c5-64bit-work/0967/oldpc-4a04/out/profile/` (not committed).

## 6. Commands

For the runbook (section 5; `runbook.md` is not in this ticket's touches: for the MC to add). Git Bash, from the
worktree root.

```
### 5.x I want the diplomacy AI's share split into events, per-turn updates and the rest (0967, 2026-11-30, [L])
I=C:/c5-64bit-work/0911/inline        # inline0911.py's output folders (folded.txt), runbook 5.x of 0911
python -I -X utf8 perf/evidence/0967/diplo0967.py L-pgo=$I/L-pgo:2.325:10729 L-rel=$I/L-rel:2.706:14740 \
    G-pgo=$I/G-pgo:4.159:12645 > perf/evidence/0967/diplo-0911-profiles.txt   # NAME=DIR[:S_PER_TURN:WALKS]; seconds
python -I -X utf8 perf/evidence/0911/breakdown0911.py $I/L-pgo,$I/G-pgo --under 'CvDiplomacyAI::DoTurn$' --top 20
python -I -X utf8 perf/evidence/0911/breakdown0911.py $I/L-pgo,$I/G-pgo --callers 'CvTacticalAnalysisMap::RefreshIfOutdated$' --up 3

### 5.x I want counts from the DLL's own AI logs of a 5.5 save (met pairs, wars, declarations), untimed (0967, [L])
python -I -X utf8 perf/evidence/0967/count0967.py --work C:/c5-64bit-work/<t>/tmp --bin <x64 bin> \
    --game-dir "F:/c5-64bit-work/0764/take/testdata/game/Sid Meier's Civilization V" \
    --save-dir F:/c5-64bit-work/0771/saves --db-dir C:/c5-64bit-work/keep/release-5.5-db --game L --logs   # ~1 min
cd <work>/runs/L-logs-pgo/Logs
cat diplomacyai_log_*.csv | awk -F', ' '$1==205 && $4 !~ /^---/' | wc -l          # major pairs of the logged AIs
cat diplomacyai_log_*.csv | awk -F', ' '$1==205 && $4 !~ /^---/ && $7=="AT WAR"' | wc -l
grep -h "War Declared" militaryailog_*.csv | awk -F', ' '{print $1, $2, $3}' | sort -u
grep -h "PEACE MADE" diplomacyai_messages_log_*.csv | sort -u
# --def instead of --logs: the def arm's server lines (defer-ai-diplomacy: ...) on the workstation

### 5.x I want an options-file arm in a headless testbed series (0967, [L])
python -I -X utf8 perf/evidence/0967/submit0967.py --host oldpc --name "<t> smoke" -- --smoke       # ~3 min
python -I -X utf8 perf/evidence/0967/submit0967.py --host oldpc --name "<t> series" --quiet --expect-min 35 --
python -I -X utf8 tools/testbed/tb.py --host oldpc fetch <job> --out C:/c5-64bit-work/<t>/oldpc-<job>
python -I -X utf8 perf/tbjobs/analyze.py C:/c5-64bit-work/<t>/oldpc-<job>/out/L --ref pgo
```
TRAPS [L, 2026-11-30]: hostruns.py writes no `options_file=`; job0967.py adds it to `server.cfg` for a run whose lane
names the arm (`patch_hostruns`), the same wrapper takes any other server.cfg key. hostruns' `dll_logs` is 0, so
`dll_log_flags 15` alone turns the DLL's logging on but writes no log file. A headless autoplay moves the human to the
observer slot (the server's `ARM:` line: active player 21 on L), so no human is a diplomacy target.

## 7. Ranked fix proposal (drafts for the MC; nothing filed by the worker)

Ranked by expected seconds off a late AI turn of the product (release-pgo, oldpc, headless), the 0504 value floor
(0.3 % of a G or L turn: G 0.012 s, L 0.007 s) and the 0504 rules for any DLL change (fork branch and define, define
off byte-identical, identity G/L/S and D24, a verify mode with a negative control, grade A on oldpc). Every saving is
`[I]`: a measured share times the fraction the change removes.

| Rank | Draft | Share now (L / G) | Expected (L / G) | Exactness |
|---|---|---|---|---|
| 1 | **DI-A: the approach selection's per-pass values.** In `DoUpdateMajorCivApproaches`, compute once per pass (a small per-player array) `IsPotentialMilitaryTargetOrThreat(eLoopPlayer, true)` for every major and our and each player's `IsCloseTo*Victory`; compute `CalculateGoldPerTurnLostFromWar(ePlayer)` once per pair per DoTurn (first use in `DoUpdateSaneDiplomaticTargets`, kept until the end of `DoUpdateGlobalPolitics`) and `EvaluateAlignment(ePlayer, true)` once per pair per DoTurn; re-evaluations (`DoReevaluatePlayers`) use the same cache for their passes | 1.90 + 0.08 % / 0.12 % | **-1.4 % (0.033 s) / -0.1 %**; grows with n^2-n^3: about -0.2 s per turn on a 42-major game (section 3) `[I]` | the values' inputs are not written in a pass (4.1); verify define recomputes and compares every use |
| 2 | **DI-B: no second build at the turn start after a war or peace.** In `doTurnPostDiplomacy`, skip `UpdateDangerPlots` and the own map's `Invalidate` when this player's danger plots and own map were built during this `CvPlayer::doTurn` and nothing that feeds them changed since (a counter bumped by `Refresh(true)`, `DoNowAtWarOrPeace`, city acquisition and unit creation, death or teleport); and move `UpdateCityThreatCriteria`'s read after the Invalidate so that it builds the map the tactical AI then uses | 1.76 % / 0.80 % (a bound: the enemies' maps in it are not rebuilt twice) | **-0.8 to -1.8 % (0.02-0.04 s) / -0.4 to -0.8 % (0.015-0.033 s)**, on turns after a war or peace (L: most turns) | needs proof that the war-change danger rebuild of an unchanged state reproduces the turn-change one (4.3) and that the map's inputs are not written between; verify define compares the kept and a fresh build |
| 3 | **DI-C: strength-estimate invariants.** Hoist our own `CountNumDangerousMajorsAtWarWith(true, true)` (`:11386`) out of the per-player loop of `DoUpdatePlayerStrengthEstimates`; count how often the same `GetWarAllies(eOther, mode)` is asked in one DoTurn before caching it | 0.94 % / 0.09 % (`CountNumDangerousMajorsAtWarWith` 0.5 % inclusive, also in events) | about -0.2 to -0.3 % (0.005-0.007 s) / ~0: **at the floor** | loop invariant `[C]`: our war list does not change inside the loop |
| - | War declarations (E, 4.3 % / 0.9 %, 0.13 s per war pair) | | no identity-preserving cut found (4.4) | one re-evaluation per major after a whole defensive-pact cascade, or war states on the previous maps, change the AI's decisions: a VP AI change for upstream or the owner, not a speedup ticket |
| - | City-state protection's trade-route test (`DoContactMinorCivs`, 0.6 % / 1.0 %) | | covered by `turn-time-now.md` rank 1 (the trade package) | |
| - | DeferAIDiplomacy | | none headless (section 5): no human target in autoplay | its saving is the human wait, measurable only with a human seat (headed) |

Ticket draft text (for the MC): **DI-A** "Diplomacy AI: compute the approach selection's per-pair and per-player
values once per pass (0967 rank 1; `turn-time-0967.md` 4.1, 7). Fork branch and define `VP64_SPEED_DIPLO_APPROACH`,
verify mode, identity G/L/S and D24, grade A on oldpc L with the define on and off; value floor 0.3 % of L."
**DI-B** "Measure first: how often the turn-start danger and own-map builds are redone unchanged (counters on a fork
branch: builds per caller, and a compare of the kept and the rebuilt contents) on L and G; then the change behind
`VP64_SPEED_DIPLO_TURNSTART` if the compare is clean on every build." DI-C only inside DI-A's package if it is taken.

## 8. Not verified

- Every expected saving (section 7) is `[I]`, from sampled shares; no change was built.
- The call counts in section 3 are from the loop structure and the DLL's logs (met pairs, declarations), not from
  counters in the DLL; the per-call costs are shares over counts.
- The 43-major figures (section 3) are an extrapolation of L's per-call costs; no 43-civ profile was taken.
- L's window has an unusual event load (two declarations with defensive-pact cascades in nine turns); E's per-turn
  average depends on how often majors start wars, which varies by game and era. G's numbers rest on one declaration.
- Three of L's AIs wrote no diplomacy log (Denmark, the Maya, the Netherlands): their met-pair counts are assumed equal
  to the others'.
- DI-B's exactness (the danger rebuild modes) and DI-A's (the callees of the approach selection were not followed for
  writes) are open; both drafts carry verify modes for that reason.
