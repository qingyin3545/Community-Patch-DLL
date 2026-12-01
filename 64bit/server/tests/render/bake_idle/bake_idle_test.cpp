// bake_idle_test.cpp - tests of the idle bakes after a load (ticket 0749, the rest hold ticket 0822;
// server/src/render/srv_bake_idle.h).
// Written 2026-11-26 for this repository (GPL-3.0-or-later).
//
//   bake_idle_test.exe   every test; last line "bake_idle_test: OK (<n> checks)" and exit 0, else
//                        "bake_idle_test: FAILED: <n> of <m> checks" and exit 1
//
// The window's decision (IdleAfterLoadBudget), the parse of the overrides (ParseIdleAfterLoadMs) and the state machine
// the residency source drives (IdleAfterLoadWindow: onField from ResidencySource::onField, cap from ResidencySource::idle).
// The residency's own wiring (which time is the last moving frame, the log lines) is covered live and in the rig.
#include "srv_bake_idle.h"
#include <stdio.h>

using namespace srvrender;

static int g_fails = 0;
static int g_checks = 0;

#define CHECK(cond)                                                                                 \
	do                                                                                              \
	{                                                                                               \
		++g_checks;                                                                                 \
		if(!(cond))                                                                                 \
		{                                                                                           \
			++g_fails;                                                                              \
			fprintf(stderr, "CHECK FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond);                 \
		}                                                                                           \
	} while(0)

// The pure decision: no window, the window's bounds, the hold's bound, the cap's min, a budget of 0 stays 0.
static void TestBudget()
{
	int why = -1;
	// no window open: the budget as given
	CHECK(IdleAfterLoadBudget(4, 1000, -1, 60000, 999, 300, 0, &why) == 4 && why == 0);
	// window off (0 ms) even with a start: unchanged
	CHECK(IdleAfterLoadBudget(4, 1000, 0, 0, 999, 300, 0, &why) == 4 && why == 0);
	// inside the window, moving (a moving frame 1 ms ago): capped to 0
	CHECK(IdleAfterLoadBudget(4, 1000, 0, 60000, 999, 300, 0, &why) == 0 && why == 1);
	// the hold's bound: 299.9 ms after the last moving frame still moving, 300 ms at rest
	CHECK(IdleAfterLoadBudget(4, 1299.9, 0, 60000, 1000, 300, 0, &why) == 0 && why == 1);
	CHECK(IdleAfterLoadBudget(4, 1300, 0, 60000, 1000, 300, 0, &why) == 4 && why == 3);
	// never moved (the residency's initial -1e18): at rest
	CHECK(IdleAfterLoadBudget(4, 1000, 0, 60000, -1e18, 300, 0, &why) == 4 && why == 3);
	// the window's bound: [start, start + window)
	CHECK(IdleAfterLoadBudget(4, 60099.9, 100, 60000, 60099, 300, 0, &why) == 0 && why == 1);
	CHECK(IdleAfterLoadBudget(4, 60100, 100, 60000, 60099, 300, 0, &why) == 4 && why == 2);
	// at the window's start itself
	CHECK(IdleAfterLoadBudget(4, 100, 100, 60000, 99, 300, 0, &why) == 0 && why == 1);
	// a cap: min(budget, cap)
	CHECK(IdleAfterLoadBudget(4, 1000, 0, 60000, 999, 300, 1.5, &why) == 1.5 && why == 1);
	CHECK(IdleAfterLoadBudget(1, 1000, 0, 60000, 999, 300, 1.5, &why) == 1 && why == 1);
	// the host's own 0 (a camera waits) stays 0 inside and outside
	CHECK(IdleAfterLoadBudget(0, 1000, 0, 60000, 999, 300, 1.5, &why) == 0 && why == 1);
	CHECK(IdleAfterLoadBudget(0, 1000, -1, 60000, 999, 300, 1.5, &why) == 0 && why == 0);
	// why may be NULL
	CHECK(IdleAfterLoadBudget(4, 1000, 0, 60000, 999, 300, 0, nullptr) == 0);
	// hold 0: never moving
	CHECK(IdleAfterLoadBudget(4, 1000, 0, 60000, 1000, 0, 0, &why) == 4 && why == 3);
}

static void TestParse()
{
	double v = -7;
	CHECK(ParseIdleAfterLoadMs("60000", 0, kIdleAfterLoadMaxMs, true, &v) && v == 60000);
	CHECK(ParseIdleAfterLoadMs("0", 0, kIdleAfterLoadMaxMs, true, &v) && v == 0);
	CHECK(ParseIdleAfterLoadMs("3600000", 0, kIdleAfterLoadMaxMs, true, &v) && v == 3600000);
	v = -7;
	CHECK(!ParseIdleAfterLoadMs("3600001", 0, kIdleAfterLoadMaxMs, true, &v) && v == -7);
	CHECK(!ParseIdleAfterLoadMs("-1", 0, kIdleAfterLoadMaxMs, true, &v) && v == -7);
	CHECK(!ParseIdleAfterLoadMs("1.5", 0, kIdleAfterLoadMaxMs, true, &v) && v == -7);   // whole only
	CHECK(!ParseIdleAfterLoadMs("abc", 0, kIdleAfterLoadMaxMs, true, &v) && v == -7);
	CHECK(!ParseIdleAfterLoadMs("100x", 0, kIdleAfterLoadMaxMs, true, &v) && v == -7);
	CHECK(!ParseIdleAfterLoadMs("", 0, kIdleAfterLoadMaxMs, true, &v) && v == -7);
	CHECK(!ParseIdleAfterLoadMs(nullptr, 0, kIdleAfterLoadMaxMs, true, &v) && v == -7);
	CHECK(!ParseIdleAfterLoadMs("nan", 0, kIdleAfterLoadMaxMs, false, &v) && v == -7);
	CHECK(ParseIdleAfterLoadMs("1.5", 0, kIdleAfterLoadMaxCapMs, false, &v) && v == 1.5);   // the cap takes a fraction
	CHECK(!ParseIdleAfterLoadMs("100.5", 0, kIdleAfterLoadMaxCapMs, false, &v) && v == 1.5);
}

static IdleAfterLoadWindow Win(double windowMs, double capMs = 0, double holdMs = kIdleAfterLoadHoldMs)
{
	IdleAfterLoadWindow w;
	w.windowMs = windowMs;
	w.capMs = capMs;
	w.holdMs = holdMs;
	return w;
}

// Off: every budget unchanged, no event, no count, whatever the loads and the camera.
static void TestOff()
{
	IdleAfterLoadWindow w = Win(0);
	IdleAfterLoadWindow::Event e = IdleAfterLoadWindow::kOpened;
	CHECK(!w.on());
	CHECK(w.onField(1, 0) == IdleAfterLoadWindow::kNone && !w.armed);
	for(int i = 0; i < 100; ++i)
	{
		CHECK(w.cap(4, 10.0 * i, true, false, 10.0 * i, &e) == 4 && e == IdleAfterLoadWindow::kNone);
	}
	CHECK(!w.open() && w.windows == 0 && w.calls == 0 && w.capped == 0);
}

// The window's life: armed by a new load, opened at the first call after the field's first drawn frame, capped while
// moving, full budget at rest, closed at its end; then nothing until the next load.
static void TestLife()
{
	IdleAfterLoadWindow w = Win(1000);
	IdleAfterLoadWindow::Event e = IdleAfterLoadWindow::kNone;
	// before any field: no window
	CHECK(w.cap(4, 0, true, false, 0, &e) == 4 && e == IdleAfterLoadWindow::kNone && !w.open());
	CHECK(w.onField(7, 10) == IdleAfterLoadWindow::kNone && w.armed && w.seq == 7);
	// before the first drawn frame: not open, not capped, even moving
	CHECK(w.cap(4, 20, false, false, 20, &e) == 4 && e == IdleAfterLoadWindow::kNone && !w.open() && w.armed);
	// the first call after the first draw opens it (t = 100), moving: capped
	CHECK(w.cap(4, 100, true, false, 99, &e) == 0 && e == IdleAfterLoadWindow::kOpened && w.open() && w.startMs == 100);
	CHECK(w.windows == 1 && w.calls == 1 && w.capped == 1 && w.runCalls == 1 && w.runCapped == 1);
	// at rest (last moving frame 400 ms ago): full budget, counted
	CHECK(w.cap(4, 500, true, false, 100, &e) == 4 && e == IdleAfterLoadWindow::kNone);
	CHECK(w.calls == 2 && w.capped == 1);
	// moving again near the end
	CHECK(w.cap(4, 1099, true, false, 1098, &e) == 0 && e == IdleAfterLoadWindow::kNone && w.capped == 2);
	// its end (t = 1100): full budget, closed, its numbers kept
	CHECK(w.cap(4, 1100, true, false, 1099, &e) == 4 && e == IdleAfterLoadWindow::kClosedEnd && !w.open());
	CHECK(w.lastClosedAfterMs == 1000 && w.lastClosedCalls == 3 && w.lastClosedCapped == 2 && w.lastClosedSeq == 7);
	CHECK(w.calls == 3);   // the closing call is not counted inside the window
	// after it: no cap, no event, no count
	CHECK(w.cap(4, 1200, true, false, 1199, &e) == 4 && e == IdleAfterLoadWindow::kNone && w.calls == 3);
	// the same load's field again (a live edit applied whole): no new window
	CHECK(w.onField(7, 1300) == IdleAfterLoadWindow::kNone && !w.armed);
	CHECK(w.cap(4, 1400, true, false, 1399, &e) == 4 && e == IdleAfterLoadWindow::kNone && w.windows == 1);
	// a new load: a new window, counts per window restart
	CHECK(w.onField(8, 2000) == IdleAfterLoadWindow::kNone && w.armed && w.seq == 8);
	CHECK(w.cap(4, 2100, true, false, 2100, &e) == 0 && e == IdleAfterLoadWindow::kOpened && w.windows == 2);
	CHECK(w.runCalls == 1 && w.runCapped == 1 && w.calls == 4 && w.capped == 3);
}

// A live edit's field of the same load while a window is open: the window runs on with its start.
static void TestLiveEditKeepsWindow()
{
	IdleAfterLoadWindow w = Win(1000);
	IdleAfterLoadWindow::Event e;
	w.onField(3, 0);
	CHECK(w.cap(4, 10, true, false, 10, &e) == 0 && e == IdleAfterLoadWindow::kOpened);
	CHECK(w.onField(3, 500) == IdleAfterLoadWindow::kNone && w.open() && w.startMs == 10);
	// drawnSinceField false after the edit's field (the residency resets it for every field): the open window still caps
	CHECK(w.cap(4, 600, false, false, 600, &e) == 0 && e == IdleAfterLoadWindow::kNone);
}

// A new load while a window is open closes it (kClosedLoad, the old load's numbers) and arms the next.
static void TestNewLoadClosesOpenWindow()
{
	IdleAfterLoadWindow w = Win(60000);
	IdleAfterLoadWindow::Event e;
	w.onField(1, 0);
	w.cap(4, 100, true, false, 100, &e);
	w.cap(4, 200, true, false, -1e18, &e);   // at rest
	CHECK(w.onField(2, 5100) == IdleAfterLoadWindow::kClosedLoad && !w.open() && w.armed && w.seq == 2);
	CHECK(w.lastClosedSeq == 1 && w.lastClosedAfterMs == 5000 && w.lastClosedCalls == 2 && w.lastClosedCapped == 1);
	// the new window waits for its field's first draw
	CHECK(w.cap(4, 5200, false, false, 5200, &e) == 4 && e == IdleAfterLoadWindow::kNone && !w.open());
	CHECK(w.cap(4, 5300, true, false, 5300, &e) == 0 && e == IdleAfterLoadWindow::kOpened && w.startMs == 5300);
}

// The offline players (settle) are never capped and change nothing; a window armed then stays armed.
static void TestSettle()
{
	IdleAfterLoadWindow w = Win(1000);
	IdleAfterLoadWindow::Event e;
	w.onField(1, 0);
	CHECK(w.cap(4, 10, true, true, 10, &e) == 4 && e == IdleAfterLoadWindow::kNone && w.armed && !w.open() && w.calls == 0);
	CHECK(w.cap(4, 20, true, false, 20, &e) == 0 && e == IdleAfterLoadWindow::kOpened);
	CHECK(w.cap(4, 30, true, true, 30, &e) == 4 && e == IdleAfterLoadWindow::kNone && w.calls == 1);
}

// A cap above 0 and a long hold (the TEST ONLY overrides): min(budget, cap) for the whole window when the hold covers it.
static void TestCapAndHold()
{
	IdleAfterLoadWindow w = Win(1000, 1.0, 600000);
	IdleAfterLoadWindow::Event e;
	w.onField(1, 0);
	CHECK(w.cap(4, 10, true, false, 5, &e) == 1.0 && e == IdleAfterLoadWindow::kOpened);
	CHECK(w.cap(4, 900, true, false, 5, &e) == 1.0);   // 895 ms still: within the hold
	CHECK(w.cap(0.5, 950, true, false, 5, &e) == 0.5);
	CHECK(w.cap(4, 1010, true, false, 5, &e) == 4 && e == IdleAfterLoadWindow::kClosedEnd);
}

// The defaults the residency source takes.
static void TestDefaults()
{
	CHECK(kIdleAfterLoadDefaultMs == 60000 && kIdleAfterLoadHoldMs == 300 && kIdleAfterLoadMaxMs == 3600000);
	IdleAfterLoadWindow w;
	CHECK(!w.on() && w.capMs == 0 && w.holdMs == kIdleAfterLoadHoldMs && !w.open() && !w.armed);
	// ticket 0822: the rest hold is off by default (0749's slices) and has the window's range
	CHECK(kIdleAfterLoadRestHoldDefaultMs == 0 && kIdleAfterLoadMaxRestHoldMs == 3600000);
	CHECK(w.restHoldMs == 0 && w.held == 0 && w.runHeld == 0 && !w.runHoldOpen);
}

// ticket 0822: the pure decision with a rest hold: at rest inside [start, start + restHold) capped (why 4); moving stays
// why 1; past the hold at rest why 3; the window's end wins; restHold 0 (the default argument) is 0749's decision.
static void TestRestHoldBudget()
{
	int why = -1;
	// at rest (never moved), inside the hold: capped to the cap, why 4
	CHECK(IdleAfterLoadBudget(4, 1000, 0, 60000, -1e18, 300, 0, &why, 30000) == 0 && why == 4);
	CHECK(IdleAfterLoadBudget(4, 1000, 0, 60000, -1e18, 300, 1.5, &why, 30000) == 1.5 && why == 4);
	CHECK(IdleAfterLoadBudget(1, 1000, 0, 60000, -1e18, 300, 1.5, &why, 30000) == 1 && why == 4);
	// the hold's bound: [start, start + restHold)
	CHECK(IdleAfterLoadBudget(4, 30099.9, 100, 60000, -1e18, 300, 0, &why, 30000) == 0 && why == 4);
	CHECK(IdleAfterLoadBudget(4, 30100, 100, 60000, -1e18, 300, 0, &why, 30000) == 4 && why == 3);
	// moving inside the hold: still why 1 (the moving cap counts first)
	CHECK(IdleAfterLoadBudget(4, 1000, 0, 60000, 999, 300, 0, &why, 30000) == 0 && why == 1);
	// a hold longer than the window: the window's end ends it
	CHECK(IdleAfterLoadBudget(4, 1100, 100, 1000, -1e18, 300, 0, &why, 30000) == 4 && why == 2);
	// no window open, or the window off: the hold does nothing
	CHECK(IdleAfterLoadBudget(4, 1000, -1, 60000, -1e18, 300, 0, &why, 30000) == 4 && why == 0);
	CHECK(IdleAfterLoadBudget(4, 1000, 0, 0, -1e18, 300, 0, &why, 30000) == 4 && why == 0);
	// restHold 0 given explicitly equals the default argument (0749's decision) at rest and moving
	for(int i = 0; i < 50; ++i)
	{
		const double now = 37.0 * i, last = (i % 3) ? now - 1 : -1e18;
		int a = -1, b = -1;
		const double ua = IdleAfterLoadBudget(4, now, 0, 1000, last, 300, 0.5, &a);
		const double ub = IdleAfterLoadBudget(4, now, 0, 1000, last, 300, 0.5, &b, 0);
		CHECK(ua == ub && a == b && a != 4);
	}
}

// ticket 0822: the window with a rest hold: held at rest until the hold's end (one kRestHoldEnd event, its numbers), then
// full budgets at rest and the 0749 cap while moving until the window's end; the close line's held count.
static void TestRestHoldLife()
{
	IdleAfterLoadWindow w = Win(10000);
	w.restHoldMs = 3000;
	IdleAfterLoadWindow::Event e = IdleAfterLoadWindow::kNone;
	w.onField(5, 0);
	// opened at rest: held (the opening call reports kOpened, not the hold)
	CHECK(w.cap(4, 100, true, false, -1e18, &e) == 0 && e == IdleAfterLoadWindow::kOpened && w.runHoldOpen);
	CHECK(w.held == 1 && w.runHeld == 1 && w.capped == 0 && w.calls == 1);
	// at rest inside the hold: held
	CHECK(w.cap(4, 2000, true, false, -1e18, &e) == 0 && e == IdleAfterLoadWindow::kNone && w.runHeld == 2);
	// moving inside the hold: the moving cap (counted as capped, not held)
	CHECK(w.cap(4, 2500, true, false, 2499, &e) == 0 && e == IdleAfterLoadWindow::kNone && w.runCapped == 1 && w.runHeld == 2);
	// at rest just before the hold's end (start 100 + 3000): held
	CHECK(w.cap(4, 3099.9, true, false, 2499, &e) == 0 && e == IdleAfterLoadWindow::kNone && w.runHeld == 3);
	// the hold's end: the full budget at rest and one kRestHoldEnd with its numbers
	CHECK(w.cap(4, 3100, true, false, 2499, &e) == 4 && e == IdleAfterLoadWindow::kRestHoldEnd && !w.runHoldOpen);
	CHECK(w.lastHoldAfterMs == 3000 && w.lastHoldHeld == 3);
	// after it: no second event; rest full, moving capped
	CHECK(w.cap(4, 4000, true, false, 2499, &e) == 4 && e == IdleAfterLoadWindow::kNone);
	CHECK(w.cap(4, 5000, true, false, 4999, &e) == 0 && e == IdleAfterLoadWindow::kNone && w.runCapped == 2);
	// the window's end: closed, the held count kept for the close line
	CHECK(w.cap(4, 10100, true, false, -1e18, &e) == 4 && e == IdleAfterLoadWindow::kClosedEnd);
	CHECK(w.lastClosedHeld == 3 && w.lastClosedCapped == 2 && w.lastClosedCalls == 7 && w.held == 3);
	// the next load: a new hold, counts per window restart
	w.onField(6, 20000);
	CHECK(w.cap(4, 20100, true, false, -1e18, &e) == 0 && e == IdleAfterLoadWindow::kOpened && w.runHeld == 1 && w.held == 4);
}

// ticket 0822: a hold longer than the window: closed by the window's end, no kRestHoldEnd; a new load mid-hold closes the
// window (kClosedLoad) with its held count and the next window's hold starts again.
static void TestRestHoldBoundedByWindow()
{
	IdleAfterLoadWindow w = Win(1000);
	w.restHoldMs = 600000;
	IdleAfterLoadWindow::Event e;
	w.onField(1, 0);
	CHECK(w.cap(4, 10, true, false, -1e18, &e) == 0 && e == IdleAfterLoadWindow::kOpened);
	CHECK(w.cap(4, 900, true, false, -1e18, &e) == 0 && e == IdleAfterLoadWindow::kNone);
	CHECK(w.cap(4, 1010, true, false, -1e18, &e) == 4 && e == IdleAfterLoadWindow::kClosedEnd && w.lastClosedHeld == 2);
	CHECK(!w.runHoldOpen);
	CHECK(w.cap(4, 1100, true, false, -1e18, &e) == 4 && e == IdleAfterLoadWindow::kNone && w.held == 2);
	IdleAfterLoadWindow v = Win(60000);
	v.restHoldMs = 30000;
	v.onField(1, 0);
	v.cap(4, 10, true, false, -1e18, &e);
	v.cap(4, 20, true, false, -1e18, &e);
	CHECK(v.onField(2, 5000) == IdleAfterLoadWindow::kClosedLoad && v.lastClosedHeld == 2 && !v.runHoldOpen);
	CHECK(v.cap(4, 5100, true, false, -1e18, &e) == 0 && e == IdleAfterLoadWindow::kOpened && v.runHeld == 1 && v.runHoldOpen);
}

// ticket 0822: the rest hold with the window off does nothing (0749's off: every budget unchanged), and settle is never
// held.
static void TestRestHoldOffAndSettle()
{
	IdleAfterLoadWindow w = Win(0);
	w.restHoldMs = 30000;
	IdleAfterLoadWindow::Event e;
	w.onField(1, 0);
	for(int i = 0; i < 20; ++i)
		CHECK(w.cap(4, 100.0 * i, true, false, -1e18, &e) == 4 && e == IdleAfterLoadWindow::kNone);
	CHECK(w.held == 0 && w.windows == 0);
	IdleAfterLoadWindow s = Win(60000);
	s.restHoldMs = 30000;
	s.onField(1, 0);
	CHECK(s.cap(4, 10, true, true, -1e18, &e) == 4 && e == IdleAfterLoadWindow::kNone && s.held == 0 && s.armed);
}

// ticket 0822: restHoldMs 0 gives 0749's returns, events and counts call for call (the same sequence through two windows).
static void TestRestHoldZeroIs0749()
{
	IdleAfterLoadWindow a = Win(2000), b = Win(2000);
	b.restHoldMs = 0;
	a.onField(1, 0);
	b.onField(1, 0);
	for(int i = 0; i < 400; ++i)
	{
		const double now = 13.0 * i;
		const double last = (i / 20) % 2 ? now - 5 : -1e18;
		if(i == 250)
		{
			a.onField(2, now);
			b.onField(2, now);
		}
		IdleAfterLoadWindow::Event ea, eb;
		const double ua = a.cap(4, now, i % 7 != 0, false, last, &ea);
		const double ub = b.cap(4, now, i % 7 != 0, false, last, &eb);
		CHECK(ua == ub && ea == eb && ea != IdleAfterLoadWindow::kRestHoldEnd);
	}
	CHECK(a.calls == b.calls && a.capped == b.capped && a.windows == b.windows && b.held == 0);
}

// ---- ticket 0882: the post-load bake-ahead period (PostLoadBakeAhead) ----
typedef PostLoadBakeAhead PL;

static void TestPostLoadDefaults()
{
	PL p;
	CHECK(kPostLoadFitDefault == 1 && p.mode == 1 && p.on() && !p.open() && !p.prep() && !p.armed);
	CHECK(kPostLoadFitMaxMs == 600000 && p.maxMs == kPostLoadFitMaxMs);
	PL::Event e = PL::kOpened;
	// no field yet: nothing armed, nothing open, the event cleared
	CHECK(!p.step(0, true, false, false, false, &e) && e == PL::kNone && p.periods == 0 && p.calls == 0);
}

static void TestPostLoadLife()
{
	PL p;
	PL::Event e = PL::kNone;
	CHECK(p.onField(3, 100) == PL::kNone && p.armed && !p.open());
	// before the field's first drawn frame: not in the period, still armed
	CHECK(!p.step(110, false, false, false, false, &e) && e == PL::kNone && p.armed);
	// the first call after it opens the period (in it), even with aheadDone already true (seen by the next call)
	CHECK(p.step(120, true, false, true, false, &e) && e == PL::kOpened && p.open() && !p.armed && p.periods == 1);
	CHECK(p.prep() && p.calls == 1 && p.runCalls == 1);
	// the next call reads aheadDone: closed, kClosedDone, its numbers kept
	CHECK(!p.step(130, true, false, true, false, &e) && e == PL::kClosedDone && !p.open());
	CHECK(p.lastWhy == PL::kClosedDone && p.lastMs == 10 && p.lastCalls == 1 && p.lastSeq == 3 && !p.prep());
	// closed: later calls are outside, no event
	CHECK(!p.step(140, true, false, false, false, &e) && e == PL::kNone && p.calls == 1);
	// a long period: in it until the residency is done
	CHECK(p.onField(4, 1000) == PL::kNone && p.armed);
	CHECK(p.step(1010, true, false, false, false, &e) && e == PL::kOpened);
	for(int i = 1; i <= 500; ++i)
		CHECK(p.step(1010 + 10.0 * i, true, false, false, false, &e) && e == PL::kNone);
	CHECK(p.runCalls == 501 && p.calls == 502);
	CHECK(!p.step(7000, true, false, true, false, &e) && e == PL::kClosedDone && p.lastMs == 5990 && p.lastCalls == 501);
	CHECK(p.periods == 2);
}

static void TestPostLoadEnds()
{
	PL p;
	PL::Event e = PL::kNone;
	// stopped (out of memory at radius 0)
	p.onField(1, 0);
	CHECK(p.step(10, true, false, false, false, &e) && e == PL::kOpened);
	CHECK(!p.step(20, true, false, false, true, &e) && e == PL::kClosedStopped && p.lastWhy == PL::kClosedStopped);
	// aheadDone wins over stopped when both are set
	p.onField(2, 100);
	p.step(110, true, false, false, false, &e);
	CHECK(!p.step(120, true, false, true, true, &e) && e == PL::kClosedDone);
	// the bound
	p.maxMs = 1000;
	p.onField(3, 200);
	CHECK(p.step(210, true, false, false, false, &e) && e == PL::kOpened);
	CHECK(p.step(1209.9, true, false, false, false, &e) && e == PL::kNone);
	CHECK(!p.step(1210, true, false, false, false, &e) && e == PL::kClosedBound && p.lastMs == 1000);
	// a new load's field closes an open period (kClosedLoad from onField) and arms the next
	p.maxMs = kPostLoadFitMaxMs;
	p.onField(4, 2000);
	CHECK(p.step(2010, true, false, false, false, &e) && e == PL::kOpened);
	CHECK(p.onField(5, 2500) == PL::kClosedLoad && !p.open() && p.armed && p.lastSeq == 4 && p.lastMs == 490);
	CHECK(!p.step(2510, false, false, false, false, &e) && e == PL::kNone);
	CHECK(p.step(2520, true, false, false, false, &e) && e == PL::kOpened && p.seq == 5);
	// the event pointer may be NULL
	CHECK(p.step(2530, true, false, false, false, nullptr));
	CHECK(!p.step(2540, true, false, true, false, nullptr) && p.lastWhy == PL::kClosedDone);
}

static void TestPostLoadLiveEditKeepsPeriod()
{
	PL p;
	PL::Event e = PL::kNone;
	p.onField(7, 0);
	CHECK(p.step(10, true, false, false, false, &e) && e == PL::kOpened);
	// the same load's field again (a live edit applied whole): the period runs on, nothing re-armed
	CHECK(p.onField(7, 50) == PL::kNone && p.open() && !p.armed);
	CHECK(p.step(60, true, false, false, false, &e) && e == PL::kNone && p.periods == 1);
	// closed, then the same load's field again: no new period
	CHECK(!p.step(70, true, false, true, false, &e) && e == PL::kClosedDone);
	CHECK(p.onField(7, 80) == PL::kNone && !p.armed);
	CHECK(!p.step(90, true, false, false, false, &e) && e == PL::kNone && p.periods == 1);
}

static void TestPostLoadOffAndSettle()
{
	static const int kModes[] = {0, 3, -1};
	for(int mode : kModes)
	{
		PL p;
		p.mode = mode;
		PL::Event e = PL::kNone;
		CHECK(!p.on());
		CHECK(p.onField(1, 0) == PL::kNone && !p.armed);
		for(int i = 0; i < 50; ++i)
			CHECK(!p.step(10.0 * i, true, false, false, false, &e) && e == PL::kNone);
		CHECK(p.periods == 0 && p.calls == 0 && !p.prep());
	}
	// settle (the offline players) never opens a period and never counts a call; a live call afterwards opens it
	PL p;
	PL::Event e = PL::kNone;
	p.onField(1, 0);
	for(int i = 0; i < 20; ++i)
		CHECK(!p.step(10.0 * i, true, true, false, false, &e) && e == PL::kNone);
	CHECK(p.armed && !p.open() && p.periods == 0);
	CHECK(p.step(300, true, false, false, false, &e) && e == PL::kOpened);
	// settle inside an open period: not in it, the period stays open
	CHECK(!p.step(310, true, true, true, false, &e) && e == PL::kNone && p.open());
	// mode 2: the fit only, no prep
	PL q;
	q.mode = 2;
	q.onField(1, 0);
	CHECK(q.on() && q.step(10, true, false, false, false, &e) && e == PL::kOpened && !q.prep());
}

int main()
{
	TestBudget();
	TestParse();
	TestOff();
	TestLife();
	TestLiveEditKeepsWindow();
	TestNewLoadClosesOpenWindow();
	TestSettle();
	TestCapAndHold();
	TestDefaults();
	TestRestHoldBudget();
	TestRestHoldLife();
	TestRestHoldBoundedByWindow();
	TestRestHoldOffAndSettle();
	TestRestHoldZeroIs0749();
	TestPostLoadDefaults();
	TestPostLoadLife();
	TestPostLoadEnds();
	TestPostLoadLiveEditKeepsPeriod();
	TestPostLoadOffAndSettle();
	if(g_fails)
	{
		printf("bake_idle_test: FAILED: %d of %d checks\n", g_fails, g_checks);
		return 1;
	}
	printf("bake_idle_test: OK (%d checks)\n", g_checks);
	return 0;
}
