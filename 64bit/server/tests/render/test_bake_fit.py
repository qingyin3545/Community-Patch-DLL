"""Ticket 0703: idle bakes fitted between cameras (ResidencySourceConfig::bakeFit, C5_RENDER_BAKE_FIT; research/05-graphics-
composition/terrain-bake-residency.md 8). While the camera moves, an idle() slice starts a bake only when it is expected
to end before the next camera, so a camera seldom finds the render thread inside an idle bake; a bake that does not fit
waits, and one is admitted at the latest 250 ms after the last admitted slice. Off by default (mode 0, after the A/B of
2026-11-23); the cases of the fit set C5_RENDER_BAKE_FIT=1.

The rig of test_bake_yield.py (render_host_test.exe = the render objects server.exe links; fake composite on a hidden
desktop; the stand-in baker slowed by render_test_bake_cpu_ms). The cameras look away from the map, so every bake is an
idle() one. Every negative case checks the outputs and the exit code.

Ticket 0882 (terrain-bake-residency.md 10): from a load's first drawn frame to its bake-ahead's end every idle slice is
fitted (as mode 2) by default (C5_RENDER_POST_LOAD_FIT, 0 off, 1 the default, 2 the fit only). These rigs bake only the
bake-ahead, so 0703's cases run with it at 0 (an autouse fixture) and the test_post_load_* cases test the period.
"""
import os
import re
import threading
import time

import pytest

import renderfx as fx

BAKE_MS = 8.0       # one stand-in bake
BUDGET_MS = 100.0   # one idle slice may hold the thread this long without the yield or the fit
AWAY = 50000.0      # camera x far off the map (6 x 6 plots = 384 units)


@pytest.fixture
def rig(tmp_path, hidden_desktop, built, exe, request):
    r = fx.Rig(tmp_path, hidden_desktop, built, exe, request.node.name[:28].replace("[", "_").replace("]", ""))
    yield r
    r.close()


PLF = "C5_RENDER_POST_LOAD_FIT"   # ticket 0882: the post-load bake-ahead's fit (default 1)


@pytest.fixture(autouse=True)
def plf_env(monkeypatch, request):
    """Ticket 0882: the post-load period fits every slice of a load's bake-ahead (these rigs bake only the bake-ahead), so
    0703's cases run with it off (0, the slices before 0882) and the 0882 cases (named test_post_load_*) set it themselves."""
    if not request.node.name.startswith("test_post_load"):
        monkeypatch.setenv(PLF, "0")
    else:
        monkeypatch.delenv(PLF, raising=False)


@pytest.fixture
def fit_env():
    """Sets C5_RENDER_BAKE_FIT for the host started in the test (inherited), restored after."""
    old = os.environ.get("C5_RENDER_BAKE_FIT")

    def put(v):
        if v is None:
            os.environ.pop("C5_RENDER_BAKE_FIT", None)
        else:
            os.environ["C5_RENDER_BAKE_FIT"] = v
    yield put
    put(old)


def fit_lines(text):
    """The 'residency fit 1s:' lines as dicts: the per-second part, and the totals after '| tot' as 'tot_<name>'."""
    out = []
    for ln in text.splitlines():
        if "residency fit 1s:" not in ln:
            continue
        head, _, tot = ln.partition("| tot")
        d = {k: float(v) for k, v in re.findall(r"(\w+)=(-?[\d.]+)", head)}
        d.update({"tot_" + k: float(v) for k, v in re.findall(r"(\w+)=(-?[\d.]+)", tot)})
        out.append(d)
    return out


class Cameras:
    """Writes a camera every 1/hz s on a thread; moving: the pan changes with each frame (the residency's moving test is a
    changed view matrix), else the same view every frame. gap_max_ms: the longest time between two camera writes (ticket
    0839, as test_bake_yield.py's since 0496: the load on the machine can starve this writer for longer than its period)."""

    def __init__(self, rig, hz, moving):
        self.rig, self.hz, self.moving = rig, hz, moving
        self.gap_max_ms = 0.0
        self.stop = threading.Event()
        self.th = threading.Thread(target=self.run, daemon=True)

    def run(self):
        f = 2
        t_last = time.perf_counter()
        while not self.stop.is_set():
            self.rig.sec.write_camera(fx.synth_camera(frame=f, pan=AWAY + (f % 7 if self.moving else 0)))
            now = time.perf_counter()
            self.gap_max_ms = max(self.gap_max_ms, (now - t_last) * 1000.0)
            t_last = now
            f += 1
            time.sleep(1.0 / self.hz)

    def __enter__(self):
        self.th.start()
        return self

    def __exit__(self, *a):
        self.stop.set()
        self.th.join(5)


