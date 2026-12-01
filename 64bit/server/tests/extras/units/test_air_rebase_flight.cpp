// test_air_rebase_flight.cpp - tests of AirRebaseFlight (epic 0455, issue 4987; server/src/extras/units/srv_unit_rebase.h):
// the legs as 4777's FigureMove records and their pose through FightMotion, the choice and the route refusals, the scene
// through the units seam for a kind 30 with a route to draw (take-off, cruise, landing, then stock) and without one (no
// plot, one plot, outside the grid, across the x wrap), the flag off (E2) and E5/E6, the events that end a flight, and a
// cost indication. Written 2026-11-29 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
// Build: build_units_extras_tests.py --test test_air_rebase_flight. Run: test_air_rebase_flight.exe [case ...];
// "CASE <name> PASS|FAIL <why>" per case. Exit: 0 every case passed, 1 a case failed, 2 no case matched. No install.
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "units/srv_units_core.h"
#include "extras/units/srv_units_extras.h"
#include "extras/units/srv_unit_airbases.h"
#include "extras/units/srv_unit_rebase.h"
#include "c5r/heightfield/heightfield.h"
#include "c5r/unitanim/motion.h"
#include "srv_options.h"

// server.exe's SrvOptions() (server/src/srv_options.cpp) for the render units: every option at its default
static Vp64Opt::Options g_options;
const Vp64Opt::Options& SrvOptions() { return g_options; }

using namespace srvunits;
namespace cu = c5r::units;
namespace ca = c5r::unitanim;
using srvextras::AirTeam;
using srvextras::RebaseChoice;
using srvextras::RebaseCounts;
using srvextras::RebaseFlight;
using srvextras::RebaseLook;
using srvextras::RebasePose;

