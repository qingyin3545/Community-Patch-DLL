"""Ticket 0712: prep ahead (ResidencySourceConfig::prepAhead, C5_RENDER_PREP_AHEAD; research/05-graphics-composition/
terrain-bake-residency.md 9). The pipeline's worker makes the next bakes' CPU products (layer list, slope classes, blend
vertices and indices, grid normals) and a bake takes them or computes inline; the bytes are the same. Off by default.

The rig of test_residency_source.py (render_host_test.exe = the render objects server.exe links; fake composite on a
hidden desktop). The pipeline cases need the player's install (C5R_GAME_DIR, read-only) and 3401's Tiny tap with the
material layer (C5R_TINY_TAP); a missing input fails the test (COMMON 9). Every negative case checks the outputs and the
exit code.
"""
import contextlib
import os
import re
import struct
import threading
import time

import numpy as np
import pytest

import renderfx as fx
from test_residency_source import GAME_DIR, TINY_TAP, res_lines, res_totals


@pytest.fixture
def rig(tmp_path, hidden_desktop, built, exe, request):
    r = fx.Rig(tmp_path, hidden_desktop, built, exe, request.node.name[:28].replace("[", "_").replace("]", ""))
    yield r
    r.close()


def steps_lines(text):
    """The 'pipeline steps 1s:' lines: (kinds {name: {field: value}}, prep totals {field: value} or {})."""
    out = []
    for ln in text.splitlines():
        if "pipeline steps 1s:" not in ln:
            continue
        parts = ln.split("pipeline steps 1s:", 1)[1].split("|")
        kinds, tot = {}, {}
        for p in parts[1:]:
            p = p.strip()
            if p.startswith("prep tot "):
                tot = {k: float(v) for k, v in re.findall(r"(\w+)=(-?[\d.]+)", p)}
            else:
                name = p.split(" ", 1)[0]
                kinds[name] = {k: float(v) for k, v in re.findall(r"(\w+)=(-?[\d.]+)", p)}
        out.append((kinds, tot))
    return out


class RestCameras:
    """Ticket 0882: the same camera every 25 ms on a thread, looking off the map (every bake an idle one), so the load's
    first frame is drawn at once and the bake-ahead runs inside the post-load period."""

    def __init__(self, rig, camera):
        self.rig, self.camera = rig, camera
        self.stop = threading.Event()
        self.th = threading.Thread(target=self.run, daemon=True)

    def run(self):
        f = 2
        while not self.stop.is_set():
            self.rig.sec.write_camera(self.camera(f))
            f += 1
            time.sleep(0.025)

    def __enter__(self):
        self.th.start()
        return self

    def __exit__(self, *a):
        self.stop.set()
        self.th.join(5)


