// srv_unit_rebase.cpp - AirRebaseFlight (epic 0455, issue 4987). See srv_unit_rebase.h.
// Written 2026-11-29 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_unit_rebase.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "c5r/heightfield/heightfield.h"
#include "c5r/units/placement.h"
#include "c5r/units/unit_scene.h"

namespace srvextras {

namespace cu = c5r::units;
namespace ca = c5r::unitanim;
using srvunits::UnitExtraUnit;
using srvunits::UnitExtrasFrame;
using srvunits::UnitOverride;

namespace {

float Smooth(float s)
{
	if(s <= 0)
		return 0;
	if(s >= 1)
		return 1;
	return s * s * (3 - 2 * s);
}

int64_t KeyOf(int32_t owner, int32_t id) { return ((int64_t)owner << 32) | (uint32_t)id; }

}  // namespace

RebaseLook RebaseLookDefault() { return RebaseLook(); }

std::vector<ca::FigureMove> RebaseLegs(int32_t owner, int32_t id, float ax, float ay, float bx, float by, float step,
                                       const RebaseLook& look)
{
	std::vector<ca::FigureMove> legs;
	const double dx = (double)bx - ax, dy = (double)by - ay, d = std::sqrt(dx * dx + dy * dy);
	const double v = (double)look.moveRate * ca::kMoveRateUnits;   // 4777: MoveRate x 64 world units per second
	if(!(d > 1e-3) || !(v > 0) || !std::isfinite(d) || look.arcSteps < 1 || !(look.altitude >= 0) || !(look.arcPlots >= 0) ||
	   !(step > 0))
		return legs;
	double arc = (double)look.arcPlots * step;
	if(arc > d / 2)
		arc = d / 2;
	const double ux = dx / d, uy = dy / d;
	const float H = look.altitude;
	double t = 0, s = 0;   // time and ground distance at the leg's start
	float z = 0;           // height at the leg's start
	auto add = [&](double len, float zEnd, bool back) {
		if(!(len > 1e-6))
			return;
		ca::FigureMove m;
		m.player = owner;
		m.id = id;
		m.figure = 0;
		m.code = 1400;   // 4777: an aircraft's flight requests its Run clip (the flying clip itself is the seam's H3)
		m.t0 = t;
		m.t1 = t + len / v;
		m.x0 = (float)(ax + ux * s);
		m.y0 = (float)(ay + uy * s);
		m.x1 = (float)(ax + ux * (s + len));
		m.y1 = (float)(ay + uy * (s + len));
		m.air = true;
		m.back = back;
		m.z0 = z;
		m.z1 = zEnd;
		legs.push_back(m);
		t = m.t1;
		s += len;
		z = zEnd;
	};
	const int n = look.arcSteps;
	for(int k = 1; k <= n; ++k)   // the take-off arc: up to the strike height
		add(arc / n, H * Smooth((float)k / n), false);
	add(d - 2 * arc, H, false);   // the cruise, level
	for(int k = 1; k <= n; ++k)   // the landing arc: down to the ground at the new base
		add(arc / n, H * (1 - Smooth((float)k / n)), true);
	if(!legs.empty())
	{
		// the last leg ends exactly at the new base on the ground (no rounding left over)
		legs.back().x1 = bx;
		legs.back().y1 = by;
		legs.back().z1 = 0;
	}
	return legs;
}

bool RebaseFlight::build(int32_t owner, int32_t id, float ax, float ay, float bx, float by, float step, const RebaseLook& look,
                         std::string& why)
{
	*this = RebaseFlight();
	const std::vector<ca::FigureMove> legs = RebaseLegs(owner, id, ax, ay, bx, by, step, look);
	if(legs.empty())
	{
		why = "the route has no length (or the look is not usable)";
		return false;
	}
	// The flight as a fight result of one participant with one figure (the aircraft) and a figureless other side at the
	// new base (FightMotion faces a standing figure towards it; while it flies it faces its way).
	ca::CombatResult r;
	r.end = legs.back().t1;
	r.attacker.player = owner;
	r.attacker.id = id;
	r.attacker.standing = 1;
	r.attacker.figures = true;
	r.defender.player = owner;
	r.defender.id = -1;
	r.defender.city = true;
	r.defender.figures = false;
	r.moves = legs;
	ca::CombatUnitFigures a, b;
	a.player = owner;
	a.id = id;
	ca::CombatMemberArt m;
	m.member = "AirRebaseFlight";
	m.count = 1;
	m.domain = "Air";
	m.motion.move_rate = look.moveRate;
	m.motion.altitude = look.altitude;
	a.members.push_back(m);
	a.standing.push_back(0);
	a.x.push_back(ax);
	a.y.push_back(ay);
	a.has_centre = true;
	a.centre_x = ax;
	a.centre_y = ay;
	b.player = owner;
	b.id = -1;
	b.has_centre = true;
	b.centre_x = bx;
	b.centre_y = by;
	const c5r::Status st = m_motion.build(r, a, b);
	if(!st.ok())
	{
		why = "FightMotion refused the flight: " + st.str();
		return false;
	}
	// the take-off ends with the last climbing leg, the landing starts with the first leg down (`back`)
	m_end = r.end;
	m_up = 0;
	m_down = m_end;
	for(const ca::FigureMove& l : legs)
	{
		if(!l.back && l.z1 > l.z0)
			m_up = l.t1;
		if(l.back && m_down == m_end)
			m_down = l.t0;
	}
	m_owner = owner;
	m_id = id;
	m_built = true;
	return true;
}

bool RebaseFlight::pose(double t, RebasePose& out) const
{
	if(!m_built || !(t < m_end))
		return false;
	ca::FigurePose p;
	if(!m_motion.pose(t < 0 ? 0 : t, m_owner, m_id, 0, p))
		return false;
	out.x = p.x;
	out.y = p.y;
	out.yaw = p.yaw;
	out.lift = p.z;
	return true;
}

RebaseChoice ChooseRebase(const UnitExtraUnit& u, bool flying, AirTeam team, bool onRoute)
{
	RebaseChoice c;
	if(!u.rec || u.rec->domain != kDomainAir)
		return c;
	if(!flying)
	{
		c.kind = RebaseChoice::NotFlying;
		return c;
	}
	if(!IsLiveAircraft(*u.rec))
	{
		c.kind = RebaseChoice::Dead;
		return c;
	}
	if(u.heldInFight)
	{
		c.kind = RebaseChoice::Held;
		return c;
	}
	if(team == AirTeam::NoRecord)
	{
		c.kind = RebaseChoice::NoPlayer;
		return c;
	}
	if(team == AirTeam::Other)
	{
		c.kind = RebaseChoice::Foreign;
		return c;
	}
	if(!onRoute)
	{
		c.kind = RebaseChoice::Moved;
		return c;
	}
	c.kind = RebaseChoice::Flying;
	return c;
}

std::string RouteRefusal(int32_t from, int32_t to, uint32_t width, uint32_t height)
{
	if(from < 0 || to < 0)
		return "a plot of the rebase is not known (" + std::to_string(from) + " -> " + std::to_string(to) + ")";
	if(from == to)
		return "the rebase starts and ends on one plot";
	if(width && height)
	{
		const uint64_t n = (uint64_t)width * height;
		if((uint64_t)from >= n || (uint64_t)to >= n)
			return "a plot of the rebase is outside the grid";
		const int32_t fx = from % (int32_t)width, tx = to % (int32_t)width;
		// a straight line between the two plot centres would cross the whole map when the short way crosses the x wrap
		if(2 * std::abs(tx - fx) > (int32_t)width)
			return "the route crosses the map's x wrap (not drawn)";
	}
	return std::string();
}

namespace {

struct Flight
{
	int32_t from = -1, to = -1;   // the kind 30's plots
	bool t0Pending = true;        // the start time is the next frame's clock (the flight is built then)
	double t0Ms = 0;
	RebaseFlight path;
};

class AirRebaseFlight : public UnitExtra
{
public:
	AirRebaseFlight(Vp64Opt::Id id, const RebaseLook& look) : m_id(id), m_look(look) {}

