"""Ticket 0959 (fork #21): the frame cap in the composite's Present hook (shell_composite.cpp FrameCapWait; [composite]
max_fps, VPSHELL_MAX_FPS from VP64Options.ini [Performance] MaxFrameRate through the proxy).

test_host.exe presents as fast as it can (--vsync 0) on the hidden desktop, with the composite loaded and no server
(the cap does not need one: it waits on the target swap chain whatever the composite's mode). The host's own summary
line (`summary ... fps=`, the first 3 s left out) is the measured rate; the composite's log names the cap in force.
- max_fps=60 and 30 from the ini: the host's rate within 1 % of the cap, the composite's `frame cap: max_fps=N in force`;
- VPSHELL_MAX_FPS (the proxy's hand-over) wins over the ini;
- max_fps=0 (the shipped default): no cap line, no wait, the host's rate above the cap's;
- a live ini change 0 -> 30 -> 0: the cap comes and goes without a restart (the `off` line);
- negative: a value that is not a number is a CONFIG ERROR and gives 0 (no cap); a value above 1000 is clamped.
Every process on the hidden desktop (rule 14). Skipped counts as failed (conftest.py). About 8-10 s a case.
"""
import re
import shutil
import time

import pytest

import shellrun

SHIPPED = shellrun.SHELL / "composite" / "shell_composite.ini"
HOST = ("--vsync", "0", "--occluded-sleep", "0", "--load", "after")
SUMMARY = re.compile(r"\bsummary label=\S* frames=(\d+) mean=([\d.]+) p50=([\d.]+) p99=([\d.]+) max=([\d.]+) fps=([\d.]+)")


@pytest.fixture
def plain(tmp_path, hidden_desktop, built, request):
    """A run with the shipped ini as it is (max_fps=0)."""
    r = shellrun.Run(tmp_path / "run", hidden_desktop, request.node.name[:24].replace("[", "_").replace("]", ""))
    shutil.copy2(SHIPPED, r.ini)
    yield r
    r.stop()


def run_host(run, seconds=8, env=None):
    run.start_host(*HOST, seconds=seconds, env=env)
    run.wait_log(r"\bconfig: values used \d+/\d+ ", timeout_s=15)
    code = run.host.wait(seconds + 30)
    assert code == 0, (code, shellrun.tail(run.host_log, 10), shellrun.tail(run.composite_log, 10))
    return summary(run)


def summary(run):
    for ln in run.log_lines("host"):
        m = SUMMARY.search(ln)
        if m:
            return {"frames": int(m.group(1)), "mean": float(m.group(2)), "p50": float(m.group(3)),
                    "p99": float(m.group(4)), "max": float(m.group(5)), "fps": float(m.group(6))}
    raise AssertionError("no summary line in the host's log: %s" % shellrun.tail(run.host_log, 10))


def used(run, key):
    for ln in run.log_lines():
        m = re.search(r"\bconfig: values used \d+/\d+ \(\d+ keys\): .*\b%s=(\S+)" % key, ln)
        if m:
            return m.group(1)
    return None


CAP1S = re.compile(r"frame cap 1s: max_fps=(\d+) timer=(\w+) presents=(\d+) \(([\d.]+)/s\) waited=(\d+) wait_ms=([\d.]+) "
                   r"\(([\d.]+) ms a wait\) late=(\d+) restarts=(\d+) wake_over_max_ms=([-\d.]+)")


def cap_seconds(run):
    """The composite's "frame cap 1s:" lines as dicts (the first, partial, window left out)."""
    rows = []
    for ln in run.log_lines():
        m = CAP1S.search(ln)
        if m:
            rows.append({"fps": int(m.group(1)), "timer": m.group(2), "presents": int(m.group(3)), "rate": float(m.group(4)),
                         "waited": int(m.group(5)), "late": int(m.group(8)), "restarts": int(m.group(9)),
                         "over_max": float(m.group(10))})
    return rows[1:]