def run_tiny(rig, monkeypatch, mode, verify="0", plf="0", cameras=False):
    """plf: C5_RENDER_POST_LOAD_FIT (ticket 0882; "0" by default: 0712's own modes alone, the cases before 0882; None:
    the variable unset, the default). cameras: RestCameras while the bake-ahead runs."""
    if mode is None:
        monkeypatch.delenv("C5_RENDER_PREP_AHEAD", raising=False)
    else:
        monkeypatch.setenv("C5_RENDER_PREP_AHEAD", mode)
    if plf is None:
        monkeypatch.delenv("C5_RENDER_POST_LOAD_FIT", raising=False)
    else:
        monkeypatch.setenv("C5_RENDER_POST_LOAD_FIT", plf)
    monkeypatch.setenv("C5_RENDER_PREP_VERIFY", verify)
    if not GAME_DIR.joinpath("Assets").exists():
        pytest.fail("C5R_GAME_DIR %s has no Assets/ (the install, read-only)" % GAME_DIR)
    if not TINY_TAP.exists():
        pytest.fail("C5R_TINY_TAP %s missing (3401's Tiny tap with the material layer)" % TINY_TAP)
    payload = TINY_TAP.read_bytes()
    w, h = np.frombuffer(payload[8:16], dtype="<u4")
    # ticket 0882: a camera block of the tap's grid (0714's _page_warm_frame reads the same header), far off the map
    X, Y = (int(x) for x in np.frombuffer(payload[16:24], dtype="<u4"))
    sx, sy, sz, ox, oy, _wz = struct.unpack_from("<6f", payload, 28)

    def camera(f):
        c = fx.synth_camera(frame=f, samples=(X, Y), pan=1.0e6)
        c.update({"ox": ox, "oy": oy, "sx": sx, "sy": sy, "heightScale": sz})
        return c

    if cameras:
        rig.sec.write_camera(camera(1))
    rig.tap(load_seq=1, payload=payload, map_w=int(w), map_h=int(h))
    secs = 120 if os.environ.get("C5_ASAN_LOG_DIR") else 45
    # with cameras the frames must be drawn during the bake-ahead: no fog, overlay, shadow or ice tap is written here, and
    # the fog would hold every frame (0714's _page_warm_frame switches the same off)
    extra = dict(render_fow=0, render_overlay=0, render_shadow=0, render_ice=0) if cameras else {}
    p = rig.start_until(bound=secs, game_dir=GAME_DIR, render_tiles="bake", **extra)
    with (RestCameras(rig, camera) if cameras else contextlib.nullcontext()):
        m = rig.wait_log(r"residency: bake-ahead complete: (\d+) tiles resident", timeout=secs - 1, p=p)
        rig.wait_next_residency(p, pred=fx.ahead_done)
        rig.wait_log(r"pipeline steps 1s:", timeout=10, p=p)
        if cameras:
            rig.wait_log(r"residency: post-load bake-ahead of load seq 1: ended", timeout=10, p=p)
    assert rig.stop(p, timeout=45) == 0, rig.stdout()[-2000:]
    t = rig.text()
    last = res_lines(t)[-1]
    assert int(m.group(1)) == last["land"] > 1000 and last["failed"] == 0 and last["pending"] == 0, last
    assert res_totals(t)["source failures"] == 0
    return t


def test_prep_ahead_on_takes_the_workers_products(rig, monkeypatch):
    """Mode 1 with the TEST ONLY check: the bake-ahead's idle bakes take products the worker made from the residency's
    hints (hits), every hit equals the inline computation (verified, no mismatch), no job fails, the steps line names the
    idle kind with its hits; the cache stays within its bound."""
    t = run_tiny(rig, monkeypatch, "1", verify="1")
    assert "residency: prep ahead: mode 1 (a worker makes the next bakes'" in t, t[:4000]
    assert "C5_RENDER_PREP_VERIFY=1: every hit checked against the inline computation (TEST ONLY)" in t, t[:4000]
    sl = steps_lines(t)
    assert sl, t[-3000:]
    tot = sl[-1][1]
    assert tot, sl[-1]
    print("prep tot:", tot)
    assert tot["made"] >= 10 and tot["hits"] >= 10, tot
    assert tot["failed"] == 0 and tot["mismatches"] == 0 and tot["verified"] == tot["hits"] + tot["waits"], tot
    assert tot["cache"] <= 32 and tot["cache_kb_max"] < 32 * 400, tot
    idle_hits = sum(k.get("idle", {}).get("hit", 0) for k, _ in sl)
    assert idle_hits >= 10, sl[:3]
    assert "LOUD: pipeline: prep ahead" not in t, t[-3000:]