	const char* name() const override { return "AirRebaseFlight"; }
	Vp64Opt::Id id() const override { return m_id; }
	Vp64Opt::ExtraState state(const Vp64Opt::Options& o) const override { return Vp64Opt::Extra(o, m_id); }

	bool configure(const Vp64Opt::Options& o, std::string& why) override
	{
		(void)o;
		if(m_id >= Vp64Opt::kCount || strcmp(Vp64Opt::Definition(m_id).key, name()) != 0)
		{
			why = "its option row is not AirRebaseFlight";
			return false;
		}
		if(!(m_look.moveRate > 0) || !(m_look.altitude >= 0) || !(m_look.altitude <= srvunits::kMaxUnitExtraLift) ||
		   !(m_look.arcPlots >= 0) || m_look.arcSteps < 1 || m_look.arcSteps > 64)
		{
			why = "its look is not usable (move rate > 0, altitude in [0, 200], arc length >= 0, 1-64 arc legs)";
			return false;
		}
		return true;
	}

	void onBatch(const SrvFeed::Batch& b) override
	{
		if(b.width && b.height)
		{
			m_feedW = b.width;
			m_feedH = b.height;
		}
		for(const SrvFeed::Event& e : b.events)
		{
			if(e.kind == SrvFeed::kUnitRebased)
			{
				m_c.rebaseEvents++;
				const int64_t k = KeyOf(e.a[0], e.a[1]);
				const std::string no = RouteRefusal(e.a[2], e.a[3], m_feedW, m_feedH);
				if(!no.empty())
				{
					// without a route to draw the aircraft is where stock has it (an earlier flight of it ends too)
					m_flights.erase(k);
					m_c.noRoute++;
					m_c.lastRefusal = no;
					continue;
				}
				Flight& f = m_flights[k];
				f = Flight();
				f.from = e.a[2];
				f.to = e.a[3];
			}
			else if(e.kind == SrvFeed::kUnitDestroyed)
				m_flights.erase(KeyOf(e.a[0], e.a[1]));
			else if(e.kind == SrvFeed::kLoadBegin)
				m_flights.clear();
		}
		m_c.pending = m_flights.size();
	}

