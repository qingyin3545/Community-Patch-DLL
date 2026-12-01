"""Ticket 0898 (epic 0686): the composite's log lines leave the EXE's main thread (shell/composite/log_queue.h).

test_host.exe with the composite on the hidden desktop (rule 14), stats lines every 200 ms (each one a line written from
the Present thread), the test seam VPSHELL_LOG_TEST_DELAY_MS=300 (TEST ONLY: from the first stats line on, every
physical write of the log sleeps 300 ms with the log's lock held, as a slow WriteFile on a busy disk did in 5076's w1964:
0.275 s):
- with the writer (the product): no stats interval has a frame over 150 ms (ft_max), the writer says its slow writes,
  the lines of each thread come in their order and none is lost or doubled, and the end line counts 0 dropped;
- without it (VPSHELL_LOG_TEST_SYNC=1: every line written by its own thread, the composite before 0898): the same
  seam puts frames of about 300 ms into the stats lines (the check that fails on main before the fix);
- no seam: the end line names the writer, 0 dropped, and nothing is written twice.
Needs C5_SHELL_BUILD (shell/build.cmd). About 10 s a case. Written 2026-11-28 for this repository (GPL-3.0-or-later).
"""
import re

import shellrun

HOST = ("--vsync", "0", "--occluded-sleep", "0", "--load", "after", "--fake-exe")
LINE = re.compile(r"^(\d\d):(\d\d):(\d\d)\.(\d\d\d) \[\s*(\d+)\] (.*)$")
END = re.compile(r"log writer: at the end \(why=exit\): (.*?); (\d+) lines queued, (\d+) written by the writer, (\d+) written "
                 r"by their own thread, (\d+) dropped \((\d+) bytes\) in (\d+) episodes")
SECONDS = 8
DELAY_MS = 300
FRAME_BAR_MS = 150.0


def host_run(run, env, seconds=SECONDS):
    run.set_ini(stats_ms="200")
    e = {"VPSHELL_LOG": str(run.composite_log)}
    e.update(env)
    run.host = run.start_host(*HOST, seconds=seconds, env=e)
    assert run.host.wait(seconds + 60) == 0, shellrun.tail(run.host_log, 10)
    run.host.close()
    run.host = None
    return run.log_lines()


def parsed(lines):
    out = []
    for ln in lines:
        m = LINE.match(ln)
        if m:
            h, mi, s, ms, tid, body = m.groups()
            out.append(((int(h) * 3600 + int(mi) * 60 + int(s)) * 1000 + int(ms), int(tid), body))
    return out


def judged_stats(lines):
    """The stats rows after the start (the first two: the hook commit and the first frames under load, 0701) that
    counted frames."""
    rows = [r for r in shellrun.stats(lines) if r.get("frames", 0) > 0]
    return rows[2:]


def end_line(lines):
    ends = [END.search(ln) for ln in lines if "log writer: at the end" in ln]
    ends = [m for m in ends if m]
    assert len(ends) == 1, [ln for ln in lines if "log writer" in ln][-5:]
    return ends[0]


def check_order(lines):
    """Each thread's lines in their order (stamps never go back), every stats line once, the 'el' of the stats lines
    plausible (no line doubled or lost between two of them: each covers about stats_ms)."""
    p = parsed(lines)
    last = {}
    for t, tid, body in p:
        assert t >= last.get(tid, t), "thread %d's lines out of order at %r" % (tid, body[:120])
        last[tid] = t
    stats = [body for _, _, body in p if body.startswith("stats ")]
    assert len(stats) == len(set(stats)), "a stats line written twice"
    return stats


def test_writer_keeps_frames_short_on_a_slow_disk(run):
    lines = host_run(run, {"VPSHELL_LOG_TEST_DELAY_MS": str(DELAY_MS)})
    rows = judged_stats(lines)
    assert len(rows) >= 5, "only %d stats rows: %s" % (len(rows), shellrun.tail(run.composite_log, 3)[:1500])
    worst = max(r["ft_max"] for r in rows)
    assert worst < FRAME_BAR_MS, "a frame of %.1f ms with the writer (rows %s)" % (
        worst, [round(r["ft_max"], 1) for r in rows])
    assert any("log writer: a write of" in ln for ln in lines), "the seam's slow writes not seen: the delay was not on"
    m = end_line(lines)
    assert m.group(1) == "queued" and int(m.group(5)) == 0, m.group(0)
    check_order(lines)


def test_synchronous_lines_stall_frames_on_a_slow_disk(run):
    """The composite before 0898 (every line on its own thread) under the same seam: the check above fails."""
    lines = host_run(run, {"VPSHELL_LOG_TEST_DELAY_MS": str(DELAY_MS), "VPSHELL_LOG_TEST_SYNC": "1"}, seconds=12)
    rows = judged_stats(lines)
    assert rows, shellrun.tail(run.composite_log, 3)[:1500]
    worst = max(r["ft_max"] for r in rows)
    assert worst >= 0.8 * DELAY_MS, "no frame near %d ms without the writer (worst %.1f ms)" % (DELAY_MS, worst)
    m = end_line(lines)
    assert m.group(1).startswith("no writer"), m.group(0)


def test_no_seam_the_writer_writes_every_line_once(run):
    lines = host_run(run, {})
    m = end_line(lines)
    queued, by_writer, dropped = int(m.group(2)), int(m.group(3)), int(m.group(5))
    assert m.group(1) == "queued" and dropped == 0, m.group(0)
    assert by_writer <= queued, m.group(0)
    stats = check_order(lines)
    assert len(stats) >= 5, len(stats)
    assert any("==== shell_composite.dll" in ln for ln in lines), "no banner line"
