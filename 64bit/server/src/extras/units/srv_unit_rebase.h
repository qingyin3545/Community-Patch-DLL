// srv_unit_rebase.h - AirRebaseFlight, the unit extra that flies an aircraft rebased live from its old base to its new one
// (epic 0455, issue 4987; option [Extras] AirRebaseFlight, id 47, a visual addition, default 0). Written 2026-11-29 for
// this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// Design and results: research/05-graphics-composition/extras-units.md section "4987". Premise: the DLL's CvUnit::rebase
// sends GameplayUnitRebased (feed kind 30: a[2] the old plot, a[3] the new one) for a SPECIALUNIT_FIGHTER unit when either
// plot is visible to the watching human and quick movement is off, then moves it with SetPosition (kind 13, a teleport);
// neither stock nor the server draws a flight (the aircraft is at its new base at once, or hidden there, 4985.1).
//
// Which units (RebaseChoice): an aircraft (domain air), alive, of the active team (D207, E7: FixAirBases' AirTeamOf), with a
// flight under way from its kind 30, whose record's plot is the flight's start or end. Never a unit held in a fight
// (lead-0042's contract) and never another team's aircraft.
//
// The flight reuses epic 0042's air flight (issue 4777): the legs are c5r::unitanim::FigureMove records built as 4777 builds
// an aircraft's flight (straight, at MoveRate x kMoveRateUnits world units per second, `air` with the height z0 -> z1 above
// the ground, `back` on the way down) and the pose at a time is c5r::unitanim::FightMotion::pose over those legs (4726's
// evaluation: straight at a constant speed, the height even along each leg, the heading the travel direction). The
// take-off arc climbs from the ground to the strike height (AttackAltitude, CombatMotion's default 90) over its first
// legs, the landing arc comes down over its last legs, each leg's end height on a smoothstep, a level cruise between.
// The seam takes the root (x, y), the heading (FightMotion's yaw is the placement's yaw) and the lift (hunk H2 of 4986:
// FigurePose::z, the height above the ground under the aircraft, as 4777's FightPlacement adds it). The flying clip (H3)
// is not there: the formation flies in its parked pose, as AirInterceptPatrol's.
// Display only: reads the feed and the scene's tables, never calls the DLL.
#pragma once
#include <stdint.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "c5r/unitanim/combat.h"
#include "c5r/unitanim/motion.h"
#include "srv_unit_airbases.h"
#include "srv_units_extras.h"

namespace srvextras {

// The look (the maker's one argument).
struct RebaseLook
{
	// The speed in plots per second (x c5r::unitanim::kMoveRateUnits = world units per second), as 4777's flight (MoveRate x
	// 64). 4.8: ArtDefine_UnitMemberCombats.MoveRate of every fighter member of VP (FIGHTER, SPAD, U_JAPANESE_ZERO,
	// WW1_FIGHTER, SMOKEY_STEAM_FIGHTER), 307.2 units/s [C, the database of bundle C5H-4980-C7INTERCEPT_0009, read
	// 2026-11-29]; jets 6.0, bombers 3.6-6.0. The unit extras get no art tables from the seam, so one value for every aircraft.
	float moveRate = 4.8f;
	// The strike height: world units above the ground under the aircraft (4777: AttackAltitude, the CombatMotion default 90;
	// no fighter or bomber member of VP sets AttackAltitude [C, the same database]).
	float altitude = c5r::unitanim::CombatMotion().altitude;
	// Each arc's ground length in plots (take-off and landing); a route shorter than two arcs splits itself in two halves.
	float arcPlots = 1.5f;
	int arcSteps = 8;   // legs per arc (the heights at their ends on a smoothstep)
};
RebaseLook RebaseLookDefault();

// Where a flying aircraft is.
struct RebasePose
{
	float x = 0, y = 0;   // world units (the root)
	float yaw = 0;        // radians about +z, the placement's yaw (FightMotion's: facing the travel direction)
	float lift = 0;       // world units above the ground under the root
};

// The legs of the flight of figure 0 of (owner, id) from (ax, ay) to (bx, by), from t = 0 s, as 4777's FigureMove records
// (code 1400, air; the landing arc's legs `back`). step: the distance of two neighbouring plot centres (the arc length is
// arcPlots x step). Empty when the route has no length or the look is not usable.
std::vector<c5r::unitanim::FigureMove> RebaseLegs(int32_t owner, int32_t id, float ax, float ay, float bx, float by, float step,
                                                  const RebaseLook& look);

// One flight, evaluated by FightMotion (4726) over RebaseLegs.
class RebaseFlight
{
public:
	// False with why when the route has no length or FightMotion refuses the legs.
	bool build(int32_t owner, int32_t id, float ax, float ay, float bx, float by, float step, const RebaseLook& look,
	           std::string& why);
	double duration() const { return m_end; }      // seconds
	double takeOffEnd() const { return m_up; }     // seconds: the take-off arc ends (the cruise begins)
	double landingStart() const { return m_down; } // seconds: the landing arc begins
	// The pose t seconds after the flight's start; false at or after its end (landed) or before build.
	bool pose(double t, RebasePose& out) const;

private:
	c5r::unitanim::FightMotion m_motion;
	int32_t m_owner = -1, m_id = -1;
	double m_end = 0, m_up = 0, m_down = 0;
	bool m_built = false;
};

// The choice for one unit (pure: the unit tests check it without a scene).
struct RebaseChoice
{
	enum Kind
	{
		NotAircraft = 0,   // not domain air: untouched
		NotFlying,         // no flight under way: untouched
		Dead,              // dead or delayed death: untouched
		Held,              // held in a fight: untouched
		NoPlayer,          // its owner has no player row: untouched
		Foreign,           // another team's aircraft: untouched (E7)
		Moved,             // its record's plot is neither the flight's start nor its end (moved again): untouched, dropped
		Flying             // on its flight: root, heading, lift, shown
	};
	Kind kind = NotAircraft;
};
// flying: the extra has a flight for it; onRoute: the record's plot is the flight's start or end plot.
RebaseChoice ChooseRebase(const srvunits::UnitExtraUnit& u, bool flying, AirTeam team, bool onRoute);

// Why a kind 30 gives no flight (RouteOf); "" when it gives one.
// from, to: the event's plots; width, height: the feed's grid (0: not known yet: only the plots' signs are checked).
std::string RouteRefusal(int32_t from, int32_t to, uint32_t width, uint32_t height);

// The extra. id: its option row (Vp64Opt::kAirRebaseFlight; the maker in UnitExtraMakers() passes it).
std::unique_ptr<UnitExtra> MakeAirRebaseFlight(Vp64Opt::Id id, const RebaseLook& look = RebaseLookDefault());

// Counts (unit-frames, except rebaseEvents, flights, noRoute, ended: events and flights).
struct RebaseCounts
{
	uint64_t frames = 0, aircraft = 0, flying = 0, takingOff = 0, cruising = 0, landing = 0, dead = 0, held = 0, foreign = 0,
	         noPlayer = 0, moved = 0;
	uint64_t rebaseEvents = 0;   // kind 30 taken
	uint64_t flights = 0;        // flights built (a route drawn)
	uint64_t noRoute = 0;        // kind 30 without a route to draw (RouteRefusal, or no plot centre)
	uint64_t ended = 0;          // flights that reached their end
	size_t pending = 0;          // flights under way now (built or waiting for the next frame)
	float lastLift = 0;          // the lift of the last flying unit
	std::string lastRefusal;     // RouteRefusal's text of the last kind 30 without a route
};
bool RebaseCountsOf(const UnitExtra& x, RebaseCounts& out);

}  // namespace srvextras