	bool beginFrame(const UnitExtrasFrame& f, std::string& why) override
	{
		m_grid = f.grid;
		m_players = f.players;
		m_width = f.width;
		m_height = f.height;
		m_tMs = f.tMs;
		if(!f.units || !f.players)
		{
			m_grid = nullptr;
			why = !f.units ? "the scene gives no unit table" : "the scene gives no player table";
			return false;
		}
		if(!m_grid)
			return true;   // no grid this frame: the scene draws no unit either; flights start at the next frame with one
		m_c.frames++;
		float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
		const c5r::Status a = cu::plotCentre(*m_grid, 0, 0, x0, y0);
		const c5r::Status b = a.ok() ? cu::plotCentre(*m_grid, 1, 0, x1, y1) : a;
		if(!a.ok() || !b.ok())
		{
			m_grid = nullptr;
			why = "the height field gives no plot centre: " + (a.ok() ? b.str() : a.str());
			return false;
		}
		m_step = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
		if(!std::isfinite(m_step) || m_step <= 0)
		{
			m_grid = nullptr;
			why = "the height field's plot centres (0, 0) and (1, 0) coincide";
			return false;
		}
		// start the flights the feed gave since the last frame; end those past their end
		for(std::map<int64_t, Flight>::iterator it = m_flights.begin(); it != m_flights.end();)
		{
			Flight& fl = it->second;
			if(fl.t0Pending)
			{
				fl.t0Pending = false;
				fl.t0Ms = m_tMs;
				const std::string no = m_width && m_height ? RouteRefusal(fl.from, fl.to, m_width, m_height) : std::string();
				float ax = 0, ay = 0, bx = 0, by = 0;
				std::string bad;
				bool ok = no.empty() && m_width;
				if(ok)
					ok = cu::plotCentre(*m_grid, fl.from % (int32_t)m_width, fl.from / (int32_t)m_width, ax, ay).ok() &&
					     cu::plotCentre(*m_grid, fl.to % (int32_t)m_width, fl.to / (int32_t)m_width, bx, by).ok();
				const int32_t owner = (int32_t)(it->first >> 32), id = (int32_t)(uint32_t)(it->first & 0xFFFFFFFFu);
				if(ok)
					ok = fl.path.build(owner, id, ax, ay, bx, by, m_step, m_look, bad);
				if(!ok)
				{
					m_c.noRoute++;
					m_c.lastRefusal = !no.empty() ? no : !bad.empty() ? bad : "a plot of the rebase has no centre on the height field";
					it = m_flights.erase(it);
					continue;
				}
				m_c.flights++;
			}
			else if((m_tMs - fl.t0Ms) / 1000.0 >= fl.path.duration())
			{
				m_c.ended++;
				it = m_flights.erase(it);
				continue;
			}
			++it;
		}
		m_c.pending = m_flights.size();
		return true;
	}

