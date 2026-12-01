"""Ticket 0943 (research/08-performance/proton-dxvk-frame-rate.md 2.5 item 1, fork #18): under Wine/Proton every direct map
of the model capture counts as write-combined, so OnUnmap reads it with streaming loads by default
(shell/composite/unit_filter.cpp DirectIsWc). Wine's VirtualQuery reports DXVK's mapped buffers as PAGE_READWRITE, so
0878's protection test never passed there and those reads ran with memcpy at about 19 MB/s. Windows is unchanged.

The Wine probe is ring::UnderWine (shell/frame/ring_common.h: ntdll's wine_get_version). These cases stub it both ways with
the TEST ONLY key model_direct_wine (1 = as under Wine, 0 = as on Windows; unset = the probe, which says Windows on the
machines that run this suite) on the model stand-in (test_model_filter.py's host):
  - the read: direct_read ends in /wine and the once-only lines say so; on Windows no /wine and memcpy on cached memory;
  - the same bytes: model_map_cache=verify compares every record read with the direct path's copy (rec_diff 0), and the
    host checks the driver's buffers (--map-check) and the records against what it drew;
  - map_direct_wc still counts only the maps VirtualQuery flagged (the memory's real protection, as 0924 read it);
  - model_direct_stream still overrides the level (0 = memcpy, Wine too).

Run: `python -I shell/tests/test_unit_filter_wine.py` (or through pytest with PYTEST_DISABLE_PLUGIN_AUTOLOAD=1) with
C5_SHELL_BUILD set to a build of shell/build.cmd (plain or asan). A missing binary fails (no skip).
"""
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import pytest  # noqa: E402

import shellrun  # noqa: E402
from test_model_filter import MAP_MODES, Mf, check_drops, map_lines, mf, mtable  # noqa: E402,F401 (mf, mtable: fixtures)
from test_unit_filter_tailread import LEVELS, direct_level  # noqa: E402

WINE_DEFAULT = "; on every direct map: under Wine/Proton every direct map counts as write-combined"
WINDOWS_DEFAULT = "; on write-combined/uncached memory, memcpy on cached"
UNDER_WINE = "(under Wine: read as write-combined)"


def run_case(mf, wine, cache="verify", mode="noover", direct=""):
    # ticket 0980 (D340): model_capture_staging is 1 by default since beta 6; these cases test 0943's read of the direct
    # maps, the route with the key 0 (with 1 under Wine every constant-buffer map is staged: test_model_filter.py's 0925 cases)
    kv = dict(model_map_cache=cache, model_capture_staging="0")
    if wine is not None:
        kv["model_direct_wine"] = wine
    if direct:
        kv["model_direct_stream"] = direct
    mf.run.set_ini(**kv)
    mf.go("--frames", "8", "--word", "0:6", "--map-check", *MAP_MODES[mode])
    check_drops(mf.mframes(), 6, 3)
    b = map_lines(mf)
    assert [x["f"] for x in b] == list(range(8)), b
    assert all(x["inst"] == "ok" and x["ids"] == "ok" and x["pal"] == "ok" for x in b), b
    t = mf.mtotals()
    assert t["map_direct"] > 0 and t["direct_kb"] > 0 and 0 <= t["map_direct_wc"] <= t["map_direct"], t
    assert 1 <= t["direct_vq"] <= min(t["map_direct"], 16), t   # one VirtualQuery per buffer and context, as before
    assert t["direct_diff"] == 0 and t["direct_vkb"] == 0, t
    if cache == "verify":
        assert t["verify_bad"] == 0 and t["rec_diff"] == 0 and t["late_pages"] == 0, t
    if cache == "0":
        assert t["map_cached"] == 0 and t["direct_kb"] == t["copy_kb"], t
    return t


def first_lines(mf):
    first = [ln for ln in mf.lines() if "model_filter: direct maps: the first" in ln]
    assert 1 <= len(first) <= 2, first
    return first


def stub_line(mf):
    return [ln for ln in mf.lines() if "model_direct_wine=" in ln and "TEST ONLY" in ln]