namespace {

std::vector<std::string> g_log;
std::string g_fail;

void Log(const char* line) { g_log.push_back(line); }

#define EXPECT(c)                                                                                                          \
	do                                                                                                                     \
	{                                                                                                                      \
		if(!(c))                                                                                                           \
		{                                                                                                                  \
			char b_[512];                                                                                                  \
			snprintf(b_, sizeof(b_), "line %d: %s", __LINE__, #c);                                                       \
			g_fail = b_;                                                                                                   \
			return false;                                                                                                  \
		}                                                                                                                  \
	} while(0)

const float kPi = 3.14159265358979f;

size_t LogCount(const std::string& needle)
{
	size_t n = 0;
	for(const std::string& l : g_log)
		n += l.find(needle) != std::string::npos;
	return n;
}

// The LOUD lines of the log (printed, so that a failed "no LOUD line" check names them); returns their count
size_t Loud()
{
	size_t n = 0;
	for(const std::string& l : g_log)
		if(l.find("LOUD") != std::string::npos)
		{
			printf("  LOUD line: %s\n", l.c_str());
			n++;
		}
	return n;
}

bool Near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }
bool SameYaw(float a, float b, float tol)
{
	float d = std::fmod(a - b, 2 * kPi);
	if(d < -kPi)
		d += 2 * kPi;
	if(d > kPi)
		d -= 2 * kPi;
	return std::fabs(d) <= tol;
}

struct FakePort : FeedPort
{
	std::vector<SrvFeed::UnitRecord> units;
	std::vector<SrvFeed::PlayerRecord> players;
	void copyUnits(std::vector<SrvFeed::UnitRecord>& out, uint32_t& g) override
	{
		out = units;
		g = 0;
	}
	void copyPlayers(std::vector<SrvFeed::PlayerRecord>& out) override { out = players; }
	bool unitDatabase(std::wstring&, uint32_t&) override { return false; }
};

const int kWarrior = 7, kFighter = 8;
const int8_t kAir = 1, kLand = 2;

SrvFeed::UnitRecord Rec(int owner, int id, int type, int8_t domain, int plot, uint8_t flags, uint32_t seq)
{
	SrvFeed::UnitRecord r;
	memset(&r, 0, sizeof(r));
	r.owner = (int8_t)owner;
	r.id = id;
	r.unitType = type;
	r.domain = domain;
	r.plot = plot;
	r.facing = 2;
	r.flags = flags;
	r.maxHP = 100;
	r.seq = seq;
	return r;
}

SrvFeed::PlayerRecord Player(int p, int team, int activeTeam)
{
	SrvFeed::PlayerRecord r;
	memset(&r, 0, sizeof(r));
	r.player = (int8_t)p;
	r.team = (int8_t)team;
	r.alive = 1;
	r.colour = 3;
	r.civilization = 5;
	r.era = 0;
	r.artStyle = 5;
	r.activeTeam = activeTeam;
	return r;
}

SrvFeed::Event Ev(uint32_t seq, uint16_t kind, int owner, int id, int a2 = 0, int a3 = 0, int plot = -1)
{
	SrvFeed::Event e;
	memset(&e, 0, sizeof(e));
	e.seq = seq;
	e.kind = kind;
	e.plot = plot;
	e.turn = 1;
	e.a[0] = owner;
	e.a[1] = id;
	e.a[2] = a2;
	e.a[3] = a3;
	return e;
}

SrvFeed::Batch BatchOf(std::vector<SrvFeed::Event> ev)
{
	SrvFeed::Batch b;
	b.events = std::move(ev);
	b.width = 10;
	b.height = 8;
	return b;
}

Lookups TestLookups()
{
	Lookups l;
	l.units = {{kWarrior, "UNIT_WARRIOR"}, {kFighter, "UNIT_FIGHTER"}};
	l.colours = {{3, "PLAYERCOLOR_POLYNESIA"}};
	l.civs = {{5, "CIVILIZATION_POLYNESIA"}};
	l.eras = {{0, "ERA_ANCIENT"}};
	l.artStyles = {{5, "ARTSTYLE_POLYNESIAN"}};
	return l;
}

// A flat synthetic height field (test_scene_units.cpp's lattice, as test_air_intercept_patrol.cpp): neighbouring plot
// centres 64 apart; plot centre (x, y): ((x - (y >> 1)) 64 + 32 y, 64 y 0.866).
c5r::heightfield::HeightGrid Grid(float h0 = 0, uint32_t mapW = 10, uint32_t mapH = 8)
{
	c5r::heightfield::HeightGrid g;
	g.mapW = mapW;
	g.mapH = mapH + 4;
	g.samplesX = g.mapW * 64;
	g.samplesY = g.mapH * 64;
	g.h.assign((size_t)g.samplesX * g.samplesY, h0);
	g.waterZ = -5.0f;
	g.hexToWorld[0] = 64;
	g.hexToWorld[4] = 32;
	g.hexToWorld[5] = 64;
	g.hexToWorld[10] = 1;
	g.hexToWorld[15] = 1;
	return g;
}

// AirRebaseFlight with its state forced (a stand-in state, as the other extras' tests)
struct ForcedOn : srvextras::UnitExtra
{
	std::unique_ptr<srvextras::UnitExtra> in;
	bool on = true;
	explicit ForcedOn(const RebaseLook& look = srvextras::RebaseLookDefault()) : in(srvextras::MakeAirRebaseFlight(Vp64Opt::kCount, look)) {}
	const char* name() const override { return in->name(); }
	bool configure(const Vp64Opt::Options&, std::string&) override { return true; }
	Vp64Opt::ExtraState state(const Vp64Opt::Options&) const override
	{
		Vp64Opt::ExtraState s;
		s.on = on;
		s.value = on ? 1 : 0;
		s.why = on ? Vp64Opt::kExtraOn : Vp64Opt::kExtraFlagOff;
		s.decidedBy = Vp64Opt::kCount;
		return s;
	}
	void onBatch(const SrvFeed::Batch& b) override { in->onBatch(b); }
	bool beginFrame(const UnitExtrasFrame& f, std::string& why) override { return in->beginFrame(f, why); }
	bool unit(const UnitExtraUnit& u, UnitOverride& io, std::string& why) override { return in->unit(u, io, why); }
	bool animating() const override { return in->animating(); }
};

std::unique_ptr<UnitsExtras> Module(ForcedOn* x, bool ours = true)
{
	std::vector<std::unique_ptr<srvextras::UnitExtra>> v;
	v.emplace_back(x);
	std::unique_ptr<UnitsExtras> m = srvextras::MakeUnitsExtrasWith(std::move(v));
	m->setLog([](void*, const char* line) { Log(line); }, nullptr);
	m->configure(Vp64Opt::Options(), ours);
	return m;
}

bool CountsOf(ForcedOn* x, RebaseCounts& c) { return x && srvextras::RebaseCountsOf(*x->in, c); }

// The table, a 10 x 8 grid, active team 0. City A at plot 23 = (3, 2), city B at plot 27 = (7, 2), 4 plots (256 units)
// east of A; plot 63 = (3, 6) a carrier's plot.
//   4001 own fighter in A, visible                        -> rebased A -> B (kind 30), the flight
//   4002 own fighter in A, visible                        -> never rebased: untouched
//   4006 warrior in A                                     -> untouched (not air)
//   2001 fighter of player 1 (team 1) at plot 26          -> rebased 26 -> 22 by its owner: untouched (E7)
//   1001 fighter of player 3 (team 0, an ally) at plot 63 -> rebased 63 -> 23: flies (D207)
struct Fixture
{
	FakePort port;
	UnitsCore core;
	c5r::heightfield::HeightGrid grid;
	uint32_t seq = 1;
	explicit Fixture(float h0 = 0) : core(port, Log), grid(Grid(h0))
	{
		const uint8_t v = cu::kFlagVisible;
		port.players = {Player(0, 0, 0), Player(1, 1, 0), Player(2, 2, 0), Player(3, 0, 0)};
		port.units = {Rec(0, 4001, kFighter, kAir, 23, v, 1), Rec(0, 4002, kFighter, kAir, 23, v, 2),
		              Rec(0, 4006, kWarrior, kLand, 23, v, 3), Rec(1, 2001, kFighter, kAir, 26, v, 4),
		              Rec(3, 1001, kFighter, kAir, 63, v, 5)};   // seq = the creation event's (the feed's order)
		core.setDatabase(TestLookups(), nullptr);
		std::vector<SrvFeed::Event> ev;
		for(const SrvFeed::UnitRecord& u : port.units)
			ev.push_back(Ev(seq++, SrvFeed::kUnitCreated, u.owner, u.id, u.unitType, 0, u.plot));
		core.onBatch(BatchOf(ev), 1000);
	}
	SrvFeed::UnitRecord* rec(int owner, int id)
	{
		for(SrvFeed::UnitRecord& r : port.units)
			if(r.owner == owner && r.id == id)
				return &r;
		return nullptr;
	}
	// The DLL's rebase as the feed carries it: kind 30 (from, to) with the record still at `from` (CvUnit::rebase sends it
	// before its setXY), then the setXY's SetPosition (kind 13, the record at `to`) and, as updateCenterUnit does, the
	// aircraft hidden at its new plot (kind 24, the visible flag clear: stock does not draw it there, 4985.1)
	void rebase(int owner, int id, int from, int to, double tMs)
	{
		SrvFeed::UnitRecord* r = rec(owner, id);
		if(r && to >= 0)
		{
			r->plot = to;
			r->flags = (uint8_t)(r->flags & ~cu::kFlagVisible);
			r->seq = seq + 2;
		}
		core.onBatch(BatchOf({Ev(seq, SrvFeed::kUnitRebased, owner, id, from, to, from), Ev(seq + 1, SrvFeed::kUnitTeleported, owner, id, to, 0, to),
		                      Ev(seq + 2, SrvFeed::kUnitVisibility, owner, id, 0, 0, to)}),
		             tMs);
		seq += 3;
	}
	void feed(std::vector<SrvFeed::Event> ev, double tMs) { core.onBatch(BatchOf(std::move(ev)), tMs); }
};

const cu::UnitInput* Find(const BuiltFrame& f, int owner, int id)
{
	for(const cu::UnitInput& u : f.copies[1].units)
		if(u.player == owner && u.id == id)
			return &u;
	return nullptr;
}

const float kAx = 192.0f, kAy = 128.0f * 0.866f;   // city A's centre (plot (3, 2))
const float kBx = 448.0f, kBy = kAy;                // city B's centre (plot (7, 2))
const float kV = 4.8f * 64.0f;                      // 307.2 world units per second (the look's MoveRate x 64)

// ------------------------------------------------------------------------------------------------------------- cases
// The legs: 4777's FigureMove records, straight, at MoveRate x 64, the heights up an arc, level, down an arc
bool CaseLegs()
{
	using srvextras::RebaseLegs;
	const RebaseLook look = srvextras::RebaseLookDefault();
	EXPECT(look.moveRate == 4.8f && look.altitude == 90.0f && look.altitude == ca::CombatMotion().altitude && look.arcPlots == 1.5f &&
	       look.arcSteps == 8);
	// 256 units east: 8 legs up (96 units), one level (64), 8 legs down (96)
	std::vector<ca::FigureMove> l = RebaseLegs(0, 4001, kAx, kAy, kBx, kBy, 64, look);
	EXPECT(l.size() == 17);
	double len = 0;
	float zmax = 0;
	for(size_t i = 0; i < l.size(); ++i)
	{
		const ca::FigureMove& m = l[i];
		const double d = std::sqrt((double)(m.x1 - m.x0) * (m.x1 - m.x0) + (double)(m.y1 - m.y0) * (m.y1 - m.y0));
		len += d;
		EXPECT(m.player == 0 && m.id == 4001 && m.figure == 0 && m.code == 1400 && m.air && !m.turn);
		EXPECT(Near((float)(d / (m.t1 - m.t0)), kV, 0.01f));   // 4777's speed: MoveRate x kMoveRateUnits
		EXPECT(i == 0 || (m.t0 == l[i - 1].t1 && m.x0 == l[i - 1].x1 && m.z0 == l[i - 1].z1));   // continuous
		EXPECT(m.back == (i >= 9));                                                                 // the landing arc
		EXPECT(i >= 9 ? m.z1 <= m.z0 : m.z1 >= m.z0);
		zmax = (std::max)(zmax, m.z1);
	}
	EXPECT(Near((float)len, 256, 0.01f) && Near((float)l.back().t1, 256 / kV, 1e-5f));
	EXPECT(l[0].z0 == 0 && l[0].x0 == kAx && l.back().z1 == 0 && l.back().x1 == kBx && l.back().y1 == kBy && zmax == 90.0f);
	EXPECT(l[7].z1 == 90.0f && l[8].z0 == 90.0f && l[8].z1 == 90.0f);   // the cruise at the strike height
	EXPECT(Near(l[3].z1, 90.0f * 0.5f, 1e-4f));                         // half way up the arc: smoothstep 0.5
	// a short route (one plot): two arcs of 32 units, no level leg
	l = RebaseLegs(0, 1, 0, 0, 64, 0, 64, look);
	EXPECT(l.size() == 16 && Near(l[7].x1, 32, 1e-3f) && l[7].z1 == 90.0f && l[8].back);
	// no route: one point, or a look that cannot fly
	EXPECT(RebaseLegs(0, 1, 5, 5, 5, 5, 64, look).empty());
	RebaseLook bad = look;
	bad.moveRate = 0;
	EXPECT(RebaseLegs(0, 1, 0, 0, 64, 0, 64, bad).empty());
	bad = look;
	bad.arcSteps = 0;
	EXPECT(RebaseLegs(0, 1, 0, 0, 64, 0, 64, bad).empty());
	return true;
}

// The flight's pose through FightMotion (4726's evaluation): on the straight line, the height on the legs, facing its way
bool CaseFlightPose()
{
	RebaseFlight f;
	std::string why;
	RebasePose p;
	EXPECT(!f.pose(0, p));   // not built: no pose
	EXPECT(f.build(0, 4001, kAx, kAy, kBx, kBy, 64, srvextras::RebaseLookDefault(), why));
	EXPECT(Near((float)f.duration(), 256 / kV, 1e-5f) && Near((float)f.takeOffEnd(), 96 / kV, 1e-5f) &&
	       Near((float)f.landingStart(), 160 / kV, 1e-5f));
	EXPECT(f.pose(0, p) && Near(p.x, kAx, 1e-3f) && Near(p.y, kAy, 1e-3f) && p.lift == 0);
	EXPECT(SameYaw(p.yaw, ca::yawFacing(1, 0), 1e-5f) && SameYaw(p.yaw, 0.5f * kPi, 1e-5f));   // east: the placement's pi/2
	// the cruise: from 96 / 307.2 = 0.3125 s to 160 / 307.2 = 0.521 s; at 0.4 s 122.88 units east of A at the strike height
	EXPECT(f.pose(0.4, p) && Near(p.x, kAx + 0.4f * kV, 1e-2f) && Near(p.y, kAy, 1e-3f) && Near(p.lift, 90, 1e-4f));
	EXPECT(f.pose(0.2, p) && Near(p.x, kAx + 0.2f * kV, 1e-2f) && p.lift > 0 && p.lift < 90);   // still climbing at 0.2 s
	float last = -1;
	for(int i = 0; i <= 40; ++i)   // the take-off arc climbs, never above the strike height
	{
		EXPECT(f.pose(f.takeOffEnd() * i / 40.0, p));
		EXPECT(p.lift >= last - 1e-5f && p.lift <= 90.0f);
		last = p.lift;
	}
	EXPECT(f.pose(f.duration() - 1e-4, p) && Near(p.x, kBx, 0.1f) && p.lift < 0.01f);   // almost down at B
	EXPECT(!f.pose(f.duration(), p) && !f.pose(f.duration() + 1, p));                    // landed: no pose
	// the same as FightMotion over the same legs, figure 0 (the reuse: no other evaluation)
	{
		std::vector<ca::FigureMove> legs = srvextras::RebaseLegs(0, 4001, kAx, kAy, kBx, kBy, 64, srvextras::RebaseLookDefault());
		ca::CombatResult r;
		r.end = legs.back().t1;
		r.attacker.player = 0;
		r.attacker.id = 4001;
		r.attacker.standing = 1;
		r.defender.city = true;
		r.defender.figures = false;
		r.moves = legs;
		ca::CombatUnitFigures a, b;
		a.player = 0;
		a.id = 4001;
		ca::CombatMemberArt m;
		m.count = 1;
		m.domain = "Air";
		a.members.push_back(m);
		a.standing.push_back(0);
		a.x.push_back(kAx);
		a.y.push_back(kAy);
		ca::FightMotion fm;
		EXPECT(fm.build(r, a, b).ok());
		for(double t : {0.0, 0.1, 0.31, 0.5, 0.7, 0.8})
		{
			ca::FigurePose q;
			EXPECT(fm.pose(t, 0, 4001, 0, q) && f.pose(t, p));
			EXPECT(q.x == p.x && q.y == p.y && q.z == p.lift && q.yaw == p.yaw);
		}
	}
	// a diagonal route faces its way (north-east)
	RebaseFlight g;
	EXPECT(g.build(0, 1, 0, 0, 300, 300, 64, srvextras::RebaseLookDefault(), why) && g.pose(0.5, p));
	EXPECT(SameYaw(p.yaw, ca::yawFacing(1, 1), 1e-5f) && Near(p.x, p.y, 1e-3f));
	// no route
	RebaseFlight h;
	why.clear();
	EXPECT(!h.build(0, 1, 10, 10, 10, 10, 64, srvextras::RebaseLookDefault(), why) && !why.empty() && !h.pose(0, p));
	return true;
}

UnitExtraUnit XU(const SrvFeed::UnitRecord& r)
{
	UnitExtraUnit u;
	u.rec = &r;
	u.plotX = 3;
	u.plotY = 2;
	u.listed = true;
	u.facing = r.facing;
	return u;
}

bool CaseChoice()
{
	using srvextras::ChooseRebase;
	using srvextras::RouteRefusal;
	const SrvFeed::UnitRecord air = Rec(0, 1, kFighter, kAir, 23, cu::kFlagVisible, 1), land = Rec(0, 2, kWarrior, kLand, 23, 0, 1),
	                          dead = Rec(0, 4, kFighter, kAir, 23, cu::kFlagDead, 1), dd = Rec(0, 5, kFighter, kAir, 23, cu::kFlagDelayedDeath, 1);
	EXPECT(ChooseRebase(XU(air), true, AirTeam::Active, true).kind == RebaseChoice::Flying);
	UnitExtraUnit hidden = XU(air);
	hidden.hiding = true;
	hidden.listed = false;
	EXPECT(ChooseRebase(hidden, true, AirTeam::Active, true).kind == RebaseChoice::Flying);   // shown while flying
	EXPECT(ChooseRebase(XU(air), false, AirTeam::Active, true).kind == RebaseChoice::NotFlying);
	EXPECT(ChooseRebase(XU(land), true, AirTeam::Active, true).kind == RebaseChoice::NotAircraft);
	EXPECT(ChooseRebase(XU(dead), true, AirTeam::Active, true).kind == RebaseChoice::Dead);
	EXPECT(ChooseRebase(XU(dd), true, AirTeam::Active, true).kind == RebaseChoice::Dead);
	UnitExtraUnit held = XU(air);
	held.heldInFight = true;
	EXPECT(ChooseRebase(held, true, AirTeam::Active, true).kind == RebaseChoice::Held);
	EXPECT(ChooseRebase(XU(air), true, AirTeam::Other, true).kind == RebaseChoice::Foreign);
	EXPECT(ChooseRebase(XU(air), true, AirTeam::NoRecord, true).kind == RebaseChoice::NoPlayer);
	EXPECT(ChooseRebase(XU(air), true, AirTeam::Active, false).kind == RebaseChoice::Moved);
	UnitExtraUnit none;
	EXPECT(ChooseRebase(none, true, AirTeam::Active, true).kind == RebaseChoice::NotAircraft);
	// the routes
	EXPECT(RouteRefusal(23, 27, 10, 8).empty() && RouteRefusal(23, 27, 0, 0).empty() && RouteRefusal(63, 23, 10, 8).empty());
	EXPECT(RouteRefusal(-1, 27, 10, 8).find("not known") != std::string::npos);
	EXPECT(RouteRefusal(23, -1, 10, 8).find("not known") != std::string::npos);
	EXPECT(RouteRefusal(23, 23, 10, 8).find("one plot") != std::string::npos);
	EXPECT(RouteRefusal(23, 80, 10, 8).find("outside the grid") != std::string::npos);
	EXPECT(RouteRefusal(20, 29, 10, 8).find("x wrap") != std::string::npos);   // (0, 2) -> (9, 2): 9 plots > half of 10
	EXPECT(RouteRefusal(20, 25, 10, 8).empty());                                // (0, 2) -> (5, 2): 5 plots, half: drawn
	return true;
}

// A kind 30 with a route to draw: the own fighter takes off at A, cruises at the strike height, lands at B, then stock's
// drawing (hidden by stock there: not listed); the ally's fighter flies too; another team's does not
bool CaseRebaseScene()
{
	g_log.clear();
	Fixture f;
	ForcedOn* x = new ForcedOn();
	std::unique_ptr<UnitsExtras> m = Module(x);
	EXPECT(m->anyOn() && LogCount("units extra AirRebaseFlight: in effect") == 1);
	f.core.setExtras(m.get());
	BuiltFrame b;
	f.core.build(nullptr, &f.grid, 9000, b);
	EXPECT(!m->animating() && Find(b, 0, 4001) && !Find(b, 0, 4001)->has_root && b.xforms.empty());
	// stock's own drawing of the rebase, without the extra: the fighter is hidden at B (not listed) at once
	Fixture s;
	s.rebase(0, 4001, 23, 27, 9990);
	BuiltFrame bs;
	s.core.build(nullptr, &s.grid, 10000, bs);
	EXPECT(!Find(bs, 0, 4001));
	// with the extra: the rebase at 9.99 s, the flight starts at the next frame's clock (10 s)
	f.rebase(0, 4001, 23, 27, 9990);
	f.rebase(1, 2001, 26, 22, 9990);   // another team's: untouched
	EXPECT(m->animating());
	f.core.build(nullptr, &f.grid, 10000, b);
	const cu::UnitInput* p = Find(b, 0, 4001);
	// shown opaque (palette row (1, 0, 0)) though stock hides it, at A on the ground, facing east (B)
	EXPECT(p && p->has_root && Near(p->root_x, kAx, 1e-3f) && Near(p->root_y, kAy, 1e-3f) && p->fade_from == 1 && p->fade_to == 0 &&
	       p->fade == 0);
	EXPECT(b.xforms.count(UnitKeyOf(0, 4001)) && b.xforms.at(UnitKeyOf(0, 4001)).heading &&
	       SameYaw(b.xforms.at(UnitKeyOf(0, 4001)).yaw, 0.5f * kPi, 1e-4f) && b.xforms.at(UnitKeyOf(0, 4001)).lift == 0);
	EXPECT(!Find(b, 1, 2001) && !b.xforms.count(UnitKeyOf(1, 2001)));   // E7: stock's (hidden), no flight
	EXPECT(Find(b, 0, 4002) && !Find(b, 0, 4002)->has_root);            // never rebased: parked
	RebaseCounts n;
	EXPECT(CountsOf(x, n) && n.rebaseEvents == 2 && n.flights == 2 && n.takingOff == 1 && n.foreign == 1 && n.noRoute == 0);
	// 0.4 s: in the cruise (0.3125-0.521 s), 122.88 units east of A, at the strike height (90 above the ground)
	f.core.build(nullptr, &f.grid, 10400, b);
	p = Find(b, 0, 4001);
	EXPECT(p && p->has_root && Near(p->root_x, kAx + 0.4f * kV, 0.05f) && Near(p->root_y, kAy, 1e-3f));
	EXPECT(Near(b.xforms.at(UnitKeyOf(0, 4001)).lift, 90, 1e-3f) && CountsOf(x, n) && n.cruising == 1);
	// 0.8 s: in the landing arc, near B and low
	f.core.build(nullptr, &f.grid, 10800, b);
	p = Find(b, 0, 4001);
	EXPECT(p && p->has_root && p->root_x > kAx + 160 && p->root_x < kBx && CountsOf(x, n) && n.landing == 1);
	EXPECT(b.xforms.at(UnitKeyOf(0, 4001)).lift > 0 && b.xforms.at(UnitKeyOf(0, 4001)).lift < 90);
	// after 256 / 307.2 = 0.833 s: landed; stock's drawing at B from here on (hidden), nothing animates
	f.core.build(nullptr, &f.grid, 10834, b);
	EXPECT(!Find(b, 0, 4001) && !b.xforms.count(UnitKeyOf(0, 4001)) && !m->animating());
	EXPECT(CountsOf(x, n) && n.ended == 2 && n.pending == 0);
	// the ally (player 3, team 0) rebased from its carrier's plot 63 to A: flies (D207)
	f.rebase(3, 1001, 63, 23, 20000);
	f.core.build(nullptr, &f.grid, 20010, b);
	f.core.build(nullptr, &f.grid, 20360, b);   // 221.7 units (3,6) -> (3,2): the cruise is 0.3125-0.409 s
	p = Find(b, 3, 1001);
	float cx = 0, cy = 0;
	EXPECT(cu::plotCentre(f.grid, 3, 6, cx, cy).ok());
	EXPECT(p && p->has_root && p->root_y < cy && p->root_y > kAy && Near(b.xforms.at(UnitKeyOf(3, 1001)).lift, 90, 1e-3f));
	EXPECT(Loud() == 0);
	return true;
}

// A kind 30 without a route to draw: no plot, one plot, outside the grid, across the x wrap: the scene is stock's, field
// for field (the extra in effect, nothing flies)
bool CaseNoRoute()
{
	struct Arm
	{
		int from, to;
		const char* refusal;
	};
	const Arm arms[] = {{-1, 27, "not known"}, {23, 23, "one plot"}, {23, 80, "outside the grid"}, {20, 29, "x wrap"}};
	for(const Arm& a : arms)
	{
		g_log.clear();
		Fixture plain, f;
		ForcedOn* x = new ForcedOn();
		std::unique_ptr<UnitsExtras> m = Module(x);
		f.core.setExtras(m.get());
		// the record goes where the DLL put it (a plot in the grid; 80 is not: the record stays at A then)
		const int to = a.to >= 0 && a.to < 80 ? a.to : 23;
		plain.rebase(0, 4001, a.from, to, 9990);
		f.rebase(0, 4001, a.from, to, 9990);
		if(a.to != to)   // the event's own plots as given (outside the grid)
		{
			f.feed({Ev(f.seq++, SrvFeed::kUnitRebased, 0, 4001, a.from, a.to, a.from)}, 9995);
			plain.feed({Ev(plain.seq++, SrvFeed::kUnitRebased, 0, 4001, a.from, a.to, a.from)}, 9995);
		}
		EXPECT(!m->animating());
		BuiltFrame bp, bf;
		plain.core.build(nullptr, &plain.grid, 10000, bp);
		f.core.build(nullptr, &f.grid, 10000, bf);
		EXPECT(bf.xforms.empty() && bf.copies[1].units.size() == bp.copies[1].units.size() && bf.listed == bp.listed);
		for(size_t i = 0; i < bp.copies[1].units.size(); ++i)
		{
			const cu::UnitInput &u = bp.copies[1].units[i], &v = bf.copies[1].units[i];
			EXPECT(u.id == v.id && u.has_root == v.has_root && u.root_x == v.root_x && u.root_y == v.root_y &&
			       u.formation_seed == v.formation_seed && u.fade_from == v.fade_from && u.fade_to == v.fade_to);
		}
		RebaseCounts n;
		EXPECT(CountsOf(x, n) && n.flights == 0 && n.noRoute >= 1 && n.lastRefusal.find(a.refusal) != std::string::npos);
		EXPECT(Loud() == 0);
	}
	return true;
}

// E2: the flag off (or the real extra with no row) is the scene with no module; E5; the row check and the look check
bool CaseOff()
{
	g_log.clear();
	auto run = [](UnitsExtras* m, std::vector<BuiltFrame>& out) {
		Fixture f;
		if(m)
			f.core.setExtras(m);
		f.rebase(0, 4001, 23, 27, 9990);
		for(double t : {10000.0, 10200.0, 10800.0, 11000.0})
		{
			BuiltFrame b;
			f.core.build(nullptr, &f.grid, t, b);
			out.push_back(b);
		}
	};
	std::vector<BuiltFrame> plain, off, real;
	run(nullptr, plain);
	ForcedOn* x = new ForcedOn();
	x->on = false;
	std::unique_ptr<UnitsExtras> m = Module(x);
	EXPECT(!m->anyOn() && LogCount("units AirRebaseFlight: off:") == 1);
	run(m.get(), off);
	std::vector<std::unique_ptr<srvextras::UnitExtra>> v;
	v.emplace_back(srvextras::MakeAirRebaseFlight(Vp64Opt::kCount));
	std::unique_ptr<UnitsExtras> mr = srvextras::MakeUnitsExtrasWith(std::move(v));
	mr->setLog([](void*, const char* line) { Log(line); }, nullptr);
	mr->configure(Vp64Opt::Options(), true);
	EXPECT(!mr->anyOn());
	run(mr.get(), real);
	for(const std::vector<BuiltFrame>* o : {&off, &real})
	{
		EXPECT(o->size() == plain.size());
		for(size_t k = 0; k < plain.size(); ++k)
		{
			const BuiltFrame &p = plain[k], &q = (*o)[k];
			EXPECT(q.copies[1].units.size() == p.copies[1].units.size() && q.xforms.empty() && q.listed == p.listed);
			for(size_t i = 0; i < p.copies[1].units.size(); ++i)
			{
				const cu::UnitInput &a = p.copies[1].units[i], &c = q.copies[1].units[i];
				EXPECT(a.id == c.id && a.has_root == c.has_root && a.root_x == c.root_x && a.root_y == c.root_y &&
				       a.formation_seed == c.formation_seed && a.fade_from == c.fade_from && a.fade_to == c.fade_to);
			}
		}
	}
	// E5: ServerUnits = 0
	g_log.clear();
	std::unique_ptr<UnitsExtras> m5 = Module(new ForcedOn(), false);
	EXPECT(!m5->anyOn() && LogCount("units extra AirRebaseFlight: off: ServerUnits = 0") == 1);
	// the row check (made with another option's id) and a look that cannot fly: configure refuses, one line, off
	std::string why;
	std::unique_ptr<srvextras::UnitExtra> wrong = srvextras::MakeAirRebaseFlight(Vp64Opt::kAirInterceptPatrol);
	EXPECT(!wrong->configure(Vp64Opt::Options(), why) && why == "its option row is not AirRebaseFlight");
	RebaseLook bad;
	bad.altitude = 500;
	why.clear();
	EXPECT(!srvextras::MakeAirRebaseFlight(Vp64Opt::kAirRebaseFlight, bad)->configure(Vp64Opt::Options(), why) &&
	       why.find("not usable") != std::string::npos);
	why.clear();
	EXPECT(srvextras::MakeAirRebaseFlight(Vp64Opt::kAirRebaseFlight)->configure(Vp64Opt::Options(), why) && why.empty());
	return true;
}

// Events that end a flight: a kill (14), a load (32), a later kind 30 without a route; a record moved again (Moved);
// held in a fight (no override while held); a dead aircraft (kind 15) is not flown
bool CaseEvents()
{
	g_log.clear();
	Fixture f;
	ForcedOn* x = new ForcedOn();
	std::unique_ptr<UnitsExtras> m = Module(x);
	f.core.setExtras(m.get());
	BuiltFrame b;
	f.rebase(0, 4001, 23, 27, 9990);
	EXPECT(m->animating());
	f.feed({Ev(f.seq++, SrvFeed::kUnitDestroyed, 0, 4001, 0, 0, 27)}, 9995);
	EXPECT(!m->animating());
	f.rebase(0, 4002, 23, 27, 9996);
	f.feed({Ev(f.seq++, SrvFeed::kLoadBegin, 0, 0)}, 9997);
	EXPECT(!m->animating());
	f.rebase(0, 4002, 27, 23, 9998);
	f.feed({Ev(f.seq++, SrvFeed::kUnitRebased, 0, 4002, 23, 23, 23)}, 9999);   // one plot: no route, the flight ends
	EXPECT(!m->animating());
	// moved again during the flight (the record at plot 40, neither start nor end): dropped, stock's drawing
	Fixture g;
	ForcedOn* y = new ForcedOn();
	std::unique_ptr<UnitsExtras> mg = Module(y);
	g.core.setExtras(mg.get());
	g.rebase(0, 4001, 23, 27, 9990);
	g.core.build(nullptr, &g.grid, 10000, b);
	EXPECT(Find(b, 0, 4001) && Find(b, 0, 4001)->has_root);
	g.rec(0, 4001)->plot = 40;
	g.feed({Ev(g.seq++, SrvFeed::kUnitTeleported, 0, 4001, 40, 0, 40)}, 10100);
	g.core.build(nullptr, &g.grid, 10200, b);
	RebaseCounts n;
	EXPECT(!b.xforms.count(UnitKeyOf(0, 4001)) && !mg->animating() && CountsOf(y, n) && n.moved == 1);
	// held in a fight: no override while held, flies on once released
	Fixture h;
	ForcedOn* z = new ForcedOn();
	std::unique_ptr<UnitsExtras> mh = Module(z);
	h.core.setExtras(mh.get());
	h.rebase(0, 4001, 23, 27, 9990);
	h.core.setHeldInFight(0, 4001, true);
	h.core.build(nullptr, &h.grid, 10000, b);
	EXPECT(!b.xforms.count(UnitKeyOf(0, 4001)) && CountsOf(z, n) && n.held == 1);
	h.core.setHeldInFight(0, 4001, false);
	h.core.build(nullptr, &h.grid, 10200, b);
	EXPECT(b.xforms.count(UnitKeyOf(0, 4001)) && Find(b, 0, 4001)->has_root);
	// a dead aircraft (died in combat, kind 15 sets the dead flag): not flown
	Fixture d;
	ForcedOn* w = new ForcedOn();
	std::unique_ptr<UnitsExtras> md = Module(w);
	d.core.setExtras(md.get());
	d.rebase(0, 4001, 23, 27, 9990);
	d.rec(0, 4001)->flags = (uint8_t)(d.rec(0, 4001)->flags | cu::kFlagDead);
	d.feed({Ev(d.seq++, SrvFeed::kUnitDestroyedInCombat, 0, 4001, 0, 0, 27)}, 9995);
	d.core.build(nullptr, &d.grid, 10000, b);
	EXPECT(!b.xforms.count(UnitKeyOf(0, 4001)) && CountsOf(w, n) && n.dead == 1);
	// no frame with a grid: the flight waits for the first frame with one (its start is that frame's clock)
	Fixture e;
	ForcedOn* q = new ForcedOn();
	std::unique_ptr<UnitsExtras> me = Module(q);
	e.core.setExtras(me.get());
	e.rebase(0, 4001, 23, 27, 9990);
	e.core.build(nullptr, nullptr, 10000, b);
	e.core.build(nullptr, &e.grid, 15000, b);
	const cu::UnitInput* p = Find(b, 0, 4001);
	EXPECT(p && p->has_root && Near(p->root_x, kAx, 1e-3f) && Loud() == 0);
	return true;
}

// E8 indication only (not a result, PERFORMANCE.md): a 2,000-unit build with 200 own fighters on a flight, without a
// module and with the extra on
bool CaseCost()
{
	const int n = 2000, planes = 200, reps = 41;
	auto make = [&](Fixture& f) {
		f.port.units.clear();
		std::vector<SrvFeed::Event> ev;
		for(int i = 0; i < n; ++i)
		{
			const bool plane = i < planes;
			const int plot = (i * 7) % 80;
			f.port.units.push_back(Rec(0, 10000 + i, plane ? kFighter : kWarrior, plane ? kAir : kLand, plot, cu::kFlagVisible, (uint32_t)i + 1));
			ev.push_back(Ev(f.seq++, SrvFeed::kUnitCreated, 0, 10000 + i, plane ? kFighter : kWarrior, 0, plot));
		}
		f.core.onBatch(BatchOf(ev), 1000);
	};
	Fixture a, c;
	make(a);
	make(c);
	ForcedOn* x = new ForcedOn(srvextras::RebaseLookDefault());
	std::unique_ptr<UnitsExtras> m = Module(x);
	c.core.setExtras(m.get());
	std::vector<SrvFeed::Event> ev;
	for(int i = 0; i < planes; ++i)
	{
		const int plot = (i * 7) % 80, from = plot >= 10 ? plot - 10 : plot + 10;   // from the plot one row away
		ev.push_back(Ev(c.seq++, SrvFeed::kUnitRebased, 0, 10000 + i, from, plot, from));
	}
	m->onBatch(BatchOf(ev));
	// every flight (64 units, 0.21 s) lasts the whole measurement (41 builds 1 ms apart)
	std::vector<double> ta, tc;
	for(int r = 0; r < reps; ++r)
	{
		BuiltFrame b;
		auto t0 = std::chrono::steady_clock::now();
		a.core.build(nullptr, &a.grid, 1100 + r, b);
		auto t1 = std::chrono::steady_clock::now();
		c.core.build(nullptr, &c.grid, 1100 + r, b);
		auto t2 = std::chrono::steady_clock::now();
		ta.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
		tc.push_back(std::chrono::duration<double, std::micro>(t2 - t1).count());
	}
	std::sort(ta.begin(), ta.end());
	std::sort(tc.begin(), tc.end());
	RebaseCounts k;
	EXPECT(CountsOf(x, k) && k.flights > 0);
	printf("cost (indication only): %d units, %llu flights, %d builds per arm: median without %.1f us, with the extra on %.1f us "
	       "(%llu unit-frames flying)\n",
	       n, (unsigned long long)k.flights, reps, ta[reps / 2], tc[reps / 2], (unsigned long long)k.flying);
	return true;
}

struct Case
{
	const char* name;
	bool (*fn)();
};
const Case kCases[] = {{"rebase_legs", CaseLegs},          {"rebase_flight_pose", CaseFlightPose}, {"rebase_choice", CaseChoice},
                       {"rebase_scene", CaseRebaseScene},  {"rebase_no_route", CaseNoRoute},       {"rebase_off", CaseOff},
                       {"rebase_events", CaseEvents},      {"rebase_cost", CaseCost}};

}  // namespace

int main(int argc, char** argv)
{
	int run = 0, passed = 0;
	for(const Case& c : kCases)
	{
		bool want = argc < 2;
		for(int i = 1; i < argc; ++i)
			want |= strcmp(argv[i], c.name) == 0;
		if(!want)
			continue;
		run++;
		g_fail.clear();
		bool ok = false;
		try
		{
			ok = c.fn();
		}
		catch(const std::exception& e)
		{
			g_fail = std::string("exception: ") + e.what();
		}
		if(ok)
			passed++;
		printf("CASE %s %s%s%s\n", c.name, ok ? "PASS" : "FAIL", ok ? "" : " ", ok ? "" : g_fail.c_str());
	}
	if(!run)
	{
		printf("test_air_rebase_flight: no case matches\n");
		return 2;
	}
	printf("test_air_rebase_flight: %d of %d cases passed\n", passed, run);
	return passed == run ? 0 : 1;
}