	bool unit(const UnitExtraUnit& u, UnitOverride& io, std::string& why) override
	{
		(void)why;
		if(!m_grid || !m_players || !u.rec || u.rec->domain != kDomainAir)
			return true;
		m_c.aircraft++;
		const SrvFeed::UnitRecord& r = *u.rec;
		const int64_t k = KeyOf(r.owner, r.id);
		std::map<int64_t, Flight>::iterator it = m_flights.find(k);
		const bool flying = it != m_flights.end() && !it->second.t0Pending;
		const bool onRoute = flying && (r.plot == it->second.from || r.plot == it->second.to);
		const RebaseChoice c = ChooseRebase(u, flying, AirTeamOf(r, *m_players), onRoute);
		switch(c.kind)
		{
		case RebaseChoice::Dead: m_c.dead++; break;
		case RebaseChoice::Held: m_c.held++; break;
		case RebaseChoice::NoPlayer: m_c.noPlayer++; break;
		case RebaseChoice::Foreign: m_c.foreign++; break;
		case RebaseChoice::Moved:
			m_c.moved++;
			m_flights.erase(it);   // moved again (another teleport, a carrier's move): the flight is over
			m_c.pending = m_flights.size();
			break;
		default: break;
		}
		if(c.kind != RebaseChoice::Flying)
			return true;
		const Flight& fl = it->second;
		const double t = (m_tMs - fl.t0Ms) / 1000.0;
		RebasePose p;
		if(!fl.path.pose(t, p))
		{
			m_c.ended++;   // landed: stock's (or FixAirBases') drawing at the new base from here on
			m_flights.erase(it);
			m_c.pending = m_flights.size();
			return true;
		}
		if(t < fl.path.takeOffEnd())
			m_c.takingOff++;
		else if(t < fl.path.landingStart())
			m_c.cruising++;
		else
			m_c.landing++;
		io.show = true;
		io.root = true;
		io.rootX = p.x;
		io.rootY = p.y;
		io.heading = true;
		io.yaw = p.yaw;
		float lift = p.lift < 0 ? 0 : p.lift;
		if(lift > srvunits::kMaxUnitExtraLift)
			lift = srvunits::kMaxUnitExtraLift;
		io.lift = lift;   // 4986's hunk H2: the height above the ground under the root (4777's FigurePose::z)
		m_c.lastLift = lift;
		m_c.flying++;
		return true;
	}

	bool animating() const override { return !m_flights.empty(); }

	RebaseCounts m_c;

private:
	Vp64Opt::Id m_id;
	RebaseLook m_look;
	const c5r::heightfield::HeightGrid* m_grid = nullptr;
	const std::vector<SrvFeed::PlayerRecord>* m_players = nullptr;
	uint32_t m_width = 0, m_height = 0;     // the frame's grid
	uint32_t m_feedW = 0, m_feedH = 0;      // the last batch's grid (checks at the event)
	double m_tMs = 0;
	float m_step = 0;   // the distance of two neighbouring plot centres
	std::map<int64_t, Flight> m_flights;   // (owner, id) -> its flight
};

}  // namespace

std::unique_ptr<UnitExtra> MakeAirRebaseFlight(Vp64Opt::Id id, const RebaseLook& look)
{
	return std::unique_ptr<UnitExtra>(new AirRebaseFlight(id, look));
}

bool RebaseCountsOf(const UnitExtra& x, RebaseCounts& out)
{
	const AirRebaseFlight* p = dynamic_cast<const AirRebaseFlight*>(&x);
	if(!p)
		return false;
	out = p->m_c;
	return true;
}

}  // namespace srvextras