@pytest.mark.parametrize("cache,mode", [("verify", "noover"), ("verify", "split"), ("0", "whole"), ("1", "def")])
def test_under_wine_every_direct_map_streams_same_bytes(mf, cache, mode):
    """The probe stubbed to Wine: every direct map read with the CPU's best streaming level, cached memory too; the same
    records and driver bytes as the direct path's memcpy copy; map_direct_wc still the flagged maps only."""
    t = run_case(mf, "1", cache, mode)
    level, cpu = direct_level(mf)
    assert level == cpu and t["direct_read"] == cpu + "/wine", (level, cpu, t["direct_read"])
    assert t["tail_read"] == cpu, t   # the tail's read is not touched
    assert any(("model_filter: direct read: %s (this CPU: %s)%s" % (cpu, cpu, WINE_DEFAULT)) in ln for ln in mf.lines())
    s = stub_line(mf)
    assert len(s) == 1 and "model_direct_wine=1 - TEST ONLY: the Wine probe stubbed (as under Wine; the probe says Windows)" in s[0], s
    for ln in first_lines(mf):
        assert ln.rstrip().endswith("read with %s" % cpu) if "write-combined/uncached one" in ln \
            else ln.rstrip().endswith("read with %s %s" % (cpu, UNDER_WINE)), ln
    flagged = [ln for ln in first_lines(mf) if "write-combined/uncached one" in ln]
    assert (t["map_direct_wc"] == 0) == (not flagged), (flagged, t)


@pytest.mark.parametrize("wine", [None, "0", "auto"])
def test_on_windows_unchanged(mf, wine):
    """Unstubbed (the probe says Windows here), stubbed to Windows, or auto: 0878's read, streaming loads only where
    VirtualQuery flags write-combined/uncached memory, memcpy on cached; no /wine, no Wine text."""
    t = run_case(mf, wine)
    level, cpu = direct_level(mf)
    assert level == cpu and t["direct_read"] == cpu, (level, cpu, t["direct_read"])
    assert any(("model_filter: direct read: %s (this CPU: %s)%s" % (cpu, cpu, WINDOWS_DEFAULT)) in ln for ln in mf.lines())
    assert not any("Wine" in ln for ln in mf.lines() if "model_filter: direct" in ln), [ln for ln in mf.lines() if "Wine" in ln]
    s = stub_line(mf)
    if wine == "0":
        assert len(s) == 1 and "model_direct_wine=0 - TEST ONLY: the Wine probe stubbed (as on Windows; the probe says Windows)" in s[0], s
    else:
        assert not s, s
    for ln in first_lines(mf):
        want = cpu if "write-combined/uncached one" in ln else "memcpy"
        assert ln.rstrip().endswith("read with %s" % want), ln
    flagged = [ln for ln in first_lines(mf) if "write-combined/uncached one" in ln]
    assert (t["map_direct_wc"] == 0) == (not flagged), (flagged, t)


def test_stub_both_ways_same_counts(tmp_path, hidden_desktop, built, mtable):
    """The same frames with the probe stubbed each way (each in its own run): the same maps, the same bytes read, the same
    flagged count (the memory's real protection); only the read differs."""
    got = {}
    for wine in ("0", "1"):
        r = shellrun.Run(tmp_path / ("w" + wine), hidden_desktop, "mfwine" + wine)
        try:
            got[wine] = run_case(Mf(r, mtable[0]), wine)
        finally:
            r.stop()
    w, u = got["0"], got["1"]
    for k in ("map_direct", "map_direct_wc", "direct_kb", "map_cached", "copy_kb", "direct_vq"):
        assert w[k] == u[k], (k, w[k], u[k])
    assert not w["direct_read"].endswith("/wine") and u["direct_read"].endswith("/wine"), (w["direct_read"], u["direct_read"])


@pytest.mark.parametrize("direct,want", [("0", "memcpy"), ("sse41", "sse4.1")])
def test_model_direct_stream_still_overrides_under_wine(mf, direct, want):
    """model_direct_stream forces the level under Wine too (0 = memcpy on every direct map: the read before 0878)."""
    t = run_case(mf, "1", direct=direct)
    level, cpu = direct_level(mf)
    want = LEVELS[min(LEVELS.index(want), LEVELS.index(cpu))]
    assert level == want and t["direct_read"] == want + "/wine", (level, cpu, t["direct_read"])
    assert any("model_direct_stream - TEST ONLY: the level forced (on every direct map: under Wine)" in ln for ln in mf.lines())
    for ln in first_lines(mf):
        assert "read with %s" % want in ln, ln


def test_model_direct_wine_bad_value(mf):
    """A value that is not 0, 1 or auto: a CONFIG ERROR line, and the probe (Windows here)."""
    t = run_case(mf, "yes")
    _, cpu = direct_level(mf)
    assert t["direct_read"] == cpu, t
    assert any("CONFIG ERROR model_direct_wine='yes' (auto, 0 or 1): auto" in ln for ln in mf.lines())
    assert not stub_line(mf)


if __name__ == "__main__":
    os.environ.setdefault("PYTEST_DISABLE_PLUGIN_AUTOLOAD", "1")
    sys.exit(pytest.main([str(Path(__file__)), "-p", "no:cacheprovider", "-q"] + sys.argv[1:]))