def median(xs):
    xs = sorted(xs)
    return xs[len(xs) // 2]


@pytest.mark.parametrize("fps", [60, 30])
def test_cap_from_the_ini_holds_within_one_percent(plain, fps):
    """The rate the cap holds: the median second within 1 % of the cap, the median frame interval within 1 % of the
    cap's interval, never more than 1 % above the cap. Long frames of a busy machine (the stand-in's own stalls) only
    lower a second's count (late/restarts); they are not the cap's, so the median is the measure here; the quiet
    testbed's game run gives the whole-window number (research/08-performance/idle-frame-rate.md section 5)."""
    plain.set_ini(max_fps=str(fps))
    s = run_host(plain)
    text = "\n".join(plain.log_lines())
    assert "frame cap: max_fps=%d in force" % fps in text, shellrun.tail(plain.composite_log, 20)
    assert re.search(r"frame cap: (a high-resolution|a plain|no \(Sleep used\)) waitable timer", text)
    assert used(plain, "max_fps") == str(fps)
    secs = cap_seconds(plain)
    assert len(secs) >= 4 and all(r["fps"] == fps for r in secs), secs
    assert abs(median([r["rate"] for r in secs]) - fps) <= 0.01 * fps, secs
    assert all(r["rate"] <= 1.01 * fps for r in secs), secs
    assert sum(r["waited"] for r in secs) >= 0.5 * sum(r["presents"] for r in secs), secs   # the stand-in is far faster
    assert s["fps"] <= 1.01 * fps, s
    # the frames are paced, not bunched: the median interval is the cap's within 1 %
    assert abs(s["p50"] - 1000.0 / fps) <= 0.01 * 1000.0 / fps, (s, fps)
    assert "CONFIG ERROR" not in text


def test_environment_wins_over_the_ini(plain):
    """The proxy's VPSHELL_MAX_FPS (from [Performance] MaxFrameRate) is what the composite uses."""
    plain.set_ini(max_fps="60")
    s = run_host(plain, env={"VPSHELL_MAX_FPS": "40"})
    assert used(plain, "max_fps") == "40"
    assert "frame cap: max_fps=40 in force" in "\n".join(plain.log_lines())
    secs = cap_seconds(plain)
    assert secs and abs(median([r["rate"] for r in secs]) - 40) <= 0.4, secs
    assert s["fps"] <= 40.4, s


def test_default_zero_is_no_cap(plain):
    """The shipped ini (max_fps=0): no cap line, no wait; the host runs far above a 60 cap (stand-in, no server)."""
    s = run_host(plain)
    text = "\n".join(plain.log_lines())
    assert used(plain, "max_fps") == "0"
    assert "frame cap: max_fps=0 (ticket 0959: no cap)" in text
    assert "in force" not in "\n".join(ln for ln in plain.log_lines() if "frame cap" in ln)
    assert "waitable timer" not in text   # FrameCapWait never ran past its first test
    assert not cap_seconds(plain) and "frame cap 1s:" not in text
    assert s["fps"] > 90, s


def test_live_change_on_and_off(plain):
    """The ini is re-read while the host runs: 0 -> 30 caps without a restart, 30 -> 0 lifts it (the `off` line)."""
    plain.start_host(*HOST, seconds=14)
    plain.wait_log(r"\bconfig: values used \d+/\d+ ", timeout_s=15)
    time.sleep(2.0)
    plain.set_ini(max_fps="30")
    plain.wait_log(r"frame cap: max_fps=30 in force", timeout_s=8)
    time.sleep(3.0)
    plain.set_ini(max_fps="0")
    plain.wait_log(r"frame cap off: max_fps=30 .*presents=\d+", timeout_s=8)
    code = plain.host.wait(40)
    assert code == 0, (code, shellrun.tail(plain.host_log, 10))
    secs = [int(m.group(1)) for m in (re.search(r"1s: frames (\d+) ", ln) for ln in plain.log_lines("host")) if m]
    assert any(29 <= n <= 31 for n in secs), secs           # a capped second
    assert max(secs) > 60, secs                              # uncapped seconds before and after
    i_on = next(i for i, ln in enumerate(plain.log_lines()) if "frame cap: max_fps=30 in force" in ln)
    i_off = next(i for i, ln in enumerate(plain.log_lines()) if "frame cap off:" in ln)
    assert i_on < i_off
    assert not any("frame cap 1s:" in ln for ln in plain.log_lines()[i_off + 1:])   # no line once lifted


@pytest.mark.parametrize("value,want,error", [
    ("sixty", "0", "CONFIG ERROR max_fps='sixty' is not a number - 0 (no cap) used"),
    ("-5", "0", "CONFIG ERROR max_fps='-5' is outside 0..1000 - clamped to 0"),
    ("5000", "1000", "CONFIG ERROR max_fps='5000' is outside 0..1000 - clamped to 1000"),
])
def test_bad_values_are_named(plain, value, want, error):
    plain.set_ini(max_fps=value)
    run_host(plain, seconds=5)
    text = "\n".join(plain.log_lines())
    assert error in text, [ln for ln in plain.log_lines() if "max_fps" in ln]
    assert used(plain, "max_fps") == want
    if want == "0":
        assert "in force" not in "\n".join(ln for ln in plain.log_lines() if "frame cap" in ln)
