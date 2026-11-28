"""Ticket 0844 (beta 5 showstopper, 2026-11-27): an AI leader screen showed the server's world with the leader room's models
cut into it, washed out with white blocks. The EXE draws the leader room into an offscreen target of the back buffer's
size with its own depth, and its frames have no UpdateViews of the world (research/05-graphics-composition/
shared-texture-and-compositor.md 16.12 [L]: pub_uv 0 in every frame the screen is up). 0804's two scene-target rules took
that clear for the scene clear and inserted the world into the leader room:
  - the single-sampled rule (a back-buffer-sized single-sampled target cleared with a back-buffer-sized depth, MSAA 1:
    the owner's setting; logged 'scene target: the EXE clears a single-sampled ...'): removed by 0844;
  - the multisampled rule (IsMsScene, MSAA > 1 with AllowLeaderAA = 1: the leader room uses the map's own MS target):
    kept, but its clear is the scene clear only in a frame in which the world's UpdateViews ran.
The stand-in: test_host --game --fake-uv --scene-msaa N draws its scene into an N-sampled (N = 1: single-sampled) target
of the back buffer's size with its depth and resolves (copies) it into the back buffer; --fake-uv-every 2 leaves every
other frame without UpdateViews, as a leader screen's frames are. Every process runs on the session's hidden desktop
(rule 14). Skipped counts as failed (conftest.py)."""
import time

import pytest

import shellrun
from test_lockstep import HOST, INI, SERVER_S, EXACT, NOINS, LsRun, lrun  # noqa: F401  (lrun: the fixture)

GUARD_LINE = "scene target: its clear in a frame without the world's UpdateViews (an AI leader screen) is not the scene clear"


def _run(lrun, samples, *host_extra):
    lrun.set_ini(**dict(INI, depth_write="1"))
    lrun.start_lockstep_server("--region", "0,0,580,720", "--depth-value", "0.5", seconds=SERVER_S)
    lrun.start_host(*HOST, "--scene-msaa", str(samples), *host_extra, seconds=7)
    time.sleep(4.0)
    lines = lrun.finish()
    return lines, lrun.rows(), lrun.ls_lines()


def _no_uv(lines):
    return sum(r.get("scene_target_no_uv", 0) for r in shellrun.stats(lines))


def test_multisampled_scene_target_not_taken_in_frames_without_updateviews(lrun):
    """MSAA 8 with the scene in the EXE's 8-sampled target (AllowLeaderAA = 1's form) and every other frame without
    UpdateViews (a leader screen's frames): the frames with UpdateViews take the target's clear as the scene clear and are
    exact; the frames without it get no insertion (kind noins, published at Present), each counted in
    scene_target_no_uv, and the guard's line is written once. Before 0844 every frame was inserted (the frames without
    UpdateViews as kind nopub: the world drawn into the leader room)."""
    lines, rows, ls = _run(lrun, 8, "--fake-uv-every", "2")
    assert sum("scene target: the EXE draws its scene into a 8-sample" in ln for ln in lines) == 1, \
        [ln for ln in lines if "scene target" in ln][:3]
    # from row 300: in the first frames the UpdateViews hook runs before the lockstep publishes there (the source is not
    # open yet), so a frame with UpdateViews can be published at Present (seen 2026-11-27: rows 100-103 of one run)
    rows = rows[300:]
    uv = [x for x in rows if x["pub_src"] == 1]
    present = [x for x in rows if x["pub_src"] == 2]
    assert len(uv) > 100 and len(present) > 100, (len(uv), len(present))
    assert sum(x["kind"] == EXACT for x in uv) >= 0.95 * len(uv), [x["kind"] for x in uv][:20]
    assert all(x["kind"] == NOINS for x in present), [(i, x["kind"]) for i, x in enumerate(rows) if x["pub_src"] == 2 and x["kind"] != NOINS][:10]
    assert _no_uv(lines) >= len(present), (_no_uv(lines), len(present))
    assert sum(GUARD_LINE in ln for ln in lines) == 1, [ln for ln in lines if "scene target" in ln][:3]


def test_multisampled_scene_target_every_frame_with_updateviews_is_unchanged(lrun):
    """The map's case (every frame has UpdateViews): every frame is inserted and exact as in 0804, the guard never acts
    (scene_target_no_uv 0, no guard line)."""
    lines, rows, ls = _run(lrun, 8)
    rows = rows[300:]
    assert len(rows) > 100 and all(x["pub_src"] == 1 for x in rows), sorted({x["pub_src"] for x in rows})
    assert sum(x["kind"] == EXACT for x in rows) >= 0.95 * len(rows), [x["kind"] for x in rows][:20]
    assert _no_uv(lines) == 0
    assert not any(GUARD_LINE in ln for ln in lines)


def test_single_sampled_offscreen_scene_is_not_the_scene(lrun):
    """The leader room's single-sampled form (MSAA 1, the owner's setting): a back-buffer-sized single-sampled target
    cleared with a back-buffer-sized depth in a list that does not clear the back buffer is not taken as the scene, in
    frames with or without UpdateViews: no 'scene target' line and no insertion at all (0804's removed second rule took
    it, logged once, and inserted the world into it)."""
    lines, rows, ls = _run(lrun, 1, "--fake-uv-every", "2")
    assert not any("scene target:" in ln for ln in lines), [ln for ln in lines if "scene target" in ln][:3]
    assert sum(x["pub_uv"] for x in ls) > 100, ls[-1]
    assert sum(x["exact"] + x["older"] for x in ls) == 0, ls[-1]
    assert all(x["kind"] == NOINS for x in rows[300:]), sorted({x["kind"] for x in rows[300:]})