def test_post_load_period_takes_the_workers_products(rig, monkeypatch):
    """Ticket 0882: the defaults (prep ahead's own mode 0, the post-load period's mode 1) with the TEST ONLY check and a
    camera at rest: the bake-ahead runs inside the post-load period, whose idle bakes take the worker's products (hits),
    every hit equals the inline computation, and the period's end line names the bakes, the fit's counts and the worker's
    time; the steps line says post_load=1 while it runs."""
    t = run_tiny(rig, monkeypatch, None, verify="1", plf=None, cameras=True)
    assert "residency: prep ahead: mode 0 (off" in t, t[:4000]
    assert "residency: post-load bake-ahead: mode 1 (ticket 0882, C5_RENDER_POST_LOAD_FIT)" in t, t[:4000]
    assert "with prep ahead's worker making the next bakes' CPU products (0712) in the period" in t, t[:4000]
    assert re.search(r"post-load bake-ahead of load seq 1: fitted between cameras from \d+ ms after the first drawn frame "
                     r"\(mode 1, prep ahead on in the period; ticket 0882\)", t), t[-4000:]
    m = re.search(r"post-load bake-ahead of load seq 1: ended \(the bake-ahead is complete\) (\d+) ms after the first drawn "
                  r"frame, the period (\d+) ms: (\d+) bakes \((\d+) idle\); fit admitted (\d+) cut (\d+) deferred (\d+) "
                  r"forced (\d+) legacy (\d+); prep worker (\d+) ms \(([0-9.]+) % of one core\), idle bakes from a product "
                  r"(\d+), waited (\d+) of (\d+)", t)
    assert m, t[-4000:]
    print("end:", m.group(0))
    idle, hits, waited = int(m.group(4)), int(m.group(12)), int(m.group(13))
    assert idle >= 10 and int(m.group(14)) == idle and hits + waited >= 10, m.group(0)
    assert int(m.group(10)) > 0 and 0 <= float(m.group(11)) <= 100.0, m.group(0)
    sl = steps_lines(t)
    tot = [x for _, x in sl if x][-1]
    print("prep tot:", tot)
    assert tot["hits"] >= 10 and tot["failed"] == 0 and tot["mismatches"] == 0, tot
    assert tot["verified"] == tot["hits"] + tot["waits"] and tot["cache"] <= 32, tot
    assert re.search(r"pipeline steps 1s: prep_ahead=0 post_load=1 ", t), t[-3000:]
    assert "LOUD: pipeline: prep ahead" not in t, t[-3000:]


def test_post_load_mode_2_has_no_worker(rig, monkeypatch):
    """Ticket 0882, negative: C5_RENDER_POST_LOAD_FIT=2 (the fit only): the period runs, no product is requested (no prep
    totals, no hit), the end line names a worker time of 0."""
    t = run_tiny(rig, monkeypatch, None, plf="2", cameras=True)
    assert "residency: post-load bake-ahead: mode 2 (ticket 0882" in t and "no prep ahead (the fit only, an A/B arm)" in t, \
        t[:4000]
    m = re.search(r"post-load bake-ahead of load seq 1: ended \(the bake-ahead is complete\) .*?prep worker (\d+) ms .*?"
                  r"idle bakes from a product (\d+), waited (\d+)", t)
    assert m and m.group(1) == "0" and m.group(2) == "0" and m.group(3) == "0", (m and m.group(0), t[-3000:])
    for kinds, tot in steps_lines(t):
        assert tot == {}, tot
        for k in kinds.values():
            assert k["hit"] == 0 and k["waited"] == 0 and k["miss"] == 0, kinds


def test_prep_ahead_off_by_default(rig, monkeypatch):
    """The default (no variable): mode 0; every bake computes inline (no hit, no miss counted), the steps line has no
    prep totals."""
    t = run_tiny(rig, monkeypatch, None)
    assert "residency: prep ahead: mode 0 (off: every bake computes its CPU products inline" in t, t[:4000]
    sl = steps_lines(t)
    assert sl, t[-3000:]
    for kinds, tot in sl:
        assert tot == {}, tot
        for k in kinds.values():
            assert k["hit"] == 0 and k["waited"] == 0 and k["miss"] == 0, kinds


def test_prep_ahead_bad_value_is_named_and_off(rig, monkeypatch):
    """Negative: C5_RENDER_PREP_AHEAD=7: one LOUD line, mode 0."""
    t = run_tiny(rig, monkeypatch, "7")
    assert len(re.findall(r"LOUD: residency: C5_RENDER_PREP_AHEAD is not 0 or 1: the default \(0\) is used", t)) == 1, t[:4000]
    assert "residency: prep ahead: mode 0 (off" in t, t[:4000]


def test_prep_ahead_needs_the_pipeline(rig, monkeypatch):
    """Negative: the stand-in baker has no pipeline: prep ahead is off whatever the switch says (the line names why) and
    no steps line is written."""
    monkeypatch.setenv("C5_RENDER_PREP_AHEAD", "1")
    rig.sec.write_camera(fx.synth_camera(frame=1))
    rig.tap(load_seq=1)
    p = rig.start_until(render_tiles="bake", render_baker="standin")
    rig.wait_log(r"residency: prep ahead: off \(the stand-in baker has no pipeline; mode 1 asked", p=p)
    rig.wait_residency(fx.ahead_done, p=p)
    assert rig.stop(p) == 0, rig.stdout()[-2000:]
    assert "pipeline steps 1s:" not in rig.text()