def start(rig, **keys):
    rig.sec.write_camera(fx.synth_camera(frame=1, pan=AWAY))
    rig.tap(load_seq=1)
    # ticket 0749 (MC #18268): these cases measure the idle bake itself, so the window after a load (no idle bake while the
    # camera moves in the first 60 s) is off here; server/tests/render/bake_idle/ tests the window
    keys.setdefault("render_idle_bake_after_load_ms", 0)
    return rig.start_until(render_tiles="bake", render_baker="standin", render_test_bake_cpu_ms=BAKE_MS,
                           render_bake_budget_ms=BUDGET_MS, render_bake_rate=100000, **keys)


def run_to_ahead_done(rig, hz, moving, fit_line=True, **keys):
    """A slow bake-ahead (36 tiles x BAKE_MS) while cameras arrive at hz; returns (the last residency line, the fit lines).
    fit_line: also wait for a 'residency fit 1s:' line (the fit writes its line a second after its first call with work,
    and the bake-ahead may end sooner)."""
    p = start(rig, **keys)
    with Cameras(rig, hz, moving) as cams:
        rig.wait_residency(fx.ahead_done, p=p)
        if fit_line:
            rig.wait_log(r"residency fit 1s:", p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    lines = fx.residency_lines(rig.text())
    assert lines, rig.text()[-2000:]
    last = lines[-1]
    assert last["land"] == 36 and last["ahead_done"] == 1 and last["failed"] == 0, last
    last["camera_gap_max_ms"] = cams.gap_max_ms   # ticket 0839: the writer's longest gap, beside the residency's counters
    return last, fit_lines(rig.text())


def test_fit_cuts_the_slice_to_the_camera_gap(rig, fit_env):
    """Mode 1, a moving camera every 25 ms, 8-ms bakes: the slices are admitted with their budget cut to the window
    before the next camera, so most end before a camera comes (few yields), and the bake-ahead completes."""
    fit_env("1")
    last, fl = run_to_ahead_done(rig, hz=40.0, moving=True)
    text = rig.text()
    assert "residency: idle bakes fitted between cameras: mode 1 (while the camera moves" in text, text[:3000]
    assert fl, text[-3000:]
    tot = fl[-1]
    assert tot["mode"] == 1, tot
    fitted = tot["tot_cut"] + tot["tot_admitted"]
    assert fitted >= 3 and tot["tot_fit_bakes"] >= 3, tot
    # the estimates: a bake of the stand-in takes BAKE_MS or a little more (ASan, load); the gap is under the 25 ms period
    est = [d for d in fl if d["bake_ms"] > 0 and d["gap_ms"] >= 0]
    assert est, fl
    assert BAKE_MS * 0.9 <= est[-1]["bake_ms"] < BUDGET_MS / 2, est[-1]
    assert 0 <= est[-1]["gap_ms"] < 1000.0 / 40.0 * 2, est[-1]
    # a slice that ends inside the budget before a camera comes is no yield: far fewer yields than slices
    print("fit:", tot, "residency:", {k: last.get(k) for k in ("idle_slices", "yields", "yield_wait_max_ms", "idle_slice_max_ms",
                                                               "camera_gap_max_ms")})
    assert last["idle_slices"] >= 4, last
    assert last["yields"] < 0.5 * last["idle_slices"], (last, tot)
    # ticket 0839, 0496's allowance of test_bake_yield.py: a slice ends at the first camera that waits, so when the load
    # starves the camera writer for longer than its period (61.5 ms against 50 beside 5-6 heavy jobs, 2026-11-27), a slice
    # may run that much longer, because no camera waited. The allowance is the writer's longest gap minus its period:
    # 1000 / 40 = 25 ms here (test_bake_yield.py's 1000 / 100 = 10 ms is its own rig's period, not a constant), so an
    # unstarved writer adds nothing and only the time a camera was late is allowed (MC #23179)
    assert last["idle_slice_max_ms"] < BUDGET_MS / 2 + max(0.0, last["camera_gap_max_ms"] - 1000.0 / 40.0), last


def test_fit_off_keeps_the_slice_until_a_camera(rig, fit_env):
    """Negative and the default: without C5_RENDER_BAKE_FIT (mode 0) the slice before 0703, which runs until a camera
    waits (most slices end by a yield); no fit line is written."""
    fit_env(None)
    last, fl = run_to_ahead_done(rig, hz=40.0, moving=True, fit_line=False)
    text = rig.text()
    assert "residency: idle bakes fitted between cameras: mode 0 (off: the slices before 0703" in text, text[:3000]
    assert fl == [], fl[:3]
    print("residency:", {k: last.get(k) for k in ("idle_slices", "yields", "yield_wait_max_ms", "idle_slice_max_ms")})
    assert last["idle_slices"] >= 4 and last["yields"] >= 0.5 * last["idle_slices"], last


def test_fit_needs_the_host_yield(rig, fit_env):
    """Negative: render_bake_yield=0: the fit is off whatever the switch says (the line names why), no fit line."""
    fit_env("2")
    p = start(rig, render_bake_yield=0)
    with Cameras(rig, 40.0, True):
        rig.wait_log(r"residency: idle bakes fitted between cameras: off \(render_bake_yield=0 or no host yield; mode 2 asked",
                     p=p)
        rig.wait_residency(fx.ahead_done, p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    assert fit_lines(rig.text()) == []


def test_fit_bad_switch_value_keeps_the_default(rig, fit_env):
    """Negative: C5_RENDER_BAKE_FIT=7 is named LOUD and the default (mode 0) is used."""
    fit_env("7")
    p = start(rig)
    with Cameras(rig, 40.0, True):
        rig.wait_log(r"LOUD: residency: C5_RENDER_BAKE_FIT is not 0, 1 or 2: the default \(0\) is used", p=p)
        rig.wait_log(r"residency: idle bakes fitted between cameras: mode 0 ", p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]


def test_fit_at_rest_keeps_the_slice(rig, fit_env):
    """Mode 1 with a camera that does not move: every slice with a budget is the slice before 0703 (legacy), none is
    fitted, deferred or forced."""
    fit_env("1")
    last, fl = run_to_ahead_done(rig, hz=40.0, moving=False)
    assert fl, rig.text()[-3000:]
    tot = fl[-1]
    assert tot["tot_legacy"] >= 1, tot
    assert tot["tot_admitted"] == 0 and tot["tot_cut"] == 0 and tot["tot_deferred"] == 0 and tot["tot_forced"] == 0, tot
    assert all(d["moving"] == 0 for d in fl), fl


def test_fit_bound_admits_one_bake_when_no_gap_fits(rig, fit_env):
    """Cameras faster than a bake (every ~2 ms against 8-ms bakes): no bake fits a gap, so the bakes wait (deferred) and
    the bound admits one bake at a time (forced), about four a second; the bake-ahead goes on."""
    fit_env("1")
    p = start(rig)
    with Cameras(rig, 500.0, True):
        rig.wait_log(r"residency fit 1s: .*\| tot .*forced=([4-9]|\d\d+) ", p=p, timeout=fx.WAIT_S)
        lines = fit_lines(rig.text())
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    tot = lines[-1]
    print("fit:", tot)
    assert tot["tot_deferred"] > tot["tot_forced"] >= 4, tot
    # a forced call makes one bake (its budget is spent after it); a fitted one may make more
    assert tot["tot_fit_bakes"] >= tot["tot_forced"], tot
    per_s = [d["forced"] for d in lines[1:]]   # the first line may cover less than a second
    assert per_s and max(per_s) <= 1000.0 / 250.0 + 1, lines


# ---- ticket 0882: the post-load bake-ahead inside the frame budget (research/05 terrain-bake-residency.md 10) ----------
END = (r"residency: post-load bake-ahead of load seq 1: ended \(([^)]*)\) (\d+) ms after the first drawn frame, the period "
       r"(\d+) ms: (\d+) bakes \((\d+) idle\); fit admitted (\d+) cut (\d+) deferred (\d+) forced (\d+) legacy (\d+); prep "
       r"worker (\d+) ms")


def test_post_load_fit_default_fits_the_bake_ahead_at_rest(rig, fit_env):
    """The default (mode 1; the stand-in has no pipeline, so the fit only) with 0703's fit off and a camera at rest every
    25 ms: from the first drawn frame to the bake-ahead's end every slice is fitted (mode 2), so few slices end with a
    camera waiting; the period ends with the bake-ahead, its line names the counts, and the bake-ahead completes."""
    fit_env(None)
    p = start(rig)
    with Cameras(rig, 40.0, False):
        rig.wait_residency(fx.ahead_done, p=p)
        rig.wait_log(END, p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    text = rig.text()
    last = fx.residency_lines(text)[-1]
    assert last["land"] == 36 and last["ahead_done"] == 1 and last["failed"] == 0, last
    fl = fit_lines(text)
    assert "residency: post-load bake-ahead: mode 1 (ticket 0882, C5_RENDER_POST_LOAD_FIT)" in text, text[:4000]
    assert "no prep ahead (the stand-in baker has no pipeline): the fit only" in text, text[:4000]
    assert "residency: idle bakes fitted between cameras: mode 0 (off" in text, text[:4000]
    assert re.search(r"residency: post-load bake-ahead of load seq 1: fitted between cameras from \d+ ms after the first "
                     r"drawn frame \(mode 1, the fit only; ticket 0882\)", text), text[-4000:]
    m = re.search(END, text)
    assert m, text[-4000:]
    why, after, period, n, idle = m.group(1), int(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5))
    admitted, cut, deferred, forced = (int(m.group(i)) for i in (6, 7, 8, 9))
    print("end:", m.group(0), "residency:", {k: last.get(k) for k in ("idle_slices", "yields", "idle_slice_max_ms")})
    assert why == "the bake-ahead is complete" and 0 < period <= after, m.group(0)
    assert n >= 3 and admitted + cut >= 3 and admitted + cut + forced >= 1, m.group(0)
    assert int(m.group(11)) == 0, m.group(0)   # no worker without a pipeline
    # fitted slices mostly end before the next camera: fewer yields than the slices before 0882, which nearly all yield
    # (below). The period's estimates are medians (10.2), so under this rig's jittery Python cameras about half the
    # admitted bakes may still meet a camera (7 of 13 slices on the run_all of 2026-11-28 21:0x; 0703's p25 / p75 had
    # 2 of 17): the bound is three quarters
    assert last["idle_slices"] >= 4 and last["yields"] < 0.75 * last["idle_slices"], last
    # the fit's 1-s lines (a bake-ahead of about a second may end before the first): every one inside the period
    assert all(d["mode"] == 2 and d["plf"] == 1 for d in fl), fl
    assert not [ln for ln in text.splitlines() if "LOUD" in ln and "POST_LOAD" in ln], text[-2000:]


def test_post_load_fit_off_keeps_the_slices(rig, fit_env, monkeypatch):
    """Negative: C5_RENDER_POST_LOAD_FIT=0: the slices before 0882 (at rest most end with a camera waiting), no period
    line, no fit line."""
    fit_env(None)
    monkeypatch.setenv(PLF, "0")
    last, fl = run_to_ahead_done(rig, hz=40.0, moving=False, fit_line=False)
    text = rig.text()
    assert "residency: post-load bake-ahead: mode 0 (off: the slices before 0882" in text, text[:4000]
    assert "post-load bake-ahead of load" not in text and fl == [], text[-3000:]
    assert last["idle_slices"] >= 4 and last["yields"] >= 0.5 * last["idle_slices"], last


def test_post_load_fit_bad_value_keeps_the_default(rig, fit_env, monkeypatch):
    """Negative: C5_RENDER_POST_LOAD_FIT=7 is named LOUD and the default (mode 1) is used."""
    fit_env(None)
    monkeypatch.setenv(PLF, "7")
    p = start(rig)
    with Cameras(rig, 40.0, False):
        rig.wait_log(r"LOUD: residency: C5_RENDER_POST_LOAD_FIT is not 0, 1 or 2: the default \(1\) is used", p=p)
        rig.wait_log(r"residency: post-load bake-ahead: mode 1 \(ticket 0882", p=p)
        rig.wait_residency(fx.ahead_done, p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]


def test_post_load_fit_needs_the_host_yield(rig, fit_env):
    """Negative: render_bake_yield=0: the period is off (the line names why), no period or fit line."""
    fit_env(None)
    p = start(rig, render_bake_yield=0)
    with Cameras(rig, 40.0, False):
        rig.wait_log(r"residency: post-load bake-ahead: off \(render_bake_yield=0 or no host yield; mode 1 asked; ticket 0882\)",
                     p=p)
        rig.wait_residency(fx.ahead_done, p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    text = rig.text()
    assert "post-load bake-ahead of load" not in text and fit_lines(text) == [], text[-3000:]


def test_post_load_fit_bound_when_no_gap_fits(rig, fit_env):
    """Cameras at rest faster than a bake (every ~2 ms against 8-ms bakes): in the period no bake fits a gap, so the bakes
    wait and the bound admits one at a time (about four a second); the period stays open while the bake-ahead goes on."""
    fit_env(None)
    p = start(rig)
    with Cameras(rig, 500.0, False):
        rig.wait_log(r"residency fit 1s: mode=2 plf=1 .*\| tot .*forced=([4-9]|\d\d+) ", p=p, timeout=fx.WAIT_S)
        lines = fit_lines(rig.text())
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    tot = lines[-1]
    print("fit:", tot)
    assert tot["tot_deferred"] > tot["tot_forced"] >= 4, tot
    per_s = [d["forced"] for d in lines[1:]]
    assert per_s and max(per_s) <= 1000.0 / 250.0 + 1, lines
    assert "ended (the bake-ahead is complete)" not in rig.text(), rig.text()[-2000:]
